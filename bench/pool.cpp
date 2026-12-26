#include "capture/desktop.h"
#include <QThread>
#include <cstdio>
#include <psapi.h>

// Hold the preceding frame while writing the next one, just like a slow consumer.
int main(int argc,char** argv){
    QApplication app(argc,argv);
    QImage source(1920,1080,QImage::Format_RGB32);
    printf("frame,reuse,start,ready,copied,allocations,bytes,rss\n");
    Pool pooled,fresh;
    QImage held[2];
    auto start=nowUs();
    for(int i=0;i<900;++i){
        while(nowUs()<start+Id(i)*1000000/30)QThread::msleep(1);
        Scene model;model.scroll=i*11;model.frame=i;
        QPainter p(&source);model.draw(p,source.size());p.end();
        for(int j=0;j<2;++j){
            int reuse=(i+j)%2;
            Pool& pool=reuse?pooled:fresh;
            auto begin=nowUs();
            auto next=pool.acquire(source.size(),reuse);auto ready=nowUs();
            memcpy(next.bits(),source.constBits(),source.sizeInBytes());
            auto end=nowUs();
            if(next.constBits()==held[reuse].constBits() || next.pixel(200,42)!=source.pixel(200,42))return 1;
            held[reuse]=std::move(next);
            PROCESS_MEMORY_COUNTERS m{sizeof(m)};
            GetProcessMemoryInfo(GetCurrentProcess(),&m,sizeof m);
            printf("%d,%d,%llu,%llu,%llu,%d,%lld,%zu\n",i,reuse,begin,ready,end,pool.allocations,source.sizeInBytes(),m.WorkingSetSize);
        }
    }
    return pooled.allocations==2 && fresh.allocations==900?0:2;
}
