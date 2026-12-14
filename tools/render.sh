#!/bin/sh
# v0.42 user-manual screenshots: the real firmware drawing code compiled for the PC (ST7789 emulator) -> docs/shots/*.png
set -e
cd "$(dirname "$0")/.."
python3 tools/render/prep.py
UTC=$(date -u -d '2026-06-14 10:34:00' +%s)
cc -O1 -w -no-pie -fno-pic -fno-builtin -DUB_HOST -DRENDER_UTC=$UTC -Itools/hostsrc -Itools/hostsrc/core -Itools/hostsrc/wavex -o tools/render/render tools/render/render.c tools/hostsrc/core/ub_core.c -lm -Wl,--defsym=__map_start=0x08014000 -Wl,--defsym=__ota_start=0x08030000 -Wl,--defsym=__ota_end=0x08030100
mkdir -p docs/shots tools/render/ppm
tools/render/render tools/render/ppm mapdata/packs/s09_t1.ubm
python3 -c "
import glob, os
from PIL import Image
for f in sorted(glob.glob('tools/render/ppm/*.ppm')):
    Image.open(f).save('docs/shots/' + os.path.basename(f)[:-4] + '.png', optimize=True)
print('render: %d screenshots in docs/shots' % len(glob.glob('tools/render/ppm/*.ppm')))"
python3 tools/render/check_route.py
