// Draws a real city: ground, streets, flyovers, buildings, signs and the map.
#include "airport.h"
#include "city.h"
#include "render.h"

static const float CS = 160;  // drawing cell
struct Cell {
    float x, z, r;
    std::vector<int> towers;
    std::vector<Sign> signs;
    int batch;
    unsigned open;  // which of its 16 squares are open land
    bool detailed;
    std::vector<int> grass, water;  // triangles of greens and lakes
    std::vector<int> cuts, paving;  // missing ground, and runways and aprons
    GLuint ground[2], extra[2], wall, glow, hole, pit[2];  // display lists, made when first seen
};
struct Strip {  // a short piece of street
    int e;
    float t0, t1;
};
static std::vector<Cell> cells;
static std::vector<std::vector<Strip>> strips;
static std::vector<std::vector<int>> cellNodes;
static int nx, nz;
static GLuint baseList[2], mapList, domeList;  // baseList: the bare land around the camera
static float baseX, baseZ;

static const char *const SHOPS[] = {
    "PADMA SWEETS",    "MEGHNA PHARMACY", "SHAPLA BOOKS",   "TURAG TELECOM",  "JAMUNA TAILORS", "DOEL BAKERY",
    "KACCHI GHOR",     "BORSHA FASHION",  "NODI TEA STALL", "SURMA HARDWARE", "KODOM STUDIO",   "MISHTI MELA",
    "BOISHAKH SHAREE", "KARNAFULI RICE",  "ALO ELECTRIC",   "TITAS OPTICS",   "BAGAN NURSERY",  "RUPOSHI JEWEL",
    "AMAR DOKAN",      "HILSHA HOUSE",    "PATHSHALA",      "SHIULI SALON",   "MODHU STORE",    "BIRYANI BARI"};
static const V3 BOARD[] = {V3(.78f, .08f, .08f), V3(.02f, .34f, .20f), V3(.05f, .16f, .48f), V3(.90f, .62f, .05f),
                           V3(.42f, .07f, .35f), V3(.92f, .92f, .88f), V3(.02f, .42f, .52f), V3(.85f, .30f, .04f)};

static int cellOf(float x, float z) {
    int i = (int)clampf((x - mapX0) / CS, 0, nx - 1.f), j = (int)clampf((z - mapZ0) / CS, 0, nz - 1.f);
    return j * nx + i;
}
template <class Fn>
static void cellsNear(float x, float z, float r, Fn fn) {  // the map is far too long to look at every cell in every frame
    r += 220;
    int i0 = std::max(0, (int)((x - r - mapX0) / CS)), i1 = std::min(nx - 1, (int)((x + r - mapX0) / CS)),
        j0 = std::max(0, (int)((z - r - mapZ0) / CS)), j1 = std::min(nz - 1, (int)((z + r - mapZ0) / CS));
    for (int j = j0; j <= j1; j++)
        for (int i = i0; i <= i1; i++) fn(j * nx + i);
}
static V3 onTower(const Tower &t, float a, float b) {
    return V3(t.x + t.cs * a - t.sn * b, 0, t.z + t.sn * a + t.cs * b);
}

// ---------- building parts ----------
struct Parts {
    std::vector<Inst> *v;
    const Tower *t;
    void put(float a, float y, float b, float sa, float sy, float sb, int mat, V3 c, float seed, float turn = 0) {
        V3 p = onTower(*t, a, b);
        Inst i = {p.x, y, p.z, turn - std::atan2(t->sn, t->cs), sa, sy, sb, (float)mat, c.x, c.y, c.z, seed};
        v->push_back(i);
    }
};
struct Style {
    V3 paint, trim;
    int mat;
    bool shop, raw;  // raw: unfinished top floor with bare columns
    float seed;
};
static Style styleOf(int id) {
    static const V3 PAINT[] = {V3(.93f, .88f, .74f), V3(.86f, .72f, .58f), V3(.78f, .84f, .82f), V3(.94f, .80f, .72f),
                               V3(.80f, .82f, .70f), V3(.95f, .93f, .88f), V3(.88f, .76f, .50f), V3(.74f, .80f, .88f),
                               V3(.84f, .62f, .52f), V3(.72f, .70f, .66f)};
    const Tower &t = towers[id];
    Rng g(id + 77);
    g.next();
    Style s;
    s.seed = g.f();
    s.paint = PAINT[g.i(10)];
    s.mat = g.f() < .24f ? 2 : 1;
    if (s.mat == 2) s.paint = mix(V3(.86f, .52f, .40f), V3(.94f, .70f, .58f), g.f());
    if (t.kind == 1) {
        float k = g.f();
        s.mat = t.floors > 7 ? (k < .35f ? 0 : k < .7f ? 3 : 1) : k < .3f ? 3 : k < .4f ? 2 : 1;
        if (s.mat == 0) s.paint = mix(V3(.55f, .75f, .85f), V3(.70f, .85f, .78f), g.f());
    }
    if (t.kind == 2) {
        s.mat = 4;
        s.paint = mix(V3(.62f, .64f, .66f), V3(.55f, .42f, .34f), g.f());
    }
    if (t.kind == 3) {
        s.mat = 1;
        s.paint = V3(.94f, .95f, .92f);
    }
    if (t.kind == 4) {
        s.mat = g.f() < .6f ? 2 : 1;
        if (s.mat == 2) s.paint = V3(.90f, .52f, .40f);
    }
    s.trim = mix(s.paint, V3(.88f, .86f, .82f), .55f);
    s.shop = t.kind == 1 || (t.kind == 0 && t.rank > 1 && t.gap < 9 && t.floors > 1);
    s.raw = t.kind == 0 && t.floors < 8 && g.f() < .22f;
    return s;
}
static void buildBase(int id, std::vector<Inst> &out) {
    const Tower &t = towers[id];
    Style s = styleOf(id);
    Parts p = {&out, &t};
    float w = t.hx * 2, d = t.hz * 2, y = 0;
    if (t.kind == 2) {
        p.put(0, 0, 0, w, t.h, d, MAT_FACADE + 4, s.paint, s.seed);
        return;
    }
    if (s.shop) {
        y = 3.6f;
        p.put(0, 0, 0, w, y, d, MAT_FACADE + 5, s.paint * .8f, s.seed);
        p.put(0, y - .1f, 0, w + .6f, .22f, d + .6f, MAT_CONCRETE, s.trim, s.seed);
    }
    if (t.h > y + 1) p.put(0, y, 0, w, t.h - y, d, MAT_FACADE + s.mat, s.paint, s.seed);
    p.put(0, t.h - .15f, 0, w + .5f, .3f, d + .5f, MAT_CONCRETE, s.trim, s.seed);
    if (w > 7 && d > 7 && t.kind != 3) {  // stair room and water tank
        p.put(t.hx * .45f, t.h, t.hz * .35f, 3.4f, 2.7f, 3.8f, MAT_PLASTER, s.paint, s.seed);
        p.put(t.hx * .45f, t.h + 2.7f, t.hz * .35f, 2.2f, 1.5f, 2.4f, MAT_CONCRETE, s.trim * .9f, s.seed);
    }
}
static bool blocked(const Tower &t, float a, float b, float y) {
    V3 p = onTower(t, a, b);
    return insideBuilding(p.x, y, p.z);
}
static void buildDetail(int id, std::vector<Inst> &out) {
    const Tower &t = towers[id];
    if (t.kind == 2) return;
    Style s = styleOf(id);
    Parts p = {&out, &t};
    Rng g(id * 3 + 11);
    g.next();
    float base = s.shop ? 3.6f : 0, tall = t.h - base, w = t.hx * 2, d = t.hz * 2;
    // roof edge, tanks, bare columns
    for (int k = -1; k <= 1; k += 2) {
        p.put(0, t.h, k * (t.hz - .1f), w, .95f, .18f, MAT_PLASTER, s.trim, s.seed);
        p.put(k * (t.hx - .1f), t.h, 0, .18f, .95f, d, MAT_PLASTER, s.trim, s.seed);
    }
    if (t.kind != 3 && w > 6 && d > 6) {
        int n = 1 + g.i(3);
        for (int i = 0; i < n; i++) {  // three turned cubes make a round plastic tank
            float a = g.range(-.7f, .2f) * t.hx, b = g.range(-.7f, .1f) * t.hz;
            V3 c = g.f() < .6f ? V3(.05f, .05f, .06f) : V3(.10f, .22f, .45f);
            for (int k = 0; k < 3; k++) p.put(a, t.h + .3f, b, 1.25f, 1.5f, .72f, MAT_PLASTER, c, s.seed, k * PI / 3);
        }
        if (s.raw)
            for (int i = -1; i <= 1; i++)
                for (int k = -1; k <= 1; k += 2) {
                    p.put(i * (t.hx - .4f), t.h, k * (t.hz - .4f), .35f, 1.9f, .35f, MAT_CONCRETE, V3(.6f, .58f, .54f), s.seed);
                    for (int q = 0; q < 3; q++)
                        p.put(i * (t.hx - .4f) + (q - 1) * .1f, t.h + 1.9f, k * (t.hz - .4f), .03f, .7f, .03f, MAT_RUST,
                              V3(.35f, .20f, .12f), s.seed);
                }
    }
    if (tall < 2 || t.kind == 3) return;
    int fl = std::max(1, (int)std::floor(tall / 3.4f + .5f));
    float fh = tall / fl;
    static const float WX[4][4] = {{.05f, .95f, .10f, .97f}, {.22f, .78f, .24f, .80f}, {.28f, .72f, .22f, .82f}, {0, 1, 0, 1}};
    for (int side = 0; side < 4; side++) {
        bool xf = side < 2;  // +long, -long, +short, -short
        float sg = side & 1 ? -1.f : 1.f, wide = xf ? d : w, off = xf ? t.hx : t.hz;
        auto at = [&](float a, float y, float sa, float sy, float deep, float o, int m, V3 c) {
            if (xf)
                p.put(sg * (off + o), y, a, deep, sy, sa, m, c, g.f());
            else
                p.put(a, y, sg * (off + o), sa, sy, deep, m, c, g.f());
        };
        float o = off + 1.3f;
        if (xf ? blocked(t, sg * o, 0, base + 2) && blocked(t, sg * o, wide * .3f, base + 2)
               : blocked(t, 0, sg * o, base + 2) && blocked(t, wide * .3f, sg * o, base + 2))
            continue;  // nobody can see a wall that touches the next house
        bool front = side == t.face;
        int nb = std::max(1, (int)std::floor(wide / 3.2f + .5f));
        float bay = wide / nb;
        if (s.mat == 0 || s.mat == 3) {
            if (s.mat == 0)
                for (int i = 0; i <= nb; i += 2) at(-wide / 2 + i * bay, base, .16f, tall, .3f, .12f, MAT_CHROME, V3(.6f, .64f, .68f));
            else
                for (int f = 1; f < fl; f++) at(0, base + f * fh - .1f, wide + .2f, .2f, .25f, .1f, MAT_CONCRETE, s.trim);
            continue;
        }
        const float *r = WX[s.mat];
        float ww = (r[1] - r[0]) * bay, wh = (r[3] - r[2]) * fh;
        int balcony = front && t.kind == 0 ? (nb > 2 ? 2 : 1) : 0, shift = (int)(s.seed * 7);
        V3 grille = s.seed < .5f ? V3(.16f, .17f, .18f) : V3(.30f, .16f, .10f);
        for (int f = 0; f < fl; f++)
            for (int i = 0; i < nb; i++) {
                float a = -wide / 2 + (i + .5f) * bay, y0 = base + (f + r[2]) * fh, k = g.f();
                if (balcony && (f || base > 0) && (i + shift) % (balcony + 1) == 0) {  // a balcony behind an iron grille
                    float yb = base + f * fh;
                    at(a, yb - .06f, bay * .94f, .14f, 1.25f, .6f, MAT_CONCRETE, s.trim);
                    at(a, yb + .08f, bay * .94f, .55f, .08f, 1.18f, MAT_PLASTER, s.paint);
                    for (int q = 0; q < 7; q++)
                        at(a + (q - 3) * bay * .15f, yb + .6f, .035f, fh - .75f, .035f, 1.18f, MAT_RUST, grille);
                    for (int q = 1; q < 3; q++) at(a, yb + .6f + q * (fh - .75f) / 3, bay * .92f, .035f, .035f, 1.18f, MAT_RUST, grille);
                    if (k < .4f)  // washing
                        for (int q = 0; q < 3; q++)
                            at(a + (q - 1) * bay * .24f, yb + 1.1f, bay * .17f, .75f, .04f, 1.02f, MAT_PLASTER,
                               BOARD[(int)(k * 40 + q * 3) % 8]);
                    continue;
                }
                at(a, y0 + wh + .02f, ww + .5f, .09f, .55f, .26f, MAT_CONCRETE, s.trim);  // sunshade
                at(a, y0 - .1f, ww + .25f, .1f, .22f, .08f, MAT_CONCRETE, s.trim);
                if (f < 3)
                    for (int q = 0; q < 4; q++)
                        at(a + (q - 1.5f) * ww * .25f, y0, .025f, wh, .025f, .06f, MAT_RUST, grille);
                if (k < .22f) at(a + .1f, y0 - .72f, .82f, .55f, .36f, .24f, MAT_PLASTER, V3(.88f, .88f, .85f));
            }
        if (t.kind == 0) at(wide / 2 - .35f, base, .11f, tall, .11f, .08f, MAT_PLASTER, V3(.55f, .55f, .55f));
    }
    if (s.shop && t.gap < 12) {  // awnings and shutters boxes over the pavement
        bool xf = t.face < 2;
        float sg = t.face & 1 ? -1.f : 1.f, wide = xf ? d : w, off = xf ? t.hx : t.hz;
        int n = std::max(1, (int)(wide / 4.4f));
        for (int i = 0; i < n; i++) {
            float a = -wide / 2 + (i + .5f) * wide / n;
            V3 c = BOARD[g.i(8)];
            if (g.f() < .5f) continue;
            if (xf)
                p.put(sg * (off + .55f), 2.5f, a, 1.1f, .08f, wide / n * .9f, MAT_RUST, c * .8f, g.f());
            else
                p.put(a, 2.5f, sg * (off + .55f), wide / n * .9f, .08f, 1.1f, MAT_RUST, c * .8f, g.f());
        }
    }
}
static void addSigns(int id, Cell &c) {
    const Tower &t = towers[id];
    Style s = styleOf(id);
    if (!s.shop || t.gap > 14) return;
    Rng g(id * 5 + 3);
    g.next();
    bool xf = t.face < 2;
    float sg = t.face & 1 ? -1.f : 1.f, wide = 2 * (xf ? t.hz : t.hx), off = (xf ? t.hx : t.hz) + .36f;
    int n = std::max(1, std::min(5, (int)(wide / 6)));
    V3 out = xf ? V3(t.cs * sg, 0, t.sn * sg) : V3(-t.sn * sg, 0, t.cs * sg);
    auto board = [&](float a, float y, float w, float size) {
        V3 p = xf ? onTower(t, sg * off, a) : onTower(t, a, sg * off);
        int b = g.i(8);
        Sign q = {p.x, y, p.z, std::atan2(out.x, out.z), size, SHOPS[g.i(24)],
                  b == 5 ? V3(.75f, .05f, .05f) : b == 3 ? V3(.10f, .05f, .02f) : V3(1, .96f, .86f), BOARD[b], w};
        c.signs.push_back(q);
    };
    for (int i = 0; i < n; i++) {
        float w = wide / n;
        if (w > 2.6f) board(-wide / 2 + (i + .5f) * w, 3.0f, std::min(w * .94f, 8.f), .62f);
    }
    if (t.kind == 1 && t.floors > 3 && wide > 8 && g.f() < .55f) board(0, 5.6f + g.i(2) * 3.2f, std::min(wide * .8f, 13.f), 1.7f);
}

