#include "transport/wire.h"
#include <iostream>
using namespace net;
template<typename F> bool rejected(F f){try{f();return false;}catch(...){return true;}}
int main(){
    local("127.0.0.1");
    for(auto s:{"0.0.0.0","::","localhost","192.0.2.1","127.0.0.2"})
        if(!rejected([&]{local(s);}))return 1;
    auto a=format({Hello},1),b=format({Video,5,"abc"},2);
    auto all=a+b;
    for(int split=1;split<all.size();++split){
        QByteArray buf;
        int n=1;
        for(auto part:{all.left(split),all.mid(split)}){
            buf+=part;
            while(buf.size()>=Header::size){
                Header h(buf.left(Header::size),n);
                if(buf.size()<Header::size+h.length)break;
                if(n==2 && (h.length!=3 || h.session!=5 || h.type!=Video))return 2;
                buf.remove(0,Header::size+h.length);++n;
            }
        }
        if(n!=3 || !buf.isEmpty())return 3;
    }
    for(int pos:{0,5,7,8,27}){
        auto bad=a;bad[pos]=char(255);
        if(!rejected([&]{Header h(bad,1);}))return 4;
    }
    if(!rejected([&]{Header h(a,2);}) || !rejected([&]{Header h(a.chopped(1),1);}))return 5;
    std::cout<<"PASS loopback / split / joined / version / type / size / duplicate / truncated";
}
