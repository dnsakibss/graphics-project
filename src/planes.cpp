#include "planes.h"
#include "gfx.h"
#include "render.h"

const PlaneSpec PLANE_SPECS[P_KINDS] = {
    {"Boeing 787-8 Dreamliner", 56.72f, 60.12f, 16.92f, 5.77f, 5.94f, 1.80f, 5.90f, 28.68f, 9.80f, 9.91f, 1.98f, 5.6f, 15.4f, 14.6f, 7.1f, 2.1f, 35.5f, 2.75f, 3.9f, 44.0f, 8.1f, 2.6f, 19.80f,
     {6.30f, 15.32f, 32.39f, 43.56f, 0}, 4, 18, 95},
    {"Boeing 787-9 Dreamliner", 62.81f, 60.12f, 17.02f, 5.77f, 5.94f, 1.80f, 5.90f, 31.73f, 9.80f, 9.91f, 1.98f, 5.6f, 18.4f, 14.6f, 7.1f, 2.1f, 35.5f, 2.75f, 3.9f, 50.1f, 8.1f, 2.6f, 19.80f,
     {6.30f, 18.36f, 35.43f, 49.66f, 0}, 4, 18, 95},
    {"Boeing 777-300ER", 73.86f, 64.80f, 18.50f, 6.20f, 6.20f, 2.25f, 5.89f, 37.11f, 10.97f, 9.61f, 2.12f, 7.0f, 22.8f, 16.6f, 8.6f, 2.3f, 35.0f, 3.10f, 3.0f, 59.3f, 9.8f, 3.0f, 21.53f,
     {6.45f, 17.2f, 28.4f, 43.9f, 59.2f}, 6, 22, 98},
    {"Boeing 737-800", 39.50f, 35.79f, 12.50f, 3.76f, 4.01f, 1.25f, 4.01f, 19.61f, 5.72f, 4.83f, 1.05f, 3.9f, 11.5f, 8.6f, 4.7f, 1.5f, 28.0f, 1.80f, 2.1f, 31.0f, 6.4f, 1.9f, 14.35f,
     {4.7f, 31.2f, 0, 0, 0}, 2, 24, 85}};

// ---------- colours ----------
// Schemes in the spirit of the airlines that fly here, without anybody's logo.
struct Livery {
    V3 body, belly, a, b, fin, engine;
    const char *title, *mark;
};
static const Livery PAINT[LIVERIES] = {
    {V3(.96f, .96f, .95f), V3(.96f, .96f, .95f), V3(.00f, .30f, .16f), V3(.80f, .06f, .09f), V3(.00f, .30f, .16f), V3(.95f, .95f, .94f), "BANGLADESH", "S2-PCA"},
    {V3(.96f, .96f, .96f), V3(.80f, .82f, .84f), V3(.04f, .15f, .42f), V3(.84f, .10f, .12f), V3(.04f, .15f, .42f), V3(.04f, .15f, .42f), "PADMA", "S2-PCB"},
    {V3(.93f, .90f, .84f), V3(.80f, .77f, .72f), V3(.36f, .10f, .16f), V3(.66f, .50f, .24f), V3(.36f, .10f, .16f), V3(.88f, .85f, .79f), "GULF STAR", "A9-GSC"},
    {V3(.97f, .97f, .97f), V3(.72f, .75f, .78f), V3(.02f, .42f, .48f), V3(.95f, .62f, .10f), V3(.02f, .42f, .48f), V3(.97f, .97f, .97f), "BENGAL AIR", "S2-PCD"}};

// ---------- the fuselage ----------
struct Ring {
    float top, low, half;
};
// Outlines of the noses, measured on photographs: distance from the tip in body heights, then the upper and
// the lower line in body heights and half the width in half body widths.
static const int NOSE = 11;
static const float NOSES[3][NOSE][4] = {
    {{0, .285f, .285f, 0}, {.05f, .375f, .175f, .27f}, {.11f, .435f, .125f, .41f}, {.22f, .550f, .090f, .585f}, {.34f, .645f, .064f, .70f}, {.47f, .738f, .042f, .795f},
     {.67f, .832f, .020f, .890f}, {1.0f, .925f, .005f, .966f}, {1.35f, .972f, 0, .992f}, {1.7f, .995f, 0, 1}, {2.0f, 1, 0, 1}},
    {{0, .330f, .330f, 0}, {.05f, .415f, .215f, .26f}, {.11f, .468f, .160f, .395f}, {.22f, .545f, .100f, .56f}, {.32f, .625f, .070f, .675f}, {.44f, .748f, .046f, .785f},
     {.60f, .855f, .024f, .880f}, {.85f, .940f, .006f, .955f}, {1.15f, .982f, 0, .990f}, {1.45f, .998f, 0, 1}, {1.7f, 1, 0, 1}},
    {{0, .350f, .350f, 0}, {.05f, .425f, .240f, .27f}, {.11f, .475f, .180f, .40f}, {.22f, .545f, .115f, .56f}, {.33f, .620f, .078f, .68f}, {.45f, .765f, .050f, .785f},
     {.62f, .878f, .026f, .885f}, {.85f, .950f, .008f, .955f}, {1.10f, .985f, 0, .990f}, {1.35f, .998f, 0, 1}, {1.5f, 1, 0, 1}}};
