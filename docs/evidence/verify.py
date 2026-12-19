"""Check the RC6 comparison records with Python 3.9+. Does not require the footage."""
import csv, hashlib, json, statistics
from pathlib import Path
if not __debug__:
    raise RuntimeError("Run without -O")
folder=Path(__file__).resolve().parent
def table(name):
    with (folder/name).open(encoding='utf-8-sig', newline='') as f:
        return list(csv.DictReader(f))
def require_one(data, **kw):
    result, = [x for x in data if all(x[k]==v for k,v in kw.items())]
    return result
def digest(s):
    return len(s)==64 and all(c in '0123456789abcdef' for c in s)
current="a12c2eb04c3a7c8a688c152882bd8e1fa9599929c46cc88c0219460f448c36c9"
external="3ab4a9c404504ebff6662d6a48661db952f88ee7fb7d5949a711cad7a763b2cf"
for line in (folder/'SHA256SUMS.txt').read_text().splitlines():
    h,n=line.split('  ',1)
    assert Path(n).name==n and hashlib.sha256((folder/n).read_bytes()).hexdigest()==h,n
inputs=table('inputs.csv')
runs=table('runs.csv')
big=table('../8K-RUNS.csv')
report=table('summary.csv')
bigstats=table('8K-summary.csv')
payload=json.loads((folder/'comparison.json').read_text(encoding='utf-8'))
assert payload['sha256']==current and payload['group_frames']==48 and payload['sensors'] is False
assert [len(z) for z in (inputs,runs,big,report,bigstats)]==[55,495,18,165,6]
assert len({v['source'] for v in inputs})==55
assert set(payload['inputs'])=={v['name']for v in inputs}
assert not any(x['width_height']=='7680x4320' or x['name'] in ('TV2','TV3')for x in runs+report)
for r in big:
    assert r['video'] in ('2','3') and digest(r['container'])
    r.update(name='TV'+r['video'],run=r['round'],encode=r['encode_s'],decode=r['decode_s'])
summary={}
for s in report+bigstats:
    name,m=s['name'],s['codec']
    band='8K' if name in ('TV2','TV3') else ('386+' if int(s['frames'])>=386 else '<386')
    assert s['band']==band
    if band=='8K':
        assert s['width_height']=='7680x4320' and int(s['raw_bytes'])==int(s['frames'])*7680*4320*3//2
    else:
        v=require_one(inputs,name=name)
        assert v['dimensions']==s['width_height']
        assert all(s[f]==v[f]for f in ('source','format','frames','fps','raw_bytes','collection'))
        assert all(str(x)==s[k] for k,x in payload['inputs'][name][m].items())
    group=[r for r in (big if band=='8K' else runs) if r['name']==name and r['codec']==m]
    assert sorted(x['run']for x in group)==['1','2','3']
    assert all(x['exact']=='True' and x['source']==s['source']==x['restored'] and digest(x['source']) and digest(x['archive']) for x in group)
    assert all(x[k]==s[k] for x in group for k in ('bytes','frames','raw_bytes'))
    assert all(x['tool']==(current if m=='VHENG' else external) or (m=='JPEG XL 9' and not x['tool']) for x in group)
    assert m=='JPEG XL 9' or len({r['archive']for r in group})==1
    assert float(s['ratio'])==round(int(s['raw_bytes'])/int(s['bytes']),6)
    for key in ('encode','decode'):
        vals=[float(x[key])for x in group]
        assert min(vals)>0
        for op,f in [(min,'_min'),(max,'_max'),(statistics.median,'')]:
            assert round(op(vals),6)==float(s[key+f])
    assert m not in summary.setdefault(name,{})
    summary[name][m]=s
assert len(summary)==len({row['VHENG']['source'] for row in summary.values()})==57
for row in summary.values():
    assert set(row)=={'VHENG','FFV1','JPEG XL 9' if row['VHENG']['format']=='gray16le' else 'x264'}
