#!/usr/bin/env python3
import ctypes as C,random,sys
from pathlib import Path
R,F=[C.CDLL(str(Path(x).resolve())) for x in sys.argv[1:]]
for lib in R,F:lib.ub_cfg_defaults.argtypes=[C.c_void_p];lib.ub_cfg_sanitize.argtypes=[C.c_void_p];lib.ub_cfg_sanitize.restype=None
S=C.c_uint8*488;rng=random.Random(277)
for i in range(20000):
 raw=bytearray(rng.randrange(256) for _ in range(488))
 if i%2:
  x=S();R.ub_cfg_defaults(x);raw=bytearray(x)
  for _ in range(16):raw[rng.randrange(488)]=rng.randrange(256)
 a=S.from_buffer_copy(raw);b=S.from_buffer_copy(raw);R.ub_cfg_sanitize(a);F.ub_cfg_sanitize(b)
 if bytes(a)!=bytes(b):raise AssertionError((i,[(j,m,n) for j,(m,n) in enumerate(zip(a,b)) if m!=n]))
print('20000 complete post-sanitize configuration records identical')
