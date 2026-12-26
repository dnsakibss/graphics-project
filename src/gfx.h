// Procedural textures and models. The game ships with no asset files.
#pragma once
#include "common.h"

enum Tex {
    T_ASPHALT,
    T_PAVE,
    T_GRASS,
    T_SAND,
    T_WATER,
    T_GLOW,
    T_CLOUD,
    T_CONCRETE,
    T_SMOKE,
    T_FACADE0,
    T_FACADE1,
    T_FACADE2,
    T_FACADE3,
    T_METAL,
    T_SHOP,
    T_LIT0,
    T_LIT1,
    T_LIT2,
    T_LIT3,
    T_LITSHOP,
    T_COUNT
};
extern GLuint tex[T_COUNT];

enum CarType { C_COMPACT, C_SEDAN, C_SPORT, C_PICKUP, C_VAN, C_TAXI, C_POLICE, C_WAGON, C_SUV, C_CROSS, C_CIVIC, C_LUXURY,
               C_CNG, C_RICKSHAW, C_BUS, C_TYPES };
struct CarSpec {
    const char *name;
    float halfL, halfW, height, accel, top, grip, mass, wheelZ, wheelR;
};
extern const CarSpec SPEC[C_TYPES];

void initGfx();
void initCars();
// quad with a normal pointing away from `inside`
void quadOut(V3 a, V3 b, V3 c, V3 d, V3 inside);
void box(float x0, float y0, float z0, float x1, float y1, float z1);           // needs glBegin(GL_QUADS)
void cylinder(float x, float y0, float z, float r0, float r1, float h, int n);  // needs glBegin(GL_QUADS)
void col(V3 c, float k = 1);
void drawCarBody(int type, V3 paint, float steer, float roll);  // origin on the ground between the wheels
V3 plateAt(int type, bool front);
void drawPlates(int type, const std::string &plate, float dist);
struct Look {
    V3 skin, top, legs, hair;
    bool bag;
};
void drawPerson(const Look &l, float phase, float stride, float aim, bool sit);
void drawTree(int kind);                                                    // 0,1 leafy, 2 palm
void billboard(V3 p, float size, V3 color, float alpha, V3 camR, V3 camU);  // needs glBegin(GL_QUADS)
