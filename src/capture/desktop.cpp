#include "desktop.h"
#include <dwmapi.h>
#include <QDir>

HWND findStage(){
    HWND h=FindWindowW(nullptr,sceneName);
    if(!h) return nullptr;
    DWORD pid=0;
    GetWindowThreadProcessId(h,&pid);
    HANDLE process=OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION,FALSE,pid);
    if(!process) return nullptr;
    wchar_t path[32768]; DWORD n=std::size(path);
    bool ok=QueryFullProcessImageNameW(process,0,path,&n);
    CloseHandle(process);
    auto expected=QCoreApplication::applicationDirPath()+"/test_scene.exe";
    return ok && !QDir::fromNativeSeparators(QString::fromWCharArray(path,n)).compare(expected,Qt::CaseInsensitive)?h:nullptr;
}
bool accessible(HWND h,RECT& r){
    if(!h || !IsWindowVisible(h) || IsIconic(h) || !GetClientRect(h,&r)) return false;
    HDESK desktop=OpenInputDesktop(0,FALSE,DESKTOP_READOBJECTS);
    if(!desktop) return false;
    wchar_t title[128]{}; DWORD len=0;
    bool normal=GetUserObjectInformationW(desktop,UOI_NAME,title,sizeof(title),&len) && !_wcsicmp(title,L"Default");
    CloseDesktop(desktop);
    if(!normal) return false;
    DWORD hidden=0;
    if(FAILED(DwmGetWindowAttribute(h,DWMWA_CLOAKED,&hidden,sizeof hidden)) || hidden) return false;
    MapWindowPoints(h,nullptr,reinterpret_cast<POINT*>(&r),2);
    if(r.right-r.left<64 || r.bottom-r.top<64) return false;
    for(HWND z=GetWindow(h,GW_HWNDPREV);z;z=GetWindow(z,GW_HWNDPREV)){
        if(!IsWindowVisible(z) || IsIconic(z)) continue;
        if(SUCCEEDED(DwmGetWindowAttribute(z,DWMWA_CLOAKED,&hidden,sizeof hidden)) && hidden) continue;
        RECT box{},hit{};
        if(!GetWindowRect(z,&box) || IntersectRect(&hit,&box,&r)) return false;
    }
    return true;
}
QImage Pool::acquire(QSize s,bool reuse){
    if(reuse) for(auto& slot:buffers){
        if(!slot || slot.use_count()==1){
            auto bytes=size_t(s.width())*s.height()*4;
            if(!slot || slot->size()!=bytes){slot=std::make_shared<std::vector<uchar>>(bytes);++allocations;}
            return QImage(slot->data(),s.width(),s.height(),QImage::Format_RGB32,
                          [](void* p){delete static_cast<Bytes*>(p);},new Bytes(slot));
        }
    }
    ++allocations;
    return QImage(s,QImage::Format_RGB32);
}
void Desktop::reset(){
    staging.Reset(); dup.Reset(); ctx.Reset(); device.Reset(); textureSize={};
}
bool Desktop::open(){
    reset();
    for(auto& o:outputs()){
        if(name!=QString::fromWCharArray(o.desc.DeviceName)) continue;
        bounds=o.desc.DesktopCoordinates;
        ComPtr<IDXGIOutput1> output;
        if(FAILED(status=o.screen.As(&output)) ||
           FAILED(status=D3D11CreateDevice(o.gpu.Get(),D3D_DRIVER_TYPE_UNKNOWN,nullptr,
            D3D11_CREATE_DEVICE_BGRA_SUPPORT,nullptr,0,D3D11_SDK_VERSION,&device,nullptr,&ctx)) ||
           FAILED(status=output->DuplicateOutput(device.Get(),&dup))) return false;
        dup->GetDesc(&desc); ++builds;
        return true;
    }
    return false;
}
namespace {
struct Lease {
    IDXGIOutputDuplication* dup;
    ~Lease(){dup->ReleaseFrame();}
};
struct Mapping {
    ID3D11DeviceContext* ctx;
    ID3D11Texture2D* texture;
    ~Mapping(){ctx->Unmap(texture,0);}
};
void cursor(QImage& img,const RECT& r,int& count){
    CURSORINFO c{sizeof(c)};
    if(!GetCursorInfo(&c) || !(c.flags&CURSOR_SHOWING) || !PtInRect(&r,c.ptScreenPos)) return;
    ICONINFO icon{};
    if(!GetIconInfo(c.hCursor,&icon)) return;
    BITMAPINFO bi{};
    bi.bmiHeader={sizeof(BITMAPINFOHEADER),img.width(),-img.height(),1,32,BI_RGB};
    void* data=nullptr;
    auto dc=CreateCompatibleDC(nullptr);
    auto bitmap=CreateDIBSection(dc,&bi,DIB_RGB_COLORS,&data,nullptr,0);
    if(dc && bitmap){
        auto old=SelectObject(dc,bitmap);
        memcpy(data,img.bits(),img.sizeInBytes());
        if(DrawIconEx(dc,c.ptScreenPos.x-r.left-icon.xHotspot,c.ptScreenPos.y-r.top-icon.yHotspot,
                      c.hCursor,0,0,0,nullptr,DI_NORMAL)){
            GdiFlush(); memcpy(img.bits(),data,img.sizeInBytes()); ++count;
        }
        SelectObject(dc,old);
    }
    DeleteObject(bitmap); DeleteDC(dc); DeleteObject(icon.hbmColor); DeleteObject(icon.hbmMask);
}
}
QImage Desktop::grab(HWND h,Id& stamp){
    RECT r{},check{};
    if(!accessible(h,r)){++denied;return {};}
    if(!dup && !open()) return {};
    int x=r.left-bounds.left,y=r.top-bounds.top,w=r.right-r.left,hgt=r.bottom-r.top;
    int W=bounds.right-bounds.left,H=bounds.bottom-bounds.top;
    if(x<0 || y<0 || x+w>W || y+hgt>H){++denied;return {};}
    DXGI_OUTDUPL_FRAME_INFO info{};
    ComPtr<IDXGIResource> resource;
    status=dup->AcquireNextFrame(16,&info,&resource);
    if(status==DXGI_ERROR_WAIT_TIMEOUT) return {};
    if(FAILED(status)){ reset();return {}; }
    stamp=nowUs();
    QImage result;
    {
        Lease lease{dup.Get()};
        ComPtr<ID3D11Texture2D> src;
        if(FAILED(resource.As(&src))) return {};
        int rotation=0;
        switch(desc.Rotation){
        case DXGI_MODE_ROTATION_ROTATE90: rotation=90;break;
        case DXGI_MODE_ROTATION_ROTATE180: rotation=180;break;
        case DXGI_MODE_ROTATION_ROTATE270: rotation=270;break;
        }
        QRect box(x,y,w,hgt);
        if(rotation==90) box={y,W-x-w,hgt,w};
        if(rotation==180) box={W-x-w,H-y-hgt,w,hgt};
        if(rotation==270) box={H-y-hgt,x,hgt,w};
        D3D11_TEXTURE2D_DESC t{}; src->GetDesc(&t);
        if(box.right()>=int(t.Width) || box.bottom()>=int(t.Height) || t.Format!=DXGI_FORMAT_B8G8R8A8_UNORM) return {};
        if(textureSize!=box.size()){
            staging.Reset();
            t.Width=box.width();t.Height=box.height();
            t.Usage=D3D11_USAGE_STAGING;t.BindFlags=t.MiscFlags=0;t.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            textureSize={};
            if(FAILED(status=device->CreateTexture2D(&t,nullptr,&staging))) return {};
            textureSize=box.size();++textures;
        }
        D3D11_BOX region{UINT(box.x()),UINT(box.y()),0,UINT(box.right()+1),UINT(box.bottom()+1),1};
        ctx->CopySubresourceRegion(staging.Get(),0,0,0,0,src.Get(),0,&region);
        D3D11_MAPPED_SUBRESOURCE map{};
        if(FAILED(status=ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&map))) return {};
        Mapping unmap{ctx.Get(),staging.Get()};
        result=pool.acquire(textureSize);
        auto dst=result.bits();
        for(int i=0;i<textureSize.height();++i)
            memcpy(dst+i*result.bytesPerLine(),static_cast<uchar*>(map.pData)+i*map.RowPitch,textureSize.width()*4);
        if(rotation) result=result.transformed(QTransform().rotate(rotation));
    }
    if(!accessible(h,check) || !EqualRect(&r,&check)){++denied;return {};}
    // Never forward a stale crop from before the target was painted.
    if((result.pixel(3,3)&0xffffff)!=0x101c32 || (result.pixel(w-4,3)&0xffffff)!=0x101c32) return {};
    cursor(result,r,cursors);
    return result;
}

