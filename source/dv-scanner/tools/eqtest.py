"""eqtest.py - offline: equalize the captured DMR bursts (dvwav) and try to decode them (slot type, BPTC, CRC / RS)."""
import re, sys
import numpy as np
sys.path.insert(0, ".")
from dvcap import bptc, rs_ok, crc16
txt=open(sys.argv[1],encoding="utf-8",errors="replace").read()
w={}
for line in txt.splitlines():
    m=re.search(r"dvwav (\d+) ([0-9A-F]{72})",line)
    if m: w.setdefault(int(m.group(1)),""); w[int(m.group(1))]+=m.group(2)
def tpl(v,n=24): return [{0:1,1:3,2:-1,3:-3}[(v>>(2*(n-1-i)))&3] for i in range(n)]
T={"MSV":tpl(0x7F7D5DD57DFD),"BSV":tpl(0x755FD7DF75F7)}
L=int(sys.argv[2]) if len(sys.argv)>2 else 11
waves=[(n,np.array([b-256 if b>127 else b for b in bytes.fromhex(h)],float)) for n,h in sorted(w.items()) if len(h)==1440]
sets=[]
for n,v in waves:
    best=(0,)
    for c0 in range(325,336):
        for k,t in T.items():
            c=np.corrcoef(v[[c0+5*i for i in range(24)]],t)[0,1]
            if abs(c)>abs(best[0]): best=(c,c0,k)
    c,c0,k=best; sets.append((n,v,np.array(T[k])*np.sign(c),c0,k))
def mat(v,c0,syms):   # rows for symbols syms (index rel to burst: sync starts at symbol 66 -> centre c0)
    return np.array([v[c0+5*(s-66)-L//2:c0+5*(s-66)+L//2+1] for s in syms])
def q(y): return np.where(y>2,3,np.where(y>0,1,np.where(y>-2,-1,-3)))
# train on syncs
X=np.vstack([mat(v,c0,range(66,90)) for n,v,t,c0,k in sets]); Y=np.concatenate([t for n,v,t,c0,k in sets])
h,*_=np.linalg.lstsq(X,Y,rcond=None)
for it in range(6):     # decision directed over the whole bursts (symbols 12..143)
    Xs=[];Ys=[]
    for n,v,t,c0,k in sets:
        syms=[s for s in range(12,144) if 0<=c0+5*(s-66)-L//2 and c0+5*(s-66)+L//2<720]
        A=mat(v,c0,syms); y=A@h; d=q(y)
        for i,s in enumerate(syms):
            if 66<=s<90: d[i]=t[s-66]
        Xs.append(A); Ys.append(d)
    h,*_=np.linalg.lstsq(np.vstack(Xs),np.concatenate(Ys),rcond=None)
DIB={3:(0,1),1:(0,0),-1:(1,0),-3:(1,1)}
for n,v,t,c0,k in sets:
    syms=list(range(12,144))
    pad=np.concatenate([np.zeros(32),v,np.zeros(32)])      # the burst's last symbols run into the capture's end
    y=np.array([pad[32+c0+5*(s-66)-L//2:32+c0+5*(s-66)+L//2+1] for s in syms])@h
    for inv in (1,-1):
        d=q(y*inv)
        bits=[b for s in d for b in DIB[int(s)]]
        st=bits[98:108]+bits[156:166]; cc=int("".join(map(str,st[:4])),2); dt=int("".join(map(str,st[4:8])),2)
        m=bptc(bits); res=[]
        for nm,mask in (("LCH",0x96),("TLC",0x99)):
            mm=m[:9]+[x^mask for x in m[9:12]]
            if rs_ok(mm): res.append(nm+" "+bytes(mm[:9]).hex())
        for nm,mask in (("CSBK",0xA5A5),("DHDR",0xCCCC)):
            c=crc16(m[:10]); g=((m[10]<<8)|m[11])^mask
            if g in (c,c^0xFFFF): res.append(nm+" "+bytes(m[:10]).hex())
        sync_err=int(np.sum(d[54:78]!=t*inv)) if True else 0
        print("wav",n,k,"inv",inv,"sync errs",sync_err,"cc",cc,"dt",dt,res, "rms %.2f"%np.sqrt(np.mean((y*inv-d)**2)))
