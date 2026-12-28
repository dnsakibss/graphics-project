// Car lamps. Each lamp is an outline seen from straight ahead or behind. It is cut out of the car's own
// surface when the model loads, so the light has the shape of the real lamp and follows its curve.
#include "carlamps.h"
#include "city.h"
#include "render.h"

enum LampPart { L_HEAD, L_TAIL, L_BLINK_F, L_BLINK_R, L_REVERSE, L_PARTS };
struct Outline {
    int type, part, n;  // n corners as x, y pairs, or n = 1 for a circle: x, y, radius
    float p[12];
    bool cover;  // the model has no proper lens here, so draw one
};
// Metres from the middle of the car and up from the road, for one side. The other side mirrors it.
static const Outline OUTLINES[] = {
    {C_LUXURY, L_HEAD, 6, {.38f, .54f, .43f, .67f, .63f, .70f, .77f, .67f, .75f, .59f, .67f, .555f}, true},
    {C_LUXURY, L_TAIL, 6, {.38f, .84f, .425f, .73f, .47f, .70f, .72f, .70f, .705f, .81f, .62f, .905f}, true},
    {C_LUXURY, L_BLINK_R, 4, {.51f, .82f, .70f, .81f, .62f, .895f, .51f, .865f}, true},
    {C_LUXURY, L_REVERSE, 4, {.40f, .79f, .49f, .79f, .49f, .86f, .40f, .835f}, true},
    {C_SEDAN, L_HEAD, 6, {.47f, .61f, .53f, .745f, .59f, .78f, .86f, .81f, .86f, .70f, .72f, .655f}, true},
    {C_SEDAN, L_TAIL, 5, {.405f, .775f, .48f, .95f, .80f, .975f, .82f, .855f, .67f, .81f}, true},
    {C_SEDAN, L_BLINK_R, 4, {.66f, .90f, .80f, .91f, .80f, .95f, .66f, .94f}, true},
    {C_SEDAN, L_REVERSE, 4, {.49f, .90f, .64f, .91f, .64f, .945f, .51f, .935f}, true},
    {C_VAN, L_HEAD, 1, {.48f, .92f, .078f}, false},
    {C_VAN, L_BLINK_F, 4, {.40f, .605f, .545f, .605f, .545f, .66f, .40f, .66f}, true},
    {C_VAN, L_TAIL, 4, {.577f, .93f, .685f, .93f, .685f, 1.065f, .577f, 1.065f}, true},
    {C_VAN, L_BLINK_R, 4, {.577f, .86f, .685f, .86f, .685f, .93f, .577f, .93f}, true},
    {C_VAN, L_REVERSE, 4, {.577f, .79f, .685f, .79f, .685f, .86f, .577f, .86f}, true},
    {C_CIVIC, L_HEAD, 6, {.35f, .56f, .41f, .61f, .65f, .62f, .74f, .60f, .77f, .52f, .38f, .51f}, true},
    {C_CIVIC, L_TAIL, 6, {.35f, .73f, .405f, .80f, .71f, .80f, .78f, .74f, .775f, .65f, .395f, .65f}, true},
    {C_CIVIC, L_BLINK_R, 4, {.64f, .66f, .765f, .66f, .765f, .72f, .64f, .72f}, true},
    {C_CIVIC, L_REVERSE, 4, {.50f, .66f, .62f, .66f, .62f, .72f, .50f, .72f}, true},
    {C_TAXI, L_HEAD, 4, {.365f, .55f, .365f, .71f, .67f, .71f, .67f, .555f}, false},
    {C_TAXI, L_BLINK_F, 4, {.675f, .555f, .675f, .71f, .745f, .70f, .765f, .55f}, true},
    {C_TAXI, L_TAIL, 4, {.42f, .70f, .42f, .84f, .735f, .84f, .76f, .70f}, false},
    {C_TAXI, L_BLINK_R, 4, {.53f, .63f, .53f, .695f, .76f, .695f, .77f, .63f}, false},
    {C_TAXI, L_REVERSE, 4, {.425f, .635f, .53f, .635f, .53f, .695f, .425f, .695f}, false},
    {C_CRV, L_HEAD, 5, {.455f, .885f, .83f, .975f, .83f, .90f, .675f, .84f, .51f, .795f}, true},
    {C_CRV, L_TAIL, 5, {.24f, 1.10f, .625f, 1.16f, .79f, 1.14f, .79f, 1.035f, .37f, 1.035f}, true},
    {C_CRV, L_BLINK_R, 4, {.66f, 1.04f, .78f, 1.04f, .78f, 1.08f, .66f, 1.08f}, true},
    {C_CRV, L_REVERSE, 4, {.42f, 1.04f, .55f, 1.04f, .55f, 1.07f, .42f, 1.07f}, true},
    {C_WAGON, L_HEAD, 6, {.51f, .62f, .525f, .775f, .63f, .81f, .75f, .81f, .76f, .73f, .695f, .63f}, false},
    {C_WAGON, L_TAIL, 5, {.63f, .81f, .63f, .92f, .75f, .965f, .82f, .875f, .815f, .81f}, false},
    {C_WAGON, L_TAIL, 4, {.64f, .63f, .64f, .69f, .81f, .69f, .79f, .65f}, false},
    {C_WAGON, L_BLINK_R, 4, {.655f, .755f, .655f, .80f, .79f, .80f, .79f, .755f}, false},
    {C_WAGON, L_REVERSE, 4, {.655f, .70f, .655f, .745f, .785f, .75f, .785f, .705f}, false},
    {C_FIT, L_HEAD, 5, {.40f, .66f, .42f, .76f, .765f, .84f, .785f, .755f, .52f, .64f}, true},
    {C_FIT, L_TAIL, 5, {.54f, .79f, .58f, .905f, .68f, 1.04f, .765f, 1.02f, .725f, .84f}, true},
    {C_FIT, L_TAIL, 4, {.55f, 1.07f, .53f, 1.29f, .60f, 1.27f, .76f, 1.03f}, true},
    {C_FIT, L_BLINK_R, 4, {.60f, .92f, .66f, 1.02f, .715f, 1.01f, .69f, .92f}, true},
    {C_FIT, L_REVERSE, 4, {.565f, .81f, .59f, .89f, .68f, .89f, .665f, .825f}, true},
    {C_POLICE, L_HEAD, 5, {.485f, .955f, .52f, 1.02f, .79f, 1.095f, .805f, .985f, .74f, .955f}, false},
    {C_POLICE, L_TAIL, 4, {.31f, 1.195f, .71f, 1.24f, .71f, 1.13f, .575f, 1.13f}, false},
    {C_POLICE, L_TAIL, 4, {.66f, 1.12f, .66f, 1.24f, .815f, 1.205f, .81f, 1.12f}, false},
    {C_POLICE, L_BLINK_R, 4, {.67f, 1.075f, .67f, 1.12f, .81f, 1.12f, .81f, 1.075f}, false},
    {C_POLICE, L_REVERSE, 4, {.61f, .535f, .61f, .575f, .78f, .58f, .78f, .535f}, false},
    {C_PICKUP, L_HEAD, 4, {.52f, .80f, .59f, 1.015f, .77f, 1.02f, .77f, .82f}, false},
    {C_PICKUP, L_BLINK_F, 4, {.775f, .835f, .775f, 1.02f, .86f, 1.02f, .875f, .83f}, false},
    {C_PICKUP, L_TAIL, 4, {.75f, .85f, .745f, 1.01f, .845f, 1.0f, .895f, .85f}, false},
    {C_PICKUP, L_BLINK_R, 4, {.75f, .76f, .75f, .85f, .895f, .85f, .90f, .76f}, false},
    {C_PICKUP, L_REVERSE, 4, {.75f, .68f, .75f, .75f, .90f, .75f, .905f, .68f}, false},
    {C_SUV, L_HEAD, 5, {.52f, .97f, .54f, 1.07f, .87f, 1.08f, .92f, 1.0f, .85f, .965f}, false},
    {C_SUV, L_BLINK_F, 4, {.845f, .91f, .86f, .965f, .92f, .98f, .925f, .91f}, true},
    {C_SUV, L_TAIL, 5, {.47f, 1.045f, .545f, 1.22f, .86f, 1.245f, .915f, 1.18f, .915f, 1.045f}, true},
    {C_SUV, L_BLINK_R, 4, {.785f, .985f, .785f, 1.04f, .915f, 1.04f, .915f, .985f}, true},
    {C_SUV, L_REVERSE, 4, {.785f, .635f, .785f, .735f, .905f, .735f, .905f, .635f}, true},
    {C_COMPACT, L_HEAD, 6, {.48f, .675f, .535f, .81f, .74f, .87f, .795f, .805f, .785f, .72f, .70f, .695f}, false},
    {C_COMPACT, L_TAIL, 5, {.60f, 1.195f, .67f, 1.16f, .755f, .965f, .78f, .795f, .59f, .765f}, true},
    {C_COMPACT, L_BLINK_R, 4, {.60f, .94f, .60f, 1.0f, .742f, 1.0f, .757f, .94f}, true},
    {C_COMPACT, L_REVERSE, 4, {.60f, .80f, .60f, .86f, .768f, .86f, .775f, .80f}, true},
    {C_SPORT, L_HEAD, 1, {.42f, .615f, .062f}, false},
    {C_SPORT, L_HEAD, 1, {.54f, .615f, .034f}, false},
    {C_SPORT, L_BLINK_F, 4, {.545f, .425f, .545f, .475f, .68f, .475f, .68f, .425f}, true},
    {C_SPORT, L_TAIL, 1, {.357f, .80f, .036f}, false},
    {C_SPORT, L_TAIL, 1, {.465f, .80f, .036f}, false},
    {C_SPORT, L_BLINK_R, 1, {.568f, .80f, .036f}, false},
    {C_SPORT, L_REVERSE, 1, {.25f, .80f, .036f}, false},
    {C_SWIFT, L_HEAD, 6, {.467f, .725f, .555f, .845f, .76f, .885f, .775f, .79f, .72f, .68f, .52f, .67f}, false},
    {C_SWIFT, L_BLINK_F, 1, {.545f, .735f, .035f}, false},
    {C_SWIFT, L_TAIL, 6, {.50f, .82f, .60f, .995f, .715f, 1.02f, .78f, .95f, .785f, .745f, .54f, .745f}, false},
    {C_SWIFT, L_BLINK_R, 4, {.555f, .755f, .545f, .81f, .78f, .81f, .78f, .755f}, true},
    {C_SWIFT, L_REVERSE, 4, {.545f, .855f, .56f, .895f, .71f, .895f, .70f, .855f}, true},
    {C_CROSS, L_HEAD, 4, {.43f, .68f, .50f, .80f, .795f, .825f, .815f, .71f}, true},
    {C_CROSS, L_BLINK_F, 4, {.51f, .85f, .56f, .94f, .82f, 1.025f, .84f, .90f}, true},
    {C_CROSS, L_TAIL, 5, {.335f, 1.19f, .655f, 1.225f, .84f, 1.11f, .845f, 1.055f, .565f, 1.055f}, true},
    {C_CROSS, L_BLINK_R, 4, {.70f, 1.07f, .70f, 1.115f, .82f, 1.11f, .83f, 1.07f}, true},
    {C_CROSS, L_REVERSE, 4, {.55f, 1.07f, .53f, 1.105f, .67f, 1.11f, .67f, 1.07f}, true},
};
struct Bulb {
    int type;
    float x, y, r;
};
static const Bulb BULBS[] = {  // the bright spots inside the headlights
    {C_LUXURY, .53f, .625f, .046f},  {C_LUXURY, .66f, .63f, .042f},  {C_SEDAN, .66f, .72f, .042f}, {C_SEDAN, .775f, .745f, .036f},
    {C_VAN, .48f, .92f, .072f},      {C_CIVIC, .48f, .565f, .036f},  {C_CIVIC, .60f, .57f, .036f}, {C_TAXI, .52f, .63f, .055f},
    {C_CRV, .585f, .865f, .026f},    {C_CRV, .67f, .885f, .026f},    {C_CRV, .755f, .91f, .026f},  {C_WAGON, .625f, .735f, .042f},
    {C_FIT, .51f, .71f, .032f},      {C_FIT, .62f, .742f, .032f},    {C_POLICE, .715f, 1.0f, .032f}, {C_POLICE, .60f, .98f, .026f},
    {C_PICKUP, .67f, .915f, .055f},  {C_SUV, .645f, 1.01f, .040f},   {C_SUV, .79f, 1.015f, .040f}, {C_COMPACT, .56f, .74f, .045f},
    {C_COMPACT, .67f, .74f, .030f},  {C_COMPACT, .74f, .745f, .030f}, {C_SPORT, .42f, .615f, .055f}, {C_SPORT, .54f, .615f, .030f},
    {C_SWIFT, .645f, .77f, .034f},   {C_CROSS, .57f, .745f, .032f},  {C_CROSS, .69f, .755f, .032f}};

