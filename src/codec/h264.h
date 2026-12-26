#pragma once
#include "scene.h"
#include <memory>
struct Encoded {
    QByteArray data;
    bool key=false;
    Id converted=0,encoded=0;
};
class Codec {
    struct State;
    std::unique_ptr<State> s;
public:
    explicit Codec(QSize size={},bool hardware=false,int rate=6000000);
    ~Codec();
    Encoded compress(const QImage&,Id frame,bool force=false);
    QImage decode(const QByteArray&,QSize expected);
};
