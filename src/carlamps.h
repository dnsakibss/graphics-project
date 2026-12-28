// Headlights, tail lights, brake lights, indicators and reversing lights, placed on each model's own lamps.
#pragma once
#include "game.h"

void buildLamps(int type, const std::vector<V3> &tris);  // tris: the outer surface of a car model, three points each
void drawLampLens(int type);                             // the unlit lamp, inside the car's own axes
void drawLampLight(const Car &c, float night);           // whatever is switched on, inside the car's own axes
void drawLampHalos(const Car &c, float night, const View &v, float size, float power);  // needs glBegin(GL_QUADS)
void drawBeam(const Car &c, float strength, float lift);                   // the light on the road
void updateBlink(Car &c, float dt);
bool lampsOn(const Car &c);   // someone is driving it
bool headsOn(const Car &c);   // and has not switched the headlights off
float headPower(const Car &c, float night);  // how strong the headlights look, also by day when switched on by hand