// ---------- ground ----------
static int flatMode;
static void surface(int m, Tex t) {
    if (flatMode)
        material(m);
    else {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex[t]);
    }
}
static void gv(float x, float z, float s) {
    if (!flatMode) glTexCoord2f(x / s, z / s);
    glVertex3f(x, 0, z);
}
static void ribbon(const RoadEdge &e, float t0, float t1, float s0, float s1, float scale) {
    const RoadNode &a = nodes[e.a];
    float x0 = a.x + e.dx * t0, z0 = a.z + e.dz * t0, x1 = a.x + e.dx * t1, z1 = a.z + e.dz * t1;
    gv(x0 + e.dz * s0, z0 - e.dx * s0, scale);
    gv(x1 + e.dz * s0, z1 - e.dx * s0, scale);
    gv(x1 + e.dz * s1, z1 - e.dx * s1, scale);
    gv(x0 + e.dz * s1, z0 - e.dx * s1, scale);
}
static void disc(const RoadNode &n, float r, float scale) {
    for (int i = 0; i < 6; i++) {
        float a = i * PI / 6, b = (i + 1) * PI / 6;
        float ca = std::cos(a) * r, sa = std::sin(a) * r, cb = std::cos(b) * r, sb = std::sin(b) * r;
        gv(n.x + ca, n.z + sa, scale);  // two opposite slices in one quad
        gv(n.x + cb, n.z + sb, scale);
        gv(n.x - ca, n.z - sa, scale);
        gv(n.x - cb, n.z - sb, scale);
    }
}
const int GROUND_LAYERS = 7;  // grass, water, pavement, asphalt, paint, runways and aprons, their markings
static void groundList(int ci, bool pbr) {
    Cell &c = cells[ci];
    flatMode = pbr;
    c.ground[pbr] = glGenLists(GROUND_LAYERS);
    for (int k = 0; k < 2; k++) {
        const std::vector<float> &v = k ? lakes : greens;
        const std::vector<int> &all = k ? c.water : c.grass;
        glNewList(c.ground[pbr] + k, GL_COMPILE);
        if (!all.empty()) {
            glNormal3f(0, 1, 0);
            surface(k ? MAT_WATER : MAT_GRASS, k ? T_WATER : T_GRASS);
            if (k)
                glColor3f(.17f, .20f, .15f);
            else
                glColor3f(.66f, .72f, .52f);
            if (k && !pbr) glColor3f(.35f, .41f, .35f);
            glBegin(GL_TRIANGLES);
            for (int i : all)
                for (int e = 0; e < 6; e += 2) gv(v[i + e], v[i + e + 1], k ? 40 : 12);
            glEnd();
            if (!pbr) glDisable(GL_TEXTURE_2D);
        }
        if (!k && !c.paving.empty()) {  // the paved squares before the terminals lie below the streets that cross them
            glNormal3f(0, 1, 0);
            surface(MAT_CONCRETE, T_CONCRETE);
            glColor3f(1, 1, 1);
            col(V3(.90f, .88f, .83f), pbr ? .60f : 1);
            glBegin(GL_TRIANGLES);
            for (int i : c.paving)
                if (paving[i].kind == 5)
                    for (int e = 0; e < 6; e += 2) gv(paving[i].v[e], paving[i].v[e + 1], 14);
            glEnd();
            if (!pbr) glDisable(GL_TEXTURE_2D);
        }
        glEndList();
    }
    for (int layer = 0; layer < 3; layer++) {  // pavement, asphalt, paint
        glNewList(c.ground[pbr] + 2 + layer, GL_COMPILE);
        glNormal3f(0, 1, 0);
        if (layer == 0) surface(MAT_PAVE, T_PAVE);
        if (layer == 1) surface(MAT_DUSTROAD, T_ASPHALT);
        if (layer == 2) {
            surface(MAT_ROADPAINT, T_ASPHALT);
            glDisable(GL_TEXTURE_2D);
        }
        glBegin(GL_QUADS);
        for (const Strip &s : strips[ci]) {
            const RoadEdge &e = roads[s.e];
            if (e.deck || e.bank) continue;
            if (layer < 2) {
                float w = e.half + (layer ? 0 : walkway(e));
                if (layer)
                    glColor3f(.80f, .80f, .81f);
                else
                    glColor3f(.92f, .88f, .82f);
                ribbon(e, s.t0, s.t1, -w, w, layer ? 9 : 5);
                continue;
            }
            float a = std::max(s.t0, nodes[e.a].out.size() > 2 ? nodes[e.a].clear + 1 : 0),
                  b = std::min(s.t1, nodes[e.b].out.size() > 2 ? e.len - nodes[e.b].clear - 1 : e.len);
            if (e.rank < 2 || b - a < .5f) continue;
            glColor3f(.82f, .82f, .78f);
            if (e.oneway) {
                int n = std::max(2, lanesOf(e));
                for (float t = a; t < b; t += 9)
                    for (int i = 1; i < n; i++) {
                        float o = e.half * (2.f * i / n - 1);
                        ribbon(e, t, std::min(b, t + 3.4f), o - .07f, o + .07f, 1);
                    }
            } else {
                for (float t = a; t < b; t += e.rank > 3 ? 12 : 8)
                    ribbon(e, t, std::min(b, e.rank > 3 ? t + 12 : t + 3), -.07f, .07f, 1);
                if (e.half >= 5.4f)
                    for (float t = a; t < b; t += 9)
                        for (int k = -1; k <= 1; k += 2)
                            ribbon(e, t, std::min(b, t + 3), k * e.half * .51f - .06f, k * e.half * .51f + .06f, 1);
            }
            if (e.rank > 2)
                for (int k = -1; k <= 1; k += 2) ribbon(e, a, b, k * (e.half - .35f) - .06f, k * (e.half - .35f) + .06f, 1);
        }
        for (int i : cellNodes[ci]) {
            const RoadNode &n = nodes[i];
            float r = 0, walk = 0;
            for (int d : n.out)
                if (!roads[d >> 1].deck) {
                    r = std::max(r, roads[d >> 1].half);
                    walk = std::max(walk, walkway(roads[d >> 1]));
                }
            if (r <= 0 || n.y > .05f) continue;
            if (layer == 0) {
                glColor3f(.92f, .88f, .82f);
                disc(n, r + walk, 5);
            }
            if (layer == 1) {
                glColor3f(.80f, .80f, .81f);
                disc(n, r, 9);
            }
            if (layer == 2 && n.signal >= 0)
                for (int d : n.out) {  // zebra crossing and stop line
                    const RoadEdge &e = roads[d >> 1];
                    float t = n.clear + 1.2f;
                    if (e.deck || e.len < t + 6) continue;
                    glColor3f(.88f, .88f, .84f);
                    bool rev = d & 1;
                    auto bar = [&](float t0, float t1, float s0, float s1) {
                        ribbon(e, rev ? e.len - t1 : t0, rev ? e.len - t0 : t1, s0, s1, 1);
                    };
                    for (float s = -e.half + .5f; s < e.half - .5f; s += 1.1f) bar(t, t + 2.8f, s, s + .55f);
                    bar(t + 3.6f, t + 4, -e.half + .3f, e.half - .3f);
                }
        }
        glEnd();
        if (!pbr) glDisable(GL_TEXTURE_2D);
        glEndList();
    }
    for (int paint = 0; paint < 2; paint++) {
        static const V3 LOOK[] = {V3(.50f, .50f, .51f), V3(.62f, .62f, .62f), V3(.98f, .96f, .90f), V3(.88f, .88f, .86f), V3(.86f, .62f, .06f)};
        glNewList(c.ground[pbr] + 5 + paint, GL_COMPILE);
        glNormal3f(0, 1, 0);
        for (int kind = paint ? 3 : 0; kind < (paint ? 5 : 3); kind++) {
            surface(paint ? MAT_ROADPAINT : kind == 2 ? MAT_CONCRETE : MAT_DUSTROAD, kind == 2 ? T_CONCRETE : T_ASPHALT);
            if (paint) glDisable(GL_TEXTURE_2D);
            glColor3f(1, 1, 1);
            col(LOOK[kind], pbr && kind == 2 ? .60f : 1);
            glBegin(GL_TRIANGLES);
            for (int i : c.paving)
                if (paving[i].kind == kind)
                    for (int e = 0; e < 6; e += 2) gv(paving[i].v[e], paving[i].v[e + 1], kind == 2 ? 14 : 9);
            glEnd();
        }
        if (!pbr) glDisable(GL_TEXTURE_2D);
        glEndList();
    }
}
static void makeBase(bool pbr) {
    flatMode = pbr;
    if (!baseList[pbr]) baseList[pbr] = glGenLists(1);
    glNewList(baseList[pbr], GL_COMPILE);
    glNormal3f(0, 1, 0);
    surface(MAT_DIRT, T_CONCRETE);
    glColor3f(.53f, .51f, .48f);
    glBegin(GL_QUADS);
    const float R = 2560, s = pbr ? 640 : 64;  // classic fog is worked out at the corners, so the pieces must be small
    for (float x = baseX - R; x < baseX + R; x += s)
        for (float z = baseZ - R; z < baseZ + R; z += s) {
            gv(x, z, 14);
            gv(x, z + s, 14);
            gv(x + s, z + s, 14);
            gv(x + s, z, 14);
        }
    glEnd();
    if (!pbr) glDisable(GL_TEXTURE_2D);
    glEndList();
}
static bool cellSeen(const View &v, const Cell &c) {
    return visible(v, c.x, c.z, c.r);
}
static bool rural(float z) { return mapZ1 - mapZ0 > 30000 && z + originZ < -7500; }  // fields and villages along the highway
static std::vector<int> seen;  // cells in view
void cityDrawGround(const View &v) {
    int k = modern ? 1 : 0;
    float bx = std::floor(v.eye.x / 640 + .5f) * 640, bz = std::floor(v.eye.z / 640 + .5f) * 640;
    if (bx != baseX || bz != baseZ) {
        for (GLuint &l : baseList) {
            if (l) glDeleteLists(l, 1);
            l = 0;
        }
        baseX = bx;
        baseZ = bz;
    }
    if (!baseList[k]) makeBase(k != 0);
    glCallList(baseList[k]);
    seen.clear();
    cellsNear(v.eye.x, v.eye.z, v.fogEnd, [&](int i) {
        if (cellSeen(v, cells[i])) seen.push_back(i);
    });
    flatMode = k;
    bool any = false;
    for (int i : seen) {  // open land is green
        if (!cells[i].open) continue;
        if (!any) {
            glNormal3f(0, 1, 0);
            surface(MAT_GRASS, T_GRASS);
            glColor3f(.58f, .62f, .46f);
            glBegin(GL_QUADS);
        }
        any = true;
        auto patch = [&](float x, float z, float s) {
            gv(x, z, 12);
            gv(x, z + s, 12);
            gv(x + s, z + s, 12);
            gv(x + s, z, 12);
        };
        bool fields = rural(cells[i].z);
        glColor3f(.58f, .62f, .46f);
        if (cells[i].open == 0xffff && k && !fields)
            patch(cells[i].x - CS / 2, cells[i].z - CS / 2, CS);
        else
            for (int q = 0; q < 16; q++) {
                if (!(cells[i].open >> q & 1)) continue;
                if (fields) {  // paddy, jute and stubble, every plot a little different
                    static const V3 CROP[] = {V3(.62f, .60f, .54f), V3(.66f, .64f, .48f), V3(.54f, .56f, .50f), V3(.78f, .70f, .54f), V3(.60f, .63f, .47f), V3(.70f, .62f, .56f)};
                    unsigned h = (unsigned)i * 2654435761u + (unsigned)(i % 3 ? q / 2 : q % 4 + q / 8 * 4) * 40503u;
                    glColor3f(1, 1, 1);
                    col(CROP[(h >> 13) % 6]);
                }
                patch(cells[i].x + (q % 4 - 2) * CS / 4, cells[i].z + (q / 4 - 2) * CS / 4, CS / 4);
            }
    }
    if (any) glEnd();
    if (!k) glDisable(GL_TEXTURE_2D);
    for (int layer = 0; layer < GROUND_LAYERS; layer++)
        for (int i : seen) {
            const Cell &c = cells[i];
            if (layer == 0 ? c.grass.empty() && c.paving.empty() : layer == 1 ? c.water.empty() : layer > 4 ? c.paving.empty() : strips[i].empty() && cellNodes[i].empty()) continue;
            if (layer == 4 && dist2d(c.x, c.z, v.eye.x, v.eye.z) > 420) continue;
            if (!c.ground[k]) groundList(i, k != 0);
            glCallList(c.ground[k] + layer);
        }
}

// The ground is one flat sheet. Where a piece of it is missing, a lid as deep as the sky is put into the depth buffer,
// and the walls and the bottom that are drawn later show through.
void cityDrawHoles(const View &v) {
    if (cuts.empty()) return;
    glColorMask(0, 0, 0, 0);
    glDepthRange(1, 1);
    for (int i : seen) {
        Cell &c = cells[i];
        if (c.cuts.empty()) continue;
        if (!c.hole) {
            c.hole = glGenLists(1);
            glNewList(c.hole, GL_COMPILE);
            glBegin(GL_QUADS);
            for (int k : c.cuts)
                for (const V3 *p : {&cuts[k].l0, &cuts[k].r0, &cuts[k].r1, &cuts[k].l1}) glVertex3f(p->x, 0, p->z);
            glEnd();
            glEndList();
        }
        glCallList(c.hole);
    }
    glDepthRange(0, 1);
    glColorMask(1, 1, 1, 1);
}

// ---------- flyovers, poles, domes ----------
static bool onHundred(int e) {  // 300 Feet Road or the lanes beside it
    if (e < 0) return false;
    const std::string &n = streetNames[roads[e].name];
    return !n.compare(0, 7, "July 36") || !n.compare(0, 14, "Purbachal Link");
}
static bool freeSpot(float x, float z, float gap, float top) {  // top: how high the thing reaches
    return roadGap(x, z, top) >= gap && !cityWater(x, z) && !overCut(x, z) && !airportGround(x, z, true) && !insideBuilding(x, 1, z);
}
// Everything below stands beside a street but may meet the next one, so each of these looks for a clear spot
// and gives up when there is none.

struct Support {  // what holds a flyover up: one column, or a beam on two legs that straddles the street below
    float x, z, top, half, dx, dz;  // the beam runs along dx, dz
    float leg[2];
    bool wide;
};
struct Post {  // a traffic light: its foot, the way traffic comes, and towards the kerb
    int way;
    V3 p, f, l;
};
static std::vector<Support> supports;
static std::vector<Post> posts;

