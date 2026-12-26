"""Build a silent demo from test_scene's own model frames and the UI test action log."""
from pathlib import Path
import subprocess, sys, csv
root=Path(__file__).resolve().parents[1]
folder=Path(sys.argv[1] if len(sys.argv)>1 else 'build/accept2')
frames=len(list((folder/'demo-frames').glob('*.png')))
events=[(0,'测试窗口')]
with (folder/'actions.csv').open(encoding='utf-8-sig') as f:
    for n,title in csv.reader(f):events.append((int(n),title))
duration=frames/10
labels=['测试窗口','选取测试区域','开启共享','等待观看确认','拒绝观看','再次开启共享','重新连接','批准只读观看','申请控制','拒绝控制','再次申请控制','批准控制','点击变色','拖动与滚动','收回控制','停止共享','重新选屏','再次开启共享','等待重新确认','批准只读观看','断开连接']
notes=['只录制测试场景','保留窗口客户区','本机回环监听','批准前没有视频','本次连接结束','等待新连接','观看需要本地确认','此时不能操作','控制单独授权','保持只读','等待被控端批准','仅操作左侧场景','事件编号变为 1','事件编号变为 2','恢复只读观看','会话失效','选择测试窗口所在屏幕','旧权限不会继承','重新申请观看','只读状态恢复','测试结束']
assert len(events)==len(labels)
ass=r"""[Script Info]
ScriptType: v4.00+
PlayResX: 1280
PlayResY: 720
[V4+ Styles]
Format: Name,Fontname,Fontsize,PrimaryColour,SecondaryColour,OutlineColour,BackColour,Bold,Italic,Underline,StrikeOut,ScaleX,ScaleY,Spacing,Angle,BorderStyle,Outline,Shadow,Alignment,MarginL,MarginR,MarginV,Encoding
Style: Main,Microsoft YaHei,34,&H00FFFFFF,&H00000000,&H00000000,&H00000000,0,0,0,0,100,100,0,0,1,0,0,7,0,0,0,1
[Events]
Format: Layer,Start,End,Style,Name,MarginL,MarginR,MarginV,Effect,Text
"""
def timestamp(t):
    return f'0:{int(t//60):02}:{t%60:05.2f}'
def show(a,b,x,y,text,size=30,color='FFFFFF'):
    global ass
    ass+=f'Dialogue: 0,{timestamp(a)},{timestamp(b)},Main,,0,0,0,,{{\\pos({x},{y})\\fs{size}\\c&H{color}&}}{text}\n'
mint='B8DB50'
show(0,duration,58,40,'LoopDesk     /     单机回环演示',40)
show(0,duration,877,53,'127.0.0.1     ·     TLS 1.3',24,mint)
show(0,duration,58,642,'专用测试场景  ·  授权步骤来自本次界面测试记录  ·  不含个人桌面',23,'D4B69E')
for i,(n,_) in enumerate(events):
    a=n/10;b=events[i+1][0]/10 if i+1<len(events) else duration
    show(a,b,883,222,f'{i+1:02}   /   {len(events):02}',26,mint)
    show(a,b,883,286,labels[i],38)
    show(a,b,883,356,notes[i],25,'E9CFB5')
    show(a,b,883,467,'━'*min(i+1,21),13,mint)
# Append a 10x replay of measured one-second bins, using only numeric logs.
with (root/'evidence/final/fresh/host.csv').open() as f:
    times={int(r['id']):int(r['capture']) for r in csv.DictReader(f)}
with (root/'evidence/final/fresh/view.csv').open() as f:
    trace=[((int(r['id'])-91)//30,(int(r['paint'])-times[int(r['id'])])/1000) for r in csv.DictReader(f) if 90<int(r['id'])<=2790]
show(duration,duration+9,58,40,'LoopDesk     /     视频通道限速与恢复',40)
show(duration,duration+9,58,642,'单机回环  ·  合成滚动场景  ·  实测数据按 10 倍速回放  ·  每秒画面延迟 P95',23,'D4B69E')
for i in range(90):
    a=duration+i/10
    data=sorted(v for k,v in trace if k==i)
    p95=data[int(.95*len(data)-.000001)]
    stage=['正常发送','限速至 3 Mbps','解除限速'][i//30]
    color='8091FF' if i//30==1 else mint
    show(a,a+.1,60,194,stage,42,color)
    show(a,a+.1,60,307,f'{p95:.0f} ms',86)
    show(a,a+.1,64,463,f'{i+1} s   /   90 s',27)
    x=430+i*8;y=520-int(min(p95,1000)*.32)
    ass+=f'Dialogue: 0,{timestamp(a)},{timestamp(duration+9)},Main,,0,0,0,,{{\\an7\\pos({x},{y})\\p1\\c&H{color}&}}m 0 0 l 6 0 6 {520-y} 0 {520-y}\n'
(folder/'demo.ass').write_text(ass,encoding='utf-8-sig')
subprocess.run(['ffmpeg','-nostdin','-hide_banner','-loglevel','error','-y','-framerate','10','-i','demo-frames/%04d.png',
    '-vf','scale=784:504,pad=1280:720:58:116:color=0x071323,tpad=stop_duration=9:color=0x071323,ass=demo.ass,format=yuv420p',
    '-an','-c:v','libx264','-crf','16','-movflags','+faststart',str(root/'docs'/'LoopDesk.mp4')],cwd=folder,check=True)