static bool dreamliner(const PlaneSpec &p) { return p.blades == 18; }
static const float (*noseOf(const PlaneSpec &p))[4] { return NOSES[dreamliner(p) ? 0 : p.wheels > 2 ? 1 : 2]; }
static float noseEnd(const PlaneSpec &p) { return noseOf(p)[NOSE - 1][0] * p.bodyH; }
static float noseLine(const float (*q)[4], float x, int k) {  // a smooth line through the points, over the root of the distance, so that the tip is round
    int i = 0;
    while (i < NOSE - 2 && x > q[i + 1][0]) i++;
    auto at = [&](int j) { return std::sqrt(q[j][0]); };
    auto slope = [&](int j) {
        if (j == 0) return (q[1][k] - q[0][k]) / (at(1) - at(0));
        if (j == NOSE - 1) return 0.f;
        float a = (q[j][k] - q[j - 1][k]) / (at(j) - at(j - 1)), b = (q[j + 1][k] - q[j][k]) / (at(j + 1) - at(j));
        return a * b <= 0 ? 0.f : 2 * a * b / (a + b);
    };
    float w = at(i + 1) - at(i), t = clampf((std::sqrt(std::max(0.f, x)) - at(i)) / w, 0, 1), u = t * t, v = u * t;
    return q[i][k] * (2 * v - 3 * u + 1) + slope(i) * w * (v - 2 * u + t) + q[i + 1][k] * (3 * u - 2 * v) + slope(i + 1) * w * (v - u);
}
static Ring ringAt(const PlaneSpec &p, float s) {
    float tail = p.length * .305f, end = p.length - .3f, H = p.bodyH, W = p.bodyW / 2;
    Ring r = {H, 0, W};
    if (s < noseEnd(p)) {
        const float (*q)[4] = noseOf(p);
        r.top = H * noseLine(q, s / H, 1);
        r.low = H * noseLine(q, s / H, 2);
        r.half = W * noseLine(q, s / H, 3);
    } else if (s > end - tail) {
        float t = clampf((s - end + tail) / tail, 0, 1);
        r.top = H * (1 - .10f * t * t);
        r.low = H * .72f * (1.35f * t * t - .35f * t * t * t);
        r.half = W * (1 - .93f * std::pow(t, 1.75f));
    }
    // the fairing around the root of the wing
    float a = p.wing + .2f, b = p.wing + p.root + 5.5f, k = clampf(std::min(s - a, b - s) / 6, 0, 1);
    k = k * k * (3 - 2 * k);
    r.low -= .70f * k * H / 6;
    return r;
}
static V3 skin(const PlaneSpec &p, float s, float a, float out = 0) {  // a: 0 on top, growing towards the left
    Ring r = ringAt(p, s);
    float c = (r.top + r.low) / 2, h = (r.top - r.low) / 2 + out, w = r.half + out, sa = std::sin(a), ca = std::cos(a);
    if (ca < -.15f && r.low < -.01f) w += -r.low * 1.05f * std::min(1.f, (-ca - .15f) * 2);
    return V3(w * sa, p.belly + c + h * ca, -s);
}
static V3 skinNormal(const PlaneSpec &p, float s, float a) {
    float e = s < 1 ? .02f : .15f;
    V3 u = skin(p, s + e, a) - skin(p, std::max(0.f, s - e), a), v = skin(p, s, a + .03f) - skin(p, s, a - .03f), n = norm(cross(u, v));
    Ring r = ringAt(p, s);
    V3 c = skin(p, s, a) - V3(0, p.belly + (r.top + r.low) / 2, -s);
    return dot(n, c) < 0 ? n * -1 : n;
}
static void sv(const PlaneSpec &p, float s, float a, float out) {
    V3 n = s < .05f ? V3(0, 0, 1) : skinNormal(p, s, a), v = skin(p, s, a, out);
    glNormal3f(n.x, n.y, n.z);
    glVertex3f(v.x, v.y, v.z);
}
static void patch(const PlaneSpec &p, float s0, float s1, float a0, float a1, float out, int ns = 1, int na = 1) {
    for (int i = 0; i < ns; i++)
        for (int j = 0; j < na; j++) {
            float x0 = mix(s0, s1, (float)i / ns), x1 = mix(s0, s1, (i + 1.f) / ns), b0 = mix(a0, a1, (float)j / na), b1 = mix(a0, a1, (j + 1.f) / na);
            sv(p, x0, b0, out);
            sv(p, x1, b0, out);
            sv(p, x1, b1, out);
            sv(p, x0, b1, out);
        }
}
// The angle at which the side of the body has this height above its lowest line.
static float angleAt(const PlaneSpec &p, float s, float y) {
    Ring r = ringAt(p, s);
    return std::acos(clampf((y - (r.top + r.low) / 2) / ((r.top - r.low) / 2), -1, 1));
}
// The painted rear: its edge leans back towards the belly in a curve, and other colours can run along it.
static void rearPaint(const PlaneSpec &p, float at, float wide, V3 c, bool fine) {
    int na = fine ? 40 : 12, ns = wide > 0 ? 1 : fine ? 30 : 9;
    float end = p.length - .3f;
    auto edge = [&](float a) {
        float h = .5f - .5f * std::cos(a);  // 0 on top, 1 at the belly
        return at - p.length * .02f + p.length * (.30f * h - .10f * h * h);
    };
    col(c);
    for (int j = 0; j < na; j++) {
        float a = j * 2 * PI / na, b = (j + 1) * 2 * PI / na, e0 = edge(a), e1 = edge(b);
        for (int i = 0; i < ns; i++) {
            float t = (float)i / ns, u = (i + 1.f) / ns, l0 = wide > 0 ? std::min(end, e0 + wide) : end, l1 = wide > 0 ? std::min(end, e1 + wide) : end, out = wide > 0 ? .022f : .012f;
            sv(p, mix(e0, l0, t), a, out);
            sv(p, mix(e0, l0, u), a, out);
            sv(p, mix(e1, l1, u), b, out);
            sv(p, mix(e1, l1, t), b, out);
        }
    }
}
// Letters made of a few strokes, on a grid 4 wide and 6 high.
static const char *strokesOf(char c) {
    switch (c) {
        case '-': return "1333";
        case '0': return "1030,3041,4145,4536,3616,1605,0501,0110";
        case '1': return "2026,2614";
        case '2': return "0516,1636,3645,4544,4400,0040";
        case '3': return "0516,1636,3645,4544,4433,3342,4241,4130,3010,1001,1333";
        case '4': return "0602,0242,3630";
        case '5': return "4606,0603,0333,3342,4241,4130,3000";
        case '6': return "4536,3616,1605,0501,0110,1030,3041,4142,4233,3303";
        case '7': return "0646,4610";
        case '8': return "1636,3645,4544,4433,3342,4241,4130,3010,1001,0102,0213,1304,0405,0516,1333";
        case '9': return "0110,1030,3041,4145,4536,3616,1605,0504,0413,1343";
        case 'A': return "0026,2640,1232";
        case 'B': return "0006,0636,3645,4544,4433,3342,4241,4130,3000,0333";
        case 'C': return "4536,3616,1605,0501,0110,1030,3041";
        case 'D': return "0006,0626,2644,4442,4220,2000";
        case 'E': return "0006,0646,0333,0040";
        case 'F': return "0006,0646,0333";
        case 'G': return "4536,3616,1605,0501,0110,1030,3041,4143,4323";
        case 'H': return "0006,4046,0343";
        case 'I': return "2026";
        case 'J': return "4641,4130,3010,1001";
        case 'K': return "0006,0246,1440";
        case 'L': return "0600,0040";
        case 'M': return "0006,0623,2346,4640";
        case 'N': return "0006,0640,4046";
        case 'O': return "1030,3041,4145,4536,3616,1605,0501,0110";
        case 'P': return "0006,0636,3645,4544,4433,3303";
        case 'R': return "0006,0636,3645,4544,4433,3303,2340";
        case 'S': return "4536,3616,1605,0504,0413,1333,3342,4241,4130,3010,1001";
        case 'T': return "0646,2620";
        case 'U': return "0601,0110,1030,3041,4146";
        case 'V': return "0620,2046";
        case 'W': return "0610,1024,2430,3046";
        case 'Y': return "0623,4623,2320";
        case 'Z': return "0646,4600,0040";
    }
    return "";
}
static float before(const char *text, int n, float space) {  // where letter n begins: an I is narrower than the others
    float x = 0;
    for (int i = 0; i < n; i++) x += text[i] == 'I' ? space - 2.6f : text[i] == ' ' ? space - 1.4f : space;
    return x - (text[n] == 'I' ? 1.3f : 0);
}
static void title(const PlaneSpec &p, const char *text, float at, float y, float size, V3 c, float bold = .56f) {
    col(c);
    float u = size / 6, L = before(text, (int)std::strlen(text), 5.7f) * u;
    for (int k = -1; k <= 1; k += 2)
        for (size_t i = 0; text[i]; i++) {
            float x0 = k > 0 ? at + before(text, (int)i, 5.7f) * u : at + L - before(text, (int)i, 5.7f) * u, way = k > 0 ? 1.f : -1.f;  // read from the nose on the left, towards it on the right
            const char *q = strokesOf(text[i]);
            while (*q) {
                float ax = (q[0] - '0') * u, ay = (q[1] - '0') * u, bx = (q[2] - '0') * u, by = (q[3] - '0') * u;
                float dx = bx - ax, dy = by - ay, l = std::sqrt(dx * dx + dy * dy), w = u * bold, nx = -dy / l * w, ny = dx / l * w;
                dx *= w / l;
                dy *= w / l;
                float px[4] = {ax - dx + nx, ax - dx - nx, bx + dx - nx, bx + dx + nx}, py[4] = {ay - dy + ny, ay - dy - ny, by + dy - ny, by + dy + ny};
                for (int part = 0; part < 6; part++)  // in pieces, because the body is round
                    for (int e = 0; e < 4; e++) {
                        float t = (part + (e > 1)) / 6.f, s = x0 + way * (e == 0 || e == 3 ? mix(px[0], px[3], t) : mix(px[1], px[2], t)), h = e == 0 || e == 3 ? mix(py[0], py[3], t) : mix(py[1], py[2], t);
                        sv(p, s, k * angleAt(p, s, y + h), .022f);
                    }
                q += q[4] ? 5 : 4;
            }
        }
}
void blockText(const char *text, V3 at, V3 along, V3 up, V3 out, float size) {  // flat letters, at: the middle of the bottom edge
    float u = size / 6, L = (before(text, (int)std::strlen(text), 5.6f) - 1.6f) * u;
    glNormal3f(out.x, out.y, out.z);
    for (size_t i = 0; text[i]; i++) {
        float x0 = before(text, (int)i, 5.6f) * u - L / 2;
        const char *q = strokesOf(text[i]);
        while (*q) {
            float ax = (q[0] - '0') * u, ay = (q[1] - '0') * u, bx = (q[2] - '0') * u, by = (q[3] - '0') * u;
            float dx = bx - ax, dy = by - ay, l = std::sqrt(dx * dx + dy * dy), w = u * .46f, nx = -dy / l * w, ny = dx / l * w;
            dx *= w / l;
            dy *= w / l;
            float px[4] = {ax - dx + nx, ax - dx - nx, bx + dx - nx, bx + dx + nx}, py[4] = {ay - dy + ny, ay - dy - ny, by + dy - ny, by + dy + ny};
            for (int e = 0; e < 4; e++) {
                V3 v = at + along * (x0 + px[e]) + up * py[e];
                glVertex3f(v.x, v.y, v.z);
            }
            q += q[4] ? 5 : 4;
        }
    }
}

