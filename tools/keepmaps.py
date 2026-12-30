#!/usr/bin/env python3
"""Verify committed UBM3 packs and refresh manifest for the actual EN/DE flash budget.
No BKG source data or geospatial libraries needed for ordinary rebuilds."""
import binascii, json, pathlib, struct, sys
p=pathlib.Path(sys.argv[1])/'manifest.json'
fw=max(pathlib.Path(f).stat().st_size for f in sys.argv[2:])
man=json.loads(p.read_text())
flash,page=122880,2048
free=flash-((fw+page-1)//page)*page
if free<0: raise SystemExit("firmware too large")
seen=set()
for e in man['packs']:
    b=(p.parent/e['file']).read_bytes()
    t,r=e['tier'],e['region']
    if (t,r) in seen: raise SystemExit("duplicate map "+e['file'])
    seen.add((t,r))
    if (len(b)<48 or b[:5]!=b'UBM3\x01' or (b[5],b[6])!=(t,r) or not 1<=b[7]<=8
        or len(b)!=e['size'] or len(b)%4 or struct.unpack_from('<I',b,8)[0]!=len(b)
        or struct.unpack_from('<H',b,12)[0]!=binascii.crc_hqx(b[16:],0)
        or len(b)>(free//max(1,t)&~3)):
        raise SystemExit("map invalid or too large: "+e['file'])
if seen!={(0,0)}|{(t,r) for t in range(1,5) for r in range(1,17)}:
    raise SystemExit("incomplete map set")
man.update(free=free,fw=fw,page=page,flash=flash)
p.write_text(json.dumps(man,indent=1)+'\n')
print(f"{len(seen)} verified map packs, {free} bytes free for maps")
