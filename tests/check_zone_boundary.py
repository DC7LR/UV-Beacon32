#!/usr/bin/env python3
import ctypes as C,math as M,random
from pathlib import Path
R=C.CDLL(str((Path(__file__).resolve().parent/'core_ref.so').resolve()));F=C.CDLL(str((Path(__file__).resolve().parent/'core_fixed.so').resolve()))
for lib in R,F:
 lib.ub_dist_m.argtypes=[C.c_int32]*4;lib.ub_dist_m.restype=C.c_uint32
rng=random.Random(23641);r=6371008.8;deg=180/M.pi*600000;rad=1/deg
counts={'samples':0,'fixed_vs_original':0,'fixed_more_permissive':0,'fixed_missed_true_inside':0,'original_missed_true_inside':0,'fixed_plus_1m_missed_true_inside':0,'fixed_plus_2m_more_permissive_than_original':0};maxerr=0
for _ in range(60000):
 la=rng.randint(-53999999,53999999);lo=rng.randint(-108000000,107999999);radius=rng.choice([250,500,1000,2000,280,530,1030,2030]);a=la*rad;o=lo*rad;t=rng.random()*2*M.pi;d=(radius+rng.uniform(-2,2))/r
 b=M.asin(M.sin(a)*M.cos(d)+M.cos(a)*M.sin(d)*M.cos(t));p=o+M.atan2(M.sin(t)*M.sin(d)*M.cos(a),M.cos(d)-M.sin(a)*M.sin(b));p=(p+M.pi)%(2*M.pi)-M.pi;la2=round(b*deg);lo2=round(p*deg)
 a1,a2=la*rad,la2*rad;dn=(lo2-lo)*rad;h=M.sin((a2-a1)/2)**2+M.cos(a1)*M.cos(a2)*M.sin(dn/2)**2;actual=r*2*M.atan2(M.sqrt(h),M.sqrt(1-h));f=F.ub_dist_m(la,lo,la2,lo2);old=R.ub_dist_m(la,lo,la2,lo2);counts['samples']+=1;counts['fixed_vs_original']+=(f<=radius)!=(old<=radius);counts['fixed_more_permissive']+=f>radius and old<=radius;counts['fixed_missed_true_inside']+=f>radius and actual<=radius;counts['original_missed_true_inside']+=old>radius and actual<=radius;counts['fixed_plus_1m_missed_true_inside']+=f>radius+1 and actual<=radius;counts['fixed_plus_2m_more_permissive_than_original']+=f>radius+2 and old<=radius;maxerr=max(maxerr,abs(f-actual))
print(counts,'maximum absolute distance error (m)',maxerr)
