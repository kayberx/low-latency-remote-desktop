#include "capture/desktop.h"
#include "codec/h264.h"
#include <QLabel>
#include <QScreen>
#include <QThread>
#include <cstdio>
int main(int argc,char**argv)try{
    QApplication app(argc,argv);
    int height=argc>1?atoi(argv[1]):720;
    bool live=height==0;
    Stage stage;
    std::unique_ptr<Desktop> desktop;
    if(live){
        stage.setWindowFlag(Qt::WindowStaysOnTopHint);stage.show();
        for(auto& output:outputs())if(output.desc.Monitor==MonitorFromWindow((HWND)stage.winId(),MONITOR_DEFAULTTONEAREST))
            desktop=std::make_unique<Desktop>(QString::fromWCharArray(output.desc.DeviceName));
        if(!desktop)return 5;
    }
    QLabel view;view.resize(560,340);view.move(640,60);view.show();
    QSize size(height*16/9,height);
    std::unique_ptr<Codec> enc,dec;
    Pool pool;
    printf("frame,capture,convert,encoded,decoded,paint,bytes,key\n");
    Id start=nowUs();
    for(Id id=1;id<=120;++id){
        while(nowUs()<start+(id-1)*1000000/30){ app.processEvents();QThread::msleep(1); }
        Id stamp=nowUs();
        QImage img;
        if(live){
            do{
                app.processEvents();img=desktop->grab(HWND(stage.winId()),stamp);
                if(nowUs()-start>15000000) return 6;
            }while(img.isNull());
            size=img.size();
        }else{
            img=pool.acquire(size);
            QPainter p(&img);
            Scene model;model.frame=id;model.scroll=int(id*9);model.draw(p,size);
            p.fillRect(0,0,32,32,Qt::red);
            p.fillRect(size.width()-32,height-32,32,32,Qt::blue);
            for(int k=0;k<8;++k)p.fillRect(40+k*24,height-32,24,24,(id>>k)&1?Qt::white:Qt::black);
        }
        if(!enc)enc=std::make_unique<Codec>(size,argc>2);
        bool refresh=id==1 || id==47;
        auto out=enc->compress(img,id,refresh);
        if(refresh){
            if(!out.key)return 2;
            dec=std::make_unique<Codec>();
        }
        auto rgb=dec->decode(out.data,size);auto decoded=nowUs();
        if(!live){
            if(qRed(rgb.pixel(16,16))<215 || qBlue(rgb.pixel(size.width()-16,height-16))<215)return 3;
            for(int k=0;k<8;++k)if((qGray(rgb.pixel(52+k*24,height-20))>127)!=bool((id>>k)&1))return 4;
        }
        view.setPixmap(QPixmap::fromImage(rgb.scaled(view.size(),Qt::KeepAspectRatio)));
        view.repaint();app.processEvents();
        printf("%llu,%llu,%llu,%llu,%llu,%llu,%lld,%d\n",id,stamp,out.converted,out.encoded,decoded,nowUs(),out.data.size(),out.key);
    }
    return 0;
}catch(const std::exception& e){fprintf(stderr,"%s\n",e.what());return 1;}
