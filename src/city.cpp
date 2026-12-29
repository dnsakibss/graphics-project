#include "airport.h"
#include "city.h"
#include <map>
#include <queue>
bool cityOn = false;
int cityHand = 1;
std::vector<RoadNode> nodes;
std::vector<RoadEdge> roads;
std::vector<Tower> towers;
std::vector<std::string> streetNames;
std::vector<float> greens, lakes, realTrees;
std::vector<Divider> dividers;
std::vector<Fill> fills;
static std::vector<std::vector<int>> fillCells;
std::vector<RailLine> railLines;
std::vector<SpawnPlace> spawnPlaces;
std::vector<Landmark> landmarks;
std::vector<std::pair<int, std::string>> towerNames;
std::vector<Cut> cuts;
static std::vector<std::vector<int>> cutCells;
std::vector<Footbridge> footbridges;
std::vector<Paving> paving;
Airfield airfield;
float mapX0, mapZ0, mapX1, mapZ1, originX, originZ;

struct Place {
    std::string key;
    float x, z;
};
static std::vector<Place> places;
static const float CELL = 32;
static int cw, ch;
static std::vector<std::vector<int>> roadCells;
static int ww, wh;
static std::vector<bool> wet;  // one for every 4 x 4 m
static RouteField fields[12];
static int fieldNext;

