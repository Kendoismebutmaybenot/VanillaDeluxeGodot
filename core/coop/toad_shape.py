"""The Toad of players 3 and 4 for the pictures of the DS game: our own shape, made here out of round parts.

    py -3.12 core/coop/toad_shape.py     writes core/coop/toad_shape.inl and scripts/ui/kit/toad_shape.gd

The DS game has no Toad who can be played. His body hangs on the 16 bones of Mario and Luigi, so he does everything they do: every
corner belongs to one bone and is given from its joint, and an arm or a leg is a tube from one joint to the next one. Sizes are in
dots of the DS picture. toad_shape.inl is drawn by coop_toad.cpp, toad_shape.gd by the menus (toad_figure.gd): the same numbers.
"""
import json, sys
from math import asin, cos, sin, pi, sqrt, radians
from pathlib import Path

# Colours by number. The first eight are the same for all, the others stand in OUTFITS below
SKIN, EYE, GLINT, MOUTH, SHOE, SKIN_LOW, SOLE, FREE7, CAP, SPOT, VEST, TRIM, PANTS, PANTS_LOW, CAP_TONE = range(15)      # CAP_TONE and the numbers after it: the shades of the cap
PLAIN = {SKIN: 0xf8ae84, EYE: 0x18181e, GLINT: 0xc4c4cc, MOUTH: 0xa8603f, SHOE: 0x86401f, SKIN_LOW: 0xe89a72, SOLE: 0x6e3216, FREE7: 0}
# Cap, spots, vest, its edge, trousers: usual, fire, ice, propeller, acorn. Yellow Toad, then Blue Toad
OUTFITS = [
    [(0xffffff, 0xffa814, 0xffa800, 0xc86400, 0xffffff), (0xffba1e, 0xfa2030, 0xd8082c, 0xffac14, 0xd8082d), (0xffe000, 0x7098ff, 0x1eb4e8, 0xffffff, 0x26a8d8),
     (0xffa601, 0xffffff, 0xffa602, 0xffffff, 0xffa603), (0xffa804, 0xffe29a, 0x6e5a48, 0xffffff, 0x50463e)],
    [(0xffffff, 0x1010f8, 0x0808d4, 0xffac14, 0xffffff), (0x1a7af0, 0xff2414, 0xd8082e, 0xffac14, 0xd8082f), (0x085ef8, 0x7098ff, 0x1eb4e9, 0xffffff, 0x26a8d9),
     (0x1044ac, 0xffffff, 0x1044ad, 0xffffff, 0x1044ae), (0x0a30c4, 0xccd2e0, 0x6e5a49, 0xffffff, 0x50463f)],
]

# A cap gets a little darker from its top to its edge, in steps too small to see
TONES = [0.975, 0.97, 0.962, 0.952, 0.94, 0.926, 0.91, 0.892, 0.872, 0.85, 0.826, 0.80]
def shade(colour, share, warm=(1.0, 0.985, 0.98)):
    return sum(round(min(255, (colour >> k & 255) * share * w)) << k for k, w in zip((16, 8, 0), warm))
def outfit(o): return list(o[:4]) + [shade(o[4], 0.96), shade(o[4], 0.88)] + [shade(o[0], t) for t in TONES]

# Which way the axes of each bone look while the figure stands with its arms out: rows are the bone's x, y and z in the picture
# (right, up, toward us). Both brothers have the same, big and small.
UP, FRONT, SIDE = (0, 1, 0), (0, 0, 1), (1, 0, 0)
def neg(v): return tuple(-a for a in v)
AXES = {0: (SIDE, UP, FRONT), 1: (UP, FRONT, SIDE), 8: (UP, FRONT, SIDE), 15: (FRONT, neg(UP), SIDE)}
for i in (2, 5): AXES[i] = (neg(UP), FRONT, neg(SIDE))
for i in (3, 6): AXES[i] = (neg(UP), neg(FRONT), SIDE)
for i in (4, 7): AXES[i] = (FRONT, neg(UP), SIDE)
AXES[9], AXES[10], AXES[11] = (SIDE, neg(FRONT), UP), (SIDE, FRONT, neg(UP)), (SIDE, FRONT, neg(UP))
AXES[12], AXES[13], AXES[14] = (neg(SIDE), neg(FRONT), neg(UP)), (neg(SIDE), FRONT, UP), (neg(SIDE), FRONT, UP)

