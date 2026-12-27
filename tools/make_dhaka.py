"""Builds the big joined Dhaka map (maps/dhaka.city) with measured road widths, dividers, embankments and heights.

    pip install pyarrow shapely numpy mapbox_earcut rasterio
    python tools/make_dhaka.py fetch      # Overture Maps (built on OpenStreetMap) and Google building heights
    python tools/make_dhaka.py build

Roads, water, parks, building outlines: (c) OpenStreetMap contributors, Overture Maps Foundation. License: ODbL.
Building heights: Google Open Buildings 2.5D Temporal Dataset, 2023. License: CC BY 4.0.
What the data does not have is estimated: road widths come from the free space between the buildings on both
sides, the embankment height and the bridge heights are set by hand below.
"""
import glob, heapq, json, math, os, random, struct, sys, collections
import numpy as np, shapely
from shapely import STRtree
from shapely.geometry import LineString, Point, box
from scipy.spatial import cKDTree
from shapely.ops import substring, unary_union
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_city import CACHE, ENGLISH, HERE, RANK, RELEASE, label, polys, rects, triangles

BOX = (90.315, 23.700, 90.420, 23.813)
LON0, LAT0 = 90.372, 23.752
KY = 110950.; KX = 111320 * math.cos(math.radians(LAT0))
# half width in metres: narrowest and widest a street of this kind can be, and the usual value where nothing limits it
WIDTH = dict(motorway=(5, 7, 6), trunk=(4.2, 7.5, 5.2), primary=(4.2, 7.5, 6), secondary=(3.8, 7, 5.5), tertiary=(3.0, 5, 4),
             residential=(2.5, 3.6, 3), unclassified=(2.5, 4, 3), living_street=(2.5, 2.8, 2.5), service=(2.5, 3, 2.5))
BANK = {'Beribadh Road': 2.8, 'Mirpur Beribadh Road': 2.8, 'Sadarghat-Gabtoli Road': 2.8}  # raised roads, metres above the land
ENGLISH.update({'সদরঘাট - গাবতলী সড়ক': 'Beribadh Road', 'মিরপুর বেড়িবাধ সড়ক': 'Mirpur Beribadh Road', 'মোহাম্মদপুর বেড়িবাঁধ সংযোগ সড়ক': 'Mohammadpur Beribadh Link Road',
                'শের-ই-বাংলা মূল সড়ক': 'Sher-E-Bangla Road', 'নুরজাহান রোড': 'Nurjahan Road', 'সলিমুল্লাহ রোড': 'Salimullah Road',
                'ঢাকা-আরিচা মহাসড়ক': 'Dhaka-Aricha Highway', 'ঢাকা - আরিচা মহাসড়ক': 'Dhaka-Aricha Highway', 'দারুস সালাম রোড': 'Darus Salam Road'})
BIG_BRIDGE = 9.5   # deck height over a river that boats use
# places the jobs use
JOBS = [('DEPOT', 90.3747, 23.7465), ('GARAGE', 90.3668, 23.7570), ('CLINIC', 90.3815, 23.7510), ('STATION', 90.3752, 23.7560),
        ('LAKE', 90.3768, 23.7440), ('SATMASJID', 90.3690, 23.7440), ('TOWNHALL', 90.3665, 23.7590), ('ASADGATE', 90.3728, 23.7600),
        ('MANIKMIA', 90.3800, 23.7585), ('RINGROAD', 90.3595, 23.7630), ('BOSILA', 90.3555, 23.7500), ('RAYERBAZAR', 90.3620, 23.7450)]