// ---------- reading the file ----------
struct Reader {
    std::vector<unsigned char> b;
    size_t p = 0;
    bool bad = false;
    template <class T>
    T get() {
        T v = T();
        if (p + sizeof(T) > b.size()) {
            bad = true;
            return v;
        }
        std::memcpy(&v, &b[p], sizeof(T));
        p += sizeof(T);
        return v;
    }
    int count(size_t each) {  // never trust a count the file is too short for
        int n = get<int>();
        if (n < 0 || (size_t)n > (b.size() - std::min(p, b.size())) / each) bad = true;
        return bad ? 0 : n;
    }
    std::string text() {
        std::string s;
        for (int n = get<unsigned char>(); n > 0; n--) s += (char)get<unsigned char>();
        return s;
    }
};
static int cellAt(float v, float o, int n) {
    return (int)clampf(std::floor((v - o) / CELL), 0, n - 1.f);
}
void cityClear() {
    if (cityOn) cityDropView();
    cityOn = false;
    nodes.clear();
    roads.clear();
    towers.clear();
    streetNames.clear();
    greens.clear();
    lakes.clear();
    places.clear();
    dividers.clear();
    fills.clear();
    railLines.clear();
    cuts.clear();
    cutCells.clear();
    footbridges.clear();
    paving.clear();
    airfield.on = false;
    originX = originZ = 0;
    spawnPlaces.clear();
    landmarks.clear();
    towerNames.clear();
    realTrees.clear();
    for (RouteField &f : fields) f.ok = false;
}
static void findCore() {  // peel off dead ends, then keep what can be driven to and back from
    int n = (int)nodes.size();
    std::vector<int> deg(n), todo;
    for (int i = 0; i < n; i++) {
        nodes[i].core = true;
        deg[i] = (int)nodes[i].out.size();
        if (deg[i] < 2) todo.push_back(i);
    }
    while (!todo.empty()) {
        int i = todo.back();
        todo.pop_back();
        if (!nodes[i].core) continue;
        nodes[i].core = false;
        for (int d : nodes[i].out) {
            int j = wayOf(d).to;
            if (nodes[j].core && --deg[j] < 2) todo.push_back(j);
        }
    }
    std::vector<char> best;
    int most = 0;
    for (int pass = 0; pass < 12; pass++) {
        int s = (pass * 7919 + 13) % n;
        for (int k = 0; k < n && !nodes[s].core; k++) s = (s + 1) % n;
        if (!best.empty() && best[s]) continue;
        std::vector<char> seen[2];
        for (int back = 0; back < 2; back++) {
            seen[back].assign(n, 0);
            seen[back][s] = 1;
            std::vector<int> st(1, s);
            while (!st.empty()) {
                int i = st.back();
                st.pop_back();
                for (int d : nodes[i].out) {
                    Way w = wayOf(back ? d ^ 1 : d);
                    int j = back ? w.from : w.to;
                    if (w.wrong || !nodes[j].core || seen[back][j]) continue;
                    seen[back][j] = 1;
                    st.push_back(j);
                }
            }
        }
        int c = 0;
        for (int i = 0; i < n; i++) c += seen[0][i] = seen[0][i] && seen[1][i];
        if (c > most) {
            most = c;
            best = seen[0];
        }
    }
    for (int i = 0; i < n; i++) nodes[i].core = most && best[i];
}
static void fillWater() {
    ww = (int)((mapX1 - mapX0) / 4) + 1;
    wh = (int)((mapZ1 - mapZ0) / 4) + 1;
    wet.assign((size_t)ww * wh, false);
    for (size_t i = 0; i + 5 < lakes.size(); i += 6) {
        const float *t = &lakes[i];
        float x0 = std::min(t[0], std::min(t[2], t[4])), x1 = std::max(t[0], std::max(t[2], t[4])),
              z0 = std::min(t[1], std::min(t[3], t[5])), z1 = std::max(t[1], std::max(t[3], t[5]));
        for (int j = std::max(0, (int)((z0 - mapZ0) / 4)); j < wh && mapZ0 + j * 4 < z1; j++)
            for (int k = std::max(0, (int)((x0 - mapX0) / 4)); k < ww && mapX0 + k * 4 < x1; k++) {
                float x = mapX0 + k * 4 + 2, z = mapZ0 + j * 4 + 2;
                int pos = 0, neg = 0;
                for (int e = 0; e < 3; e++) {
                    const float *a = t + e * 2, *b = t + ((e + 1) % 3) * 2;
                    float c = (b[0] - a[0]) * (z - a[1]) - (b[1] - a[1]) * (x - a[0]);
                    pos += c > 0;
                    neg += c < 0;
                }
                if (!pos || !neg) wet[(size_t)j * ww + k] = true;
            }
    }
    for (const RoadEdge &e : roads)  // streets and their pavements stay dry
        for (float t = 0; t <= e.len; t += 2)
            for (float s = -e.half - 3; s <= e.half + 3; s += 2) {
                float x = nodes[e.a].x + e.dx * t + e.dz * s, z = nodes[e.a].z + e.dz * t - e.dx * s;
                int k = (int)((x - mapX0) / 4), j = (int)((z - mapZ0) / 4);
                if (!e.deck && k >= 0 && j >= 0 && k < ww && j < wh) wet[(size_t)j * ww + k] = false;
            }
}
static void groupSignals() {  // lights of one big junction change together
    std::vector<int> lead;
    for (size_t i = 0; i < nodes.size(); i++) {
        if (nodes[i].signal < 0) continue;
        nodes[i].signal = (int)i;
        for (int j : lead)
            if (dist2d(nodes[i].x, nodes[i].z, nodes[j].x, nodes[j].z) < 60) nodes[i].signal = j;
        if (nodes[i].signal == (int)i) lead.push_back((int)i);
    }
}
// Building outlines are simplified to boxes, so trim the corners that reach into a street or a flyover.
static void trimTowers() {
    for (Tower &t : towers) {
        float R = t.hx + t.hz + 8;
        for (int i = cellAt(t.x - R, mapX0, cw); i <= cellAt(t.x + R, mapX0, cw); i++)
            for (int j = cellAt(t.z - R, mapZ0, ch); j <= cellAt(t.z + R, mapZ0, ch); j++)
                for (int k : roadCells[j * cw + i]) {
                    const RoadEdge &e = roads[k];
                    const RoadNode &a = nodes[e.a];
                    for (float s = 0; s <= e.len + .9f && t.h > 0; s += 1) {
                        float at = std::min(s, e.len), dx = a.x + e.dx * at - t.x, dz = a.z + e.dz * at - t.z,
                              lx = dx * t.cs + dz * t.sn, lz = dz * t.cs - dx * t.sn, half = e.half + .15f,
                              px = t.hx + half - std::fabs(lx), pz = t.hz + half - std::fabs(lz);
                        if (px <= 0 || pz <= 0 || (e.deck && t.h < mix(a.y, nodes[e.b].y, at / e.len) - 1.2f)) continue;
                        float cx = std::max(0.f, std::fabs(lx) - t.hx), cz = std::max(0.f, std::fabs(lz) - t.hz);
                        if (cx * cx + cz * cz >= half * half) continue;
                        if (px / t.hx < pz / t.hz) {
                            float g = lx > 0 ? -.5f : .5f;
                            t.hx -= px / 2;
                            t.x += t.cs * g * px;
                            t.z += t.sn * g * px;
                        } else {
                            float g = lz > 0 ? -.5f : .5f;
                            t.hz -= pz / 2;
                            t.x -= t.sn * g * pz;
                            t.z += t.cs * g * pz;
                        }
                        if (t.hx < 1.4f || t.hz < 1.4f) t.h = 0;
                    }
                }
    }
    towers.erase(std::remove_if(towers.begin(), towers.end(), [](const Tower &t) { return t.h <= 0; }), towers.end());
}
bool cityLoad(const std::string &path) {
    Reader f;
    FILE *in = path.empty() ? 0 : std::fopen(path.c_str(), "rb");
    if (!in) return false;
    unsigned char buf[65536];
    for (size_t n; (n = std::fread(buf, 1, sizeof buf, in)) > 0;) f.b.insert(f.b.end(), buf, buf + n);
    std::fclose(in);
    if (f.b.size() < 40 || std::memcmp(&f.b[0], "CITY", 4)) return false;
    f.p = 4;
    int version = f.get<int>();
    if (version < 1 || version > 4) return false;
    cityHand = f.get<int>() ? 1 : -1;
    mapX0 = f.get<float>();
    mapZ0 = f.get<float>();
    mapX1 = f.get<float>();
    mapZ1 = f.get<float>();
    if (!(mapX1 - mapX0 > 100 && mapX1 - mapX0 < 80000 && mapZ1 - mapZ0 > 100 && mapZ1 - mapZ0 < 80000)) return false;
    for (int n = f.count(1); n > 0; n--) streetNames.push_back(f.text());
    for (int n = f.count(13); n > 0; n--) {
        RoadNode q;
        q.x = f.get<float>();
        q.z = f.get<float>();
        q.y = f.get<float>();
        q.signal = f.get<unsigned char>() ? 0 : -1;
        q.clear = 0;
        q.core = false;
        nodes.push_back(q);
    }
    for (int n = f.count(16); n > 0; n--) {
        RoadEdge e;
        e.a = f.get<int>();
        e.b = f.get<int>();
        e.half = f.get<float>();
        e.rank = f.get<unsigned char>();
        e.oneway = f.get<unsigned char>() != 0;
        e.deck = f.get<unsigned char>();
        e.name = f.get<unsigned short>();
        int m = (int)nodes.size();
        if (f.bad || e.a < 0 || e.b < 0 || e.a >= m || e.b >= m || e.a == e.b) continue;
        if (e.name >= (int)streetNames.size()) e.name = 0;
        RoadNode &a = nodes[e.a], &b = nodes[e.b];
        e.len = std::max(.1f, dist2d(a.x, a.z, b.x, b.z));
        e.dx = (b.x - a.x) / e.len;
        e.dz = (b.z - a.z) / e.len;
        e.bank = !e.deck && (a.y > .05f || b.y > .05f);
        a.clear = std::max(a.clear, e.half);
        b.clear = std::max(b.clear, e.half);
        a.out.push_back((int)roads.size() * 2);
        b.out.push_back((int)roads.size() * 2 + 1);
        roads.push_back(e);
    }
    for (int k = 0; k < 2; k++) {
        std::vector<float> &v = k ? lakes : greens;
        for (int n = f.count(8) * 2; n > 0; n--) v.push_back(f.get<float>());
    }
    for (int n = f.count(22); n > 0; n--) {
        Tower t;
        t.x = f.get<float>();
        t.z = f.get<float>();
        t.hx = f.get<float>();
        t.hz = f.get<float>();
        float yaw = f.get<float>();
        t.cs = std::cos(yaw);
        t.sn = std::sin(yaw);
        t.floors = std::max(1, (int)f.get<unsigned char>());
        t.kind = f.get<unsigned char>();
        t.face = 0;
        t.gap = 99;
        t.rank = 0;
        if (version > 1) {  // measured, in half metres
            t.h = t.floors * .5f;
            t.floors = std::max(1, (int)(t.h / 3.3f + .3f));
        } else
        t.h = t.kind == 2 ? 3.2f : t.kind == 3 ? 8.5f : 1 + t.floors * 3.2f;
        towers.push_back(t);
    }
    for (int n = f.count(9); n > 0; n--) {
        Place p;
        p.key = f.text();
        p.x = f.get<float>();
        p.z = f.get<float>();
        places.push_back(p);
    }
    if (version > 1) {
        for (int n = f.count(29); n > 0; n--) {
            float v[7];
            for (float &k : v) k = f.get<float>();
            Divider d = {V3(v[0], v[1], v[2]), V3(v[3], v[4], v[5]), v[6], f.get<unsigned char>() != 0, 0};
            dividers.push_back(d);
        }
        for (int n = f.count(36); n > 0; n--) {
            Fill t;
            for (V3 &p : t.p) {
                p.x = f.get<float>();
                p.y = f.get<float>();
                p.z = f.get<float>();
            }
            fills.push_back(t);
        }
        for (int n = f.count(5); n > 0; n--) {
            int id = f.get<int>();
            towerNames.push_back(std::make_pair(id, f.text()));
        }
        for (int n = f.count(8) * 2; n > 0; n--) realTrees.push_back(f.get<float>());
        for (int n = f.count(4); n > 0; n--) {
            RailLine line;
            line.kind = version > 2 ? f.get<unsigned char>() : 0;
            for (int m = f.count(version > 2 ? 12 : 8); m > 0; m--) {
                float x = f.get<float>(), y = version > 2 ? f.get<float>() : 13.2f;
                line.p.push_back(V3(x, y, f.get<float>()));
            }
            railLines.push_back(line);
        }
        for (int n = f.count(11); n > 0; n--) {
            SpawnPlace p;
            p.group = f.text();
            p.name = f.text();
            p.x = f.get<float>();
            p.z = f.get<float>();
            p.rank = f.get<unsigned char>();
            spawnPlaces.push_back(p);
        }
        for (int n = f.count(29); n > 0; n--) {
            Landmark m;
            m.kind = f.get<unsigned char>();
            m.x = f.get<float>();
            m.z = f.get<float>();
            m.yaw = f.get<float>();
            m.h = f.get<float>();
            for (int k = 0; k < 2; k++)
                for (int c = f.count(8); c > 0; c--) {
                    float x = f.get<float>();
                    (k ? m.top : m.ring).push_back(V3(x, 0, f.get<float>()));
                }
            for (int c = f.count(20); c > 0; c--) {
                float x = f.get<float>(), z = f.get<float>(), hx = f.get<float>(), hz = f.get<float>(), yaw = f.get<float>();
                Box3 b = {x - hx, z - hz, x + hx, z + hz, m.h, true, std::cos(yaw), std::sin(yaw)};
                m.walls.push_back(b);
            }
            landmarks.push_back(m);
        }
    }
    if (version > 3) {
        for (int n = f.count(41); n > 0; n--) {
            Cut c;
            c.kind = f.get<unsigned char>();
            float v[10];
            for (float &k : v) k = f.get<float>();
            c.l0 = V3(v[0], v[4], v[1]);
            c.r0 = V3(v[2], v[4], v[3]);
            c.l1 = V3(v[5], v[9], v[6]);
            c.r1 = V3(v[7], v[9], v[8]);
            cuts.push_back(c);
        }
        for (int n = f.count(16); n > 0; n--) {
            float v[4];
            for (float &k : v) k = f.get<float>();
            Footbridge b = {V3(v[0], 0, v[1]), V3(v[2], 0, v[3])};
            footbridges.push_back(b);
        }
        for (int n = f.count(25); n > 0; n--) {
            Paving t;
            t.kind = f.get<unsigned char>();
            for (float &k : t.v) k = f.get<float>();
            paving.push_back(t);
        }
        float v[6];
        for (float &k : v) k = f.get<float>();
        airfield.on = !paving.empty();
        airfield.o = V3(v[0], 0, v[1]);
        airfield.u = V3(v[2], 0, v[3]);
        airfield.v = V3(v[4], 0, v[5]);
    }
    if (f.bad || roads.empty() || places.empty() || streetNames.empty()) {
        cityClear();
        return false;
    }
    cw = (int)((mapX1 - mapX0) / CELL) + 1;
    ch = (int)((mapZ1 - mapZ0) / CELL) + 1;
    roadCells.assign(cw * ch, std::vector<int>());
    for (size_t i = 0; i < roads.size(); i++) {
        const RoadEdge &e = roads[i];
        const RoadNode &a = nodes[e.a], &b = nodes[e.b];
        float wide = e.half + (e.bank ? walkway(e) + std::max(a.y, b.y) / BANK_SLOPE : 0);
        int i1 = cellAt(std::max(a.x, b.x) + wide, mapX0, cw), j1 = cellAt(std::max(a.z, b.z) + wide, mapZ0, ch);
        for (int x = cellAt(std::min(a.x, b.x) - wide, mapX0, cw); x <= i1; x++)
            for (int z = cellAt(std::min(a.z, b.z) - wide, mapZ0, ch); z <= j1; z++) {
                // skip cells the street only passes diagonally
                float mx = mapX0 + (x + .5f) * CELL, mz = mapZ0 + (z + .5f) * CELL,
                      t = clampf((mx - a.x) * e.dx + (mz - a.z) * e.dz, 0, e.len);
                if (dist2d(a.x + e.dx * t, a.z + e.dz * t, mx, mz) < CELL * .71f + wide + 1)
                    roadCells[z * cw + x].push_back((int)i);
            }
    }
    fillCells.assign(fills.empty() ? 0 : cw * ch, std::vector<int>());
    for (size_t i = 0; i < fills.size(); i++) {
        const V3 *p = fills[i].p;
        for (int x = cellAt(std::min(p[0].x, std::min(p[1].x, p[2].x)), mapX0, cw); x <= cellAt(std::max(p[0].x, std::max(p[1].x, p[2].x)), mapX0, cw); x++)
            for (int z = cellAt(std::min(p[0].z, std::min(p[1].z, p[2].z)), mapZ0, ch); z <= cellAt(std::max(p[0].z, std::max(p[1].z, p[2].z)), mapZ0, ch); z++)
                fillCells[z * cw + x].push_back((int)i);
    }
    cutCells.assign(cuts.empty() ? 0 : cw * ch, std::vector<int>());
    for (size_t i = 0; i < cuts.size(); i++) {
        const V3 p[4] = {cuts[i].l0, cuts[i].r0, cuts[i].l1, cuts[i].r1};
        float x0 = 1e9f, x1 = -1e9f, z0 = 1e9f, z1 = -1e9f;
        for (const V3 &q : p) {
            x0 = std::min(x0, q.x - 5);
            x1 = std::max(x1, q.x + 5);
            z0 = std::min(z0, q.z - 5);
            z1 = std::max(z1, q.z + 5);
        }
        for (int x = cellAt(x0, mapX0, cw); x <= cellAt(x1, mapX0, cw); x++)
            for (int z = cellAt(z0, mapZ0, ch); z <= cellAt(z1, mapZ0, ch); z++) cutCells[z * cw + x].push_back((int)i);
    }
    findCore();
    fillWater();
    groupSignals();
    size_t before = towers.size();
    trimTowers();
    if (std::getenv("TRACE")) std::printf("%d of %d buildings dropped\n", (int)(before - towers.size()), (int)before);
    clearSolids(mapX0, mapZ0, mapX1, mapZ1, 24);
    for (Tower &t : towers) {
        float at = 0, side = 0;
        int e = nearRoad(t.x, t.z, 0, &at, &side, 1, true);
        if (e >= 0) {
            const RoadEdge &r = roads[e];
            float dx = nodes[r.a].x + r.dx * at - t.x, dz = nodes[r.a].z + r.dz * at - t.z, a = dx * t.cs + dz * t.sn,
                  b = dz * t.cs - dx * t.sn, over = std::fabs(a) - t.hx, oz = std::fabs(b) - t.hz;
            t.face = over > oz ? (a > 0 ? 0 : 1) : (b > 0 ? 2 : 3);
            t.gap = std::max(over, oz) - r.half;
            t.rank = r.rank;
        }
        addSolid(t.x - t.hx, t.z - t.hz, t.x + t.hx, t.z + t.hz, t.h, true, t.cs, t.sn);
    }
    cityOn = true;
    DEPOT = cityPlace("DEPOT");
    GARAGE = cityPlace("GARAGE");
    CLINIC = cityPlace("CLINIC");
    STATION = cityPlace("STATION");
    cityBuildView();
    return true;
}

