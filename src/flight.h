// Two airliners on the apron that the player can board and fly.
#pragma once
#include "planes.h"

struct Flyer {
    int kind, livery;
    V3 p;                        // the ground under the main wheels, or the air there
    float yaw, pitch, roll;      // pitch: nose up, roll: to the right
    float speed, vy, throttle, thrust, gear, flaps, fan, steer, pull;
    float homeU, homeV, gone;    // where it stands at first, and how long it is still away after a crash
    bool air;
};
extern std::vector<Flyer> flyers;
enum FlightEvent { F_NOTHING, F_LIFT, F_TOUCH, F_CRASH, F_WATER };

void flyersBuild();                 // puts them on their stands
void flyersShift(V3 d);             // the map's zero point has moved
void flyersIdle(int but, float dt);  // the ones without the player
// power: up or down, side: right or left, pull: nose up or down. Returns what happened; hit is how hard.
int flightStep(Flyer &f, float power, float side, float pull, bool brake, float dt, float &hit);
int flyerNear(float x, float z, float r);
V3 flyerTurn(const Flyer &f, V3 v);   // from the plane's axes to the map's
V3 flyerPoint(const Flyer &f, V3 p);  // p as in planes.h: from the ground under the nose
void placeFlyer(const Flyer &f);      // the same as a matrix
float liftOff(const Flyer &f);        // m/s at which it will fly
