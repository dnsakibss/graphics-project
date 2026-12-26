#pragma once
#include "game.h"
void drawHud(int w, int h, bool bigMap);
extern bool bigMapWhole;  // the big map: everything, or the streets around the player
bool longMap();           // too long to read as a whole
extern int placeMenu;  // the marked line of the list of places, -1 while it is closed
int placeAt(float x, float y, int w, int h);  // the line under the pointer, -1 beside the list
bool placesButtonAt(float x, float y, int w, int h);  // the button of the pause screen
int weatherButtonAt(float x, float y, int w, int h);  // a click on the pause screen, -1 beside the buttons
const char *const GAME_VERSION = "Version 1.5";
extern std::string speedText;  // the fps counter, empty when it is off
extern bool hudOff;  // for test pictures