// ---------- wings ----------
struct Section {
    V3 lead;  // front edge
    float chord, thick;
    V3 up;    // which way its upper side looks
};
static void wingSkin(const std::vector<Section> &w, V3 upper, V3 lower, int n, bool bare = false) {  // bare: with an unpainted front edge
    auto at = [&](const Section &q, int i) {  // around the section: 0 front, n back on top, 2n front again
        float t = i <= n ? (float)i / n : 2 - (float)i / n, x = t * t * (3 - 2 * t) * .6f + t * .4f;
        float th = q.thick * (2.96f * std::sqrt(x) - 1.26f * x - 3.5f * x * x + 2.84f * x * x * x - 1.04f * x * x * x * x) * .5f;
        return q.lead + V3(0, 0, -x * q.chord) + q.up * ((i <= n ? th * 1.12f : -th * .88f) * q.chord);
    };
    for (size_t k = 0; k + 1 < w.size(); k++)
        for (int i = 0; i < 2 * n; i++) {
            V3 a = at(w[k], i), b = at(w[k + 1], i), c = at(w[k + 1], i + 1), d = at(w[k], i + 1);
            bool front = bare && (i == 0 || i == 2 * n - 1);
            if (bare) material(front ? MAT_CHROME : MAT_CLEANPAINT);
            col(front ? V3(.80f, .81f, .83f) : i >= n ? lower : bare && i >= n * .22f && i < n * .67f ? upper * .82f : upper);
            quadOut(a, b, c, d, mix(w[k].lead, w[k + 1].lead, .5f) + V3(0, 0, -.4f * (w[k].chord + w[k + 1].chord) / 2));
        }
    const Section &e = w.back();  // the end
    for (int i = 0; i < n; i++) quadOut(at(e, i), at(e, i + 1), at(e, 2 * n - i - 1), at(e, 2 * n - i), w[0].lead);
}
static float wingLead(const PlaneSpec &p, float y) { return p.wing + y * std::tan(p.sweep * PI / 180); }
static float wingChord(const PlaneSpec &p, float y) {
    float semi = p.span / 2, k = semi * .33f, end = semi * .90f;
    if (y < k) return mix(p.root, p.kink, y / k);
    if (y < end) return mix(p.kink, p.tip * 1.12f, (y - k) / (end - k));
    return p.tip * 1.12f;
}
static float wingHeight(const PlaneSpec &p, float y) {
    float t = y / (p.span / 2);
    return p.wingY + p.rise * (.70f * t + .30f * t * t * t);
}
static std::vector<Section> wingOf(const PlaneSpec &p, int side, bool fine) {
    std::vector<Section> w;
    float semi = p.span / 2;
    bool raked = p.wheels > 2;
    static const float AT[] = {0, .10f, .20f, .33f, .46f, .60f, .75f, .90f};
    for (int i = 0; i < 8; i++) {
        if (!fine && (i == 1 || i == 4 || i == 6)) continue;
        float y = semi * AT[i];
        Section s = {V3(side * y, wingHeight(p, y), -wingLead(p, y)), wingChord(p, y), mix(.135f, .095f, AT[i]), V3(0, 1, 0)};
        w.push_back(s);
    }
    if (raked) {  // tips that sweep back further
        static const float R[] = {.94f, .975f, 1}, BACK[] = {1.35f, 2.05f, 2.9f}, CH[] = {.78f, .52f, .16f};
        for (int i = 0; i < 3; i++) {
            float y = semi * R[i], l = wingLead(p, semi * .90f) + (y - semi * .90f) * std::tan(p.sweep * PI / 180) * BACK[i] * .8f;
            Section s = {V3(side * y, wingHeight(p, y) + .15f * i, -l), p.tip * 1.12f * CH[i], .09f, V3(0, 1, 0)};
            w.push_back(s);
        }
    } else {  // and winglets on the small one
        float y = semi * .975f, l = wingLead(p, y);
        Section a = {V3(side * y, wingHeight(p, y) + .08f, -l), p.tip, .09f, V3(-side * .35f, .94f, 0)},
                b = {V3(side * (semi - .22f), wingHeight(p, y) + .95f, -l - .85f), p.tip * .72f, .08f, V3(-side * .95f, .3f, 0)},
                c = {V3(side * semi, wingHeight(p, y) + 2.45f, -l - 1.9f), p.tip * .38f, .08f, V3(-side, .1f, 0)};
        w.push_back(a);
        w.push_back(b);
        w.push_back(c);
    }
    return w;
}

