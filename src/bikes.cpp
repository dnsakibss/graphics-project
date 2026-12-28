#include "bikes.h"
#include "planes.h"
#include "render.h"

struct Lists {
    GLuint paint, trim, frontPaint, frontTrim, wheel[2];
};
static Lists lists[2][2];  // which bike, and how fine
static GLuint helmet[2];
static float fine = 1;     // 1 close up, less for the copies seen from far away

struct Frame {
    V3 head, axle;  // the line the front end turns round, and the front axle
    float r[2], z;  // wheel sizes, front and rear, half the wheelbase
    V3 grip, peg, dial, seat, pillion;
    float tilt;
};
static const Frame FRAMES[2] = {
    {V3(0, .94f, .355f), V3(0, .295f, .66f), {.295f, .300f}, .66f, V3(.315f, 1.045f, .235f), V3(.235f, .335f, -.13f), V3(0, 1.055f, .395f), V3(0, .785f, -.20f), V3(0, .865f, -.56f), 42},
    {V3(0, .90f, .365f), V3(0, .300f, .665f), {.300f, .310f}, .665f, V3(.285f, .925f, .300f), V3(.215f, .400f, -.27f), V3(0, .985f, .375f), V3(0, .805f, -.23f), V3(0, .935f, -.62f), 38}};
static int at(int type) { return type == C_RBIKE; }
static int seg(int n) { return std::max(3, (int)(n * fine + .5f)); }

// ---------- shapes, all between glBegin(GL_QUADS) and glEnd ----------
static void point(V3 n, V3 p) {
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(p.x, p.y, p.z);
}
// A smooth surface over two numbers from 0 to 1. `in` gives a point behind it.
template <class F, class G>
static void surf(F f, G in, int nu, int nv) {
    std::vector<V3> p((nu + 1) * (nv + 1)), n(p.size());
    for (int i = 0; i <= nu; i++)
        for (int j = 0; j <= nv; j++) {
            float u = (float)i / nu, v = (float)j / nv, e = .004f;
            V3 a = f(u, v), d = cross(f(std::min(u + e, 1.f), v) - f(std::max(u - e, 0.f), v), f(u, v + e) - f(u, v - e));
            if (dot(d, d) < 1e-16f) d = a - in(u, v);
            if (dot(d, a - in(u, v)) < 0) d = d * -1;
            p[i * (nv + 1) + j] = a;
            n[i * (nv + 1) + j] = norm(d);
        }
    for (int i = 0; i < nu; i++)
        for (int j = 0; j < nv; j++) {
            int k[4] = {i * (nv + 1) + j, (i + 1) * (nv + 1) + j, (i + 1) * (nv + 1) + j + 1, i * (nv + 1) + j + 1};
            bool turn = dot(cross(p[k[2]] - p[k[0]], p[k[3]] - p[k[1]]), n[k[0]] + n[k[2]]) < 0;
            for (int q = 0; q < 4; q++) {
                int m = k[turn ? 3 - q : q];
                point(n[m], p[m]);
            }
        }
}
struct Sec {  // one slice of a body: place, middle height, half width, half height, 2 is an ellipse and more is squarer
    float z, y, w, h, e;
};
static float bend(float a, float b, float c, float d, float t) {
    return b + .5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}
static Sec slice(const Sec *s, int n, float u) {
    float t = clampf(u, 0, 1) * (n - 1);
    int i = std::min((int)t, n - 2);
    t -= i;
    const Sec &b = s[i], &c = s[i + 1], &a = s[std::max(i - 1, 0)], &d = s[std::min(i + 2, n - 1)];
    Sec r = {bend(a.z, b.z, c.z, d.z, t), bend(a.y, b.y, c.y, d.y, t), bend(a.w, b.w, c.w, d.w, t), bend(a.h, b.h, c.h, d.h, t), mix(b.e, c.e, t)};
    return r;
}
static float power(float x, float e) { return (x < 0 ? -1 : 1) * std::pow(std::fabs(x), 2 / e); }
// v goes round from the left side (0) over the top (.25) and the right (.5) to the bottom (.75)
static void loft(const Sec *s, int n, float u0 = 0, float u1 = 1, float v0 = 0, float v1 = 1, float lift = 0, float dx = 0) {
    auto f = [&](float u, float v) {
        Sec q = slice(s, n, mix(u0, u1, u));
        float a = mix(v0, v1, v) * 2 * PI;
        return V3(dx + power(std::cos(a), q.e) * (q.w + lift), q.y + power(std::sin(a), q.e) * (q.h + lift), q.z);
    };
    auto in = [&](float u, float) {
        Sec q = slice(s, n, mix(u0, u1, u));
        return V3(dx, q.y, q.z);
    };
    surf(f, in, seg((int)std::ceil((n - 1) * 5 * (u1 - u0))), seg((int)std::ceil(24 * std::fabs(v1 - v0))));
    if (v1 - v0 > .99f)  // close the ends
        for (int k = 0; k < 2; k++) {
            V3 m = in((float)k, 0), d(0, 0, k ? (m.z > in(0, 0).z ? 1.f : -1.f) : (m.z > in(1, 0).z ? 1.f : -1.f));
            for (int j = 0, c = seg(16); j < c; j++) quadOut(m, f((float)k, (float)j / c), f((float)k, (float)(j + 1) / c), m, m - d);
        }
}
static void pipe(const V3 *p, int n, float r0, float r1) {  // a bent tube through points
    auto mid = [&](float u) {
        float t = clampf(u, 0, 1) * (n - 1);
        int i = std::min((int)t, n - 2);
        t -= i;
        V3 a = p[std::max(i - 1, 0)], b = p[i], c = p[i + 1], d = p[std::min(i + 2, n - 1)];
        return V3(bend(a.x, b.x, c.x, d.x, t), bend(a.y, b.y, c.y, d.y, t), bend(a.z, b.z, c.z, d.z, t));
    };
    surf([&](float u, float v) {
        V3 d = norm(mid(std::min(u + .01f, 1.f)) - mid(std::max(u - .01f, 0.f))), x = norm(cross(d, std::fabs(d.x) > .8f ? V3(0, 1, 0) : V3(1, 0, 0))), y = cross(d, x);
        float a = v * 2 * PI, r = mix(r0, r1, u);
        return mid(u) + x * (std::cos(a) * r) + y * (std::sin(a) * r);
    }, [&](float u, float) { return mid(u); }, n == 2 ? 1 : seg((n - 1) * 5), seg(r0 > .03f ? 14 : 8));
}
static void rod(V3 a, V3 b, float r0, float r1 = -1) {
    V3 p[2] = {a, b};
    pipe(p, 2, r0, r1 < 0 ? r0 : r1);
}
static void disc(V3 c, V3 n, float r, int k = 18) {
    V3 x = norm(cross(n, std::fabs(n.x) > .8f ? V3(0, 1, 0) : V3(1, 0, 0))), y = cross(n, x);
    k = seg(k);
    for (int i = 0; i < k; i++) {
        float a = i * 2 * PI / k, b = (i + 1) * 2 * PI / k;
        quadOut(c, c + x * (std::cos(a) * r) + y * (std::sin(a) * r), c + x * (std::cos(b) * r) + y * (std::sin(b) * r), c, c - n);
    }
}
static void drum(V3 a, V3 b, float r) {  // a tube with both ends closed
    rod(a, b, r);
    disc(a, norm(a - b), r);
    disc(b, norm(b - a), r);
}
static void coil(V3 a, V3 b, float r, float wire, int turns) {
    V3 d = norm(b - a), x = norm(cross(d, V3(1, 0, 0))), y = cross(d, x);
    int n = seg(turns * 9);
    V3 was = a + x * r;
    for (int i = 1; i <= n; i++) {
        float t = (float)i / n, q = t * turns * 2 * PI;
        V3 p = mix(a, b, t) + x * (std::cos(q) * r) + y * (std::sin(q) * r);
        rod(was, p, wire);
        was = p;
    }
}
static void ink(float r, float g, float b, int mat) {
    material(mat);
    glColor3f(r, g, b);
}

