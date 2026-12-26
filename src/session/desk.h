#pragma once
#include "capture/desktop.h"
#include "input.h"
#include "transport/wire.h"
#include <deque>
#include <mutex>
#include <thread>
#include <functional>
#include <QLabel>
#include <QDir>

enum class Phase { Idle,Listening,Pending,Watching,Asked,Control,Closed };
struct Frame {
    net::U id=0, config=0, capture=0, queued=0, convert=0, encode=0, send=0,
        receive=0, decode=0, event=0;
    QSize size;
    QImage image;
    QByteArray payload;
    bool key=false;
};
struct Options {
    QString keys="private", display;
    HWND target=nullptr;
    int capacity=2;
    bool hardware=false,reuse=true,latest=true;
    // Test fixtures supply only generated pixels.
    std::function<QImage(Id,Id&,Pool&)> synthetic;
    std::function<int()> limit;
    std::function<void(const Frame&,int,int,int,Id)> sent;
    std::function<void(const Frame&,int,int,Id)> painted;
    std::function<void(const InputEvent&)> deliver;
    std::function<void(Id,Id)> clicked;
    int timeoutMs=30000;
    Id stallUs=750000;
};
class Desk {
    std::jthread worker;
    mutable std::mutex mutex;
    std::deque<Frame> decoded;
    QString message;
    std::mutex auth;
    Gate gate;
    QSize activeSize;
    std::deque<InputEvent> events;
    std::atomic<Id> grant=0;
    std::atomic_bool requested=false;
    void deliver(InputEvent);
    void run();
    void source(net::Channel&,net::U);
    void sink(net::Channel&,net::U);
    void launchVideo(net::U);
    void fail(const char*);
public:
    Options opt;
    std::atomic<Phase> phase=Phase::Idle;
    std::atomic_bool stop=false,approve=false,reject=false,paused=false;
    std::atomic_int skipped=0,peak=0,restarts=0;
    std::atomic<net::U> session=0,config=0;
    bool host;
    Desk(bool server,Options opts):opt(std::move(opts)),host(server){}
    ~Desk(){stop=true;if(worker.joinable())worker.join();}
    void start();
    void request(){if(phase==Phase::Watching)requested=true;}
    void allowControl();
    void revoke();
    void enqueue(InputEvent);
    void shutdown(){stop=true;if(host)revoke();}
    QString status()const;
    bool take(Frame&);
};
class Screen : public QWidget {
public:
    Frame frame;
    Desk* desk=nullptr;
    Id submitted=0,click=0;
    void mousePressEvent(QMouseEvent*)override;
    void mouseMoveEvent(QMouseEvent*)override;
    void mouseReleaseEvent(QMouseEvent*)override;
    void wheelEvent(QWheelEvent*)override;
    void keyPressEvent(QKeyEvent*)override;
    void keyReleaseEvent(QKeyEvent*)override;
    void focusOutEvent(QFocusEvent*)override;
    void input(unsigned,QPoint={},int value=0);
    explicit Screen(QWidget* parent=nullptr):QWidget(parent){setMinimumSize(320,180);setFocusPolicy(Qt::StrongFocus);}
    QRect area()const;
    void refresh();
    void paintEvent(QPaintEvent*)override;
};



