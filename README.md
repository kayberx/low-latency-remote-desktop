# LoopDesk · 低延迟远程桌面实验

在 Windows x64 上用两个进程模拟远程桌面。DXGI 采集专用测试窗口，FFmpeg 编解码 H.264，Asio 通过两条 TLS 连接传输视频与控制消息，Qt 显示画面。只监听和连接 127.0.0.1，观看和控制分别授权，操作只作用于测试场景。

**单机回环测试**　1080p、30 fps、6 Mbps 合成滚动场景中，平均每秒提交 29.96 个不同画面。60 次点击全部匹配，操作到 Qt 离屏绘制提交的延迟 P95 为 88.95 ms。可见窗口长时间测试曾出现停绘，尚未定位原因。详见[性能报告](docs/性能报告.md)和[分组数据](docs/实测表.md)。

## 编译和测试

在 MSVC x64 开发者 PowerShell 中使用 CMake 3.25+ 和 Ninja。先安装下列版本的依赖，设置 CPP_AV_ROOT 指向含 Library 的 conda 环境，FFMPEG_ROOT 指向 FFmpeg 共享版根目录。在仓库根目录执行以下命令。

~~~powershell
$lib = "$env:CPP_AV_ROOT\Library"
$env:Qt6_DIR = "$lib\lib\cmake\Qt6"
$env:QT_PLUGIN_PATH = "$lib\lib\qt6\plugins"
$env:CMAKE_PREFIX_PATH = "$env:FFMPEG_ROOT;$lib"
$env:Path = "$env:FFMPEG_ROOT\bin;$lib\bin;$lib\lib\qt6\bin;$env:Path"
.\build.ps1
.\build\release\host.exe --probe
~~~

MSVC 19.44 x64，C++20，动态 CRT，Ninja，Qt 6.12.1，OpenSSL 3.6.5，Asio 1.39，FFmpeg 9.1 共享版。FFmpeg 的 include、lib、bin 必须来自同一 FFMPEG_ROOT。--probe 列出活动输出、注册编码器、库版本和实际 DLL 路径。编码器能否运行另由实际编码测试确认。

## 本地采集复验

~~~powershell
.\build\release\test_scene.exe --preview-test 600 > evidence\preview600.csv
python bench\preview.py
~~~

仅测试模式把测试窗置顶。保留空白区域，勿锁屏或最小化。前几秒包含静止、尺寸变更、遮挡和重建，随后循环拖窗和滚动。窗口遮挡时保留上一张安全预览。采集后只把客户区复制到 staging 纹理，映射期间复制到独立缓冲区，之后才释放 DXGI 帧。鼠标使用 Windows 当前光标及热点绘制。资源表按秒记录，最后一行 -1 是释放采集对象后的读数。单独的 `test_scene.exe --mode-test` 会临时改变显示器分辨率并恢复，须在可接受闪屏和窗口位置变化时手动运行。

本地打包后，在解压目录运行 `.\start.ps1`，按[使用说明](docs/单机使用.md)开启共享并授权。仅供本机测试。FFmpeg 构建声明 GPL v3+，分发前需复核 GPL、Qt 及所有传递依赖的许可、源码和通知义务。


## 测试与打包

PowerShell 在项目目录运行。私钥和测试数据均在本机，发布脚本只拷贝程序、运行库、平台插件、启动配置和说明。打包和验收目录必须使用未占用的新名字。

~~~powershell
.\build.ps1
.\package.ps1 -Name repeat-x64
.\tests\clean.ps1 -Name repeat-x64 -Folder repeat-demo
# python bench/demo.py build/repeat-demo
~~~

clean.ps1 在当前进程清除开发依赖环境变量，建议用独立 PowerShell 运行。它会启动三个程序，只调用本项目的界面控件，在新目录生成本地密钥与测试图像。生成视频前需先运行性能测试，将结果保存至 evidence/final 供 demo.py 读取。正式程序默认不录制。显式 test_scene --record-demo 只重绘测试模型，最长 90 秒，不录桌面或键入字符。控制端和被控端读工作目录下的 private，首次在源码目录手动联调需先执行 .\certs.ps1。

性能复测用另一个终端，预先在项目目录生成当前用户的证书。

~~~powershell
.\bench\run.ps1 -Out evidence/repeat
python bench/report.py evidence/repeat
~~~

bench/run.ps1 仅运行合成场景，自动批准仅存在于测试程序。每次执行 report.py 会更新 docs 中的统计表与曲线。视频和控制使用独立的 TLS 1.3 连接。证书、一次性绑定令牌、会话号、配置号和控制授权版本分别校验。只有 test_scene 的客户区参与实时演示，目标失效停止会话，遮挡时暂停。应用没有全局输入接口。演示压测与真实采集结果分开记录。
