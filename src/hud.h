#pragma once
#include "game.h"
void drawHud(int w, int h, bool bigMap);
const char *const GAME_VERSION = "Version 1.2";
extern std::string speedText;  // the fps counter, empty when it is off
extern bool hudOff;  // for test pictures
