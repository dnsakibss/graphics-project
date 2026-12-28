// What the player sees from the driver's seat: dashboard, gauges, steering wheel, seats, doors and the rear-view mirror.
#pragma once
#include "game.h"

struct Cabin {                // measured on the car models, metres from the ground between the wheels
    float baseY, baseZ;       // lower edge of the windscreen, in the middle
    float topY, topZ;         // its upper edge
    float belt, side, back;   // height of the side windows' lower edge, half the width there, end of the cabin
};
enum { VIEW_THIRD, VIEW_FAR, VIEW_FIRST };
bool hasCabin(int type);                  // false: the view is from the bonnet, with nothing around it
const Cabin &cabinOf(int type);
int driverSide();                         // 1: on the right, where traffic keeps left
V3 driverEye(int type);                   // in the car's own axes
V3 carPoint(const Car &c, V3 local);      // from the car's axes to the map
V3 carTurn(const Car &c, V3 local);       // the same for a direction
struct Gauges {
    float rpm, night, clock;
    GLuint mirror;  // what is behind, 0 while there is no picture yet
    float wipe;     // angle of the wipers, 0 at rest
    bool wet;
};
void drawCockpit(const Car &c, const Gauges &g);   // inside the car's own axes
void gripWheel(const Car &c, V3 grip[2], V3 &pedals);  // where the hands are, left and right, and the feet
struct DeckView {
    float speed, high, climb, yaw, pitch, roll, throttle, thrust, gear, flaps, steer, pull, night, side, lift;  // side: how far left of the middle the captain sits
};
void drawFlightDeck(const DeckView &d);  // around the captain's eyes, z forward
void deckHands(const DeckView &d, V3 grip[2], V3 &pedals);
float wipeAngle(float time);
void drawDrops(const Car &c, float time, float rain);  // rain on the windscreen, in the map's axes
