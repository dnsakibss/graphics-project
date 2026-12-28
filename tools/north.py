"""What tools/make_dhaka.py needs for the airport and 300 Feet Road: the underpasses, bridges, canals and runway markings.

The runway, taxiways, aprons, gates and outlines of the terminals come from the map data, and so do all roads and
footpaths. The depth of the underpasses, the height of the bridges and the apron of Terminal 3 are set by hand here.
"""
import math
import numpy as np, shapely
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import linemerge, unary_union

EXPRESS, LINK = 'July 36 Expressway', 'Purbachal Link Road'
START, END = 90.4236, 90.5455            # 300 Feet Road between the ramps of the Kuril flyover and the bypass
TRENCH = [(90.4452, 90.4503, 95), (90.4551, 90.4598, 90), (90.4940, 90.4989, 60), (90.5045, 90.5094, 60)]  # underpasses: ends, and half the level part
DEPTH = 5.8
BRIDGES = [(90.4766, 90.4806, 4.6), (90.4866, 90.4880, 1.8), (90.5020, 90.5028, 1.8), (90.5147, 90.5156, 1.8)]  # rivers and khals
CANAL = (90.4245, 90.4752)
ARCH = 1.7                               # how high the arched bridges rise over the canals


class Hundred:
    """300 Feet Road, measured along its middle from west to east."""

    def __init__(self, T, segments):
        self.T, name = T, lambda r: str((r['names'] or {}).get('primary'))
        L = [T(r['g']) for r in segments if r['subtype'] == 'road' and r['class'] == 'motorway' and 'জুলাই ৩৬' in name(r)]
        self.lane = unary_union(L); xs = lambda lon: T(Point(lon, 23.83)).x
        P = []
        for lon in np.arange(START, END, .0001):  # the middle of the two carriageways
            hit = LineString([(xs(lon), T(Point(0, 23.80)).y), (xs(lon), T(Point(0, 23.86)).y)]).intersection(self.lane)
            z = [q.y for q in getattr(hit, 'geoms', [hit]) if q.geom_type == 'Point']
            if len(z) >= 2: P.append((xs(lon), (min(z) + max(z)) / 2, abs(max(z) - min(z))))
        P = np.array(P); w = np.ones(9) / 9; pad = lambda v: np.convolve(np.pad(v, 4, 'edge'), w, 'valid')
        self.axis = LineString(np.column_stack([P[:, 0], pad(P[:, 1])])).simplify(.15); shapely.prepare(self.axis)
        self.S = lambda lon: self.axis.project(Point(xs(lon), P[np.argmin(np.abs(P[:, 0] - xs(lon))), 1]))
        s = np.array([self.axis.project(Point(*p[:2])) for p in P]); d = np.gradient(P[:, 1], P[:, 0]); gap = pad(np.minimum(P[:, 2] * np.cos(np.arctan(d)), 24))
        self.apart = lambda v: np.interp(v, s, gap)            # between the centre lines of the two carriageways
        self.trench = [(self.S(a), self.S(b), f) for a, b, f in TRENCH]; self.bridge = [(self.S(a), self.S(b), h) for a, b, h in BRIDGES]
        walks = unary_union([T(r['g']) for r in segments if r['subtype'] == 'road' and r['class'] in ('pedestrian', 'footway') and r['g'].intersects(box(START, 23.82, .002 + CANAL[1], 23.84))])
        self.canals = [self.canal(walks, side) for side in (1, -1)]
        self.water = unary_union([Polygon([p[:2] for p in c] + [p[2:] for p in c[::-1]]).buffer(0) for c in self.canals])

    def at(self, s):
        a, b = self.axis.interpolate(max(s - 2, 0)), self.axis.interpolate(min(s + 2, self.axis.length)); d = np.array([b.x - a.x, b.y - a.y]); d /= np.hypot(*d)
        return np.array(self.axis.interpolate(s).coords[0]), d, np.array([d[1], -d[0]])

    def canal(self, walks, side):
        """The strip of water between the two footpaths on one side."""
        s0, s1 = self.S(CANAL[0]), self.S(CANAL[1]); out = []; S = np.arange(s0, s1, 12.)
        for s in S:
            c, d, n = self.at(s); ray = LineString([c + n * side * 24, c + n * side * 84]); hit = ray.intersection(walks)
            v = sorted(Point(c).distance(q) for q in getattr(hit, 'geoms', [hit]) if q.geom_type == 'Point'); best = None
            for i, a in enumerate(v):
                for b in v[i + 1:]:
                    if 24 < b - a < 40 and (best is None or abs(b - a - 33) < abs(best[1] - best[0] - 33)): best = (a, b)
            out.append(best or (np.nan, np.nan))
        out = np.array(out)
        for k in (0, 1):
            ok = ~np.isnan(out[:, k]); out[:, k] = np.interp(S, S[ok], out[ok, k])
            v = np.pad(out[:, k], 4, 'edge'); out[:, k] = np.median(np.stack([v[i:i + len(S)] for i in range(9)]), 0); v = np.pad(out[:, k], 3, 'edge'); out[:, k] = np.convolve(v, np.ones(7) / 7, 'valid')
        print('canal', 'north' if side < 0 else 'south', 'from', out[:, 0].min().round(1), 'to', out[:, 1].max().round(1), 'm from the middle')
        r = []
        for s, (a, b) in zip(S, out):
            c, d, n = self.at(s); r.append((*(c + n * side * (a + 2.4)), *(c + n * side * (b - 2.4))))
        return r

    def height(self, s):
        """Of the expressway itself."""
        y = self.over(s)
        for a, b, f in self.trench:
            m = (a + b) / 2; t = (abs(s - m) - f) / ((b - a) / 2 - f)
            if t < 1: t = max(t, 0); y = -DEPTH * (1 - t * t * (3 - 2 * t))
        return y

    def over(self, s, slope=.04):
        """Of everything that runs along with it over a bridge."""
        y = 0
        for a, b, h in self.bridge:
            t = max(a - s, s - b, 0) * slope / h
            if t < 1: y = max(y, h * (1 - t * t * (3 - 2 * t)))
        return y

    def cut(self, s): return any(a < s < b for a, b, f in self.trench)

    def side(self, s):  # from the middle to the wall of the underpass
        return self.apart(s) / 2 + self.half(s) + .7

    def half(self, s): return 7.3 if s < self.bridge[0][0] else 5.5   # four lanes each way as far as the Balu river, then three

    def fix(self, nodes, edges, names):
        """Before heights are worked out: what is a bridge here and what is not."""
        self.main, self.along = set(), set(); ex = {names.index(n) for n in (EXPRESS,) if n in names}; ln = {names.index(n) for n in (LINK, EXPRESS) if n in names}
        for k, q in enumerate(edges):
            a, b = nodes[q[0]], nodes[q[1]]; m = Point((a[0] + b[0]) / 2, (a[1] + b[1]) / 2); d = m.distance(self.axis); s = self.axis.project(m)
            if d > 95 or s < 1 or s > self.axis.length - 1: continue
            v = self.at(s)[1]; L = math.hypot(b[0] - a[0], b[1] - a[1]) + 1e-9; turn = abs((b[0] - a[0]) * v[0] + (b[1] - a[1]) * v[1]) / L
            line = LineString([a[:2], b[:2]]); q[8] = 0
            if q[6] in ex: self.main.add(k); q[5] = 0
            elif q[6] in ln or q[3] >= 4 and d < 46 or turn > .9 and d < 40: self.along.add(k); q[5] = 0
            elif line.intersects(self.water): q[5] = 1
            elif d < 46: q[5] = 0
        for k in self.main | self.along:
            m = self.axis.project(Point((nodes[edges[k][0]][0] + nodes[edges[k][1]][0]) / 2, (nodes[edges[k][0]][1] + nodes[edges[k][1]][1]) / 2))
            if any(a - 4 < m < b + 4 for a, b, h in self.bridge): edges[k][5] = 1

    def widths(self, nodes, edges, half):
        for k in self.main | self.along:
            s = self.axis.project(Point(nodes[edges[k][0]][:2]))
            if k in self.main: half[k] = self.half(s)
            elif edges[k][3] >= 4 and edges[k][4]: half[k] = 5.4 if s < self.bridge[0][0] and edges[k][6] else 4.2

    def heights(self, nodes, edges, Y):
        """After: gives every point its place, and marks the pieces that lie in an underpass."""
        p = {i: Point(nodes[i][:2]) for k in range(len(edges)) for i in edges[k][:2]}; done = set()
        for k in self.main:
            for i in edges[k][:2]: nodes[i][2] = self.height(self.axis.project(p[i])); done.add(i)
        for k in self.along:
            for i in edges[k][:2]:
                if i not in done: nodes[i][2] = self.over(self.axis.project(p[i])); done.add(i)
        for k in self.main:
            if min(nodes[edges[k][0]][2], nodes[edges[k][1]][2]) < -.05: edges[k][5] = 3
        arches = [k for k, q in enumerate(edges) if q[5] == 1 and k not in self.main | self.along and LineString([nodes[q[0]][:2], nodes[q[1]][:2]]).intersects(self.water)]
        for k in arches:
            for i in edges[k][:2]:
                if i in done: continue
                d = p[i].distance(self.water.boundary) if self.water.contains(p[i]) else 0; nodes[i][2] = ARCH * math.sin(min(d / 15, 1) * math.pi / 2); done.add(i)
        lid = shapely.prepared.prep(unary_union(self.holes()))
        for k, q in enumerate(edges):   # the streets that cross an underpass
            if k in self.main or k in arches: continue
            if lid.intersects(LineString([nodes[q[0]][:2], nodes[q[1]][:2]])): q[5] = 1; nodes[q[0]][2] = max(0, nodes[q[0]][2]); nodes[q[1]][2] = max(0, nodes[q[1]][2])
        print('300 Feet:', round(self.axis.length), 'm,', len(self.main), 'pieces,', len(arches), 'arched pieces')

    def stations(self, a, b): return np.linspace(a, b, max(2, int((b - a) / 10) + 1))

    def holes(self):
        r = []
        for a, b, f in self.trench:
            L, R = [], []
            for s in self.stations(a, b): c, d, n = self.at(s); w = self.side(s); L.append(c - n * w); R.append(c + n * w)
            r.append(Polygon(L + R[::-1]))
        return r

    def cuts(self):
        """Pieces of ground that are missing: kind (0 underpass, 1 canal), then left, right and bottom at both ends."""
        r = []
        for a, b, f in self.trench:
            q = []
            for s in self.stations(a, b): c, d, n = self.at(s); w = self.side(s); q.append((*(c - n * w), *(c + n * w), self.height(s)))
            r += [(0, *u, *v) for u, v in zip(q, q[1:])]
        for c in self.canals: r += [(1, *u, -2.6, *v, -2.6) for u, v in zip(c, c[1:])]
        return r

    def footbridges(self, segments):
        """Steel bridges for people over 300 Feet Road and Airport Road: their two ends."""
        T = self.T; big = unary_union([T(r['g']) for r in segments if r['subtype'] == 'road' and r['class'] in ('motorway', 'trunk', 'primary') and r['g'].intersects(box(90.385, 23.79, 90.55, 23.87))]); r = []
        for q in segments:
            if q['subtype'] != 'road' or q['class'] not in ('footway', 'pedestrian', 'steps') or not any((v['value'] or 0) > 0 for v in q['level_rules'] or []) or not q['g'].intersects(box(90.385, 23.79, 90.55, 23.87)): continue
            g = T(q['g']); a, b = np.array(g.coords[0]), np.array(g.coords[-1]); L = np.hypot(*(b - a))
            if L < 24 or L > 160 or g.length > L * 1.15: continue
            hit = LineString([a, b]).intersection(big); n = len(getattr(hit, 'geoms', [hit])) if not hit.is_empty else 0
            if n >= 2 and not any(np.hypot(*(a + b - c - d)) < 40 for c, d in r): r.append((a, b))
        print(len(r), 'footbridges'); return r


