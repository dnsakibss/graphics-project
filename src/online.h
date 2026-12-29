// Playing together. Every PC runs its own copy of the city. Each car, person and player belongs to one PC, which
// moves it and tells the others about it ten to twenty times a second; the others show a copy that follows.
// online.cpp keeps the copies, coop.cpp runs the missions on the host's PC.
#pragma once
#include "game.h"
#include "net.h"

struct Mate {  // another player. Index 0 is the host
    bool on = false, shown = false;  // in the game, and somewhere on the map
    std::string name;
    Look look;
    Gait gait;
    float x = 0, y = 0, z = 0, vx = 0, vz = 0, yaw = 0, health = 100, run = 0, aim = 0, pitch = 0, low = 0, air = 0, cycle = 0, twist = 0;
    int gun = 0, car = -1, fly = -1;  // car: the place in G.cars, -1 on foot
    bool rides = false, down = false, uses = false, climbs = false;
    unsigned carNet = 0;
    V3 at, v;  // as last heard, on the map's own axes
    float atYaw = 0, age = 0;
    int plane = -1;
    V3 planeAt, planeV;
    float planeYaw = 0, planeAge = 0;
};
extern Mate mates[NET_MAX];
extern int myId;
bool online();   // in a game with others
bool hosting();
int playersOn();
bool isMate(int id);  // another player who is on the map
std::string playerName(int id);
void onlineHost();
void onlineJoin(const std::string &address);
void onlineLeave(const char *why = 0);
void onlinePoll(double now);      // once per picture, also in the menus
double lastPoll();                 // the time of that call, in seconds
void onlineMoves(float dt);       // once per step: the copies of what others own
void onlineSend(float dt);
extern bool onlineUse;             // the player holds E
void tellDown(int by);
void reviveMe();
void endOfMission();
bool cameraMoved();               // the player was put somewhere else, asked once
void cameraReset();
void onlineShift(V3 d);
void followCar(Car &c, float dt);  // a copy of somebody else's
void followPed(Ped &p, float dt);
void takeFromOwner(Car &c);        // a copy becomes this PC's own car
int driverOf(const Car &c);        // the player at its wheel, -1 if there is none
bool sirenOn(const Car &c);
V3 playerColour(int id);
int pillionOf(const Car &c);       // a player riding along
void shotSeen(V3 a, V3 b, int gun);  // tells the others about a shot
void hitTheirPed(const Ped &p, float damage, bool head, V3 dir);
void hitTheirCar(const Car &c, float damage, float stall);
void hitMate(int id, float damage);
void sayToAll(const std::string &text);
struct ChatLine {
    std::string text;
    float t;
};
extern std::vector<ChatLine> chat;

// The screen where one hosts or joins.
struct NetMenu {
    bool open = false;
    int row = 0;
    std::string name, address, status;
    bool writing = false;  // a message to the others
    std::string line;
};
extern NetMenu netMenu;
enum { NR_NAME, NR_HOST, NR_ADDRESS, NR_JOIN, NR_GAMES };  // its rows, then the games found on this network
int netRows();
void openNetMenu(bool on);
void netMenuKey(unsigned char k);
void netMenuMove(int by);
void netMenuPress(int row);

// ---------- missions ----------
enum OpKind { OP_NONE, OP_RACE, OP_GANGS, OP_HEIST, OP_ESCORT, OP_BUS, OP_HUNT, OP_CASE, OP_DUEL, OP_KINDS };
struct OpInfo {
    const char *name, *about;
    int least;  // players
    bool versus;
};
extern const OpInfo OPS[OP_KINDS];
struct OpView {  // what one player is shown. The host works it out for everybody
    int kind = OP_NONE, phase = 0;  // 0 getting ready, 1 on, 2 over
    float timer = -1, bar = -1;
    int lives = -1, in = 0, role = 0;  // in: one bit for each player who takes part
    bool goalOn = false;
    V3 goal;                          // on the map's own axes, like the marks
    std::string text, barName;
    int score[NET_MAX] = {};
    std::vector<V3> marks;
};
extern OpView op;
extern int opMenu;  // the marked line of the list of missions, -1 while it is closed
inline bool opOn() { return op.kind != OP_NONE; }
bool opVersus();              // players can hurt each other now
bool opHeat();                // the police take part
bool opHurts(int id);         // and this one can be hurt by me
void opAsk(int kind);         // starts a mission, OP_NONE ends it
void opUpdate(float dt);      // the host's work
void opShow();                // puts the view into the goal, the clock and so on
void opReset();
void opLeft(int id);          // a player has gone
void opDown(int id, int by);  // a player went down, by: who did it, or -1
void opKill(int by, bool car);
void opStart(int kind, int by);
float foeWalk(Ped &p, float dt);  // returns how fast the gunman walks
void foeDrive(int i, float dt);
void vanDrive(int i, float dt);
struct PlaceOrder {
    V3 at;  // on the map's own axes
    float yaw;
    int car, gun, clear;  // car: -1 on foot. gun: -1 as before
};
void placeMe(const PlaceOrder &o);
void orderPlace(int id, const PlaceOrder &o);
enum OrderKind { OR_BANNER, OR_CASH, OR_REVIVE, OR_HEAT, OR_BADBANNER, OR_END, OR_SAY };
void order(int id, OrderKind kind, const std::string &a = "", const std::string &b = "", float v = 0);  // id -1: everybody
void hurtPlayer(int id, float damage, V3 from, int by);  // from: where the shot came from
void sendView(int id, const OpView &v);

// ---------- from game.cpp ----------
int spawnCar(int type, float x, float z, float yaw, Ai ai);
void sfxAt(Sfx s, float x, float z, float vol);
void notify(const std::string &t);
void say(const char *who, const char *text, float t = 6);
void banner(const std::string &t, const std::string &s, bool good);
void knock(Ped &p, float vx, float vz, float up);
void freshGait(Ped &p);
Look randomLook();
void hurt(float h);
void addHeat(float h);
void sparks(V3 p, int n);
void puff(V3 p, V3 v, float life, float size, float grow, V3 c, bool add = false);
void steerAt(Car &c, float x, float z, float speed);
void followRoad(Car &c, const V3 *target, float cruise, bool lawful);
void snapToRoad(Car &c);
bool unstick(Car &c, float dt);
float gapAhead(const Car &c, int self, float &other);
void overtake(Car &c, float gap, float ahead, float dt);
bool hidden(float x, float z);
void leaveCar();
void placePlayer(V3 at, float yaw, int carType, float clear);  // carType -1: on foot
void hitPerson(Ped &c, float damage, int pellets, V3 dir, bool head, int by);
void removeCar(int i);
void save();
std::vector<V3> streetRoute(V3 a, V3 b);
V3 streetStep(V3 from, V3 to);  // the next point on the way along the streets, for somebody on foot
