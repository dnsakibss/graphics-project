// Loads and animates the people in people/. tools/people/export.py makes those files; people/CREDITS.md says
// who made the originals.
#include "people.h"
#include "render.h"
#include "world.h"
#include <map>

// ---------- rotations ----------
struct Quat {
    float x, y, z, w;
};
static Quat quat(float x, float y, float z, float w) {
    Quat q = {x, y, z, w};
    return q;
}
static Quat operator*(const Quat &a, const Quat &b) {
    return quat(a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
                a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z);
}
static Quat inv(const Quat &q) { return quat(-q.x, -q.y, -q.z, q.w); }
static Quat unit(const Quat &q) {
    float l = std::sqrt(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
    return l > 1e-6f ? quat(q.x / l, q.y / l, q.z / l, q.w / l) : quat(0, 0, 0, 1);
}
static Quat blend(const Quat &a, const Quat &b, float t) {
    float s = a.x * b.x + a.y * b.y + a.z * b.z + a.w * b.w < 0 ? -t : t, k = 1 - t;
    return unit(quat(a.x * k + b.x * s, a.y * k + b.y * s, a.z * k + b.z * s, a.w * k + b.w * s));
}
static V3 turn(const Quat &q, V3 v) {
    V3 u(q.x, q.y, q.z), t = cross(u, v) * 2;
    return v + t * q.w + cross(u, t);
}
static Quat about(V3 axis, float a) {
    V3 n = norm(axis) * std::sin(a / 2);
    return quat(n.x, n.y, n.z, std::cos(a / 2));
}
static Quat between(V3 a, V3 b) {  // the shortest way from one direction to another
    a = norm(a);
    b = norm(b);
    float d = dot(a, b);
    if (d < -.9999f) return about(std::fabs(a.x) < .8f ? cross(a, V3(1, 0, 0)) : cross(a, V3(0, 1, 0)), PI);
    V3 c = cross(a, b);
    return unit(quat(c.x, c.y, c.z, 1 + d));
}
static Quat axes(V3 x, V3 y, V3 z) {  // columns of a rotation matrix
    float t = x.x + y.y + z.z;
    if (t > 0) {
        float s = std::sqrt(t + 1) * 2;
        return unit(quat((y.z - z.y) / s, (z.x - x.z) / s, (x.y - y.x) / s, s / 4));
    }
    if (x.x > y.y && x.x > z.z) {
        float s = std::sqrt(1 + x.x - y.y - z.z) * 2;
        return unit(quat(s / 4, (y.x + x.y) / s, (z.x + x.z) / s, (y.z - z.y) / s));
    }
    if (y.y > z.z) {
        float s = std::sqrt(1 + y.y - x.x - z.z) * 2;
        return unit(quat((y.x + x.y) / s, s / 4, (z.y + y.z) / s, (z.x - x.z) / s));
    }
    float s = std::sqrt(1 + z.z - x.x - y.y) * 2;
    return unit(quat((z.x + x.z) / s, (z.y + y.z) / s, s / 4, (x.y - y.x) / s));
}

// ---------- files ----------
enum Bone {
    B_PELVIS, B_SPINE, B_SPINE1, B_CHEST, B_NECK, B_HEAD,
    B_LCLAV, B_LARM, B_LFORE, B_LHAND, B_LFINGER, B_LTIP,
    B_RCLAV, B_RARM, B_RFORE, B_RHAND, B_RFINGER, B_RTIP,
    B_LTHIGH, B_LCALF, B_LFOOT, B_LTOE,
    B_RTHIGH, B_RCALF, B_RFOOT, B_RTOE,
    BONES
};
static const int PARENT[BONES] = {-1, 0, 1, 2, 3, 4, 3, 6, 7, 8, 9, 10, 3, 12, 13, 14, 15, 16, 0, 18, 19, 20, 0, 22, 23, 24};
#pragma pack(push, 1)
struct FileVertex {
    short p[3];  // 1/8000 m
    signed char n[3], pad;
    unsigned short uv[2];
    unsigned char b[3], w[3];
};
#pragma pack(pop)
struct Level {
    std::vector<FileVertex> v;
    std::vector<unsigned short> i;
    int solid, hair;  // indices: the body first, then see-through strands
    std::vector<unsigned short> neck;  // the body without its head, for the player's own eyes
};
struct Body {
    Quat br[BONES], bri[BONES];
    V3 bp[BONES], off[BONES];  // resting place, and the offset from the parent
    Level lod[3];
    GLuint tex, hair;
};
struct Clip {
    int n;
    float secs, speed, first;  // first: where in the cycle the left foot is furthest forward
    std::vector<V3> root;
    std::vector<Quat> q;
};
enum Move { M_IDLE, M_WALK, M_RUN, M_SPRINT, F_IDLE, F_WALK, F_RUN, M_SIT, M_PHONE, M_LOOK, CLIPS };
static Clip clips[CLIPS];
static std::vector<Body> bodies;
static int women = 0;

static void colour(unsigned c, int *o) {
    o[0] = (c >> 11) * 255 / 31;
    o[1] = ((c >> 5) & 63) * 255 / 63;
    o[2] = (c & 31) * 255 / 31;
}
static bool skinLike(const unsigned char *p) {
    return p[0] > p[1] && p[1] > p[2] * .95f && p[0] - p[2] > 18 && p[0] > 55 && p[0] - p[1] < 95;
}
static GLuint readTexture(FILE *f, bool &ok, const V3 *dye) {  // 4x4 blocks, two colours and a choice for each pixel
    int s[2] = {0, 0};
    if (std::fread(s, 4, 2, f) != 2 || s[0] < 0 || s[0] > 4096 || s[1] < 0 || s[1] > 4096 || s[0] % 4 || s[1] % 4) return ok = false, 0;
    if (!s[0] || !s[1]) return 0;
    std::vector<unsigned char> in(s[0] * s[1] / 2), px(s[0] * s[1] * 4);
    if (std::fread(&in[0], 1, in.size(), f) != in.size()) return ok = false, 0;
    const unsigned char *b = &in[0];
    for (int y = 0; y < s[1]; y += 4)
        for (int x = 0; x < s[0]; x += 4, b += 8) {
            unsigned a = b[0] | b[1] << 8, z = b[2] | b[3] << 8, bits = b[4] | b[5] << 8 | b[6] << 16 | (unsigned)b[7] << 24;
            int c[4][3];
            colour(a, c[0]);
            colour(z, c[1]);
            for (int k = 0; k < 3; k++) {
                c[2][k] = a > z ? (2 * c[0][k] + c[1][k]) / 3 : (c[0][k] + c[1][k]) / 2;
                c[3][k] = a > z ? (c[0][k] + 2 * c[1][k]) / 3 : c[2][k];
            }
            for (int i = 0; i < 16; i++, bits >>= 2) {
                unsigned char *p = &px[((y + i / 4) * s[0] + x + i % 4) * 4];
                for (int k = 0; k < 3; k++) p[k] = (unsigned char)c[bits & 3][k];
                p[3] = a <= z && (bits & 3) == 3 ? 0 : 255;
                if (dye && x < s[0] / 2 && !skinLike(p)) {  // the left half holds the clothes
                    float g = (p[0] + p[1] + p[2]) / 3.f;
                    p[0] = (unsigned char)clampf(g * dye->x, 0, 255);
                    p[1] = (unsigned char)clampf(g * dye->y, 0, 255);
                    p[2] = (unsigned char)clampf(g * dye->z, 0, 255);
                }
            }
        }
    GLuint id;
    glGenTextures(1, &id);
    glBindTexture(GL_TEXTURE_2D, id);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    gluBuild2DMipmaps(GL_TEXTURE_2D, GL_RGBA, s[0], s[1], GL_RGBA, GL_UNSIGNED_BYTE, &px[0]);
    return id;
}
static bool readBody(const std::string &name, const V3 *dye) {
    std::string path = dataPath("people/", name + ".ppl");
    FILE *f = path.empty() ? 0 : std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char tag[4];
    int n = 0;
    Body b;
    bool ok = std::fread(tag, 1, 4, f) == 4 && !std::memcmp(tag, "PPL1", 4) && std::fread(&n, 4, 1, f) == 1 && n == BONES;
    for (int i = 0; ok && i < BONES; i++) {
        float h[7];
        ok = std::fread(h, 4, 7, f) == 7;
        b.br[i] = unit(quat(h[0], h[1], h[2], h[3]));
        b.bri[i] = inv(b.br[i]);
        b.bp[i] = V3(h[4], h[5], h[6]);
        b.off[i] = i ? turn(b.bri[PARENT[i]], b.bp[i] - b.bp[PARENT[i]]) : V3();
    }
    for (int k = 0; ok && k < 3; k++) {
        int h[3];
        Level &l = b.lod[k];
        ok = std::fread(h, 4, 3, f) == 3 && h[0] > 0 && h[0] < 65536 && h[1] >= 3 && h[2] >= 0 && h[1] < 200000 && h[2] < 200000;
        if (!ok) break;
        l.v.resize(h[0]);
        l.i.resize(h[1] + h[2]);
        l.solid = h[1];
        l.hair = h[2];
        ok = std::fread(&l.v[0], sizeof(FileVertex), h[0], f) == (size_t)h[0] && std::fread(&l.i[0], 2, l.i.size(), f) == l.i.size();
        for (size_t i = 0; ok && i < l.i.size(); i++) ok = l.i[i] < h[0];
        for (int i = 0; ok && i < h[0]; i++)
            for (int j = 0; j < 3; j++) ok = ok && l.v[i].b[j] < BONES;
        for (int i = 0; ok && i + 2 < l.solid; i += 3) {
            float head = 0;
            for (int j = 0; j < 9; j++) {
                const FileVertex &q = l.v[l.i[i + j / 3]];
                if (q.b[j % 3] == B_HEAD || q.b[j % 3] == B_NECK) head = std::max(head, q.w[j % 3] / 255.f);
            }
            if (head < .30f) l.neck.insert(l.neck.end(), l.i.begin() + i, l.i.begin() + i + 3);
        }
    }
    if (ok) b.tex = readTexture(f, ok, dye);
    if (ok) b.hair = readTexture(f, ok, 0);
    std::fclose(f);
    if (ok) bodies.push_back(b);
    return ok;
}
static bool readMotions() {
    std::string path = dataPath("people/", "motions.bin");
    FILE *f = path.empty() ? 0 : std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char tag[8];
    int n = 0;
    bool ok = std::fread(tag, 1, 4, f) == 4 && !std::memcmp(tag, "MOT1", 4) && std::fread(&n, 4, 1, f) == 1 && n == CLIPS;
    for (int c = 0; ok && c < CLIPS; c++) {
        Clip &m = clips[c];
        ok = std::fread(tag, 1, 8, f) == 8 && std::fread(&m.n, 4, 1, f) == 1 && std::fread(&m.secs, 4, 1, f) == 1 &&
             std::fread(&m.speed, 4, 1, f) == 1 && m.n > 1 && m.n < 2000 && m.secs > 0;
        for (int i = 0; ok && i < m.n; i++) {
            short r[3], q[BONES][4];
            ok = std::fread(r, 2, 3, f) == 3 && std::fread(q, 8, BONES, f) == BONES;
            m.root.push_back(V3(r[0] / 8000.f, r[1] / 8000.f, r[2] / 8000.f));
            for (int b = 0; b < BONES; b++) m.q.push_back(unit(quat(q[b][0], q[b][1], q[b][2], q[b][3])));
        }
    }
    std::fclose(f);
    return ok;
}

// ---------- poses ----------
struct Pose {
    V3 root;
    Quat q[BONES];  // relative to the parent; the first one is in the person's own axes
};
struct World {
    V3 p[BONES];
    Quat q[BONES];
};
static void sample(const Clip &c, float t, Pose &o) {  // t from 0 to 1, round and round
    t = (t - std::floor(t)) * c.n;
    int a = (int)t % c.n, b = (a + 1) % c.n;
    float k = t - std::floor(t);
    o.root = mix(c.root[a], c.root[b], k);
    for (int i = 0; i < BONES; i++) o.q[i] = blend(c.q[a * BONES + i], c.q[b * BONES + i], k);
}
static void sampleSlow(const Clip &c, float secs, Pose &o) {  // there and back again, so that the ends never jump
    float t = std::fmod(secs / c.secs, 2.f);
    sample(c, (t > 1 ? 2 - t : t) * (c.n - 1.02f) / c.n, o);
}
static void blend(Pose &a, const Pose &b, float t, int from = 0, int to = BONES) {
    if (from == 0) a.root = mix(a.root, b.root, t);
    for (int i = from; i < to; i++) a.q[i] = blend(a.q[i], b.q[i], t);
}
static void refresh(const Body &b, const Pose &p, World &w, int from = 0) {
    for (int i = from; i < BONES; i++) {
        if (!i) {
            w.p[0] = p.root;
            w.q[0] = p.q[0];
        } else {
            int k = PARENT[i];
            w.q[i] = w.q[k] * p.q[i];
            w.p[i] = w.p[k] + turn(w.q[k], b.off[i]);
        }
    }
}
static bool under(int i, int b) {
    while (i > b) i = PARENT[i];
    return i == b;
}
static void place(const Body &b, World &w, int bone, const Quat &q) {  // turns a joint and carries everything below it
    Quat d = q * inv(w.q[bone]);
    w.q[bone] = q;
    for (int i = bone + 1; i < BONES; i++)
        if (under(i, bone)) {
            w.q[i] = d * w.q[i];
            w.p[i] = w.p[PARENT[i]] + turn(w.q[PARENT[i]], b.off[i]);
        }
}
// Bends an arm or a leg so that its end reaches a point. pole is the side the elbow or knee points to.
static void reach(const Body &b, World &w, int up, V3 to, V3 pole, float k) {
    V3 a = w.p[up], d = to - a;
    float l1 = len(b.off[up + 1]), l2 = len(b.off[up + 2]), r = clampf(len(d), std::fabs(l1 - l2) + .02f, (l1 + l2) * .995f);
    d = norm(d);
    V3 side = norm(pole - d * dot(pole, d));
    float c = clampf((l1 * l1 + r * r - l2 * l2) / (2 * l1 * r), -1, 1);
    V3 mid = a + d * (l1 * c) + side * (l1 * std::sqrt(1 - c * c)), end = a + d * r;
    Quat q = between(w.p[up + 1] - a, mid - a) * w.q[up];
    place(b, w, up, blend(w.q[up], q, k));
    q = between(w.p[up + 2] - w.p[up + 1], end - w.p[up + 1]) * w.q[up + 1];
    place(b, w, up + 1, blend(w.q[up + 1], q, k));
}
static const V3 EYES(0, .07f, .09f);  // from the head's joint
static const Body &bodyOf(const Look &l) { return bodies[(size_t)std::max(0, l.body) % bodies.size()]; }
static bool woman(const Look &l) { return l.body >= women; }

static float pace(const Look &l, float v, int &a, int &b, float &k) {  // which two clips, and cycles per second
    static const int M[] = {M_IDLE, M_WALK, M_RUN, M_SPRINT}, F[] = {F_IDLE, F_WALK, F_RUN, M_SPRINT};
    const int *s = woman(l) ? F : M;
    int i = v < clips[s[1]].speed ? 0 : v < clips[s[2]].speed ? 1 : 2;
    a = s[i];
    b = s[i + 1];
    k = clampf((v - clips[a].speed) / (clips[b].speed - clips[a].speed), 0, 1);
    float sb = clips[b].speed * clips[b].secs, sa = i ? clips[a].speed * clips[a].secs : sb * .55f;
    return v / mix(sa, sb, k);
}
void moveGait(Gait &g, const Look &l, float speed, float dt) {
    g.clock += dt;
    g.speed += (speed - g.speed) * std::min(1.f, 11 * dt);
    if (std::fabs(g.speed) < .03f) g.speed = 0;
    if (g.up > 0) g.up = std::max(0.f, g.up - dt / 1.25f);
    g.land = std::max(0.f, g.land - dt * 3.2f);
    if (!havePeople()) return;
    int a, b;
    float k;
    float step = pace(l, std::fabs(g.speed), a, b, k) * dt;
    g.cycle = std::fmod(g.cycle + (g.speed < 0 ? 1 - std::min(step, 1.f) : step), 1.f);
}
static void ragPose(const Body &b, const Gait &g, World &w);
static void toPose(const World &w, Pose &p) {
    p.root = w.p[0];
    p.q[0] = w.q[0];
    for (int i = 1; i < BONES; i++) p.q[i] = inv(w.q[PARENT[i]]) * w.q[i];
}
static void tilt(const Body &b, World &w, int bone, V3 axis, float a) { place(b, w, bone, about(axis, a) * w.q[bone]); }

// Closes a hand round something: f is where the fingers point before they bend, palm is the way the palm looks.
static void hold(const Body &b, World &w, bool right, V3 f, V3 palm, float k) {
    int arm = right ? B_RARM : B_LARM;
    V3 d0 = norm(b.bp[arm + 3] - b.bp[arm + 2]), n0 = norm(cross(d0, V3(0, 0, right ? -1.f : 1.f)));  // where the palm looks at rest: down and inwards
    if (n0.y > 0) n0 = n0 * -1;
    V3 u = cross(f, palm), u0 = cross(d0, n0);
    palm = cross(u, f);
    Quat want = axes(norm(palm), norm(u), norm(f)) * inv(axes(n0, norm(u0), d0)) * b.br[arm + 2];
    place(b, w, arm + 2, blend(w.q[arm + 2], want, k));
    for (int j = 3; j <= 4; j++) {
        V3 ax = turn(w.q[arm + j] * b.bri[arm + j], cross(d0, n0));
        tilt(b, w, arm + j, ax, (j == 3 ? .95f : 1.25f) * k);
    }
}

static void pose(const Look &l, const Gait &g, World &w) {
    const Body &b = bodyOf(l);
    if (g.down) {
        ragPose(b, g, w);
        return;
    }
    Pose p, q;
    if (g.act == ACT_SIT || g.act == ACT_DRIVE || g.act == ACT_PEDAL || g.act == ACT_RIDE) {
        sampleSlow(clips[M_SIT], g.clock, p);
        p.root = g.act == ACT_RIDE ? g.seat + V3(0, .10f, 0) : V3(0, .90f, 0);
    } else {
        int a, c;
        float k;
        pace(l, std::fabs(g.speed), a, c, k);
        if (a == M_IDLE || a == F_IDLE)
            sampleSlow(clips[a], g.clock, p);
        else
            sample(clips[a], g.cycle + clips[a].first, p);
        if (k > .001f) {
            sample(clips[c], g.cycle + clips[c].first, q);
            blend(p, q, k);
        }
        if (g.act == ACT_PHONE && g.speed < 2) {  // the right arm and the head only
            sampleSlow(clips[M_PHONE], g.clock, q);
            for (int i = B_NECK; i <= B_HEAD; i++) p.q[i] = blend(p.q[i], q.q[i], .8f);
            for (int i = B_RCLAV; i <= B_RTIP; i++) p.q[i] = q.q[i];
        }
        // shorter or taller than the person who was filmed
        p.root.y *= b.bp[0].y / .955f;
    }
    refresh(b, p, w);
    V3 X(1, 0, 0), Y(0, 1, 0), Z(0, 0, 1);
    if (g.act == ACT_CLIMB) {  // hands and feet on a wall in front, the left hand moves with the right foot
        tilt(b, w, B_NECK, X, -.30f);
        tilt(b, w, B_HEAD, X, -.25f);
        for (int s = 0; s < 2; s++) {
            float side = s ? -1.f : 1.f, a = g.cycle * 2 * PI + s * PI, up = std::sin(a), off = std::max(0.f, std::cos(a));
            reach(b, w, s ? B_RARM : B_LARM, V3(side * .25f, 1.62f + up * .21f, .28f - off * .07f), V3(side * .9f, -.8f, -.5f), 1);
            hold(b, w, s == 1, norm(V3(-side * .12f, .95f, .30f)), V3(0, -.25f, 1), .45f);
            reach(b, w, s ? B_RTHIGH : B_LTHIGH, V3(side * .15f, .34f - up * .20f, .17f - std::max(0.f, -std::cos(a)) * .07f), V3(side * .55f, .3f, 1), 1);
        }
    }
    if (g.act == ACT_PEDAL)
        for (int s = 0; s < 2; s++) {
            float a = g.cycle * 2 * PI + s * PI;
            reach(b, w, s ? B_RTHIGH : B_LTHIGH, V3(s ? -.11f : .11f, .28f + std::sin(a) * .17f, .33f + std::cos(a) * .17f), V3(s ? -.1f : .1f, .3f, 1), 1);
        }
    if (g.act == ACT_RIDE) {
        tilt(b, w, B_SPINE, X, g.lean * .60f);
        tilt(b, w, B_SPINE1, X, g.lean * .40f);
        tilt(b, w, B_NECK, X, -g.lean * .40f);
        tilt(b, w, B_HEAD, X, -g.lean * .40f);
        tilt(b, w, B_SPINE, Z, -g.side * .16f);  // into the bend
        tilt(b, w, B_NECK, Z, g.side * .30f);
        tilt(b, w, B_HEAD, Z, g.side * .32f);
        for (int s = 0; s < 2; s++) {
            float side = s ? -1.f : 1.f;
            reach(b, w, s ? B_RARM : B_LARM, g.grip[s] + (g.grips ? V3(side * .010f, .042f, -.070f) : V3()), V3(side * .9f, -.75f, -.25f), 1);
            if (g.grips) hold(b, w, s == 1, norm(V3(-side * .10f, -.30f, .95f)), norm(V3(0, -.95f, -.30f)), 1);
            V3 peg = g.pedals + V3(side * g.pedals.x, .095f, -.075f);
            peg.x = side * g.pedals.x;
            if (!s) peg = mix(peg, V3(.33f, .10f, g.pedals.z + .10f), g.foot);
            reach(b, w, s ? B_RTHIGH : B_LTHIGH, peg, V3(side * (.42f + std::max(0.f, side * g.side) * .9f), .8f, 1), 1);  // the inner knee comes out
        }
    }
    if (g.act == ACT_PEDAL || g.act == ACT_DRIVE) {
        if (g.act == ACT_PEDAL) tilt(b, w, B_SPINE, X, .28f);
        for (int s = 0; s < 2; s++)
            if (!g.grips) reach(b, w, s ? B_RARM : B_LARM, V3(s ? -.27f : .27f, g.act == ACT_PEDAL ? 1.08f : 1.10f, g.act == ACT_PEDAL ? .56f : .44f), V3(s ? -.6f : .6f, -1, -.4f), 1);
    }
    if (g.grips && g.act != ACT_RIDE)
        for (int s = 0; s < 2; s++) {
            V3 mid = (g.grip[0] + g.grip[1]) * .5f, out = norm(g.grip[s] - mid), f(0, .30f, .95f);
            reach(b, w, s ? B_RARM : B_LARM, g.grip[s] + out * .034f - f * .075f, V3(s ? -.7f : .7f, -1, -.2f), 1);
            hold(b, w, s == 1, f, out * -1, 1);
            reach(b, w, s ? B_RTHIGH : B_LTHIGH, g.pedals + V3(s ? -.09f : .13f, 0, s ? .04f : -.04f), V3(s ? -.25f : .30f, 1, .5f), 1);
        }
    if (g.twist != 0) {
        tilt(b, w, B_PELVIS, Y, g.twist);
        tilt(b, w, B_SPINE1, Y, -g.twist);
    }
    if (g.lean != 0 && g.act != ACT_RIDE) {
        tilt(b, w, B_PELVIS, X, g.lean * .55f);
        tilt(b, w, B_SPINE1, X, g.lean * .6f);
    }
    if (g.bank != 0) tilt(b, w, B_PELVIS, Z, g.bank);
    float bend = std::max(g.land, 0.f);
    if (g.air > 0) {  // knees up and arms out
        float k = g.air;
        for (int s = 0; s < 2; s++) {
            float side = s ? -1.f : 1.f;
            V3 hip = w.p[s ? B_RTHIGH : B_LTHIGH], sh = w.p[s ? B_RARM : B_LARM];
            reach(b, w, s ? B_RTHIGH : B_LTHIGH, hip + V3(side * .04f, s ? -.62f : -.70f, s ? .22f : -.06f), V3(side * .1f, .2f, 1), k * .85f);
            reach(b, w, s ? B_RARM : B_LARM, sh + V3(side * .38f, -.16f, s ? -.10f : .22f), V3(side * .3f, -1, -.6f), k * .7f);
        }
    }
    if (g.low > .01f && g.act == ACT_FREE) {  // crouched: the same steps with bent legs, and the back forward
        V3 f[2] = {w.p[B_LFOOT], w.p[B_RFOOT]};
        for (int i = 0; i < BONES; i++) w.p[i] = w.p[i] + V3(0, -.34f * g.low, -.08f * g.low);
        for (int s = 0; s < 2; s++) reach(b, w, s ? B_RTHIGH : B_LTHIGH, f[s], V3(s ? -.25f : .25f, .1f, 1), 1);
        tilt(b, w, B_SPINE, X, .46f * g.low);
        tilt(b, w, B_SPINE1, X, .16f * g.low);
        tilt(b, w, B_NECK, X, -.24f * g.low);
        tilt(b, w, B_HEAD, X, -.24f * g.low);
    }
    if (bend > 0) {  // the legs take the landing
        float d = .22f * std::sin(std::min(bend, 1.f) * PI * .5f);
        V3 f[2] = {w.p[B_LFOOT], w.p[B_RFOOT]};
        for (int i = 0; i < BONES; i++) w.p[i].y -= d;
        for (int s = 0; s < 2; s++) reach(b, w, s ? B_RTHIGH : B_LTHIGH, f[s], V3(s ? -.15f : .15f, 0, 1), 1);
        tilt(b, w, B_SPINE, X, d * 1.6f);
    }
    if (g.look != 0) {
        tilt(b, w, B_NECK, Y, g.look * .4f);
        tilt(b, w, B_HEAD, Y, g.look * .5f);
    }
    if (g.aim > 0) {
        if (g.hold && !g.mine) {  // sideways behind a long gun, the head stays on the target
            tilt(b, w, B_SPINE1, Y, -.62f * g.aim);
            tilt(b, w, B_NECK, Y, .34f * g.aim);
            tilt(b, w, B_HEAD, Y, .28f * g.aim);
            tilt(b, w, B_HEAD, Z, -.16f * g.aim);
        }
        V3 c = g.mine ? w.p[B_HEAD] + EYES : (w.p[B_LARM] + w.p[B_RARM]) * .5f;
        float s = std::sin(g.pitch), e = std::cos(g.pitch);
        auto at = [&](float x, float y, float z) { return c + V3(x, y * e + z * s, z * e - y * s); };
        for (int k = 0; k < 2; k++) {
            bool right = k == 0;
            V3 far(right ? 0 : g.hold ? .012f : .065f, right || !g.hold ? 0 : -.032f, right ? 0 : g.hold ? .24f : -.03f);
            V3 to = g.mine ? at(mix(g.hold ? -.10f : -.13f, 0, g.sight) + far.x, mix(-.20f, g.hold ? -.145f : -.075f, g.sight) + far.y, mix(.40f, g.hold ? .32f : .46f, g.sight) + far.z) : g.hold ? (right ? at(-.095f, -.050f, .235f) : at(-.082f, -.082f, .475f)) : (right ? at(-.035f, -.01f, .50f) : at(.035f, -.045f, .47f));
            int arm = right ? B_RARM : B_LARM;
            reach(b, w, arm, to, V3(right ? -.75f : .75f, -1, -.25f), g.aim);
            // palms face each other round the grip
            hold(b, w, right, V3(0, s, e), right ? V3(1, 0, 0) : g.hold ? V3(-.35f, .9f, 0) : V3(-1, .15f, 0), g.aim);
        }
        tilt(b, w, B_HEAD, X, -g.pitch * .5f * g.aim);
    }
    if (g.up > 0) {  // from the ground back to standing
        World r;
        ragPose(b, g, r);
        Pose pr, ps;
        toPose(r, pr);
        toPose(w, ps);
        float k = smooth(0, 1, g.up);
        blend(ps, pr, k);
        refresh(b, ps, w);
        float low = 9;  // keep the feet and hands on the ground, not in it
        for (int i = 0; i < BONES; i++) low = std::min(low, w.p[i].y);
        if (low < .04f)
            for (int i = 0; i < BONES; i++) w.p[i].y += .04f - low;
    }
}

V3 headOf(const Look &l, const Gait &g) {
    World w;
    pose(l, g, w);
    return w.p[B_HEAD] + (g.down ? V3(0, .05f, 0) : EYES);
}

// ---------- falling ----------
// Fifteen points joined by sticks. The body follows them.
enum { R_HIPS, R_NECK, R_HEAD, R_LSH, R_LEL, R_LHA, R_RSH, R_REL, R_RHA, R_LHI, R_LKN, R_LAN, R_RHI, R_RKN, R_RAN };
static const int JOINT[15] = {B_PELVIS, B_NECK, B_HEAD, B_LARM, B_LFORE, B_LHAND, B_RARM, B_RFORE, B_RHAND, B_LTHIGH, B_LCALF, B_LFOOT, B_RTHIGH, B_RCALF, B_RFOOT};
struct Stick {
    int a, b;
    float least;  // 1 is a bone; less is only a limit on how far it folds
};
static const Stick STICKS[] = {
    {R_HIPS, R_NECK, 1}, {R_NECK, R_HEAD, 1}, {R_NECK, R_LSH, 1}, {R_NECK, R_RSH, 1}, {R_LSH, R_RSH, 1}, {R_LSH, R_LEL, 1},
    {R_LEL, R_LHA, 1},   {R_RSH, R_REL, 1},   {R_REL, R_RHA, 1},  {R_HIPS, R_LHI, 1}, {R_HIPS, R_RHI, 1}, {R_LHI, R_RHI, 1},
    {R_LHI, R_LKN, 1},   {R_LKN, R_LAN, 1},   {R_RHI, R_RKN, 1},  {R_RKN, R_RAN, 1},  {R_LSH, R_LHI, 1},  {R_RSH, R_RHI, 1},
    {R_LSH, R_RHI, 1},   {R_RSH, R_LHI, 1},   {R_HEAD, R_LSH, .8f}, {R_HEAD, R_RSH, .8f}, {R_HEAD, R_HIPS, .85f},
    {R_LHI, R_LAN, .45f}, {R_RHI, R_RAN, .45f}, {R_LSH, R_LHA, .4f}, {R_RSH, R_RHA, .4f}, {R_NECK, R_LKN, .55f}, {R_NECK, R_RKN, .55f},
    {R_LKN, R_RKN, .2f}, {R_LAN, R_RAN, .1f}};
static float ragLength(int a, int b) {  // on the first body: they are all about the same size
    return len(bodies[0].bp[JOINT[a]] - bodies[0].bp[JOINT[b]]);
}
void fallGait(Gait &g, const Look &l, V3 at, float yaw, V3 v, float twist) {
    if (!havePeople()) return;
    World w;
    g.up = 0;
    g.act = ACT_FREE;
    g.down = false;
    pose(l, g, w);
    float s = std::sin(yaw), c = std::cos(yaw);
    for (int i = 0; i < 15; i++) {
        V3 p = w.p[JOINT[i]], q(at.x + p.x * c + p.z * s, at.y + p.y, at.z + p.z * c - p.x * s);
        g.pt[i] = q;
        float high = clampf((p.y - .5f) / .9f, 0, 1);  // a car takes the legs, so the top comes after
        V3 u = v * (1.15f - .45f * high) + V3(twist * (p.z * c - p.x * s), 0, -twist * (p.x * c + p.z * s));
        g.was[i] = q - u * (1 / 120.f);
    }
    g.down = true;
}
V3 ragMiddle(const Gait &g) { return g.pt[R_HIPS]; }
void ragStep(Gait &g, float dt) {
    if (!g.down) return;
    int steps = std::max(1, (int)(dt * 120 + .5f));
    float h = 1 / 120.f;
    for (int s = 0; s < steps; s++) {
        for (int i = 0; i < 15; i++) {
            V3 v = (g.pt[i] - g.was[i]) * .996f;
            float l = len(v);
            if (l > .25f) v = v * (.25f / l);
            g.was[i] = g.pt[i];
            g.pt[i] = g.pt[i] + v + V3(0, -9.8f * h * h, 0);
        }
        for (int it = 0; it < 6; it++) {
            for (const Stick &k : STICKS) {
                V3 d = g.pt[k.b] - g.pt[k.a];
                float l = std::max(len(d), 1e-4f), want = ragLength(k.a, k.b);
                if (k.least < 1) {
                    want *= k.least;
                    if (l >= want) continue;
                }
                d = d * ((l - want) / l * .5f);
                g.pt[k.a] = g.pt[k.a] + d;
                g.pt[k.b] = g.pt[k.b] - d;
            }
            V3 across = g.pt[R_LHI] - g.pt[R_RHI], front = norm(cross(across, g.pt[R_NECK] - g.pt[R_HIPS]));
            for (int k = R_LHI; k <= R_RHI; k += 3) {  // knees bend one way only
                V3 m = (g.pt[k] + g.pt[k + 2]) * .5f;
                float e = dot(g.pt[k + 1] - m, front);
                if (e < .01f) {
                    g.pt[k + 1] = g.pt[k + 1] + front * ((.01f - e) * .5f);
                    g.pt[k] = g.pt[k] - front * ((.01f - e) * .25f);
                    g.pt[k + 2] = g.pt[k + 2] - front * ((.01f - e) * .25f);
                }
            }
            for (int i = 0; i < 15; i++) {
                float r = i == R_HEAD ? .02f : i == R_HIPS || i == R_NECK ? .13f : i == R_LAN || i == R_RAN || i == R_LHA || i == R_RHA ? .06f : .09f;
                float y = groundH(g.pt[i].x, g.pt[i].z, g.pt[i].y) + sole() + r;  // the ground is drawn that much higher
                if (g.pt[i].y < y) {
                    g.pt[i].y = y;
                    g.was[i].x += (g.pt[i].x - g.was[i].x) * .22f;  // friction
                    g.was[i].z += (g.pt[i].z - g.was[i].z) * .22f;
                    g.was[i].y = y + (g.was[i].y - y) * .3f;
                }
            }
        }
    }
    for (int i = 0; i < 15; i += 1) {  // walls
        float x = g.pt[i].x, z = g.pt[i].z;
        if (pushOut(x, z, .10f, g.pt[i].y + .4f, 0)) {
            g.pt[i].x = g.was[i].x = x;
            g.pt[i].z = g.was[i].z = z;
        }
    }
}
static void ragPose(const Body &b, const Gait &g, World &w) {  // in the map's axes
    Pose rest;
    rest.root = b.bp[0];
    rest.q[0] = b.br[0];
    for (int i = 1; i < BONES; i++) rest.q[i] = b.bri[PARENT[i]] * b.br[i];
    refresh(b, rest, w);
    auto frame = [&](V3 left, V3 up) {
        up = norm(up);
        left = norm(left - up * dot(left, up));
        return axes(left, up, cross(left, up));
    };
    V3 up = g.pt[R_NECK] - g.pt[R_HIPS];
    Quat hips = frame(g.pt[R_LHI] - g.pt[R_RHI], up), chest = frame(g.pt[R_LSH] - g.pt[R_RSH], up);
    V3 move = g.pt[R_HIPS] - w.p[0];
    for (int i = 0; i < BONES; i++) w.p[i] = w.p[i] + move;
    place(b, w, B_PELVIS, hips * b.br[B_PELVIS]);
    place(b, w, B_SPINE1, blend(hips, chest, .5f) * b.br[B_SPINE1]);
    place(b, w, B_CHEST, chest * b.br[B_CHEST]);
    place(b, w, B_NECK, between(turn(chest, b.bp[B_HEAD] - b.bp[B_NECK]), g.pt[R_HEAD] - g.pt[R_NECK]) * chest * b.br[B_NECK]);
    static const int LIMB[4][2] = {{B_LARM, R_LSH}, {B_RARM, R_RSH}, {B_LTHIGH, R_LHI}, {B_RTHIGH, R_RHI}};
    for (int k = 0; k < 4; k++) {
        int o = LIMB[k][0], r = LIMB[k][1];
        Quat f = k < 2 ? chest : hips;
        for (int j = 0; j < 2; j++) {
            f = between(turn(f, b.bp[o + j + 1] - b.bp[o + j]), g.pt[r + j + 1] - g.pt[r + j]) * f;
            place(b, w, o + j, f * b.br[o + j]);
        }
    }
}
float riseGait(Gait &g, V3 at) {
    V3 up = g.pt[R_NECK] - g.pt[R_HIPS], front = cross(g.pt[R_LHI] - g.pt[R_RHI], up);
    float yaw = front.y > 0 ? std::atan2(-up.x, -up.z) : std::atan2(up.x, up.z);  // from the back, or from the stomach
    float s = std::sin(yaw), c = std::cos(yaw);
    for (int i = 0; i < 15; i++) {  // from the map's axes to the person's
        V3 d = g.pt[i] - at;
        g.pt[i] = V3(d.x * c - d.z * s, d.y, d.z * c + d.x * s);
    }
    g.down = false;
    g.up = 1;
    g.speed = 0;
    return yaw;
}

// ---------- drawing ----------
struct Drawn {
    std::vector<float> v;  // material and texture place, normal, position
    World w;
    int frame, level;
};
static std::map<const void *, Drawn> drawn;
static int frameNo = 0;
void peopleFrame() {
    frameNo++;
    if (frameNo % 200 == 0)
        for (std::map<const void *, Drawn>::iterator i = drawn.begin(); i != drawn.end();) {
            if (frameNo - i->second.frame > 100)
                drawn.erase(i++);
            else
                ++i;
        }
}
static void skinMesh(const Body &b, Drawn &d) {
    struct M {
        float a[12];
    } m[BONES];
    for (int i = 0; i < BONES; i++) {
        Quat q = d.w.q[i] * b.bri[i];
        V3 x = turn(q, V3(1, 0, 0)), y = turn(q, V3(0, 1, 0)), z = turn(q, V3(0, 0, 1)), t = d.w.p[i] - turn(q, b.bp[i]);
        float a[12] = {x.x, y.x, z.x, t.x, x.y, y.y, z.y, t.y, x.z, y.z, z.z, t.z};
        std::memcpy(m[i].a, a, sizeof a);
    }
    const Level &l = b.lod[d.level];
    d.v.resize(l.v.size() * 8);
    float *o = &d.v[0];
    for (const FileVertex &v : l.v) {
        float a[12];
        const float *p = m[v.b[0]].a, *q = m[v.b[1]].a, *r = m[v.b[2]].a, w0 = v.w[0] / 255.f, w1 = v.w[1] / 255.f, w2 = v.w[2] / 255.f;
        if (v.w[0] > 252)
            std::memcpy(a, p, sizeof a);
        else
            for (int i = 0; i < 12; i++) a[i] = p[i] * w0 + q[i] * w1 + r[i] * w2;
        float x = v.p[0] / 8000.f, y = v.p[1] / 8000.f, z = v.p[2] / 8000.f, nx = v.n[0] / 127.f, ny = v.n[1] / 127.f, nz = v.n[2] / 127.f;
        o[0] = MAT_PERSON + v.uv[0] / 65535.f * .45f;
        o[1] = v.uv[1] / 65535.f;
        for (int i = 0; i < 3; i++) {
            o[2 + i] = a[i * 4] * nx + a[i * 4 + 1] * ny + a[i * 4 + 2] * nz;
            o[5 + i] = a[i * 4] * x + a[i * 4 + 1] * y + a[i * 4 + 2] * z + a[i * 4 + 3];
        }
        o += 8;
    }
}
void drawBody(const Look &l, const Gait &g, V3 at, float yaw, float dist, const void *who, bool shadow, bool noHead) {
    const Body &b = bodyOf(l);
    Drawn &d = drawn[who];
    if (d.frame != frameNo || d.v.empty()) {
        pose(l, g, d.w);
        if (g.down)
            for (int i = 0; i < BONES; i++) d.w.p[i] = d.w.p[i] - at;
        d.level = dist < 9 ? 0 : dist < 32 ? 1 : 2;
        d.frame = frameNo;
        skinMesh(b, d);
    }
    const Level &lv = b.lod[d.level];
    if (d.v.size() != lv.v.size() * 8) return;
    glPushMatrix();
    glTranslatef(at.x, at.y, at.z);
    if (!g.down) glRotatef(deg(yaw), 0, 1, 0);
    bool plain = !modern && !shadow, leather = l.body == 0;
    glColor4f(1, 1, 1, leather ? .55f : .95f);  // how rough: read by the shaders
    if (plain) {  // the texture place shares its number with the material
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glScalef(1 / .45f, 1, 1);
        glTranslatef(-(float)MAT_PERSON, 0, 0);
        glMatrixMode(GL_MODELVIEW);
        float s[4] = {.30f, .30f, .32f, 1};
        if (leather) {
            glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, s);
            glMaterialf(GL_FRONT_AND_BACK, GL_SHININESS, 22);
        }
    }
    if (!shadow) useTex(b.tex);
    glEnableClientState(GL_VERTEX_ARRAY);
    glEnableClientState(GL_NORMAL_ARRAY);
    glEnableClientState(GL_TEXTURE_COORD_ARRAY);
    glTexCoordPointer(2, GL_FLOAT, 32, &d.v[0]);
    glNormalPointer(GL_FLOAT, 32, &d.v[2]);
    glVertexPointer(3, GL_FLOAT, 32, &d.v[5]);
    if (noHead && !lv.neck.empty())
        glDrawElements(GL_TRIANGLES, (GLsizei)lv.neck.size(), GL_UNSIGNED_SHORT, &lv.neck[0]);
    else
        glDrawElements(GL_TRIANGLES, lv.solid, GL_UNSIGNED_SHORT, &lv.i[0]);
    if (!shadow && !noHead && lv.hair && b.hair) {
        useTex(b.hair);
        glEnable(GL_ALPHA_TEST);
        glAlphaFunc(GL_GREATER, .4f);
        glDrawElements(GL_TRIANGLES, lv.hair, GL_UNSIGNED_SHORT, &lv.i[lv.solid]);
        glDisable(GL_ALPHA_TEST);
    }
    glDisableClientState(GL_VERTEX_ARRAY);
    glDisableClientState(GL_NORMAL_ARRAY);
    glDisableClientState(GL_TEXTURE_COORD_ARRAY);
    if (plain) {
        glMatrixMode(GL_TEXTURE);
        glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);
        float s[4] = {0, 0, 0, 1};
        glMaterialfv(GL_FRONT_AND_BACK, GL_SPECULAR, s);
    }
    if (!shadow) useTex(0);
    glPopMatrix();
}
bool headAt(const void *who, V3 &p, V3 &fwd, V3 &up) {
    std::map<const void *, Drawn>::const_iterator i = drawn.find(who);
    if (i == drawn.end()) return false;
    const World &w = i->second.w;
    Quat q = w.q[B_HEAD] * inv(bodies[0].br[B_HEAD]);
    fwd = norm(turn(q, V3(0, 0, 1)));
    up = norm(turn(q, V3(0, 1, 0)));
    p = w.p[B_HEAD] + up * .085f + fwd * .015f;
    return true;
}
bool handAt(const void *who, bool left, V3 &p, V3 &fwd, V3 &up) {
    std::map<const void *, Drawn>::const_iterator i = drawn.find(who);
    if (i == drawn.end()) return false;
    const World &w = i->second.w;
    int h = left ? B_LHAND : B_RHAND;
    fwd = norm(w.p[h + 1] - w.p[h]);
    p = mix(w.p[h], w.p[h + 1], .75f);
    V3 across = norm(turn(w.q[h] * inv(bodies[0].br[h]), V3(left ? -1.f : 1.f, -1, 0)));  // the way the palm looks
    up = norm(cross(fwd, across));
    if (left) up = up * -1;
    return true;
}

