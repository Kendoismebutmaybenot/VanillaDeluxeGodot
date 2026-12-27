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
SKIN, EYE, GLINT, MOUTH, SHOE, SKIN_LOW, SOLE, FREE7, CAP, SPOT, VEST, TRIM, PANTS = range(13)
PLAIN = {SKIN: 0xffba90, EYE: 0x1a1a20, GLINT: 0x9a9aa4, MOUTH: 0x8a4e34, SHOE: 0x8a4427, SKIN_LOW: 0xf4a878, SOLE: 0x723620, FREE7: 0}
# Cap, spots, vest, its edge, trousers: usual, fire, ice, propeller, acorn. Yellow Toad, then Blue Toad
OUTFITS = [
    [(0xf2f3f8, 0xffa814, 0xffa800, 0xc86400, 0xf2f3f8), (0xffba1e, 0xfa2030, 0xd8082c, 0xffac14, 0xd8082d), (0xffe000, 0x7098ff, 0x1eb4e8, 0xffffff, 0x26a8d8),
     (0xffa601, 0xffffff, 0xffa602, 0xffffff, 0xffa603), (0xffa804, 0xffe29a, 0x6e5a48, 0xffffff, 0x50463e)],
    [(0xf2f3f8, 0x0a12f6, 0x0808d4, 0xffac14, 0xf2f3f8), (0x1a7af0, 0xff2414, 0xd8082e, 0xffac14, 0xd8082f), (0x085ef8, 0x7098ff, 0x1eb4e9, 0xffffff, 0x26a8d9),
     (0x1044ac, 0xffffff, 0x1044ad, 0xffffff, 0x1044ae), (0x0a30c4, 0xccd2e0, 0x6e5a49, 0xffffff, 0x50463f)],
]

# Soft shadows: how much of the sky each corner of him sees, standing with his arms out. 0 = all of it .. 255. Between the corners it
# changes evenly. The 3D styles and the menus show it, a picture in the size of the DS has the plain colours.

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
                ru, rw = r if isinstance(r, tuple) else (r, r)
                q = add(mul(u, cos(a) * ru), mul(w, sin(a) * rw))
                row.append((bone, add(p, q), unit(add(mul(u, cos(a) / ru), mul(w, sin(a) / rw)))))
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
    fy, fr = (16.9, (4.75, 4.65, 5.0)) if big else (10.35, (4.82, 3.75, 4.9))
    s.ball(SKIN, HEAD, (0, y(fy), 0.1), fr, 18, 10, 0.8, -1.0)
    # cap: a dome that leans back, with a lip that goes in below
    cy, cz, r, h = (22.25, -2.7, 9.6, 9.35) if big else (14.35, -1.5, 8.5, 8.1)
    lean = tilted(20 if big else 22)
    ring = [(1.0, 0.0, 90), (0.94, 0.36, 72), (0.755, 0.69, 50), (0.45, 0.915, 27), (0.08, 1.0, 3), (-0.2, 0.975, -22), (-0.385, 0.86, -48), (-0.485, 0.68, -72), (-0.50, 0.52, -92)]
    ring = smooth(ring, 2) + [(-0.36, 0.26, -120)]          # the last one closes it inside the head
    s.round(CAP, HEAD, (0, y(cy), cz), lean, [(a * h, b * r, b * r * 0.98, radians(t)) for a, b, t in ring], 24)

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
        k = 24
        inner = [at(-2 * pi * i / k, size * 0.3) for i in range(k + 1)]
        s.grid(SPOT, [inner] + [[at(-2 * pi * i / k, size * q) for i in range(k + 1)] for q in (0.68, 1.0)], True)
        mid = at(0, 0)
        for i in range(0, k, 2): s.strips.append((SPOT, [inner[i], mid, inner[i + 1], inner[i + 2]]))
    # eyes and mouth lie on the face
    def on_face(x, h_, more=0.1):
        yy = (h_ - fy) / (fr[1] + more); xx = x / (fr[0] + more)
        z = (fr[2] + more) * sqrt(max(0.0, 1 - xx * xx - yy * yy))
        return (x, y(h_), 0.1 + z)
    front = lambda p: unit((p[0] * 0.3, 0.1, 1))
    ex, ey, ew, eh = (1.82, 17.6, 0.47, 1.0) if big else (1.94, 10.85, 0.52, 0.97)
    for side in (-1, 1):
        s.patch(EYE, HEAD, on_face(side * ex, ey, 0.14), [on_face(side * ex + ew * cos(-2 * pi * i / 16), ey + eh * sin(-2 * pi * i / 16)) for i in range(16)], front)
        s.patch(GLINT, HEAD, on_face(side * ex + 0.03, ey + eh * 0.42, 0.22), [on_face(side * ex + 0.03 + 0.16 * cos(-2 * pi * i / 8), ey + eh * 0.42 + 0.3 * sin(-2 * pi * i / 8), 0.21) for i in range(8)], front)
    mw, my, md = (1.92, 15.35, 0.62) if big else (1.95, 9.3, 0.52)
    line = []
    for i in range(9):
        x = -mw + 2 * mw * i / 8
        h_ = my + md * ((x / mw) ** 2 - 1) * 0.9
        thick = 0.15 * (1 - 0.45 * abs(x / mw) ** 3)
        for k in (1, -1): line.append((HEAD, on_face(x, h_ + k * thick, 0.07), front((x, 0, 0))))
    s.strips.append((MOUTH, line))
    return s


