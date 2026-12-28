#include "render.h"
#include <algorithm>
#include <cstddef>
#include <functional>
#ifndef _WIN32
#include <pthread.h>
#endif
#ifndef __APPLE__
#include <GL/freeglut.h>
#endif
Quality quality = Q_FULL;
bool modern = false;
float screenScale = 1, lineScale = 1;
static std::vector<Inst> insts;
struct Batch {
    int base, nb, nd, thin;  // thin: how many of the nd, or of late, are bars and poles; they come last
    int lateThin;
    float x, z, r;
    std::vector<Inst> late;  // detail that arrived after the batch was made
    GLuint vbo;
    bool stale;
};
static std::vector<Batch> batches;
static bool instDirty = true;
static V3 oldEye;  // of the last frame
static void dropBuffer(GLuint b);
void clearBatches() {
    for (Batch &b : batches)
        if (b.vbo) dropBuffer(b.vbo);
    insts.clear();
    batches.clear();
    instDirty = true;
}
void shiftBatches(float dx, float dz) {
    for (Inst &i : insts) {
        i.x += dx;
        i.z += dz;
    }
    for (Batch &b : batches) {
        b.x += dx;
        b.z += dz;
        for (Inst &i : b.late) {
            i.x += dx;
            i.z += dz;
        }
        b.stale = b.stale || !b.late.empty();
    }
    instDirty = true;
    oldEye = oldEye + V3(dx, 0, dz);
}
int instanceCount() {
    return (int)insts.size();
}
static bool isThin(const Inst &i) {  // a window bar or a drain pipe: at least two sides under 6 cm
    return (i.sx < .06f) + (i.sy < .06f) + (i.sz < .06f) > 1;
}
static int thinLast(std::vector<Inst> &d) {
    std::vector<Inst>::iterator m = std::stable_partition(d.begin(), d.end(), [](const Inst &i) { return !isThin(i); });
    return (int)(d.end() - m);
}
int addBatch(const std::vector<Inst> &b, const std::vector<Inst> &d, float x, float z, float r) {
    std::vector<Inst> s = d;
    int thin = thinLast(s);
    Batch q = {(int)insts.size(), (int)b.size(), (int)s.size(), thin, 0, x, z, r, std::vector<Inst>(), 0, false};
    insts.insert(insts.end(), b.begin(), b.end());
    insts.insert(insts.end(), s.begin(), s.end());
    batches.push_back(q);
    instDirty = true;
    return (int)batches.size() - 1;
}
void setDetail(int i, const std::vector<Inst> &d) {
    batches[i].late = d;
    batches[i].lateThin = thinLast(batches[i].late);
    batches[i].stale = true;
}
#ifdef __APPLE__
static void dropBuffer(GLuint) {}
bool initRenderer() {
    return false;
}
void movingBox(V3, float, V3, float, V3) {}
void gpuTimer(bool) {}
float gpuMs() {
    return 0;
}
void screenSync(bool) {}
int sceneHeight() {
    return 0;
}
void renderModern(const Light &, const View &, float, int, int, float, float, const ScenePasses &, const View *) {}
void useTex(GLuint id) {
    if (id) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, id);
    } else
        glDisable(GL_TEXTURE_2D);
}
void fx(float, bool) {}
void lit(bool, float) {}
GLuint rearPicture() {
    return 0;
}
void pointLight(V3, float, V3, float) {}
#else
#include "shaders.h"
#ifndef APIENTRY
#define APIENTRY
#endif
// ---------- the few GL 3.3 entry points we need, loaded by hand ----------
typedef std::ptrdiff_t GxSize;
#define GX_LIST(X)                                                                                                     \
    X(GLuint, CreateShader, (GLenum))                                                                                  \
    X(void, ShaderSource, (GLuint, GLsizei, const char *const *, const GLint *)) X(void, CompileShader, (GLuint)) X(   \
        void, GetShaderiv, (GLuint, GLenum, GLint *)) X(void, GetShaderInfoLog, (GLuint, GLsizei, GLsizei *, char *))  \
        X(GLuint, CreateProgram, (void)) X(void, AttachShader, (GLuint, GLuint)) X(void, LinkProgram, (GLuint)) X(     \
            void, GetProgramiv, (GLuint, GLenum, GLint *)) X(void, GetProgramInfoLog,                                  \
                                                             (GLuint, GLsizei, GLsizei *, char *))                     \
            X(void, UseProgram, (GLuint)) X(GLint, GetUniformLocation, (GLuint, const char *)) X(                      \
                void, Uniform1i, (GLint, GLint)) X(void, Uniform1f, (GLint, GLfloat))                                  \
                X(void, Uniform2f, (GLint, GLfloat, GLfloat)) X(void, Uniform3f, (GLint, GLfloat, GLfloat, GLfloat))   \
                    X(void, Uniform3fv,                                                                                \
                      (GLint, GLsizei, const GLfloat *)) X(void, Uniform4fv, (GLint, GLsizei, const GLfloat *))        \
                        X(void, UniformMatrix4fv, (GLint, GLsizei, GLboolean, const GLfloat *))                        \
                            X(void, GenBuffers, (GLsizei, GLuint *)) X(void, DeleteBuffers, (GLsizei, const GLuint *)) X(void, BindBuffer, (GLenum, GLuint)) X(          \
                                void,                                                                                  \
                                BufferData,                                                                            \
                                (GLenum, GxSize, const void *, GLenum)) X(void, GenVertexArrays, (GLsizei, GLuint *))  \
                                X(void, BindVertexArray, (GLuint)) X(void, EnableVertexAttribArray, (GLuint)) X(       \
                                    void, VertexAttribPointer,                                                         \
                                    (GLuint, GLint, GLenum, GLboolean, GLsizei,                                        \
                                     const void *)) X(void, VertexAttribDivisor, (GLuint, GLuint))                     \
                                    X(void, GenFramebuffers, (GLsizei, GLuint *)) \
                                        X(void, BindFramebuffer, (GLenum, GLuint))                                     \
                                            X(void, FramebufferTexture2D, (GLenum, GLenum, GLenum, GLuint, GLint))     \
                                                X(GLenum, CheckFramebufferStatus,                                      \
                                                  (GLenum)) X(void, DeleteFramebuffers, (GLsizei, const GLuint *))     \
                                                    X(void, ActiveTexture, (GLenum)) X(void, GenerateMipmap, (GLenum)) \
                                                        X(void, TexImage3D,                                            \
                                                          (GLenum, GLint, GLint, GLsizei, GLsizei, GLsizei,            \
                                                           GLint, GLenum, GLenum, const void *))                       \
                                                            X(void, TexSubImage3D,                                     \
                                                              (GLenum, GLint, GLint, GLint, GLint, GLsizei, GLsizei,   \
                                                               GLsizei, GLenum, GLenum, const void *))                 \
    X(void, DrawElementsInstanced, (GLenum, GLsizei, GLenum, const void *, GLsizei))                                   \
    X(void, GenQueries, (GLsizei, GLuint *)) X(void, BeginQuery, (GLenum, GLuint)) X(void, EndQuery, (GLenum))         \
    X(void, GetQueryObjectuiv, (GLuint, GLenum, GLuint *))