// ---------- engines ----------
static void turned(V3 c, const float (*r)[2], int n, int seg, float zig = 0) {  // a shape turned around the engine's axis: {back, radius}
    for (int i = 0; i + 1 < n; i++)
        for (int j = 0; j < seg; j++)
            for (int k = 0; k < 4; k++) {
                int q = i + (k == 1 || k == 2);
                float a = (j + (k > 1)) * 2 * PI / seg, dz = r[i + 1][0] - r[i][0], dr = r[i + 1][1] - r[i][1], l = std::sqrt(dz * dz + dr * dr) + 1e-6f;
                float back = r[q][0];
                if (zig > 0 && q == n - 1 && ((j + (k > 1)) & 1)) back -= zig;
                glNormal3f(std::cos(a) * dz / l, std::sin(a) * dz / l, dr / l);
                glVertex3f(c.x + std::cos(a) * r[q][1], c.y + std::sin(a) * r[q][1], c.z - back);
            }
}
static V3 engineAt(const PlaneSpec &p, int side) {  // the middle of the inlet
    float y = p.engine;
    return V3(side * y, p.cowl + (dreamliner(p) ? .74f : p.wheels > 2 ? .92f : .50f), -wingLead(p, y) + p.cowlLen * .80f);
}
static void engine(const PlaneSpec &p, int side, V3 paint, bool fine) {
    V3 c = engineAt(p, side);
    float R = p.cowl, L = p.cowlLen;
    int seg = fine ? 48 : 14;
    material(MAT_CHROME);
    glColor3f(.80f, .81f, .83f);
    const float lip[][2] = {{.55f, R * .80f}, {.12f, R * .83f}, {0, R * .88f}, {.10f, R * .93f}, {.32f, R * .965f}};
    turned(c, lip, 5, seg);
    material(MAT_CLEANPAINT);
    col(paint);
    const float cowl[][2] = {{.32f, R * .965f}, {L * .14f, R * .992f}, {L * .26f, R}, {L * .42f, R * .995f}, {L * .56f, R * .965f}, {L * .69f, R * .915f}, {L * .80f, R * .85f}};
    turned(c, cowl, 7, seg, dreamliner(p) ? .30f : 0);
    if (fine) {  // where the parts of the cowling meet
        glColor3f(.42f, .43f, .45f);
        for (float x : {.24f, .50f}) {
            float r = R * (x < .3f ? 1.f : .981f) + .006f;
            const float seam[][2] = {{L * x, r}, {L * x + .03f, r}};
            turned(c, seam, 2, seg);
        }
        col(paint);
        for (int k = -1; k <= 1; k += 2) {  // the small fins that guide the air over the wing
            float a = PI / 2 + k * .75f, r = R * .99f;
            V3 o(std::cos(a), std::sin(a), 0), q = V3(c.x, c.y, c.z) + o * r, w(-o.y * .02f, o.x * .02f, 0);
            for (int e = -1; e <= 1; e += 2) quadOut(q + V3(0, 0, -L * .20f) + w * (float)e, q + V3(0, 0, -L * .42f) + w * (float)e, q + V3(0, 0, -L * .42f) + o * .34f, q + V3(0, 0, -L * .33f) + o * .34f, q - w * (e * 50.f));
        }
    }
    material(MAT_PLAIN);
    glColor3f(.10f, .10f, .11f);
    const float duct[][2] = {{.55f, R * .80f}, {1.0f, R * .81f}};
    turned(c, duct, 2, seg);
    const float bypass[][2] = {{L * .62f, R * .90f}, {L * .62f, R * .40f}};
    turned(c, bypass, 2, seg);
    material(MAT_CHROME);
    glColor3f(.42f, .40f, .38f);
    const float core[][2] = {{L * .60f, R * .60f}, {L * .82f, R * .55f}, {L * .98f, R * .40f}};
    turned(c, core, 3, seg, dreamliner(p) ? .12f : 0);
    glColor3f(.30f, .28f, .27f);
    const float cone[][2] = {{L * .90f, R * .30f}, {L * 1.16f, .02f}};
    turned(c, cone, 2, seg);
    // the pylon that carries it
    material(MAT_CLEANPAINT);
    col(paint);
    float y = p.engine, top = wingHeight(p, y), lead = -wingLead(p, y);
    V3 a(side * y, c.y + R * .93f, c.z - L * .38f), b(side * y, std::max(top + .12f, c.y + R * .97f), lead + .3f), d(side * y, top - .15f, lead - wingChord(p, y) * .55f), e(side * y, c.y + R * .50f, c.z - L * .92f), w(.17f, 0, 0), in = (a + d) * .5f;
    quadOut(a - w, b - w, d - w, e - w, in + V3(9, 0, 0));
    quadOut(a + w, b + w, d + w, e + w, in - V3(9, 0, 0));
    quadOut(a - w, a + w, b + w, b - w, in - V3(0, 5, 5));
    quadOut(e - w, e + w, d + w, d - w, in + V3(0, 5, 5));
}
static void fanBlades(const PlaneSpec &p) {  // around the axis at the origin
    float R = p.cowl * .80f;
    material(MAT_CHROME);
    for (int i = 0; i < p.blades; i++) {
        float a = i * 2 * PI / p.blades;
        for (int k = 0; k < 3; k++) {
            float r0 = mix(.30f, 1.f, k / 3.f) * R, r1 = mix(.30f, 1.f, (k + 1) / 3.f) * R, t0 = a + k * .06f, t1 = a + (k + 1) * .06f, w = .85f * 2 * PI / p.blades;
            glColor3f(.30f + .05f * k, .31f + .05f * k, .33f + .05f * k);
            glNormal3f(std::sin(t0) * .5f, -std::cos(t0) * .5f, .8f);
            glVertex3f(std::cos(t0) * r0, std::sin(t0) * r0, 0);
            glVertex3f(std::cos(t0 + w) * r0, std::sin(t0 + w) * r0, -.22f);
            glVertex3f(std::cos(t1 + w) * r1, std::sin(t1 + w) * r1, -.22f);
            glVertex3f(std::cos(t1) * r1, std::sin(t1) * r1, 0);
        }
    }
    material(MAT_PLAIN);
    glColor3f(.05f, .05f, .06f);
    const float disc[][2] = {{.25f, .01f}, {.26f, R}};
    turned(V3(), disc, 2, 24);
    glColor3f(.13f, .13f, .14f);
    const float spin[][2] = {{-.55f, .01f}, {-.35f, R * .17f}, {0, R * .32f}};
    turned(V3(), spin, 3, 18);
    glColor3f(.92f, .92f, .90f);  // the white curl that shows that it turns
    for (int i = 0; i < 6; i++) {
        float a = i * .5f, b = a + .5f, r = R * (.06f + .025f * i), q = R * (.06f + .025f * (i + 1)), za = .56f - .35f * i / 6, zb = .56f - .35f * (i + 1) / 6;
        glNormal3f(0, 0, 1);
        glVertex3f(std::cos(a) * r, std::sin(a) * r, za);
        glVertex3f(std::cos(a) * (r + .07f), std::sin(a) * (r + .07f), za - .02f);
        glVertex3f(std::cos(b) * (q + .07f), std::sin(b) * (q + .07f), zb - .02f);
        glVertex3f(std::cos(b) * q, std::sin(b) * q, zb);
    }
}

