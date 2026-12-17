# Optional independent test of the packet grammar, with arbitrary-precision integer endpoints.
import os,subprocess,sys
from pathlib import Path
here=Path(__file__).resolve().parent
cc=Path(sys.argv[1] if len(sys.argv)>1 else 'C:/msys64/ucrt64/bin/g++.exe')
def run(cmd,env):
    subprocess.run(cmd,env=env,check=True)

import struct,random,tempfile
rng=random.Random(2068)
def oracle(events):
    n=5; lo=0; width=2**32-1
    for z,o,bit in events:
        cut=width*z//(z+o)
        if bit:lo+=cut;width-=cut
        else:width=cut
        while width<2**24:
            width*=256;lo*=256;n+=1
    return lo.to_bytes(n,'big')
def traces():
    yield []
    for z,o in [(1,1),(1,1022),(1022,1),(511,512)]:
        for signal in (0,1):
            yield [(z,o,signal)]*8192
    for total in range(2,1024):
        l=[]
        for j in range(192):
            z=rng.randrange(1,total)
            l.append((z,total-z,rng.randrange(2)))
        yield l
    for _ in range(80):
        l=[]
        for j in range(rng.randrange(1,2048)):
            total=rng.randrange(2,1024)
            z=rng.randrange(1,total)
            l.append((z,total-z,rng.randrange(2)))
        yield l
with tempfile.TemporaryDirectory(dir=here) as td:
    t=Path(td)
    app=t/'verify.exe'
    env=os.environ.copy();env['PATH']=str(cc.parent)+os.pathsep+env['PATH']
    run([cc,'-std=c++20','-O2','-Wall','-Wextra','-Werror','-static',here/'range-check.cpp','-o',app],env)
    with (t/'reference.bin').open('wb') as fp:
        fp.write(bytes(4))
        for count,events in enumerate(traces(),1):
            b=oracle(events)
            fp.write(struct.pack('<II',len(events),len(b)));fp.write(b)
            for z,o,r in events:fp.write(struct.pack('<I',(o<<11)|(z<<1)|r))
        fp.seek(0);fp.write(struct.pack('<I',count))
    result=subprocess.check_output([app,t/'reference.bin'],text=True)
    print(result)

