// The world: collision, props and drawing for every map. Port Calder itself is generated here,
// real cities come from city.cpp.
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
    float cs, sn;  // the box is turned about its own centre: its long axis points along (cs, sn)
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
    float fall, fallYaw, y;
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

extern V3 DEPOT, GARAGE, CLINIC, STATION;  // set by loadMap
const V3 LIGHTHOUSE(668, 0, 668);

Zone zoneOf(int bx, int bz);
struct MapInfo {
    std::string file, title, city, plate, waterside;  // an empty file means Port Calder
};
extern std::vector<MapInfo> maps;
extern int mapNow;
void initWorld();     // finds the maps and builds the shared models
bool loadMap(int i);  // falls back to Port Calder if the file is missing
void clearSolids(float x0, float z0, float x1, float z1, float cell);
void shiftWorld(float dx, float dz);  // everything here that has a place
void addSolid(float x0, float z0, float x1, float z1, float h, bool big = true, float cs = 1, float sn = 0);
bool isWater(float x, float z);
float groundH(float x, float z, float y = 0);  // y picks the level where a flyover crosses a street
extern bool cityOn;
inline float sole() { return cityOn ? .03f : .13f; }  // people stand this much above it: the ground is drawn that much higher
// Pushes a circle out of anything solid. Returns true and the push direction on contact.
bool pushOut(float &x, float &z, float r, float y, V3 *n);
// A wall that one can climb: at most r away, its top above y. n points away from it.
bool wallNear(float x, float z, float r, float y, V3 &n, float &gap, float &top);
float roofUnder(float x, float z, float y);  // the roof one stands on, 0 without one
bool insideBuilding(float x, float y, float z);
bool sightBlocked(float ax, float az, float bx, float bz);
// 0 green, 1 amber, 2 red for traffic moving in direction d (0 +z, 1 +x, 2 -z, 3 -x)
int lightFor(int i, int j, int d, float t);

struct View {
    V3 eye, fwd, right, up;
    float fogStart, fogEnd;
};
bool visible(const View &v, float x, float z, float r);
struct Sign {
    float x, y, z, yaw, size;
    const char *text;
    V3 color, back;
    float wide;  // fixed board width, or 0 to fit the text
};
void drawSign(const Sign &s, float dist, float night);
extern GLuint lampList, signalList;
void drawSea(float t);
void drawShallows();  // see-through, so not one of the counted ground layers
void drawGround(const View &v);
void drawShadowsStatic(const View &v, V3 sun);  // flattened silhouettes for the stencil
void drawBuildings(const View &v, float night);
void drawDetails(const View &v);  // everything that is not an instanced box
void drawSigns(const View &v, float night);
void drawProps(const View &v, float t);
void drawPropGlows(const View &v, float t, float night);
void drawLampPools(const View &v, float night);
void drawBackdrop(V3 horizon, V3 tint);
