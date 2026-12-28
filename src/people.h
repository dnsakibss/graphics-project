// People with real bodies: skinned models from people/, motion-captured walking and running, and falls that
// are simulated. Without the people folder the game draws the simple figures in gfx.cpp instead.
#pragma once
#include "gfx.h"

enum Act { ACT_FREE, ACT_PHONE, ACT_SIT, ACT_PEDAL, ACT_DRIVE, ACT_RIDE, ACT_CLIMB };
struct Gait {  // how one person is moving right now
    float cycle = 0, speed = 0, clock = 0;  // place in the step cycle, metres per second, seconds alive
    float lean = 0, bank = 0;               // into a start or stop, and into a corner
    float twist = 0;                        // legs turned from the chest, for walking sideways while aiming
    float air = 0, land = 0, aim = 0, pitch = 0, look = 0, up = 0;
    float sight = 0;               // seen through this person's eyes: how far the gun is up in front of them
    bool mine = false, grips = false;
    V3 grip[2], pedals;            // where the hands hold the wheel, left and right, and the feet between them, in the person's own axes
    V3 seat;                       // on a motorbike: the saddle
    float side = 0;                // on a motorbike: its lean to the left, against which the head stays level
    float low = 0;                 // crouching
    float foot = 0;                // and how far the left foot has come down to hold it up
    int act = ACT_FREE, hold = 0;  // hold: 0 one-hand tool or pistol, 1 long gun
    bool down = false;             // lying or falling: the points below decide the pose
    V3 pt[15], was[15];
};
void initPeople();
bool havePeople();
int peopleCount(), firstWoman();
// speed is negative when walking backwards
void moveGait(Gait &g, const Look &l, float speed, float dt);
void fallGait(Gait &g, const Look &l, V3 at, float yaw, V3 v, float twist);
void ragStep(Gait &g, float dt);  // after fallGait, once per tick
V3 ragMiddle(const Gait &g);
float riseGait(Gait &g, V3 at);  // starts getting up and returns the way the person will face
void peopleFrame();              // once per picture: poses are worked out again
void drawBody(const Look &l, const Gait &g, V3 at, float yaw, float dist, const void *who, bool shadow, bool noHead = false);
V3 headOf(const Look &l, const Gait &g);  // the head's place in the person's own axes, or on the map after a fall
bool headAt(const void *who, V3 &p, V3 &fwd, V3 &up);  // the middle of the head as drawBody left it, for a helmet
bool handAt(const void *who, bool left, V3 &p, V3 &fwd, V3 &up);  // where drawBody left the hand, in the same axes