// ---------- wheels ----------
static void tyre(V3 c, float r, float w) {
    material(MAT_PLAIN);
    for (int i = 0; i < 16; i++) {
        float a = i * PI / 8, b = a + PI / 8;
        V3 p(0, std::cos(a), std::sin(a)), q(0, std::cos(b), std::sin(b)), x(w / 2, 0, 0);
        glColor3f(.07f, .07f, .075f);
        quadOut(c + p * r - x, c + q * r - x, c + q * r + x, c + p * r + x, c);
        for (int k = -1; k <= 1; k += 2) {
            glNormal3f((float)k, 0, 0);
            glColor3f(.08f, .08f, .085f);
            for (V3 v : {p * (r * .55f), q * (r * .55f), q * r, p * r}) glVertex3f(c.x + x.x * k, c.y + v.y, c.z + v.z);
            glColor3f(.62f, .63f, .65f);
            for (V3 v : {V3(), V3(), q * (r * .55f), p * (r * .55f)}) glVertex3f(c.x + x.x * k * .9f, c.y + v.y, c.z + v.z);
        }
    }
}
static void strut(V3 a, V3 b, float r) {
    V3 f = norm(b - a), l = norm(cross(f, std::fabs(f.y) > .8f ? V3(1, 0, 0) : V3(0, 1, 0))), u = cross(l, f);
    for (int i = 0; i < 8; i++) {
        float t = i * PI / 4, q = t + PI / 4;
        V3 p = l * std::cos(t) + u * std::sin(t), n = l * std::cos(q) + u * std::sin(q);
        quadOut(a + p * r, b + p * r, b + n * r, a + n * r, (a + b) * .5f);
    }
}
static void landingGear(const PlaneSpec &p) {
    bool big = p.wheels > 2;
    float r = big ? .52f : .36f, m = big ? (p.wheels == 6 ? .67f : .69f) : .56f, w = big ? .46f : .40f;
    material(MAT_CLEANPAINT);
    glColor3f(.80f, .81f, .82f);
    float top = p.belly + .9f;
    strut(V3(0, r, -p.noseGear), V3(0, top, -p.noseGear + .3f), big ? .15f : .09f);
    strut(V3(0, r + .5f, -p.noseGear), V3(0, top, -p.noseGear - 1.6f), .06f);
    strut(V3(-.35f, r, -p.noseGear), V3(.35f, r, -p.noseGear), .07f);
    for (int k = -1; k <= 1; k += 2) {
        glColor3f(.90f, .90f, .90f);
        quadOut(V3(k * .42f, p.belly + .25f, -p.noseGear + 1.2f), V3(k * .42f, p.belly + .10f, -p.noseGear - .5f), V3(k * .50f, p.belly - .48f, -p.noseGear - .4f), V3(k * .50f, p.belly - .42f, -p.noseGear + 1.0f), V3(0, p.belly, -p.noseGear));
        tyre(V3(k * (big ? .40f : .22f), r, -p.noseGear), r, big ? .34f : .20f);
        float x = k * p.track / 2;
        material(MAT_CLEANPAINT);
        glColor3f(.80f, .81f, .82f);
        strut(V3(x, m, -p.mainGear), V3(x, p.wingY + .3f, -p.mainGear + .4f), big ? .23f : .13f);
        strut(V3(x, m + .9f, -p.mainGear), V3(x * .55f, p.wingY + .1f, -p.mainGear + .2f), big ? .11f : .07f);
        glColor3f(.90f, .90f, .90f);
        V3 o(x + k * .55f, 0, -p.mainGear);
        quadOut(o + V3(0, m + 1.1f, .8f), o + V3(0, m + 1.1f, -.9f), o + V3(-k * .1f, p.wingY, -1.1f), o + V3(-k * .1f, p.wingY, 1.0f), V3(0, 2, -p.mainGear));
        int rows = p.wheels / 2;
        for (int i = 0; i < rows; i++) {
            float z = -p.mainGear + (i - (rows - 1) / 2.f) * 1.46f;
            tyre(V3(x - (big ? .68f : .43f), m, z), m, w);
            tyre(V3(x + (big ? .68f : .43f), m, z), m, w);
            material(MAT_CLEANPAINT);
            glColor3f(.70f, .71f, .72f);
            strut(V3(x - .6f, m, z), V3(x + .6f, m, z), .09f);
        }
        if (rows > 1) strut(V3(x, m, -p.mainGear - 1.46f * (rows - 1) / 2.f), V3(x, m, -p.mainGear + 1.46f * (rows - 1) / 2.f), .16f);
    }
}

