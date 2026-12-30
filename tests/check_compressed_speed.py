#!/usr/bin/env python3
import ctypes as C
from pathlib import Path
root=Path(__file__).resolve().parent
class Pos(C.Structure):
 _fields_=[('call',C.c_char*7),('ssid',C.c_uint8),('path',C.c_uint8),('sym_table',C.c_char),('sym_code',C.c_char),('lat',C.c_int32),('lon',C.c_int32),('has_cse',C.c_int),('course',C.c_uint32),('speed_kn',C.c_uint32),('has_alt',C.c_int),('alt_ft',C.c_int32),('comment',C.c_char_p),('batt_dv',C.c_int),('fmt',C.c_uint32),('mice_msg',C.c_uint8),('ambig',C.c_uint8)]
libs=[C.CDLL(str(root/x)) for x in ('core_ref.so','core_fixed.so')]
for l in libs:l.ub_aprs_info.argtypes=[C.POINTER(Pos),C.POINTER(C.c_uint8)];l.ub_aprs_info.restype=C.c_uint32
p=Pos(call=b'DC7LR',ssid=12,sym_table=b'/',sym_code=b'>',lat=28800000,lon=6600000,has_cse=1,course=42,batt_dv=-1,fmt=1)
a,b=(C.c_uint8*180)(),(C.c_uint8*180)()
for k in range(65536):
 p.speed_kn=k;na=libs[0].ub_aprs_info(C.byref(p),a);nb=libs[1].ub_aprs_info(C.byref(p),b);assert na==nb and bytes(a[:na])==bytes(b[:nb]),k
print('65536 complete compressed APRS information fields identical')
