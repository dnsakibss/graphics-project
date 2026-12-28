// Shader renderer: instanced buildings, PBR materials, shadow map, planar reflections,
// volumetric light, bloom and color grading. Falls back to the fixed pipeline when
// the graphics driver is too old.
#pragma once
#include "world.h"

// Materials travel in the first texture coordinate, so display lists can carry them.
enum Mat {
    MAT_PLAIN,
    MAT_ASPHALT,
    MAT_PAVE,
    MAT_GRASS,
    MAT_SAND,
    MAT_CONCRETE,
    MAT_ROADPAINT,
    MAT_CARPAINT,
    MAT_GLASS,
    MAT_RUST,
    MAT_LEAF,
    MAT_CLOTH,
    MAT_BRICK,
    MAT_PLASTER,
    MAT_LAMP,
    MAT_CHROME,
    MAT_WATER,
    MAT_DUSTROAD,
    MAT_DIRT,
    MAT_CLEANPAINT,
    MAT_PERSON = 30,  // textured: the fraction holds the place across the picture
    MAT_FACADE = 100  // 100 glass tower, 101 concrete, 102 brick, 103 ribbon, 104 rusty shed, 105 shopfront
};
inline void material(int m) {
    glTexCoord2f((float)m, 0);
}

struct Inst {  // one stretched cube; whole buildings are made of these
    float x, y, z, yaw, sx, sy, sz, mat, r, g, b, seed;
};
struct Light {
    V3 sun, amb, sky, horizon, dir;
    float night, day;
};
enum Pass { PASS_MAIN, PASS_SHADOW, PASS_MIRROR };
struct ScenePasses {  // what main.cpp draws for each pass
    void (*sky)(const Light &);
    void (*ground)(const View &, bool counting);
    void (*marks)(const Light &);  // flat things painted on the ground
    void (*holes)(const View &);    // missing pieces of ground, depth only
    void (*solids)(const View &, Pass);
    void (*cabin)();  // what is right in front of the player's eyes, drawn first because it hides so much
    void (*behind)(bool on);  // looks out of the back for a moment, for the rear-view mirror
    void (*glows)(const Light &);
};
enum Quality { Q_FULL, Q_FAST, Q_CLASSIC };
extern Quality quality;
extern float screenScale;  // Windows display scaling: 2 means 200%
extern float lineScale;    // line widths are meant for a picture 720 pixels high
extern bool modern;  // true while the shader path is drawing

bool initRenderer();  // needs a GL context; false if shaders are not available
int addBatch(const std::vector<Inst> &base, const std::vector<Inst> &detail, float x, float z, float r);
void shiftBatches(float dx, float dz);
void setDetail(int batch, const std::vector<Inst> &detail);  // replaces the small parts later on
void clearBatches();
int instanceCount();
void gpuTimer(bool begin);  // around everything drawn in a frame
void screenSync(bool on);  // wait for the monitor before showing a frame
int sceneHeight();  // rows of the 3D picture, which may be smaller than the window
float gpuMs();              // what the graphics chip needed for it, 0 if unknown
const float REAR_FOV = 15, REAR_WIDE = 3.95f;  // of the rear-view mirror
void nearLens(bool on);  // for things closer than the 25 cm at which the world begins
GLuint rearPicture();   // what the rear-view mirror shows, 0 if there is none
void renderModern(const Light &L, const View &v, float fovDeg, int w, int h, float time, float rain,
                  const ScenePasses &p, const View *back = 0);
void movingBox(V3 at, float yaw, V3 oldAt, float oldYaw, V3 half);  // up to 8 things that move by themselves
void useTex(GLuint id);                                  // 0 means untextured
void fx(float gain, bool fog);                           // unlit colors, scaled for bloom
void lit(bool local, float open = 1);                    // PBR; local keeps textures fixed to a moving object. open: how much sky light gets in
void pointLight(V3 p, float radius, V3 color, float k);  // queue for the next frame
