#include "render.h"
GLuint tex[T_COUNT];
static GLuint carPaint[C_TYPES], carTrim[C_TYPES], wheelList, limbList, ballList, torsoList, treeList[3];

const CarSpec SPEC[C_TYPES] = {// name            halfL halfW  h    accel top  grip mass wheelZ wheelR
                               {"Pipit", 1.85f, .86f, 1.50f, 8.0f, 36, 9.0f, 0.9f, 1.20f, .31f},
                               {"Marlow", 2.30f, .92f, 1.45f, 9.0f, 41, 8.5f, 1.2f, 1.42f, .33f},
                               {"Kestrel GT", 2.20f, .97f, 1.18f, 15.f, 58, 9.5f, 1.1f, 1.36f, .34f},
                               {"Drover", 2.60f, 1.0f, 1.80f, 8.5f, 37, 7.5f, 1.7f, 1.65f, .42f},
                               {"Boxwell", 2.55f, 1.0f, 2.20f, 7.0f, 33, 7.5f, 1.9f, 1.62f, .36f},
                               {"Marlow Cab", 2.30f, .92f, 1.45f, 9.5f, 42, 8.5f, 1.2f, 1.42f, .33f},
                               {"Harbor Patrol", 2.35f, .95f, 1.48f, 12.f, 47, 9.5f, 1.4f, 1.45f, .34f}};

void col(V3 c, float k) {
    glColor3f(c.x * k, c.y * k, c.z * k);
}

// ---------- textures ----------
static float hash2(int x, int y, int s) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)s * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.0f;
}
static float vnoise(float x, float y, int per, int s) {  // tiling value noise
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto h = [&](int a, int b) { return hash2(((a % per) + per) % per, ((b % per) + per) % per, s); };
    return mix(mix(h(xi, yi), h(xi + 1, yi), fx), mix(h(xi, yi + 1), h(xi + 1, yi + 1), fx), fy);
}
static float fbm(float u, float v, int per, int s, int oct = 5) {
    float a = .5f, r = 0;
    for (int i = 0; i < oct; i++) {
        r += a * vnoise(u * per, v * per, per, s + i);
        per *= 2;
        a *= .5f;
    }
    return r;
}
template <class F>
static void makeTex(Tex id, int n, bool repeat, F f) {
    std::vector<unsigned char> px(n * n * 4);
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float c[4] = {1, 1, 1, 1};
            f((x + .5f) / n, (y + .5f) / n, x, y, c);
            for (int k = 0; k < 4; k++) px[(y * n + x) * 4 + k] = (unsigned char)(clampf(c[k], 0, 1) * 255);
        }
    glBindTexture(GL_TEXTURE_2D, tex[id]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, n, n, GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
}
static void set(float *c, float r, float g, float b, float k = 1) {
    c[0] = r * k;
    c[1] = g * k;
    c[2] = b * k;
}