// ---------- wheels: axle along x, turned by the caller ----------
static void wheel(float r, bool front, bool sport) {
    const float RIM = .222f, half = front ? .048f : sport ? .070f : .058f;
    auto ringAt = [](float x, float d, float a) { return V3(x, std::cos(a) * d, std::sin(a) * d); };
    ink(.040f, .040f, .043f, MAT_PLAIN);
    surf([&](float u, float v) {  // tyre
        float q = mix(-.18f, 1.18f, v) * PI, d = RIM + .012f + (r - RIM - .012f) * (.30f + .70f * std::sin(q));
        return ringAt(-std::cos(q) * half, std::min(d, r), u * 2 * PI);
    }, [&](float u, float) { return ringAt(0, RIM, u * 2 * PI); }, seg(36), seg(10));
    if (fine > .9f) {  // tread
        glColor3f(.018f, .018f, .020f);
        for (int i = 0; i < 44; i++) {
            float a = i * 2 * PI / 44, k = i % 2 ? 1.f : -1.f;
            V3 p = ringAt(k * half * .10f, r + .001f, a), q = ringAt(k * half * .72f, r * .955f, a + .09f), w = ringAt(0, 0, a) * 0 + V3(0, -std::sin(a), std::cos(a)) * .006f;
            quadOut(p, p + w, q + w, q, V3());
        }
    }
    ink(sport ? .10f : .055f, sport ? .16f : .055f, sport ? .42f : .060f, MAT_CLEANPAINT);
    surf([&](float u, float v) {  // rim, open towards the hub
        float q = mix(-.35f, 1.35f, v) * PI;
        return ringAt(-std::cos(q) * half * .78f, RIM - .012f + std::fabs(std::cos(q)) * .020f, u * 2 * PI);
    }, [&](float u, float) { return ringAt(0, RIM + .06f, u * 2 * PI); }, seg(36), seg(8));
    for (int i = 0; i < 5; i++)  // five pairs of cast spokes
        for (int k = -1; k <= 1; k += 2) {
            float a = i * 2 * PI / 5;
            V3 p = ringAt(0, .030f, a + k * .5f), q = ringAt(0, RIM - .008f, a + k * .17f), d = norm(q - p), s = cross(d, V3(1, 0, 0)) * .0085f, x(.013f, 0, 0), m = (p + q) * .5f;
            quadOut(p + s + x, q + s * .8f + x, q - s * .8f + x, p - s + x, m);
            quadOut(p + s - x, q + s * .8f - x, q - s * .8f - x, p - s - x, m);
            quadOut(p + s + x, q + s * .8f + x, q + s * .8f - x, p + s - x, m);
            quadOut(p - s + x, q - s * .8f + x, q - s * .8f - x, p - s - x, m);
        }
    drum(V3(-.055f, 0, 0), V3(.055f, 0, 0), .036f);
    ink(.55f, .56f, .58f, MAT_CHROME);
    drum(V3(-.085f, 0, 0), V3(.085f, 0, 0), .011f);
    if (front || sport) {  // brake disc with holes
        float x = -.068f, o = front ? (sport ? .141f : .130f) : .110f;
        for (int e = -1; e <= 1; e += 2)
            surf([&](float u, float v) { return ringAt(x + e * .002f, mix(o * .66f, o, v), u * 2 * PI); }, [&](float u, float v) { return ringAt(x - e * .002f, mix(o * .66f, o, v), u * 2 * PI); }, seg(28), 1);
        glColor3f(.05f, .05f, .05f);
        for (int i = 0; i < 5; i++) rod(ringAt(x, .03f, i * 2 * PI / 5), ringAt(x, o * .72f, i * 2 * PI / 5 + .25f), .006f);
        if (fine > .9f)
            for (int i = 0; i < 20; i++) disc(ringAt(x - .0026f, o * (i % 2 ? .77f : .89f), i * PI / 10), V3(-1, 0, 0), .0052f, 6);
    } else {
        ink(.40f, .41f, .42f, MAT_CHROME);
        drum(V3(-.052f, 0, 0), V3(.02f, 0, 0), .072f);
    }
    if (!front) {  // sprocket on the left
        ink(.30f, .30f, .31f, MAT_CHROME);
        drum(V3(.066f, 0, 0), V3(.072f, 0, 0), .085f);
    }
}