#define X(r, n, a)                \
    typedef r(APIENTRY *Fn##n) a; \
    static Fn##n gx##n;
GX_LIST(X)
#undef X
enum {
    FRAG = 0x8B30,
    VERT = 0x8B31,
    COMPILED = 0x8B81,
    LINKED = 0x8B82,
    ABUF = 0x8892,
    STATIC = 0x88E4,
    FB = 0x8D40,
    COL0 = 0x8CE0,
    DEP = 0x8D00,
    TEX0 = 0x84C0,
    ARR = 0x8C1A,
    D24 = 0x81A6,
    D24S8 = 0x88F0,
    DS_FMT = 0x84F9,
    DS_TYPE = 0x84FA,
    DS_ATT = 0x821A,
    HDR32 = 0x8C3A,  // 11 + 11 + 10 bit floats: half the memory traffic of four 16 bit ones
    TIMER = 0x88BF,
    CMPMODE = 0x884C,
    CMPREF = 0x884E,
    CMPFUNC = 0x884D,
    FBOK = 0x8CD5,
    HALF_ = 0x140B,
    BORDER = 0x812D
};

static void dropBuffer(GLuint b) {
    gxDeleteBuffers(1, &b);
}
struct Prog {
    GLuint id;
    std::vector<std::pair<std::string, GLint> > loc;
    GLint u(const char *n) {
        for (size_t i = 0; i < loc.size(); i++)
            if (loc[i].first == n) return loc[i].second;
        GLint l = gxGetUniformLocation(id, n);
        loc.push_back(std::make_pair(std::string(n), l));
        return l;
    }
};
static Prog pLit, pGround, pInst, pFx, pDepth, pDepthI, pVol, pVolBlur, pDown, pUp, pGrade, pJoin, pShow;
static bool buildOk = true;
static GLuint compile(GLenum type, const std::string &src, const char *name) {
    GLuint s = gxCreateShader(type);
    const char *p = src.c_str();
    gxShaderSource(s, 1, &p, 0);
    gxCompileShader(s);
    GLint ok = 0;
    gxGetShaderiv(s, COMPILED, &ok);
    if (!ok) {
        char log[2000];
        gxGetShaderInfoLog(s, 2000, 0, log);
        std::fprintf(stderr, "Shader %s failed:\n%s\n", name, log);
        buildOk = false;
    }
    return s;
}
static Prog program(const std::string &vs, const std::string &fs, const char *name) {
    Prog p;
    p.id = gxCreateProgram();
    gxAttachShader(p.id, compile(VERT, vs, name));
    gxAttachShader(p.id, compile(FRAG, fs, name));
    gxLinkProgram(p.id);
    GLint ok = 0;
    gxGetProgramiv(p.id, LINKED, &ok);
    if (!ok) {
        char log[2000];
        gxGetProgramInfoLog(p.id, 2000, 0, log);
        std::fprintf(stderr, "Program %s failed:\n%s\n", name, log);
        buildOk = false;
    }
    return p;
}

// ---------- 4x4 matrices, column major ----------
struct M4 {
    float m[16];
};
static M4 mul(const M4 &a, const M4 &b) {
    M4 r;
    for (int c = 0; c < 4; c++)
        for (int i = 0; i < 4; i++) {
            r.m[c * 4 + i] = 0;
            for (int k = 0; k < 4; k++) r.m[c * 4 + i] += a.m[k * 4 + i] * b.m[c * 4 + k];
        }
    return r;
}
static M4 inverse(const M4 &a) {
    double w[4][8];
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) {
            w[i][j] = a.m[j * 4 + i];
            w[i][j + 4] = i == j;
        }
    for (int i = 0; i < 4; i++) {
        int p = i;
        for (int k = i + 1; k < 4; k++)
            if (std::fabs(w[k][i]) > std::fabs(w[p][i])) p = k;
        for (int j = 0; j < 8; j++) std::swap(w[i][j], w[p][j]);
        double d = w[i][i];
        for (int j = 0; j < 8; j++) w[i][j] /= d;
        for (int k = 0; k < 4; k++)
            if (k != i) {
                double f = w[k][i];
                for (int j = 0; j < 8; j++) w[k][j] -= f * w[i][j];
            }
    }
    M4 r;
    for (int i = 0; i < 4; i++)
        for (int j = 0; j < 4; j++) r.m[j * 4 + i] = (float)w[i][j + 4];
    return r;
}
static M4 lookM(V3 e, V3 f, V3 r, V3 u) {
    M4 m = {{r.x, u.x, -f.x, 0, r.y, u.y, -f.y, 0, r.z, u.z, -f.z, 0, -dot(r, e), -dot(u, e), dot(f, e), 1}};
    return m;
}
static M4 perspM(float fovy, float asp, float n, float f) {
    float t = 1 / std::tan(fovy * PI / 360);
    M4 m = {{t / asp, 0, 0, 0, 0, t, 0, 0, 0, 0, (f + n) / (n - f), -1, 0, 0, 2 * f * n / (n - f), 0}};
    return m;
}
static M4 orthoM(float r, float n, float f) {
    M4 m = {{1 / r, 0, 0, 0, 0, 1 / r, 0, 0, 0, 0, -2 / (f - n), 0, 0, 0, -(f + n) / (f - n), 1}};
    return m;
}

