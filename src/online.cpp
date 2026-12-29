#include "net.h"
#include "online.h"
#include "carlamps.h"
#include "city.h"
#include "flight.h"

Mate mates[NET_MAX];
int myId = 0;
NetMenu netMenu;
std::vector<ChatLine> chat;
static const char VERSION_TAG[] = "2.2";  // everybody needs the same one
static bool on = false, host = false, ready = false, moved = false;
static double nowS = 0;
static unsigned serial = 0;
bool onlineUse = false;

enum Note {
    N_HELLO, N_WELCOME, N_NO, N_NAMES, N_STATE, N_CARS, N_PEDS, N_WORLD, N_SHOT, N_HITPED, N_HITCAR, N_HURT, N_TAKE, N_CHAT, N_VIEW,
    N_PLACE, N_ORDER, N_ASK, N_DOWN
};
static const int ALL = 255;

// ---------- packing ----------
struct Pack {
    std::string s;
    void u8(int v) { s += (char)v; }
    void u16(int v) { u8(v & 255), u8(v >> 8 & 255); }
    void u32(unsigned v) { u16(v & 65535), u16(v >> 16); }
    void f(float v) {
        unsigned u;
        std::memcpy(&u, &v, 4);
        u32(u);
    }
    void v3(V3 v) { f(v.x), f(v.y), f(v.z); }
    void part(float v, float most) { u8((int)std::floor(clampf(v / most, -1, 1) * 127 + .5f) + 128); }  // one byte, -most to most
    void fine(float v, float most) { u16((int)std::floor(clampf(v / most, -1, 1) * 32000 + .5f) + 32768); }
    void text(const std::string &t) {
        int n = (int)std::min(t.size(), (size_t)200);
        u8(n);
        s.append(t, 0, n);
    }
};
struct Unpack {  // never reads past the end, and never hands out a number that is not one
    const std::string &s;
    size_t at;
    bool bad;
    explicit Unpack(const std::string &t, size_t from = 0) : s(t), at(from), bad(false) {}
    int u8() {
        if (at >= s.size()) {
            bad = true;
            return 0;
        }
        return (unsigned char)s[at++];
    }
    int u16() {
        int a = u8();
        return a | u8() << 8;
    }
    unsigned u32() {
        unsigned a = (unsigned)u16();
        return a | (unsigned)u16() << 16;
    }
    float f() {
        unsigned u = u32();
        float v;
        std::memcpy(&v, &u, 4);
        if (!(v > -1e6f && v < 1e6f)) {
            bad = true;
            return 0;
        }
        return v;
    }
    V3 v3() {
        float a = f(), b = f(), c = f();
        return V3(a, b, c);
    }
    float part(float most) { return (u8() - 128) / 127.f * most; }
    float fine(float most) { return (u16() - 32768) / 32000.f * most; }
    std::string text() {
        int n = u8();
        std::string r;
        for (int i = 0; i < n; i++) {
            int c = u8();
            if (c >= 32 && c < 127) r += (char)c;
        }
        return r;
    }
};
static V3 toMap(V3 p) { return p + V3(originX, 0, originZ); }
static V3 toHere(V3 p) { return p - V3(originX, 0, originZ); }

// Every message starts with its kind, who sent it and who it is for. The host passes on what is for others.
static void post(int kind, int to, const Pack &p, bool canSkip = false) {
    std::string s;
    s += (char)kind;
    s += (char)myId;
    s += (char)to;
    s += p.s;
    if (!host) {
        if (netState() == NET_UP) netSend(0, s, canSkip);
        return;
    }
    for (int i = 1; i < NET_MAX; i++)
        if (mates[i].on && (to == ALL || to == i)) netSend(i, s, canSkip);
}

// ---------- who is there ----------
bool online() { return on; }
bool hosting() { return on && host; }
int playersOn() {
    int n = on;
    for (int i = 0; i < NET_MAX; i++) n += mates[i].on && i != myId;
    return n;
}
bool isMate(int id) { return on && id >= 0 && id < NET_MAX && id != myId && mates[id].on && mates[id].shown; }
static std::string cleanName(std::string n) {
    while (!n.empty() && n[0] == ' ') n.erase(0, 1);
    if (n.size() > 14) n.resize(14);
    return n.empty() ? "Player" : n;
}
std::string playerName(int id) { return id == myId ? cleanName(netMenu.name) : id >= 0 && id < NET_MAX ? mates[id].name : ""; }
bool cameraMoved() {
    bool m = moved;
    moved = false;
    return m;
}
void cameraReset() { moved = true; }
static const V3 TOP[NET_MAX] = {V3(.10f, .50f, .54f), V3(.80f, .20f, .14f), V3(.90f, .66f, .12f), V3(.20f, .55f, .26f), V3(.52f, .30f, .70f), V3(.92f, .90f, .84f), V3(.16f, .30f, .68f), V3(.90f, .46f, .60f)};
V3 playerColour(int id) { return mix(TOP[id & 7], V3(1, 1, 1), .25f); }
static Look lookFor(int id) {  // the host is Sakib, everybody else is somebody else
    Look l = {V3(.66f, .46f, .33f), V3(.10f, .50f, .54f), V3(.20f, .21f, .27f), V3(.08f, .06f, .06f), true, 0};
    l.top = TOP[id % NET_MAX];
    int all = peopleCount();
    if (id && all > 1) l.body = 1 + (id * 5 - 1) % (all - 1);
    return l;
}
void removeCar(int i) {
    Car &c = G.cars[i];
    c.active = false;
    c.net = 0;
    c.owner = -1;
    for (Spot &s : spots)
        if (s.car == i) s.car = -1;
    if (G.pl.car == i) {  // it is gone from under the player
        G.pl.car = -1;
        G.pl.rides = false;
        G.pl.y = c.y;
        G.pl.vx = G.pl.vz = G.pl.vy = 0;
        G.pl.gait = Gait();
        pushOut(G.pl.x, G.pl.z, .4f, G.pl.y + .5f, 0);
    }
    for (Mate &m : mates)
        if (m.car == i) m.car = -1;
}
static void forget(int id) {  // a player and everything that is theirs
    for (size_t i = 0; i < G.cars.size(); i++)
        if (G.cars[i].active && G.cars[i].owner == id) removeCar((int)i);
    for (Ped &p : G.peds)
        if (p.active && p.owner == id) p.active = false;
    if (mates[id].fly >= 0 && mates[id].fly < (int)flyers.size()) flyers[mates[id].fly].gone = .01f;
    mates[id] = Mate();
}
static void freshStart() {
    for (int i = 0; i < NET_MAX; i++) mates[i] = Mate();
    for (Car &c : G.cars) c.net = 0;
    for (Ped &p : G.peds) p.net = 0;
    chat.clear();
    opReset();
    ready = false;
    moved = false;
    G.slowOn = false;
}
void sayToAll(const std::string &text) {
    ChatLine l = {text, 9};
    chat.push_back(l);
    if (chat.size() > 6) chat.erase(chat.begin());
}
void onlineHost() {
    std::string err;
    if (on) onlineLeave();
    if (!netHost(err)) {
        netMenu.status = err;
        return;
    }
    freshStart();
    on = host = ready = true;
    myId = 0;
    netListen(false);
    netMenu.status = "";
    if (G.mode == M_TITLE) startPlay();
    G.mode = M_PLAY;
    G.goal.on = false;
    G.step = -1;
    G.missionTimer = -1;
    notify("You are the host. Press O for your address and the missions");
}
void onlineJoin(const std::string &address) {
    std::string err;
    if (on) onlineLeave();
    netMenu.status = netJoin(address, err) ? "Connecting to " + address + " ..." : err;
    host = ready = false;
}
void onlineLeave(const char *why) {
    bool was = on;
    netClose();
    for (int i = 0; i < NET_MAX; i++)
        if (i != myId && mates[i].on) forget(i);
    if (was) {
        if (opOn()) order(-1, OR_END);
        opReset();
        for (Ped &p : G.peds)
            if (p.foe) p.active = false;
        for (size_t i = 0; i < G.cars.size(); i++)
            if (G.cars[i].active && (G.cars[i].ai == AI_FOE || G.cars[i].ai == AI_CONVOY)) removeCar((int)i);
        G.pl.look.body = 0;
        G.goal.on = false;
        G.heat = 0;
        notify(why ? why : "You left the online game");
    }
    on = host = ready = false;
    myId = 0;
    for (int i = 0; i < NET_MAX; i++) mates[i] = Mate();
    netMenu.status = why ? why : "";
}