// Every facade tile holds 8 x 8 windows, so repeats are hard to spot.
static void facade(int style, float u, float v, int px, int py, float *c, bool lit) {
    int wx = (int)(u * 8), wy = (int)(v * 8);
    float a = u * 8 - wx, b = v * 8 - wy;  // position inside one window cell
    float r = hash2(wx, wy, 40 + style), n = hash2(px, py, 3) * .06f;
    bool win = false;
    if (style == 0) win = a > .05f && a < .95f && b > .10f && b < .97f;
    if (style == 1) win = a > .22f && a < .78f && b > .24f && b < .80f;
    if (style == 2)
        win = a > .28f && a < .72f && b > .22f && b < .82f && !(a > .485f && a < .515f) && !(b > .50f && b < .53f);
    if (style == 3) win = b > .34f && b < .82f && !(a < .03f);
    if (lit) {
        float chance = style == 0 ? .42f : .36f;
        if (win && r < chance) {
            float k = .55f + hash2(wx, wy, 9) * .45f;
            V3 warm = hash2(wx, wy, 77) < .7f ? V3(1, .78f, .46f) : V3(.70f, .86f, 1);
            k *= .75f + .25f * b;
            set(c, warm.x, warm.y, warm.z, k);
        } else
            set(c, 0, 0, 0);
        return;
    }
    if (win) {  // glass with a faint sky reflection
        float sky = .30f + .35f * b + (r - .5f) * .22f + ((a + b * .6f) > .72f && (a + b * .6f) < .92f ? .10f : 0);
        if (style == 2 && b > .22f + .5f * r) {
            set(c, .80f, .76f, .68f, .85f);
            if (r < .35f) return;
        }  // blinds
        set(c, .50f * sky + .05f, .74f * sky + .07f, .95f * sky + .10f);
        return;
    }
    if (style == 0) set(c, .62f, .66f, .70f, .9f + n);
    if (style == 1) {
        bool ledge = b < .06f;
        bool frame = a > .18f && a < .82f && b > .20f && b < .84f;
        set(c, .86f, .83f, .78f, (ledge ? .74f : frame ? 1.05f : .93f) + n);
    }
    if (style == 2) {
        int row = py / 4;
        int bx = (px + (row % 2) * 4) / 8;
        bool mortar = py % 4 == 0 || (px + (row % 2) * 4) % 8 == 0;
        float k = .82f + hash2(bx, row, 5) * .30f;
        if (b > .15f && b < .22f && a > .24f && a < .76f)
            set(c, .86f, .82f, .76f);
        else if (mortar)
            set(c, .78f, .72f, .66f, .92f);
        else
            set(c, .88f, .62f, .52f, k);
    }
    if (style == 3) set(c, .90f, .90f, .88f, (b < .05f ? .7f : .95f) + n);
}
static void makeTextures() {
    glGenTextures(T_COUNT, tex);
    makeTex(T_ASPHALT, 256, true, [](float u, float v, int x, int y, float *c) {
        float k = .27f + .10f * (fbm(u, v, 6, 1) - .5f) + .07f * (hash2(x, y, 2) - .5f);
        set(c, k, k, k * 1.05f);
    });
    makeTex(T_PAVE, 128, true, [](float u, float v, int x, int y, float *c) {
        bool j = x % 64 < 2 || y % 64 < 2;
        float k = (j ? .47f : .66f + .06f * hash2(x / 64, y / 64, 8)) + .05f * (hash2(x, y, 4) - .5f) +
                  .08f * (fbm(u, v, 4, 6) - .5f);
        set(c, k * 1.02f, k, k * .95f);
    });
    makeTex(T_GRASS, 256, true, [](float u, float v, int x, int y, float *c) {
        float k = .75f + .7f * (fbm(u, v, 5, 11) - .5f) + .22f * (hash2(x, y, 12) - .5f);
        set(c, .36f, .56f, .24f, k);
    });
    makeTex(T_SAND, 256, true, [](float u, float v, int x, int y, float *c) {
        float k = 1 + .22f * (fbm(u, v, 6, 21) - .5f) + .07f * (hash2(x, y, 22) - .5f);
        set(c, .88f, .78f, .58f, k);
    });
    makeTex(T_CONCRETE, 128, true, [](float u, float v, int x, int y, float *c) {
        float k = 1 + .25f * (fbm(u, v, 4, 31) - .5f) + .06f * (hash2(x, y, 32) - .5f);
        if (x < 1 || y < 1) k *= .8f;
        set(c, .62f, .61f, .58f, k);
    });
    makeTex(T_WATER, 256, true, [](float u, float v, int, int, float *c) {
        float r = 1 - std::fabs(fbm(u, v, 6, 41) * 2.1f - 1);
        float k = .62f + .45f * r * r * r;
        set(c, k, k, k);
    });
    makeTex(T_GLOW, 64, false, [](float u, float v, int, int, float *c) {
        float d = std::sqrt((u - .5f) * (u - .5f) + (v - .5f) * (v - .5f)) * 2;
        float k = clampf(1 - d, 0, 1);
        k = k * k;
        set(c, 1, 1, 1);
        c[3] = k;
    });
    makeTex(T_SMOKE, 64, false, [](float u, float v, int, int, float *c) {
        float d = std::sqrt((u - .5f) * (u - .5f) + (v - .5f) * (v - .5f)) * 2;
        c[3] = clampf(1.1f - d, 0, 1) * (.4f + fbm(u, v, 4, 51));
        set(c, 1, 1, 1);
    });
    makeTex(T_CLOUD, 256, true, [](float u, float v, int, int, float *c) {
        float d = smooth(.46f, .72f, fbm(u, v, 4, 61, 6));
        set(c, 1, 1, 1);
        c[3] = d;
    });
    for (int s = 0; s < 4; s++) {
        makeTex((Tex)(T_FACADE0 + s), 256, true,
                [s](float u, float v, int x, int y, float *c) { facade(s, u, v, x, y, c, false); });
        makeTex((Tex)(T_LIT0 + s), 256, true,
                [s](float u, float v, int x, int y, float *c) { facade(s, u, v, x, y, c, true); });
    }
    makeTex(T_METAL, 128, true, [](float u, float v, int x, int y, float *c) {
        float k = .84f + .13f * std::sin(u * 2 * PI * 16) + .12f * (fbm(u, v, 5, 71) - .5f);
        if (y % 64 < 2) k *= .8f;
        (void)x;
        set(c, k, k, k);
    });
    auto shop = [](float u, float v, float *c, bool lit) {
        int p = (int)(u * 4);
        float a = u * 4 - p;
        bool glass = a > .06f && a < .94f && v > .14f && v < .68f && !(p == 1 && (a < .12f || a > .88f));
        bool door = p == 1 && a > .30f && a < .70f && v < .68f;
        if (lit) {
            float k = glass || door ? (.22f + .30f * hash2(p, 3, 5)) * (.55f + .75f * v / .68f) *
                                          (a * 4 - (int)(a * 4) < .12f || v < .26f ? .45f : 1)
                                    : 0;
            set(c, 1, .84f, .58f, k);
            return;
        }
        if (door)
            set(c, .20f, .30f, .34f);
        else if (glass)
            set(c, .25f + .2f * v, .36f + .25f * v, .42f + .3f * v);
        else if (v > .72f)
            set(c, .95f, .95f, .95f, v > .97f ? .6f : 1);
        else
            set(c, .52f, .48f, .44f);
    };
    makeTex(T_SHOP, 128, true, [shop](float u, float v, int, int, float *c) { shop(u, v, c, false); });
    makeTex(T_LITSHOP, 128, true, [shop](float u, float v, int, int, float *c) { shop(u, v, c, true); });
}