def body(big):
    s = Shape("body")
    same = lambda p: p
    spine, hips, ankle_y, ankle_x = (7.69, 6.64, 1.48, 1.56) if big else (4.85, 4.19, 0.93, 0.98)
    shoulder = 11.05 if big else 6.6
    y = lambda v: v - spine
    # trousers: [height, half width, middle in depth, half depth]. The lower half hangs on the hips
    rings = ([(10.1, 0.0, 0.5, 0.0), (10.0, 1.7, 0.6, 1.9), (9.4, 3.3, 0.6, 3.1), (8.4, 4.6, 0.55, 3.95), (7.2, 5.15, 0.5, 4.3), (6.0, 5.22, 0.45, 4.35), (4.9, 5.0, 0.35, 4.05), (3.9, 4.45, 0.2, 3.45),
              (3.1, 3.4, 0.1, 2.7), (2.7, 1.8, 0.0, 1.5), (2.6, 0.0, 0.0, 0.0)] if big else
             [(6.45, 0.0, 0.4, 0.0), (6.4, 1.3, 0.4, 1.4), (6.0, 2.6, 0.4, 2.4), (5.3, 3.6, 0.35, 3.05), (4.5, 4.0, 0.35, 3.32), (3.7, 4.0, 0.3, 3.3), (3.0, 3.75, 0.2, 3.0), (2.4, 3.2, 0.1, 2.5),
              (1.95, 2.3, 0.05, 1.8), (1.75, 1.2, 0.0, 1.0), (1.7, 0.0, 0.0, 0.0)])
    rows = []
    for k, (h, w, mz, d) in enumerate(rings):
        up, down = rings[max(0, k - 1)], rings[min(len(rings) - 1, k + 1)]
        tilt = pi / 2 if k == 0 else -pi / 2 if k == len(rings) - 1 else -asin(max(-1, min(1, (up[1] - down[1]) / sqrt((up[1] - down[1]) ** 2 + (up[0] - down[0]) ** 2 + 1e-9))))
        w, d = max(w, 0.0), max(d, 0.0)
        bone, base = (SPINE, spine) if h > rings[0][0] * 0.62 else (BODY, hips)
        row = []
        for i in range(17):
            a = 2 * pi * i / 16
            m = unit((sin(a) / max(w, 0.3), 0, cos(a) / max(d, 0.3)))
            row.append((bone, (w * sin(a), h - base, mz + d * cos(a)), unit((m[0] * cos(tilt), sin(tilt), m[2] * cos(tilt)))))
        rows.append(row)
    s.grid(PANTS, rows)
    # chest under the open vest
    ch, cr = (10.6, (3.1, 2.4, 2.9)) if big else (6.35, (2.75, 1.55, 2.35))
    s.ball(SKIN, SPINE, (0, y(ch), 0.35), cr, 14, 6, 0.97, -0.5)
    # vest: open in front, more at the neck than at the hem, with an edge of the same width all around it
    n = 18
    rows = ([(12.55, 2.35, 2.05, 0.8, 47), (11.7, 3.25, 2.7, 0.55, 45), (10.5, 3.95, 3.2, 0.35, 42), (9.2, 4.75, 3.7, 0.28, 39), (8.1, 5.2, 4.2, 0.2, 37), (7.3, 5.42, 4.5, 0.1, 36)] if big else
            [(7.5, 2.1, 1.75, 0.8, 49), (6.95, 2.75, 2.2, 0.55, 46), (6.3, 3.2, 2.6, 0.35, 43), (5.6, 3.65, 3.0, 0.28, 40), (4.95, 3.95, 3.35, 0.2, 38), (4.5, 4.08, 3.55, 0.1, 37)])
    mz, edge, hem = (0.1, 0.72, 0.95) if big else (0.1, 0.58, 0.72)
    def on_vest(a, b, c, t, angle, more=0.0):
        q = (sin(angle) * (b + more), y(a), mz + cos(angle) * (c + more))
        return SPINE, q, unit((sin(angle) / b * cos(t), sin(t) / b, cos(angle) / c * cos(t)))
    s.grid(VEST, [[on_vest(a, b, c, t, radians(o) + (2 * pi - 2 * radians(o)) * i / n) for i in range(n + 1)] for a, b, c, t, o in rows])
    low = rows[-1]
    s.grid(TRIM, [[on_vest(h, low[1] - 0.03 * k, low[2] - 0.03 * k, 0.1, radians(low[4]) - 0.03 + (2 * pi - 2 * radians(low[4]) + 0.06) * i / n, more) for i in range(n + 1)]
                  for k, (h, more) in enumerate(((low[0] + hem, 0.04), (low[0] + hem - 0.06, 0.2), (low[0] - 0.02, 0.22), (low[0] - 0.12, 0.02)))])
    for side in (-1, 1):
        strip = []
        for a, b, c, t, o in rows:
            w = radians(o); wide = edge / b
            strip.append([on_vest(a, b, c, t, side * (w + q), more) for q, more in ((-0.05, 0.0), (-0.03, 0.18), (wide - 0.03, 0.18), (wide, 0.02))])
        s.grid(TRIM, strip, side < 0)
    # arms: from the shoulder, which belongs to the spine, over elbow and wrist. His own are longer than those of the brothers whose joints
    # they hang on, so elbow and wrist sit a little beyond the joints. Half height, half depth
    e, w, f = (0.25, 0.45, 1.62) if big else (0.85, 1.3, 2.95)
    a = ((1.0, 1.12), (0.9, 1.05), (0.76, 0.94)) if big else ((0.82, 0.86), (0.79, 0.88), (0.69, 0.81))
    fist = (1.12, 0.98, 1.3) if big else (0.96, 0.87, 1.14)
    root = 2.1 if big else 1.55
    for side, elbow, wrist in ((1, 10, 11), (-1, 13, 14)):
        d = (side, 0, 0)
        s.tube(SKIN, [(SPINE, (side * root, shoulder - spine, -0.1), a[0]), (elbow, (side * (e - (1.6 if big else 1.2)), 0.1, 0), a[0]), (elbow, (side * e, 0.05, 0), a[1]), (wrist, (side * w, 0, 0), a[2]), (wrist, (side * (f - fist[0] * 0.55), 0, 0.05), a[2])], 10, d)
        s.ball(SKIN, wrist, (side * (f - 0.1), 0, 0.05), (fist[0] * 0.92, fist[1], fist[2]), 12, 6)
        for k in range(4):                                     # four fingers, curled in
            s.ball(SKIN, wrist, (side * (f + fist[0] * 0.42), -0.04, 0.05 + fist[2] * (k - 1.5) * 0.47), (fist[0] * 0.56, fist[1] * 0.8, fist[2] * 0.265), 6, 4)
        s.ball(SKIN, wrist, (side * (f + fist[0] * 0.05), fist[1] * 0.12, 0.05 + fist[2] * 0.93), (fist[0] * 0.66, fist[1] * 0.42, fist[2] * 0.27), 6, 4)      # thumb
    # legs and shoes: the shoes meet in the middle
    for side, ankle in ((1, 4), (-1, 7)):
        out, mz = (0.86, 0.7) if big else (1.18, 0.6)
        s.tube(PANTS, [(BODY, (side * (ankle_x + 0.3), (4.2 if big else 2.7) - hips, 0.1), 2.0 if big else 1.6), (ankle, (side * 0.35, 1.0 if big else 0.75, 0.1), 1.6 if big else 1.35)], 10, (0, -1, 0))
        w, h, l = (2.4, 3.75, 3.5) if big else (2.14, 3.0, 3.1)
        prof = [(1.0, 0.0, pi / 2), (0.965, 0.42, 1.25), (0.84, 0.76, 0.85), (0.6, 0.96, 0.4), (0.33, 1.0, 0.0), (0.12, 0.95, -0.35), (0.0, 0.86, -0.7)]
        prof = [(max(0.0, q), max(0.0, b), t) for q, b, t in prof]
        s.round([SHOE] * (len(prof) - 2) + [SOLE] * 2, ankle, (side * out, -ankle_y, mz), same, [(q * h, b * w, b * l, t) for q, b, t in prof] + [(0.0, 0.0, 0.0, -pi / 2)], 16)
    return s


