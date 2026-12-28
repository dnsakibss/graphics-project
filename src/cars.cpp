// Vehicles. The cars are detailed models read by carmodel.cpp. If their files are missing, buildModern() makes simpler
// shapes with the same proportions. CNGs, rickshaws and buses are always built here.
#include "gfx.h"
#include "render.h"
#include "bikes.h"

//                              name                      halfL  halfW  h     accel  top  grip  mass wheelZ wheelR
const CarSpec SPEC[C_TYPES] = {{"Toyota Prius", 2.27f, .87f, 1.50f, 8.5f, 44, 9.0f, 1.1f, 1.37f, .33f},
                               {"Toyota Camry", 2.44f, .91f, 1.47f, 9.5f, 50, 8.8f, 1.3f, 1.41f, .33f},
                               {"Toyota Supra", 2.26f, .91f, 1.27f, 15.f, 62, 9.5f, 1.2f, 1.27f, .33f},
                               {"Toyota Hilux", 2.63f, .92f, 1.80f, 8.5f, 42, 7.5f, 1.8f, 1.52f, .35f},
                               {"Suzuki Carry", 1.65f, .72f, 1.80f, 6.8f, 34, 7.5f, 1.0f, .92f, .26f},
                               {"Toyota Corolla taxi", 2.25f, .83f, 1.38f, 8.5f, 43, 8.3f, 1.0f, 1.31f, .31f},
                               {"Police Toyota Fortuner", 2.40f, .93f, 1.82f, 12.f, 50, 9.2f, 1.7f, 1.37f, .36f},
                               {"Toyota Corolla Fielder", 2.21f, .85f, 1.48f, 9.5f, 48, 9.0f, 1.2f, 1.30f, .31f},
                               {"Toyota Land Cruiser", 2.47f, .98f, 1.90f, 9.5f, 48, 7.8f, 2.3f, 1.42f, .40f},
                               {"Nissan X-Trail", 2.32f, .92f, 1.70f, 9.0f, 47, 8.4f, 1.5f, 1.35f, .37f},
                               {"Honda Civic", 2.04f, .84f, 1.33f, 11.f, 52, 9.2f, 0.9f, 1.28f, .29f},
                               {"BMW 3 Series", 2.17f, .87f, 1.40f, 12.5f, 58, 9.2f, 1.3f, 1.33f, .31f},
                               {"Honda Fit", 2.00f, .84f, 1.52f, 8.5f, 45, 9.0f, 0.9f, 1.27f, .30f},
                               {"Suzuki Swift", 1.92f, .86f, 1.50f, 9.0f, 46, 9.2f, 0.9f, 1.20f, .32f},
                               {"Honda CR-V", 2.30f, .93f, 1.68f, 9.0f, 47, 8.4f, 1.5f, 1.34f, .36f},
                               {"CNG auto-rickshaw", 1.33f, .65f, 1.72f, 5.0f, 17, 7.5f, 0.5f, 0.92f, .21f},
                               {"Cycle rickshaw", 1.30f, .52f, 1.95f, 3.4f, 9, 8.0f, 0.3f, 0.88f, .35f},
                               {"City bus", 4.70f, 1.22f, 3.05f, 5.0f, 27, 7.0f, 5.0f, 2.60f, .48f},
                               {"Bajaj Pulsar 150", 1.03f, .30f, 1.25f, 7.5f, 33, 8.5f, .30f, .66f, .30f},
                               {"Yamaha R15", 1.00f, .28f, 1.15f, 10.f, 39, 9.0f, .30f, .665f, .305f}};

struct Shape {
    // heights: rear end, rear deck, base of the windscreen, nose. z positions are fractions of half the length.
    float yTail, yDeck, yCowl, yNose;
    float rear0, rear1, front1, front0;  // glasshouse: rear base, rear roof edge, front roof edge, windscreen base
    float roofW, taper, low;             // roof width, how much the nose narrows, ground clearance
    float glassRear;                     // rear end of the side windows
    float pillar[3];                     // side pillars
    const char *badge;
};
static const Shape SHAPES[C_LASTCAR + 1] = {
    {.92f, .98f, .98f, .70f, -.97f, -.72f, .16f, .62f, .70f, .16f, .17f, -.70f, {-.10f, -.52f, 9}, "PRIUS"},
    {.96f, 1.00f, .96f, .72f, -.70f, -.42f, .13f, .54f, .68f, .15f, .18f, -.58f, {-.06f, -.42f, 9}, "CAMRY"},
    {.92f, .95f, .84f, .56f, -.80f, -.34f, .02f, .40f, .62f, .20f, .13f, -.44f, {-.22f, 9, 9}, "SUPRA"},
    {1.10f, 1.10f, 1.12f, .92f, -.12f, -.06f, .28f, .52f, .74f, .12f, .30f, -.05f, {.20f, 9, 9}, "HILUX"},
    {1.05f, 1.06f, 1.10f, .84f, -1.0f, -.95f, .56f, .93f, .80f, .10f, .20f, -.92f, {.36f, -.12f, -.55f}, "CARRY"},
    {.96f, 1.00f, .96f, .72f, -.70f, -.42f, .13f, .54f, .68f, .15f, .18f, -.58f, {-.06f, -.42f, 9}, ""},
    {.98f, 1.02f, .97f, .73f, -.68f, -.40f, .14f, .54f, .68f, .15f, .18f, -.56f, {-.06f, -.42f, 9}, ""},
    {.95f, .97f, .96f, .72f, -.985f, -.84f, .16f, .56f, .70f, .16f, .18f, -.86f, {-.05f, -.47f, 9}, "FIELDER"},
    {1.12f, 1.14f, 1.14f, .98f, -.96f, -.88f, .18f, .46f, .78f, .10f, .28f, -.88f, {-.04f, -.45f, 9}, "LAND CRUISER"},
    {1.02f, 1.06f, 1.02f, .80f, -.94f, -.62f, .14f, .56f, .70f, .16f, .24f, -.70f, {-.07f, -.44f, 9}, "X-TRAIL"},
    {.98f, 1.00f, .92f, .68f, -.80f, -.40f, .08f, .50f, .68f, .18f, .16f, -.60f, {-.10f, -.44f, 9}, "CIVIC"},
    {1.00f, 1.03f, .97f, .74f, -.70f, -.42f, .08f, .46f, .69f, .15f, .17f, -.58f, {-.08f, -.42f, 9}, "320i"},
    {.92f, .98f, .98f, .70f, -.97f, -.72f, .16f, .62f, .70f, .16f, .17f, -.70f, {-.10f, -.52f, 9}, "FIT"},
    {.92f, .98f, .98f, .70f, -.97f, -.72f, .16f, .62f, .70f, .16f, .17f, -.70f, {-.10f, -.52f, 9}, "SWIFT"},
    {1.02f, 1.06f, 1.02f, .80f, -.94f, -.62f, .14f, .56f, .70f, .16f, .24f, -.70f, {-.07f, -.44f, 9}, "CR-V"}};

static GLuint paintList[C_TYPES], trimList[C_TYPES], carWheel, thinWheel;

