#include "capture/desktop.h"
#include <QScreen>
#include <QDir>
#include <QLabel>
#include <psapi.h>
#include <cstdio>
#include <memory>
static void sample(int sec,int frames,Desktop* d){
    PROCESS_MEMORY_COUNTERS_EX m{sizeof(m)};
    GetProcessMemoryInfo(GetCurrentProcess(),(PROCESS_MEMORY_COUNTERS*)&m,sizeof(m));
    DWORD handles=0;GetProcessHandleCount(GetCurrentProcess(),&handles);
    printf("%d,%d,%zu,%zu,%lu,%lu,%lu,%d,%d,%d,%d,%d,%08lx\n",sec,frames,m.WorkingSetSize,m.PrivateUsage,
       handles,GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS),
       d?d->builds:0,d?d->textures:0,d?d->allocations():0,d?d->denied:0,d?d->cursors:0,d?d->status:0);
    fflush(stdout);
}
static int modeTest(Stage& w){
    auto device=outputs().at(0);
    auto name=device.desc.DeviceName;
    DEVMODEW original{};original.dmSize=sizeof(original);
    if(!EnumDisplaySettingsW(name,ENUM_CURRENT_SETTINGS,&original)) return 2;
    Desktop capture(QString::fromWCharArray(name));
    auto check=[&](DWORD width,DWORD height){
        QElapsedTimer elapsed; elapsed.start(); Id stamp;
        while(elapsed.elapsed()<6000){
            QApplication::processEvents();
            auto frame=capture.grab((HWND)w.winId(),stamp);
            DEVMODEW m{};m.dmSize=sizeof(m);
            EnumDisplaySettingsW(name,ENUM_CURRENT_SETTINGS,&m);
            if(!frame.isNull() && m.dmPelsWidth==width && m.dmPelsHeight==height){
                printf("DXGI %lux%lu builds=%d frame=%dx%d\n",width,height,capture.builds,frame.width(),frame.height());
                return true;
            }
            Sleep(30);
        }
        return false;
    };
    if(!check(original.dmPelsWidth,original.dmPelsHeight))return 3;
    DEVMODEW temp=original;
    int best=INT_MAX;
    DEVMODEW m{};m.dmSize=sizeof(m);
    for(int index=0;EnumDisplaySettingsW(name,index,&m);++index){
        if(m.dmBitsPerPel!=original.dmBitsPerPel || m.dmPelsWidth==original.dmPelsWidth ||
           m.dmPelsWidth<800 || m.dmPelsHeight<600) continue;
        int score=abs(int(m.dmPelsWidth)-1600)+abs(int(m.dmPelsHeight)-900)+abs(int(m.dmDisplayFrequency)-int(original.dmDisplayFrequency));
        if(score<best && ChangeDisplaySettingsExW(name,&m,nullptr,CDS_TEST,nullptr)==DISP_CHANGE_SUCCESSFUL){temp=m;best=score;}
    }
    printf("closest supported alternative %lux%lu score=%d\n",temp.dmPelsWidth,temp.dmPelsHeight,best);
    auto result=ChangeDisplaySettingsExW(name,&temp,nullptr,CDS_TEST,nullptr);
    printf("test mode=%ld\n",result);
    if(result!=DISP_CHANGE_SUCCESSFUL || temp.dmPelsWidth==original.dmPelsWidth) return 4;
    struct Restore {
        LPCWSTR name;
        DEVMODEW orig;
        bool active=true;
        void restore(){
            if(active && ChangeDisplaySettingsExW(name,&orig,nullptr,CDS_FULLSCREEN,nullptr)==DISP_CHANGE_SUCCESSFUL)active=false;
        }
        ~Restore(){restore();}
    } guard{name,original};
    if(ChangeDisplaySettingsExW(name,&temp,nullptr,CDS_FULLSCREEN,nullptr)!=DISP_CHANGE_SUCCESSFUL) return 5;
    Sleep(500);
    bool resized=check(temp.dmPelsWidth,temp.dmPelsHeight);
    guard.restore(); Sleep(500);
    bool restored=check(original.dmPelsWidth,original.dmPelsHeight);
    printf("resized=%d restored=%d builds=%d\n",resized,restored,capture.builds);
    return resized && restored && capture.builds>=3 ? 0:6;
}
int main(int argc,char** argv){
    if(argc==2 && QString(argv[1])=="--probe") return probe();
    QApplication app(argc,argv);
    Stage window;
    window.show();
    // Optional, explicit demo recording. Render our model only. Never read the desktop.
    QTimer record;
    if(argc==2 && QString(argv[1])=="--record-demo"){
        if(!QDir().mkdir("demo-frames"))return 7;
        window.setFixedSize(560,360);
        QObject::connect(&record,&QTimer::timeout,&app,[&]{
            static int n=0;
            if(n>=900){record.stop();return;}
            QImage image(560,360,QImage::Format_RGB32);
            Scene copy=window.model;copy.typed.clear();
            QPainter p(&image);copy.draw(p,image.size());p.end();
            image.save(QString("demo-frames/%1.png").arg(n++,4,10,QLatin1Char('0')));
        });
        record.setTimerType(Qt::PreciseTimer);record.start(100);
    }
    if(argc==2 && QString(argv[1])=="--mode-test") return modeTest(window);
    if(argc!=3 || QString(argv[1])!="--preview-test") return app.exec();
    int duration=QString(argv[2]).toInt();
    window.setWindowFlag(Qt::WindowStaysOnTopHint);window.show();
    QLabel preview("Local DXGI preview");preview.setWindowTitle("LoopDesk / Preview");
    preview.resize(480,300); preview.move(690,100);preview.show();
    QWidget cover;cover.setWindowFlag(Qt::WindowStaysOnTopHint);cover.resize(100,90);
    auto screens=app.screens();
    auto primary=app.primaryScreen();
    std::unique_ptr<Desktop> d;
    QTimer tick;
    QElapsedTimer clock;clock.start();
    int last=-1,frames=0,first=0,second=0,blocked=0,previous=0,gap=0;
    bool stalled=false;
    auto select=[&](QScreen* screen){
        window.move(screen->availableGeometry().topLeft()+QPoint(24,70));
        auto m=MonitorFromWindow((HWND)window.winId(),MONITOR_DEFAULTTONEAREST);
        for(auto& o:outputs()) if(o.desc.Monitor==m){
            d=std::make_unique<Desktop>(QString::fromWCharArray(o.desc.DeviceName));
            break;
        }
        fprintf(stderr,"source %s %dx%d\n",qPrintable(screen->name()),screen->size().width(),screen->size().height());
    };
    select(primary);
    puts("s,frames,rss,private,handles,gdi,user,devices,textures,allocations,blocked,cursor,hr");
    QObject::connect(&tick,&QTimer::timeout,&app,[&]{
        int sec=int(clock.elapsed()/1000);
        if(sec!=last){
            last=sec;sample(sec,frames,d.get());
            if(sec>12 && previous==frames){
                if(++gap>=2) stalled=true;
                select(app.primaryScreen());
            }else gap=0;
            previous=frames;
            if(sec==1) window.timer.stop();
            if(sec==2){window.timer.start();window.resize(510,320);}
            if(sec==3){cover.move(window.pos()+QPoint(80,100));cover.show();cover.raise();}
            if(sec==4){ cover.hide();blocked=d->denied;first=frames;select(screens.first()==primary?screens.last():screens.first()); }
            if(sec==7){ second=frames-first;select(primary); }
            if(sec==8) window.resize(560,360);
            if(sec==10){
                auto pt=QCursor::pos();
                if(primary->geometry().contains(pt)) window.move(pt-QPoint(250,170));
            }
            if(sec==15 && frames<100){app.exit(3);return;}
            if(sec>=duration){
                bool pass=first>5 && second>5 && blocked>0 && frames>duration*10 && !stalled;
                d.reset();preview.clear();sample(-1,frames,nullptr);
                app.exit(pass?0:2);return;
            }
        }
        if((sec>=8 && sec%30<10) || sec==11) window.move(24+(clock.elapsed()/16)%65,70);
        if(sec==5 || sec%30>=10) {window.model.scroll+=8;window.update();}
        Id stamp;
        auto img=d->grab((HWND)window.winId(),stamp);
        if(!img.isNull()){
            ++frames;
            preview.setPixmap(QPixmap::fromImage(img.scaled(preview.size(),Qt::KeepAspectRatio)));
        }
    });
    tick.setTimerType(Qt::PreciseTimer);tick.start(33);
    return app.exec();
}






