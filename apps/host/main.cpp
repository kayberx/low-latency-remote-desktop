#include "session/desk.h"
#include <QPushButton>
#include <QComboBox>
#include <QVBoxLayout>
#include <wtsapi32.h>
struct HostWindow:QWidget{
    Desk* current=nullptr;
    bool nativeEvent(const QByteArray& type,void* msg,qintptr* res)override{
        auto m=static_cast<MSG*>(msg);
        if(current && m->message==WM_WTSSESSION_CHANGE && m->wParam==WTS_SESSION_LOCK)current->shutdown();
        return QWidget::nativeEvent(type,msg,res);
    }
};
int main(int argc,char**argv){
    if(argc==2 && QString(argv[1])=="--probe")return probe();
    QApplication app(argc,argv);
    HostWindow window;window.setWindowTitle("LoopDesk / Host");
    auto layout=new QVBoxLayout(&window);
    QLabel status("未共享");
    QComboBox display;display.addItem("请选择测试窗口所在屏幕");
    for(auto& o:outputs())display.addItem(QString::fromWCharArray(o.desc.DeviceName));
    QPushButton start("开启共享"),allow("同意观看"),deny("拒绝"),stop("停止共享");
    QPushButton select("选取测试窗口所在屏幕");
    QObject::connect(&select,&QPushButton::clicked,[&]{
        auto monitor=MonitorFromWindow(findStage(),MONITOR_DEFAULTTONULL);
        display.clear();display.addItem("请选择测试窗口所在屏幕");
        for(auto& o:outputs()){
            display.addItem(QString::fromWCharArray(o.desc.DeviceName));
            if(o.desc.Monitor==monitor)display.setCurrentIndex(display.count()-1);
        }
    });
    layout->addWidget(&select);layout->addWidget(&display);layout->addWidget(&status);
    for(auto b:{&start,&allow,&deny,&stop})layout->addWidget(b);
    QPushButton grant("批准控制"),revoke("拒绝或收回控制");
    layout->addWidget(&grant);layout->addWidget(&revoke);
    std::unique_ptr<Desk> desk;
    QObject::connect(&grant,&QPushButton::clicked,[&]{if(desk)desk->allowControl();});
    QObject::connect(&revoke,&QPushButton::clicked,[&]{if(desk)desk->revoke();});
    QObject::connect(&start,&QPushButton::clicked,[&]{
        Options opt;opt.target=findStage();opt.display=display.currentText();
        if(!opt.target){status.setText("请先打开同目录的测试窗口");return;}
        bool selected=false;
        for(auto& o:outputs())if(opt.display==QString::fromWCharArray(o.desc.DeviceName) &&
            MonitorFromWindow(opt.target,MONITOR_DEFAULTTONULL)==o.desc.Monitor)selected=true;
        if(!selected){status.setText("请重新选取测试窗口所在屏幕");return;}
        RECT r{};
        if(!accessible(opt.target,r)){status.setText("请先移开遮挡测试区域的窗口");return;}
        window.current=nullptr;
        desk=std::make_unique<Desk>(true,opt);window.current=desk.get();desk->start();
    });
    QObject::connect(&allow,&QPushButton::clicked,[&]{if(desk)desk->approve=true;});
    QObject::connect(&deny,&QPushButton::clicked,[&]{if(desk)desk->reject=true;});
    QObject::connect(&stop,&QPushButton::clicked,[&]{if(desk)desk->shutdown();});
    QTimer timer;
    auto update=[&]{
        bool live=desk && !desk->stop;
        bool asking=live && desk->phase==Phase::Pending;
        start.setEnabled(!live && display.currentIndex()>0);display.setEnabled(!live);select.setEnabled(!live);
        grant.setEnabled(live && desk->phase==Phase::Asked);
        revoke.setEnabled(live && (desk->phase==Phase::Asked || desk->phase==Phase::Control));
        allow.setEnabled(asking);deny.setEnabled(asking);stop.setEnabled(live);
        if(desk)status.setText("127.0.0.1 · "+desk->status());
    };
    QObject::connect(&timer,&QTimer::timeout,update);timer.start(50);update();
    window.move(16,510);window.resize(410,230);window.show();
    WTSRegisterSessionNotification(HWND(window.winId()),NOTIFY_FOR_THIS_SESSION);
    auto result=app.exec();
    WTSUnRegisterSessionNotification(HWND(window.winId()));
    window.current=nullptr;
    return result;
}