// ---------- the body surface as a function ----------
static float curve(const float (*p)[2], int n, float x) {  // smooth curve through points sorted by x
    if (x <= p[0][0]) return p[0][1];
    if (x >= p[n - 1][0]) return p[n - 1][1];
    int i = 0;
    while (x > p[i + 1][0]) i++;
    auto slope = [&](int k) {
        if (k <= 0 || k >= n - 1) return 0.f;
        float a = (p[k][1] - p[k - 1][1]) / (p[k][0] - p[k - 1][0]), b = (p[k + 1][1] - p[k][1]) / (p[k + 1][0] - p[k][0]);
        return a * b <= 0 ? 0 : 2 * a * b / (a + b);
    };
    float h = p[i + 1][0] - p[i][0], t = (x - p[i][0]) / h, m0 = slope(i) * h, m1 = slope(i + 1) * h, t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * p[i][1] + (t3 - 2 * t2 + t) * m0 + (3 * t2 - 2 * t3) * p[i + 1][1] + (t3 - t2) * m1;
}
struct Body {
    const CarSpec *c;
    const Shape *s;
    float L, W, H;
    float top(float z) const {  // bonnet, waist line and boot
        const float p[6][2] = {{-L, s->yTail}, {-L * .9f, s->yDeck}, {0, (s->yDeck + s->yCowl) / 2}, {L * s->front0, s->yCowl},
                               {L * .84f, mix(s->yNose, s->yCowl, .42f)}, {L, s->yNose}};
        return curve(p, 6, z);
    }
    float wide(float z) const {  // half width seen from above
        const float p[7][2] = {{-L, W * .85f}, {-L * .90f, W * .955f}, {-L * .5f, W}, {L * .35f, W}, {L * .72f, W * .975f},
                               {L * .90f, W * (1 - s->taper * .55f)}, {L, W * (1 - s->taper * 1.25f)}};
        return curve(p, 7, z);
    }
    float bend(float z, float x) const {  // rounds the nose and tail when seen from above
        float f = smooth(L * .55f, L, z) * .20f * (s->taper * 6), r = smooth(-L * .72f, -L, z) * .17f,
              q = std::pow(std::fabs(x) / W, 2.6f);
        return (r - f) * q;
    }
    float floorAt(float z) const {
        float up = smooth(L * .78f, L, z) * .05f + smooth(-L * .78f, -L, z) * .10f, y = s->low + up;
        for (int k = -1; k <= 1; k += 2) {
            float d = z - k * c->wheelZ, R = c->wheelR + .055f;
            if (std::fabs(d) < R) y = std::max(y, c->wheelR + std::sqrt(R * R - d * d));
        }
        return y;
    }
    V3 side(float z, float y) const {  // lower body, right hand (+x) flank
        static const float F[7][2] = {{0, .90f}, {.10f, .965f}, {.42f, .99f}, {.62f, 1.0f}, {.80f, .985f}, {.92f, .945f}, {1, .86f}};
        float h = (y - s->low) / (top(z) - s->low), x = wide(z) * curve(F, 7, h);
        return V3(x, y, z + bend(z, x));
    }
    V3 deck(float z, float q) const {  // bonnet and boot, q = 0 at the edge and 1 in the middle
        float x = wide(z) * .86f * (1 - q), y = top(z) + .035f * (1 - (1 - q) * (1 - q)) * 1.2f;
        return V3(x, y, z + bend(z, x));
    }
    float roof(float z) const {
        float a = L * s->rear0, b = L * s->rear1, e = L * s->front1, d = L * s->front0, y0 = top(z) - .02f;
        if (z < b) return mix(y0, H, std::pow(clampf((z - a) / std::max(b - a, .01f), 0, 1), .82f));
        if (z > e) return mix(H, y0, std::pow(clampf((z - e) / (d - e), 0, 1), 1.18f));
        float t = (z - b) / (e - b);
        return H + .025f * std::sin(t * PI) - .02f * (1 - t) * (1 - t);
    }
    float houseX(float z, float y) const {
        float b = wide(z) * .885f, y0 = top(z);
        return mix(b, W * s->roofW, clampf((y - y0) / (H - y0), 0, 1.05f));
    }
    V3 house(float z, float t) const {  // glasshouse side, t = 0 at the waist and 1 at the gutter
        float y0 = top(z) - .03f, y1 = std::max(y0 + .005f, roof(z) - .045f), y = mix(y0, y1, t);
        float x = houseX(z, y);
        return V3(x, y, z + bend(z, x) * .5f);
    }
    V3 roofAt(float z, float q) const {  // q = 0 at the gutter, 1 on the centre line
        float y1 = std::max(top(z) - .025f, roof(z) - .045f), x = houseX(z, y1), u = 1 - q;
        bool screen = z > L * s->front1 || z < L * s->rear1;
        float pull = screen ? .085f * u * u * (z > 0 ? -1.f : 1.f) : 0;
        return V3(x * u, y1 + .045f * std::sqrt(std::max(0.f, 1 - u * u * u * u)), z + pull + bend(z, x * u) * .5f);
    }
    V3 cap(float x, float y, int e) const {  // bumper face, e = +1 front or -1 rear
        float z = e * L, h = clampf((y - s->low) / (top(z) - s->low), 0, 1), lean = e > 0 ? .10f * h * h : .05f * h * h;
        return V3(x, y, z + bend(z, x) - e * lean + e * .02f * std::sin(h * PI));
    }
};
template <class F>
static void skin(F f, int nu, int nv, bool mirror = true, float lift = 0) {  // f(u, v) over the unit square, smooth normals
    std::vector<V3> p((nu + 1) * (nv + 1)), n(p.size());
    const float e = .004f;
    for (int i = 0; i <= nu; i++)
        for (int j = 0; j <= nv; j++) {
            float u = (float)i / nu, v = (float)j / nv;
            V3 a = f(std::min(1.f, u + e), v) - f(std::max(0.f, u - e), v), b = f(u, std::min(1.f, v + e)) - f(u, std::max(0.f, v - e)),
               m = norm(cross(a, b)), q = f(u, v);
            if (dot(m, V3(q.x, (q.y - .7f) * 1.2f, q.z * .35f)) < 0) m = m * -1;
            n[i * (nv + 1) + j] = m;
            p[i * (nv + 1) + j] = q + m * lift;
        }
    for (int s = 1; s >= (mirror ? -1 : 1); s -= 2)
        for (int i = 0; i < nu; i++)
            for (int j = 0; j < nv; j++) {
                int k[4] = {i * (nv + 1) + j, (i + 1) * (nv + 1) + j, (i + 1) * (nv + 1) + j + 1, i * (nv + 1) + j + 1};
                for (int q : k) {
                    glNormal3f(n[q].x * s, n[q].y, n[q].z);
                    glVertex3f(p[q].x * s, p[q].y, p[q].z);
                }
            }
}
static void ellipse(V3 c, float rx, float ry, float z, float ring) {  // flat badge facing z
    glNormal3f(0, 0, z);
    for (int i = 0; i < 16; i++) {
        float a = i * PI / 8, b = (i + 1) * PI / 8;
        glVertex3f(c.x + std::cos(a) * rx, c.y + std::sin(a) * ry, c.z);
        glVertex3f(c.x + std::cos(b) * rx, c.y + std::sin(b) * ry, c.z);
        glVertex3f(c.x + std::cos(b) * rx * ring, c.y + std::sin(b) * ry * ring, c.z);
        glVertex3f(c.x + std::cos(a) * rx * ring, c.y + std::sin(a) * ry * ring, c.z);
    }
}
static void buildModern(int t) {
    Body b;
    b.c = &SPEC[t];
    b.s = &SHAPES[t];
    b.L = b.c->halfL;
    b.W = b.c->halfW;
    b.H = b.c->height;
    const Shape &s = *b.s;
    float L = b.L, W = b.W, H = b.H, g0 = L * s.rear0, g1 = L * s.front0;
    paintList[t] = glGenLists(1);
    glNewList(paintList[t], GL_COMPILE);
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    auto span = [](float a, float c) { return [a, c](float u) { return a + (c - a) * u; }; };
    // flanks are cut where the wheels are, so slices follow the arches closely
    skin([&](float u, float v) {
        float z = mix(-L, L, u), y0 = b.floorAt(z), y1 = b.top(z);
        return b.side(z, mix(y0, y1, v));
    }, 96, 9);
    skin([&](float u, float v) { return b.deck(mix(-L, L, u), v); }, 40, 6);
    for (int e = -1; e <= 1; e += 2)
        skin([&](float u, float v) {
            float y = mix(s.low + (e > 0 ? .05f : .10f), b.top(e * L), v);
            return b.cap((1 - u) * b.side(e * L, y).x, y, e);
        }, 10, 10);
    skin([&](float u, float v) { return b.house(mix(g0, g1, u), v); }, 40, 5);
    skin([&](float u, float v) { return b.roofAt(mix(g0, g1, u), v); }, 48, 8);
    for (int k = -1; k <= 1; k += 2) {  // mirrors
        float z = L * (s.front0 - .13f), y = b.top(z) + .06f, x = b.houseX(z, y) + .14f;
        for (int i = 0; i < 6; i++) {
            float a0 = -.10f + i * .035f, w = std::sin((i + .5f) / 6 * PI) * .05f + .03f;
            box(k * x - .095f, y - w * .9f, z + a0, k * x + .095f, y + w * 1.25f, z + a0 + .036f);
        }
    }
    if (t == C_SPORT || t == C_WAGON || t == C_COMPACT || t == C_CROSS || t == C_VAN) {  // roof or boot spoiler
        float z = t == C_SPORT ? -L * .97f : L * s.rear1 + .02f, y = t == C_SPORT ? b.top(z) + .05f : H - .015f, w = W * (t == C_SPORT ? .74f : s.roofW - .04f);
        for (int i = 0; i < 4; i++) box(-w, y - .012f + i * .004f, z - .20f + i * .05f, w, y + .02f + i * .003f, z - .15f + i * .05f);
    }
    if (t == C_PICKUP)
        for (int k = -1; k <= 1; k += 2) box(k * W * .9f - .06f, 1.05f, -L * .97f, k * W * .9f + .06f, 1.20f, -L * .14f);
    glEnd();
    glEndList();

    trimList[t] = glGenLists(1);
    glNewList(trimList[t], GL_COMPILE);
    glBegin(GL_QUADS);
    material(MAT_GLASS);
    glColor3f(.10f, .13f, .15f);
    // windscreen and rear window, inset from the pillars
    float f0 = L * s.front1, f1 = g1, r0 = g0, r1 = L * s.rear1;
    skin([&](float u, float v) { return b.roofAt(mix(f0 + (f1 - f0) * .07f, f0 + (f1 - f0) * .93f, u), mix(.09f, 1, v)); }, 8, 8, true, .007f);
    if (t != C_PICKUP)
        skin([&](float u, float v) {
            float a = r0 + (r1 - r0) * (t == C_WAGON || t == C_VAN || t == C_SUV ? .10f : .12f);
            return b.roofAt(mix(a, r0 + (r1 - r0) * .86f, u), mix(.12f, 1, v));
        }, 8, 8, true, .007f);
    // side windows between the pillars
    float cut[6];
    int n = 0;
    cut[n++] = L * (s.front0 - .10f);
    for (float p : s.pillar)
        if (p < 5) cut[n++] = L * p;
    cut[n++] = L * s.glassRear;
    for (int i = 0; i + 1 < n; i++) {
        auto zAt = span(cut[i + 1] + (i + 2 == n ? 0 : .022f), cut[i] - (i ? .022f : 0));
        if (t == C_VAN && i + 2 == n && false) continue;
        skin([&](float u, float v) {
            float z = zAt(u), y0 = b.top(z), hi = b.roof(z) - y0;
            float lo = .05f / std::max(hi, .1f), up = 1 - .075f / std::max(hi, .1f);
            return b.house(z, mix(lo, std::max(lo, up), v));
        }, 10, 5, true, .007f);
    }
    material(MAT_PLAIN);
    glColor3f(.03f, .03f, .035f);
    // chrome or black strip under the windows
    if (t == C_LUXURY || t == C_CIVIC || t == C_WAGON) {
        material(MAT_CHROME);
        glColor3f(.75f, .76f, .78f);
    }
    skin([&](float u, float v) { return b.house(mix(L * s.glassRear, L * (s.front0 - .08f), u), mix(.02f, .055f, v)); }, 20, 1, true, .010f);
    material(MAT_PLAIN);
    glColor3f(.02f, .02f, .025f);
    // door gaps
    float doors[3] = {L * (s.front0 - .13f), L * s.pillar[0], L * std::max(s.pillar[1], -.62f)};
    for (int i = 0; i < (s.pillar[1] > 5 ? 2 : 3); i++) {
        float z = doors[i];
        skin([&](float u, float v) {
            float y = mix(s.low + .10f, b.top(z) - .01f, v), lean = i == 2 ? .10f * (1 - v) * L * .3f : 0;
            float zz = z + lean + (u - .5f) * .011f;
            return b.side(zz, std::max(y, b.floorAt(zz) + .01f));
        }, 1, 10, true, .003f);
        if (i == 0) continue;
        material(MAT_CHROME);  // handle just behind the gap in front of it
        glColor3f(.72f, .74f, .76f);
        float hz = z + .17f, hy = b.top(hz) - .10f;
        for (int k = -1; k <= 1; k += 2) {
            float x = b.side(hz, hy).x;
            box(k * x - .022f, hy - .014f, hz - .085f, k * x + .022f, hy + .014f, hz + .085f);
        }
        material(MAT_PLAIN);
        glColor3f(.02f, .02f, .025f);
    }
    // sill, underside, wheel wells
    glColor3f(.035f, .035f, .04f);
    box(-W * .86f, s.low - .03f, -L * .93f, W * .86f, s.low + .09f, L * .93f);
    for (int k = -1; k <= 1; k += 2)
        for (int e = -1; e <= 1; e += 2) {
            float R = b.c->wheelR + .07f, z = e * b.c->wheelZ, x0 = k * W * .52f, x1 = k * W * .955f;
            for (int i = 0; i < 10; i++) {
                float a = i * PI / 10, c = (i + 1) * PI / 10;
                quadOut(V3(x0, b.c->wheelR + std::sin(a) * R, z + std::cos(a) * R), V3(x1, b.c->wheelR + std::sin(a) * R, z + std::cos(a) * R),
                        V3(x1, b.c->wheelR + std::sin(c) * R, z + std::cos(c) * R), V3(x0, b.c->wheelR + std::sin(c) * R, z + std::cos(c) * R),
                        V3(x0, 5, z));
                quadOut(V3(x0, b.c->wheelR, z), V3(x0, b.c->wheelR, z), V3(x0, b.c->wheelR + std::sin(a) * R, z + std::cos(a) * R),
                        V3(x0, b.c->wheelR + std::sin(c) * R, z + std::cos(c) * R), V3(0, .3f, z));
            }
        }
    auto face = [&](int e, float x0, float x1, float y0, float y1, float lift, bool both) {
        skin([&](float u, float v) { return b.cap(mix(x0, x1, u), mix(y0, y1, v), e); }, 8, 3, both, lift);
    };
    float nose = s.yNose, wf = b.wide(L), wr = b.wide(-L);
    // grille and lower intake
    glColor3f(.03f, .03f, .035f);
    float gy = nose - (t == C_SPORT ? .20f : .17f), gw = t == C_LUXURY ? .28f : t == C_VAN || t == C_SUV || t == C_PICKUP ? .50f : .42f;
    if (t == C_LUXURY)
        face(1, .035f, gw, gy - .10f, gy + .11f, .006f, true);
    else
        face(1, -gw, gw, gy - (t == C_SUV || t == C_PICKUP ? .13f : .055f), gy + .075f, .006f, false);
    face(1, -.55f, .55f, s.low + .09f, s.low + .21f, .006f, false);
    material(MAT_CHROME);
    glColor3f(.80f, .81f, .83f);
    for (int i = 0; i < 3; i++) {
        float y = gy + .068f - i * .05f;
        if (t == C_LUXURY) {
            for (int k = 0; k < 6; k++) face(1, .05f + k * .04f, .062f + k * .04f, gy - .09f, gy + .10f, .012f, true);
            break;
        }
        face(1, -gw, gw, y - .008f, y + .008f, .012f, false);
    }
    V3 bf = b.cap(0, gy + .01f, 1), br = b.cap(0, b.top(-L) - .10f, -1);
    ellipse(V3(0, bf.y, bf.z + .025f), .068f, .047f, 1, .72f);
    ellipse(V3(0, bf.y + .006f, bf.z + .025f), .046f, .020f, 1, .62f);
    ellipse(V3(0, br.y, br.z - .014f), .060f, .042f, -1, .72f);
    ellipse(V3(0, br.y + .006f, br.z - .014f), .040f, .018f, -1, .62f);
    // headlights wrap from the nose into the wings
    float hy0 = nose - .20f, hy1 = nose - .045f, back = t == C_VAN || t == C_PICKUP ? .22f : .46f;
    auto lamp = [&](float grow, float lift) {
        skin([&](float u, float v) { return b.cap(mix(gw + .04f - grow, b.side(L, mix(hy0, hy1, v)).x, u), mix(hy0 - grow, hy1 + grow, v), 1); }, 8, 4, true, lift);
        skin([&](float u, float v) {
            float z = L - u * (back + grow), lift2 = u * u * .07f;
            return b.side(z, mix(hy0 - grow + lift2 + u * .05f, hy1 + grow + lift2, v));
        }, 10, 4, true, lift);
    };
    material(MAT_GLASS);
    glColor3f(.30f, .32f, .34f);
    lamp(.012f, .005f);
    material(MAT_CHROME);
    glColor3f(.88f, .90f, .92f);
    lamp(-.012f, .009f);
    material(MAT_LAMP);
    glColor3f(1, .97f, .88f);
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i < 2; i++) {
            float x = mix(gw + .10f, wf * .90f, i * .8f + .1f), y = (hy0 + hy1) / 2;
            V3 p = b.cap(x, y, 1);
            for (int q = 0; q < 10; q++) {
                float a = q * PI / 5, c = (q + 1) * PI / 5, r = .048f - i * .010f;
                glNormal3f(0, 0, 1);
                glVertex3f(k * p.x, y, p.z + .022f);
                glVertex3f(k * p.x, y, p.z + .022f);
                glVertex3f(k * (p.x + std::cos(a) * r), y + std::sin(a) * r, p.z + .018f - .012f * i);
                glVertex3f(k * (p.x + std::cos(c) * r), y + std::sin(c) * r, p.z + .018f - .012f * i);
            }
        }
    // tail lights
    bool tall = t == C_WAGON || t == C_VAN || t == C_SUV || t == C_COMPACT || t == C_CROSS;
    float ty1 = b.top(-L) - .02f, ty0 = ty1 - (tall ? .34f : t == C_PICKUP ? .32f : .17f), tx = wr * (tall || t == C_PICKUP ? .74f : .52f);
    if (t == C_CIVIC || t == C_CROSS) {
        material(MAT_LAMP);
        glColor3f(.50f, .02f, .02f);
        face(-1, -tx, tx, ty1 - .055f, ty1 - .025f, .008f, false);
    }
    for (int band = 0; band < 3; band++) {
        float a = mix(ty0, ty1, band / 3.f), c = mix(ty0, ty1, (band + 1) / 3.f);
        material(band == 0 && tall ? MAT_GLASS : MAT_LAMP);
        glColor3f(band == 0 && tall ? .9f : .62f, band == 0 && tall ? .88f : .02f, band == 0 && tall ? .86f : .02f);
        skin([&](float u, float v) { return b.cap(mix(tx, b.side(-L, mix(a, c, v)).x, u), mix(a, c, v), -1); }, 6, 3, true, .008f);
        skin([&](float u, float v) { return b.side(-L + u * (tall ? .20f : .30f) * (.6f + .4f * (band + v) / 3), mix(a, c, v)); }, 6, 3, true, .008f);
    }
    if (tall && t != C_COMPACT) {  // tail gate line and wiper
        material(MAT_PLAIN);
        glColor3f(.02f, .02f, .025f);
        face(-1, -tx + .02f, tx - .02f, ty0 - .06f, ty0 - .048f, .003f, false);
        V3 p = b.roofAt(mix(r0, r1, .16f), 1), q = b.roofAt(mix(r0, r1, .30f), .45f);
        quadOut(p + V3(0, .02f, -.02f), p + V3(0, .045f, -.02f), q + V3(0, .045f, -.02f), q + V3(0, .02f, -.02f), V3(0, .5f, 0));
    }
    material(MAT_PLASTER);  // number plates, the text is drawn per car
    glColor3f(.95f, .95f, .93f);
    for (int e = -1; e <= 1; e += 2) {
        V3 p = plateAt(t, e > 0);
        box(-.24f, p.y - .085f, p.z - (e > 0 ? .03f : 0), .24f, p.y + .085f, p.z + (e > 0 ? 0 : .03f));
    }
    if (t == C_WAGON || t == C_SUV || t == C_CROSS) {  // roof rails
        material(MAT_CHROME);
        glColor3f(.62f, .63f, .65f);
        for (int k = -1; k <= 1; k += 2) {
            float x = k * W * (s.roofW - .06f), z0 = L * s.rear1 * .95f, z1 = L * s.front1 * .7f;
            box(x - .018f, H + .055f, z0, x + .018f, H + .085f, z1);
            for (int i = 0; i < 3; i++) box(x - .018f, H - .02f, mix(z0, z1, i * .48f), x + .018f, H + .06f, mix(z0, z1, i * .48f) + .06f);
        }
    }
    material(MAT_PLAIN);
    glColor3f(.03f, .03f, .035f);
    if (t != C_VAN && t != C_PICKUP) box(-.004f, H, L * s.rear1 * .8f, .004f, H + .22f, L * s.rear1 * .8f + .01f);  // aerial
    if (t == C_PICKUP) box(-W * .82f, 1.09f, -L * .93f, W * .82f, 1.145f, -L * .15f);
    if (t == C_TAXI) {
        glColor3f(.98f, .85f, .2f);
        box(-.30f, H + .02f, -.20f, .30f, H + .20f, -.02f);
    }
    if (t == C_POLICE) {
        material(MAT_CARPAINT);
        glColor3f(.95f, .95f, .97f);
        skin([&](float u, float v) { return b.side(mix(-L * .55f, L * .42f, u), mix(.50f, .72f, v)); }, 16, 2, true, .006f);
        material(MAT_PLAIN);
        glColor3f(.15f, .15f, .17f);
        box(-.55f, H + .02f, -.26f, .55f, H + .06f, -.02f);
        material(MAT_LAMP);
        glColor3f(.95f, .08f, .05f);
        box(-.54f, H + .06f, -.25f, -.05f, H + .16f, -.03f);
        glColor3f(.05f, .20f, .95f);
        box(.05f, H + .06f, -.25f, .54f, H + .16f, -.03f);
    }
    glEnd();
    glEndList();
}
V3 plateAt(int t, bool front) {  // middle of the number plate
    if (t == C_CNG) return front ? V3(0, .55f, 1.345f) : V3(0, .62f, -1.345f);
    if (t == C_BUS) return front ? V3(0, .62f, 4.73f) : V3(0, .80f, -4.73f);
    if (isBike(t)) return front ? V3() : t == C_BIKE ? V3(0, .580f, -.978f) : V3(0, .620f, -.948f);
    if (t > C_LASTCAR) return V3();
    float w;
    if (hasCarModel(t)) return modelPlate(t, front, w);
    Body b;
    b.c = &SPEC[t];
    b.s = &SHAPES[t];
    b.L = b.c->halfL;
    b.W = b.c->halfW;
    b.H = b.c->height;
    float y = front ? b.s->low + .19f : b.top(-b.L) - (t == C_PICKUP ? .62f : t == C_WAGON || t == C_VAN || t == C_SUV ? .27f : .28f);
    V3 p = b.cap(0, y, front ? 1 : -1);
    p.z += front ? .035f : -.035f;
    return p;
}

