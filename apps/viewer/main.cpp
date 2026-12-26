#include "session/desk.h"
#include <QVBoxLayout>
#include <QPushButton>
int main(int argc,char**argv){
    if(argc==2 && QString(argv[1])=="--probe")return probe();
    QApplication app(argc,argv);
    QWidget window;window.setWindowTitle("LoopDesk / Viewer");
    auto layout=new QVBoxLayout(&window);
    Screen screen;QLabel status("127.0.0.1");
    QPushButton start("连接"),end("断开");
    layout->addWidget(&screen,1);layout->addWidget(&status);layout->addWidget(&start);layout->addWidget(&end);
    QPushButton request("申请控制");layout->addWidget(&request);
    QPushButton click("点击画面中心");layout->addWidget(&click);
    QObject::connect(&click,&QPushButton::clicked,[&]{
        screen.input(Down,screen.area().center());screen.input(Up,screen.area().center());
    });
    QPushButton gesture("演示拖动和滚动");layout->addWidget(&gesture);
    QTimer drag;int step=0;
    QObject::connect(&gesture,&QPushButton::clicked,[&]{
        step=0;screen.input(Down,screen.area().center());drag.start(40);
    });
    QObject::connect(&drag,&QTimer::timeout,[&]{
        if(!screen.desk || screen.desk->stop || screen.desk->phase!=Phase::Control){drag.stop();return;}
        auto center=screen.area().center();
        auto pt=center+QPoint(std::min(step,20)*5,-std::min(step,20)*3);
        if(step<20)screen.input(Move,pt);
        else if(step==20)screen.input(Up,pt);
        else screen.input(Wheel,center,120);
        if(++step==40)drag.stop();
    });
    std::unique_ptr<Desk> desk;
    QObject::connect(&request,&QPushButton::clicked,[&]{if(desk)desk->request();});
    QObject::connect(&start,&QPushButton::clicked,[&]{
        screen.frame={};screen.submitted=0;
        desk=std::make_unique<Desk>(false,Options{});screen.desk=desk.get();desk->start();
    });
    QObject::connect(&end,&QPushButton::clicked,[&]{if(desk)desk->stop=true;});
    QTimer timer;
    auto update=[&]{
        bool live=desk && !desk->stop;
        gesture.setEnabled(live && desk->phase==Phase::Control && !drag.isActive());
        click.setEnabled(live && desk->phase==Phase::Control);
        request.setEnabled(live && desk->phase==Phase::Watching && screen.submitted && !desk->paused);
        start.setEnabled(!live);end.setEnabled(live);
        if(desk)status.setText("127.0.0.1 · "+desk->status());
        if(live){screen.refresh();
            if(screen.submitted)status.setText(status.text()+" · #"+QString::number(screen.submitted)+" · E"+QString::number(screen.frame.event));
        }
        else if(!screen.frame.image.isNull()){screen.frame={};screen.update();}
    };
    QObject::connect(&timer,&QTimer::timeout,update);timer.start(6);update();
    window.move(650,50);window.resize(700,540);window.show();
    return app.exec();
}





