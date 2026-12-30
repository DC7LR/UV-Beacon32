#!/bin/sh
set -e
cd "$(dirname "$0")"
cc -O2 -shared -fPIC ../firmware/core/ub_core.c -o core_ref.so
cc -O2 -DUB_FIXED_GEO=1 -shared -fPIC -fsanitize=undefined -fno-sanitize-recover=undefined ../firmware/core/ub_core.c -o core_fixed.so
python3 check_fixed_geo.py
python3 check_zone_boundary.py
python3 check_compressed_speed.py