void cityShift(float dx, float dz) {
    auto pairs = [&](std::vector<float> &v) {
        for (size_t i = 0; i + 1 < v.size(); i += 2) {
            v[i] += dx;
            v[i + 1] += dz;
        }
    };
    V3 d(dx, 0, dz);
    originX -= dx;
    originZ -= dz;
    mapX0 += dx;
    mapX1 += dx;
    mapZ0 += dz;
    mapZ1 += dz;
    for (RoadNode &n : nodes) {
        n.x += dx;
        n.z += dz;
    }
    for (Tower &t : towers) {
        t.x += dx;
        t.z += dz;
    }
    pairs(greens);
    pairs(lakes);
    pairs(realTrees);
    for (Place &p : places) {
        p.x += dx;
        p.z += dz;
    }
    for (SpawnPlace &p : spawnPlaces) {
        p.x += dx;
        p.z += dz;
    }
    for (Divider &q : dividers) {
        q.a = q.a + d;
        q.b = q.b + d;
    }
    for (Fill &f : fills)
        for (V3 &p : f.p) p = p + d;
    for (RailLine &l : railLines)
        for (V3 &p : l.p) p = p + d;
    for (Landmark &m : landmarks) {
        m.x += dx;
        m.z += dz;
        for (V3 &p : m.ring) p = p + d;
        for (V3 &p : m.top) p = p + d;
    }
    for (Cut &c : cuts)
        for (V3 *p : {&c.l0, &c.r0, &c.l1, &c.r1}) *p = *p + d;
    for (Footbridge &b : footbridges) {
        b.a = b.a + d;
        b.b = b.b + d;
    }
    for (Paving &t : paving)
        for (int k = 0; k < 6; k += 2) {
            t.v[k] += dx;
            t.v[k + 1] += dz;
        }
    airfield.o = airfield.o + d;
    for (RouteField &f : fields) f.to = f.to + d;
    cityShiftView(dx, dz);
}

