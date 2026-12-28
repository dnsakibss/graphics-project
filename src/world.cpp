#include "airport.h"
#include "flight.h"
#include "game.h"
#include "city.h"
#include "render.h"
std::vector<Box3> solids;
std::vector<Building> buildings;
std::vector<Prop> trees, lamps;
std::vector<Ramp> ramps;
std::vector<Spot> spots;

V3 DEPOT, GARAGE, CLINIC, STATION;
std::vector<MapInfo> maps;
int mapNow = -1;

static float gridX, gridZ, gridS = 20;
static int gridW, gridH;
static std::vector<std::vector<int>> grid;
GLuint lampList, tallLampList, signalList;
static GLuint groundPbr, shorePbr, groundList, backList, wallList[N][N], litList[N][N], detailList[N][N], rampList, worksList,
    bladeList;
static std::vector<Sign> signs[N][N];

Zone zoneOf(int bx, int bz) {
    if (bx == 3 && bz == 3) return Z_PLAZA;
    if (bx == 5 && bz == 2) return Z_GARAGE;
    if ((bx == 5 && bz == 5) || (bx == 4 && bz == 5) || (bx == 1 && bz == 2)) return Z_PARK;
    if (bx >= 2 && bx <= 4 && bz >= 2 && bz <= 4) return Z_TOWER;
    if (bx >= 6) return Z_WORKS;
    if (bz <= 1 || bz == 7 || (bx <= 1 && bz <= 3)) return Z_HOME;
    return Z_MID;
}

// ---------- coastline ----------
static float shoreWidth(float a) {
    return 60 + 6 * std::sin(5 * a) + 4 * std::sin(11 * a + 1);
}
static float cityDist(float x, float z) {
    float dx = std::max(std::max(-x, x - CITY), 0.f), dz = std::max(std::max(-z, z - CITY), 0.f);
    return std::sqrt(dx * dx + dz * dz);
}
bool isWater(float x, float z) {
    if (cityOn) return cityWater(x, z);
    return cityDist(x, z) > shoreWidth(std::atan2(z - CITY / 2, x - CITY / 2));
}
static V3 shorePoint(float a, float extra) {
    float lo = 300, hi = 800, D = shoreWidth(a) + extra;
    for (int i = 0; i < 24; i++) {
        float m = (lo + hi) / 2;
        if (cityDist(CITY / 2 + std::cos(a) * m, CITY / 2 + std::sin(a) * m) > D)
            hi = m;
        else
            lo = m;
    }
    return V3(CITY / 2 + std::cos(a) * lo, 0, CITY / 2 + std::sin(a) * lo);
}

// ---------- collision ----------
void clearSolids(float x0, float z0, float x1, float z1, float cell) {
    solids.clear();
    gridX = x0;
    gridZ = z0;
    gridS = cell;
    gridW = (int)((x1 - x0) / cell) + 1;
    gridH = (int)((z1 - z0) / cell) + 1;
    grid.assign(gridW * gridH, std::vector<int>());
}
void shiftWorld(float dx, float dz) {
    gridX += dx;
    gridZ += dz;
    for (Box3 &b : solids) {
        b.x0 += dx;
        b.x1 += dx;
        b.z0 += dz;
        b.z1 += dz;
    }
    for (std::vector<Prop> *v : {&trees, &lamps})
        for (Prop &p : *v) {
            p.x += dx;
            p.z += dz;
        }
    for (Spot &s : spots) {
        s.x += dx;
        s.z += dz;
    }
    for (V3 *p : {&DEPOT, &GARAGE, &CLINIC, &STATION}) *p = *p + V3(dx, 0, dz);
}
static int cellX(float x) {
    return (int)clampf(std::floor((x - gridX) / gridS), 0, gridW - 1.f);
}
static int cellZ(float z) {
    return (int)clampf(std::floor((z - gridZ) / gridS), 0, gridH - 1.f);
}
void addSolid(float x0, float z0, float x1, float z1, float h, bool big, float cs, float sn) {
    Box3 b = {x0, z0, x1, z1, h, big, cs, sn};
    solids.push_back(b);
    float mx = (x0 + x1) / 2, mz = (z0 + z1) / 2, hx = (x1 - x0) / 2, hz = (z1 - z0) / 2,
          ex = std::fabs(cs) * hx + std::fabs(sn) * hz, ez = std::fabs(sn) * hx + std::fabs(cs) * hz;
    for (int i = cellX(mx - ex); i <= cellX(mx + ex); i++)
        for (int j = cellZ(mz - ez); j <= cellZ(mz + ez); j++) grid[j * gridW + i].push_back((int)solids.size() - 1);
}
bool pushOut(float &x, float &z, float r, float y, V3 *n) {
    bool hit = false;
    for (int i = cellX(x - r), i1 = cellX(x + r); i <= i1; i++)
        for (int j = cellZ(z - r), j1 = cellZ(z + r); j <= j1; j++)
            for (int id : grid[j * gridW + i]) {
                const Box3 &b = solids[id];
                if (y > b.y1) continue;
                float mx = (b.x0 + b.x1) / 2, mz = (b.z0 + b.z1) / 2, hx = (b.x1 - b.x0) / 2, hz = (b.z1 - b.z0) / 2,
                      lx = (x - mx) * b.cs + (z - mz) * b.sn, lz = (z - mz) * b.cs - (x - mx) * b.sn,
                      cx = clampf(lx, -hx, hx), cz = clampf(lz, -hz, hz), dx = lx - cx, dz = lz - cz,
                      d = std::sqrt(dx * dx + dz * dz);
                if (d >= r) continue;
                V3 m;
                if (d > 1e-4f) {
                    m = V3(dx / d, 0, dz / d);
                    lx = cx + m.x * r;
                    lz = cz + m.z * r;
                } else if (hx - std::fabs(lx) < hz - std::fabs(lz)) {
                    m = V3(lx < 0 ? -1.f : 1.f, 0, 0);
                    lx = m.x * (hx + r);
                } else {
                    m = V3(0, 0, lz < 0 ? -1.f : 1.f);
                    lz = m.z * (hz + r);
                }
                x = mx + lx * b.cs - lz * b.sn;
                z = mz + lx * b.sn + lz * b.cs;
                if (n) *n = V3(m.x * b.cs - m.z * b.sn, 0, m.x * b.sn + m.z * b.cs);
                hit = true;
            }
    return cityOn && cityEdges(x, z, r, y, n) ? true : hit;
}
bool wallNear(float x, float z, float r, float y, V3 &n, float &gap, float &top) {
    bool found = false;
    for (int i = cellX(x - r), i1 = cellX(x + r); i <= i1; i++)
        for (int j = cellZ(z - r), j1 = cellZ(z + r); j <= j1; j++)
            for (int id : grid[j * gridW + i]) {
                const Box3 &b = solids[id];
                if (y >= b.y1) continue;
                float dx = x - (b.x0 + b.x1) / 2, dz = z - (b.z0 + b.z1) / 2, hx = (b.x1 - b.x0) / 2, hz = (b.z1 - b.z0) / 2, lx = dx * b.cs + dz * b.sn, lz = dz * b.cs - dx * b.sn;
                float ox = std::fabs(lx) - hx, oz = std::fabs(lz) - hz;
                V3 m;
                if (ox > 0 && ox < r && oz < -.18f && hz > .5f)  // in front of a side, not at a corner
                    m = V3(lx < 0 ? -1.f : 1.f, 0, 0);
                else if (oz > 0 && oz < r && ox < -.18f && hx > .5f)
                    m = V3(0, 0, lz < 0 ? -1.f : 1.f);
                else
                    continue;
                r = gap = std::max(ox, oz);
                n = V3(m.x * b.cs - m.z * b.sn, 0, m.x * b.sn + m.z * b.cs);
                top = b.y1;
                found = true;
            }
    return found;
}
float roofUnder(float x, float z, float y) {
    float best = 0;
    if (x < gridX || z < gridZ || x >= gridX + gridW * gridS || z >= gridZ + gridH * gridS) return 0;
    for (int id : grid[cellZ(z) * gridW + cellX(x)]) {
        const Box3 &b = solids[id];
        float dx = x - (b.x0 + b.x1) / 2, dz = z - (b.z0 + b.z1) / 2, hx = (b.x1 - b.x0) / 2, hz = (b.z1 - b.z0) / 2;
        if (std::min(hx, hz) < .5f || b.y1 > y + .6f || b.y1 < best) continue;
        if (std::fabs(dx * b.cs + dz * b.sn) < hx + .1f && std::fabs(dz * b.cs - dx * b.sn) < hz + .1f) best = b.y1;
    }
    return best;
}
bool insideBuilding(float x, float y, float z) {
    if (x < gridX || z < gridZ || x >= gridX + gridW * gridS || z >= gridZ + gridH * gridS) return false;
    for (int id : grid[cellZ(z) * gridW + cellX(x)]) {
        const Box3 &b = solids[id];
        if (!b.big || y >= b.y1 + .3f) continue;
        float dx = x - (b.x0 + b.x1) / 2, dz = z - (b.z0 + b.z1) / 2;
        if (std::fabs(dx * b.cs + dz * b.sn) < (b.x1 - b.x0) / 2 + .3f &&
            std::fabs(dz * b.cs - dx * b.sn) < (b.z1 - b.z0) / 2 + .3f)
            return true;
    }
    return false;
}
bool sightBlocked(float ax, float az, float bx, float bz) {
    float d = dist2d(ax, az, bx, bz);
    int n = (int)(d / 2) + 1;
    for (int i = 1; i < n; i++)
        if (insideBuilding(mix(ax, bx, (float)i / n), 1.2f, mix(az, bz, (float)i / n))) return true;
    return false;
}
float groundH(float x, float z, float y) {
    if (cityOn) return cityHeight(x, z, y);
    for (const Ramp &r : ramps) {
        V3 f = fwdOf(r.yaw);
        float dx = x - r.x, dz = z - r.z, a = dx * f.x + dz * f.z, b = dx * f.z - dz * f.x;
        if (a >= 0 && a <= r.len && std::fabs(b) < r.wid / 2) return r.h * a / r.len;
    }
    return 0;
}
int lightFor(int i, int j, int d, float t) {
    float c = std::fmod(t + (i * 5 + j * 7) % 24, 24.f);
    if (d % 2 == 1) c = std::fmod(c + 12, 24.f);
    return c < 9 ? 0 : c < 11 ? 1 : 2;
}

