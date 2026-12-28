// Everything here is measured along the runway (u, x in the lists) and towards the terminals (v, z in the lists).
// Outlines, gates and taxiways come from the map data. Heights, facades and the traffic are made up to look like the place.
#include "airport.h"
#include "flight.h"
#include "render.h"

static GLuint lists[2][8], glassList[2][2];
static bool onRight;  // u grows to the right of somebody who looks at the terminals from the town
struct Stand {
    int kind, livery;
    float u, v;      // where the nose wheel line ends: the nose itself
    float bridge;    // u of the bridge's joint at the building, or 0
};
static const Stand STANDS[] = {
    {P_788, 0, -188, 821, -168}, {P_738, 1, -115, 820, -96}, {P_77W, 0, -38, 821, -14}, {P_738, 3, 34, 815, 0}, {P_789, 0, 107, 814, 81}, {P_788, 2, 181, 821, 158},
    {P_77W, 0, 699, 1026, 673}, {P_789, 0, 772, 1029, 743}, {P_77W, 2, 841, 1021, 817}, {P_788, 0, 921, 1021, 884}, {P_789, 3, 1010, 1023, 965}, {P_77W, 0, 1106, 1020, 1078},
    {P_738, 3, 255, 822, 0}, {P_738, 1, -458, 790, 0}, {P_738, 3, -520, 790, 0}, {P_789, 2, -930, 800, 0}, {P_738, 0, -858, 800, 0}, {P_738, 1, -786, 800, 0}};
static const int STAND_COUNT = sizeof STANDS / sizeof *STANDS;

