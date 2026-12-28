// The inside of every vehicle, built in code to fit the windows measured on each car model.
#include "cockpit.h"
#include "bikes.h"
#include "city.h"
#include "render.h"
#include "sound.h"

static const Cabin CABINS[C_TYPES] = {
    // base of the windscreen, its top, belt line, half width, rear end
    {1.07f, 1.20f, 1.41f, .43f, 1.04f, .77f, -1.55f},   // Prius
    {.98f, 1.30f, 1.40f, .44f, 1.01f, .81f, -1.30f},    // Camry
    {.87f, .77f, 1.21f, .05f, .88f, .73f, -.95f},       // Supra
    {1.15f, 1.50f, 1.63f, .78f, 1.15f, .83f, -.42f},    // Hilux
    {1.19f, 1.53f, 1.71f, 1.10f, 1.20f, .66f, -1.45f},  // Carry
    {.89f, .84f, 1.32f, .27f, .88f, .76f, -1.25f},      // Corolla
    {1.19f, 1.15f, 1.67f, .38f, 1.20f, .76f, -2.05f},   // Fortuner
    {1.00f, 1.33f, 1.36f, .52f, .96f, .75f, -1.85f},    // Fielder
    {1.22f, 1.20f, 1.70f, .52f, 1.20f, .88f, -2.10f},   // Land Cruiser
    {1.12f, 1.20f, 1.53f, .42f, 1.10f, .80f, -1.95f},   // X-Trail
    {.86f, .90f, 1.24f, .16f, .86f, .74f, -1.30f},      // Civic
    {.92f, .98f, 1.28f, .31f, .90f, .75f, -1.25f},      // BMW
    {1.02f, 1.18f, 1.43f, .27f, 1.00f, .76f, -1.60f},   // Fit
    {.98f, 1.06f, 1.40f, .43f, 1.01f, .71f, -1.40f},    // Swift
    {1.09f, 1.04f, 1.52f, .30f, 1.04f, .80f, -1.95f},   // CR-V
    {1.05f, .725f, 1.60f, .575f, .72f, .60f, -1.0f},    // CNG
    {.90f, .60f, 1.90f, .20f, .60f, .45f, -.9f},        // rickshaw
    {1.36f, 4.68f, 2.50f, 4.68f, 1.45f, 1.19f, -4.6f},  // bus
    {.90f, .60f, 1.90f, .20f, .60f, .30f, -.9f},        // motorbikes: open
    {.90f, .60f, 1.90f, .20f, .60f, .30f, -.9f},
};
struct Style {
    V3 dash, lower, seat, trim;
    int trimMat, screen;  // screen: 0 dials, 1 numbers in the middle of the dashboard as in the Prius
};
static const V3 BLACK(.150f, .150f, .155f), GREY(.24f, .24f, .245f), BEIGE(.52f, .44f, .34f), SILVER(.62f, .63f, .65f), WOOD(.26f, .12f, .05f), GLOSS(.03f, .03f, .035f);
static const Style STYLES[C_LASTCAR + 1] = {
    {V3(.17f, .175f, .19f), GREY, V3(.26f, .27f, .29f), GLOSS, MAT_GLASS, 1},
    {BLACK, V3(.42f, .36f, .28f), BEIGE, WOOD, MAT_GLASS, 0},
    {BLACK, BLACK, V3(.36f, .035f, .035f), SILVER, MAT_CHROME, 0},
    {BLACK, GREY, V3(.19f, .19f, .20f), SILVER, MAT_CHROME, 0},
    {V3(.24f, .245f, .25f), V3(.30f, .30f, .30f), V3(.22f, .24f, .30f), GREY, MAT_PLAIN, 0},
    {V3(.17f, .17f, .175f), V3(.36f, .33f, .28f), V3(.40f, .35f, .27f), SILVER, MAT_PLAIN, 0},
    {BLACK, GREY, V3(.13f, .13f, .14f), SILVER, MAT_CHROME, 0},
    {BLACK, V3(.24f, .235f, .23f), V3(.21f, .21f, .22f), WOOD, MAT_GLASS, 0},
    {BLACK, V3(.40f, .33f, .25f), V3(.55f, .46f, .35f), WOOD, MAT_GLASS, 0},
    {BLACK, GREY, V3(.12f, .12f, .125f), SILVER, MAT_CHROME, 0},
    {BLACK, BLACK, V3(.15f, .15f, .16f), V3(.45f, .04f, .04f), MAT_PLAIN, 0},
    {BLACK, V3(.16f, .14f, .13f), V3(.40f, .19f, .09f), SILVER, MAT_CHROME, 0},
    {V3(.15f, .15f, .16f), GREY, V3(.17f, .18f, .21f), GLOSS, MAT_GLASS, 0},
    {BLACK, BLACK, V3(.14f, .14f, .15f), SILVER, MAT_CHROME, 0},
    {BLACK, V3(.30f, .27f, .23f), V3(.34f, .30f, .25f), WOOD, MAT_GLASS, 0},
};
bool hasCabin(int t) { return t > C_LASTCAR || hasCarModel(t); }
const Cabin &cabinOf(int t) { return CABINS[t]; }
int driverSide() { return cityOn ? cityHand : -1; }
V3 driverEye(int t) {
    int hand = driverSide();
    const Cabin &k = CABINS[t];
    if (t == C_CNG) return V3(0, 1.36f, .06f);
    if (t == C_RICKSHAW) return V3(0, 1.58f, .06f);
    if (isBike(t)) return V3(0, 1.52f, -.05f);
    if (t == C_BUS) return V3(-hand * .62f, 1.98f, 3.72f);
    if (!hasCabin(t)) return V3(0, SPEC[t].height * .5f + .42f, SPEC[t].halfL * .52f);
    return V3(-hand * k.side * .47f, std::min(k.topY - .125f, k.baseY + .31f), k.topZ - .40f);
}
V3 carTurn(const Car &c, V3 v) {  // roll, pitch, yaw: the order of placeCar in main.cpp
    float s = std::sin(c.roll), e = std::cos(c.roll);
    v = V3(v.x * e - v.y * s, v.x * s + v.y * e, v.z);
    s = std::sin(c.pitch), e = std::cos(c.pitch);
    v = V3(v.x, v.y * e - v.z * s, v.y * s + v.z * e);
    s = std::sin(c.yaw), e = std::cos(c.yaw);
    return V3(v.x * e + v.z * s, v.y, v.z * e - v.x * s);
}
V3 carPoint(const Car &c, V3 p) { return V3(c.x, c.y, c.z) + carTurn(c, p); }

// ---------- shapes ----------
static void point(V3 n, V3 p) {
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(p.x, p.y, p.z);
}
// A box with rounded edges. shape, if given, bends it: it moves a point given in shares of the half sizes.
template <class F>
static void block(V3 c, V3 h, float r, F shape, int n = 3, int flats = 6) {
    r = std::min(r, std::min(h.x, std::min(h.y, h.z)) * .98f);
    std::vector<float> s[3];
    float half[3] = {h.x, h.y, h.z};
    for (int a = 0; a < 3; a++) {
        float flat = half[a] - r;
        for (int i = 0; i <= n; i++) s[a].push_back(-flat - r * std::cos(i * PI / 2 / n));
        for (int i = 1; i < flats; i++) s[a].push_back(mix(-flat, flat, i / (float)flats));
        for (int i = 0; i <= n; i++) s[a].push_back(flat + r * std::sin(i * PI / 2 / n));
    }
    auto at = [&](float x, float y, float z, V3 &p) {
        V3 in(clampf(x, -half[0] + r, half[0] - r), clampf(y, -half[1] + r, half[1] - r), clampf(z, -half[2] + r, half[2] - r));
        V3 d = norm(V3(x, y, z) - in);
        p = in + d * r;
        p = c + p + shape(p.x / h.x, p.y / h.y, p.z / h.z);
        return d;
    };
    glBegin(GL_QUADS);
    for (int a = 0; a < 3; a++)
        for (int side = -1; side <= 1; side += 2) {
            const std::vector<float> &u = s[(a + 1) % 3], &v = s[(a + 2) % 3];
            for (size_t i = 0; i + 1 < u.size(); i++)
                for (size_t j = 0; j + 1 < v.size(); j++)
                    for (int k = 0; k < 4; k++) {
                        int q = side > 0 ? k : 3 - k;
                        float e[3];
                        e[a] = side * half[a];
                        e[(a + 1) % 3] = u[i + (q == 1 || q == 2)];
                        e[(a + 2) % 3] = v[j + (q > 1)];
                        V3 p, m = at(e[0], e[1], e[2], p);
                        point(m, p);
                    }
        }
    glEnd();
}
static void block(V3 c, V3 h, float r) {
    block(c, h, r, [](float, float, float) { return V3(); }, 2, 1);
}
// A closed or open line of points (z, y) pulled along x. bend moves each point: u runs from -1 to 1.
template <class F>
static void pull(const std::vector<V3> &line, float half, int across, F bend) {
    int n = (int)line.size();
    std::vector<V3> nor(n);
    for (int i = 0; i < n; i++) {
        V3 d = line[std::min(i + 1, n - 1)] - line[std::max(i - 1, 0)];
        nor[i] = norm(V3(0, -d.z, d.y));
    }
    for (int i = 0; i + 1 < n; i++) {
        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= across; j++) {
            float u = j * 2.f / across - 1;
            for (int k = 1; k >= 0; k--) {
                V3 p = line[i + k];
                p.x = u * half;
                point(nor[i + k], p + bend(u, (i + k) / (n - 1.f)));
            }
        }
        glEnd();
    }
}
static std::vector<V3> smoothLine(const std::vector<V3> &p, int parts = 5) {
    std::vector<V3> r;
    int n = (int)p.size();
    for (int i = 0; i + 1 < n; i++)
        for (int k = 0; k < parts + (i + 2 == n); k++) {
            float t = k / (float)parts;
            V3 a = p[std::max(i - 1, 0)], b = p[i], c = p[i + 1], d = p[std::min(i + 2, n - 1)];
            r.push_back((b * 2 + (c - a) * t + (a * 2 - b * 5 + c * 4 - d) * (t * t) + (b * 3 - a - c * 3 + d) * (t * t * t)) * .5f);
        }
    return r;
}
static void ring(float R, float r, int n, int m, float a0 = 0, float a1 = 2 * PI) {  // around the z axis
    for (int i = 0; i < n; i++) {
        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= m; j++)
            for (int k = 0; k < 2; k++) {
                float a = mix(a0, a1, (i + k) / (float)n), b = -j * 2 * PI / m;
                V3 d(std::cos(a) * std::cos(b), std::sin(a) * std::cos(b), std::sin(b));
                point(d, V3(std::cos(a) * R, std::sin(a) * R, 0) + d * r);
            }
        glEnd();
    }
}
static void disc(float r, float z, int n = 28) {
    glBegin(GL_TRIANGLE_FAN);
    point(V3(0, 0, 1), V3(0, 0, z));
    for (int i = 0; i <= n; i++) point(V3(0, 0, 1), V3(std::cos(i * 2 * PI / n) * r, std::sin(i * 2 * PI / n) * r, z));
    glEnd();
}
static void tint(V3 c, int mat) {
    material(mat);
    glColor3f(c.x, c.y, c.z);
}
static void rod(V3 a, V3 b, float r) {
    V3 d = norm(b - a), u = norm(std::fabs(d.y) > .9f ? cross(d, V3(1, 0, 0)) : cross(d, V3(0, 1, 0))), w = cross(d, u);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= 10; i++) {
        V3 n = u * std::cos(i * PI / 5) + w * std::sin(i * PI / 5);
        point(n, b + n * r);
        point(n, a + n * r);
    }
    glEnd();
}
// ---------- signs, numbers and screens: they face the driver, who looks at them along -z ----------
static void rect(float x0, float y0, float x1, float y1, float z = 0) {
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glVertex3f(x0, y0, z);
    glVertex3f(x1, y0, z);
    glVertex3f(x1, y1, z);
    glVertex3f(x0, y1, z);
    glEnd();
}
static float widthOf(const std::string &s, float size) {
    float w = 0;
    for (char ch : s) w += glutStrokeWidth(GLUT_STROKE_ROMAN, ch);
    return w * size / 119.05f;
}
static void words(const std::string &s, float x, float y, float size, int align = 0, float room = 9) {  // align: 0 middle, -1 from x, 1 up to x
    float w = widthOf(s, size), k = size / 119.05f;
    if (w > room) k *= room / w, w = room;
    glPushMatrix();
    glTranslatef(x - (align ? align > 0 ? w : 0 : w / 2), y, 0);
    glScalef(k, k, k);
    for (char ch : s) glutStrokeCharacter(GLUT_STROKE_ROMAN, ch);
    glPopMatrix();
}
static void glow(bool on, float gain = 1) {  // lamps and screens shine by themselves
    if (modern) {
        useTex(0);
        if (on)
            fx(gain, false);
        else
            lit(true);
    } else if (on)
        glDisable(GL_LIGHTING);
    else
        glEnable(GL_LIGHTING);
}
static void pen(float w) { glLineWidth(std::max(1.f, w * lineScale)); }