// ---------- city generation ----------
static void addBuilding(float x0, float z0, float x1, float z1, float y0, float y1, int style, V3 tint, bool shop,
                        bool solid) {
    Building b = {x0, z0, x1, z1, y0, y1, style, tint, shop};
    buildings.push_back(b);
    if (solid) addSolid(x0, z0, x1, z1, y1);
}
static void addTree(float x, float z, int kind, float s, float yaw) {
    Prop p = {x, z, yaw, s, kind, 0, 0};
    trees.push_back(p);
    addSolid(x - .22f, z - .22f, x + .22f, z + .22f, 3, false);
}
static void texWall(V3 a, V3 b, float y0, float y1, float us, float vs, float uo, float vo, V3 tint, V3 n, bool lit) {
    glNormal3f(n.x, n.y, n.z);
    if (!lit) col(tint, .80f);
    glTexCoord2f(uo, vo);
    glVertex3f(a.x, y0, a.z);
    glTexCoord2f(uo + us, vo);
    glVertex3f(b.x, y0, b.z);
    if (!lit) col(tint, 1.0f);
    glTexCoord2f(uo + us, vo + vs);
    glVertex3f(b.x, y1, b.z);
    glTexCoord2f(uo, vo + vs);
    glVertex3f(a.x, y1, a.z);
}
static void emitBuilding(const Building &b, bool lit) {
    V3 c[5] = {V3(b.x0, 0, b.z0), V3(b.x1, 0, b.z0), V3(b.x1, 0, b.z1), V3(b.x0, 0, b.z1), V3(b.x0, 0, b.z0)};
    V3 n[4] = {V3(0, 0, -1), V3(1, 0, 0), V3(0, 0, 1), V3(-1, 0, 0)};
    float y0 = b.y0;
    int seed = (int)(b.x0 * 3 + b.z0 * 7 + b.y0);
    if (b.shop) {
        glBindTexture(GL_TEXTURE_2D, tex[lit ? T_LITSHOP : T_SHOP]);
        glBegin(GL_QUADS);
        for (int i = 0; i < 4; i++)
            texWall(c[i], c[i + 1], y0, y0 + 4.4f, std::max(1.f, std::floor(len(c[i + 1] - c[i]) / 11 + .5f)), .995f, 0,
                    0, mix(b.tint, V3(1, 1, 1), .4f), n[i], lit);
        glEnd();
        y0 += 4.4f;
    }
    if (b.style > 3 && lit) return;
    glBindTexture(GL_TEXTURE_2D, tex[b.style > 3 ? T_METAL : (lit ? T_LIT0 : T_FACADE0) + b.style]);
    glBegin(GL_QUADS);
    for (int i = 0; i < 4; i++) {
        float w = len(c[i + 1] - c[i]), us = std::max(1.f, std::floor(w / 3.2f + .5f)) / 8,
              vs = std::max(1.f, std::floor((b.y1 - y0) / 3.4f + .5f)) / 8;
        texWall(c[i], c[i + 1], y0, b.y1, us, vs, ((seed + i * 3) & 7) / 8.f, ((seed / 3) & 7) / 8.f, b.tint, n[i],
                lit);
    }
    glEnd();
}
// Procedural instancing: each building becomes a few wall cubes plus hundreds of small ones
// (sills, frames, balconies, air conditioners, ledges), all drawn from the same cube.
static void put(std::vector<Inst> &v, float x, float y, float z, float sx, float sy, float sz, int mat, V3 c,
                float seed) {
    Inst i = {x, y, z, 0, sx, sy, sz, (float)mat, c.x, c.y, c.z, seed};
    v.push_back(i);
}
static void instanceBuilding(const Building &b, std::vector<Inst> &base, std::vector<Inst> &det, Rng &g) {
    float cx = (b.x0 + b.x1) / 2, cz = (b.z0 + b.z1) / 2, W = b.x1 - b.x0, D = b.z1 - b.z0, y = b.y0, seed = g.f();
    V3 trim = mix(b.tint, V3(.80f, .78f, .74f), .5f);
    if (b.shop) {
        put(base, cx, y, cz, W, 4.4f, D, MAT_FACADE + 5, b.tint * .8f, seed);
        y += 4.4f;
        put(base, cx, y - .15f, cz, W + .5f, .3f, D + .5f, MAT_CONCRETE, trim, seed);
    }
    put(base, cx, y, cz, W, b.y1 - y, D, MAT_FACADE + b.style, b.tint, seed);
    if (b.style > 3) {
        for (int s = -1; s <= 1; s += 2)
            for (float a = -D / 2 + 2; a < D / 2; a += 5)
                put(det, cx + s * (W / 2 + .1f), y, cz + a, .3f, b.y1 - y, .35f, MAT_RUST, b.tint * .7f, g.f());
        return;
    }
    put(base, cx, b.y1 - .5f, cz, W + .7f, .55f, D + .7f, MAT_CONCRETE, trim, seed);
    int fl = (int)std::max(1.f, std::floor((b.y1 - y) / 3.4f + .5f));
    float fh = (b.y1 - y) / fl;
    if (b.style == 1 || b.style == 3)
        for (int f = 1; f < fl; f++)
            put(b.style == 3 ? base : det, cx, y + f * fh - .12f, cz, W + .3f, .2f, D + .3f, MAT_CONCRETE, trim * .95f,
                seed);
    static const float WX[4][4] = {
        {.05f, .95f, .10f, .97f}, {.22f, .78f, .24f, .80f}, {.28f, .72f, .22f, .82f}, {0, 1, 0, 1}};
    for (int side = 0; side < 4; side++) {
        bool xf = side > 1;
        float w = xf ? D : W, s = side & 1 ? 1.f : -1.f;
        int nb = (int)std::max(1.f, std::floor(w / 3.2f + .5f));
        float cw = w / nb;
        auto at = [&](std::vector<Inst> &v, float a, float yy, float wide, float tall, float deep, float out, int m,
                      V3 c) {
            float o = (xf ? W : D) / 2 + out;
            if (xf)
                put(v, cx + s * o, yy, cz + a, deep, tall, wide, m, c, g.f());
            else
                put(v, cx + a, yy, cz + s * o, wide, tall, deep, m, c, g.f());
        };
        if (b.style == 0) {  // fins on the glass towers
            for (int i = 0; i <= nb; i += 2)
                at(det, -w / 2 + i * cw, y, .16f, b.y1 - y, .35f, .12f, MAT_CHROME, V3(.62f, .66f, .70f));
            continue;
        }
        if (b.style == 3) continue;
        const float *r = WX[b.style];
        float ww = (r[1] - r[0]) * cw, wh = (r[3] - r[2]) * fh;
        for (int f = 0; f < fl; f++)
            for (int i = 0; i < nb; i++) {
                float a = -w / 2 + (i + .5f) * cw, y0 = y + (f + r[2]) * fh, k = g.f();
                at(det, a, y0 - .14f, ww + .34f, .14f, .30f, .08f, MAT_CONCRETE, trim);
                at(det, a, y0 + wh, ww + .30f, .18f, .16f, .03f, MAT_CONCRETE, trim * .92f);
                for (int q = -1; q <= 1; q += 2)
                    at(det, a + q * (ww / 2 + .05f), y0, .10f, wh, .12f, .02f, MAT_CONCRETE, trim);
                if (k < .16f) {  // air conditioner with a rusty bracket
                    at(det, a + .2f, y0 - .72f, .85f, .55f, .42f, .24f, MAT_RUST, V3(.86f, .86f, .82f));
                } else if (k > .84f && b.style == 2) {  // balcony
                    at(det, a, y0 - .5f, cw * .9f, .14f, 1.1f, .55f, MAT_CONCRETE, trim);
                    for (int q = 0; q < 7; q++)
                        at(det, a + (q - 3) * cw * .145f, y0 - .36f, .04f, .85f, .04f, 1.05f, MAT_RUST,
                           V3(.22f, .24f, .26f));
                    at(det, a, y0 + .49f, cw * .9f, .06f, .07f, 1.05f, MAT_RUST, V3(.22f, .24f, .26f));
                }
            }
        if (b.style == 2)
            at(det, w / 2 - .4f, y, .16f, b.y1 - y, .16f, .09f, MAT_RUST, V3(.42f, .40f, .38f));  // drainpipe
    }
}
static void sign(int bx, int bz, float x, float y, float z, float yaw, float size, const char *t, V3 c) {
    Sign s = {x, y, z, yaw, size, t, c, V3(.10f, .11f, .14f), 0};
    signs[bx][bz].push_back(s);
}

static const char *SHOPS[] = {"KELP & CO",  "NOODLE PIER", "TIDE BANK",     "GULL RECORDS", "MOTH & LAMP", "BRINE BAR",
                              "PAPER BOAT", "OLIVE 9",     "HALF MOON TEA", "RIVET TOOLS",  "SALT CINEMA", "BLUE PLUM"};
static const V3 NEON[] = {V3(1, .45f, .35f), V3(.35f, .95f, .85f), V3(1, .80f, .30f), V3(.95f, .55f, .90f),
                          V3(.55f, .85f, 1)};