// ---------- cars and people that belong to others ----------
static unsigned newNet() { return (unsigned)myId << 24 | (++serial & 0xffffff); }
static std::vector<std::pair<unsigned, double>> taken;  // copies this PC took over: their owner may still talk about them for a moment
static bool wasTaken(unsigned net) {
    for (auto &t : taken)
        if (t.first == net) return true;
    return false;
}
static int findCar(unsigned net) {
    for (size_t i = 0; net && i < G.cars.size(); i++)
        if (G.cars[i].active && G.cars[i].net == net) return (int)i;
    return -1;
}
static int findPed(unsigned net) {
    for (size_t i = 0; net && i < G.peds.size(); i++)
        if (G.peds[i].active && G.peds[i].net == net) return (int)i;
    return -1;
}
int driverOf(const Car &c) {
    if (!on || !c.active) return -1;
    if (c.owner < 0) return c.ai == AI_PLAYER ? myId : -1;
    return c.ai == AI_MATE ? c.owner : -1;
}
int pillionOf(const Car &c) {
    if (!on) return -1;
    int i = (int)(&c - &G.cars[0]);
    if (G.pl.car == i && G.pl.rides) return myId;
    for (int k = 0; k < NET_MAX; k++)
        if (isMate(k) && mates[k].rides && mates[k].car == i) return k;
    return -1;
}
void takeFromOwner(Car &c) {
    if (c.owner < 0) return;
    Pack p;
    p.u32(c.net);
    post(N_TAKE, c.owner, p);
    taken.push_back(std::make_pair(c.net, nowS + 4));
    c.owner = -1;
    c.net = newNet();
}
bool sirenOn(const Car &c) {
    if (c.owner >= 0) return c.siren;
    return (c.ai == AI_PATROL && G.heat > 0) || (c.ai == AI_PLAYER && c.type == C_POLICE && op.kind == OP_HUNT && op.phase == 1);
}
static void putCar(Pack &p, Car &c) {
    if (!c.net) c.net = newNet();
    p.u32(c.net);
    p.u8(c.type);
    p.u8(c.ai);
    p.u8(c.occupied | (c.hand ? 2 : 0) | (c.brakeLight ? 4 : 0) | (sirenOn(c) ? 8 : 0) | (c.stall > 0 ? 16 : 0) | (c.keep ? 32 : 0));
    p.u8(c.lights | (c.blink + 1) << 2 | c.lane << 4);
    p.v3(toMap(V3(c.x, c.y, c.z)));
    p.fine(wrapPi(c.yaw), PI);
    p.part(c.pitch, 1);
    p.part(c.roll, 1.6f);
    p.fine(c.vx, 120);
    p.fine(c.vz, 120);
    p.fine(c.vy, 120);
    p.part(c.turning, 4);
    p.part(c.steerNow, 1);
    p.part(c.throttle, 1);
    p.u8((int)clampf(c.health + 28, 0, 255));
    p.u8((int)(clampf(c.paint.x, 0, 1) * 255)), p.u8((int)(clampf(c.paint.y, 0, 1) * 255)), p.u8((int)(clampf(c.paint.z, 0, 1) * 255));
    p.u8(c.driver.body);
    p.u8((int)(c.cruise * 1000) % 35);
}
static bool getCar(Unpack &p, int from, int &index) {
    unsigned net = p.u32();
    int type = p.u8(), ai = p.u8(), bits = p.u8(), lamps = p.u8();
    V3 at = p.v3();
    float yaw = p.fine(PI), pitch = p.part(1), roll = p.part(1.6f);
    V3 v;
    v.x = p.fine(120), v.z = p.fine(120), v.y = p.fine(120);
    float turning = p.part(4), steer = p.part(1), throttle = p.part(1), health = p.u8() - 28.f;
    V3 paint;
    paint.x = p.u8() / 255.f, paint.y = p.u8() / 255.f, paint.z = p.u8() / 255.f;
    int body = p.u8(), look = p.u8();
    index = -1;
    if (p.bad || type >= C_TYPES || ai >= AI_KINDS || (int)(net >> 24) != from) return !p.bad;
    if (wasTaken(net)) return true;
    int i = findCar(net);
    V3 here = toHere(at);
    bool player = ai == AI_PLAYER;
    if (i < 0) {
        if (!player && ai != AI_FOE && ai != AI_CONVOY && dist2d(here.x, here.z, G.pl.x, G.pl.z) > 330) return true;
        // the streets of two players have met: of two cars in the same place, the one of the lower number stays
        for (size_t k = 0; k < G.cars.size(); k++) {
            Car &o = G.cars[k];
            if (!o.active || o.owner >= 0 || (int)k == G.pl.car || dist2d(o.x, o.z, here.x, here.z) > 3 || std::fabs(o.y - here.y) > 2) continue;
            if (o.ai != AI_PARKED && o.ai != AI_TRAFFIC) continue;
            if (ai == AI_PARKED || ai == AI_TRAFFIC) {
                if (myId < from) return true;
            }
            removeCar((int)k);
        }
        i = 0;
        while (i < (int)G.cars.size() && G.cars[i].active) i++;
        if (i >= 300) return true;
        if (i == (int)G.cars.size()) G.cars.push_back(Car());
        Car c;
        c.active = true;
        c.net = net;
        c.owner = from;
        c.x = here.x, c.y = here.y, c.z = here.z;
        c.yaw = yaw, c.pitch = pitch, c.roll = roll;
        c.driver = randomLook();
        char num[48];
        std::snprintf(num, sizeof num, "%s KA,|%02d-%04d", cityOn ? maps[mapNow].plate.c_str() : "Dhaka Metro", 11 + (int)(net % 40), 1000 + (int)(net * 37 % 8999));
        c.plate = num;
        G.cars[i] = c;
    }
    Car &c = G.cars[i];
    index = i;
    c.type = type;
    c.ai = player ? AI_MATE : (Ai)ai;
    c.occupied = bits & 1;
    c.hand = (bits & 2) != 0;
    c.brakeLight = (bits & 4) != 0;
    c.siren = (bits & 8) != 0;
    c.stall = bits & 16 ? 1.f : 0.f;
    c.keep = (bits & 32) != 0;
    c.lights = lamps & 3;
    c.blink = (lamps >> 2 & 3) - 1;
    c.lane = lamps >> 4 & 7;
    c.netAt = at;
    c.netV = v;
    c.netYaw = yaw;
    c.netPitch = pitch, c.netRoll = roll;
    c.turning = turning;
    c.netSteer = steer;
    c.throttle = throttle;
    c.netAge = 0;
    c.health = health;
    c.paint = paint;
    c.cruise = 10 + look / 1000.f;
    if (body < std::max(1, peopleCount())) c.driver.body = body;
    if (player) c.driver = mates[from].look;
    return true;
}
void followCar(Car &c, float dt) {
    c.netAge += dt;
    float a = std::min(c.netAge, .4f), e = std::min(1.f, 11 * dt);
    V3 to = toHere(c.netAt) + c.netV * a, d = to - V3(c.x, c.y, c.z);
    if (len(d) > 14)
        c.x = to.x, c.y = to.y, c.z = to.z;
    else {
        float go = c.netAge < .4f ? dt : 0;
        c.x += d.x * e + c.netV.x * go;
        c.y += d.y * e + c.netV.y * go;
        c.z += d.z * e + c.netV.z * go;
    }
    c.vx = c.netAge < 1 ? c.netV.x : 0, c.vz = c.netAge < 1 ? c.netV.z : 0, c.vy = 0;
    c.yaw = wrapPi(c.yaw + wrapPi(c.netYaw + c.turning * a - c.yaw) * e + c.turning * (c.netAge < .4f ? dt : 0));
    c.pitch += (c.netPitch - c.pitch) * e;
    c.roll += (c.netRoll - c.roll) * e;
    c.tilt = -c.roll;
    c.spin = 0;
    c.lying = std::fabs(c.netRoll) > 1.1f && isBike(c.type) ? (c.netRoll > 0 ? 1.f : -1.f) : 0;
    c.steerNow += (c.netSteer - c.steerNow) * e;
    c.wheel = std::fmod(c.wheel + c.fwdSpeed() / SPEC[c.type].wheelR * dt, 2 * PI);
    c.thrown = 0;
}
static void putPed(Pack &p, Ped &q) {
    if (!q.net) q.net = newNet();
    p.u32(q.net);
    p.u8((q.state == PED_DOWN ? 1 : 0) | (q.foe ? 2 : 0) | (q.gait.aim > .3f ? 4 : 0) | (q.gait.act == ACT_PHONE ? 8 : 0) | (q.state == PED_FLEE ? 16 : 0) | q.gun << 5);
    p.u8(q.look.body);
    p.v3(toMap(V3(q.x, q.y, q.z)));
    p.fine(wrapPi(q.yaw), PI);
    p.part(q.gait.speed, 10);
    if (q.state == PED_DOWN) p.part(q.vx, 25), p.part(q.vz, 25);
    p.u8((int)clampf(q.health, 0, 200));
}
static void getUp(Ped &p) {
    if (p.gait.down) p.yaw = riseGait(p.gait, V3(p.x, groundH(p.x, p.z, p.y) + sole(), p.z));
}
static bool getPed(Unpack &p, int from, int &index) {
    unsigned net = p.u32();
    int bits = p.u8(), body = p.u8();
    V3 at = p.v3();
    float yaw = p.fine(PI), run = p.part(10), vx = 0, vz = 0;
    bool down = bits & 1;
    if (down) vx = p.part(25), vz = p.part(25);
    float health = (float)p.u8();
    index = -1;
    if (p.bad || (int)(net >> 24) != from) return !p.bad;
    int i = findPed(net);
    V3 here = toHere(at);
    if (i < 0) {
        if ((!(bits & 2) && dist2d(here.x, here.z, G.pl.x, G.pl.z) > 165) || (down && health <= 0)) return true;
        i = 0;
        while (i < (int)G.peds.size() && G.peds[i].active) i++;
        if (i >= 260) return true;
        if (i == (int)G.peds.size()) G.peds.push_back(Ped());
        Ped q;
        q.active = true;
        q.net = net;
        q.owner = from;
        q.look = randomLook();
        q.x = here.x, q.y = here.y, q.z = here.z;
        q.yaw = yaw;
        q.phase = (net % 60) * .1f;
        freshGait(q);
        G.peds[i] = q;
    }
    Ped &q = G.peds[i];
    index = i;
    q.foe = (bits & 2) != 0;
    q.aims = (bits & 4) != 0;
    q.gun = (bits >> 5) % G_KINDS;
    q.gait.act = bits & 8 ? ACT_PHONE : ACT_FREE;
    if (body < std::max(1, peopleCount())) q.look.body = body;
    q.health = health;
    q.netAt = at;
    q.netYaw = yaw;
    q.netRun = run;
    q.netAge = 0;
    if (down && q.state != PED_DOWN) {
        q.vx = vx, q.vz = vz;
        q.state = PED_DOWN;
        q.fall = 0;
        if (havePeople()) fallGait(q.gait, q.look, V3(q.x, q.y + sole(), q.z), q.yaw, V3(clampf(vx, -20, 20), 1.6f, clampf(vz, -20, 20)), rng.range(-3, 3));
        sfxAt(S_THUD, q.x, q.z, .9f);
    } else if (!down && q.state == PED_DOWN)
        getUp(q), q.state = PED_WALK;
    if (!down) q.state = q.foe ? PED_FOE : bits & 16 ? PED_FLEE : PED_WALK;
    return true;
}
void followPed(Ped &p, float dt) {
    p.netAge += dt;
    if (p.netAge > 5) {  // its owner went out of reach
        p.active = false;
        return;
    }
    if (p.state == PED_DOWN) {
        if (p.gait.down) {
            ragStep(p.gait, dt);
            V3 m = ragMiddle(p.gait);
            p.x = m.x, p.z = m.z;
        }
        p.fall = std::min(1.f, p.fall + dt * 4);
        return;
    }
    p.fall = std::max(0.f, p.fall - dt * 1.6f);
    V3 to = toHere(p.netAt) + fwdOf(p.netYaw) * (p.netRun * std::min(p.netAge, .3f)), d = to - V3(p.x, p.y, p.z);
    float e = len(d) > 8 ? 1 : std::min(1.f, 8 * dt);
    V3 f = fwdOf(p.netYaw) * (p.netAge < .3f && e < 1 ? p.netRun * dt : 0);
    p.x += d.x * e + f.x, p.y += d.y * e, p.z += d.z * e + f.z;
    if (p.gait.up <= .05f) p.yaw = wrapPi(p.yaw + wrapPi(p.netYaw - p.yaw) * std::min(1.f, 10 * dt));
    moveGait(p.gait, p.look, p.netRun, dt);
    p.gait.aim += ((p.aims ? 1.f : 0.f) - p.gait.aim) * std::min(1.f, 12 * dt);
    p.gait.hold = p.gun && !GUNS[p.gun].small;
    p.stride += (clampf(p.netRun / 2.4f, 0, 1.25f) - p.stride) * std::min(1.f, 8 * dt);
    p.phase = std::fmod(p.phase + (p.netRun > 0 ? 3.2f + p.netRun * 1.7f : 0) * dt, 2 * PI);
}