// ---------- building parts, in u, y, v ----------
static void slab(V3 a, V3 b, float w, float y0, float y1) {  // a wall or beam between two points
    V3 f = norm(V3(b.x - a.x, 0, b.z - a.z)), l = V3(-f.z, 0, f.x) * w, m = (a + b) * .5f + V3(0, (y0 + y1) / 2, 0), p[8];
    for (int i = 0; i < 8; i++) p[i] = (i & 1 ? b : a) + l * (i & 2 ? 1.f : -1.f) + V3(0, i & 4 ? y1 : y0, 0);
    static const int F[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
    for (const int *k : F) quadOut(p[k[0]], p[k[1]], p[k[2]], p[k[3]], m);
}
static void flat(V3 a, V3 b, V3 c, V3 d, float y, float up = 1) {
    glNormal3f(0, up, 0);
    for (const V3 &p : {a, b, c, d}) glVertex3f(p.x, y, p.z);
}
static void white(float k = 1) {
    material(MAT_PLAIN);
    glColor3f(.90f * k, .90f * k, .88f * k);
}
static void concrete(float k = 1) {
    material(MAT_CONCRETE);
    glColor3f(.80f * k, .79f * k, .75f * k);
}
static void metal(float r, float g, float b) {
    material(MAT_CLEANPAINT);
    glColor3f(r, g, b);
}
struct Pane {
    V3 a, b;  // from a to b, y in both
    float y0, y1;
    V3 out;
    int tint;
};
static std::vector<Pane> panes;
static bool gather;  // the first time the list is made the panes are kept for the glass
static void pane(V3 a, V3 b, float y0, float y1, V3 out, int tint = 0) {
    if (!gather) return;
    Pane p = {a + out * .02f, b + out * .02f, y0, y1, out, tint};
    panes.push_back(p);
}
// A glass front: panes, thin posts, and a band of wall at every floor.
static void front(V3 a, V3 b, float y0, float y1, float bay, float floor, V3 out, int tint = 0) {
    float L = dist2d(a.x, a.z, b.x, b.z);
    int n = std::max(1, (int)(L / bay + .5f)), rows = std::max(1, (int)((y1 - y0) / floor + .5f));
    for (int j = 0; j < rows; j++) {
        float lo = mix(y0, y1, (float)j / rows), hi = mix(y0, y1, (j + 1.f) / rows);
        for (int i = 0; i < n; i++) pane(mix(a, b, (float)i / n), mix(a, b, (i + 1.f) / n), lo, hi, out, tint);
        metal(.80f, .82f, .83f);
        slab(a, b, .14f, hi - .16f, hi + .10f);
        if (floor > 5) slab(a, b, .07f, (lo + hi) / 2 - .05f, (lo + hi) / 2 + .05f);
    }
    metal(.72f, .75f, .77f);
    for (int i = 0; i <= n; i++) {
        V3 p = mix(a, b, (float)i / n), f = norm(b - a) * .05f;
        slab(p - f, p + f, .16f, y0, y1);
    }
}
static void block(float u0, float v0, float u1, float v1, float y0, float y1) { box(u0, y0, v0, u1, y1, v1); }

// ---------- Terminal 3 ----------
static const float T3[][2] = {{470, 995}, {525, 995}, {540, 1023}, {553, 1030}, {569, 1051}, {1100, 1051}, {1115, 1030}, {1145, 1007}, {1145, 995}, {1200, 995},
                              {1200, 1162}, {1043, 1162}, {1029, 1178}, {1029, 1240}, {637, 1240}, {637, 1178}, {624, 1162}, {470, 1162}};
static const int T3N = sizeof T3 / sizeof *T3;
static const float ROOF = 21;
static V3 t3(int i) { return V3(T3[(i + T3N) % T3N][0], 0, T3[(i + T3N) % T3N][1]); }
static void terminal3() {
    for (int i = 0; i < T3N; i++) {
        V3 a = t3(i), b = t3(i + 1), f = norm(b - a), out(f.z, 0, -f.x);  // the outline runs so that this points outwards
        material(MAT_PLAIN);
        glColor3f(.62f, .64f, .66f);
        slab(a, b, .25f, 0, i > 10 && i < 17 ? 1.0f : 4.6f);
        bool long_ = i == 4;
        front(a, b, i > 10 && i < 17 ? 1.0f : 4.6f, ROOF - .6f, long_ ? 4.5f : 4, 5.3f, out);
        // the edge of the roof stands out and ends in a soft white curve
        white(1.03f);
        V3 e = f * 4;
        for (int k = 0; k < 5; k++) {
            float t0 = k * PI / 10, t1 = (k + 1) * PI / 10;
            V3 p = out * (4.2f * std::cos(t0)), q = out * (4.2f * std::cos(t1));
            float y0 = ROOF + 2.1f * std::sin(t0), y1 = ROOF + 2.1f * std::sin(t1);
            V3 A = a - e * (std::cos(t0)) + p, B = b + e * std::cos(t0) + p, C = b + e * std::cos(t1) + q, D = a - e * std::cos(t1) + q;
            quadOut(A + V3(0, y0, 0), B + V3(0, y0, 0), C + V3(0, y1, 0), D + V3(0, y1, 0), (a + b) * .5f + V3(0, ROOF - 3, 0) - out * 3);
        }
        flat(a - e, b + e, b + e + out * 4.2f, a - e + out * 4.2f, ROOF, -1);
        // slanted columns in front of the glass
        if (long_ || i == 13) {
            white();
            for (float t = 9; t < dist2d(a.x, a.z, b.x, b.z) - 4; t += 18) {
                V3 p = a + f * t + out * 1.6f;
                slab(p - f * .28f, p + f * .28f, .28f, 0, ROOF);
            }
        }
    }
    // the roof, piece by piece
    white(.93f);
    static const float R[][8] = {{470, 995, 525, 995, 525, 1162, 470, 1162}, {525, 995, 540, 1023, 540, 1162, 525, 1162}, {540, 1023, 553, 1030, 553, 1162, 540, 1162}, {553, 1030, 569, 1051, 569, 1162, 553, 1162},
                                 {1100, 1051, 1115, 1030, 1115, 1162, 1100, 1162}, {1115, 1030, 1145, 1007, 1145, 1162, 1115, 1162}, {1145, 995, 1200, 995, 1200, 1162, 1145, 1162}, {569, 1051, 1100, 1051, 1100, 1162, 569, 1162},
                                 {624, 1162, 1043, 1162, 1029, 1178, 637, 1178}, {637, 1178, 1029, 1178, 1029, 1240, 637, 1240}};
    for (const float *r : R) flat(V3(r[0], 0, r[1]), V3(r[2], 0, r[3]), V3(r[4], 0, r[5]), V3(r[6], 0, r[7]), ROOF + 2.1f);
    // seams across it, and rows of square skylights
    for (float u = 488; u < 1195; u += 18.2f) {
        bool wide = u > 640 && u < 1026;
        white(1.02f);
        block(u - .25f, u < 550 || u > 1120 ? 1032 : 1052, u + .25f, wide ? 1239 : 1161, ROOF + 2.1f, ROOF + 2.4f);
        for (float v = 1064; v < (wide ? 1236 : 1158); v += 22) {
            white();
            block(u + 6.3f, v, u + 11.9f, v + 5.6f, ROOF + 2.1f, ROOF + 2.7f);
            metal(.10f, .27f, .36f);
            block(u + 6.7f, v + .4f, u + 11.5f, v + 5.2f, ROOF + 2.7f, ROOF + 2.78f);
        }
    }
    // departures: a wide kerb on the upper level, a roof over it on trees of steel
    concrete();
    block(637, 1240, 1029, 1264.55f, 5.7f, TERMINAL_DECK);
    block(637, 1269.4f, 1029, 1277, 5.7f, TERMINAL_DECK);
    metal(.75f, .78f, .80f);
    slab(V3(637, 0, 1277), V3(1029, 0, 1277), .05f, 6.55f, 7.6f);
    for (float u : {637.f, 1029.f})
        for (float v : {1240.f, 1269.8f}) slab(V3(u, 0, v), V3(u, 0, v < 1250 ? 1264.2f : 1277), .05f, 6.55f, 7.6f);
    for (int k = 0; k < 11; k++) {
        float u = 651 + k * 36.4f;
        concrete();
        for (float v : {1246.f, 1274.f}) cylinder(u, 0, v, .55f, .55f, 5.7f, 12);
        white(1.02f);
        for (float v : {1250.f, 1274.f}) {
            cylinder(u, 6.5f, v, .55f, .40f, 9, 12);
            for (int i = 0; i < 8; i++) {
                float a = i * PI / 4;
                V3 p(u + std::cos(a) * .3f, 15, v + std::sin(a) * .3f), q(u + std::cos(a) * 8.5f, ROOF + .1f, v + std::sin(a) * 7);
                V3 l(-std::sin(a) * .22f, 0, std::cos(a) * .22f), y(0, .55f, 0);
                quadOut(p - l, q - l, q - l + y, p - l + y, (p + q) * .5f + l);
                quadOut(p + l, q + l, q + l + y, p + l + y, (p + q) * .5f - l);
                quadOut(p - l, q - l, q + l, p + l, (p + q) * .5f + V3(0, 3, 0));
            }
        }
    }
    white(1.03f);
    block(629, 1240, 1037, 1290, ROOF + .3f, ROOF + 1.4f);
    material(MAT_LAMP);
    glColor3f(1, .95f, .84f);
    for (int k = 0; k < 21; k++) block(649.4f + k * 18.2f, 1256.6f, 652.6f + k * 18.2f, 1257.4f, ROOF + .2f, ROOF + .32f);
    for (int k = 0; k < 10; k++) {
        metal(.55f, .68f, .74f);
        for (int j = 0; j < 3; j++) block(659 + k * 36.4f, 1247 + j * 14.f, 681 + k * 36.4f, 1255 + j * 14.f, ROOF + 1.4f, ROOF + 1.6f);
    }
}
static void enter();
static float worldYaw(float along);
// The car park has three open decks beside the terminal, and a straight ramp up to each of them.
static const float PARK_U0 = 657, PARK_U1 = 1030, PARK_V0 = 1290.4f, PARK_V1 = 1318.1f, RAMP_V0 = 1298.3f, RAMP_V1 = 1303.7f, PARK_MID = 1304.15f;
static const float PARK_RAMPS[3][2] = {{684, 720}, {736, 764}, {780, 808}};  // where they start and end
static float parkDeck(int k) { return k ? k * 3.5f + 1.02f : 0; }
struct ParkWall {
    float u0, v0, u1, v1, y0, y1;
};
static const std::vector<ParkWall> &parkWalls() {
    static std::vector<ParkWall> w;
    if (!w.empty()) return w;
    auto add = [&](float u0, float v0, float u1, float v1, float y0, float y1) {
        ParkWall p = {u0, v0, u1, v1, y0, y1};
        w.push_back(p);
    };
    for (int k = 1; k <= 3; k++) {
        float h = parkDeck(k), b = parkDeck(k - 1), r0 = PARK_RAMPS[k - 1][0], r1 = PARK_RAMPS[k - 1][1];
        for (float v : {PARK_V0, PARK_V1}) add(PARK_U0, v, PARK_U1, v, h - .5f, h + 1);
        for (float u : {PARK_U0, PARK_U1}) add(u, PARK_V0, u, PARK_V1, h - .5f, h + 1);
        for (float v : {RAMP_V0, RAMP_V1}) add(r0, v, r1, v, b - .2f, h + 1);
        add(r0, RAMP_V0, r0, RAMP_V1, h - .5f, h + 1);
        add(r1, RAMP_V0, r1, RAMP_V1, b - .2f, h - 1.1f);
    }
    return w;
}
static bool parkSpot(float x, float z, float gap, float &u, float &v) {
    if (!airfield.on) return false;
    V3 d(x - airfield.o.x, 0, z - airfield.o.z);
    u = dot(d, airfield.u);
    v = dot(d, airfield.v);
    return u > PARK_U0 - gap && u < PARK_U1 + gap && v > PARK_V0 - gap && v < PARK_V1 + gap;
}
static bool overRamp(int k, float u, float v) { return u > PARK_RAMPS[k - 1][0] && u < PARK_RAMPS[k - 1][1] && v > RAMP_V0 && v < RAMP_V1; }
float carParkHeight(float x, float z, float y) {
    float u, v, best = 0;
    if (!parkSpot(x, z, 0, u, v)) return 0;
    for (int k = 1; k <= 3; k++) {
        float h = parkDeck(k);
        if (overRamp(k, u, v)) h = mix(parkDeck(k - 1), h, (u - PARK_RAMPS[k - 1][0]) / (PARK_RAMPS[k - 1][1] - PARK_RAMPS[k - 1][0]));
        if (h <= y + .8f) best = std::max(best, h);
    }
    return best;
}
float carParkCeiling(float x, float z, float y) {
    float u, v;
    if (parkSpot(x, z, 0, u, v))
        for (int k = 1; k <= 3; k++)
            if (parkDeck(k) - .45f > y && !overRamp(k, u, v)) return parkDeck(k) - .45f;
    return 1e9f;
}
static void carPark() {
    const float H = .42f;
    for (int k = 1; k <= 3; k++) {
        float h = parkDeck(k), b = parkDeck(k - 1), r0 = PARK_RAMPS[k - 1][0], r1 = PARK_RAMPS[k - 1][1];
        const float S[4][4] = {{PARK_U0, PARK_V0, PARK_U1, RAMP_V0}, {PARK_U0, RAMP_V1, PARK_U1, PARK_V1}, {PARK_U0, RAMP_V0, r0, RAMP_V1}, {r1, RAMP_V0, PARK_U1, RAMP_V1}};  // around the opening
        for (const float *q : S) {
            concrete(.95f);
            block(q[0], q[1], q[2], q[3], h - H, h - .02f);
            glColor3f(.30f, .305f, .31f);  // the floor, with a line between any two cars
            material(MAT_PLAIN);
            flat(V3(q[0], 0, q[1]), V3(q[2], 0, q[1]), V3(q[2], 0, q[3]), V3(q[0], 0, q[3]), h, 1);
        }
        glColor3f(.74f, .74f, .72f);
        for (float u = 663 - 1.45f; u < 1027; u += 2.9f)
            for (float v : {1292.6f, 1310.6f}) flat(V3(u - .06f, 0, v), V3(u + .06f, 0, v), V3(u + .06f, 0, v + 5.2f), V3(u - .06f, 0, v + 5.2f), h + .02f, 1);
        white(.9f);
        for (float v : {PARK_V0, PARK_V1}) slab(V3(656.9f, 0, v), V3(1030.1f, 0, v), .1f, h - .47f, h + .98f);
        for (float u : {656.9f, 1030.1f}) slab(V3(u, 0, 1290.4f), V3(u, 0, 1318.1f), .1f, h - .47f, h + .98f);
        // the ramp
        for (int i = 0; i < 12; i++) {
            float a = mix(r0, r1, i / 12.f), c = mix(r0, r1, (i + 1) / 12.f), ya = mix(b, h, i / 12.f), yc = mix(b, h, (i + 1) / 12.f);
            V3 in(( a + c) / 2, (ya + yc) / 2 - .15f, (RAMP_V0 + RAMP_V1) / 2);
            material(MAT_PLAIN);
            glColor3f(i % 2 ? .33f : .36f, i % 2 ? .33f : .36f, i % 2 ? .335f : .365f);
            quadOut(V3(a, ya + .01f, RAMP_V0), V3(c, yc + .01f, RAMP_V0), V3(c, yc + .01f, RAMP_V1), V3(a, ya + .01f, RAMP_V1), in);
            concrete(.8f);
            quadOut(V3(a, std::max(b, ya - .35f), RAMP_V0), V3(c, std::max(b, yc - .35f), RAMP_V0), V3(c, std::max(b, yc - .35f), RAMP_V1), V3(a, std::max(b, ya - .35f), RAMP_V1), in);
            white(.9f);
            for (float v : {RAMP_V0, RAMP_V1})  // the sides rise with it
                for (int e = -1; e <= 1; e += 2) {
                    float w = v + e * .08f;
                    V3 m((a + c) / 2, ya, v);
                    quadOut(V3(a, std::max(b, ya - .4f), w), V3(c, std::max(b, yc - .4f), w), V3(c, yc + .9f, w), V3(a, ya + .9f, w), m);
                    if (e > 0) quadOut(V3(a, ya + .9f, w), V3(c, yc + .9f, w), V3(c, yc + .9f, w - .16f), V3(a, ya + .9f, w - .16f), m);
                }
        }
        for (float v : {RAMP_V0, RAMP_V1}) slab(V3(r0, 0, v), V3(r1, 0, v), .08f, h - H, h + .98f);  // the rail round the opening
        slab(V3(r0, 0, RAMP_V0), V3(r0, 0, RAMP_V1), .08f, h - H, h + .98f);
        slab(V3(r1, 0, RAMP_V0), V3(r1, 0, RAMP_V1), .08f, b, h - H);
        material(MAT_PLAIN);
        for (int i = 0; i < 6; i++) {  // black and yellow on the edge that a high load would hit
            if (i & 1) glColor3f(.05f, .05f, .05f);
            else glColor3f(.92f, .66f, .04f);
            float a = mix(RAMP_V0 + .08f, RAMP_V1 - .08f, i / 6.f), c = mix(RAMP_V0 + .08f, RAMP_V1 - .08f, (i + 1) / 6.f);
            slab(V3(r0 - .05f, 0, a), V3(r0 - .05f, 0, c), .07f, h - H - .02f, h - H + .30f);
        }
        glColor3f(.86f, .86f, .84f);  // arrows: up on the ramp's side, and along the lane
        for (float u : {r0 - 9.f, r0 - 4.f, r1 + 4.f}) {
            float y = (u > r1 ? h : b) + .03f, v = (RAMP_V0 + RAMP_V1) / 2;
            flat(V3(u - 1.2f, 0, v - .12f), V3(u + .4f, 0, v - .12f), V3(u + .4f, 0, v + .12f), V3(u - 1.2f, 0, v + .12f), y, 1);
            flat(V3(u + .4f, 0, v - .5f), V3(u + 1.5f, 0, v), V3(u + 1.5f, 0, v), V3(u + .4f, 0, v + .5f), y, 1);
        }
    }
    concrete(.9f);
    for (float u = 660; u < 1030; u += 12.3f)
        for (float v : {1291.4f, PARK_MID, 1317.f}) block(u - .3f, v - .3f, u + .3f, v + .3f, 0, 11.2f);
    // blue signs at the entrance and along the road, and white letters on them
    V3 up(0, 1, 0), right(onRight ? 1.f : -1.f, 0, 0), west(-1, 0, 0), town(0, 0, 1), along = V3(0, 0, onRight ? 1.f : -1.f);
    material(MAT_PLAIN);
    glColor3f(.02f, .13f, .42f);
    slab(V3(656.75f, 0, 1296.4f), V3(656.75f, 0, 1305.6f), .06f, 4.15f, 5.4f);
    for (float u : {700.f, 960.f}) slab(V3(u - 8, 0, 1318.28f), V3(u + 8, 0, 1318.28f), .06f, 4.15f, 5.4f);
    glColor3f(.95f, .95f, .95f);
    blockText("PARKING IN", V3(656.66f, 4.42f, 1301), along, up, west, .72f);
    blockText("PARKING  ENTRY AT THE WEST END", V3(700, 4.50f, 1318.37f), right, up, town, .56f);
    blockText("PARKING  ENTRY AT THE WEST END", V3(960, 4.50f, 1318.37f), right, up, town, .56f);
}
// The cars on its decks. From near by they are the same models as in the streets, further away simple shapes that
// are kept in one list for each stretch of the building.
struct Parked {
    float u, v, y, yaw;  // yaw: along +v or against it
    int type;
    V3 paint;
};
static const int STRETCHES = 9;
static int stretchOf(float u) { return std::min(STRETCHES - 1, std::max(0, (int)((u - 657) / 373 * STRETCHES))); }
static std::vector<Parked> parked[STRETCHES];
static GLuint parkedList[2][STRETCHES];
static void fillCarPark() {
    static const V3 C[] = {V3(.86f, .86f, .85f), V3(.80f, .81f, .82f), V3(.06f, .06f, .07f), V3(.52f, .54f, .56f), V3(.26f, .28f, .30f), V3(.45f, .04f, .05f), V3(.06f, .13f, .32f), V3(.62f, .60f, .54f)};
    static const int T[] = {C_COMPACT, C_SEDAN, C_WAGON, C_SUV, C_CROSS, C_CIVIC, C_LUXURY, C_FIT, C_SWIFT, C_CRV, C_SEDAN, C_WAGON, C_COMPACT, C_CROSS, C_PICKUP, C_TAXI};
    Rng g(77);
    g.next();
    for (int k = 1; k <= 3; k++)
        for (float u = 663; u < 1026; u += 2.9f)
            for (int r = 0; r < 2; r++) {
                bool blocked = false;
                if (g.f() > .62f || std::fmod(u - 660 + 1.4f, 12.3f) < 1.7f) continue;  // not through the columns
                if (!r)  // the bays beside a ramp cannot be reached
                    for (int e = k - 1; e < std::min(3, k + 1); e++) blocked = blocked || (u > PARK_RAMPS[e][0] - 2.5f && u < PARK_RAMPS[e][1] + 2.5f);
                if (blocked) continue;
                Parked p = {u + g.range(-.12f, .12f), (r ? 1313.2f : 1294.9f) + g.range(-.2f, .2f), parkDeck(k), (g.f() < .75f) == (r == 1) ? 1.f : -1.f, T[g.i(16)], C[g.i(8)]};
                parked[stretchOf(u)].push_back(p);
            }
}
static void parkedReady() {
    static bool ready = false;
    if (!ready) fillCarPark();
    ready = true;
}
bool carParkEdges(float &x, float &z, float r, float y, V3 *n) {
    float u, v;
    if (!parkSpot(x, z, r + .1f, u, v)) return false;
    parkedReady();
    float u0 = u, v0 = v;
    V3 push;
    auto away = [&](float a, float b, float c, float d) {  // from a box
        float cu = clampf(u, a, c), cv = clampf(v, b, d), du = u - cu, dv = v - cv, l = std::sqrt(du * du + dv * dv);
        if (l >= r) return;
        if (l < 1e-4f) {
            if (c - a < d - b) du = u0 < 843 ? 1.f : -1.f, dv = 0;
            else dv = v0 < PARK_MID ? 1.f : -1.f, du = 0;
            l = 1;
        }
        u = cu + du / l * r;
        v = cv + dv / l * r;
        push = V3(du / l, 0, dv / l);
    };
    for (const ParkWall &w : parkWalls())
        if (y > w.y0 && y < w.y1) away(w.u0 - .08f, w.v0 - .08f, w.u1 + .08f, w.v1 + .08f);
    if (y > 3)
        for (int i = stretchOf(u - 3); i <= stretchOf(u + 3); i++)
            for (const Parked &c : parked[i])
                if (std::fabs(c.u - u) < 4 && y > c.y - .3f && y < c.y + 1.3f) away(c.u - SPEC[c.type].halfW, c.v - SPEC[c.type].halfL, c.u + SPEC[c.type].halfW, c.v + SPEC[c.type].halfL);
    if (u == u0 && v == v0) return false;
    V3 p = airfield.at(u, v);
    x = p.x;
    z = p.z;
    if (n) *n = airfield.u * push.x + airfield.v * push.z;
    return true;
}
// One of the parked cars next to the player, to be driven away: it is taken off the deck when take is set.
bool carParkCar(V3 at, bool take, int &type, V3 &p, float &yaw, V3 &paint) {
    float u, v;
    if (at.y < 3 || !parkSpot(at.x, at.z, 0, u, v)) return false;
    parkedReady();
    float best = 1.4f;
    int bi = -1, bk = -1;
    for (int i = stretchOf(u - 4); i <= stretchOf(u + 4); i++)
        for (size_t k = 0; k < parked[i].size(); k++) {
            const Parked &c = parked[i][k];
            float du = std::max(0.f, std::fabs(c.u - u) - SPEC[c.type].halfW), dv = std::max(0.f, std::fabs(c.v - v) - SPEC[c.type].halfL), d = std::sqrt(du * du + dv * dv);
            if (std::fabs(c.y - at.y) < 1 && d < best) best = d, bi = i, bk = (int)k;
        }
    if (bi < 0) return false;
    const Parked c = parked[bi][bk];
    type = c.type;
    p = airfield.at(c.u, c.v, c.y);
    yaw = worldYaw(c.yaw > 0 ? PI / 2 : -PI / 2);
    paint = c.type == C_TAXI ? V3(.95f, .72f, .08f) : c.paint;
    if (take) {
        parked[bi].erase(parked[bi].begin() + bk);
        for (int m = 0; m < 2; m++)
            if (parkedList[m][bi]) {
                glDeleteLists(parkedList[m][bi], 1);
                parkedList[m][bi] = 0;
            }
    }
    return true;
}
V3 carParkDoor() { return airfield.at(PARK_U0, (RAMP_V0 + RAMP_V1) / 2); }
static void simpleCar(const Parked &c) {
    const CarSpec &q = SPEC[c.type];
    float L = q.halfL, W = q.halfW * .97f, H = q.height, belt = H * .60f, low = .22f, deck = H * (c.type == C_PICKUP ? .50f : .57f);
    bool boot = c.type == C_SEDAN || c.type == C_CIVIC || c.type == C_LUXURY || c.type == C_TAXI, van = c.type == C_VAN, open = c.type == C_PICKUP;
    float hood = van ? .97f : .42f, wind = van ? .72f : .08f, back = open ? -.30f : boot ? -.42f : -.80f, end = open ? -.36f : boot ? -.72f : -.95f;  // in half lengths
    auto at = [&](float x, float y, float z) { return V3(c.u + x * c.yaw, c.y + y, c.v + z * c.yaw); };
    V3 in = at(0, H * .45f, 0);
    material(MAT_CARPAINT);
    col(c.paint);
    const float S[][2] = {{-L, H * .42f}, {-L * .97f, deck}, {end * L, belt}, {hood * L, belt}, {L * .90f, H * .47f}, {L, H * .36f}};  // the outline above the sills
    for (int i = 0; i < 5; i++) {
        float in0 = i == 0 ? .08f : 0, in1 = i == 4 ? .10f : 0;
        for (int k = -1; k <= 1; k += 2) quadOut(at(k * (W - in0), low, S[i][0]), at(k * (W - in1), low, S[i + 1][0]), at(k * (W - in1 - .03f), S[i + 1][1], S[i + 1][0]), at(k * (W - in0 - .03f), S[i][1], S[i][0]), in);
        quadOut(at(-W + in0 + .03f, S[i][1], S[i][0]), at(W - in0 - .03f, S[i][1], S[i][0]), at(W - in1 - .03f, S[i + 1][1], S[i + 1][0]), at(-W + in1 + .03f, S[i + 1][1], S[i + 1][0]), at(0, 0, 0));
    }
    quadOut(at(-W + .1f, low, L), at(W - .1f, low, L), at(W - .13f, S[5][1], L), at(-W + .13f, S[5][1], L), in);
    quadOut(at(-W + .08f, low, -L), at(W - .08f, low, -L), at(W - .11f, S[0][1], -L), at(-W + .11f, S[0][1], -L), in);
    float t = W * .74f, r0 = back * L, r1 = wind * L;
    quadOut(at(-t, H, r0), at(t, H, r0), at(t, H, r1), at(-t, H, r1), in);
    for (int k = -1; k <= 1; k += 2)  // the pillars
        for (float z : {0.f, .5f, 1.f}) {
            float a = mix(end, hood, z) * L, b = mix(back, wind, z) * L, w = .05f;
            quadOut(at(k * (W - .035f), belt, a - w), at(k * (W - .035f), belt, a + w), at(k * (t + .008f), H, b + w), at(k * (t + .008f), H, b - w), in);
        }
    material(MAT_GLASS);
    glColor3f(.06f, .075f, .09f);
    for (int k = -1; k <= 1; k += 2) quadOut(at(k * (W - .05f), belt, end * L), at(k * (W - .05f), belt, hood * L), at(k * t, H - .04f, r1), at(k * t, H - .04f, r0), in);
    quadOut(at(-W + .1f, belt, hood * L), at(W - .1f, belt, hood * L), at(t - .03f, H - .03f, r1), at(-t + .03f, H - .03f, r1), in);
    quadOut(at(-W + .1f, belt, end * L), at(W - .1f, belt, end * L), at(t - .03f, H - .03f, r0), at(-t + .03f, H - .03f, r0), in);
    material(MAT_PLAIN);
    for (int k = -1; k <= 1; k += 2) {
        for (int e = -1; e <= 1; e += 2) {
            glColor3f(.03f, .03f, .035f);
            for (int i = 0; i < 4; i++) {  // a wheel with eight corners, as four quads
                float a = i * PI / 4 + PI / 8, b = a + PI / 4, R = q.wheelR * 1.04f, z = e * q.wheelZ, x = k * (W + .012f);
                quadOut(at(x, R + std::sin(a) * R, z + std::cos(a) * R), at(x, R + std::sin(b) * R, z + std::cos(b) * R), at(x, R - std::sin(a) * R, z - std::cos(a) * R), at(x, R - std::sin(b) * R, z - std::cos(b) * R), in);
            }
            glColor3f(.50f, .51f, .53f);
            float R = q.wheelR, h = R * .45f, x = k * (W + .02f), z = e * q.wheelZ;
            quadOut(at(x, R - h, z - h), at(x, R - h, z + h), at(x, R + h, z + h), at(x, R + h, z - h), in);
        }
        glColor3f(.85f, .87f, .88f);
        quadOut(at(k * W * .52f, H * .37f, L + .01f), at(k * (W - .12f), H * .37f, L - .02f), at(k * (W - .12f), H * .44f, L - .05f), at(k * W * .52f, H * .43f, L - .02f), in);
        glColor3f(.50f, .03f, .03f);
        quadOut(at(k * W * .60f, H * .42f, -L - .01f), at(k * (W - .11f), H * .42f, -L - .01f), at(k * (W - .11f), H * .52f, -L * .985f), at(k * W * .60f, H * .52f, -L * .985f), in);
    }
}
static void drawParked(const View &v, bool shadow) {
    parkedReady();
    int m = modern ? 1 : 0;
    float wide = 373.f / STRETCHES;
    lit(true);
    for (int i = 0; i < STRETCHES; i++) {
        V3 mid = airfield.at(657 + (i + .5f) * wide, 1304);
        float d = dist2d(mid.x, mid.z, v.eye.x, v.eye.z);
        if (d > (shadow ? 150 : std::min(1000.f, v.fogEnd)) || !visible(v, mid.x, mid.z, wide * .6f + 8)) continue;
        const float MODELS = 42;
        if (d - wide * .5f - 10 > MODELS || shadow || floorImage) {
            GLuint &l = parkedList[m][i];
            if (!l) {
                l = glGenLists(1);
                glNewList(l, GL_COMPILE);
                glBegin(GL_QUADS);
                for (const Parked &c : parked[i]) simpleCar(c);
                glEnd();
                glEndList();
            }
            enter();
            glCallList(l);
            glPopMatrix();
            continue;
        }
        for (const Parked &c : parked[i]) {
            V3 p = airfield.at(c.u, c.v, c.y);
            float e = len(p - v.eye);
            if (!visible(v, p.x, p.z, 3)) continue;
            if (e > MODELS || !hasCarModel(c.type)) {
                enter();
                glBegin(GL_QUADS);
                simpleCar(c);
                glEnd();
                glPopMatrix();
                continue;
            }
            glPushMatrix();
            glTranslatef(p.x, p.y, p.z);
            glRotatef(deg(worldYaw(c.yaw > 0 ? PI / 2 : -PI / 2)), 0, 1, 0);
            drawCarBody(c.type, c.type == C_TAXI ? V3(.85f, .62f, .05f) : c.paint, 0, c.u, e < 13 ? e : std::max(e, 25.f));
            glPopMatrix();
        }
    }
}

// ---------- Terminals 1 and 2 ----------
// Two halls of the same kind, each under a flat white roof that is carried by concrete mushrooms. Behind the front row of them
// the drive runs along a wall of brick with round openings and arched windows above. The name stands on the roof in red letters.
static const float HALLS[2][2] = {{-54, 68}, {74, 196}};  // Terminal 2 and Terminal 1
static const float HALL_ROOF = 10.4f, HALL_TOP = 12.7f, HALL_EDGE = 965.5f, COLUMN_ROW = 960.6f;
static const int HALL_BAYS = 8;
// "Hazrat Shahjalal International Airport, Dhaka" in Bangla, as rectangles: left, bottom, right, top
static const short BANGLA_NAME[] = {
    284, 31, 289, 32, 342, 31, 347, 32, 281, 30, 292, 31, 339, 30, 350, 31, 280, 29, 293, 30, 338, 29, 351, 30, 263, 28, 265, 29, 279, 28, 283, 29, 290, 28, 294, 29, 337,
    28, 341, 29, 348, 28, 352, 29, 261, 27, 265, 28, 279, 27, 282, 28, 292, 27, 295, 28, 337, 27, 340, 28, 350, 27, 353, 28, 260, 26, 263, 27, 279, 24, 281, 27, 293, 26,
    296, 27, 337, 24, 339, 27, 351, 26, 354, 27, 259, 25, 262, 26, 294, 25, 296, 26, 352, 25, 354, 26, 257, 24, 261, 25, 256, 23, 260, 24, 279, 23, 282, 24, 337, 23, 340,
    24, 1, 20, 65, 23, 73, 22, 78, 23, 82, 22, 87, 23, 89, 22, 193, 23, 201, 21, 327, 23, 335, 20, 445, 23, 452, 21, 504, 23, 73, 21, 79, 22, 81, 21, 193, 22, 74, 20,
    193, 21, 201, 20, 234, 21, 235, 20, 240, 21, 241, 20, 244, 21, 245, 20, 327, 21, 456, 20, 459, 21, 469, 20, 504, 21, 5, 19, 12, 20, 16, 19, 19, 20, 25, 8, 27, 20, 38,
    19, 41, 20, 78, 16, 82, 20, 87, 19, 90, 20, 95, 4, 97, 20, 103, 19, 110, 20, 121, 19, 124, 20, 127, 19, 132, 20, 140, 4, 142, 20, 161, 18, 163, 20, 168, 4, 170, 20,
    189, 18, 191, 20, 211, 19, 216, 20, 222, 9, 224, 20, 230, 10, 232, 20, 234, 19, 243, 20, 254, 19, 257, 20, 260, 19, 265, 20, 273, 4, 275, 20, 280, 4, 282, 20, 315,
    19, 321, 20, 338, 4, 340, 20, 351, 19, 354, 20, 357, 19, 360, 20, 369, 14, 371, 20, 376, 4, 378, 20, 392, 16, 394, 20, 405, 19, 408, 20, 418, 18, 420, 20, 439, 19,
    442, 20, 456, 8, 458, 20, 472, 4, 474, 20, 486, 19, 492, 20, 500, 4, 502, 20, 4, 18, 13, 19, 17, 18, 20, 19, 37, 18, 41, 19, 44, 18, 46, 19, 54, 18, 60, 19, 88, 4,
    90, 19, 102, 18, 111, 19, 113, 16, 116, 19, 120, 15, 123, 19, 129, 18, 133, 19, 149, 18, 152, 19, 156, 18, 159, 19, 177, 18, 180, 19, 184, 18, 187, 19, 202, 18, 204,
    19, 211, 18, 218, 19, 233, 18, 243, 19, 246, 16, 249, 19, 253, 15, 256, 19, 262, 18, 266, 19, 285, 18, 287, 19, 295, 18, 301, 19, 314, 18, 322, 19, 350, 18, 354, 19,
    357, 18, 362, 19, 404, 18, 408, 19, 414, 18, 417, 19, 438, 18, 442, 19, 485, 18, 493, 19, 3, 17, 6, 18, 10, 17, 13, 18, 17, 17, 21, 18, 35, 17, 41, 18, 44, 15, 47,
    18, 53, 17, 61, 18, 101, 17, 104, 18, 108, 17, 111, 18, 130, 17, 135, 18, 147, 17, 154, 18, 155, 17, 163, 18, 175, 17, 182, 18, 183, 17, 191, 18, 202, 16, 205, 18,
    210, 17, 219, 18, 233, 15, 236, 18, 240, 17, 243, 18, 263, 17, 268, 18, 285, 15, 288, 18, 294, 17, 302, 18, 312, 17, 318, 18, 319, 17, 323, 18, 348, 17, 354, 18, 357,
    17, 363, 18, 402, 17, 408, 18, 412, 17, 420, 18, 424, 17, 428, 18, 436, 17, 442, 18, 483, 17, 489, 18, 490, 17, 494, 18, 3, 15, 5, 17, 11, 14, 13, 17, 18, 16, 21, 17,
    34, 16, 38, 17, 39, 8, 41, 17, 52, 13, 55, 17, 59, 16, 62, 17, 101, 15, 103, 17, 109, 14, 111, 17, 132, 16, 136, 17, 146, 16, 163, 17, 174, 16, 191, 17, 210, 14, 213,
    17, 216, 16, 219, 17, 241, 13, 243, 17, 265, 16, 269, 17, 293, 13, 296, 17, 300, 16, 303, 17, 310, 16, 318, 17, 321, 16, 324, 17, 347, 16, 351, 17, 352, 8, 354, 17,
    361, 16, 364, 17, 385, 16, 389, 17, 401, 16, 405, 17, 406, 8, 408, 17, 411, 16, 420, 17, 423, 16, 428, 17, 435, 16, 439, 17, 440, 8, 442, 17, 463, 16, 464, 17, 481,
    16, 489, 17, 492, 16, 495, 17, 18, 15, 22, 16, 32, 15, 37, 16, 60, 15, 62, 16, 77, 15, 84, 16, 114, 15, 116, 16, 126, 15, 130, 16, 133, 14, 136, 16, 145, 11, 148, 16,
    152, 15, 156, 16, 159, 15, 163, 16, 173, 11, 176, 16, 180, 15, 184, 16, 187, 15, 191, 16, 203, 15, 205, 16, 217, 10, 220, 16, 247, 15, 249, 16, 259, 15, 263, 16, 266,
    14, 269, 16, 301, 15, 303, 16, 309, 15, 313, 16, 316, 8, 318, 16, 322, 13, 324, 16, 345, 15, 350, 16, 361, 15, 365, 16, 383, 15, 394, 16, 399, 15, 404, 16, 411, 13,
    414, 16, 418, 15, 427, 16, 433, 15, 438, 16, 462, 15, 465, 16, 480, 15, 484, 16, 487, 8, 489, 16, 493, 13, 495, 16, 17, 14, 21, 15, 30, 14, 35, 15, 45, 14, 47, 15,
    60, 13, 63, 15, 74, 14, 80, 15, 81, 14, 86, 15, 114, 13, 117, 15, 120, 14, 130, 15, 153, 14, 155, 15, 160, 13, 163, 15, 181, 14, 183, 15, 188, 13, 191, 15, 203, 13,
    206, 15, 234, 14, 237, 15, 247, 13, 250, 15, 253, 14, 263, 15, 286, 14, 288, 15, 301, 13, 304, 15, 307, 14, 312, 15, 343, 14, 348, 15, 360, 14, 367, 15, 382, 14, 394,
    15, 397, 14, 402, 15, 418, 14, 423, 15, 425, 14, 427, 15, 431, 14, 436, 15, 462, 14, 466, 15, 478, 14, 483, 15, 10, 13, 13, 14, 16, 13, 20, 14, 30, 12, 34, 14, 45,
    12, 48, 14, 74, 13, 79, 14, 82, 13, 86, 14, 108, 13, 111, 14, 121, 13, 127, 14, 128, 13, 131, 14, 133, 13, 135, 14, 211, 13, 212, 14, 235, 13, 237, 14, 254, 13, 260,
    14, 261, 13, 264, 14, 266, 13, 268, 14, 286, 12, 289, 14, 306, 13, 310, 14, 343, 13, 346, 14, 359, 13, 371, 14, 381, 13, 385, 14, 390, 13, 394, 14, 397, 13, 400, 14,
    418, 13, 422, 14, 424, 11, 427, 14, 431, 12, 435, 14, 463, 13, 466, 14, 477, 13, 481, 14, 9, 12, 13, 13, 15, 12, 18, 13, 61, 12, 63, 13, 74, 12, 77, 13, 107, 12, 111,
    13, 115, 11, 118, 13, 122, 12, 125, 13, 129, 10, 131, 13, 132, 10, 135, 13, 161, 4, 163, 13, 189, 4, 191, 13, 204, 11, 207, 13, 239, 12, 244, 13, 248, 11, 251, 13,
    255, 12, 258, 13, 262, 10, 264, 13, 265, 10, 268, 13, 302, 12, 304, 13, 307, 12, 310, 13, 321, 12, 324, 13, 343, 12, 347, 13, 358, 8, 361, 13, 366, 12, 371, 13, 381,
    9, 384, 13, 391, 11, 394, 13, 397, 12, 401, 13, 412, 12, 415, 13, 418, 12, 421, 13, 464, 11, 466, 13, 478, 12, 481, 13, 492, 12, 495, 13, 2, 11, 12, 12, 15, 11, 19,
    12, 31, 11, 35, 12, 46, 11, 49, 12, 60, 9, 63, 12, 100, 11, 110, 12, 238, 11, 244, 12, 287, 11, 290, 12, 301, 9, 304, 12, 308, 11, 311, 12, 320, 11, 324, 12, 344, 11,
    348, 12, 367, 11, 371, 12, 398, 11, 402, 12, 413, 11, 415, 12, 432, 11, 436, 12, 479, 11, 482, 12, 491, 11, 495, 12, 2, 10, 11, 11, 16, 10, 20, 11, 32, 10, 36, 11,
    47, 10, 49, 11, 100, 10, 109, 11, 116, 10, 119, 11, 146, 10, 151, 11, 174, 10, 179, 11, 205, 10, 208, 11, 237, 9, 240, 11, 242, 7, 245, 11, 249, 10, 252, 11, 288, 10,
    290, 11, 309, 10, 312, 11, 319, 10, 323, 11, 345, 10, 349, 11, 368, 6, 371, 11, 392, 4, 394, 11, 399, 10, 403, 11, 424, 10, 426, 11, 433, 10, 437, 11, 463, 10, 466,
    11, 480, 10, 483, 11, 490, 10, 494, 11, 2, 9, 8, 10, 17, 9, 21, 10, 33, 9, 37, 10, 47, 9, 50, 10, 100, 9, 106, 10, 117, 9, 120, 10, 128, 9, 131, 10, 132, 9, 134, 10,
    147, 9, 152, 10, 175, 9, 180, 10, 206, 9, 209, 10, 217, 9, 221, 10, 230, 9, 233, 10, 250, 9, 253, 10, 261, 9, 264, 10, 265, 9, 267, 10, 288, 9, 291, 10, 310, 9, 313,
    10, 346, 9, 350, 10, 400, 9, 404, 10, 424, 7, 427, 10, 434, 9, 438, 10, 463, 9, 465, 10, 481, 9, 484, 10, 4, 8, 8, 9, 19, 8, 23, 9, 30, 6, 33, 9, 35, 8, 38, 9, 48, 8,
    51, 9, 60, 8, 62, 9, 102, 8, 106, 9, 118, 8, 122, 9, 127, 8, 131, 9, 132, 6, 135, 9, 150, 8, 151, 9, 178, 8, 179, 9, 207, 8, 211, 9, 216, 8, 224, 9, 230, 8, 234, 9,
    238, 8, 239, 9, 251, 8, 255, 9, 260, 8, 264, 9, 265, 6, 268, 9, 289, 8, 292, 9, 301, 8, 303, 9, 311, 8, 315, 9, 348, 8, 351, 9, 382, 8, 385, 9, 402, 8, 405, 9, 431,
    6, 434, 9, 436, 8, 439, 9, 462, 8, 465, 9, 482, 8, 486, 9, 5, 7, 10, 8, 20, 7, 27, 8, 36, 7, 41, 8, 49, 7, 52, 8, 59, 7, 62, 8, 103, 7, 108, 8, 119, 7, 130, 8, 208,
    7, 218, 8, 219, 7, 224, 8, 230, 7, 235, 8, 252, 7, 263, 8, 290, 7, 293, 8, 300, 7, 303, 8, 312, 7, 318, 8, 349, 7, 354, 8, 359, 7, 364, 8, 382, 7, 386, 8, 403, 7,
    408, 8, 437, 7, 442, 8, 456, 7, 459, 8, 462, 7, 464, 8, 483, 7, 489, 8, 7, 6, 11, 7, 21, 6, 27, 7, 37, 6, 41, 7, 50, 6, 55, 7, 56, 6, 61, 7, 105, 6, 109, 7, 120, 6,
    129, 7, 209, 6, 217, 7, 220, 6, 224, 7, 230, 6, 244, 7, 253, 6, 262, 7, 291, 6, 296, 7, 297, 6, 302, 7, 313, 6, 318, 7, 350, 6, 354, 7, 360, 6, 364, 7, 384, 6, 385,
    7, 404, 6, 408, 7, 425, 6, 427, 7, 438, 6, 442, 7, 456, 6, 464, 7, 484, 6, 489, 7, 9, 5, 13, 6, 23, 5, 27, 6, 38, 5, 41, 6, 51, 5, 60, 6, 107, 5, 111, 6, 122, 5, 126,
    6, 133, 5, 135, 6, 212, 5, 215, 6, 221, 5, 224, 6, 230, 4, 232, 6, 234, 5, 243, 6, 255, 5, 259, 6, 266, 5, 268, 6, 292, 5, 301, 6, 314, 5, 318, 6, 351, 5, 354, 6,
    361, 5, 363, 6, 369, 4, 371, 6, 405, 5, 408, 6, 425, 5, 428, 6, 439, 5, 442, 6, 457, 5, 463, 6, 485, 5, 489, 6, 10, 4, 15, 5, 24, 4, 27, 5, 39, 4, 41, 5, 53, 4, 59,
    5, 108, 4, 113, 5, 133, 4, 136, 5, 222, 4, 224, 5, 236, 4, 242, 5, 266, 4, 269, 5, 294, 4, 300, 5, 316, 4, 318, 5, 352, 4, 354, 5, 406, 4, 408, 5, 426, 4, 427, 5,
    440, 4, 442, 5, 458, 4, 461, 5, 487, 4, 489, 5, 12, 3, 16, 4, 110, 3, 114, 4, 134, 3, 136, 4, 267, 3, 269, 4, 14, 2, 16, 3, 112, 2, 114, 3, 134, 2, 135, 3, 267, 2,
    268, 3};
static const int BANGLA_WIDE = 505, BANGLA_HIGH = 33;
static void banglaName(V3 at, V3 along, V3 out, float size) {  // at: the middle of the bottom edge
    float k = size / BANGLA_HIGH;
    glNormal3f(out.x, out.y, out.z);
    for (size_t i = 0; i < sizeof BANGLA_NAME / sizeof *BANGLA_NAME; i += 4) {
        const short *r = BANGLA_NAME + i;
        V3 a = at + along * ((r[0] - BANGLA_WIDE / 2) * k), b = at + along * ((r[2] - BANGLA_WIDE / 2) * k);
        glVertex3f(a.x, a.y + r[1] * k, a.z);
        glVertex3f(b.x, b.y + r[1] * k, b.z);
        glVertex3f(b.x, b.y + r[3] * k, b.z);
        glVertex3f(a.x, a.y + r[3] * k, a.z);
    }
}
static void mushroom(float u, float v, float thick, float wide, float top) {  // a column that opens into the ceiling
    const int N = 16, K = 6;
    cylinder(u, 0, v, thick * 1.05f, thick, top - wide * .62f, N);
    auto r = [&](float t) { return thick + (wide - thick) * (1 - std::sqrt(std::max(0.f, 1 - t * t))); };
    float low = top - wide * .62f, high = wide * .62f;
    for (int k = 0; k < K; k++) {
        float t0 = std::sin(k * PI / 2 / K), t1 = std::sin((k + 1) * PI / 2 / K);
        for (int i = 0; i < N; i++) {
            float a = i * 2 * PI / N, b = (i + 1) * 2 * PI / N;
            V3 p(std::cos(a), 0, std::sin(a)), q(std::cos(b), 0, std::sin(b)), o(u, 0, v);
            quadOut(o + p * r(t0) + V3(0, low + high * t0, 0), o + q * r(t0) + V3(0, low + high * t0, 0), o + q * r(t1) + V3(0, low + high * t1, 0), o + p * r(t1) + V3(0, low + high * t1, 0),
                    o + V3(0, top + 2, 0));
        }
    }
}
static void hallFront(float m, float w, bool sign) {  // one bay of the wall on the town side, w wide, its middle at m
    const float V = 948, B = 6.1f;
    const int N = 10;
    V3 out(0, 0, 1);
    auto face = [&](float a, float b, float a0, float b0, float a1, float b1, float v) {  // from a to b, lower edge a0 to b0, upper a1 to b1
        glNormal3f(0, 0, 1);
        glVertex3f(a, a0, v);
        glVertex3f(b, b0, v);
        glVertex3f(b, b1, v);
        glVertex3f(a, a1, v);
    };
    float big = w * .43f, r = 2.75f;
    for (int i = 0; i < N; i++) {
        float t0 = -1 + 2.f * i / N, t1 = -1 + 2.f * (i + 1) / N, c0 = std::sqrt(std::max(0.f, 1 - t0 * t0)), c1 = std::sqrt(std::max(0.f, 1 - t1 * t1));
        // above: the arched window
        float a = m + big * t0, b = m + big * t1, h0 = B + .5f + 3.1f * c0, h1 = B + .5f + 3.1f * c1;
        white(1.03f);
        face(a, b, h0, h1, HALL_ROOF, HALL_ROOF, V + .15f);
        quadOut(V3(a, h0, V + .15f), V3(b, h1, V + .15f), V3(b, h1, V - .35f), V3(a, h0, V - .35f), V3(m, B + 40, V));
        pane(V3(a, 0, V + .04f), V3(b, 0, V + .04f), B + .1f, std::max(h0, h1), out, 4);
        if (i % 2 && i) {
            metal(.16f, .16f, .17f);
            block(a - .05f, V, a + .05f, V + .14f, B + .1f, h0);
        }
        // below: a round opening in the brick
        a = m + r * t0;
        b = m + r * t1;
        h0 = 2.7f + 2.5f * c0;
        h1 = 2.7f + 2.5f * c1;
        float l0 = 2.7f - 2.5f * c0, l1 = 2.7f - 2.5f * c1;
        material(MAT_BRICK);
        glColor3f(.62f, .40f, .34f);
        face(a, b, h0, h1, B, B, V + .15f);
        face(a, b, 0, 0, std::max(0.f, l0), std::max(0.f, l1), V + .15f);
        white(.95f);
        face(a, b, h0, h1, h0 + .16f, h1 + .16f, V + .19f);
        pane(V3(a, 0, V + .06f), V3(b, 0, V + .06f), 0, std::max(h0, h1), out, 4);
    }
    material(MAT_BRICK);
    glColor3f(.62f, .40f, .34f);
    face(m - w / 2, m - r, 0, 0, B, B, V + .15f);
    face(m + r, m + w / 2, 0, 0, B, B, V + .15f);
    white(1.03f);
    face(m - w / 2, m - big, B, B, HALL_ROOF, HALL_ROOF, V + .15f);
    face(m + big, m + w / 2, B, B, HALL_ROOF, HALL_ROOF, V + .15f);
    if (sign) {
        white();
        block(m - 2.1f, V + .1f, m + 2.1f, V + .2f, 2.7f, 3.9f);
    }
}
static void terminal12() {
    V3 right(onRight ? 1.f : -1.f, 0, 0);
    concrete(1.02f);
    block(68, 866, 74, 947, 0, HALL_ROOF - .6f);  // the link between the halls
    for (int h = 0; h < 2; h++) {
        float u0 = HALLS[h][0], u1 = HALLS[h][1], w = (u1 - u0) / HALL_BAYS, m = (u0 + u1) / 2;
        // the roof: a deep white edge all round, a little lower inside, dark with age on top
        white(1.02f);
        block(u0 - 1.5f, 857, u1 + 1.5f, HALL_EDGE, HALL_ROOF, HALL_TOP);
        concrete(.72f);
        block(u0, 858.5f, u1, HALL_EDGE - 1.6f, HALL_TOP, HALL_TOP + .04f);
        concrete(.9f);
        for (int k = 0; k < 6; k++) block(u0 + 8 + k * 19, 880, u0 + 15 + k * 19, 900 + k % 2 * 12, HALL_TOP, HALL_TOP + 1.6f);
        for (int k = 0; k < HALL_BAYS; k++) {
            float u = u0 + (k + .5f) * w;
            white(1.03f);
            mushroom(u, COLUMN_ROW, .62f, 6.4f, HALL_ROOF);
            concrete(.55f);
            cylinder(u, 0, COLUMN_ROW, .72f, .72f, 1.1f, 12);
            if (k + 1 < HALL_BAYS) hallFront(u + w / 2, w, k == HALL_BAYS / 2 - 1);
            white(1.03f);
            mushroom(u, 948.3f, .55f, 5.2f, HALL_ROOF);
        }
        for (int s = 0; s < 2; s++) {  // half a bay at either end
            float a = s ? u1 - w / 2 : u0, b = s ? u1 : u0 + w / 2;
            material(MAT_BRICK);
            glColor3f(.62f, .40f, .34f);
            block(a, 947.4f, b, 948.15f, 0, 6.1f);
            white();
            block(a, 947.4f, b, 948.15f, 6.1f, HALL_ROOF);
        }
        metal(.74f, .76f, .77f);  // a narrow canopy over the doors
        block(u0, 948.1f, u1, 949.6f, 5.75f, 6.1f);
        concrete();
        block(u0, 948.1f, u1, 950.2f, 0, .12f);
        // the sides and the back
        for (int s = 0; s < 2; s++) {
            float u = s ? u1 : u0;
            concrete(1.0f);
            slab(V3(u, 0, 862), V3(u, 0, 948), .2f, 0, 1.2f);
            if (h == s) front(V3(u, 0, 862), V3(u, 0, 948), 1.2f, HALL_ROOF, 4, 4.6f, V3(s ? 1.f : -1.f, 0, 0), 2);
        }
        concrete(1.0f);
        slab(V3(u0, 0, 862), V3(u1, 0, 862), .2f, 0, 1.2f);
        front(V3(u0, 0, 862), V3(u1, 0, 862), 1.2f, HALL_ROOF, 4, 4.6f, V3(0, 0, -1), 2);
        // posts for the letters on the roof
        metal(.35f, .36f, .38f);
        for (int k = -20; k <= 20; k++) block(m + k * 2 - .04f, HALL_EDGE - .62f, m + k * 2 + .04f, HALL_EDGE - .54f, HALL_TOP, HALL_TOP + .9f);
        material(MAT_LAMP);
        glColor3f(1, .95f, .86f);
        for (int k = 0; k < HALL_BAYS * 2; k++) block(u0 + (k + .5f) * w / 2 - .25f, 954.2f, u0 + (k + .5f) * w / 2 + .25f, 954.7f, HALL_ROOF - .12f, HALL_ROOF - .02f);
    }
    // the pier with the gates
    concrete(1.02f);
    block(-289, 838, 286, 856, 0, 4.2f);
    block(-290, 837, 287, 857, 9.3f, 10.6f);
    front(V3(-289, 0, 838), V3(286, 0, 838), 4.2f, 9.3f, 3.6f, 5.1f, V3(0, 0, -1), 2);
    front(V3(-289, 0, 856), V3(286, 0, 856), 4.2f, 9.3f, 3.6f, 5.1f, V3(0, 0, 1), 2);
    front(V3(-289, 0, 838), V3(-289, 0, 856), 4.2f, 9.3f, 3.6f, 5.1f, V3(-1, 0, 0), 2);
    front(V3(286, 0, 838), V3(286, 0, 856), 4.2f, 9.3f, 3.6f, 5.1f, V3(1, 0, 0), 2);
    metal(.60f, .62f, .64f);
    for (int k = 0; k < 22; k++) block(-280 + k * 26.f, 843, -272 + k * 26.f, 850, 10.6f, 12);
    concrete(.98f);
    block(-53, 856, 195, 862, 0, HALL_ROOF);
    // the domestic terminal
    concrete(1.05f);
    block(201, 866, 282, 946, 0, 1);
    block(200, 865, 283, 947, 8.6f, 9.8f);
    front(V3(201, 0, 866), V3(282, 0, 866), 1, 8.6f, 3.4f, 3.8f, V3(0, 0, -1), 0);
    front(V3(201, 0, 946), V3(282, 0, 946), 1, 8.6f, 3.4f, 3.8f, V3(0, 0, 1), 0);
    front(V3(201, 0, 866), V3(201, 0, 946), 1, 8.6f, 3.4f, 3.8f, V3(-1, 0, 0), 0);
    front(V3(282, 0, 866), V3(282, 0, 946), 1, 8.6f, 3.4f, 3.8f, V3(1, 0, 0), 0);
    metal(.05f, .36f, .62f);  // its long blue roof over the drive
    block(208, 947, 272, 957.5f, 6.4f, 6.8f);
    metal(.75f, .24f, .12f);
    block(228, 957.5f, 251, 966, 4.6f, 4.9f);
    white(.9f);
    for (int k = 0; k < 9; k++) block(209.5f + k * 7.6f, 956.6f, 209.9f + k * 7.6f, 957.f, 0, 6.4f);
    for (float u : {228.6f, 250.f}) block(u, 965.2f, u + .4f, 965.6f, 0, 4.6f);
    metal(.62f, .05f, .05f);
    blockText("DOMESTIC TERMINAL", V3(241, 10.2f, 947.1f), right, V3(0, 1, 0), V3(0, 0, 1), 2.0f);
    // the ramps of the old car park
    for (int k = 0; k < 3; k++) {
        concrete(.95f);
        block(-148, 962, -91, 1083, k * 3.2f + 2.8f, k * 3.2f + 3.2f);
        white(.92f);
        slab(V3(-148, 0, 962), V3(-148, 0, 1083), .1f, k * 3.2f + 3.2f, k * 3.2f + 4.1f);
        slab(V3(-91, 0, 962), V3(-91, 0, 1083), .1f, k * 3.2f + 3.2f, k * 3.2f + 4.1f);
        slab(V3(-148, 0, 1083), V3(-91, 0, 1083), .1f, k * 3.2f + 3.2f, k * 3.2f + 4.1f);
        slab(V3(-148, 0, 962), V3(-91, 0, 962), .1f, k * 3.2f + 3.2f, k * 3.2f + 4.1f);
    }
}
// The new control tower: two drums of dark glass, one above the other, beside a white office block of four storeys.
static const float TOWER_U = 219, TOWER_V = 1003;
static void tower() {
    const float U = TOWER_U, V = TOWER_V;
    white(.98f);
    cylinder(U, 0, V, 4.3f, 4.1f, 17, 24);
    static const float RING[][3] = {{17, 4.6f, 5.2f}, {24.8f, 5.6f, 5.9f}, {27, 5.0f, 5.4f}, {35.6f, 6.4f, 6.4f}};
    for (int d = 0; d < 2; d++) {
        const float *a = RING[d * 2], *b = RING[d * 2 + 1];
        const int N = 16;
        for (int i = 0; i < N; i++) {
            float x = i * 2 * PI / N, y = x + 2 * PI / N;
            V3 e(std::cos(x), 0, std::sin(x)), f(std::cos(y), 0, std::sin(y)), out = norm(e + f), o(U, 0, V);
            for (int k = 0; k < 3; k++) {  // the glass leans outwards in three steps
                float r = mix(a[2], b[1], (k + .5f) / 3), y0 = mix(a[0], b[0], k / 3.f), y1 = mix(a[0], b[0], (k + 1) / 3.f);
                pane(o + e * r, o + f * r, y0 + .2f, y1, out, 3);
                metal(.13f, .20f, .21f);
                slab(o + e * r, o + f * r, .08f, y1 - .08f, y1 + .12f);
            }
            metal(.30f, .38f, .40f);
            V3 p = o + e * mix(a[2], b[1], .5f), q = p + f * .01f;
            slab(p - (f - e) * .06f, p + (f - e) * .06f, .1f, a[0], b[0]);
            (void)q;
        }
        white();
        cylinder(U, a[0] - .5f, V, a[2] + .3f, a[2] + .3f, .7f, 24);
        cylinder(U, b[0], V, b[1] + .5f, b[1] + .5f, .7f, 24);
    }
    metal(.12f, .17f, .19f);
    cylinder(U, 25.4f, V, 4.7f, 4.7f, 1.4f, 24);
    metal(.72f, .73f, .74f);
    for (int i = 0; i < 14; i++) {  // the railing on top
        float x = i * PI / 7, y = x + PI / 7;
        slab(V3(U + std::cos(x) * 6.6f, 0, V + std::sin(x) * 6.6f), V3(U + std::cos(y) * 6.6f, 0, V + std::sin(y) * 6.6f), .03f, 37.2f, 37.3f);
        block(U + std::cos(x) * 6.6f - .03f, V + std::sin(x) * 6.6f - .03f, U + std::cos(x) * 6.6f + .03f, V + std::sin(x) * 6.6f + .03f, 36.3f, 37.3f);
    }
    metal(.80f, .20f, .14f);
    cylinder(U + 2, 36.3f, V, .10f, .05f, 7, 6);
    cylinder(U - 3, 36.3f, V + 1, .06f, .04f, 4, 6);
    // the office block
    const float u0 = 228, u1 = 251, v0 = 970, v1 = 1024, H = 16.8f;
    metal(.17f, .18f, .20f);
    block(u0 + 1.2f, v0 + 1.2f, u1 - 1.2f, v1 - 1.2f, 0, 3.4f);
    white(.97f);
    block(u0, v0, u1, v1, 3.4f, 4.0f);
    block(u0, v0, u1, v1, H - .9f, H);
    metal(.20f, .22f, .25f);
    block(u0 + 2, v0 + 12, u0 + 11, v1 - 14, H, H + 3.2f);
    white();
    for (int k = 0; k < 2; k++) cylinder(u1 - 5, H, v0 + 8 + k * 6.f, 1.5f, .3f, 1.6f, 12);
    for (int s = 0; s < 2; s++) {  // the long sides: white panels and windows, set off from floor to floor
        float u = s ? u1 : u0;
        V3 out(s ? 1.f : -1.f, 0, 0);
        for (int f = 0; f < 3; f++) {
            float y0 = 4 + f * 3.97f, y1 = y0 + 3.97f;
            white(.97f);
            slab(V3(u, 0, v0), V3(u, 0, v1), .2f, y1 - .55f, y1);
            for (int k = 0; k < 18; k++) {
                float a = v0 + k * 3.f, b = a + 3;
                if ((k * 5 + f * 3) % 7 < 3) {
                    white(.93f);
                    slab(V3(u - out.x * .1f, 0, a), V3(u - out.x * .1f, 0, b), .15f, y0, y1 - .55f);
                } else
                    pane(V3(u - out.x * .25f, 0, a), V3(u - out.x * .25f, 0, b), y0, y1 - .55f, out, 0);
                white(1.0f);
                slab(V3(u, 0, a - .12f), V3(u, 0, a + .12f), .22f, y0, y1);
            }
        }
        for (int k = 0; k < 2; k++) {  // the short sides: a white wall with half a round window
            float v = k ? v1 : v0;
            V3 o(0, 0, k ? 1.f : -1.f);
            if (s) continue;
            white(.96f);
            slab(V3(u0, 0, v), V3(u1, 0, v), .2f, 4.0f, H - .9f);
            for (int i = 0; i < 12; i++) {
                float t = (i + .5f) / 12, h = 9.6f * std::sqrt(1 - (1 - t) * (1 - t));
                pane(V3(u1 - 13 + i, 0, v + o.z * .22f), V3(u1 - 12 + i, 0, v + o.z * .22f), 5.2f, 5.2f + h, o, 0);
            }
            for (int f = 1; f < 3; f++) block(u1 - 13, std::min(v, v + o.z * .4f), u1 - 1, std::max(v, v + o.z * .4f), 4 + f * 3.97f - .3f, 4 + f * 3.97f + .1f);
        }
    }
}

// ---------- hangars and the cargo hall ----------
static void hangar(float u0, float v0, float u1, float v1, float high, V3 paint, const char *name) {  // doors towards the apron, where v is smaller
    float m = (u0 + u1) / 2, r = (u1 - u0) / 2;
    material(MAT_RUST);
    col(paint);
    slab(V3(u0, 0, v0), V3(u0, 0, v1), .2f, 0, high);
    slab(V3(u1, 0, v0), V3(u1, 0, v1), .2f, 0, high);
    slab(V3(u0, 0, v1), V3(u1, 0, v1), .2f, 0, high);
    for (int i = 0; i < 12; i++) {  // a round roof
        float a = i * PI / 12, b = a + PI / 12, up = std::min(7.f, r * .24f);
        V3 p(m - std::cos(a) * (r + .6f), high + std::sin(a) * up, 0), q(m - std::cos(b) * (r + .6f), high + std::sin(b) * up, 0);
        glColor3f(.70f, .72f, .74f);
        quadOut(p + V3(0, 0, v0 - 1), q + V3(0, 0, v0 - 1), q + V3(0, 0, v1 + .5f), p + V3(0, 0, v1 + .5f), V3(m, 0, (v0 + v1) / 2));
        col(paint, .95f);
        for (float v : {v0, v1}) quadOut(V3(p.x, high - .1f, v), V3(q.x, high - .1f, v), q + V3(0, 0, v), p + V3(0, 0, v), V3(m, high, (v0 + v1) / 2));
    }
    int n = std::max(4, (int)((u1 - u0) / 9));
    for (int i = 0; i < n; i++) {  // sliding doors, one of them open
        if (i == n / 2) continue;
        float a = mix(u0 + .8f, u1 - .8f, (float)i / n), b = mix(u0 + .8f, u1 - .8f, (i + 1.f) / n);
        metal(i % 2 ? .66f : .72f, i % 2 ? .69f : .75f, i % 2 ? .72f : .78f);
        slab(V3(a, 0, v0 - .3f * (i % 2)), V3(b, 0, v0 - .3f * (i % 2)), .12f, 0, high - 1);
        pane(V3(a + 1, 0, v0 - .3f * (i % 2) - .14f), V3(b - 1, 0, v0 - .3f * (i % 2) - .14f), high * .55f, high * .72f, V3(0, 0, -1), 1);
    }
    material(MAT_RUST);
    col(paint, .9f);
    slab(V3(u0, 0, v0), V3(u1, 0, v0), .3f, high - 1, high + .1f);
    if (!name) return;
    metal(.95f, .95f, .95f);
    blockText(name, V3(m, high + .4f, v0 - 1.05f), V3(onRight ? -1.f : 1.f, 0, 0), V3(0, 1, 0), V3(0, 0, -1), std::min(3.f, r * .10f));
}
static const float HANGARS[][5] = {{-1897, 678, -1856, 719, 13}, {-1897, 726, -1856, 767, 13}, {-1897, 774, -1856, 811, 13}, {-1766, 825, -1720, 878, 15}, {-1713, 825, -1666, 878, 15},
                                   {-1580, 883, -1462, 957, 21}, {-1456, 883, -1340, 957, 21}, {-1334, 883, -1218, 957, 21}, {-1210, 836, -1080, 946, 26}, {-1048, 885, -900, 950, 17}, {-794, 838, -696, 928, 22}};
static void hangars() {
    static const char *const NAME[] = {0, 0, 0, 0, 0, "HANGAR 1", 0, "HANGAR 2", "HANGAR 3", 0, "HANGAR 4"};
    for (size_t i = 0; i < sizeof HANGARS / sizeof *HANGARS; i++) {
        const float *h = HANGARS[i];
        hangar(h[0], h[1], h[2], h[3], h[4], i % 3 == 0 ? V3(.74f, .78f, .80f) : i % 3 == 1 ? V3(.62f, .72f, .78f) : V3(.80f, .78f, .72f), NAME[i]);
    }
    // cargo
    material(MAT_RUST);
    glColor3f(.70f, .74f, .78f);
    block(-596, 882, -356, 967, 0, 11);
    glColor3f(.60f, .62f, .64f);
    block(-598, 876, -354, 969, 11, 12);
    for (int i = 0; i < 20; i++) {
        metal(i % 3 ? .78f : .30f, i % 3 ? .76f : .42f, i % 3 ? .70f : .60f);
        block(-590 + i * 11.8f, 881.7f, -583 + i * 11.8f, 882, .2f, 5.4f);
    }
    metal(.95f, .95f, .95f);
    blockText("AIR CARGO", V3(-476, 7, 881.6f), V3(onRight ? -1.f : 1.f, 0, 0), V3(0, 1, 0), V3(0, 0, -1), 2.6f);
    Rng g(91);
    g.next();
    for (int i = 0; i < 60; i++) {  // containers and pallets in front of it
        static const V3 C[] = {V3(.75f, .77f, .79f), V3(.20f, .34f, .52f), V3(.60f, .20f, .15f), V3(.70f, .66f, .55f)};
        float u = -590 + g.f() * 230, v = 866 + g.i(4) * 3.2f;
        material(MAT_CLEANPAINT);
        col(C[g.i(4)]);
        block(u, v, u + 2.4f, v + 2, .3f, 1.6f + g.i(2) * .9f);
    }
}

// ---------- the apron ----------
static void bridge(const Stand &s) {  // from the building to the second door
    const PlaneSpec &p = PLANE_SPECS[s.kind];
    V3 d = planeDoor(s.kind, p.wheels > 2 ? 1 : 0);
    float wall = s.v < 900 ? 838 : 1051, side = -1;                           // the left of an aeroplane that looks at the building
    V3 end(s.u + side * d.x - .15f, d.y, s.v + d.z), turn(s.bridge, 0, wall - 10), foot(s.bridge, 0, wall + .5f);
    float y = d.y - .1f, up = std::max(y, 4.4f);
    white();
    slab(foot, turn, 1.5f, up - .25f, up + 2.7f);
    cylinder(turn.x, up - .5f, turn.z, 2.3f, 2.3f, 3.5f, 16);
    concrete();
    cylinder(turn.x, 0, turn.z, .6f, .6f, up - .4f, 12);
    V3 cab = end + V3(-2.6f, 0, 0);
    cab.y = 0;
    V3 a = turn, b = cab, f = norm(V3(b.x - a.x, 0, b.z - a.z)), l(-f.z, 0, f.x);
    float L = dist2d(a.x, a.z, b.x, b.z);
    for (int k = 0; k < 2; k++) {  // two tunnels, one slides into the other
        V3 s0 = mix(a, b, k ? .46f : .05f), s1 = mix(a, b, k ? 1.f : .54f);
        float w = k ? 1.35f : 1.55f, y0 = mix(up, y, k ? .5f : .05f), y1 = mix(up, y, k ? 1.f : .54f), h = k ? 2.45f : 2.75f;
        V3 q[8];
        for (int i = 0; i < 8; i++) q[i] = (i & 1 ? s1 : s0) + l * (i & 2 ? w : -w) + V3(0, (i & 1 ? y1 : y0) + (i & 4 ? h : -.25f), 0);
        V3 in = (q[0] + q[7]) * .5f;
        static const int F[6][4] = {{0, 1, 3, 2}, {4, 5, 7, 6}, {0, 1, 5, 4}, {2, 3, 7, 6}, {0, 2, 6, 4}, {1, 3, 7, 5}};
        metal(.90f, .91f, .92f);
        for (const int *e : F) quadOut(q[e[0]], q[e[1]], q[e[2]], q[e[3]], in);
        for (int i = -1; i <= 1; i += 2) {  // windows along it
            int n = std::max(1, (int)(L * .45f / 2.2f));
            for (int j = 0; j < n; j++) {
                float t0 = (j + .15f) / n, t1 = (j + .85f) / n;
                V3 g0 = mix(s0, s1, t0) + l * (i * (w + .02f)), g1 = mix(s0, s1, t1) + l * (i * (w + .02f));
                material(MAT_GLASS);
                glColor3f(.12f, .18f, .22f);
                float h0 = mix(y0, y1, t0), h1 = mix(y0, y1, t1);
                V3 o = l * (float)i;
                glNormal3f(o.x, 0, o.z);
                glVertex3f(g0.x, h0 + .9f, g0.z);
                glVertex3f(g1.x, h1 + .9f, g1.z);
                glVertex3f(g1.x, h1 + 1.95f, g1.z);
                glVertex3f(g0.x, h0 + 1.95f, g0.z);
            }
        }
    }
    metal(.80f, .81f, .82f);
    cylinder(cab.x, y - .3f, cab.z, 1.9f, 1.9f, 2.9f, 14);
    metal(.16f, .17f, .18f);
    block(std::min(cab.x, end.x), end.z - 1.5f, std::max(cab.x, end.x), end.z + 1.5f, y - .15f, y + 2.7f);
    V3 leg = mix(a, b, .80f);
    metal(.55f, .57f, .60f);
    for (int k = -1; k <= 1; k += 2) block(leg.x + l.x * k * 1.3f - .16f, leg.z + l.z * k * 1.3f - .16f, leg.x + l.x * k * 1.3f + .16f, leg.z + l.z * k * 1.3f + .16f, .4f, mix(up, y, .8f));
    slab(leg - l * 1.7f, leg + l * 1.7f, .35f, .35f, .95f);
    material(MAT_PLAIN);
    glColor3f(.07f, .07f, .07f);
    for (int k = -1; k <= 1; k += 2) block(leg.x + l.x * k * 1.7f - .5f, leg.z + l.z * k * 1.7f - .5f, leg.x + l.x * k * 1.7f + .5f, leg.z + l.z * k * 1.7f + .5f, 0, 1);
}
static void wheels(float u0, float v0, float u1, float v1, float r) {
    material(MAT_PLAIN);
    glColor3f(.07f, .07f, .07f);
    for (float u : {u0, u1})
        for (float v : {v0, v1}) block(u - .14f, v - r, u + .14f, v + r, 0, r * 2);
}
static void service(const Stand &s, Rng &g) {  // the vehicles around a parked aeroplane
    const PlaneSpec &p = PLANE_SPECS[s.kind];
    float right = s.u + p.bodyW / 2, n = s.v;
    // the tug in front of the nose wheel
    metal(.92f, .70f, .08f);
    block(s.u - 1.3f, n + 1.5f, s.u + 1.3f, n + 6.5f, .45f, 1.35f);
    material(MAT_GLASS);
    glColor3f(.10f, .13f, .15f);
    block(s.u - 1.1f, n + 4.4f, s.u + 1.1f, n + 6, 1.35f, 2.2f);
    metal(.30f, .31f, .33f);
    block(s.u - .1f, n - p.noseGear, s.u + .1f, n + 1.6f, .35f, .5f);
    wheels(s.u - 1.2f, n + 2.5f, s.u + 1.2f, n + 5.6f, .5f);
    // a train of baggage carts, and the belt at the front hold
    float hold = n - p.length * .235f;
    for (int k = 0; k < 4; k++) {
        float v = hold - 5 + k * 3.4f, u = right + 7.5f;
        metal(.62f, .64f, .66f);
        block(u - .85f, v, u + .85f, v + 2.6f, .45f, .6f);
        block(u - .85f, v, u + .85f, v + .08f, .6f, 1.9f);
        block(u - .9f, v, u + .9f, v + 2.6f, 1.9f, 1.98f);
        static const V3 BAG[] = {V3(.15f, .15f, .18f), V3(.45f, .10f, .12f), V3(.12f, .25f, .45f), V3(.35f, .30f, .20f)};
        for (int b = 0; b < 6; b++) {
            col(BAG[g.i(4)]);
            float bu = u - .6f + (b % 2) * .6f, bv = v + .3f + (b / 2) * .75f;
            block(bu, bv, bu + .5f, bv + .62f, .6f, 1.0f + g.f() * .7f);
        }
        wheels(u - .7f, v + .4f, u + .7f, v + 2.2f, .22f);
    }
    metal(.92f, .92f, .90f);
    float top = p.belly + .6f;
    V3 a(right + 5.2f, .9f, hold), b(right - .3f, top, hold), w(0, 0, .5f), y(0, .25f, 0);
    quadOut(a - w, b - w, b + w, a + w, a - V3(0, 5, 0));
    quadOut(a - w - y, b - w - y, b - w, a - w, a + w);
    quadOut(a + w - y, b + w - y, b + w, a + w, a - w);
    block(right + 1.5f, hold - .9f, right + 5.6f, hold + .9f, .4f, .95f);
    wheels(right + 2.2f, hold - .8f, right + 4.8f, hold + .8f, .32f);
    // the caterer's lorry at the last door on the right
    int last = p.wheels == 6 ? 4 : p.wheels == 4 ? 3 : 1;
    float cv = n - p.door[last], sill = planeDoor(s.kind, last).y;
    metal(.93f, .94f, .95f);
    block(right + .5f, cv - 1.25f, right + 6.8f, cv + 1.25f, sill - .1f, sill + 2.3f);
    metal(.35f, .37f, .40f);
    block(right + .6f, cv - .9f, right + 6.6f, cv + .9f, 1.0f, 1.3f);
    slab(V3(right + 1, 0, cv - .8f), V3(right + 1.3f, 0, cv - .8f), .1f, 1.2f, sill);
    slab(V3(right + 6, 0, cv + .8f), V3(right + 6.3f, 0, cv + .8f), .1f, 1.2f, sill);
    metal(.10f, .30f, .55f);
    block(right + 7, cv - 1.15f, right + 8.8f, cv + 1.15f, .7f, 2.5f);
    wheels(right + 2, cv - 1.1f, right + 8, cv + 1.1f, .48f);
    // cones at the wing tips and engines
    for (float c : {-p.span / 2, -p.engine, p.engine, p.span / 2}) {
        metal(.95f, .35f, .05f);
        cylinder(s.u + c, 0, n - p.wing - std::fabs(c) * .7f + (std::fabs(c) < 12 ? 5 : -2), .2f, .04f, .7f, 8);
    }
    if (s.bridge != 0) return;
    // passenger stairs where there is no bridge
    V3 d = planeDoor(s.kind, 0);
    float dv = n + d.z, du = s.u - d.x;
    metal(.92f, .92f, .92f);
    for (int k = 0; k < 14; k++) block(du - .9f - k * .42f, dv - .8f, du - .4f - k * .42f, dv + .8f, d.y * (1 - (k + 1) / 14.f), d.y * (1 - k / 14.f) - .02f);
    for (int e = -1; e <= 1; e += 2) {
        V3 t0(du - .3f, d.y, dv + e * .85f), t1(du - 6.3f, .2f, dv + e * .85f), h(0, 1.0f, 0);
        quadOut(t0, t1, t1 + h, t0 + h, V3(du, 0, dv));
    }
}
static void lightMast(float u, float v) {
    metal(.70f, .72f, .74f);
    cylinder(u, 0, v, .38f, .16f, 24, 8);
    block(u - 2, v - .3f, u + 2, v + .3f, 23.6f, 24.2f);
    material(MAT_LAMP);
    glColor3f(.98f, .95f, .84f);
    for (int k = -2; k <= 2; k++) block(u + k * .8f - .3f, v - .55f, u + k * .8f + .3f, v - .3f, 23.6f, 24.1f);
}
static std::vector<V3> masts;
static void apron() {
    Rng g(12);
    g.next();
    for (int i = 0; i < STAND_COUNT; i++) {
        if (STANDS[i].bridge != 0) bridge(STANDS[i]);
        service(STANDS[i], g);
    }
    for (const V3 &m : masts) lightMast(m.x, m.z);
    // the sock that shows the wind, and the radar
    metal(.85f, .85f, .85f);
    cylinder(-1250, 0, 110, .1f, .06f, 6, 6);
    metal(.95f, .40f, .05f);
    V3 a(-1250, 5.8f, 110), b(-1246.6f, 5.3f, 111);
    for (int i = 0; i < 8; i++) {
        float t = i * PI / 4, q = t + PI / 4;
        V3 p(0, std::cos(t) * .45f, std::sin(t) * .45f), r(0, std::cos(q) * .45f, std::sin(q) * .45f);
        quadOut(a + p, b + p * .4f, b + r * .4f, a + r, (a + b) * .5f);
    }
}
// A concrete wall with a coil of wire on top runs around the field. It leaves out every street and building.
struct Panel {
    V3 a, b;
};
static std::vector<Panel> panels;
static void fence() {
    for (const Panel &p : panels) {
        concrete(.94f);
        slab(p.a, p.b, .08f, 0, 2.3f);
        slab(p.a - norm(p.b - p.a) * .13f, p.a + norm(p.b - p.a) * .13f, .14f, 0, 2.5f);
        metal(.55f, .57f, .58f);
        for (int k = 0; k < 3; k++) slab(p.a, p.b, .012f, 2.55f + k * .16f, 2.575f + k * .16f);
    }
}

// ---------- lights in the ground ----------
struct Bulb {
    V3 p;  // u, y, v
    V3 c;
    float size;
    int way;  // seen only by those who come towards +u (1) or -u (-1), 0 by all
};
static std::vector<Bulb> bulbs;
static void addBulbs() {
    bulbs.clear();
    auto add = [&](float u, float v, V3 c, float size, int way = 0, float y = .35f) {
        Bulb b = {V3(u, y, v), c, size, way};
        bulbs.push_back(b);
    };
    const V3 W(1, .95f, .80f), G(.15f, 1, .40f), R(1, .15f, .08f), B(.20f, .40f, 1), Y(1, .75f, .2f);
    for (float u = -1570; u <= 1571; u += 60)
        for (int k = -1; k <= 1; k += 2) add(u, k * 24.5f, std::fabs(u) > 1100 ? Y : W, .5f);
    for (float u = -1590; u <= 1590; u += 30) add(u, 0, W, .28f, 0, .1f);
    for (int e = -1; e <= 1; e += 2) {
        for (float v = -24; v <= 24; v += 3) {
            add(e * 1602.f, v, G, .5f, -e);
            add(e * 1603.f, v, R, .5f, e);
        }
        for (int k = 1; k <= 14; k++) {  // the way in, on posts
            for (int i = -2; i <= 2; i++) add(e * (1602.f + k * 60), i * 1.1f, V3(1, 1, .95f), .5f, -e, .8f);
            if (k == 5)
                for (int i = -9; i <= 9; i++) add(e * (1602.f + k * 60), i * 2.4f, V3(1, 1, .95f), .5f, -e, .8f);
        }
        for (int k = 0; k < 4; k++) add(e * 1290.f, -(38 + k * 9.f), k < 2 ? R : V3(1, 1, 1), .8f, -e, .9f);  // the right glide path: two red, two white
    }
    auto line = [&](float u0, float v0, float u1, float v1) {
        int n = std::max(1, (int)(dist2d(u0, v0, u1, v1) / 30));
        for (int i = 0; i <= n; i++) {
            float t = (float)i / n, du = (u1 - u0), dv = (v1 - v0), l = std::sqrt(du * du + dv * dv);
            for (int k = -1; k <= 1; k += 2) add(mix(u0, u1, t) - dv / l * 12.5f * k, mix(v0, v1, t) + du / l * 12.5f * k, B, .34f);
        }
    };
    line(-1550, 549, 1550, 549);
    line(-1588, 60, -1589, 520);
    line(1592, 60, 1592, 510);
    line(1068, 300, 1068, 500);
    line(723, 0, 977, 150);
    line(1, 200, 1, 690);
    line(-1067, 320, -1067, 530);
}

// ---------- the timetable ----------
struct Pose {
    V3 p;  // u, y, v of the nose
    float yaw, pitch, roll;  // yaw: angle of the heading from +u towards +v
    float gear, flaps, speed, thrust;
};
static std::vector<Pose> track;  // one round: in from the north-west, back along the taxiway, out to the south-east and around
static const float STEP_T = .25f;
static float roundTime;
struct Mover {
    int kind, livery;
    float phase;
    Pose now;
};
static std::vector<Mover> movers;
static void makeTrack() {
    // corners of the way of the nose wheel, with the speed wished for there and the height
    struct Mark {
        float u, v, y, speed;
    };
    static const Mark WAY[] = {
        {-9400, 0, 400, 78}, {-7000, 0, 283, 76}, {-3000, 0, 73, 72}, {-1760, 0, 9.5f, 71}, {-1500, 0, 2.2f, 69}, {-1250, 0, 0, 66}, {-700, 0, 0, 46}, {0, 0, 0, 24}, {500, 0, 0, 14}, {723, 0, 0, 12}, {871, 81, 0, 12}, {946, 126, 0, 11},
        {997, 167, 0, 10}, {1034, 218, 0, 9}, {1052, 258, 0, 9}, {1062, 290, 0, 9}, {1068, 329, 0, 9}, {1069, 385, 0, 9}, {1069, 470, 0, 6}, {1064, 506, 0, 5}, {1050, 532, 0, 5}, {1026, 546, 0, 5}, {990, 549, 0, 9}, {700, 549, 0, 13},
        {-1000, 549, 0, 13}, {-1450, 549, 0, 9}, {-1540, 549, 0, 5}, {-1566, 541, 0, 5}, {-1583, 522, 0, 5}, {-1589, 495, 0, 7}, {-1589, 330, 0, 10}, {-1588, 120, 0, 6}, {-1585, 62, 0, 4}, {-1569, 33, 0, 4}, {-1545, 13, 0, 4}, {-1510, 2, 0, 3},
        {-1480, 0, 0, 1.2f}, {-1475, 0, 0, 1.0f}, {-1440, 0, 0, 14}, {-1200, 0, 0, 44}, {-500, 0, 0, 74}, {-100, 0, 0, 82}, {250, 0, 6, 86}, {900, 0, 75, 90}, {2500, 0, 290, 98}, {6000, 0, 760, 115}, {9500, 0, 1100, 130}};
    track.clear();
    const int N = sizeof WAY / sizeof *WAY;
    std::vector<V3> pts;  // rounded corners
    std::vector<float> sp;
    for (int i = 0; i + 1 < N; i++) {
        const Mark &a = WAY[std::max(0, i - 1)], &b = WAY[i], &c = WAY[i + 1], &d = WAY[std::min(N - 1, i + 2)];
        float L = dist2d(b.u, b.v, c.u, c.v);
        int n = std::max(2, (int)(L / 4));
        bool straight = b.v == c.v;
        for (int k = 0; k < n; k++) {
            float t = (float)k / n, t2 = t * t, t3 = t2 * t;
            auto curve = [&](float p0, float p1, float p2, float p3, float l0, float l1, float l2) {
                float m1 = L * ((p1 - p0) / std::max(l0, 1.f) * l1 + (p2 - p1) / std::max(l1, 1.f) * l0) / std::max(l0 + l1, 1.f), m2 = L * ((p2 - p1) / std::max(l1, 1.f) * l2 + (p3 - p2) / std::max(l2, 1.f) * l1) / std::max(l1 + l2, 1.f);
                return p1 * (2 * t3 - 3 * t2 + 1) + m1 * (t3 - 2 * t2 + t) + p2 * (-2 * t3 + 3 * t2) + m2 * (t3 - t2);
            };
            float l0 = dist2d(a.u, a.v, b.u, b.v), l2 = dist2d(c.u, c.v, d.u, d.v);
            V3 p(curve(a.u, b.u, c.u, d.u, l0, L, l2), std::max(0.f, curve(a.y, b.y, c.y, d.y, l0, L, l2)), straight ? b.v : curve(a.v, b.v, c.v, d.v, l0, L, l2));
            if (b.y == 0 && c.y == 0) p.y = 0;
            pts.push_back(p);
            sp.push_back(mix(b.speed, c.speed, t));
        }
    }
    float yaw = 0;
    V3 at = pts[0];
    size_t i = 0;
    float in = 0;
    while (i + 1 < pts.size()) {
        Pose q;
        V3 f = pts[i + 1] - pts[i];
        float L = len(f), v = std::max(.8f, mix(sp[i], sp[i + 1], in / std::max(L, .01f)));
        at = mix(pts[i], pts[i + 1], in / std::max(L, .01f));
        float want = std::atan2(f.z, f.x), by = wrapPi(want - yaw);
        yaw = wrapPi(yaw + clampf(by, -.22f * STEP_T, .22f * STEP_T) * (at.y > 1 || v > 30 ? .5f : 1));
        q.p = at;
        q.yaw = yaw;
        q.speed = v;
        q.roll = 0;
        float climb = std::atan2(f.y, std::max(.1f, std::sqrt(f.x * f.x + f.z * f.z)));
        bool out = at.x > -1000 && v > 60 && i > pts.size() / 2;
        q.pitch = out ? smooth(-160, 60, at.x) * .13f + climb * .6f * smooth(0, 900, at.x) : i < pts.size() / 2 && (at.y > 0 || at.x < -900) && v > 50 ? mix(.045f, .085f, smooth(12, 1, at.y)) * smooth(-1000, -1200, at.x) : 0;
        q.gear = out ? 1 - smooth(20, 70, at.y) : smooth(395, 330, at.y);
        q.flaps = out || i > pts.size() * 2 / 3 ? .35f * (1 - smooth(150, 350, at.y)) : at.x < -200 || at.y > 0 ? 1 : 1 - smooth(-200, 600, at.x);
        q.thrust = out || (i > pts.size() / 2 && v > 6 && at.x > -1470 && std::fabs(at.z) < 1) ? 1.f : at.y > 0 ? .45f : v > 25 ? .7f : .2f;
        track.push_back(q);
        for (float go = v * STEP_T; go > 0 && i + 1 < pts.size();) {
            float rest = len(pts[i + 1] - pts[i]) - in;
            if (go < rest) {
                in += go;
                go = 0;
            } else {
                go -= rest;
                in = 0;
                i++;
            }
        }
    }
    roundTime = track.size() * STEP_T + 60;  // a minute out of sight
}
static Pose poseAt(float t) {
    float k = t / STEP_T;
    size_t i = (size_t)k;
    if (i + 1 >= track.size()) {
        Pose far = track.back();
        far.p.y = 5000;
        return far;
    }
    const Pose &a = track[i], &b = track[i + 1];
    float f = k - i;
    Pose q = a;
    q.p = mix(a.p, b.p, f);
    q.yaw = a.yaw + wrapPi(b.yaw - a.yaw) * f;
    q.pitch = mix(a.pitch, b.pitch, f);
    q.gear = mix(a.gear, b.gear, f);
    q.flaps = mix(a.flaps, b.flaps, f);
    q.speed = mix(a.speed, b.speed, f);
    q.thrust = mix(a.thrust, b.thrust, f);
    return q;
}
static float worldYaw(float along) {  // of a heading measured from +u towards +v
    V3 f = airfield.u * std::cos(along) + airfield.v * std::sin(along);
    return std::atan2(f.x, f.z);
}
void airportUpdate(float time) {
    if (!airfield.on) return;
    static const float ahead = std::getenv("PLANES") ? (float)std::atof(std::getenv("PLANES")) : 0;  // for test pictures
    time += ahead;
    for (Mover &m : movers) m.now = poseAt(std::fmod(time + m.phase, roundTime));
}

// ---------- putting it into the world ----------
static void solid(float u0, float v0, float u1, float v1, float h, bool big = true) {
    V3 m = airfield.at((u0 + u1) / 2, (v0 + v1) / 2);
    float hu = (u1 - u0) / 2, hv = (v1 - v0) / 2;
    addSolid(m.x - hu, m.z - hv, m.x + hu, m.z + hv, h, big, airfield.u.x, airfield.u.z);
}
void airportBuild() {
    if (!airfield.on) return;
    static bool ready = false;
    if (!ready) initPlanes();
    ready = true;
    V3 r = rightOf(std::atan2(-airfield.v.x, -airfield.v.z));
    onRight = r.x * airfield.u.x + r.z * airfield.u.z > 0;
    // Terminal 3
    solid(470, 995, 525, 1162, 23);
    solid(525, 1030, 569, 1162, 23);
    solid(569, 1051, 1100, 1162, 23);
    solid(1100, 1030, 1145, 1162, 23);
    solid(1145, 995, 1200, 1162, 23);
    solid(646.5f, 1162, 1029, 1240, 23);
    for (int k = 0; k < 11; k++)
        for (float v : {1246.f, 1274.f}) solid(650.4f + k * 36.4f, v - .6f, 651.6f + k * 36.4f, v + .6f, 5.5f, false);
    for (int k = 0; k < 11; k++)
        for (float v : {1250.f, 1274.f}) solid(650.5f + k * 36.4f, v - .5f, 651.5f + k * 36.4f, v + .5f, 15, false);
    for (float u = 660; u < 1030; u += 12.3f)
        for (float v : {1291.4f, PARK_MID, 1317.f}) solid(u - .3f, v - .3f, u + .3f, v + .3f, 11, false);
    // Terminals 1 and 2, the domestic terminal, tower, cargo and hangars
    solid(-54, 860, 196, 948.6f, 13);
    for (int h = 0; h < 2; h++)
        for (int k = 0; k < HALL_BAYS; k++) {
            float u = HALLS[h][0] + (k + .5f) * (HALLS[h][1] - HALLS[h][0]) / HALL_BAYS;
            solid(u - .6f, COLUMN_ROW - .6f, u + .6f, COLUMN_ROW + .6f, 10, false);
        }
    solid(-289, 838, 286, 862, 11);
    solid(201, 866, 282, 946, 10);
    solid(228, 970, 251, 1024, 17);
    solid(TOWER_U - 3.9f, TOWER_V - 3.9f, TOWER_U + 3.9f, TOWER_V + 3.9f, 37);
    solid(-596, 882, -356, 967, 12);
    for (const float *h : HANGARS) {
        solid(h[0] - .3f, h[1], h[0] + .3f, h[3], h[4], false);
        solid(h[2] - .3f, h[1], h[2] + .3f, h[3], h[4], false);
        solid(h[0], h[3] - .3f, h[2], h[3] + .3f, h[4], false);
        int n = std::max(4, (int)((h[2] - h[0]) / 9));
        solid(h[0], h[1] - .5f, mix(h[0] + .8f, h[2] - .8f, (n / 2) / (float)n), h[1] + .2f, h[4], false);
        solid(mix(h[0] + .8f, h[2] - .8f, (n / 2 + 1) / (float)n), h[1] - .5f, h[2], h[1] + .2f, h[4], false);
    }
    for (int i = 0; i < STAND_COUNT; i++) {
        const Stand &s = STANDS[i];
        const PlaneSpec &p = PLANE_SPECS[s.kind];
        solid(s.u - .7f, s.v - p.noseGear - .8f, s.u + .7f, s.v - p.noseGear + .8f, 3, false);
        for (int k = -1; k <= 1; k += 2) {
            float g = s.u + k * p.track / 2, e = s.u + k * p.engine, l = s.v - p.wing - p.engine * std::tan(p.sweep * PI / 180) + p.cowlLen * .7f;
            solid(g - 1, s.v - p.mainGear - 2, g + 1, s.v - p.mainGear + 2, 3, false);
            solid(e - p.cowl, l - p.cowlLen, e + p.cowl, l, 4, false);
        }
        solid(s.u - 1.4f, s.v + 1.5f, s.u + 1.4f, s.v + 6.5f, 2.3f, false);
        if (s.bridge != 0) {
            float wall = s.v < 900 ? 838 : 1051;
            solid(s.bridge - .8f, wall - 10.8f, s.bridge + .8f, wall - 9.2f, 6, false);
        }
    }
    masts.clear();
    for (float u = -280; u <= 330; u += 73) masts.push_back(V3(u + 36, 0, 831));
    for (float u = 660; u < 1130; u += 73) masts.push_back(V3(u + 3, 0, 1047));
    for (float u : {1205.f, 1297.f, 1400.f}) masts.push_back(V3(u, 0, 908));
    for (float u : {-1540.f, -1400.f, -1260.f, -1120.f, -980.f, -640.f, -500.f, -400.f}) masts.push_back(V3(u, 0, u < -1070 ? 829 : 872));
    for (const V3 &m : masts) solid(m.x - .4f, m.z - .4f, m.x + .4f, m.z + .4f, 24, false);
    // the wall around the field
    static const float LINE[][2] = {{1720, -470}, {1720, 640}, {1230, 990}, {1230, 1160}, {1206, 1164}};
    static const float BACK[][2] = {{-1960, 400}, {-1960, 40}, {-1860, -200}, {-1700, -470}, {-600, -500}, {120, -500}};
    static const float MID[][2] = {{300, 960}, {360, 985}, {464, 992}};
    panels.clear();
    auto run = [&](const float (*l)[2], int n) {
        for (int i = 0; i + 1 < n; i++) {
            V3 a(l[i][0], 0, l[i][1]), b(l[i + 1][0], 0, l[i + 1][1]);
            int k = std::max(1, (int)(len(b - a) / 5));
            for (int j = 0; j < k; j++) {
                Panel p = {mix(a, b, (float)j / k), mix(a, b, (j + 1.f) / k)};
                bool ok = true;
                for (float t : {0.f, .5f, 1.f}) {
                    V3 q = mix(p.a, p.b, t), w = airfield.at(q.x, q.z);
                    ok = ok && w.x > mapX0 && w.x < mapX1 && w.z > mapZ0 && w.z < mapZ1 && roadGap(w.x, w.z, 4) > 1.2f && !cityWater(w.x, w.z) && !insideBuilding(w.x, 1, w.z);
                }
                if (!ok) continue;
                panels.push_back(p);
                V3 m = airfield.at((p.a.x + p.b.x) / 2, (p.a.z + p.b.z) / 2), d = airfield.at(p.b.x, p.b.z) - airfield.at(p.a.x, p.a.z);
                float L = len(d);
                addSolid(m.x - L / 2, m.z - .12f, m.x + L / 2, m.z + .12f, 2.4f, false, d.x / L, d.z / L);
            }
        }
    };
    run(LINE, 5);
    run(BACK, 6);
    run(MID, 3);
    addBulbs();
    if (track.empty()) makeTrack();
    if (std::getenv("TRACE")) {
        std::printf("planes: one round takes %.0f s, %d wall panels\n", roundTime, (int)panels.size());
        for (float t = 0; t < roundTime; t += 10) {
            Pose q = poseAt(t);
            std::printf("%4.0f s u %6.0f v %4.0f y %4.0f speed %3.0f pitch %.2f yaw %.2f\n", t, q.p.x, q.p.z, q.p.y, q.speed, q.pitch, q.yaw);
        }
    }
    flyersBuild();
    if (!flyers.empty() && !spawnPlaces.empty()) {  // one more entry for the menu of places
        V3 q = airfield.at(flyers[0].homeU, flyers[0].homeV);
        SpawnPlace s = {"Airport and 300 Feet", "Fly a plane yourself", q.x, q.z, 255};
        size_t at = spawnPlaces.size();
        for (size_t i = 0; i < spawnPlaces.size(); i++) {
            if (spawnPlaces[i].rank == 255) at = 9999;
            if (spawnPlaces[i].group == s.group && at < 9999) at = i + 1;
        }
        if (at <= spawnPlaces.size()) spawnPlaces.insert(spawnPlaces.begin() + at, s);
    }
    movers.clear();
    static const int KIND[] = {P_789, P_77W, P_738, P_788}, LIV[] = {0, 0, 1, 2};
    for (int i = 0; i < 4; i++) {
        Mover m = {KIND[i], LIV[i], roundTime * i / 4 + 20, track[0]};
        movers.push_back(m);
    }
}
void airportDrop() {
    for (auto &m : lists)
        for (GLuint &l : m) {
            if (l) glDeleteLists(l, 1);
            l = 0;
        }
    for (auto &m : glassList)
        for (GLuint &l : m) {
            if (l) glDeleteLists(l, 1);
            l = 0;
        }
    panes.clear();
}
static void enter() {  // lists are in u, y, v
    const Airfield &a = airfield;
    float m[16] = {a.u.x, 0, a.u.z, 0, 0, 1, 0, 0, a.v.x, 0, a.v.z, 0, a.o.x, 0, a.o.z, 1};
    glPushMatrix();
    glMultMatrixf(m);
}
struct Part {
    void (*draw)();
    float u, v, r, far;
};
static const Part PARTS[] = {{terminal3, 835, 1140, 420, 2600}, {carPark, 843, 1304, 195, 900}, {terminal12, 0, 940, 330, 2300}, {tower, 235, 998, 50, 2500}, {hangars, -1150, 860, 820, 2400}, {apron, 0, 800, 1750, 1900}, {fence, 0, 100, 2100, 2200}};
static const int PART_COUNT = sizeof PARTS / sizeof *PARTS;
static void hallNames(bool night) {  // red and green letters that shine after dark
    V3 right(onRight ? 1.f : -1.f, 0, 0), up(0, 1, 0), town(0, 0, 1);
    material(MAT_LAMP);
    float k = !night ? 1.f : modern ? .38f : 1;
    V3 red = night ? V3(1.0f, .16f, .10f) : V3(.62f, .045f, .035f), green = night ? V3(.18f, .95f, .42f) : V3(.03f, .32f, .16f);
    for (int h = 0; h < 2; h++) {
        float u0 = HALLS[h][0], u1 = HALLS[h][1], m = (u0 + u1) / 2;
        V3 at(m, HALL_TOP + .5f, HALL_EDGE - .5f);
        col(red, k);
        if (h)
            blockText("HAZRAT SHAHJALAL INTERNATIONAL AIRPORT DHAKA", at, right, up, town, 1.95f);
        else
            banglaName(at, right, town, 3.0f);
        col(green, k);
        blockText(h ? "TERMINAL-1" : "TERMINAL-2", V3(m, HALL_ROOF + .45f, HALL_EDGE + .06f), right, up, town, 1.45f);
        glColor3f(.62f, .05f, .04f);
        blockText(h ? "TERMINAL-1" : "TERMINAL-2", V3(u0 + (u1 - u0) / 2, 3.0f, 948.23f), right, up, town, .42f);
        if (!night || modern) continue;
        glColor3f(.50f, .47f, .41f);  // the lamps light up the ceiling
        flat(V3(u0 - 1.4f, 0, 948.2f), V3(u1 + 1.4f, 0, 948.2f), V3(u1 + 1.4f, 0, HALL_EDGE - .1f), V3(u0 - 1.4f, 0, HALL_EDGE - .1f), HALL_ROOF - .015f, -1);
    }
}
static void signs3(bool night) {  // the names on Terminal 3
    material(MAT_LAMP);
    if (!night)
        glColor3f(.05f, .30f, .40f);
    else if (modern)
        glColor3f(.10f, .34f, .46f);
    else
        glColor3f(.35f, .85f, 1);
    V3 right(onRight ? 1.f : -1.f, 0, 0);
    blockText("HAZRAT SHAHJALAL INTERNATIONAL AIRPORT", V3(833, ROOF + 2.4f, 1290.1f), right, V3(0, 1, 0), V3(0, 0, 1), 4.6f);
    blockText("TERMINAL 3", V3(833, 16.4f, 1240.6f), right, V3(0, 1, 0), V3(0, 0, 1), 2.6f);
    blockText("HAZRAT SHAHJALAL INTERNATIONAL AIRPORT", V3(833, ROOF + 2.2f, 1053), right * -1, V3(0, 1, 0), V3(0, 0, -1), 4.2f);
}
static void glass(bool night) {
    hallNames(night);
    signs3(night);
    for (const Pane &p : panes) {
        float k = .88f + .24f * std::fmod(std::fabs(p.a.x * 1.37f + p.a.z * 2.11f + p.y0 * 3.3f), 1.f);
        static const V3 DAY[] = {V3(.34f, .46f, .50f), V3(.42f, .54f, .58f), V3(.30f, .30f, .27f), V3(.14f, .24f, .26f), V3(.26f, .29f, .29f)},
                        LIT[] = {V3(.52f, .48f, .38f), V3(.42f, .42f, .38f), V3(.50f, .40f, .25f), V3(.10f, .15f, .16f), V3(.60f, .52f, .38f)};
        if (night) {
            material(MAT_LAMP);
            col(LIT[p.tint], k * (modern ? .55f : 1.6f));
        } else {
            material(MAT_GLASS);
            col(DAY[p.tint], k);
        }
        glNormal3f(p.out.x, p.out.y, p.out.z);
        glVertex3f(p.a.x, p.y0, p.a.z);
        glVertex3f(p.b.x, p.y0, p.b.z);
        glVertex3f(p.b.x, p.y1, p.b.z);
        glVertex3f(p.a.x, p.y1, p.a.z);
    }
}
static void putPlane(V3 nose, float yaw, float pitch, int kind, int livery, float dist, float gear, float fan, float flaps, bool shadow) {
    glPushMatrix();
    glTranslatef(nose.x, nose.y, nose.z);
    glRotatef(deg(yaw), 0, 1, 0);
    if (pitch != 0) {  // around the main wheels
        glTranslatef(0, 0, -PLANE_SPECS[kind].mainGear);
        glRotatef(-deg(pitch), 1, 0, 0);
        glTranslatef(0, 0, PLANE_SPECS[kind].mainGear);
    }
    drawPlane(kind, livery, dist, gear, fan, flaps, shadow);
    glPopMatrix();
}
static bool inTheWay(const Mover &o) {  // moving planes stay out of sight where the player's plane stands
    for (const Flyer &f : flyers) {
        V3 p = airfield.at(o.now.p.x, o.now.p.z, o.now.p.y);
        if (f.gone <= 0 && len(p - f.p) < 85 && f.p.y < 60) return true;
    }
    return false;
}
void airportDraw(const View &v, float night, float time, bool shadow, int inside) {
    if (!airfield.on) return;
    lit(true);
    for (size_t i = 0; i < flyers.size(); i++) {
        const Flyer &f = flyers[i];
        float d = len(f.p - v.eye);
        if (f.gone > 0 || (int)i == inside || d > (shadow ? 260 : std::max(2600.f, v.fogEnd)) || !visible(v, f.p.x, f.p.z, 45)) continue;
        if (floorImage && d > 500) continue;
        glPushMatrix();
        placeFlyer(f);
        drawPlane(f.kind, f.livery, d, f.gear, f.fan, f.flaps, shadow);
        glPopMatrix();
    }
    V3 mid = airfield.at(0, 500);
    float near = dist2d(mid.x, mid.z, v.eye.x, v.eye.z);
    int m = modern ? 1 : 0;
    lit(true);
    if (near < 4200) {
        if (modern && !shadow && night > .3f)
            for (int k = 0; k < 11; k++) {  // under the roof of Terminal 3
                V3 p = airfield.at(651 + k * 36.4f, 1262, 14);
                if (dist2d(p.x, p.z, v.eye.x, v.eye.z) < 110) pointLight(p, 44, V3(1, .93f, .80f), 9 * night);
            }
        if (modern && !shadow && night > .3f)
            for (int k = 0; k < 14; k++) {  // under the roofs of Terminals 1 and 2
                V3 p = airfield.at(-44 + k * 18.f, 955, 7.5f);
                if (dist2d(p.x, p.z, v.eye.x, v.eye.z) < 130) pointLight(p, 26, V3(1, .93f, .80f), 6 * night);
            }
        if (modern && !shadow && night > .3f)
            for (float u : {1245.f, 1300.f, 1355.f}) {  // floodlights on the two planes that wait for the player
                V3 p = airfield.at(u, 794, 16);
                if (dist2d(p.x, p.z, v.eye.x, v.eye.z) < 170) pointLight(p, 60, V3(1, .93f, .80f), 12 * night);
            }
        if (modern && !shadow && night > .3f)
            for (const V3 &q : masts) {
                V3 p = airfield.at(q.x, q.z - 4, 17);
                if (dist2d(p.x, p.z, v.eye.x, v.eye.z) < 170) pointLight(p, 60, V3(1, .93f, .78f), 9 * night);
            }
        if (!lists[m][0]) {
            gather = panes.empty();
            for (int i = 0; i < PART_COUNT; i++) {
                lists[m][i] = glGenLists(1);
                glNewList(lists[m][i], GL_COMPILE);
                glBegin(GL_QUADS);
                PARTS[i].draw();
                glEnd();
                glEndList();
            }
            gather = false;
        }
        enter();
        bool any = false;
        for (int i = 0; i < PART_COUNT; i++) {
            const Part &p = PARTS[i];
            V3 c = airfield.at(p.u, p.v);
            float d = dist2d(c.x, c.z, v.eye.x, v.eye.z) - p.r;
            if (d > (shadow ? 260 : std::min(p.far, v.fogEnd)) || !visible(v, c.x, c.z, p.r)) continue;
            glCallList(lists[m][i]);
            any = any || i < 5;
        }
        if (any && !shadow) {
            bool lamps = night > .35f;
            GLuint &g = glassList[m][lamps];
            if (!g) {
                g = glGenLists(1);
                glNewList(g, GL_COMPILE);
                glBegin(GL_QUADS);
                glass(lamps);
                glEnd();
                glEndList();
            }
            if (lamps && !modern) glDisable(GL_LIGHTING);
            glCallList(g);
            if (lamps && !modern) glEnable(GL_LIGHTING);
        }
        glPopMatrix();
        drawParked(v, shadow);
        for (int i = 0; i < STAND_COUNT; i++) {
            const Stand &s = STANDS[i];
            V3 p = airfield.at(s.u, s.v), c = airfield.at(s.u, s.v - 33);
            float d = dist2d(c.x, c.z, v.eye.x, v.eye.z);
            if (d > (shadow ? 200 : v.fogEnd + 40) || !visible(v, c.x, c.z, 45)) continue;
            putPlane(p, worldYaw(PI / 2), 0, s.kind, s.livery, d, 1, i * .7f, 0, shadow);
        }
    }
    for (const Mover &o : movers) {
        V3 p = airfield.at(o.now.p.x, o.now.p.z, o.now.p.y);
        float d = len(p - v.eye), yaw = worldYaw(o.now.yaw);
        V3 c = p - fwdOf(yaw) * 33;
        if (o.now.p.y > 4000 || d > (shadow ? 220 : std::max(2600.f, v.fogEnd)) || !visible(v, c.x, c.z, 45)) continue;
        if ((floorImage && d > 500) || inTheWay(o)) continue;
        putPlane(p, yaw, o.now.pitch, o.kind, o.livery, d, o.now.gear, time * 9, o.now.flaps, shadow);
    }
}
static void planeGlows(const View &v, V3 nose, float yaw, float pitch, int kind, float night, float time, bool landing) {
    V3 f = fwdOf(yaw), l = rightOf(yaw) * -1;
    float mg = PLANE_SPECS[kind].mainGear;
    for (const PlaneLamp &q : planeLamps(kind)) {
        if (q.kind == 3 && !landing) continue;
        float t = std::fmod(time + kind * .31f, 1.3f);
        if ((q.kind == 1 && t > .06f && (t < .16f || t > .22f)) || (q.kind == 2 && std::fmod(time + kind * .4f, 1.1f) > .12f)) continue;
        float up = q.p.y + (q.p.z + mg) * std::sin(pitch);
        V3 p = nose + f * q.p.z + l * q.p.x + V3(0, up, 0), to = v.eye - p;
        float d = len(to);
        if (q.kind == 3 && dot(to, f) < 0) continue;
        float s = q.size * (q.kind == 3 ? std::min(3.f, 1 + d / 300) : 1 + d / 700);
        billboard(p, s, q.c, (q.kind ? .9f : .35f + .6f * night) * (q.kind == 3 ? .55f + .45f * night : 1), v.right, v.up);
        billboard(p, s * .3f, mix(q.c, V3(1, 1, 1), .5f), 1, v.right, v.up);
    }
}
void airportGlows(const View &v, float night, float time) {
    if (!airfield.on) return;
    V3 mid = airfield.at(0, 500);
    if (dist2d(mid.x, mid.z, v.eye.x, v.eye.z) < 5200) {
        float on = std::max(night, .30f);
        for (const Bulb &b : bulbs) {
            V3 p = airfield.at(b.p.x, b.p.z, b.p.y), to = v.eye - p;
            float d2 = to.x * to.x + to.z * to.z, reach = night > .3f ? 1900.f : 500.f;
            if (d2 > reach * reach) continue;
            if (b.way && (to.x * airfield.u.x + to.z * airfield.u.z) * b.way > 0) continue;
            if (dot(to, v.fwd) > 0) continue;
            float d = std::sqrt(d2), s = b.size * (1 + d / 260);
            billboard(p, s * .30f, mix(b.c, V3(1, 1, 1), .4f), on, v.right, v.up);
            if (night > .2f) billboard(p, s, b.c, .55f * night, v.right, v.up);
        }
        if (night > .2f)
            for (const V3 &m : masts) {
                V3 p = airfield.at(m.x, m.z - .7f, 23.9f);
                if (dot(v.eye - p, v.fwd) < 0) billboard(p, 4.5f, V3(1, .95f, .80f), .6f * night, v.right, v.up);
            }
        for (int i = 0; i < STAND_COUNT; i += 3) {
            V3 p = airfield.at(STANDS[i].u, STANDS[i].v);
            if (dist2d(p.x, p.z, v.eye.x, v.eye.z) < 900) planeGlows(v, p, worldYaw(PI / 2), 0, STANDS[i].kind, night, time + i, false);
        }
    }
    for (const Mover &o : movers) {
        V3 p = airfield.at(o.now.p.x, o.now.p.z, o.now.p.y);
        if (o.now.p.y > 4000 || len(p - v.eye) > 7000 || inTheWay(o)) continue;
        planeGlows(v, p, worldYaw(o.now.yaw), o.now.pitch, o.kind, night, time, o.now.p.y > 0 || std::fabs(o.now.p.z) < 60);
    }
}
void flyerGlows(const View &v, float night, float time, int inside) {
    for (size_t i = 0; i < flyers.size(); i++) {
        const Flyer &f = flyers[i];
        if (f.gone > 0 || (int)i == inside || (f.thrust < .02f && !f.air) || len(f.p - v.eye) > 5000) continue;
        for (const PlaneLamp &q : planeLamps(f.kind)) {
            if (q.kind == 3 && f.gear < .5f) continue;
            float t = std::fmod(time, 1.3f);
            if ((q.kind == 1 && t > .06f && (t < .16f || t > .22f)) || (q.kind == 2 && std::fmod(time, 1.1f) > .12f)) continue;
            V3 p = flyerPoint(f, q.p), to = v.eye - p;
            if (q.kind == 3 && dot(to, fwdOf(f.yaw)) < 0) continue;
            float s = q.size * (1 + len(to) / 700);
            billboard(p, s, q.c, q.kind ? .8f : .35f + .6f * night, v.right, v.up);
            billboard(p, s * .3f, mix(q.c, V3(1, 1, 1), .5f), 1, v.right, v.up);
        }
    }
}
float airportNoise(float x, float z, float &pan) {
    float loud = 0;
    pan = 0;
    if (!airfield.on) return 0;
    for (const Mover &o : movers) {
        V3 p = airfield.at(o.now.p.x, o.now.p.z, o.now.p.y);
        float d = std::sqrt((p.x - x) * (p.x - x) + (p.z - z) * (p.z - z) + p.y * p.y), l = (.25f + .75f * o.now.thrust) / (1 + d * d / 90000);
        loud = std::max(loud, o.now.p.y > 4000 ? 0 : l);
    }
    return loud;
}
float airportOpen(float x, float z) {
    if (!airfield.on) return 0;
    V3 d(x - airfield.o.x, 0, z - airfield.o.z);
    float u = std::fabs(dot(d, airfield.u)), v = dot(d, airfield.v);
    return smooth(2300, 1750, u) * smooth(-900, -500, v) * smooth(1330, 1040, v);
}
bool airportGround(float x, float z, bool covered) {
    if (!airfield.on) return false;
    V3 d(x - airfield.o.x, 0, z - airfield.o.z);
    float u = dot(d, airfield.u), v = dot(d, airfield.v);
    return covered ? u > 630 && u < 1036 && v > 1236 && v < 1322 : u > -1900 && u < 1260 && v > 820 && v < 1360;
}
