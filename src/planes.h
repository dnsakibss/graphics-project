// The airliners. Every one is built from its real measurements when the game starts, there are no model files.
#pragma once
#include "common.h"

enum PlaneKind { P_788, P_789, P_77W, P_738, P_KINDS };
struct PlaneSpec {
    const char *name;
    float length, span, height;  // metres, as published by Boeing
    float bodyW, bodyH, belly;   // the fuselage, and how far it hangs above the ground
    float noseGear, mainGear, track;  // the wheels: from the nose, and between the main legs
    float engine, cowl, cowlLen;      // the engines: from the middle, widest radius and length
    float wing, root, kink, tip, sweep;  // the wing: where its front edge would meet the middle, its chords, the front edge's angle
    float wingY, rise;                // height of its root and of its tip above that
    float fin, finRoot, finTip;       // the front edge of the tail at the body, and its chords
    float tailSpan;
    float door[5];                    // from the nose to the middle of each
    int wheels;                       // on each main leg
    int blades;
    float cruise;                     // m/s after take-off
};
extern const PlaneSpec PLANE_SPECS[P_KINDS];
const int LIVERIES = 4;

void initPlanes();
// The origin is on the ground under the nose. dist picks the detail, gear 1 is down and 0 is up.
void drawPlane(int kind, int livery, float dist, float gear, float fan, float flaps, bool shadow = false);
struct PlaneLamp {
    V3 p, c;
    float size;
    int kind;  // 0 steady, 1 white flash, 2 red flash, 3 landing light
};
const std::vector<PlaneLamp> &planeLamps(int kind);
V3 planeSeat(int kind);  // the captain's eyes
V3 planeDoor(int kind, int i);  // the middle of the sill of a door on the left
void blockText(const char *text, V3 at, V3 along, V3 up, V3 out, float size);  // needs glBegin(GL_QUADS)
