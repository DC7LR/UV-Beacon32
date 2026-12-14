#!/usr/bin/env python3
"""UV-Beacon32 offline map packs (UBM3) from BKG open data (dl-de/by-2-0):
   VG2500 (state borders) and DLM1000 (forests veg02_f, roads ver01_l, settlements sie01_f / sie01_p).
   (c) GeoBasis-DE / BKG (2026), Datenlizenz Deutschland - Namensnennung - Version 2.0.
   usage: mkmaps.py <out_dir> <firmware_bytes>"""
import os, sys, math, json, struct, pickle, time, unicodedata
import numpy as np, shapefile, shapely
from shapely import STRtree
from shapely.geometry import shape as gshape, Point, MultiLineString, LineString, Polygon, MultiPolygon
from pyproj import Transformer

SRC = os.environ.get("UBM_SRC", "/workspace/map-research")
DLM = SRC + "/hi/dlm1000/dlm1000_ebenen/"
VG = SRC + "/vg2500/vg2500/VG2500_LAN"
OUT = sys.argv[1]; FW = int(sys.argv[2])
FLASH = 122880; PAGE = 2048
CACHE = os.path.join(os.path.dirname(os.path.abspath(OUT)), "cache-v1.pkl")
CODES = {1: "SH", 2: "HH", 3: "NI", 4: "HB", 5: "NW", 6: "HE", 7: "RP", 8: "BW", 9: "BY", 10: "SL", 11: "BE", 12: "BB", 13: "MV", 14: "SN", 15: "ST", 16: "TH"}
L_BORDER, L_FOREST, L_MOTOR, L_FED, L_MINOR, L_PLACE = 1, 2, 3, 4, 5, 6
TR = Transformer.from_crs(25832, 4326, always_xy=True)

def crc16(b):
    c = 0
    for x in b:
        c ^= x << 8
        for _ in range(8): c = ((c << 1) ^ 0x1021) & 0xFFFF if c & 0x8000 else (c << 1) & 0xFFFF
    return c
def ascii_name(s, n=14):
    s = s.replace("ä", "ae").replace("ö", "oe").replace("ü", "ue").replace("Ä", "Ae").replace("Ö", "Oe").replace("Ü", "Ue").replace("ß", "ss")
    s = unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode()
    s = "".join(ch for ch in s if 32 <= ord(ch) <= 122)
    return s[:n]
