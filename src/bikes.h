// Motorbikes: a naked 150 as half of Dhaka rides, and a faired sports bike. Built here from curves, not from files.
#pragma once
#include "gfx.h"

void initBikes();
// origin on the ground between the wheels; the front end turns with steer, dist below 0: from the saddle
void drawBike(int type, V3 paint, float steer, float roll, float dist);
void bikeHands(int type, float steer, V3 grip[2], V3 &pegs);  // where a rider holds on, and the middle between the foot pegs
void bikeDial(int type, float steer, V3 &at, float &tilt);    // the instruments
V3 bikeSeat(int type, bool pillion);
float bikeSteer(float steerNow, float speed);                 // how far the bars really turn
void drawHelmet(V3 at, V3 fwd, V3 up, V3 color, bool visor);
