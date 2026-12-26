#include "session/desk.h"
#include <QProcess>
#include <iostream>
#include <QThread>
static void check(bool condition,const char* message){
    if(!condition)throw std::runtime_error(message);
    std::cout<<"PASS "<<message<<std::endl;
}
static bool until(std::function<bool()> done,int ms=6000){
    auto end=nowUs()+ms*1000ull;
    while(!done() && nowUs()<end){QApplication::processEvents();QThread::msleep(5);}
    return done();
}
int main(int argc,char**argv)try{
    QApplication app(argc,argv);
    QString mode=argv[1];
    Options opt;opt.timeoutMs=mode=="timeout"?400:3000;
    std::atomic_int limits=0;
    if(mode=="reset"){
        opt.stallUs=1000;
        opt.limit=[&]{return ++limits<=3?3000:0;};
    }
    if(argc>2){
        if(mode=="cert")opt.keys="private/other";
        Desk d(false,opt);
        Screen screen;screen.desk=&d;screen.show();d.start();
        bool watch=mode=="watch" || mode=="control" || mode=="reset";
        Id last=0;int count=0;
        until([&]{screen.refresh();if(last!=screen.submitted){++count;last=screen.submitted;}return d.stop || count>=12;});
        std::cout<<qPrintable(d.status())<<" paints="<<count<<std::endl;
        check(watch?count>=12 && d.phase==Phase::Watching:d.stop && !screen.submitted,"viewer policy");
        if(mode=="reset")check(d.restarts==1 && screen.frame.config>=2,"rebound video and decoded new IDR");
        if(mode=="control"){
            screen.input(Down,screen.area().center());
            d.request();
            check(until([&]{return d.phase==Phase::Control;}),"grant");
            auto center=screen.area().center();
            screen.input(Down,center);
            screen.input(Move,center+QPoint(25,10));
            screen.input(Wheel,center,120);
            screen.input(KeyDown,{},'A');
            QThread::msleep(120);
            QFocusEvent focus(QEvent::FocusOut);
            app.sendEvent(&screen,&focus);
            QThread::msleep(120);
            screen.input(KeyDown,{},'B');
            check(until([&]{return d.phase==Phase::Watching;}),"revoked");
            screen.input(Down,center);
            d.request();
            check(until([&]{return d.phase==Phase::Control;}),"new grant");
            screen.input(KeyDown,{},'C');
            screen.input(Down,center);
            QThread::msleep(150);
            std::_Exit(0);
        }
        return 0;
    }
    std::atomic_int sent=0;
    opt.synthetic=[](Id id,Id&,Pool& pool){
        auto image=pool.acquire({640,360});
        Scene s;s.frame=id;QPainter p(&image);s.draw(p,image.size());p.end();return image;
    };
    opt.sent=[&](auto&&...){++sent;};
    std::atomic_int clears=0,presses=0,keys=0,moves=0,wheels=0;
    std::atomic_bool held=false;
    opt.deliver=[&](const InputEvent& e){
        if(e.action==Clear){held=false;++clears;}
        if(e.action==Down){held=true;++presses;}
        if(e.action==KeyDown){held=true;++keys;}
        if(e.action==Move)++moves;
        if(e.action==Wheel)++wheels;
    };
    Desk server(true,opt);server.start();
    QProcess child;child.setProcessChannelMode(QProcess::ForwardedChannels);
    child.start(app.applicationFilePath(),{mode,"client"});
    check(child.waitForStarted(),"separate process");
    check(until([&]{return server.stop || server.phase==Phase::Pending;}),"TLS response");
    if(mode!="cert"){
        check(server.phase==Phase::Pending,"fresh watch approval required");
        QThread::msleep(150);check(!sent,"no early frames");
        if(mode=="deny")server.reject=true;
        if(mode=="watch" || mode=="control" || mode=="reset")server.approve=true;
        if(mode=="control"){
            check(until([&]{return server.phase==Phase::Asked;}) && !presses,"read only");
            server.allowControl();
            check(until([&]{return clears>0;}) && !held && moves==1 && wheels==1,"focus out releases drag/key");
            check(until([&]{return keys==2;}),"held before revoke");
            server.revoke();
            check(!held && clears==2,"local revoke");
            check(until([&]{return server.phase==Phase::Asked;}) && presses==1,"no input after revoke");
            server.allowControl();
        }
    }
    check(child.waitForFinished(10000) && child.exitCode()==0,"client completed");
    check(until([&]{return server.stop.load();}),"disconnect");
    std::cout<<"host "<<qPrintable(server.status())<<" packets="<<sent<<std::endl;
    check((mode=="watch" || mode=="control" || mode=="reset")?sent>=12:sent==0,"host policy");
    if(mode=="reset")check(server.restarts==1,"video replaced, control preserved");
    if(mode=="control")check(until([&]{return clears==3;}) && keys==3 && presses==2 && !held,"abrupt disconnect releases all");
    return 0;
}catch(const std::exception& ex){std::cerr<<ex.what()<<std::endl;return 1;}




