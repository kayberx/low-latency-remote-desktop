#pragma once
#include <QByteArray>
#include <QString>
#include <QDataStream>
#include <QIODevice>
#include <memory>
#include <atomic>
#include <cstdint>
#include <stdexcept>
namespace net {
using U=quint64;
enum Type : quint16 {Hello=1,Wait,Allow,Deny,Bind,Heartbeat,State,Video,Request,Input,Release,End};
struct Message {
    Type type;
    U session=0;
    QByteArray bytes;
};
template<typename... Args> QByteArray pack(Args... fields){
    QByteArray b;QDataStream ds(&b,QIODevice::WriteOnly);
    (ds << ... << fields);
    return b;
}
template<typename... Args> void unpack(const QByteArray& b,Args&... fields){
    QDataStream ds(b);
    (ds >> ... >> fields);
    if(ds.status()!=QDataStream::Ok || !ds.atEnd())throw std::runtime_error("bad payload");
}
struct Header {
    Type type;
    quint32 length;
    U session;
    static constexpr int size=28;
    Header(const QByteArray&,U expected);
};
QByteArray format(Message,U seq);
void local(const QString&);
U randomId();
struct Channel {
    struct Impl;
    std::unique_ptr<Impl> p;
    Channel(QString keys,bool server,int port,std::atomic_bool& stop);
    ~Channel();
    void send(const Message&,int kbps=0);
    Message receive();
    bool ready(int timeoutMs);
    void replace(Channel& next){p.swap(next.p);}
};
}