// ---------- parts that both bikes share ----------
static void engine(float y, float z) {
    ink(.115f, .115f, .120f, MAT_CLEANPAINT);
    static const Sec CASE[] = {{-.21f, .02f, .055f, .060f, 3}, {-.17f, .01f, .095f, .100f, 3}, {-.02f, .0f, .110f, .115f, 3}, {.12f, .0f, .105f, .112f, 3}, {.19f, .01f, .080f, .085f, 3}, {.21f, .01f, .050f, .050f, 3}};
    glEnd();
    glPushMatrix();
    glTranslatef(0, y, z);
    glBegin(GL_QUADS);
    loft(CASE, 6);
    for (int k = -1; k <= 1; k += 2) {  // clutch and generator covers with their bolts
        ink(.27f, .27f, .28f, MAT_CHROME);
        drum(V3(k * .09f, .005f, .075f), V3(k * .150f, .005f, .075f), .088f);
        drum(V3(k * .09f, -.005f, -.095f), V3(k * .135f, -.005f, -.095f), .066f);
        glColor3f(.13f, .13f, .135f);
        drum(V3(k * .15f, .005f, .075f), V3(k * .156f, .005f, .075f), .055f);
        if (fine > .9f) {
            glColor3f(.62f, .62f, .63f);
            for (int i = 0; i < 7; i++) drum(V3(k * .148f, .005f + std::sin(i * .9f) * .078f, .075f + std::cos(i * .9f) * .078f), V3(k * .155f, .005f + std::sin(i * .9f) * .078f, .075f + std::cos(i * .9f) * .078f), .006f);
        }
    }
    ink(.10f, .10f, .105f, MAT_CLEANPAINT);  // the barrel leans forward and carries cooling fins
    V3 d = norm(V3(0, .95f, .30f));
    for (int i = 0; i < 9; i++) {
        V3 c = V3(0, .11f, .075f) + d * (i * .021f);
        float w = .082f - .004f * (i > 6), l = .080f, t = .0045f;
        V3 x(w, 0, 0), q = cross(V3(1, 0, 0), d) * l, u = d * t;
        quadOut(c + x + q + u, c - x + q + u, c - x - q + u, c + x - q + u, c);
        quadOut(c + x + q - u, c - x + q - u, c - x - q - u, c + x - q - u, c);
        for (int k = -1; k <= 1; k += 2) {
            quadOut(c + x * (float)k + q + u, c + x * (float)k - q + u, c + x * (float)k - q - u, c + x * (float)k + q - u, c);
            quadOut(c + q * (float)k + x + u, c + q * (float)k - x + u, c + q * (float)k - x - u, c + q * (float)k + x - u, c);
        }
    }
    glColor3f(.20f, .20f, .21f);
    drum(V3(0, .11f, .075f), V3(0, .11f, .075f) + d * .19f, .060f);
    drum(V3(-.075f, .305f, .125f), V3(.075f, .305f, .125f), .052f);
    glEnd();
    glPopMatrix();
    glBegin(GL_QUADS);
}
static void pegs(const Frame &f, float back) {
    for (int k = -1; k <= 1; k += 2) {
        ink(.35f, .35f, .36f, MAT_CHROME);
        rod(V3(k * .12f, f.peg.y + .03f, f.peg.z - .02f), V3(k * .17f, f.peg.y, f.peg.z), .010f);
        rod(V3(k * .13f, f.peg.y + .06f, f.peg.z - .28f), V3(k * .17f, f.peg.y + .10f, f.peg.z - .27f - back), .009f);
        ink(.04f, .04f, .04f, MAT_PLAIN);
        drum(V3(k * .17f, f.peg.y, f.peg.z), V3(k * .265f, f.peg.y, f.peg.z), .014f);
        drum(V3(k * .17f, f.peg.y + .10f, f.peg.z - .27f - back), V3(k * .255f, f.peg.y + .10f, f.peg.z - .27f - back), .012f);
        ink(.45f, .45f, .46f, MAT_CHROME);  // gear lever and brake pedal
        rod(V3(k * .165f, f.peg.y - .015f, f.peg.z + .02f), V3(k * .165f, f.peg.y + .01f, f.peg.z + .16f), .006f);
        drum(V3(k * .165f, f.peg.y + .01f, f.peg.z + .16f), V3(k * .21f, f.peg.y + .01f, f.peg.z + .16f), .008f);
    }
}
static void swingArm(const Frame &f, float w) {
    ink(.070f, .070f, .075f, MAT_CLEANPAINT);
    for (int k = -1; k <= 1; k += 2) {
        static const V3 A(.115f, .375f, -.215f);
        V3 a(k * A.x, A.y, A.z), b(k * w, f.r[1], -f.z - .03f);
        rod(a, b, .024f, .019f);
    }
    drum(V3(-.125f, .375f, -.215f), V3(.125f, .375f, -.215f), .028f);
    ink(.15f, .15f, .15f, MAT_RUST);  // chain
    for (int k = -1; k <= 1; k += 2) rod(V3(.069f, .37f + k * .032f, -.16f), V3(.069f, f.r[1] + k * .082f, -f.z), .0055f);
    ink(.05f, .05f, .053f, MAT_PLAIN);
    V3 c[3] = {V3(.085f, .425f, -.20f), V3(.085f, f.r[1] + .125f, -f.z + .16f), V3(.085f, f.r[1] + .105f, -f.z - .06f)};
    pipe(c, 3, .014f, .014f);
}
static void fork(const Frame &f, bool upside) {
    V3 d = norm(f.axle - f.head);
    for (int k = -1; k <= 1; k += 2) {
        V3 x(k * .092f, 0, -.0f), o = cross(d, V3(1, 0, 0)) * -.028f, top = f.head + x + o, low = f.axle + x;
        if (upside) {
            ink(.62f, .44f, .14f, MAT_CHROME);
            rod(top, mix(top, low, .60f), .026f);
            ink(.70f, .71f, .73f, MAT_CHROME);
            rod(mix(top, low, .60f), mix(top, low, .90f), .017f);
            ink(.08f, .08f, .085f, MAT_CLEANPAINT);
            drum(mix(top, low, .88f), low, .026f);
        } else {
            ink(.70f, .71f, .73f, MAT_CHROME);
            rod(top, mix(top, low, .55f), .0155f);
            ink(.065f, .065f, .070f, MAT_CLEANPAINT);
            drum(mix(top, low, .50f), low - d * .0f, .025f);
        }
        ink(.08f, .08f, .085f, MAT_CLEANPAINT);
        for (int e = 0; e < 2; e++) drum(mix(top, low, e * .28f) - d * .016f, mix(top, low, e * .28f) + d * .016f, .035f);
    }
    for (int e = 0; e < 2; e++) {
        V3 o = cross(d, V3(1, 0, 0)) * -.028f, m = f.head + (f.axle - f.head) * (e * .28f) + o;
        drum(m - V3(.09f, 0, 0), m + V3(.09f, 0, 0), .021f);
    }
    rod(f.head - d * .02f, f.head + d * .17f, .024f);
    ink(.55f, .06f, .05f, MAT_CLEANPAINT);  // brake caliper on the right leg
    static const Sec CAL[] = {{-.045f, 0, .016f, .020f, 3}, {.0f, 0, .024f, .036f, 3}, {.045f, 0, .016f, .020f, 3}};
    glEnd();
    glPushMatrix();
    glTranslatef(-.075f, f.axle.y + .085f, f.axle.z - .095f);
    glRotatef(45, 1, 0, 0);
    glBegin(GL_QUADS);
    loft(CAL, 3);
    glEnd();
    glPopMatrix();
    glBegin(GL_QUADS);
}
static void frontGuard(const Frame &f, float from, float to, float w) {
    float R = f.r[0] + .026f;
    for (int e = 0; e < 2; e++)
        surf([&](float u, float v) {
            float a = mix(from, to, u), x = v * 2 - 1, d = R - x * x * .030f - e * .004f, half = w * (1 - .55f * std::pow(std::fabs(u * 2 - 1), 4));
            return f.axle + V3(x * half, std::sin(a) * d, std::cos(a) * d);
        }, [&](float u, float) { float a = mix(from, to, u); return f.axle + V3(0, std::sin(a), std::cos(a)) * (e ? R * 2 : .1f); }, seg(18), seg(8));
}
static void barEnds(const Frame &f, float back) {  // grips, levers, switches, one side after the other
    for (int k = -1; k <= 1; k += 2) {
        V3 g(k * f.grip.x, f.grip.y, f.grip.z), out = norm(V3(k * 1.f, -.05f, -back));
        ink(.035f, .035f, .037f, MAT_PLAIN);
        drum(g - out * .062f, g + out * .062f, .0165f);
        drum(g - out * .068f, g - out * .062f, .024f);
        ink(.09f, .09f, .10f, MAT_CLEANPAINT);
        drum(g + out * .062f, g + out * .086f, .015f);
        V3 b = g - out * .092f;  // switch box and the lever's joint
        drum(b - out * .024f, b + out * .018f, .022f);
        ink(.60f, .61f, .62f, MAT_CHROME);
        V3 l[3] = {b + V3(0, .0f, .030f), g + V3(0, -.006f, .066f), g + out * .075f + V3(0, -.012f, .052f)};
        pipe(l, 3, .0072f, .0052f);
        if (k < 0) {  // front brake fluid
            ink(.10f, .10f, .105f, MAT_CLEANPAINT);
            drum(b + V3(0, .015f, .03f), b + V3(0, .055f, .03f), .021f);
        } else {
            glColor3f(.75f, .06f, .04f);
            drum(b + V3(0, .012f, -.020f), b + V3(0, .014f, -.026f), .006f);
        }
    }
}
static void mirrorPair(V3 root, V3 head, float w, float h) {
    for (int k = -1; k <= 1; k += 2) {
        V3 r(k * root.x, root.y, root.z), m(k * head.x, head.y, head.z);
        ink(.045f, .045f, .048f, MAT_PLAIN);
        V3 p[3] = {r, mix(r, m, .55f) + V3(k * -.012f, .02f, .01f), m};
        pipe(p, 3, .0065f, .0055f);
        surf([&](float u, float v) {
            float a = v * 2 * PI, d = std::sin(u * PI * .5f);
            return m + V3(std::cos(a) * w * d + k * .012f, std::sin(a) * h * d, .034f * std::cos(u * PI * .5f));
        }, [&](float, float) { return m - V3(0, 0, .02f); }, seg(5), seg(18));
        ink(.55f, .60f, .66f, MAT_CHROME);
        for (int i = 0, n = seg(18); i < n; i++) {
            float a = i * 2 * PI / n, b = (i + 1) * 2 * PI / n;
            V3 c = m + V3(k * .012f, 0, -.002f);
            quadOut(c, c + V3(std::cos(a) * w * .93f, std::sin(a) * h * .93f, 0), c + V3(std::cos(b) * w * .93f, std::sin(b) * h * .93f, 0), c, c + V3(0, 0, 1));
        }
    }
}
static void blinker(V3 a, V3 b) {
    ink(.045f, .045f, .048f, MAT_PLAIN);
    rod(a, b, .008f);
    V3 d = norm(b - a);
    drum(b, b + d * .030f, .022f);
    ink(.95f, .42f, .04f, MAT_LAMP);
    disc(b + V3(d.x * .015f, 0, .0225f), V3(0, 0, 1), .017f, 10);
    disc(b + V3(d.x * .015f, 0, -.0225f), V3(0, 0, -1), .017f, 10);
}
static void tailPlate(V3 top, V3 plate) {  // hugger, its bracket, reflector and the number plate
    ink(.045f, .045f, .048f, MAT_PLAIN);
    V3 p[3] = {top, mix(top, plate, .5f) + V3(0, .02f, -.02f), plate + V3(0, .02f, .012f)};
    surf([&](float u, float v) {
        V3 a = p[0], b = p[1], c = p[2];
        float t = u * 2;
        V3 m = t < 1 ? mix(a, b, t) : mix(b, c, t - 1);
        return m + V3((v * 2 - 1) * .062f, -.02f * (v * 2 - 1) * (v * 2 - 1), 0);
    }, [&](float, float) { return plate + V3(0, .1f, .5f); }, seg(6), seg(6));
    box(-.125f, plate.y - .085f, plate.z - .003f, .125f, plate.y + .085f, plate.z + .007f);
    ink(.93f, .93f, .90f, MAT_PLAIN);
    box(-.118f, plate.y - .078f, plate.z - .007f, .118f, plate.y + .078f, plate.z - .002f);
    ink(.60f, .03f, .02f, MAT_LAMP);
    box(-.03f, plate.y + .095f, plate.z - .012f, .03f, plate.y + .117f, plate.z - .004f);
}
static void stand() {
    ink(.09f, .09f, .095f, MAT_PLAIN);
    rod(V3(.12f, .27f, -.02f), V3(.155f, .20f, -.27f), .010f);
}

