#!/usr/bin/env python3
"""Turn the sword arm out in the attack facing up, so the blade is seen.

    swing_up.py in.glb out.glb [out degrees, default 42] [up degrees, 18]

Facing up (away from us) the thrust of Attack_0 is hidden behind the body.
This turns the right upper arm, at the keys where it is out, about the
model's upright axis to its right (and a little up). Nothing else changes.
"""
import json, struct, sys, math
import numpy as np
def qmul(a, b):
    x1,y1,z1,w1=a; x2,y2,z2,w2=b
    return np.array([w1*x2+x1*w2+y1*z2-z1*y2, w1*y2-x1*z2+y1*w2+z1*x2, w1*z2+x1*y2-y1*x2+z1*w2, w1*w2-x1*x2-y1*y2-z1*z2])
def qinv(q): return np.array([-q[0],-q[1],-q[2],q[3]])/np.dot(q,q)
def rot(q,v): return qmul(qmul(q,np.append(v,0)),qinv(q))[:3]
def axis(a,deg): a=np.array(a,float); a/=np.linalg.norm(a); r=math.radians(deg)/2; return np.append(a*math.sin(r),math.cos(r))
src,dst=sys.argv[1:3]; OUT=float(sys.argv[3]) if len(sys.argv)>3 else 42; UP=float(sys.argv[4]) if len(sys.argv)>4 else 18
b=bytearray(open(src,'rb').read()); jl=struct.unpack('<I',b[12:16])[0]; J=json.loads(b[20:20+jl]); base=20+jl+8
def acc(i):
    A=J['accessors'][i]; V=J['bufferViews'][A['bufferView']]; n={'SCALAR':1,'VEC3':3,'VEC4':4}[A['type']]; assert A['componentType']==5126
    o=base+V.get('byteOffset',0)+A.get('byteOffset',0); return o,A['count'],n,np.frombuffer(bytes(b[o:o+4*n*A['count']]),'<f4').reshape(-1,n).astype(float).copy()
N=J['nodes']; par={c:i for i,n in enumerate(N) for c in n.get('children',[])}
clip=next(a for a in J['animations'] if a['name']=='Attack_0')
S={}
for c in clip['channels']:
    s=clip['samplers'][c['sampler']]; S[(c['target']['node'],c['target']['path'])]=(acc(s['input'])[3][:,0],acc(s['output']),s['output'])
def local(i,t):
    n=N[i]; T=np.array(n.get('translation',[0,0,0]),float); Q=np.array(n.get('rotation',[0,0,0,1]),float); C=np.array(n.get('scale',[1,1,1]),float)
    for p in('translation','rotation'):
        if (i,p) in S:
            tt,(o,cnt,w,v),_=S[(i,p)]; k=min(np.searchsorted(tt,t-1e-5),len(tt)-1); 
            if p=='translation': T=v[k]
            else: Q=v[k]/np.linalg.norm(v[k])
    return T,Q,C
def world(i,t):
    T,Q,C=local(i,t)
    if i not in par: return T,Q,C
    pT,pQ,pC=world(par[i],t); return pT+rot(pQ,pC*T),qmul(pQ,Q),pC*C
nm=lambda s:next(i for i,n in enumerate(N) if n.get('name','').split(':')[-1]==s)
arm,hand,hips=nm('RightArm'),nm('RightHand'),nm('Hips')
tt,(o,cnt,w,v),ai=S[(arm,'rotation')]
used=[s['output'] for a in J['animations'] for s in a['samplers']].count(ai); assert used==1,'shared keys'
print(src.split('/')[-1],'keys',np.round(tt-tt[0],3))
def show(t,l):
    h=world(hand,t)[0]-world(hips,t)[0]; print('  %s hand from hips: right %.2f up %.2f ahead %.2f'%(l,-h[0],h[1],h[2]))
span=tt[-1]-tt[0]; new=v.copy(); show(tt[0]+.45*span,'before')
for k,t in enumerate(tt):
    f=(t-tt[0])/span; g=1 if .38<=f<=.72 else np.interp(f,[0,.16,.38,.72,1],[0,.35,1,1,0])     # 0 at the stand, some while winding up
    pQ=world(par[arm],t)[1]; R=qmul(axis([0,1,0],-OUT*g),axis([1,0,0],-UP*g))
    q=qmul(qmul(qmul(qinv(pQ),R),pQ),v[k]); new[k]=q/np.linalg.norm(q)
    if k and np.dot(new[k],new[k-1])<0: new[k]=-new[k]
b[o:o+16*cnt]=new.astype('<f4').tobytes(); S[(arm,'rotation')]=(tt,(o,cnt,w,new),ai); show(tt[0]+.45*span,'after ')
open(dst,'wb').write(b)