// ---------- questions about the streets ----------
Way wayOf(int d) {
    const RoadEdge &e = roads[d >> 1];
    Way w;
    bool r = d & 1;
    w.e = &e;
    w.from = r ? e.b : e.a;
    w.to = r ? e.a : e.b;
    w.dx = r ? -e.dx : e.dx;
    w.dz = r ? -e.dz : e.dz;
    w.half = e.half;
    w.len = e.len;
    w.wrong = r && e.oneway;
    return w;
}
static float deckY(const RoadEdge &e, float t) {
    return mix(nodes[e.a].y, nodes[e.b].y, clampf(t / e.len, 0, 1));
}
float roadsAround(float x, float z, float r) {
    float sum = 0;
    for (int j = cellAt(z - r, mapZ0, ch); j <= cellAt(z + r, mapZ0, ch); j++)
        for (int i = cellAt(x - r, mapX0, cw); i <= cellAt(x + r, mapX0, cw); i++)
            for (int k : roadCells[j * cw + i]) {
                const RoadEdge &e = roads[k];
                float mx = (nodes[e.a].x + nodes[e.b].x) / 2, mz = (nodes[e.a].z + nodes[e.b].z) / 2;
                if (e.half >= 2.9f && cellAt(mx, mapX0, cw) == i && cellAt(mz, mapZ0, ch) == j) sum += std::min(e.len, 2 * r);
            }
    return sum;
}
int nearRoad(float x, float z, float y, float *at, float *side, int minRank, bool groundOnly) {
    int ci = cellAt(x, mapX0, cw), cj = cellAt(z, mapZ0, ch), best = -1;
    float bd = 1e9f;
    for (int ring = 0; ring < 9; ring++) {
        for (int i = ci - ring; i <= ci + ring; i++)
            for (int j = cj - ring; j <= cj + ring; j++) {
                if (std::max(std::abs(i - ci), std::abs(j - cj)) != ring || i < 0 || j < 0 || i >= cw || j >= ch)
                    continue;
                for (int k : roadCells[j * cw + i]) {
                    const RoadEdge &e = roads[k];
                    if (e.rank < minRank || (groundOnly && e.deck)) continue;
                    const RoadNode &a = nodes[e.a];
                    float t = clampf((x - a.x) * e.dx + (z - a.z) * e.dz, 0, e.len),
                          d = dist2d(a.x + e.dx * t, a.z + e.dz * t, x, z) - e.half * .5f +
                              (e.bank ? 0 : std::max(0.f, std::fabs(deckY(e, t) - y) - 1) * 6);
                    if (d < bd) {
                        bd = d;
                        best = k;
                        if (at) *at = t;
                        if (side) *side = (x - a.x) * e.dz - (z - a.z) * e.dx;
                    }
                }
            }
        if (best >= 0 && bd < ring * CELL) break;
    }
    return best;
}
int nearWay(float x, float z, float y, float yaw) {
    int ci = cellAt(x, mapX0, cw), cj = cellAt(z, mapZ0, ch), best = -1;
    float bd = 40, fx = std::sin(yaw), fz = std::cos(yaw);
    for (int i = std::max(0, ci - 1); i <= std::min(cw - 1, ci + 1); i++)
        for (int j = std::max(0, cj - 1); j <= std::min(ch - 1, cj + 1); j++)
            for (int k : roadCells[j * cw + i])
                for (int r = 0; r < 2; r++) {
                    Way w = wayOf(k * 2 + r);
                    const RoadNode &a = nodes[w.from];
                    float t = clampf((x - a.x) * w.dx + (z - a.z) * w.dz, 0, w.len),
                          h = r ? deckY(*w.e, w.len - t) : deckY(*w.e, t),
                          d = std::max(0.f, dist2d(a.x + w.dx * t, a.z + w.dz * t, x, z) - w.half * .5f) +
                              (w.e->bank ? 0 : std::max(0.f, std::fabs(h - y) - 1) * 8) + (1 - w.dx * fx - w.dz * fz) * 4 +
                              (w.wrong ? 6 : 0) + (t > w.len - 2 ? 3 : 0);
                    if (d < bd) {
                        bd = d;
                        best = k * 2 + r;
                    }
                }
    if (best >= 0) return best;
    int e = nearRoad(x, z, y);
    if (e < 0) return 0;
    Way w = wayOf(e * 2);
    return e * 2 + (!w.e->oneway && w.dx * fx + w.dz * fz < 0 ? 1 : 0);
}
int lanesOf(const RoadEdge &e) {  // of a one-way street
    return e.half >= 7 ? 4 : e.half >= 5.4f ? 3 : e.half >= 3.8f ? 2 : 1;
}
float laneOffset(int d, int lane) {
    Way w = wayOf(d);
    float h = w.half, o;
    if (w.e->oneway && !w.wrong) {
        int n = lanesOf(*w.e);
        o = h * ((2 * (lane % n) + 1.f) / n - 1) * .92f;
    } else if (w.wrong)
        o = h * .62f;
    else
        o = h >= 5.4f ? (lane % 2 ? h * .28f : h * .74f) : h >= 3.8f ? h * .5f : h * .44f;
    return o * cityHand;
}
V3 wayPoint(int d, float t, float left) {
    Way w = wayOf(d);
    const RoadNode &a = nodes[w.from], &b = nodes[w.to];
    return V3(a.x + w.dx * t + w.dz * left, mix(a.y, b.y, clampf(t / w.len, 0, 1)), a.z + w.dz * t - w.dx * left);
}
V3 cityPlace(const char *key) {
    float x = nodes[0].x, z = nodes[0].z;
    bool ok = false;
    for (const Place &p : places)
        if (p.key == key) {
            x = p.x;
            z = p.z;
            ok = true;
        }
    if (!ok) {  // a map without this place gets a fixed street of its own
        unsigned h = 7;
        for (const char *c = key; *c; c++) h = h * 131 + (unsigned char)*c;
        for (int i = 0; i < 4000; i++) {
            const RoadNode &n = nodes[(h + i * 37u) % nodes.size()];
            if (!n.core || n.y > .1f || std::fabs(n.x - (mapX0 + mapX1) / 2) > (mapX1 - mapX0) * .38f ||
                std::fabs(n.z - (mapZ0 + mapZ1) / 2) > (mapZ1 - mapZ0) * .38f)
                continue;
            x = n.x;
            z = n.z;
            break;
        }
    }
    int best = -1;
    float bd = 1e9f, bt = 0;
    for (size_t i = 0; i < roads.size(); i++) {  // rare, so a plain search will do
        const RoadEdge &e = roads[i];
        if (e.deck || !nodes[e.a].core || !nodes[e.b].core || e.len < 14 || e.half < 3) continue;
        float t = clampf((x - nodes[e.a].x) * e.dx + (z - nodes[e.a].z) * e.dz, 6, e.len - 6),
              d = dist2d(nodes[e.a].x + e.dx * t, nodes[e.a].z + e.dz * t, x, z) - (e.rank > 1 ? 25 : 0);
        if (d < bd) {
            bd = d;
            best = (int)i;
            bt = t;
        }
    }
    if (best < 0) return V3(x, 0, z);
    V3 p = wayPoint(best * 2, bt, (roads[best].half - 1.3f) * cityHand);
    p.y = 0;
    return p;
}
bool cutNear(float x, float z, float r, CutSpot &q) {
    if (cutCells.empty() || x < mapX0 || z < mapZ0 || x > mapX1 || z > mapZ1) return false;
    float best = r + 1e-3f;
    bool ok = false;
    for (int i : cutCells[cellAt(z, mapZ0, ch) * cw + cellAt(x, mapX0, cw)]) {
        const Cut &c = cuts[i];
        V3 a = (c.l0 + c.r0) * .5f, f = (c.l1 + c.r1) * .5f - a;
        float t = ((x - a.x) * f.x + (z - a.z) * f.z) / (f.x * f.x + f.z * f.z);
        if (t < -.02f || t > 1.02f) continue;
        t = clampf(t, 0, 1);
        V3 l = mix(c.l0, c.l1, t), n = mix(c.r0, c.r1, t) - l;
        float w = std::sqrt(n.x * n.x + n.z * n.z), s = ((x - l.x) * n.x + (z - l.z) * n.z) / w, d = std::max(0.f, std::max(-s, s - w));
        if (d >= best) continue;
        best = d;
        ok = true;
        q.c = &c;
        q.t = t;
        q.s = s;
        q.w = w;
        q.floor = l.y;
        q.side = V3(n.x / w, 0, n.z / w);
    }
    return ok;
}
bool terminalDeck(float x, float z, float gap, V3 *uv) {
    if (!airfield.on) return false;
    V3 d(x - airfield.o.x, 0, z - airfield.o.z), p(dot(d, airfield.u), 0, dot(d, airfield.v));
    if (uv) *uv = p;
    return p.x > 637 + gap && p.x < 1029 - gap && p.z > 1240 + gap && p.z < 1277 - gap;
}
bool cityWater(float x, float z) {
    CutSpot q;
    if (!cuts.empty() && cutNear(x, z, 0, q)) return q.c->kind == 1;
    int k = (int)((x - mapX0) / 4), j = (int)((z - mapZ0) / 4);
    return x > mapX0 && z > mapZ0 && k < ww && j < wh && wet[(size_t)j * ww + k];
}
float roadGap(float x, float z, float top) {
    float best = 99;
    int ci = cellAt(x, mapX0, cw), cj = cellAt(z, mapZ0, ch);
    for (int i = std::max(0, ci - 1); i <= std::min(cw - 1, ci + 1); i++)
        for (int j = std::max(0, cj - 1); j <= std::min(ch - 1, cj + 1); j++)
            for (int k : roadCells[j * cw + i]) {
                const RoadEdge &e = roads[k];
                if (e.deck && top <= 0) continue;
                const RoadNode &a = nodes[e.a];
                float t = clampf((x - a.x) * e.dx + (z - a.z) * e.dz, 0, e.len);
                if (e.deck && deckY(e, t) > top) continue;
                best = std::min(best, dist2d(a.x + e.dx * t, a.z + e.dz * t, x, z) - e.half);
            }
    return best;
}
Climb climbOf(const Footbridge &b, int part) {
    const float H = 5.9f, RUN = 9.5f;
    V3 f = norm(b.b - b.a), l(f.z, 0, -f.x), up(0, H, 0);
    Climb c = {b.a + up, b.b + up, 1.25f};
    if (part == 1) return c;
    V3 e = part ? b.b + f * 1.2f : b.a - f * 1.2f;
    float way = part ? 1.f : -1.f;
    c.a = e + l * (way * (RUN + 1.2f));
    c.b = e - l * (way * 1.2f) + up;
    c.half = 1.2f;
    return c;
}
std::vector<V3> footbridgeLegs(const Footbridge &b) {
    std::vector<V3> v;
    V3 f = norm(b.b - b.a), l(f.z, 0, -f.x);
    float L = dist2d(b.a.x, b.a.z, b.b.x, b.b.z), last = -99;
    for (float t = -.6f; t <= L + .7f; t += .6f) {
        V3 p = b.a + f * t;
        bool end = t < 0 || t > L;
        if ((!end && (t - last < 11 || t > L - 6)) || roadGap(p.x, p.z, 5) < .5f || overCut(p.x, p.z) || cityWater(p.x, p.z)) continue;
        for (int k = -1; k <= 1; k += 2) v.push_back(V3(p.x + l.x * k * .8f, 5.5f, p.z + l.z * k * .8f));
        last = t;
    }
    return v;
}
float cityHeight(float x, float z, float y) {
    float land = 0;
    CutSpot q;
    if (!cuts.empty() && cutNear(x, z, 0, q)) land = q.c->kind ? std::max(q.floor, -std::min(q.s, q.w - q.s) * .7f) : q.floor;
    float best = land;
    for (int k : roadCells[cellAt(z, mapZ0, ch) * cw + cellAt(x, mapX0, cw)]) {
        const RoadEdge &e = roads[k];
        if (!e.deck && !e.bank) continue;
        const RoadNode &a = nodes[e.a];
        float t = clampf((x - a.x) * e.dx + (z - a.z) * e.dz, 0, e.len), h = deckY(e, t);
        if (e.bank) {  // part of the land, so it counts from every height
            h -= std::max(0.f, dist2d(a.x + e.dx * t, a.z + e.dz * t, x, z) - e.half - walkway(e)) * BANK_SLOPE;
            land = std::max(land, h);
            continue;
        }
        if (h > best && h <= y + 1.2f && dist2d(a.x + e.dx * t, a.z + e.dz * t, x, z) < e.half + .4f) best = h;
    }
    V3 at;
    best = std::max(best, carParkHeight(x, z, y));
    if (y > TERMINAL_DECK - 1.2f && terminalDeck(x, z, 0, &at) && std::fabs(at.z - 1267) > 2.45f) best = std::max(best, TERMINAL_DECK);
    for (const Footbridge &b : footbridges) {
        if (y < -1 || std::fabs(b.a.x - x) + std::fabs(b.a.z - z) > 200) continue;
        for (int i = 0; i < 3; i++) {
            Climb c = climbOf(b, i);
            V3 f = c.b - c.a;
            float L = std::sqrt(f.x * f.x + f.z * f.z), t = ((x - c.a.x) * f.x + (z - c.a.z) * f.z) / L, h = mix(c.a.y, c.b.y, clampf(t / L, 0, 1));
            if (t < 0 || t > L || std::fabs((x - c.a.x) * f.z - (z - c.a.z) * f.x) / L > c.half || h > y + 1.2f) continue;
            best = std::max(best, h);
        }
    }
    if (!fillCells.empty())
        for (int k : fillCells[cellAt(z, mapZ0, ch) * cw + cellAt(x, mapX0, cw)]) {
            const V3 &a = fills[k].p[0], &b = fills[k].p[1], &c = fills[k].p[2];
            float d = (b.x - a.x) * (c.z - a.z) - (b.z - a.z) * (c.x - a.x), u, v;
            if (std::fabs(d) < 1e-3f) continue;
            u = ((x - a.x) * (c.z - a.z) - (z - a.z) * (c.x - a.x)) / d;
            v = ((b.x - a.x) * (z - a.z) - (b.z - a.z) * (x - a.x)) / d;
            if (u > -.01f && v > -.01f && u + v < 1.01f) land = std::max(land, a.y + (b.y - a.y) * u + (c.y - a.y) * v);
        }
    return std::max(best, land);
}
bool cityBridge(float x, float z, float y) {  // a street that leaves the ground here to cross a cut
    for (int k : roadCells[cellAt(z, mapZ0, ch) * cw + cellAt(x, mapX0, cw)]) {
        const RoadEdge &e = roads[k];
        if (e.deck != 1) continue;
        float t = clampf((x - nodes[e.a].x) * e.dx + (z - nodes[e.a].z) * e.dz, 0, e.len);
        if (std::fabs(deckY(e, t) - y) < 1.3f && dist2d(nodes[e.a].x + e.dx * t, nodes[e.a].z + e.dz * t, x, z) < e.half + .3f) return true;
    }
    return false;
}
bool cityEdges(float &x, float &z, float r, float y, V3 *n) {
    bool hit = false;
    if (x < mapX0 + 4 || x > mapX1 - 4 || z < mapZ0 + 4 || z > mapZ1 - 4) {
        if (n) *n = V3(x < mapX0 + 4 ? 1.f : x > mapX1 - 4 ? -1.f : 0, 0, z < mapZ0 + 4 ? 1.f : z > mapZ1 - 4 ? -1.f : 0);
        if (n) *n = norm(*n);
        x = clampf(x, mapX0 + 4, mapX1 - 4);
        z = clampf(z, mapZ0 + 4, mapZ1 - 4);
        hit = true;
    }
    y -= .4f;  // callers ask at bumper height
    V3 at;
    if (carParkEdges(x, z, r, y, n)) return true;
    if (y > TERMINAL_DECK - 1 && y < TERMINAL_DECK + 3 && terminalDeck(x, z, 0, &at)) {  // glass on one side, a railing on the others
        V3 to = at;
        to.z = clampf(at.z, 1240.4f + r, 1276.9f - r);
        if (std::fabs(at.z - 1267) > 2.6f) to.x = clampf(at.x, 637.1f + r, 1028.9f - r);
        V3 d = to - at;
        float l = len(d);
        if (l < 1e-4f) return hit;
        d = airfield.u * (d.x / l) + airfield.v * (d.z / l);
        x += d.x * l;
        z += d.z * l;
        if (n) *n = d;
        return true;
    }
    float room = -1e9f, wx = 0, wz = 0, need = 0;
    CutSpot q;
    bool byCut = !cuts.empty() && cutNear(x, z, r, q) && q.floor < -.35f, inCut = byCut && q.s > 0 && q.s < q.w, bridge = false;
    for (int k : roadCells[cellAt(z, mapZ0, ch) * cw + cellAt(x, mapX0, cw)]) {
        const RoadEdge &e = roads[k];
        const RoadNode &a = nodes[e.a];
        float t = clampf((x - a.x) * e.dx + (z - a.z) * e.dz, 0, e.len), h = deckY(e, t), px = a.x + e.dx * t,
              pz = a.z + e.dz * t, d = dist2d(px, pz, x, z);
        if (e.deck == 1 && h < .8f && inCut && std::fabs(h - y) < 1.3f && d < e.half + r) {  // a low bridge over a cut
            bridge = true;
            if (e.half - d > room) {
                room = e.half - d;
                wx = d > .01f ? (px - x) / d : 0;
                wz = d > .01f ? (pz - z) / d : 0;
                need = r - room;
            }
            continue;
        }
        if (h < .5f || !e.deck) {  // a ground street next to the ramp opens the wall
            if (std::fabs(y - h) < 1.4f && d < e.half + r) room = 1e9f;
            continue;
        }
        if (std::fabs(h - y) < 1.3f && y > .7f) {
            if (e.half - d > room) {
                room = e.half - d;
                wx = d > .01f ? (px - x) / d : 0;
                wz = d > .01f ? (pz - z) / d : 0;
                need = r - room;
            }
        } else if (h > y + 1.2f && h < y + 2.6f && d < e.half + r) {  // too low to pass below the ramp
            float s = d > .01f ? 1 / d : 0;
            V3 o((x - px) * s, 0, (z - pz) * s);
            if (d < .01f) o = V3(e.dz, 0, -e.dx);
            x += o.x * (e.half + r - d);
            z += o.z * (e.half + r - d);
            if (n) *n = o;
            return true;
        }
    }
    if (room > -6 && room < r) {
        x += wx * need;
        z += wz * need;
        if (n) *n = V3(wx, 0, wz);
        hit = true;
    }
    if (byCut && !bridge) {  // walls inside an underpass, a parapet or railing around it
        float to = q.s;
        if (inCut && q.c->kind == 0 && y < -.3f)
            to = clampf(q.s, r, q.w - r);
        else if (!inCut && y < 1 && y > q.floor + 1 && !cityBridge(x, z, y))
            to = q.s <= 0 ? -r : q.w + r;
        if (to != q.s) {
            x += q.side.x * (to - q.s);
            z += q.side.z * (to - q.s);
            if (n) *n = q.side * (to > q.s ? 1.f : -1.f);
            hit = true;
        }
    }
    return hit;
}
const char *streetAt(float x, float z, float y) {
    float t;
    int e = nearRoad(x, z, y, &t);
    if (e < 0) return "";
    if (roads[e].name) return streetNames[roads[e].name].c_str();
    e = -1;  // an unnamed lane: say which named street it is off
    for (int r = 1; r < 5 && e < 0; r++)
        for (int k = 0; k < 8 && e < 0; k++) {
            int q = nearRoad(x + std::cos(k * .785f) * r * 30, z + std::sin(k * .785f) * r * 30, 0, 0, 0, 2, true);
            if (q >= 0 && roads[q].name) e = q;
        }
    return e < 0 ? "" : streetNames[roads[e].name].c_str();
}