BODY, SPINE, HEAD = 1, 8, 15


def add(a, b): return tuple(x + y for x, y in zip(a, b))
def sub(a, b): return tuple(x - y for x, y in zip(a, b))
def mul(a, s): return tuple(x * s for x in a)
def dot(a, b): return sum(x * y for x, y in zip(a, b))
def unit(a):
    n = sqrt(dot(a, a))
    return mul(a, 1 / n) if n else a


class Shape:
    """Strips of corners (bone, place, normal), each strip in one colour. Places in picture directions, from the joint of the bone."""

    def __init__(self, size): self.size, self.strips = size, []

    def grid(self, colour, rows, flip=False):
        """rows of the same number of corners each: a strip between two rows that follow each other. colour: one, or one for each strip"""
        for i, (a, b) in enumerate(zip(rows, rows[1:])):
            s = []
            for p, q in zip(a, b): s += [q, p] if flip else [p, q]
            self.strips.append((colour[i] if isinstance(colour, list) else colour, s))

    def round(self, colour, bone, middle, turn, heights, n, start=0.0, end=2 * pi, hold=None):
        """A body of rings. heights: [(height, half width, half depth, outward tilt of the normal)], from top to bottom. turn: function on places.
        hold: bone and middle of each ring, when they are not all on the same bone"""
        rows = []
        for at, (h, rx, rz, tilt) in enumerate(heights):
            if hold: bone, middle = hold[at]
            row = []
            for i in range(n + 1):
                a = start + (end - start) * i / n
                p = (rx * sin(a), h, rz * cos(a))
                m = unit((sin(a) / max(rx, 0.3), 0, cos(a) / max(rz, 0.3)))
                m = unit((m[0] * cos(tilt), sin(tilt), m[2] * cos(tilt)))
                row.append((bone, add(middle, turn(p)), turn(m)))
            rows.append(row)
        self.grid(colour, rows)

    def ball(self, colour, bone, middle, r, n, steps, top=1.0, low=-1.0, turn=lambda p: p, hold=None):
        """r: half width, half height, half depth. top and low: where it is cut, as a share of its height"""
        a0, a1 = asin(top), asin(low)
        hs = []
        for i in range(steps + 1):
            a = a0 + (a1 - a0) * i / steps
            hs.append((r[1] * sin(a), r[0] * cos(a), r[2] * cos(a), a))
        self.round(colour, bone, middle, turn, hs, n, hold=hold)

    def tube(self, colour, points, n, side):
        """points: [(bone, place, radius)] along a line, side: the direction of the line"""
        side = unit(side)
        u = unit(sub(UP, mul(side, dot(UP, side)))) if abs(side[1]) < 0.9 else FRONT
        w = (side[1] * u[2] - side[2] * u[1], side[2] * u[0] - side[0] * u[2], side[0] * u[1] - side[1] * u[0])
        rows = []
        for bone, p, r in points:
            row = []
            for i in range(n + 1):
                a = 2 * pi * i / n
                d = add(mul(u, cos(a)), mul(w, sin(a)))
                row.append((bone, add(p, mul(d, r)), d))
            rows.append(row)
        self.grid(colour, rows)

    def patch(self, colour, bone, at, corners, normal):
        """A flat or bent face around a middle: corners run around it, normal: function of a place"""
        n = len(corners)
        m = (bone, at, normal(at))
        for i in range(0, n, 2):       # two triangles in a strip
            a, b, c = corners[i], corners[(i + 1) % n], corners[(i + 2) % n]
            self.strips.append((colour, [(bone, a, normal(a)), m, (bone, b, normal(b)), (bone, c, normal(c))]))