// ---------- the players ----------
static void putPlayer(Pack &p, float &tail, int &plane) {
    const Player &m = G.pl;
    bool down = m.gait.down || G.mode == M_DOWN || G.mode == M_CAUGHT, drives = m.car >= 0 && !m.rides;
    static unsigned seat = 0;
    seat = 0;
    if (m.car >= 0) {
        if (!G.cars[m.car].net) G.cars[m.car].net = newNet();
        seat = G.cars[m.car].net;
    }
    if (G.fly >= 0) plane = G.fly, tail = 1.5f;
    bool air = plane >= 0 && tail > 0 && plane < (int)flyers.size();
    p.u8((down ? 1 : 0) | (drives ? 2 : 0) | (m.rides ? 4 : 0) | (m.climb ? 8 : 0) | (air ? 16 : 0) | (G.fly >= 0 ? 32 : 0) | (onlineUse ? 64 : 0) | (m.gait.down ? 128 : 0));
    p.v3(toMap(V3(m.x, m.y, m.z)));
    p.fine(wrapPi(m.yaw), PI);
    p.part(m.vx, 12), p.part(m.vz, 12);
    p.part(m.gait.speed, 10);
    p.part(m.gait.aim, 1), p.part(m.gait.pitch, 1.6f), p.part(m.gait.low, 1.6f), p.part(m.gait.air, 1), p.part(m.gait.cycle, 1), p.part(m.gait.twist, 1.6f);
    p.u8(m.gun);
    p.u8((int)clampf(m.health, 0, 100));
    p.u32(seat);
    if (drives) putCar(p, G.cars[m.car]);
    if (!air) return;
    const Flyer &f = flyers[plane];
    p.u8(plane);
    p.v3(toMap(f.p));
    p.fine(wrapPi(f.yaw), PI), p.fine(f.pitch, PI), p.fine(wrapPi(f.roll), PI);
    p.fine(f.speed, 400), p.fine(f.vy, 200);
    p.part(f.thrust, 1), p.part(f.gear, 1), p.part(f.flaps, 1);
    p.part(f.gone > 0 ? 1.f : 0.f, 1);
}
static void getPlayer(Unpack &p, int from) {
    Mate &m = mates[from];
    int bits = p.u8();
    V3 at = p.v3();
    float yaw = p.fine(PI), vx = p.part(12), vz = p.part(12), run = p.part(10), aim = p.part(1), pitch = p.part(1.6f), low = p.part(1.6f), air = p.part(1), cycle = p.part(1), twist = p.part(1.6f);
    int gun = p.u8(), health = p.u8();
    unsigned seat = p.u32();
    int car = -1;
    if (p.bad || gun >= G_KINDS) return;
    m.carNet = seat;
    if (bits & 2) {
        if (!getCar(p, from, car)) return;
    } else if (seat)
        car = findCar(seat);
    m.car = car;
    if (from != 0 && !m.shown && host) sayToAll(m.name + " is here");
    V3 here = toHere(at);
    if (!m.shown || dist2d(here.x, here.z, m.x, m.z) > 14) m.x = here.x, m.y = here.y, m.z = here.z, m.yaw = yaw;
    m.shown = true;
    m.rides = (bits & 4) != 0;
    m.uses = (bits & 64) != 0;
    m.climbs = (bits & 8) != 0;
    m.at = at;
    m.v = car < 0 ? V3(vx, 0, vz) : V3();
    m.atYaw = yaw;
    m.age = 0;
    m.run = run, m.aim = aim, m.pitch = pitch, m.low = low, m.air = air, m.cycle = cycle, m.twist = twist;
    m.gun = gun;
    m.health = (float)health;
    m.down = bits & 1;
    bool lies = (bits & 128) != 0 && havePeople();
    if (lies && !m.gait.down && car < 0)
        fallGait(m.gait, m.look, V3(m.x, m.y + .12f, m.z), m.yaw, V3(vx, 1.2f, vz), rng.range(-2, 2));
    else if (!lies && m.gait.down)
        m.yaw = riseGait(m.gait, V3(here.x, here.y + .12f, here.z));
    int was = m.fly;
    m.fly = -1;
    if (!(bits & 16)) return;
    int i = p.u8();
    V3 q = p.v3();
    float y = p.fine(PI), up = p.fine(PI), roll = p.fine(PI), speed = p.fine(400), vy = p.fine(200), thrust = p.part(1), gear = p.part(1), flaps = p.part(1), gone = p.part(1);
    if (p.bad || i >= (int)flyers.size() || i == G.fly) return;
    if (bits & 32) m.fly = i;
    Flyer &f = flyers[i];
    if (was != i) f.p = toHere(q);
    m.plane = i;
    m.planeAt = q;
    m.planeV = V3(std::sin(y) * std::cos(up) * speed, vy, std::cos(y) * std::cos(up) * speed);
    m.planeYaw = y;
    m.planeAge = 0;
    f.pitch = up, f.roll = roll, f.speed = speed, f.vy = vy, f.thrust = thrust, f.gear = gear, f.flaps = flaps;
    f.air = q.y > groundH(f.p.x, f.p.z, q.y) + .4f;
    if (gone > .5f && f.gone <= 0) f.gone = 12;
}
void onlineMoves(float dt) {
    if (!on) return;
    for (int i = 0; i < NET_MAX; i++) {
        if (!isMate(i)) continue;
        Mate &m = mates[i];
        m.age += dt;
        m.planeAge += dt;
        if (m.plane >= 0 && m.plane < (int)flyers.size() && m.planeAge < 1.2f && m.plane != G.fly) {
            Flyer &f = flyers[m.plane];
            V3 to = toHere(m.planeAt) + m.planeV * std::min(m.planeAge, .5f), d = to - f.p;
            float e = len(d) > 90 ? 1 : std::min(1.f, 6 * dt);
            f.p = f.p + d * e + m.planeV * (e < 1 ? dt : 0);
            f.yaw = wrapPi(f.yaw + wrapPi(m.planeYaw - f.yaw) * std::min(1.f, 6 * dt));
            f.fan = std::fmod(f.fan + f.thrust * 30 * dt, 2 * PI);
        }
        if (m.car >= 0 && (m.car >= (int)G.cars.size() || !G.cars[m.car].active || G.cars[m.car].net != m.carNet)) m.car = -1;
        if (m.car < 0 && m.carNet) m.car = findCar(m.carNet);
        if (m.fly >= 0) {
            V3 q = flyers[m.fly].p;
            m.x = q.x, m.y = q.y, m.z = q.z;
            m.yaw = flyers[m.fly].yaw;
            continue;
        }
        if (m.car >= 0) {
            const Car &c = G.cars[m.car];
            m.x = c.x, m.y = c.y, m.z = c.z, m.yaw = c.yaw, m.vx = c.vx, m.vz = c.vz;
            m.gait = Gait();
            continue;
        }
        if (m.gait.down) {
            ragStep(m.gait, dt);
            V3 q = ragMiddle(m.gait);
            m.x = q.x, m.z = q.z;
            continue;
        }
        V3 to = toHere(m.at) + m.v * std::min(m.age, .3f), d = to - V3(m.x, m.y, m.z);
        float e = std::min(1.f, 11 * dt), go = m.age < .3f ? dt : 0;
        m.x += d.x * e + m.v.x * go;
        m.y += d.y * std::min(1.f, 14 * dt);
        m.z += d.z * e + m.v.z * go;
        m.vx = m.v.x, m.vz = m.v.z;
        if (m.gait.up <= .05f) m.yaw = wrapPi(m.yaw + wrapPi(m.atYaw - m.yaw) * std::min(1.f, 14 * dt));
        Gait &g = m.gait;
        g.act = m.climbs ? ACT_CLIMB : ACT_FREE;
        moveGait(g, m.look, m.run, dt);
        if (m.climbs) g.cycle = m.cycle;
        g.aim += (m.aim - g.aim) * e;
        if (g.aim < .01f) g.aim = 0;
        g.pitch += (m.pitch - g.pitch) * e;
        g.low += (m.low - g.low) * e;
        g.air += (m.air - g.air) * e;
        if (g.air < .01f) g.air = 0;
        g.twist += (m.twist - g.twist) * e;
        g.hold = m.gun && !GUNS[m.gun].small;
    }
    for (size_t i = 0; i < taken.size();)
        if (nowS > taken[i].second)
            taken.erase(taken.begin() + i);
        else
            i++;
    for (size_t i = 0; i < chat.size();)
        if ((chat[i].t -= dt) <= 0)
            chat.erase(chat.begin() + i);
        else
            i++;
}
static bool somebodyNear(float x, float z, float r) {
    for (int i = 0; i < NET_MAX; i++)
        if (isMate(i) && dist2d(x, z, mates[i].x, mates[i].z) < r) return true;
    return false;
}
void onlineSend(float dt) {
    static float fast = 0, slow = 0, world = 0, tail = 0;
    static int plane = -1;
    if (!on || !ready) return;
    tail -= dt;
    if ((fast += dt) >= .05f) {
        fast = std::min(fast - .05f, .05f);
        Pack p;
        putPlayer(p, tail, plane);
        post(N_STATE, ALL, p, true);
    }
    if ((slow += dt) >= .1f) {
        slow = std::min(slow - .1f, .1f);
        Pack p, q;
        int n = 0;
        p.u16(0);
        for (size_t i = 0; i < G.cars.size() && n < 200; i++) {
            Car &c = G.cars[i];
            if (!c.active || c.owner >= 0 || c.ai == AI_PLAYER) continue;
            if (c.ai != AI_FOE && c.ai != AI_CONVOY && !somebodyNear(c.x, c.z, 260)) continue;
            putCar(p, c);
            n++;
        }
        p.s[0] = (char)(n & 255), p.s[1] = (char)(n >> 8);
        post(N_CARS, ALL, p, true);
        n = 0;
        q.u16(0);
        for (Ped &c : G.peds) {
            if (!c.active || c.owner >= 0 || n >= 200 || (!c.foe && !somebodyNear(c.x, c.z, 150))) continue;
            putPed(q, c);
            n++;
        }
        q.s[0] = (char)(n & 255), q.s[1] = (char)(n >> 8);
        post(N_PEDS, ALL, q, true);
    }
    if (host && (world += dt) >= 2) {
        world = 0;
        Pack p;
        p.f(G.time);
        p.f(G.clock);
        p.u8(G.sky);
        p.u8(weather);
        post(N_WORLD, ALL, p);
    }
}
void onlineShift(V3 d) {
    for (Mate &m : mates) {
        m.x += d.x, m.z += d.z;
        for (V3 &p : m.gait.pt) p = p + d;
        for (V3 &p : m.gait.was) p = p + d;
    }
}

