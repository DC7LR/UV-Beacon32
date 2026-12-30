#!/usr/bin/env python3
# Run from project parent with base/core_ref.so and fixed/core_fixed.so compiled from the reference and fixed variant.
import ctypes as C,math as M,random,statistics as S
from pathlib import Path
R=C.CDLL(str(Path('base/core_ref.so').resolve()));F=C.CDLL(str(Path('fixed/core_fixed.so').resolve()))
for lib in (R,F):
 for n in ('ub_dist_m','ub_bearing'):
  f=getattr(lib,n);f.argtypes=[C.c_int32]*4; f.restype=C.c_uint32
 lib.ub_sun_elev.argtypes=[C.c_uint32,C.c_int32,C.c_int32];lib.ub_sun_elev.restype=C.c_float
 lib.ub_sun_times.argtypes=[C.c_uint32,C.c_int32,C.c_int32,C.c_int32,C.POINTER(C.c_uint16),C.POINTER(C.c_uint16)];lib.ub_sun_times.restype=C.c_int
rng=random.Random(7789);rad=M.pi/180/600000

def truth(p):
 a,o,b,d=(x*rad for x in p); dn=d-o; h=M.sin((b-a)/2)**2+M.cos(a)*M.cos(b)*M.sin(dn/2)**2;h=min(1,max(0,h)); dst=6371008.8*2*M.atan2(M.sqrt(h),M.sqrt(1-h));ber=M.degrees(M.atan2(M.sin(dn)*M.cos(b),M.cos(a)*M.sin(b)-M.sin(a)*M.cos(b)*M.cos(dn)))%360
 return dst,ber

def summary(n,func):
 vals=[];orig=[];diff=[];ber=[];ob=[];near=[];worst=None
 for p in func:
  dt,b=truth(p);f=F.ub_dist_m(*p);r=R.ub_dist_m(*p);ef=abs(f-dt);vals.append(ef);orig.append(abs(r-dt));diff.append(abs(f-r));
  if worst is None or ef>worst[0]:worst=(ef,dt,f,r,p)
  if dt>10 and dt<1.998e7:
   fd=abs((F.ub_bearing(*p)-b+180)%360-180);rd=abs((R.ub_bearing(*p)-b+180)%360-180);ber.append(fd);ob.append(rd)
  for threshold in (15,40,50,100,200,250,300,500,1000,2000):
   if abs(dt-threshold)<10:near.append((f<=threshold,r<=threshold,dt<=threshold))
 print(n,'count',len(vals),'max distance error fixed/reference',round(max(vals),3),round(max(orig),3),'p99 fixed',round(S.quantiles(vals,n=100)[98],3),'max delta',max(diff),'bearing >10m max fixed/reference',round(max(ber),3),round(max(ob),3),'worst',worst)
 if near:print(' near-radius decisions',len(near),'fixed vs baseline mismatches',sum(a!=b for a,b,c in near),'fixed vs geometric truth',sum(a!=c for a,b,c in near),'baseline vs truth',sum(b!=c for a,b,c in near))

def local():
 for _ in range(60000):
  a=rng.randrange(-53999000,53999000);o=rng.randrange(-108000000,108000000);d=rng.choice([rng.randrange(1,100),rng.randrange(1,15000),rng.randrange(1,250000)]);dy=rng.randrange(-d,d+1);dx=rng.randrange(-d,d+1);b=max(-54000000,min(54000000,a+dy));e=((o+dx+108000000)%216000000)-108000000;yield a,o,b,e

def world():
 for _ in range(30000):yield rng.randrange(-54000000,54000001),rng.randrange(-108000000,108000001),rng.randrange(-54000000,54000001),rng.randrange(-108000000,108000001)
 for x in (0,1,2,10,100,1000,10000):yield 0,0,x,108000000-x;yield 54000000,0,-54000000+x,0;yield 0,107999999,0,-107999999

def solar(t,lat,lon):
 n=(t-946728000)/86400; L=M.radians((280.460+.9856474*n)%360);g=M.radians((357.528+.9856003*n)%360);l=L+M.radians(1.915*M.sin(g)+.020*M.sin(2*g));e=M.radians(23.439-.0000004*n);lst=M.radians((18.697374558+24.06570982441908*n)%24*15)+lon*rad;p=lat*rad;z=M.cos(p)*(M.cos(lst)*M.cos(l)+M.sin(lst)*M.cos(e)*M.sin(l))+M.sin(p)*M.sin(e)*M.sin(l);return M.degrees(M.asin(max(-1,min(1,z))))
summary('local',local());summary('world + edge cases',world())
ferr=[];rerr=[];delta=[];sun=[];sun_diff=[];missing=0
for _ in range(20000):
 t=rng.randrange(1704067200,2147483640);la=rng.randrange(-54000000,54000001);lo=rng.randrange(-108000000,108000001);v=solar(t,la,lo);f=F.ub_sun_elev(t,la,lo);r=R.ub_sun_elev(t,la,lo);ferr.append(abs(f-v));rerr.append(abs(r-v));delta.append(abs(f-r));
 if _<1500:
  tz=round(lo/600000/15)*3600
  vals=[]
  for lib in (R,F):
   a,b=C.c_uint16(),C.c_uint16();lib.ub_sun_times(t,tz,la,lo,C.byref(a),C.byref(b));vals.append((a.value,b.value))
  for a,b in zip(*vals):
   if a==65535 or b==65535:
    if a!=b:missing+=1
   else:sun_diff.append(abs(a-b))
print('solar 20000 max error fixed/reference (deg)',max(ferr),max(rerr),'p99 fixed',S.quantiles(ferr,n=100)[98],'max delta',max(delta))
print('sunrise/set 1500 days max minutes difference',max(sun_diff),'presence discrepancies',missing,'matched crossing count',len(sun_diff))
