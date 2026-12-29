// Real cities: loads a .city file made by tools/make_city.py from open map data and
// gives the game its streets, routes, traffic lights, collision and drawing.
#pragma once
#include "world.h"

struct RoadNode {
    float x, z, y;
    int signal;   // junction group with traffic lights, or -1
    float clear;  // half the width of the widest street here
    bool core;    // on a street that leads somewhere, not in a dead end
    std::vector<int> out;
};
struct RoadEdge {
    int a, b;
    float half;
    int rank;  // 1 lane, 2 street, 3 avenue, 4 to 6 main roads
    bool oneway;
    int deck, name;  // deck: 1 on a bridge, 3 down in an underpass
    float len, dx, dz;
    bool bank;  // on an embankment or on the ramp to one: raised, with sloping sides instead of walls
};
// A directed street is edge * 2, plus 1 when driven from b to a.
struct Way {
    int from, to;
    float dx, dz, half, len;
    const RoadEdge *e;
    bool wrong;  // against a one-way street
};
struct Tower {  // one building box
    float x, z, hx, hz, cs, sn;
    int floors, kind;  // 0 flats, 1 shops and offices, 2 tin shed, 3 mosque, 4 school or hospital
    int face;          // side towards the nearest street: 0 +long, 1 -long, 2 +short, 3 -short
    float gap;         // distance to that street's edge
    int rank;
    float h;
};
struct Divider {  // the strip between the two halves of a big road
    V3 a, b;
    float w;  // half its width
    bool deck;
    int look;  // on 300 Feet Road: 1 the planted middle, 2 the paving beside the main road
};
struct Fill {  // a triangle of raised land between two raised streets
    V3 p[3];
};
struct Landmark {  // a place that everybody knows, drawn by its own code
    int kind;  // 1 parliament, 2 Shaheed Minar, 3 Rayer Bazar memorial, 4 a paved square, 5 Padma Bridge, 6 a toll plaza
    float x, z, yaw, h;
    std::vector<V3> ring, top;  // its outline, and the same as triangles; for 5 the piers, for 6 the booths
    std::vector<Box3> walls;
};
extern std::vector<Landmark> landmarks;
struct SpawnPlace {
    std::string group, name;
    float x, z;
    int rank;  // the smallest street that will do
};
extern std::vector<Divider> dividers;
extern std::vector<Fill> fills;
struct RailLine {
    int kind;  // 0 metro, 1 the railway over the Padma, 2 tracks on the ground
    std::vector<V3> p;
};
extern std::vector<RailLine> railLines;
extern std::vector<SpawnPlace> spawnPlaces;
extern std::vector<std::pair<int, std::string>> towerNames;  // real names on buildings
extern std::vector<float> realTrees;
float walkway(const RoadEdge &e);  // width of the pavement or shoulder
struct Cut {  // a piece of ground that is missing
    int kind;           // 0 an underpass, 1 a canal
    V3 l0, r0, l1, r1;  // its corners at the start and at the end, y is the bottom
};
struct CutSpot {  // a point beside or in a cut
    const Cut *c;
    float t, s, w, floor;  // along it from 0 to 1, metres from its left edge, its width there, its bottom
    V3 side;               // from left to right
};
extern std::vector<Cut> cuts;
bool cutNear(float x, float z, float r, CutSpot &q);  // the closest one within r metres
inline bool overCut(float x, float z) {
    CutSpot q;
    return !cuts.empty() && cutNear(x, z, 0, q);
}
struct Footbridge {
    V3 a, b;
};
extern std::vector<Footbridge> footbridges;
struct Climb {  // a flight of stairs or the span of a footbridge: something people can walk up
    V3 a, b;
    float half;
};
Climb climbOf(const Footbridge &b, int part);  // 0 stairs at a, 1 the span, 2 stairs at b
std::vector<V3> footbridgeLegs(const Footbridge &b);
struct Paving {  // a triangle of the airport: 0 runway, 1 taxiway, 2 concrete apron, 3 white paint, 4 yellow paint
    int kind;
    float v[6];
};
extern std::vector<Paving> paving;
struct Airfield {  // the airport is measured along its runway (u) and towards its terminals (v)
    bool on;
    V3 o, u, v;
    V3 at(float a, float b, float y = 0) const { return V3(o.x + u.x * a + v.x * b, y, o.z + u.z * a + v.z * b); }
};
extern Airfield airfield;
bool terminalDeck(float x, float z, float gap = 0, V3 *uv = 0);  // on the broad kerb before Terminal 3, one floor up
const float TERMINAL_DECK = 6.74f;
const float BANK_SLOPE = .65f;     // how steeply the side of an embankment falls
extern bool cityOn;
extern int cityHand;  // +1 drives on the left, -1 on the right
extern std::vector<RoadNode> nodes;
extern std::vector<RoadEdge> roads;
extern std::vector<Tower> towers;
extern std::vector<std::string> streetNames;
extern std::vector<float> greens, lakes;  // triangles, x and z
extern float mapX0, mapZ0, mapX1, mapZ1;