// ---------- the naked 150 ----------
static const Sec TANK[] = {{-.150f, .775f, .070f, .055f, 2.6f}, {-.090f, .800f, .105f, .080f, 2.7f}, {.020f, .845f, .150f, .110f, 2.8f}, {.150f, .868f, .172f, .122f, 2.8f},
                           {.260f, .872f, .165f, .115f, 2.7f}, {.335f, .862f, .125f, .095f, 2.5f}, {.375f, .850f, .075f, .065f, 2.4f}},
                 TAILN[] = {{-.200f, .690f, .095f, .070f, 3.0f}, {-.380f, .715f, .112f, .072f, 3.0f}, {-.580f, .765f, .108f, .062f, 2.8f}, {-.780f, .820f, .088f, .048f, 2.6f},
                            {-.900f, .850f, .066f, .036f, 2.6f}, {-.955f, .862f, .046f, .026f, 2.4f}},
                 SEAT[] = {{-.060f, .815f, .070f, .030f, 2.6f}, {-.160f, .775f, .105f, .040f, 2.8f}, {-.300f, .770f, .135f, .046f, 2.9f}, {-.420f, .795f, .140f, .052f, 2.9f},
                           {-.520f, .835f, .130f, .052f, 2.9f}, {-.680f, .860f, .115f, .044f, 2.8f}, {-.820f, .875f, .085f, .032f, 2.6f}, {-.860f, .876f, .050f, .018f, 2.4f}},
                 COWL[] = {{.420f, .965f, .080f, .040f, 2.6f}, {.460f, .965f, .118f, .092f, 2.6f}, {.520f, .935f, .125f, .125f, 2.5f}, {.575f, .905f, .110f, .112f, 2.4f}, {.612f, .890f, .080f, .075f, 2.3f}, {.625f, .885f, .045f, .040f, 2.2f}};
