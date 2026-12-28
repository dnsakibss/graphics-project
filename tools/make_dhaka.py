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
from north import Airport, Hundred
from make_city import CACHE, ENGLISH, HERE, RANK, RELEASE, label, polys, rects, triangles

CITY = (90.315, 23.700, 90.420, 23.813)  # Mirpur to Gulistan, with every street
BOX = (90.228, 23.388, 90.556, 23.8705)  # down to the far side of the Padma, and up to the airport and 300 Feet Road
# Outside the city the streets and houses are kept along these ways only: longitude and latitude, metres on both sides
WAYS = [(400, (90.345, 23.743), (90.334, 23.730), (90.346, 23.720), (90.358, 23.714), (90.347, 23.7065), (90.345, 23.698), (90.398, 23.701)),
        (350, (90.345, 23.698), (90.317, 23.695), (90.3105, 23.689), (90.325, 23.685), (90.343, 23.671), (90.353, 23.659)),
        (450, (90.398, 23.714), (90.404, 23.677)), (450, (90.412, 23.720), (90.4345, 23.710), (90.436, 23.695), (90.422, 23.683)),
        (700, (90.267, 23.4735), (90.2865, 23.4745), (90.2875, 23.4650)),
        (420, (90.386, 23.7655), (90.3925, 23.768), (90.399, 23.778), (90.4005, 23.794), (90.4045, 23.8115), (90.4135, 23.818), (90.4205, 23.824), (90.4185, 23.837), (90.4075, 23.852), (90.4000, 23.861), (90.4000, 23.8685)),
        (450, (90.4205, 23.824), (90.479, 23.8373), (90.522, 23.8373), (90.530, 23.8343), (90.540, 23.8345), (90.5550, 23.8385)),
        (1000, (90.3915, 23.852), (90.4045, 23.8355))]
EXPRESSWAY = 600   # the same for the expressway
LON0, LAT0 = 90.372, 23.752
KY = 110950.; KX = 111320 * math.cos(math.radians(LAT0))
# half width in metres: narrowest and widest a street of this kind can be, and the usual value where nothing limits it
WIDTH = dict(motorway=(5, 7, 6), trunk=(4.2, 7.5, 5.2), primary=(4.2, 7.5, 6), secondary=(3.8, 7, 5.5), tertiary=(3.0, 5, 4),
             residential=(2.5, 3.6, 3), unclassified=(2.5, 4, 3), living_street=(2.5, 2.8, 2.5), service=(2.5, 3, 2.5))
BANK = {'Beribadh Road': 2.8, 'Mirpur Beribadh Road': 2.8, 'Sadarghat-Gabtoli Road': 2.8}  # raised roads, metres above the land
ENGLISH.update({'জুলাই ৩৬ এক্সপ্রেসওয়ে': 'July 36 Expressway', 'পূর্বাচল লিংক রোড': 'Purbachal Link Road', 'ঢাকা মহানগর বাইপাস': 'Dhaka Bypass',
                'ঢাকা এলিভেটেড এক্সপ্রেসওয়ে': 'Dhaka Elevated Expressway', 'ঢাকা–আশুলিয়া এলিভেটেড এক্সপ্রেসওয়ে': 'Dhaka-Ashulia Elevated Expressway', 'বিআরটি লাইন ৩': 'BRT Line 3',
                'বিমানবন্দর সড়ক': 'Airport Road', 'ঢাকা - ময়মনসিংহ মহাসড়ক': 'Dhaka-Mymensingh Highway', 'ঢাকা-ময়মনসিংহ মহাসড়ক': 'Dhaka-Mymensingh Highway',
                'সদরঘাট - গাবতলী সড়ক': 'Beribadh Road', 'মিরপুর বেড়িবাধ সড়ক': 'Mirpur Beribadh Road', 'মোহাম্মদপুর বেড়িবাঁধ সংযোগ সড়ক': 'Mohammadpur Beribadh Link Road',
                'শের-ই-বাংলা মূল সড়ক': 'Sher-E-Bangla Road', 'নুরজাহান রোড': 'Nurjahan Road', 'সলিমুল্লাহ রোড': 'Salimullah Road',
                'ঢাকা-আরিচা মহাসড়ক': 'Dhaka-Aricha Highway', 'ঢাকা - আরিচা মহাসড়ক': 'Dhaka-Aricha Highway', 'দারুস সালাম রোড': 'Darus Salam Road',
                'ঢাকা-মাওয়া এক্সপ্রেসওয়ে': 'Dhaka-Mawa Expressway', 'মাওয়া-ভাঙ্গা এক্সপ্রেসওয়ে': 'Mawa-Bhanga Expressway',
                'জিঞ্জিরা - রামেরকান্দা সড়ক': 'Zinzira-Ramerkanda Road', 'বাবু বাজার সেতু (বুড়িগঙ্গা ২য় সেতু)': 'Babubazar Bridge',
                'প্রথম বাংলাদেশ-চীন মৈত্রী সেতু': 'Postogola Bridge', '১ম বুড়িগঙ্গা সেতু (পোস্তাগোলা সেতু)': 'Postogola Bridge',
                'মুন্সীগঞ্জ-লৌহজং-মাওয়া সড়ক': 'Louhajang-Mawa Road', 'মুন্সীগঞ্জ-টংগীবাড়ী-মাওয়া সড়ক': 'Tongibari-Mawa Road', 'ঢাকা-মাওয়া মহাসড়ক': 'Dhaka-Mawa Highway',
                'মাওয়া ফেরি টার্মিনাল সড়ক': 'Mawa Ferry Terminal Road', 'শরীয়তপুর সড়ক': 'Shariatpur Road', 'মেয়র মোহাম্মদ হানিফ ফ্লাইওভার': 'Mayor Hanif Flyover',
                'যাত্রাবাড়ি-গুলিস্তান ফ্লাইওভার': 'Mayor Hanif Flyover', 'নবাব ইউসুফ সড়ক': 'Nawab Yusuf Road', 'ধোলাইখাল সড়ক': 'Dholaikhal Road',
                'দয়াগঞ্জ সড়ক': 'Doyagonj Road', 'গেণ্ডারিয়া নতুন রাস্তা': 'Gendaria New Road', 'ঢাকা–কুমিল্লা মহাসড়ক': 'Dhaka-Cumilla Highway', 'মিটফোর্ড রোড': 'Mitford Road'})