// ---------- what players do to each other ----------
void shotSeen(V3 a, V3 b, int gun) {
    if (!on) return;
    Pack p;
    p.v3(toMap(a));
    p.v3(toMap(b));
    p.u8(gun);
    post(N_SHOT, ALL, p, true);
}
static void showShot(V3 a, V3 b, int gun) {
    Bolt q = {a, b, gun ? .07f : .22f, gun != 0};
    if (dist2d(a.x, a.z, G.pl.x, G.pl.z) > 300) return;
    G.bolts.push_back(q);
    if (gun) puff(a, norm(b - a) * 1.5f, .06f, .34f, 1, V3(1, .78f, .38f), true);
    sparks(b, 2);
    sfxAt(GUNS[gun].sound, a.x, a.z, 1);
}
void hitTheirPed(const Ped &c, float damage, bool head, V3 dir) {
    Pack p;
    p.u32(c.net);
    p.f(damage);
    p.u8(head);
    p.f(dir.x);
    p.f(dir.z);
    post(N_HITPED, c.owner, p);
}
void hitTheirCar(const Car &c, float damage, float stall) {
    Pack p;
    p.u32(c.net);
    p.f(damage);
    p.f(stall);
    post(N_HITCAR, c.owner, p);
}
void hurtPlayer(int id, float damage, V3 from, int by) {
    Pack p;
    p.f(damage);
    p.v3(toMap(from));
    p.u8(by < 0 ? ALL : by);
    if (id != myId) {
        post(N_HURT, id, p);
        return;
    }
    Player &me = G.pl;
    if (G.mode != M_PLAY && G.mode != M_PAUSE) return;
    me.hitBy = by;
    if (me.car >= 0) {
        if (!me.rides) G.cars[me.car].health -= damage * .55f;
        hurt(damage * .22f);
    } else if (by < 0 && me.cover && me.aim <= 0 && hidden(from.x, from.z))
        sparks(V3(me.x, me.y + 1, me.z) - me.coverN * .4f, 4);  // the cover takes it
    else
        hurt(damage);
}
void hitMate(int id, float damage) { hurtPlayer(id, damage, V3(G.pl.x, G.pl.y, G.pl.z), myId); }
void sendView(int id, const OpView &v) {
    if (id == myId) {
        op = v;
        return;
    }
    Pack p;
    p.u8(v.kind);
    p.u8(v.phase);
    p.f(v.timer);
    p.f(v.bar);
    p.u8(v.lives + 1);
    p.u8(v.in);
    p.u8(v.role);
    p.u8(v.goalOn);
    p.v3(v.goal);
    p.text(v.text);
    p.text(v.barName);
    for (int s : v.score) p.u16(s);
    p.u8((int)std::min(v.marks.size(), (size_t)12));
    for (size_t i = 0; i < v.marks.size() && i < 12; i++) p.v3(v.marks[i]);
    post(N_VIEW, id, p, true);
}
void orderPlace(int id, const PlaceOrder &o) {
    if (id == myId) {
        placeMe(o);
        return;
    }
    Pack p;
    p.v3(o.at);
    p.f(o.yaw);
    p.u8(o.car + 1);
    p.u8(o.gun + 1);
    p.u8(o.clear);
    post(N_PLACE, id, p);
}
static void obey(int kind, const std::string &a, const std::string &b, float v) {
    if (kind == OR_BANNER || kind == OR_BADBANNER) {
        banner(a, b, kind == OR_BANNER);
        soundPlay(kind == OR_BANNER ? S_WIN : S_LOSE_JINGLE);
    }
    if (kind == OR_CASH && v > 0) {
        G.pl.cash += (int)clampf(v, 0, 20000);
        soundPlay(S_CASH);
    }
    if (kind == OR_REVIVE) reviveMe();
    if (kind == OR_HEAT) G.heat = clampf(v, 0, 5), G.evade = 0;
    if (kind == OR_END) endOfMission();
    if (kind == OR_SAY) say(a.c_str(), b.c_str(), 6);
}
void order(int id, OrderKind kind, const std::string &a, const std::string &b, float v) {
    if (id < 0 || id != myId) {
        Pack p;
        p.u8(kind);
        p.text(a);
        p.text(b);
        p.f(v);
        post(N_ORDER, id < 0 ? ALL : id, p);
    }
    if (id < 0 || id == myId) obey(kind, a, b, v);
}
void opAsk(int kind) {
    if (host) {
        opStart(kind, 0);
        return;
    }
    Pack p;
    p.u8(kind);
    post(N_ASK, 0, p);
}
void tellDown(int by) {  // I went down
    if (host) {
        opDown(0, by);
        return;
    }
    Pack p;
    p.u8(by < 0 ? ALL : by);
    post(N_DOWN, 0, p);
}