// ---------- geometry helpers ----------
void quadOut(V3 a, V3 b, V3 c, V3 d, V3 in) {
    V3 n = cross(b - a, c - a);
    if (len(n) < 1e-6f) n = cross(c - a, d - a);
    n = norm(n);
    if (dot(n, (a + b + c + d) * .25f - in) < 0) n = n * -1;
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(a.x, a.y, a.z);
    glVertex3f(b.x, b.y, b.z);
    glVertex3f(c.x, c.y, c.z);
    glVertex3f(d.x, d.y, d.z);
}
void box(float x0, float y0, float z0, float x1, float y1, float z1) {
    glNormal3f(0, 1, 0);
    glVertex3f(x0, y1, z0);
    glVertex3f(x0, y1, z1);
    glVertex3f(x1, y1, z1);
    glVertex3f(x1, y1, z0);
    glNormal3f(0, -1, 0);
    glVertex3f(x0, y0, z0);
    glVertex3f(x1, y0, z0);
    glVertex3f(x1, y0, z1);
    glVertex3f(x0, y0, z1);
    glNormal3f(0, 0, 1);
    glVertex3f(x0, y0, z1);
    glVertex3f(x1, y0, z1);
    glVertex3f(x1, y1, z1);
    glVertex3f(x0, y1, z1);
    glNormal3f(0, 0, -1);
    glVertex3f(x1, y0, z0);
    glVertex3f(x0, y0, z0);
    glVertex3f(x0, y1, z0);
    glVertex3f(x1, y1, z0);
    glNormal3f(1, 0, 0);
    glVertex3f(x1, y0, z1);
    glVertex3f(x1, y0, z0);
    glVertex3f(x1, y1, z0);
    glVertex3f(x1, y1, z1);
    glNormal3f(-1, 0, 0);
    glVertex3f(x0, y0, z0);
    glVertex3f(x0, y0, z1);
    glVertex3f(x0, y1, z1);
    glVertex3f(x0, y1, z0);
}
void cylinder(float x, float y0, float z, float r0, float r1, float h, int n) {
    for (int i = 0; i < n; i++) {
        float a = i * 2 * PI / n, b = (i + 1) * 2 * PI / n;
        float ca = std::cos(a), sa = std::sin(a), cb = std::cos(b), sb = std::sin(b);
        glNormal3f(ca, 0, sa);
        glVertex3f(x + ca * r0, y0, z + sa * r0);
        glVertex3f(x + ca * r1, y0 + h, z + sa * r1);
        glNormal3f(cb, 0, sb);
        glVertex3f(x + cb * r1, y0 + h, z + sb * r1);
        glVertex3f(x + cb * r0, y0, z + sb * r0);
        glNormal3f(0, 1, 0);
        glVertex3f(x, y0 + h, z);
        glVertex3f(x, y0 + h, z);
        glVertex3f(x + cb * r1, y0 + h, z + sb * r1);
        glVertex3f(x + ca * r1, y0 + h, z + sa * r1);
    }
}
void billboard(V3 p, float s, V3 c, float al, V3 r, V3 u) {
    r = r * s;
    u = u * s;
    glColor4f(c.x, c.y, c.z, al);
    V3 a = p - r - u, b = p + r - u, d = p + r + u, e = p - r + u;
    glTexCoord2f(0, 0);
    glVertex3f(a.x, a.y, a.z);
    glTexCoord2f(1, 0);
    glVertex3f(b.x, b.y, b.z);
    glTexCoord2f(1, 1);
    glVertex3f(d.x, d.y, d.z);
    glTexCoord2f(0, 1);
    glVertex3f(e.x, e.y, e.z);
}

