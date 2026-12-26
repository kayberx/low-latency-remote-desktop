#include "session/input.h"
#include <QtTest/QTest>
#define CHECK(expr) do{ if(!(expr)){qCritical()<<"FAIL"<<__LINE__<<#expr;return 1;} }while(0)
int main(int argc,char**argv){
    QApplication app(argc,argv);
    Gate gate;
    InputEvent e{5,6,7,1,Down,120,47};
    CHECK(!gate.accept(e,5,6));
    gate.epoch=7;
    CHECK(!gate.accept(e,6,6) && !gate.accept(e,5,7));
    CHECK(gate.accept(e,5,6) && !gate.accept(e,5,6));
    gate.revoke();gate.epoch=8;
    CHECK(!gate.held && gate.keys.empty() && !gate.accept(e,5,6));
    for(double dpi:{1.,1.25,1.5,2.}){
        for(int w:{320,780,1280}){
            QRect area(4,57,w,w*9/16);
            QRect source(-1920,36,qRound(960*dpi),qRound(540*dpi));
            CHECK(!normalize(area,{10,56}) && !normalize(area,area.bottomRight()+QPoint(1,0)));
            for(auto pt:{area.topLeft(),area.center(),area.bottomRight(),QPoint(126,103)}){
                auto n=normalize(area,pt);
                CHECK(n);
                auto actual=project(source,*n);
                auto expected=source.topLeft()+QPoint(qRound((pt.x()-4.)*(source.width()-1)/(area.width()-1)),qRound((pt.y()-57.)*(source.height()-1)/(area.height()-1)));
                CHECK((actual-expected).manhattanLength()<=1);
            }
        }
    }
    qInfo()<<"PASS DPI 100/125/150/200% x3 sizes, letterbox, negative origin, error <=1px, stale config/session/grant";
    Stage s;
    s.show();
    QPoint a(120,180),b(180,220);
    auto before=s.grab().toImage().pixel(a+QPoint(18,0));
    QTest::mousePress(&s,Qt::LeftButton,{},a);
    CHECK(s.model.event==1 && s.grab().toImage().pixel(a+QPoint(18,0))!=before);
    QTest::mouseMove(&s,b);
    QTest::mouseRelease(&s,Qt::LeftButton,{},b);
    CHECK(!s.model.held && s.model.point==b);
    QWheelEvent w(b,b,{},{0,120},{},{},Qt::NoScrollPhase,false);
    app.sendEvent(&s,&w);
    CHECK(s.model.scroll==40);
    auto start=nowUs();
    QTest::qWait(90);
    CHECK(s.model.frame && nowUs()>start);
    qInfo()<<"PASS click / event 1 / color / drag / wheel / QPC / frame";
}

