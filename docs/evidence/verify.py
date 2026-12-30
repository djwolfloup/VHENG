"""Recompute all public medians and totals from the release CSVs using Python 3.10+."""
from pathlib import Path
from collections import defaultdict,Counter
import statistics,csv,sys,io
if not __debug__: raise RuntimeError('Run without -O')
root=Path(__file__).resolve().parent
def read(n):
 with (root/n).open(encoding='utf-8-sig',newline='') as f:return list(csv.DictReader(f))
def table(n,rows):
 f=io.StringIO(newline='')
 w=csv.DictWriter(f,fieldnames=rows[0],lineterminator='\n')
 w.writeheader();w.writerows(rows)
 if sys.argv[1:]==['--generate']:(root/n).write_bytes(f.getvalue().encode())
 else:assert (root/n).read_text(encoding='utf8')==f.getvalue(),n
inputs={x['name']:x for x in read('inputs.csv')}
assert len(inputs)==57
g=defaultdict(list)
for r in read('runs.csv'):
 n=r['name'];v=inputs[n]
 assert r['source']==r['restored']==v['source'] and all(r[k]==v[k] for k in ('format','frames','raw_bytes')),n
 assert int(r['bytes'])>0 and float(r['encode'])>0 and float(r['decode'])>0
 g[n,r['codec']].append(r)
print(Counter(c for n,c in g))
big=['TV2','TV3'];main=[n for n in inputs if n not in big];gray=[n for n in main if inputs[n]['format']=='gray16le'];color=[n for n in main if n not in gray];long=[n for n in color if int(inputs[n]['frames'])>=386]
assert (len(color),len(gray),len(long))==(48,7,7)
rc='VHENG RC8';fx='FFV1 Fast-32';xp='x264 placebo'
cols='bytes encode decode encode_cpu decode_cpu encode_cycles decode_cycles'.split()
summary=[];med={}
for n in sorted(inputs):
 for c in [rc,'VHENG RC7',fx]+(['JPEG XL 9'] if n in gray else ['x264 ultrafast',xp]):
  a=g[n,c];count=3 if c in ('VHENG RC7',fx) or n in big else 5
  if n=='TV3' and c==xp and len(a)==2:count=2
  assert len(a)==count and len({r['run'] for r in a})==count,(n,c,len(a))
  if c==rc:
   assert len({r['archive'] for r in a})==1 and all(r['tool']=='4c6af33b324340bfb2cc3ca75013db5abc032353dd4e2a0f0573c73ac3151dee' for r in a)
  m={k:statistics.median(float(r[k]) for r in a) if all(r[k] for r in a) else None for k in cols}
  med[n,c]=m
  summary.append(dict(name=n,format=inputs[n]['format'],codec=c,runs=count,**m))
table('summary.csv',summary)
table('long.csv',[r for r in summary if r['name'] in long and r['codec'] in [rc,fx,'x264 ultrafast']])
tot=[]
for label,ns in [('Non-8K',main),('Colour',color),('Grayscale',gray),('Long',long),('8K',big)]+[(n,[n]) for n in big]+[(fmt,[n for n in main if inputs[n]['format']==fmt]) for fmt in sorted({inputs[n]['format'] for n in main})]:
 for c in [rc,'VHENG RC7',fx,'x264 ultrafast',xp,'JPEG XL 9']:
  if not all((n,c) in med for n in ns):continue
  if c==xp and 'TV3' in ns and len(g['TV3',xp])<3:continue
  t={k:round(sum(med[n,c][k] for n in ns),6) if all(med[n,c][k] for n in ns) else None for k in cols}
  tot.append(dict(scope=label,N=len(ns),codec=c,**t))
table('totals.csv',tot)
print('Verified',sum(len(a) for a in g.values()),'runs.',sum(len(g[n,rc]) for n in inputs),'RC8.')
