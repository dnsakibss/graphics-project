"""Turns open map data into a .city file the game can load.

    pip install pyarrow shapely numpy mapbox_earcut matplotlib
    python tools/make_city.py fetch dhanmondi     # downloads the area (Overture Maps, built on OpenStreetMap)
    python tools/make_city.py build dhanmondi     # writes maps/dhanmondi.city and a preview picture

Data (c) OpenStreetMap contributors, Overture Maps Foundation. License: ODbL.
"""
import heapq, math, os, random, struct, sys
import numpy as np, shapely
from shapely import STRtree, affinity
from shapely.geometry import LineString, Point, Polygon, box
from shapely.ops import substring, unary_union

RELEASE = '2026-12-16.0'
# west, south, east, north, then the places that jobs use (name, longitude, latitude)
CITIES = {
    'dhanmondi': dict(box=(90.3480, 23.7330, 90.3860, 23.7740), left=1, places=[
        ('DEPOT', 90.3747, 23.7465), ('GARAGE', 90.3668, 23.7570), ('CLINIC', 90.3815, 23.7510), ('STATION', 90.3752, 23.7560),
        ('LAKE', 90.3768, 23.7440), ('SATMASJID', 90.3690, 23.7440), ('TOWNHALL', 90.3665, 23.7590), ('ASADGATE', 90.3728, 23.7600),
        ('MANIKMIA', 90.3800, 23.7585), ('RINGROAD', 90.3595, 23.7630), ('BOSILA', 90.3555, 23.7500), ('RAYERBAZAR', 90.3620, 23.7450)]),
    'kuril': dict(box=(90.4030, 23.8000, 90.4400, 23.8380), left=1, places=[
        ('DEPOT', 90.4235, 23.8130), ('GARAGE', 90.4300, 23.8165), ('CLINIC', 90.4270, 23.8080), ('STATION', 90.4215, 23.8060),
        ('LAKE', 90.4180, 23.8040), ('SATMASJID', 90.4250, 23.8100), ('TOWNHALL', 90.4350, 23.8150), ('ASADGATE', 90.4210, 23.8200),
        ('MANIKMIA', 90.4185, 23.8290), ('RINGROAD', 90.4330, 23.8210), ('BOSILA', 90.4330, 23.8080), ('RAYERBAZAR', 90.4250, 23.8290)]),
    'chattogram': dict(box=(91.8000, 22.3250, 91.8390, 22.3660), left=1, places=[
        ('DEPOT', 91.8215, 22.3585), ('GARAGE', 91.8160, 22.3530), ('CLINIC', 91.8300, 22.3590), ('STATION', 91.8230, 22.3500),
        ('LAKE', 91.8297, 22.3475), ('SATMASJID', 91.8250, 22.3560), ('TOWNHALL', 91.8160, 22.3480), ('ASADGATE', 91.8262, 22.3430),
        ('MANIKMIA', 91.8130, 22.3420), ('RINGROAD', 91.8340, 22.3420), ('BOSILA', 91.8120, 22.3290), ('RAYERBAZAR', 91.8080, 22.3600)]),
    'sylhet': dict(box=(91.8510, 24.8800, 91.8900, 24.9180), left=1, places=[
        ('DEPOT', 91.8700, 24.8960), ('GARAGE', 91.8650, 24.9000), ('CLINIC', 91.8620, 24.9010), ('STATION', 91.8720, 24.8915),
        ('LAKE', 91.8680, 24.8885), ('SATMASJID', 91.8690, 24.9000), ('TOWNHALL', 91.8740, 24.8990), ('ASADGATE', 91.8690, 24.9050),
        ('MANIKMIA', 91.8800, 24.8970), ('RINGROAD', 91.8660, 24.9100), ('BOSILA', 91.8700, 24.8830), ('RAYERBAZAR', 91.8580, 24.9050)]),
}
HALF = dict(motorway=6, trunk=7, primary=6, secondary=5.5, tertiary=4.2, residential=3.1, unclassified=3.1, living_street=2.5, service=2.5)
RANK = dict(motorway=6, trunk=5, primary=4, secondary=3, tertiary=2)
ENGLISH = {'মিরপুর রোড': 'Mirpur Road', 'সাতমসজিদ রোড': 'Satmasjid Road', 'রিং রোড': 'Ring Road', 'বেড়িবাধ সড়ক': 'Beribadh Road', 'সদরঘাট - গাবতলী সড়ক': 'Sadarghat-Gabtoli Road',
           'গ্রীন রোড': 'Green Road', 'বছিলা সড়ক': 'Bosila Road', 'আসাদ এভিনিউ': 'Asad Avenue', 'পান্থপথ': 'Panthapath', 'মানিক মিয়া এভিনিউ': 'Manik Mia Avenue',
           'বেগম রোকেয়া সরণী': 'Begum Rokeya Sarani', 'প্রগতি সরণী': 'Pragati Sarani', 'নতুন বিমানবন্দর সড়ক': 'New Airport Road', 'পূর্বাচল লিংক রোড': 'Purbachal Link Road',
           'গুলশান এভিনিউ': 'Gulshan Avenue', 'আওরঙ্গজেব রোড': 'Aurangzeb Road', 'শাহজাহান রোড': 'Shahjahan Road', 'বিজয় সরণী': 'Bijoy Sarani', 'ইন্দিরা রোড': 'Indira Road'}
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CACHE = os.environ.get('CITY_CACHE', os.path.join(HERE, 'build', 'mapdata'))