// ---------- cars ----------
// A station is one cross-section of a car body: z, bottom y, shoulder y, top y, half width, top half width.
struct Station {
    float z, yb, ys, yt, w, wt;
};
static void loft(const std::vector<Station> &s, bool caps = true) {
    for (size_t i = 0; i + 1 < s.size(); i++) {
        const Station &a = s[i], &b = s[i + 1];
        V3 in(0, (a.yb + a.yt + b.yb + b.yt) / 4, (a.z + b.z) / 2);
        for (int k = -1; k <= 1; k += 2) {
            quadOut(V3(k * a.w, a.yb, a.z), V3(k * b.w, b.yb, b.z), V3(k * b.w, b.ys, b.z), V3(k * a.w, a.ys, a.z), in);
            quadOut(V3(k * a.w, a.ys, a.z), V3(k * b.w, b.ys, b.z), V3(k * b.wt, b.yt, b.z), V3(k * a.wt, a.yt, a.z),
                    in);
        }
        quadOut(V3(-a.wt, a.yt, a.z), V3(-b.wt, b.yt, b.z), V3(b.wt, b.yt, b.z), V3(a.wt, a.yt, a.z), in);
    }
    if (!caps) return;
    for (int e = 0; e < 2; e++) {
        const Station &a = e ? s.back() : s.front();
        V3 in(0, (a.yb + a.yt) / 2, a.z + (e ? -1.f : 1.f));
        quadOut(V3(-a.w, a.yb, a.z), V3(a.w, a.yb, a.z), V3(a.w, a.ys, a.z), V3(-a.w, a.ys, a.z), in);
        quadOut(V3(-a.w, a.ys, a.z), V3(a.w, a.ys, a.z), V3(a.wt, a.yt, a.z), V3(-a.wt, a.yt, a.z), in);
    }
}
static void buildCar(int t) {
    const CarSpec &c = SPEC[t];
    float L = c.halfL, W = c.halfW, H = c.height;
    float g = t == C_PICKUP ? .42f : t == C_SPORT ? .20f : .28f;  // ground clearance
    float hood = t == C_SPORT ? .74f : t == C_PICKUP ? 1.12f : t == C_VAN ? 1.10f : .92f;
    float ws = W * .90f;
    std::vector<Station> body, cab;
    if (t == C_SPORT) {
        body = {{-L, g + .14f, .66f, .80f, W * .90f, W * .80f}, {-L * .8f, g, .72f, .90f, W, W * .86f},
                {-L * .2f, g, .66f, .80f, W * .97f, ws},        {L * .35f, g, .62f, .76f, W, ws},
                {L * .82f, g, .50f, .60f, W * .96f, W * .8f},   {L, g + .06f, .38f, .46f, W * .82f, W * .66f}};
        cab = {{-L * .72f, .78f, .80f, .84f, W * .74f, W * .60f},
               {-L * .22f, .76f, .84f, H, W * .82f, W * .60f},
               {L * .05f, .74f, .82f, H - .02f, W * .82f, W * .60f},
               {L * .48f, .70f, .72f, .75f, W * .80f, W * .72f}};
    } else if (t == C_VAN) {
        body = {{-L, g, 1.3f, H, W * .97f, W * .90f},
                {L * .30f, g, 1.3f, H, W, W * .92f},
                {L * .36f, g, 1.0f, 1.18f, W, W * .94f},
                {L * .85f, g, .92f, 1.08f, W, W * .90f},
                {L, g + .1f, .76f, .90f, W * .92f, W * .84f}};
        cab = {{L * .30f, 1.10f, 1.3f, H - .10f, W * .95f, W * .86f},
               {L * .42f, 1.08f, 1.25f, H - .16f, W * .94f, W * .84f},
               {L * .80f, 1.0f, 1.04f, 1.09f, W * .92f, W * .86f}};
    } else {
        float tail = t == C_COMPACT ? .98f : hood;
        body = {{-L, g + .12f, tail - .16f, tail - .04f, W * .92f, W * .84f},
                {-L * .86f, g, tail - .10f, tail, W, ws},
                {0, g, hood - .06f, hood + .02f, W, ws},
                {L * .5f, g, hood - .10f, hood, W, ws},
                {L * .88f, g, hood - .22f, hood - .10f, W * .98f, W * .84f},
                {L, g + .10f, hood - .36f, hood - .26f, W * .88f, W * .76f}};
        if (t == C_COMPACT)
            cab = {{-L * .92f, .92f, .96f, 1.0f, W * .84f, W * .74f},
                   {-L * .68f, .92f, 1.0f, H - .02f, W * .88f, W * .70f},
                   {L * .10f, .92f, 1.0f, H, W * .88f, W * .70f},
                   {L * .56f, .88f, .90f, .93f, W * .86f, W * .80f}};
        else if (t == C_PICKUP)
            cab = {{-L * .10f, 1.06f, 1.14f, H - .02f, W * .90f, W * .76f},
                   {L * .26f, 1.06f, 1.14f, H, W * .90f, W * .76f},
                   {L * .52f, 1.04f, 1.08f, 1.13f, W * .88f, W * .82f}};
        else
            cab = {{-L * .76f, .88f, .90f, .93f, W * .84f, W * .78f},
                   {-L * .42f, .90f, .98f, H, W * .87f, W * .69f},
                   {L * .10f, .90f, .98f, H, W * .87f, W * .69f},
                   {L * .46f, .88f, .90f, .93f, W * .86f, W * .80f}};
    }
    carPaint[t] = glGenLists(1);
    glNewList(carPaint[t], GL_COMPILE);
    material(MAT_CARPAINT);
    glBegin(GL_QUADS);
    loft(body);
    // painted roof plate over the glass
    if (t != C_VAN) {
        size_t a = 1, b = 2;
        if (t == C_PICKUP) {
            a = 0;
            b = 1;
        }
        box(-cab[a].wt - .02f, H - .03f, cab[a].z - .03f, cab[a].wt + .02f, H + .025f, cab[b].z + .03f);
        for (int k = -1; k <= 1; k += 2) {  // door pillars
            float pz = (cab[a].z + cab[b].z) / 2, w0 = cab[a].w + .012f, w1 = cab[a].wt + .02f;
            quadOut(V3(k * w0, .9f, pz - .05f), V3(k * w0, .9f, pz + .05f), V3(k * w1, H, pz + .05f),
                    V3(k * w1, H, pz - .05f), V3(0, 1, pz));
        }
    }
    for (int k = -1; k <= 1; k += 2)
        box(k * (W + .10f) - .09f, hood + .02f, L * .34f, k * (W + .10f) + .09f, hood + .16f, L * .42f);  // mirrors
    if (t == C_SPORT) box(-W * .8f, .98f, -L * .98f, W * .8f, 1.02f, -L * .84f);                          // spoiler
    if (t == C_PICKUP)
        for (int k = -1; k <= 1; k += 2)
            box(k * W * .92f - .05f, 1.05f, -L * .97f, k * W * .92f + .05f, 1.26f, -L * .12f);
    glEnd();
    glEndList();

    carTrim[t] = glGenLists(1);
    glNewList(carTrim[t], GL_COMPILE);
    material(MAT_GLASS);
    glBegin(GL_QUADS);
    glColor3f(.13f, .19f, .24f);
    loft(cab);
    material(MAT_PLAIN);
    glColor3f(.09f, .09f, .10f);
    box(-W * .90f, g - .06f, -L * .96f, W * .90f, g + .10f, L * .96f);
    box(-W * .5f, g + .14f, L * .97f, W * .5f, g + .26f, L + .015f);  // grille
    if (t == C_SPORT)
        for (int k = -1; k <= 1; k += 2) box(k * .6f - .04f, .84f, -L * .94f, k * .6f + .04f, .98f, -L * .88f);
    if (t == C_PICKUP) box(-W * .82f, 1.10f, -L * .92f, W * .82f, 1.135f, -L * .14f);
    float hl = body.back().ys - .04f, tl = body.front().ys - .05f;
    if (t == C_VAN) tl = 1.0f;
    for (int k = -1; k <= 1; k += 2) {
        glColor3f(1, .98f, .88f);
        box(k * W * .62f - .16f, hl - .10f, L * .95f, k * W * .62f + .16f, hl + .03f, L + .02f);
        glColor3f(.75f, .06f, .05f);
        box(k * W * .68f - .15f, tl - .12f, -L - .02f, k * W * .68f + .15f, tl + .02f, -L * .95f);
        glColor3f(.05f, .05f, .06f);  // wheel arches
        for (int e = -1; e <= 1; e += 2)
            box(k * W - .012f, g - .02f, e * c.wheelZ - c.wheelR * 1.18f, k * W + .012f, c.wheelR * 2.12f,
                e * c.wheelZ + c.wheelR * 1.18f);
    }
    if (t == C_VAN) {  // rear doors, windows and side trim
        glColor3f(.13f, .19f, .24f);
        for (int k = -1; k <= 1; k += 2) box(k * .43f - .33f, 1.36f, -L - .02f, k * .43f + .33f, 1.86f, -L * .97f);
        glColor3f(.25f, .26f, .28f);
        box(-.015f, .5f, -L - .015f, .015f, 2.05f, -L * .97f);
        for (int k = -1; k <= 1; k += 2) box(k * W - .02f, .62f, -L * .9f, k * W + .02f, .72f, L * .8f);
        box(-W * .95f, g + .02f, -L - .08f, W * .95f, g + .16f, -L * .95f);
    }
    glColor3f(.90f, .90f, .86f);
    box(-.24f, g + .20f, -L - .03f, .24f, g + .33f, -L * .97f);
    if (t == C_TAXI) {
        glColor3f(.98f, .97f, .9f);
        box(-.34f, H + .02f, -.28f, .34f, H + .22f, -.08f);
        glColor3f(.08f, .08f, .08f);
        for (int i = -5; i < 5; i++)
            for (int k = -1; k <= 1; k += 2)
                if (i & 1) box(k * W - .015f, .62f, i * .36f, k * W + .015f, .74f, i * .36f + .36f);
    }
    if (t == C_POLICE) {
        glColor3f(.95f, .95f, .97f);
        for (int k = -1; k <= 1; k += 2) box(k * W - .015f, .42f, -.75f, k * W + .015f, .80f, 1.02f);
        glColor3f(.15f, .15f, .17f);
        box(-.55f, H + .02f, -.32f, .55f, H + .07f, -.08f);
        glColor3f(.95f, .45f, .08f);
        box(-.54f, H + .07f, -.31f, -.05f, H + .18f, -.09f);
        glColor3f(.10f, .75f, .85f);
        box(.05f, H + .07f, -.31f, .54f, H + .18f, -.09f);
    }
    glEnd();
    glEndList();
}
void drawCarBody(int t, V3 paint, float steer, float roll) {
    const CarSpec &c = SPEC[t];
    col(paint);
    glCallList(carPaint[t]);
    glCallList(carTrim[t]);
    for (int k = -1; k <= 1; k += 2)
        for (int e = -1; e <= 1; e += 2) {
            glPushMatrix();
            glTranslatef(k * (c.halfW - .07f), c.wheelR, e * c.wheelZ);
            if (e > 0) glRotatef(deg(steer), 0, 1, 0);
            if (k < 0) glRotatef(180, 0, 1, 0);
            glRotatef(deg(k < 0 ? -roll : roll), 1, 0, 0);
            glScalef(1, c.wheelR, c.wheelR);
            glCallList(wheelList);
            glPopMatrix();
        }
}
static void buildWheel() {  // unit radius, axle along x, outer side +x
    wheelList = glGenLists(1);
    glNewList(wheelList, GL_COMPILE);
    material(MAT_PLAIN);
    glBegin(GL_QUADS);
    const int N = 14;
    for (int i = 0; i < N; i++) {
        float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N, ca = std::cos(a), sa = std::sin(a), cb = std::cos(b),
              sb = std::sin(b);
        glColor3f(.08f, .08f, .09f);
        glNormal3f(0, ca, sa);
        glVertex3f(-.12f, ca, sa);
        glVertex3f(.12f, ca, sa);
        glNormal3f(0, cb, sb);
        glVertex3f(.12f, cb, sb);
        glVertex3f(-.12f, cb, sb);
        glNormal3f(1, 0, 0);
        glVertex3f(.12f, ca, sa);
        glVertex3f(.12f, cb, sb);
        glVertex3f(.12f, cb * .66f, sb * .66f);
        glVertex3f(.12f, ca * .66f, sa * .66f);
        if (i % 2)
            glColor3f(.72f, .74f, .77f);
        else
            glColor3f(.30f, .31f, .33f);
        glVertex3f(.10f, ca * .66f, sa * .66f);
        glVertex3f(.10f, cb * .66f, sb * .66f);
        glVertex3f(.13f, 0, 0);
        glVertex3f(.13f, 0, 0);
    }
    glEnd();
    glEndList();
}