static void naked(Lists &l) {
    const Frame &f = FRAMES[0];
    glNewList(l.paint = glGenLists(1), GL_COMPILE);
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    loft(TANK, 7);
    loft(TAILN, 6);
    for (int k = -1; k <= 1; k += 2) {  // the wings that run from the tank down to the engine
        surf([&](float u, float v) {
            float z = mix(.02f + .05f * v, .425f - .13f * v * v, u);
            return V3(k * (.150f + .055f * std::sin(u * PI * .62f) * (1 - v * .35f)), mix(.885f - .02f * u, .660f + .07f * u, v), z);
        }, [&](float, float) { return V3(0, .75f, .2f); }, seg(12), seg(8));
        surf([&](float u, float v) {  // side panel under the seat
            return V3(k * (.118f + .018f * std::sin(v * PI)), mix(.700f + .03f * u, .505f + .12f * u, v), mix(-.115f, -.40f + .05f * v, u));
        }, [&](float, float) { return V3(0, .62f, -.25f); }, seg(8), seg(6));
    }
    glEnd();
    glEndList();
    glNewList(l.trim = glGenLists(1), GL_COMPILE);
    glBegin(GL_QUADS);
    ink(.050f, .050f, .053f, MAT_CLEANPAINT);  // frame
    for (int k = -1; k <= 1; k += 2) {
        V3 a[4] = {V3(k * .02f, .80f, .33f), V3(k * .055f, .52f, .265f), V3(k * .075f, .275f, .16f), V3(k * .085f, .265f, -.04f)};
        pipe(a, 4, .017f, .015f);
        V3 b[4] = {V3(k * .03f, .82f, .30f), V3(k * .085f, .745f, .05f), V3(k * .10f, .60f, -.15f), V3(k * .10f, .36f, -.21f)};
        pipe(b, 4, .019f, .017f);
        rod(V3(k * .10f, .62f, -.14f), V3(k * .10f, .80f, -.80f), .012f);
        rod(V3(k * .10f, .42f, -.20f), V3(k * .115f, .735f, -.50f), .011f);
    }
    engine(.365f, .03f);
    ink(.05f, .05f, .052f, MAT_PLAIN);  // air box and carburettor
    box(-.085f, .53f, -.22f, .085f, .70f, -.07f);
    drum(V3(0, .60f, -.07f), V3(0, .60f, .06f), .030f);
    ink(.045f, .045f, .048f, MAT_PLAIN);
    loft(SEAT, 8);
    ink(.30f, .30f, .31f, MAT_CLOTH);  // stitching
    loft(SEAT, 8, .30f, .32f, .02f, .48f, .0012f);
    loft(SEAT, 8, .60f, .62f, .02f, .48f, .0012f);
    // stickers: two stripes along the tank and one on the tail
    ink(.80f, .80f, .82f, MAT_CLEANPAINT);
    for (int k = 0; k < 2; k++) {
        float a = k ? .505f : -.005f, s = k ? 1.f : -1.f;
        loft(TANK, 7, .28f, .80f, a - s * .012f, a + s * .012f - s * .0f, .0015f);
        loft(TAILN, 6, .30f, .86f, a, a + s * .018f, .0015f);
        blockText("PULSAR", V3(k ? -.1775f : .1775f, .890f, .155f), V3(0, 0, k ? 1.f : -1.f), V3(0, 1, 0), V3(k ? -1.f : 1.f, 0, 0), .034f);
        blockText("150", V3(k ? -.1385f : .1385f, .590f, -.25f), V3(0, 0, k ? 1.f : -1.f), V3(0, 1, 0), V3(k ? -1.f : 1.f, 0, 0), .040f);
    }
    ink(.55f, .56f, .57f, MAT_CHROME);  // filler cap
    drum(V3(0, .984f, .13f), V3(0, .996f, .132f), .036f);
    // exhaust, on the right
    ink(.16f, .15f, .15f, MAT_CHROME);
    V3 h[6] = {V3(-.02f, .585f, .245f), V3(-.045f, .50f, .315f), V3(-.075f, .33f, .290f), V3(-.10f, .235f, .16f), V3(-.13f, .235f, -.12f), V3(-.155f, .275f, -.34f)};
    pipe(h, 6, .019f, .021f);
    ink(.075f, .075f, .080f, MAT_CLEANPAINT);
    static const Sec MUFF[] = {{-.300f, .262f, .022f, .024f, 2}, {-.380f, .285f, .044f, .052f, 2}, {-.480f, .315f, .050f, .060f, 2}, {-.780f, .400f, .052f, .062f, 2}, {-.840f, .417f, .042f, .050f, 2}, {-.850f, .420f, .028f, .032f, 2}};
    loft(MUFF, 6, 0, 1, 0, 1, 0, -.175f);
    ink(.66f, .67f, .68f, MAT_CHROME);
    loft(MUFF, 6, .42f, .78f, .36f, .62f, .006f, -.175f);
    glColor3f(.03f, .03f, .03f);
    disc(V3(-.175f, .421f, -.853f), V3(0, 0, -1), .020f, 12);
    pegs(f, .02f);
    swingArm(f, .105f);
    for (int k = -1; k <= 1; k += 2) {  // twin shock absorbers with gas cans
        V3 a(k * .128f, .345f, -.600f), b(k * .122f, .745f, -.455f);
        ink(.62f, .63f, .64f, MAT_CHROME);
        rod(a, b, .011f);
        ink(.80f, .60f, .06f, MAT_CLEANPAINT);
        coil(mix(a, b, .14f), mix(a, b, .74f), .027f, .0062f, 8);
        ink(.10f, .10f, .105f, MAT_CLEANPAINT);
        drum(mix(a, b, .74f), mix(a, b, .92f), .025f);
    }
    ink(.08f, .08f, .085f, MAT_PLAIN);  // rear mudguard over the wheel
    surf([&](float u, float v) {
        float a = mix(1.05f, 2.45f, u), x = v * 2 - 1, d = f.r[1] + .055f - x * x * .02f;
        return V3(x * .075f, f.r[1] + std::sin(a) * d, -f.z + std::cos(a) * d);
    }, [&](float, float) { return V3(0, f.r[1], -f.z); }, seg(12), seg(6));
    ink(.62f, .63f, .64f, MAT_CHROME);  // grab rails behind the seat
    for (int k = -1; k <= 1; k += 2) {
        V3 g[4] = {V3(k * .125f, .81f, -.56f), V3(k * .150f, .875f, -.68f), V3(k * .140f, .915f, -.84f), V3(k * .070f, .925f, -.935f)};
        pipe(g, 4, .0115f, .0115f);
    }
    rod(V3(-.07f, .925f, -.935f), V3(.07f, .925f, -.935f), .0115f);
    // the leg guard and the sari guard that every bike here has
    ink(.045f, .045f, .048f, MAT_CLEANPAINT);
    for (int k = -1; k <= 1; k += 2) {
        V3 g[6] = {V3(k * .05f, .66f, .315f), V3(k * .20f, .655f, .345f), V3(k * .295f, .585f, .345f), V3(k * .300f, .450f, .330f), V3(k * .21f, .375f, .305f), V3(k * .06f, .365f, .255f)};
        pipe(g, 6, .0125f, .0125f);
    }
    V3 g[5] = {V3(.13f, .70f, -.46f), V3(.165f, .60f, -.50f), V3(.170f, .44f, -.60f), V3(.165f, .44f, -.80f), V3(.12f, .72f, -.84f)};
    pipe(g, 5, .007f, .007f);
    for (int i = 0; i < 4; i++) rod(V3(.168f, .475f, -.60f - i * .055f), V3(.155f, .665f, -.56f - i * .075f), .004f);
    ink(.72f, .03f, .025f, MAT_LAMP);  // two rows of tail lights
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i < 5; i++) box(k * .026f - .008f, .846f + i * .009f, -.962f + i * .001f, k * .026f + .008f, .853f + i * .009f, -.948f);
    tailPlate(V3(0, .815f, -.86f), V3(0, .580f, -.975f));
    for (int k = -1; k <= 1; k += 2) blinker(V3(k * .055f, .755f, -.915f), V3(k * .125f, .755f, -.925f));
    stand();
    glEnd();
    glEndList();
    // everything that turns with the bars
    glNewList(l.frontPaint = glGenLists(1), GL_COMPILE);
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    frontGuard(f, .45f, 2.55f, .062f);
    loft(COWL, 6);
    glEnd();
    glEndList();
    glNewList(l.frontTrim = glGenLists(1), GL_COMPILE);
    glBegin(GL_QUADS);
    fork(f, false);
    ink(.05f, .05f, .054f, MAT_CLEANPAINT);
    for (int k = -1; k <= 1; k += 2) {
        rod(V3(k * .055f, .50f, .61f), V3(k * .095f, .47f, .585f), .008f);
        V3 b[5] = {V3(0, 1.000f, .335f), V3(k * .07f, 1.005f, .335f), V3(k * .150f, 1.050f, .325f), V3(k * .215f, 1.055f, .285f), V3(k * .36f, 1.043f, .215f)};
        pipe(b, 5, .0112f, .0112f);
        rod(V3(k * .035f, .94f, .335f), V3(k * .035f, 1.005f, .335f), .013f);
    }
    barEnds(f, .42f);
    mirrorPair(V3(.225f, 1.065f, .285f), V3(.305f, 1.225f, .315f), .068f, .046f);
    ink(.035f, .035f, .038f, MAT_PLAIN);  // smoked visor and the back of the instruments
    static const Sec VISOR[] = {{.395f, 1.105f, .062f, .012f, 2.4f}, {.440f, 1.080f, .095f, .026f, 2.4f}, {.500f, 1.035f, .112f, .035f, 2.4f}, {.545f, .985f, .108f, .035f, 2.4f}};
    ink(.05f, .055f, .06f, MAT_GLASS);
    loft(VISOR, 4, 0, 1, .02f, .48f);
    ink(.040f, .040f, .043f, MAT_PLAIN);
    glEnd();
    glPushMatrix();
    glTranslatef(0, f.dial.y, f.dial.z);
    glRotatef(f.tilt, 1, 0, 0);
    glBegin(GL_QUADS);
    ink(.040f, .040f, .043f, MAT_PLAIN);
    box(-.098f, -.050f, .002f, .098f, .052f, .045f);
    glEnd();
    glPopMatrix();
    glBegin(GL_QUADS);
    static const Sec EYE[] = {{.560f, .865f, .088f, .062f, 2.3f}, {.612f, .860f, .080f, .056f, 2.3f}, {.634f, .858f, .060f, .042f, 2.2f}, {.642f, .857f, .030f, .022f, 2.1f}};
    ink(1, .97f, .88f, MAT_LAMP);
    loft(EYE, 4);
    ink(.95f, .95f, 1, MAT_LAMP);  // the pilot lamps that make it look at you
    for (int k = -1; k <= 1; k += 2) quadOut(V3(k * .030f, .950f, .612f), V3(k * .088f, .985f, .575f), V3(k * .092f, .960f, .585f), V3(k * .034f, .933f, .618f), V3(0, .93f, .4f));
    ink(.93f, .93f, .90f, MAT_PLAIN);
    for (int k = -1; k <= 1; k += 2) blinker(V3(k * .10f, .845f, .50f), V3(k * .165f, .845f, .505f));
    glEnd();
    glEndList();
}

