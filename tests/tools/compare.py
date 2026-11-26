#!/usr/bin/env python3
import os,sys
D=sys.argv[1]
o=os.path.join(D,'orig'); n=os.path.join(D,'native')
def get(d,name):
    for f in os.listdir(d):
        if f.lower()==name.lower(): return open(os.path.join(d,f),'rb').read()
    return None
ok=bad=0
for f in sorted(os.listdir(D)):
    if not f.upper().endswith('.WLD'): continue
    t=f[:-4]
    a=get(o,t+'.bwd'); b=get(n,t+'.bwd')
    ra=((get(o,t+".rc") or b"rc0").strip().split(b"\n")[-1].strip()).decode()[2:].rstrip(".") or "0"; rb=(get(n,t+'.RC') or b'?').strip().decode()
    oa=(get(o,t+'.out') or b'').replace(b'\r',b''); ob=(get(n,t+'.OUT') or b'')
    msgs=[]
    if a!=b:
        if a is None or b is None: msgs.append('bwd presence orig=%s native=%s'%(a is not None,b is not None))
        else:
            diff=[i for i in range(min(len(a),len(b))) if a[i]!=b[i]]
            msgs.append('bwd differs len %d/%d first diff at %s'%(len(a),len(b),hex(diff[0]) if diff else 'len'))
    if ra!=rb: msgs.append('rc %s/%s'%(ra,rb))
    if oa!=ob: msgs.append('console differs')
    if msgs: bad+=1; print(t,'; '.join(msgs))
    else: ok+=1
print('ok',ok,'bad',bad)