static void roofClutter(const Building &b, Rng &g) {  // parapet, air units, water tanks
    float t = .35f, h = .9f, y = b.y1;
    col(b.tint, .78f);
    box(b.x0, y, b.z0, b.x1, y + h, b.z0 + t);
    box(b.x0, y, b.z1 - t, b.x1, y + h, b.z1);
    box(b.x0, y, b.z0, b.x0 + t, y + h, b.z1);
    box(b.x1 - t, y, b.z0, b.x1, y + h, b.z1);
    glColor3f(.40f, .40f, .41f);
    glNormal3f(0, 1, 0);
    glVertex3f(b.x0, y + .05f, b.z0);
    glVertex3f(b.x0, y + .05f, b.z1);
    glVertex3f(b.x1, y + .05f, b.z1);
    glVertex3f(b.x1, y + .05f, b.z0);
    int n = 2 + g.i(3);
    float w = b.x1 - b.x0, d = b.z1 - b.z0;
    for (int i = 0; i < n; i++) {
        float x = b.x0 + w * g.range(.2f, .7f), z = b.z0 + d * g.range(.2f, .7f);
        glColor3f(.66f, .67f, .68f);
        box(x, y, z, x + g.range(1.2f, 2.6f), y + g.range(1, 2), z + g.range(1.2f, 2.4f));
    }
    if (g.f() < .35f && w > 9) {
        float x = b.x0 + w * .75f, z = b.z0 + d * .25f;
        glColor3f(.45f, .33f, .24f);
        cylinder(x, y + 2, z, 1.4f, 1.4f, 2.6f, 10);
        cylinder(x, y + 4.6f, z, 1.5f, .1f, .9f, 10);
        glColor3f(.25f, .25f, .26f);
        for (int k = 0; k < 4; k++) {
            float px = x + (k & 1 ? .9f : -.9f), pz = z + (k & 2 ? .9f : -.9f);
            box(px - .08f, y, pz - .08f, px + .08f, y + 2, pz + .08f);
        }
    }
}
static void house(float cx, float cz, float yaw, Rng &g) {
    static const V3 W[] = {V3(.90f, .84f, .72f), V3(.72f, .82f, .84f), V3(.93f, .72f, .60f),
                           V3(.80f, .86f, .74f), V3(.92f, .91f, .88f), V3(.85f, .76f, .84f)};
    static const V3 R[] = {V3(.55f, .28f, .22f), V3(.33f, .36f, .42f), V3(.42f, .33f, .28f)};
    V3 wall = W[g.i(6)], roof = R[g.i(3)];
    bool two = g.f() < .4f;
    float hw = 5, hd = 4, h = two ? 6 : 3.4f;
    V3 f = fwdOf(yaw), s(f.z, 0, -f.x);
    auto Q = [&](float a, float y, float b) { return V3(cx, y, cz) + s * a + f * b; };
    auto obox = [&](float a0, float y0, float b0, float a1, float y1, float b1) {
        V3 in = Q((a0 + a1) / 2, (y0 + y1) / 2, (b0 + b1) / 2);
        quadOut(Q(a0, y0, b0), Q(a1, y0, b0), Q(a1, y1, b0), Q(a0, y1, b0), in);
        quadOut(Q(a0, y0, b1), Q(a1, y0, b1), Q(a1, y1, b1), Q(a0, y1, b1), in);
        quadOut(Q(a0, y0, b0), Q(a0, y0, b1), Q(a0, y1, b1), Q(a0, y1, b0), in);
        quadOut(Q(a1, y0, b0), Q(a1, y0, b1), Q(a1, y1, b1), Q(a1, y1, b0), in);
        quadOut(Q(a0, y1, b0), Q(a1, y1, b0), Q(a1, y1, b1), Q(a0, y1, b1), in);
    };
    material(MAT_PLASTER);
    col(wall);
    obox(-hw, 0, -hd, hw, h, hd);
    V3 in = Q(0, h, 0);
    float e = .6f, rh = 2.3f;
    material(MAT_PLAIN);
    col(roof);
    for (int k = -1; k <= 1; k += 2)
        quadOut(Q(-hw - e, h - .2f, k * (hd + e)), Q(hw + e, h - .2f, k * (hd + e)), Q(hw + e, h + rh, 0),
                Q(-hw - e, h + rh, 0), in);
    col(wall, .93f);
    for (int k = -1; k <= 1; k += 2)
        quadOut(Q(k * hw, h, -hd), Q(k * hw, h, hd), Q(k * hw, h + rh - .25f, 0), Q(k * hw, h + rh - .25f, 0), in);
    glColor3f(.96f, .96f, .94f);
    obox(-2.6f, 0, hd, 2.6f, .3f, hd + 2);
    for (int k = -1; k <= 1; k += 2) obox(k * 2.4f - .1f, 0, hd + 1.75f, k * 2.4f + .1f, 2.6f, hd + 1.95f);
    col(roof, .9f);
    obox(-2.8f, 2.6f, hd, 2.8f, 2.8f, hd + 2.2f);
    col(NEON[g.i(5)], .55f);
    obox(-.5f, .3f, hd, .5f, 2.4f, hd + .06f);
    for (int fl = 0; fl < (two ? 2 : 1); fl++)
        for (int k = -1; k <= 1; k += 2)
            for (int side = -1; side <= 1; side += 2) {
                float y = 1.1f + fl * 2.7f, a = k * 3.4f;
                glColor3f(.97f, .97f, .95f);
                obox(a - .85f, y - .1f, side * hd - .05f, a + .85f, y + 1.35f, side * hd + .05f);
                glColor3f(.24f, .34f, .42f);
                obox(a - .72f, y, side * hd - .08f, a + .72f, y + 1.22f, side * hd + .08f);
            }
    col(roof, .8f);
    obox(2.6f, h, -1.6f, 3.5f, h + 2.8f, -.7f);
    bool turn = std::fabs(f.x) > .5f;
    float ex = turn ? hd : hw, ez = turn ? hw : hd;
    addSolid(cx - ex, cz - ez, cx + ex, cz + ez, h);
}
static void container(float x, float y, float z, V3 c) {
    material(MAT_RUST);
    col(c);
    box(x, y, z, x + 2.4f, y + 2.5f, z + 9);
    col(c, .7f);
    for (int i = 1; i < 9; i++) {
        box(x - .04f, y + .1f, z + i, x + 2.44f, y + 2.4f, z + i + .12f);
    }
}