static bool onPadma(float x, float z) {  // on the main part of the bridge, which stands on its own piers
    for (const Landmark &m : landmarks)
        for (size_t i = 0; m.kind == 5 && i + 1 < m.ring.size(); i++) {
            V3 a = m.ring[i], f = m.ring[i + 1] - a;
            float t = ((x - a.x) * f.x + (z - a.z) * f.z) / dot(f, f);
            if (t > -.03f && t < 1.03f && dist2d(a.x + f.x * t, a.z + f.z * t, x, z) < 15) return true;
        }
    return false;
}
static bool findSupport(int ni, Support &s) {
    const RoadNode &n = nodes[ni];
    if (n.y > 25 && onPadma(n.x, n.z)) return false;
    const float COL = 1.45f, LEG = .9f;
    std::vector<int> decks;
    for (int d : n.out)
        if (roads[d >> 1].deck) decks.push_back(d);
    if (decks.empty()) return false;
    for (float back = 0; back <= 16; back += 2)  // a single column, moved along the deck when a street is in the way
        for (int d : decks) {
            Way w = wayOf(d);
            if (back > w.len * .5f) continue;
            V3 p = wayPoint(d, back, 0);
            if (p.y < 3.4f || roadGap(p.x, p.z, p.y - 1.5f) < COL || (p.y < 6 && cityWater(p.x, p.z))) continue;
            Support c = {p.x, p.z, p.y, 1.7f, w.dz, -w.dx, {0, 0}, false};
            s = c;
            return true;
        }
    for (float back = 0; back <= 16; back += 4)  // otherwise two legs, one on each side
        for (int d : decks) {
            Way w = wayOf(d);
            if (back > w.len * .5f) continue;
            V3 p = wayPoint(d, back, 0), l(w.dz, 0, -w.dx);
            if (p.y < 4.6f) continue;
            Support c = {p.x, p.z, p.y, 0, l.x, l.z, {0, 0}, true};
            int found = 0;
            for (int k = 0; k < 2; k++)
                for (float o = 2; o < w.half + 9; o += .5f) {
                    V3 q = p + l * (k ? o : -o);
                    if (roadGap(q.x, q.z, p.y - 1.5f) < LEG || insideBuilding(q.x, 1, q.z)) continue;
                    c.leg[k] = k ? o : -o;
                    found++;
                    break;
                }
            if (found < 2) continue;
            s = c;
            return true;
        }
    return false;
}
static bool findPost(int d, Post &s) {
    Way w = wayOf(d);
    s.way = d;
    s.l = V3(w.dz, 0, -w.dx) * (float)cityHand;
    s.f = V3(w.dx, 0, w.dz);
    float back = std::min(nodes[w.to].clear + 1.5f, w.len * .8f);
    for (float more = 0; more < 20 && back + more < w.len; more += 1)
        for (int k = 0; k < 4; k++) {
            s.p = wayPoint(d, w.len - back - more, 0) + s.l * (w.half + .5f + k * .4f);
            if (roadGap(s.p.x, s.p.z, 6.5f) > .25f && !insideBuilding(s.p.x, 1, s.p.z)) return true;
        }
    return false;
}
static bool findPole(const Strip &s, bool end, float side, V3 &p) {  // near one end of a strip
    float room = (s.t1 - s.t0) * .45f;
    for (float in = 0; in < room; in += 1.5f) {
        p = wayPoint(s.e * 2, end ? s.t1 - in : s.t0 + in, side * (roads[s.e].half + .45f));
        if (roadGap(p.x, p.z, 9) > .25f && !airportGround(p.x, p.z, false) && !insideBuilding(p.x, 1, p.z)) return true;
    }
    return false;
}
static void slab(V3 a, V3 b, V3 l, float s0, float s1, float y0, float y1) {  // a sloping bar between two points
    V3 p[8];
    for (int i = 0; i < 8; i++) p[i] = (i & 1 ? b : a) + l * (i & 2 ? s1 : s0) + V3(0, i & 4 ? y1 : y0, 0);
    V3 in = (p[0] + p[7]) * .5f;
    static const int F[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    for (const int *f : F) quadOut(p[f[0]], p[f[1]], p[f[2]], p[f[3]], in);
}
static bool joins(float x, float z, float y, int self) {  // another ramp continues here, so leave the wall out
    float t;
    int e = nearRoad(x, z, y, &t);
    if (e < 0 || e == self) return false;
    const RoadEdge &r = roads[e];
    if (r.a == roads[self].a || r.b == roads[self].b || r.a == roads[self].b || r.b == roads[self].a) {
        float c = r.dx * roads[self].dx + r.dz * roads[self].dz;
        if (std::fabs(c) > .97f) return false;  // simply the next piece of the same ramp
    }
    V3 p = wayPoint(e * 2, t, 0);
    return std::fabs(p.y - y) < 1.2f && dist2d(p.x, p.z, x, z) < r.half - .4f;
}
static std::vector<std::vector<int>> cellFills;
static int waitFor = -1;  // which of the lists below takes the next faces, -1: draw at once
static void asphalt() {
    waitFor = modern ? -1 : 0;
    material(modern ? MAT_DUSTROAD : MAT_PLASTER);
    if (modern)
        glColor3f(.80f, .80f, .81f);
    else
        glColor3f(.33f, .33f, .34f);
}
// Without shaders the raised roads need their pictures bound one after the other, so their faces wait here.
struct Face {
    V3 p[4];
};
static std::vector<Face> waiting[3];  // asphalt, earth, grass
static void drawWaiting() {
    static const Tex LOOK[] = {T_ASPHALT, T_CONCRETE, T_GRASS};
    static const float SIZE[] = {7, 9, 12};
    for (int k = 0; k < 3; k++) {
        if (waiting[k].empty()) continue;
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, tex[LOOK[k]]);
        if (k == 0) glColor3f(.86f, .86f, .88f);
        if (k == 1) glColor3f(.53f, .51f, .48f);
        if (k == 2) glColor3f(.66f, .72f, .52f);
        glBegin(GL_QUADS);
        for (const Face &q : waiting[k]) {
            V3 n = norm(cross(q.p[1] - q.p[0], q.p[2] - q.p[0]));
            if (n.y < 0) n = n * -1;
            glNormal3f(n.x, n.y, n.z);
            for (const V3 &v : q.p) {
                glTexCoord2f(v.x / SIZE[k], v.z / SIZE[k]);
                glVertex3f(v.x, v.y, v.z);
            }
        }
        glEnd();
        glDisable(GL_TEXTURE_2D);
        waiting[k].clear();
    }
}
static void face4(V3 a, V3 b, V3 c, V3 d) {  // a quad that looks up
    if (waitFor >= 0) {
        Face q = {{a, b, c, d}};
        waiting[waitFor].push_back(q);
        return;
    }
    V3 n = norm(cross(b - a, c - a));
    if (n.y < 0) n = n * -1;
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(a.x, a.y, a.z);
    glVertex3f(b.x, b.y, b.z);
    glVertex3f(c.x, c.y, c.z);
    glVertex3f(d.x, d.y, d.z);
}
static void shoulderLook(bool side, bool main) {
    waitFor = modern ? -1 : side && main ? 2 : 1;
    if (side && main) {
        material(MAT_GRASS);
        glColor3f(.54f, .58f, .43f);
    } else {
        material(MAT_DIRT);
        glColor3f(.56f, .52f, .46f);
    }
}
// A raised street: asphalt on top, earth shoulders, and sides that slope down to the land.
static void bankPiece(const RoadEdge &e, const Strip &s) {
    V3 a = wayPoint((int)(&e - &roads[0]) * 2, s.t0, 0), b = wayPoint((int)(&e - &roads[0]) * 2, s.t1, 0), l(e.dz, 0, -e.dx), up(0, .03f, 0);
    float w = e.half, o = w + walkway(e);
    int self = (int)(&e - &roads[0]);
    asphalt();
    face4(a - l * w + up, b - l * w + up, b + l * w + up, a + l * w + up);
    waitFor = -1;
    if (e.rank > 1) {
        material(MAT_ROADPAINT);
        glColor3f(.82f, .82f, .78f);
        V3 u(0, .05f, 0), f(e.dx, 0, e.dz), d = norm(b - a);
        for (float t = 0; t < s.t1 - s.t0 - 3; t += 8) {
            V3 p = a + d * t + u, q = a + d * (t + 3) + u;
            if (joins(p.x, p.z, p.y, self) || joins(q.x, q.z, q.y, self)) continue;
            face4(p - l * .07f, q - l * .07f, q + l * .07f, p + l * .07f);
        }
        if (e.rank > 2)
            for (int k = -1; k <= 1; k += 2) {
                V3 c = l * (k * (w - .3f)) + u;
                int n = std::max(1, (int)((s.t1 - s.t0) / 5));
                for (int i = 0; i < n; i++) {  // no line across the streets that join here
                    V3 p = mix(a, b, (float)i / n) + c, q = mix(a, b, (i + 1.f) / n) + c;
                    if (joins(p.x, p.z, p.y, self) || joins(q.x, q.z, q.y, self)) continue;
                    face4(p - l * .06f, q - l * .06f, q + l * .06f, p + l * .06f);
                }
            }
    }
    for (int k = -1; k <= 1; k += 2) {
        V3 n = l * (float)k;
        shoulderLook(false, e.rank > 3);
        face4(a + n * w, b + n * w, b + n * o, a + n * o);
        shoulderLook(true, e.rank > 3);
        face4(a + n * o, b + n * o, b + n * (o + (b.y + .2f) / BANK_SLOPE) - V3(0, b.y + .2f, 0), a + n * (o + (a.y + .2f) / BANK_SLOPE) - V3(0, a.y + .2f, 0));
    }
}
static void bankNode(const RoadNode &n) {
    if (n.y <= .05f) return;
    float r = 0, walk = 0;
    int rank = 0;
    for (int d : n.out)
        if (!roads[d >> 1].deck) {
            r = std::max(r, roads[d >> 1].half);
            walk = std::max(walk, walkway(roads[d >> 1]));
            rank = std::max(rank, roads[d >> 1].rank);
        }
    if (r <= 0) return;
    float xx = .05f, xz = 0, zz = .05f, sx = 0, sz = 0;  // the plane that fits the slopes of its streets best
    for (int d : n.out) {
        const RoadEdge &e = roads[d >> 1];
        if (e.deck) continue;
        const RoadNode &o = nodes[&nodes[e.a] == &n ? e.b : e.a];
        float s = (o.y - n.y) / std::max(e.len, 1.f), x = (o.x - n.x) / std::max(e.len, 1.f), z = (o.z - n.z) / std::max(e.len, 1.f);
        xx += x * x;
        xz += x * z;
        zz += z * z;
        sx += s * x;
        sz += s * z;
    }
    float det = xx * zz - xz * xz, gx = (sx * zz - sz * xz) / det, gz = (sz * xx - sx * xz) / det;
    V3 c(n.x, n.y, n.z);
    const float R[4] = {0, r, r + walk, r + walk + (n.y + .2f) / BANK_SLOPE}, H[4] = {.025f, .025f, -.01f, -n.y - .2f};
    for (int ring = 0; ring < 3; ring++) {
        if (ring)
            shoulderLook(ring == 2, rank > 3);
        else
            asphalt();
        for (int i = 0; i < 14; i++) {
            float a = i * PI / 7, b = (i + 1) * PI / 7;
            V3 p(std::cos(a), 0, std::sin(a)), q(std::cos(b), 0, std::sin(b));
            p.y = p.x * gx + p.z * gz;
            q.y = q.x * gx + q.z * gz;
            if (ring) {  // no earth on top of the streets that meet here
                V3 m = c + (p + q) * (.5f * (r + walk * (ring == 1 ? .5f : 1.f)));
                if (roadGap(m.x, m.z, m.y) < 0) continue;
            }
            V3 lo(0, H[ring + 1], 0), hi(0, ring == 1 ? -.01f : H[ring], 0);
            face4(c + p * R[ring] + hi, c + p * R[ring + 1] + lo, c + q * R[ring + 1] + lo, c + q * R[ring] + hi);
        }
    }
}
// Lanes on a one-way bridge or in an underpass.
static void deckPaint(const RoadEdge &e, const Strip &s, V3 a, V3 b, V3 l) {
    int n = lanesOf(e);
    V3 u(0, modern ? .03f : .035f, 0), f = b - a;
    float L = s.t1 - s.t0;
    for (int i = 0; i <= n; i++) {
        float o = i == 0 ? -e.half + .4f : i == n ? e.half - .4f : e.half * (2.f * i / n - 1) * .97f;
        if (i == 0 || i == n) {
            face4(a + l * (o - .07f) + u, b + l * (o - .07f) + u, b + l * (o + .07f) + u, a + l * (o + .07f) + u);
            continue;
        }
        for (float t = std::ceil(s.t0 / 9) * 9 - s.t0; t < L; t += 9) {
            V3 p = a + f * (t / L) + l * o + u, q = a + f * (std::min(L, t + 3.4f) / L) + l * o + u;
            face4(p - l * .07f, q - l * .07f, q + l * .07f, p + l * .07f);
        }
    }
}
static void wall(V3 a, V3 b, float a0, float a1, float b0, float b1, V3 n) {  // upright, from a to b
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(a.x, a0, a.z);
    glVertex3f(b.x, b0, b.z);
    glVertex3f(b.x, b1, b.z);
    glVertex3f(a.x, a1, a.z);
}
static void drawUnderpass(const Cut &c) {
    asphalt();
    face4(c.l0 + V3(0, .01f, 0), c.l1 + V3(0, .01f, 0), c.r1 + V3(0, .01f, 0), c.r0 + V3(0, .01f, 0));
    waitFor = -1;
    float L = dist2d(c.l0.x, c.l0.z, c.l1.x, c.l1.z);
    for (int k = 0; k < 2; k++) {
        V3 a = k ? c.r0 : c.l0, b = k ? c.r1 : c.l1, f = norm(V3(b.x - a.x, 0, b.z - a.z)), in = norm(V3(c.r0.x - c.l0.x, 0, c.r0.z - c.l0.z)) * (k ? -1.f : 1.f);
        int n = std::max(1, (int)(L / 3 + .5f));
        for (int i = 0; i < n; i++) {
            V3 p = mix(a, b, (float)i / n), q = mix(a, b, (i + 1.f) / n), m = (p + q) * .5f;
            material(MAT_CONCRETE);
            float shade = (i * 7 % 5) * .022f;  // cast in place: every length dried a little differently
            glColor3f(.71f - shade, .71f - shade, .69f - shade);
            wall(p, q, p.y, .02f, q.y, .02f, in);
            bool covered = cityBridge(m.x, m.z, 0);
            if (covered && m.y < -2.5f) {
                material(MAT_LAMP);
                glColor3f(1, .93f, .78f);
                V3 up(0, -1.35f - m.y, 0);
                slab(m - f * .7f + up, m + f * .7f + up, in, 0, .09f, 0, .14f);
            }
            if (covered || m.y > -.3f) continue;
            V3 p0(p.x, 0, p.z), q0(q.x, 0, q.z);
            material(MAT_CONCRETE);
            glColor3f(.71f - shade, .71f - shade, .69f - shade);
            slab(p0, q0, in, -.34f, 0, -.05f, .95f);
        }
    }
}
static const float CANAL_WATER = -1.75f;
static void drawCanal(const Cut &c, bool first, bool last) {
    V3 r0 = norm(V3(c.r0.x - c.l0.x, 0, c.r0.z - c.l0.z)), r1 = norm(V3(c.r1.x - c.l1.x, 0, c.r1.z - c.l1.z)), f = norm(c.l1 - c.l0);
    material(MAT_WATER);
    glColor3f(modern ? .15f : .25f, modern ? .21f : .36f, modern ? .15f : .32f);
    const float in = 2.4f;
    glNormal3f(0, 1, 0);
    V3 w[4] = {c.l0 + r0 * in, c.l1 + r1 * in, c.r1 - r1 * in, c.r0 - r0 * in};
    for (const V3 &p : w) glVertex3f(p.x, CANAL_WATER, p.z);
    for (int k = 0; k < 2; k++) {
        V3 a = k ? c.r0 : c.l0, b = k ? c.r1 : c.l1, na = r0 * (k ? -1.f : 1.f), nb = r1 * (k ? -1.f : 1.f);
        a.y = b.y = 0;
        material(MAT_GRASS);  // green banks, held by a low concrete wall at the water
        glColor3f(.36f, .46f, .27f);
        V3 low(0, CANAL_WATER + .35f, 0);
        face4(a + V3(0, .01f, 0), b + V3(0, .01f, 0), b + nb * 2.6f + low, a + na * 2.6f + low);
        material(MAT_CONCRETE);
        glColor3f(.70f, .69f, .65f);
        slab(a + na * 2.6f, b + nb * 2.6f, na, 0, .3f, CANAL_WATER - .3f, CANAL_WATER + .42f);
        for (int i = 0; i < 3; i++) {
            V3 p = mix(a, b, i / 3.f), q = mix(a, b, (i + 1) / 3.f), m = (p + q) * .5f, out = na * -1;
            if (cityBridge(m.x, m.z, .3f)) continue;
            Rng g((unsigned)(int)(m.x * 5 + m.z * 11));
            g.next();
            material(MAT_GRASS);
            glColor3f(.26f + g.f() * .12f, .46f + g.f() * .12f, .22f);  // a clipped hedge
            slab(p, q, na, .1f, .65f, -.1f, .50f + g.f() * .12f);
            V3 far_ = m + out * 3.4f;
            if (roadGap(m.x + out.x * .5f, m.z + out.z * .5f, 1) < .1f || roadGap(far_.x, far_.z, 1) < .1f) continue;
            material(MAT_PAVE);  // the red footpath
            glColor3f(.62f, .33f, .28f);
            V3 u(0, .05f, 0);
            face4(p + out * .5f + u, q + out * .5f + u, q + out * 3.3f + u, p + out * 3.3f + u);
        }
    }
    material(MAT_CONCRETE);
    glColor3f(.74f, .73f, .69f);
    if (first) wall(c.l0, c.r0, -2.6f, .02f, -2.6f, .02f, f);
    if (last) wall(c.l1, c.r1, -2.6f, .02f, -2.6f, .02f, f * -1);
}
// Every bridge over the canals stands between two pointed arches of concrete, each with a beam across.
struct CanalArch {
    V3 m, along;  // the middle of the bridge at the water, and the way across
    float reach, side;
};
static std::vector<CanalArch> canalArches;
static std::vector<std::vector<int>> cellArches;
static const float ARCH_TOP = 11.5f;
static void findArches() {
    canalArches.clear();
    for (const Cut &c : cuts) {
        if (c.kind != 1) continue;
        V3 a = (c.l0 + c.r0) * .5f, b = (c.l1 + c.r1) * .5f, f = b - a, over = norm(V3(c.r0.x - c.l0.x, 0, c.r0.z - c.l0.z));
        float L = std::sqrt(f.x * f.x + f.z * f.z), w = dist2d(c.l0.x, c.l0.z, c.r0.x, c.r0.z);
        for (const RoadEdge &e : roads) {
            const RoadNode &p = nodes[e.a], &q = nodes[e.b];
            if (e.deck != 1 || std::max(p.y, q.y) > 3 || std::fabs(p.x - a.x) > 120 || std::fabs(p.z - a.z) > 120) continue;
            float d = f.x * (q.z - p.z) - f.z * (q.x - p.x);
            if (std::fabs(d) < 1e-3f) continue;
            float t = ((p.x - a.x) * (q.z - p.z) - (p.z - a.z) * (q.x - p.x)) / d, s = ((p.x - a.x) * f.z - (p.z - a.z) * f.x) / d;
            float straight = std::fabs(e.dx * over.x + e.dz * over.z);
            if (t < 0 || t >= 1 || s < 0 || s > 1 || straight < .75f) continue;
            CanalArch n = {a + f * t, V3(e.dx, 0, e.dz), w / 2 / straight - .3f, e.half + .9f};
            n.m.y = 0;
            bool twin = false;  // two carriageways share one pair
            for (CanalArch &o : canalArches) {
                V3 to = n.m - o.m, l(o.along.z, 0, -o.along.x);
                if (len(to) > 20) continue;
                float far_ = to.x * l.x + to.z * l.z, lo = std::min(-o.side, far_ - n.side), hi = std::max(o.side, far_ + n.side);
                o.m = o.m + l * ((lo + hi) / 2);
                o.side = (hi - lo) / 2;
                twin = true;
                break;
            }
            if (!twin && L > 0) canalArches.push_back(n);
        }
    }
}
static void drawArch(const CanalArch &c) {
    V3 l(c.along.z, 0, -c.along.x);
    auto rise = [&](float t) { return ARCH_TOP * (1 - std::pow(std::fabs(t), 1.38f)); };
    material(MAT_CONCRETE);
    glColor3f(.80f, .79f, .76f);
    const int N = 12;
    for (int side = -1; side <= 1; side += 2) {
        V3 o = c.m + l * (side * c.side);
        for (int k = -1; k <= 1; k += 2)
            for (int i = 0; i < N; i++) {
                V3 p[8];
                for (int j = 0; j < 2; j++) {
                    float t = (i + j) / (float)N, e = .01f, thick = mix(1.0f, 2.1f, t);
                    V3 at = o + c.along * (k * t * c.reach) + V3(0, rise(t), 0);
                    float dy = (rise(t + e) - rise(std::max(0.f, t - e))) / ((t < e ? e + t : 2 * e) * c.reach), n = std::sqrt(1 + dy * dy);
                    V3 in = c.along * (k * dy / n) + V3(0, -1 / n, 0);
                    if (i + j == 0) in = V3(0, -1.5f, 0);
                    for (int q = 0; q < 4; q++) p[j * 4 + q] = at + in * (q & 1 ? thick : 0.f) + l * (q & 2 ? .45f : -.45f);
                }
                V3 mid = (p[0] + p[7]) * .5f;
                quadOut(p[0], p[4], p[6], p[2], mid);
                quadOut(p[1], p[5], p[7], p[3], mid);
                quadOut(p[0], p[4], p[5], p[1], mid);
                quadOut(p[2], p[6], p[7], p[3], mid);
            }
        float y = ARCH_TOP * .60f, t = std::pow(1 - .60f, 1 / 1.38f) * c.reach - .8f;
        slab(o - c.along * t, o + c.along * t, l, -.3f, .3f, y - .8f, y);
    }
}
static void drawFootbridge(const Footbridge &b) {
    for (int i = 0; i < 3; i++) {  // two flights of stairs and the span between them
        const Climb c = climbOf(b, i);
        V3 f = norm(V3(c.b.x - c.a.x, 0, c.b.z - c.a.z)), l(f.z, 0, -f.x);
        material(MAT_CONCRETE);
        glColor3f(.70f, .69f, .66f);
        if (i == 1)
            slab(c.a, c.b, l, -c.half, c.half, -.12f, 0);
        else {
            int n = 32;
            for (int k = 0; k < n; k++) {
                V3 p = mix(c.a, c.b, (float)k / n), q = mix(c.a, c.b, (k + 1.f) / n);
                p.y = q.y = std::max(p.y, q.y);
                slab(p, q, l, -c.half, c.half, -.19f, 0);
            }
        }
        material(MAT_RUST);
        glColor3f(.10f, .34f, .30f);
        for (int k = -1; k <= 1; k += 2) {
            slab(c.a, c.b, l, k * c.half - .07f, k * c.half + .07f, -.45f, .06f);
            slab(c.a, c.b, l, k * c.half - .04f, k * c.half + .04f, 1.08f, 1.16f);
            slab(c.a, c.b, l, k * c.half - .02f, k * c.half + .02f, .55f, .59f);
            float L = dist2d(c.a.x, c.a.z, c.b.x, c.b.z);
            int n = std::max(2, (int)(L / 2.2f));
            for (int j = 0; j <= n; j++) {
                V3 p = mix(c.a, c.b, clampf((float)j / n, 0, 1)) + l * (k * c.half);
                box(p.x - .04f, p.y, p.z - .04f, p.x + .04f, p.y + (i == 1 ? 2.6f : 1.12f), p.z + .04f);
            }
            if (i == 1) slab(c.a, c.b, l, k * c.half - .06f, k * c.half + .06f, 2.55f, 2.68f);
        }
        if (i == 1) {  // a sheet roof
            material(MAT_RUST);
            glColor3f(.60f, .64f, .66f);
            slab(c.a - f * .6f, c.b + f * .6f, l, -c.half - .35f, 0, 2.72f, 2.78f);
            slab(c.a - f * .6f, c.b + f * .6f, l, 0, c.half + .35f, 2.72f, 2.78f);
        }
    }
    material(MAT_CONCRETE);
    glColor3f(.72f, .71f, .68f);
    for (const V3 &p : footbridgeLegs(b)) cylinder(p.x, 0, p.z, .34f, .34f, p.y, 12);
}
// Tracks on the ground: a bed of stones, sleepers and two rails. Level where a street crosses.
static void drawTrack(V3 a, V3 b) {
    V3 f = norm(b - a), l(f.z, 0, -f.x);
    float L = dist2d(a.x, a.z, b.x, b.z);
    int n = std::max(1, (int)(L / 7 + .5f));
    for (int i = 0; i < n; i++) {
        V3 p = mix(a, b, (float)i / n), q = mix(a, b, (i + 1.f) / n), m = (p + q) * .5f;
        bool level = roadGap(p.x, p.z) < .6f || roadGap(m.x, m.z) < .6f || roadGap(q.x, q.z) < .6f;
        float y = level ? -.11f : .24f;
        if (!level) {
            material(MAT_DIRT);
            glColor3f(.60f, .56f, .52f);
            V3 up(0, .22f, 0);
            face4(p - l * 1.45f + up, q - l * 1.45f + up, q + l * 1.45f + up, p + l * 1.45f + up);
            for (int k = -1; k <= 1; k += 2) face4(p + l * (k * 1.45f) + up, q + l * (k * 1.45f) + up, q + l * (k * 1.95f), p + l * (k * 1.95f));
            material(MAT_CONCRETE);
            glColor3f(.62f, .60f, .56f);
            int m2 = std::max(1, (int)(L / n / .7f));
            for (int k = 0; k < m2; k++) {
                V3 s = mix(p, q, (k + .5f) / m2);
                slab(s - f * .12f, s + f * .12f, l, -1.2f, 1.2f, .20f, .28f);
            }
        }
        material(MAT_CHROME);
        glColor3f(.42f, .38f, .36f);
        for (int k = -1; k <= 1; k += 2) slab(p, q, l, k * .54f - .035f, k * .54f + .035f, y, y + .15f);
    }
}
static std::vector<std::vector<int>> cellDividers, cellRails, cellSupports, cellWalks;
static void drawDivider(const Divider &d) {
    V3 f = d.b - d.a;
    float L = len(f);
    if (L < .5f) return;
    f = f * (1 / L);
    V3 l = norm(V3(f.z, 0, -f.x));
    material(MAT_CONCRETE);
    if (d.deck && d.look) {  // concrete barriers, every other one striped
        for (float t = 0; t < L; t += .5f) {
            int k = (int)(t * 2);
            bool stripes = k / 5 % 2;
            if (!stripes)
                glColor3f(.66f, .66f, .63f);
            else if (k % 2)
                glColor3f(.88f, .72f, .10f);
            else
                glColor3f(.10f, .10f, .10f);
            V3 p = d.a + (d.b - d.a) * (t / L), q = d.a + (d.b - d.a) * (std::min(L, t + .5f) / L);
            slab(p, q, l, -.30f, .30f, 0, .28f);
            slab(p, q, l, -.14f, .14f, .28f, .95f);
        }
        return;
    }
    if (d.deck) {
        glColor3f(.78f, .77f, .73f);
        slab(d.a, d.b, l, -std::min(d.w, .3f), std::min(d.w, .3f), 0, .85f);
        return;
    }
    int n = std::max(1, (int)(L / 1.6f));
    for (int i = 0; i < n; i++) {  // the kerb is painted in black and yellow bands, in black and white on 300 Feet Road
        if (i % 2 && d.look)
            glColor3f(.88f, .88f, .85f);
        else if (i % 2)
            glColor3f(.86f, .66f, .08f);
        else
            glColor3f(.09f, .09f, .10f);
        slab(d.a + f * (L * i / n), d.a + f * (L * (i + 1) / n), l, -d.w, d.w, -.1f, .27f);
    }
    if (d.look == 2) {  // red paving between the main road and the lanes beside it, with a grey band
        material(MAT_PAVE);
        glColor3f(.64f, .33f, .29f);
        float w = std::max(.05f, d.w - .16f), g = d.w > .9f ? std::min(.35f, d.w * .2f) : 0;
        V3 u(0, .29f, 0);
        face4(d.a - l * w + u, d.b - l * w + u, d.b + l * w + u, d.a + l * w + u);
        u.y = .30f;
        glColor3f(.52f, .55f, .58f);
        if (g > 0) face4(d.a - l * g + u, d.b - l * g + u, d.b + l * g + u, d.a + l * g + u);
        return;
    }
    if (d.w > .55f) {  // planted
        material(MAT_GRASS);
        glColor3f(.52f, .58f, .40f);
        V3 u(0, .29f, 0);
        float w = d.w - .16f;
        face4(d.a - l * w + u, d.b - l * w + u, d.b + l * w + u, d.a + l * w + u);
        Rng g((unsigned)(int)(d.a.x * 7 + d.a.z * 13));
        g.next();
        for (float t = 1; t < L - 1; t += 1.7f) {
            float o = g.range(-.35f, .35f) * w, s = g.range(.28f, .5f), h = g.range(.35f, .9f);
            if (g.f() < .35f) continue;
            glColor3f(.30f + g.f() * .25f, .50f + g.f() * .2f, .25f);
            slab(d.a + f * (t - s), d.a + f * (t + s), l, o - s * .7f, o + s * .7f, .27f, .27f + h);
        }
    }
    if (d.w <= 1.2f && !d.look) {  // a steel fence keeps people from crossing
        material(MAT_RUST);
        float y = d.w > .55f ? .27f : .25f;
        glColor3f(.70f, .72f, .72f);
        for (int k = 0; k < 2; k++) slab(d.a, d.b, l, -.03f, .03f, y + .45f + k * .42f, y + .50f + k * .42f);
        for (float t = .3f; t < L; t += 1.9f) slab(d.a + f * t, d.a + f * (t + .07f), l, -.035f, .035f, y, y + .95f);
    }
}
// The metro line runs on a concrete girder above the streets.
struct RailPiece {
    V3 a, b, p;  // p: where its column stands
    bool column, inside;  // inside: carried by the truss of the bridge
    bool ground;
};
static std::vector<RailPiece> rails;
static void metroPiece(const RailPiece &r) {
    V3 f = norm(r.b - r.a), l(f.z, 0, -f.x), a = r.a - f * .1f, b = r.b + f * .1f;
    material(MAT_CONCRETE);
    glColor3f(.76f, .75f, .72f);
    slab(a, b, l, -2.7f, 2.7f, -.35f, 0);
    if (!r.inside) slab(a, b, l, -1.5f, 1.5f, -2.1f, -.35f);
    for (int k = -1; k <= 1 && !r.inside; k += 2) slab(a, b, l, k * 2.6f - .12f, k * 2.6f + .12f, 0, 1.1f);
    material(MAT_RUST);
    glColor3f(.35f, .33f, .32f);
    for (int k = -1; k <= 1; k += 2) slab(a, b, l, k * .72f - .05f, k * .72f + .05f, 0, .18f);
    if (!r.column) return;
    material(MAT_CONCRETE);
    glColor3f(.72f, .71f, .68f);
    cylinder(r.p.x, 0, r.p.z, 1.05f, 1.0f, r.a.y - 3.6f, 14);
    V3 t(r.p.x, r.a.y, r.p.z);
    slab(t - f * 1.2f, t + f * 1.2f, l, -2.6f, 2.6f, -3.7f, -2.1f);
}
// ---------- landmarks ----------
static void wallDisc(V3 m, V3 along, V3 out, float r, int n, float turn) {  // a flat opening in a wall: 3 corners, or round
    glNormal3f(out.x, 0, out.z);
    for (int i = 0; i < n; i++) {
        float a = i * 2 * PI / n + turn, b = (i + 1) * 2 * PI / n + turn;
        V3 p = m + along * (std::cos(a) * r) + V3(0, std::sin(a) * r, 0), q = m + along * (std::cos(b) * r) + V3(0, std::sin(b) * r, 0);
        glVertex3f(m.x, m.y, m.z);
        glVertex3f(m.x, m.y, m.z);
        glVertex3f(p.x, p.y, p.z);
        glVertex3f(q.x, q.y, q.z);
    }
}
static void parliamentWalls(const std::vector<V3> &ring, float y0, float y1, V3 mid) {  // bare concrete with marble bands and huge openings
    for (size_t i = 0; i < ring.size(); i++) {
        V3 a = ring[i], b = ring[(i + 1) % ring.size()], f = b - a;
        float L = len(f);
        if (L < .05f) continue;
        f = f * (1 / L);
        V3 o(f.z, 0, -f.x), up(0, 1, 0);
        material(MAT_CONCRETE);
        glColor3f(.66f, .65f, .62f);
        glNormal3f(o.x, 0, o.z);
        glVertex3f(a.x, y0, a.z);
        glVertex3f(b.x, y0, b.z);
        glVertex3f(b.x, y1, b.z);
        glVertex3f(a.x, y1, a.z);
        material(MAT_PLASTER);
        glColor3f(.95f, .94f, .90f);
        V3 e = o * .06f;
        for (float y = y0 + 3; y < y1 - .5f; y += 3) {
            glVertex3f(a.x + e.x, y, a.z + e.z);
            glVertex3f(b.x + e.x, y, b.z + e.z);
            glVertex3f(b.x + e.x, y + .22f, b.z + e.z);
            glVertex3f(a.x + e.x, y + .22f, a.z + e.z);
        }
        if (L < 11) continue;
        material(MAT_PLAIN);
        glColor3f(.05f, .055f, .06f);
        V3 m = (a + b) * .5f + o * .1f;
        float r = std::min(L * .34f, 7.f);
        bool round = i % 2;
        m.y = y0 + (y1 - y0) * (round ? .62f : .56f);
        wallDisc(m, f, o, r, round ? 24 : 3, round ? 0 : PI / 2);
        m.y = y0 + 3.4f;
        V3 w = f * std::min(L * .3f, 4.f);
        quadOut(m - w - up * 3.3f, m + w - up * 3.3f, m + w + up * 1.6f, m - w + up * 1.6f, m - o);
    }
    (void)mid;
}
static void drawLandmark(const Landmark &m) {
    V3 c(m.x, 0, m.z), f = fwdOf(m.yaw), l = rightOf(m.yaw);
    glBegin(GL_QUADS);
    if (m.kind == 1) {
        parliamentWalls(m.ring, 0, m.h, c);
        std::vector<V3> hall;
        for (int i = 0; i < 16; i++) hall.push_back(c + V3(std::cos(i * PI / 8) * 31, 0, std::sin(i * PI / 8) * 31));
        parliamentWalls(hall, m.h, 47, c);
        material(MAT_CONCRETE);
        glColor3f(.70f, .69f, .66f);
        glNormal3f(0, 1, 0);
        for (size_t i = 0; i + 2 < m.top.size(); i += 3)
            for (int k = 0; k < 4; k++) glVertex3f(m.top[i + std::min(k, 2)].x, m.h, m.top[i + std::min(k, 2)].z);
        cylinder(c.x, 44, c.z, 31, 24, 5, 16);
    }
    if (m.kind == 2) {  // five white frames; the tallest, in the middle, bows its head in front of a red sun
        static const float AT[] = {0, -6.6f, 6.6f, -12.2f, 12.2f}, H[] = {1, .72f, .72f, .52f, .52f}, W[] = {2.7f, 2.1f, 2.1f, 1.7f, 1.7f};
        material(MAT_PAVE);
        glColor3f(.62f, .30f, .25f);
        for (int k = 0; k < 3; k++) slab(c - f * (4.f + 1.2f * (2 - k)), c + f * (9.f + 1.2f * (2 - k)), l, -18.f - 1.2f * (2 - k), 18.f + 1.2f * (2 - k), 0, .35f * (k + 1));
        for (int i = 0; i < 5; i++) {
            float h = m.h * H[i] * .76f, bow = m.h * H[i] * .24f;
            V3 b = c + l * AT[i] + V3(0, 1.05f, 0), t = b + V3(0, h, 0), n = t + f * (bow * .8f) + V3(0, bow * .6f, 0);
            material(MAT_PLASTER);
            glColor3f(.97f, .97f, .95f);
            int legs = i ? 2 : 3;
            for (int k = 0; k < legs; k++) {
                float s = -W[i] + 2 * W[i] * k / (legs - 1);
                slab(b - f * .3f, b + f * .3f, l, s - .3f, s + .3f, 0, h);
                slab(t - f * .3f, n, l, s - .3f, s + .3f, -.3f, .3f);
            }
            slab(n - f * .3f, n + f * .3f, l, -W[i] - .3f, W[i] + .3f, -.3f, .3f);
            material(MAT_CHROME);
            glColor3f(.55f, .56f, .58f);
            for (float s = -W[i] + .55f; s < W[i] - .3f; s += .45f) slab(b - f * .04f, b + f * .04f, l, s - .03f, s + .03f, 0, h);
            for (float y = 2; y < h; y += 2.2f) slab(b - f * .05f, b + f * .05f, l, -W[i], W[i], y, y + .07f);
        }
        material(MAT_CLEANPAINT);
        glColor3f(.78f, .06f, .07f);
        V3 s = c - f * 1.6f + V3(0, 7.6f, 0);
        wallDisc(s, l, f, 4.2f, 32, 0);
        wallDisc(s - f * .1f, l, f * -1, 4.2f, 32, 0);
        material(MAT_CONCRETE);
        glColor3f(.7f, .7f, .7f);
        slab(c - f * 1.9f, c - f * 1.7f, l, -.2f, .2f, 1, 7);
    }
    if (m.kind == 3) {  // a long broken wall of brick with one square window, a black column and a pool in front
        const V3 p[4] = {c - l * 56 + f * 13, c - l * 19, c + l * 19, c + l * 56 + f * 13};
        material(MAT_BRICK);
        glColor3f(.62f, .46f, .38f);
        for (int k = 0; k < 3; k++) {
            V3 d = norm(p[k + 1] - p[k]), o(d.z, 0, -d.x);
            float L = len(p[k + 1] - p[k]);
            if (k == 1) {
                slab(p[1], p[2], o, -.5f, .5f, 0, m.h);
                continue;
            }
            bool left = k == 0;  // the outer ends are broken off in steps
            auto part = [&](float t0, float t1, float y0, float y1) {  // measured from the inner end
                V3 a = left ? p[1] - d * t0 : p[2] + d * t0, b = left ? p[1] - d * t1 : p[2] + d * t1;
                slab(a, b, o, -.5f, .5f, y0, y1);
            };
            if (left) {
                part(0, 13, 0, m.h);
                part(13, 19.1f, 0, 7);
                part(13, 19.1f, 13.1f, m.h);
                part(19.1f, L * .72f, 0, m.h);
            } else
                part(0, L * .72f, 0, m.h);
            for (int s = 0; s < 7; s++) part(L * (.72f + .04f * s), L * (.76f + .04f * s), 0, m.h * (.93f - .125f * s - (s % 2) * .04f));
        }
        material(MAT_CLEANPAINT);
        glColor3f(.03f, .03f, .035f);
        V3 q = c + f * 14 - l * 7;
        slab(q - f * .7f, q + f * .7f, l, -.7f, .7f, 0, 11);
        material(MAT_CONCRETE);
        glColor3f(.66f, .62f, .58f);
        slab(c + f * 6, c + f * 6.4f, l, -22, 22, 0, .5f);
        slab(c + f * 23.6f, c + f * 24, l, -22, 22, 0, .5f);
        slab(c + f * 6, c + f * 24, l, -22, -21.6f, 0, .5f);
        slab(c + f * 6, c + f * 24, l, 21.6f, 22, 0, .5f);
        material(MAT_CLEANPAINT);
        glColor3f(.05f, .13f, .15f);
        slab(c + f * 6.4f, c + f * 23.6f, l, -21.6f, 21.6f, 0, .3f);
    }
    if (m.kind == 6) {  // a toll plaza: a long roof, and a booth on an island between every two lanes
        float y = cityHeight(m.x, m.z, 3);
        V3 a = m.ring[0], b = m.ring.back();
        c.y = a.y = b.y = y;
        V3 s = norm(b - a);
        material(MAT_CLEANPAINT);
        glColor3f(.86f, .87f, .88f);
        slab(a - s * 3, b + s * 3, f, -8, 8, m.h - 1.5f, m.h - .1f);
        glColor3f(.05f, .32f, .22f);
        for (int k = -1; k <= 1; k += 2) slab(a - s * 3.1f, b + s * 3.1f, f, k * 8.05f - .1f, k * 8.05f + .1f, m.h - 1.7f, m.h + .5f);
        for (V3 p : m.ring) {
            p.y = y;
            material(MAT_CONCRETE);
            glColor3f(.80f, .66f, .12f);
            slab(p - f * 9, p + f * 9, s, -.35f, .35f, 0, .24f);
            glColor3f(.72f, .72f, .70f);
            for (int k = -1; k <= 1; k += 2) slab(p + f * (k * 5.f - .2f), p + f * (k * 5.f + .2f), s, -.2f, .2f, .2f, m.h - 1.4f);
            material(MAT_CLEANPAINT);
            glColor3f(.90f, .90f, .88f);
            slab(p - f * 1.3f, p + f * 1.3f, s, -.55f, .55f, .2f, 1.2f);
            slab(p - f * 1.4f, p + f * 1.4f, s, -.6f, .6f, 2.3f, 2.6f);
            material(MAT_GLASS);
            glColor3f(.12f, .20f, .22f);
            slab(p - f * 1.25f, p + f * 1.25f, s, -.5f, .5f, 1.2f, 2.3f);
        }
    }
    if (m.kind == 4) {
        material(MAT_BRICK);
        glColor3f(.46f, .38f, .34f);
        glNormal3f(0, 1, 0);
        for (size_t i = 0; i + 2 < m.top.size(); i += 3)
            for (int k = 0; k < 4; k++) glVertex3f(m.top[i + std::min(k, 2)].x, .04f, m.top[i + std::min(k, 2)].z);
    }
    glEnd();
}
// The Padma Bridge: 41 steel trusses of 150 m that carry the road on top and the railway inside. All of them are
// alike, so one is drawn again and again. It lies along z with the road surface at height 0.
static GLuint spanList[2], pierList[2];
static const float SPAN = 150;
static void drawSpan() {
    auto P = [](float x, float y, float z) { return V3(x, y, z); };
    V3 l(1, 0, 0);
    glBegin(GL_QUADS);
    material(MAT_CONCRETE);
    glColor3f(.74f, .73f, .70f);
    slab(P(0, 0, 0), P(0, 0, SPAN), l, -11, 11, -.42f, -.13f);
    glColor3f(.80f, .79f, .76f);
    for (int k = -1; k <= 1; k += 2) slab(P(k * 10.7f, 0, 0), P(k * 10.7f, 0, SPAN), l, -.3f, .3f, -.13f, .5f);
    material(MAT_CLEANPAINT);
    glColor3f(.50f, .53f, .55f);
    const float X = 6.2f, T = -2.05f, B = -12.9f, W = SPAN / 8;
    for (int k = -1; k <= 1; k += 2) {
        float x = k * X;
        slab(P(x, T, 0), P(x, T, SPAN), l, -.55f, .55f, -.6f, .6f);   // the top chord
        slab(P(x, B, 0), P(x, B, SPAN), l, -.6f, .6f, -.7f, .7f);     // the bottom chord
        slab(P(x, -.8f, 0), P(x, -.8f, SPAN), l, -.35f, .35f, -.7f, .4f);
        for (int i = 0; i < 8; i++) {  // the W of the truss
            slab(P(x, B, i * W), P(x, T, (i + .5f) * W), l, -.42f, .42f, -.62f, .62f);
            slab(P(x, T, (i + .5f) * W), P(x, B, (i + 1) * W), l, -.42f, .42f, -.62f, .62f);
        }
    }
    glColor3f(.46f, .49f, .51f);
    for (int i = 0; i <= 8; i++) {  // cross beams below the railway, and the ribs that hold the edges of the road
        float z = std::min(std::max(i * W, .4f), SPAN - .4f);
        slab(P(-X, B, z), P(X, B, z), V3(0, 0, 1), -.4f, .4f, -.55f, .35f);
        if (i == 8) break;
        z = (i + .5f) * W;
        slab(P(-X, T, z), P(X, T, z), V3(0, 0, 1), -.35f, .35f, -.4f, .5f);
        for (int k = -1; k <= 1; k += 2) slab(P(k * X, T, z), P(k * 10.8f, -.75f, z), V3(0, 0, 1), -.2f, .2f, -.35f, .35f);
    }
    glEnd();
}
static void drawPier(float road) {  // from the river to the underside of the truss, the road at height 0
    glBegin(GL_QUADS);
    material(MAT_CONCRETE);
    glColor3f(.70f, .69f, .66f);
    V3 l(1, 0, 0), o(0, -road, 0);
    for (int i = 0; i < 6; i++) {  // six steel piles, raking outwards
        float a = (i + .5f) * PI / 3;
        cylinder(std::cos(a) * 6.8f, -road - 1, std::sin(a) * 6.8f, 1.6f, 1.5f, 3.4f, 12);
    }
    cylinder(0, -road + 2.2f, 0, 9.6f, 9.6f, 3.6f, 6);
    glEnd();
    glBegin(GL_QUADS);
    float top = road - 13.62f;
    glNormal3f(0, 1, 0);
    slab(o - V3(0, 0, 7), o + V3(0, 0, 7), l, -7, 7, 5.6f, 5.85f);
    slab(o - V3(0, 0, 2.4f), o + V3(0, 0, 2.4f), l, -5.2f, 5.2f, 5.8f, top - 4.2f);
    for (int k = 0; k < 5; k++) {  // the head widens towards the bearings
        float w = 5.2f + k * .72f, y = top - 4.2f + k * .72f;
        slab(o - V3(0, 0, 2.4f + k * .14f), o + V3(0, 0, 2.4f + k * .14f), l, -w, w, y, y + .73f);
    }
    material(MAT_RUST);
    glColor3f(.32f, .33f, .34f);
    for (int k = -1; k <= 1; k += 2) slab(o + V3(k * 6.2f, 0, -1), o + V3(k * 6.2f, 0, 1), l, -.9f, .9f, top - .6f, top);
    glEnd();
}
static void drawPadma(const Landmark &m, const View &v) {
    int k = modern ? 1 : 0;
    if (!spanList[k]) {
        spanList[k] = glGenLists(1);
        glNewList(spanList[k], GL_COMPILE);
        drawSpan();
        glEndList();
        pierList[k] = glGenLists(1);
        glNewList(pierList[k], GL_COMPILE);
        drawPier(m.h);
        glEndList();
    }
    for (size_t i = 0; i < m.ring.size(); i++) {
        bool last = i + 1 == m.ring.size();
        V3 a = m.ring[i], b = last ? a : m.ring[i + 1], f = last ? a - m.ring[i - 1] : b - a, c = (a + b) * .5f;
        if (!visible(v, c.x, c.z, 90)) continue;
        glPushMatrix();
        glTranslatef(a.x, m.h, a.z);
        glRotatef(deg(std::atan2(f.x, f.z)), 0, 1, 0);
        glCallList(pierList[k]);
        if (!last) glCallList(spanList[k]);
        glPopMatrix();
    }
}
static void landmarkSolids() {
    for (const Landmark &m : landmarks) {
        for (const V3 &p : m.ring) {
            if (m.kind == 5) addSolid(p.x - 8, p.z - 8, p.x + 8, p.z + 8, 18, false);
            if (m.kind == 6) addSolid(p.x - .3f, p.z - 9, p.x + .3f, p.z + 9, 4.5f, false, std::cos(m.yaw), -std::sin(m.yaw));
        }
        V3 f = fwdOf(m.yaw), l = rightOf(m.yaw);
        if (m.kind == 6) {
            float y = cityHeight(m.x, m.z, 3) + m.h - .8f;
            for (int k = -1; k <= 1; k += 2) {
                Sign q = {m.x + f.x * 8.3f * k, y, m.z + f.z * 8.3f * k, m.yaw + (k > 0 ? 0 : PI), 1.5f, "TOLL PLAZA", V3(1, 1, .95f), V3(.03f, .30f, .20f), 0};
                cells[cellOf(q.x, q.z)].signs.push_back(q);
            }
        }
        for (const Box3 &b : m.walls) addSolid(b.x0, b.z0, b.x1, b.z1, b.y1, true, b.cs, b.sn);
        if (m.kind == 2) addSolid(m.x - 14, m.z - 1, m.x + 14, m.z + 1, 12, false, l.x, l.z);
        if (m.kind == 3)
            for (int k = -1; k <= 1; k++) {
                V3 a = V3(m.x, 0, m.z) + l * (k * 37.5f) + f * (k ? 6.5f : 0), d = norm(l * 37.f + f * (13.f * k));
                addSolid(a.x - 19, a.z - .6f, a.x + 19, a.z + .6f, m.h, false, d.x, d.z);
            }
    }
}
static GLuint markList[2];
static int markCount;
static void extraList(int ci) {
    Cell &c = cells[ci];
    c.extra[modern] = glGenLists(1);
    glNewList(c.extra[modern], GL_COMPILE);
    glBegin(GL_QUADS);
    for (const Strip &s : strips[ci]) {
        const RoadEdge &e = roads[s.e];
        V3 a = wayPoint(s.e * 2, s.t0, 0), b = wayPoint(s.e * 2, s.t1, 0), l(e.dz, 0, -e.dx);
        if (e.deck == 3) {
            material(MAT_ROADPAINT);
            glColor3f(.90f, .90f, .86f);
            deckPaint(e, s, a, b, l);
            continue;
        }
        if (e.deck) {
            asphalt();
            V3 ahead = norm(b - a) * .3f;
            if (waitFor == 0) face4(a - ahead - l * e.half + V3(0, .02f, 0), b + ahead - l * e.half + V3(0, .02f, 0), b + ahead + l * e.half + V3(0, .02f, 0), a - ahead + l * e.half + V3(0, .02f, 0));
            waitFor = -1;
            slab(a - ahead, b + ahead, l, -e.half, e.half, -.12f, modern ? .02f : 0);
            material(MAT_CONCRETE);
            glColor3f(.74f, .73f, .70f);
            float low = std::min(a.y, b.y);
            V3 mid = (a + b) * .5f;
            bool over = overCut(a.x, a.z) || overCut(mid.x, mid.z) || overCut(b.x, b.z);
            slab(a, b, l, -e.half, e.half, low > 2 ? -1.3f : over ? -1.05f : -std::max(.13f, low), -.12f);
            for (int k = -1; k <= 1; k += 2) {
                V3 m = (a + b) * .5f + l * (k * (e.half + .1f));
                if (((a.y + b.y) * .5f < .6f && !overCut(m.x, m.z)) || joins(m.x, m.z, m.y, s.e) || (m.y > 5 && terminalDeck(m.x, m.z))) continue;
                glColor3f(.82f, .80f, .76f);
                slab(a, b, l, k * (e.half - .1f) - .14f, k * (e.half - .1f) + .14f, 0, .95f);
            }
            material(MAT_ROADPAINT);
            glColor3f(.95f, .95f, .9f);
            if (e.oneway && lanesOf(e) > 1)
                deckPaint(e, s, a, b, l);
            else if (e.half > 3.2f && ((int)(s.t0 / 10) + s.e) % 2 == 0) slab(a, a + (b - a) * .4f, l, -.07f, .07f, .021f, .03f);
            continue;
        }
        if (e.bank) bankPiece(e, s);
        waitFor = -1;
        if (e.rank > 2 || e.len < 16 || e.bank) continue;
        // power poles with their famous tangle of cables
        V3 p, q;
        float side = s.e % 2 ? 1.f : -1.f;
        if (!findPole(s, false, side, p) || !findPole(s, true, side, q)) continue;
        material(MAT_CONCRETE);
        glColor3f(.62f, .60f, .57f);
        if (s.t0 < 1 || s.t1 - s.t0 > 24) box(p.x - .11f, 0, p.z - .11f, p.x + .11f, 7.6f, p.z + .11f);
        if (s.t1 > e.len - 1) box(q.x - .11f, 0, q.z - .11f, q.x + .11f, 7.6f, q.z + .11f);
        material(MAT_PLAIN);
        glColor3f(.04f, .04f, .04f);
        for (int w = 0; w < 5; w++) {
            float y = 7.3f - w * .28f, sag = .25f + w * .13f, o = (w % 2 ? .12f : -.1f);
            V3 last = p + V3(o, y, 0);
            for (int i = 1; i <= 5; i++) {
                float t = i / 5.f;
                V3 m = mix(p, q, t) + V3(o, y - sag * 4 * t * (1 - t), 0);
                glNormal3f(0, 1, 0);
                glVertex3f(last.x, last.y, last.z);
                glVertex3f(m.x, m.y, m.z);
                glVertex3f(m.x, m.y + .035f, m.z);
                glVertex3f(last.x, last.y + .035f, last.z);
                last = m;
            }
        }
    }
    if (!cellFills[ci].empty()) {
        if (rural(c.z)) {
            waitFor = modern ? -1 : 2;
            material(MAT_GRASS);
            glColor3f(.60f, .60f, .42f);
        } else
            shoulderLook(false, false);
        glNormal3f(0, 1, 0);
        for (int i : cellFills[ci]) {
            const Fill &t = fills[i];
            face4(t.p[0], t.p[1], t.p[2], t.p[2]);
        }
    }
    for (int i : cellNodes[ci]) bankNode(nodes[i]);
    waitFor = -1;
    for (int i : cellDividers[ci]) drawDivider(dividers[i]);
    for (int i : cellRails[ci])
        if (rails[i].ground)
            drawTrack(rails[i].a, rails[i].b);
        else
            metroPiece(rails[i]);
    for (int i : cellWalks[ci]) drawFootbridge(footbridges[i]);
    for (int i : cellArches[ci]) drawArch(canalArches[i]);
    material(MAT_CONCRETE);
    for (int i : cellSupports[ci]) {
        const Support &p = supports[i];
        glColor3f(.72f, .71f, .68f);
        V3 m(p.x, p.top, p.z), l(p.dx, 0, p.dz), f(p.dz, 0, -p.dx);
        if (!p.wide) {
            cylinder(p.x, 0, p.z, 1.05f, .95f, p.top - 1.9f, 14);
            slab(m - f * 1.7f, m + f * 1.7f, l, -1.7f, 1.7f, -1.95f, -1.2f);
            continue;
        }
        for (int k = 0; k < 2; k++) cylinder(p.x + l.x * p.leg[k], 0, p.z + l.z * p.leg[k], .62f, .58f, p.top - 2.2f, 12);
        slab(m - f * .8f, m + f * .8f, l, p.leg[0] - .9f, p.leg[1] + .9f, -2.25f, -1.25f);
    }
    glEnd();
    drawWaiting();
    for (int id : c.towers) {  // mosques get a dome and a minaret
        const Tower &t = towers[id];
        if (t.kind != 3 || t.hx < 4 || t.hz < 3) continue;
        float r = std::min(t.hz, 7.f) * .62f;
        V3 m = onTower(t, t.hx - .8f, t.hz - .8f);
        glPushMatrix();
        glTranslatef(t.x, t.h, t.z);
        glScalef(r, r, r);
        glColor3f(.16f, .50f, .34f);
        glCallList(domeList);
        glPopMatrix();
        material(MAT_PLASTER);
        glBegin(GL_QUADS);
        glColor3f(.95f, .95f, .91f);
        cylinder(m.x, 0, m.z, 1.0f, .8f, 19, 12);
        cylinder(m.x, 14, m.z, 1.5f, 1.5f, .4f, 12);
        glColor3f(.16f, .50f, .34f);
        cylinder(m.x, 19, m.z, 1.1f, .05f, 3, 12);
        glEnd();
    }
    glEndList();
}
static void placeSign(V3 at, const char *text, V3 c, V3 back) {  // a board on two posts beside a job location
    int e = nearRoad(at.x, at.z, 0, 0, 0, 1, true);
    if (e < 0) return;
    const RoadEdge &r = roads[e];
    float s = (at.x - nodes[r.a].x) * r.dz - (at.z - nodes[r.a].z) * r.dx, k = s > 0 ? 1.f : -1.f;
    V3 p = at + V3(r.dz, 0, -r.dx) * (k * 2.6f), in = V3(-r.dz, 0, r.dx) * k;
    Sign q = {p.x, 4.4f, p.z, std::atan2(in.x, in.z), 1.05f, text, c, back, 0};
    cells[cellOf(p.x, p.z)].signs.push_back(q);
}
void cityBuildView() {
    nx = (int)((mapX1 - mapX0) / CS) + 1;
    nz = (int)((mapZ1 - mapZ0) / CS) + 1;
    cells.assign(nx * nz, Cell());
    strips.assign(nx * nz, std::vector<Strip>());
    cellNodes.assign(nx * nz, std::vector<int>());
    if (!domeList) {
        domeList = glGenLists(1);
        glNewList(domeList, GL_COMPILE);
        material(MAT_PLASTER);
        static const float R[] = {.92f, 1.04f, 1.06f, .98f, .80f, .52f, .24f, .06f, .05f, 0},
                           Y[] = {0, .20f, .42f, .66f, .90f, 1.10f, 1.24f, 1.34f, 1.75f, 1.8f};
        glBegin(GL_QUADS);
        for (int j = 0; j < 9; j++)
            for (int i = 0; i < 20; i++)
                for (int k = 0; k < 4; k++) {
                    int jj = j + (k == 1 || k == 2);
                    float a = (i + (k > 1)) * PI / 10, sl = jj ? (R[jj - 1] - R[jj]) / (Y[jj] - Y[jj - 1]) : 0;
                    V3 n = norm(V3(std::cos(a), sl, std::sin(a)));
                    glNormal3f(n.x, n.y, n.z);
                    glVertex3f(std::cos(a) * R[jj], Y[jj], std::sin(a) * R[jj]);
                }
        glEnd();
        glEndList();
    }
    for (int j = 0; j < nz; j++)
        for (int i = 0; i < nx; i++) {
            Cell &c = cells[j * nx + i];
            c.x = mapX0 + (i + .5f) * CS;
            c.z = mapZ0 + (j + .5f) * CS;
            c.r = CS * .71f + 22;
            c.batch = -1;
            c.open = 0;
            c.detailed = false;
            c.hole = c.pit[0] = c.pit[1] = 0;
            c.ground[0] = c.ground[1] = c.extra[0] = c.extra[1] = c.wall = c.glow = 0;
        }
    for (size_t i = 0; i < towers.size(); i++) {
        Cell &c = cells[cellOf(towers[i].x, towers[i].z)];
        c.towers.push_back((int)i);
        c.r = std::max(c.r, CS * .71f + towers[i].hx);
        addSigns((int)i, c);
    }
    for (const std::pair<int, std::string> &n : towerNames)
        if (n.first >= 0 && n.first < (int)towers.size()) {  // the real name of the building
            const Tower &t = towers[n.first];
            bool xf = t.face < 2;
            float sg = t.face & 1 ? -1.f : 1.f, wide = 2 * (xf ? t.hz : t.hx), off = (xf ? t.hx : t.hz) + .5f;
            V3 out = xf ? V3(t.cs * sg, 0, t.sn * sg) : V3(-t.sn * sg, 0, t.cs * sg), p = xf ? onTower(t, sg * off, 0) : onTower(t, 0, sg * off);
            if (t.gap > 45 || wide < 3) continue;
            Sign q = {p.x, clampf(t.h - 1.6f, 2.4f, 7.2f), p.z, std::atan2(out.x, out.z), 1.05f, n.second.c_str(), V3(1, .97f, .88f),
                      t.kind == 3 ? V3(.02f, .30f, .16f) : t.kind == 4 ? V3(.05f, .14f, .36f) : V3(.30f, .05f, .06f),
                      std::min(wide * .92f, 1.5f + .72f * n.second.size())};
            cells[cellOf(p.x, p.z)].signs.push_back(q);
        }
    for (int k = 0; k < 2; k++) {
        const std::vector<float> &v = k ? lakes : greens;
        for (size_t i = 0; i + 5 < v.size(); i += 6) {
            Cell &c = cells[cellOf((v[i] + v[i + 2] + v[i + 4]) / 3, (v[i + 1] + v[i + 3] + v[i + 5]) / 3)];
            (k ? c.water : c.grass).push_back((int)i);
            for (int e = 0; e < 6; e += 2) c.r = std::max(c.r, dist2d(c.x, c.z, v[i + e], v[i + e + 1]));
        }
    }
    for (size_t i = 0; i < cuts.size(); i++) cells[cellOf((cuts[i].l0.x + cuts[i].r1.x) / 2, (cuts[i].l0.z + cuts[i].r1.z) / 2)].cuts.push_back((int)i);
    for (size_t i = 0; i < paving.size(); i++) {
        const float *v = paving[i].v;
        Cell &c = cells[cellOf((v[0] + v[2] + v[4]) / 3, (v[1] + v[3] + v[5]) / 3)];
        c.paving.push_back((int)i);
        for (int e = 0; e < 6; e += 2) c.r = std::max(c.r, dist2d(c.x, c.z, v[e], v[e + 1]));
    }
    cellWalks.assign(cells.size(), std::vector<int>());
    for (size_t i = 0; i < footbridges.size(); i++) {
        const Footbridge &b = footbridges[i];
        int n = cellOf((b.a.x + b.b.x) / 2, (b.a.z + b.b.z) / 2);
        cellWalks[n].push_back((int)i);
        cells[n].r = std::max(cells[n].r, CS * .71f + dist2d(b.a.x, b.a.z, b.b.x, b.b.z) / 2 + 12);
        for (const V3 &p : footbridgeLegs(b)) addSolid(p.x - .35f, p.z - .35f, p.x + .35f, p.z + .35f, p.y, false);
    }
    findArches();
    cellArches.assign(cells.size(), std::vector<int>());
    for (size_t i = 0; i < canalArches.size(); i++) {
        CanalArch &a = canalArches[i];
        V3 l(a.along.z, 0, -a.along.x), feet[4];
        for (int k = 0; k < 9; k++) {  // far enough apart to stand clear of the streets that meet at the bridge
            bool clear = true;
            for (int j = 0; j < 4; j++) {
                feet[j] = a.m + a.along * (j & 1 ? a.reach : -a.reach) + l * (j & 2 ? a.side : -a.side);
                clear = clear && roadGap(feet[j].x, feet[j].z, 4) > .7f;
            }
            if (clear) break;
            a.side += .5f;
        }
        for (const V3 &f : feet)
            if (roadGap(f.x, f.z, 4) > .7f) addSolid(f.x - 1.1f, f.z - .5f, f.x + 1.1f, f.z + .5f, 2.5f, false, a.along.x, a.along.z);
        int n = cellOf(a.m.x, a.m.z);
        cellArches[n].push_back((int)i);
        cells[n].r = std::max(cells[n].r, CS * .71f + a.reach + 4);
    }
    std::vector<Inst> base, none;
    for (Cell &c : cells) {
        if (c.towers.empty()) continue;
        base.clear();
        for (int id : c.towers) buildBase(id, base);
        c.batch = addBatch(base, none, c.x, c.z, c.r);
    }
    posts.clear();
    supports.clear();
    cellSupports.assign(cells.size(), std::vector<int>());
    Rng g(4242);
    static const int KINDS[] = {C_COMPACT, C_SEDAN, C_SEDAN, C_WAGON, C_VAN, C_SUV, C_CNG, C_RICKSHAW, C_RICKSHAW, C_BIKE, C_BIKE, C_BIKE, C_RBIKE};
    for (size_t i = 0; i < roads.size(); i++) {
        const RoadEdge &e = roads[i];
        int n = std::max(1, (int)std::ceil(e.len / 34));
        for (int k = 0; k < n; k++) {
            Strip s = {(int)i, e.len * k / n, e.len * (k + 1) / n};
            V3 m = wayPoint((int)i * 2, (s.t0 + s.t1) / 2, 0);
            strips[cellOf(m.x, m.z)].push_back(s);
            if (e.deck && e.rank > 5 && m.y > 6 && i % 3 == 0 && streetNames[e.name] == "Padma Bridge") {  // lamps along both edges
                V3 p = m + V3(e.dz, 0, -e.dx) * ((e.half - .1f) * cityHand);
                Prop q = {p.x, p.z, std::atan2(-e.dz * cityHand, e.dx * cityHand), 1, 0, 0, 0, m.y};
                lamps.push_back(q);
            }
            if (e.deck) continue;
            float side = (k + (int)i) % 2 ? 1.f : -1.f;
            V3 l = V3(e.dz, 0, -e.dx);
            if (e.rank >= 2 && !onHundred((int)i)) {  // street lamps, those of 300 Feet Road come later
                V3 p = m + l * (side * (e.half + .7f));
                if (freeSpot(p.x, p.z, .5f, 9)) {
                    Prop q = {p.x, p.z, std::atan2(-l.x * side, -l.z * side), 1, 0, 0, 0};
                    lamps.push_back(q);
                }
            }
            if (e.rank >= 2 || g.f() < .12f)
                for (int h = 0; h < 2; h++) {  // street trees
                    V3 p = wayPoint((int)i * 2, s.t0 + (s.t1 - s.t0) * (h ? .8f : .25f), (h ? 1 : -1) * (e.half + 1.5f));
                    if (g.f() > .5f || !freeSpot(p.x, p.z, 1.1f, 99) || insideBuilding(p.x + 1, 1, p.z) ||
                        insideBuilding(p.x - 1, 1, p.z))
                        continue;
                    Prop q = {p.x, p.z, g.f() * 6, g.range(.7f, 1.1f), g.f() < .1f ? 2 : g.i(2), 0, 0};
                    trees.push_back(q);
                }
            if (e.half >= 3.5f && e.rank < 4 && e.len > 20 && nodes[e.a].core && nodes[e.b].core && g.f() < .22f) {  // parked
                int d = (int)i * 2 + (e.oneway ? 0 : g.i(2));
                Way w = wayOf(d);
                float t = (s.t0 + s.t1) / 2;
                if (t < 9 || t > e.len - 9) continue;
                V3 p = wayPoint(d, t, (e.half + .7f) * cityHand);
                if (insideBuilding(p.x, 1, p.z) || dist2d(p.x, p.z, DEPOT.x, DEPOT.z) < 14 ||
                    dist2d(p.x, p.z, GARAGE.x, GARAGE.z) < 14 || dist2d(p.x, p.z, STATION.x, STATION.z) < 12 ||
                    dist2d(p.x, p.z, CLINIC.x, CLINIC.z) < 12)
                    continue;
                Spot sp = {p.x, p.z, std::atan2(w.dx, w.dz), KINDS[g.i(13)], -1};
                if (isBike(sp.type)) {  // a row of them, noses to the road
                    sp.yaw += .95f * cityHand;
                    for (int q = 0; q < 2; q++) {
                        Spot more = sp;
                        more.x += w.dx * (q + 1) * 1.15f;
                        more.z += w.dz * (q + 1) * 1.15f;
                        more.type = g.f() < .75f ? C_BIKE : C_RBIKE;
                        spots.push_back(more);
                    }
                }
                spots.push_back(sp);
            }
        }
        for (int r = 0; r < 2; r++) {
            Way w = wayOf((int)i * 2 + r);
            if (nodes[w.to].signal >= 0 && !e.deck && !w.wrong && e.rank > 1 && nodes[w.from].signal != nodes[w.to].signal) {
                Post p;
                if (findPost((int)i * 2 + r, p)) posts.push_back(p);
            }
        }
    }
    for (size_t i = 0; i < nodes.size(); i++) cellNodes[cellOf(nodes[i].x, nodes[i].z)].push_back((int)i);
    for (size_t i = 0; i + 5 < greens.size() && trees.size() < 14000; i += 6) {  // parks
        const float *t = &greens[i];
        float area = std::fabs((t[2] - t[0]) * (t[5] - t[1]) - (t[3] - t[1]) * (t[4] - t[0])) / 2;
        for (float k = g.f(); k < area / 230; k++) {
            float a = g.f(), b = g.f();
            if (a + b > 1) {
                a = 1 - a;
                b = 1 - b;
            }
            float x = t[0] + (t[2] - t[0]) * a + (t[4] - t[0]) * b, z = t[1] + (t[3] - t[1]) * a + (t[5] - t[1]) * b;
            if (!freeSpot(x, z, 2.5f, 99)) continue;
            Prop q = {x, z, g.f() * 6, g.range(.8f, 1.5f), g.f() < .15f ? 2 : g.i(2), 0, 0};
            trees.push_back(q);
        }
    }
    for (size_t i = 0; i + 1 < realTrees.size(); i += 2) {
        float x = realTrees[i], z = realTrees[i + 1];
        if (!freeSpot(x, z, .5f, 99)) continue;
        Prop q = {x, z, g.f() * 6, g.range(.8f, 1.3f), g.f() < .1f ? 2 : g.i(2), 0, 0};
        trees.push_back(q);
    }
    for (Prop &t : trees) t.y = cityHeight(t.x, t.z, 0);
    for (Prop &l : lamps)
        if (l.y < 1) l.y = cityHeight(l.x, l.z, 0);
    std::vector<Divider> pieces;  // a divider is only as wide as the lanes beside it leave room for
    for (const Divider &d : dividers) {
        V3 f = d.b - d.a;
        int n = std::max(1, (int)(len(f) / 9 + .5f));
        for (int i = 0; i < n; i++) {
            Divider q = d;
            q.a = d.a + f * ((float)i / n);
            q.b = d.a + f * ((i + 1.f) / n);
            for (int k = 0; k < 4 && !d.deck; k++) {
                V3 p = mix(q.a, q.b, k / 3.f);
                q.w = std::min(q.w, roadGap(p.x, p.z, cityHeight(p.x, p.z, 0) + 2.2f) - .05f);  // the foot of a ramp counts too
            }
            if (q.w < .15f) continue;
            V3 m = (q.a + q.b) * .5f, l = norm(V3(f.z, 0, -f.x)) * (q.w + 2.5f);
            int left = nearRoad(m.x + l.x, m.z + l.z, m.y), right = nearRoad(m.x - l.x, m.z - l.z, m.y);
            q.look = onHundred(left) || onHundred(right) ? left >= 0 && right >= 0 && roads[left].rank > 5 && roads[right].rank > 5 ? 1 : 2 : 0;
            if (!pieces.empty() && len(pieces.back().b - q.a) < .01f && std::fabs(pieces.back().w - q.w) < .12f && pieces.back().deck == q.deck && pieces.back().look == q.look) {
                pieces.back().b = q.b;
                pieces.back().w = std::min(pieces.back().w, q.w);
            } else
                pieces.push_back(q);
        }
    }
    dividers.swap(pieces);
    size_t firstTall = lamps.size();
    auto tall = [&](V3 p, V3 across) {  // the white lamp posts of 300 Feet Road, with an arm to either side
        for (size_t i = firstTall; i < lamps.size(); i++)
            if (dist2d(lamps[i].x, lamps[i].z, p.x, p.z) < 30) return;
        Prop q = {p.x, p.z, std::atan2(across.x, across.z), 1, 1, 0, 0, cityHeight(p.x, p.z, 0)};
        lamps.push_back(q);
    };
    for (const Divider &d : dividers) {
        V3 f = d.b - d.a;
        float L = len(f);
        if (d.look != 2 || d.deck) continue;
        for (float t = 1; t < L; t += 4) tall(d.a + f * (t / L), norm(V3(f.z, 0, -f.x)));
    }
    for (const Cut &c : cuts)
        if (!c.kind)
            for (int k = 0; k < 2; k++) {
                V3 out = norm(V3(c.r0.x - c.l0.x, 0, c.r0.z - c.l0.z)) * (k ? 1.f : -1.f), p = (k ? c.r0 : c.l0) + out * .8f;
                if (roadGap(p.x, p.z, 9) > .25f) tall(V3(p.x, 0, p.z), out);
            }
    cellDividers.assign(cells.size(), std::vector<int>());
    for (size_t i = 0; i < dividers.size(); i++) {
        const Divider &d = dividers[i];
        V3 m = (d.a + d.b) * .5f, f = d.b - d.a;
        float L = std::sqrt(f.x * f.x + f.z * f.z);
        cellDividers[cellOf(m.x, m.z)].push_back((int)i);
        if ((!d.deck || m.y < -1) && L > .5f)
            addSolid(m.x - L / 2, m.z - d.w, m.x + L / 2, m.z + d.w, m.y + .9f, false, f.x / L, f.z / L);
    }
    cellFills.assign(cells.size(), std::vector<int>());
    for (size_t i = 0; i < fills.size(); i++) cellFills[cellOf(fills[i].p[0].x, fills[i].p[0].z)].push_back((int)i);
    landmarkSolids();
    for (const SpawnPlace &s : spawnPlaces) {  // buses and CNGs wait beside the road at the bus stands
        if (s.name.find("Bus Stand") == std::string::npos && s.name != "Gabtoli" && s.name != "Gulistan") continue;
        int left = 14;
        for (size_t i = 0; i < roads.size() && left; i++) {
            const RoadEdge &e = roads[i];
            if (e.rank < 3 || e.deck || dist2d(nodes[e.a].x, nodes[e.a].z, s.x, s.z) > 170) continue;
            for (int r = 0; r < (e.oneway ? 1 : 2); r++) {
                Way w = wayOf((int)i * 2 + r);
                for (float t = 8; t < e.len - 8 && left; t += 13) {
                    bool bus = g.f() < .6f;
                    V3 p = wayPoint((int)i * 2 + r, t, (e.half + (bus ? 1.6f : 1.1f)) * cityHand), f(w.dx, 0, w.dz);
                    bool ok = dist2d(p.x, p.z, DEPOT.x, DEPOT.z) > 20 && dist2d(p.x, p.z, s.x, s.z) > 26 && !insideBuilding(p.x, 1, p.z);
                    for (int k = -1; k <= 1; k += 2) ok = ok && freeSpot(p.x + f.x * 5 * k, p.z + f.z * 5 * k, .4f, 3);
                    if (!ok) continue;
                    Spot sp = {p.x, p.z, std::atan2(w.dx, w.dz), bus ? C_BUS : C_CNG, -1};
                    spots.push_back(sp);
                    left--;
                }
            }
        }
    }
    rails.clear();
    cellRails.assign(cells.size(), std::vector<int>());
    for (const RailLine &one : railLines)
        for (size_t i = 0; i + 1 < one.p.size(); i++) {
            const std::vector<V3> &line = one.p;
            if (dist2d(line[i].x, line[i].z, line[i + 1].x, line[i + 1].z) > 60) continue;  // cut off at the edge of the map
            RailPiece r = {line[i], line[i + 1], line[i], false, one.kind == 1 && line[i].y > 19.3f && onPadma(line[i].x, line[i].z), one.kind == 2};
            V3 f = norm(r.b - r.a), l(f.z, 0, -f.x);
            for (int k = 0; k < 11 && !r.column && !r.inside && !r.ground; k++) {  // the column stands beside the traffic, under its cross beam
                r.p = r.a + l * ((k % 2 ? 1 : -1) * ((k + 1) / 2) * .5f);
                r.column = roadGap(r.p.x, r.p.z, 10) > .9f && !insideBuilding(r.p.x, 1, r.p.z);
            }
            if (r.column) addSolid(r.p.x - .9f, r.p.z - .9f, r.p.x + .9f, r.p.z + .9f, 9, false);
            cellRails[cellOf(r.a.x, r.a.z)].push_back((int)rails.size());
            rails.push_back(r);
        }
    // squares without houses and streets are grass and fields, not bare ground
    std::vector<unsigned char> used((nx * 4 + 2) * (nz * 4 + 2), 0);
    auto use = [&](float x, float z) {
        int i = (int)((x - mapX0) / CS * 4) + 1, j = (int)((z - mapZ0) / CS * 4) + 1;
        if (i > 0 && j > 0 && i <= nx * 4 && j <= nz * 4 && !rural(z)) used[j * (nx * 4 + 2) + i] = 1;
    };
    for (const Tower &t : towers)
        for (int k = 0; k < 9; k++) use(t.x + (k % 3 - 1) * 12.f, t.z + (k / 3 - 1) * 12.f);
    for (int j = 0; j < nz * 4; j++)
        for (int i = 0; i < nx * 4; i++)
            if (!used[(j + 1) * (nx * 4 + 2) + i + 1]) cells[j / 4 * nx + i / 4].open |= 1u << (j % 4 * 4 + i % 4);
    for (const Prop &t : trees) addSolid(t.x - .22f, t.z - .22f, t.x + .22f, t.z + .22f, 3, false);
    for (size_t i = 0; i < nodes.size(); i += 2) {
        Support p;
        if (nodes[i].y < 3.4f || !findSupport((int)i, p)) continue;
        cellSupports[cellOf(p.x, p.z)].push_back((int)supports.size());
        supports.push_back(p);
        for (int k = 0; k < (p.wide ? 2 : 1); k++) {
            float x = p.x + p.dx * p.leg[k], z = p.z + p.dz * p.leg[k], r = p.wide ? .6f : .95f;
            addSolid(x - r, z - r, x + r, z + r, p.top - 1.9f, false);
        }
    }
    airportBuild();
    placeSign(DEPOT, "SHAPLA COURIER", V3(1, .95f, .8f), V3(.75f, .10f, .08f));
    placeSign(GARAGE, "MOTOR GARAGE", V3(.6f, 1, .95f), V3(.03f, .25f, .30f));
    placeSign(CLINIC, "CLINIC", V3(.95f, 1, .95f), V3(.05f, .45f, .22f));
    placeSign(STATION, "TRAFFIC POLICE", V3(1, 1, 1), V3(.05f, .12f, .40f));
}
static std::vector<int> detailed;  // cells whose small parts exist now
static void dropLists() {
    for (Cell &c : cells) {
        for (GLuint &l : c.ground) {
            if (l) glDeleteLists(l, GROUND_LAYERS);
            l = 0;
        }
        for (GLuint *l : {&c.extra[0], &c.extra[1], &c.wall, &c.glow, &c.hole, &c.pit[0], &c.pit[1]}) {
            if (*l) glDeleteLists(*l, 1);
            *l = 0;
        }
    }
    for (GLuint *l : {&baseList[0], &baseList[1], &mapList}) {
        if (*l) glDeleteLists(*l, 1);
        *l = 0;
    }
    for (GLuint &l : markList) {
        if (l) glDeleteLists(l, markCount);
        l = 0;
    }
}
void cityDropView() {
    airportDrop();
    dropLists();
    for (GLuint *l : {&spanList[0], &spanList[1], &pierList[0], &pierList[1]}) {
        if (*l) glDeleteLists(*l, 1);
        *l = 0;
    }
    cells.clear();
    detailed.clear();
}
void cityShiftView(float dx, float dz) {
    for (CanalArch &a : canalArches) {
        a.m.x += dx;
        a.m.z += dz;
    }
    V3 d(dx, 0, dz);
    dropLists();
    for (Cell &c : cells) {
        c.x += dx;
        c.z += dz;
        for (Sign &s : c.signs) {
            s.x += dx;
            s.z += dz;
        }
    }
    for (Support &s : supports) {
        s.x += dx;
        s.z += dz;
    }
    for (Post &p : posts) p.p = p.p + d;
    for (RailPiece &r : rails) {
        r.a = r.a + d;
        r.b = r.b + d;
        r.p = r.p + d;
    }
}