// ---------- the sports bike ----------
static const Sec TANKS[] = {{-.130f, .790f, .085f, .060f, 2.8f}, {-.060f, .825f, .120f, .088f, 2.8f}, {.060f, .872f, .158f, .112f, 2.8f}, {.180f, .892f, .168f, .112f, 2.7f},
                            {.280f, .880f, .140f, .096f, 2.6f}, {.345f, .860f, .090f, .070f, 2.4f}},
                 TAILS[] = {{-.120f, .690f, .080f, .060f, 2.8f}, {-.300f, .735f, .110f, .068f, 2.8f}, {-.480f, .800f, .108f, .062f, 2.7f}, {-.680f, .868f, .085f, .048f, 2.6f},
                            {-.840f, .915f, .056f, .032f, 2.5f}, {-.930f, .940f, .028f, .016f, 2.3f}},
                 SEAT1[] = {{-.070f, .805f, .080f, .030f, 2.6f}, {-.170f, .790f, .120f, .040f, 2.8f}, {-.310f, .795f, .145f, .040f, 2.8f}, {-.400f, .815f, .135f, .038f, 2.7f}, {-.430f, .825f, .090f, .022f, 2.5f}},
                 SEAT2[] = {{-.455f, .885f, .085f, .022f, 2.6f}, {-.520f, .905f, .102f, .034f, 2.7f}, {-.660f, .930f, .092f, .030f, 2.7f}, {-.780f, .950f, .062f, .018f, 2.5f}},
                 NOSE[] = {{.300f, .870f, .195f, .070f, 2.4f}, {.420f, .860f, .205f, .105f, 2.4f}, {.540f, .835f, .185f, .115f, 2.3f}, {.660f, .800f, .140f, .095f, 2.2f}, {.760f, .765f, .085f, .060f, 2.1f}, {.815f, .745f, .035f, .025f, 2.0f}},
                 BELLY[] = {{-.180f, .275f, .070f, .035f, 2.6f}, {-.100f, .285f, .130f, .060f, 2.8f}, {.080f, .300f, .150f, .080f, 2.9f}, {.240f, .325f, .135f, .085f, 2.8f}, {.330f, .350f, .090f, .055f, 2.6f}};