// ---------- the cast ----------
bool havePeople() { return !bodies.empty(); }
int peopleCount() { return (int)bodies.size(); }
int firstWoman() { return women; }
void initPeople() {
    if (!bodies.empty() || !readMotions()) return;
    struct Cast {
        const char *file;
        bool dye;
        V3 to;
    };
    // The first is the player. Dyed ones wear the same clothes in another colour.
    static const Cast MEN[] = {{"player", false, V3()}, {"m1", false, V3()}, {"m2", false, V3()}, {"m3", false, V3()}, {"m4", false, V3()},
                               {"m5", false, V3()},     {"m6", false, V3()}, {"m7", false, V3()}, {"m8", false, V3()}, {"m9", false, V3()},
                               {"m10", false, V3()},    {"m6", true, V3(.72f, .86f, 1.02f)},      {"m3", true, V3(1.05f, 1.0f, .84f)}};
    static const Cast WOMEN[] = {{"f1", false, V3()}, {"f2", false, V3()}, {"f3", false, V3()}, {"f4", false, V3()}, {"f5", false, V3()},
                                 {"f2", true, V3(1.45f, .42f, .55f)}, {"f2", true, V3(.40f, 1.05f, 1.10f)}, {"f3", true, V3(1.6f, 1.0f, 1.9f)}};
    for (const Cast &c : MEN)
        if (!readBody(c.file, c.dye ? &c.to : 0) && bodies.empty()) return;  // no player, no people
    women = (int)bodies.size();
    for (const Cast &c : WOMEN) readBody(c.file, c.dye ? &c.to : 0);
    for (int c = 0; c < CLIPS; c++) {  // line the steps up, so that walking can melt into running
        float far = -9;
        clips[c].first = 0;
        if (clips[c].speed < .1f) continue;
        for (int i = 0; i < clips[c].n; i++) {
            Pose p;
            World w;
            sample(clips[c], (float)i / clips[c].n, p);
            refresh(bodies[0], p, w);
            float z = w.p[B_LFOOT].z - w.p[B_PELVIS].z;
            if (z > far) {
                far = z;
                clips[c].first = (float)i / clips[c].n;
            }
        }
    }
}