// ---------- PBR texture set: albedo + height, normal + roughness + occlusion ----------
static float hsh(int x, int y, int s) {
    unsigned h = (unsigned)x * 374761393u + (unsigned)y * 668265263u + (unsigned)s * 2246822519u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f;
}
static float vns(float x, float y, int per, int s) {
    int xi = (int)std::floor(x), yi = (int)std::floor(y);
    float fx = x - xi, fy = y - yi;
    fx = fx * fx * (3 - 2 * fx);
    fy = fy * fy * (3 - 2 * fy);
    auto h = [&](int a, int b) { return hsh(((a % per) + per) % per, ((b % per) + per) % per, s); };
    return mix(mix(h(xi, yi), h(xi + 1, yi), fx), mix(h(xi, yi + 1), h(xi + 1, yi + 1), fx), fy);
}
static float fb(float u, float v, int per, int s, int oct = 4) {
    float a = .5f, r = 0;
    for (int i = 0; i < oct; i++) {
        r += a * vns(u * per, v * per, per, s + i);
        per *= 2;
        a *= .5f;
    }
    return r / (1 - std::pow(.5f, oct));
}
static GLuint texAlb, texNrm;
const int TS = 1024, LAYERS = 9;
struct Texel {
    V3 c;
    float h, r;
};
static Texel texel(int L, float u, float v, int x, int y, const std::vector<float> &scr) {
    Texel t = {V3(.5f, .5f, .5f), .5f, .8f};
    float n = fb(u, v, 8, 5 + L * 31), fine = hsh(x, y, L + 3);
    if (L == 0) {  // brick: 9 x 28 courses, chipped edges, soot and pale mortar
        const int C = 9, R = 28;
        float by = v * R;
        int row = (int)by;
        float bx = u * C + (row & 1) * .5f;
        int cx = ((int)bx) % C;
        float fx = bx - std::floor(bx), fy = by - row, wob = (fb(u, v, 32, 77, 2) - .5f) * .10f;
        float ex = std::min(fx, 1 - fx) * 3.1f, ey = std::min(fy, 1 - fy), e = std::min(ex, ey) + wob,
              m = smooth(.07f, .15f, e);
        float k = hsh(cx, row, 9), k2 = hsh(cx, row, 10);
        V3 b = mix(V3(.36f, .13f, .085f), V3(.52f, .24f, .15f), k);
        if (k2 > .88f) b = V3(.20f, .10f, .085f);
        b = b * (.75f + .5f * n) * (.92f + .16f * fine);
        float soot = smooth(.55f, .78f, fb(u, v, 5, 91));
        b = mix(b, b * .5f, soot * .6f);
        t.c = mix(V3(.50f, .46f, .40f) * (.8f + .3f * fine), b, m);
        t.h = m * (.65f + .25f * k + .2f * (n - .5f)) + (1 - m) * .18f * fine;
        t.r = mix(.95f, .72f + .15f * n, m);
    } else if (L == 1 || L == 7) {  // concrete and stained plaster with cracks and peeling
        // cracks are short and rare: an even net of them looks like worms once the wall repeats
        float wob = (fb(u, v, 24, 61, 3) - .5f) * .05f, crack = std::fabs(fb(u, v, 4, 140 + L, 2) - .5f + wob),
              where = smooth(.60f, .72f, fb(u, v, 5, 171 + L, 3)), pit = smooth(.88f, .99f, vns(u * 128, v * 128, 128, 7)),
              st = fb(u, v, 4, 150 + L), grain = fb(u, v, 64, 181 + L, 3);
        t.c = V3(.60f, .585f, .56f) * (.80f + .24f * n + .16f * grain) * (.96f + .08f * fine);
        float ck = (1 - smooth(.0008f, .0045f, crack)) * where;
        t.h = .62f + .12f * (n - .5f) + .10f * (grain - .5f) - pit * .08f - ck * .3f;
        t.c = t.c * (1 - .42f * ck - .10f * pit);
        if (L == 7) {
            float peel = smooth(.67f, .70f, st + (grain - .5f) * .06f);
            t.c = mix(t.c * 1.12f, V3(.36f, .27f, .21f) * (.7f + .5f * n), peel);
            t.h -= peel * .22f;
        } else
            t.c = t.c * (.88f + .22f * st);
        t.r = .82f + .12f * fine;
    } else if (L == 2) {  // corrugated steel with rust blooming from the seams
        float w = std::sin(u * 2 * PI * 12), run = vns(u * 40, v * 5, 40, 12),
              ru = smooth(.50f, .68f, fb(u, v, 5, 200, 5) * .72f + run * .30f + (v < .05f || v > .95f ? .16f : 0));
        V3 steel = V3(.60f, .61f, .62f) * (.85f + .25f * n),
           rust = mix(V3(.17f, .055f, .02f), V3(.46f, .19f, .06f), fb(u, v, 24, 210));
        t.c = mix(steel, rust, ru);
        t.h = .5f + .33f * w + ru * .10f * (n - .3f);
        t.r = mix(.42f, .93f, ru);
    } else if (L == 3) {  // asphalt: aggregate, cracks, patches
        float ag = .4f * vns(u * 128, v * 128, 128, 21) + .6f * vns(u * 320, v * 320, 320, 22),
              crack = std::fabs(fb(u, v, 4, 230, 2) - .5f + (fb(u, v, 24, 62, 3) - .5f) * .06f),
              ck = (1 - smooth(.0008f, .004f, crack)) * smooth(.60f, .70f, fb(u, v, 5, 240, 3));
        float patch = smooth(.60f, .62f, vns(u * 3, v * 3, 3, 33));
        float k = .13f * (.7f + .5f * n) + .055f * smooth(.42f, .85f, ag) - patch * .035f;
        k *= 1 - .45f * ck;
        t.c = V3(k, k, k * 1.04f);
        t.h = .45f + .35f * ag - .4f * ck;
        t.r = .80f - .1f * ag;
    } else if (L == 4) {  // paving slabs
        int sx = (int)(u * 4), sy = (int)(v * 4);
        float fx = u * 4 - sx, fy = v * 4 - sy, e = std::min(std::min(fx, 1 - fx), std::min(fy, 1 - fy)),
              m = smooth(.008f, .030f, e), k = hsh(sx, sy, 41);
        t.c = mix(V3(.20f, .19f, .17f),
                  V3(.50f, .47f, .43f) * (.80f + .25f * k) * (.75f + .45f * n) * (.94f + .12f * fine), m);
        t.h = m * (.6f + .15f * k + .12f * n);
        t.r = .78f;
    } else if (L == 5) {  // grass
        float b = vns(u * 170, v * 90, 1 << 20, 51), d = fb(u, v, 9, 260);
        t.c = mix(V3(.055f, .12f, .03f), V3(.17f, .29f, .07f), b * .6f + n * .5f);
        t.c = mix(t.c, V3(.30f, .25f, .13f), smooth(.64f, .82f, d) * .7f);
        t.h = b;
        t.r = .95f;
    } else if (L == 6) {  // sand
        float rp = std::sin((v * 14 + fb(u, v, 4, 270) * 2.2f) * 2 * PI);
        t.c = V3(.70f, .57f, .39f) * (.80f + .3f * n + .05f * rp) * (.93f + .14f * fine);
        t.h = .5f + .15f * rp + .2f * fine;
        t.r = .95f;
    } else {  // car paint wear: red = 1 - scratch, green = rust chips
        float s = scr[y * TS + x], chip = smooth(.755f, .80f, fb(u, v, 14, 300)) * smooth(.52f, .70f, fb(u, v, 3, 310));
        t.c = V3(1 - s, chip, 0);
        t.h = .6f - .3f * s - .3f * chip;
        t.r = .5f;
    }
    return t;
}
// Shares the rows of a picture between eight threads.
struct RowJob {
    const std::function<void(int)> *fn;
    int first, count;
};
static void runRows(const RowJob &j) {
    for (int y = j.first; y < j.count; y += 8) (*j.fn)(y);
}
#ifdef _WIN32
static DWORD WINAPI rowThread(void *p) {
    runRows(*(const RowJob *)p);
    return 0;
}
#else
static void *rowThread(void *p) {
    runRows(*(const RowJob *)p);
    return 0;
}
#endif
static void onAllCores(int count, const std::function<void(int)> &fn) {
    RowJob job[8];
    bool on[8] = {};
#ifdef _WIN32
    HANDLE th[8];
#else
    pthread_t th[8];
#endif
    for (int i = 0; i < 8; i++) {
        job[i].fn = &fn;
        job[i].first = i;
        job[i].count = count;
#ifdef _WIN32
        th[i] = CreateThread(0, 0, rowThread, &job[i], 0, 0);
        on[i] = th[i] != 0;
#else
        on[i] = pthread_create(&th[i], 0, rowThread, &job[i]) == 0;
#endif
        if (!on[i]) runRows(job[i]);
    }
    for (int i = 0; i < 8; i++) {
        if (!on[i]) continue;
#ifdef _WIN32
        WaitForSingleObject(th[i], INFINITE);
        CloseHandle(th[i]);
#else
        pthread_join(th[i], 0);
#endif
    }
}
static void makePbr() {
    const int AO = 5 * TS / 512;
    std::vector<float> scr(TS * TS, 0.f);
    Rng g(8);
    for (int i = 0; i < 90; i++) {
        float x = g.f() * TS, y = g.f() * TS, a = g.range(-.5f, .5f) + (g.f() < .2f ? 1.4f : 0), L = g.range(15, 190) * (TS / 512),
              s = g.range(.25f, 1);
        for (float d = 0; d < L; d += .5f) {
            int px = ((int)(x + std::cos(a) * d) % TS + TS) % TS,
                py = ((int)(y + std::sin(a) * d + 3 * std::sin(d * .02f)) % TS + TS) % TS;
            scr[py * TS + px] = std::max(scr[py * TS + px], s * (1 - d / L));
        }
    }
    std::vector<unsigned char> A(TS * TS * 4), B(TS * TS * 4);
    std::vector<Texel> T(TS * TS);
    GLuint t[2];
    glGenTextures(2, t);
    texAlb = t[0];
    texNrm = t[1];
    for (int k = 0; k < 2; k++) {
        glBindTexture(ARR, t[k]);
        gxTexImage3D(ARR, 0, GL_RGBA8, TS, TS, LAYERS, 0, GL_RGBA, GL_UNSIGNED_BYTE, 0);
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    for (int L = 0; L < LAYERS; L++) {
        onAllCores(TS, [&](int y) {
            for (int x = 0; x < TS; x++) T[y * TS + x] = texel(L, (x + .5f) / TS, (y + .5f) / TS, x, y, scr);
        });
        onAllCores(TS, [&](int y) {
            for (int x = 0; x < TS; x++) {
                const Texel &q = T[y * TS + x];
                auto H = [&](int a, int b) { return T[((b + TS) % TS) * TS + (a + TS) % TS].h; };
                float k = (L == 3 || L == 5 ? 1.6f : 3.2f) * (TS / 512), dx = (H(x - 1, y) - H(x + 1, y)) * k,
                      dy = (H(x, y - 1) - H(x, y + 1)) * k,
                      av = (H(x + AO, y) + H(x - AO, y) + H(x, y + AO) + H(x, y - AO)) / 4,
                      ao = clampf(1 - (av - q.h) * 1.5f, .35f, 1);
                float a[4] = {q.c.x, q.c.y, q.c.z, q.h},
                      b[4] = {clampf(dx, -1, 1) * .5f + .5f, clampf(dy, -1, 1) * .5f + .5f, q.r, ao};
                for (int c = 0; c < 4; c++) {
                    A[(y * TS + x) * 4 + c] = (unsigned char)(clampf(a[c], 0, 1) * 255);
                    B[(y * TS + x) * 4 + c] = (unsigned char)(clampf(b[c], 0, 1) * 255);
                }
            }
        });
        glBindTexture(ARR, texAlb);
        gxTexSubImage3D(ARR, 0, 0, 0, L, TS, TS, 1, GL_RGBA, GL_UNSIGNED_BYTE, &A[0]);
        glBindTexture(ARR, texNrm);
        gxTexSubImage3D(ARR, 0, 0, 0, L, TS, TS, 1, GL_RGBA, GL_UNSIGNED_BYTE, &B[0]);
    }
    for (int k = 0; k < 2; k++) {
        glBindTexture(ARR, t[k]);
        glTexParameteri(ARR, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(ARR, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameterf(ARR, 0x84FE, 8);
        glTexParameterf(ARR, 0x8501, -.5f);  // a little sharper: joining the frames takes the shimmer out
        glGetError();
        gxGenerateMipmap(ARR);
    }
}

// ---------- render targets ----------
struct Target {
    GLuint fb, color, depth;
    int w, h;
};
static Target rear, scene, refl, vol, ldr, joined[2], shadowT, bloom[6];
static int joinAt, joinAge;
static GLuint white, vao, cubeVbo, instVbo, emptyVao;
static GLuint makeTex(int w, int h, GLenum in, GLenum fmt, GLenum type, GLenum filt) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, in, w, h, 0, fmt, type, 0);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filt);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}
static void drop(Target &t) {
    if (t.fb) {
        gxDeleteFramebuffers(1, &t.fb);
        if (t.color) glDeleteTextures(1, &t.color);
        if (t.depth) glDeleteTextures(1, &t.depth);
    }
    t = Target();
}
static bool make(Target &t, int w, int h, bool hdr, bool depth, bool fine = false) {
    drop(t);
    t.w = std::max(1, w);
    t.h = std::max(1, h);
    t.color = makeTex(t.w, t.h, hdr ? HDR32 : fine ? GL_RGB10_A2 : GL_RGBA8, hdr ? GL_RGB : GL_RGBA, hdr ? HALF_ : GL_UNSIGNED_BYTE, GL_LINEAR);
    if (depth) t.depth = makeTex(t.w, t.h, D24S8, DS_FMT, DS_TYPE, GL_NEAREST);
    gxGenFramebuffers(1, &t.fb);
    gxBindFramebuffer(FB, t.fb);
    gxFramebufferTexture2D(FB, COL0, GL_TEXTURE_2D, t.color, 0);
    if (depth) gxFramebufferTexture2D(FB, DS_ATT, GL_TEXTURE_2D, t.depth, 0);
    bool ok = gxCheckFramebufferStatus(FB) == FBOK;
    gxBindFramebuffer(FB, 0);
    return ok;
}
static int tw, th;
static Quality tq;
static float detail = 1, td;  // how much sharper than one picture pixel per scaled screen pixel, up to screenScale
static bool haveRear;  // there is a picture for the rear-view mirror
static bool targets(int w, int h) {
    if (w == tw && h == th && quality == tq && detail == td) return true;
    tw = w;
    th = h;
    tq = quality;
    td = detail;
    float s = (quality == Q_FULL ? 1.f : .75f) * detail / screenScale;
    int W = (int)(w * s), H = (int)(h * s);
    bool ok = make(scene, W, H, true, true) && make(rear, 448, 112, true, true) && make(refl, W / 2, H / 2, true, true) &&
              make(vol, W / 2, H / 2, true, false) && make(ldr, W, H, false, false) && make(joined[0], w, h, false, false, true) &&
              make(joined[1], w, h, false, false, true);
    joinAge = 0;
    haveRear = false;
    glBindTexture(GL_TEXTURE_2D, refl.color);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    gxGenerateMipmap(GL_TEXTURE_2D);
    for (int i = 0; i < 6; i++) ok = ok && make(bloom[i], W >> (i + 1), H >> (i + 1), true, false);
    drop(shadowT);
    int S = quality == Q_FULL ? 3072 : 1536;
    shadowT.w = shadowT.h = S;
    shadowT.depth = makeTex(S, S, D24, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, CMPMODE, CMPREF);
    glTexParameteri(GL_TEXTURE_2D, CMPFUNC, GL_LEQUAL);
    gxGenFramebuffers(1, &shadowT.fb);
    gxBindFramebuffer(FB, shadowT.fb);
    gxFramebufferTexture2D(FB, DEP, GL_TEXTURE_2D, shadowT.depth, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    ok = ok && gxCheckFramebufferStatus(FB) == FBOK;
    gxBindFramebuffer(FB, 0);
    return ok;
}

bool initRenderer() {
    int maj = 0, min = 0;
    const char *v = (const char *)glGetString(GL_VERSION);
    if (!v || std::sscanf(v, "%d.%d", &maj, &min) != 2 || maj * 10 + min < 33) return false;
#define X(r, n, a)                                      \
    gx##n = (Fn##n)(void *)glutGetProcAddress("gl" #n); \
    if (!gx##n) return false;
    GX_LIST(X)
#undef X
    std::string C = GLSL_COMMON, D = "#version 330 compatibility\n";
    pLit = program(C + VS_LIST, C + FS_LIT, "lit");
    pGround = program(C + VS_LIST, C + "#define GROUND\n" + FS_LIT, "ground");
    pInst = program(C + VS_INST, C + FS_INST, "buildings");
    pFx = program(C + VS_LIST, C + FS_FX, "fx");
    pDepth = program(D + "invariant gl_Position; void main() { gl_Position = gl_ProjectionMatrix * (gl_ModelViewMatrix * gl_Vertex); }\n", FS_DEPTH, "depth");
    pDepthI = program(C + VS_INST, FS_DEPTH, "building depth");
    pVol = program(VS_FULL, C + FS_VOL, "volumetric");
    pVolBlur = program(VS_FULL, FS_VOLBLUR, "volumetric blur");
    pDown = program(VS_FULL, FS_DOWN, "bloom down");
    pUp = program(VS_FULL, FS_UP, "bloom up");
    pGrade = program(VS_FULL, FS_GRADE, "grade");
    pJoin = program(VS_FULL, FS_JOIN, "frame joining");
    pShow = program(VS_FULL, FS_SHOW, "show");
    gxUseProgram(0);
    if (!buildOk) return false;
    makePbr();
    unsigned char w[4] = {255, 255, 255, 255};
    glGenTextures(1, &white);
    glBindTexture(GL_TEXTURE_2D, white);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, w);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    std::vector<float> c;
    std::vector<unsigned short> ix;
    for (int ax = 0; ax < 3; ax++)
        for (int s = -1; s <= 1; s += 2) {
            if (ax == 1 && s < 0) continue;
            static const float q[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}};
            static const int turn[6] = {0, 1, 2, 0, 2, 3};
            int first = (int)c.size() / 6;
            for (int i = 0; i < 6; i++) ix.push_back((unsigned short)(first + turn[i]));
            for (int i = 0; i < 4; i++) {
                float p[3], n[3] = {0, 0, 0};
                p[ax] = s * .5f;
                p[(ax + 1) % 3] = q[i][0] * .5f;
                p[(ax + 2) % 3] = q[i][1] * .5f;
                p[1] += .5f;
                n[ax] = (float)s;
                c.insert(c.end(), p, p + 3);
                c.insert(c.end(), n, n + 3);
            }
        }
    gxGenVertexArrays(1, &vao);
    gxGenVertexArrays(1, &emptyVao);
    gxGenBuffers(1, &cubeVbo);
    gxGenBuffers(1, &instVbo);
    gxBindVertexArray(vao);
    gxBindBuffer(ABUF, cubeVbo);
    gxBufferData(ABUF, c.size() * 4, &c[0], STATIC);
    GLuint cubeIx;
    gxGenBuffers(1, &cubeIx);
    gxBindBuffer(0x8893, cubeIx);  // stays with the vertex array
    gxBufferData(0x8893, ix.size() * 2, &ix[0], STATIC);
    gxEnableVertexAttribArray(0);
    gxVertexAttribPointer(0, 3, GL_FLOAT, 0, 24, 0);
    gxEnableVertexAttribArray(1);
    gxVertexAttribPointer(1, 3, GL_FLOAT, 0, 24, (void *)12);
    for (int i = 2; i < 5; i++) {
        gxEnableVertexAttribArray(i);
        gxVertexAttribDivisor(i, 1);
    }
    gxBindVertexArray(0);
    gxBindBuffer(ABUF, 0);
    return targets(640, 360) && glGetError() == 0;
}

