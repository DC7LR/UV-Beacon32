# v0.52.0: decode the C encoder's packets (written by test_core) with the independent aprslib parser
import sys, os
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "pylib"))
import aprslib
L = open("aprs_vectors.txt", "rb").read().decode("latin-1").strip().split("\n")
want = ["mic-e", "compressed", "uncompressed"]; n = 0
for l, w in zip(L[:3], want):
    p = aprslib.parse(l)
    assert p["format"] == w, (l, p["format"])
    assert abs(p["latitude"] - (33 + 25.64 / 60)) < 2e-5 and abs(p["longitude"] + (112 + 7.74 / 60)) < 2e-5, p
    assert abs(p["course"] - 251) <= 4 and abs(p["speed"] / 1.852 - 20) < 1.2, (p["course"], p["speed"])
    assert abs(p["altitude"] - 200) < 1, p["altitude"]
    assert p["comment"].strip() == "x", repr(p["comment"])
    n += 1
assert len(L) == 5, f"expected 5 vectors, got {len(L)}"
# v0.52.0 ambiguity=2 vectors (uncompressed + Mic-E): posambiguity == 2, no altitude
p4 = aprslib.parse(L[3])
assert p4["format"] == "uncompressed" and p4["posambiguity"] == 2 and "altitude" not in p4, p4
n += 1
p5 = aprslib.parse(L[4])
assert p5["format"] == "mic-e" and p5["posambiguity"] == 2 and "altitude" not in p5, p5
n += 1
print("aprslib: %d packets decode (Mic-E, compressed, uncompressed, plain ambig=2, Mic-E ambig=2)" % n)