// ---------- drawing ----------
static void stream(const View &v) {  // small building parts exist only around the camera
    int made = 0;
    std::vector<Inst> d;
    size_t keep = 0;
    for (int i : detailed) {
        Cell &c = cells[i];
        if (dist2d(c.x, c.z, v.eye.x, v.eye.z) - c.r > 260 || !c.detailed) {
            if (c.detailed) setDetail(c.batch, std::vector<Inst>());
            c.detailed = false;
        } else
            detailed[keep++] = i;
    }
    detailed.resize(keep);
    cellsNear(v.eye.x, v.eye.z, 175, [&](int i) {
        Cell &c = cells[i];
        float r = dist2d(c.x, c.z, v.eye.x, v.eye.z) - c.r;
        if (c.detailed || r >= 175 || made > 2 || c.batch < 0) return;
        d.clear();
        for (int id : c.towers) buildDetail(id, d);
        setDetail(c.batch, d);
        c.detailed = true;
        detailed.push_back(i);
        made++;
    });
}
void cityDrawDetails(const View &v) {
    if (modern) stream(v);
    float far = std::max(760.f, v.fogEnd);
    cellsNear(v.eye.x, v.eye.z, far, [&](int i) {
        Cell &c = cells[i];
        if (!cellSeen(v, c) || dist2d(c.x, c.z, v.eye.x, v.eye.z) > far) return;
        if (strips[i].empty() && c.towers.empty() && cellFills[i].empty() && cellRails[i].empty() && cellNodes[i].empty() && cellDividers[i].empty() && cellSupports[i].empty() && cellWalks[i].empty() && cellArches[i].empty() && c.cuts.empty()) return;
        if (!c.extra[modern]) extraList(i);
        glCallList(c.extra[modern]);
        if (c.cuts.empty() || floorImage) return;
        if (!c.pit[modern]) {
            c.pit[modern] = glGenLists(1);
            glNewList(c.pit[modern], GL_COMPILE);
            glBegin(GL_QUADS);
            for (int k : c.cuts) {
                auto next = [&](size_t a, size_t b) { return b < cuts.size() && cuts[a].kind == cuts[b].kind && len(cuts[a].l1 - cuts[b].l0) < .1f; };
                if (cuts[k].kind)
                    drawCanal(cuts[k], !k || !next(k - 1, k), !next(k, k + 1));
                else
                    drawUnderpass(cuts[k]);
            }
            glEnd();
            drawWaiting();
            glEndList();
        }
        glCallList(c.pit[modern]);
    });
    if (!landmarks.empty()) {
        if (!markList[modern]) {
            markList[modern] = glGenLists((int)landmarks.size());
            for (size_t i = 0; i < landmarks.size(); i++) {
                glNewList(markList[modern] + (int)i, GL_COMPILE);
                drawLandmark(landmarks[i]);
                glEndList();
            }
        }
        for (const Landmark &m : landmarks)
            if (m.kind == 5) drawPadma(m, v);
        for (size_t i = 0; i < landmarks.size(); i++)
            if (visible(v, landmarks[i].x, landmarks[i].z, 80) && dist2d(landmarks[i].x, landmarks[i].z, v.eye.x, v.eye.z) < 1400)
                glCallList(markList[modern] + (int)i);
    }
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    const V3 at[4] = {DEPOT, GARAGE, CLINIC, STATION};
    for (const V3 &p : at) {
        if (dist2d(p.x, p.z, v.eye.x, v.eye.z) > 250) continue;
        for (const Sign &s : cells[cellOf(p.x, p.z)].signs) {
            if (s.wide > 0 || dist2d(s.x, s.z, p.x, p.z) > 5) continue;
            V3 r = V3(std::cos(s.yaw), 0, -std::sin(s.yaw));
            glColor3f(.30f, .31f, .33f);
            for (int k = -1; k <= 1; k += 2)
                box(s.x + r.x * k * 2.2f - .07f, 0, s.z + r.z * k * 2.2f - .07f, s.x + r.x * k * 2.2f + .07f, 5.7f,
                    s.z + r.z * k * 2.2f + .07f);
        }
    }
    glEnd();
}
void cityDrawSigns(const View &v, float night) {
    cellsNear(v.eye.x, v.eye.z, 190, [&](int i) {
        const Cell &c = cells[i];
        if (c.signs.empty() || dist2d(c.x, c.z, v.eye.x, v.eye.z) > c.r + 190 || !cellSeen(v, c)) return;
        for (const Sign &s : c.signs) {
            float d = dist2d(s.x, s.z, v.eye.x, v.eye.z);
            if (d > 190 || !visible(v, s.x, s.z, 5)) continue;
            V3 f = fwdOf(s.yaw);
            if (s.wide > 0 && (v.eye.x - s.x) * f.x + (v.eye.z - s.z) * f.z < 0) continue;
            drawSign(s, d, night);
        }
    });
}
void cityDrawSignals(const View &v) {
    for (const Post &o : posts) {
        const V3 &p = o.p, &f = o.f;
        if (dist2d(p.x, p.z, v.eye.x, v.eye.z) > 200 || !visible(v, p.x, p.z, 12)) continue;
        glPushMatrix();
        glTranslatef(p.x, 0, p.z);
        glRotatef(deg(std::atan2(f.x, f.z)) + 180, 0, 1, 0);
        glScalef(cityHand > 0 ? -1.f : 1.f, 1, 1);
        glCallList(signalList);
        glPopMatrix();
    }
}
void citySignalGlows(const View &v, float t, float night) {
    static const V3 LC[3] = {V3(.25f, 1, .55f), V3(1, .75f, .2f), V3(1, .25f, .18f)};
    for (const Post &o : posts) {
        const V3 &p = o.p, &f = o.f;
        if (dist2d(p.x, p.z, v.eye.x, v.eye.z) > 200 || !visible(v, p.x, p.z, 12)) continue;
        if (dot(f, p - V3(v.eye.x, 0, v.eye.z)) < -2) continue;
        int s = citySignal(o.way, t);
        V3 a = p - o.l * 4.07f - f * .2f;
        billboard(V3(a.x, 4.7f + s * .35f, a.z), .2f, mix(LC[s], V3(1, 1, 1), .4f), 1, v.right, v.up);
        billboard(V3(a.x, 4.7f + s * .35f, a.z), .9f, LC[s], .35f + .4f * night, v.right, v.up);
        billboard(V3(p.x - f.x * .2f, 2.75f + s * .3f, p.z - f.z * .2f), .16f, LC[s], 1, v.right, v.up);
    }
}