def fetch(name):
    import pyarrow.compute as pc, pyarrow.dataset as ds, pyarrow.fs as fs, pyarrow.parquet as pq
    w, s, e, n = CITIES[name]['box']
    s3 = fs.S3FileSystem(anonymous=True, region='us-west-2')
    os.makedirs(CACHE, exist_ok=True)
    for theme, kind in [('transportation', 'segment'), ('buildings', 'building'), ('base', 'water'), ('base', 'land_use')]:
        d = ds.dataset(f'overturemaps-us-west-2/release/{RELEASE}/theme={theme}/type={kind}/', filesystem=s3, format='parquet')
        f = (pc.field('bbox', 'xmin') < e) & (pc.field('bbox', 'xmax') > w) & (pc.field('bbox', 'ymin') < n) & (pc.field('bbox', 'ymax') > s)
        want = 'geometry names class subtype num_floors level_rules connectors access_restrictions'.split()
        t = d.to_table(columns=[c for c in want if c in d.schema.names], filter=f)
        pq.write_table(t, os.path.join(CACHE, f'{name}-{kind}.parquet'))
        print(kind, t.num_rows)


def rows(name, kind):
    import pyarrow.parquet as pq
    p = os.path.join(CACHE, f'{name}-{kind}.parquet')
    t = pq.read_table(p if os.path.exists(p) else os.path.join(CACHE, f'{kind}.parquet'))
    g = shapely.from_wkb(t['geometry'].to_pylist())
    keep = np.where(shapely.intersects(g, box(*CITIES[name]['box'])))[0]
    t = t.drop(['geometry']).take(keep).to_pylist()
    for r, k in zip(t, keep): r['g'] = g[k]
    return t


def label(names):
    if not names: return ''
    p = names.get('primary') or ''
    if p.isascii(): return p[:40]
    for k, v in (names.get('common') or []):
        if k == 'en' and v and v.isascii(): return v[:40]
    import unicodedata
    return {unicodedata.normalize('NFC', k): v for k, v in ENGLISH.items()}.get(unicodedata.normalize('NFC', p), '')


def triangles(poly):
    import mapbox_earcut as earcut
    rings = [np.array(poly.exterior.coords)[:-1]] + [np.array(r.coords)[:-1] for r in poly.interiors]
    v = np.vstack(rings).astype(np.float64)
    return v[earcut.triangulate_float64(v, np.cumsum([len(r) for r in rings]).astype(np.uint32))]


def polys(g):
    return [p for p in getattr(g, 'geoms', [g]) if p.geom_type == 'Polygon' and p.area > 1]


