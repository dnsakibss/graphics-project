// Game rules: vehicles, traffic, pedestrians, the patrol, the player and missions.
#pragma once
#include "guns.h"
#include "people.h"
#include "world.h"

struct Input {
    float fwd = 0, side = 0, pull = 0;  // pull: the nose of a plane up or down
    bool sprint = false, hand = false, jump = false, use = false, zap = false, horn = false,
         aim = false, reload = false, enter = false, sneak = false, cover = false, special = false;
};

enum Ai { AI_PARKED, AI_TRAFFIC, AI_PATROL, AI_PLAYER, AI_VAN, AI_MATE, AI_FOE, AI_CONVOY, AI_KINDS };  // from AI_MATE on: only online
struct Car {
    bool active = false;
    int type = 0;
    Ai ai = AI_PARKED;
    V3 paint;
    Look driver;
    float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, yaw = 0, spin = 0, pitch = 0, roll = 0;
    float throttle = 0, steer = 0, steerNow = 0, wheel = 0, health = 100, stall = 0;
    bool hand = false, brakeLight = false, braking = false, keep = false;
    int ni = 0, nj = 0, d = 0, nd = -1;  // position on the Port Calder grid
    int path[8] = {}, ways = 0, lane = 0; 
    float pass = 0, passT = 0;           // how far it has pulled out to overtake
       // streets ahead in a real city, the first is the current one
    std::string plate;
    int lights = 0;                      // headlights: 0 by themselves after dark, 1 on, 2 off
    int blink = 0;                       // indicators: 1 left, -1 right
    float blinkHold = 0, steerFor = 0;
    float stuck = 0, reverse = 0, blocked = 0, honk = 0, wait = 0, cruise = 12;
    int jams = 0;
    bool occupied = false;
    float tilt = 0, tiltV = 0;           // motorbikes: the lean to the left, and how fast it changes
    float thrown = 0, lying = 0;         // motorbikes: how hard the rider was hit, and the side it fell on
    // online: whose car it is, -1 for this PC, and what its owner last said about it (see online.h)
    unsigned net = 0;
    int owner = -1;
    bool siren = false;
    V3 netAt, netV;
    float netYaw = 0, netPitch = 0, netRoll = 0, netSteer = 0, netAge = 0, turning = 0, foeT = 0, foeFar = 0;
    float speed() const { return std::sqrt(vx * vx + vz * vz); }
    float fwdSpeed() const { return vx * std::sin(yaw) + vz * std::cos(yaw); }
};
enum PedState { PED_WALK, PED_FLEE, PED_DOWN, PED_WAIT, PED_FOE };
struct Ped {
    bool active = false;
    PedState state = PED_WALK;
    Look look;
    float x = 0, y = 0, z = 0, vx = 0, vy = 0, vz = 0, yaw = 0, phase = 0, stride = 0, timer = 0, pace = 1.4f, fall = 0;
    int bx = 0, bz = 0, c = 0, nbx = 0, nbz = 0, nc = 0;
    Gait gait;
    float health = 100;
    // online: the same as for cars, and the gunmen of the missions
    unsigned net = 0;
    int owner = -1, gun = 0, prey = -1, burst = 0;
    bool foe = false, aims = false;
    V3 netAt, spot;
    float netYaw = 0, netRun = 0, netAge = 0, fireT = 1, planT = 0, lost = 0;
};
struct Particle {
    V3 p, v;
    float life, max, size, grow;
    V3 color;
    bool add;
};
struct Skid {
    V3 a, b, c, d;
    float t;
};
struct Bolt {
    V3 a, b;
    float t;
    bool bullet;  // a short streak, not a spark
};

struct Player {
    float x = 276, y = 0, z = 329.6f, vy = 0, yaw = PI, phase = 0, stride = 0, health = 100, energy = 100, aim = 0,
          hurtAgo = 99;
    int car = -1;
    Look look;
    Gait gait;
    float vx = 0, vz = 0, downFor = 0;  // downFor: seconds left on the ground
    int cash = 120;
    int gun = G_STUNNER, mag[G_KINDS] = {}, ammo[G_KINDS] = {};
    bool own[G_KINDS] = {true};
    float gunWait = 0, reload = 0, firedAgo = 99;
    bool climb = false;                 // on a wall
    float mantle = 0, wallTop = 0;      // mantle: 0 to 1 while getting over the edge at the top
    V3 wall, ledge;                     // which way the wall looks, and where the last pull began
    bool sneak = false;                 // stealth: low, slow and quiet
    int cover = 0, coverCar = -1;       // 1 behind a wall, 2 behind the car coverCar
    V3 coverN, peek;                    // away from the cover, and how far one leans out past its end
    float coverTop = 0, coverSide = 0, leave = 0;
    float special = 1;                  // what is left of the slow motion
    bool rides = false;                 // online: sits beside a friend in the car, who drives
    int hitBy = -1;                     // the player who hit last
};
enum Mode { M_TITLE, M_PLAY, M_PAUSE, M_CAUGHT, M_DOWN };
struct Objective {
    bool on = false;
    V3 pos;
    std::string text;
    int targetCar = -1;
};