NORTH = ('July 36 Expressway', 'Purbachal Link Road')
RAISED = 1.5       # the expressway and its service roads lie this much above the fields
PADMA = dict(length=6150., spans=41, deck=32., apart=5.45, half=4.75, rail=19.4)  # the main bridge: 41 spans of 150 m; the
# road lies 13.6 m above the underside of the truss, which leaves 18.3 m for ships
RAIL = 13.2        # height of the railway viaduct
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
    ('Dhanmondi to Gulistan', 'Parliament', 90.3800, 23.7588, 3),
    ('Airport and 300 Feet', 'Airport, Terminal 3', 90.41338, 23.84309, 1), ('Airport and 300 Feet', 'Airport, Terminals 1 and 2', 90.40674, 23.84747, 1),
    ('Airport and 300 Feet', 'Airport Railway Station', 90.4076, 23.8519, 4), ('Airport and 300 Feet', 'Khilkhet', 90.4197, 23.8300, 4),
    ('Airport and 300 Feet', 'Kuril Bishwa Road', 90.4213, 23.8195, 4), ('Airport and 300 Feet', '300 Feet, start', 90.4262, 23.8262, 6),
    ('Airport and 300 Feet', '300 Feet, first underpass', 90.4435, 23.8296, 6), ('Airport and 300 Feet', '300 Feet, Balu Bridge', 90.4750, 23.8365, 6),
    ('Airport and 300 Feet', '300 Feet, Purbachal', 90.4930, 23.8373, 6), ('Airport and 300 Feet', 'Kanchan Bridge', 90.5440, 23.8353, 4),
    ('Airport and 300 Feet', 'Banani', 90.4008, 23.7935, 4), ('Airport and 300 Feet', 'Mohakhali', 90.3995, 23.7781, 4),
    ('Keraniganj', 'Ghatarchar', 90.3385, 23.7365, 3), ('Keraniganj', 'Ati Bazar', 90.3340, 23.7308, 3), ('Keraniganj', 'Kholamora', 90.3575, 23.7143, 3),
    ('Keraniganj', 'Konakhola', 90.3450, 23.6982, 3), ('Keraniganj', 'Kadamtali', 90.3982, 23.7010, 4), ('Keraniganj', 'Babubazar Bridge', 90.4010, 23.7075, 4),
    ('Keraniganj', 'Jatrabari', 90.4345, 23.7100, 4), ('Keraniganj', 'Postogola Bridge', 90.4275, 23.6875, 4),
    ('Highway to Padma', 'Expressway, Keraniganj', 90.4000, 23.6705, 4), ('Highway to Padma', 'Dhaleshwari Toll Plaza', 90.3506, 23.6505, 4),
    ('Highway to Padma', 'Nimtola', 90.3330, 23.6160, 4), ('Highway to Padma', 'Hasara', 90.3125, 23.5925, 4), ('Highway to Padma', 'Sreenagar', 90.2910, 23.5345, 4),
    ('Highway to Padma', 'Mawa Toll Plaza', 90.2684, 23.4870, 5), ('Highway to Padma', 'Mawa Chowrasta', 90.2668, 23.4731, 3), ('Highway to Padma', 'Mawa Ferry Ghat', 90.2872, 23.4655, 2),
    ('Highway to Padma', 'Padma Bridge, Mawa end', 90.2648, 23.4705, 5), ('Highway to Padma', 'Padma Bridge, middle', 90.2611, 23.4440, 5), ('Highway to Padma', 'Padma Bridge, Jajira end', 90.2596, 23.4180, 5),
    ('Highway to Padma', 'Jajira Toll Plaza', 90.2545, 23.4080, 5)]


# Places that everybody knows are drawn by the game itself: kind, name of the outline in the map (or none), then the
# position, the way it faces (0 = north, turning left) and its height.
LANDMARKS = [(1, 'জাতীয় সংসদ ভবন', 90.37855, 23.76234, 3.14, 33.), (4, 'দক্ষিণ প্লাজা', 0, 0, 0., .3), (4, 'North Plaza', 0, 0, 0., .3),
             (4, 'শহীদ মিনার চত্ত্বর', 0, 0, 0., .3), (2, '', 90.39664, 23.72765, 3.14, 14.), (3, '', 90.35745, 23.75035, 4.84, 17.7)]


def fetch():
    import pyarrow.compute as pc, pyarrow.dataset as ds, pyarrow.fs as fs, pyarrow.parquet as pq, rasterio, urllib.request
    from rasterio.enums import Resampling
    from rasterio.warp import transform
    os.makedirs(CACHE, exist_ok=True)
    w, s, e, n = 90.225, 23.340, 90.575, 23.900
    s3 = fs.S3FileSystem(anonymous=True, region='us-west-2')
    for theme, kind in [('transportation', 'segment'), ('buildings', 'building'), ('base', 'water'), ('base', 'land_use'), ('base', 'land'), ('base', 'infrastructure')]:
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


