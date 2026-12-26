#pragma once
#include <QtWidgets/QApplication>
#include <QtWidgets/QWidget>
#include <QTimer>
#include <QPainter>
#include <QMouseEvent>
#include <QElapsedTimer>
#include <windows.h>
#include <wrl/client.h>
#include <dxgi1_2.h>
#include <vector>
#include <cstdint>
using Microsoft::WRL::ComPtr;
using Id = uint64_t;
inline Id nowUs(){
    static auto hz=[] { LARGE_INTEGER v; QueryPerformanceFrequency(&v); return v.QuadPart; }();
    LARGE_INTEGER v;
    QueryPerformanceCounter(&v);
    return v.QuadPart/hz*1000000 + (v.QuadPart%hz)*1000000/hz;
}
struct Output {
    ComPtr<IDXGIAdapter1> gpu;
    ComPtr<IDXGIOutput> screen;
    DXGI_OUTPUT_DESC desc{};
};
std::vector<Output> outputs();
int probe();
struct Scene {
    Id event=0, frame=0;
    QPoint point{120,180};
    int scroll=0;
    bool held=false, key=false;
    QString typed;
    void draw(QPainter&, QSize) const;
    void press(QPoint pos,Id id);
};
inline constexpr wchar_t sceneName[]=L"LoopDesk / Test Scene";
struct Stage : QWidget {
    Scene model;
    QTimer timer;
    Stage();
    bool nativeEvent(const QByteArray&,void*,qintptr*)override;
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent*) override;
    void mouseReleaseEvent(QMouseEvent*) override;
    void mouseMoveEvent(QMouseEvent*) override;
    void wheelEvent(QWheelEvent*) override;
};

