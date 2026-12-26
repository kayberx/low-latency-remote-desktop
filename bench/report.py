"""Aggregate QPC timestamps for the local synthetic two-process experiment."""
from pathlib import Path
from statistics import mean
from math import ceil
import csv
import sys

root = Path(__file__).resolve().parents[1]
base = root / (sys.argv[1] if len(sys.argv)>1 else 'evidence/final')
dest = root / 'docs'
dest.mkdir(exist_ok=True)
rows, resources, details, recoveries = [], [], [], []
curves = {}
def read(folder, name):
    with (folder/(name+'.csv')).open(encoding='utf-8-sig') as f:
        return [{k:(v if k=='scene' else float(v)) for k,v in r.items()} for r in csv.DictReader(f)]
def pct(values, p=.95):
    return sorted(values)[ceil(p*len(values))-1] if values else None
def pair(values):
    return '/'.join(f'{pct(values,p):.2f}' for p in (.5,.95)) if values else '—'
def load(folder):
    host=read(folder,'host')
    view=read(folder,'view')
    stats=read(folder,'load')
    clicks=read(folder,'clicks')
    assert all(a['id']<b['id'] for data in (host,view) for a,b in zip(data,data[1:])),folder
    by_id={r['id']:r for r in host}
    for r in view:
        assert r['id'] in by_id
        r.update(by_id[r['id']])
        r['age']=(r['paint']-r['capture'])/1000
    for r in clicks:
        hit=next((v for v in view if v['event']==r['event'] and v['capture']>=r['sent']),None)
        if hit:r['latency']=(hit['paint']-r['sent'])/1000
    start=host[0]['capture']+3000000
    def part(label,offset,seconds):
        lo,hi=offset*30+90,(offset+seconds)*30+90
        sent=[r for r in host if lo<r['id']<=hi]
        shown=[r for r in view if lo<r['id']<=hi]
        monitor=[r for r in stats if offset<=(r['us']-start)/1e6<offset+seconds]
        events=[r for r in clicks if offset<=(r['sent']-start)/1e6<offset+seconds]
        response=[r['latency'] for r in events if 'latency' in r]
        assert sent and shown and monitor and min(r['age'] for r in shown)>=0
        fps=len(shown)/seconds
        effective=1/seconds if label.startswith('still') else fps
        rows.append([label,seconds,f'{fps:.2f}',f'{effective:.2f}',f"{sum(r['bytes'] for r in sent)*8/seconds/1e6:.3f}",
            pair([r['age'] for r in shown]),pair(response),f'{len(events)-len(response)}/{len(events)}',
            seconds*30-len(sent),len(sent)-len(shown),int(max(r['queue'] for r in sent)),int(shown[-1]['peak'])])
        def resource(field,kind):

            out=[]
            for who in ('host','viewer','total'):
                key=who+'_'+field
                if field=='rss' and who=='total':key='total_used'
                vals=[r[key] for r in monitor if r[key]>=0]
                out.append(f'{kind(vals)/(1048576 if field=="rss" else 1):.2f}' if vals else 'n/a')
            return '/'.join(out)
        resources.append([label,resource('cpu',mean),resource('gpu',mean),resource('rss',max),len(monitor)])
        def stage(a,b):
            return pair([(r[b]-r[a])/1000 for r in shown])
        details.append([label]+[stage(a,b) for a,b in [('capture','queued'),('queued','convert'),('convert','encode'),
            ('encode','send'),('send','sent'),('send','receive'),('receive','decode'),('decode','paint')]])
        return shown
    name=folder.name
    if name=='matrix':
        assert view[-1]['id']>=27090 and len(clicks)>=50
        sample=[r for r in view if 90<r['id']<=27090]
        gaps=[(b['paint']-a['paint'])/1000 for a,b in zip(sample,sample[1:])]
        frames=[0]*900
        for v in sample:frames[(int(v['id'])-91)//30]+=1
        print('min frames per source second',min(frames),'max paint gap ms',max(gaps))
        assert min(frames)>0 and max(gaps)<1000
        assert all('latency' in r for r in clicks)
        for i in range(9):part(['still','drag','scroll'][i//3]+str(i%3+1),i*60,60)
        part('scroll',360,180)
        part('click',540,60)
        part('15min',0,900)
        print('continuous', (view[-1]['paint']-host[0]['capture'])/1e6,'s',len(view),'paints',len(clicks),'clicks')
    elif name in ['fresh','long']:
        assert view[-1]['id']>=2790
        normal=part(name+'-normal',0,30)
        part(name+'-3M',30,30)
        restored=part(name+'-restore',60,30)
        threshold=pct([r['age'] for r in normal])
        # 10 successive paints inside that run's normal P95, timestamp of first qualifying paint.
        point=next((r for i,r in enumerate(restored[:-9]) if all(v['age']<=threshold for v in restored[i:i+10])),None)
        delay=(point['paint']-start)/1e6-60 if point else None
        recoveries.append([name,f'{threshold:.2f}',f'{delay:.3f}' if point else '未恢复',
           int(host[-1]['maxq']),int(host[-1]['dropped']),int(view[-1]['skipped'])])
    else:
        assert view[-1]['id']>=990
        part(name,0,30)
    if name in ['long','fresh','fifo','latest']:
        curves[name]=[((r['paint']-start)/1e6,r['age'],r['queue'],r['id']) for r in view if r['id']>90]
    print(name,'allocations',int(host[-1]['alloc']),'frames',len(host),'skips',int(view[-1]['skipped']))
    with (folder/'events.csv').open('w',newline='') as f:
        w=csv.writer(f);w.writerow(['event','sent','click_ms'])
        for event in clicks:w.writerow([int(event['event']),int(event['sent']),event.get('latency','miss')])

def table(headers,items):
    def line(xs):return '| '+' | '.join(map(str,xs))+' |'
    return '\n'.join([line(headers.split()),line(['---']*len(headers.split()))]+list(map(line,items)))+'\n'

def svg(filename,title,labels,field,seconds):
    lines=['<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 1060 330">',
        '<rect width="1060" height="330" fill="#f6f9fc"/>',
        '<g font-family="Segoe UI, sans-serif" font-size="14" fill="#21374b">',
        f'<text x="64" y="30" font-size="19">{title}</text>']
    if seconds==90:lines.append('<rect x="384" y="54" width="320" height="224" fill="#fbe6d3"/>')
    yMax=max(1,ceil(max(pt[field] for label in labels for pt in curves[label])/4)*4)
    for i in range(5):
        y=278-i*56
        lines.append(f'<text x="55" y="{y+5}" text-anchor="end">{int(yMax*i/4)}</text><path d="M64 {y}h960" stroke="#d2dbe4"/>')
    for i in range(7):
        lines.append(f'<text x="{64+i*160}" y="305" text-anchor="middle">{seconds*i//6}s</text>')
    for i,label in enumerate(labels):
        color=['#ba481e','#087383'][i]
        coords=' '.join(f'{64+960*pt[0]/seconds:.1f},{278-224*pt[field]/yMax:.1f}' for pt in curves[label])
        lines.append(f'<text x="{780+125*i}" y="30" fill="{color}">{label}</text><polyline fill="none" stroke="{color}" stroke-width="1.3" points="{coords}"/>')
    (dest/filename).write_text(''.join(lines+['</g></svg>']),encoding='utf8')

for mode in ('matrix','allocate','pool','long','fresh','fifo','latest','soft','qsv'):load(base/mode)
for filename,title,labels,field,seconds in [
    ('age.svg','Capture to paint (ms) · 3 Mbps from 30 to 60 s',['long','fresh'],1,90),
    ('queue.svg','Raw frames waiting after send · 3 Mbps from 30 to 60 s',['long','fresh'],2,90),
    ('render.svg','Frame age (ms) · 145 ms UI stall every second',['fifo','latest'],1,30),
    ('trace.svg','Frame sequence at paint',['fifo','latest'],3,30)]:
    svg(filename,title,labels,field,seconds)
out='''# 单机回环实测表

1080p，30 fps，目标 6 Mbps。时间为 QPC 软件口径，单位 ms，成对值为 P50/P95。首 3 秒预热单列在原始数据中。每行按源帧号划分窗口。静止源内容恒定，每个窗口只计一个独特画面。其他场景使用不同帧号和移动图案。丢帧按源帧数减发送数、发送数减显示数分开统计。每段的显示队列峰值是至该段结束的历史峰值。码率为 H.264 净载荷。

'''
out+=table('场景 秒 提交fps 不同画面/s Mbps 画面ms 操作ms 失败/点击 编前丢 显示跳过 队列采样峰值 待显示峰值',rows)
out+='\n## 两端及整机\n\n每组依次为被控端、控制端和整机。CPU 按总逻辑处理能力归一化。GPU 取 PDH 同一物理引擎的进程计数之和，再取最忙引擎，0 表示未见该进程引擎活动，n/a 表示采样失败。内存为进程工作集与整机已用物理内存峰值。每秒约一次。\n\n'
out+=table('场景 CPU均值% GPU均值% 内存峰值MiB 样本',resources)
out+='\n## 逐段耗时\n\n源到出队包括合成绘制。发送调用与发送到接收有时间重叠，不能相加。解码含等待。\n\n'
out+=table('场景 源到出队 转换 编码 等发送 发送调用 发送到接收 解码 到提交',details)
out+='\n## 限速与恢复\n\n恢复时间以解除限速到连续 10 帧回到本组正常 P95 内的第一帧为准。峰值和丢帧取全程计数，含预热。\n\n'
out+=table('场景 正常P95 恢复秒 队列峰值 编前丢弃 最新帧替换',recoveries)
out+='\n![画面延迟](age.svg)\n\n![队列](queue.svg)\n\n![渲染](render.svg)\n\n![帧号](trace.svg)\n'
(dest/'实测表.md').write_text(out,encoding='utf8')
print(out.split('## 两端')[0])