def tilted(angle):
    """Leans back: the front comes up"""
    c, s = cos(radians(angle)), sin(radians(angle))
    return lambda p: (p[0], p[1] * c + p[2] * s, p[2] * c - p[1] * s)


def smooth(ring, parts):
    """A soft line through the few given rings (Catmull-Rom), parts pieces between two of them"""
    out = []
    for i in range(len(ring) - 1):
        p = [ring[max(0, min(len(ring) - 1, i + k))] for k in (-1, 0, 1, 2)]
        for j in range(parts):
            t = j / parts
            out.append(tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t * t + (3 * b - a - 3 * c + d) * t ** 3) for a, b, c, d in zip(*p)))
    return out + [ring[-1]]


def head(big):
    s = Shape("head")
    joint = 12.3 if big else 7.76
    y = lambda v: v - joint                                   # heights are above the ground, as measured in a picture
    # face
    fy, fr = (15.9, (4.65, 4.35, 4.9)) if big else (9.55, (4.8, 3.6, 4.7))
    s.ball(SKIN, HEAD, (0, y(fy), 0.2), fr, 16, 8, 0.8, -1.0)
    # cap: a dome that leans back, with a lip that goes in below
    cy, cz, r, h = (22.0, -2.7, 9.5, 9.3) if big else (13.9, -1.7, 8.5, 8.3)
    lean = tilted(20)
    ring = [(1.0, 0.0, 90), (0.94, 0.36, 72), (0.755, 0.69, 50), (0.45, 0.915, 27), (0.08, 1.0, 3), (-0.2, 0.975, -22), (-0.385, 0.86, -48), (-0.485, 0.68, -72), (-0.50, 0.52, -92)]
    ring = smooth(ring, 2) + [(-0.36, 0.26, -120)]          # the last one closes it inside the head
    tones = [CAP_TONE + max(0, min(len(TONES) - 1, i - 3)) for i in range(len(ring) - 1)]
    s.round(tones, HEAD, (0, y(cy), cz), lean, [(a * h, b * r, b * r * 0.98, radians(t)) for a, b, t in ring], 24)

    def on_cap(d):                                            # where a direction from the middle of the cap meets it
        e = unit(d)
        flat = sqrt(e[0] ** 2 + e[2] ** 2)
        prof = [(b * r, a * h) for a, b, _ in ring]
        best = None
        for (x0, y0), (x1, y1) in zip(prof, prof[1:]):
            den = flat * (y1 - y0) - e[1] * (x1 - x0)
            if abs(den) < 1e-9: continue
            t = (x0 * (y1 - y0) - y0 * (x1 - x0)) / den
            k = ((flat * t - x0) / (x1 - x0)) if abs(x1 - x0) > abs(y1 - y0) else ((e[1] * t - y0) / (y1 - y0))
            if t > 0 and -1e-6 <= k <= 1 + 1e-6: best = t if best is None else max(best, t)
        return mul(e, best or r)
    size = 27.5
    for yaw, up in ((0, 10), (90, 6), (-90, 6), (180, 5), (180, 80)):
        a, b = radians(yaw), radians(up)
        n = (sin(a) * cos(b), sin(b), cos(a) * cos(b))
        u = unit((cos(a), 0, -sin(a)))
        v = (n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0])
        lift = 0.12
        def at(angle, wide):
            c, q = cos(radians(wide)), sin(radians(wide))
            d = add(mul(n, c), add(mul(u, q * cos(angle)), mul(v, q * sin(angle))))
            p = on_cap(d)
            m = unit((p[0] / r / r, p[1] / h / h, p[2] / r / r))
            return HEAD, add((0, y(cy), cz), lean(add(p, mul(m, lift)))), lean(m)
        k = 20
        inner = [at(-2 * pi * i / k, size * 0.3) for i in range(k + 1)]
        s.grid(SPOT, [inner] + [[at(-2 * pi * i / k, size * q) for i in range(k + 1)] for q in (0.68, 1.0)], True)
        mid = at(0, 0)
        for i in range(0, k, 2): s.strips.append((SPOT, [inner[i], mid, inner[i + 1], inner[i + 2]]))
    # eyes and mouth lie on the face
    def on_face(x, h_, more=0.1):
        yy = (h_ - fy) / (fr[1] + more); xx = x / (fr[0] + more)
        z = (fr[2] + more) * sqrt(max(0.0, 1 - xx * xx - yy * yy))
        return (x, y(h_), 0.2 + z)
    front = lambda p: unit((p[0] * 0.3, 0.1, 1))
    ex, ey, ew, eh = (1.88, 17.25, 0.46, 1.0) if big else (1.95, 10.7, 0.46, 0.92)
    for side in (-1, 1):
        s.patch(EYE, HEAD, on_face(side * ex, ey, 0.14), [on_face(side * ex + ew * cos(-2 * pi * i / 16), ey + eh * sin(-2 * pi * i / 16)) for i in range(16)], front)
        s.patch(GLINT, HEAD, on_face(side * ex + 0.03, ey + eh * 0.42, 0.22), [on_face(side * ex + 0.03 + 0.13 * cos(-2 * pi * i / 8), ey + eh * 0.42 + 0.22 * sin(-2 * pi * i / 8), 0.21) for i in range(8)], front)
    mw, my, md = (2.0, 14.95, 0.72) if big else (2.05, 8.75, 0.62)
    line = []
    for i in range(9):
        x = -mw + 2 * mw * i / 8
        h_ = my + md * ((x / mw) ** 2 - 1) * 0.9
        thick = 0.13 * (1 - 0.5 * abs(x / mw) ** 3)
        for k in (1, -1): line.append((HEAD, on_face(x, h_ + k * thick, 0.07), front((x, 0, 0))))
    s.strips.append((MOUTH, line))
    return s


