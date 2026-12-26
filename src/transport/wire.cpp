#include <asio.hpp>
#include <asio/ssl.hpp>
#include <openssl/rand.h>
#include "wire.h"
#include <QFile>
#include <QThread>
#include <chrono>
namespace net {
using namespace std::chrono_literals;
using TCP=asio::ip::tcp;
namespace tls=asio::ssl;
constexpr quint32 magic=0x4c44534b;
void local(const QString& addr){
    if(addr!="127.0.0.1") throw std::runtime_error("loopback only");
}
U randomId(){
    U id=0;
    if(RAND_bytes(reinterpret_cast<unsigned char*>(&id),sizeof(id))!=1 || !id)
        throw std::runtime_error("random unavailable");
    return id;
}
QByteArray format(Message m,U seq){
    return pack(magic,quint16(1),quint16(m.type),quint32(m.bytes.size()),m.session,seq)+m.bytes;
}
Header::Header(const QByteArray& b,U expected){
    quint32 mark;quint16 ver,t;U seq;
    unpack(b,mark,ver,t,length,session,seq);
    if(mark!=magic || ver!=1 || t<Hello || t>End || seq!=expected ||
       length>(t==Video?4u*1024*1024:1024u))throw std::runtime_error("invalid header");
    type=Type(t);
}
struct Channel::Impl {
    asio::io_context io;
    tls::context ctx{tls::context::tls};
    std::unique_ptr<tls::stream<TCP::socket>> stream;
    std::atomic_bool& stop;
    U tx=0,rx=0;
    explicit Impl(std::atomic_bool& flag):stop(flag){}
};
static std::string readFile(QString path){
    QFile f(path);
    if(!f.open(QIODevice::ReadOnly)) throw std::runtime_error("missing local certificates");
    return f.readAll().toStdString();
}
Channel::Channel(QString keys,bool server,int port,std::atomic_bool& stop):p(std::make_unique<Impl>(stop)){
    auto& ctx=p->ctx;
    SSL_CTX_set_min_proto_version(ctx.native_handle(),TLS1_3_VERSION);
    SSL_CTX_set_num_tickets(ctx.native_handle(),0);
    auto own=keys+(server?"/host":"/viewer");
    auto cert=readFile(own+".pem"), key=readFile(own+".key");
    auto peer=readFile(keys+(server?"/viewer.pem":"/host.pem"));
    ctx.use_certificate(asio::buffer(cert),tls::context::pem);
    ctx.use_private_key(asio::buffer(key),tls::context::pem);
    OPENSSL_cleanse(key.data(),key.size());
    ctx.add_certificate_authority(asio::buffer(peer));
    ctx.set_verify_mode(tls::verify_peer|tls::verify_fail_if_no_peer_cert);
    p->stream=std::make_unique<tls::stream<TCP::socket>>(p->io,ctx);
    auto& stream=*p->stream;
    auto& sock=stream.next_layer();
    TCP::endpoint ep(asio::ip::address_v4::loopback(),static_cast<unsigned short>(port));
    if(server){
        TCP::acceptor listener(p->io);
        listener.open(ep.protocol());
        listener.bind(ep);listener.listen(1);listener.non_blocking(true);
        auto deadline=std::chrono::steady_clock::now()+5s;
        while(!stop){
            asio::error_code ec;listener.accept(sock,ec);
            if(!ec)break;
            if(ec!=asio::error::would_block)throw asio::system_error(ec);
            if(port==47464 && std::chrono::steady_clock::now()>deadline)throw std::runtime_error("video timeout");
            std::this_thread::sleep_for(10ms);
        }
    }else{
        for(int i=0;i<3 && !stop;++i){
            asio::error_code ec;sock.connect(ep,ec);
            if(!ec)break;
            sock.close();
            if(i==2)throw asio::system_error(ec);
            std::this_thread::sleep_for(80ms);
        }
    }
    if(stop || sock.remote_endpoint().address()!=ep.address())throw std::runtime_error("stopped");
    sock.set_option(TCP::no_delay(true));
    sock.set_option(asio::socket_base::send_buffer_size(32768));
    DWORD ms=2500;
    for(auto opt:{SO_RCVTIMEO,SO_SNDTIMEO})
        if(setsockopt(sock.native_handle(),SOL_SOCKET,opt,(char*)&ms,sizeof(ms)))throw std::runtime_error("socket timeout option");
    auto ssl=stream.native_handle();
    if(X509_VERIFY_PARAM_set1_ip_asc(SSL_get0_param(ssl),"127.0.0.1")!=1)throw std::runtime_error("IP SAN");
    stream.handshake(server?tls::stream_base::server:tls::stream_base::client);
    if(SSL_get_verify_result(ssl)!=X509_V_OK || !SSL_get0_peer_certificate(ssl))
        throw std::runtime_error("untrusted peer");
}
Channel::~Channel()=default;

bool Channel::ready(int ms){
    if(SSL_pending(p->stream->native_handle())>0)return true;
    fd_set set; FD_ZERO(&set);
    FD_SET(p->stream->next_layer().native_handle(),&set);
    timeval timeout{ms/1000,(ms%1000)*1000};
    return select(0,&set,nullptr,nullptr,&timeout)!=0;
}
void Channel::send(const Message& m,int kbps){
    auto data=format(m,++p->tx);
    if(!kbps){asio::write(*p->stream,asio::buffer(data.constData(),data.size()));return;}
    auto start=std::chrono::steady_clock::now();
    for(qsizetype n=0;n<data.size();){
        if(p->stop)throw std::runtime_error("stopped");
        auto chunk=std::min<qsizetype>(4096,data.size()-n);
        asio::write(*p->stream,asio::buffer(data.constData()+n,chunk));n+=chunk;
        std::this_thread::sleep_until(start+std::chrono::microseconds(n*8000/kbps));
    }
}
Message Channel::receive(){
    QByteArray b(Header::size,Qt::Uninitialized);
    asio::read(*p->stream,asio::buffer(b.data(),b.size()));
    Header h(b,++p->rx);
    b.resize(h.length);
    if(h.length)asio::read(*p->stream,asio::buffer(b.data(),b.size()));
    return {h.type,h.session,b};
}
}