# Where the joints are while he stands with his arms out, for the shadows and for pictures
def joints(big):
    spine, hips, ay, ax, head_, el, wr, sh = (7.69, 6.64, 1.48, 1.56, 12.3, 5.22, 7.25, 10.88) if big else (4.85, 4.19, 0.93, 0.98, 7.76, 3.29, 4.57, 6.6)
    return {BODY: (0, hips, 0), SPINE: (0, spine, 0), HEAD: (0, head_, 0), 4: (ax, ay, 0), 7: (-ax, ay, 0), 10: (el, sh, 0), 11: (wr, sh, 0), 13: (-el, sh, 0), 14: (-wr, sh, 0)}


def shadows(parts, at, reach):
    """{(bone, place, normal): 0..255} for all corners of the parts"""
    import numpy as np
    flat = (SPOT, EYE, GLINT, MOUTH)                             # lie on something and take no light from it
    tris = []
    for part in parts:
        for colour, c in part.strips:
            if colour in flat: continue
            p = [add(q[1], at[q[0]]) for q in c]
            tris += [(p[i], p[i + 1], p[i + 2]) for i in range(len(c) - 2)]
    t = np.array(tris, np.float32); a, e1, e2 = t[:, 0], t[:, 1] - t[:, 0], t[:, 2] - t[:, 0]
    keep = np.linalg.norm(np.cross(e1, e2), axis=1) > 1e-6; a, e1, e2 = a[keep], e1[keep], e2[keep]
    count = 64; golden = pi * (3 - sqrt(5)); out = {}
    for part in parts:
        for colour, c in part.strips:
            for corner in c:
                if corner in out: continue
                m, n = add(corner[1], at[corner[0]]), unit(corner[2])
                u = unit((n[1], -n[0], 0.0)) if abs(n[2]) < 0.9 else unit((0.0, n[2], -n[1])); v = (n[1] * u[2] - n[2] * u[1], n[2] * u[0] - n[0] * u[2], n[0] * u[1] - n[1] * u[0])
                near = np.linalg.norm(a - np.array(m, np.float32), axis=1) < reach + 2.0; A, E1, E2 = a[near], e1[near], e2[near]
                d = np.array([add(mul(n, sqrt(1 - (k + 0.5) / count)), add(mul(u, sqrt((k + 0.5) / count) * cos(k * golden)), mul(v, sqrt((k + 0.5) / count) * sin(k * golden)))) for k in range(count)], np.float32)
                T = np.array(add(m, mul(n, 0.2)), np.float32) - A; q = np.cross(T, E1)
                h = np.cross(d[:, None, :], E2[None]); det = np.einsum('ij,kij->ki', E1, h); inv = 1 / np.where(np.abs(det) < 1e-7, np.inf, det)
                x = np.einsum('ij,kij->ki', T, h) * inv; z = np.einsum('kj,ij->ki', d, q) * inv; far = np.einsum('ij,ij->i', E2, q)[None] * inv
                hit = np.where((x > 0) & (z > 0) & (x + z < 1) & (far > 0.02) & (far < reach), 1 - far / reach, 0).max(axis=1)
                dark = min(1.0, float(hit.mean()) * 1.25 + max(0.0, -n[1]) * 0.16)       # what looks down gets less light, too
                out[corner] = 0 if colour in (EYE, GLINT, MOUTH) else round(dark * 255)
    return out