// ---------- the classic renderer ----------
static void wallQuads(int id, bool lit, bool shops) {
    const Tower &t = towers[id];
    Style s = styleOf(id);
    if (shops && !s.shop) return;
    if (lit && s.mat > 3) return;
    V3 c[4] = {onTower(t, -t.hx, -t.hz), onTower(t, t.hx, -t.hz), onTower(t, t.hx, t.hz), onTower(t, -t.hx, t.hz)};
    float y0 = s.shop && !shops ? 3.6f : 0, y1 = shops ? 3.6f : t.h;
    if (y1 - y0 < .5f) return;
    for (int i = 0; i < 4; i++) {
        V3 a = c[i], b = c[(i + 1) % 4], n = norm(V3(b.z - a.z, 0, a.x - b.x));
        float w = len(b - a), us = shops ? std::max(1.f, std::floor(w / 11 + .5f)) : std::max(1.f, std::floor(w / 3.2f + .5f)) / 8,
              vs = shops ? .995f : std::max(1.f, std::floor((y1 - y0) / 3.4f + .5f)) / 8, uo = shops ? 0 : ((id + i * 3) & 7) / 8.f,
              vo = shops ? 0 : ((id / 3) & 7) / 8.f;
        glNormal3f(n.x, 0, n.z);
        if (!lit) col(shops ? mix(s.paint, V3(1, 1, 1), .4f) : s.paint);
        glTexCoord2f(uo, vo);
        glVertex3f(a.x, y0, a.z);
        glTexCoord2f(uo + us, vo);
        glVertex3f(b.x, y0, b.z);
        glTexCoord2f(uo + us, vo + vs);
        glVertex3f(b.x, y1, b.z);
        glTexCoord2f(uo, vo + vs);
        glVertex3f(a.x, y1, a.z);
    }
}
static GLuint wallsOf(const Cell &c, bool lit) {
    GLuint l = glGenLists(1);
    glNewList(l, GL_COMPILE);
    for (int m = 0; m < 6; m++) {
        glBindTexture(GL_TEXTURE_2D, tex[m == 5 ? (lit ? T_LITSHOP : T_SHOP) : m == 4 ? T_METAL : (lit ? T_LIT0 : T_FACADE0) + m]);
        glBegin(GL_QUADS);
        for (int id : c.towers)
            if (m == 5 || styleOf(id).mat == m) wallQuads(id, lit, m == 5);
        glEnd();
    }
    if (!lit) {
        glDisable(GL_TEXTURE_2D);
        glBegin(GL_QUADS);
        glNormal3f(0, 1, 0);
        for (int id : c.towers) {
            const Tower &t = towers[id];
            col(styleOf(id).trim, .75f);
            for (int k = 0; k < 4; k++) {
                V3 p = onTower(t, k == 1 || k == 2 ? t.hx : -t.hx, k > 1 ? t.hz : -t.hz);
                glVertex3f(p.x, t.h, p.z);
            }
        }
        glEnd();
        glEnable(GL_TEXTURE_2D);
    }
    glEndList();
    return l;
}
void cityDrawBuildings(const View &v, float night) {
    glEnable(GL_TEXTURE_2D);
    cellsNear(v.eye.x, v.eye.z, v.fogEnd, [&](int i) {
        Cell &c = cells[i];
        if (c.towers.empty() || !cellSeen(v, c)) return;
        if (!c.wall) c.wall = wallsOf(c, false);
        glCallList(c.wall);
    });
    glDisable(GL_TEXTURE_2D);
    cityDrawDetails(v);
    glDisable(GL_LIGHTING);
    if (night > .02f) {
        float black[4] = {0, 0, 0, 1}, fog[4];
        glGetFloatv(GL_FOG_COLOR, fog);
        glFogfv(GL_FOG_COLOR, black);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthMask(GL_FALSE);
        glColor3f(night * .85f, night * .85f, night * .85f);
        cellsNear(v.eye.x, v.eye.z, v.fogEnd, [&](int i) {
            Cell &c = cells[i];
            if (c.towers.empty() || !cellSeen(v, c)) return;
            if (!c.glow) c.glow = wallsOf(c, true);
            glCallList(c.glow);
        });
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_TEXTURE_2D);
        glFogfv(GL_FOG_COLOR, fog);
    }
    cityDrawSigns(v, night);
    glEnable(GL_LIGHTING);
}
void cityDrawShadows(const View &v, V3 s) {
    glBegin(GL_QUADS);
    cellsNear(v.eye.x, v.eye.z, 260, [&](int n) {
        const Cell &c = cells[n];
        if (dist2d(c.x, c.z, v.eye.x, v.eye.z) > 260) return;
        for (int id : c.towers) {
            const Tower &t = towers[id];
            V3 b = s * t.h, p[4];
            for (int i = 0; i < 4; i++) p[i] = onTower(t, i == 1 || i == 2 ? t.hx : -t.hx, i > 1 ? t.hz : -t.hz);
            for (int i = 0; i < 4; i++) {
                V3 a = p[i], q = p[(i + 1) % 4];
                glVertex3f(a.x, .15f, a.z);
                glVertex3f(q.x, .15f, q.z);
                glVertex3f(q.x + b.x, .15f, q.z + b.z);
                glVertex3f(a.x + b.x, .15f, a.z + b.z);
            }
            for (int i = 0; i < 4; i++) glVertex3f(p[i].x + b.x, .15f, p[i].z + b.z);
        }
    });
    glEnd();
}