# the spawn menu: group, name, longitude, latitude, minimum road rank to stand on
SPAWNS = [
    ('Mohammadpur', 'Mohammadpur Bus Stand', 90.3607, 23.7570, 3), ('Mohammadpur', 'Town Hall', 90.3663, 23.7597, 3),
    ('Mohammadpur', 'Asad Gate', 90.3728, 23.7604, 3), ('Mohammadpur', 'Ring Road', 90.3595, 23.7650, 3),
    ('Bosila and Beribadh', 'Bosila Mor (Beribadh)', 90.3564, 23.7560, 3), ('Bosila and Beribadh', 'Bosila Road', 90.3549, 23.7530, 3),
    ('Bosila and Beribadh', 'Bosila Bus Stop', 90.3476, 23.7451, 3), ('Bosila and Beribadh', 'Bosila Bridge', 90.3452, 23.7428, 3),
    ('Bosila and Beribadh', 'Rayer Bazar Boddho Bhumi', 90.3580, 23.7506, 3), ('Bosila and Beribadh', 'Dhaka Uddan', 90.3478, 23.7644, 3),
    ('Bosila and Beribadh', 'Chandrima Model Town', 90.3410, 23.7570, 1),
    ('Savar road and Mirpur', 'Gabtoli', 90.3438, 23.7834, 3), ('Savar road and Mirpur', 'Aminbazar Bridge', 90.3350, 23.7841, 3),
    ('Savar road and Mirpur', 'Aminbazar, Savar road', 90.3292, 23.7863, 3), ('Savar road and Mirpur', 'Technical Mor', 90.3514, 23.7819, 3),
    ('Savar road and Mirpur', 'Mirpur 1', 90.3534, 23.7982, 3), ('Savar road and Mirpur', 'Mirpur 10', 90.3686, 23.8068, 3),
    ('Savar road and Mirpur', 'Shyamoli', 90.3655, 23.7745, 3),
    ('Dhanmondi to Gulistan', 'Dhanmondi 27', 90.3745, 23.7560, 3), ('Dhanmondi to Gulistan', 'Dhanmondi Lake', 90.3768, 23.7440, 1),
    ('Dhanmondi to Gulistan', 'Science Lab', 90.3833, 23.7388, 3), ('Dhanmondi to Gulistan', 'New Market', 90.3845, 23.7336, 3),
    ('Dhanmondi to Gulistan', 'Nilkhet', 90.3870, 23.7322, 3), ('Dhanmondi to Gulistan', 'Shahbag', 90.3955, 23.7382, 3),
    ('Dhanmondi to Gulistan', 'TSC, Dhaka University', 90.3957, 23.7325, 3), ('Dhanmondi to Gulistan', 'Shaheed Minar', 90.3966, 23.7270, 2),
    ('Dhanmondi to Gulistan', 'Curzon Hall', 90.4010, 23.7270, 2), ('Dhanmondi to Gulistan', 'Gulistan', 90.4122, 23.7236, 3),
    ('Dhanmondi to Gulistan', 'Parliament', 90.3800, 23.7588, 3)]


# Places that everybody knows are drawn by the game itself: kind, name of the outline in the map (or none), then the
# position, the way it faces (0 = north, turning left) and its height.
LANDMARKS = [(1, 'জাতীয় সংসদ ভবন', 90.37855, 23.76234, 3.14, 33.), (4, 'দক্ষিণ প্লাজা', 0, 0, 0., .3), (4, 'North Plaza', 0, 0, 0., .3),
             (4, 'শহীদ মিনার চত্ত্বর', 0, 0, 0., .3), (2, '', 90.39664, 23.72765, 3.14, 14.), (3, '', 90.35745, 23.75035, 4.84, 17.7)]


def fetch():
    import pyarrow.compute as pc, pyarrow.dataset as ds, pyarrow.fs as fs, pyarrow.parquet as pq, rasterio, urllib.request
    from rasterio.enums import Resampling
    from rasterio.warp import transform
    os.makedirs(CACHE, exist_ok=True)
    w, s, e, n = 90.225, 23.340, 90.450, 23.860
    s3 = fs.S3FileSystem(anonymous=True, region='us-west-2')
    for theme, kind in [('transportation', 'segment'), ('buildings', 'building'), ('base', 'water'), ('base', 'land_use'), ('base', 'land')]:
        d = ds.dataset(f'overturemaps-us-west-2/release/{RELEASE}/theme={theme}/type={kind}/', filesystem=s3, format='parquet')
        f = (pc.field('bbox', 'xmin') < e) & (pc.field('bbox', 'xmax') > w) & (pc.field('bbox', 'ymin') < n) & (pc.field('bbox', 'ymax') > s)
        pq.write_table(d.to_table(filter=f), os.path.join(CACHE, f'dhaka-{kind}.parquet'))
    root = 'https://storage.googleapis.com/open-buildings-temporal-data/v1/manifests/'
    X, Y = transform('EPSG:4326', 'EPSG:32646', [w, e, w, e], [s, s, n, n]); x0, x1, y0, y1 = min(X), max(X), min(Y), max(Y); res = 2.
    out = np.zeros((int((y1 - y0) / res) + 1, int((x1 - x0) / res) + 1), np.float32); H, W = out.shape
    m = json.load(urllib.request.urlopen(root + '37_EPSG_32646_2023_06_30.json'))
    for t in m['tilesets']:
        for q in t['sources']:
            a = q['affineTransform']; tx, ty = a['translateX'], a['translateY']; size = q['dimensions']['width'] * .5
            if not (tx < x1 and tx + size > x0 and ty > y0 and ty - size < y1): continue
            for u in q['uris']:
                with rasterio.open('/vsicurl/https://storage.googleapis.com/' + m['uriPrefix'][5:] + u) as d:
                    k = int(size / res); h = d.read(2, out_shape=(k, k), resampling=Resampling.average)
                    c, r = int(round((tx - x0) / res)), int(round((y1 - ty) / res)); r0, c0, r1, c1 = max(0, r), max(0, c), min(H, r + k), min(W, c + k)
                    out[r0:r1, c0:c1] = np.maximum(out[r0:r1, c0:c1], h[r0 - r:r1 - r, c0 - c:c1 - c])
    np.savez_compressed(os.path.join(CACHE, 'heights.npz'), h=out, x0=x0, y1=y1, res=res)


