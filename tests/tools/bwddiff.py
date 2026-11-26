#!/usr/bin/env python3
import sys,struct
def chunks(b):
    out=[];o=0
    while o+8<=len(b):
        tag=b[o:o+4]; sz=struct.unpack_from('<I',b,o+4)[0]
        if tag==b'BWD\0': sz=12
        if sz<8: sz=8
        out.append((o,tag,b[o:o+sz])); o+= (sz+3)&~3 if tag in (b'CLIM',b'INIT') else sz
    return out
a=open(sys.argv[1],'rb').read(); b=open(sys.argv[2],'rb').read()
ca=chunks(a); cb=chunks(b)
for i in range(max(len(ca),len(cb))):
    x=ca[i] if i<len(ca) else None; y=cb[i] if i<len(cb) else None
    if x and y and x[2]==y[2]: continue
    print('chunk',i, x[1] if x else None, y[1] if y else None, 'off', hex(x[0]) if x else '-', hex(y[0]) if y else '-')
    if x: print('  orig  ', x[2].hex(' '))
    if y: print('  native', y[2].hex(' '))