static void buildBlock(int bx, int bz) {
    Rng g(100 + bx * 17 + bz * 131);
    g.next();
    g.next();
    float X = bx * P + 12, Z = bz * P + 12, S = P - 24;
    Zone zn = zoneOf(bx, bz);
    size_t first = buildings.size();
    glNewList(detailList[bx][bz], GL_COMPILE);
    material(MAT_CONCRETE);
    glBegin(GL_QUADS);
    static const V3 TINT[] = {V3(1, .98f, .94f),    V3(.88f, .93f, 1),    V3(1, .90f, .80f),
                              V3(.92f, .96f, .90f), V3(.98f, .86f, .82f), V3(.80f, .84f, .90f)};
    if (zn == Z_TOWER) {
        bool one = g.f() < .3f;
        int n = one ? 1 : 2;
        float w = one ? 44 : 26;
        for (int i = 0; i < n; i++)
            for (int j = 0; j < n; j++) {
                float x = X + (one ? 6 : i * 30), z = Z + (one ? 6 : j * 30),
                      h = one ? g.range(95, 135) : g.range(34, 92);
                int st = g.f() < .5f ? 0 : g.f() < .5f ? 3 : 1;
                V3 t = TINT[g.i(6)];
                float pod = 4.4f + 3.4f * 3;
                addBuilding(x, z, x + w, z + w, 0, pod, 1, t, true, true);
                roofClutter(buildings.back(), g);
                float in = 2.2f, y = pod;
                int tiers = h > 60 ? 3 : 2;
                for (int k = 0; k < tiers; k++) {
                    float y1 = mix(pod, h, std::pow((k + 1.f) / tiers, .7f));
                    addBuilding(x + in, z + in, x + w - in, z + w - in, y, y1, st, t, false, false);
                    roofClutter(buildings.back(), g);
                    y = y1;
                    in += w * .075f;
                }
                glColor3f(.55f, .57f, .6f);
                cylinder(x + w / 2, y, z + w / 2, .35f, .06f, h * .16f, 6);
                if (g.f() < .8f) {
                    bool side = g.f() < .5f;
                    V3 c = NEON[g.i(5)];
                    const char *s = SHOPS[g.i(12)];
                    if (side)
                        sign(bx, bz, x + w / 2, 4.6f, z - .15f, PI, 1.1f, s, c);
                    else
                        sign(bx, bz, x + w / 2, 4.6f, z + w + .15f, 0, 1.1f, s, c);
                }
            }
    } else if (zn == Z_MID) {
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 2; j++) {
                float x = X + i * 18.8f, z = Z + j * 31, w = i < 2 && g.f() < .6f ? 18.8f : 16.5f, d = g.range(19, 25),
                      h = 4.4f + 3.4f * (2 + g.i(5));
                if (j) z = Z + S - d;
                addBuilding(x, z, x + w, z + d, 0, h, g.f() < .6f ? 2 : 1, TINT[g.i(6)], true, true);
                roofClutter(buildings.back(), g);
                V3 c = NEON[g.i(5)];
                float zz = j ? z + d : z, dir = j ? 1.f : -1.f;
                for (int k = 0; k < 8; k++) {  // striped awning
                    float a = x + 1 + k * (w - 2) / 8, b = a + (w - 2) / 8;
                    if (k & 1)
                        glColor3f(.95f, .94f, .90f);
                    else
                        col(c, .8f);
                    quadOut(V3(a, 3.7f, zz), V3(b, 3.7f, zz), V3(b, 3.1f, zz + dir * 1.5f),
                            V3(a, 3.1f, zz + dir * 1.5f), V3(a, 0, zz));
                }
                sign(bx, bz, x + w / 2, 4.75f, zz + dir * .15f, j ? 0 : PI, 1.05f, SHOPS[g.i(12)], c);
            }
    } else if (zn == Z_HOME) {
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 2; j++) {
                float x = X + 9.5f + i * 18.6f, z = Z + (j ? S - 10 : 10);
                house(x, z, j ? 0 : PI, g);
                if (g.f() < .8f)
                    addTree(x + g.range(-7, 7), Z + S / 2 + g.range(-6, 6), g.i(2), g.range(.8f, 1.15f), g.f() * 6);
                glColor3f(.25f, .42f, .2f);
                float hx = x + 9.1f;
                if (i < 2) box(hx - .4f, 0, j ? Z + S - 18 : Z + 2, hx + .4f, 1.1f, j ? Z + S - 2 : Z + 18);
            }
    } else if (zn == Z_WORKS) {
        bool yard = (bx + bz) % 2;
        float x1 = X + (yard ? 25 : S);
        addBuilding(X, Z, x1, Z + S * .55f, 0, g.range(9, 13), 4, TINT[g.i(6)], false, true);
        roofClutter(buildings.back(), g);
        const Building b = buildings.back();
        glColor3f(.28f, .30f, .33f);
        for (int i = 0; i < 3; i++) box(X + 3 + i * 7, 0, b.z1, X + 8 + i * 7, 4.4f, b.z1 + .12f);
        sign(bx, bz, X + 12, 6.2f, b.z1 + .2f, 0, 1.5f, g.f() < .5f ? "CALDER FREIGHT" : "ORLOP STORAGE",
             V3(1, .85f, .5f));
        static const V3 CC[] = {V3(.75f, .30f, .20f), V3(.16f, .45f, .52f), V3(.85f, .62f, .18f), V3(.35f, .42f, .58f),
                                V3(.55f, .58f, .55f)};
        for (int i = 0; i < 8; i++)
            for (int j = 0; j < (yard ? 4 : 1); j++) {
                float x = yard ? X + 31 + (i % 6) * 4.2f : X + 4 + i * 6.4f, z = yard ? Z + 2 + j * 13.4f : Z + S - 11;
                if (g.f() < .30f || (yard && i > 5)) continue;
                int n = 1 + g.i(3);
                for (int k = 0; k < n; k++) container(x, k * 2.5f, z, CC[g.i(5)]);
                addSolid(x, z, x + 2.4f, z + 9, n * 2.5f);
            }
        if (!yard) {
            for (int i = 0; i < 2; i++) {
                float cx = X + 12 + i * 12;
                glColor3f(.70f, .66f, .62f);
                cylinder(cx, 8, Z + 12, 1.5f, 1.0f, 26, 12);
                glColor3f(.78f, .30f, .24f);
                cylinder(cx, 29, Z + 12, 1.12f, 1.05f, 2.4f, 12);
            }
        }
    } else if (zn == Z_PARK) {
        for (int i = 0; i < 24; i++) {
            float x = X + g.f() * S, z = Z + g.f() * S;
            if (std::fabs(x - X - S / 2) < 5 || std::fabs(z - Z - S / 2) < 5 || dist2d(x, z, X + S / 2, Z + S / 2) < 13)
                continue;
            addTree(x, z, g.i(2), g.range(.9f, 1.5f), g.f() * 6);
        }
        float cx = X + S / 2, cz = Z + S / 2;
        glColor3f(.72f, .71f, .68f);
        cylinder(cx, 0, cz, 5.4f, 5.2f, .7f, 24);
        glColor3f(.25f, .55f, .66f);
        cylinder(cx, .70f, cz, 4.8f, 4.8f, .02f, 24);
        glColor3f(.78f, .77f, .74f);
        cylinder(cx, 0, cz, .7f, .45f, 2.4f, 12);
        cylinder(cx, 2.4f, cz, .4f, 1.7f, .5f, 16);
        addSolid(cx - 4.4f, cz - 4.4f, cx + 4.4f, cz + 4.4f, .8f, false);
        for (int k = -1; k <= 1; k += 2)
            for (int m = -1; m <= 1; m += 2) {
                glColor3f(.50f, .34f, .22f);
                float x = cx + k * 9, z = cz + m * 5.3f;
                box(x - 1.1f, .42f, z - .25f, x + 1.1f, .50f, z + .25f);
                box(x - 1.1f, .55f, z + m * .27f - .04f, x + 1.1f, .95f, z + m * .27f + .04f);
                glColor3f(.2f, .2f, .2f);
                box(x - .9f, 0, z - .2f, x - .8f, .42f, z + .2f);
                box(x + .8f, 0, z - .2f, x + .9f, .42f, z + .2f);
            }
    } else if (zn == Z_PLAZA) {  // the Spindle, a twisting landmark tower
        float cx = X + S / 2, cz = Z + S / 2;
        const int F = 34, K = 8;
        auto R = [](float t) { return 13.5f - 7 * std::sin(t * PI * .55f) + 3.2f * std::pow(t, 3.f); };
        auto V = [&](int f, int k) {
            float t = (float)f / F, a = k * 2 * PI / K + t * 2.4f;
            return V3(cx + std::cos(a) * R(t), f * 4.6f, cz + std::sin(a) * R(t));
        };
        for (int f = 0; f < F; f++)
            for (int k = 0; k < K; k++) {
                V3 a = V(f, k), b = V(f, k + 1), c = V(f + 1, k + 1), d = V(f + 1, k), in(cx, f * 4.6f + 2, cz);
                float m = .22f;
                if (k % 2)
                    glColor3f(.36f, .55f, .62f);
                else
                    glColor3f(.88f, .60f, .40f);
                quadOut(mix(a, d, m), mix(b, c, m), c, d, in);
                glColor3f(.95f, .93f, .88f);
                quadOut(a, b, mix(b, c, m), mix(a, d, m), in);
            }
        glColor3f(.9f, .88f, .84f);
        cylinder(cx, F * 4.6f, cz, 9.7f, 1, 7, 8);
        cylinder(cx, F * 4.6f + 7, cz, .5f, .05f, 22, 6);
        glColor3f(.80f, .78f, .74f);
        cylinder(cx, 0, cz, 17, 16, .5f, 32);
        addSolid(cx - 10.5f, cz - 10.5f, cx + 10.5f, cz + 10.5f, 150);
        for (int i = 0; i < 12; i++) {
            float a = i * PI / 6;
            if (i % 3 == 0) continue;
            addTree(cx + std::cos(a) * 24, cz + std::sin(a) * 24, i % 2, .8f, a);
        }
    } else {  // repaint garage: a drive-through canopy
        float cx = X + S / 2, cz = Z + S / 2;
        glColor3f(.12f, .55f, .60f);
        box(cx - 13, 5.2f, cz - 9, cx + 13, 6.4f, cz + 9);
        glColor3f(.96f, .60f, .20f);
        box(cx - 13.1f, 5.5f, cz - 9.1f, cx + 13.1f, 5.8f, cz + 9.1f);
        glColor3f(.9f, .9f, .9f);
        for (int i = -1; i <= 1; i += 2)
            for (int j = -1; j <= 1; j += 2) {
                box(cx + i * 11 - .3f, 0, cz + j * 7 - .3f, cx + i * 11 + .3f, 5.2f, cz + j * 7 + .3f);
                addSolid(cx + i * 11 - .3f, cz + j * 7 - .3f, cx + i * 11 + .3f, cz + j * 7 + .3f, 5, false);
            }
        addBuilding(X + 2, Z + 2, X + 22, Z + 12, 0, 7.8f, 2, TINT[2], true, true);
        roofClutter(buildings.back(), g);
        sign(bx, bz, cx, 6.7f, cz + 9.1f, 0, 1.9f, "RESPRAY 24H", V3(.35f, .95f, .9f));
        sign(bx, bz, cx, 6.7f, cz - 9.1f, PI, 1.9f, "RESPRAY 24H", V3(.35f, .95f, .9f));
    }
    glEnd();
    glEndList();
    if (bx == 3 && bz == 4) sign(bx, bz, DEPOT.x, 6.6f, 331.6f, PI, 1.7f, "LANTERN COURIERS", V3(1, .72f, .25f));
    if (bx == 2 && bz == 6) sign(bx, bz, CLINIC.x, 6.6f, 491.6f, PI, 1.7f, "GULL ST CLINIC", V3(.5f, 1, .7f));
    if (bx == 4 && bz == 1) sign(bx, bz, STATION.x, 6.6f, 148.4f, 0, 1.7f, "HARBOR PATROL", V3(.6f, .8f, 1));
    for (int lit = 0; lit < 2; lit++) {
        glNewList(lit ? litList[bx][bz] : wallList[bx][bz], GL_COMPILE);
        for (size_t i = first; i < buildings.size(); i++) emitBuilding(buildings[i], lit != 0);
        glEndList();
    }
    std::vector<Inst> base, det;
    Rng ig(500 + bx * 31 + bz * 7);
    for (size_t i = first; i < buildings.size(); i++) instanceBuilding(buildings[i], base, det, ig);
    addBatch(base, det, X + S / 2, Z + S / 2, 46);
    // street furniture
    if (zn != Z_WORKS)
        for (int s = 0; s < 4; s++)
            for (int k = 1; k <= 3; k++) {
                float a = bx * P + 8 + k * 16, x = a, z = bz * P + 8.9f;
                if (s == 1) z = bz * P + P - 8.9f;
                if (s > 1) {
                    z = bz * P + 8 + k * 16;
                    x = bx * P + (s == 2 ? 8.9f : P - 8.9f);
                }
                if (dist2d(x, z, DEPOT.x, DEPOT.z) < 9 || dist2d(x, z, CLINIC.x, CLINIC.z) < 9 ||
                    dist2d(x, z, STATION.x, STATION.z) < 9)
                    continue;
                if (zn == Z_GARAGE && k == 2) continue;
                addTree(x, z, bx <= 1 ? 2 : g.i(2), bx <= 1 ? g.range(.8f, 1.05f) : g.range(.72f, .9f), g.f() * 6);
            }
    for (int s = 0; s < 4; s++)
        for (int k = 0; k < 2; k++) {
            float a = 8 + 8 + k * 48.f, x = bx * P + a, z = bz * P + 8.7f, yaw = PI;
            if (s == 1) {
                z = bz * P + P - 8.7f;
                yaw = 0;
            }
            if (s == 2) {
                z = bz * P + a;
                x = bx * P + 8.7f;
                yaw = -PI / 2;
            }
            if (s == 3) {
                z = bz * P + a;
                x = bx * P + P - 8.7f;
                yaw = PI / 2;
            }
            Prop l = {x, z, yaw, 1, 0, 0, 0};
            lamps.push_back(l);
        }
}

