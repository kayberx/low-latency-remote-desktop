"""Summarize one uninterrupted DXGI run. Never stores pixels."""
import csv
from pathlib import Path
from statistics import median

path = Path(__file__).resolve().parents[1] / 'evidence' / 'preview600.csv'
with path.open(encoding='utf-8-sig') as f:
    rows = list(csv.DictReader(f))
    for row in rows:
        for key in row:
            row[key] = int(row[key], 16 if key == 'hr' else 10)
assert rows[-1]['s'] == -1 and rows[-2]['s'] >= 600
stable = rows[13:-1]
assert rows[4]['frames'] == rows[3]['frames'] and rows[4]['blocked'] > 0
assert rows[2]['frames'] and rows[3]['textures'] >= 2
assert rows[-1]['handles'] < rows[-2]['handles']
assert all(r['devices'] == 1 and 1 <= r['textures'] <= 2 for r in stable)
print('seconds', rows[-2]['s'], 'frames', rows[-2]['frames'])
print('blocked during occlusion', rows[4]['blocked'], 'cursor draws', max(r['cursor'] for r in rows))
for field in ['rss','private','handles','gdi','user','textures','allocations']:
    values = [r[field] for r in stable]
    start, end = median(values[:60]), median(values[-60:])
    print(field, 'first/last minute median', start, end, 'peak', max(values), 'released', rows[-1][field])
    if field == 'handles':
        # Each DISPLAY topology can have different OS objects. Compare within stable segments.
        segments = [[]]
        for r in stable:
            if r['hr'] == 0x887a0026:
                if segments[-1]: segments.append([])
            else: segments[-1].append(r[field])
        print('handle ranges per topology',[(min(s),max(s)) for s in segments if s])
        for s in segments:
            if len(s)>60: assert median(s[-30:]) <= median(s[:30])+10
    else:
        assert end - start <= (4*1024*1024 if field in ('private','rss') else 5)
gaps = [r['s'] for prev,r in zip(stable,stable[1:]) if r['frames'] == prev['frames']]
print('seconds with no new frame after warmup',len(gaps),gaps[:20])
for i,r in enumerate(stable):
    if r['s'] in gaps:
        assert r['hr'] == 0x887a0026 and stable[i+1]['frames']>r['frames']
assert rows[-2]['frames'] > 600*20
print('PASS')

