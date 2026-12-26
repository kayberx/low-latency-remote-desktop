#pragma once
#include "scene.h"
#include <optional>
#include <set>
enum Action : unsigned { Down=1,Move,Up,Wheel,KeyDown,KeyUp,Clear };
struct InputEvent {
    Id session=0,version=0,grant=0,event=0;
    unsigned action=0;
    int x=0,y=0,value=0;
};
inline std::optional<QPoint> normalize(QRect area,QPoint p){
    if(!area.contains(p) || area.width()<2 || area.height()<2)return {};
    p-=area.topLeft();
    return QPoint(qRound(p.x()*65535./(area.width()-1)),qRound(p.y()*65535./(area.height()-1)));
}
inline QPoint project(QRect area,QPoint p){
    return area.topLeft()+QPoint(qRound(p.x()*(area.width()-1)/65535.),qRound(p.y()*(area.height()-1)/65535.));
}
struct Gate {
    Id epoch=0;
    bool held=false;
    std::set<int> keys;
    void clear(){held=false;keys.clear();}
    void revoke(){epoch=0;clear();}
    bool accept(const InputEvent& e,Id session,Id config){
        if(!epoch || e.grant!=epoch || !config || e.version!=config || e.session!=session ||
           e.x<0 || e.y<0 || e.x>65535 || e.y>65535)return false;
        switch(e.action){
        case Down: if(held || !e.event)return false;held=true;return true;
        case Move:return held;
        case Up:if(!held)return false;held=false;return true;
        case Wheel:return e.value>=-1200 && e.value<=1200;
        case KeyDown:case KeyUp:
            if(e.value!=' ' && !(e.value>='0' && e.value<='9') && !(e.value>='A' && e.value<='Z'))return false;
            return e.action==KeyDown?keys.insert(e.value).second:keys.erase(e.value)>0;
        case Clear:clear();return true;
        default:return false;
        }
    }
};
inline constexpr ULONG_PTR sceneTag=0x4c445349;
void applyInput(Scene&,const InputEvent&,QSize);