// ---------- ground ----------
static int flatMat = -1;  // -1 writes real texture coordinates, otherwise a material number
static void groundMat(int m, Tex t) {
    if (flatMat >= 0) {
        flatMat = m;
        material(m);
    } else
        glBindTexture(GL_TEXTURE_2D, tex[t]);
}
static void flat(float x0, float z0, float x1, float z1, float s, float y = 0) {
    float c[4][2] = {{x0, z0}, {x0, z1}, {x1, z1}, {x1, z0}};
    glNormal3f(0, 1, 0);
    for (int i = 0; i < 4; i++) {
        if (flatMat < 0) glTexCoord2f(c[i][0] / s, c[i][1] / s);
        glVertex3f(c[i][0], y, c[i][1]);
    }
}
static void buildGround(bool pbr) {
    GLuint &list = pbr ? groundPbr : groundList;
    if (!list) list = glGenLists(1);
    flatMat = pbr ? 0 : -1;
    glNewList(list, GL_COMPILE);
    glEnable(GL_TEXTURE_2D);
    const int R = 180;
    if (pbr) {
        glEndList();
        if (!shorePbr) shorePbr = glGenLists(1);
        glNewList(shorePbr, GL_COMPILE);
    }
    material(MAT_PLAIN);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);  // shallows and surf
    for (int i = 0; i < R; i++) {
        float a = i * 2 * PI / R, b = (i + 1) * 2 * PI / R;
        float e[4] = {26, 5, 2, -1}, al[4] = {0, .55f, .85f, .85f};
        for (int k = 0; k < 3; k++) {
            V3 p = shorePoint(a, e[k]), q = shorePoint(b, e[k]), r = shorePoint(b, e[k + 1]),
               s = shorePoint(a, e[k + 1]);
            V3 c0 = k ? V3(.93f, .97f, .96f) : V3(.45f, .80f, .76f),
               c1 = k < 1 ? V3(.55f, .86f, .80f) : V3(.95f, .97f, .95f);
            glColor4f(c0.x, c0.y, c0.z, al[k]);
            glVertex3f(p.x, 0, p.z);
            glVertex3f(q.x, 0, q.z);
            glColor4f(c1.x, c1.y, c1.z, al[k + 1]);
            glVertex3f(r.x, 0, r.z);
            glVertex3f(s.x, 0, s.z);
        }
    }
    glEnd();
    glDisable(GL_BLEND);
    if (pbr) {
        glEndList();
        glNewList(list, GL_COMPILE);
    }
    glEnable(GL_TEXTURE_2D);
    groundMat(MAT_SAND, T_SAND);
    glBegin(GL_TRIANGLES);
    glNormal3f(0, 1, 0);
    for (int i = 0; i < R; i++) {
        V3 p = shorePoint(i * 2 * PI / R, 0), q = shorePoint((i + 1) * 2 * PI / R, 0);
        glColor3f(.74f, .68f, .56f);
        if (!pbr) glTexCoord2f(p.x / 14, p.z / 14);
        glVertex3f(p.x, 0, p.z);
        if (!pbr) glTexCoord2f(q.x / 14, q.z / 14);
        glVertex3f(q.x, 0, q.z);
        glColor3f(1.25f, 1.25f, 1.25f);
        if (!pbr) glTexCoord2f(CITY / 28, CITY / 28);
        glVertex3f(CITY / 2, 0, CITY / 2);
    }
    glEnd();
    glColor3f(1, 1, 1);
    groundMat(MAT_GRASS, T_GRASS);
    glBegin(GL_QUADS);
    flat(-26, -26, CITY + 26, CITY + 26, 12);
    glEnd();
    groundMat(MAT_CONCRETE, T_CONCRETE);
    glBegin(GL_QUADS);
    flat(CITY, 20, CITY + 47, CITY - 20, 8);
    glEnd();
    groundMat(MAT_PAVE, T_PAVE);
    glBegin(GL_QUADS);
    flat(-12, -12, CITY + 12, CITY + 12, 5);
    glEnd();
    groundMat(MAT_ASPHALT, T_ASPHALT);
    glColor3f(1.1f, 1.1f, 1.1f);
    glBegin(GL_QUADS);
    for (int i = 0; i <= N; i++) {
        for (int j = 0; j < N; j++) {
            flat(i * P - RH, j * P - RH, i * P + RH, j * P + P + (j == N - 1 ? RH : -RH), 9);
            if (i < N) flat(i * P + RH, j * P - RH, i * P + P - RH, j * P + RH, 9);
        }
        flat(std::min(i, N - 1) * P + RH, CITY - RH, std::min(i, N - 1) * P + P - RH, CITY + RH, 9);
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    if (pbr) groundMat(MAT_ROADPAINT, T_ASPHALT);
    glBegin(GL_QUADS);  // lane paint
    for (int i = 0; i <= N; i++)
        for (int j = 0; j < N; j++)
            for (int o = 0; o < 2; o++) {
                float c = i * P, s0 = j * P + 13, s1 = j * P + P - 13;
                auto q = [&](float a0, float b0, float a1, float b1) {
                    if (o)
                        flat(b0, a0, b1, a1, 1);
                    else
                        flat(a0, b0, a1, b1, 1);
                };
                glColor3f(.92f, .70f, .22f);
                q(c - .22f, s0, c - .09f, s1);
                q(c + .09f, s0, c + .22f, s1);
                glColor3f(.80f, .80f, .78f);
                for (float s = s0; s < s1 - 2; s += 6) {
                    q(c - 5.65f, s, c - 5.53f, s + 2.6f);
                    q(c + 5.53f, s, c + 5.65f, s + 2.6f);
                }
                q(o ? c + .3f : c - 5.6f, s1 - .1f, o ? c + 5.6f : c - .3f, s1 + .35f);
                q(o ? c - 5.6f : c + .3f, s0 - .35f, o ? c - .3f : c + 5.6f, s0 + .1f);
                for (float a = -7; a < 7; a += 1.4f) {
                    q(c + a, s0 - 3.9f, c + a + .7f, s0 - 1.2f);
                    q(c + a, s1 + 1.2f, c + a + .7f, s1 + 3.9f);
                }
            }
    glEnd();
    glEnable(GL_TEXTURE_2D);
    for (int bx = 0; bx < N; bx++)
        for (int bz = 0; bz < N; bz++) {
            float x = bx * P + 8, z = bz * P + 8, w = P - 16;
            Zone zn = zoneOf(bx, bz);
            glDisable(GL_TEXTURE_2D);
            glColor3f(.60f, .60f, .58f);
            if (pbr) groundMat(MAT_CONCRETE, T_CONCRETE);
            glBegin(GL_QUADS);
            box(x, 0, z, x + w, .15f, z + w);
            glEnd();
            glEnable(GL_TEXTURE_2D);
            glColor3f(1, 1, 1);
            groundMat(MAT_PAVE, T_PAVE);
            glBegin(GL_QUADS);
            flat(x + .25f, z + .25f, x + w - .25f, z + w - .25f, 5, .15f);
            glEnd();
            bool green = zn == Z_HOME || zn == Z_PARK;
            bool hard = zn == Z_WORKS || zn == Z_GARAGE;
            groundMat(green ? MAT_GRASS : hard ? MAT_CONCRETE : MAT_PAVE, green ? T_GRASS : hard ? T_CONCRETE : T_PAVE);
            if (!green && zn != Z_WORKS && zn != Z_GARAGE) glColor3f(.86f, .85f, .84f);
            glBegin(GL_QUADS);
            flat(x + 4, z + 4, x + w - 4, z + w - 4, green ? 12 : 7, .15f);
            glEnd();
            glColor3f(1, 1, 1);
            if (zn == Z_PARK) {
                float c = x + w / 2, d = z + w / 2;
                groundMat(MAT_SAND, T_SAND);
                glColor3f(.86f, .84f, .82f);
                glBegin(GL_QUADS);
                flat(c - 2.5f, z + 4, c + 2.5f, z + w - 4, 9, .15f);
                flat(x + 4, d - 2.5f, x + w - 4, d + 2.5f, 9, .15f);
                flat(c - 10, d - 10, c + 10, d + 10, 9, .15f);
                glEnd();
                glColor3f(1, 1, 1);
            }
            if (zn == Z_HOME) {
                groundMat(MAT_CONCRETE, T_CONCRETE);
                glBegin(GL_QUADS);
                for (int i = 0; i < 3; i++) {
                    float dx = bx * P + 21.5f + i * 18.6f;
                    flat(dx - 1, z + 4, dx + 1, z + 9, 6, .15f);
                    flat(dx - 1, z + w - 9, dx + 1, z + w - 4, 6, .15f);
                }
                glEnd();
            }
        }
    glDisable(GL_TEXTURE_2D);
    glEndList();
}
static void buildProps() {  // models shared by all maps, then the fixed structures of Port Calder
    if (!lampList) lampList = glGenLists(1);
    glNewList(lampList, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);  // arm reaches along +z
    glColor3f(.23f, .27f, .30f);
    cylinder(0, 0, 0, .16f, .11f, .9f, 8);
    cylinder(0, .9f, 0, .08f, .06f, 5.6f, 6);
    box(-.05f, 6.4f, -.05f, .05f, 6.5f, 1.9f);
    box(-.16f, 6.34f, 1.3f, .16f, 6.5f, 2.2f);
    glColor3f(1, .93f, .75f);
    material(MAT_LAMP);
    box(-.12f, 6.29f, 1.36f, .12f, 6.34f, 2.1f);
    glEnd();
    glEndList();
    if (!tallLampList) tallLampList = glGenLists(1);
    glNewList(tallLampList, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);  // arms reach along +z and -z
    glColor3f(.90f, .91f, .92f);
    cylinder(0, 0, 0, .17f, .15f, .5f, 8);
    cylinder(0, .5f, 0, .11f, .08f, 8.3f, 8);
    glColor3f(.08f, .16f, .52f);
    cylinder(0, 7.5f, 0, .13f, .12f, .8f, 8);
    for (int k = -1; k <= 1; k += 2) {
        static const float Y[] = {7.7f, 8.15f, 8.6f, 8.95f, 9.2f}, Z[] = {.05f, .55f, 1.15f, 1.8f, 2.4f};
        for (int i = 0; i < 4; i++) {
            V3 a(0, Y[i], k * Z[i]), b(0, Y[i + 1], k * Z[i + 1]), u(0, .045f, 0), w(.045f, 0, 0), m = (a + b) * .5f;
            quadOut(a + u - w, b + u - w, b + u + w, a + u + w, m);
            quadOut(a - u - w, b - u - w, b - u + w, a - u + w, m);
            quadOut(a - u + w, b - u + w, b + u + w, a + u + w, m);
            quadOut(a - u - w, b - u - w, b + u - w, a + u - w, m);
        }
        box(-.03f, 7.9f, k > 0 ? .1f : -1.0f, .03f, 7.95f, k > 0 ? 1.0f : -.1f);
    }
    glColor3f(.20f, .22f, .24f);
    for (int k = -1; k <= 1; k += 2) box(-.14f, 9.14f, k > 0 ? 2.2f : -3.1f, .14f, 9.27f, k > 0 ? 3.1f : -2.2f);
    glColor3f(1, .95f, .84f);
    material(MAT_LAMP);
    for (int k = -1; k <= 1; k += 2) box(-.11f, 9.10f, k > 0 ? 2.3f : -3.0f, .11f, 9.14f, k > 0 ? 3.0f : -2.3f);
    glEnd();
    glEndList();
    if (!signalList) signalList = glGenLists(1);
    glNewList(signalList, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    glColor3f(.20f, .22f, .24f);
    cylinder(0, 0, 0, .10f, .08f, 5.4f, 7);
    box(-4.6f, 5.2f, -.06f, 0, 5.32f, .06f);
    glColor3f(.09f, .10f, .10f);
    box(-4.3f, 4.5f, -.14f, -3.85f, 5.75f, .14f);
    box(-.22f, 2.6f, -.18f, .22f, 3.8f, .10f);
    glEnd();
    glEndList();
    if (!rampList) rampList = glGenLists(1);
    if (cityOn) return;
    glNewList(rampList, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    for (const Ramp &r : ramps) {
        V3 f = fwdOf(r.yaw), s(f.z, 0, -f.x), o(r.x, 0, r.z);
        float w = r.wid / 2;
        auto Q = [&](float a, float y, float b) { return o + f * a + s * b + V3(0, y, 0); };
        V3 in = Q(r.len * .7f, r.h * .3f, 0);
        for (int i = 0; i < 6; i++) {
            float a = r.len * i / 6, b = r.len * (i + 1) / 6;
            if (i & 1)
                glColor3f(.93f, .58f, .16f);
            else
                glColor3f(.86f, .85f, .80f);
            quadOut(Q(a, r.h * i / 6, -w), Q(b, r.h * (i + 1) / 6, -w), Q(b, r.h * (i + 1) / 6, w),
                    Q(a, r.h * i / 6, w), in);
        }
        glColor3f(.42f, .33f, .26f);
        for (int k = -1; k <= 1; k += 2)
            quadOut(Q(0, 0, k * w), Q(r.len, 0, k * w), Q(r.len, r.h, k * w), Q(0, 0, k * w), in);
        quadOut(Q(r.len, 0, -w), Q(r.len, 0, w), Q(r.len, r.h, w), Q(r.len, r.h, -w), in);
    }
    glEnd();
    glEndList();
    if (!worksList) worksList = glGenLists(1);
    glNewList(worksList, GL_COMPILE);
    material(MAT_RUST);
    glBegin(GL_QUADS);  // quay cranes and lighthouse
    for (int i = 0; i < 4; i++) {
        float x = CITY + 24, z = 110 + i * 140.f;
        glColor3f(.90f, .52f, .16f);
        for (int a = -1; a <= 1; a += 2)
            for (int b = -1; b <= 1; b += 2) {
                box(x + a * 7 - .5f, 0, z + b * 6 - .5f, x + a * 7 + .5f, 26, z + b * 6 + .5f);
                addSolid(x + a * 7 - .5f, z + b * 6 - .5f, x + a * 7 + .5f, z + b * 6 + .5f, 26, false);
            }
        for (int b = -1; b <= 1; b += 2) {
            box(x - 7, 12, z + b * 6 - .4f, x + 7, 13, z + b * 6 + .4f);
            box(x - 16, 26, z + b * 2.5f - .5f, x + 48, 27.4f, z + b * 2.5f + .5f);
        }
        for (int k = 0; k < 9; k++) box(x - 15 + k * 7.5f, 26.2f, z - 2.5f, x - 14.5f + k * 7.5f, 27, z + 2.5f);
        box(x - 7.5f, 25, z - 6.5f, x + 7.5f, 26.2f, z + 6.5f);
        glColor3f(.85f, .85f, .82f);
        box(x - 14, 27.4f, z - 3, x - 5, 31, z + 3);
        glColor3f(.2f, .2f, .22f);
        box(x + 26, 12, z - .1f, x + 26.2f, 26, z + .1f);
    }
    material(MAT_PLASTER);
    for (int k = 0; k < 6; k++) {
        if (k & 1)
            glColor3f(.16f, .50f, .55f);
        else
            glColor3f(.95f, .94f, .90f);
        cylinder(LIGHTHOUSE.x, k * 5.f, LIGHTHOUSE.z, 4.2f - k * .35f, 3.85f - k * .35f, 5, 20);
    }
    glColor3f(.3f, .3f, .32f);
    cylinder(LIGHTHOUSE.x, 30, LIGHTHOUSE.z, 3, 3, .5f, 20);
    glColor3f(1, .95f, .7f);
    cylinder(LIGHTHOUSE.x, 30.5f, LIGHTHOUSE.z, 1.5f, 1.5f, 3, 12);
    glColor3f(.90f, .45f, .18f);
    cylinder(LIGHTHOUSE.x, 33.5f, LIGHTHOUSE.z, 2.2f, .1f, 2.4f, 16);
    glEnd();
    glEndList();
    addSolid(LIGHTHOUSE.x - 3.4f, LIGHTHOUSE.z - 3.4f, LIGHTHOUSE.x + 3.4f, LIGHTHOUSE.z + 3.4f, 34);
    if (!bladeList) bladeList = glGenLists(1);
    glNewList(bladeList, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    glColor3f(.96f, .97f, .98f);
    for (int i = 0; i < 3; i++) {
        float a = i * 2 * PI / 3, c = std::cos(a), s = std::sin(a);
        glNormal3f(0, 0, 1);
        glVertex3f(-s * 1.2f, c * 1.2f, 0);
        glVertex3f(s * 1.2f, -c * 1.2f, 0);
        glVertex3f(c * 34 + s * .3f, s * 34 - c * .3f, 0);
        glVertex3f(c * 34 - s * .3f, s * 34 + c * .3f, 0);
    }
    glEnd();
    glEndList();
    if (!backList) backList = glGenLists(1);
    glNewList(backList, GL_COMPILE);  // far hills across the water
    Rng g(5);
    float ph[6];
    for (int i = 0; i < 6; i++) ph[i] = g.f() * 6;
    for (int layer = 0; layer < 2; layer++) {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 240; i++) {
            float a = i * 2 * PI / 240, h = 0;
            for (int k = 0; k < 5; k++) h += std::sin(a * (3 + k * 5 + layer * 2) + ph[k]) / (1 + k * .8f);
            h = std::max(0.f, h * 42 + (layer ? 40 : 75)) * smooth(-.35f, .35f, std::sin(a + .6f));
            float R = layer ? 1500 : 1700, m = layer ? .55f : .32f;
            glColor4f(.30f, .40f, .46f, m);
            glVertex3f(std::cos(a) * R, h, std::sin(a) * R);
            glColor4f(.55f, .65f, .70f, m * .3f);
            glVertex3f(std::cos(a) * R, -5, std::sin(a) * R);
        }
        glEnd();
    }
    glEndList();
}
static void buildPort() {  // Port Calder, generated from scratch
    DEPOT = V3(280, 0, 326);
    GARAGE = V3(440, 0, 200);
    CLINIC = V3(200, 0, 486);
    STATION = V3(360, 0, 154);
    clearSolids(-110, -110, CITY + 150, CITY + 150, 20);
    Ramp r[] = {{-34, 200, 0, 13, 7, 3},
                {-34, 440, PI, 13, 7, 3},
                {CITY + 34, 380, 0, 14, 7, 3.6f},
                {300, -30, PI / 2, 12, 7, 2.6f},
                {420, CITY + 30, -PI / 2, 12, 7, 2.6f}};
    ramps.assign(r, r + 5);
    static GLuint first = 0;
    if (!first) first = glGenLists(N * N * 3);
    GLuint base = first;
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            wallList[i][j] = base++;
            litList[i][j] = base++;
            detailList[i][j] = base++;
            signs[i][j].clear();
        }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) buildBlock(i, j);
    Rng g(900);
    for (int i = 0; i < 90; i++) {
        float a = g.f() * 2 * PI;
        V3 p = shorePoint(a, -g.range(14, 32));
        if (p.x > CITY + 12) continue;
        addTree(p.x, p.z, 2, g.range(.85f, 1.25f), g.f() * 6);
    }
    for (int i = 0; i <= N; i++)
        for (int j = 0; j < N; j++)
            for (int d = 0; d < 4; d++)
                for (int k = 0; k < 3; k++) {
                    if (g.f() > .34f) continue;
                    float s = j * P + 24 + k * 15.f, yaw = d * PI / 2;
                    V3 rt = rightOf(yaw);
                    float x = (d % 2 ? s : i * P) + rt.x * KERB, z = (d % 2 ? i * P : s) + rt.z * KERB;
                    if (dist2d(x, z, DEPOT.x, DEPOT.z) < 14 || dist2d(x, z, CLINIC.x, CLINIC.z) < 14 ||
                        dist2d(x, z, STATION.x, STATION.z) < 14 || dist2d(x, z, GARAGE.x, z) < 8)
                        continue;
                    static const int T[] = {0, 0, 1, 1, 1, 2, 3, 4};
                    Spot sp = {x, z, yaw, T[g.i(8)], -1};
                    spots.push_back(sp);
                }
    buildGround(false);
    buildGround(true);
    buildProps();
}