struct Glow {
    V3 p;
    float k;  // 1 next to a bulb
};
struct LampSet {
    std::vector<Glow> part[L_PARTS];  // triangles
    V3 at[2];                         // middle of a front and a rear lamp
    GLuint lens;
    bool ready;
};
static LampSet sets[C_TYPES];

// ---------- cutting lamps out of the bodywork ----------
typedef std::vector<V3> Poly;
static Poly outline(const float *p, int n, float grow) {
    Poly o;
    if (n == 1)
        for (int i = 0; i < 16; i++) o.push_back(V3(p[0] + std::cos(i * PI / 8) * (p[2] + grow), p[1] + std::sin(i * PI / 8) * (p[2] + grow), 0));
    else
        for (int i = 0; i < n; i++) o.push_back(V3(p[i * 2], p[i * 2 + 1], 0));
    float area = 0;
    for (size_t i = 0; i < o.size(); i++) {
        const V3 &a = o[i], &b = o[(i + 1) % o.size()];
        area += a.x * b.y - b.x * a.y;
    }
    if (area < 0) std::reverse(o.begin(), o.end());
    return o;
}
static Poly clip(Poly s, const Poly &o) {  // both seen along z
    for (size_t i = 0; i < o.size() && !s.empty(); i++) {
        V3 a = o[i], e = o[(i + 1) % o.size()] - a;
        Poly r;
        for (size_t k = 0; k < s.size(); k++) {
            const V3 &p = s[k], &q = s[(k + 1) % s.size()];
            float dp = e.x * (p.y - a.y) - e.y * (p.x - a.x), dq = e.x * (q.y - a.y) - e.y * (q.x - a.x);
            if (dp >= 0) r.push_back(p);
            if ((dp >= 0) != (dq >= 0)) r.push_back(mix(p, q, dp / (dp - dq)));
        }
        s.swap(r);
    }
    return s;
}
static void split(V3 a, V3 b, V3 c, std::vector<V3> &out, int depth = 0) {
    float ab = len(a - b), bc = len(b - c), ca = len(c - a), m = std::max(ab, std::max(bc, ca));
    if (m < .07f || depth > 7) {
        out.push_back(a);
        out.push_back(b);
        out.push_back(c);
    } else if (ab == m) {
        split(a, (a + b) * .5f, c, out, depth + 1);
        split((a + b) * .5f, b, c, out, depth + 1);
    } else if (bc == m) {
        split(a, b, (b + c) * .5f, out, depth + 1);
        split(a, (b + c) * .5f, c, out, depth + 1);
    } else {
        split(a, b, (c + a) * .5f, out, depth + 1);
        split((c + a) * .5f, b, c, out, depth + 1);
    }
}
static std::vector<V3> cut(const std::vector<V3> &tris, const Poly &o, float end, float lift, bool fine) {
    std::vector<V3> out;
    float x0 = 9, x1 = -9, y0 = 9, y1 = -9;
    for (const V3 &p : o) {
        x0 = std::min(x0, p.x);
        x1 = std::max(x1, p.x);
        y0 = std::min(y0, p.y);
        y1 = std::max(y1, p.y);
    }
    for (int side = -1; side <= 1; side += 2)
        for (size_t i = 0; i + 2 < tris.size(); i += 3) {
            Poly t(3);
            float tx0 = 9, tx1 = -9, ty0 = 9, ty1 = -9;
            for (int k = 0; k < 3; k++) {
                t[k] = V3(tris[i + k].x * side, tris[i + k].y, tris[i + k].z);
                tx0 = std::min(tx0, t[k].x);
                tx1 = std::max(tx1, t[k].x);
                ty0 = std::min(ty0, t[k].y);
                ty1 = std::max(ty1, t[k].y);
            }
            if (t[0].z * end < .8f || tx1 < x0 || tx0 > x1 || ty1 < y0 || ty0 > y1) continue;
            V3 n = norm(cross(t[1] - t[0], t[2] - t[0]));
            if (n.z * end < 0) n = n * -1;
            if (n.z * end < .06f) continue;
            t = clip(t, o);
            for (size_t k = 1; k + 1 < t.size(); k++) {
                std::vector<V3> small;
                if (fine)
                    split(t[0], t[k], t[k + 1], small);
                else {
                    small.push_back(t[0]);
                    small.push_back(t[k]);
                    small.push_back(t[k + 1]);
                }
                for (V3 p : small) {
                    p = p + n * lift;
                    out.push_back(V3(p.x * side, p.y, p.z));
                }
            }
        }
    return out;
}
static void lensPart(const std::vector<V3> &t, V3 c, int mat) {
    material(mat);
    col(c);
    for (size_t i = 0; i + 2 < t.size(); i += 3) {
        V3 n = norm(cross(t[i + 1] - t[i], t[i + 2] - t[i]));
        if (n.z * t[i].z < 0) n = n * -1;
        glNormal3f(n.x, n.y, n.z);
        for (int k = 0; k < 3; k++) glVertex3f(t[i + k].x, t[i + k].y, t[i + k].z);
    }
}
void buildLamps(int type, const std::vector<V3> &tris) {
    static const V3 LENS[L_PARTS] = {V3(.17f, .18f, .20f), V3(.50f, .015f, .02f), V3(.80f, .36f, .06f), V3(.62f, .22f, .03f), V3(.78f, .78f, .76f)};
    LampSet &s = sets[type];
    s.lens = glGenLists(1);
    glNewList(s.lens, GL_COMPILE);
    glBegin(GL_TRIANGLES);
    bool blinkF = false, coverF = false;
    const Outline *head = 0;
    for (const Outline &o : OUTLINES) {
        if (o.type != type) continue;
        float end = o.part == L_HEAD || o.part == L_BLINK_F ? 1.f : -1.f, lift = o.part == L_HEAD || o.part == L_TAIL ? .004f : .006f;
        Poly shape = outline(o.p, o.n, 0);
        if (o.cover) lensPart(cut(tris, shape, end, lift, false), LENS[o.part], MAT_GLASS);
        for (const V3 &p : cut(tris, shape, end, lift + .003f, true)) {
            Glow g = {p, 1};
            if (o.part == L_HEAD) {
                float d = 9;
                for (const Bulb &b : BULBS)
                    if (b.type == type) d = std::min(d, dist2d(std::fabs(p.x), p.y, b.x, b.y) / b.r);
                g.k = d < 1 ? 1 : .16f + .6f * std::exp(-(d - 1) * 1.1f);
            }
            s.part[o.part].push_back(g);
        }
        if (o.part == L_HEAD && !head) head = &o;
        coverF |= o.part == L_HEAD && o.cover;
        blinkF |= o.part == L_BLINK_F;
    }
    if (!blinkF && head) {  // the outer end of the headlight
        Poly shape = outline(head->p, head->n, 0), strip;
        float x0 = 9, x1 = -9;
        for (const V3 &p : shape) {
            x0 = std::min(x0, p.x);
            x1 = std::max(x1, p.x);
        }
        strip.push_back(V3(mix(x0, x1, .80f), 0, 0));
        strip.push_back(V3(2, 0, 0));
        strip.push_back(V3(2, 3, 0));
        strip.push_back(V3(mix(x0, x1, .80f), 3, 0));
        for (const V3 &p : cut(tris, clip(shape, strip), 1, .010f, true)) {
            Glow g = {p, 1};
            s.part[L_BLINK_F].push_back(g);
        }
    }
    V3 sum[2];
    float all[2] = {0, 0};
    for (const Bulb &b : BULBS) {
        if (b.type != type) continue;
        const float p[3] = {b.x, b.y, b.r};
        if (coverF) {  // a chrome bowl with a clear lens in it
            lensPart(cut(tris, outline(p, 1, .010f), 1, .0052f, false), V3(.62f, .64f, .67f), MAT_CHROME);
            lensPart(cut(tris, outline(p, 1, 0), 1, .0062f, false), V3(.88f, .91f, .95f), MAT_CLEANPAINT);
        }
        for (const V3 &q : cut(tris, outline(p, 1, 0), 1, .012f, false)) {
            Glow g = {q, 1.25f};
            s.part[L_HEAD].push_back(g);
        }
    }
    glEnd();
    glEndList();
    for (int k = 0; k < 2; k++) {
        for (const Glow &g : s.part[k ? L_TAIL : L_HEAD]) {
            if (!k && g.k < 1) continue;
            sum[k] = sum[k] + V3(std::fabs(g.p.x), g.p.y, g.p.z);
            all[k] += 1;
        }
        if (all[k] > 0) s.at[k] = sum[k] * (1 / all[k]);
    }
    s.ready = all[0] > 0 && all[1] > 0;
}
void drawLampLens(int t) {
    if (sets[t].ready) glCallList(sets[t].lens);
}

