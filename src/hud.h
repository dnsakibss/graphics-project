#pragma once
#include "game.h"
void drawHud(int w, int h, bool bigMap);
int weatherButtonAt(float x, float y, int w, int h);  // a click on the pause screen, -1 beside the buttons
const char *const GAME_VERSION = "Version 1.3";
extern std::string speedText;  // the fps counter, empty when it is off
extern bool hudOff;  // for test pictures