// ---------- the whole aeroplane ----------
static void roundPane(const PlaneSpec &p, int side, float s, float wide, float y0, float y1, float out) {  // with its corners cut
    float w = wide / 2, c = wide * .30f, X[4] = {s - w, s - w + c, s + w - c, s + w};
    for (int i = 0; i < 3; i++) {
        float d0 = i == 0 ? c : 0, d1 = i == 2 ? c : 0;
        sv(p, X[i], side * angleAt(p, X[i], y0 + d0), out);
        sv(p, X[i + 1], side * angleAt(p, X[i + 1], y0 + d1), out);
        sv(p, X[i + 1], side * angleAt(p, X[i + 1], y1 - d1), out);
        sv(p, X[i], side * angleAt(p, X[i], y1 - d0), out);
    }
}
static void body(const PlaneSpec &p, const Livery &c, bool fine) {
    int ns = fine ? 78 : 22, na = fine ? 56 : 14;
    float end = p.length - .3f, nose = noseEnd(p);
    material(MAT_CLEANPAINT);
    std::vector<float> S;
    for (int i = 0; i <= ns; i++) {  // closer together at the nose
        float t = (float)i / ns;
        S.push_back(t < .35f ? nose * (t / .35f) * (t / .35f) : mix(nose, end, (t - .35f) / .65f));
    }
    for (int i = 0; i < ns; i++)
        for (int j = 0; j < na; j++) {
            float a = j * 2 * PI / na, b = (j + 1) * 2 * PI / na, m = (a + b) / 2;
            col(std::cos(m) < -.72f ? c.belly : c.body);
            patch(p, S[i], S[i + 1], a, b, 0);
        }
    material(MAT_CHROME);
    glColor3f(.55f, .55f, .56f);
    Ring e = ringAt(p, end);
    float ey = p.belly + (e.top + e.low) / 2;
    for (int j = 0; j < 10; j++) {  // the exhaust of the small engine in the tail
        float a = j * PI / 5, b = a + PI / 5, h = (e.top - e.low) / 2;
        glNormal3f(0, 0, -1);
        for (V3 v : {V3(0, ey, -p.length), V3(0, ey, -p.length), V3(std::sin(b) * e.half, ey + std::cos(b) * h, -end), V3(std::sin(a) * e.half, ey + std::cos(a) * h, -end)}) glVertex3f(v.x, v.y, v.z);
    }
    material(MAT_CLEANPAINT);
    float H = p.bodyH, rear = p.length * .735f;
    rearPaint(p, rear, 0, c.a, fine);
    rearPaint(p, rear - p.length * .012f, p.length * .020f, c.b, fine);
    if (!fine) {  // windows are one dark line from far away
        material(MAT_GLASS);
        glColor3f(.16f, .19f, .23f);
        for (int k = -1; k <= 1; k += 2) patch(p, nose, p.length * .86f, k * angleAt(p, p.length / 2, H * .60f), k * angleAt(p, p.length / 2, H * .555f), .015f, 3);
        patch(p, H * .26f, H * .42f, -1.15f, 1.15f, .015f, 1, 6);
        return;
    }
    // cabin windows and doors
    bool dream = dreamliner(p);
    float pitch = dream ? .56f : .53f, wide = dream ? .28f : .23f, high = dream ? .47f : .36f, sill = H * (p.wheels > 2 ? .555f : .60f), floor = H * (p.wheels > 2 ? .36f : .42f);
    for (int k = -1; k <= 1; k += 2) {
        for (float s = p.door[0] + 1.3f; s < p.length * .855f; s += pitch) {
            bool gap = false;
            for (float d : p.door) gap = gap || (d > 0 && std::fabs(s - d) < .95f);
            if (gap) continue;
            material(MAT_CLEANPAINT);
            glColor3f(.62f, .64f, .67f);
            roundPane(p, k, s, wide + .07f, sill - .035f, sill + high + .035f, .028f);
            material(MAT_GLASS);
            glColor3f(.07f, .09f, .12f);
            roundPane(p, k, s, wide, sill, sill + high, .034f);
        }
        material(MAT_CLEANPAINT);
        for (float d : p.door) {
            if (d <= 0) continue;
            float w = p.wheels > 2 ? .54f : .43f, a = angleAt(p, d, floor), b = angleAt(p, d, floor + 1.95f);
            glColor3f(.45f, .47f, .50f);
            for (int q = -1; q <= 1; q += 2) patch(p, d + q * w - .025f, d + q * w + .025f, k * a, k * b, .028f, 1, 5);
            patch(p, d - w, d + w, k * a, k * (a - .018f), .028f);
            patch(p, d - w, d + w, k * b, k * (b + .018f), .028f);
            glColor3f(.10f, .12f, .15f);
            float g = angleAt(p, d, floor + 1.25f), h = angleAt(p, d, floor + 1.6f);
            patch(p, d - .13f, d + .13f, k * g, k * h, .032f);
        }
        // cargo doors, on the right only
        if (k < 0 && p.wheels > 2)
            for (float d : {p.length * .235f, p.length * .72f}) {
                float a = angleAt(p, d, H * .08f), b = angleAt(p, d, H * .33f);
                glColor3f(.62f, .64f, .66f);
                for (int q = -1; q <= 1; q += 2) patch(p, d + q * 1.35f - .02f, d + q * 1.35f + .02f, k * a, k * b, .016f, 1, 5);
                patch(p, d - 1.35f, d + 1.35f, k * b, k * (b + .014f), .016f);
            }
    }
    // the windscreen: {distance from the tip, height} of the corners in body heights, lower front, upper front, upper back, lower back;
    // a height of 2 stands for the middle of the nose
    static const float PANES[3][3][4][2] = {
        {{{.268f, 2}, {.450f, 2}, {.505f, .700f}, {.330f, .548f}}, {{.350f, .546f}, {.525f, .698f}, {.655f, .668f}, {.590f, .556f}}, {{0, 0}, {0, 0}, {0, 0}, {0, 0}}},
        {{{.300f, 2}, {.428f, 2}, {.450f, .715f}, {.335f, .590f}}, {{.350f, .588f}, {.466f, .714f}, {.550f, .708f}, {.480f, .584f}}, {{.497f, .584f}, {.567f, .706f}, {.660f, .690f}, {.640f, .590f}}},
        {{{.315f, 2}, {.440f, 2}, {.465f, .735f}, {.350f, .600f}}, {{.367f, .598f}, {.483f, .734f}, {.580f, .726f}, {.510f, .594f}}, {{.530f, .594f}, {.600f, .724f}, {.700f, .706f}, {.690f, .600f}}}};
    for (int lap = 0; lap < 2; lap++) {  // a frame, and the glass on it
        material(lap ? MAT_GLASS : MAT_CLEANPAINT);
        if (lap) glColor3f(.03f, .04f, .055f);
        else glColor3f(.33f, .34f, .36f);
        for (int k = -1; k <= 1; k += 2)
            for (const auto &q : PANES[dream ? 0 : p.wheels > 2 ? 1 : 2]) {
                if (q[1][0] <= 0) continue;
                float S[4], A[4], ms = 0, ma = 0;
                for (int e = 0; e < 4; e++) {
                    S[e] = q[e][0] * H;
                    A[e] = q[e][1] > 1 ? .035f : angleAt(p, S[e], q[e][1] * H);
                    ms += S[e] / 4;
                    ma += A[e] / 4;
                }
                if (!lap)
                    for (int e = 0; e < 4; e++) {
                        S[e] += S[e] > ms ? .055f : -.055f;
                        A[e] = std::max(.004f, A[e] + (A[e] > ma ? .035f : -.035f));
                    }
                const int N = 8, M = 5;
                for (int i = 0; i < N; i++)
                    for (int j = 0; j < M; j++)
                        for (int e = 0; e < 4; e++) {
                            float u = (i + (e == 1 || e == 2)) / (float)N, v = (j + (e > 1)) / (float)M;
                            sv(p, mix(mix(S[0], S[3], u), mix(S[1], S[2], u), v), k * mix(mix(A[0], A[3], u), mix(A[1], A[2], u), v), lap ? .034f : .024f);
                        }
            }
    }
    material(MAT_CLEANPAINT);
    glColor3f(.60f, .61f, .63f);  // where the parts of the body meet, and the edge of the cap over the radar
    patch(p, H * .245f, H * .245f + .025f, .60f, 2 * PI - .60f, .010f, 1, 36);
    patch(p, H * .245f, H * .245f + .025f, -.60f, .60f, .010f, 1, 8);
    for (float t : {.165f, .31f, .585f, .70f}) patch(p, p.length * t, p.length * t + .025f, 0, 2 * PI, .007f, 1, 40);
    auto blade = [&](float s, float side, float len, float high) {  // an aerial
        V3 a = skin(p, s, side), n = V3(0, side > 1 ? -1.f : 1.f, 0);
        for (int k = -1; k <= 1; k += 2) quadOut(a + V3(k * .05f, -n.y * .05f, 0), a + V3(k * .05f, -n.y * .05f, -len), a + n * high + V3(0, 0, -len * 1.15f), a + n * high + V3(0, 0, -len * .6f), a - V3(k * 9.f, 0, 0));
    };
    glColor3f(.93f, .93f, .93f);
    blade(p.length * .17f, 0, .75f, .55f);
    blade(p.length * .60f, 0, .75f, .55f);
    blade(p.length * .22f, PI, .60f, .42f);
    blade(p.length * .64f, PI, .60f, .42f);
    if (p.wheels > 2)  // the flat dome of the satellite aerial
        for (int i = 0; i < 12; i++)
            for (int j = 0; j < 8; j++) {
                V3 v[4], m = skin(p, p.length * .52f, 0);
                for (int e = 0; e < 4; e++) {
                    float t = (i + (e == 1 || e == 2)) / 12.f * PI, a = (j + (e > 1)) / 8.f * PI;
                    v[e] = m + V3(std::cos(a) * std::sin(t) * .85f, std::sin(a) * std::sin(t) * .36f - .06f, std::cos(t) * 1.9f);
                }
                quadOut(v[0], v[1], v[2], v[3], m);
            }
    title(p, c.title, p.door[0] + 2.0f, H * .725f, H * .185f, c.a);
    title(p, dream ? "787" : p.wheels > 2 ? "777-300ER" : "737-800", p.door[0] - 2.1f, H * .17f, H * .07f, c.a, .50f);
    title(p, c.mark, p.length * .655f, H * .725f, H * .075f, c.a, .50f);
}
static void tail(const PlaneSpec &p, const Livery &c, bool fine) {
    int n = fine ? 8 : 4;
    float base = p.belly + p.bodyH * .90f, high = p.height - base, sweep = std::tan(40 * PI / 180);
    auto lead = [&](float h) { return p.fin + h * sweep + (h < 1.4f ? (1.4f - h) * (1.4f - h) * -1.3f : 0); };
    auto chord = [&](float h) { return mix(p.finRoot, p.finTip, h / high) + (h < 1.4f ? (1.4f - h) * (1.4f - h) * 1.3f : 0); };
    const float LV[] = {0, .45f, .9f, 1.4f, high * .4f, high * .6f, high * .8f, high * .97f, high};
    std::vector<Section> f;
    for (int i = 0; i < 9; i++) {
        if (!fine && (i == 1 || i == 2 || i == 5)) continue;
        Section s = {V3(0, base + LV[i] - (i ? 0 : .5f), -lead(LV[i])), chord(LV[i]) * (i == 8 ? .9f : 1), i == 8 ? .05f : .10f, V3(1, 0, 0)};
        f.push_back(s);
    }
    material(MAT_CLEANPAINT);
    wingSkin(f, c.fin, c.fin, fine ? 14 : n);
    if (&c == &PAINT[0] || fine) {  // bands across the tail
        auto swoosh = [&](float f0, float f1, float g0, float g1, V3 paint) {  // parts of the chord at the bottom and at the top
            col(paint);
            for (int k = -1; k <= 1; k += 2)
                for (int i = 0; i < 28; i++)
                    for (int j = 0; j < 8; j++) {
                        glNormal3f((float)k, 0, 0);
                        for (int e = 0; e < 4; e++) {
                            int g = i / 4 + (i % 4 == 3 && (e == 1 || e == 2)), r = (i + (e == 1 || e == 2)) % 4;  // between two sections of the fin everything runs straight
                            float lo = LV[g], hi = LV[g + 1], w = r / 4.f, h = mix(lo, hi, w), t = h / (high * .985f), q = t * t, u = (j + (e > 1)) / 8.f, x = clampf(mix(mix(f0, g0, q), mix(f1, g1, q), u), .012f, .985f);
                            float c = mix(chord(lo), chord(hi), w), l = mix(lead(lo), lead(hi), w), th = .10f * (2.96f * std::sqrt(x) - 1.26f * x - 3.5f * x * x + 2.84f * x * x * x - 1.04f * x * x * x * x) * .5f * 1.12f * c + .03f;
                            glVertex3f(k * th, base + h, -l - x * c);
                        }
                    }
        };
        if (&c == &PAINT[0]) {
            swoosh(.10f, .34f, .95f, 1.5f, c.b);
            swoosh(.42f, .50f, 1.65f, 1.8f, V3(.95f, .95f, .95f));
        } else {
            swoosh(-.2f, .12f, .70f, 1.2f, c.b);
            swoosh(.22f, .30f, 1.3f, 1.4f, V3(.95f, .95f, .95f));
        }
    }
    material(MAT_CLEANPAINT);
    for (int k = -1; k <= 1; k += 2) {
        std::vector<Section> s;
        float semi = p.tailSpan / 2, root = p.finRoot * .80f, y = p.belly + p.bodyH * .74f, at = p.length - .3f - p.finRoot * 1.18f;
        for (float t : {0.f, .5f, .93f, 1.f}) {
            Section q = {V3(k * semi * t, y + semi * t * .11f, -(at + semi * t * std::tan(38 * PI / 180) + (t > .95f ? .35f : 0))), mix(root, root * .32f, t) * (t > .95f ? .75f : 1), .09f, V3(0, 1, 0)};
            s.push_back(q);
        }
        wingSkin(s, V3(.74f, .76f, .78f), V3(.68f, .70f, .72f), fine ? 10 : 4, true);
    }
}
static void flapsOut(const PlaneSpec &p, float drop) {  // hanging behind the wing for the landing
    material(MAT_CLEANPAINT);
    glColor3f(.74f, .75f, .76f);
    float semi = p.span / 2;
    for (int k = -1; k <= 1; k += 2)
        for (int i = 0; i < 2; i++) {
            float y0 = semi * (i ? .36f : .115f), y1 = semi * (i ? .72f : .32f);
            V3 q[4];
            for (int e = 0; e < 4; e++) {
                float y = e & 1 ? y1 : y0, c = wingChord(p, y), out = e & 2 ? 1.f : 0.f, w = c * .20f;
                q[e] = V3(k * y, wingHeight(p, y) - .10f - drop * (.15f + out * .62f) * w * 1.1f, -(wingLead(p, y) + c * .93f + drop * .25f * w + out * w * (1 - drop * .22f)));
            }
            quadOut(q[0], q[1], q[3], q[2], (q[0] + q[3]) * .5f - V3(0, 1, 0));
            quadOut(q[0], q[1], q[3], q[2], (q[0] + q[3]) * .5f + V3(0, 1, 0));
        }
}
static void whole(const PlaneSpec &p, const Livery &c, bool fine) {
    glBegin(GL_QUADS);
    body(p, c, fine);
    material(MAT_CLEANPAINT);
    for (int k = -1; k <= 1; k += 2) {
        std::vector<Section> w = wingOf(p, k, fine);
        wingSkin(w, V3(.60f, .62f, .64f), V3(.55f, .57f, .59f), fine ? 12 : 4, true);
    }
    tail(p, c, fine);
    for (int k = -1; k <= 1; k += 2) {
        engine(p, k, c.engine, fine);
        if (!fine) continue;
        material(MAT_CLEANPAINT);  // the fairings of the flap tracks
        glColor3f(.76f, .77f, .78f);
        for (float t : {.24f, .42f, .55f, .68f}) {
            float y = p.span / 2 * t, l = wingChord(p, y);
            V3 a(k * y, wingHeight(p, y) - .28f, -wingLead(p, y) - l * .62f), b(k * y, wingHeight(p, y) - .55f, -wingLead(p, y) - l * .90f), d(k * y, wingHeight(p, y) - .22f, -wingLead(p, y) - l * 1.16f);
            for (int q = 0; q < 2; q++) {
                V3 s = q ? b : a, e = q ? d : b;
                float r0 = q ? .28f : .05f, r1 = q ? .03f : .28f;
                for (int i = 0; i < 6; i++) {
                    float u = i * PI / 3, v = u + PI / 3;
                    quadOut(s + V3(std::cos(u) * r0, std::sin(u) * r0, 0), e + V3(std::cos(u) * r1, std::sin(u) * r1, 0), e + V3(std::cos(v) * r1, std::sin(v) * r1, 0), s + V3(std::cos(v) * r0, std::sin(v) * r0, 0), (s + e) * .5f);
                }
            }
        }
        // lines of the slats, flaps and ailerons
        glColor3f(.42f, .43f, .45f);
        float semi = p.span / 2;
        for (float f : {.075f, .74f}) {
            for (int i = 0; i < 14; i++) {
                float y0 = semi * mix(.11f, .89f, i / 14.f), y1 = semi * mix(.11f, .89f, (i + 1) / 14.f);
                V3 q[2];
                for (int e = 0; e < 2; e++) {
                    float y = e ? y1 : y0, x = f, th = mix(.135f, .095f, y / semi) * (2.96f * std::sqrt(x) - 1.26f * x - 3.5f * x * x + 2.84f * x * x * x - 1.04f * x * x * x * x) * .56f;
                    q[e] = V3(k * y, wingHeight(p, y) + (th * wingChord(p, y)) + .03f, -(wingLead(p, y) + x * wingChord(p, y)));
                }
                V3 w(0, 0, .035f);
                quadOut(q[0] - w, q[1] - w, q[1] + w, q[0] + w, q[0] - V3(0, 5, 0));
            }
        }
    }
    glEnd();
}
static GLuint lists[2][P_KINDS][LIVERIES][2], gearList[2][P_KINDS], fanList[2][P_KINDS];
static std::vector<PlaneLamp> lampsOf[P_KINDS];
void initPlanes() {
    for (int k = 0; k < P_KINDS; k++) {
        const PlaneSpec &p = PLANE_SPECS[k];
        float semi = p.span / 2, y = wingHeight(p, semi) + (p.wheels > 2 ? .3f : .1f), back = -wingLead(p, semi) - 1.2f;
        const PlaneLamp L[] = {{V3(semi - .3f, y, back + .5f), V3(1, .12f, .08f), .9f, 0}, {V3(-semi + .3f, y, back + .5f), V3(.10f, 1, .35f), .9f, 0},
                               {V3(semi - .2f, y, back - .7f), V3(1, 1, 1), 2.4f, 1}, {V3(-semi + .2f, y, back - .7f), V3(1, 1, 1), 2.4f, 1},
                               {V3(0, p.belly + p.bodyH * .85f, -p.length), V3(1, 1, .9f), .9f, 0}, {V3(0, p.belly + p.bodyH + .15f, -p.length * .45f), V3(1, .10f, .06f), 1.8f, 2},
                               {V3(0, p.belly - .3f, -p.length * .47f), V3(1, .10f, .06f), 1.8f, 2}, {V3(p.bodyW * .62f, p.wingY + .3f, -p.wing - 2.2f), V3(1, .97f, .88f), 2.6f, 3},
                               {V3(-p.bodyW * .62f, p.wingY + .3f, -p.wing - 2.2f), V3(1, .97f, .88f), 2.6f, 3}, {V3(0, 1.9f, -p.noseGear + .3f), V3(1, .97f, .88f), 1.6f, 3}};
        lampsOf[k].assign(L, L + 10);
    }
}
const std::vector<PlaneLamp> &planeLamps(int kind) { return lampsOf[kind]; }
V3 planeSeat(int kind) {
    const PlaneSpec &p = PLANE_SPECS[kind];
    return V3(p.bodyW * .09f, p.belly + p.bodyH * .66f, -p.bodyH * .55f);
}
void drawPlane(int kind, int livery, float dist, float gear, float fan, float flaps, bool shadow) {
    const PlaneSpec &p = PLANE_SPECS[kind];
    int m = modern ? 1 : 0, far = dist > 320 || shadow;
    GLuint &l = lists[m][kind][livery][far];
    if (!l) {
        l = glGenLists(1);
        glNewList(l, GL_COMPILE);
        whole(p, PAINT[livery], !far);
        glEndList();
    }
    glCallList(l);
    if (dist > 1500) return;
    if (gear > .02f) {
        GLuint &g = gearList[m][kind];
        if (!g) {
            g = glGenLists(1);
            glNewList(g, GL_COMPILE);
            glBegin(GL_QUADS);
            landingGear(p);
            glEnd();
            glEndList();
        }
        if (gear < .99f) {
            glPushMatrix();
            glTranslatef(0, (1 - gear) * (p.belly + .9f), 0);
            glScalef(1, gear, 1);
            glCallList(g);
            glPopMatrix();
        } else
            glCallList(g);
    }
    if (flaps > .02f) {
        glBegin(GL_QUADS);
        flapsOut(p, flaps);
        glEnd();
    }
    if (dist > 420) return;
    GLuint &f = fanList[m][kind];
    if (!f) {
        f = glGenLists(1);
        glNewList(f, GL_COMPILE);
        glBegin(GL_QUADS);
        fanBlades(p);
        glEnd();
        glEndList();
    }
    for (int k = -1; k <= 1; k += 2) {
        V3 c = engineAt(p, k);
        glPushMatrix();
        glTranslatef(c.x, c.y, c.z - .75f);
        glRotatef(fan * 57.3f, 0, 0, 1);
        glCallList(f);
        glPopMatrix();
    }
}
V3 planeDoor(int kind, int i) {
    const PlaneSpec &p = PLANE_SPECS[kind];
    return skin(p, p.door[i], angleAt(p, p.door[i], p.bodyH * (p.wheels > 2 ? .36f : .42f)));
}