// ---------- people ----------
static void buildPeople() {
    limbList = glGenLists(1);
    glNewList(limbList, GL_COMPILE);  // hangs from the origin to y = -1, radius 1 -> .75
    glPushMatrix();
    glRotatef(90, 1, 0, 0);
    GLUquadric *q = gluNewQuadric();
    gluCylinder(q, 1, .75, 1, 9, 1);
    gluDeleteQuadric(q);
    glPopMatrix();
    glEndList();
    ballList = glGenLists(1);
    glNewList(ballList, GL_COMPILE);
    glutSolidSphere(1, 12, 9);
    glEndList();
    torsoList = glGenLists(1);
    glNewList(torsoList, GL_COMPILE);
    glBegin(GL_QUADS);
    float ys[5] = {-.02f, .18f, .40f, .52f, .58f}, rx[5] = {.155f, .15f, .205f, .19f, .07f},
          rz[5] = {.105f, .10f, .125f, .11f, .06f};
    for (int j = 0; j < 4; j++)
        for (int i = 0; i < 12; i++) {
            float a = i * PI / 6, b = (i + 1) * PI / 6;
            auto P = [&](int k, float t) {
                glNormal3f(std::cos(t), j == 3 ? .8f : .1f, std::sin(t));
                glVertex3f(std::cos(t) * rx[k], ys[k], std::sin(t) * rz[k]);
            };
            P(j, a);
            P(j + 1, a);
            P(j + 1, b);
            P(j, b);
        }
    glEnd();
    glEndList();
}
static void ball(float x, float y, float z, float rx, float ry, float rz) {
    glPushMatrix();
    glTranslatef(x, y, z);
    glScalef(rx, ry, rz);
    glCallList(ballList);
    glPopMatrix();
}
static void limb(float r, float l) {
    glPushMatrix();
    glScalef(r, l, r);
    glCallList(limbList);
    glPopMatrix();
}