def local(bone, v): return tuple(dot(v, a) for a in AXES[bone])


def main():
    here = Path(__file__).resolve().parent
    # dots for one unit of the bones, and heads four times as small: a corner reaches 8 units at most. Small Mario of the DS is a little
    # smaller than the one the Toad was measured beside: so is this head
    shapes = [("BIG_BODY", body(True), 1.08), ("SMALL_BODY", body(False), 0.6815), ("BIG_HEAD", head(True), 1.8 * 4), ("SMALL_HEAD", head(False), 0.9834 * 4 / 0.93)]
    dark = {}
    for big, parts in ((True, (0, 2)), (False, (1, 3))):
        d = shadows([shapes[i][1] for i in parts], joints(big), 5.0 if big else 4.0)
        for i in parts: dark[i] = d
    if len(sys.argv) > 2 and sys.argv[1] == "--rest":      # for a picture of him standing with his arms out: all corners above the ground
        out = {}
        for key, big, parts in (("big", True, (0, 2)), ("small", False, (1, 3))):
            at = joints(big)
            colours = [PLAIN[k] for k in range(8)] + list(OUTFITS[int(sys.argv[3]) if len(sys.argv) > 3 else 1][0])
            out[key] = [[c, [list(add(p, at[b])) + list(n) + [dark[i][b, p, n]] for b, p, n in corners], colours[c]] for i in parts for c, corners in shapes[i][1].strips]
        Path(sys.argv[2]).write_text(json.dumps(out)); return
    c = ["// Made by toad_shape.py, not by hand: the Toad of players 3 and 4. {colour | corners << 8}, then for each corner x | y << 16, z | bone << 16 | shadow << 24, normal.", ""]
    g = ["class_name ToadShape", "## Made by core/coop/toad_shape.py, not by hand: the Toad of players 3 and 4 for the menus. A strip: colour, corners, then for each corner",
         "## bone, place, normal and shadow (0..255), given from the joint of the bone in its own directions. Drawn by toad_figure.gd.", ""]
    for number, (name, shape, size) in enumerate(shapes):
        words, plain, tris = [], [], 0
        for colour, corners in shape.strips:
            words.append(colour | len(corners) << 8); plain += [colour, len(corners)]
            tris += len(corners) - 2
            for bone, p, n in corners:
                q = mul(local(bone, p), 1 / size); m = local(bone, unit(n))
                b = 0 if bone == HEAD else bone
                x = [round(v * 4096) for v in q]
                assert all(abs(v) < 32768 for v in x), (name, q)
                low = dark[number][bone, p, n]
                words += [(x[0] & 0xffff) | (x[1] & 0xffff) << 16, (x[2] & 0xffff) | b << 16 | low << 24]
                k = [max(-511, min(511, round(v * 511))) & 1023 for v in m]
                words.append(k[0] | k[1] << 10 | k[2] << 20)
                plain += [b] + [round(v, 3) for v in q] + [round(v, 2) for v in m] + [low]
        print(name, len(shape.strips), "strips", tris, "triangles")
        c += [f"const u32 {name}[] = {{"] + ["    " + ", ".join(f"0x{w:x}" for w in words[i:i + 12]) + "," for i in range(0, len(words), 12)] + ["};", ""]
        g += [f"const {name} := [{', '.join(('%g' % v) for v in plain)}]"]
    flat = lambda who: [PLAIN[i] for i in range(8)] + [v for o in OUTFITS[who] for v in o]
    c += ["// Colours: 8 for all, then 5 for each outfit (cap, spots, vest, its edge, trousers), of Yellow Toad and Blue Toad", f"const u32 COLOURS[2][{8 + 5 * 5}] = {{"]
    c += ["    {" + ", ".join(f"0x{v:06x}" for v in flat(w)) + "}," for w in (0, 1)] + ["};", ""]
    g += ["", "## 8 for all, then 5 for each outfit (cap, spots, vest, its edge, trousers), of Yellow Toad and Blue Toad", "const COLOURS := ["]
    g += ["\t[" + ", ".join(f"0x{v:06x}" for v in flat(w)) + "]," for w in (0, 1)] + ["]", ""]
    (here / "toad_shape.inl").write_text("\n".join(c), encoding="utf-8", newline="\n")
    (here.parents[1] / "scripts/ui/kit/toad_shape.gd").write_text("\n".join(g), encoding="utf-8", newline="\n")


if __name__ == "__main__": main()
