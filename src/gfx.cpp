#include "people.h"
#include "render.h"
GLuint tex[T_COUNT];
static GLuint limbList, ballList, torsoList, treeList[3];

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
    std::vector<unsigned short> px(n * n * 4);  // 16 bits, or soft glows show steps at night
    for (int y = 0; y < n; y++)
        for (int x = 0; x < n; x++) {
            float c[4] = {1, 1, 1, 1};
            f((x + .5f) / n, (y + .5f) / n, x, y, c);
            for (int k = 0; k < 4; k++) px[(y * n + x) * 4 + k] = (unsigned short)(clampf(c[k], 0, 1) * 65535);
        }
    glBindTexture(GL_TEXTURE_2D, tex[id]);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, repeat ? GL_REPEAT : GL_CLAMP_TO_EDGE);
    gluBuild2DMipmaps(GL_TEXTURE_2D, id == T_GLOW ? GL_RGBA16 : GL_RGBA, n, n, GL_RGBA, GL_UNSIGNED_SHORT, &px[0]);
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
    initCars();
    initPeople();
    buildPeople();
    buildTrees();
}
