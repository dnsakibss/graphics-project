// The guns, how they look, and the shops that sell them.
#pragma once
#include "sound.h"
#include "world.h"

enum GunKind { G_STUNNER, G_PISTOL, G_SMG, G_SHOTGUN, G_RIFLE, G_MARKSMAN, G_KINDS };
struct Gun {
    const char *name, *about;
    int price, box, boxPrice, mag;  // one box of ammo holds `box` rounds
    float damage, gap, reload;      // gap: seconds between shots
    float spread, range, kick;
    int pellets;
    bool automatic, small;  // small ones are held in both hands and also work from a car
    float muzzle;           // from the grip to the end of the barrel
    Sfx sound;
};
extern const Gun GUNS[G_KINDS];
void drawGun(int kind);  // the grip at the origin, the barrel along +z

struct GunShop {
    V3 at, table;  // where customers stop, where the table is
    float yaw;     // the way the seller looks
};
extern std::vector<GunShop> gunShops;
void placeGunShops();  // after a map is loaded
const char *gunShopName();
int gunShopNear(float x, float z);  // -1 if there is none
void drawGunShops(const View &v, float time, bool shadow);
void drawGunShopSigns(const View &v, float night);
