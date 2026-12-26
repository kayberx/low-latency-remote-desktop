#pragma once
#include "scene.h"
#include <d3d11.h>
#include <array>
#include <atomic>

HWND findStage();
bool accessible(HWND, RECT& client);
struct Pool {
    using Bytes=std::shared_ptr<std::vector<uchar>>;
    std::array<Bytes,4> buffers;
    int allocations=0;
    QImage acquire(QSize s,bool reuse=true);
};
class Desktop {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<IDXGIOutputDuplication> dup;
    ComPtr<ID3D11Texture2D> staging;
    DXGI_OUTDUPL_DESC desc{};
    RECT bounds{};
    QString name;
    Pool pool;
    QSize textureSize;
    bool open();
public:
    explicit Desktop(QString display):name(display){}
    int builds=0, textures=0, denied=0, cursors=0;
    HRESULT status=S_OK;
    QImage grab(HWND,Id& stamp);
    void reset();
    int allocations()const{return pool.allocations;}
};