// ---------- what is switched on ----------
bool lampsOn(const Car &c) {
    return c.occupied && c.health > 0 && c.stall <= 0;
}
bool headsOn(const Car &c) { return lampsOn(c) && c.lights != 2; }
float headPower(const Car &c, float night) { return !headsOn(c) ? 0 : c.lights == 1 ? std::max(night, .5f) : night; }
static bool lampsLit(const Car &c, float &night) {  // the head and tail lamps
    if (c.lights == 1) night = std::max(night, .6f);
    return headPower(c, night) > .1f;
}
static bool blinkNow(const Car &c, int side) {
    if (c.health <= 0 || (c.stall <= 0 && c.blink != side)) return false;
    return std::fmod(G.time + c.type * .13f, .72f) < .38f;
}
static bool reversing(const Car &c) {
    return lampsOn(c) && c.throttle < 0 && c.fwdSpeed() < -.2f;
}
void updateBlink(Car &c, float dt) {
    c.blinkHold -= dt;
    int want = 0;
    if (c.ai == AI_PLAYER) {
        c.steerFor = std::fabs(c.steer) > .5f && c.speed() < 13 ? c.steerFor + dt : 0;
        if (c.steerFor > .30f) want = c.steer > 0 ? 1 : -1;
    } else if (c.occupied && c.ai != AI_PARKED) {
        if (cityOn && c.ways > 1) {  // the next street in the plan turns off within 30 m
            Way a = wayOf(c.path[0]), b = wayOf(c.path[1]);
            const RoadNode &n = nodes[a.to];
            float d = wrapPi(std::atan2(b.dx, b.dz) - std::atan2(a.dx, a.dz));
            if (std::fabs(d) > .6f && dist2d(c.x, c.z, n.x, n.z) < 30) want = d > 0 ? 1 : -1;
        } else if (!cityOn && c.nd >= 0 && c.nd != c.d && dist2d(c.x, c.z, (float)c.ni * P, (float)c.nj * P) < 46)
            want = (c.nd - c.d + 4) % 4 == 3 ? -1 : 1;
        if (!want && std::fabs(c.steerNow) > .35f && c.speed() > 1.5f) want = c.blink;  // still turning
    }
    if (want) {
        c.blink = want;
        c.blinkHold = .8f;
    } else if (c.blinkHold <= 0)
        c.blink = 0;
}