// ---------- the parts of a car ----------
struct Plan {  // where things go in one car
    Cabin k;
    Style s;
    V3 eye, wheel, cluster, screen;
    float dashZ, dashY, floor, drive;  // the edge of the dashboard towards the seats
};
static Plan planOf(int t, int hand) {
    Plan p;
    p.k = CABINS[t];
    p.s = STYLES[std::min(t, (int)C_LASTCAR)];
    p.eye = driverEye(t);
    p.drive = p.eye.x;
    p.dashZ = std::min(p.eye.z + .70f, p.k.baseZ - .10f);
    p.dashY = std::min(p.k.baseY - .015f, p.eye.y - .27f);
    p.floor = std::max(.22f, p.eye.y - 1.06f);
    p.wheel = V3(p.drive, p.eye.y - .405f, p.dashZ - .25f);
    p.cluster = V3(p.drive, p.dashY - .085f, p.dashZ - .035f);
    p.screen = V3(0, p.dashY - .095f, p.dashZ - .042f);
    return p;
}
const float WHEEL_TILT = 24, WHEEL_R = .183f, DIAL = .056f;

static void dashboard(const Plan &p) {
    const Cabin &k = p.k;
    float z = p.dashZ, y = p.dashY, w = k.side - .035f, front = k.baseZ + .07f;
    auto bend = [&](float u, float t) { return V3(0, -.05f * u * u * (1 - t) - .012f * u * u * u * u, -(1 - t) * .16f * u * u + .02f * u * u * t); };
    std::vector<V3> top;
    top.push_back(V3(0, k.baseY - .035f, front));
    top.push_back(V3(0, mix(k.baseY - .025f, y, .45f), mix(front, z, .4f)));
    top.push_back(V3(0, y, z + .10f));
    top.push_back(V3(0, y - .004f, z + .035f));
    top.push_back(V3(0, y - .020f, z + .005f));
    top.push_back(V3(0, y - .055f, z + .002f));
    top.push_back(V3(0, y - .125f, z + .028f));
    top.push_back(V3(0, y - .160f, z + .034f));
    tint(p.s.dash, MAT_PLAIN);
    pull(smoothLine(top), w, 24, bend);
    std::vector<V3> strip;  // the band of wood or metal
    strip.push_back(V3(0, y - .158f, z + .026f));
    strip.push_back(V3(0, y - .166f, z + .010f));
    strip.push_back(V3(0, y - .188f, z + .008f));
    strip.push_back(V3(0, y - .196f, z + .026f));
    tint(p.s.trim, p.s.trimMat);
    pull(smoothLine(strip, 3), w, 24, [&](float u, float) { return V3(0, -.012f * u * u * u * u, .02f * u * u); });
    std::vector<V3> low;
    low.push_back(V3(0, y - .194f, z + .030f));
    low.push_back(V3(0, y - .225f, z + .004f));
    low.push_back(V3(0, y - .300f, z + .016f));
    low.push_back(V3(0, y - .390f, z + .060f));
    low.push_back(V3(0, y - .440f, z + .150f));
    low.push_back(V3(0, y - .450f, z + .400f));
    tint(p.s.lower, MAT_PLAIN);
    pull(smoothLine(low), w, 16, [&](float u, float) { return V3(0, 0, .02f * u * u); });
    float px = -p.drive;  // glove box
    glColor3f(p.s.lower.x * .8f, p.s.lower.y * .8f, p.s.lower.z * .8f);
    block(V3(px, y - .305f, z + .036f), V3(.185f, .058f, .035f), .012f);
    tint(SILVER, MAT_CHROME);
    block(V3(px, y - .262f, z + .002f), V3(.03f, .006f, .006f), .003f);
}
static void vent(V3 at, float w, float h, V3 rim) {
    glPushMatrix();
    glTranslatef(at.x, at.y, at.z);
    tint(rim, MAT_CHROME);
    block(V3(0, 0, .010f), V3(w + .006f, h + .006f, .012f), .008f);
    tint(V3(.012f, .012f, .013f), MAT_PLAIN);
    block(V3(0, 0, .006f), V3(w, h, .010f), .005f);
    glColor3f(.10f, .10f, .105f);
    for (int i = -2; i <= 2; i++) block(V3(0, i * h * .38f, -.006f), V3(w * .94f, .0022f, .008f), .002f);
    block(V3(0, 0, -.013f), V3(.006f, h * .5f, .004f), .002f);
    glPopMatrix();
}
static void dialFace(float r) {
    tint(V3(.62f, .63f, .65f), MAT_CHROME);
    ring(r + .003f, .0035f, 36, 6);
    tint(V3(.010f, .010f, .012f), MAT_PLAIN);
    disc(r, 0, 36);
}
static void dialMarks(float r, int last, int step, float red) {  // numbers from lower left to lower right; they shine at night
    pen(1.6f);
    for (int i = 0, n = last / step; i <= n * 2; i++) {
        float a = mix(5 * PI / 4, -PI / 4, i / (n * 2.f)), c = std::cos(a), s = std::sin(a), in = i % 2 ? .90f : .84f;
        if (i / (n * 2.f) >= red)
            glColor3f(.95f, .08f, .04f);
        else
            glColor3f(.86f, .88f, .90f);
        glBegin(GL_LINES);
        glNormal3f(0, 0, 1);
        glVertex3f(c * r * in, s * r * in, .001f);
        glVertex3f(c * r * .97f, s * r * .97f, .001f);
        glEnd();
        if (i % 2 || (n > 8 && i % 4)) continue;
        char b[16];
        std::snprintf(b, sizeof b, "%d", i / 2 * step);
        glPushMatrix();
        glTranslatef(0, 0, .001f);
        words(b, c * r * .66f, s * r * .66f - r * .07f, r * .17f);
        glPopMatrix();
    }
}
static void needle(float r, float at) {  // at from 0 to 1
    glPushMatrix();
    glRotatef(mix(225.f, -45.f, clampf(at, 0, 1.04f)), 0, 0, 1);
    glBegin(GL_TRIANGLES);
    glNormal3f(0, 0, 1);
    glVertex3f(-r * .16f, -r * .035f, .003f);
    glVertex3f(r * .86f, 0, .003f);
    glVertex3f(-r * .16f, r * .035f, .003f);
    glEnd();
    glPopMatrix();
}
static int topSpeed(int t) { return t == C_CNG ? 80 : t == C_BUS ? 120 : SPEC[t].top > 52 ? 260 : SPEC[t].top > 40 ? 220 : 180; }
static void toCluster(const Plan &p) {
    glTranslatef(p.cluster.x, p.cluster.y, p.cluster.z);
    glRotatef(180, 0, 1, 0);
    glRotatef(-16, 1, 0, 0);
}
static void instruments(const Plan &p) {  // the hood over the gauges and what is printed on them
    glPushMatrix();
    toCluster(p);
    tint(V3(.020f, .020f, .022f), MAT_PLAIN);
    block(V3(0, 0, -.012f), V3(.150f, .070f, .008f), .006f);
    if (p.s.screen == 0)
        for (int k = 0; k < 2; k++) {
            glPushMatrix();
            glTranslatef(k ? .078f : -.078f, 0, .001f);
            dialFace(DIAL);
            glPopMatrix();
        }
    glPopMatrix();
    V3 c = p.cluster + V3(0, -.045f, .0f);  // an arch that keeps the sun off
    tint(p.s.dash, MAT_PLAIN);
    for (int side = 0; side < 3; side++) {  // outside, inside, edge
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 24; i++) {
            float a = i * PI / 24, e = std::cos(a), s = std::pow(std::sin(a), .55f);
            V3 n(e * .8f, std::sin(a), 0), o = c + V3(e * .172f, s * .142f, 0), in = c + V3(e * .160f, s * .128f, 0);
            float z0 = .17f, z1 = -.045f - .02f * s;
            if (side == 0) {
                point(n, o + V3(0, -.012f, z0));
                point(n, o + V3(0, 0, z1));
            } else if (side == 1) {
                point(n * -1, in + V3(0, 0, z1));
                point(n * -1, in + V3(0, 0, .06f));
            } else {
                point(V3(0, 0, -1), o + V3(0, 0, z1));
                point(V3(0, 0, -1), in + V3(0, 0, z1));
            }
        }
        glEnd();
    }
}
static void console(const Plan &p) {
    float y = p.dashY, z = p.dashZ;
    V3 dark = p.s.dash * .8f;
    tint(dark, MAT_PLAIN);
    block(V3(0, y - .150f, z + .040f), V3(.150f, .150f, .055f), .018f, [&](float, float b, float) { return V3(0, 0, -.012f * b); });
    for (int s = -1; s <= 1; s += 2) vent(V3(s * .178f, p.screen.y, p.dashZ - .006f), .022f, .046f, p.s.trim);
    for (int s = -1; s <= 1; s += 2) vent(V3(s * (p.k.side - .115f), y - .090f, z + .004f), .046f, .034f, p.s.trim);
    // heating: three knobs and a row of buttons
    for (int i = -1; i <= 1; i++) {
        glPushMatrix();
        glTranslatef(i * .075f, y - .232f, z - .010f);
        glRotatef(180, 0, 1, 0);
        tint(V3(.05f, .05f, .055f), MAT_PLAIN);
        block(V3(0, 0, .002f), V3(.026f, .026f, .012f), .012f);
        tint(SILVER, MAT_CHROME);
        ring(.0225f, .0022f, 24, 5);
        tint(V3(.9f, .9f, .9f), MAT_PLAIN);
        glRotatef(i * 40.f - 90, 0, 0, 1);
        rect(.012f, -.0012f, .021f, .0012f, .0145f);
        glPopMatrix();
    }
    for (int i = 0; i < 6; i++) {
        tint(V3(.07f, .07f, .075f), MAT_PLAIN);
        block(V3((i - 2.5f) * .040f, y - .186f, z - .022f), V3(.0165f, .0075f, .006f), .003f);
    }
    // between the seats
    float fy = p.floor, top = std::min(p.eye.y - .70f, y - .38f), z0 = p.eye.z - .28f;
    tint(p.s.lower, MAT_PLAIN);
    block(V3(0, (fy + top) / 2, (z0 + z + .06f) / 2), V3(.105f, (top - fy) / 2, (z + .06f - z0) / 2), .025f,
          [&](float, float b, float d) { return V3(0, b > 0 ? .10f * smooth(.35f, 1, d) : 0, 0); });
    float gz = z - .20f;
    tint(p.s.trim, p.s.trimMat);
    block(V3(0, top + .004f, gz), V3(.060f, .008f, .095f), .006f);
    tint(BLACK, MAT_CLOTH);
    block(V3(0, top + .035f, gz), V3(.034f, .035f, .040f), .015f, [&](float a, float b, float d) { return V3(-a * .017f * (b + 1), 0, -d * .02f * (b + 1)); });
    tint(SILVER, MAT_CHROME);
    rod(V3(0, top + .05f, gz), V3(0, top + .115f, gz - .012f), .006f);
    tint(V3(.035f, .035f, .038f), MAT_PLAIN);
    block(V3(0, top + .135f, gz - .015f), V3(.021f, .029f, .026f), .018f);
    for (int i = 0; i < 2; i++) {  // cup holders
        glPushMatrix();
        glTranslatef(0, top + .003f, gz - .17f - i * .085f);
        glRotatef(-90, 1, 0, 0);
        tint(V3(.010f, .010f, .011f), MAT_PLAIN);
        disc(.036f, 0, 24);
        tint(SILVER, MAT_CHROME);
        ring(.037f, .003f, 24, 5);
        glPopMatrix();
    }
    tint(p.s.seat * .9f, MAT_CLOTH);  // arm rest
    block(V3(0, top + .045f, z0 + .02f), V3(.088f, .045f, .15f), .03f);
}
static void seat(V3 at, float w, V3 c, bool head, float back) {  // at: the middle of the cushion's front half
    glPushMatrix();
    glTranslatef(at.x, at.y, at.z);
    V3 dark = c * .72f;
    tint(c, MAT_CLOTH);
    block(V3(0, -.055f, .02f), V3(w * .62f, .070f, .245f), .045f, [&](float a, float b, float d) { return V3(0, .018f * d - .012f * (1 - a * a) * b, 0); }, 4);
    glColor3f(dark.x, dark.y, dark.z);
    for (int s = -1; s <= 1; s += 2)
        block(V3(s * w * .80f, -.040f, .01f), V3(w * .20f, .080f, .245f), .045f, [&](float, float, float d) { return V3(0, .018f * d, 0); }, 4);
    glTranslatef(0, -.02f, -.21f);
    glRotatef(-back, 1, 0, 0);
    glColor3f(c.x, c.y, c.z);
    block(V3(0, .30f, -.055f), V3(w * .60f, .305f, .058f), .045f, [&](float a, float b, float d) { return V3(-a * .02f * (b + 1), 0, .015f * (1 - b * b) * d - .012f * (1 - a * a) * d); }, 4);
    glColor3f(dark.x, dark.y, dark.z);
    for (int s = -1; s <= 1; s += 2)
        block(V3(s * w * .78f, .27f, -.035f), V3(w * .20f, .27f, .070f), .045f, [&](float, float b, float) { return V3(-s * .022f * (b + 1), 0, 0); }, 4);
    block(V3(0, .29f, -.105f), V3(w * .84f, .285f, .025f), .02f);
    if (head) {
        tint(SILVER, MAT_CHROME);
        for (int s = -1; s <= 1; s += 2) rod(V3(s * .055f, .58f, -.062f), V3(s * .055f, .68f, -.058f), .006f);
        tint(c, MAT_CLOTH);
        block(V3(0, .725f, -.05f), V3(.125f, .080f, .050f), .045f, [&](float a, float b, float) { return V3(-a * .012f * b, 0, .012f * a * a); }, 4);
    }
    glPopMatrix();
}
static void door(const Plan &p, int side, float z0, float z1) {  // card, arm rest, handle and loudspeaker of one door
    const Cabin &k = p.k;
    float in = k.side - .055f, y = k.belt, len_ = (z1 - z0) / 2, mid = (z0 + z1) / 2;
    auto wall = [&](float depth, float h, float z) { return V3(side * (in - depth), h, z); };
    std::vector<V3> line;  // x is how far it stands into the cabin
    line.push_back(V3(-.055f, y + .004f, 0));
    line.push_back(V3(-.010f, y + .010f, 0));
    line.push_back(V3(.004f, y - .012f, 0));
    line.push_back(V3(.004f, y - .10f, 0));
    line.push_back(V3(-.012f, y - .20f, 0));
    line.push_back(V3(-.005f, y - .33f, 0));
    line.push_back(V3(.012f, y - .45f, 0));
    line.push_back(V3(.006f, p.floor, 0));
    line = smoothLine(line, 4);
    std::vector<V3> nor(line.size());
    for (size_t i = 0; i < line.size(); i++) {
        V3 d = line[std::min(i + 1, line.size() - 1)] - line[i ? i - 1 : 0];
        nor[i] = norm(V3(side * d.y, d.x, 0));
        if (nor[i].x * -side + nor[i].y * .5f < 0) nor[i] = nor[i] * -1;
    }
    for (size_t i = 0; i + 1 < line.size(); i++) {
        bool hard = line[i].y > y - .13f;
        tint(hard ? p.s.dash : line[i].y > y - .32f ? mix(p.s.seat, p.s.lower, .5f) : p.s.lower, hard ? MAT_PLAIN : MAT_CLOTH);
        glBegin(GL_QUADS);
        point(nor[i], wall(line[i].x, line[i].y, z0));
        point(nor[i], wall(line[i].x, line[i].y, z1));
        point(nor[i + 1], wall(line[i + 1].x, line[i + 1].y, z1));
        point(nor[i + 1], wall(line[i + 1].x, line[i + 1].y, z0));
        glEnd();
    }
    tint(p.s.dash, MAT_PLAIN);
    block(V3(side * (in - .030f), y - .245f, mid - .02f), V3(.042f, .024f, len_ * .62f), .018f, [&](float, float, float d) { return V3(0, .03f * smooth(.2f, 1, d), 0); });
    tint(p.s.trim, p.s.trimMat);
    block(V3(side * (in - .004f), y - .135f, mid), V3(.008f, .009f, len_ * .86f), .005f);
    tint(SILVER, MAT_CHROME);
    block(V3(side * (in - .012f), y - .085f, mid + len_ * .52f), V3(.010f, .013f, .042f), .008f);
    tint(V3(.02f, .02f, .022f), MAT_PLAIN);
    for (int i = 0; i < 3; i++) block(V3(side * (in - .034f), y - .200f, mid + len_ * .30f - i * .045f), V3(.012f, .006f, .015f), .004f);
    glPushMatrix();
    glTranslatef(side * (in - .010f), y - .43f, mid + len_ * .55f);
    glRotatef(-side * 90.f, 0, 1, 0);
    tint(V3(.03f, .03f, .032f), MAT_CLOTH);
    disc(.075f, .006f);
    tint(V3(.30f, .30f, .31f), MAT_PLAIN);
    ring(.076f, .004f, 28, 5);
    glPopMatrix();
}
// Trim over the frame of the windscreen, and the ceiling between the windows.
static void frameParts(int t, const Plan &p) {
    const Cabin &k = p.k;
    V3 cloth(.60f, .585f, .56f);
    float w = k.side - .19f, len_ = std::max(.3f, k.topZ - k.back - .45f);
    auto edge = [&](float u) { return -.13f * u * u * w * w * 2; };  // the glass is curved, seen from above
    tint(cloth, MAT_CLOTH);
    std::vector<V3> line;
    line.push_back(V3(0, k.topY + .006f, k.topZ + .035f));
    line.push_back(V3(0, k.topY - .018f, k.topZ + .010f));
    line.push_back(V3(0, k.topY - .016f, k.topZ - .025f));
    line.push_back(V3(0, k.topY + .006f, k.topZ - .070f));
    line.push_back(V3(0, k.topY + .022f, k.topZ - .16f));
    line.push_back(V3(0, k.topY + .030f, k.topZ - .16f - len_ * .4f));
    line.push_back(V3(0, k.topY + .010f, k.topZ - .16f - len_));
    line = smoothLine(line, 4);
    int n = (int)line.size();
    for (int i = 0; i + 1 < n; i++) {
        glBegin(GL_QUAD_STRIP);
        for (int j = 0; j <= 16; j++)
            for (int q = 0; q < 2; q++) {
                float u = j / 8.f - 1;
                V3 a = line[std::max(i + q - 1, 0)], b = line[std::min(i + q + 1, n - 1)], m = line[i + q];
                point(norm(V3(-u * .25f, b.z - a.z, a.y - b.y)), V3(u * w, m.y - .035f * u * u * u * u, m.z + edge(u) * (1 - (i + q) / (n - 1.f))));
            }
        glEnd();
    }
    glColor3f(.46f, .45f, .43f);
    for (int s = -1; s <= 1; s += 2) {  // the pillars on both sides of it
        V3 a(s * (k.side - .055f), k.baseY - .05f, k.baseZ - .16f * k.side * k.side - .03f), b(s * (w + .005f), k.topY - .012f, k.topZ + edge(1) - .010f), d = norm(b - a);
        float broad = t == C_SWIFT ? 2.6f : t == C_SUV ? 1.4f : 1;
        a.z -= (broad - 1) * .045f, b.z -= (broad - 1) * .045f;
        b = b + d * .05f + V3(s * .01f, .03f, 0);  // its end disappears in the ceiling
        V3 in = norm(V3(-s * 1.f, 0, -.55f)), out = norm(cross(d, in));
        in = cross(out, d);
        for (int i = 0; i < 10; i++) {
            float t0 = i / 10.f, t1 = (i + 1) / 10.f;
            glBegin(GL_QUAD_STRIP);
            for (int j = 0; j <= 10; j++) {
                float q = j * 2 * PI / 10;
                V3 r = in * (std::cos(q) * .022f) + out * (std::sin(q) * .034f * broad), m = in * (std::cos(q) * .034f) + out * (std::sin(q) * .022f);
                auto at = [&](float t) { return mix(a, b, t) + V3(s * .035f, .02f, 0) * (std::sin(t * PI)); };
                point(norm(m), at(t0) + r);
                point(norm(m), at(t1) + r);
            }
            glEnd();
        }
    }
}
static void shellParts(const Plan &p) {  // floor, bulkheads, visors, belts
    const Cabin &k = p.k;
    float w = k.side - .03f, y = p.floor, back = k.back;
    tint(V3(.045f, .045f, .048f), MAT_CLOTH);
    glBegin(GL_QUADS);
    V3 up(0, 1, 0), rear(0, 0, -1), front(0, 0, 1);
    point(up, V3(-w, y, back));
    point(up, V3(-w, y, k.baseZ));
    point(up, V3(w, y, k.baseZ));
    point(up, V3(w, y, back));
    float fz = std::min(p.dashZ + .42f, k.baseZ - .02f);
    point(rear, V3(-w, y, fz));
    point(rear, V3(-w, k.baseY - .06f, k.baseZ));
    point(rear, V3(w, k.baseY - .06f, k.baseZ));
    point(rear, V3(w, y, fz));
    glColor3f(.10f, .10f, .105f);
    point(front, V3(-w, y, back));
    point(front, V3(w, y, back));
    point(front, V3(w, k.belt - .02f, back));
    point(front, V3(-w, k.belt - .02f, back));
    point(up, V3(-w, k.belt - .02f, back));
    point(up, V3(w, k.belt - .02f, back));
    point(up, V3(w, k.belt + .01f, back - .35f));
    point(up, V3(-w, k.belt + .01f, back - .35f));
    glEnd();
    for (int s = -1; s <= 1; s += 2) {  // sun visors, folded up
        tint(V3(.50f, .485f, .46f), MAT_CLOTH);
        glPushMatrix();
        glTranslatef(s * k.side * .47f, k.topY + .004f, k.topZ - .075f);
        glRotatef(7, 1, 0, 0);
        block(V3(), V3(.155f, .007f, .055f), .006f);
        glPopMatrix();
        tint(V3(.05f, .05f, .055f), MAT_CLOTH);  // seat belt
        float bz = p.eye.z - .22f, bx = s * (k.side - .10f);
        glBegin(GL_QUADS);
        point(front, V3(bx - .023f, p.floor + .25f, bz - .06f));
        point(front, V3(bx + .023f, p.floor + .25f, bz - .06f));
        point(front, V3(bx - s * .10f + .023f, k.topY - .12f, bz - .10f));
        point(front, V3(bx - s * .10f - .023f, k.topY - .12f, bz - .10f));
        glEnd();
    }
}
static void toMirror(const Plan &p) {  // it stands halfway between the driver and the road behind
    V3 m(0, p.k.topY - .080f, p.k.topZ + .035f), n = norm(norm(p.eye - m) + V3(0, 0, -1));
    glTranslatef(m.x, m.y, m.z);
    glRotatef(deg(std::atan2(n.x, n.z)), 0, 1, 0);
}
static void interior(int t, int hand) {
    Plan p = planOf(t, hand);
    const Cabin &k = p.k;
    shellParts(p);
    frameParts(t, p);
    dashboard(p);
    instruments(p);
    console(p);
    float seatY = p.eye.y - .80f, back = p.eye.z - .02f, w = .25f;
    for (int s = -1; s <= 1; s += 2) seat(V3(s * std::fabs(p.drive), seatY, back + .12f), w, p.s.seat, true, 14);
    if (t != C_SPORT && t != C_VAN) {  // the bench behind
        float z = std::max(back - .74f, k.back + .34f);
        for (int s = -1; s <= 1; s++) seat(V3(s * (k.side - .10f) * .62f, seatY + .06f, z), (k.side - .10f) * .33f, p.s.seat, s != 0, 16);
    }
    float mid = p.eye.z - .36f;
    for (int s = -1; s <= 1; s += 2) {
        door(p, s, mid, p.dashZ + .14f);
        if (mid - .05f > k.back + .3f) door(p, s, std::max(k.back, mid - 1.05f), mid - .03f);
    }
    glPushMatrix();  // steering column and stalks
    glTranslatef(p.wheel.x, p.wheel.y, p.wheel.z);
    glRotatef(180, 0, 1, 0);
    glRotatef(-WHEEL_TILT, 1, 0, 0);
    tint(p.s.dash, MAT_PLAIN);
    block(V3(0, -.005f, -.135f), V3(.050f, .050f, .095f), .03f);
    tint(V3(.03f, .03f, .032f), MAT_PLAIN);
    for (int s = -1; s <= 1; s += 2) {
        rod(V3(s * .045f, .010f, -.060f), V3(s * .145f, .035f, -.045f), .0065f);
        block(V3(s * .150f, .036f, -.045f), V3(.018f, .009f, .009f), .008f);
    }
    glPopMatrix();
    tint(V3(.04f, .04f, .042f), MAT_PLAIN);  // pedals
    for (int i = 0; i < 2; i++) block(V3(p.drive - .02f - i * .12f, p.floor + .13f, p.dashZ + .20f), V3(i ? .028f : .045f, i ? .06f : .035f, .012f), .008f);
    glPushMatrix();
    toMirror(p);
    tint(V3(.03f, .03f, .032f), MAT_PLAIN);
    block(V3(0, 0, -.013f), V3(.122f, .036f, .014f), .013f);
    rod(V3(0, .02f, -.02f), V3(0, .085f, -.035f), .008f);
    glPopMatrix();
}
static void steeringWheel(const Style &s, bool plain) {
    tint(V3(.035f, .035f, .037f), MAT_PLAIN);
    glPushMatrix();
    ring(WHEEL_R, .0145f, 48, 12);
    glPopMatrix();
    if (plain) {
        for (int i = 0; i < 3; i++) rod(V3(0, 0, -.03f), V3(std::cos(i * 2.094f - PI / 2) * WHEEL_R, std::sin(i * 2.094f - PI / 2) * WHEEL_R, 0), .008f);
        block(V3(0, 0, -.025f), V3(.045f, .045f, .02f), .02f);
        return;
    }
    block(V3(0, -.004f, -.022f), V3(.072f, .056f, .026f), .024f, [](float a, float b, float d) { return V3(-a * .014f * (1 - b), 0, -.010f * a * a * (d + 1)); }, 4);
    for (int k = -1; k <= 1; k += 2)
        block(V3(k * .118f, .004f, -.020f), V3(.060f, .017f, .008f), .007f, [&](float a, float, float) { return V3(0, 0, .010f * (a * k + 1)); });
    block(V3(0, -.115f, -.018f), V3(.017f, .062f, .008f), .007f, [](float, float b, float) { return V3(0, 0, .008f * (1 - b)); });
    tint(s.trim, s.trimMat);
    for (int k = -1; k <= 1; k += 2) block(V3(k * .105f, .004f, -.010f), V3(.022f, .011f, .004f), .003f);
    tint(V3(.55f, .56f, .58f), MAT_CHROME);
    glPushMatrix();
    glTranslatef(0, .004f, .0045f);
    ring(.015f, .0022f, 24, 5);
    glPopMatrix();
}
// ---------- the bus, the CNG and the rickshaw ----------
static const Style WORK = {V3(.12f, .125f, .13f), V3(.30f, .34f, .36f), V3(.10f, .20f, .34f), SILVER, MAT_CHROME, 0};
static Plan busPlan(int hand) {
    Plan p;
    p.k = CABINS[C_BUS];
    p.s = WORK;
    p.eye = driverEye(C_BUS);
    p.drive = p.eye.x;
    p.floor = .92f;
    p.dashY = p.eye.y - .42f;
    p.dashZ = p.eye.z + .66f;
    p.wheel = V3(p.drive, p.eye.y - .50f, p.eye.z + .45f);
    p.cluster = V3(p.drive, p.dashY - .010f, p.dashZ - .02f);
    p.screen = V3(p.drive + hand * .34f, p.dashY - .01f, p.dashZ - .01f);
    return p;
}
static void busInside(int hand) {
    Plan p = busPlan(hand);
    float W = SPEC[C_BUS].halfW - .04f, L = SPEC[C_BUS].halfL, F = p.floor;
    V3 cream(.62f, .60f, .53f), steel(.66f, .67f, .68f);
    tint(V3(.10f, .10f, .105f), MAT_PLAIN);
    block(V3(0, F - .03f, 0), V3(W, .03f, L), .005f);
    for (int s = -1; s <= 1; s += 2) {
        tint(cream, MAT_PLASTER);
        block(V3(s * W, (F + 1.45f) / 2, 0), V3(.02f, (1.45f - F) / 2, L), .01f);
        block(V3(s * W, 2.36f, 0), V3(.03f, .20f, L), .02f);
        tint(steel, MAT_CHROME);
        for (int i = 0; i <= 9; i++) {
            float z = -L * .93f + i * .94f - .06f;
            block(V3(s * W, 1.82f, std::min(z, L - .08f)), V3(.022f, .40f, .045f), .01f);
        }
        block(V3(s * W, 1.80f, 0), V3(.010f, .010f, L), .008f);  // the window bar
        rod(V3(s * .42f, 2.42f, -L * .9f), V3(s * .42f, 2.42f, L * .62f), .016f);
        tint(V3(.02f, .02f, .02f), MAT_CLOTH);
        for (int i = 0; i < 12; i++) {  // straps to hold on to
            float z = -L * .85f + i * .62f;
            rod(V3(s * .42f, 2.41f, z), V3(s * .42f, 2.22f, z), .006f);
        }
    }
    tint(V3(.70f, .69f, .64f), MAT_PLASTER);
    glBegin(GL_QUADS);
    for (int i = 0; i < 12; i++) {  // the arched ceiling
        float a = i / 6.f - 1, b = (i + 1) / 6.f - 1;
        auto at = [&](float u, float z) { point(norm(V3(-u * .5f, -1, 0)), V3(u * W, 2.92f - .42f * u * u * u * u, z)); };
        at(a, -L);
        at(b, -L);
        at(b, L);
        at(a, L);
    }
    glEnd();
    tint(cream, MAT_PLASTER);
    block(V3(0, (F + 1.60f) / 2, -L), V3(W, (1.60f - F) / 2, .03f), .01f);
    block(V3(0, 2.62f, -L), V3(W, .28f, .03f), .01f);
    block(V3(0, 2.70f, L), V3(W, .20f, .05f), .03f);  // over the windscreen
    block(V3(0, 1.12f, L), V3(W, .23f, .03f), .02f);
    tint(steel, MAT_CHROME);
    for (int s = -1; s <= 1; s += 2) block(V3(s * (W - .02f), 1.92f, L), V3(.045f, .60f, .04f), .03f);
    block(V3(0, 1.92f, L + .02f), V3(.018f, .60f, .02f), .01f);
    for (int s = -1; s <= 1; s += 2)
        for (int i = 0; i < 9; i++) {
            float z = -L * .88f + i * .82f;
            if (s * hand > 0 && i > 6) continue;
            seat(V3(s * .74f, F + .46f, z), .20f, WORK.seat, false, 10);
            seat(V3(s * .32f, F + .46f, z), .20f, WORK.seat, false, 10);
        }
    seat(V3(p.drive, p.eye.y - .72f, p.eye.z + .10f), .24f, V3(.13f, .13f, .14f), true, 10);
    tint(V3(.16f, .16f, .17f), MAT_PLAIN);
    block(V3(p.drive, (F + p.eye.y - .80f) / 2, p.eye.z), V3(.20f, (p.eye.y - .80f - F) / 2, .20f), .02f);
    tint(p.s.dash, MAT_PLAIN);  // the dashboard runs across, higher round the driver
    block(V3(0, p.dashY - .20f, L - .16f), V3(W - .03f, .16f, .16f), .05f);
    block(V3(p.drive, p.dashY - .12f, p.dashZ + .08f), V3(.40f, .15f, .13f), .05f, [&](float, float b, float) { return V3(0, 0, .05f * b); });
    tint(V3(.24f, .15f, .10f), MAT_CLOTH);  // cloth over the engine
    block(V3(hand * .12f, F + .24f, L - .72f), V3(.36f, .24f, .52f), .08f);
    tint(V3(.03f, .03f, .032f), MAT_PLAIN);
    rod(V3(hand * -.16f, F + .3f, p.eye.z + .28f), V3(hand * -.18f, F + .85f, p.eye.z + .34f), .010f);
    block(V3(hand * -.18f, F + .88f, p.eye.z + .345f), V3(.024f, .030f, .024f), .022f);
    instruments(p);
    static const V3 ART[] = {V3(.85f, .10f, .12f), V3(.95f, .72f, .08f), V3(.05f, .45f, .30f), V3(.90f, .30f, .50f), V3(.08f, .30f, .65f)};
    for (int i = 0; i < 25; i++) {  // the fringe every bus has along the top of its windscreen
        tint(ART[i % 5], MAT_CLOTH);
        block(V3((i - 12) * .088f, 2.455f + .012f * (i % 2), L - .06f), V3(.036f, .050f, .006f), .005f);
    }
    glPushMatrix();
    glTranslatef(p.wheel.x, p.wheel.y, p.wheel.z);
    glRotatef(180, 0, 1, 0);
    glRotatef(-48, 1, 0, 0);
    tint(p.s.dash, MAT_PLAIN);
    rod(V3(0, 0, -.60f), V3(0, 0, -.02f), .035f);
    glPopMatrix();
    tint(V3(.03f, .03f, .032f), MAT_PLAIN);  // the mirrors outside
    for (int s = -1; s <= 1; s += 2) {
        rod(V3(s * W * .95f, 2.3f, L), V3(s * (W + .24f), 2.2f, L + .25f), .015f);
        block(V3(s * (W + .24f), 2.03f, L + .25f), V3(.09f, .18f, .03f), .02f);
        tint(V3(.45f, .50f, .55f), MAT_GLASS);
        block(V3(s * (W + .24f), 2.03f, L + .222f), V3(.075f, .165f, .004f), .003f);
        tint(V3(.03f, .03f, .032f), MAT_PLAIN);
    }
}
static void cngInside() {
    tint(V3(.07f, .07f, .075f), MAT_PLAIN);
    block(V3(0, .96f, .62f), V3(.50f, .035f, .09f), .02f);
    block(V3(0, .95f, .53f), V3(.105f, .062f, .045f), .03f);
    glPushMatrix();
    glTranslatef(0, .965f, .480f);
    glRotatef(180, 0, 1, 0);
    glRotatef(-30, 1, 0, 0);
    dialFace(.048f);
    glPopMatrix();
    tint(V3(.55f, .56f, .54f), MAT_CHROME);
    for (int s = -1; s <= 1; s += 2) rod(V3(s * .53f, 1.04f, .715f), V3(s * .53f, 1.61f, .565f), .014f);
    rod(V3(-.53f, 1.045f, .715f), V3(.53f, 1.045f, .715f), .012f);
    rod(V3(-.53f, 1.610f, .565f), V3(.53f, 1.610f, .565f), .014f);
    tint(V3(.03f, .03f, .032f), MAT_PLAIN);
    for (int s = -1; s <= 1; s += 2) rod(V3(s * .20f, 1.0f, .46f), V3(s * .335f, 1.0f, .44f), .021f);
    static const V3 ART[] = {V3(.85f, .10f, .12f), V3(.95f, .72f, .08f), V3(.05f, .45f, .30f), V3(.90f, .30f, .50f), V3(.08f, .30f, .65f)};
    for (int i = 0; i < 17; i++) {
        tint(ART[i % 5], MAT_CLOTH);
        block(V3((i - 8) * .062f, 1.578f - .008f * (i % 2), .555f), V3(.026f, .028f, .004f), .003f);
    }
}