// ---------- messages ----------
static void tellNames() {
    Pack p;
    for (int i = 0; i < NET_MAX; i++) {
        bool there = i == 0 || mates[i].on;
        p.u8(there);
        if (there) p.text(playerName(i));
    }
    post(N_NAMES, ALL, p);
}
static void welcome(int who, Unpack &p) {  // for the host: somebody wants in
    std::string version = p.text(), name = cleanName(p.text());
    if (p.bad || version != VERSION_TAG) {
        std::string s;
        Pack q;
        q.text(std::string("The host has game version ") + VERSION_TAG + ". Everybody needs the same one.");
        s += (char)N_NO, s += (char)0, s += (char)who, s += q.s;
        netSend(who, s);
        netKick(who);
        return;
    }
    Mate &m = mates[who];
    m = Mate();
    m.on = true;
    m.name = name;
    m.look = lookFor(who);
    Pack q;
    q.text(maps[mapNow].file);
    q.f(G.time);
    q.f(G.clock);
    q.u8(G.sky);
    q.u8(weather);
    post(N_WELCOME, who, q);
    tellNames();
}
static void enter(int id, Unpack &p) {  // for a guest: the host said yes
    std::string file = p.text();
    float time = p.f(), clock = p.f();
    int sky = p.u8(), w = p.u8();
    int map = -1;
    for (size_t i = 0; i < maps.size(); i++)
        if (maps[i].file == file) map = (int)i;
    if (p.bad || id < 1 || id >= NET_MAX || map < 0) {
        onlineLeave("The host plays on a map that this PC doesn't have");
        netMenu.status = "The host plays on a map that this PC doesn't have";
        return;
    }
    if (map != mapNow) loadMap(map);
    myId = id;
    newGame();
    freshStart();
    on = ready = true;
    host = false;
    mates[0].on = true;
    mates[0].look = lookFor(0);
    G.pl.look = lookFor(id);
    startPlay();
    notify("You are in. O: the missions, I: write to your friends");
    G.time = std::max(2.f, time);
    G.clock = clampf(clock, 0, 23.99f);
    if (w < W_KINDS && sky >= W_CLEAR && sky < W_KINDS) weather = w, G.sky = sky;
    moveWeather(0, true);
    for (size_t i = 0; i < G.cars.size(); i++) removeCar((int)i);  // the streets around the host are already busy
    for (Ped &q : G.peds) q.active = false;
    G.goal.on = false;
    G.step = -1;
    moved = true;
    netMenu.open = false;
    netMenu.status = "";
    netListen(false);
    Pack q;
    post(N_ASK, 0, q);  // where shall I stand?
}
static void handle(const std::string &s, int link) {
    if (s.size() < 3) return;
    int kind = (unsigned char)s[0], from = host ? link : (unsigned char)s[1], to = (unsigned char)s[2];
    Unpack p(s, 3);
    if (from >= NET_MAX) return;
    if (host) {
        if (kind == N_HELLO) {
            if (!mates[link].on) welcome(link, p);
            return;
        }
        if (!mates[link].on) return;
        if (kind == N_WELCOME || kind == N_NO || kind == N_NAMES || kind == N_WORLD || kind == N_VIEW || kind == N_PLACE || kind == N_ORDER) return;  // only the host may
        if (to != 0) {  // pass it on under the sender's real number
            std::string t = s;
            t[1] = (char)link;
            bool often = kind == N_STATE || kind == N_CARS || kind == N_PEDS || kind == N_SHOT;
            for (int i = 1; i < NET_MAX; i++)
                if (i != link && mates[i].on && (to == ALL || to == i)) netSend(i, t, often);
            if (to != ALL) return;
        }
    } else if (kind == N_WELCOME) {
        if (!on) enter(to, p);
        return;
    } else if (kind == N_NO) {
        std::string why = p.text();
        netClose();
        netMenu.status = why;
        return;
    }
    if (!on || from == myId) return;
    if (kind == N_NAMES) {
        for (int i = 0; i < NET_MAX; i++) {
            bool there = p.u8() != 0;
            std::string n = there ? cleanName(p.text()) : "";
            if (p.bad) return;
            if (i == myId) continue;
            if (!there && mates[i].on) {
                sayToAll(mates[i].name + " left");
                forget(i);
            }
            if (there) {
                if (!mates[i].on) mates[i].look = lookFor(i);
                mates[i].on = true;
                mates[i].name = n;
            }
        }
        return;
    }
    if (!mates[from].on) return;
    if (kind == N_STATE) getPlayer(p, from);
    if (kind == N_CARS || kind == N_PEDS) {
        bool cars = kind == N_CARS;
        int n = p.u16(), i;
        std::vector<char> seen(cars ? G.cars.size() + n + 1 : G.peds.size() + n + 1, 0);
        for (int k = 0; k < n; k++) {
            if (!(cars ? getCar(p, from, i) : getPed(p, from, i))) return;
            if (i >= 0 && i < (int)seen.size()) seen[i] = 1;
        }
        if (cars) {
            for (size_t k = 0; k < G.cars.size(); k++)
                if (G.cars[k].active && G.cars[k].owner == from && !seen[k] && G.cars[k].net != mates[from].carNet) removeCar((int)k);
        } else
            for (size_t k = 0; k < G.peds.size(); k++)
                if (G.peds[k].active && G.peds[k].owner == from && !seen[k]) G.peds[k].active = false;
    }
    if (kind == N_WORLD) {
        float time = p.f(), clock = p.f();
        int sky = p.u8(), w = p.u8();
        if (p.bad) return;
        if (std::fabs(time - G.time) > .25f) G.time = std::max(2.f, time);  // so that traffic lights agree
        if (std::fabs(clock - G.clock) > .02f) G.clock = clampf(clock, 0, 23.99f);
        if (w < W_KINDS && sky >= W_CLEAR && sky < W_KINDS) weather = w, G.sky = sky;
    }
    if (kind == N_SHOT) {
        V3 a = toHere(p.v3()), b = toHere(p.v3());
        int gun = p.u8();
        if (!p.bad && gun < G_KINDS) showShot(a, b, gun);
    }
    if (kind == N_HITPED) {
        int i = findPed(p.u32());
        float d = p.f();
        bool head = p.u8() != 0;
        V3 dir;
        dir.x = p.f(), dir.z = p.f();
        if (p.bad || i < 0 || G.peds[i].owner >= 0 || G.peds[i].state == PED_DOWN) return;
        if (d <= 0)
            knock(G.peds[i], clampf(dir.x, -1, 1) * 2, clampf(dir.z, -1, 1) * 2, 1);
        else
            hitPerson(G.peds[i], clampf(d, 0, 400), 1, norm(V3(dir.x, 0, dir.z)), head, from);
    }
    if (kind == N_HITCAR) {
        int i = findCar(p.u32());
        float d = p.f(), stall = p.f();
        if (p.bad || i < 0 || G.cars[i].owner >= 0) return;
        Car &c = G.cars[i];
        if (c.ai == AI_CONVOY || (c.ai == AI_PLAYER && !opHurts(from))) return;
        if (c.ai == AI_PLAYER) G.pl.hitBy = from;
        bool alive = c.health > 0;
        c.health -= clampf(d, 0, 200);
        c.stall = std::max(c.stall, clampf(stall, 0, 9));
        if (c.ai == AI_PARKED) c.health = std::max(c.health, 5.f);
        if (alive && c.health <= 0 && c.ai == AI_FOE) opKill(from, true);
    }
    if (kind == N_HURT) {
        float d = p.f();
        V3 at = toHere(p.v3());
        int by = p.u8();
        if (p.bad || (from != 0 && (by != from || !opHurts(from)))) return;
        hurtPlayer(myId, clampf(d, 0, 200), at, by == ALL ? -1 : by);
    }
    if (kind == N_TAKE) {
        int i = findCar(p.u32());
        if (i >= 0 && G.cars[i].owner < 0 && G.cars[i].ai != AI_PLAYER) removeCar(i);
    }
    if (kind == N_CHAT) {
        std::string t = p.text();
        if (!t.empty()) sayToAll(mates[from].name + ": " + t), soundPlay(S_UI);
    }
    if (kind == N_VIEW) {
        OpView v;
        v.kind = p.u8();
        v.phase = p.u8();
        v.timer = p.f();
        v.bar = p.f();
        v.lives = p.u8() - 1;
        v.in = p.u8();
        v.role = p.u8();
        v.goalOn = p.u8() != 0;
        v.goal = p.v3();
        v.text = p.text();
        v.barName = p.text();
        for (int &s : v.score) s = p.u16();
        int n = p.u8();
        for (int i = 0; i < n && i < 12; i++) v.marks.push_back(p.v3());
        if (!p.bad && v.kind < OP_KINDS) op = v;
    }
    if (kind == N_PLACE) {
        PlaceOrder o;
        o.at = p.v3();
        o.yaw = p.f();
        o.car = p.u8() - 1;
        o.gun = p.u8() - 1;
        o.clear = p.u8();
        if (!p.bad && o.car < C_TYPES && o.gun < G_KINDS) placeMe(o);
    }
    if (kind == N_ORDER) {
        int k = p.u8();
        std::string a = p.text(), b = p.text();
        float v = p.f();
        if (!p.bad) obey(k, a, b, v);
    }
    if (kind == N_ASK && host) {
        if (p.at >= s.size()) {  // a new player: beside the host
            V3 at(G.pl.x, G.pl.y, G.pl.z), side = rightOf(G.pl.yaw);
            float off = (from + 1) / 2 * (from % 2 ? 1.6f : -1.6f), x = at.x + side.x * off, z = at.z + side.z * off;
            if (G.fly < 0 && std::fabs(groundH(x, z, at.y) - at.y) < .6f) pushOut(x, z, .4f, at.y + .5f, 0);
            if (G.fly >= 0) x = DEPOT.x + from, z = DEPOT.z + from, at.y = 0;
            PlaceOrder o = {toMap(V3(x, at.y, z)), G.pl.yaw, -1, -1, 0};
            orderPlace(from, o);
            return;
        }
        opStart(p.u8(), from);
    }
    if (kind == N_DOWN && host) {
        int by = p.u8();
        opDown(from, by >= NET_MAX ? -1 : by);
    }
}
double lastPoll() { return nowS; }
void onlinePoll(double now) {
    static double called = 0;
    nowS = now;
    bool joining = !on && netState() != NET_OFF;
    if (!on && !joining && !netMenu.open) return;
    netPoll(now);
    if (hosting() && now - called > 1.5) {
        called = now;
        if (playersOn() < NET_MAX) netAnnounce(playerName(0) + " on " + maps[mapNow].title);
    }
    NetEvent e;
    while (netNext(e)) {
        if (e.kind == NetEvent::MESSAGE) {
            handle(e.data, e.who);
            continue;
        }
        if (host) {
            if (e.kind == NetEvent::LEFT && mates[e.who].on) {
                sayToAll(mates[e.who].name + " left");
                forget(e.who);
                opLeft(e.who);
                tellNames();
            }
            continue;
        }
        if (e.kind == NetEvent::JOINED) {
            Pack p;
            p.text(VERSION_TAG);
            p.text(playerName(myId));
            std::string s;
            s += (char)N_HELLO, s += (char)0, s += (char)0, s += p.s;
            netSend(0, s);
            netMenu.status = "Loading the host's city ...";
        } else if (on)
            onlineLeave("The connection to the host is gone");
        else if (netMenu.status.compare(0, 8, "The host") != 0)
            netMenu.status = "No answer. Is the address right, and has the host allowed the game in the Windows firewall?";
    }
}