// ---------- drawing ----------
static void shine(const std::vector<Glow> &g, V3 c, int side = 0) {
    for (size_t i = 0; i + 2 < g.size(); i += 3) {
        if (side && g[i].p.x * side < 0) continue;
        for (int k = 0; k < 3; k++) {
            float b = g[i + k].k;
            glColor3f(c.x * b, c.y * b, c.z * b);
            glVertex3f(g[i + k].p.x, g[i + k].p.y, g[i + k].p.z);
        }
    }
}
void drawLampLight(const Car &c, float night) {
    const LampSet &s = sets[c.type];
    bool on = lampsOn(c), b[2] = {blinkNow(c, -1), blinkNow(c, 1)}, back = reversing(c);
    bool lit = lampsLit(c, night);
    if (!s.ready || (!on && !b[0] && !b[1])) return;
    material(MAT_LAMP);
    if (!modern) glDisable(GL_LIGHTING);
    float day = modern ? mix(1.9f, .75f, night) : 1;  // the shaders make lamps brighter at night by themselves
    glBegin(GL_TRIANGLES);
    glNormal3f(0, 1, 0);
    if (lit) shine(s.part[L_HEAD], V3(1, .96f, .86f) * (modern ? .9f : 1.f));
    if (on && c.brakeLight)
        shine(s.part[L_TAIL], V3(1, .10f, .07f) * day);
    else if (lit)
        shine(s.part[L_TAIL], V3(.62f, .03f, .03f) * (modern ? .62f : 1.f));
    if (back) shine(s.part[L_REVERSE], V3(1, 1, .96f) * day);
    for (int k = 0; k < 2; k++)
        if (b[k])
            for (int e = 0; e < 2; e++) shine(s.part[e ? L_BLINK_R : L_BLINK_F], V3(1, .50f, .05f) * day, k ? 1 : -1);
    glEnd();
    if (!modern) glEnable(GL_LIGHTING);
}
static void lampAt(int type, bool front, float &x, float &y, float &z) {
    const CarSpec &s = SPEC[type];
    if (sets[type].ready) {
        const V3 &p = sets[type].at[front ? 0 : 1];
        x = p.x;
        y = p.y;
        z = std::fabs(p.z);
    } else if (type == C_BUS) {
        x = s.halfW * (front ? .74f : .80f);
        y = front ? .95f : 1.05f;
        z = s.halfL + .07f;
    } else if (isBike(type)) {
        x = 0;
        y = front ? (type == C_BIKE ? .86f : .80f) : type == C_BIKE ? .87f : .92f;
        z = front ? (type == C_BIKE ? .64f : .74f) : .95f;
    } else if (type == C_CNG) {
        x = front ? 0 : .52f;
        y = front ? .80f : .79f;
        z = front ? 1.18f : 1.33f;
    } else {
        x = s.halfW * (front ? .62f : .68f);
        y = front ? .62f : .78f;
        z = s.halfL + .04f;
    }
}
void drawLampHalos(const Car &c, float night, const View &v, float size, float power) {
    if (c.type == C_RICKSHAW) return;  // nothing but a bell
    V3 f = fwdOf(c.yaw), r = rightOf(c.yaw), eye = v.eye - V3(c.x, c.y, c.z);
    float e = dot(f, norm(eye));
    bool front = e > 0, on = lampsOn(c), back = reversing(c);
    float x, y, z, face = smooth(.05f, .75f, std::fabs(e)), end = front ? 1.f : -1.f;
    bool lit = lampsLit(c, night);
    if (face <= 0) return;
    lampAt(c.type, front, x, y, z);
    float slope = std::sin(c.pitch) * -z * end, far = clampf(len(eye) / 60, 0, 1);  // distant lamps are mostly halo
    for (int k = -1; k <= 1; k += 2) {
        bool bike = isBike(c.type);
        if (x == 0 && k > 0 && !bike) break;
        V3 p = V3(c.x, c.y + y + slope, c.z) + f * (z * end) + r * (x * k);
        p = p + norm(v.eye - p) * .22f;
        if (bike && k > 0) {  // one lamp, but indicators on both sides
            if (blinkNow(c, -k)) billboard(p + r * .14f, mix(.30f, .55f, far) * size, V3(1, .50f, .08f), .7f * face * power, v.right, v.up);
            continue;
        }
        if (lit && front)
            billboard(p, mix(.42f, .75f, far) * size, V3(1, .95f, .82f), .75f * night * face * power, v.right, v.up);
        if (on && !front && (c.brakeLight || lit))
            billboard(p, (c.brakeLight ? mix(.34f, .55f, far) : mix(.20f, .38f, far)) * size, V3(1, .10f, .06f),
                      (c.brakeLight ? .75f : .45f * night) * face * power, v.right, v.up);
        if (back && !front) billboard(p, .30f * size, V3(1, 1, .95f), .5f * face * power, v.right, v.up);
        if (blinkNow(c, -k))  // rightOf points to the car's right, where local x is negative
            billboard(p + r * (.10f * k), mix(.30f, .55f, far) * size, V3(1, .50f, .08f), .7f * face * power, v.right, v.up);
    }
}
// Dipped headlights as they fall on a flat road: two lamps, a sharp upper edge, brightest a few metres ahead.
static GLuint beamTex() {
    static GLuint id = 0;
    if (id) return id;
    const int N = 128;
    std::vector<unsigned char> px(N * N * 4);
    for (int j = 0; j < N; j++)
        for (int i = 0; i < N; i++) {
            float X = ((i + .5f) / N - .5f) * 16, Z = (j + .5f) / N * 34, k = 0;
            for (int s = -1; s <= 1; s += 2) {
                float h = std::atan2(X - s * .62f, Z), down = .72f / std::max(Z, .1f);
                float side = std::exp(-h * h / (2 * .24f * .24f)) + .22f * std::exp(-h * h / (2 * .55f * .55f));
                k += side * smooth(.018f, .045f, down) * std::exp(-Z / 15) * smooth(.2f, 2.6f, Z);
            }
            unsigned char *p = &px[(j * N + i) * 4];
            p[0] = p[1] = p[2] = 255;
            float edge = smooth(0, .06f, (i + .5f) / N) * smooth(0, .06f, 1 - (i + .5f) / N) * smooth(0, .06f, 1 - (j + .5f) / N);
            p[3] = (unsigned char)(clampf(k * .95f * edge, 0, 1) * 255);
        }
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, N, N, 0, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    return id;
}
void drawBeam(const Car &c, float strength, float lift) {
    if (c.type == C_RICKSHAW) return;
    V3 f = fwdOf(c.yaw), r(f.z, 0, -f.x), o = V3(c.x, c.y + lift, c.z) + f * (SPEC[c.type].halfL - .1f);
    float rise = -std::tan(c.pitch) * (c.y > .5f), small = c.type == C_CNG || isBike(c.type), wid = small ? 5.f : 8.f, reach = small ? 24.f : 34.f;
    useTex(beamTex());
    glColor4f(1, .95f, .82f, strength);
    glBegin(GL_QUADS);
    for (int k = 0; k < 4; k++) {
        float u = k == 1 || k == 2 ? 1.f : 0, w = k > 1 ? 1.f : 0;
        V3 p = o + r * ((u * 2 - 1) * wid) + f * (w * reach) + V3(0, rise * w * reach, 0);
        glTexCoord2f(u, w);
        glVertex3f(p.x, p.y, p.z);
    }
    glEnd();
}