// About 1.78 m tall. phase drives the walk cycle and stride sets how far the limbs swing.
void drawPerson(const Look &l, float phase, float stride, float aim, bool sit) {
    float s = std::sin(phase);
    material(MAT_CLOTH);
    glPushMatrix();
    glTranslatef(0, .90f + std::fabs(std::cos(phase)) * .035f * stride, 0);
    glRotatef(stride * 5, 1, 0, 0);
    for (int k = -1; k <= 1; k += 2) {
        float sw = s * k * stride, knee = clampf(.25f - std::cos(phase) * k * .6f, 0, 1) * stride;
        glPushMatrix();
        glTranslatef(k * .085f, 0, 0);
        glRotatef(sit ? -85 : -sw * 38, 1, 0, 0);
        col(l.legs);
        limb(.082f, .44f);
        glTranslatef(0, -.43f, 0);
        ball(0, 0, 0, .062f, .062f, .062f);
        glRotatef(sit ? 80 : knee * 60, 1, 0, 0);
        limb(.062f, .42f);
        glColor3f(.13f, .12f, .13f);
        ball(0, -.43f, .055f, .055f, .05f, .125f);
        glPopMatrix();
    }
    col(l.legs, .95f);
    ball(0, .01f, 0, .155f, .10f, .11f);
    col(l.top);
    glCallList(torsoList);
    for (int k = -1; k <= 1; k += 2) {
        glPushMatrix();
        glTranslatef(k * .215f, .47f, 0);
        col(l.top);
        ball(0, 0, 0, .068f, .068f, .068f);
        bool aiming = aim > .01f && k < 0;
        glRotatef(k * 7.f, 0, 0, 1);
        glRotatef(aiming ? -88 * aim : sit ? -55 : s * k * stride * 34, 1, 0, 0);
        limb(.056f, .29f);
        glTranslatef(0, -.28f, 0);
        glRotatef(aiming ? 0 : sit ? -15 : -12 - 45 * stride, 1, 0, 0);
        col(l.top, .92f);
        limb(.046f, .25f);
        col(l.skin);
        ball(0, -.29f, 0, .042f, .06f, .042f);
        if (aiming) {
            glColor3f(.12f, .55f, .60f);
            glPushMatrix();
            glTranslatef(0, -.36f, .03f);
            glScalef(.05f, .20f, .11f);
            glutSolidCube(1);
            glPopMatrix();
        }
        glPopMatrix();
    }
    col(l.skin);
    ball(0, .60f, 0, .052f, .08f, .052f);
    ball(0, .745f, .012f, .092f, .118f, .102f);
    ball(0, .735f, .115f, .018f, .024f, .022f);
    col(l.hair);
    ball(0, .79f, -.022f, .102f, .095f, .105f);
    glColor3f(.08f, .07f, .07f);
    ball(.034f, .757f, .106f, .012f, .012f, .010f);
    ball(-.034f, .757f, .106f, .012f, .012f, .010f);
    if (l.bag) {
        glPushMatrix();
        glTranslatef(0, .27f, -.19f);
        glColor3f(.95f, .48f, .12f);
        glScalef(.30f, .36f, .15f);
        glutSolidCube(1);
        glColor3f(.98f, .90f, .70f);
        glTranslatef(0, .15f, -.03f);
        glScalef(1.03f, .16f, 1);
        glutSolidCube(1);
        glPopMatrix();
    }
    glPopMatrix();
}

