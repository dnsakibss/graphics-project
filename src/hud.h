#pragma once
#include "game.h"
void drawHud(int w, int h, bool bigMap);
bool landButtonAt(float x, float y, int w, int h);  // on the big map, while flying
extern bool bigMapWhole;  // the big map: everything, or the streets around the player
void mapReset();                       // back to the player, or to the whole map
void mapCentre();                      // on the player
void mapZoom(float by, float x, float y, int w, int h);  // what is under the pointer stays there
void mapPan(float dx, float dy, int w, int h);           // in pixels
void mapShift(V3 d);
int mapButtonAt(float x, float y, int w, int h);  // 0 closer, 1 further, 2 to the player, -1 beside them
bool mapPick(float x, float y, int w, int h);  // sets or removes the GPS. True if it was the runway, for a plane
bool longMap();           // too long to read as a whole
extern int placeMenu;  // the marked line of the list of places, -1 while it is closed
int placeAt(float x, float y, int w, int h);  // the line under the pointer, -1 beside the list
bool placesButtonAt(float x, float y, int w, int h);  // the button of the pause screen
int weatherButtonAt(float x, float y, int w, int h);  // a click on the pause screen, -1 beside the buttons
const char *const GAME_VERSION = "Version 2.2";
extern std::string speedText;  // the fps counter, empty when it is off
extern bool hudOff;  // for test pictures
// playing online
bool onPicture(V3 p, float &x, float &y);  // from main.cpp: where a point of the world is on the screen, in pixels from the lower left corner
int netRowAt(float x, float y, int w, int h);      // the lines of the screens, -1 beside them
int missionAt(float x, float y, int w, int h);
bool onlineButtonAt(float x, float y, int w, int h);  // on the title and the pause screen