def rects(p, depth=0):
    """Covers a footprint with a few rotated rectangles."""
    m = p.minimum_rotated_rectangle
    if m.geom_type != 'Polygon' or m.area < 8: return []
    c = np.array(m.exterior.coords); a, b = c[1] - c[0], c[2] - c[1]
    if np.hypot(*a) < np.hypot(*b): a, b = b, a
    yaw = math.atan2(a[1], a[0]); la, lb = np.hypot(*a), np.hypot(*b)
    if p.area / m.area > .82 or depth == 2 or la < 5: 
        k = math.sqrt(min(1, p.area / m.area)); return [(m.centroid.x, m.centroid.y, la / 2 * k, lb / 2 * k, yaw)]
    o = m.centroid; r = affinity.rotate(p, -yaw, origin=o, use_radians=True); out = []
    for h in (box(o.x - la, o.y - lb * 2, o.x, o.y + lb * 2), box(o.x, o.y - lb * 2, o.x + la, o.y + lb * 2)):
        for q in polys(r.intersection(h)): out += rects(affinity.rotate(q, yaw, origin=o, use_radians=True), depth + 1)
    return out


def build(name):
    cfg = CITIES[name]; w, s, e, n = cfg['box']; random.seed(7)
    lon0, lat0 = (w + e) / 2, (s + n) / 2; ky = 110950.; kx = 111320 * math.cos(math.radians(lat0))
    # the game's x axis points west and z points north
    T = lambda g: shapely.transform(g, lambda c: np.column_stack([-(c[:, 0] - lon0) * kx, (c[:, 1] - lat0) * ky]))
    B = T(box(w, s, e, n)); x0, z0, x1, z1 = B.bounds
    # ---- roads: split at junctions and bridge ends
    nodes, index, edges, names = [], {}, [], ['']
    def node(c):
        k = (round(c[0] * 2), round(c[1] * 2))
        if k not in index: index[k] = len(nodes); nodes.append([c[0], c[1], 0., 0])
        return index[k]
    for r in rows(name, 'segment'):
        if r['subtype'] != 'road' or r['class'] not in HALF: continue
        g = T(r['g']); L = g.length
        if L < 1: continue
        lv = [(q['between'] or [0, 1], q['value']) for q in (r['level_rules'] or []) if (q['value'] or 0) > 0]
        cuts = {0., 1.} | {c['at'] for c in r['connectors']} | {t for b, _ in lv for t in b}
        ow = 0
        for q in r['access_restrictions'] or []:
            h = (q['when'] or {}).get('heading')
            if q['access_type'] == 'denied' and h and not (q['when'] or {}).get('mode'): ow = 1 if h == 'backward' else -1
        nm = label(r['names'])
        if nm not in names: names.append(nm)
        half = HALF[r['class']] * (.80 if ow and r['class'] in ('trunk', 'primary', 'secondary') else 1)
        cuts = sorted(cuts)
        for a, b in zip(cuts, cuts[1:]):
            if (b - a) * L < .3: continue
            deck = max([v for t, v in lv if t[0] - 1e-6 <= (a + b) / 2 <= t[1] + 1e-6], default=0)
            q = substring(g, a, b, normalized=True).simplify(.5)
            if not B.contains(q):
                q = q.intersection(B)
                if q.geom_type != 'LineString' or q.length < 1: continue
            c = list(q.coords)
            if deck: c = list(shapely.segmentize(LineString(c), 12).coords)
            if ow < 0: c = c[::-1]
            for p, t in zip(c, c[1:]):
                i, j = node(p), node(t)
                if i != j: edges.append([i, j, half, RANK.get(r['class'], 1), abs(ow), min(deck, 2), names.index(nm)])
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
    # ---- bridge heights: climb away from the ground at a drivable slope
    ln = lambda q: math.hypot(nodes[q[0]][0] - nodes[q[1]][0], nodes[q[0]][1] - nodes[q[1]][1])
    adj = [[] for _ in nodes]
    for k, q in enumerate(edges): adj[q[0]].append(k); adj[q[1]].append(k)
    dist = [1e9] * len(nodes); hq = []; top = [0] * len(nodes)
    for i in range(len(nodes)):
        up = [edges[k][5] for k in adj[i]]; top[i] = max(up)
        rim = min(nodes[i][0] - x0, x1 - nodes[i][0], nodes[i][1] - z0, z1 - nodes[i][1]) < 1 and top[i] == min(up)
        if min(up) == 0 and not rim: dist[i] = 0; hq.append((0, i))
    heapq.heapify(hq)
    while hq:
        d, u = heapq.heappop(hq)
        if d > dist[u]: continue
        for k in adj[u]:
            if not edges[k][5]: continue
            v = edges[k][0] + edges[k][1] - u; t = d + ln(edges[k])
            if t < dist[v]: dist[v] = t; heapq.heappush(hq, (t, v))
    for i, q in enumerate(nodes): q[2] = min(6.6 * top[i], dist[i] * .075) if top[i] else 0.
    for i, q in enumerate(nodes):          # traffic lights where big streets meet at ground level
        r = [edges[k] for k in adj[i]]
        q[3] = int(len(r) >= 3 and sum(t[3] >= 3 for t in r) >= 2 and sum(t[3] >= 2 for t in r) >= 3 and q[2] < .1)
    pos = [(i, q) for i, q in enumerate(nodes) if q[3]]
    for a, (i, q) in enumerate(pos):
        for j, t in pos[:a]:
            if t[3] and math.hypot(q[0] - t[0], q[1] - t[1]) < 45: q[3] = 0; break
    # ---- green and water
    green = [q for r in rows(name, 'land_use') if r['class'] in ('park', 'grass', 'garden', 'pitch', 'playground', 'recreation_ground', 'cemetery', 'grave_yard', 'farmland', 'golf_course', 'stadium', 'green', 'fairway', 'village_green', 'forest') for q in polys(T(r['g']).buffer(0).intersection(B).simplify(.8))]
    wet = [T(r['g']) for r in rows(name, 'water') if r['class'] not in ('swimming_pool', 'wastewater', 'drain', 'ditch')]
    wet = [q for g in wet for q in (polys(g.buffer(0)) if 'Polygon' in g.geom_type else polys(g.buffer(4)) if 'Line' in g.geom_type else [])]
    lines = [LineString([nodes[q[0]][:2], nodes[q[1]][:2]]) for q in edges]
    ground = unary_union([l.buffer(q[2] + 1.8, cap_style='round', quad_segs=2) for l, q in zip(lines, edges) if not q[5]])
    water = polys(unary_union(wet).intersection(B).buffer(-.3).simplify(.8).difference(ground.simplify(.4)).buffer(0)) if wet else []
    # ---- buildings
    tree = STRtree(lines); W = STRtree(water) if water else None; out = []; far = [1e9]
    major = STRtree([l for l, q in zip(lines, edges) if q[3] >= 3]); keep = [Point(*T(Point(lo, la)).coords[0]).buffer(17) for t, lo, la in cfg['places'] if t == 'GARAGE']
    for r in rows(name, 'building'):
        g = T(r['g'])
        if g.area < 14 or not B.contains(g) or g.intersects(keep[0]): continue
        near = tree.query(g.buffer(11)); g = g.simplify(.4).buffer(0)
        if len(near): g = g.difference(unary_union([lines[k].buffer(edges[k][2] + (1.5 if edges[k][3] > 1 else .7), cap_style='flat' if edges[k][5] else 'round', quad_segs=2) for k in near]))
        if W is not None and len(W.query(g, predicate='intersects')): g = g.difference(unary_union([water[k] for k in W.query(g)]))
        for p in polys(g):
            if p.area < 14: continue
            A = p.area; c = p.centroid; front = len(major.query(c, predicate='dwithin', distance=34)) > 0; u = random.random(); cl = r['class'] or ''
            kind = 3 if cl == 'mosque' else 4 if cl in ('school', 'university', 'college', 'hospital', 'public', 'government') else 1 if front and A > 90 else 0
            fl = r['num_floors'] or (1 if A < 32 else random.choice((1, 1, 2, 3, 4)) if A < 65 else 3 + int(u * 5) if A < 190 else 5 + int(u * 6) if A < 900 else 3 + int(u * 7))
            if front and A > 150 and not r['num_floors']: fl = 6 + int(u * u * 11)
            if kind == 3: fl = 2
            if kind == 4 and not r['num_floors']: fl = 3 + int(u * 4)
            if fl == 1 and A < 90 and kind == 0: kind = 2
            for q in rects(p): out.append((*q, min(int(fl), 30), kind))
    # ---- write
    os.makedirs(os.path.join(HERE, 'maps'), exist_ok=True); path = os.path.join(HERE, 'maps', name + '.city')
    with open(path, 'wb') as f:
        P = lambda fmt, *a: f.write(struct.pack('<' + fmt, *a))
        f.write(b'CITY'); P('ii4f', 1, cfg['left'], x0, z0, x1, z1); P('i', len(names))
        for t in names: P('B', len(t)); f.write(t.encode('ascii'))
        P('i', len(nodes)); [P('fffB', *q) for q in nodes]
        P('i', len(edges)); [P('iifBBBH', *q) for q in edges]
        for group in (green, water):
            t = [triangles(q) for q in group]; t = np.vstack(t).astype('<f4') if t else np.zeros((0, 2), '<f4'); P('i', len(t)); f.write(t.tobytes())
        P('i', len(out)); [P('5fBB', *q) for q in out]
        P('i', len(cfg['places']))
        for t, lo, la in cfg['places']: q = T(Point(lo, la)); P('B', len(t)); f.write(t.encode()); P('ff', q.x, q.y)
    print(name, f'{x1-x0:.0f} x {z1-z0:.0f} m,', len(nodes), 'nodes,', len(edges), 'edges,', sum(q[5] > 0 for q in edges), 'raised,', sum(q[3] for q in nodes), 'signals,', len(out), 'building boxes,', len(water), 'water,', len(green), 'green,', os.path.getsize(path) // 1024, 'KB')
    if '--preview' in sys.argv:
        import matplotlib; matplotlib.use('Agg'); import matplotlib.pyplot as plt
        from matplotlib.collections import LineCollection, PolyCollection
        fig, ax = plt.subplots(figsize=(14, 15)); ax.set_facecolor('#d9d4c8'); M = lambda c: [(-a, b) for a, b in c]
        ax.add_collection(PolyCollection([M(q.exterior.coords) for q in green], fc='#8fb573')); ax.add_collection(PolyCollection([M(q.exterior.coords) for q in water], fc='#4a90b0'))
        R = [];
        for cx, cz, hx, hz, a, fl, k in out: ca, sa = math.cos(a), math.sin(a); R.append(M([(cx + ca * i * hx - sa * j * hz, cz + sa * i * hx + ca * j * hz) for i, j in ((-1, -1), (1, -1), (1, 1), (-1, 1))]))
        ax.add_collection(PolyCollection(R, array=np.array([q[5] for q in out], float), cmap='copper_r')); ax.add_collection(LineCollection([M(l.coords) for l in lines], colors=['#d03020' if q[5] else '#333' for q in edges], linewidths=[q[2] * .35 for q in edges]))
        ax.plot([-q[0] for q in nodes if q[3]], [q[1] for q in nodes if q[3]], 'c^')
        for t, lo, la in cfg['places']: q = T(Point(lo, la)); ax.text(-q.x, q.y, t, color='magenta', fontsize=11, weight='bold')
        ax.set_aspect('equal'); ax.autoscale(); fig.savefig(os.path.join(CACHE, name + '.png'), dpi=75, bbox_inches='tight')


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[2] not in CITIES: sys.exit(__doc__)
    (fetch if sys.argv[1] == 'fetch' else build)(sys.argv[2])