// ---------- trees ----------
static void leafBlob(V3 c, float r, Rng &g, V3 color) {
    const int A = 9, B = 5;
    float d[B + 1][A];
    for (int j = 0; j <= B; j++)
        for (int i = 0; i < A; i++) d[j][i] = (j == 0 || j == B) ? .95f : g.range(.80f, 1.12f);
    auto P = [&](int j, int i) {
        i %= A;
        float t = PI * j / B, a = 2 * PI * i / A + j * .3f;
        return c + V3(std::sin(t) * std::cos(a), std::cos(t) * .82f, std::sin(t) * std::sin(a)) * (r * d[j][i]);
    };
    for (int j = 0; j < B; j++)
        for (int i = 0; i < A; i++) {
            col(color, (1.16f - .10f * j) * g.range(.92f, 1.06f));
            quadOut(P(j, i), P(j, i + 1), P(j + 1, i + 1), P(j + 1, i), c);
        }
}
static void buildTrees() {
    Rng g(77);
    for (int k = 0; k < 3; k++) {
        treeList[k] = glGenLists(1);
        glNewList(treeList[k], GL_COMPILE);
        material(MAT_PLAIN);
        glBegin(GL_QUADS);
        if (k < 2) {
            glColor3f(.36f, .27f, .19f);
            cylinder(0, 0, 0, .20f, .12f, 3, 7);
            material(MAT_LEAF);
            V3 c = k ? V3(.42f, .52f, .20f) : V3(.24f, .47f, .24f);
            leafBlob(V3(0, 4.3f, 0), 1.75f, g, c);
            leafBlob(V3(1.0f, 3.5f, .4f), 1.15f, g, c);
            leafBlob(V3(-.9f, 3.6f, .6f), 1.2f, g, c);
            leafBlob(V3(0, 3.5f, -1.0f), 1.15f, g, c);
        } else {
            float x = 0;
            for (int i = 0; i < 8; i++) {
                glColor3f(i % 2 ? .50f : .44f, i % 2 ? .40f : .35f, .27f);
                cylinder(x, i * .95f, 0, .20f - i * .012f, .17f - i * .012f, .97f, 7);
                x += .05f * i * .5f;
            }
            V3 top(x, 7.6f, 0);
            material(MAT_LEAF);
            for (int i = 0; i < 11; i++) {
                float a = i * 2 * PI / 11 + g.range(-.1f, .1f), dr = g.range(.8f, 1.5f);
                V3 d(std::cos(a), 0, std::sin(a)), s(-std::sin(a), 0, std::cos(a));
                V3 p = top;
                for (int j = 1; j <= 4; j++) {
                    V3 q = top + d * (j * .72f) + V3(0, .55f * std::sin(j * .8f) - dr * j * j * .10f, 0);
                    float w0 = .16f + .22f * std::sin((j - 1) * .75f),
                          w1 = j == 4 ? .02f : .16f + .22f * std::sin(j * .75f);
                    glColor3f(.26f, .52f - .03f * j, .22f);
                    quadOut(p - s * w0, q - s * w1, q + s * w1, p + s * w0, top - V3(0, 6, 0));
                    p = q;
                }
            }
        }
        glEnd();
        glEndList();
    }
}
void drawTree(int k) {
    glCallList(treeList[k]);
}
void initGfx() {
    makeTextures();
    for (int t = 0; t < C_TYPES; t++) buildCar(t);
    buildWheel();
    buildPeople();
    buildTrees();
}