static V3 fairing(float u, float v, float k) {  // the big side panel, from the nose down to the belly
    float z0 = mix(.600f, .300f, std::pow(v, .8f)), z1 = mix(.130f, -.060f, v) + .10f * std::sin(v * PI);
    float x = .200f - .045f * v * v + .020f * std::sin(u * PI) - .055f * std::pow(1 - u, 3);
    return V3(k * x, mix(.855f, .275f, v) + .02f * u * (1 - v), mix(z0, z1, u));
}
static void sports(Lists &l) {
    const Frame &f = FRAMES[1];
    glNewList(l.paint = glGenLists(1), GL_COMPILE);
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    loft(TANKS, 6);
    loft(TAILS, 6);
    loft(NOSE, 6);
    loft(BELLY, 5);
    for (int k = -1; k <= 1; k += 2)
        surf([&](float u, float v) { return fairing(u, v, (float)k); }, [&](float, float) { return V3(0, .55f, .2f); }, seg(14), seg(16));
    glEnd();
    glEndList();
    glNewList(l.trim = glGenLists(1), GL_COMPILE);
    glBegin(GL_QUADS);
    ink(.060f, .060f, .065f, MAT_CLEANPAINT);  // twin-spar frame
    for (int k = -1; k <= 1; k += 2) {
        V3 b[4] = {V3(k * .06f, .80f, .33f), V3(k * .125f, .70f, .10f), V3(k * .120f, .55f, -.14f), V3(k * .105f, .35f, -.22f)};
        pipe(b, 4, .034f, .026f);
        rod(V3(k * .09f, .66f, -.12f), V3(k * .07f, .86f, -.72f), .012f);
        rod(V3(k * .10f, .46f, -.20f), V3(k * .09f, .78f, -.50f), .011f);
        // inside of the side panels, so that they are not hollow
        surf([&](float u, float v) { V3 p = fairing(u, v, (float)k); p.x -= k * .006f; return p; }, [&](float u, float v) { return fairing(u, v, (float)k) + V3(k * .5f, 0, 0); }, seg(8), seg(8));
    }
    engine(.375f, .02f);
    ink(.05f, .05f, .052f, MAT_PLAIN);
    box(-.085f, .53f, -.24f, .085f, .74f, -.05f);
    box(-.12f, .42f, .27f, .12f, .68f, .305f);  // radiator
    ink(.045f, .045f, .048f, MAT_PLAIN);
    loft(SEAT1, 5);
    loft(SEAT2, 4);
    // graphics: a broad pale flash and a dark one across the fairing, a stripe along the tank
    for (int k = -1; k <= 1; k += 2) {
        auto flash = [&](float u0, float u1, float v0, float v1, float slant, float lift) {
            surf([&](float u, float v) { V3 p = fairing(clampf(mix(u0, u1, u), 0, 1), clampf(mix(v0, v1, v) + slant * u, 0, 1), (float)k); p.x += k * lift; return p; },
                 [&](float, float) { return V3(0, .55f, .2f); }, seg(12), seg(5));
        };
        ink(.86f, .87f, .89f, MAT_CLEANPAINT);
        flash(.02f, .97f, .50f, .64f, -.30f, .003f);
        ink(.030f, .030f, .034f, MAT_CLEANPAINT);
        flash(.02f, .98f, .66f, .995f, -.20f, .003f);
        ink(.75f, .05f, .04f, MAT_CLEANPAINT);
        flash(.02f, .97f, .645f, .658f, -.29f, .004f);
        ink(.92f, .92f, .94f, MAT_CLEANPAINT);
        V3 t = fairing(.40f, .235f, (float)k);
        blockText("R15", V3(t.x + k * .008f, t.y - .02f, t.z), V3(0, 0, k > 0 ? -1.f : 1.f), V3(k * .10f, 1, 0), V3((float)k, -.10f, 0), .048f);
        float a = k > 0 ? .02f : .48f;
        loft(TANKS, 6, .30f, .86f, a, a + k * .035f, .0015f);
        loft(TAILS, 6, .22f, .80f, a, a - k * .030f, .0015f);
    }
    ink(.55f, .56f, .57f, MAT_CHROME);
    drum(V3(0, .998f, .13f), V3(0, 1.008f, .135f), .036f);
    // windscreen and two narrow headlamps under a dark brow
    static const Sec SCREEN[] = {{.400f, 1.075f, .095f, .020f, 2.3f}, {.455f, 1.030f, .125f, .040f, 2.3f}, {.540f, .960f, .125f, .045f, 2.3f}, {.620f, .885f, .095f, .035f, 2.2f}};
    ink(.05f, .06f, .07f, MAT_GLASS);
    loft(SCREEN, 4, 0, 1, .03f, .47f);
    ink(.030f, .030f, .033f, MAT_GLASS);
    loft(NOSE, 6, .52f, .96f, .905f, 1.0f, .003f);
    loft(NOSE, 6, .52f, .96f, .50f, .595f, .003f);
    ink(1, .97f, .90f, MAT_LAMP);
    loft(NOSE, 6, .62f, .84f, .945f, .985f, .006f);
    loft(NOSE, 6, .62f, .84f, .515f, .555f, .006f);
    // short silencer on the right
    ink(.18f, .17f, .16f, MAT_CHROME);
    V3 h[5] = {V3(-.02f, .56f, .235f), V3(-.05f, .40f, .285f), V3(-.08f, .245f, .12f), V3(-.11f, .23f, -.12f), V3(-.150f, .295f, -.34f)};
    pipe(h, 5, .020f, .022f);
    ink(.070f, .070f, .075f, MAT_CLEANPAINT);
    static const Sec MUFF[] = {{-.310f, .285f, .024f, .026f, 2.4f}, {-.380f, .310f, .048f, .060f, 2.6f}, {-.560f, .385f, .054f, .070f, 2.7f}, {-.700f, .450f, .048f, .060f, 2.6f}, {-.720f, .458f, .030f, .036f, 2.4f}};
    loft(MUFF, 5, 0, 1, 0, 1, 0, -.170f);
    ink(.55f, .56f, .58f, MAT_CHROME);
    loft(MUFF, 5, .80f, .95f, 0, .999f, .002f, -.170f);
    glColor3f(.03f, .03f, .03f);
    disc(V3(-.170f, .459f, -.723f), V3(0, 0, -1), .022f, 12);
    pegs(f, .06f);
    swingArm(f, .115f);
    ink(.75f, .06f, .05f, MAT_CLEANPAINT);  // single shock absorber
    coil(V3(0, .42f, -.29f), V3(0, .66f, -.20f), .036f, .008f, 6);
    ink(.05f, .05f, .053f, MAT_PLAIN);  // hugger
    surf([&](float u, float v) {
        float a = mix(.75f, 1.75f, u), x = v * 2 - 1, d = f.r[1] + .030f - x * x * .02f;
        return V3(x * .080f, f.r[1] + std::sin(a) * d, -f.z + std::cos(a) * d);
    }, [&](float, float) { return V3(0, f.r[1], -f.z); }, seg(10), seg(6));
    ink(.72f, .03f, .025f, MAT_LAMP);
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i < 4; i++) box(k * (.010f + i * .011f) - .0045f, .915f + i * .004f, -.936f + i * .008f, k * (.010f + i * .011f) + .0045f, .928f + i * .004f, -.90f);
    tailPlate(V3(0, .865f, -.80f), V3(0, .620f, -.945f));
    for (int k = -1; k <= 1; k += 2) {
        blinker(V3(k * .05f, .745f, -.885f), V3(k * .115f, .745f, -.895f));
        blinker(V3(k * .175f, .715f, .52f), V3(k * .235f, .715f, .515f));
    }
    mirrorPair(V3(.140f, .960f, .50f), V3(.290f, 1.085f, .470f), .078f, .040f);
    stand();
    glEnd();
    glEndList();
    glNewList(l.frontPaint = glGenLists(1), GL_COMPILE);
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    frontGuard(f, .50f, 2.35f, .072f);
    glEnd();
    glEndList();
    glNewList(l.frontTrim = glGenLists(1), GL_COMPILE);
    glBegin(GL_QUADS);
    fork(f, true);
    ink(.07f, .07f, .075f, MAT_CLEANPAINT);
    for (int k = -1; k <= 1; k += 2) {  // clip-on bars
        drum(V3(k * .092f, .905f, .335f), V3(k * .092f, .945f, .315f), .034f);
        rod(V3(k * .10f, .928f, .350f), V3(k * .34f, .922f, .272f), .0115f);
    }
    barEnds(f, .32f);
    ink(.040f, .040f, .043f, MAT_PLAIN);
    glEnd();
    glPushMatrix();
    glTranslatef(0, f.dial.y, f.dial.z);
    glRotatef(f.tilt, 1, 0, 0);
    glBegin(GL_QUADS);
    ink(.040f, .040f, .043f, MAT_PLAIN);
    box(-.078f, -.046f, .002f, .078f, .046f, .030f);
    glEnd();
    glPopMatrix();
    glEndList();
}

