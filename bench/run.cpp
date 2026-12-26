#include "session/desk.h"
#include "load.h"
#include <QProcess>
#include <QThread>
#include <iostream>
#include <cmath>
#include <fstream>
#include <chrono>
#include <atomic>
#include <cmath>

constexpr int fps=30;
constexpr int warmup=90;
static QString sceneFor(QString mode,Id i){
    if(mode!="matrix")return "scroll";
    if(i<=warmup)return "warmup";
    int section=int((i-warmup-1)/1800);
    if(section<3)return "still";
    if(section<6)return "drag";
    return "scroll";
}
int main(int argc,char** argv)try{
    QApplication app(argc,argv);
    if(argc<4)return 2;
    auto mode=QString(argv[1]);
    int duration=atoi(argv[2]);
    auto dir=QString(argv[3]);
    QDir().mkpath(dir);
    auto path=[&](QString base){return (dir+"/"+base).toStdString();};
    bool viewer=argc==5;
    Options opt;opt.reuse=mode!="allocate";opt.capacity=mode=="long"?30:2;
    opt.hardware=mode=="qsv";opt.latest=mode!="fifo";
    Id last=warmup+duration*fps;
    QImage still;
    if(viewer){
        std::ofstream frames(path("view.csv")),clicks(path("clicks.csv"));
        frames<<"id,receive,decode,paint,event,skipped,peak\n";
        clicks<<"event,sent\n";
        opt.clicked=[&](Id id,Id us){clicks<<id<<','<<us<<std::endl;};
        opt.painted=[&](const Frame& f,int skipped,int peak,Id paint){
            frames<<f.id<<','<<f.receive<<','<<f.decode<<','<<paint<<','<<f.event<<','<<skipped<<','<<peak<<'\n';
            if(f.id%60==0)frames.flush();
            if(f.id==180 && (mode=="soft" || mode=="qsv"))still=f.image.copy();
        };
        Desk d(false,opt); Screen screen;screen.desk=&d;
        screen.setWindowTitle("LoopDesk / 1080p · "+mode);screen.resize(960,540);screen.show();
        d.start();
        Id nextClick=mode=="matrix"?warmup+540*fps+15:warmup+15;
        Id start=nowUs(),lag=0;
        while(!d.stop && screen.submitted<last){
            app.processEvents();
            if(!screen.isVisible() || nowUs()-start>Id(duration+25)*1000000)break;
            if(d.phase==Phase::Watching && screen.submitted)d.request();
            if(d.phase==Phase::Control && screen.submitted>=nextClick &&
               (mode!="matrix" || screen.click<60)){
                auto center=screen.area().center();
                screen.input(Down,center);screen.input(Up,center);
                nextClick+=30;
            }
            if((mode=="fifo" || mode=="latest") && screen.submitted/30>lag){
                lag=screen.submitted/30;QThread::msleep(145);
            }
            screen.refresh();QThread::msleep(2);
        }
        std::cout<<"viewer "<<qPrintable(d.status())<<" last="<<screen.submitted<<" skipped="<<d.skipped<<std::endl;
        if(!still.isNull())still.save(dir+"/decoded.png");
        return screen.submitted>=last?0:3;
    }
    std::ofstream sent(path("host.csv"));
    sent<<"id,capture,queued,convert,encode,send,sent,bytes,maxq,dropped,queue,alloc,limit,key,scene\n";
    Scene state;std::mutex model;
    std::atomic_int allocations=0,kbps=0;
    std::atomic<Id> first=0;
    opt.synthetic=[&](Id id,Id& event,Pool& pool){
        if(id==1)first=nowUs();
        auto which=sceneFor(mode,id);
        Scene s;
        {std::lock_guard guard(model);s=state;}
        s.frame=which=="still"?1:id;
        if(which=="scroll")s.scroll=int(id*11);
        if(which=="drag")s.point={160+int(id*9%1300),240+int(140*std::sin(id*.055))};
        event=s.event;
        auto img=pool.acquire({1920,1080},opt.reuse);
        QPainter p(&img);s.draw(p,img.size());
        if(which=="drag"){
            auto at=s.point+QPoint(20,60);
            p.fillRect(QRect(at,QSize(360,285)),QColor("#45849b"));
            p.drawText(at+QPoint(16,36),"LoopDesk / Drag");
        }
        p.end();
        allocations=pool.allocations;
        if(id==180 && (mode=="soft" || mode=="qsv"))still=img.copy();
        return img;
    };
    opt.deliver=[&](const InputEvent& e){
        std::lock_guard guard(model);applyInput(state,e,{1920,1080});
    };
    opt.limit=[&]{
        Id t=(nowUs()-first)/1000000;
        return kbps=((mode=="long" || mode=="fresh") && t>=33 && t<63)?3000:0;
    };
    opt.sent=[&](const Frame& f,int peak,int dropped,int q,Id end){
        sent<<f.id<<','<<f.capture<<','<<f.queued<<','<<f.convert<<','<<f.encode<<','<<f.send<<','<<end<<','
            <<f.payload.size()<<','<<peak<<','<<dropped<<','<<q<<','<<allocations<<','<<kbps<<','<<f.key<<','
            <<sceneFor(mode,f.id).toStdString()<<'\n';
        if(f.id%30==0)sent.flush();
    };
    QProcess child;
    Desk server(true,opt);server.start();
    child.setProcessChannelMode(QProcess::ForwardedChannels);
    child.start(app.applicationFilePath(),{mode,QString::number(duration),dir,"viewer"});
    if(!child.waitForStarted())return 4;
    Load load(DWORD(child.processId()),path("load.csv"));
    auto start=nowUs(),sample=start;
    while(child.state()!=QProcess::NotRunning){
        app.processEvents();
        if(server.phase==Phase::Pending)server.approve=true;
        if(server.phase==Phase::Asked)server.allowControl();
        if(nowUs()-sample>=1000000){sample=nowUs();load.sample();}
        if(nowUs()-start>Id(duration+35)*1000000){child.kill();child.waitForFinished();return 5;}
        QThread::msleep(10);
    }
    std::cout<<"host "<<qPrintable(server.status())<<" viewer exit="<<child.exitCode()<<std::endl;
    server.shutdown();
    if(!still.isNull())still.save(dir+"/source.png");
    return child.exitCode();
}catch(const std::exception& e){std::cerr<<e.what()<<std::endl;return 1;}



