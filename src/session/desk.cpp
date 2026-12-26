#include "desk.h"
#include "codec/h264.h"
#include <QThread>
#include <chrono>
#include <condition_variable>
using namespace std::chrono_literals;
using namespace net;
namespace {
void expect(bool valid){if(!valid)throw std::runtime_error("unexpected session message");}
struct Pipeline {
    std::mutex lock;
    std::condition_variable wake;
    std::deque<Frame> queue;
    int capacity, peak=0,dropped=0;
    std::atomic_bool& done;
    Pipeline(int cap,std::atomic_bool& flag):capacity(cap),done(flag){}
    bool push(Frame f,bool replace){
        std::unique_lock guard(lock);
        while(int(queue.size())>=capacity && !done){
            if(replace){queue.pop_front();++dropped;break;}
            wake.wait_for(guard,10ms);
        }
        if(done)return false;
        queue.push_back(std::move(f));peak=std::max(peak,int(queue.size()));wake.notify_all();return true;
    }
    bool pop(Frame& f){
        std::unique_lock guard(lock);
        while(queue.empty() && !done)wake.wait_for(guard,10ms);
        if(done)return false;
        f=std::move(queue.front());queue.pop_front();wake.notify_all();return true;
    }
};
struct StopGuard {
    std::atomic_bool& flag;
    ~StopGuard(){flag=true;}
};
}
void Desk::deliver(InputEvent e){
    if(opt.deliver){opt.deliver(e);return;}
    if(!opt.target || findStage()!=opt.target)return;
    COPYDATASTRUCT data{sceneTag,sizeof(e),&e};
    DWORD_PTR ok=0;
    if(!SendMessageTimeoutW(opt.target,WM_COPYDATA,0,LPARAM(&data),SMTO_ABORTIFHUNG|SMTO_BLOCK,150,&ok) || !ok)
        stop=true;
}
void Desk::allowControl(){
    std::lock_guard guard(auth);
    if(host && !stop && !paused && phase==Phase::Asked && config){
        gate.epoch=randomId();grant=gate.epoch;phase=Phase::Control;
    }
}
void Desk::revoke(){
    std::lock_guard guard(auth);
    bool active=gate.epoch!=0;
    gate.revoke();grant=0;
    if(phase==Phase::Asked || phase==Phase::Control)phase=Phase::Watching;
    if(active)deliver({0,0,0,0,Clear});
}
void Desk::enqueue(InputEvent e){
    std::lock_guard guard(mutex);
    if(host || stop || phase!=Phase::Control || !grant)return;
    e.session=session;e.grant=grant;
    if(e.action==Move && !events.empty() && events.back().action==Move)events.pop_back();
    if(events.size()>=128){events.clear();e.action=Clear;}
    events.push_back(e);
}
void Desk::start(){worker=std::jthread([this]{run();});}
void Desk::fail(const char* why){
    std::lock_guard guard(mutex);
    if(!stop)message=QString::fromUtf8(why);
    stop=true;
}
QString Desk::status()const{
    std::lock_guard guard(mutex);
    if(stop)return message.isEmpty()?"已停止":message;
    switch(phase.load()){
    case Phase::Listening:return host?"等待连接":"正在连接";
    case Phase::Pending:return "等待本地确认观看";
    case Phase::Watching:return paused?"画面已暂停":"只读观看";
    case Phase::Asked:return "申请控制中";
    case Phase::Control:return "已授权控制";
    default:return "未共享";
    }
}
void Desk::run()try{
    phase=Phase::Listening;
    Channel control(opt.keys,host,47463,stop);
    U sid=0,token=0;
    auto deadline=nowUs()+opt.timeoutMs*1000ull;
    if(host){
        auto hello=control.receive();
        expect(hello.type==Hello && !hello.session && hello.bytes.isEmpty());
        phase=Phase::Pending;
        while(!stop && !approve && !reject && nowUs()<deadline){
            control.send({Wait});std::this_thread::sleep_for(80ms);
            if(control.ready(0))throw std::runtime_error("cancelled or early input");
        }
        if(!approve || stop || reject || nowUs()>=deadline){control.send({Deny});throw std::runtime_error("watch denied or timed out");}
        sid=randomId();token=randomId();
        control.send({Allow,sid,pack(token)});
    }else{
        control.send({Hello});phase=Phase::Pending;
        for(;;){
            if(stop || nowUs()>deadline+2000000)throw std::runtime_error("watch timeout");
            auto reply=control.receive();
            if(reply.type==Wait)continue;
            if(reply.type==Deny)throw std::runtime_error("watch denied");
            expect(reply.type==Allow && reply.session);
            sid=reply.session;unpack(reply.bytes,token);break;
        }
    }
    session=sid;phase=Phase::Watching;
    struct ReleaseOnExit {Desk& d;~ReleaseOnExit(){if(d.host)d.revoke();}};
    std::jthread video([this,token]{launchVideo(token);});
    StopGuard cleanup{stop};
    ReleaseOnExit early{*this};
    while(!stop){
        if(host){
            auto msg=control.receive();
            expect(msg.session==sid);
            if(msg.type==Request && msg.bytes.isEmpty()){
                std::lock_guard guard(auth);
                if(phase==Phase::Watching && !paused && config)phase=Phase::Asked;
            }else if(msg.type==Input){
                InputEvent e;quint32 action; qint32 x,y,value;
                unpack(msg.bytes,e.version,e.grant,e.event,action,x,y,value);
                e.session=sid;e.action=action;e.x=x;e.y=y;e.value=value;
                RECT r{};
                if(!opt.synthetic && (findStage()!=opt.target || !accessible(opt.target,r)))revoke();
                std::lock_guard guard(auth);
                bool current=opt.synthetic || activeSize==QSize((r.right-r.left)&~1,(r.bottom-r.top)&~1);
                if(current && !stop && !paused && phase==Phase::Control && gate.accept(e,sid,config))deliver(e);
            }else expect(msg.type==Heartbeat && msg.bytes.isEmpty());
            control.send({State,sid,pack(quint8(paused),quint8(phase.load()),U(grant))});
        }else{
            Message msg{Heartbeat,sid};
            InputEvent e;
            if(requested.exchange(false))msg.type=Request;
            else{
                std::lock_guard guard(mutex);
                if(!events.empty()){
                    e=events.front();events.pop_front();msg.type=Input;
                    msg.bytes=pack(e.version,e.grant,e.event,quint32(e.action),qint32(e.x),qint32(e.y),qint32(e.value));
                }
            }
            if(e.action==Down && opt.clicked)opt.clicked(e.event,nowUs());
            control.send(msg);
            auto reply=control.receive();
            expect(reply.type==State && reply.session==sid);
            quint8 blocked,state;U current;
            unpack(reply.bytes,blocked,state,current);
            expect(state>=quint8(Phase::Watching) && state<=quint8(Phase::Control));
            paused=blocked;grant=current;phase=Phase(state);
            if(msg.type==Heartbeat)std::this_thread::sleep_for(6ms);
        }
    }
}catch(const std::exception& e){fail(e.what());phase=Phase::Closed;}
void Desk::launchVideo(U token)try{
    U sid=session;
    Channel link(opt.keys,host,47464,stop);
    if(host){
        auto bind=link.receive();
        expect(bind.type==Bind && bind.session==sid && bind.bytes==pack(token));
        source(link,sid);
    }else{
        link.send({Bind,sid,pack(token)});
        sink(link,sid);
    }
}catch(const std::exception& e){fail(e.what());}
void Desk::source(Channel& link,U sid){
    Pipeline raw(opt.capacity,stop),compressed(1,stop);
    std::jthread capture([&]{
        try{
            Desktop desktop(opt.display);Pool pool;
            auto start=std::chrono::steady_clock::now();
            QSize prev;
            for(Id id=1;!stop;++id){
                auto next=start+std::chrono::microseconds((id-1)*1000000/30);
                std::this_thread::sleep_until(next);
                Frame f;f.id=id;Id stamp=nowUs(),event=0;
                if(opt.synthetic)f.image=opt.synthetic(id,event,pool);
                else{
                    if(findStage()!=opt.target)throw std::runtime_error("test window closed");
                    f.image=desktop.grab(opt.target,stamp);
                    if(f.image.isNull()){
                        RECT rect{};
                        if(!accessible(opt.target,rect) || desktop.status!=DXGI_ERROR_WAIT_TIMEOUT){paused=true;revoke();}
                        continue;
                    }
                    if(f.image.width()%2 || f.image.height()%2)
                        f.image=f.image.copy(0,0,f.image.width()&~1,f.image.height()&~1);
                }
                f.capture=stamp;f.event=event;
                if(f.image.isNull())continue;
                f.size=f.image.size();
                if(prev!=f.size){
                    revoke();prev=f.size;
                    std::lock_guard guard(auth);activeSize=f.size;++config;
                }
                f.config=config;paused=false;
                raw.push(std::move(f),true);
            }
        }catch(const std::exception& e){fail(e.what());}
    });
    std::jthread encoder([&]{
        try{
            std::unique_ptr<Codec> codec;
            U version=0;
            Frame f;
            while(raw.pop(f)){
                if(paused || f.config!=config)continue;
                f.queued=nowUs();
                bool first=version!=f.config;
                if(first){codec=std::make_unique<Codec>(f.size,opt.hardware);version=f.config;}
                auto out=codec->compress(f.image,f.id,first);
                f.image={};f.key=out.key;f.payload=std::move(out.data);
                f.convert=out.converted;f.encode=out.encoded;
                compressed.push(std::move(f),false);
            }
        }catch(const std::exception& e){fail(e.what());}
    });
    StopGuard cleanup{stop};
    Frame f;
    int slow=0;
    U minimum=0;
    while(compressed.pop(f)){
        if(f.config<minimum)continue;
        if(!opt.synthetic){
            RECT r{};
            while(!stop && (!accessible(opt.target,r)||paused))std::this_thread::sleep_for(10ms);
            if(stop)break;
        }
        f.send=nowUs();
        auto fields=pack(f.id,f.config,f.capture,f.queued,f.convert,f.encode,f.send,f.event,
                         quint32(f.size.width()),quint32(f.size.height()),quint8(f.key));
        link.send({Video,sid,fields+f.payload},opt.limit?opt.limit():0);
        auto sent=nowUs();
        if(opt.sent){
            std::lock_guard guard(raw.lock);
            opt.sent(f,raw.peak,raw.dropped,int(raw.queue.size()),sent);
        }
        // Expire a whole compressed stream, never an individual reference packet.
        slow=(sent-f.send>opt.stallUs)?slow+1:0;
        if(slow>=3 && !stop){
            const auto nextToken=randomId();
            link.send({End,sid,pack(nextToken)});
            Channel next(opt.keys,true,47464,stop);
            auto bind=next.receive();
            expect(bind.type==Bind && bind.session==sid && bind.bytes==pack(nextToken));
            link.replace(next);
            minimum=++config; // first frame with this generation opens a fresh encoder / IDR
            ++restarts;slow=0;
        }
    }
}
void Desk::sink(Channel& link,U sid){
    Pipeline compressed(2,stop);
    std::jthread decoder([&]{
        try{
            U version=0;
            std::unique_ptr<Codec> codec;
            Frame f;
            while(compressed.pop(f)){
                if(f.config!=version){
                    expect(f.key && f.config>version);
                    codec=std::make_unique<Codec>();version=f.config;
                }
                f.image=codec->decode(f.payload,f.size);f.decode=nowUs();
                std::lock_guard guard(mutex);
                if(opt.latest && !decoded.empty()){++skipped;decoded.clear();}
                if(decoded.size()>=90)throw std::runtime_error("display backlog");
                decoded.push_back(std::move(f));peak=std::max(peak.load(),int(decoded.size()));
            }
        }catch(const std::exception& e){fail(e.what());}
    });
    StopGuard cleanup{stop};
    U previous=0;
    while(!stop){
        if(!link.ready(100))continue;
        auto m=link.receive();
        if(m.type==End && m.session==sid){
            U nextToken;unpack(m.bytes,nextToken);
            expect(nextToken!=0);
            Channel next(opt.keys,false,47464,stop);
            next.send({Bind,sid,pack(nextToken)});
            link.replace(next);++restarts;
            continue;
        }
        constexpr int meta=8*8+4*2+1;
        expect(m.type==Video && m.session==sid && m.bytes.size()>meta);
        Frame f;quint32 w,h;quint8 key;
        unpack(m.bytes.left(meta),f.id,f.config,f.capture,f.queued,f.convert,f.encode,f.send,f.event,w,h,key);
        expect(f.id>previous && f.config && w>=64 && h>=64 && w<=4096 && h<=2304 && !(w%2 || h%2));
        previous=f.id;f.size=QSize(w,h);f.key=key;f.receive=nowUs();
        f.payload=m.bytes.mid(meta);compressed.push(std::move(f),false);
    }
}
bool Desk::take(Frame& f){
    std::lock_guard guard(mutex);
    if(decoded.empty() || stop)return false;
    f=std::move(decoded.front());decoded.pop_front();return true;
}
QRect Screen::area()const{
    QSize scaled=frame.size.scaled(size(),Qt::KeepAspectRatio);
    return QRect(QPoint((width()-scaled.width())/2,(height()-scaled.height())/2),scaled);
}
void Screen::input(unsigned action,QPoint point,int value){
    if(!desk || desk->phase!=Phase::Control || frame.image.isNull())return;
    QPoint pos;
    if(action<=Wheel){
        auto normalized=normalize(area(),point);
        if(!normalized){if(action==Up)input(Clear);return;}
        pos=*normalized;
    }
    if(action==Down)++click;
    desk->enqueue({0,frame.config,0,click,action,pos.x(),pos.y(),value});
}
void Screen::mousePressEvent(QMouseEvent* e){if(e->button()==Qt::LeftButton)input(Down,e->pos());}
void Screen::mouseMoveEvent(QMouseEvent* e){if(e->buttons()&Qt::LeftButton)input(Move,e->pos());}
void Screen::mouseReleaseEvent(QMouseEvent* e){if(e->button()==Qt::LeftButton)input(Up,e->pos());}
void Screen::wheelEvent(QWheelEvent* e){input(Wheel,e->position().toPoint(),e->angleDelta().y());}
void Screen::keyPressEvent(QKeyEvent* e){if(!e->isAutoRepeat())input(KeyDown,{},e->key());}
void Screen::keyReleaseEvent(QKeyEvent* e){if(!e->isAutoRepeat())input(KeyUp,{},e->key());}
void Screen::focusOutEvent(QFocusEvent*){input(Clear);}
void Screen::refresh(){
    if(desk && desk->take(frame)){
        // Read the visible event strip from decoded pixels. Metadata alone cannot confirm a click.
        double scale=1.0;
        if(!desk->opt.painted){
            auto hwnd=findStage();
            if(hwnd)scale=GetDpiForWindow(hwnd)/96.;
        }
        Id visible=0;
        for(int i=0;i<24;++i){
            int x=qRound((25+i*10)*scale),y=qRound(46*scale);
            if(x<frame.image.width() && y<frame.image.height() && qGray(frame.image.pixel(x,y))>128)visible|=1ull<<i;
        }
        frame.event=visible;
        update();
    }
}
void Screen::paintEvent(QPaintEvent*){
    QPainter p(this);p.fillRect(rect(),Qt::black);
    if(frame.image.isNull())return;
    p.drawImage(area(),frame.image);p.end();
    if(desk && submitted!=frame.id){
        submitted=frame.id;
        if(desk->opt.painted)desk->opt.painted(frame,desk->skipped,desk->peak,nowUs());
    }
}