// ---------- routes ----------
static float wayCost(const Way &w) {
    return w.len * (w.wrong ? 5.f : 1.f) * (w.e->rank < 2 ? 1.6f : w.e->rank > 5 ? .7f : w.e->rank == 2 ? 1.2f : 1.f);
}
float walkway(const RoadEdge &e) {
    return e.rank > 1 ? 1.9f : .5f;
}
const RouteField &routeField(V3 to, float reach) {
    for (RouteField &f : fields)
        if (f.ok && f.reach >= reach && dist2d(f.to.x, f.to.z, to.x, to.z) < 18 && std::fabs(f.to.y - to.y) < 2) return f;
    RouteField &f = fields[fieldNext++ % 12];
    f.ok = true;
    f.to = to;
    f.reach = reach * 1.5f;  // some to spare, or it is worked out again and again on the way to a far place
    f.d.assign(nodes.size(), 1e9f);
    typedef std::pair<float, int> Q;
    std::priority_queue<Q, std::vector<Q>, std::greater<Q>> q;
    float t = 0;
    int e = nearRoad(to.x, to.z, to.y, &t);
    f.street = e;
    f.at = t;
    if (e < 0) return f;
    f.d[roads[e].a] = t + (roads[e].oneway ? 0 : 1);
    f.d[roads[e].b] = roads[e].len - t + (roads[e].oneway ? 120 : 1);
    q.push(Q(f.d[roads[e].a], roads[e].a));
    q.push(Q(f.d[roads[e].b], roads[e].b));
    while (!q.empty()) {
        Q c = q.top();
        q.pop();
        if (c.first > f.reach) break;
        if (c.first > f.d[c.second]) continue;
        for (int d : nodes[c.second].out) {
            Way w = wayOf(d ^ 1);  // towards this node
            float n = c.first + wayCost(w);
            if (n < f.d[w.from]) {
                f.d[w.from] = n;
                q.push(Q(n, w.from));
            }
        }
    }
    return f;
}
int nextWay(int d, const RouteField *field, int minRank, Rng &g) {
    Way in = wayOf(d);
    int best = d ^ 1;
    float score = field ? 1e9f : 0;
    for (int o : nodes[in.to].out) {
        if ((o >> 1) == (d >> 1)) continue;
        Way w = wayOf(o);
        float along = in.dx * w.dx + in.dz * w.dz;
        if (field) {
            float c = wayCost(w) + field->d[w.to] + (along < -.6f ? 25 : 0);
            if ((o >> 1) == field->street) c = std::min(c, (o & 1 ? w.len - field->at : field->at) * (w.wrong ? 5 : 1));
            if (c < score) {
                score = c;
                best = o;
            }
        } else {
            if (w.wrong) continue;
            bool good = nodes[w.to].core && w.e->rank >= minRank;
            float c = (good ? 1 : .001f) * (along > .8f ? 3.f : along < -.5f ? .15f : 1.f) *
                      (w.e->rank >= in.e->rank ? 1.5f : .7f) * (.15f + g.f());
            if (c > score) {
                score = c;
                best = o;
            }
        }
    }
    if (field && score > field->d[in.from] + in.len + 35) best = d ^ 1;  // turning back is really shorter
    return best;
}
std::vector<V3> cityRoute(V3 a, V3 b, std::vector<int> *ids) {
    std::vector<V3> r(1, a);
    if (ids) ids->assign(1, -1);
    float t = 0;
    int e = nearRoad(a.x, a.z, a.y, &t);
    if (e >= 0 && dist2d(a.x, a.z, b.x, b.z) > 40) {
        const std::vector<float> &f = routeField(b).d;
        const RoadEdge &q = roads[e];
        float ca = t * (q.oneway ? 5 : 1) + f[q.a], cb = q.len - t + f[q.b];
        int n = ca < cb ? q.a : q.b;
        for (int i = 0; i < 30000 && f[n] < 1e8f; i++) {
            r.push_back(V3(nodes[n].x, nodes[n].y, nodes[n].z));
            if (ids) ids->push_back(n);
            int m = -1;
            float s = f[n] - .001f;
            for (int d : nodes[n].out) {
                Way w = wayOf(d);
                if (f[w.to] < f[n] && wayCost(w) + f[w.to] < s + .01f) {
                    s = wayCost(w) + f[w.to];
                    m = w.to;
                }
            }
            if (m < 0) break;
            n = m;
        }
    }
    r.push_back(b);
    if (ids) ids->push_back(-1);
    return r;
}
V3 cityStep(V3 from, V3 to) {
    float t = 0, u = 0;
    int e = nearRoad(from.x, from.z, from.y, &t), g = nearRoad(to.x, to.z, to.y, &u);
    if (e < 0 || g < 0 || e == g || dist2d(from.x, from.z, to.x, to.z) < 12) return to;
    // the shortest way back from there. On foot, one-way streets go both ways
    std::map<int, float> d;
    typedef std::pair<float, int> Due;
    std::priority_queue<Due, std::vector<Due>, std::greater<Due>> due;
    auto reach = [&](int n, float m) {
        auto k = d.find(n);
        if (k != d.end() && k->second <= m) return;
        d[n] = m;
        due.push(Due(m, n));
    };
    reach(roads[g].a, u);
    reach(roads[g].b, roads[g].len - u);
    const RoadEdge &q = roads[e];
    float best = 1e9f;
    int next = -1, after = -1;
    for (int i = 0; i < 4000 && !due.empty(); i++) {
        Due n = due.top();
        due.pop();
        if (n.first > d[n.second]) continue;
        if (n.first >= best) break;
        for (int k = 0; k < 2; k++)
            if (n.second == (k ? q.b : q.a)) {
                float m = n.first + (k ? q.len - t : t);
                if (m < best) best = m, next = n.second;
            }
        for (int w : nodes[n.second].out) reach(wayOf(w).to, n.first + wayOf(w).len);
    }
    if (next < 0) return to;
    if (dist2d(from.x, from.z, nodes[next].x, nodes[next].z) < 5) {  // here already: on to the next one
        for (int w : nodes[next].out) {
            auto k = d.find(wayOf(w).to);
            if (k != d.end() && std::fabs(k->second + wayOf(w).len - d[next]) < .1f) after = wayOf(w).to;
        }
        if (after < 0) return to;
        next = after;
    }
    return V3(nodes[next].x, nodes[next].y, nodes[next].z);
}
int citySignal(int d, float t) {
    Way w = wayOf(d);
    int s = nodes[w.to].signal;
    if (s < 0 || nodes[w.from].signal == s) return 0;  // free to clear the junction
    const RoadNode &c = nodes[s];
    float ax = 0, az = 1, br = -1;  // the widest street sets which directions share a light
    for (int o : c.out) {
        Way q = wayOf(o);
        float k = q.half + q.e->rank;
        if (k > br) {
            br = k;
            ax = q.dx;
            az = q.dz;
        }
    }
    float p = std::fmod(t + (s * 7) % 32, 32.f);
    if (std::fabs(ax * w.dx + az * w.dz) < .7f) p = std::fmod(p + 16, 32.f);
    return p < 12.5f ? 0 : p < 14.5f ? 1 : 2;
}
