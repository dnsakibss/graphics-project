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
    int gearSpeed;               // 1 while the wheels go down, -1 while they go up
    int gearSet;                 // the pilot's own choice: 1 down, -1 up, 0 leaves it to the plane
    float reverse;               // 1: the engines push backwards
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
const char *gearKey(Flyer &f);        // raises or lowers the wheels, and says so
float liftOff(const Flyer &f);        // m/s at which it will fly

// The guided landing: the plane flies itself to the runway of the airport and comes to a stop on it.
struct Guide {
    bool on;
    int way;      // lands towards growing u (1) or falling u (-1) of the airfield
    int phase;    // 0 on the way to the airport, 1 on the approach, 2 rolling out
    float left;   // metres to the runway
};
extern Guide guide;
bool onRunway(V3 p, float slack);      // is this place of the map the runway? slack: metres around it
void guideStart(const Flyer &f);
void guideSkip(Flyer &f);              // puts the plane right before the runway, lined up
bool guideStep(Flyer &f, float &power, float &side, float &pull, bool &brake);  // moves the controls. False once it has stopped
V3 guidePoint(int i);                  // the way in for the map: 0 far out, 1 where the wheels touch