// ---------- drawing ----------
static GLuint lists[C_TYPES][2], rims[2];
static float dialRest(float v) { return clampf(v, 0, 1.05f); }
static const char *const TURNS[] = {"Straight on", "Turn left", "Turn right", "Keep left", "Keep right", "Turn round"};
static void turnArrow(int turn, float r) {
    glBegin(GL_LINE_STRIP);
    glNormal3f(0, 0, 1);
    glVertex3f(0, -r, 0);
    float side = turn == T_LEFT || turn == T_KEEP_LEFT || turn == T_BACK ? -1 : 1, x = 0, y = r, dx = 0, dy = 1;
    if (turn == T_LEFT || turn == T_RIGHT) {
        glVertex3f(0, r * .3f, 0);
        x = side * r * .9f, y = r * .3f, dx = side, dy = 0;
    } else if (turn == T_KEEP_LEFT || turn == T_KEEP_RIGHT) {
        glVertex3f(0, -r * .1f, 0);
        x = side * r * .7f, y = r * .8f, dx = side * .61f, dy = .79f;
    } else if (turn == T_BACK) {
        glVertex3f(0, r * .7f, 0);
        glVertex3f(-r * .8f, r * .7f, 0);
        x = -r * .8f, y = -r * .4f, dy = -1;
    }
    glVertex3f(x, y, 0);
    glEnd();
    glBegin(GL_TRIANGLES);
    glVertex3f(x + dx * r * .35f, y + dy * r * .35f, 0);
    glVertex3f(x - dy * r * .38f - dx * r * .2f, y + dx * r * .38f - dy * r * .2f, 0);
    glVertex3f(x + dy * r * .38f - dx * r * .2f, y - dx * r * .38f - dy * r * .2f, 0);
    glEnd();
}
static void screenPicture(const Car &c, const Gauges &g, const Plan &p) {  // clock, the way to go, and the radio
    const float W = .118f, H = .062f;
    glPushMatrix();
    glTranslatef(p.screen.x, p.screen.y, p.screen.z);
    glRotatef(180, 0, 1, 0);
    glRotatef(-10, 1, 0, 0);
    tint(V3(.02f, .02f, .022f), MAT_PLAIN);
    block(V3(0, 0, -.004f), V3(W + .012f, H + .010f, .010f), .007f);
    float dim = mix(1, .62f, g.night);
    glow(true, mix(1.2f, .55f, g.night));
    glColor3f(.045f, .075f, .13f);
    rect(-W, -H, W, H, .0070f);
    glTranslatef(0, 0, .0076f);
    glColor3f(.10f, .16f, .26f);
    rect(-W, H - .020f, W, H);
    glTranslatef(0, 0, .0004f);
    char b[64];
    int m = (int)(g.clock * 60) % 1440;
    std::snprintf(b, sizeof b, "%02d:%02d", m / 60, m % 60);
    pen(1.4f);
    glColor3f(.92f * dim, .95f * dim, dim);
    words(b, -W + .006f, H - .015f, .010f, -1);
    std::snprintf(b, sizeof b, "%d C", 24 + (int)(6 * std::sin((g.clock - 9) / 24 * 2 * PI)) - (g.wet ? 3 : 0));
    words(b, W - .006f, H - .015f, .010f, 1);
    if (G.gps.on) {
        glColor3f(.72f * dim, .50f * dim, dim);
        pen(4);
        glPushMatrix();
        glTranslatef(-W * .62f, -.002f, 0);
        turnArrow(G.gps.turn, .022f);
        glPopMatrix();
        glColor3f(.95f * dim, .96f * dim, dim);
        pen(2);
        float d = G.gps.turn == T_AHEAD ? G.gps.metres : G.gps.turnIn;
        if (d >= 1000)
            std::snprintf(b, sizeof b, "%.1f km", d / 1000);
        else
            std::snprintf(b, sizeof b, "%d m", (int)(d / 10 + .5f) * 10);
        words(b, -W * .24f, .010f, .020f, -1, W * 1.15f);
        pen(1.3f);
        words(TURNS[G.gps.turn], -W * .24f, -.010f, .009f, -1, W * 1.15f);
        words(G.gps.street, -W * .24f, -.026f, .009f, -1, W * 1.15f);
    } else {
        const char *street = streetName();
        glColor3f(.95f * dim, .96f * dim, dim);
        pen(2);
        words(*street ? street : "Port Calder", 0, .004f, .013f, 0, W * 1.85f);
        pen(1.3f);
        glColor3f(.60f * dim, .70f * dim, .85f * dim);
        words(SPEC[c.type].name, 0, -.018f, .009f, 0, W * 1.85f);
    }
    glColor3f(.45f * dim, .85f * dim, .60f * dim);
    pen(1.3f);
    words(radioName(), 0, -H + .007f, .009f, 0, W * 1.85f);
    glow(false);
    glPopMatrix();
}
static void warning(float x, float y, bool on, V3 c, const char *what) {
    if (!on) c = V3(.05f, .05f, .055f);
    glColor3f(c.x, c.y, c.z);
    if (*what == '<' || *what == '>') {
        float s = *what == '<' ? -1.f : 1.f;
        glBegin(GL_TRIANGLES);
        glNormal3f(0, 0, 1);
        glVertex3f(x + s * .008f, y, .002f);
        glVertex3f(x - s * .002f, y + .0075f, .002f);
        glVertex3f(x - s * .002f, y - .0075f, .002f);
        glEnd();
        rect(x - (s > 0 ? .008f : -.002f), y - .003f, x + (s > 0 ? -.002f : .008f), y + .003f, .002f);
        return;
    }
    glPushMatrix();
    glTranslatef(0, 0, .002f);
    words(what, x, y - .003f, .0065f);
    glPopMatrix();
}
static void liveGauges(const Car &c, const Gauges &g, const Plan &p) {
    float kmh = c.speed() * 3.6f, gain = mix(1.6f, .9f, g.night);
    bool blink = std::fmod(G.time + c.type * .13f, .72f) < .38f, hurt = c.health < 45;
    char b[32];
    glPushMatrix();
    toCluster(p);
    glow(true, gain);
    if (p.s.screen == 0) {
        for (int k = 0; k < 2; k++) {
            glPushMatrix();
            glTranslatef(k ? .078f : -.078f, 0, .002f);
            if (k)
                dialMarks(DIAL, topSpeed(c.type), 20, 2);
            else
                dialMarks(DIAL, 8, 1, .80f);
            glColor3f(1, .16f, .06f);
            needle(DIAL, dialRest(k ? kmh / topSpeed(c.type) : g.rpm * .82f));
            glPopMatrix();
        }
        glColor3f(.85f, .90f, .95f);
        pen(1.4f);
        glPushMatrix();
        glTranslatef(0, 0, .003f);
        std::snprintf(b, sizeof b, "%d", (int)(kmh + .5f));
        words(b, 0, -.004f, .013f, 0, .04f);
        words("km/h", .078f, -.030f, .0062f);
        words("x1000", -.078f, -.030f, .0062f);
        int gear = c.fwdSpeed() < -.4f ? -1 : kmh < 2 ? 0 : 1 + std::min((int)(std::fabs(c.fwdSpeed()) / 11), 4);
        if (gear > 0)
            std::snprintf(b, sizeof b, "D%d", gear);
        else
            std::snprintf(b, sizeof b, "%s", gear ? "R" : c.hand ? "P" : "N");
        words(b, 0, -.026f, .010f);
        glPopMatrix();
    } else {  // big numbers and a bar for the power
        glColor3f(.35f, .95f, .85f);
        pen(3);
        glPushMatrix();
        glTranslatef(0, 0, .003f);
        std::snprintf(b, sizeof b, "%d", (int)(kmh + .5f));
        words(b, .012f, -.018f, .050f, 1);
        pen(1.4f);
        words("km/h", .020f, -.018f, .010f, -1);
        words(c.fwdSpeed() < -.4f ? "R" : c.hand || kmh < 1 ? "P" : "D", .080f, .010f, .016f);
        glPopMatrix();
        for (int i = 0; i < 20; i++) {
            bool on = i < g.rpm * 20;
            glColor3f(on ? .20f : .03f, on ? .70f : .06f, on ? .95f : .07f);
            rect(-.105f + i * .0105f, -.044f, -.097f + i * .0105f, -.034f, .002f);
        }
    }
    warning(-.022f, .044f, (c.blink > 0 || c.stall > 0) && blink, V3(.10f, 1, .20f), "<");
    warning(.022f, .044f, (c.blink < 0 || c.stall > 0) && blink, V3(.10f, 1, .20f), ">");
    pen(1.2f);
    warning(-.010f, .028f, c.hand, V3(1, .10f, .05f), "(P)");
    warning(.012f, .028f, hurt, V3(1, .62f, .05f), "ENG");
    warning(0, -.044f, g.night > .1f, V3(.15f, .45f, 1), "LIGHTS");
    glow(false);
    glPopMatrix();
}
static float rimAngle(const Car &c) { return c.steerNow * 2.1f; }  // to the left
static void drawRim(const Car &c, const Plan &p, bool bus) {
    int k = bus;
    if (!rims[k]) {
        rims[k] = glGenLists(1);
        glNewList(rims[k], GL_COMPILE);
        steeringWheel(STYLES[C_SEDAN], bus);
        glEndList();
    }
    glPushMatrix();
    glTranslatef(p.wheel.x, p.wheel.y, p.wheel.z);
    glRotatef(180, 0, 1, 0);
    glRotatef(bus ? -48.f : -WHEEL_TILT, 1, 0, 0);
    glRotatef(deg(rimAngle(c)), 0, 0, 1);
    if (bus) glScalef(1.3f, 1.3f, 1.3f);
    glCallList(rims[k]);
    glPopMatrix();
}
static void rearView(const Plan &p, const Gauges &g) {
    glPushMatrix();
    toMirror(p);
    glow(true);
    if (g.mirror) {
        useTex(g.mirror);
        if (!modern) glTexEnvi(GL_TEXTURE_ENV, GL_TEXTURE_ENV_MODE, GL_MODULATE);
        glColor3f(.86f, .90f, .92f);
    } else
        glColor3f(.20f, .23f, .26f);
    static const float X = .114f, Y = .029f, CUT = .010f;
    static const float P[8][2] = {{-X + CUT, -Y}, {X - CUT, -Y}, {X, -Y + CUT}, {X, Y - CUT}, {X - CUT, Y}, {-X + CUT, Y}, {-X, Y - CUT}, {-X, -Y + CUT}};
    glBegin(GL_POLYGON);
    glNormal3f(0, 0, 1);
    for (int i = 0; i < 8; i++) {
        glTexCoord2f(.5f - P[i][0] / X * .5f, .5f + P[i][1] / Y * .5f);  // left and right swapped
        glVertex3f(P[i][0], P[i][1], .0025f);
    }
    glEnd();
    useTex(0);
    glow(false);
    glPopMatrix();
}
struct Glass {  // the windscreen as a slope: across, and up along it
    V3 base, up, out;
    float high, half;
    Glass(int t) {
        const Cabin &k = CABINS[t];
        V3 d = V3(0, k.topY - k.baseY, k.topZ - k.baseZ);
        base = V3(0, k.baseY, k.baseZ);
        high = len(d);
        up = d * (1 / high);
        out = V3(0, -up.z, up.y);
        half = t == C_CNG ? .50f : t == C_BUS ? 1.1f : k.side - .08f;
    }
    V3 at(float x, float v, float lift) const { return base + V3(x, 0, -.16f * x * x) + up * v + out * lift; }
};
static const float REST = .05f, WIPE = 1.3f;  // seconds there and back
float wipeAngle(float time) { return .925f * (1 - std::cos(std::fmod(time, WIPE) / WIPE * 2 * PI)); }
struct Blade {
    float x, length;
};
static int blades(int t, int hand, const Glass &s, Blade b[2]) {
    float l = std::min(s.high * .92f, .56f);
    if (t == C_CNG) {
        b[0] = {0, .40f};
        return 1;
    }
    b[0] = {hand * s.half * .62f, l};
    b[1] = {-hand * s.half * .12f, l};
    return 2;
}
static void wipers(int t, int hand, float angle) {
    Glass s(t);
    Blade b[2];
    for (int i = 0, n = blades(t, hand, s, b); i < n; i++) {
        float a = REST + angle, dx = -hand * std::cos(a), dy = std::sin(a);
        V3 p = s.at(b[i].x, .0f, .012f), q = s.at(b[i].x + dx * b[i].length, dy * b[i].length, .012f), m = mix(p, q, .52f), e = mix(p, q, .18f);
        tint(V3(.03f, .03f, .03f), MAT_PLAIN);
        rod(p + s.out * .012f, m + s.out * .012f, .0045f);
        rod(e, q, .0038f);
    }
}
void drawDrops(const Car &c, float time, float rain) {
    int hand = driverSide();
    if (rain < .05f || c.type == C_RICKSHAW || isBike(c.type) || !hasCabin(c.type)) return;
    Glass s(c.type);
    Blade b[2];
    int n = blades(c.type, hand, s, b);
    glBegin(GL_QUADS);
    for (int i = 0; i < 420; i++) {
        Rng r(i * 7 + 3);
        r.next();
        float x = r.range(-1, 1) * s.half, v = r.f() * s.high, when = r.f(), size = r.range(.0016f, .0042f), life = r.range(2.5f, 6);
        int turn = (int)((time + when * life) / life);
        Rng q(i * 131 + turn * 17);  // a new place each time
        q.next();
        x += q.range(-.05f, .05f);
        v += q.range(-.04f, .04f);
        float age = std::fmod(time + when * life, life), dry = 9;
        for (int k = 0; k < n; k++) {
            float dx = (x - b[k].x) * -hand, d = std::sqrt(dx * dx + v * v);
            if (d > b[k].length || d < b[k].length * .15f) continue;
            float a = std::acos(clampf((REST - std::atan2(v, dx)) / .925f + 1, -1, 1)) / (2 * PI) * WIPE, now = std::fmod(time, WIPE);  // passes at a and WIPE - a
            float s1 = std::fmod(now - a + WIPE, WIPE), s2 = std::fmod(now + a, WIPE);
            dry = std::min(dry, std::min(s1, s2));
        }
        if (age > dry || r.f() > rain * 1.1f) continue;
        v -= age * age * .004f;
        if (v < 0 || v > s.high) continue;
        V3 at = s.at(x, v, -.002f), w(size, 0, 0), h = s.up * (size * 1.25f);
        float k = clampf(age * 12, 0, 1);
        for (int j = 0; j < 2; j++) {
            if (j)
                glColor4f(.95f, .97f, 1, .55f * k), w = w * .4f, h = h * .4f, at = at + s.up * (size * .4f);
            else
                glColor4f(.42f, .47f, .52f, .50f * k);
            V3 p[4] = {at - w - h, at + w - h, at + w + h, at - w + h};
            for (int m = 0; m < 4; m++) {
                p[m] = carPoint(c, p[m]);
                glTexCoord2f((float)(m == 1 || m == 2), (float)(m > 1));
                glVertex3f(p[m].x, p[m].y, p[m].z);
            }
        }
    }
    glEnd();
}
void gripWheel(const Car &c, V3 grip[2], V3 &pedals) {
    int hand = driverSide();
    bool bus = c.type == C_BUS;
    Plan p = bus ? busPlan(hand) : planOf(c.type, hand);
    float a = clampf(rimAngle(c), -.85f, .85f), tilt = (bus ? 48 : WHEEL_TILT) * PI / 180, R = WHEEL_R * (bus ? 1.3f : 1);
    pedals = V3(p.drive, p.floor + .11f, std::min(p.dashZ + .13f, p.eye.z + .82f));
    for (int k = 0; k < 2; k++) {
        float q = (k ? .12f : PI - .12f) + a, x = std::cos(q) * R, y = std::sin(q) * R;  // as the driver sees the wheel
        grip[k] = p.wheel + V3(-x, y * std::cos(tilt), y * std::sin(tilt));
    }
}
static void bikeGauges(const Car &c, const Gauges &g) {
    V3 at;
    float tip, steer = bikeSteer(c.steerNow, c.speed());
    bool sport = c.type == C_RBIKE;
    char b[32];
    bikeDial(c.type, steer, at, tip);
    glPushMatrix();
    glTranslatef(at.x, at.y, at.z);
    glRotatef(steer * 180 / PI, 0, 1, 0);
    glRotatef(tip, 1, 0, 0);
    glRotatef(180, 0, 1, 0);
    glPushMatrix();
    float x = sport ? 0 : -.043f, w = sport ? .070f : .040f, h = sport ? .038f : .034f;  // the lit panel
    tint(sport ? V3(.30f, .38f, .42f) : V3(.62f, .30f, .06f), MAT_PLAIN);
    glow(true, mix(1.0f, .75f, g.night));
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glVertex3f(x - w, -h, .0015f);
    glVertex3f(x + w, -h, .0015f);
    glVertex3f(x + w, h, .0015f);
    glVertex3f(x - w, h, .0015f);
    glEnd();
    glColor3f(.02f, .02f, .025f);
    pen(2.4f);
    std::snprintf(b, sizeof b, "%d", (int)(c.speed() * 3.6f + .5f));
    glTranslatef(0, 0, .0025f);
    words(b, x, sport ? -.010f : -.006f, .026f);
    pen(1.3f);
    words("km/h", x + (sport ? .045f : 0), sport ? -.006f : -.020f, .008f);
    std::snprintf(b, sizeof b, "%d:%02d", (int)g.clock, (int)(std::fmod(g.clock, 1.f) * 60));
    words(b, x - (sport ? .045f : 0), sport ? -.030f : -.031f, .008f);
    if (sport) {  // revs as a bar along the top
        int n = 24, lit = (int)(clampf(g.rpm, 0, 1) * n + .5f);
        glBegin(GL_QUADS);
        for (int i = 0; i < lit; i++) {
            if (i > 19) glColor3f(.75f, .05f, .03f);
            float a = -.064f + i * .0054f;
            glVertex3f(a, .022f, 0);
            glVertex3f(a + .004f, .022f, 0);
            glVertex3f(a + .004f, .033f, 0);
            glVertex3f(a, .033f, 0);
        }
        glEnd();
    }
    glow(false);
    glPopMatrix();
    if (!sport) {
        glTranslatef(.046f, 0, .002f);
        dialFace(.042f);
        glTranslatef(0, 0, .001f);
        glow(true, mix(1.4f, .9f, g.night));
        dialMarks(.042f, 12, 2, .80f);
        glColor3f(1, .16f, .06f);
        needle(.042f, g.rpm * .85f);
        glow(false);
    }
    glPopMatrix();
}
void drawCockpit(const Car &c, const Gauges &g) {
    int t = c.type, hand = driverSide(), h = hand > 0;
    if (t == C_RICKSHAW || !hasCabin(t)) return;
    if (isBike(t)) {
        bikeGauges(c, g);
        return;
    }
    GLuint &list = lists[t][h];
    if (!list) {
        GLuint l = glGenLists(1);
        glNewList(l, GL_COMPILE);
        if (t == C_CNG)
            cngInside();
        else if (t == C_BUS)
            busInside(hand);
        else
            interior(t, hand);
        glEndList();
        list = l;
    }
    glCallList(list);
    if (t == C_CNG) {
        glPushMatrix();
        glTranslatef(0, .965f, .480f);
        glRotatef(180, 0, 1, 0);
        glRotatef(-30, 1, 0, 0);
        glow(true, mix(1.6f, .9f, g.night));
        dialMarks(.048f, topSpeed(t), 20, 2);
        glColor3f(1, .16f, .06f);
        needle(.048f, c.speed() * 3.6f / topSpeed(t));
        glow(false);
        glPopMatrix();
        wipers(t, hand, g.wipe);
        return;
    }
    Plan p = t == C_BUS ? busPlan(hand) : planOf(t, hand);
    liveGauges(c, g, p);
    if (t != C_BUS) {
        screenPicture(c, g, p);
        rearView(p, g);
    }
    drawRim(c, p, t == C_BUS);
    wipers(t, hand, g.wipe);
}