primary={n:v for n,v in summary.items() if n not in ('TV2','TV3')}
pairs=table('comparisons.csv')
assert len(pairs)==110
allbytes=table('totals.csv')
times=table('timings.csv')
def check(q,m,members):
    n=len(members)
    assert n==int(q['inputs'])>0 and sum(int(r['VHENG']['frames']) for r in members)==int(q['frames'])
    for side,f in [('vheng','VHENG'),('reference',m)]:
        assert int(q[side+'_bytes'])==sum(int(r[f]['bytes']) for r in members)
        if 'band' not in q:continue
        for k in ['encode','decode']:
            sec=round(sum(float(r[f][k]) for r in members),6)
            prefix=side+'_'+k
            assert float(q[prefix+'_s'])==sec and round(sec/n,6)==float(q[prefix+'_mean_s'])
            assert round(int(q['frames'])/sec,6)==float(q[prefix+'_fps'])
            assert int(q['vheng_faster_'+k])==sum(float(r['VHENG'][k])<float(r[m][k]) for r in members)
            assert round(float(q['vheng_'+k+'_s'])/float(q['reference_'+k+'_s']),6)==float(q['vheng_'+k+'_multiple'])
    a,b=int(q['vheng_bytes']),int(q['reference_bytes'])
    assert b-a==int(q['saved_bytes']) and round(100*(1-a/b),6)==float(q['saved_pct'])
    assert int(q['vheng_smaller'])==sum(int(r['VHENG']['bytes'])<int(r[m]['bytes'])for r in members)
for n,v in primary.items():
    for m in set(v)-{'VHENG'}:
        q=require_one(pairs,name=n,reference=m)
        assert q['band']==v['VHENG']['band']
        check(q,m,[v])
scopes={'Main':list(primary.values()),'Video':[x for x in primary.values() if 'x264' in x],'Grayscale':[x for x in primary.values() if 'JPEG XL 9' in x]}
for v in primary.values():scopes.setdefault(v['VHENG']['collection'],[]).append(v)
nt=nb=0
for label,seq in scopes.items():
    for m in ['FFV1','x264','JPEG XL 9']:
        covered=[r for r in seq if m in r]
        if not covered:continue
        check(require_one(allbytes,collection=label,reference=m),m,covered)
        nb+=1
        for band in ('<386','386+'):
            subset=[r for r in covered if r['VHENG']['band']==band]
            if not subset:continue
            check(require_one(times,collection=label,reference=m,band=band),m,subset)
            nt+=1
assert nt==len(times) and nb==len(allbytes)
for key,data in [('totals',allbytes),('timings',times)]:
    assert data==[{k:str(v) for k,v in item.items()} for item in payload[key]]
frames,groups,packets=[table(n+'.csv') for n in ('frames','groups','packets')]
assert (len(frames),len(groups),len(packets))==(3600,78,6)
for p in packets:
    ff=[r for r in frames if r['name']==p['name']]
    gg=[r for r in groups if r['name']==p['name']]
    assert len(ff)==600 and len(gg)==13
    for g in gg:
        assert sum(int(x['bytes'])for x in ff if x['group']==g['group'])+10==int(g['bytes'])
    assert int(p['archive'])==int(primary[p['name']]['VHENG']['bytes'])==38+sum(int(g['bytes'])for g in gg)==sum(int(p[f]) for f in ('y_zero','y_error','cb','cr','vectors','maps','framing'))
selected=table('../VIDEO-386.csv')
seven={n for n,v in primary.items() if 'x264' in v and int(v['VHENG']['frames'])>=386}
assert len(seven)==7 and len(selected)==21
assert sum(int(primary[n]['VHENG']['frames']) for n in seven)==3998
for name in seven:
    for m,r in primary[name].items():
        sample=require_one(selected,name=name,codec=m)
        assert r['format']==sample['format']=='yuv420p'
        assert r['width_height']==sample['width_height']=='1920x1080'
        assert sample['frames']==r['frames'] and sample['archive_bytes']==r['bytes']
        assert sample['exact']==sample['trials']=='3'
        assert all(sample[op+'_median_s']==r[op] for op in ['encode','decode'])
        assert all(x[k]==sample[k+'_sha256'] for x in runs if x['name']==name and x['codec']==m for k in ['source','archive','tool'])
print('Verified 495 main and 18 separate 8K trials, 21 featured rows, duration groups and UVG accounting.')
