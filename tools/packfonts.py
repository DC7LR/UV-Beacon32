#!/usr/bin/env python3
"""Lossless per-glyph nibble packing of the original WaveX font bitmaps."""
from pathlib import Path
import collections,re
base=Path(__file__).resolve().parents[1]/'firmware/wavex'
s=(base/'fonts-original.h').read_text()
def read(name): return list(map(int,re.search(r'\b'+name+r'\[\]\s*=\s*\{([^}]*)\}',s)[1].split(',')))
def replace(name,values,ctype):
 global s
 s,n=re.subn(r'static const uint(?:8|16)_t '+name+r'\[\]\s*=\s*\{[^}]*\};',f'static const {ctype} {name}[] = {{'+','.join(map(str,values))+'};',s); assert n==1
s=s.replace('const uint16_t *off, *lead;','const uint16_t *off; const uint8_t *lead, *dict;')
for name in ('F0_BIG','F0_MED','F0_SML'):
 b,o,l=map(read,(name+'_bits',name+'_off',name+'_lead'))
 d=[x for x,_ in collections.Counter(b).most_common(15)]
 assert len(d)==15 and max(l)<=255
 packed=[]; offsets=[0]
 for start,end in zip(o,o[1:]):
  g=b[start:end]; assert len(g)<=255
  ns=[]
  for x in g: ns.extend([d.index(x)] if x in d else [15,x>>4,x&15])
  if len(ns)%2: ns.append(0)
  payload=[(ns[i]<<4)|ns[i+1] for i in range(0,len(ns),2)]
  # Independent decode verifies every glyph byte, including escapes.
  decoded=[]; pos=0
  while len(decoded)<len(g):
   x=ns[pos]; pos+=1
   if x==15: decoded.append((ns[pos]<<4)|ns[pos+1]); pos+=2
   else: decoded.append(d[x])
  assert decoded==g
  packed.extend([len(g),*payload]); offsets.append(len(packed))
 replace(name+'_bits',packed,'uint8_t');replace(name+'_off',offsets,'uint16_t');replace(name+'_lead',l,'uint8_t')
 s=s.replace('static const Font '+name+' = { '+name+'_bits, '+name+'_off, '+name+'_lead,', 'static const uint8_t '+name+'_dict[] = {'+','.join(map(str,d))+'};\nstatic const Font '+name+' = { '+name+'_bits, '+name+'_off, '+name+'_lead, '+name+'_dict,')
 print(name+':',len(b),'->',len(packed)+len(d),'bytes plus smaller lead table')
(base/'fonts.h').write_text(s)
