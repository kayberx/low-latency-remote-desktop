#include "h264.h"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/opt.h>
#include <libswscale/swscale.h>
}
namespace {
void require(int rc){
    if(rc<0){
        char message[AV_ERROR_MAX_STRING_SIZE];
        av_strerror(rc,message,sizeof message);
        throw std::runtime_error(message);
    }
}
}
struct Codec::State {
    AVCodecContext* context=nullptr;
    AVFrame* frame=av_frame_alloc();
    AVPacket* packet=av_packet_alloc();
    SwsContext* convert=nullptr;
    ~State(){
        sws_freeContext(convert);av_packet_free(&packet);av_frame_free(&frame);
        avcodec_free_context(&context);
    }
};
Codec::~Codec()=default;
Codec::Codec(QSize size,bool hardware,int rate):s(std::make_unique<State>()){
    av_log_set_level(AV_LOG_ERROR);
    bool encode=size.isValid();
    auto codec=encode?avcodec_find_encoder_by_name(hardware?"h264_qsv":"libx264"):avcodec_find_decoder(AV_CODEC_ID_H264);
    if(!codec) throw std::runtime_error("H.264 unavailable");
    auto c=s->context=avcodec_alloc_context3(codec);
    auto f=s->frame;
    if(!c || !f || !s->packet) throw std::bad_alloc();
    c->thread_count=4;c->thread_type=FF_THREAD_SLICE;
    c->flags|=AV_CODEC_FLAG_LOW_DELAY;
    c->max_pixels=4096*2304;
    if(encode){
        c->width=f->width=size.width();c->height=f->height=size.height();
        c->pix_fmt=AV_PIX_FMT_NV12;f->format=c->pix_fmt;
        c->time_base={1,30};c->framerate={30,1};c->gop_size=60;c->max_b_frames=0;
        c->bit_rate=rate;c->rc_max_rate=rate;c->rc_buffer_size=rate/2;
        auto set=[&](const char* key,const char* value){require(av_opt_set(c->priv_data,key,value,0));};
        if(hardware){set("async_depth","1");set("preset","veryfast");set("look_ahead","0");}
        else{set("preset","ultrafast");set("tune","zerolatency");set("x264-params","repeat-headers=1:scenecut=0");}
        set(hardware?"forced_idr":"forced-idr","1");
        require(av_frame_get_buffer(f,32));
        s->convert=sws_getContext(f->width,f->height,AV_PIX_FMT_BGRA,f->width,f->height,c->pix_fmt,SWS_FAST_BILINEAR,nullptr,nullptr,nullptr);
        if(!s->convert) throw std::runtime_error("NV12 converter");
    }
    require(avcodec_open2(c,codec,nullptr));
}
Encoded Codec::compress(const QImage& image,Id frame,bool force){
    auto f=s->frame;auto p=s->packet;
    if(image.size()!=QSize(f->width,f->height) || image.format()!=QImage::Format_RGB32)
        throw std::runtime_error("invalid BGRA source");
    require(av_frame_make_writable(f));
    const uint8_t* src[]={image.constBits(),nullptr,nullptr,nullptr};
    int stride[]={int(image.bytesPerLine()),0,0,0};
    require(sws_scale(s->convert,src,stride,0,f->height,f->data,f->linesize));
    Encoded out;
    out.converted=nowUs();
    f->pts=frame;f->pict_type=force?AV_PICTURE_TYPE_I:AV_PICTURE_TYPE_NONE;
    require(avcodec_send_frame(s->context,f));
    av_packet_unref(p);
    require(avcodec_receive_packet(s->context,p));
    if(p->pts!=int64_t(frame)) throw std::runtime_error("frame order");
    out.data=QByteArray(reinterpret_cast<char*>(p->data),p->size);
    out.key=(p->flags&AV_PKT_FLAG_KEY)!=0;out.encoded=nowUs();
    return out;
}
QImage Codec::decode(const QByteArray& bytes,QSize size){
    auto p=s->packet;auto f=s->frame;
    av_packet_unref(p);av_frame_unref(f);
    require(av_new_packet(p,int(bytes.size())));
    memcpy(p->data,bytes.constData(),bytes.size());
    require(avcodec_send_packet(s->context,p));
    require(avcodec_receive_frame(s->context,f));
    if(size!=QSize(f->width,f->height))throw std::runtime_error("frame dimensions");
    s->convert=sws_getCachedContext(s->convert,f->width,f->height,AVPixelFormat(f->format),
        f->width,f->height,AV_PIX_FMT_BGRA,SWS_FAST_BILINEAR,nullptr,nullptr,nullptr);
    if(!s->convert)throw std::runtime_error("BGRA converter");
    QImage img(size,QImage::Format_RGB32);
    uint8_t* dst[]={img.bits(),nullptr,nullptr,nullptr};int stride[]={int(img.bytesPerLine()),0,0,0};
    require(sws_scale(s->convert,f->data,f->linesize,0,f->height,dst,stride));
    return img;
}