# ---------------------------------------------------------------- the airport, in metres along and across the runway
class Airport:
    def __init__(self, T, infra):
        self.T = T; run = next(T(r['g']) for r in infra if r['class'] == 'runway' and r['g'].intersects(box(90.385, 23.83, 90.41, 23.86)))
        c = np.array(run.coords); c = c[np.argsort(-c[:, 1])]; A, B = c[0], c[-1]; self.O = (A + B) / 2; self.L = np.hypot(*(B - A)) / 2; self.d = (B - A) / self.L / 2; self.n = np.array([self.d[1], -self.d[0]])
        if self.n @ (np.array(T(Point(90.411, 23.843)).coords[0]) - self.O) < 0: self.n = -self.n
        self.infra = [r for r in infra if r['g'].intersects(box(90.386, 23.829, 90.419, 23.863))]
        self.field = self.xy(box(-1760, -480, 1700, 830)); self.solid = self.xy(unary_union([box(-1900, 414, -1790, 815), box(-1770, 822, -1660, 880), box(-1583, 880, -895, 960), box(-798, 830, -690, 932),
                                                                                             box(-295, 828, 290, 982), box(206, 962, 255, 1030), box(380, 760, 1560, 1000), box(466, 990, 1204, 1322)]))

    def uv(self, g): return shapely.transform(g, lambda c: np.column_stack([(c - self.O) @ self.d, (c - self.O) @ self.n]))
    def xy(self, g): return shapely.transform(g, lambda c: self.O + c[:, :1] * self.d + c[:, 1:2] * self.n)

    def paving(self):
        """(kind, polygon) pairs: 0 runway, 1 taxiway, 2 concrete apron, 3 white paint, 4 yellow paint, 5 paved square."""
        L = self.L; out = []; run = box(-L, -23, L, 23); taxi, yellow, aprons = [], [], []
        for r in self.infra:
            g = self.uv(self.T(r['g']))
            if r['class'] == 'apron': aprons.append(g.buffer(0))
            if r['class'] != 'taxiway' or g.geom_type != 'LineString': continue
            yellow.append(g)
            if g.length > 100: taxi.append(g.buffer(11.5, quad_segs=4))
        aprons.append(box(384, 800, 1545, 1051)); links = [LineString([(u, 549), (u, 830)]) for u in (632, 1109, 1500)]
        # curves where the new taxiways meet the old one
        for g in links:
            taxi.append(g.buffer(11.5)); u = g.coords[0][0]; yellow.append(g)
            for k in (-1, 1): yellow.append(LineString([(u + k * 42 * (1 - math.sin(t)), 549 + 42 * (1 - math.cos(t))) for t in np.linspace(0, math.pi / 2, 9)]))
        lane = [LineString([(400, 842), (1530, 842)])]; yellow += lane
        taxi = unary_union(taxi).buffer(14).buffer(-14); aprons = unary_union(aprons).buffer(6).buffer(-6)
        self.stands = [(u + 3.2, v + 6.4) for u, v in [(-41, 815), (31, 809), (104, 808), (178, 815), (252, 816), (-115, 813), (-188, 815)]] + [(u + 3.2, v + 6.4) for u, v in [(696, 1020), (769, 1023), (838, 1015), (918, 1015), (984, 1017), (1103, 1014)]]
        for u, v in self.stands: yellow.append(LineString([(u, 702 if v < 900 else 842), (u, v - 2)]))
        for u in range(-930, -640, 72): yellow.append(LineString([(u, 736 if u > -600 else 640), (u, 800)]))
        out.append((1, box(-L - 60, -30, L + 60, 30).difference(run))); out.append((0, run)); out.append((1, taxi.difference(box(-L - 60, -30, L + 60, 30)).difference(aprons))); out.append((2, aprons))
        W = []
        for e in (-1, 1):      # threshold bars, numbers, aiming point and touchdown zone at both ends
            for i in range(6):
                for k in (-1, 1): W.append(box(*sorted((e * (L - 6), e * (L - 36)))[:1], k * (2.6 + i * 3.6) - .9, sorted((e * (L - 6), e * (L - 36)))[1], k * (2.6 + i * 3.6) + .9))
            for k in (-1, 1):
                rect = lambda a, b, c, w: W.append(box(min(e * (L - a), e * (L - b)), min(k * c, k * (c + w)), max(e * (L - a), e * (L - b)), max(k * c, k * (c + w))))
                rect(400, 460, 9, 9)
                for at, n in ((150, 3), (300, 3), (600, 2), (750, 2), (900, 1)):
                    for i in range(n): rect(at, at + 22.5, 9 + i * 3.3, 1.8)
            W += self.digits('14' if e < 0 else '32', e, L - 48)
        for u in np.arange(-L + 80, L - 110, 50): W.append(box(u, -.45, u + 30, .45))
        for k in (-1, 1): W.append(box(-L, k * 22 - .45, L, k * 22 + .45))
        out.append((3, unary_union(W)))
        Yl = unary_union([g.buffer(.16, cap_style='flat') for g in yellow]).difference(box(-L, -23, L, 23)); edge = unary_union([taxi, aprons]).buffer(-.9); edge = edge.difference(edge.buffer(-.18)).difference(box(-L - 60, -40, L + 60, 40))
        out.append((4, unary_union([Yl, edge])))
        # the paved squares before the terminals: Terminal 3 with its car park, Terminals 1 and 2, the domestic and the VVIP terminal
        out.append((5, unary_union([box(600, 1236, 1062, 1332), box(-86, 948, 196, 1012), box(-50, 1000, 60, 1066), box(94, 1000, 150, 1050), box(196, 944, 292, 990)]).difference(aprons)))
        return [(k, self.xy(g)) for k, g in out]

    def digits(self, text, e, at):
        """Numbers of 9 by 3 metres made of bars. They stand upright for a pilot who comes in over that end."""
        S = {'1': [(1.2, 0, 1.9, 9)], '4': [(2.1, 0, 2.8, 9), (0, 2.6, 3, 3.4), (0, 2.6, .7, 9)], '3': [(0, 0, 3, .8), (0, 4.1, 3, 4.9), (0, 8.2, 3, 9), (2.3, 0, 3, 9)],
             '2': [(0, 0, 3, .8), (0, 4.1, 3, 4.9), (0, 8.2, 3, 9), (2.3, 4.1, 3, 9), (0, 0, .7, 4.9)]}
        r = []
        for i, c in enumerate(text):
            for a, b, w, h in S[c]:
                x0, x1 = (-6.2 + i * 6.8 + a * 1.8), (-6.2 + i * 6.8 + w * 1.8); y0, y1 = b * 1.7, h * 1.7
                # the pilot over the north end (e -1) flies along +u with the right hand towards -n or +n, as the frame has it
                s = self.right(-e); u0, u1 = e * (at - 0) - e * y0, e * (at - 0) - e * y1; r.append(box(min(u0, u1), min(s * x0, s * x1), max(u0, u1), max(s * x0, s * x1)))
        return r

    def right(self, way):
        h = self.d * way; r = np.array([-h[1], h[0]])     # x points west on this map, so the right hand is the other way round
        return 1 if r @ self.n > 0 else -1