def polyline(g): return [q for q in getattr(g, 'geoms', [g]) if q.geom_type == 'LineString']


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
    a, b, c, d = CITY; core = T(shapely.Polygon([(a, b), (c, b), (c, 23.742), (90.398, 23.742), (90.3925, 23.760), (90.386, 23.775), (90.386, d), (a, d)]))
    segments = rows('segment', area, ['geometry', 'names', 'subtype', 'class', 'connectors', 'level_rules', 'access_restrictions'])
    hundred = Hundred(T, segments); infra = rows('infrastructure', area, ['geometry', 'names', 'subtype', 'class', 'source_tags']); port = Airport(T, infra); shapely.prepare(port.field); shapely.prepare(port.solid)
    express = unary_union([T(r['g']) for r in segments if r['class'] == 'motorway' and r['g'].centroid.y < 23.703])
    core = unary_union([core, express.simplify(8).buffer(EXPRESSWAY, quad_segs=3)] + [T(LineString(w[1:])).buffer(w[0], quad_segs=3) for w in WAYS]).intersection(B)
    around = unary_union([core.buffer(1200, quad_segs=2), T(box(*CITY))]).intersection(B); shapely.prepare(core); shapely.prepare(around)
    # the Padma Bridge: its axis runs midway between the two carriageways where they come close together
    pair = sorted((T(r['g']) for r in segments if r['class'] == 'motorway' and any((q['value'] or 0) > 1 for q in r['level_rules'] or []) and r['g'].bounds[1] < 23.45 and r['g'].length > .05), key=lambda g: -g.length)[:2]
    t = np.arange(0, pair[0].length, 25.); P = shapely.line_interpolate_point(pair[0], t); Q = shapely.line_interpolate_point(pair[1], shapely.line_locate_point(pair[1], P))
    c = (shapely.get_coordinates(P) + shapely.get_coordinates(Q)) / 2; on = np.where(shapely.distance(P, Q) < 17)[0]; run = max(np.split(on, np.where(np.diff(on) > 2)[0] + 1), key=len)
    axis = LineString(c[run]).simplify(1.); print('Padma Bridge: the carriageways run together for', round(axis.length), 'm'); long = LineString(c)
    a = long.project(Point(axis.interpolate(.5, normalized=True))) - PADMA['length'] / 2; axis = substring(long, a, a + PADMA['length']).simplify(.6); shapely.prepare(axis)
    ground = [q for r in segments if r['class'] == 'motorway' and r['g'].centroid.y < 23.691 for q in [T(r['g'])] if not (q.length > 5000 and q.distance(axis) < 1)]
    ground += [substring(q, a, b) for q in pair for a, b in ((0, 60), (q.length - 60, q.length))]
    south = T(box(BOX[0], BOX[1], BOX[2], 23.6915)); wayside = unary_union(ground).simplify(1).buffer(34, quad_segs=3).intersection(south); shapely.prepare(wayside)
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
    for si, r in enumerate(segments):
        lv = [(q['between'] or [0, 1], q['value']) for q in (r['level_rules'] or []) if (q['value'] or 0) > 0]
        g = T(r['g']); L = g.length
        if L < 1: continue
        if r['subtype'] == 'rail' and r['class'] in ('subway', 'light_rail', 'monorail') and lv:
            rails += [(q, 0) for q in getattr(g.intersection(B), 'geoms', [g.intersection(B)]) if q.geom_type == 'LineString']
        if r['subtype'] == 'rail' and r['class'] == 'standard_gauge' and r['g'].bounds[3] > 23.76: rails += [(q, 2) for q in polyline(g.intersection(core.intersection(T(box(90.38, 23.765, 90.43, 23.88)))))]
        if r['subtype'] == 'rail' and 'পদ্মা' in str((r['names'] or {}).get('primary')): rails += [(q, 1) for q in getattr(g.intersection(B), 'geoms', [g.intersection(B)]) if q.geom_type == 'LineString']
        if r['subtype'] != 'road' or r['class'] not in WIDTH: continue
        if r['class'] in ('service', 'residential', 'living_street', 'unclassified') and not core.intersects(g) or not around.intersects(g): continue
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
            whole = substring(g, a, b, normalized=True).simplify(.35)
            if not around.contains(whole): whole = whole.intersection(around)
            if RANK.get(r['class'], 1) < 3 and port.field.intersects(whole): whole = whole.difference(port.field)
            for q in getattr(whole, 'geoms', [whole]):
                if q.geom_type != 'LineString' or q.length < 1: continue
                bank = 0 if deck else BANK.get(nm, 0) or (RAISED if wayside.contains(q) else 0)
                c = list(shapely.segmentize(q, 12 if deck or nm in NORTH or not bank and wayside.intersects(q) else 25 if bank or RANK.get(r['class'], 1) >= 4 else 60).coords)
                if ow < 0: c = c[::-1]
                for p, t in zip(c, c[1:]):
                    i, j = node(p), node(t)
                    if i != j: edges.append([i, j, r['class'], RANK.get(r['class'], 1), abs(ow), min(deck, 2), names.index(nm), si, bank])
    # keep the largest connected street network
    # two village lanes pass under the Balu bridge, where the game has no height for them; the bump of Airport Road at the terminal is no bridge
    at = lambda q, x, z, r: math.hypot((nodes[q[0]][0] + nodes[q[1]][0]) / 2 - x, (nodes[q[0]][1] + nodes[q[1]][1]) / 2 - z) < r
    edges = [q for q in edges if not (q[3] == 2 and at(q, -11797, 9463, 34) and abs(nodes[q[0]][0] - nodes[q[1]][0]) < 3)]
    for q in edges:
        if q[3] == 6 and q[5] == 1 and at(q, -4196, 10333, 95): q[5] = 0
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
    hundred.fix(nodes, edges, names)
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
    # the bridge itself: both carriageways at their real distance from its axis
    padma = {names.index(n) for n in names if n == 'Mawa-Bhanga Expressway'}; names.append('Padma Bridge'); onpadma = set()
    for q in edges:
        if q[2] == 'motorway' and q[5] and q[6] in padma and axis.distance(Point(nodes[q[0]][:2])) < 2500 and nodes[q[0]][1] > T(Point(0, 23.4085)).y and nodes[q[0]][1] < T(Point(0, 23.4845)).y: onpadma |= set(q[:2]); q[6] = len(names) - 1
    for i in onpadma:
        p = Point(nodes[i][:2]); s = axis.project(p); over = p.distance(axis.interpolate(s)) if s in (0, axis.length) else 0
        if over > 90: continue
        s = min(max(s, 1), axis.length - 1); a, b = axis.interpolate(s - 1), axis.interpolate(s + 1); d = np.array([b.x - a.x, b.y - a.y]) / 2; n = np.array([d[1], -d[0]]); c = axis.interpolate(s)
        off = (p.x - c.x) * n[0] + (p.y - c.y) * n[1]; along = (p.x - c.x) * d[0] + (p.y - c.y) * d[1]; k = 1 - over / 90
        off += (math.copysign(PADMA['apart'], off) - off) * k; nodes[i][0], nodes[i][1] = c.x + d[0] * along + n[0] * off, c.y + d[1] * along + n[1] * off
    # where the expressway passes over a street its ramps start further away than the bridge itself
    adj = collections.defaultdict(list)
    for k, q in enumerate(edges): adj[q[0]].append(k); adj[q[1]].append(k)
    city = T(Point(0, CITY[1])).y; line = lambda q: LineString([nodes[q[0]][:2], nodes[q[1]][:2]]); low = [k for k, q in enumerate(edges) if not q[5] and nodes[q[0]][1] < city]
    lt = STRtree([line(edges[k]) for k in low]); done = set(); spans = {}
    for k0, q in enumerate(edges):
        if q[2] != 'motorway' or not q[5] or k0 in done or nodes[q[0]][1] > city or q[0] in onpadma: continue
        run, st = [], [k0]; done.add(k0)
        while st:
            k = st.pop(); run.append(k)
            for i in edges[k][:2]:
                for m in adj[i]:
                    if edges[m][5] and m not in done: done.add(m); st.append(m)
        ends = {i for k in run for i in edges[k][:2]}
        over = any(not ({edges[low[j]][0], edges[low[j]][1]} & ends) for k in run for j in lt.query(line(edges[k]), predicate='intersects'))
        for k in run: spans[k] = (k0, over)
        if not over: continue
        for i in list(ends):
            at, way = i, 0.
            for m in adj[i]:
                if edges[m][5] or edges[m][2] != 'motorway': continue
                k, at, way = m, i, 0.
                while way < 135:
                    e = edges[k]; e[5], e[8] = 1, 0; spans[k] = (k0, over); done.add(k); way += line(e).length; at = e[0] + e[1] - at
                    on = [n for n in adj[at] if n != k and edges[n][2] == 'motorway' and not edges[n][5]]
                    if len(adj[at]) != 2 or not on: break
                    k = on[0]
    flat = [len(q) > 9 for q in edges]
    # outside the city the map draws ramps and the streets beside them closer together than they fit: move the streets aside
    N = np.array([q[:2] for q in nodes]); ia, ib = np.array([q[0] for q in edges]), np.array([q[1] for q in edges]); dk = np.array([q[5] > 0 for q in edges])
    wall = dk & np.array([q[3] >= 4 for q in edges]) & (N[ia][:, 1] < city) | np.array([q[2] == 'motorway' and bool(names[q[6]]) for q in edges]) & (N[ia][:, 1] < city)
    free = np.ones(len(N), bool); free[ia[wall | dk]] = free[ib[wall | dk]] = False; free &= N[:, 1] < city; wide = np.zeros(len(N))
    for q in edges:
        for i in q[:2]: wide[i] = max(wide[i], 2.9 if q[3] <= 3 or q[2] == 'motorway' else 3.6)
    way = np.zeros((len(N), 2))
    for q in edges:
        if free[q[0]] or free[q[1]]: v = N[q[1]] - N[q[0]]; v = v / (np.hypot(*v) + 1e-9); [way.__setitem__(i, v) for i in q[:2]]
    kw = np.where(wall)[0]; P, Q = N[ia[kw]], N[ib[kw]]; wt = STRtree(shapely.linestrings(np.stack([P, Q], 1))); V = (Q - P) / np.hypot(*(Q - P).T)[:, None]; mv = np.where(free)[0]; start = N.copy()
    for turn in range(5):
        i, j = wt.query(shapely.points(N[mv]), predicate='dwithin', distance=9); i = mv[i]; on = np.clip(((N[i] - P[j]) * V[j]).sum(1), 0, np.hypot(*(Q - P)[j].T))
        off = N[i] - P[j] - V[j] * on[:, None]; d = np.hypot(*off.T); lack = 4.7 + wide[i] + .45 - d; ok = (lack > 0) & (d > .8) & (np.abs((V[j] * way[i]).sum(1)) > .93); push = np.zeros_like(N); most = np.zeros(len(N))
        for a, b, c, e in zip(i[ok], off[ok], d[ok], lack[ok]):
            if e > most[a]: most[a] = e; push[a] = b / c * e
        N += push * .7; far = np.hypot(*(N - start).T); N = start + (N - start) * np.minimum(1, 4.5 / np.maximum(far, 1e-6))[:, None]
    for i in mv: nodes[i][:2] = N[i].tolist()
    print(int((np.hypot(*(N - start).T) > .3).sum()), 'street points moved away from ramps')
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
    # lanes that run side by side in the same direction: toll plazas, ramps and service roads
    bridge = np.array([q[0] in onpadma and q[1] in onpadma for q in edges]); half[bridge] = PADMA['half']
    q1 = np.where((M[:, 1] < city) & (one == 1) & (rank >= 2) & ~bridge)[0]; aside = np.column_stack([D[:, 1], -D[:, 0]])
    probe = shapely.linestrings(np.stack([M[q1] - aside[q1] * 45, M[q1] + aside[q1] * 45], 1)); a, b = mt.query(probe, predicate='intersects'); beside = collections.defaultdict(list)
    for s, t, d in zip(q1[a], b, shapely.distance(shapely.points(M[q1][a]), shapely.intersection(probe[a], seglines[b]))):
        if s != t and one[t] and (D[s] * D[t]).sum() > .94 and d > 2.2: beside[s].append((d, t))
    toll = np.zeros(len(edges), bool)
    for s, v in beside.items(): toll[s] = sum(d < 40 and cls[t] == 'motorway' for d, t in v) >= 3 and cls[s] == 'motorway'
    for s, v in beside.items():
        d, t = min(v)
        if toll[s]: half[s] = min(max(d / 2 - .25, 1.7), 3)
        elif cls[s] == 'motorway' and names[edges[s][6]]: half[s] = 4.7
        else: half[s] = max(2.3, min(half[s], d - half[t] - .4))
    low = (deck > 0) & (M[:, 1] < city) & ~bridge; half[low] = np.minimum(half[low], 5)
    # the service roads are 5.5 m wide, and a low barrier with a fence keeps them apart from the expressway
    main = np.array([c == 'motorway' and bool(names[q[6]]) for c, q in zip(cls, edges)]) & ~bridge & (M[:, 1] < city) & ~toll; q2 = np.where((M[:, 1] < city) & (rank >= 2) & (deck == 0) & np.array([c != 'motorway' for c in cls]))[0]
    a, b = mt.query(shapely.points(M[q2]), predicate='dwithin', distance=17); mate = {}
    for s, t in zip(q2[a], b):
        d = shapely.distance(shapely.points(M[s]), seglines[t])
        if main[t] and abs((D[s] * D[t]).sum()) > .94 and d < mate.get(s, (99, 0))[0]: mate[s] = (d, t)
    half[main] = np.minimum(half[main], 4.7)
    for s, (d, t) in mate.items(): half[s] = max(2.3, min(2.9, d - half[t] - .4))
    beam = np.where(low & (rank >= 4))[0]; bt = STRtree(seglines[beam]); q3 = np.where((M[:, 1] < city) & (deck == 0))[0]
    for s, t in zip(*bt.query(shapely.points(M[q3]), predicate='dwithin', distance=12)):
        s, t = q3[s], beam[t]
        if abs((D[s] * D[t]).sum()) > .93: half[s] = max(2.3, min(half[s], shapely.distance(shapely.points(M[s]), seglines[t]) - half[t] - .35))
    for s, (d, t) in mate.items():
        w = d - half[s] - half[t]
        if w < .55 or deck[t]: continue
        n = aside[s] * (1 if ((A[t] - M[s]) * aside[s]).sum() > 0 else -1); c = LineString([A[s] + n * (half[s] + w / 2), C[s] + n * (half[s] + w / 2)])
        near = [i for i in mt.query(c.buffer(9)) if i not in (s, t) and not deck[i]]; other_way = [i for i in near if abs((D[i] * D[s]).sum()) < .9995 or cls[i] != 'motorway' and names[edges[i][6]] != names[edges[s][6]]]
        c = c.difference(unary_union([seglines[i].buffer(half[i] + .8) for i in other_way])) if other_way else c
        for p in getattr(c, 'geoms', [c]):
            if p.geom_type == 'LineString' and p.length > 3: medians.append((p, .24, s))
    hundred.widths(nodes, edges, half)
    ground = np.where(deck == 0)[0]; gt = STRtree(seglines[ground])
    for k in q0:
        o = other[k]
        if o < 0 or k in hundred.along or o in hundred.along: continue   # between those two lies the expressway
        w = gap[k] - half[k] - half[o]
        if w < .5: continue
        off = half[k] + w / 2; c = LineString([A[k] + R[k] * off, C[k] + R[k] * off])
        near = [ground[i] for i in gt.query(c.buffer(w / 2 + 9))]; cut = [seglines[i].buffer(half[i] + 1.2, cap_style='flat') for i in near if i != k and i != o and not (one[i] and abs((D[i] * D[k]).sum()) > .9)]
        c = c.difference(unary_union(cut)) if cut and deck[k] == 0 else c
        # both sides find the same divider, so keep the one of the carriageway that heads north (or west)
        if (R[k][0], R[k][1]) < (0, 0): continue
        for p in getattr(c, 'geoms', [c]):
            if p.geom_type == 'LineString' and p.length > 2.5: medians.append((p, .28 if bridge[k] else min(w / 2 - .1, 5), k))
    for k in sorted(hundred.main):   # the green strip between the expressway and its service road
        c = shapely.line_interpolate_point(seglines[k], .5, normalized=True); s0 = hundred.axis.project(c)
        if deck[k] or hundred.cut(s0): continue
        w = (14.5 if half[k] > 6 else 11.5) - half[k] - .2; c = LineString([A[k] - R[k] * (half[k] + w / 2), C[k] - R[k] * (half[k] + w / 2)]); medians.append((c, w / 2, k))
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
    main = {i for q in edges if q[3] >= 4 and not q[8] and not q[5] for i in q[:2]}; cross = [N[i] for i in np.where(Y > 2)[0] if i in main]
    if cross:
        near, _ = cKDTree(np.array(cross)).query(N); onroad = np.zeros(len(nodes), bool); under = np.zeros(len(nodes), bool)
        for q in edges:
            for i in q[:2]: onroad[i] |= q[3] >= 3 and not q[5]; under[i] |= q[5] > 0
        Y[(near < 75) & onroad & ~under] = 2.8; Y[(near < 45) & ~under] = 2.8
    # a street that runs over the slope of the expressway's embankment follows that slope
    kb = np.array([k for k, q in enumerate(edges) if q[8] and M[k][1] < city]); low = np.array(sorted({i for q in edges if not q[5] and not q[8] for i in q[:2] if N[i][1] < city}))
    for i, k in zip(*STRtree(seglines[kb]).query(shapely.points(N[low]), predicate='dwithin', distance=10)):
        i, k = low[i], kb[k]; Y[i] = max(Y[i], edges[k][8] - max(0, shapely.distance(shapely.points(N[i]), seglines[k]) - half[k] - (1.9 if rank[k] > 1 else .5)) * .65)
    hq = [(-y, i) for i, y in enumerate(Y) if y]; heapq.heapify(hq)
    while hq:
        y, u = heapq.heappop(hq); y = -y
        if y < Y[u]: continue
        for k in adj[u]:
            v = edges[k][0] + edges[k][1] - u; t = y - (0 if flat[k] else .045 if rank[k] >= 4 else .075) * Ln[k]
            if t > .05 and t > Y[v] and not edges[k][5]: Y[v] = t; heapq.heappush(hq, (-t, v))
    dist = np.full(len(nodes), 1e9); top = np.zeros(len(nodes))
    for i in range(len(nodes)):
        up = [edges[k][5] for k in adj[i]]; top[i] = PADMA['deck'] if i in onpadma else max(BIG_BRIDGE if (big[k] if k in spans else edges[k][7] in byseg) and edges[k][5] else (RAISED + 5.6 if k in spans else 6.6 * edges[k][5]) for k in adj[i])
        rim = min(N[i][0] - x0, x1 - N[i][0], N[i][1] - z0, z1 - N[i][1]) < 1 and max(up) == min(up)
        if min(up) == 0 and not rim: dist[i] = Y[i] / .06; hq.append((dist[i], i))
    ease = np.where(bridge, .06, np.where([k in spans for k in range(len(edges))], .045, .06)) / .06
    heapq.heapify(hq)
    while hq:
        d, u = heapq.heappop(hq)
        if d > dist[u]: continue
        for k in adj[u]:
            if not edges[k][5]: continue
            v = edges[k][0] + edges[k][1] - u; t = d + Ln[k] * ease[k]
            if t < dist[v]: dist[v] = t; heapq.heappush(hq, (t, v))
    # the approach viaducts climb evenly from their first pier to the full height at the first truss
    grade = {}
    for i in onpadma:
        s = axis.project(Point(N[i])); end = s > axis.length / 2
        if Point(N[i]).distance(axis.interpolate(axis.length if end else 0)) < 25: grade[end] = max(grade.get(end, 0), PADMA['deck'] / dist[i])
    print('approach slopes', {('Mawa' if axis.interpolate(axis.length if e else 0).y > axis.centroid.y else 'Jajira'): round(g, 4) for e, g in grade.items()})
    for i in onpadma: dist[i] *= grade[axis.project(Point(N[i])) > axis.length / 2] / .06
    for i in onpadma:  # rounded at the foot and at the top
        t = min(dist[i] * .06 / PADMA['deck'], 1); r = .12; k = t if r <= t <= 1 - r else (t * t / r + r) / 2 if t < r else 1 - ((1 - t) ** 2 / r + r) / 2
        dist[i] = PADMA['deck'] * (k - r / 2) / (1 - r) / .06 + (1 if t >= 1 else 0)
    for i, q in enumerate(nodes): q[2] = float(min(max(top[i], Y[i]), dist[i] * .06) if top[i] else Y[i])
    # a ramp that joins a higher flyover climbs to it evenly, and what passes over that ramp makes room for it
    lift = np.array([q[2] for q in nodes]); before = lift.copy(); over = np.where((deck > 0) & ~bridge)[0]; ot = STRtree(seglines[over])
    a, b = ot.query(seglines[over], predicate='crosses'); pairs = [(over[i], over[j]) for i, j in zip(a, b) if deck[over[i]] < deck[over[j]] and not set(edges[over[i]][:2]) & set(edges[over[j]][:2])]
    def height(k, p): t = shapely.line_locate_point(seglines[k], p, normalized=True); return lift[edges[k][0]] * (1 - t) + lift[edges[k][1]] * t
    for turn in range(4):
        hq = [(-y, i) for i, y in enumerate(lift) if y > 7 and i not in onpadma]; heapq.heapify(hq)
        while hq:
            y, u = heapq.heappop(hq); y = -y
            if y < lift[u]: continue
            for k in adj[u]:
                v = edges[k][0] + edges[k][1] - u; t = min(y - (.055 if deck[k] > 1 else .08) * Ln[k], dist[v] * .1)
                if edges[k][5] and v not in onpadma and t > lift[v] + .05: lift[v] = t; heapq.heappush(hq, (-t, v))
        raised = 0
        for k, o in pairs:
            if max(lift[i] - before[i] for i in edges[k][:2]) < .3: continue
            p = shapely.intersection(seglines[k], seglines[o]).centroid; need = height(k, p) + 5.7 - height(o, p)
            if need > .2:
                raised += 1
                for i in edges[o][:2]: lift[i] += need
        print(raised, 'flyovers raised above a ramp')
        if not raised: break
    for q, y in zip(nodes, lift): q[2] = float(y)
    print(int((lift > before + .05).sum()), 'points of ramps lifted, highest', lift.max().round(1))
    peak = collections.defaultdict(float)  # short culverts are nearly level
    for q in edges:
        if q[5]: peak[q[7]] = max(peak[q[7]], nodes[q[0]][2], nodes[q[1]][2])
    for k, (r, over) in spans.items():
        if big[k]: spans[r] = (r, True)
    for i in {i for k, q in enumerate(edges) if q[5] and (not spans[spans[k][0]][1] if k in spans else peak[q[7]] < 3.2) for i in q[:2]} - onpadma: nodes[i][2] = float(Y[i] + (nodes[i][2] - Y[i]) * .25)
    hundred.heights(nodes, edges, Y)
    for i, q in enumerate(nodes):          # working traffic lights are rare: only where big named roads cross
        r = [edges[k] for k in adj[i]]; q[3] = int(len(r) >= 3 and len({t[6] for t in r if t[3] >= 4 and t[6]}) >= 2 and q[2] < .1 and q[1] > city and not any('Highway' in names[t[6]] for t in r))
    for k in hundred.main | hundred.along:
        for i in edges[k][:2]: nodes[i][3] = 0
    pos = [(i, q) for i, q in enumerate(nodes) if q[3]]
    for a, (i, q) in enumerate(pos):
        for j, t in pos[:a]:
            if t[3] and math.hypot(q[0] - t[0], q[1] - t[1]) < 60: q[3] = 0; break
    # ---- raised streets that run close together share one piece of raised land, without a ditch between them
    up = [k for k in ground if min(nodes[edges[k][0]][2], nodes[edges[k][1]][2]) > .8]; crest = [seglines[k].buffer(half[k] + (1.9 if rank[k] > 1 else .5), quad_segs=2) for k in up]; ut = STRtree(seglines[up])
    whole = unary_union(crest); gaps = whole.buffer(18, join_style='mitre').buffer(-18.3, join_style='mitre').difference(whole.buffer(-.3)); fills = []
    ramps = [k for k in spans if min(nodes[edges[k][0]][2], nodes[edges[k][1]][2]) < RAISED + 1.6]; gaps = gaps.difference(unary_union([seglines[k].buffer(half[k] + .2, cap_style='flat') for k in ramps]))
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
    empty = unary_union([port.field, port.solid, hundred.water] + hundred.holes()); shapely.prepare(empty)
    green = [p for q in green for p in (polys(q.difference(empty)) if empty.intersects(q) else [q])]; trees = [p for p in trees if not empty.intersects(p)]
    foot = lambda k: seglines[k].buffer(half[k] + 1.8 + 1.4 * max(0, nodes[edges[k][0]][2], nodes[edges[k][1]][2]), cap_style='round', quad_segs=2)
    dry = unary_union([foot(k) for k in ground]); water = polys(unary_union(wet).intersection(B).buffer(-.3).simplify(.8).difference(dry.simplify(.4)).buffer(0))
    # ---- buildings with measured heights
    H = Heights().of(list(shapes)); W = STRtree(water); out = []; labels = []; garage = Point(*T(Point(*next(j[1:] for j in JOBS if j[0] == 'GARAGE'))).coords[0]).buffer(17)
    et = STRtree(seglines); major = STRtree(seglines[rank >= 3]); near = collections.defaultdict(list)
    big = shapely.buffer(shapes, 9); a, b = et.query(big, predicate='intersects')
    for i, k in zip(a, b): near[i].append(k)
    front = np.zeros(len(shapes), bool); front[major.query(shapely.centroid(shapes), predicate='dwithin', distance=34)[0]] = True
    # villages stand under their trees
    out_of_town = T(Point(0, 23.695)).y
    for g in shapes:
        c = g.centroid
        if c.y < out_of_town and random.random() < .45:
            a = random.random() * 6.283; r = math.sqrt(g.area) * .6 + random.uniform(3, 8); trees.append(Point(c.x + math.cos(a) * r, c.y + math.sin(a) * r))
    known = {q[1]: q for q in LANDMARKS if q[1]}; marks = []
    for r, g in zip(raw, shapes):
        q = known.get((r['names'] or {}).get('primary'))
        if q and g.area > 2000: marks.append((q, max(polys(g.simplify(.3).buffer(0)), key=lambda p: p.area)))
    marks += [(q, T(Point(*q[2:4])).buffer(8, quad_segs=2)) for q in LANDMARKS if not q[1]]
    spare = STRtree([p.buffer(-3) for q, p in marks if q[1]] + [LineString([(p.centroid.x + math.cos(q[4]) * 62 * s, p.centroid.y - math.sin(q[4]) * 62 * s) for s in (-1, 1)]).buffer(27) for q, p in marks if q[0] == 3] +
                   [unary_union([p for q, p in marks if q[3] == 23.76234 or q[1] == LANDMARKS[1][1]]).convex_hull])
    spare = STRtree(list(spare.geometries) + polys(empty))
    taken, flooded = set(spare.query(shapes, predicate='intersects')[0]), collections.defaultdict(list)
    for i, k in zip(*W.query(shapes, predicate='intersects')): flooded[i].append(water[k])
    for i, (r, g) in enumerate(zip(raw, shapes)):
        if g.intersects(garage) or (r['names'] or {}).get('primary') in known: continue
        if i in taken: continue
        g = g.simplify(.4).buffer(0)
        if i in near: g = g.difference(unary_union([seglines[k].buffer(half[k] + (.9 if rank[k] > 1 else .3), cap_style='flat' if deck[k] else 'round', quad_segs=2) for k in near[i]]))
        if i in flooded: g = g.difference(unary_union(flooded[i]))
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
    # ---- the railway, on its viaduct and then inside the truss of the Padma Bridge
    tracks = []
    for q, kind in rails:
        c = np.array(shapely.segmentize(q.simplify(.5), 30).coords); y = np.full(len(c), RAIL)
        if kind == 2: y[:] = 0
        elif kind:
            if not q.intersects(around): continue
            c = c[shapely.intersects(around, shapely.points(c))]; p = shapely.points(c); d = shapely.distance(p, axis); s = shapely.line_locate_point(axis, p); y = np.maximum(RAIL, PADMA['rail'] - d * .008)
            on = (s > 0) & (s < axis.length); c[on] = shapely.get_coordinates(shapely.line_interpolate_point(axis, s[on])); y[on] = PADMA['rail']
        tracks.append((kind, c, y))
    # ---- toll plazas: a roof across the lanes and a booth between every two of them
    booths = [T(r['g']) for r in rows('infrastructure', area, ['geometry', 'class']) if r['class'] == 'toll_booth']; booths = [p for p in booths if p.distance(express) < 40 and p.y < city]
    group = unary_union([p.buffer(45) for p in booths]); plazas = []; tk = np.where(toll)[0]; tt = STRtree(seglines[tk])
    for g in polys(group):
        pts = [p for p in booths if g.contains(p)]; c = shapely.MultiPoint(pts).centroid; k = tk[tt.nearest(c)]; d, n = D[k], np.array([D[k][1], -D[k][0]]); ray = LineString([(c.x - n[0] * 70, c.y - n[1] * 70), (c.x + n[0] * 70, c.y + n[1] * 70)])
        at = sorted((((x.x - c.x) * n[0] + (x.y - c.y) * n[1]), half[tk[i]]) for i in tt.query(ray, predicate='intersects') for x in [ray.intersection(seglines[tk[i]]).centroid]); gaps = [at[0][0] - at[0][1] - .8]
        for (a, h), (b, w) in zip(at, at[1:]):
            if b - w - a - h > .3: gaps.append((a + h + b - w) / 2)
        gaps.append(at[-1][0] + at[-1][1] + .8); print('toll plaza', round(LON0 - c.x / KX, 4), round(LAT0 + c.y / KY, 4), len(at), 'lanes', len(gaps), 'booths')
        plazas.append((c, math.atan2(d[0], d[1]), [(c.x + n[0] * v, c.y + n[1] * v) for v in gaps]))
    # ---- write
    path = os.path.join(HERE, 'maps', 'dhaka.city')
    with open(path, 'wb') as f:
        P = lambda fmt, *a: f.write(struct.pack('<' + fmt, *a)); S = lambda t: (P('B', len(t)), f.write(t.encode('ascii', 'ignore')))
        f.write(b'CITY'); P('ii4f', 4, 1, x0, z0, x1, z1); P('i', len(names)); [S(t) for t in names]
        P('i', len(nodes)); [P('fffB', *q) for q in nodes]
        P('i', len(edges)); [P('iifBBBH', q[0], q[1], half[k], q[3], q[4], q[5], q[6]) for k, q in enumerate(edges)]
        def squares(group):  # large areas are cut along the drawing cells of the game
            for q in group:
                a, b, c, d = q.bounds
                if c - a < 200 and d - b < 200: yield q; continue
                g = [box(x0 + i * 160, z0 + j * 160, x0 + i * 160 + 160, z0 + j * 160 + 160) for i in range(int((a - x0) // 160), int((c - x0) // 160) + 1) for j in range(int((b - z0) // 160), int((d - z0) // 160) + 1)]
                shapely.prepare(q); g = np.array(g); full = shapely.contains(q, g); yield from g[full]; part = g[~full & shapely.intersects(q, g)]
                yield from (p for h in shapely.intersection(q, part) for p in polys(h) if p.area > .5)
        for group in (green, water):
            t = [triangles(q) for q in group]; t = np.vstack(t).astype('<f4'); P('i', len(t)); f.write(t.tobytes())
        P('i', len(out)); [P('5fBB', *q[:5], int(q[5] * 2), q[6]) for q in out]
        P('i', len(JOBS))
        for t, lo, la in JOBS: q = T(Point(lo, la)); S(t); P('ff', q.x, q.y)
        P('i', len(medians))
        for p, w, k in medians:
            (ax, az), (bx, bz) = p.coords[0], p.coords[-1]; e = edges[k]; t = [float(np.clip(((x - A[k][0]) * D[k][0] + (z - A[k][1]) * D[k][1]) / Ln[k], 0, 1)) for x, z in ((ax, az), (bx, bz))]
            ya, yb = [nodes[e[0]][2] + (nodes[e[1]][2] - nodes[e[0]][2]) * u for u in t]; P('7fB', ax, ya, az, bx, yb, bz, w, int(deck[k] > 0 or edges[k][5] > 0))
        P('i', len(fills)); f.write(fills.astype('<f4').tobytes())
        P('i', len(labels)); [(P('i', i), S(t)) for i, t in labels]
        P('i', len(trees)); [P('ff', p.x, p.y) for p in trees]
        P('i', len(tracks))
        for kind, c, y in tracks: P('Bi', kind, len(c)); [P('fff', p[0], h, p[1]) for p, h in zip(c, y)]
        P('i', len(SPAWNS))
        for g, t, lo, la, r in SPAWNS: q = T(Point(lo, la)); S(g); S(t); P('ffB', q.x, q.y, r)
        P('i', len(marks) + 1 + len(plazas)); c = axis.interpolate(.5, normalized=True)
        P('B4f', 5, c.x, c.y, 0, PADMA['deck']); P('i', PADMA['spans'] + 1); [P('ff', p.x, p.y) for p in [axis.interpolate(i / PADMA['spans'], normalized=True) for i in range(PADMA['spans'] + 1)]]; P('ii', 0, 0)
        for c, yaw, v in plazas: P('B4f', 6, c.x, c.y, yaw, 7.); P('i', len(v)); [P('ff', *t) for t in v]; P('ii', 0, 0)
        for q, p in marks:
            c = p.centroid if not q[2] else T(Point(*q[2:4])); P('B4f', q[0], c.x, c.y, q[4], q[5]); ring = list(shapely.geometry.polygon.orient(p).exterior.coords)[:-1]
            P('i', len(ring)); [P('ff', *t) for t in ring]; t = triangles(p); P('i', len(t)); f.write(np.asarray(t, '<f4').tobytes())
            b = rects(p) if q[0] == 1 else []; P('i', len(b)); [P('5f', *t) for t in b]
        # ---- missing pieces of ground, footbridges, and the airport
        holes = hundred.cuts(); P('i', len(holes)); [P('B10f', *t) for t in holes]
        walks = hundred.footbridges(segments); P('i', len(walks)); [P('4f', *a, *b) for a, b in walks]
        pave = [(k, triangles(p)) for k, g in port.paving() for q in polys(g) for p in squares([q])]; n = sum(len(t) // 3 if t.ndim == 2 and t.shape[1] == 2 else len(t) for k, t in pave); P('i', n)
        for k, t in pave: [P('B6f', k, *v) for v in np.asarray(t, '<f4').reshape(-1, 6)]
        P('6f', *port.O, *port.d, *port.n)
        print(len(holes), 'pieces cut out of the ground,', n, 'triangles of runway and apron, airport at', *port.O.round(1))
    print(f'{x1 - x0:.0f} x {z1 - z0:.0f} m,', len(nodes), 'nodes,', len(edges), 'edges,', int((deck > 0).sum()), 'raised,', sum(q[3] for q in nodes), 'signals,', len(out), 'building boxes,', len(labels), 'names,',
          len(medians), 'dividers,', len(trees), 'trees,', len(rails), 'rails,', len(water), 'water,', len(green), 'green,', os.path.getsize(path) // 1024, 'KB')
    for c in ('trunk', 'primary', 'secondary', 'tertiary', 'residential', 'living_street'):
        h = half[[q == c for q in cls]]; print(c, 'half width', np.percentile(h, [5, 25, 50, 75, 95]).round(1))
    print('heights', np.percentile([q[5] for q in out], [5, 25, 50, 75, 95, 99.9]).round(1), 'unknown', int((H < 2.2).sum()))
    if '--save' in sys.argv: import pickle; pickle.dump(dict(A=A, C=C, half=half, rank=rank, deck=deck, nodes=nodes, edges=edges, med=[(p, w) for p, w, k in medians], out=out, names=names), open('/tmp/dhaka.pkl', 'wb'))


if __name__ == '__main__':
    (fetch if sys.argv[1:2] == ['fetch'] else build)()
