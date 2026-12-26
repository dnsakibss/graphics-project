// Reads the detailed car models in cars/*.car. tools/cars/build.py writes them; see cars/CREDITS.md for who made them.
#include "carlamps.h"
#include "gfx.h"
#include "render.h"

struct CarModel {
    GLuint body[2], wheel[2];  // [0] close up, [1] from a distance
    float wheelX, wheelR, axle[2], plateW;
    V3 plate[2];  // front, rear
    bool ok;
};
static CarModel models[C_TYPES];
static const char *const FILES[C_TYPES] = {"prius",      "camry",  "supra", "hilux", "carry", "corolla", "fortuner", "fielder", "landcruiser",
                                           "xtrail",     "civic",  "bmw",   "fit",   "swift", "crv",     0,          0,         0};

struct PackedVertex {
    short p[3];  // 1/8000 m
    signed char n[3];
    unsigned char c[3];
};
static bool readInt(FILE *f, int &v) { return std::fread(&v, 4, 1, f) == 1; }
// One list of triangles. Painted parts come first, so that they take the colour set before the list is called.
// skin, if given, receives every triangle for the lamps to be cut from.
static GLuint readMesh(FILE *f, bool &ok, std::vector<V3> *skin = 0) {
    struct Part {
        int mat, tint;
        std::vector<PackedVertex> v;
        std::vector<unsigned short> i16;
        std::vector<unsigned int> i32;
    };
    int count = 0;
    if (!readInt(f, count) || count < 1 || count > 64) return ok = false, 0;
    std::vector<Part> parts(count);
    for (Part &p : parts) {
        int nv = 0, ni = 0;
        if (!readInt(f, p.mat) || !readInt(f, p.tint) || !readInt(f, nv) || !readInt(f, ni) || nv < 1 || ni < 3 || nv > 400000 || ni > 1200000)
            return ok = false, 0;
        p.v.resize(nv);
        if (std::fread(&p.v[0], sizeof(PackedVertex), nv, f) != (size_t)nv) return ok = false, 0;
        if (nv < 65536) {
            p.i16.resize(ni);
            if (std::fread(&p.i16[0], 2, ni, f) != (size_t)ni) return ok = false, 0;
        } else {
            p.i32.resize(ni);
            if (std::fread(&p.i32[0], 4, ni, f) != (size_t)ni) return ok = false, 0;
        }
        for (int i = 0; i < ni; i++)
            if ((nv < 65536 ? p.i16[i] : p.i32[i]) >= (unsigned)nv) return ok = false, 0;
    }
    GLuint list = glGenLists(1);
    glNewList(list, GL_COMPILE);
    for (int pass = 1; pass >= 0; pass--)
        for (const Part &p : parts) {
            if ((p.tint != 0) != (pass == 1)) continue;
            material(p.mat);
            glBegin(GL_TRIANGLES);
            for (size_t i = 0, n = p.i16.size() + p.i32.size(); i < n; i++) {
                const PackedVertex &v = p.v[p.i16.empty() ? p.i32[i] : p.i16[i]];
                // The gaps between panels, colour 20 in the files, are thinner than a pixel from behind the car. In
                // near black they break up into dashes, so they are drawn as a soft line.
                if (!pass && p.mat == MAT_CLOTH && v.c[0] == 20)
                    glColor3f(.36f, .37f, .38f);
                else if (!pass)
                    glColor3ubv(v.c);
                glNormal3f(v.n[0] / 127.f, v.n[1] / 127.f, v.n[2] / 127.f);
                glVertex3f(v.p[0] / 8000.f, v.p[1] / 8000.f, v.p[2] / 8000.f);
                if (skin) skin->push_back(V3(v.p[0] / 8000.f, v.p[1] / 8000.f, v.p[2] / 8000.f));
            }
            glEnd();
        }
    glEndList();
    return list;
}
bool loadCarModel(int t) {
    if (!FILES[t]) return false;
    std::string path = dataPath("cars/", std::string(FILES[t]) + ".car");
    FILE *f = path.empty() ? 0 : std::fopen(path.c_str(), "rb");
    if (!f) return false;
    char tag[4];
    float h[13];
    CarModel m;
    std::vector<V3> skin;
    m.ok = std::fread(tag, 1, 4, f) == 4 && std::string(tag, 4) == "CAR1" && std::fread(h, 4, 13, f) == 13;
    if (m.ok) {  // h: half length, half width, height, axles, wheel x and radius, plates
        m.axle[0] = h[3];
        m.axle[1] = h[4];
        m.wheelX = h[5];
        m.wheelR = h[6];
        m.plateW = h[7];
        m.plate[0] = V3(0, h[8], h[9]);
        m.plate[1] = V3(0, h[11], h[12]);
        for (int k = 0; k < 2 && m.ok; k++) {
            m.body[k] = readMesh(f, m.ok, k ? 0 : &skin);
            if (m.ok) m.wheel[k] = readMesh(f, m.ok);
        }
    }
    std::fclose(f);
    if (m.ok) {
        models[t] = m;
        buildLamps(t, skin);
    }
    return m.ok;
}
bool hasCarModel(int t) { return models[t].ok; }
V3 modelPlate(int t, bool front, float &halfW) {
    halfW = models[t].plateW;
    return models[t].plate[front ? 0 : 1];
}
void drawCarModel(int t, V3 paint, float steer, float roll, float dist) {
    const CarModel &m = models[t];
    int k = dist > 24;
    col(paint);
    glCallList(m.body[k]);
    if (dist < 90) drawLampLens(t);
    material(MAT_CLOTH);  // floor pan
    glColor3f(.03f, .03f, .03f);
    float x = m.wheelX * .92f, y = m.wheelR * .62f, z0 = m.axle[1] - m.wheelR * .9f, z1 = m.axle[0] + m.wheelR * .9f;
    glBegin(GL_QUADS);
    glNormal3f(0, 1, 0);
    glVertex3f(-x, y, z0);
    glVertex3f(x, y, z0);
    glVertex3f(x, y, z1);
    glVertex3f(-x, y, z1);
    glEnd();
    for (int i = 0; i < 4; i++) {
        bool front = i < 2, left = i % 2 == 1;
        glPushMatrix();
        glTranslatef(left ? -m.wheelX : m.wheelX, m.wheelR, m.axle[front ? 0 : 1]);
        if (front) glRotatef(deg(steer), 0, 1, 0);
        if (left) glRotatef(180, 0, 1, 0);
        glRotatef(deg(left ? -roll : roll), 1, 0, 0);
        glScalef(m.wheelR, m.wheelR, m.wheelR);
        glCallList(m.wheel[k]);
        glPopMatrix();
    }
}