enum Weather { W_AUTO, W_CLEAR, W_CLOUDY, W_RAIN, W_FOG, W_KINDS };
extern const char *const WEATHER_NAMES[W_KINDS];
extern int weather;  // what the player asked for, kept between games
void setWeather(int kind);
void moveWeather(float dt, bool atOnce = false);
enum Turn { T_AHEAD, T_LEFT, T_RIGHT, T_KEEP_LEFT, T_KEEP_RIGHT, T_BACK };
struct Gps {  // a place locked on the big map
    bool on = false;
    V3 pos;
    std::string name;
    std::vector<V3> route;
    std::vector<int> ids;     // the junction at each point of the route, -1 at its ends
    std::vector<float> left;  // metres from each point to the target
    int at = 0;               // the player is between this point and the next
    V3 here;                  // the closest point of the route
    float metres = 0;         // still to go
    int turn = T_AHEAD;       // what comes next, in turnIn metres, into which street
    float turnIn = 0, wait = 0;
    std::string street;
    int searches = 0;  // how often the player left the route
};
enum { W_GUNS = 1, W_RADIO = 2, LOCK_CAR = 100000 };
struct Game {
    Mode mode = M_TITLE;
    float modeTime = 0, clock = 17.2f, time = 0, rain = 0, cloud = 0, fog = 0, shake = 0;
    int sky = 1;  // the weather now on its way, one of W_CLEAR to W_FOG
    Player pl;
    std::vector<Car> cars;
    std::vector<Ped> peds;
    std::vector<Particle> parts;
    std::vector<Skid> skids;
    std::vector<Bolt> bolts;
    float heat = 0, evade = 0, capture = 0;
    bool seen = false;
    int mission = 0, step = -1, missionCar = -1;
    float missionTimer = -1, banner = 0, sayTime = 0, noteTime = 0;
    bool bannerGood = true;
    std::string bannerTitle, bannerSub, sayWho, sayText, note, prompt;
    Objective goal;
    Gps gps;
    int gigPay = 0;
    float camYaw = PI, camPitch = .16f;  // set by the camera, used for aiming and walking
    V3 eye, ahead;                       // the camera: shots go where the cross points
    float kick = 0;                      // recoil the camera still has to show
    bool aiming = false;
    int lock = -1;                       // aimed at by itself: a person, or LOCK_CAR and a car
    float lockPull = 0;                  // moving the mouse uses this up and frees the aim
    bool slowOn = false;                 // the special ability
    float pace = 1;                      // of time: less than 1 in slow motion
    int wheel = 0, wheelAt = -1;         // the wheel that is open, W_GUNS or W_RADIO, and the marked part
    V3 wheelPull;                        // where the mouse has pulled the mark
    int viewWalk = 0, viewDrive = 0;     // VIEW_THIRD, VIEW_FAR or VIEW_FIRST
    bool firstPerson() const { return (pl.car >= 0 || fly >= 0 ? viewDrive : viewWalk) == 2 && mode != M_TITLE && !(pl.car >= 0 && pl.rides); }
    int fly = -1;                        // the plane the player is flying
    int shop = -1;                       // the gun shop whose list is open
    float hitMark = 0;                   // online: shows for a moment that a shot met an enemy
};
extern Game G;

void newGame();
void eraseSave();
const char *streetName();  // where the player is, empty in Port Calder
void startPlay();
void goToPlace(int i);  // an entry of spawnPlaces
void keepNear();  // moves the zero point of the map to the player after a long way
extern int shifts;
void updateGame(const Input &in, float dt);
void missionName(int i, std::string &name);
std::vector<V3> routeTo(V3 from, V3 to);
// gps.cpp
bool gpsLock(V3 click, float slack);  // slack: how exact the click is, in metres. False if no street leads there
void gpsOff();
void landPlane();  // the guided landing, and the second time straight to the runway
void gpsUpdate(float dt);
void gpsShift(V3 d);
std::vector<V3> gpsLine();  // what is left of the way
extern int botResets;
Input botInput();  // --bot: plays the missions by itself, used for testing
int missionCount();
void pickGun(int kind), nextGun(int by);
void buyGun(int kind);  // or a box of ammo if the player has it
void showCars();   // test scene: every vehicle in a row