def free_flash(fw): return FLASH - ((fw + PAGE - 1) // PAGE) * PAGE
def budget(fw, n): return (free_flash(fw) // n) & ~3

def load():
    if os.path.exists(CACHE): return pickle.load(open(CACHE, "rb"))
    t0 = time.time()
    r = shapefile.Reader(VG)
    states = {}
    for sr in r.iterShapeRecords():
        d = sr.record.as_dict()
        if d["GF"] != 9: continue
        sid = int(d["SN_L"]); g = shapely.make_valid(gshape(sr.shape.__geo_interface__))
        states[sid] = {"name": d["GEN"], "geom": g}
    def rd(n):
        r = shapefile.Reader(DLM + n)
        return [(shapely.make_valid(gshape(s.shape.__geo_interface__)) if s.shape.shapeTypeName.startswith("POLYGON") else gshape(s.shape.__geo_interface__), s.record.as_dict()) for s in r.iterShapeRecords()]
    forests = rd("veg02_f"); roads = rd("ver01_l"); sf = rd("sie01_f"); sp = rd("sie01_p")
    def rclass(rec):
        toks = (rec.get("BEZ") or "").split("#")
        if any(t[:1] == "A" and t[1:2].isdigit() for t in toks) or rec.get("WDM") == "1301": return L_MOTOR
        if any(t[:1] == "B" and t[1:2].isdigit() for t in toks) or rec.get("WDM") == "1303": return L_FED
        return L_MINOR
    places = [(g.centroid, rec["NAM"], g.area) for g, rec in sf if rec.get("NAM")] + [(g, rec["NAM"], 0.0) for g, rec in sp if rec.get("NAM")]
    ftree = STRtree([g for g, _ in forests]); rtree = STRtree([g for g, _ in roads]); ptree = STRtree([p for p, _, _ in places])
    out = {"states": {}}
    for sid, st in states.items():
        g = st["geom"]; pg = shapely.prepared.prep(g) if hasattr(shapely, "prepared") else None
        fl = []
        for i in ftree.query(g):
            x = shapely.intersection(forests[i][0], g)
            if not x.is_empty: fl.append(x)
        rl = {L_MOTOR: [], L_FED: [], L_MINOR: []}
        for i in rtree.query(g):
            x = shapely.intersection(roads[i][0], g)
            if not x.is_empty: rl[rclass(roads[i][1])].append(x)
        for k in rl: rl[k] = shapely.line_merge(shapely.unary_union(rl[k])) if rl[k] else None
        pl = {}
        for i in ptree.query(g):
            p, nm, a = places[i]
            if g.contains(p):
                if nm not in pl or a > pl[nm][2]: pl[nm] = (p.x, p.y, a)
        out["states"][sid] = {"name": st["name"], "geom": g, "forest": shapely.unary_union(fl) if fl else None, "roads": rl,
                              "places": sorted([(a, nm, x, y) for nm, (x, y, a) in pl.items()], reverse=True)}
        print("  state", sid, st["name"], "forest parts", len(fl), "places", len(pl), round(time.time() - t0), "s", flush=True)
    allg = [s["geom"] for s in states.values()]
    out["borders_de"] = shapely.line_merge(shapely.unary_union([shapely.boundary(x) for x in allg]))
    mot = shapely.unary_union([g for g, rec in roads if rclass(rec) == L_MOTOR])
    out["motor_de"] = shapely.line_merge(mot)
    big = sorted([(a, nm, p.x, p.y) for p, nm, a in places if a > 0], reverse=True)
    seen = set(); top = []
    for a, nm, x, y in big:
        if nm in seen: continue
        seen.add(nm); top.append((a, nm, x, y))
        if len(top) >= 60: break
    out["cities_de"] = top
    pickle.dump(out, open(CACHE, "wb"))
    print("cache built in", round(time.time() - t0), "s")
    return out

def lines_of(g):
    if g is None or g.is_empty: return []
    if isinstance(g, LineString): return [g]
    if isinstance(g, (Polygon, MultiPolygon)): return lines_of(shapely.boundary(g))
    if hasattr(g, "geoms"):
        o = []
        for x in g.geoms: o += lines_of(x)
        return o
    return []
def rings_of(g, amin):
    o = []
    if g is None or g.is_empty: return o
    polys = [g] if isinstance(g, Polygon) else [x for x in getattr(g, "geoms", []) if isinstance(x, Polygon)]
    for p in polys:
        if p.area < amin: continue
        o.append(p.exterior)
    return o

class Q:
    def __init__(self, geom_utm, step_hint_m):
        minx, miny, maxx, maxy = geom_utm.bounds
        lo, la = TR.transform([minx, maxx, minx, maxx], [miny, miny, maxy, maxy])
        self.lon0 = min(lo) - 0.01; self.lat0 = min(la) - 0.01; lon1 = max(lo) + 0.01; lat1 = max(la) + 0.01
        self.kos = math.cos(math.radians((self.lat0 + lat1) / 2))
        wx = (lon1 - self.lon0) * 600000 * self.kos; hy = (lat1 - self.lat0) * 600000
        self.step = max(int(math.ceil(max(wx, hy) / 32000)), int(round(step_hint_m / 0.18553)), 1)
        self.w = int(math.ceil(wx / self.step)); self.h = int(math.ceil(hy / self.step))
        self.U0 = (int(round(self.lat0 * 600000)), int(round(self.lon0 * 600000)))
        self.kq = int(round(self.kos * 65536))
    def pts(self, xs, ys):
        lo, la = TR.transform(np.asarray(xs), np.asarray(ys))
        ulat = np.round(np.asarray(la) * 600000) - self.U0[0]; ulon = np.round(np.asarray(lo) * 600000) - self.U0[1]
        qx = np.floor((ulon / self.step) * self.kq / 65536 + 0.5).astype(int); qy = np.floor(ulat / self.step + 0.5).astype(int)
        return qx, qy

def enc_line(q, coords, closed, out):
    xs, ys = zip(*coords) if not hasattr(coords, "xy") else coords.xy
    qx, qy = q.pts(list(xs), list(ys))
    pts = []
    for x, y in zip(qx.tolist(), qy.tolist()):
        if not pts or pts[-1] != (x, y): pts.append((x, y))
    if closed and len(pts) > 1 and pts[0] == pts[-1]: pts.pop()
    if len(pts) < (3 if closed else 2): return 0
    pts = pts[:65535]
    b = bytearray(struct.pack("<Hhh", len(pts), max(-32768, min(32767, pts[0][0])), max(-32768, min(32767, pts[0][1]))))
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay
        if -127 <= dx <= 127 and -127 <= dy <= 127: b += struct.pack("<bb", dx, dy)
        else: b += struct.pack("<bhh", -128, dx, dy)
    out += b; return 1

def build(region, tier, name, q, layers):
    """layers: list of (type, items) where items: list of encoded byte strings (count) or places"""
    body = bytearray(); table = []
    hdr_len = 48 + 8 * len(layers)
    for typ, cnt, data in layers:
        table.append((typ, cnt, hdr_len + len(body))); body += data
    pack = bytearray(48); pack[0:4] = b"UBM3"; pack[4] = 1; pack[5] = tier; pack[6] = region; pack[7] = len(layers)
    struct.pack_into("<HiiHHHH", pack, 14, q.step, q.U0[0], q.U0[1], q.w, q.h, q.kq, 0)
    nm = ascii_name(name, 15).encode(); pack[32:32 + len(nm)] = nm
    for typ, cnt, off in table: pack += struct.pack("<BBHI", typ, 0, cnt, off)
    pack += body
    while len(pack) % 4: pack += b"\xFF"
    struct.pack_into("<I", pack, 8, len(pack))
    struct.pack_into("<H", pack, 12, crc16(pack[16:]))
    return bytes(pack)

def lines_layer(q, typ, geoms, tol, closed=False, amin=0.0):
    data = bytearray(); n = 0
    for g in geoms:
        if g is None: continue
        s = shapely.simplify(g, tol, preserve_topology=False)
        items = rings_of(s, amin) if closed else lines_of(s)
        for ln in items:
            n += enc_line(q, list(ln.coords), closed, data)
    return (typ, n, bytes(data))
def places_layer(q, places, nmax):
    data = bytearray(); n = 0
    for a, nm, x, y in places[:nmax]:
        qx, qy = q.pts([x], [y]); s = ascii_name(nm).encode()
        rank = 0 if a > 40e6 else 1 if a > 10e6 else 2 if a > 2e6 else 3
        data += struct.pack("<hhBB", int(qx[0]), int(qy[0]), rank, len(s)) + s; n += 1
    return (L_PLACE, n, bytes(data))

def state_pack(sid, st, tier, tol, nplaces, minor):
    q = Q(st["geom"], tol * 0.5)
    amin = (tol * 5) ** 2
    lay = [lines_layer(q, L_BORDER, [st["geom"]], tol)]
    lay.append(lines_layer(q, L_FOREST, [st["forest"]], tol, closed=True, amin=amin))
    if minor: lay.append(lines_layer(q, L_MINOR, [st["roads"][L_MINOR]], tol))
    lay.append(lines_layer(q, L_FED, [st["roads"][L_FED]], tol))
    lay.append(lines_layer(q, L_MOTOR, [st["roads"][L_MOTOR]], tol))
    lay.append(places_layer(q, st["places"], nplaces))
    return build(sid, tier, st["name"], q, lay)

def fit(make, lim):
    lo, hi = math.log(15.0), math.log(20000.0); best = None
    for _ in range(14):
        mid = (lo + hi) / 2; p = make(math.exp(mid))
        if len(p) <= lim: best = (p, math.exp(mid)); hi = mid
        else: lo = mid
    if best is None:
        p = make(math.exp(hi)); best = (p, math.exp(hi))
    return best

def main():
    os.makedirs(OUT, exist_ok=True)
    man_path = os.path.join(OUT, "manifest.json"); free = free_flash(FW)
    if os.path.exists(man_path):
        m = json.load(open(man_path))
        if m.get("free") == free and all(os.path.exists(os.path.join(OUT, p["file"])) for p in m["packs"]):
            print("map packs up to date for", free, "bytes free"); return
    data = load(); packs = []
    # Germany overview: fixed compact option (borders of all 16 states, motorways, top cities), max 10 KB
    gall = shapely.unary_union([s["geom"] for s in data["states"].values()])
    def ov(tol):
        q = Q(gall, tol * 0.5)
        lay = [lines_layer(q, L_BORDER, [data["borders_de"]], tol), lines_layer(q, L_MOTOR, [data["motor_de"]], tol * 1.5), places_layer(q, data["cities_de"], 40)]
        return build(0, 0, "Deutschland", q, lay)
    p, tol = fit(ov, 10240)
    open(os.path.join(OUT, "de.ubm"), "wb").write(p)
    packs.append({"file": "de.ubm", "region": 0, "code": "DE", "name": "Deutschland (overview)", "tier": 0, "size": len(p), "tol_m": round(tol)})
    print("overview", len(p), "bytes, tol", round(tol), "m", flush=True)
    for sid in sorted(data["states"]):
        st = data["states"][sid]
        for tier in (1, 2, 3, 4):
            lim = budget(FW, tier) - 0
            npl = max(20, min(len(st["places"]), int(lim * 0.16 / 14)))
            p, tol = fit(lambda t: state_pack(sid, st, tier, t, npl, False), lim)
            if tier == 1:
                p2, tol2 = fit(lambda t: state_pack(sid, st, tier, t, npl, True), lim)
                if tol2 <= tol * 1.6: p, tol = p2, tol2
            fn = "s%02d_t%d.ubm" % (sid, tier); open(os.path.join(OUT, fn), "wb").write(p)
            packs.append({"file": fn, "region": sid, "code": CODES[sid], "name": ascii_name(st["name"], 30), "tier": tier, "size": len(p), "tol_m": round(tol)})
            print(" ", CODES[sid], "tier", tier, len(p), "/", lim, "bytes, tol", round(tol), "m", flush=True)
    json.dump({"free": free, "fw": FW, "page": PAGE, "flash": FLASH, "attribution": "(c) GeoBasis-DE / BKG (2026) dl-de/by-2-0", "packs": packs}, open(man_path, "w"), indent=1)

if __name__ == "__main__": main()
