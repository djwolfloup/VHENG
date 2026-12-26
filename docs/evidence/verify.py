from pathlib import Path
import csv,statistics,hashlib,collections
p=Path(__file__).resolve().parent
def rows(f):
 with f.open(encoding='utf8',newline='') as src:return list(csv.DictReader(src))
def require(ok):
 if not ok:raise ValueError('Evidence mismatch')
for line in (p/'SHA256SUMS.txt').read_text().splitlines():
 digest,name=line.split('  ',1)
 require(hashlib.sha256((p/name).read_bytes()).hexdigest()==digest)
sources={a['name']:a for a in rows(p/'inputs.csv')}
require(len(sources)==57)
count=0
for big in [False,True]:
 trials=rows(p.parent/'8K-RUNS.csv' if big else p/'runs.csv')
 results=rows(p/('8K-summary.csv' if big else 'summary.csv'))
 require(len(results)==(6 if big else 165))
 seen=set()
 for r in results:
  n,c=r['name'],r['codec']
  require((n in ('TV2','TV3'))==big and (n,c) not in seen)
  seen.add((n,c))
  g=[a for a in trials if a['name']==n and a['codec']==c]
  fresh=c in ('VHENG','FFV1 Fast-32')
  require(sorted(int(a['run']) for a in g)==list(range(1,4 if fresh else 6)))
  require(all(a['source']==a['restored']==sources[n]['source']==r['source'] and a['exact']=='True' for a in g))
  if fresh:require(len({a['archive'] for a in g})==1)
  for k,j in [('encode','encode_s'),('decode','decode_s'),('bytes','bytes')]:
   require(statistics.median(float(a[k]) for a in g)==float(r[j]))
  count+=len(g)
 require(len(trials)==(22 if big else 605))
require(count==627)
sums=collections.Counter()
for a in rows(p/'packets.csv'):
 require(sum(int(a[k]) for k in list(a)[4:-1])==int(a['total']))
 sums[a['name']]+=int(a['total'])
require(len(sums)==6)
for r in rows(p/'summary.csv'):
 if r['name'] in sums and r['codec']=='VHENG':require(int(r['bytes'])==sums[r['name']])
print('Verified 627 records, 171 medians and six archive totals.')