def body(big):
    s = Shape("body")
    same = lambda p: p
    spine, hips, ankle_y, ankle_x, arm = (7.69, 6.64, 1.48, 1.56, 2.44) if big else (4.85, 4.19, 0.93, 0.98, 2.05)
    shoulder = 10.88 if big else 6.6
    y = lambda v: v - spine
    # trousers and belly
    low, top, wide, deep = (2.6, 9.9, 5.15, 4.4) if big else (1.7, 6.2, 4.0, 3.6)
    mid, half = (low + top) / 2, (top - low) / 2
    s.ball([PANTS] * 6 + [PANTS_LOW] * 3, SPINE, None, (wide, half, deep), 16, 9, 0.95, -1.0, hold=[(SPINE, (0, y(mid), 0.15))] * 5 + [(BODY, (0, mid - hips, 0.15))] * 5)
    # chest under the open vest
    ch, cr = (10.0, (3.0, 2.7, 2.6)) if big else (6.0, (2.7, 1.7, 2.3))
    s.ball(SKIN, SPINE, (0, y(ch), 0.1), cr, 12, 4, 0.97, -0.3)
    # vest: open in front, with an edge around it
    v0, v1 = (12.5, 7.3) if big else (7.3, 4.55)
    n, open_ = 16, radians(36)
    rows = [(v0, 2.5, 2.1, 0.7), (v0 - (v0 - v1) * 0.3, 3.6, 3.2, 0.35), (v0 - (v0 - v1) * 0.66, wide * 0.93, deep * 0.95, 0.2), (v1, wide * 1.06, deep * 1.08, 0.1)]
    if not big: rows = [(a, b * (0.95 if i < 2 else 1), c * (0.95 if i < 2 else 1), t) for i, (a, b, c, t) in enumerate(rows)]
    s.round(VEST, SPINE, (0, 0, 0.1), same, [(y(a), b, c, t) for a, b, c, t in rows], n, open_, 2 * pi - open_)
    e = 0.95 if big else 0.7
    s.round(TRIM, SPINE, (0, 0, 0.1), same, [(y(v1 + e), wide * 1.045 + 0.12, deep * 1.06 + 0.12, 0.1), (y(v1 - 0.05), wide * 1.07 + 0.12, deep * 1.09 + 0.12, 0.0)], n, open_ - 0.06, 2 * pi - open_ + 0.06)
    for side in (-1, 1):
        line = []
        for a, b, c, t in rows:
            for k in (0, 1):
                w = open_ + (0.0 if k else -0.06) + (0.24 * k)
                d = (side * sin(w), cos(w))
                p = (d[0] * (b + 0.14), y(a), 0.1 + d[1] * (c + 0.14))
                line.append((SPINE, p, unit((d[0], 0.2, d[1]))))
        if side > 0: line = [q for i in range(0, len(line), 2) for q in (line[i + 1], line[i])]
        s.strips.append((TRIM, line))
    # arms: from the shoulder, which belongs to the spine, over elbow and wrist, and a round hand
    a = (1.05, 0.95, 0.85, 1.25) if big else (0.95, 0.85, 0.75, 1.1)
    for side, elbow, wrist in ((1, 10, 11), (-1, 13, 14)):
        d = (side, 0, 0)
        s.tube(SKIN, [(SPINE, (side * arm, shoulder - spine, -0.05), a[0]), (elbow, (0, 0, 0), a[1]), (wrist, (0, 0, 0), a[2])], 10, d)
        s.ball(SKIN, wrist, (side * 0.9, 0, 0), (a[3], a[3] * 0.88, a[3] * 0.95), 10, 6)
        s.ball(SKIN, wrist, (side * 0.75, 0.3, a[3] * 0.72), (a[3] * 0.5, a[3] * 0.42, a[3] * 0.45), 8, 4)      # thumb
    # legs and shoes
    for side, ankle in ((1, 4), (-1, 7)):
        out = 0.75 if big else 1.15
        s.tube(PANTS, [(BODY, (side * (ankle_x + 0.4), low + 1.6 - hips, 0.2), 1.9 if big else 1.6), (ankle, (side * 0.3, 0.55, 0), 1.35 if big else 1.15)], 10, (0, -1, 0))
        w, h, l = (2.35, 3.3, 3.45) if big else (2.1, 2.65, 3.1)
        s.round([SHOE] * 6 + [SOLE] * 3, ankle, (side * out, -ankle_y, 0.75), same,
                [(max(0.0, a), max(0.0, b), max(0.0, c), t) for a, b, c, t in smooth([(h, 0.0, 0.0, pi / 2), (h * 0.9, w * 0.62, l * 0.6, 1.0), (h * 0.62, w * 0.95, l * 0.93, 0.45), (h * 0.25, w, l, 0.0), (0.05, w * 0.88, l * 0.9, -0.5)], 2)] + [(0.0, 0.0, 0.0, -pi / 2)], 14)
    return s