// Far from zero a float has no digits left for millimetres, so on a long drive the zero point travels along:
// everything that has a place is moved by the same whole number of steps.
const float STEP = 1920;         // a multiple of the size of every ground texture
extern float originX, originZ;   // where the zero point lies on the map
void cityShift(float dx, float dz);
void cityShiftView(float dx, float dz);
bool cityLoad(const std::string &path);
void cityClear();
V3 cityPlace(const char *key);  // a stopping point at the kerb of the nearest street
bool cityWater(float x, float z);
float cityHeight(float x, float z, float y);
bool cityBridge(float x, float z, float y);  // on a low bridge over an underpass or a canal
bool cityEdges(float &x, float &z, float r, float y, V3 *n);  // map border and flyover walls
// Metres to the nearest asphalt, negative on it. Flyovers and ramps count only where they are lower than top.
float roadGap(float x, float z, float top = 0);

Way wayOf(int d);
float roadsAround(float x, float z, float r);  // metres of street that cars use, within about r metres
// Closest street to a point; y picks the level. Returns an edge number or -1, t is the distance along it.
int nearRoad(float x, float z, float y, float *t = 0, float *side = 0, int minRank = 1, bool groundOnly = false);
int nearWay(float x, float z, float y, float yaw);  // the same, but in the direction of travel
int lanesOf(const RoadEdge &e);                    // of a one-way street
float laneOffset(int d, int lane);                  // metres to the left of the centre line
V3 wayPoint(int d, float t, float left);
const char *streetAt(float x, float z, float y);
struct RouteField {
    V3 to;
    float reach;
    bool ok;
    std::vector<float> d;  // driving cost from every node to the target
    int street;            // where the target is
    float at;
};
const RouteField &routeField(V3 target, float reach = 1e9f);  // reach: no further than this from the target
int nextWay(int d, const RouteField *field, int minRank, Rng &g);
std::vector<V3> cityRoute(V3 from, V3 to, std::vector<int> *ids = 0);  // ids: the node at each point, -1 at the ends
V3 cityStep(V3 from, V3 to);  // where somebody on foot goes next to get there along the streets
int citySignal(int d, float t);  // light at the end of a street: 0 green, 1 amber, 2 red

// cityview.cpp
void cityBuildView();
void cityDropView();
void cityDrawGround(const View &v);
void cityDrawHoles(const View &v);  // right after the ground, writes depth only
extern bool floorImage;            // drawing what wet streets mirror, where nothing may lie below them
void cityDrawBuildings(const View &v, float night);
void cityDrawDetails(const View &v);
void cityDrawSigns(const View &v, float night);
void cityDrawSignals(const View &v);
void citySignalGlows(const View &v, float t, float night);
void cityDrawShadows(const View &v, V3 sun);
void cityDrawMap(float x, float z, float range);  // streets, water and parks for the minimap
int cityCheckPosts();  // how many poles, columns, lamps, trees and lights stand on a street
