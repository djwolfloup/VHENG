"""Read-only verification of the comparison tables. Python 3.9 or later."""
import hashlib,csv,statistics
from pathlib import Path
root=Path(__file__).resolve().parent
if not __debug__:raise RuntimeError('Run Python without -O')
def rows(k):
 with (root/(k+'.csv')).open(encoding='utf-8-sig')as f:return list(csv.DictReader(f))
for line in (root/'SHA256SUMS.txt').read_text().splitlines():
 digest,rel=line.split('  ',1)
 assert hashlib.sha256((root/rel).read_bytes()).hexdigest()==digest,rel
inputs=rows('inputs');trials=rows('runs');summary=rows('summary');pairs=rows('comparisons')
n=len(inputs)
assert (n,len(trials),len(summary),len(pairs))in [(6,54,18,12),(55,495,165,110)]
assert len({v['source']for v in inputs})==len({v['name']for v in inputs})==n
for v in inputs:
 k=v['name']
 ref='JPEG XL 9' if v['format']=='gray16le' else 'x264'
 for m in ['VHENG','FFV1',ref]:
  rr=[r for r in trials if r['name']==k and r['codec']==m]
  s,=[r for r in summary if r['name']==k and r['codec']==m]
  assert sorted(r['run']for r in rr)==['1','2','3']
  assert all(r['exact']=='True' and r['source']==r['restored']==v['source']==s['source'] and r['raw_bytes']==v['raw_bytes'] and r['bytes']==s['bytes'] and r['format']==v['format'] and r['frames']==v['frames'] for r in rr)
  if m!='JPEG XL 9':
   assert len({r['archive']for r in rr})==1
   expected='f829e00b6ae3efff4d00172483fbde3c5ae6c87cdb1bbb00f378503635adbd66' if m=='VHENG' else '3ab4a9c404504ebff6662d6a48661db952f88ee7fb7d5949a711cad7a763b2cf'
   assert all(r['tool']==expected for r in rr)
  for f in ['encode','decode']:
   assert round(statistics.median(float(r[f])for r in rr),6)==float(s[f])>0
  if m=='VHENG':own=s
  else:
   q,=[r for r in pairs if r['name']==k and r['reference']==m]
   assert q['vheng_bytes']==own['bytes'] and q['reference_bytes']==s['bytes'] and int(q['saved_bytes'])==int(s['bytes'])-int(own['bytes'])
   for f in ['encode','decode']:
    assert q['vheng_'+f+'_s']==own[f] and q['reference_'+f+'_s']==s[f]
for t in rows('totals'):
 def belongs(q):
  return t['collection'] in ('All',q['collection'])or (t['collection']=='Earlier 49' and q['collection']!='UVG 1080p')
 pp=[q for q in pairs if q['reference']==t['reference'] and belongs(q)]
 assert len(pp)==int(t['inputs'])
 for field in ['vheng_bytes','reference_bytes','saved_bytes','vheng_encode_s','vheng_decode_s','reference_encode_s','reference_decode_s']:
  assert round(sum(float(p[field])for p in pp),6)==float(t[field])
 assert int(t['vheng_smaller'])==sum(int(q['saved_bytes'])>0 for q in pp)
fr,gr,parts=rows('frames'),rows('groups'),rows('packets')
assert (len(fr),len(gr),len(parts))==(3600,78,6)
for p in parts:
 ff=[x for x in fr if x['name']==p['name']]
 gg=[x for x in gr if x['name']==p['name']]
 assert [int(f['frame'])for f in ff]==list(range(600))
 assert [int(g['frames'])for g in gg]==[48]*12+[24]
 for g in gg:
  assert sum(int(f['bytes'])for f in ff if f['group']==g['group'])+10==int(g['bytes'])
 size=int(p['archive'])
 assert size==38+sum(int(g['bytes'])for g in gg)==sum(int(p[x])for x in ['y_zero','y_error','cb','cr','vectors','maps','framing'])
 assert size==int(next(r['bytes']for r in summary if r['codec']=='VHENG' and r['name']==p['name']))
print('Verified',n,'input hashes,',len(trials),'trial records,',len(pairs),'comparisons and 3600 UVG frame entries.')