// ---------- the screen ----------
int netRows() { return on ? 1 : NR_GAMES + (int)netGames(nowS).size(); }
void openNetMenu(bool open) {
    netMenu.open = open;
    netMenu.row = netMenu.name.empty() ? NR_NAME : NR_HOST;
    if (on) netMenu.row = 0;
    netListen(open && !on);
}
void netMenuMove(int by) {
    int n = netRows();
    netMenu.row = (netMenu.row + by + n) % n;
}
void netMenuPress(int row) {
    if (on) {
        onlineLeave();
        openNetMenu(false);
        return;
    }
    if (row == NR_NAME || row == NR_ADDRESS) {
        netMenu.row = row + 1;
        return;
    }
    if (row == NR_HOST) {
        onlineHost();
        if (on) openNetMenu(false);
        return;
    }
    if (row >= NR_GAMES) {
        const std::vector<NetGame> &g = netGames(nowS);
        if (row - NR_GAMES >= (int)g.size()) return;
        netMenu.address = g[row - NR_GAMES].address;
    }
    if (netMenu.address.empty()) {
        netMenu.row = NR_ADDRESS;
        netMenu.status = "Type your friend's address first";
        return;
    }
    if (netState() == NET_OFF) onlineJoin(netMenu.address);
}
void netMenuKey(unsigned char k) {
    if (netMenu.writing) {
        std::string &s = netMenu.line;
        if (k == 13 && !s.empty()) {
            Pack p;
            p.text(s);
            post(N_CHAT, ALL, p);
            sayToAll(playerName(myId) + ": " + s);
        }
        if (k == 13 || k == 27)
            netMenu.writing = false;
        else if (k == 8 || k == 127) {
            if (!s.empty()) s.resize(s.size() - 1);
        } else if (k >= 32 && k < 127 && s.size() < 80)
            s += (char)k;
        return;
    }
    if (k == 27) {
        if (!on && netState() != NET_OFF) netClose(), netMenu.status = "";
        openNetMenu(false);
        return;
    }
    if (k == 13) {
        netMenuPress(netMenu.row);
        return;
    }
    if (k == 9) netMenuMove(1);
    if (netMenu.row == NR_JOIN && k > 32) netMenu.row = NR_ADDRESS;
    if (on || (netMenu.row != NR_NAME && netMenu.row != NR_ADDRESS)) return;
    bool name = netMenu.row == NR_NAME;
    std::string &s = name ? netMenu.name : netMenu.address;
    if (k == 8 || k == 127) {
        if (!s.empty()) s.resize(s.size() - 1);
    } else if (k > 32 - name && k < 127 && s.size() < (name ? 14u : 40u))
        s += (char)k;
}
