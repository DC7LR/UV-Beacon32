#!/usr/bin/env python3
import ctypes as C,random,sys
from pathlib import Path
if len(sys.argv)!=3:raise SystemExit('usage: check_ble_equivalence.py reference.so candidate.so')
R,F=[C.CDLL(str(Path(x).resolve())) for x in sys.argv[1:]]
for lib in R,F:
 lib.ub_cfg_defaults.argtypes=[C.c_void_p];lib.ub_ble_set.argtypes=[C.c_void_p,C.c_uint32,C.c_void_p,C.c_uint32];lib.ub_ble_set.restype=C.c_int
S=C.c_uint8*488; V=C.c_uint8*64; ref=S();new=S();v=V();rng=random.Random(4340);ncase=0

def check(state,id,vals,n):
 global ncase
 C.memmove(ref,state,488);C.memmove(new,state,488)
 for i,k in enumerate(vals):v[i]=k
 a=R.ub_ble_set(ref,id,v,n);b=F.ub_ble_set(new,id,v,n);ncase+=1
 if a!=b or bytes(ref)!=bytes(new):raise AssertionError((id,n,vals,a,b,[(i,x,y) for i,(x,y) in enumerate(zip(ref,new)) if x!=y]))
for p in range(4):
 for r in range(3):
  st=S();R.ub_cfg_defaults(st);st[8]=p;st[484]=r;st[485]=0;state=bytes(st)
  for id in range(66):
   for val in range(256):check(state,id,[val],1)
  for id in list(range(66,256))+[0xFFFFFFFF]:check(state,id,[0],1)
for i in range(24000):
 st=S();R.ub_cfg_defaults(st);st[8]=rng.randrange(4);st[484]=rng.randrange(3);st[485]=0
 n=rng.randrange(0,40);id=rng.randrange(0,80);vals=[rng.randrange(256) for _ in range(max(n,1))];check(bytes(st),id,vals,n)
# Systematic valid printable data, controls and internal umlaut bytes at every possible length.
for prof in range(4):
 for id in range(66):
  st=S();R.ub_cfg_defaults(st);st[8]=prof
  for n in range(41):
   for ch in (65,32,31,0x86):check(bytes(st),id,[ch]*max(n,1),n)
print(ncase,'BLE commands: identical return codes and all 488 configuration bytes')