std::string dataPath(const char *folder, const std::string &file) {  // the game may start in bin/ or in the project folder
    static const char *const UP[] = {"", "../", "../../", "../../../"};
    for (const char *d : UP) {
        std::string path = std::string(d) + folder + file;
        if (FILE *f = std::fopen(path.c_str(), "rb")) {
            std::fclose(f);
            return path;
        }
    }
    return "";
}
static std::string mapPath(const std::string &file) { return dataPath("maps/", file); }
void initWorld() {
    std::string list = mapPath("cities.txt");
    if (FILE *f = list.empty() ? 0 : std::fopen(list.c_str(), "r")) {
        char line[160];
        while (std::fgets(line, sizeof line, f)) {  // the first line of the file explains the columns
            std::string t = line;
            if (t[0] == '#' || t.find('|') == std::string::npos) continue;
            t.erase(t.find_last_not_of("\r\n ") + 1);
            std::string part[5] = {"", "", "BANGLADESH", "Dhaka Metro", "by the water"};
            for (int i = 0; i < 5 && !t.empty(); i++) {
                size_t bar = t.find('|');
                part[i] = t.substr(0, bar);
                t = bar == std::string::npos ? "" : t.substr(bar + 1);
            }
            MapInfo m = {part[0] + ".city", part[1], part[2], part[3], part[4]};
            if (!mapPath(m.file).empty()) maps.push_back(m);
        }
        std::fclose(f);
    }
    MapInfo port = {"", "PORT CALDER", "", "", ""};
    maps.push_back(port);
}
bool loadMap(int i) {
    i = std::max(0, std::min(i, (int)maps.size() - 1));
    if (i == mapNow) return true;
    buildings.clear();
    trees.clear();
    lamps.clear();
    ramps.clear();
    spots.clear();
    clearBatches();
    cityClear();
    mapNow = i;
    if (!maps[i].file.empty()) {
        if (cityLoad(mapPath(maps[i].file))) {
            buildProps();
            return true;
        }
        mapNow = (int)maps.size() - 1;
    }
    buildPort();
    return mapNow == i;
}