// ---------- the map ----------
static void mapRoad(const RoadEdge &e, int pass) {
    if (std::min(e.rank, 4) != pass) return;
    const RoadNode &a = nodes[e.a], &b = nodes[e.b];
    float w = e.half + (pass > 2 ? 2.5f : .5f), ox = e.dz * w, oz = -e.dx * w;
    if (e.deck)
        glColor3f(.98f, .80f, .52f);
    else
        col(pass > 2 ? V3(.95f, .92f, .84f) : pass == 2 ? V3(.80f, .80f, .78f) : V3(.60f, .62f, .63f));
    glVertex2f(-(a.x + ox), a.z + oz);
    glVertex2f(-(b.x + ox), b.z + oz);
    glVertex2f(-(b.x - ox), b.z - oz);
    glVertex2f(-(a.x - ox), a.z - oz);
}
void cityDrawMap(float x, float z, float range) {
    glColor3f(.40f, .42f, .44f);
    glBegin(GL_QUADS);
    glVertex2f(-mapX0, mapZ0);
    glVertex2f(-mapX1, mapZ0);
    glVertex2f(-mapX1, mapZ1);
    glVertex2f(-mapX0, mapZ1);
    glEnd();
    if (range > 1700) {  // the big map from far away, without buildings
        if (!mapList) {
            mapList = glGenLists(1);
            glNewList(mapList, GL_COMPILE);
            glBegin(GL_TRIANGLES);
            for (int k = 0; k < 2; k++) {
                const std::vector<float> &t = k ? lakes : greens;
                if (k)
                    glColor3f(.20f, .50f, .62f);
                else
                    glColor3f(.34f, .52f, .32f);
                for (size_t i = 0; i + 1 < t.size(); i += 2) glVertex2f(-t[i], t[i + 1]);
            }
            glEnd();
            glBegin(GL_QUADS);
            for (int pass = 1; pass <= 4; pass++)
                for (const RoadEdge &e : roads) mapRoad(e, pass);
            glEnd();
            glEndList();
        }
        glCallList(mapList);
        return;
    }
    static std::vector<int> near, here;
    near.clear();
    here.clear();
    cellsNear(x, z, range, [&](int i) {
        if (dist2d(cells[i].x, cells[i].z, x, z) > cells[i].r + range) return;
        here.push_back(i);
        for (const Strip &s : strips[i])
            if (near.empty() || near.back() != s.e) near.push_back(s.e);
    });
    glBegin(GL_TRIANGLES);
    for (int k = 0; k < 2; k++) {
        const std::vector<float> &t = k ? lakes : greens;
        if (k)
            glColor3f(.20f, .50f, .62f);
        else
            glColor3f(.34f, .52f, .32f);
        for (int c : here)
            for (int i : k ? cells[c].water : cells[c].grass)
                for (int e = 0; e < 6; e += 2) glVertex2f(-t[i + e], t[i + e + 1]);
    }
    glEnd();
    glBegin(GL_QUADS);
    for (int pass = 1; pass <= 4; pass++)
        for (int e : near) mapRoad(roads[e], pass);
    glColor3f(.62f, .55f, .47f);
    for (int c : here)
        for (int id : cells[c].towers)
            for (int i = 0; i < 4; i++) {
                V3 p = onTower(towers[id], (i == 1 || i == 2 ? 1 : -1) * towers[id].hx, (i > 1 ? 1 : -1) * towers[id].hz);
                glVertex2f(-p.x, p.z);
            }
    glEnd();
}
int cityCheckPosts() {  // counts everything upright that stands on a street, for --check
    int bad[5] = {0, 0, 0, 0, 0}, all[5] = {0, 0, 0, 0, 0};
    auto look = [&](int kind, float x, float z, float top, float r) {
        all[kind]++;
        if (roadGap(x, z, top) < r) bad[kind]++;
    };
    for (const Support &p : supports)
        for (int k = 0; k < (p.wide ? 2 : 1); k++)
            look(0, p.x + p.dx * p.leg[k], p.z + p.dz * p.leg[k], p.top - 1.5f, p.wide ? .62f : 1.05f);
    for (const std::vector<Strip> &c : strips)
        for (const Strip &s : c) {
            V3 p, q;
            float side = s.e % 2 ? 1.f : -1.f;
            if (roads[s.e].deck || roads[s.e].rank > 2 || roads[s.e].len < 16) continue;
            if (!findPole(s, false, side, p) || !findPole(s, true, side, q)) continue;
            look(1, p.x, p.z, 7.6f, .1f);
            look(1, q.x, q.z, 7.6f, .1f);
        }
    for (const Prop &p : lamps) look(2, p.x, p.z, 6.5f, .1f);
    for (const Prop &p : trees) look(3, p.x, p.z, 6, .2f);
    for (const Post &p : posts) look(4, p.p.x, p.p.z, 5.4f, .1f);
    std::printf("standing on a street: %d of %d flyover columns, %d of %d power poles, %d of %d lamps, %d of %d trees, "
                "%d of %d traffic lights\n",
                bad[0], all[0], bad[1], all[1], bad[2], all[2], bad[3], all[3], bad[4], all[4]);
    return bad[0] + bad[1] + bad[2] + bad[3] + bad[4];
}