// ---------- the flight deck of an airliner ----------
// The captain's eyes are at the origin, the middle of the aeroplane is side metres to the right (towards -x).
static const float PANEL_TILT = 18;
static void onPanel(float x, float y) {  // x to the right and y up as the captain sees it, z towards the captain
    float down = -.37f - y;
    glTranslatef(-x, y, .895f - down * std::tan(PANEL_TILT * PI / 180));
    glRotatef(PANEL_TILT, 1, 0, 0);
    glRotatef(180, 0, 1, 0);
}
static void plate(float x0, float y0, float x1, float y1, float z) {
    glBegin(GL_QUADS);
    glNormal3f(0, 0, 1);
    glVertex3f(x0, y0, z);
    glVertex3f(x1, y0, z);
    glVertex3f(x1, y1, z);
    glVertex3f(x0, y1, z);
    glEnd();
}
static void beam(V3 a, V3 b, V3 half) {  // a straight bar with a flat section
    V3 p[8];
    for (int i = 0; i < 8; i++) {
        V3 m = i < 4 ? a : b;
        int k = i % 4;
        p[i] = m + V3(half.x * (k == 0 || k == 3 ? -1 : 1), half.y * (k < 2 ? -1 : 1), half.z * (k == 0 || k == 2 ? 1 : -1));
    }
    glBegin(GL_QUADS);
    for (int i = 0; i < 4; i++) quadOut(p[i], p[(i + 1) % 4], p[(i + 1) % 4 + 4], p[i + 4], (a + b) * .5f);
    glEnd();
}
static void deckShell(float side) {
    const V3 GREYISH(.33f, .34f, .355f), DARK(.075f, .078f, .085f), PANEL(.235f, .225f, .205f);
    float M = -side, W = side + .80f;
    tint(DARK, MAT_PLAIN);
    block(V3(M, -.315f, 1.00f), V3(W - .10f, .028f, .17f), .02f);  // glare shield
    tint(PANEL, MAT_PLAIN);
    glBegin(GL_QUADS);  // instrument panel, walls, floor and ceiling
    quadOut(V3(M - W, -.36f, .90f), V3(M + W, -.36f, .90f), V3(M + W, -.92f, .72f), V3(M - W, -.92f, .72f), V3(M, -.6f, 2));
    quadOut(V3(M - W, -.92f, .72f), V3(M + W, -.92f, .72f), V3(M + W, -1.25f, .95f), V3(M - W, -1.25f, .95f), V3(M, -.9f, 2));
    glColor3f(.10f, .10f, .11f);
    quadOut(V3(M - W, -1.25f, 1), V3(M + W, -1.25f, 1), V3(M + W, -1.25f, -2), V3(M - W, -1.25f, -2), V3(M, -3, 0));
    glColor3f(GREYISH.x, GREYISH.y, GREYISH.z);
    for (int k = -1; k <= 1; k += 2) {
        float x = M + k * W;
        quadOut(V3(x, -1.25f, 1.2f), V3(x, -1.25f, -2), V3(x, -.27f, -2), V3(x, -.27f, 1.2f), V3(x + k, -.8f, 0));
        quadOut(V3(x, -.27f, -.35f), V3(x, -.27f, -2), V3(x - k * .22f, .60f, -2), V3(x - k * .22f, .60f, -.35f), V3(x + k, 0, -1));
        quadOut(V3(x, -.27f, 1.2f), V3(x, -.27f, -.35f), V3(x - k * .10f, -.29f, -.35f), V3(x - k * .10f, -.29f, 1.2f), V3(x, -1, 0));  // sill
    }
    quadOut(V3(M - W, .60f, -2), V3(M + W, .60f, -2), V3(M + W, .60f, .30f), V3(M - W, .60f, .30f), V3(M, 2, 0));
    quadOut(V3(M - W, .60f, .30f), V3(M + W, .60f, .30f), V3(M + W * .72f, .40f, .66f), V3(M - W * .72f, .40f, .66f), V3(M, 2, .5f));
    quadOut(V3(M - W, -1.25f, -2), V3(M + W, -1.25f, -2), V3(M + W, .60f, -2), V3(M - W, .60f, -2), V3(M, 0, -3));
    glEnd();
    tint(V3(.22f, .225f, .235f), MAT_PLAIN);  // window posts
    beam(V3(M, -.30f, 1.16f), V3(M, .42f, .66f), V3(.026f, .01f, .03f));
    for (int k = -1; k <= 1; k += 2) {
        V3 low(M + k * (side + .62f), -.30f, .92f), top(M + k * (W * .72f), .42f, .58f);
        beam(low, top, V3(.034f, .01f, .04f));
        beam(top, V3(M + k * (W - .18f), .56f, -.35f), V3(.03f, .035f, .01f));
        beam(V3(M + k * W, -.28f, -.30f), V3(M + k * (W - .20f), .58f, -.35f), V3(.03f, .01f, .05f));
        beam(V3(M + k * W, -.28f, .28f), V3(M + k * (W - .20f), .52f, .16f), V3(.02f, .01f, .03f));
    }
    beam(V3(M - W * .72f, .42f, .62f), V3(M + W * .72f, .42f, .62f), V3(.01f, .035f, .04f));
    tint(V3(.18f, .18f, .185f), MAT_PLAIN);  // centre pedestal and the panel overhead
    block(V3(M, -.93f, .28f), V3(.19f, .13f, .46f), .03f);
    tint(V3(.14f, .14f, .145f), MAT_PLAIN);
    glPushMatrix();
    glTranslatef(M, .55f, .22f);
    glRotatef(-14, 1, 0, 0);
    block(V3(0, 0, 0), V3(.34f, .03f, .38f), .015f);
    for (int i = 0; i < 7; i++)
        for (int j = 0; j < 8; j++) {
            float x = (i - 3) * .092f, z = (j - 3.5f) * .09f;
            glColor3f(.24f, .24f, .245f);
            block(V3(x, -.031f, z), V3(.036f, .004f, .034f), .003f);
            glColor3f(.62f, .63f, .64f);
            if ((i * 3 + j) % 4)
                block(V3(x, -.042f, z), V3(.005f, .010f, .005f), .002f);
            else
                block(V3(x, -.038f, z), V3(.014f, .006f, .014f), .004f);
        }
    glPopMatrix();
    tint(V3(.10f, .10f, .105f), MAT_PLAIN);  // mode control panel under the glare shield
    block(V3(M, -.335f, .815f), V3(.46f, .042f, .03f), .012f);
    tint(V3(.55f, .56f, .57f), MAT_CHROME);
    for (int i = 0; i < 5; i++) {
        glPushMatrix();
        glTranslatef(M + (i - 2) * .17f, -.352f, .785f);
        glRotatef(180, 0, 1, 0);
        ring(.010f, .004f, 14, 6);
        disc(.012f, .008f, 14);
        glPopMatrix();
    }
    tint(V3(.02f, .02f, .022f), MAT_PLAIN);  // frames of the five screens
    for (int i = 0; i < 5; i++) {
        glPushMatrix();
        onPanel(side + (i - 2) * .345f, -.55f);
        block(V3(0, 0, .004f), V3(.166f, .127f, .010f), .008f);
        glPopMatrix();
    }
    for (int k = -1; k <= 1; k += 2) {  // seats
        tint(V3(.13f, .14f, .17f), MAT_CLOTH);
        if (k < 0) block(V3(M * 2, -.38f, -.32f), V3(.24f, .44f, .07f), .06f);
        block(V3(M + k * side, -.86f, -.08f), V3(.25f, .07f, .24f), .05f);
    }
}
static void ground(float w, float h, float roll, float at) {  // the part of a screen below the horizon
    V3 in[4] = {V3(-w, -h, 0), V3(w, -h, 0), V3(w, h, 0), V3(-w, h, 0)}, up(std::sin(roll), std::cos(roll), 0);
    glBegin(GL_POLYGON);
    for (int i = 0; i < 4; i++) {
        V3 a = in[i], b = in[(i + 1) % 4];
        float da = dot(a, up) - at, db = dot(b, up) - at;
        if (da <= 0) glVertex3f(a.x, a.y, .0008f);
        if ((da <= 0) != (db <= 0)) {
            V3 m = mix(a, b, da / (da - db));
            glVertex3f(m.x, m.y, .0008f);
        }
    }
    glEnd();
}
static void line(float x0, float y0, float x1, float y1, float z = .0014f) {
    glVertex3f(x0, y0, z);
    glVertex3f(x1, y1, z);
}
static void primaryDisplay(const DeckView &d) {
    char b[32];
    glColor3f(.006f, .007f, .010f);
    plate(-.155f, -.115f, .155f, .115f, 0);
    glPushMatrix();
    glTranslatef(-.012f, .012f, .0004f);
    const float w = .066f, h = .072f, K = .30f;  // metres on the screen for a radian
    glColor3f(.04f, .30f, .72f);
    plate(-w, -h, w, h, 0);
    glColor3f(.36f, .19f, .05f);
    ground(w, h, d.roll, -d.pitch * K);
    pen(1.4f);
    glColor3f(.95f, .96f, .97f);
    glBegin(GL_LINES);
    V3 up(std::sin(d.roll), std::cos(d.roll), 0), al(up.y, -up.x, 0);
    for (int i = -6; i <= 6; i++) {
        float at = (i * 5 * PI / 180 - d.pitch) * K, half = i ? i % 2 ? .012f : .024f : .10f;
        V3 m = up * at, p = m - al * half, q = m + al * half;
        if (!i) p = V3(clampf(p.x, -w, w), p.y, 0), q = V3(clampf(q.x, -w, w), q.y, 0);
        if (std::max(std::fabs(p.y), std::fabs(q.y)) < h && std::max(std::fabs(p.x), std::fabs(q.x)) <= w) line(p.x, p.y, q.x, q.y);
    }
    glEnd();
    pen(3.2f);
    glColor3f(.98f, .80f, .10f);
    glBegin(GL_LINES);  // the aeroplane itself
    line(-.040f, 0, -.016f, 0, .002f);
    line(.040f, 0, .016f, 0, .002f);
    line(-.016f, 0, -.016f, -.006f, .002f);
    line(.016f, 0, .016f, -.006f, .002f);
    line(-.002f, 0, .002f, 0, .002f);
    glEnd();
    glPopMatrix();
    // speed and height on tapes, with the rate of climb and the heading
    glColor3f(.07f, .08f, .10f);
    plate(-.148f, -.062f, -.094f, .086f, .0004f);
    plate(.070f, -.062f, .130f, .086f, .0004f);
    pen(1.1f);
    glColor3f(.80f, .82f, .84f);
    float kmh = d.speed * 3.6f, H = d.high * 1;
    for (int i = -3; i <= 3; i++) {
        float v = (std::floor(kmh / 20) + i) * 20, y = .012f + (v - kmh) * .0011f, a = (std::floor(H / 50) + i) * 50, z = .012f + (a - H) * .00044f;
        if (v >= 0 && std::fabs(y - .012f) < .066f && std::fabs(y - .012f) > .013f) std::snprintf(b, sizeof b, "%d", (int)v), words(b, -.100f, y - .004f, .009f, 1);
        if (a >= 0 && std::fabs(z - .012f) < .066f && std::fabs(z - .012f) > .013f) std::snprintf(b, sizeof b, "%d", (int)a), words(b, .076f, z - .004f, .009f, -1);
    }
    glColor3f(.005f, .005f, .006f);
    plate(-.150f, .001f, -.092f, .023f, .001f);
    plate(.068f, .001f, .134f, .023f, .001f);
    glColor3f(1, 1, 1);
    pen(1.8f);
    glPushMatrix();
    glTranslatef(0, 0, .0016f);
    std::snprintf(b, sizeof b, "%d", (int)kmh);
    words(b, -.097f, .006f, .014f, 1);
    std::snprintf(b, sizeof b, "%d", (int)H);
    words(b, .073f, .006f, .014f, -1);
    glColor3f(.95f, .20f, .60f);
    pen(1.2f);
    std::snprintf(b, sizeof b, "%d", (int)(d.lift * 3.6f / 10) * 10);
    if (d.high < 60) words(b, -.121f, .094f, .010f);
    glColor3f(.30f, .95f, .40f);
    std::snprintf(b, sizeof b, "%+.0f m/s", d.climb);
    words(b, .110f, -.078f, .009f);
    int deg360 = ((int)(-d.yaw * 180 / PI) % 360 + 360) % 360;
    std::snprintf(b, sizeof b, "HDG %03d", deg360);
    words(b, -.012f, -.082f, .011f);
    words(d.gear > .95f ? "GEAR DOWN" : d.gear < .05f ? "GEAR UP" : "GEAR MOVING", -.012f, -.102f, .008f);
    glPopMatrix();
}
static void compassDisplay(const DeckView &d) {
    glColor3f(.006f, .007f, .010f);
    plate(-.155f, -.115f, .155f, .115f, 0);
    pen(1.2f);
    glColor3f(.85f, .87f, .88f);
    glPushMatrix();
    glTranslatef(0, -.075f, .001f);
    glBegin(GL_LINES);
    for (int i = -12; i < 12; i++) {
        float a = i * PI / 12 * .5f, c = (i + 1) * PI / 24;
        line(std::sin(a) * .15f, std::cos(a) * .15f, std::sin(c) * .15f, std::cos(c) * .15f);
    }
    for (int i = 0; i < 36; i++) {
        float a = wrapPi(i * PI / 18 + d.yaw), in = i % 3 ? .143f : .136f;
        if (std::fabs(a) < 1.4f) line(std::sin(a) * in, std::cos(a) * in, std::sin(a) * .15f, std::cos(a) * .15f);
    }
    glEnd();
    for (int i = 0; i < 12; i++) {
        float a = wrapPi(i * PI / 6 + d.yaw);
        static const char *const NAME[] = {"N", "3", "6", "E", "12", "15", "S", "21", "24", "W", "30", "33"};
        if (std::fabs(a) < .95f) words(NAME[i], std::sin(a) * .124f, std::cos(a) * .124f - .004f, .010f);
    }
    glColor3f(.95f, .20f, .75f);
    glBegin(GL_LINES);
    line(0, .02f, 0, .13f);
    glEnd();
    glColor3f(1, 1, 1);
    glBegin(GL_LINE_LOOP);
    glVertex3f(0, .014f, .002f);
    glVertex3f(-.007f, -.004f, .002f);
    glVertex3f(.007f, -.004f, .002f);
    glEnd();
    if (airfield.on) {  // the runway as seen from above, to find the way back
        V3 p = airfield.at(0, 0);
        float dx = p.x - G.pl.x, dz = p.z - G.pl.z, D = std::sqrt(dx * dx + dz * dz), range = std::max(4000.f, D * 1.25f), a = wrapPi(d.yaw - std::atan2(dx, dz)), k = .13f / range;
        if (std::cos(a) > -.2f) {
            V3 m(std::sin(a) * D * k, std::cos(a) * D * k, 0);
            float r = d.yaw - std::atan2(airfield.u.x, airfield.u.z);
            V3 u(std::sin(r) * std::max(.012f, 1600 * k), std::cos(r) * std::max(.012f, 1600 * k), 0);
            glColor3f(.30f, .95f, .95f);
            pen(3);
            glBegin(GL_LINES);
            line(m.x - u.x, m.y - u.y, m.x + u.x, m.y + u.y);
            glEnd();
        }
        char b[32];
        std::snprintf(b, sizeof b, "AIRPORT %.1f km", D / 1000);
        pen(1.2f);
        glColor3f(.30f, .95f, .95f);
        words(b, -.145f, .172f, .009f, -1);
    }
    glPopMatrix();
}
static void engineDisplay(const DeckView &d) {
    char b[32];
    glColor3f(.006f, .007f, .010f);
    plate(-.155f, -.115f, .155f, .115f, 0);
    for (int k = 0; k < 2; k++) {
        glPushMatrix();
        glTranslatef(k ? .062f : -.062f, .045f, .001f);
        float full = mix(5 * PI / 4, -PI / 4, 1.f), now = mix(5 * PI / 4, full, clampf(.18f + .80f * d.thrust, 0, 1)), want = mix(5 * PI / 4, full, clampf(.18f + .80f * d.throttle, 0, 1));
        glColor3f(.16f, .18f, .20f);
        glBegin(GL_TRIANGLE_FAN);
        glVertex3f(0, 0, 0);
        for (int i = 0; i <= 20; i++) {
            float a = mix(5 * PI / 4, now, i / 20.f);
            glVertex3f(std::cos(a) * .040f, std::sin(a) * .040f, 0);
        }
        glEnd();
        pen(1.8f);
        glColor3f(.92f, .93f, .94f);
        glBegin(GL_LINE_STRIP);
        for (int i = 0; i <= 30; i++) {
            float a = mix(5 * PI / 4, full, i / 30.f);
            glVertex3f(std::cos(a) * .042f, std::sin(a) * .042f, .001f);
        }
        glEnd();
        glBegin(GL_LINES);
        line(0, 0, std::cos(now) * .040f, std::sin(now) * .040f);
        glColor3f(.30f, .95f, .95f);
        line(std::cos(want) * .042f, std::sin(want) * .042f, std::cos(want) * .050f, std::sin(want) * .050f);
        glEnd();
        glColor3f(1, 1, 1);
        std::snprintf(b, sizeof b, "%.1f", 20 + 80 * d.thrust);
        words(b, .020f, .008f, .011f);
        pen(1.1f);
        words("N1", 0, -.056f, .009f);
        glPopMatrix();
    }
    glPushMatrix();
    glTranslatef(0, 0, .001f);
    pen(1.3f);
    glColor3f(.30f, .95f, .40f);
    std::snprintf(b, sizeof b, "FLAPS %d", (int)(d.flaps * 30 + .5f));
    words(b, -.062f, -.068f, .011f);
    words(d.gear > .95f ? "GEAR DOWN" : d.gear < .05f ? "GEAR UP" : "GEAR ...", .062f, -.068f, .011f);
    if (d.high > 5 && d.speed < d.lift * .82f) {
        glColor3f(1, .25f, .05f);
        words("STALL", 0, -.098f, .016f);
    }
    glPopMatrix();
}
static void yokeAt(const DeckView &d) {
    glTranslatef(0, -.56f, .47f - d.pull * .055f);
    glRotatef(24, 1, 0, 0);
    glRotatef(d.steer * 48, 0, 0, 1);
}
static void yoke(const DeckView &d) {
    glPushMatrix();
    tint(V3(.07f, .07f, .075f), MAT_PLAIN);
    rod(V3(0, -1.25f, .60f), V3(0, -.57f, .50f - d.pull * .055f), .032f);
    yokeAt(d);
    block(V3(0, 0, 0), V3(.075f, .035f, .028f), .016f);
    for (int k = -1; k <= 1; k += 2) {
        rod(V3(k * .06f, 0, 0), V3(k * .150f, -.012f, -.01f), .015f);
        rod(V3(k * .150f, -.030f, -.01f), V3(k * .165f, .115f, -.02f), .0175f);
        tint(V3(.70f, .05f, .04f), MAT_PLAIN);
        block(V3(k * .165f, .122f, -.026f), V3(.008f, .006f, .007f), .003f);
        tint(V3(.07f, .07f, .075f), MAT_PLAIN);
    }
    glPopMatrix();
}
void deckHands(const DeckView &d, V3 grip[2], V3 &pedals) {
    float a = d.steer * 48 * PI / 180, t = 24 * PI / 180;
    for (int k = 0; k < 2; k++) {
        V3 p(k ? -.158f : .158f, .045f, -.016f);
        p = V3(p.x * std::cos(a) - p.y * std::sin(a), p.x * std::sin(a) + p.y * std::cos(a), p.z);
        p = V3(p.x, p.y * std::cos(t) - p.z * std::sin(t), p.y * std::sin(t) + p.z * std::cos(t));
        grip[k] = p + V3(0, -.56f, .47f - d.pull * .055f);
    }
    pedals = V3(0, -1.10f, .72f);
}
void drawFlightDeck(const DeckView &d) {
    static GLuint list = 0;
    static float made = 0;
    if (!list || made != d.side) {
        GLuint l = list ? list : glGenLists(1);
        glNewList(l, GL_COMPILE);
        deckShell(d.side);
        glEndList();
        list = l;
        made = d.side;
    }
    glCallList(list);
    yoke(d);
    for (int k = -1; k <= 1; k += 2) {  // thrust levers
        glPushMatrix();
        glTranslatef(-d.side + k * .032f, -.83f, .30f);
        glRotatef(mix(-32.f, 26.f, d.throttle), 1, 0, 0);
        tint(V3(.62f, .63f, .65f), MAT_CHROME);
        block(V3(0, .06f, 0), V3(.007f, .075f, .012f), .004f);
        tint(V3(.10f, .10f, .105f), MAT_PLAIN);
        block(V3(0, .145f, 0), V3(.024f, .018f, .020f), .010f);
        glPopMatrix();
    }
    useTex(0);
    glow(true, mix(1.15f, .85f, d.night));
    for (int i = 0; i < 5; i++) {
        glPushMatrix();
        onPanel(d.side + (i - 2) * .345f, -.55f);
        glTranslatef(0, 0, .0155f);
        if (i == 0 || i == 4)
            primaryDisplay(d);
        else if (i == 2)
            engineDisplay(d);
        else
            compassDisplay(d);
        glPopMatrix();
    }
    glPushMatrix();  // windows of the mode control panel
    glTranslatef(-d.side, -.322f, .7835f);
    glRotatef(180, 0, 1, 0);
    char b[32];
    for (int i = 0; i < 4; i++) {
        glColor3f(.010f, .010f, .012f);
        float x = (i - 1.5f) * .19f;
        plate(x - .036f, -.012f, x + .036f, .014f, .0008f);
        std::snprintf(b, sizeof b, i == 0 ? "%03d" : i == 1 ? "%03d" : i == 2 ? "%+03d" : "%05d", i == 0 ? (int)(d.speed * 3.6f) : i == 1 ? ((int)(-d.yaw * 180 / PI) % 360 + 360) % 360 : i == 2 ? (int)d.climb : (int)d.high);
        glColor3f(.95f, .90f, .72f);
        glPushMatrix();
        glTranslatef(0, 0, .0014f);
        pen(1.4f);
        words(b, x, -.006f, .013f);
        glPopMatrix();
    }
    glPopMatrix();
    glow(false);
}
