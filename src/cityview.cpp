// Draws a real city: ground, streets, flyovers, buildings, signs and the map.
#include "city.h"
#include "render.h"

static const float CS = 160;  // drawing cell
struct Cell {
    float x, z, r;
    std::vector<int> towers;
    std::vector<Sign> signs;
    int batch;
    bool detailed;
    GLuint ground[2], extra, wall, glow;  // display lists, made when first seen
};
struct Strip {  // a short piece of street
    int e;
    float t0, t1;
};
static std::vector<Cell> cells;
static std::vector<std::vector<Strip>> strips;
static std::vector<std::vector<int>> cellNodes;
static int nx, nz;
static GLuint baseList[2], mapList, domeList;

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
static float walkway(const RoadEdge &e) {
    return e.rank > 1 ? 1.9f : .5f;
}
static void groundList(int ci, bool pbr) {
    Cell &c = cells[ci];
    flatMode = pbr;
    c.ground[pbr] = glGenLists(3);
    for (int layer = 0; layer < 3; layer++) {  // pavement, asphalt, paint
        glNewList(c.ground[pbr] + layer, GL_COMPILE);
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
            if (e.deck) continue;
            if (layer < 2) {
                float w = e.half + (layer ? 0 : walkway(e));
                if (layer)
                    glColor3f(1.05f, 1.05f, 1.05f);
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
                int n = e.half >= 5.4f ? 3 : 2;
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
            if (r <= 0) continue;
            if (layer == 0) {
                glColor3f(.92f, .88f, .82f);
                disc(n, r + walk, 5);
            }
            if (layer == 1) {
                glColor3f(1.05f, 1.05f, 1.05f);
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
}
static void makeBase(bool pbr) {
    flatMode = pbr;
    if (!baseList[pbr]) baseList[pbr] = glGenLists(1);
    glNewList(baseList[pbr], GL_COMPILE);
    glNormal3f(0, 1, 0);
    surface(MAT_DIRT, T_CONCRETE);
    glColor3f(.60f, .57f, .52f);
    glBegin(GL_QUADS);
    float m = 1700;
    int n = pbr ? 12 : 110;  // classic fog is worked out at the corners, so the pieces must be small
    for (int i = 0; i < n; i++)
        for (int j = 0; j < n; j++) {
            float x0 = mix(mapX0 - m, mapX1 + m, (float)i / n), x1 = mix(mapX0 - m, mapX1 + m, (i + 1.f) / n),
                  z0 = mix(mapZ0 - m, mapZ1 + m, (float)j / n), z1 = mix(mapZ0 - m, mapZ1 + m, (j + 1.f) / n);
            gv(x0, z0, 14);
            gv(x0, z1, 14);
            gv(x1, z1, 14);
            gv(x1, z0, 14);
        }
    glEnd();
    for (int k = 0; k < 2; k++) {
        const std::vector<float> &v = k ? lakes : greens;
        surface(k ? MAT_WATER : MAT_GRASS, k ? T_WATER : T_GRASS);
        if (k)
            glColor3f(.13f, .27f, .22f);
        else
            glColor3f(.95f, 1, .85f);
        if (k && !pbr) glColor3f(.30f, .46f, .42f);
        glBegin(GL_TRIANGLES);
        for (size_t i = 0; i + 1 < v.size(); i += 2) gv(v[i], v[i + 1], k ? 40 : 12);
        glEnd();
    }
    if (!pbr) glDisable(GL_TEXTURE_2D);
    glEndList();
}
static bool cellSeen(const View &v, const Cell &c) {
    return visible(v, c.x, c.z, c.r);
}
void cityDrawGround(const View &v) {
    int k = modern ? 1 : 0;
    if (!baseList[k] || !glIsList(baseList[k])) makeBase(k != 0);
    glCallList(baseList[k]);
    for (int layer = 0; layer < 3; layer++)
        for (size_t i = 0; i < cells.size(); i++) {
            if (!cellSeen(v, cells[i]) || (strips[i].empty() && cellNodes[i].empty())) continue;
            if (layer == 2 && dist2d(cells[i].x, cells[i].z, v.eye.x, v.eye.z) > 420) continue;
            if (!cells[i].ground[k]) groundList((int)i, k != 0);
            glCallList(cells[i].ground[k] + layer);
        }
}

// ---------- flyovers, poles, domes ----------
static bool freeSpot(float x, float z, float gap, float top) {  // top: how high the thing reaches
    return roadGap(x, z, top) >= gap && !cityWater(x, z) && !insideBuilding(x, 1, z);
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

static bool findSupport(int ni, Support &s) {
    const RoadNode &n = nodes[ni];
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
            if (p.y < 3.4f || roadGap(p.x, p.z, p.y - 1.5f) < COL || cityWater(p.x, p.z)) continue;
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
        if (roadGap(p.x, p.z, 9) > .25f && !insideBuilding(p.x, 1, p.z)) return true;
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
static void extraList(int ci) {
    Cell &c = cells[ci];
    c.extra = glGenLists(1);
    glNewList(c.extra, GL_COMPILE);
    glBegin(GL_QUADS);
    for (const Strip &s : strips[ci]) {
        const RoadEdge &e = roads[s.e];
        V3 a = wayPoint(s.e * 2, s.t0, 0), b = wayPoint(s.e * 2, s.t1, 0), l(e.dz, 0, -e.dx);
        if (e.deck) {
            material(MAT_PLASTER);
            glColor3f(.30f, .30f, .31f);
            slab(a - V3(e.dx, 0, e.dz) * .3f, b + V3(e.dx, 0, e.dz) * .3f, l, -e.half, e.half, -.12f, .02f);
            material(MAT_CONCRETE);
            glColor3f(.74f, .73f, .70f);
            float low = std::min(a.y, b.y);
            slab(a, b, l, -e.half, e.half, low > 2 ? -1.3f : -std::max(.13f, low), -.12f);
            for (int k = -1; k <= 1; k += 2) {
                V3 m = (a + b) * .5f + l * (k * (e.half + .1f));
                if ((a.y + b.y) * .5f < .6f || joins(m.x, m.z, m.y, s.e)) continue;
                glColor3f(.82f, .80f, .76f);
                slab(a, b, l, k * (e.half - .1f) - .14f, k * (e.half - .1f) + .14f, 0, .95f);
            }
            material(MAT_ROADPAINT);
            glColor3f(.95f, .95f, .9f);
            if (e.half > 3.2f && ((int)(s.t0 / 10) + s.e) % 2 == 0) slab(a, a + (b - a) * .4f, l, -.07f, .07f, .021f, .03f);
            continue;
        }
        if (e.rank > 2 || e.len < 16) continue;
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
    material(MAT_CONCRETE);
    for (const Support &p : supports) {
        if (cellOf(p.x, p.z) != ci) continue;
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
            c.batch = 0;
            c.detailed = false;
            c.ground[0] = c.ground[1] = c.extra = c.wall = c.glow = 0;
        }
    for (size_t i = 0; i < towers.size(); i++) {
        Cell &c = cells[cellOf(towers[i].x, towers[i].z)];
        c.towers.push_back((int)i);
        c.r = std::max(c.r, CS * .71f + towers[i].hx);
        addSigns((int)i, c);
    }
    std::vector<Inst> base, none;
    for (Cell &c : cells) {
        base.clear();
        for (int id : c.towers) buildBase(id, base);
        c.batch = addBatch(base, none, c.x, c.z, c.r);
    }
    posts.clear();
    supports.clear();
    Rng g(4242);
    static const int KINDS[] = {C_COMPACT, C_SEDAN, C_SEDAN, C_WAGON, C_VAN, C_SUV, C_CNG, C_RICKSHAW, C_RICKSHAW};
    for (size_t i = 0; i < roads.size(); i++) {
        const RoadEdge &e = roads[i];
        int n = std::max(1, (int)std::ceil(e.len / 34));
        for (int k = 0; k < n; k++) {
            Strip s = {(int)i, e.len * k / n, e.len * (k + 1) / n};
            V3 m = wayPoint((int)i * 2, (s.t0 + s.t1) / 2, 0);
            strips[cellOf(m.x, m.z)].push_back(s);
            if (e.deck) continue;
            float side = (k + (int)i) % 2 ? 1.f : -1.f;
            V3 l = V3(e.dz, 0, -e.dx);
            if (e.rank >= 2) {  // street lamps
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
            if (e.half >= 3 && e.rank < 4 && e.len > 20 && nodes[e.a].core && nodes[e.b].core && g.f() < .22f) {  // parked
                int d = (int)i * 2 + (e.oneway ? 0 : g.i(2));
                Way w = wayOf(d);
                float t = (s.t0 + s.t1) / 2;
                if (t < 9 || t > e.len - 9) continue;
                V3 p = wayPoint(d, t, (e.half + .2f) * cityHand);
                if (insideBuilding(p.x, 1, p.z) || dist2d(p.x, p.z, DEPOT.x, DEPOT.z) < 14 ||
                    dist2d(p.x, p.z, GARAGE.x, GARAGE.z) < 14 || dist2d(p.x, p.z, STATION.x, STATION.z) < 12 ||
                    dist2d(p.x, p.z, CLINIC.x, CLINIC.z) < 12)
                    continue;
                Spot sp = {p.x, p.z, std::atan2(w.dx, w.dz), KINDS[g.i(9)], -1};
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
    for (size_t i = 0; i + 5 < greens.size() && trees.size() < 9000; i += 6) {  // parks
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
    for (const Prop &t : trees) addSolid(t.x - .22f, t.z - .22f, t.x + .22f, t.z + .22f, 3, false);
    for (size_t i = 0; i < nodes.size(); i += 2) {
        Support p;
        if (nodes[i].y < 3.4f || !findSupport((int)i, p)) continue;
        supports.push_back(p);
        for (int k = 0; k < (p.wide ? 2 : 1); k++) {
            float x = p.x + p.dx * p.leg[k], z = p.z + p.dz * p.leg[k], r = p.wide ? .6f : .95f;
            addSolid(x - r, z - r, x + r, z + r, p.top - 1.9f, false);
        }
    }
    placeSign(DEPOT, "SHAPLA COURIER", V3(1, .95f, .8f), V3(.75f, .10f, .08f));
    placeSign(GARAGE, "MOTOR GARAGE", V3(.6f, 1, .95f), V3(.03f, .25f, .30f));
    placeSign(CLINIC, "CLINIC", V3(.95f, 1, .95f), V3(.05f, .45f, .22f));
    placeSign(STATION, "TRAFFIC POLICE", V3(1, 1, 1), V3(.05f, .12f, .40f));
}
void cityDropView() {
    for (Cell &c : cells) {
        for (GLuint l : c.ground)
            if (l) glDeleteLists(l, 3);
        if (c.extra) glDeleteLists(c.extra, 1);
        if (c.wall) glDeleteLists(c.wall, 1);
        if (c.glow) glDeleteLists(c.glow, 1);
    }
    cells.clear();
    for (GLuint &l : baseList) {
        if (l) glDeleteLists(l, 1);
        l = 0;
    }
    if (mapList) glDeleteLists(mapList, 1);
    mapList = 0;
}

// ---------- drawing ----------
static void stream(const View &v) {  // small building parts exist only around the camera
    int made = 0;
    std::vector<Inst> d;
    for (Cell &c : cells) {
        float r = dist2d(c.x, c.z, v.eye.x, v.eye.z) - c.r;
        if (c.detailed && r > 260) {
            setDetail(c.batch, std::vector<Inst>());
            c.detailed = false;
        } else if (!c.detailed && r < 175 && made < 3) {
            d.clear();
            for (int id : c.towers) buildDetail(id, d);
            setDetail(c.batch, d);
            c.detailed = true;
            made++;
        }
    }
}
void cityDrawDetails(const View &v) {
    if (modern) stream(v);
    for (size_t i = 0; i < cells.size(); i++) {
        if (!cellSeen(v, cells[i]) || dist2d(cells[i].x, cells[i].z, v.eye.x, v.eye.z) > 620) continue;
        if (!cells[i].extra) extraList((int)i);
        glCallList(cells[i].extra);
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
    for (const Cell &c : cells) {
        if (c.signs.empty() || dist2d(c.x, c.z, v.eye.x, v.eye.z) > c.r + 190 || !cellSeen(v, c)) continue;
        for (const Sign &s : c.signs) {
            float d = dist2d(s.x, s.z, v.eye.x, v.eye.z);
            if (d > 190 || !visible(v, s.x, s.z, 5)) continue;
            V3 f = fwdOf(s.yaw);
            if (s.wide > 0 && (v.eye.x - s.x) * f.x + (v.eye.z - s.z) * f.z < 0) continue;
            drawSign(s, d, night);
        }
    }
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
    for (Cell &c : cells)
        if (!c.towers.empty() && cellSeen(v, c)) {
            if (!c.wall) c.wall = wallsOf(c, false);
            glCallList(c.wall);
        }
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
        for (Cell &c : cells)
            if (!c.towers.empty() && cellSeen(v, c)) {
                if (!c.glow) c.glow = wallsOf(c, true);
                glCallList(c.glow);
            }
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
    for (const Cell &c : cells) {
        if (dist2d(c.x, c.z, v.eye.x, v.eye.z) > 260) continue;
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
    }
    glEnd();
}

// ---------- the map ----------
void cityDrawMap(float x, float z, float range) {
    if (!mapList) {
        mapList = glGenLists(1);
        glNewList(mapList, GL_COMPILE);
        glColor3f(.40f, .42f, .44f);
        glBegin(GL_QUADS);
        glVertex2f(-mapX0, mapZ0);
        glVertex2f(-mapX1, mapZ0);
        glVertex2f(-mapX1, mapZ1);
        glVertex2f(-mapX0, mapZ1);
        glEnd();
        for (int k = 0; k < 2; k++) {
            const std::vector<float> &t = k ? lakes : greens;
            if (k)
                glColor3f(.20f, .50f, .62f);
            else
                glColor3f(.34f, .52f, .32f);
            glBegin(GL_TRIANGLES);
            for (size_t i = 0; i + 1 < t.size(); i += 2) glVertex2f(-t[i], t[i + 1]);
            glEnd();
        }
        glBegin(GL_QUADS);
        for (int pass = 1; pass <= 4; pass++)
            for (const RoadEdge &e : roads) {
                if (std::min(e.rank, 4) != pass) continue;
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
        glEnd();
        glEndList();
    }
    glCallList(mapList);
    if (range > 400) return;
    glBegin(GL_QUADS);
    glColor3f(.62f, .55f, .47f);
    for (const Cell &c : cells) {
        if (dist2d(c.x, c.z, x, z) > c.r + range) continue;
        for (int id : c.towers)
            for (int i = 0; i < 4; i++) {
                V3 p = onTower(towers[id], (i == 1 || i == 2 ? 1 : -1) * towers[id].hx, (i > 1 ? 1 : -1) * towers[id].hz);
                glVertex2f(-p.x, p.z);
            }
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
