// Hazrat Shahjalal International Airport: its buildings, lights and aeroplanes.
#pragma once
#include "city.h"

void airportBuild();                 // walls to bump into, and the timetable
void airportDrop();
void airportUpdate(float time);
void airportDraw(const View &v, float night, float time, bool shadow, int inside = -1);  // inside: the plane seen from its cockpit
void airportGlows(const View &v, float night, float time);
void flyerGlows(const View &v, float night, float time, int inside);  // lamps of the planes that the player can fly
float airportOpen(float x, float z);  // 1 on the wide field, where one sees far, 0 away from it
bool airportGround(float x, float z, bool covered);  // around the terminals; covered: under the roof of Terminal 3
// The car park of Terminal 3. y picks the deck, like in groundH.
float carParkHeight(float x, float z, float y);
float carParkCeiling(float x, float z, float y);  // the lowest slab above y, far up when there is none
bool carParkEdges(float &x, float &z, float r, float y, V3 *n);
bool carParkCar(V3 at, bool take, int &type, V3 &p, float &yaw, V3 &paint);
V3 carParkDoor();
float airportNoise(float x, float z, float &pan);  // how loud the closest moving aeroplane is