def rows(kind, area, columns=None):
    import pyarrow.parquet as pq
    t = pq.read_table(os.path.join(CACHE, f'dhaka-{kind}.parquet'), columns=columns)
    g = shapely.from_wkb(t['geometry'].to_pylist()); keep = np.where(shapely.intersects(g, area))[0]
    t = t.drop(['geometry']).take(keep).to_pylist()
    for r, k in zip(t, keep): r['g'] = g[k]
    return t


T = lambda g: shapely.transform(g, lambda c: np.column_stack([-(c[:, 0] - LON0) * KX, (c[:, 1] - LAT0) * KY]))


class Heights:
    def __init__(self):
        z = np.load(os.path.join(CACHE, 'heights.npz')); self.h = z['h']; self.x0, self.y1, self.res = float(z['x0']), float(z['y1']), float(z['res'])

    def of(self, polygons):
        """The height most of the roof has: the upper part of the pixels inside every outline."""
        from rasterio.features import rasterize
        from rasterio.warp import transform
        from rasterio.transform import from_origin
        c = shapely.get_coordinates(polygons); lon, lat = LON0 - c[:, 0] / KX, LAT0 + c[:, 1] / KY
        X, Y = transform('EPSG:4326', 'EPSG:32646', lon.tolist(), lat.tolist())
        g = shapely.set_coordinates(np.array(polygons, dtype=object).copy(), np.column_stack([X, Y]))
        id = rasterize(((p, i + 1) for i, p in enumerate(g)), out_shape=self.h.shape, transform=from_origin(self.x0, self.y1, self.res, self.res), dtype='int32')
        on = id > 0; i, h = id[on] - 1, self.h[on]; o = np.lexsort((h, i)); i, h = i[o], h[o]
        n = np.bincount(i, minlength=len(polygons)); start = np.concatenate([[0], np.cumsum(n)[:-1]])
        out = np.zeros(len(polygons), np.float32); ok = n > 0
        out[ok] = h[(start + np.minimum(n * .7, n - 1).astype(int))[ok]]
        return out