// ---------- drawing ----------
bool visible(const View &v, float x, float z, float r) {
    float dx = x - v.eye.x, dz = z - v.eye.z, d2 = dx * dx + dz * dz;
    if (d2 < r * r) return true;
    if (d2 > (v.fogEnd + r) * (v.fogEnd + r)) return false;
    float fl = std::sqrt(v.fwd.x * v.fwd.x + v.fwd.z * v.fwd.z);
    if (fl < .5f) return true;
    float a = (dx * v.fwd.x + dz * v.fwd.z) / fl, b = std::fabs(dx * v.fwd.z - dz * v.fwd.x) / fl;
    return b < a * 1.25f + r * 1.65f;
}
void drawSea(float t) {
    if (cityOn) return;
    if (modern) {
        material(MAT_WATER);
        glColor3f(.10f, .34f, .40f);
        glNormal3f(0, 1, 0);
        glBegin(GL_QUADS);
        glVertex3f(-2600, 0, -2600);
        glVertex3f(-2600, 0, 3200);
        glVertex3f(3200, 0, 3200);
        glVertex3f(3200, 0, -2600);
        glEnd();
        return;
    }
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex[T_WATER]);
    glNormal3f(0, 1, 0);
    for (int layer = 0; layer < 2; layer++) {
        float s = layer ? 37.f : 90.f, o = t * (layer ? .035f : -.012f);
        if (layer) {
            glEnable(GL_BLEND);
            glColor4f(.35f, .72f, .80f, .42f);
        } else
            glColor3f(.16f, .50f, .62f);
        glBegin(GL_QUADS);
        for (int i = -8; i < 8; i++)
            for (int j = -8; j < 8; j++) {
                float x = 320 + i * 250.f, z = 320 + j * 250.f;
                for (int k = 0; k < 4; k++) {
                    float px = x + (k == 1 || k == 2 ? 250 : 0), pz = z + (k > 1 ? 250 : 0);
                    glTexCoord2f(px / s + o, pz / s + o * .6f);
                    glVertex3f(px, 0, pz);
                }
            }
        glEnd();
    }
    glDisable(GL_BLEND);
    glDisable(GL_TEXTURE_2D);
}
void drawShallows() {
    if (cityOn) return;
    glDepthFunc(GL_ALWAYS);
    glDepthMask(0);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glCallList(shorePbr);
    glStencilOp(GL_DECR, GL_KEEP, GL_KEEP);
    glDepthMask(1);
    glDepthFunc(GL_LESS);
}
void drawGround(const View &v) {
    if (cityOn) {
        cityDrawGround(v);
        return;
    }
    glCallList(modern ? groundPbr : groundList);
}
void drawShadowsStatic(const View &v, V3 s) {
    if (cityOn) cityDrawShadows(v, s);
    glBegin(GL_QUADS);
    auto shade = [&](float x0, float z0, float x1, float z1, float y0, float y1) {
        V3 c[4] = {V3(x0, 0, z0), V3(x1, 0, z0), V3(x1, 0, z1), V3(x0, 0, z1)};
        V3 a = s * y0, b = s * y1;
        for (int i = 0; i < 4; i++) {
            V3 p = c[i], q = c[(i + 1) % 4];
            glVertex3f(p.x + a.x, .15f, p.z + a.z);
            glVertex3f(q.x + a.x, .15f, q.z + a.z);
            glVertex3f(q.x + b.x, .15f, q.z + b.z);
            glVertex3f(p.x + b.x, .15f, p.z + b.z);
        }
        for (int i = 0; i < 4; i++) glVertex3f(c[i].x + b.x, .15f, c[i].z + b.z);
    };
    if (!cityOn) {
    for (const Building &b : buildings)
        if (dist2d((b.x0 + b.x1) / 2, (b.z0 + b.z1) / 2, v.eye.x, v.eye.z) < 420)
            shade(b.x0, b.z0, b.x1, b.z1, b.y0, b.y1);
    for (const Box3 &b : solids)
        if (b.big && b.y1 < 9 && dist2d(b.x0, b.z0, v.eye.x, v.eye.z) < 260) shade(b.x0, b.z0, b.x1, b.z1, 0, b.y1);
    float cx = 3.5f * P;
    for (int k = 0; k < 10; k++) {
        float r = 11.5f - 3.5f * std::sin(k * .19f);
        shade(cx - r, cx - r, cx + r, cx + r, k * 15.6f, k * 15.6f + 15.6f);
    }
    shade(LIGHTHOUSE.x - 3, LIGHTHOUSE.z - 3, LIGHTHOUSE.x + 3, LIGHTHOUSE.z + 3, 0, 34);
    }
    glEnd();
    float m[16] = {1, 0, 0, 0, s.x, 0, s.z, 0, 0, 0, 1, 0, 0, .15f, 0, 1};
    for (const Prop &p : trees) {
        if (!visible(v, p.x, p.z, 14) || dist2d(p.x, p.z, v.eye.x, v.eye.z) > 170) continue;
        glPushMatrix();
        glTranslatef(p.x, 0, p.z);
        glMultMatrixf(m);
        glRotatef(deg(p.yaw), 0, 1, 0);
        glScalef(p.scale, p.scale, p.scale);
        drawTree(p.kind);
        glPopMatrix();
    }
    for (const Prop &p : lamps) {
        if (p.fall > 0 || !visible(v, p.x, p.z, 8) || dist2d(p.x, p.z, v.eye.x, v.eye.z) > 110) continue;
        glPushMatrix();
        glTranslatef(p.x, 0, p.z);
        glMultMatrixf(m);
        glRotatef(deg(p.yaw), 0, 1, 0);
        glCallList(p.kind ? tallLampList : lampList);
        glPopMatrix();
    }
}
void drawBuildings(const View &v, float night) {
    if (cityOn) {
        cityDrawBuildings(v, night);
        return;
    }
    glEnable(GL_TEXTURE_2D);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (visible(v, i * P + 40, j * P + 40, 46)) glCallList(wallList[i][j]);
    glDisable(GL_TEXTURE_2D);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (visible(v, i * P + 40, j * P + 40, 46)) glCallList(detailList[i][j]);
    glDisable(GL_LIGHTING);
    if (night > .02f) {  // lit windows are added on top of the same walls
        float black[4] = {0, 0, 0, 1}, fog[4];
        glGetFloatv(GL_FOG_COLOR, fog);
        glFogfv(GL_FOG_COLOR, black);
        glEnable(GL_TEXTURE_2D);
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE);
        glDepthFunc(GL_LEQUAL);
        glDepthMask(GL_FALSE);
        glColor3f(night * .85f, night * .85f, night * .85f);
        for (int i = 0; i < N; i++)
            for (int j = 0; j < N; j++)
                if (visible(v, i * P + 40, j * P + 40, 46)) glCallList(litList[i][j]);
        glDepthMask(GL_TRUE);
        glDisable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glDisable(GL_TEXTURE_2D);
        glFogfv(GL_FOG_COLOR, fog);
    }
    drawSigns(v, night);
    glEnable(GL_LIGHTING);
}
void drawDetails(const View &v) {
    if (cityOn) {
        cityDrawDetails(v);
        return;
    }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (visible(v, i * P + 40, j * P + 40, 46)) glCallList(detailList[i][j]);
}
void drawSign(const Sign &s, float d, float night) {
    float w = 0;
    for (const char *c = s.text; *c; c++) w += glutStrokeWidth(GLUT_STROKE_ROMAN, *c);
    float k = s.size / 119.05f;
    glPushMatrix();
    glTranslatef(s.x, s.y, s.z);
    glRotatef(deg(s.yaw), 0, 1, 0);
    float hw = std::max(w * k / 2 + .35f, s.wide / 2);
    if (s.wide > 0 && w * k > s.wide - .5f) k *= (s.wide - .5f) / (w * k);
    if (s.wide > 0) hw = s.wide / 2;
    fx(1 + (s.wide > 0 ? 1.1f * night : 0), true);
    col(s.back);
    glBegin(GL_QUADS);
    glVertex3f(-hw, -.35f * s.size, 0);
    glVertex3f(hw, -.35f * s.size, 0);
    glVertex3f(hw, 1.35f * s.size, 0);
    glVertex3f(-hw, 1.35f * s.size, 0);
    glEnd();
    if (d < 130) {
        glTranslatef(-w * k / 2, 0, .06f);
        glScalef(k, k, k);
        col(s.color, .75f + .25f * night);
        fx(s.wide > 0 ? 1.1f + 3 * night : 2.2f + 5.5f * night, true);
        glLineWidth(clampf(110 * s.size / std::max(d, 1.f), 1, 6) * std::max(lineScale, .5f));
        for (const char *c = s.text; *c; c++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *c);
    }
    glPopMatrix();
}
void drawSigns(const View &v, float night) {
    if (cityOn) {
        cityDrawSigns(v, night);
        return;
    }
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++)
            if (visible(v, i * P + 40, j * P + 40, 46))
                for (const Sign &s : signs[i][j]) {
                    float d = dist2d(s.x, s.z, v.eye.x, v.eye.z);
                    if (d < 190) drawSign(s, d, night);
                }
}
static const float CX[4] = {1, 1, -1, -1}, CZ[4] = {-1, 1, 1, -1};
static void signalPose(int i, int j, int d, float &x, float &z) {
    V3 f = fwdOf(d * PI / 2), r = rightOf(d * PI / 2);
    x = i * P + f.x * 8.8f + r.x * 8.8f;
    z = j * P + f.z * 8.8f + r.z * 8.8f;
}
void drawProps(const View &v, float t) {
    (void)CX;
    (void)CZ;
    for (const Prop &p : trees) {
        if (!visible(v, p.x, p.z, 6) || dist2d(p.x, p.z, v.eye.x, v.eye.z) > (cityOn ? 260 : 420)) continue;
        glPushMatrix();
        glTranslatef(p.x, p.y + .1f, p.z);
        glRotatef(deg(p.yaw), 0, 1, 0);
        glScalef(p.scale, p.scale, p.scale);
        drawTree(p.kind);
        glPopMatrix();
    }
    for (const Prop &p : lamps) {
        if (!visible(v, p.x, p.z, 6) || dist2d(p.x, p.z, v.eye.x, v.eye.z) > 260) continue;
        glPushMatrix();
        glTranslatef(p.x, p.y + .1f, p.z);
        if (p.fall > 0) {
            V3 a(std::cos(p.fallYaw), 0, -std::sin(p.fallYaw));
            glRotatef(p.fall * 86, a.x, 0, a.z);
        }
        glRotatef(deg(p.yaw), 0, 1, 0);
        glCallList(p.kind ? tallLampList : lampList);
        glPopMatrix();
    }
    if (cityOn) {
        cityDrawSignals(v);
        return;
    }
    for (int i = 0; i <= N; i++)
        for (int j = 0; j <= N; j++) {
            if (!visible(v, i * P, j * P, 14) || dist2d(i * P, j * P, v.eye.x, v.eye.z) > 230) continue;
            for (int d = 0; d < 4; d++) {
                float x, z;
                signalPose(i, j, d, x, z);
                glPushMatrix();
                glTranslatef(x, .1f, z);
                glRotatef(d * 90 + 180, 0, 1, 0);
                glCallList(signalList);
                glPopMatrix();
            }
        }
    glCallList(rampList);
    glCallList(worksList);
    material(MAT_PLAIN);
    for (int i = 0; i < 7; i++) {
        float x = -420 - (i % 2) * 90.f, z = -60 + i * 130.f;
        glBegin(GL_QUADS);
        glColor3f(.95f, .96f, .97f);
        cylinder(x, -1, z, 2.2f, 1.2f, 72, 10);
        box(x - 3, 70, z - 1.2f, x + 3.4f, 72.6f, z + 1.2f);
        glEnd();
        glPushMatrix();
        glTranslatef(x + 3.6f, 71.2f, z);
        glRotatef(90, 0, 1, 0);
        glRotatef(t * 40 + i * 47, 0, 0, 1);
        glCallList(bladeList);
        glPopMatrix();
    }
}
void drawPropGlows(const View &v, float t, float night) {
    static const V3 LC[3] = {V3(.25f, 1, .55f), V3(1, .75f, .2f), V3(1, .25f, .18f)};
    glBegin(GL_QUADS);
    if (cityOn) {
        citySignalGlows(v, t, night);
        airportGlows(v, night, t);
        flyerGlows(v, night, t, G.fly >= 0 && G.firstPerson() ? G.fly : -1);
    }
    for (int i = 0; i <= N && !cityOn; i++)
        for (int j = 0; j <= N; j++) {
            if (!visible(v, i * P, j * P, 14) || dist2d(i * P, j * P, v.eye.x, v.eye.z) > 230) continue;
            for (int d = 0; d < 4; d++) {
                V3 f = fwdOf(d * PI / 2);
                if (dot(f, V3(i * P, 0, j * P) - V3(v.eye.x, 0, v.eye.z)) < -4) continue;
                float x, z;
                signalPose(i, j, d, x, z);
                int s = lightFor(i, j, d, t);
                V3 lt = rightOf(d * PI / 2) * -4.07f - f * .2f;
                for (int k = 0; k < 2; k++) {
                    billboard(V3(x + lt.x, 4.8f + s * .35f, z + lt.z), k ? .9f : .2f,
                              k ? LC[s] : mix(LC[s], V3(1, 1, 1), .4f), k ? .35f + .4f * night : 1, v.right, v.up);
                    billboard(V3(x - f.x * .2f, 2.85f + s * .30f, z - f.z * .2f), k ? .6f : .16f, LC[s],
                              k ? .3f + .3f * night : 1, v.right, v.up);
                }
            }
        }
    if (night > .05f)
        for (const Prop &p : lamps) {
            if (p.fall > 0 || !visible(v, p.x, p.z, 4)) continue;
            float d = dist2d(p.x, p.z, v.eye.x, v.eye.z);
            if (d > 480) continue;
            V3 f = fwdOf(p.yaw);
            for (int k = p.kind ? -1 : 1; k <= 1; k += 2) {
                float o = p.kind ? k * 2.65f : 1.75f;
                billboard(V3(p.x + f.x * o, p.y + (p.kind ? 9.05f : 6.3f), p.z + f.z * o), 1.7f + d * .006f, p.kind ? V3(1, .92f, .76f) : V3(1, .80f, .50f), .55f * night,
                          v.right, v.up);
            }
        }
    if (night > .05f && !cityOn) {
        float a = t * .7f;
        V3 c(LIGHTHOUSE.x, 32, LIGHTHOUSE.z), f = fwdOf(a), r = rightOf(a);
        billboard(c, 9, V3(1, .95f, .75f), night, v.right, v.up);
        for (int k = -1; k <= 1; k += 2) {
            V3 e = c + f * (k * 170.f);
            glColor4f(1, .95f, .75f, .30f * night);
            glTexCoord2f(.5f, .3f);
            glVertex3f(c.x - r.x, c.y, c.z - r.z);
            glTexCoord2f(.5f, .7f);
            glVertex3f(c.x + r.x, c.y, c.z + r.z);
            glTexCoord2f(1, .7f);
            glVertex3f(e.x + r.x * 14, e.y, e.z + r.z * 14);
            glTexCoord2f(1, .3f);
            glVertex3f(e.x - r.x * 14, e.y, e.z - r.z * 14);
        }
        billboard(V3(280, 187, 280), 5, V3(1, .35f, .3f), night * (.5f + .5f * std::sin(t * 2.5f)), v.right, v.up);
    }
    glEnd();
}
void drawLampPools(const View &v, float night) {
    glBegin(GL_QUADS);
    glColor4f(1, .74f, .42f, .52f * night);
    for (const Prop &p : lamps) {
        if (p.fall > 0 || p.y > .1f || !visible(v, p.x, p.z, 10) || dist2d(p.x, p.z, v.eye.x, v.eye.z) > 380) continue;
        V3 f = fwdOf(p.yaw);
        float r = p.kind ? 14.f : 9.5f, o = p.kind ? 0.f : 2.f, x = p.x + f.x * o, z = p.z + f.z * o;
        glTexCoord2f(0, 0);
        glVertex3f(x - r, .15f, z - r);
        glTexCoord2f(0, 1);
        glVertex3f(x - r, .15f, z + r);
        glTexCoord2f(1, 1);
        glVertex3f(x + r, .15f, z + r);
        glTexCoord2f(1, 0);
        glVertex3f(x + r, .15f, z - r);
    }
    glEnd();
}
void drawBackdrop(V3, V3) {
    if (cityOn) return;  // no hills around Dhaka
    glCallList(backList);
}
