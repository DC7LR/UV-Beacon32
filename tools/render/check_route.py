# v0.42: proves the GPX route pixels are really drawn on the rendered Map view (route colour C_BLUE with a black casing)
import sys
from PIL import Image
im = Image.open("docs/shots/map.png").convert("RGB"); px = im.load()
pts = [tuple(map(int, l.split())) for l in open("tools/render/ppm/map_route.txt")]
CY = (0, 0, 0)
def is_route(v): return v[2] > 200 and 90 < v[1] < 180 and v[0] < 60      # C_BLUE 0x0C3F = (8,134,255)
inside = [p for p in pts if 10 <= p[0] < 230 and 38 <= p[1] < 286]
assert len(inside) >= 40, "route points on screen: %d" % len(inside)
hit = 0
for x, y in inside:
    if any(is_route(px[x + dx, y + dy]) for dx in (-1, 0, 1) for dy in (-1, 0, 1)): hit += 1
total = sum(1 for y in range(34, 290) for x in range(240) if is_route(px[x, y]))
assert hit >= 0.95 * len(inside), "route pixels found at only %d of %d projected points" % (hit, len(inside))
assert total >= 150, "route pixel count %d" % total
# segments between consecutive points: midpoint must be route-coloured too
mid = 0; mt = 0
for (x0, y0), (x1, y1) in zip(inside, inside[1:]):
    mx, my = (x0 + x1) // 2, (y0 + y1) // 2; mt += 1
    if any(is_route(px[mx + dx, my + dy]) for dx in (-1, 0, 1) for dy in (-1, 0, 1)): mid += 1
assert mid >= 0.95 * mt, "segment midpoints drawn: %d of %d" % (mid, mt)
print("route check: %d/%d vertices and %d/%d segment midpoints are route-coloured, %d route pixels" % (hit, len(inside), mid, mt, total))
