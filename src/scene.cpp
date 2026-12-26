#include "scene.h"
#include "session/input.h"
#include <cstdio>
extern "C" {
#include <libavcodec/avcodec.h>
}
std::vector<Output> outputs(){
    ComPtr<IDXGIFactory1> factory;
    std::vector<Output> out;
    if(FAILED(CreateDXGIFactory1(IID_PPV_ARGS(&factory)))) return out;
    for(UINT i=0;;++i){
        ComPtr<IDXGIAdapter1> a;
        if(FAILED(factory->EnumAdapters1(i,&a))) break;
        for(UINT j=0;;++j){
            Output o{a};
            if(FAILED(a->EnumOutputs(j,&o.screen))) break;
            if(SUCCEEDED(o.screen->GetDesc(&o.desc)) && o.desc.AttachedToDesktop)
                out.push_back(o);
        }
    }
    return out;
}
int probe(){
    auto list=outputs();
    for(auto &o:list){
        auto r=o.desc.DesktopCoordinates;
        DXGI_ADAPTER_DESC1 d{};
        o.gpu->GetDesc1(&d);
        printf("%ls %ldx%ld %ls\n",o.desc.DeviceName,r.right-r.left,r.bottom-r.top,d.Description);
    }
    wchar_t dll[MAX_PATH]{};
    GetModuleFileNameW(GetModuleHandleW(L"avcodec-63.dll"),dll,MAX_PATH);
    printf("Qt %s FFmpeg %s avcodec %u (%s) %s\n",qVersion(),av_version_info(),
        avcodec_version(),avcodec_license(),QString::fromWCharArray(dll).toUtf8().constData());
    bool ok=avcodec_version()==LIBAVCODEC_VERSION_INT;
    for(auto name:{"libx264","h264_qsv"}){
        bool found=avcodec_find_encoder_by_name(name)!=nullptr;
        printf("%s registered=%d\n",name,found);
        if(QString(name)=="libx264") ok&=found;
    }
    return ok && !list.empty()?0:1;
}
void Scene::press(QPoint pos, Id id){
    event=id; held=true; point=pos;
}
void Scene::draw(QPainter& p,QSize s) const {
    int w=s.width(),h=s.height();
    p.fillRect(0,0,w,h,QColor("#101c32"));
    QFont font("Consolas"); font.setPixelSize(19); p.setFont(font);
    p.setPen(QColor("#eaf3ff"));
    p.drawText(20,34,QString("FRAME %1    EVENT %2    %3").arg(frame).arg(event).arg((key?"KEY ":"")+typed));
    // High-contrast event number for checking the decoded picture independently of packet metadata.
    for(int bit=0;bit<24;++bit)p.fillRect(bit*10+20,41,10,12,(event>>bit)&1?Qt::white:Qt::black);
    p.save();
    p.setClipRect(0,56,w,h-56);
    for(int i=-1;i<=h/46+1;++i){
        int n=i+scroll/46, y=58+i*46-scroll%46;
        p.fillRect(12,y,w-24,42,QColor(n%2?"#243754":"#19304c"));
        p.drawText(26,y+28,QString("%1   /   LoopDesk    Aa 0O Il  0123456789").arg(n,5,10,QLatin1Char('0')));
        for(int k=0;k<w/60;++k)
            p.fillRect(520+k*40,y+9,8+((n*7+k*13)&31),24,QColor::fromHsv((n*13+k*21)&255,162,205));
    }
    p.restore();
    p.setBrush(QColor(event%2?"#f87553":"#37d5ac"));
    p.setPen(Qt::white);
    p.drawEllipse(point,31,31);
    p.drawText(QRect(point-QPoint(30,15),QSize(60,30)),Qt::AlignCenter,QString::number(event));
}
void applyInput(Scene& model,const InputEvent& e,QSize size){
    auto pos=project(QRect(QPoint(),size),{e.x,e.y});
    switch(e.action){
    case Down:model.press(pos,e.event);break;
    case Move:if(model.held)model.point=pos;break;
    case Up:model.held=false;break;
    case Wheel:model.scroll+=e.value/3;break;
    case KeyDown:model.key=true;model.typed=(model.typed+QChar(e.value)).right(8);break;
    case KeyUp:model.key=false;break;
    case Clear:model.held=model.key=false;model.typed.clear();break;
    }
}
bool Stage::nativeEvent(const QByteArray& type,void* message,qintptr* result){
    auto msg=static_cast<MSG*>(message);
    if(msg->message!=WM_COPYDATA)return QWidget::nativeEvent(type,message,result);
    auto data=reinterpret_cast<const COPYDATASTRUCT*>(msg->lParam);
    if(!data || data->dwData!=sceneTag || data->cbData!=sizeof(InputEvent))return false;
    InputEvent e{};memcpy(&e,data->lpData,sizeof(e));
    if(e.action<Down || e.action>Clear || e.x<0 || e.x>65535 || e.y<0 || e.y>65535)return false;
    applyInput(model,e,size());update();*result=1;return true;
}
Stage::Stage(){
    setWindowTitle(QString::fromWCharArray(sceneName));
    resize(560,360); move(16,50);
    connect(&timer,&QTimer::timeout,this,[this]{ ++model.frame; update(); });
    timer.start(33);
}
void Stage::paintEvent(QPaintEvent*){ QPainter p(this); model.draw(p,size()); }
void Stage::mousePressEvent(QMouseEvent* e){ model.press(e->pos(),model.event+1); update(); }
void Stage::mouseMoveEvent(QMouseEvent* e){ if(model.held) model.point=e->pos(); update(); }
void Stage::mouseReleaseEvent(QMouseEvent*){ model.held=false; }
void Stage::wheelEvent(QWheelEvent* e){ model.scroll+=e->angleDelta().y()/3; update(); }