// ---------- three wheels, pedals and buses ----------
static void tube(V3 a, V3 b, float r) {
    V3 d = norm(b - a), u = norm(std::fabs(d.y) > .9f ? cross(d, V3(1, 0, 0)) : cross(d, V3(0, 1, 0))), w = cross(d, u), m = (a + b) * .5f;
    for (int i = 0; i < 6; i++) {
        float p = i * PI / 3, q = (i + 1) * PI / 3;
        V3 x = u * (std::cos(p) * r) + w * (std::sin(p) * r), y = u * (std::cos(q) * r) + w * (std::sin(q) * r);
        quadOut(a + x, b + x, b + y, a + y, m);
    }
}
// A panel that bends over the passengers: rings of points swept from one z to another.
static void shell(const float (*p)[2], int n, float w0, float w1, V3 pivot, float lift) {
    (void)pivot;
    for (int i = 0; i + 1 < n; i++) {
        V3 a(-w0, p[i][1] + lift, p[i][0]), b(w0, p[i][1] + lift, p[i][0]), c(w1, p[i + 1][1] + lift, p[i + 1][0]), d(-w1, p[i + 1][1] + lift, p[i + 1][0]);
        quadOut(a, b, c, d, V3(0, 1.1f, -.2f));
    }
}
static void buildCng() {
    int t = C_CNG;
    paintList[t] = glGenLists(1);
    glNewList(paintList[t], GL_COMPILE);
    material(MAT_CARPAINT);
    glBegin(GL_QUADS);
    static const float TOP[][2] = {{-1.30f, .95f}, {-1.28f, 1.40f}, {-1.12f, 1.62f}, {-.6f, 1.72f}, {.1f, 1.72f}, {.52f, 1.62f}};
    shell(TOP, 6, .62f, .62f, V3(), 0);
    for (int k = -1; k <= 1; k += 2) {
        // sides: rear quarter, low door sill, and the cowl that narrows to the front wheel
        quadOut(V3(k * .64f, .30f, -1.30f), V3(k * .64f, .30f, .20f), V3(k * .64f, .72f, .20f), V3(k * .64f, .95f, -1.30f), V3(0, .6f, 0));
        quadOut(V3(k * .62f, .95f, -1.30f), V3(k * .64f, .80f, -.72f), V3(k * .62f, 1.68f, -.80f), V3(k * .62f, 1.40f, -1.28f), V3(0, 1, -1));
        quadOut(V3(k * .64f, .30f, .20f), V3(k * .58f, .30f, .62f), V3(k * .56f, 1.02f, .72f), V3(k * .64f, .72f, .20f), V3(0, .6f, .3f));
        quadOut(V3(k * .58f, .30f, .62f), V3(k * .24f, .42f, 1.24f), V3(k * .20f, .92f, 1.12f), V3(k * .56f, 1.02f, .72f), V3(0, .6f, .6f));
        quadOut(V3(k * .56f, 1.02f, .72f), V3(k * .62f, 1.02f, .66f), V3(k * .62f, 1.64f, .50f), V3(k * .55f, 1.64f, .56f), V3(0, 1.3f, .4f));
        quadOut(V3(k * .64f, .72f, -.70f), V3(k * .64f, .72f, -.62f), V3(k * .62f, 1.70f, -.62f), V3(k * .62f, 1.70f, -.70f), V3(0, 1, -.66f));
    }
    quadOut(V3(-.64f, .30f, -1.30f), V3(.64f, .30f, -1.30f), V3(.62f, .95f, -1.30f), V3(-.62f, .95f, -1.30f), V3(0, .6f, 0));
    quadOut(V3(-.24f, .42f, 1.24f), V3(.24f, .42f, 1.24f), V3(.20f, .92f, 1.12f), V3(-.20f, .92f, 1.12f), V3(0, .6f, .6f));
    quadOut(V3(-.56f, 1.02f, .72f), V3(.56f, 1.02f, .72f), V3(.20f, .92f, 1.12f), V3(-.20f, .92f, 1.12f), V3(0, .5f, .7f));
    for (int i = 0; i < 6; i++) {  // front mudguard
        float a = i * PI / 7 + .2f, c = a + PI / 7;
        quadOut(V3(-.09f, .21f + std::sin(a) * .28f, .98f + std::cos(a) * .28f), V3(.09f, .21f + std::sin(a) * .28f, .98f + std::cos(a) * .28f),
                V3(.09f, .21f + std::sin(c) * .28f, .98f + std::cos(c) * .28f), V3(-.09f, .21f + std::sin(c) * .28f, .98f + std::cos(c) * .28f), V3(0, .21f, .98f));
    }
    glEnd();
    glEndList();
    trimList[t] = glGenLists(1);
    glNewList(trimList[t], GL_COMPILE);
    glBegin(GL_QUADS);
    material(MAT_GLASS);
    glColor3f(.12f, .15f, .16f);
    quadOut(V3(-.34f, 1.16f, -1.305f), V3(.34f, 1.16f, -1.305f), V3(.32f, 1.38f, -1.30f), V3(-.32f, 1.38f, -1.30f), V3(0, 1.2f, 0));
    material(MAT_PLAIN);
    glColor3f(.05f, .05f, .055f);
    box(-.60f, .26f, -1.22f, .60f, .34f, .66f);  // floor, seats, bars
    glColor3f(.20f, .07f, .06f);
    box(-.56f, .55f, -1.10f, .56f, .72f, -.62f);
    box(-.56f, .72f, -1.18f, .56f, 1.24f, -1.04f);
    box(-.24f, .60f, -.16f, .24f, .74f, .20f);
    material(MAT_RUST);
    glColor3f(.50f, .52f, .50f);
    for (int k = -1; k <= 1; k += 2) {  // the caged doors Dhaka's CNGs are known for
        for (int i = 0; i < 7; i++) tube(V3(k * .63f, .72f, -.56f + i * .12f), V3(k * .62f, 1.62f, -.56f + i * .12f), .008f);
        for (int i = 0; i < 4; i++) tube(V3(k * .63f, .84f + i * .22f, -.62f), V3(k * .62f, .84f + i * .22f, .30f), .008f);
        tube(V3(k * .30f, 1.02f, .72f), V3(k * .52f, 1.10f, .80f), .012f);
    }
    tube(V3(-.30f, 1.0f, .46f), V3(.30f, 1.0f, .46f), .016f);
    material(MAT_LAMP);
    glColor3f(1, .97f, .86f);
    ellipse(V3(0, .80f, 1.175f), .085f, .085f, 1, 0);
    glColor3f(.62f, .03f, .02f);
    for (int k = -1; k <= 1; k += 2) box(k * .52f - .06f, .72f, -1.325f, k * .52f + .06f, .86f, -1.30f);
    material(MAT_PLASTER);
    glColor3f(.10f, .42f, .22f);
    box(-.22f, .465f, 1.24f, .22f, .635f, 1.34f);
    box(-.22f, .535f, -1.34f, .22f, .705f, -1.30f);
    glEnd();
    glEndList();
}
static void cngWindow() {
    material(MAT_GLASS);
    glColor3f(.12f, .15f, .16f);
    glBegin(GL_QUADS);
    quadOut(V3(-.52f, 1.05f, .725f), V3(.52f, 1.05f, .725f), V3(.52f, 1.60f, .575f), V3(-.52f, 1.60f, .575f), V3(0, 1.3f, 0));
    glEnd();
}
static void buildRickshaw() {
    int t = C_RICKSHAW;
    paintList[t] = glGenLists(1);
    glNewList(paintList[t], GL_COMPILE);
    glBegin(GL_QUADS);
    material(MAT_CLOTH);
    static const float HOOD[][2] = {{-1.12f, .98f}, {-1.20f, 1.35f}, {-1.08f, 1.70f}, {-.80f, 1.92f}, {-.44f, 1.96f}, {-.18f, 1.86f}};
    shell(HOOD, 6, .48f, .48f, V3(), 0);  // folding hood
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i + 2 < 6; i++)
            quadOut(V3(k * .48f, HOOD[i][1], HOOD[i][0]), V3(k * .48f, HOOD[i + 1][1], HOOD[i + 1][0]), V3(k * .48f, HOOD[i + 1][1], HOOD[i + 1][0]),
                    V3(k * .48f, 1.18f, -.82f), V3(0, 1.2f, -.8f));
    glEnd();
    glEndList();
    trimList[t] = glGenLists(1);
    glNewList(trimList[t], GL_COMPILE);
    glBegin(GL_QUADS);
    static const V3 ART[] = {V3(.85f, .10f, .12f), V3(.95f, .72f, .08f), V3(.05f, .45f, .30f), V3(.90f, .30f, .50f), V3(.08f, .30f, .65f)};
    material(MAT_CARPAINT);
    glColor3f(.72f, .06f, .08f);
    box(-.46f, .62f, -1.02f, .46f, .80f, -.40f);  // seat box
    box(-.46f, .80f, -1.08f, .46f, 1.28f, -1.0f);
    material(MAT_CLOTH);
    glColor3f(.10f, .20f, .55f);
    box(-.44f, .80f, -.98f, .44f, .90f, -.40f);
    box(-.44f, .90f, -1.0f, .44f, 1.24f, -.92f);
    material(MAT_CARPAINT);
    for (int i = 0; i < 9; i++) {  // painted panel on the back and tassels round the hood
        col(ART[i % 5]);
        box(-.45f + i * .10f, .52f, -1.10f, -.36f + i * .10f, .90f + .05f * std::sin(i * .8f), -1.08f);
        box(-.46f + i * .105f, 1.70f, -.20f, -.39f + i * .105f, 1.85f, -.17f);
    }
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i < 8; i++) {  // mudguards
            float a = i * PI / 8, c = a + PI / 8, x0 = k * .47f, x1 = k * .60f;
            col(ART[(i + (k > 0)) % 5]);
            quadOut(V3(x0, .35f + std::sin(a) * .40f, -.72f + std::cos(a) * .40f), V3(x1, .35f + std::sin(a) * .40f, -.72f + std::cos(a) * .40f),
                    V3(x1, .35f + std::sin(c) * .40f, -.72f + std::cos(c) * .40f), V3(x0, .35f + std::sin(c) * .40f, -.72f + std::cos(c) * .40f), V3(x0, .35f, -.72f));
        }
    material(MAT_CHROME);
    glColor3f(.30f, .31f, .33f);
    tube(V3(-.50f, .35f, -.72f), V3(.50f, .35f, -.72f), .02f);
    for (int k = -1; k <= 1; k += 2) tube(V3(k * .38f, .55f, -.95f), V3(k * .30f, .50f, -.30f), .018f);
    tube(V3(0, .52f, -.40f), V3(0, .38f, .28f), .02f);
    tube(V3(0, .38f, .28f), V3(0, .92f, .14f), .02f);
    tube(V3(0, .85f, .16f), V3(0, .92f, .74f), .02f);
    tube(V3(0, .38f, .28f), V3(0, .82f, .76f), .02f);
    tube(V3(0, 1.08f, .70f), V3(0, .35f, .90f), .02f);
    tube(V3(-.27f, 1.12f, .62f), V3(.27f, 1.12f, .62f), .014f);
    tube(V3(-.13f, .38f, .28f), V3(.13f, .38f, .28f), .02f);
    material(MAT_PLAIN);
    glColor3f(.07f, .05f, .05f);
    box(-.09f, .92f, .02f, .09f, .98f, .28f);
    glEnd();
    glEndList();
}
static void buildBus() {
    int t = C_BUS;
    const CarSpec &c = SPEC[t];
    float L = c.halfL, W = c.halfW, H = c.height;
    paintList[t] = glGenLists(1);
    glNewList(paintList[t], GL_COMPILE);
    material(MAT_CARPAINT);
    glBegin(GL_QUADS);
    auto ring = [&](float z, float u) {  // rounded box section, u from the sill round to the roof centre
        float e = smooth(L * .93f, L, std::fabs(z)), w = W * (1 - .05f * e), h = H - .10f * e;
        static const float P[8][2] = {{1, .42f}, {1.0f, 1.0f}, {1.0f, 1.6f}, {.985f, 2.3f}, {.965f, 2.75f}, {.90f, 2.95f}, {.60f, 3.03f}, {0, 3.05f}};
        float f = u * 7;
        int i = std::min(6, (int)f);
        f -= i;
        return V3(w * mix(P[i][0], P[i + 1][0], f), mix(P[i][1], P[i + 1][1], f) * h / 3.05f, z);
    };
    skin([&](float u, float v) {
        V3 p = ring(mix(-L, L, u), v);
        for (int k = -1; k <= 1; k += 2) {
            float d = p.z - k * c.wheelZ, R = c.wheelR + .08f;
            if (std::fabs(d) < R) p.y = std::max(p.y, c.wheelR + std::sqrt(R * R - d * d));
        }
        return p;
    }, 90, 14);
    for (int e = -1; e <= 1; e += 2)
        skin([&](float u, float v) {
            V3 p = ring(e * L, v);
            return V3(p.x * (1 - u), p.y, e * (L + .05f * std::sin(u * PI / 2)));
        }, 4, 14);
    glEnd();
    glEndList();
    trimList[t] = glGenLists(1);
    glNewList(trimList[t], GL_COMPILE);
    glBegin(GL_QUADS);
    material(MAT_CARPAINT);
    glColor3f(.90f, .89f, .84f);  // cream band
    for (int k = -1; k <= 1; k += 2) box(k * (W + .004f) - .01f, 1.02f, -L * .97f, k * (W + .004f) + .01f, 1.28f, L * .97f);
    material(MAT_GLASS);
    glColor3f(.12f, .15f, .16f);
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i < 9; i++) {
            float z = -L * .93f + i * .94f;
            if (k > 0 && (i == 8 || i == 4)) continue;  // doors on the left side
            box(k * (W - .005f) - .015f, 1.45f, z, k * (W - .005f) + .015f, 2.18f, z + .82f);
        }
    box(-W * .88f, 1.35f, L, W * .88f, 2.50f, L + .062f);
    box(-W * .75f, 1.60f, -L - .058f, W * .75f, 2.35f, -L);
    material(MAT_PLAIN);
    glColor3f(.03f, .03f, .035f);
    for (int i = 0; i < 2; i++) box(W - .03f, .55f, i ? L * .72f : -.62f, W + .012f, 2.35f, i ? L * .90f : .22f);
    box(-W * .92f, .38f, -L * .97f, W * .92f, .50f, L * .97f);
    box(-.7f, .80f, L + .03f, .7f, 1.10f, L + .066f);
    box(-W * .98f, .42f, L, W * .98f, .64f, L + .10f);
    box(-W * .98f, .42f, -L - .10f, W * .98f, .64f, -L);
    material(MAT_CHROME);
    glColor3f(.66f, .67f, .68f);
    for (int k = -1; k <= 1; k += 2) {
        tube(V3(k * W * .95f, 2.3f, L), V3(k * (W + .22f), 2.2f, L + .25f), .015f);
        box(k * (W + .22f) - .09f, 1.85f, L + .22f, k * (W + .22f) + .09f, 2.22f, L + .28f);
    }
    material(MAT_RUST);
    glColor3f(.40f, .42f, .44f);  // years of close traffic
    for (int i = 0; i < 7; i++)
        for (int k = -1; k <= 1; k += 2) box(k * (W + .002f) - .008f, .62f + .06f * (i % 3), -L * .9f + i * 1.25f, k * (W + .002f) + .008f, .68f + .07f * (i % 4), -L * .9f + i * 1.25f + .7f);
    material(MAT_LAMP);
    for (int k = -1; k <= 1; k += 2) {
        glColor3f(1, .97f, .86f);
        ellipse(V3(k * W * .74f, .95f, L + .06f), .11f, .11f, 1, 0);
        glColor3f(.62f, .03f, .02f);
        box(k * W * .8f - .10f, .85f, -L - .062f, k * W * .8f + .10f, 1.25f, -L);
    }
    material(MAT_PLASTER);
    glColor3f(.95f, .95f, .93f);
    box(-.24f, .535f, L, .24f, .705f, L + .115f);
    box(-.24f, .715f, -L - .115f, .24f, .885f, -L);
    glEnd();
    glEndList();
}
static void wheelModel(GLuint &list, bool thin) {  // unit radius, axle along x, outer side +x
    list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    const int N = 24;
    static const float FAT[7][2] = {{-.11f, .66f}, {-.12f, .90f}, {-.09f, .99f}, {.07f, .99f}, {.105f, .93f}, {.11f, .80f}, {.095f, .67f}},
                       SLIM[7][2] = {{-.02f, .90f}, {-.03f, .95f}, {-.02f, .99f}, {.02f, .99f}, {.03f, .95f}, {.02f, .90f}, {.0f, .88f}};
    const float(*T)[2] = thin ? SLIM : FAT;
    auto at = [](float x, float r, float a) { return V3(x, std::cos(a) * r, std::sin(a) * r); };
    glColor3f(.035f, .035f, .038f);
    for (int i = 0; i < N; i++) {
        float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N;
        for (int j = 0; j < 6; j++) {
            float nx = T[j + 1][1] - T[j][1], nr = T[j][0] - T[j + 1][0];
            V3 u = norm(V3(-nx, -nr * std::cos(a), -nr * std::sin(a))), v = norm(V3(-nx, -nr * std::cos(b), -nr * std::sin(b)));
            if (j < 3) {
                u = u * (dot(u, at(0, 1, a)) < 0 ? -1.f : 1.f);
                v = v * (dot(v, at(0, 1, b)) < 0 ? -1.f : 1.f);
            } else {
                u = u * (u.x < 0 ? -1.f : 1.f);
                v = v * (v.x < 0 ? -1.f : 1.f);
            }
            V3 p = at(T[j][0], T[j][1], a), q = at(T[j + 1][0], T[j + 1][1], a), r = at(T[j + 1][0], T[j + 1][1], b), s = at(T[j][0], T[j][1], b);
            glNormal3f(u.x, u.y, u.z);
            glVertex3f(p.x, p.y, p.z);
            glVertex3f(q.x, q.y, q.z);
            glNormal3f(v.x, v.y, v.z);
            glVertex3f(r.x, r.y, r.z);
            glVertex3f(s.x, s.y, s.z);
        }
        if (thin) continue;
        glColor3f(.05f, .05f, .055f);  // brake behind the spokes
        glNormal3f(1, 0, 0);
        V3 p = at(.02f, .66f, a), q = at(.02f, .66f, b);
        glVertex3f(.02f, 0, 0);
        glVertex3f(.02f, 0, 0);
        glVertex3f(p.x, p.y, p.z);
        glVertex3f(q.x, q.y, q.z);
        glColor3f(.035f, .035f, .038f);
    }
    material(MAT_CHROME);
    glColor3f(.70f, .71f, .73f);
    if (thin)
        for (int i = 0; i < 16; i++) {
            float a = i * PI / 8;
            quadOut(at(.012f, .05f, a), at(.012f, .92f, a + .06f), at(-.012f, .92f, a + .10f), at(-.012f, .05f, a + .3f), V3(0, 0, 0));
        }
    else {
        for (int i = 0; i < N; i++) {  // polished rim lip
            float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N;
            quadOut(at(.10f, .69f, a), at(.10f, .69f, b), at(.085f, .60f, b), at(.085f, .60f, a), V3(-1, 0, 0));
        }
        for (int i = 0; i < 5; i++) {  // twin spokes
            float a = i * 2 * PI / 5;
            for (int k = -1; k <= 1; k += 2) {
                V3 p = at(.105f, .10f, a + k * .5f), q = at(.095f, .64f, a + k * .20f), r = at(.095f, .64f, a + k * .07f), s = at(.105f, .10f, a);
                quadOut(p, q, r, s, V3(-1, 0, 0));
                quadOut(p, q, q - V3(.06f, 0, 0), p - V3(.06f, 0, 0), at(.07f, .4f, a));
                quadOut(s, r, r - V3(.06f, 0, 0), s - V3(.06f, 0, 0), at(.07f, .4f, a + k * .2f));
            }
        }
        for (int i = 0; i < 10; i++) quadOut(at(.115f, 0, 0), at(.115f, 0, 0), at(.105f, .15f, i * PI / 5), at(.105f, .15f, (i + 1) * PI / 5), V3(-1, 0, 0));
    }
    glEnd();
    glEndList();
}
void initCars() {
    for (int t = 0; t <= C_LASTCAR; t++)
        if (!loadCarModel(t)) buildModern(t);
    buildCng();
    buildRickshaw();
    buildBus();
    initBikes();
    wheelModel(carWheel, false);
    wheelModel(thinWheel, true);
}
static void wheelAt(float x, float z, float r, float steer, float roll, GLuint list, bool left) {
    glPushMatrix();
    glTranslatef(x, r, z);
    glRotatef(deg(steer), 0, 1, 0);
    if (left) glRotatef(180, 0, 1, 0);
    glRotatef(deg(left ? -roll : roll), 1, 0, 0);
    glScalef(list == thinWheel ? 1 : 1 + r * .4f, r, r);
    glCallList(list);
    glPopMatrix();
}
static void roofGear(int t) {  // what makes a taxi or a police car out of an ordinary one
    float H = SPEC[t].height - (t == C_POLICE ? .06f : 0), z = t == C_POLICE ? .25f : 0;
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    if (t == C_TAXI) {
        glColor3f(.10f, .10f, .10f);
        box(-.26f, H - .03f, z - .10f, .26f, H + .02f, z + .10f);
        material(MAT_LAMP);
        glColor3f(.98f, .85f, .35f);
        box(-.24f, H + .02f, z - .08f, .24f, H + .15f, z + .08f);
    } else {
        glColor3f(.10f, .10f, .11f);
        box(-.55f, H - .06f, z - .13f, .55f, H + .01f, z + .13f);
        material(MAT_LAMP);
        glColor3f(.95f, .08f, .05f);
        box(-.54f, H + .01f, z - .12f, -.06f, H + .11f, z + .12f);
        glColor3f(.05f, .20f, .95f);
        box(.06f, H + .01f, z - .12f, .54f, H + .11f, z + .12f);
    }
    glEnd();
}
void drawCarBody(int t, V3 paint, float steer, float roll, float dist) {
    const CarSpec &c = SPEC[t];
    if (isBike(t)) {
        drawBike(t, paint, steer, roll, dist);
        return;
    }
    if (hasCarModel(t)) {
        drawCarModel(t, paint, steer, roll, dist);
        if (t == C_TAXI || t == C_POLICE) roofGear(t);
        return;
    }
    col(paint);
    glCallList(paintList[t]);
    glCallList(trimList[t]);
    if (t == C_CNG && dist >= 0) cngWindow();
    bool three = t == C_CNG || t == C_RICKSHAW;
    GLuint w = t == C_RICKSHAW ? thinWheel : carWheel;
    float inset = t == C_RICKSHAW ? 0 : t == C_BUS ? .16f : .125f, rear = t == C_RICKSHAW ? -.72f : -c.wheelZ;
    for (int k = -1; k <= 1; k += 2) {
        wheelAt(k * (c.halfW - inset), rear, c.wheelR, 0, roll, w, k < 0);
        if (!three) wheelAt(k * (c.halfW - inset), c.wheelZ, c.wheelR, steer, roll, w, k < 0);
    }
    if (three) wheelAt(0, t == C_CNG ? .98f : c.wheelZ, c.wheelR, steer, roll, w, false);
}
static void plateText(const std::string &s, float size, float y, float room = .45f) {
    float w = 0;
    for (char ch : s) w += glutStrokeWidth(GLUT_STROKE_ROMAN, ch);
    float k = std::min(size / 119.05f, room / std::max(w, 1.f));
    glPushMatrix();
    glTranslatef(-w * k / 2, y, 0);
    glScalef(k, size / 119.05f, k);
    for (char ch : s) glutStrokeCharacter(GLUT_STROKE_ROMAN, ch);
    glPopMatrix();
}
void drawPlates(int t, const std::string &plate, float dist) {  // two lines, split at '|'
    size_t bar = plate.find('|');
    if (bar == std::string::npos || t == C_RICKSHAW) return;
    material(MAT_PLAIN);
    if (t == C_CNG)
        glColor3f(.95f, .95f, .90f);
    else
        glColor3f(.03f, .03f, .03f);
    glLineWidth(clampf(9 / std::max(dist, 1.f), 1, 3) * std::max(lineScale, .5f));
    glNormal3f(0, 0, 1);
    for (int e = isBike(t); e < 2; e++) {
        V3 p = plateAt(t, e == 0);
        float half = isBike(t) ? .115f : .24f;
        if (hasCarModel(t)) modelPlate(t, e == 0, half);
        glPushMatrix();
        glTranslatef(0, p.y, p.z + (e ? -.004f : .004f));
        if (e) glRotatef(180, 0, 1, 0);
        plateText(plate.substr(0, bar), .048f, .018f, half * 1.86f);
        plateText(plate.substr(bar + 1), .062f, -.060f, half * 1.86f);
        if (e && !hasCarModel(t) && t <= C_LASTCAR && *SHAPES[t].badge) {  // model name on the tail
            glTranslatef(-SPEC[t].halfW * .52f, t == C_PICKUP ? .30f : -.13f, .012f);
            glScalef(.7f, .7f, .7f);
            plateText(SHAPES[t].badge, .055f, 0);
        }
        glPopMatrix();
    }
}