def build():
    random.seed(7); area = box(*BOX); B = T(area); x0, z0, x1, z1 = B.bounds
    core = T(shapely.Polygon([(BOX[0], BOX[1]), (BOX[2], BOX[1]), (BOX[2], 23.742), (90.398, 23.742), (90.3925, 23.760), (90.386, 23.775), (90.386, BOX[3]), (BOX[0], BOX[3])]))
    # ---- building outlines first: they tell how wide the streets are
    raw = [r for r in rows('building', area, ['geometry', 'names', 'num_floors', 'class']) if r['g'].geom_type in ('Polygon', 'MultiPolygon')]
    shapes = np.array([T(r['g']) for r in raw], dtype=object); ok = shapely.contains(B, shapes) & shapely.intersects(core, shapes) & (shapely.area(shapes) >= 14)
    raw = [r for r, k in zip(raw, ok) if k]; shapes = shapes[ok]; tree = STRtree(shapes); print(len(raw), 'outlines', flush=True)
    # ---- roads: split at junctions and bridge ends
    nodes, index, edges, names, wide = [], {}, [], [''], []
    def node(c):
        k = (round(c[0] * 2), round(c[1] * 2))
        if k not in index: index[k] = len(nodes); nodes.append([c[0], c[1], 0., 0])
        return index[k]
    rails = []
    for si, r in enumerate(rows('segment', area, ['geometry', 'names', 'subtype', 'class', 'connectors', 'level_rules', 'access_restrictions'])):
        lv = [(q['between'] or [0, 1], q['value']) for q in (r['level_rules'] or []) if (q['value'] or 0) > 0]
        g = T(r['g']); L = g.length
        if L < 1: continue
        if r['subtype'] == 'rail' and r['class'] in ('subway', 'light_rail', 'monorail') and lv:
            rails += [q for q in getattr(g.intersection(B), 'geoms', [g.intersection(B)]) if q.geom_type == 'LineString']
        if r['subtype'] != 'road' or r['class'] not in WIDTH: continue
        if r['class'] in ('service', 'residential', 'living_street', 'unclassified') and not g.intersects(core): continue
        cuts = {0., 1.} | {c['at'] for c in r['connectors']} | {t for b, _ in lv for t in b}
        ow = 0
        for q in r['access_restrictions'] or []:
            h = (q['when'] or {}).get('heading')
            if q['access_type'] == 'denied' and h and not (q['when'] or {}).get('mode'): ow = 1 if h == 'backward' else -1
        nm = label(r['names'])
        if nm not in names: names.append(nm)
        cuts = sorted(cuts)
        for a, b in zip(cuts, cuts[1:]):
            if (b - a) * L < .3: continue
            deck = max([v for t, v in lv if t[0] - 1e-6 <= (a + b) / 2 <= t[1] + 1e-6], default=0)
            q = substring(g, a, b, normalized=True).simplify(.35)
            if not B.contains(q):
                q = q.intersection(B)
                if q.geom_type != 'LineString' or q.length < 1: continue
            bank = BANK.get(nm, 0) if not deck else 0
            c = list(shapely.segmentize(q, 12 if deck else 25 if bank or RANK.get(r['class'], 1) >= 4 else 60).coords)
            if ow < 0: c = c[::-1]
            for p, t in zip(c, c[1:]):
                i, j = node(p), node(t)
                if i != j: edges.append([i, j, r['class'], RANK.get(r['class'], 1), abs(ow), min(deck, 2), names.index(nm), si, bank])
    # keep the largest connected street network
    adj = [[] for _ in nodes]
    for k, q in enumerate(edges): adj[q[0]].append(k); adj[q[1]].append(k)
    seen, best = [0] * len(nodes), []
    for i in range(len(nodes)):
        if seen[i]: continue
        seen[i] = 1; st, comp = [i], [i]
        while st:
            u = st.pop()
            for k in adj[u]:
                v = edges[k][0] + edges[k][1] - u
                if not seen[v]: seen[v] = 1; st.append(v); comp.append(v)
        if len(comp) > len(best): best = comp
    remap = {o: i for i, o in enumerate(best)}
    edges = [[remap[q[0]], remap[q[1]]] + q[2:] for q in edges if q[0] in remap]; nodes = [nodes[o] for o in best]
    # a street that meets a raised road first stays level until it has left that road, then it goes down
    high = {i for q in edges if q[8] for i in q[:2]}
    for q in list(edges):
        if q[8] or q[5]: continue
        for e in (0, 1):
            a, b = q[e], q[1 - e]
            if a not in high or b in high: continue
            (ax, az), (bx, bz) = nodes[a][:2], nodes[b][:2]; L = math.hypot(bx - ax, bz - az)
            if L > 14:
                t = 11 / L; nodes.append([ax + (bx - ax) * t, az + (bz - az) * t, 0., 0]); m = len(nodes) - 1
                edges.append([a, m] + q[2:] if e == 0 else [m, a] + q[2:]); edges[-1].append('flat'); q[e] = m
    flat = [len(q) > 9 for q in edges]
    N = np.array([q[:2] for q in nodes]); A = N[[q[0] for q in edges]]; C = N[[q[1] for q in edges]]; D = C - A; Ln = np.hypot(*D.T); D /= Ln[:, None]; M = (A + C) / 2
    one = np.array([q[4] for q in edges]); deck = np.array([q[5] for q in edges]); rank = np.array([q[3] for q in edges]); cls = [q[2] for q in edges]
    seglines = shapely.linestrings(np.stack([A, C], 1)); print(len(edges), 'pieces of street', flush=True)
    # ---- free space on both sides, looked up every 6 m
    pi, pt = [], []
    for k in range(len(edges)):
        n = max(1, int(Ln[k] / 6)); pi += [k] * n; pt += [(i + .5) / n for i in range(n)]
    pi, pt = np.array(pi), np.array(pt); P = A[pi] + D[pi] * (Ln[pi] * pt)[:, None]; side = np.column_stack([D[pi][:, 1], -D[pi][:, 0]])
    room = []
    for s in (1, -1):
        rays = shapely.linestrings(np.stack([P, P + side * s * 16], 1)); a, b = tree.query(rays, predicate='intersects')
        d = shapely.distance(shapely.points(P[a]), shapely.intersection(rays[a], shapes[b])); f = np.full(len(P), 16.); np.minimum.at(f, a, d); room.append(f)
    free = np.minimum((room[0] + room[1]) / 2, np.minimum(*room) + 1.2)
    by = collections.defaultdict(list)
    for k, f in zip(pi, free): by[k].append(f)
    half = np.zeros(len(edges)); same = collections.defaultdict(list)
    for k, q in enumerate(edges): same[(q[6], q[2], q[4]) if q[6] else ('', q[7])].append(k)
    for key, ks in same.items():
        ks = np.array(ks)
        for k in ks:
            near = ks[np.hypot(*(M[ks] - M[k]).T) < 130] if len(ks) > 1 else ks
            f = np.concatenate([by[i] for i in near]); lo, hi, usual = WIDTH[cls[k]]
            half[k] = min(hi, max(lo, np.percentile(f, 30) - (1.4 if rank[k] > 1 else .5))) if (f < 15.9).mean() > .35 else usual
    # ---- dual carriageways: the spacing of the two centre lines gives the width, what is left is the divider
    mt = STRtree(seglines); isone = (one == 1) & (rank >= 3); medians = []; gap = np.full(len(edges), np.nan); q0 = np.where(isone)[0]
    # traffic keeps left, so the other side lies on the right: in game axes (x west) that is (-dz, dx)
    R = np.column_stack([-D[:, 1], D[:, 0]])
    probe = shapely.linestrings(np.stack([M[q0] - R[q0] * -1.5, M[q0] + R[q0] * 32], 1)); a, b = mt.query(probe, predicate='intersects')
    dd = shapely.distance(shapely.points(M[q0][a]), shapely.intersection(probe[a], seglines[b])); other = np.full(len(edges), -1)
    for s, t, d in zip(q0[a], b, dd):
        if isone[t] and s != t and deck[s] == deck[t] and (D[s] * D[t]).sum() < -.85 and (np.isnan(gap[s]) or d < gap[s]): gap[s] = d; other[s] = t
    for key, ks in same.items():
        ks = np.array(ks); v = gap[ks]
        if np.isnan(v).all(): continue
        for k in ks:
            near = ks[(np.hypot(*(M[ks] - M[k]).T) < 90) & ~np.isnan(gap[ks])]
            if len(near): g = np.median(gap[near]); hi = WIDTH[cls[k]][1]; half[k] = min(max(half[k], 3.4), hi, max(2.8, (g - .9) / 2))
    ground = np.where(deck == 0)[0]; gt = STRtree(seglines[ground])
    for k in q0:
        o = other[k]
        if o < 0: continue
        w = gap[k] - half[k] - half[o]
        if w < .5: continue
        off = half[k] + w / 2; c = LineString([A[k] + R[k] * off, C[k] + R[k] * off])
        near = [ground[i] for i in gt.query(c.buffer(w / 2 + 9))]; cut = [seglines[i].buffer(half[i] + 1.2, cap_style='flat') for i in near if i != k and i != o and not (one[i] and abs((D[i] * D[k]).sum()) > .9)]
        c = c.difference(unary_union(cut)) if cut and deck[k] == 0 else c
        # both sides find the same divider, so keep the one of the carriageway that heads north (or west)
        if (R[k][0], R[k][1]) < (0, 0): continue
        for p in getattr(c, 'geoms', [c]):
            if p.geom_type == 'LineString' and p.length > 2.5: medians.append((p, min(w / 2 - .1, 5), k))
    # ---- heights: bridges climb away from the ground at a drivable slope, banks fall to the streets around them
    wet = [T(r['g']) for r in rows('water', area) if r['class'] not in ('swimming_pool', 'wastewater', 'drain', 'ditch')]
    wet = [q for g in wet for q in (polys(g.buffer(0)) if 'Polygon' in g.geom_type else polys(g.buffer(3)) if 'Line' in g.geom_type else [])]
    river = unary_union([q for q in wet if q.area > 60000]); big = shapely.intersects(river, seglines) & (deck > 0)
    byseg = {edges[k][7] for k in np.where(big)[0]}; adj = [[] for _ in nodes]
    for k, q in enumerate(edges): adj[q[0]].append(k); adj[q[1]].append(k)
    Y = np.zeros(len(nodes)); hq = []
    for q in edges:
        for i in q[:2]: Y[i] = max(Y[i], q[8])
    # where a main road crosses the embankment the whole junction lies on top of it
    main = {i for q in edges if q[3] >= 4 and not q[8] and not q[5] for i in q[:2]}; cross = [N[i] for i in np.where(Y > 0)[0] if i in main]
    if cross:
        near, _ = cKDTree(np.array(cross)).query(N); onroad = np.zeros(len(nodes), bool); under = np.zeros(len(nodes), bool)
        for q in edges:
            for i in q[:2]: onroad[i] |= q[3] >= 3 and not q[5]; under[i] |= q[5] > 0
        Y[(near < 75) & onroad & ~under] = 2.8; Y[(near < 45) & ~under] = 2.8
    hq = [(-y, i) for i, y in enumerate(Y) if y]; heapq.heapify(hq)
    while hq:
        y, u = heapq.heappop(hq); y = -y
        if y < Y[u]: continue
        for k in adj[u]:
            v = edges[k][0] + edges[k][1] - u; t = y - (0 if flat[k] else .045 if rank[k] >= 4 else .075) * Ln[k]
            if t > .05 and t > Y[v] and not edges[k][5]: Y[v] = t; heapq.heappush(hq, (-t, v))
    dist = np.full(len(nodes), 1e9); top = np.zeros(len(nodes))
    for i in range(len(nodes)):
        up = [edges[k][5] for k in adj[i]]; top[i] = max(BIG_BRIDGE if edges[k][7] in byseg and edges[k][5] else 6.6 * edges[k][5] for k in adj[i])
        rim = min(N[i][0] - x0, x1 - N[i][0], N[i][1] - z0, z1 - N[i][1]) < 1 and max(up) == min(up)
        if min(up) == 0 and not rim: dist[i] = Y[i] / .06; hq.append((dist[i], i))
    heapq.heapify(hq)
    while hq:
        d, u = heapq.heappop(hq)
        if d > dist[u]: continue
        for k in adj[u]:
            if not edges[k][5]: continue
            v = edges[k][0] + edges[k][1] - u; t = d + Ln[k]
            if t < dist[v]: dist[v] = t; heapq.heappush(hq, (t, v))
    for i, q in enumerate(nodes): q[2] = float(min(max(top[i], Y[i]), dist[i] * .06) if top[i] else Y[i])
    peak = collections.defaultdict(float)  # short culverts are nearly level
    for q in edges:
        if q[5]: peak[q[7]] = max(peak[q[7]], nodes[q[0]][2], nodes[q[1]][2])
    for i in {i for q in edges if q[5] and peak[q[7]] < 3.2 for i in q[:2]}: nodes[i][2] = float(Y[i] + (nodes[i][2] - Y[i]) * .25)
    for i, q in enumerate(nodes):          # working traffic lights are rare: only where big named roads cross
        r = [edges[k] for k in adj[i]]; q[3] = int(len(r) >= 3 and len({t[6] for t in r if t[3] >= 4 and t[6]}) >= 2 and q[2] < .1 and not any('Highway' in names[t[6]] for t in r))
    pos = [(i, q) for i, q in enumerate(nodes) if q[3]]
    for a, (i, q) in enumerate(pos):
        for j, t in pos[:a]:
            if t[3] and math.hypot(q[0] - t[0], q[1] - t[1]) < 60: q[3] = 0; break
    # ---- raised streets that run close together share one piece of raised land, without a ditch between them
    up = [k for k in ground if min(nodes[edges[k][0]][2], nodes[edges[k][1]][2]) > .8]; crest = [seglines[k].buffer(half[k] + (1.9 if rank[k] > 1 else .5), quad_segs=2) for k in up]; ut = STRtree(seglines[up])
    whole = unary_union(crest); gaps = whole.buffer(18, join_style='mitre').buffer(-18.3, join_style='mitre').difference(whole.buffer(-.3)); fills = []
    for p in polys(gaps):
        if p.area < 2: continue
        t = triangles(shapely.segmentize(p.simplify(.2), 6)); k = ut.nearest(shapely.points(t)); e = np.array(up)[k]
        s = np.clip(((t - A[e]) * D[e]).sum(1) / Ln[e], 0, 1); ya = np.array([nodes[edges[i][0]][2] for i in e]); yb = np.array([nodes[edges[i][1]][2] for i in e])
        fills.append(np.column_stack([t[:, 0], ya + (yb - ya) * s - .03, t[:, 1]]))
    fills = np.vstack(fills).reshape(-1, 9)
    # ---- green and water
    land = rows('land_use', area)
    green = [q for r in land if r['class'] in ('park', 'grass', 'garden', 'pitch', 'playground', 'recreation_ground', 'cemetery', 'grave_yard', 'farmland', 'golf_course', 'stadium', 'green', 'village_green', 'forest', 'meadow') for q in polys(T(r['g']).buffer(0).intersection(B).simplify(.8))]
    nature = rows('land', area)
    green += [q for r in nature if r['class'] in ('grassland', 'forest', 'wood', 'scrub', 'grass', 'wetland', 'heath') and 'Polygon' in r['g'].geom_type for q in polys(T(r['g']).buffer(0).intersection(B).simplify(.8))]
    trees = [T(r['g']) for r in nature if r['class'] == 'tree' and r['g'].geom_type == 'Point']
    foot = lambda k: seglines[k].buffer(half[k] + 1.8 + 1.4 * max(nodes[edges[k][0]][2], nodes[edges[k][1]][2]), cap_style='round', quad_segs=2)
    dry = unary_union([foot(k) for k in ground]); water = polys(unary_union(wet).intersection(B).buffer(-.3).simplify(.8).difference(dry.simplify(.4)).buffer(0))
    # ---- buildings with measured heights
    H = Heights().of(list(shapes)); W = STRtree(water); out = []; labels = []; garage = Point(*T(Point(*next(j[1:] for j in JOBS if j[0] == 'GARAGE'))).coords[0]).buffer(17)
    et = STRtree(seglines); major = STRtree(seglines[rank >= 3]); near = collections.defaultdict(list)
    big = shapely.buffer(shapes, 9); a, b = et.query(big, predicate='intersects')
    for i, k in zip(a, b): near[i].append(k)
    front = np.zeros(len(shapes), bool); front[major.query(shapely.centroid(shapes), predicate='dwithin', distance=34)[0]] = True
    known = {q[1]: q for q in LANDMARKS if q[1]}; marks = []
    for r, g in zip(raw, shapes):
        q = known.get((r['names'] or {}).get('primary'))
        if q and g.area > 2000: marks.append((q, max(polys(g.simplify(.3).buffer(0)), key=lambda p: p.area)))
    marks += [(q, T(Point(*q[2:4])).buffer(8, quad_segs=2)) for q in LANDMARKS if not q[1]]
    spare = STRtree([p.buffer(-3) for q, p in marks if q[1]] + [LineString([(p.centroid.x + math.cos(q[4]) * 62 * s, p.centroid.y - math.sin(q[4]) * 62 * s) for s in (-1, 1)]).buffer(27) for q, p in marks if q[0] == 3] +
                   [unary_union([p for q, p in marks if q[3] == 23.76234 or q[1] == LANDMARKS[1][1]]).convex_hull])
    for i, (r, g) in enumerate(zip(raw, shapes)):
        if g.intersects(garage) or (r['names'] or {}).get('primary') in known: continue
        if len(spare.query(g, predicate='intersects')): continue
        g = g.simplify(.4).buffer(0)
        if i in near: g = g.difference(unary_union([seglines[k].buffer(half[k] + (.9 if rank[k] > 1 else .3), cap_style='flat' if deck[k] else 'round', quad_segs=2) for k in near[i]]))
        if len(W.query(g, predicate='intersects')): g = g.difference(unary_union([water[k] for k in W.query(g)]))
        cl = r['class'] or ''; h = float(H[i])
        if r['num_floors']: h = r['num_floors'] * 3.2 + .8
        elif h < 2.2: h = 0
        elif h > 3.5: h = 3.5 + (h - 3.5) * 1.7   # the satellite heights are too low: checked against 1,800 buildings with known floors
        text = label(r['names']); best = None
        for p in polys(g):
            if p.area < 12: continue
            a = p.area; kind = 3 if cl == 'mosque' else 4 if cl in ('school', 'university', 'college', 'hospital', 'public', 'government', 'train_station') else 1 if front[i] and a > 90 else 0
            t = h or (3.2 if a < 60 else random.choice((4, 7, 10)))
            if kind == 3: t = min(max(t, 6), 14)
            if t < 4.4 and a < 160 and kind == 0: kind = 2
            for q in rects(p):
                out.append((*q, min(120., max(2.8, t)), kind))
                if text and (best is None or q[2] * q[3] > best[0]): best = (q[2] * q[3], len(out) - 1)
        if best and best[0] > 12 and len(text) > 3 and not any(c.isdigit() for c in text): labels.append((best[1], text[:30].upper()))
    # ---- write
    path = os.path.join(HERE, 'maps', 'dhaka.city')
    with open(path, 'wb') as f:
        P = lambda fmt, *a: f.write(struct.pack('<' + fmt, *a)); S = lambda t: (P('B', len(t)), f.write(t.encode('ascii', 'ignore')))
        f.write(b'CITY'); P('ii4f', 2, 1, x0, z0, x1, z1); P('i', len(names)); [S(t) for t in names]
        P('i', len(nodes)); [P('fffB', *q) for q in nodes]
        P('i', len(edges)); [P('iifBBBH', q[0], q[1], half[k], q[3], q[4], q[5], q[6]) for k, q in enumerate(edges)]
        for group in (green, water):
            t = [triangles(q) for q in group]; t = np.vstack(t).astype('<f4'); P('i', len(t)); f.write(t.tobytes())
        P('i', len(out)); [P('5fBB', *q[:5], int(q[5] * 2), q[6]) for q in out]
        P('i', len(JOBS))
        for t, lo, la in JOBS: q = T(Point(lo, la)); S(t); P('ff', q.x, q.y)
        P('i', len(medians))
        for p, w, k in medians:
            (ax, az), (bx, bz) = p.coords[0], p.coords[-1]; e = edges[k]; t = [float(np.clip(((x - A[k][0]) * D[k][0] + (z - A[k][1]) * D[k][1]) / Ln[k], 0, 1)) for x, z in ((ax, az), (bx, bz))]
            ya, yb = [nodes[e[0]][2] + (nodes[e[1]][2] - nodes[e[0]][2]) * u for u in t]; P('7fB', ax, ya, az, bx, yb, bz, w, int(deck[k]))
        P('i', len(fills)); f.write(fills.astype('<f4').tobytes())
        P('i', len(labels)); [(P('i', i), S(t)) for i, t in labels]
        P('i', len(trees)); [P('ff', p.x, p.y) for p in trees]
        P('i', len(rails))
        for q in rails:
            c = list(shapely.segmentize(q.simplify(.5), 30).coords); P('i', len(c)); [P('ff', *p) for p in c]
        P('i', len(SPAWNS))
        for g, t, lo, la, r in SPAWNS: q = T(Point(lo, la)); S(g); S(t); P('ffB', q.x, q.y, r)
        P('i', len(marks))
        for q, p in marks:
            c = p.centroid if not q[2] else T(Point(*q[2:4])); P('B4f', q[0], c.x, c.y, q[4], q[5]); ring = list(shapely.geometry.polygon.orient(p).exterior.coords)[:-1]
            P('i', len(ring)); [P('ff', *t) for t in ring]; t = triangles(p); P('i', len(t)); f.write(np.asarray(t, '<f4').tobytes())
            b = rects(p) if q[0] == 1 else []; P('i', len(b)); [P('5f', *t) for t in b]
    print(f'{x1 - x0:.0f} x {z1 - z0:.0f} m,', len(nodes), 'nodes,', len(edges), 'edges,', int((deck > 0).sum()), 'raised,', sum(q[3] for q in nodes), 'signals,', len(out), 'building boxes,', len(labels), 'names,',
          len(medians), 'dividers,', len(trees), 'trees,', len(rails), 'rails,', len(water), 'water,', len(green), 'green,', os.path.getsize(path) // 1024, 'KB')
    for c in ('trunk', 'primary', 'secondary', 'tertiary', 'residential', 'living_street'):
        h = half[[q == c for q in cls]]; print(c, 'half width', np.percentile(h, [5, 25, 50, 75, 95]).round(1))
    print('heights', np.percentile([q[5] for q in out], [5, 25, 50, 75, 95, 99.9]).round(1), 'unknown', int((H < 2.2).sum()))
    if '--save' in sys.argv: import pickle; pickle.dump(dict(A=A, C=C, half=half, rank=rank, deck=deck, nodes=nodes, edges=edges, med=[(p, w) for p, w, k in medians], out=out, names=names), open('/tmp/dhaka.pkl', 'wb'))


if __name__ == '__main__':
    (fetch if sys.argv[1:2] == ['fetch'] else build)()
