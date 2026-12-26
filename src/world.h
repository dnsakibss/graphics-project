// Port Calder: roads, buildings, props and collision.
#pragma once
#include "gfx.h"

const int N = 8;          // blocks per side
const float P = 80;       // distance between road centres
const float RH = 8;       // half the width of a road
const float LANE = 3.1f;  // driving lane offset from the centre line
const float KERB = 6.8f;  // where cars park
const float CITY = N * P;

enum Zone { Z_TOWER, Z_MID, Z_HOME, Z_WORKS, Z_PARK, Z_PLAZA, Z_GARAGE };
struct Box3 {
    float x0, z0, x1, z1, y1;
    bool big;
};
struct Building {
    float x0, z0, x1, z1, y0, y1;
    int style;
    V3 tint;
    bool shop;
};
struct Prop {
    float x, z, yaw, scale;
    int kind;
    float fall, fallYaw;
};  // trees and lamps
struct Ramp {
    float x, z, yaw, len, wid, h;
};
struct Spot {
    float x, z, yaw;
    int type;
    int car;
};
extern std::vector<Box3> solids;
extern std::vector<Building> buildings;
extern std::vector<Prop> trees, lamps;
extern std::vector<Ramp> ramps;
extern std::vector<Spot> spots;

const V3 DEPOT(280, 0, 326), GARAGE(440, 0, 200), CLINIC(200, 0, 486), STATION(360, 0, 154), LIGHTHOUSE(668, 0, 668);

Zone zoneOf(int bx, int bz);
void initWorld();
bool isWater(float x, float z);
float groundH(float x, float z);
// Pushes a circle out of anything solid. Returns true and the push direction on contact.
bool pushOut(float &x, float &z, float r, float y, V3 *n);
bool insideBuilding(float x, float y, float z);
bool sightBlocked(float ax, float az, float bx, float bz);
// 0 green, 1 amber, 2 red for traffic moving in direction d (0 +z, 1 +x, 2 -z, 3 -x)
int lightFor(int i, int j, int d, float t);

struct View {
    V3 eye, fwd, right, up;
    float fogEnd;
};
bool visible(const View &v, float x, float z, float r);
void drawSea(float t);
void drawGround();
void drawShadowsStatic(const View &v, V3 sun);  // flattened silhouettes for the stencil
void drawBuildings(const View &v, float night);
void drawDetails(const View &v);  // everything that is not an instanced box
void drawSigns(const View &v, float night);
void drawProps(const View &v, float t);
void drawPropGlows(const View &v, float t, float night);
void drawLampPools(const View &v, float night);
void drawBackdrop(V3 horizon, V3 tint);