// ---------- helmet ----------
static void makeHelmet(GLuint &shell, GLuint &rest) {  // origin at the middle of the head, face towards +z
    auto f = [](float u, float v, float lift) {
        float a = v * 2 * PI, b = mix(-.40f * PI, .5f * PI, u), c = std::cos(b), y = std::sin(b), z = std::sin(a), x = std::cos(a);
        float jaw = clampf(-y, 0, 1) * clampf(z, 0, 1);
        return V3(x * c * (.128f + lift) * (1 - .12f * jaw), y * (.142f + lift) + .012f, z * c * (.152f + lift + .030f * jaw) - .004f);
    };
    auto in = [](float, float) { return V3(0, .01f, 0); };
    glNewList(shell = glGenLists(1), GL_COMPILE);
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    surf([&](float u, float v) { return f(u, v, 0); }, in, 16, 28);
    glEnd();
    glEndList();
    glNewList(rest = glGenLists(1), GL_COMPILE);
    glBegin(GL_QUADS);
    ink(.03f, .035f, .04f, MAT_GLASS);  // visor
    surf([&](float u, float v) { return f(mix(.36f, .665f, u) - .05f * std::pow(std::fabs(v * 2 - 1), 3), mix(.055f, .445f, v), .004f); }, in, 6, 18);
    ink(.03f, .03f, .032f, MAT_PLAIN);  // edge of the visor, chin vent, lining and strap
    surf([&](float u, float v) { return f(mix(.345f, .368f, u) - .05f * std::pow(std::fabs(v * 2 - 1), 3), mix(.045f, .455f, v), .006f); }, in, 1, 18);
    surf([&](float u, float v) { return f(mix(.15f, .21f, u), mix(.19f, .31f, v), .003f); }, in, 2, 8);
    surf([&](float u, float v) { return f(mix(0, .05f, u), v, .004f); }, in, 2, 28);
    for (int k = -1; k <= 1; k += 2) {
        drum(V3(k * .120f, .025f, .035f), V3(k * .134f, .025f, .035f), .022f);
        surf([&](float u, float v) { return f(mix(.70f, .93f, u), .25f + k * mix(.055f, .075f, v), .002f); }, in, 6, 1);
    }
    glEnd();
    glEndList();
}
void drawHelmet(V3 p, V3 fwd, V3 up, V3 color, bool visor) {
    V3 r = norm(cross(up, fwd));
    up = cross(fwd, r);
    float m[16] = {r.x, r.y, r.z, 0, up.x, up.y, up.z, 0, fwd.x, fwd.y, fwd.z, 0, p.x, p.y, p.z, 1};
    glPushMatrix();
    glMultMatrixf(m);
    col(color);
    glCallList(helmet[0]);
    if (visor) glCallList(helmet[1]);
    glPopMatrix();
}

// ---------- outside ----------
void initBikes() {
    for (int e = 0; e < 2; e++) {
        fine = e ? .34f : 1;
        naked(lists[0][e]);
        sports(lists[1][e]);
        for (int b = 0; b < 2; b++)
            for (int k = 0; k < 2; k++) {
                glNewList(lists[b][e].wheel[k] = glGenLists(1), GL_COMPILE);
                glBegin(GL_QUADS);
                wheel(FRAMES[b].r[k], k == 0, b == 1);
                glEnd();
                glEndList();
            }
    }
    fine = 1;
    makeHelmet(helmet[0], helmet[1]);
}
static V3 turned(const Frame &f, float steer, V3 p) {  // a point of the front end after turning the bars
    V3 a = norm(f.head - f.axle), d = p - f.head;
    float c = std::cos(steer), s = std::sin(steer);
    return f.head + d * c + cross(a, d) * s + a * (dot(a, d) * (1 - c));
}
void drawBike(int type, V3 paint, float steer, float roll, float dist) {
    const Frame &f = FRAMES[at(type)];
    const Lists &l = lists[at(type)][dist > 32];
    col(paint);
    glCallList(l.paint);
    glCallList(l.trim);
    glPushMatrix();
    glTranslatef(0, f.r[1], -f.z);
    glRotatef(deg(roll), 1, 0, 0);
    glCallList(l.wheel[1]);
    glPopMatrix();
    V3 a = norm(f.head - f.axle);
    glPushMatrix();
    glTranslatef(f.head.x, f.head.y, f.head.z);
    glRotatef(deg(steer), a.x, a.y, a.z);
    glTranslatef(-f.head.x, -f.head.y, -f.head.z);
    col(paint);
    glCallList(l.frontPaint);
    glCallList(l.frontTrim);
    glTranslatef(0, f.axle.y, f.axle.z);
    glRotatef(deg(roll), 1, 0, 0);
    glCallList(l.wheel[0]);
    glPopMatrix();
}
void bikeHands(int type, float steer, V3 grip[2], V3 &pegs) {
    const Frame &f = FRAMES[at(type)];
    for (int k = 0; k < 2; k++) grip[k] = turned(f, steer, V3(k ? -f.grip.x : f.grip.x, f.grip.y, f.grip.z));
    pegs = f.peg;
}
void bikeDial(int type, float steer, V3 &p, float &tilt) {
    const Frame &f = FRAMES[at(type)];
    p = turned(f, steer, f.dial);
    tilt = f.tilt;
}
V3 bikeSeat(int type, bool pillion) { return pillion ? FRAMES[at(type)].pillion : FRAMES[at(type)].seat; }
float bikeSteer(float s, float v) { return s * .55f / (1 + std::pow(std::fabs(v) / 4, 1.5f)); }