def local(bone, v): return tuple(dot(v, a) for a in AXES[bone])


def main():
    here = Path(__file__).resolve().parent
    # dots for one unit of the bones, and heads four times as small: a corner reaches 8 units at most. Small Mario of the DS is a little
    # smaller than the one the Toad was measured beside: so is this head
    shapes = [("BIG_BODY", body(True), 1.08), ("SMALL_BODY", body(False), 0.6815), ("BIG_HEAD", head(True), 1.8 * 4), ("SMALL_HEAD", head(False), 0.9834 * 4 / 0.93)]
    if len(sys.argv) > 2 and sys.argv[1] == "--rest":      # for a picture of him standing with his arms out: all corners above the ground
        out = {}
        for key, big, parts in (("big", True, (0, 2)), ("small", False, (1, 3))):
            spine, hips, ay, ax, joint, el, wr, sh = (7.69, 6.64, 1.48, 1.56, 12.3, 4.7, 7.0, 10.88) if big else (4.85, 4.19, 0.93, 0.98, 7.76, 3.9, 5.6, 6.6)
            at = {BODY: (0, hips, 0), SPINE: (0, spine, 0), HEAD: (0, joint, 0), 4: (ax, ay, 0), 7: (-ax, ay, 0), 10: (el, sh, 0), 11: (wr, sh, 0), 13: (-el, sh, 0), 14: (-wr, sh, 0)}
            out[key] = [[c, [list(add(p, at[b])) + list(n) for b, p, n in corners]] for i in parts for c, corners in shapes[i][1].strips]
        Path(sys.argv[2]).write_text(json.dumps(out)); return
    c = ["// Made by toad_shape.py, not by hand: the Toad of players 3 and 4. {colour | corners << 8}, then for each corner x | y << 16, z | bone << 16, normal.", ""]
    g = ["class_name ToadShape", "## Made by core/coop/toad_shape.py, not by hand: the Toad of players 3 and 4 for the menus. A strip: colour, corners, then for each corner",
         "## bone, place and normal, given from the joint of the bone in its own directions. Drawn by toad_figure.gd.", ""]
    for name, shape, size in shapes:
        words, plain, tris = [], [], 0
        for colour, corners in shape.strips:
            words.append(colour | len(corners) << 8); plain += [colour, len(corners)]
            tris += len(corners) - 2
            for bone, p, n in corners:
                q = mul(local(bone, p), 1 / size); m = local(bone, unit(n))
                b = 0 if bone == HEAD else bone
                x = [round(v * 4096) for v in q]
                assert all(abs(v) < 32768 for v in x), (name, q)
                words += [(x[0] & 0xffff) | (x[1] & 0xffff) << 16, (x[2] & 0xffff) | b << 16]
                k = [max(-511, min(511, round(v * 511))) & 1023 for v in m]
                words.append(k[0] | k[1] << 10 | k[2] << 20)
                plain += [b] + [round(v, 3) for v in q] + [round(v, 2) for v in m]
        print(name, len(shape.strips), "strips", tris, "triangles")
        c += [f"const u32 {name}[] = {{"] + ["    " + ", ".join(f"0x{w:x}" for w in words[i:i + 12]) + "," for i in range(0, len(words), 12)] + ["};", ""]
        g += [f"const {name} := [{', '.join(('%g' % v) for v in plain)}]"]
    flat = lambda who: [PLAIN[i] for i in range(8)] + [v for o in OUTFITS[who] for v in outfit(o)]
    c += ["// Colours: 8 for all, then those of each outfit (cap, spots, vest, its edge, trousers, their lower half, the shades of the cap), of Yellow Toad and Blue Toad", f"const u32 COLOURS[2][{8 + 5 * (6 + len(TONES))}] = {{"]
    c += ["    {" + ", ".join(f"0x{v:06x}" for v in flat(w)) + "}," for w in (0, 1)] + ["};", ""]
    g += ["", "## 8 for all, then those of each outfit (cap, spots, vest, its edge, trousers, their lower half, the shades of the cap), of Yellow Toad and Blue Toad", "const COLOURS := ["]
    g += ["\t[" + ", ".join(f"0x{v:06x}" for v in flat(w)) + "]," for w in (0, 1)] + ["]", ""]
    (here / "toad_shape.inl").write_text("\n".join(c), encoding="utf-8", newline="\n")
    (here.parents[1] / "scripts/ui/kit/toad_shape.gd").write_text("\n".join(g), encoding="utf-8", newline="\n")


if __name__ == "__main__": main()