// ---------- per-frame state ----------
static const Light *fl;
static V3 fEye;
static float fTime, fRain, fogA, fogB;
static M4 mV, mP, mVP, mInvV, mShadow;
static int fPass, scrW, scrH;
static bool depthOnly;
struct PL {
    V3 p, c;
    float r, d;
};
static std::vector<PL> queued, lights;
void pointLight(V3 p, float r, V3 c, float k) {
    PL q = {p, V3(std::pow(c.x, 2.2f), std::pow(c.y, 2.2f), std::pow(c.z, 2.2f)) * k, r, 0};
    queued.push_back(q);
}
static V3 lin(V3 c) {
    return V3(std::pow(std::max(c.x, 0.f), 2.2f), std::pow(std::max(c.y, 0.f), 2.2f),
              std::pow(std::max(c.z, 0.f), 2.2f));
}
static V3 desat(V3 c, float k) {
    float g = (c.x + c.y + c.z) / 3;
    return mix(c, V3(g, g, g), k);
}
static void u3(Prog &p, const char *n, V3 v) {
    gxUniform3f(p.u(n), v.x, v.y, v.z);
}
static void bindTex(int unit, GLenum target, GLuint t) {
    gxActiveTexture(TEX0 + unit);
    glBindTexture(target, t);
    gxActiveTexture(TEX0);
}
static void common(Prog &p) {
    gxUseProgram(p.id);
    gxUniformMatrix4fv(p.u("uInvView"), 1, 0, mInvV.m);
    gxUniformMatrix4fv(p.u("uShadow"), 1, 0, mShadow.m);
    gxUniformMatrix4fv(p.u("uVP"), 1, 0, mVP.m);
    u3(p, "uEye", fEye);
    u3(p, "uSunDir", fl->dir);
    u3(p, "uSun", lin(fl->sun) * mix(1.1f, 3.1f, fl->day));
    u3(p, "uAmb", desat(lin(fl->amb), .72f * fl->night) * mix(.95f, 1.5f, fl->day) * mix(.8f, 1.f, fl->day));
    u3(p, "uSky", lin(fl->sky));
    u3(p, "uHorizon", lin(fl->horizon));
    gxUniform2f(p.u("uScreen"), (float)scrW, (float)scrH);
    gxUniform2f(p.u("uFogR"), fogA, fogB);
    gxUniform1f(p.u("uTime"), fTime);
    gxUniform1f(p.u("uNight"), fl->night);
    gxUniform1f(p.u("uRain"), fRain);
    gxUniform1i(p.u("uPass"), fPass);
    gxUniform1f(p.u("uOpen"), 1);
    gxUniform1i(p.u("uAlb"), 1);
    gxUniform1i(p.u("uNrm"), 2);
    gxUniform1i(p.u("uShad"), 3);
    gxUniform1i(p.u("uRefl"), 4);
    gxUniform1i(p.u("uTex"), 0);
    float a[64], b[48];
    int n = std::min((int)lights.size(), 16);
    for (int i = 0; i < n; i++) {
        a[i * 4] = lights[i].p.x;
        a[i * 4 + 1] = lights[i].p.y;
        a[i * 4 + 2] = lights[i].p.z;
        a[i * 4 + 3] = lights[i].r;
        b[i * 3] = lights[i].c.x;
        b[i * 3 + 1] = lights[i].c.y;
        b[i * 3 + 2] = lights[i].c.z;
    }
    gxUniform1i(p.u("uLN"), n);
    if (n) {
        gxUniform4fv(p.u("uL"), n, a);
        gxUniform3fv(p.u("uLC"), n, b);
    }
}
void useTex(GLuint id) {
    if (modern) {
        glBindTexture(GL_TEXTURE_2D, id ? id : white);
        return;
    }
    if (id) {
        glEnable(GL_TEXTURE_2D);
        glBindTexture(GL_TEXTURE_2D, id);
    } else
        glDisable(GL_TEXTURE_2D);
}
void fx(float gain, bool fog) {
    if (!modern || depthOnly) return;
    gxUseProgram(pFx.id);
    gxUniform1f(pFx.u("uGain"), gain);
    gxUniform1i(pFx.u("uFogOn"), fog);
}
void lit(bool local, float open) {
    if (!modern) return;
    if (depthOnly) {
        gxUseProgram(pDepth.id);
        return;
    }
    gxUseProgram(pLit.id);
    gxUniform1i(pLit.u("uLocal"), local);
    gxUniform1f(pLit.u("uOpen"), open);
}
GLuint rearPicture() {
    return haveRear ? rear.color : 0;
}
static V3 viewer;  // the player's eye, also while the sun or the mirror looks
static void drawBatches(const View &v, float dd, float thinTo, bool depth) {
    const int CUBE = 30;
    const GLenum SHORT = GL_UNSIGNED_SHORT;
    if (instDirty) {
        gxBindBuffer(ABUF, instVbo);
        gxBufferData(ABUF, insts.size() * sizeof(Inst), insts.empty() ? 0 : &insts[0], STATIC);
        instDirty = false;
    }
    static std::vector<std::pair<float, int> > order;  // nearest first, so what is hidden is never shaded
    order.clear();
    for (size_t i = 0; i < batches.size(); i++) {
        const Batch &b = batches[i];
        if (visible(v, b.x, b.z, b.r)) order.push_back(std::make_pair(dist2d(b.x, b.z, viewer.x, viewer.z) - b.r, (int)i));
    }
    std::sort(order.begin(), order.end());
    Prog &p = depth ? pDepthI : pInst;
    gxUseProgram(p.id);
    gxUniformMatrix4fv(p.u("uVP"), 1, 0, mVP.m);
    gxBindVertexArray(vao);
    gxBindBuffer(ABUF, instVbo);
    for (size_t i = 0; i < order.size(); i++) {
        Batch &b = batches[order[i].second];
        bool close = order[i].first < dd, thin = order[i].first < thinTo;
        int n = b.nb + (close ? b.nd - (thin ? 0 : b.thin) : 0);
        size_t o = b.base * sizeof(Inst);
        for (int k = 0; k < 3; k++) gxVertexAttribPointer(2 + k, 4, GL_FLOAT, 0, sizeof(Inst), (void *)(o + k * 16));
        if (n) gxDrawElementsInstanced(GL_TRIANGLES, CUBE, SHORT, 0, n);
        if (!close || (b.late.empty() && !b.stale)) continue;
        if (!b.vbo) gxGenBuffers(1, &b.vbo);
        gxBindBuffer(ABUF, b.vbo);
        if (b.stale)
            gxBufferData(ABUF, b.late.size() * sizeof(Inst), b.late.empty() ? 0 : &b.late[0], STATIC);
        b.stale = false;
        for (int k = 0; k < 3; k++) gxVertexAttribPointer(2 + k, 4, GL_FLOAT, 0, sizeof(Inst), (void *)(size_t)(k * 16));
        n = (int)b.late.size() - (thin ? 0 : b.lateThin);
        if (n) gxDrawElementsInstanced(GL_TRIANGLES, CUBE, SHORT, 0, n);
        gxBindBuffer(ABUF, instVbo);
    }
    gxBindVertexArray(0);
    gxBindBuffer(ABUF, 0);
}
static void full(Prog &p, Target &t) {
    gxBindFramebuffer(FB, t.fb);
    glViewport(0, 0, t.w, t.h);
    gxUseProgram(p.id);
}
static void tri() {
    gxBindVertexArray(emptyVao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    gxBindVertexArray(0);
}
static void setView(const M4 &V) {
    mV = V;
    mVP = mul(mP, mV);
    mInvV = inverse(mV);
    glMatrixMode(GL_PROJECTION);
    glLoadMatrixf(mP.m);
    glMatrixMode(GL_MODELVIEW);
    glLoadMatrixf(mV.m);
}
// The ground is painted in layers that lie on top of each other. The first round only counts them in the stencil. The
// second counts down again and shades just the last layer, so the costly street shader runs once per pixel.
static void groundPass(const Light &L, const View &v, const ScenePasses &p) {
    glEnable(GL_STENCIL_TEST);
    glColorMask(0, 0, 0, 0);
    glDepthMask(0);
    glDepthFunc(GL_LESS);
    glStencilFunc(GL_ALWAYS, 0, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_INCR);
    gxUseProgram(pDepth.id);
    p.ground(v, true);
    glColorMask(1, 1, 1, 1);
    glDepthMask(1);
    glStencilFunc(GL_EQUAL, 1, 255);
    glStencilOp(GL_DECR, GL_KEEP, GL_KEEP);
    common(pGround);
    p.ground(v, false);
    glDepthFunc(GL_ALWAYS);
    glStencilFunc(GL_NOTEQUAL, 0, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    p.marks(L);
    glDisable(GL_BLEND);
    glDepthMask(1);
    glStencilFunc(GL_EQUAL, 1, 255);  // where the ground itself is in sight
    gxUseProgram(pDepth.id);
    p.holes(v);
    glDisable(GL_STENCIL_TEST);
}
bool floorImage = false;
enum Look3D { LOOK_MAIN, LOOK_FLOOR, LOOK_BACK };  // the picture itself, its image in wet streets, the rear-view mirror
static void worldPass(const Light &L, const View &v, const ScenePasses &p, Look3D look) {
    bool mirror = look == LOOK_FLOOR;
    floorImage = mirror;
    common(pInst);
    common(pLit);
    common(pFx);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_CULL_FACE);
    glDepthMask(1);
    glClearColor(0, 0, 0, 1);
    glClearStencil(0);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    p.sky(L);
    glEnable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDepthMask(1);
    glDepthFunc(GL_LEQUAL);
    if (look == LOOK_MAIN) p.cabin();
    glDepthMask(1);
    glDepthFunc(GL_LEQUAL);
    float parts = look != LOOK_MAIN ? 0 : quality == Q_FULL ? 170 : 90;
    if (!mirror) {  // depth of the buildings first: walls and streets behind them cost nothing after this
        glColorMask(0, 0, 0, 0);
        drawBatches(v, 0, 0, true);
        glColorMask(1, 1, 1, 1);
        groundPass(L, v, p);
    }
    glDepthMask(1);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    drawBatches(v, parts, quality == Q_FULL ? 60 : 35, false);
    p.solids(v, look == LOOK_MAIN ? PASS_MAIN : PASS_MIRROR);
    p.glows(L);
    floorImage = false;
}
// Rows of the mirror image that a floor can show: only those below the horizon, and a little more for the ripples.
static int mirrorRows(const View &v, float fovDeg, int h) {
    float y = -std::tan(std::asin(clampf(v.fwd.y, -.99f, .99f))) / std::tan(fovDeg * PI / 360);
    return (int)clampf((y * .5f + .5f + .06f) * h + 24, 0, (float)h);
}

// ---------- time the graphics chip needs per frame ----------
static GLuint timers[4];
static int timerAt;
static bool timerOn;
static float timerMs;
void gpuTimer(bool begin) {
    if (!emptyVao) return;
    if (!timers[0]) gxGenQueries(4, timers);
    if (begin) {
        GLuint ready = 0, ns = 0, t = timers[timerAt % 4];
        if (timerAt >= 4) {
            gxGetQueryObjectuiv(t, 0x8867, &ready);
            if (!ready) return;  // still busy, skip this frame rather than wait
            gxGetQueryObjectuiv(t, 0x8866, &ns);
            timerMs = timerMs > 0 ? mix(timerMs, ns * 1e-6f, .1f) : ns * 1e-6f;
        }
        gxBeginQuery(TIMER, t);
        timerOn = true;
    } else if (timerOn) {
        gxEndQuery(TIMER);
        timerOn = false;
        timerAt++;
    }
}
float gpuMs() {
    return timerMs;
}
int sceneHeight() {
    return scene.h;
}
// On a screen with display scaling the 3D picture gets as sharp as 60 fps with some room to spare allows. Where even
// that is too slow it may go down to 80% of what Windows would show by stretching the window.
static void tuneDetail() {
    static int wait = 0;
    static Quality was = Q_CLASSIC;
    if (quality != was) {
        was = quality;
        wait = 90;
        detail = 1;
        return;
    }
    if (timerMs <= 0 || --wait > 0) return;
    float up = std::min(detail * 1.15f, std::min(screenScale, 1.25f)), grow = up / detail;
    if (timerMs > 14 && detail > 1)
        detail = std::max(1.f, detail / 1.15f);
    else if (timerMs > 15 && detail > .7f)  // would miss 60 fps: a little softer keeps it smooth
        detail = std::max(.7f, detail / 1.1f);
    else if (up > detail && timerMs * grow * grow < 11.5f)
        detail = up;
    else
        return;
    wait = 90;
}
void screenSync(bool on) {
#ifdef _WIN32
    typedef BOOL(APIENTRY * Fn)(int);
    Fn f = (Fn)(void *)glutGetProcAddress("wglSwapIntervalEXT");
#else
    typedef int (*Fn)(int);
    Fn f = (Fn)glutGetProcAddress("glXSwapIntervalMESA");
#endif
    if (f) f(on ? 1 : 0);
}
// ---------- joining frames ----------
struct Box3D {
    V3 half, at, old;
    float yaw, oldYaw;
};
static std::vector<Box3D> movers;
void movingBox(V3 at, float yaw, V3 oldAt, float oldYaw, V3 half) {
    Box3D b = {half, at, oldAt, yaw, oldYaw};
    if (movers.size() < 8) movers.push_back(b);
}
static float halton(int i, int base) {
    float f = 1, r = 0;
    for (; i > 0; i /= base) r += (f /= base) * (i % base);
    return r;
}
static M4 placeM(V3 at, float yaw) {
    float c = std::cos(yaw), s = std::sin(yaw);
    M4 m = {{c, 0, -s, 0, 0, 1, 0, 0, s, 0, c, 0, at.x, at.y, at.z, 1}};
    return m;
}
// Everything is measured from the eye, so far from the middle of the map the numbers stay exact.
static void joinFrames(const View &v, const M4 &proj, float shiftX, float shiftY, int w, int h, float time) {
    static M4 oldVP;
    M4 rot = lookM(V3(), v.fwd, v.right, v.up), vp = mul(proj, rot), inv = inverse(vp);
    if (len(v.eye - oldEye) > 6) joinAge = 0;
    Target &to = joined[joinAt], &from = joined[1 - joinAt];
    full(pJoin, to);
    Prog &p = pJoin;
    glBindTexture(GL_TEXTURE_2D, ldr.color);
    bindTex(5, GL_TEXTURE_2D, scene.depth);
    bindTex(6, GL_TEXTURE_2D, from.color);
    gxUniform1i(p.u("uTex"), 0);
    gxUniform1i(p.u("uDepth"), 5);
    gxUniform1i(p.u("uOld"), 6);
    gxUniform2f(p.u("uSize"), (float)ldr.w, (float)ldr.h);
    gxUniform2f(p.u("uOldSize"), (float)from.w, (float)from.h);
    gxUniform2f(p.u("uShift"), shiftX / ldr.w, shiftY / ldr.h);
    gxUniform1f(p.u("uKeep"), joinAge > 0);
    M4 back = mul(mul(oldVP, placeM(v.eye - oldEye, 0)), inv);
    gxUniformMatrix4fv(p.u("uBack"), 1, 0, back.m);
    float to8[8 * 16], back8[8 * 16], half[8 * 3];
    int n = (int)movers.size();
    for (int i = 0; i < n; i++) {
        const Box3D &b = movers[i];
        M4 local = mul(inverse(placeM(b.at - v.eye, b.yaw)), inv), prev = mul(mul(oldVP, placeM(b.old - oldEye, b.oldYaw)), local);
        std::copy(local.m, local.m + 16, to8 + i * 16);
        std::copy(prev.m, prev.m + 16, back8 + i * 16);
        half[i * 3] = b.half.x;
        half[i * 3 + 1] = b.half.y;
        half[i * 3 + 2] = b.half.z;
    }
    gxUniform1i(p.u("uBoxes"), n);
    if (n) {
        gxUniformMatrix4fv(p.u("uToBox"), n, 0, to8);
        gxUniformMatrix4fv(p.u("uBoxBack"), n, 0, back8);
        gxUniform3fv(p.u("uBox"), n, half);
    }
    tri();
    movers.clear();
    oldVP = vp;
    oldEye = v.eye;
    joinAge++;
    joinAt = 1 - joinAt;
    gxBindFramebuffer(FB, 0);
    glViewport(0, 0, w, h);
    gxUseProgram(pShow.id);
    glBindTexture(GL_TEXTURE_2D, to.color);
    gxUniform1i(pShow.u("uTex"), 0);
    gxUniform2f(pShow.u("uPx"), 1.f / to.w, 1.f / to.h);
    gxUniform1f(pShow.u("uTime"), std::fmod(time, 10.f));
    tri();
}
void renderModern(const Light &L, const View &v, float fovDeg, int w, int h, float time, float rain,
                  const ScenePasses &p, const View *back) {
    tuneDetail();
    if (!targets(w, h)) {
        quality = Q_CLASSIC;
        return;
    }
    modern = true;
    fl = &L;
    fTime = time;
    fRain = rain;
    fogA = v.fogStart;
    fogB = v.fogEnd;
    lights.swap(queued);
    queued.clear();
    for (size_t i = 0; i < lights.size(); i++) {
        V3 d = lights[i].p - (v.eye + v.fwd * 22);
        lights[i].d = dot(d, d);
    }
    std::sort(lights.begin(), lights.end(), [](const PL &a, const PL &b) { return a.d < b.d; });
    for (int i = 11; i < 16 && i < (int)lights.size(); i++) lights[i].c = lights[i].c * ((16 - i) / 6.f);
    // shadow map, snapped to whole texels so edges stay still
    float R = 170;
    V3 f = L.dir * -1, r = norm(cross(f, V3(0, 1, 0))), u = cross(r, f), c = v.eye + V3(v.fwd.x, 0, v.fwd.z) * 90;
    c.y = 0;
    float px = 2 * R / shadowT.w, a = dot(c, r), b = dot(c, u);
    c = c + r * (std::floor(a / px) * px - a) + u * (std::floor(b / px) * px - b);
    mP = orthoM(R, 10, 900);
    setView(lookM(c + L.dir * 450, f, r, u));
    mShadow = mVP;
    depthOnly = true;
    gxBindFramebuffer(FB, shadowT.fb);
    glViewport(0, 0, shadowT.w, shadowT.h);
    glDepthMask(1);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    glDisable(GL_BLEND);
    glClear(GL_DEPTH_BUFFER_BIT);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(1.2f, 2);
    viewer = v.eye;
    View sv = v;
    sv.eye = c;
    sv.fwd = V3(0, -1, 0);
    sv.fogEnd = 230;
    common(pDepthI);
    drawBatches(sv, 60, 0, true);
    lit(false);
    p.solids(sv, PASS_SHADOW);
    glDisable(GL_POLYGON_OFFSET_FILL);
    depthOnly = false;
    bindTex(1, ARR, texAlb);
    bindTex(2, ARR, texNrm);
    bindTex(3, GL_TEXTURE_2D, shadowT.depth);
    bindTex(4, GL_TEXTURE_2D, white);
    mP = perspM(fovDeg, (float)w / h, .25f, 3600);
    M4 view = lookM(v.eye, v.fwd, v.right, v.up), flip = {{1, 0, 0, 0, 0, -1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}};
    fPass = 1;
    fEye = V3(v.eye.x, -v.eye.y, v.eye.z);
    scrW = refl.w;
    scrH = refl.h;
    lineScale = refl.h / 720.f;
    setView(mul(view, flip));
    gxBindFramebuffer(FB, refl.fb);
    glViewport(0, 0, refl.w, refl.h);
    glClearColor(fl->horizon.x, fl->horizon.y, fl->horizon.z, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    if (int rows = mirrorRows(v, fovDeg, refl.h)) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(0, 0, refl.w, rows);
        worldPass(L, v, p, LOOK_FLOOR);
        glDisable(GL_SCISSOR_TEST);
    }
    glBindTexture(GL_TEXTURE_2D, refl.color);
    gxGenerateMipmap(GL_TEXTURE_2D);
    fPass = 0;
    static int count = 0;
    if (!back) haveRear = false;
    if (back && (!haveRear || ++count % (quality == Q_FULL ? 2 : 3) == 0)) {
        M4 keep = mP;
        static GLuint dull = 0;  // wet streets in the mirror show the sky, not a picture made for the view ahead
        V3 h = lin(L.horizon) * .5f;
        unsigned char c3[4] = {(unsigned char)(clampf(h.x, 0, 1) * 255), (unsigned char)(clampf(h.y, 0, 1) * 255), (unsigned char)(clampf(h.z, 0, 1) * 255), 255};
        if (!dull) glGenTextures(1, &dull);
        glBindTexture(GL_TEXTURE_2D, dull);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, c3);
        bindTex(4, GL_TEXTURE_2D, dull);
        fEye = viewer = back->eye;
        fogA = back->fogStart;
        fogB = back->fogEnd;
        scrW = rear.w;
        scrH = rear.h;
        lineScale = rear.h / 720.f;
        mP = perspM(REAR_FOV, REAR_WIDE, .25f, 1800);
        setView(lookM(back->eye, back->fwd, back->right, back->up));
        gxBindFramebuffer(FB, rear.fb);
        glViewport(0, 0, rear.w, rear.h);
        p.behind(true);
        worldPass(L, *back, p, LOOK_BACK);
        p.behind(false);
        haveRear = true;
        mP = keep;
        viewer = v.eye;
        fogA = v.fogStart;
        fogB = v.fogEnd;
    }
    fEye = v.eye;
    scrW = scene.w;
    scrH = scene.h;
    lineScale = scene.h / 720.f;
    static int turn = 0;
    turn = turn % 16 + 1;
    float shiftX = halton(turn, 2) - .5f, shiftY = halton(turn, 3) - .5f;
    M4 straight = mP;
    mP.m[8] -= 2 * shiftX / scene.w;
    mP.m[9] -= 2 * shiftY / scene.h;
    setView(view);
    bindTex(4, GL_TEXTURE_2D, refl.color);
    gxBindFramebuffer(FB, scene.fb);
    glViewport(0, 0, scene.w, scene.h);
    worldPass(L, v, p, LOOK_MAIN);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDepthMask(0);
    bool dv = quality == Q_FULL;
    if (dv) {
        full(pVol, vol);
        common(pVol);
        M4 iv = inverse(mVP);
        gxUniformMatrix4fv(pVol.u("uInvVP"), 1, 0, iv.m);
        bindTex(5, GL_TEXTURE_2D, scene.depth);
        gxUniform1i(pVol.u("uDepth"), 5);
        tri();
    }
    for (int i = 0; i < 6; i++) {
        Target &s = i ? bloom[i - 1] : scene;
        full(pDown, bloom[i]);
        glBindTexture(GL_TEXTURE_2D, s.color);
        gxUniform1i(pDown.u("uTex"), 0);
        gxUniform2f(pDown.u("uPx"), 1.f / s.w, 1.f / s.h);
        gxUniform1f(pDown.u("uCut"), i ? 0 : 1.1f);
        tri();
    }
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    for (int i = 5; i > 0; i--) {
        full(pUp, bloom[i - 1]);
        glBindTexture(GL_TEXTURE_2D, bloom[i].color);
        gxUniform1i(pUp.u("uTex"), 0);
        gxUniform2f(pUp.u("uPx"), 1.f / bloom[i].w, 1.f / bloom[i].h);
        tri();
    }
    if (dv) {  // the light beams, smoothed, join the glow
        full(pVolBlur, bloom[0]);
        glBindTexture(GL_TEXTURE_2D, vol.color);
        gxUniform1i(pVolBlur.u("uTex"), 0);
        gxUniform2f(pVolBlur.u("uPx"), 1.f / vol.w, 1.f / vol.h);
        tri();
    }
    glDisable(GL_BLEND);
    full(pGrade, ldr);
    glBindTexture(GL_TEXTURE_2D, scene.color);
    bindTex(6, GL_TEXTURE_2D, bloom[0].color);
    gxUniform1i(pGrade.u("uTex"), 0);
    gxUniform1i(pGrade.u("uBloom"), 6);
    float dusk = (1 - L.night) * (1 - L.day);
    gxUniform3f(pGrade.u("uGrade"), L.night, clampf(dusk * 3, 0, 1), rain);
    tri();
    joinFrames(v, straight, shiftX, shiftY, w, h, time);
    gxUseProgram(0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glDepthMask(1);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    modern = false;
}
#endif
void nearLens(bool on) {
    glMatrixMode(GL_PROJECTION);
    if (on) {
        float m[16], n = .035f, f = 40;
        glGetFloatv(GL_PROJECTION_MATRIX, m);
        glPushMatrix();
        m[10] = (f + n) / (n - f);
        m[14] = 2 * f * n / (n - f);
        glLoadMatrixf(m);
        glDepthRange(0, .1);  // in front of everything else
    } else {
        glPopMatrix();
        glDepthRange(0, 1);
    }
    glMatrixMode(GL_MODELVIEW);
}
