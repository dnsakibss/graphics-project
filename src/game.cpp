#include "airport.h"
#include "carlamps.h"
#include "render.h"
#include "game.h"
#include "city.h"
#include "sound.h"
#include "flight.h"
#include "online.h"
Game G;
Rng rng(20261);
static Input prevIn;
static const V3 PAINTS[] = {V3(.80f, .24f, .18f), V3(.16f, .36f, .52f), V3(.88f, .88f, .85f),
                            V3(.20f, .21f, .23f), V3(.55f, .58f, .60f), V3(.18f, .48f, .42f),
                            V3(.90f, .62f, .20f), V3(.46f, .22f, .32f), V3(.62f, .72f, .74f)};

// ---------- small effects ----------
void puff(V3 p, V3 v, float life, float size, float grow, V3 c, bool add) {
    if (G.parts.size() < 500) {
        Particle q = {p, v, life, life, size, grow, c, add};
        G.parts.push_back(q);
    }
}
void sparks(V3 p, int n) {
    for (int i = 0; i < n; i++)
        puff(p, V3(rng.range(-5, 5), rng.range(1, 5), rng.range(-5, 5)), rng.range(.2f, .5f), .09f, 0,
             V3(1, .75f, .35f), true);
}
void sfxAt(Sfx s, float x, float z, float vol) {  // quieter with distance, panned by direction
    float dx = x - G.pl.x, dz = z - G.pl.z, d = std::sqrt(dx * dx + dz * dz);
    if (d > 90) return;
    V3 r = rightOf(G.camYaw);
    soundPlay(s, vol / (1 + d * .09f), d < 1 ? 0 : (dx * r.x + dz * r.z) / d * .7f);
}
void say(const char *who, const char *text, float t) {
    G.sayWho = who;
    G.sayText = text;
    G.sayTime = t;
}
void notify(const std::string &t) {
    G.note = t;
    G.noteTime = 3.5f;
}
// Behind cover the patrol on the other side neither sees nor hits the player, and a crouched player is harder to notice.
bool hidden(float x, float z) {
    const Player &p = G.pl;
    float dx = x - p.x, dz = z - p.z, d = dist2d(x, z, p.x, p.z);
    if (p.cover && p.aim <= 0 && dx * p.coverN.x + dz * p.coverN.z < -.15f * d) return true;
    return p.sneak && d > 28;
}
void addHeat(float h) {
    if (opOn() && !opHeat()) return;
    G.heat = clampf(G.heat + h, 0, 5);
    G.evade = 0;
}
Look randomLook() {
    static const V3 SK[] = {V3(.95f, .78f, .65f), V3(.80f, .60f, .45f), V3(.58f, .40f, .28f), V3(.38f, .26f, .19f),
                            V3(.88f, .69f, .52f)};
    static const V3 TP[] = {V3(.85f, .32f, .25f), V3(.24f, .45f, .62f), V3(.92f, .88f, .80f), V3(.35f, .55f, .38f),
                            V3(.93f, .70f, .28f), V3(.42f, .33f, .50f), V3(.28f, .30f, .33f), V3(.72f, .50f, .56f)};
    static const V3 LG[] = {V3(.22f, .27f, .38f), V3(.18f, .18f, .20f), V3(.58f, .50f, .38f), V3(.38f, .40f, .42f)};
    static const V3 HR[] = {V3(.12f, .09f, .08f), V3(.33f, .20f, .12f), V3(.72f, .55f, .30f), V3(.62f, .60f, .58f),
                            V3(.52f, .22f, .12f)};
    Look l = {SK[rng.i(5)], TP[rng.i(8)], LG[rng.i(4)], HR[rng.i(5)], false};
    if (cityOn) {
        l.skin = mix(V3(.42f, .28f, .19f), V3(.70f, .50f, .36f), rng.f());
        l.hair = rng.f() < .1f ? V3(.55f, .54f, .52f) : V3(.07f, .05f, .05f);
    }
    static Rng dress(77);  // its own numbers, so that the traffic stays the same
    if (havePeople()) {
        int men = firstWoman(), all = peopleCount();
        l.body = all > men && dress.f() < .36f ? men + dress.i(all - men) : men > 1 ? 1 + dress.i(men - 1) : 0;
    }
    return l;
}

// ---------- cars ----------
int spawnCar(int type, float x, float z, float yaw, Ai ai) {
    size_t i = 0;
    while (i < G.cars.size() && G.cars[i].active) i++;
    if (i == G.cars.size()) {
        if (i >= (online() ? 280u : cityOn ? 170u : 110u)) return -1;
        G.cars.push_back(Car());
    }
    Car c;
    c.active = true;
    c.type = type;
    c.x = x;
    c.z = z;
    c.yaw = yaw;
    c.ai = ai;
    c.lane = rng.i(6);
    c.y = cityOn ? cityHeight(x, z, 0) : 0;
    c.driver = randomLook();
    c.occupied = ai == AI_TRAFFIC || ai == AI_PATROL || ai == AI_VAN;
    c.cruise = type == C_RICKSHAW ? rng.range(3.5f, 5.5f) : type == C_CNG ? rng.range(8, 11) : isBike(type) ? rng.range(10.5f, 15) : rng.range(10, 14);
    static const V3 REAL[] = {V3(.90f, .90f, .88f), V3(.92f, .92f, .91f), V3(.62f, .64f, .66f), V3(.72f, .74f, .76f), V3(.04f, .04f, .05f),
                              V3(.20f, .21f, .23f), V3(.42f, .05f, .07f), V3(.08f, .14f, .32f), V3(.50f, .46f, .40f), V3(.30f, .34f, .38f)},
                    BUS[] = {V3(.70f, .08f, .08f), V3(.08f, .28f, .52f), V3(.06f, .40f, .24f), V3(.86f, .46f, .06f), V3(.38f, .10f, .34f)},
                    HOOD[] = {V3(.80f, .10f, .15f), V3(.10f, .35f, .70f), V3(.08f, .50f, .28f), V3(.92f, .66f, .08f), V3(.60f, .12f, .50f)},
                    BIKE[] = {V3(.030f, .030f, .034f), V3(.45f, .03f, .03f), V3(.03f, .08f, .34f), V3(.030f, .030f, .034f), V3(.36f, .38f, .40f)},
                    RACER[] = {V3(.02f, .10f, .48f), V3(.50f, .03f, .03f), V3(.05f, .05f, .06f), V3(.02f, .10f, .48f)};
    c.paint = type == C_TAXI       ? V3(.95f, .72f, .08f)
              : type == C_POLICE   ? V3(.06f, .16f, .38f)
              : type == C_CNG      ? V3(.02f, .36f, .16f)
              : type == C_BUS      ? BUS[rng.i(5)]
              : type == C_RICKSHAW ? HOOD[rng.i(5)]
              : type == C_BIKE     ? BIKE[rng.i(5)]
              : type == C_RBIKE    ? RACER[rng.i(4)]
              : type == C_SPORT    ? PAINTS[rng.i(9)]
                                   : REAL[rng.i(10)];
    static const char *const SERIES[] = {"KA", "KHA", "GA", "GHA", "CHA"};
    char num[48];
    std::snprintf(num, sizeof num, "%s %s,|%02d-%04d", mapNow >= 0 && cityOn ? maps[mapNow].plate.c_str() : "Dhaka Metro",
                  type == C_CNG ? "THA" : type == C_BUS ? "BA" : isBike(type) ? "LA" : SERIES[rng.i(5)],
                  11 + rng.i(40), 1000 + rng.i(8999));
    c.plate = num;
    if (isBike(type) && !c.occupied) c.roll = -.17f;  // on its stand
    G.cars[i] = c;
    return (int)i;
}
static bool roadClear(float x, float z, float r) {
    for (const Car &c : G.cars)
        if (c.active && dist2d(c.x, c.z, x, z) < r) return false;
    return true;
}

static bool inWater(float x, float z, float y) {  // not while a low bridge is under the feet
    return isWater(x, z) && !(cityOn && roadGap(x, z, y + 1) < .3f);
}
// Street lamps that a car can reach now. The highway has thousands more.
static const std::vector<int> &nearLamps() {
    static std::vector<int> near;
    static V3 at(1e9f, 0, 0);
    static size_t all = 0;
    if (all != lamps.size() || dist2d(at.x, at.z, G.pl.x, G.pl.z) > 60) {
        at = V3(G.pl.x, 0, G.pl.z);
        all = lamps.size();
        near.clear();
        for (size_t i = 0; i < all; i++)
            if (dist2d(lamps[i].x, lamps[i].z, at.x, at.z) < 400) near.push_back((int)i);
    }
    return near;
}
// The player's motorbike: steering leans it over, and the lean is what turns it. The lean settles without swinging
// past, so that the bike comes back upright by itself. Returns how fast it turns.
static const float LEAN_PULL = 9.81f * 1.75f;  // tyres that hold better than real ones, for city corners
static float rideBike(Car &c, float vf, bool hand, float dt) {
    float v = std::fabs(vf), way = vf < 0 ? -1.f : 1.f;
    float top = (c.type == C_RBIKE ? .92f : .80f) - .16f * G.rain;
    float most = std::min(std::min(v * .52f, 1.9f), LEAN_PULL * std::tan(top) / std::max(v, 1.f)) * (hand && v > 4 ? 1.25f : 1);
    float ask = c.steerNow * most, to = std::atan(ask * v / LEAN_PULL);
    if (v < 1.2f) to = .05f * (1 - v / 1.2f);  // rests on the left foot
    float w = mix(10, 7.5f, smooth(8, 28, v));
    c.tiltV += ((to - c.tilt) * w * w - 2 * w * c.tiltV) * dt;
    c.tilt += c.tiltV * dt;
    return mix(ask, LEAN_PULL * std::tan(c.tilt) / std::max(v, 1.f), smooth(2.5f, 7, v)) * way;
}
static void carPhysics(Car &c, float dt) {
    updateBlink(c, dt);
    const CarSpec &s = SPEC[c.type];
    bool dead = c.health <= 0 || c.stall > 0;
    if (c.stall > 0) {
        c.stall -= dt;
        if (rng.f() < dt * 12)
            puff(V3(c.x + rng.range(-1, 1), c.y + rng.range(.5f, 1.6f), c.z + rng.range(-1, 1)), V3(0, 1, 0), .25f,
                 .18f, .4f, V3(.4f, .95f, 1), true);
    }
    V3 f = fwdOf(c.yaw), r = rightOf(c.yaw);
    float vf = c.vx * f.x + c.vz * f.z, vl = c.vx * r.x + c.vz * r.z;
    float gh = groundH(c.x, c.z, c.y);
    bool ground = c.y <= gh + .06f, ridden = isBike(c.type) && c.ai == AI_PLAYER && c.lying == 0;
    c.brakeLight = false;
    float th = dead ? 0 : c.throttle, rate = 0;
    bool hand = c.hand || (dead && std::fabs(vf) < 4) || c.ai == AI_PARKED;
    if (ground) {
        if (th > 0)
            vf += (vf < -1 ? 20 : s.accel * std::max(0.f, 1 - vf / s.top)) * th * dt;
        else if (th < 0) {
            if (vf > .6f) {
                vf = std::max(0.f, vf + th * 21 * dt);
                c.brakeLight = true;
            } else if (!c.braking)
                vf = std::max(ridden ? -1.8f : -9.f, vf + th * (ridden ? 3 : 7) * dt);  // a bike is pushed back with the feet
        }
        if (hand) {
            float b = 9 * dt;
            vf = vf > b ? vf - b : vf < -b ? vf + b : 0;
            c.brakeLight = true;
        }
        if (th <= 0 && std::fabs(vf) < .3f) c.brakeLight = true;  // waiting with a foot on the brake
        vf -= vf * (.05f + (th == 0 ? .28f : 0) + (dead ? .8f : 0)) * dt;
        c.steerNow += clampf(c.steer - c.steerNow, -4.5f * dt, 4.5f * dt);
        float lock = .60f / (1 + std::pow(std::fabs(vf) / 13, 1.5f));
        if (hand) lock *= 1.45f;
        float want = ridden ? rideBike(c, vf, hand, dt) : std::tan(c.steerNow * lock) * vf / (s.wheelZ * 2);
        c.yaw += want * dt;
        rate = want;
        float wet = 1 - .3f * G.rain, grip = hand && std::fabs(vf) > 3 ? (ridden ? 4 : 1.5f) : s.grip * wet * (ridden ? 1.6f : 1);
        float before = std::fabs(vl);
        vl *= std::exp(-grip * dt);
        if (std::fabs(vf) > 4) vf += (vf > 0 ? 1 : -1) * (before - std::fabs(vl)) * .35f;
        if (before > 3.6f && c.y < .1f && dist2d(c.x, c.z, G.pl.x, G.pl.z) < 90) {  // tyre marks and smoke
            for (int k = -1; k <= 1; k += 2) {
                V3 p = V3(c.x, 0, c.z) - f * s.wheelZ + r * (isBike(c.type) ? 0 : k * s.halfW * .85f), q = p + V3(c.vx, 0, c.vz) * dt * 1.2f;
                Skid sk = {p - r * .11f, p + r * .11f, q + r * .11f, q - r * .11f, 14};
                if (G.skids.size() > 900) G.skids.erase(G.skids.begin(), G.skids.begin() + 100);
                G.skids.push_back(sk);
                if (rng.f() < .35f)
                    puff(p + V3(0, .2f, 0), V3(rng.range(-.5f, .5f), .8f, rng.range(-.5f, .5f)), .9f, .4f, 1.6f,
                         V3(.80f, .80f, .80f));
            }
        }
        f = fwdOf(c.yaw);
        r = rightOf(c.yaw);
        c.vx = f.x * vf + r.x * vl;
        c.vz = f.z * vf + r.z * vl;
    }
    c.yaw = wrapPi(c.yaw + c.spin * dt);
    c.spin *= std::exp((ridden ? -12 : -3.2f) * dt);  // a rider catches the bike after a bump
    c.wheel = std::fmod(c.wheel + vf / s.wheelR * dt, 2 * PI);
    float ox = c.x, oz = c.z;
    c.x += c.vx * dt;
    c.z += c.vz * dt;
    float ng = groundH(c.x, c.z, c.y);
    if (ng > c.y + .9f) {
        c.x = ox;
        c.z = oz;
        c.vx *= -.3f;
        c.vz *= -.3f;
        ng = groundH(c.x, c.z, c.y);
    }  // the side of a ramp is a wall
    c.vy -= 14 * dt;
    c.y += c.vy * dt;
    if (c.y <= ng) {
        if (c.vy < -7) {
            sfxAt(S_CRASH, c.x, c.z, .6f);
            c.health -= (-c.vy - 7) * 1.6f;
            sparks(V3(c.x, ng + .2f, c.z), 6);
            if (c.ai == AI_PLAYER) G.shake = .4f;
        }
        float rise = (ng - gh) / std::max(dt, 1e-4f);
        c.y = ng;
        c.vy = ng > .02f && rise > 0 ? std::min(rise, cityOn ? c.speed() * .1f : 12.f) : 0;
    }
    float hf = groundH(c.x + f.x * s.wheelZ, c.z + f.z * s.wheelZ, c.y),
          hb = groundH(c.x - f.x * s.wheelZ, c.z - f.z * s.wheelZ, c.y);
    float want =
        c.y > ng + .1f
            ? -std::atan2(c.vy, std::max(6.f, std::fabs(vf))) * .7f
            : -std::atan2(hf - hb, s.wheelZ * 2) -
                  clampf((th > 0 ? th : 0) * .018f - (c.brakeLight ? .025f : 0) * (std::fabs(vf) > 2), -.05f, .05f);
    c.pitch += (want - c.pitch) * std::min(1.f, 9 * dt);
    if (isBike(c.type)) {  // leans into the bend; at rest on its stand, or flat on the road after a fall
        float to = c.lying != 0 ? c.lying * 1.36f : !c.occupied ? -.17f : ridden ? -c.tilt : -std::atan(clampf(rate * vf / LEAN_PULL, -1, 1));
        c.roll += (to - c.roll) * std::min(1.f, (ridden ? 22 : 5) * dt);
        if (!ridden) c.tilt = -c.roll, c.tiltV = 0;
    } else
        c.roll += (clampf(c.steerNow * vf * .0032f, -.08f, .08f) - c.roll) * std::min(1.f, 7 * dt);
    // walls: one circle over each axle
    for (int e = -1; e <= 1; e += 2) {
        float px = c.x + f.x * e * s.halfL * .56f, pz = c.z + f.z * e * s.halfL * .56f, qx = px, qz = pz;
        V3 n;
        if (!pushOut(qx, qz, s.halfW * 1.08f, c.y + .5f, &n)) continue;
        c.x += qx - px;
        c.z += qz - pz;
        float vn = c.vx * n.x + c.vz * n.z;
        if (vn >= 0) continue;
        c.vx -= n.x * vn * 1.3f;
        c.vz -= n.z * vn * 1.3f;
        float rub = std::pow(.97f, dt * 60);  // the same scrape at any frame rate
        c.vx *= rub;
        c.vz *= rub;
        c.spin += clampf((f.x * n.z - f.z * n.x) * e * vn * .07f, -2, 2);
        if (vn < (ridden ? -11.f : -8.5f) && isBike(c.type)) c.thrown = std::max(c.thrown, -vn);
        if (vn < -5) {
            sfxAt(S_CRASH, c.x, c.z, -vn * .07f);
            c.health -= (-vn - 5) * (c.ai == AI_PLAYER ? (cityOn ? .6f : 1.f) : 1.5f);
            sparks(V3(px - n.x, c.y + .6f, pz - n.z), 8);
            if (c.ai == AI_PLAYER) G.shake = std::min(.8f, -vn * .035f);
        }
    }
    if (c.health < 40 && rng.f() < dt * (c.health <= 0 ? 16 : 7))
        puff(V3(c.x + f.x * s.halfL * .7f, c.y + 1, c.z + f.z * s.halfL * .7f),
             V3(rng.range(-.4f, .4f), 2, rng.range(-.4f, .4f)), 1.8f, .4f, 1.4f,
             c.health <= 0 ? V3(.12f, .12f, .12f) : V3(.55f, .55f, .56f));
    for (int i : nearLamps()) {
        Prop &l = lamps[i];
        if (std::fabs(l.x - c.x) < 3 && std::fabs(l.z - c.z) < 3 && l.fall == 0 && std::fabs(l.y - c.y) < 3 && c.speed() > 5) {
            float dx = l.x - c.x, dz = l.z - c.z;
            if (std::fabs(dx * f.x + dz * f.z) < s.halfL + .2f && std::fabs(dx * r.x + dz * r.z) < s.halfW + .15f) {
                l.fall = .01f;
                l.fallYaw = std::atan2(c.vx, c.vz);
                c.vx *= .85f;
                c.vz *= .85f;
                c.health -= 3;
                sparks(V3(l.x, l.y + 1, l.z), 10);
                if (c.ai == AI_PLAYER) {
                    addHeat(.15f);
                    G.shake = .25f;
                }
            }
        }
    }
}
static void carPairs() {
    for (size_t i = 0; i < G.cars.size(); i++) {
        Car &a = G.cars[i];
        if (!a.active) continue;
        for (size_t j = i + 1; j < G.cars.size(); j++) {
            Car &b = G.cars[j];
            if (!b.active || std::fabs(a.x - b.x) > 11 || std::fabs(a.z - b.z) > 11 || std::fabs(a.y - b.y) > 1.6f)
                continue;
            const CarSpec &sa = SPEC[a.type], &sb = SPEC[b.type];
            for (int p = -1; p <= 1; p++)
                for (int q = -1; q <= 1; q++) {
                    V3 fa = fwdOf(a.yaw), fb = fwdOf(b.yaw);
                    float oa = p * (sa.halfL - sa.halfW), ob = q * (sb.halfL - sb.halfW),
                          dx = b.x + fb.x * ob - a.x - fa.x * oa, dz = b.z + fb.z * ob - a.z - fa.z * oa,
                          d = std::sqrt(dx * dx + dz * dz), R = sa.halfW + sb.halfW;
                    if (d >= R || d < 1e-3f) continue;
                    float nx = dx / d, nz = dz / d, pen = R - d, mt = sa.mass + sb.mass, wa = sb.mass / mt,
                          wb = sa.mass / mt;
                    a.x -= nx * pen * wa;
                    a.z -= nz * pen * wa;
                    b.x += nx * pen * wb;
                    b.z += nz * pen * wb;
                    float rv = (b.vx - a.vx) * nx + (b.vz - a.vz) * nz;
                    if (rv >= 0) continue;
                    float J = -rv * 1.25f;
                    a.vx -= nx * J * wa;
                    a.vz -= nz * J * wa;
                    b.vx += nx * J * wb;
                    b.vz += nz * J * wb;
                    a.spin += clampf((fa.x * nz - fa.z * nx) * p * J * wa * .10f, -1.5f, 1.5f);
                    b.spin -= clampf((fb.x * nz - fb.z * nx) * q * J * wb * .10f, -1.5f, 1.5f);
                    if (rv < -6.5f) {  // the player stays on after a knock that throws others off
                        if (isBike(a.type) && (a.ai != AI_PLAYER || rv < -9)) a.thrown = std::max(a.thrown, -rv);
                        if (isBike(b.type) && (b.ai != AI_PLAYER || rv < -9)) b.thrown = std::max(b.thrown, -rv);
                    }
                    if (rv < -4) {
                        sfxAt(S_CRASH, a.x, a.z, -rv * .08f);
                        float dm = (-rv - 4) * (cityOn ? .8f : 1.5f);  // crowded streets, more bumps
                        a.health -= dm * wa * 1.6f * (a.ai == AI_PATROL || a.ai == AI_PLAYER ? .5f : 1);
                        b.health -= dm * wb * 1.6f * (b.ai == AI_PATROL || b.ai == AI_PLAYER ? .5f : 1);
                        sparks(V3((a.x + b.x) / 2, .8f, (a.z + b.z) / 2), 8);
                        if (a.ai == AI_PLAYER || b.ai == AI_PLAYER) {
                            const Car &o = a.ai == AI_PLAYER ? b : a;
                            const Car &me = a.ai == AI_PLAYER ? a : b;
                            G.shake = std::min(.7f, -rv * .04f);
                            if (me.speed() > 5 && G.time - me.honk > 2) {
                                if (o.ai == AI_PATROL && G.heat < 1)
                                    addHeat(1);
                                else if (o.occupied && o.ai != AI_VAN && rv < -9)
                                    addHeat(.35f);
                            }
                        }
                    }
                }
        }
    }
}

// ---------- road following, shared by traffic, the patrol and the test bot ----------
static const int DX[4] = {0, 1, 0, -1}, DZ[4] = {1, 0, -1, 0};
static bool nodeOk(int i, int j) {
    return i >= 0 && j >= 0 && i <= N && j <= N;
}
void snapToRoad(Car &c) {
    if (cityOn) {
        c.path[0] = nearWay(c.x, c.z, c.y, c.yaw);
        c.ways = 1;
        c.nd = -1;
        return;
    }
    float gx = clampf(std::floor(c.x / P + .5f), 0, N) * P, gz = clampf(std::floor(c.z / P + .5f), 0, N) * P;
    V3 f = fwdOf(c.yaw);
    bool alongZ = std::fabs(c.x - gx) < std::fabs(c.z - gz);
    if (alongZ) {
        c.d = f.z > 0 ? 0 : 2;
        c.ni = (int)(gx / P + .5f);
        c.nj = c.d == 0 ? (int)std::ceil(c.z / P) : (int)std::floor(c.z / P);
    } else {
        c.d = f.x > 0 ? 1 : 3;
        c.nj = (int)(gz / P + .5f);
        c.ni = c.d == 1 ? (int)std::ceil(c.x / P) : (int)std::floor(c.x / P);
    }
    if (!nodeOk(c.ni, c.nj)) {
        c.ni = (int)clampf((float)c.ni, 0, N);
        c.nj = (int)clampf((float)c.nj, 0, N);
        c.d = (c.d + 2) % 4;
        c.ni += DX[c.d];
        c.nj += DZ[c.d];
    }
    c.ni = (int)clampf((float)c.ni, 0, N);
    c.nj = (int)clampf((float)c.nj, 0, N);
    c.nd = -1;
}
static void chooseTurn(Car &c, const V3 *target) {
    int opt[4], n = 0;
    for (int k = 0; k < 4; k++) {
        if (k == 2) continue;
        int d = (c.d + k) % 4;
        if (nodeOk(c.ni + DX[d], c.nj + DZ[d])) opt[n++] = d;
    }
    if (!n) {
        c.nd = (c.d + 2) % 4;
        return;
    }
    if (!target) {
        c.nd = opt[rng.i(n)];
        if (nodeOk(c.ni + DX[c.d], c.nj + DZ[c.d]) && rng.f() < .45f) c.nd = c.d;
        return;
    }
    float best = 1e9f;
    for (int k = 0; k < n; k++) {
        int d = opt[k];
        float ax = c.ni * P, az = c.nj * P, bx = (c.ni + DX[d]) * P,
              bz = (c.nj + DZ[d]) * P;  // distance left if we take this street
        float tx = clampf(target->x, std::min(ax, bx), std::max(ax, bx)),
              tz = clampf(target->z, std::min(az, bz), std::max(az, bz));
        float s = std::fabs(tx - ax) + std::fabs(tz - az) +
                  1.3f * (std::fabs(target->x - tx) + std::fabs(target->z - tz)) + (d == c.d ? 0 : 3);
        if (s < best) {
            best = s;
            c.nd = d;
        }
    }
}
void steerAt(Car &c, float x, float z, float speed) {
    float a = wrapPi(std::atan2(x - c.x, z - c.z) - c.yaw), vf = c.fwdSpeed();
    c.steer = clampf(a * 2.4f, -1, 1);
    if (std::fabs(a) > .7f) speed = std::min(speed, 8.f);
    float e = speed - vf;
    c.hand = false;
    c.throttle = e > 0 ? clampf(e * .5f, 0, 1) : (e < -1.2f ? clampf(e * .25f, -1, 0) : 0);
    if (speed < .3f && vf < 1) c.throttle = 0, c.hand = true;
}
// Where the lane lines of two streets meet.
static V3 laneCorner(int d, int n, int lane) {
    Way a = wayOf(d), b = wayOf(n);
    V3 p = wayPoint(d, a.len, laneOffset(d, lane)), q = wayPoint(n, 0, laneOffset(n, lane));
    float cr = a.dx * b.dz - a.dz * b.dx;
    if (std::fabs(cr) < .3f) return a.dx * b.dx + a.dz * b.dz < 0 ? p : (p + q) * .5f;
    float s = ((q.x - p.x) * b.dz - (q.z - p.z) * b.dx) / cr;
    s = clampf(s, -a.len * .8f, 9);
    return V3(p.x + a.dx * s, p.y, p.z + a.dz * s);
}
// True while the other side of the street is free to overtake on.
static bool canPass(const Car &c, float out) {
    V3 f = fwdOf(c.yaw), r = rightOf(c.yaw) * (float)cityHand;
    for (const Car &o : G.cars) {
        if (!o.active || &o == &c) continue;
        float a = (o.x - c.x) * f.x + (o.z - c.z) * f.z, b = (o.x - c.x) * r.x + (o.z - c.z) * r.z;
        bool against = o.vx * f.x + o.vz * f.z < -.5f;
        if (a > -6 && a < (against ? 45 : 16) && std::fabs(b - out) < SPEC[o.type].halfW + SPEC[c.type].halfW + .1f && std::fabs(o.y - c.y) < 2) return false;
    }
    return true;
}
static void followStreets(Car &c, const V3 *target, float cruise, bool lawful) {
    const RouteField *field = target ? &routeField(*target, 1500 + 2.5f * std::max(0.f, dist2d(c.x, c.z, target->x, target->z) - 500)) : 0;
    int big = c.type == C_BUS ? 3 : 1;
    if (c.ways < 1) snapToRoad(c);
    if (target && c.ways == 1) {  // just joined the street: head the shorter way
        Way w = wayOf(c.path[0]);
        const RoadNode &a = nodes[w.from];
        float t = clampf((c.x - a.x) * w.dx + (c.z - a.z) * w.dz, 0, w.len);
        bool turn = field->d[w.to] + (w.len - t) * (w.wrong ? 5 : 1) > field->d[w.from] + t * (w.e->oneway && !w.wrong ? 5 : 1) + 40;
        if ((c.path[0] >> 1) == field->street) turn = (c.path[0] & 1 ? w.len - field->at : field->at) < t - 3;
        if (turn) c.path[0] ^= 1;
    }
    float v = std::max(0.f, c.fwdSpeed()), rem = 0;
    V3 X[8];
    for (int guard = 0;; guard++) {
        if (target) c.ways = std::min(c.ways, 2);  // the target moves, so only the next turn is fixed
        float cover = 0;
        for (int i = 1; i < c.ways; i++) cover += wayOf(c.path[i]).len;
        while (c.ways < 8 && (c.ways < 2 || cover < 45)) {
            c.path[c.ways] = nextWay(c.path[c.ways - 1], field, big, rng);
            cover += wayOf(c.path[c.ways]).len;
            c.ways++;
        }
        Way w = wayOf(c.path[0]), n = wayOf(c.path[1]);
        X[0] = laneCorner(c.path[0], c.path[1], c.lane);
        rem = (X[0].x - c.x) * w.dx + (X[0].z - c.z) * w.dz;
        float along = w.dx * n.dx + w.dz * n.dz, early = along > .9f ? .5f : along > .3f ? 2 + v * .1f : 3.5f + v * .15f;
        if (rem > early || guard > 6) break;
        for (int i = 1; i < c.ways; i++) c.path[i - 1] = c.path[i];
        c.ways--;
    }
    Way w = wayOf(c.path[0]);
    float look = 5 + v * .42f, sp = cruise, dist = rem;
    if (lawful && w.e->rank > 5) sp *= 1.7f;  // the expressway
    if (lawful) sp = std::min(sp, w.e->rank > 5 ? 24.f : w.e->rank < 2 ? 6.5f : w.e->rank == 2 ? 9.f : 15.f);
    V3 aim = X[0] - V3(w.dx, 0, w.dz) * (rem - look);
    bool found = rem >= look;
    float soFar = rem;
    for (int i = 0; i + 1 < c.ways; i++) {
        Way a = wayOf(c.path[i]), b = wayOf(c.path[i + 1]);
        if (i) X[i] = laneCorner(c.path[i], c.path[i + 1], c.lane);
        if (i && !found) {
            float l = len(X[i] - X[i - 1]);
            if (soFar + l >= look) {
                aim = mix(X[i - 1], X[i], (look - soFar) / std::max(l, .01f));
                found = true;
            } else if (i + 2 == c.ways)
                aim = X[i];
            soFar += l;
        }
        if (i) dist += len(X[i] - X[i - 1]);
        float co = clampf(a.dx * b.dx + a.dz * b.dz, -1, 1), half = std::tan(std::acos(co) / 2),
              R = std::min(std::min(a.len, b.len) + 3, 12.f) / std::max(half, .02f),
              vc = std::max(co < -.8f ? 3.f : 4.2f, std::sqrt((lawful ? 4.f : 9.f) * R));
        sp = std::min(sp, std::sqrt(vc * vc + 2 * (lawful ? 4 : 7) * std::max(0.f, dist - 3)));
        if (lawful) {
            int L = citySignal(c.path[i], G.time);
            float stop = dist - nodes[a.to].clear - 5.5f - SPEC[c.type].halfL;
            if (L > 0 && stop > -2 && !(L == 1 && stop < v * v / 12))
                sp = std::min(sp, stop < .6f ? 0 : std::sqrt(2 * 4.5f * stop) * .85f);
        }
        if (dist > 60) break;
    }
    if (!found && c.ways == 2) aim = X[0] + V3(wayOf(c.path[1]).dx, 0, wayOf(c.path[1]).dz) * (look - rem);
    if (c.pass > .05f) {
        float out = std::min(c.pass, w.half - SPEC[c.type].halfW - .4f + laneOffset(c.path[0], c.lane) * cityHand);
        aim = aim + V3(-w.dz, 0, w.dx) * (out * cityHand);
    }
    steerAt(c, aim.x, aim.z, sp);
}
// Pull out round rickshaws and stopped cars when the other side is clear.
void overtake(Car &c, float gap, float ahead, float dt) {
    if (!cityOn || c.ways < 1) return;
    Way w = wayOf(c.path[0]);
    float want = w.half > 4 ? 2.8f : 2.2f;
    c.passT -= dt;
    if (c.type != C_RICKSHAW && c.type != C_BUS && gap < 11 && ahead < c.cruise * .6f && ahead > -.5f && w.half > 2.9f && canPass(c, want)) c.passT = 2.2f;
    bool go = c.passT > 0 && canPass(c, std::max(.2f, want - c.pass));
    c.pass += clampf((go ? want : 0) - c.pass, -2.2f * dt, 2.6f * dt);
}
void followRoad(Car &c, const V3 *target, float cruise, bool lawful) {
    if (cityOn) {
        followStreets(c, target, cruise, lawful);
        return;
    }
    if (c.nd < 0) chooseTurn(c, target);
    V3 f((float)DX[c.d], 0, (float)DZ[c.d]), rt = rightOf(c.d * PI / 2);
    float along = (c.ni * P - c.x) * f.x + (c.nj * P - c.z) * f.z;  // distance to the junction centre
    int turn = (c.nd - c.d + 4) % 4;
    float cross = turn == 3   ? -LANE
                  : turn == 1 ? LANE
                              : 0,
          v = std::max(0.f, c.fwdSpeed());  // 3 is a right turn, 1 a left turn
    float sw = turn == 0 ? 0 : turn == 2 ? 2 : (turn == 3 ? 5.f : 6.f) + (v > 10 ? 2 : 0);
    if (along + cross < sw) {
        if (turn == 2) {
            c.nd = -1;
            c.d = (c.d + 2) % 4;
            c.ni += DX[c.d];
            c.nj += DZ[c.d];
        } else {
            c.d = c.nd;
            c.ni += DX[c.d];
            c.nj += DZ[c.d];
            c.nd = -1;
        }
        followRoad(c, target, cruise, lawful);
        return;
    }
    float look = 6 + v * .38f, a2 = along - look;
    V3 aim = V3(c.ni * P, 0, c.nj * P) - f * a2 + rt * LANE;
    float sp = cruise;
    if (turn) sp = std::min(sp, std::sqrt((lawful ? 36.f : 70.f) + 2 * 7 * std::max(0.f, along - 10)));
    if (lawful) {
        int L = lightFor(c.ni, c.nj, c.d, G.time);
        float stop = along - 15.5f;
        if (L > 0 && stop > -1.5f && !(L == 1 && stop < v * v / 14))
            sp = std::min(sp, stop < .5f ? 0 : std::sqrt(2 * 5 * stop) * .85f);
    }
    steerAt(c, aim.x, aim.z, sp);
}
bool unstick(Car &c, float dt) {
    if (c.reverse > 0) {
        c.reverse -= dt;
        c.throttle = -1;
        c.steer = -c.steer > 0 ? 1.f : -1.f;
        if (std::fabs(c.steer) < .1f) c.steer = 1;
        c.hand = false;
        c.steer = (int)(c.stuck) % 2 ? 1.f : -1.f;
        if (c.reverse <= 0) snapToRoad(c);
        return true;
    }
    if (c.throttle > .2f && c.speed() < .8f) {
        c.blocked += dt;
        if (c.blocked > 1.4f) {
            c.blocked = 0;
            c.reverse = 1.3f;
            c.stuck += 1;
        }
    } else
        c.blocked = std::max(0.f, c.blocked - dt);
    return false;
}
// Slow down for whatever is in the lane ahead.
float gapAhead(const Car &c, int self, float &other) {
    V3 f = fwdOf(c.yaw), r = rightOf(c.yaw);
    float best = 99, L = SPEC[c.type].halfL;
    other = 0;
    auto test = [&](float x, float z, float hl, float w, float vx, float vz) {
        float a = (x - c.x) * f.x + (z - c.z) * f.z, b = std::fabs((x - c.x) * r.x + (z - c.z) * r.z);
        if (a > 0 && a < 30 && b < w + SPEC[c.type].halfW + .25f) {
            float g = a - L - hl;
            if (g < best) {
                best = g;
                other = vx * f.x + vz * f.z;
            }
        }
    };
    for (size_t i = 0; i < G.cars.size(); i++)
        if ((int)i != self && G.cars[i].active) {
            const Car &o = G.cars[i];
            if (std::fabs(o.x - c.x) > 32 || std::fabs(o.z - c.z) > 32) continue;
            float facing = std::cos(o.yaw - c.yaw);
            bool side = std::fabs(facing) < .6f;
            V3 of = fwdOf(o.yaw);
            float ba = (c.x - o.x) * of.x + (c.z - o.z) * of.z, bb = std::fabs((c.x - o.x) * of.z - (c.z - o.z) * of.x);
            if (facing < -.5f && std::fabs((o.x - c.x) * r.x + (o.z - c.z) * r.z) > (cityOn ? 1.35f : 1.6f)) continue;
            if (o.occupied && o.ai != AI_PLAYER && self < (int)i && facing < .6f && ba > 0 && bb < 2.2f) continue;
            if (std::fabs(o.y - c.y) > 2.5f) continue;  // on the flyover above
            const CarSpec &q = SPEC[o.type];
            test(o.x, o.z, side ? 1.f : q.halfL, side ? q.halfL * .83f : q.halfW * .92f, o.vx, o.vz);
        }
    for (const Ped &p : G.peds)
        if (p.active) test(p.x, p.z, .4f, cityOn ? .1f : .5f, 0, 0);
    if (G.pl.car < 0) test(G.pl.x, G.pl.z, .4f, .6f, 0, 0);
    for (int i = 0; i < NET_MAX; i++)
        if (isMate(i) && mates[i].car < 0 && mates[i].fly < 0) test(mates[i].x, mates[i].z, .4f, .6f, 0, 0);
    return best;
}
static void think(int i, float dt) {
    Car &c = G.cars[i];
    if (c.owner >= 0) return;
    c.braking = false;
    if (c.ai == AI_PLAYER) return;
    if (c.ai == AI_PARKED) {
        c.throttle = 0;
        c.steer = 0;
        return;
    }
    if (c.health <= 0) {
        c.throttle = 0;
        return;
    }
    if (c.stall > 0) return;
    if (c.ai == AI_FOE || c.ai == AI_CONVOY) {
        if (c.ai == AI_FOE)
            foeDrive(i, dt);
        else
            vanDrive(i, dt);
        return;
    }
    float pd = dist2d(c.x, c.z, G.pl.x, G.pl.z);
    if (c.ai == AI_PATROL && G.heat > (cityOn ? .75f : 0)) {  // crowded streets forgive one bump
        if (unstick(c, dt)) return;
        float pvx = 0, pvz = 0;
        if (G.pl.car >= 0) {
            pvx = G.cars[G.pl.car].vx;
            pvz = G.cars[G.pl.car].vz;
        }
        bool sight = pd < 60 && !hidden(c.x, c.z) && !sightBlocked(c.x, c.z, G.pl.x, G.pl.z);
        float top = cityOn ? 12 + G.heat * 1.4f : 17 + G.heat * 2.2f;
        if (sight) {
            float lead = clampf(pd / 25, 0, 1.2f), ps = std::sqrt(pvx * pvx + pvz * pvz),
                  want = pd < 9    ? std::max(G.pl.car < 0 || ps < 3 ? 0.f : 7.f, ps + 1)
                         : pd < 25 ? std::max(ps + 5, 9.f)
                                   : top;
            steerAt(c, G.pl.x + pvx * lead, G.pl.z + pvz * lead, std::min(want, top));
            c.nd = -2;
        } else {
            if (c.nd == -2) snapToRoad(c);
            V3 t(G.pl.x, 0, G.pl.z);
            followRoad(c, &t, top, false);
        }
        return;
    }
    if (c.nd == -2) snapToRoad(c);
    if (unstick(c, dt)) return;
    if (cityOn && c.ai == AI_VAN && pd > 140) {  // the van waits until somebody comes close
        c.throttle = 0;
        c.hand = true;
        return;
    }
    followRoad(c, 0, c.ai == AI_VAN ? (cityOn ? 8.5f : 15) : c.cruise, c.ai != AI_VAN);
    float ov, g = gapAhead(c, i, ov), v = c.fwdSpeed();
    overtake(c, g, ov, dt);
    if (c.honk > 0) {
        c.honk -= dt;
        g += 5;
    }  // creeping past a long blockage
    if (g < 4 + v * 1.1f) {
        float want = g < 2.2f ? 0 : std::min(std::max(0.f, ov) + (g - 2.2f) * .8f, 14.f);
        if (v > want) {
            c.throttle = clampf((want - v) * .35f - .15f, -1, 0);
            if (want < .3f && v < 1.5f) {
                c.hand = true;
                c.throttle = 0;
            }
        } else
            c.throttle = std::min(c.throttle, .4f * (want > .4f));
        if (v < .5f && g < 3) {
            c.wait += dt;
            if (c.wait > 6) {
                c.honk = 2.5f;
                c.wait = 0;
                c.jams++;
            }
        } else if (v > 4) {
            c.wait = 0;
            c.jams = 0;
        }
    }
}

// ---------- pedestrians ----------
static V3 corner(int bx, int bz, int c) {
    float o = 10.6f;
    return V3(bx * P + ((c == 1 || c == 2) ? P - o : o), 0, bz * P + (c > 1 ? P - o : o));
}
// In a real city a walker keeps to one side of a street: bx is the directed street, nc the side.
static V3 walkEnd(const Ped &p) {
    Way w = wayOf(p.bx);
    float o = w.half + (w.e->rank > 1 ? 1.0f : .15f);
    return wayPoint(p.bx, std::max(w.len - (w.len > 12 ? 2.f : 0), w.len * .6f), p.nc * o);
}
static void walkOn(Ped &p) {
    Way w = wayOf(p.bx);
    int best = p.bx ^ 1;
    float score = rng.f() < .06f ? 1.f : -1;
    for (int o : nodes[w.to].out) {
        if ((o >> 1) == (p.bx >> 1) || wayOf(o).e->deck) continue;
        float k = rng.f() + .4f * (wayOf(o).dx * w.dx + wayOf(o).dz * w.dz);
        if (k > score) {
            score = k;
            best = o;
        }
    }
    p.bx = best;
    Way n = wayOf(best);
    V3 a = wayPoint(best, 0, n.half), b = wayPoint(best, 0, -n.half);
    p.nc = dist2d(a.x, a.z, p.x, p.z) < dist2d(b.x, b.z, p.x, p.z) ? 1 : -1;
}
static void pedNext(Ped &p) {
    if (cityOn) {
        walkOn(p);
        return;
    }
    p.bx = p.nbx;
    p.bz = p.nbz;
    p.c = p.nc;
    float r = rng.f();
    if (r < .36f) {
        p.nc = (p.c + 1) % 4;
        return;
    }
    if (r < .72f) {
        p.nc = (p.c + 3) % 4;
        return;
    }
    bool alongX = rng.f() < .5f;
    int sx = (p.c == 1 || p.c == 2) ? 1 : -1, sz = p.c > 1 ? 1 : -1, nx = p.bx + (alongX ? sx : 0),
        nz = p.bz + (alongX ? 0 : sz);
    if (nx < 0 || nz < 0 || nx >= N || nz >= N) {
        p.nc = (p.c + 1) % 4;
        return;
    }
    static const int MX[4] = {1, 0, 3, 2}, MZ[4] = {3, 2, 1, 0};
    p.nbx = nx;
    p.nbz = nz;
    p.nc = alongX ? MX[p.c] : MZ[p.c];
    p.state = PED_WAIT;
}
void freshGait(Ped &p) {
    p.gait = Gait();
    p.health = 100;
    p.gait.cycle = p.phase / 6.1f;
    p.gait.clock = p.phase * 7;
    if (p.phase > 5.2f) p.gait.act = ACT_PHONE;
}
void knock(Ped &p, float vx, float vz, float up) {
    if (p.state != PED_DOWN) sfxAt(S_THUD, p.x, p.z, .9f);
    if (p.state == PED_DOWN && p.fall > .5f) return;
    p.state = PED_DOWN;
    p.timer = 5;
    p.vx = vx;
    p.vz = vz;
    p.vy = up;
    p.y = std::max(p.y, .05f);
    if (havePeople()) {
        fallGait(p.gait, p.look, V3(p.x, p.y + sole(), p.z), p.yaw, V3(vx, up, vz), rng.range(-3, 3));
        p.timer = rng.range(3.2f, 5);
    }
}
// Cars push whoever lies in their way.
static void shove(Gait &g) {
    V3 m = ragMiddle(g);
    for (const Car &c : G.cars) {
        if (!c.active || std::fabs(c.x - m.x) > 6 || std::fabs(c.z - m.z) > 6) continue;
        V3 f = fwdOf(c.yaw), r = rightOf(c.yaw);
        const CarSpec &s = SPEC[c.type];
        for (int i = 0; i < 15; i++) {
            V3 &p = g.pt[i];
            float dx = p.x - c.x, dz = p.z - c.z, a = dx * f.x + dz * f.z, b = dx * r.x + dz * r.z, L = s.halfL + .08f,
                  W = s.halfW + .08f;
            bool cabin = std::fabs(a) < L * .55f;
            float top = c.y + s.height * (cabin ? 1.02f : .66f);
            if (std::fabs(a) > L || std::fabs(b) > W || p.y > top || p.y < c.y + .18f) continue;
            float oa = L - std::fabs(a), ob = W - std::fabs(b), oy = top - p.y;
            if (oy < std::min(oa, ob)) {
                p.y = top;
                g.was[i].y = std::max(g.was[i].y, top - .01f);  // rolls over the bonnet
                g.was[i].x += (p.x - g.was[i].x - c.vx / 120) * .25f;
                g.was[i].z += (p.z - g.was[i].z - c.vz / 120) * .25f;
                continue;
            }
            V3 n = oa < ob ? f * (a > 0 ? 1.f : -1.f) : r * (b > 0 ? 1.f : -1.f);
            p = p + n * std::min(oa, ob);
            g.was[i] = p - V3(c.vx, 0, c.vz) * (1 / 120.f);
        }
    }
}
static void scare(float x, float z, float r) {
    for (Ped &p : G.peds)
        if (p.active && (p.state == PED_WALK || p.state == PED_WAIT) && dist2d(p.x, p.z, x, z) < r) {
            p.state = PED_FLEE;
            p.timer = rng.range(4, 8);
            p.yaw = std::atan2(p.x - x, p.z - z) + rng.range(-.4f, .4f);
        }
}
static void updatePeds(float dt) {
    const Player &pl = G.pl;
    for (Ped &p : G.peds) {
        if (!p.active) continue;
        if (p.owner >= 0) {
            followPed(p, dt);
            if (p.active && p.state != PED_DOWN && !p.foe && pl.car >= 0 && !pl.rides && G.cars[pl.car].speed() > 3) {  // I ran somebody else's person over
                const Car &c = G.cars[pl.car];
                V3 f = fwdOf(c.yaw);
                float dx = p.x - c.x, dz = p.z - c.z;
                if (std::fabs(dx * f.x + dz * f.z) < SPEC[c.type].halfL && std::fabs(dx * f.z - dz * f.x) < SPEC[c.type].halfW + .2f && G.time - p.timer > 1) p.timer = G.time, addHeat(.4f);
            }
            continue;
        }
        float faced = p.yaw;
        if (!p.foe && dist2d(p.x, p.z, pl.x, pl.z) > 165) {
            p.active = false;
            continue;
        }
        float sp = 0;
        if (p.state == PED_WAIT) {
            V3 a = corner(p.bx, p.bz, p.c);
            int d = p.nbx != p.bx ? 1 : 0;
            int i = (int)std::floor(a.x / P + .5f), j = (int)std::floor(a.z / P + .5f);
            if (lightFor(i, j, d, G.time) == 0) p.state = PED_WALK;
        } else if (p.state == PED_WALK) {
            V3 t = cityOn ? walkEnd(p) : corner(p.nbx, p.nbz, p.nc);
            if (cityOn) {
                if (pushOut(p.x, p.z, .3f, .5f, 0)) p.timer += dt;  // squeezed by a wall: try another way
                if (p.timer > 1.5f) {
                    p.timer = 0;
                    p.bx ^= 1;
                    p.nc = -p.nc;
                    t = walkEnd(p);
                }
            }
            float a = std::atan2(t.x - p.x, t.z - p.z);
            p.yaw += wrapPi(a - p.yaw) * std::min(1.f, 6 * dt);
            sp = p.pace;
            if (dist2d(p.x, p.z, t.x, t.z) < .8f) pedNext(p);
        } else if (p.state == PED_FOE) {
            sp = foeWalk(p, dt);
        } else if (p.state == PED_FLEE) {
            sp = 4.6f;
            p.timer -= dt;
            if (p.timer <= 0) {
                p.state = PED_WALK;
                if (cityOn) {
                    int e = nearRoad(p.x, p.z, 0, 0, 0, 1, true);
                    p.timer = 0;
                    p.bx = std::max(0, e) * 2 + rng.i(2);
                    p.nc = rng.f() < .5f ? 1 : -1;
                    continue;
                }
                p.nbx = (int)clampf(std::floor(p.x / P), 0, N - 1);
                p.nbz = (int)clampf(std::floor(p.z / P), 0, N - 1);
                float b = 1e9f;
                for (int c = 0; c < 4; c++) {
                    V3 q = corner(p.nbx, p.nbz, c);
                    float d = dist2d(q.x, q.z, p.x, p.z);
                    if (d < b) {
                        b = d;
                        p.nc = c;
                    }
                }
            }
        } else if (p.gait.down) {
            shove(p.gait);
            ragStep(p.gait, dt);
            V3 m = ragMiddle(p.gait);
            p.x = m.x;
            p.z = m.z;
            p.y = groundH(p.x, p.z);
            p.timer -= dt;
            if (p.health <= 0) {  // stays down until nobody is near
                if (p.timer <= 0 && (p.foe || dist2d(p.x, p.z, pl.x, pl.z) > 30)) p.active = false;
            } else if (p.timer <= 0) {
                p.yaw = faced = riseGait(p.gait, V3(p.x, groundH(p.x, p.z) + sole(), p.z));
                p.state = p.foe ? PED_FOE : PED_FLEE;
                p.timer = 7;
            }
        } else {
            p.x += p.vx * dt;
            p.z += p.vz * dt;
            p.vy -= 14 * dt;
            p.y += p.vy * dt;
            float gh = groundH(p.x, p.z);
            if (p.y <= gh) {
                p.y = gh;
                p.vy = p.vy < -3 ? -p.vy * .3f : 0;
                p.vx *= std::exp(-5 * dt);
                p.vz *= std::exp(-5 * dt);
            }
            p.fall = std::min(1.f, p.fall + dt * 4);
            p.timer -= dt;
            pushOut(p.x, p.z, .4f, 1, 0);
            if (p.timer <= 0 && p.health <= 0)
                p.active = false;
            else if (p.timer <= 0) {
                p.state = p.foe ? PED_FOE : PED_FLEE;
                p.timer = 7;
                p.yaw = std::atan2(p.x - pl.x, p.z - pl.z);
            }
        }
        if (p.state != PED_DOWN) {
            p.fall = std::max(0.f, p.fall - dt * 1.6f);
            if (p.fall > .1f || p.gait.up > .05f) sp = 0;
            if (p.gait.up > .05f) p.yaw = faced;
            float turned = wrapPi(p.yaw - faced) / std::max(dt, 1e-4f), was = p.gait.speed;
            moveGait(p.gait, p.look, sp, dt);
            if (havePeople()) sp = p.gait.speed;  // the feet decide, so they never slide
            p.gait.bank += (clampf(-turned * sp * .03f, -.16f, .16f) - p.gait.bank) * std::min(1.f, 6 * dt);
            p.gait.lean += (clampf((sp - was) / std::max(dt, 1e-4f) * .03f, -.12f, .16f) - p.gait.lean) * std::min(1.f, 6 * dt);
            for (const Ped &q : G.peds) {  // room for each other
                float dx = p.x - q.x, dz = p.z - q.z, d2 = dx * dx + dz * dz;
                if (&q == &p || !q.active || q.state == PED_DOWN || d2 > .36f || d2 < 1e-5f) continue;
                float d = std::sqrt(d2);
                p.x += dx / d * (.6f - d) * 3 * dt;
                p.z += dz / d * (.6f - d) * 3 * dt;
            }
            if (pl.car < 0 && !pl.gait.down && dist2d(p.x, p.z, pl.x, pl.z) < .55f) {
                float dx = p.x - pl.x, dz = p.z - pl.z, d = std::max(.05f, std::sqrt(dx * dx + dz * dz));
                p.x += dx / d * (.55f - d);
                p.z += dz / d * (.55f - d);
            }
            V3 f = fwdOf(p.yaw);
            p.x += f.x * sp * dt;
            p.z += f.z * sp * dt;
            if (cityOn && !p.foe) p.y = groundH(p.x, p.z);
            if (p.state == PED_FOE) {
                pushOut(p.x, p.z, .4f, p.y + .5f, 0);
                if (cityOn) p.y = groundH(p.x, p.z, p.y);
            }
            if (p.state == PED_FLEE) {
                V3 n;
                if (pushOut(p.x, p.z, .4f, 1, &n)) p.yaw += dt * 5;
                if (isWater(p.x + f.x * 2, p.z + f.z * 2)) p.yaw += PI * .7f;
            }
        }
        p.stride += (clampf(sp / 2.4f, 0, 1.25f) - p.stride) * std::min(1.f, 8 * dt);
        p.phase = std::fmod(p.phase + (sp > 0 ? 3.2f + sp * 1.7f : 0) * dt, 2 * PI);
        for (Car &c : G.cars)
            if (c.active && std::fabs(c.x - p.x) < 9 && std::fabs(c.z - p.z) < 9) {
                V3 f = fwdOf(c.yaw), r = rightOf(c.yaw);
                float dx = p.x - c.x, dz = p.z - c.z, a = dx * f.x + dz * f.z, b = dx * r.x + dz * r.z, v = c.speed();
                if (std::fabs(p.y - c.y) < 1.3f && std::fabs(a) < SPEC[c.type].halfL + .3f &&
                    std::fabs(b) < SPEC[c.type].halfW + .3f) {
                    if (v > 3 && p.state != PED_DOWN) {
                        knock(p, c.vx * .8f + r.x * b * 2, c.vz * .8f + r.z * b * 2, 2 + v * .14f);
                        if (p.foe && driverOf(c) >= 0) {
                            p.health -= v * 9;
                            if (p.health <= 0) opKill(driverOf(c), false), p.timer = 14;
                        }
                        c.vx *= .94f;
                        c.vz *= .94f;
                        if (c.ai == AI_PLAYER) {
                            addHeat(cityOn ? .4f : .6f);
                            scare(p.x, p.z, 25);
                        }
                    } else if (v <= 3) {
                        p.x += r.x * (b > 0 ? 1 : -1) * dt * 3;
                        p.z += r.z * (b > 0 ? 1 : -1) * dt * 3;
                    }
                } else if (c.ai == AI_PLAYER && v > 9 && a > 0 && std::fabs(b) < 2.2f &&
                           (p.state == PED_WALK || p.state == PED_WAIT)) {
                    p.state = PED_FLEE;
                    p.timer = 2.5f;
                    p.yaw = std::atan2(r.x * (b > 0 ? 1 : -1), r.z * (b > 0 ? 1 : -1));
                }
            }
    }
}

// ---------- keeping the streets alive around the player ----------
static bool onScreen(float x, float z) {
    V3 f = fwdOf(G.camYaw);
    float dx = x - G.pl.x, dz = z - G.pl.z;
    return dx * f.x + dz * f.z > dist2d(0, 0, dx, dz) * .4f && !sightBlocked(G.pl.x, G.pl.z, x, z);
}
static float crowd() {  // 1 in the city, less where there are only a few roads
    static V3 at(1e9f, 0, 0);
    static float k = 1;
    if (dist2d(at.x, at.z, G.pl.x, G.pl.z) > 40) {
        at = V3(G.pl.x, 0, G.pl.z);
        k = clampf(roadsAround(at.x, at.z, 200) / 1700, .2f, 1);
    }
    return k;
}
static void cityTraffic(int traffic, bool cop) {
    const Player &pl = G.pl;
    if (G.fly >= 0 && pl.y > 90) return;  // too high to see who is on the road
    if (traffic >= 44 * crowd() && !cop) return;
    for (int t = 0; t < 10; t++) {
        float a = rng.f() * 2 * PI, r = rng.range(cop ? 90.f : G.time < 1 ? 25.f : 60.f, 200), at = 0;
        int e = nearRoad(pl.x + std::sin(a) * r, pl.z + std::cos(a) * r, rng.f() < .2f ? 6.6f : 0, &at);
        if (e < 0) continue;
        const RoadEdge &q = roads[e];
        if (!nodes[q.a].core || !nodes[q.b].core || q.half < 2.9f || rng.f() > (q.rank < 2 ? .3f : q.rank == 2 ? .6f : 1))
            continue;
        int d = e * 2 + (q.oneway ? 0 : rng.i(2)), lane = rng.i(6);
        V3 p = wayPoint(d, d & 1 ? q.len - at : at, laneOffset(d, lane));
        float dd = dist2d(p.x, p.z, pl.x, pl.z);
        static const int BIG[] = {C_COMPACT, C_SEDAN, C_SWIFT, C_WAGON, C_FIT, C_SUV, C_CROSS, C_CIVIC, C_LUXURY, C_VAN,
                                  C_CRV,     C_CNG,   C_CNG,   C_CNG,   C_BUS,   C_BUS, C_PICKUP, C_TAXI, C_RICKSHAW, C_SPORT,
                                  C_BIKE,    C_BIKE,  C_BIKE,  C_BIKE,  C_BIKE,  C_RBIKE, C_RBIKE};
        static const int FAST[] = {C_BUS, C_BUS, C_BUS, C_SEDAN, C_WAGON, C_SUV, C_CRV, C_CROSS, C_VAN, C_PICKUP, C_FIT, C_LUXURY, C_BIKE, C_RBIKE};
        static const int SMALL[] = {C_RICKSHAW, C_RICKSHAW, C_RICKSHAW, C_RICKSHAW, C_CNG, C_CNG, C_COMPACT, C_SEDAN,
                                    C_WAGON,    C_CROSS,    C_VAN,      C_CIVIC,    C_BIKE, C_BIKE, C_BIKE, C_BIKE, C_RBIKE};
        int type = cop ? C_POLICE : q.rank > 5 ? FAST[rng.i(q.deck ? 12 : 14)] : q.rank > 2 ? BIG[rng.i(27)] : SMALL[rng.i(17)];
        if (dd < (cop ? 90 : G.time < 1 ? 18 : 60) || dd > 210 || !roadClear(p.x, p.z, type == C_BUS ? 13.f : 9.f) ||
            (dd < 150 && G.time > 1 && onScreen(p.x, p.z)))
            continue;
        Way w = wayOf(d);
        int k = spawnCar(type, p.x, p.z, std::atan2(w.dx, w.dz), cop ? AI_PATROL : AI_TRAFFIC);
        if (k >= 0) {
            Car &c = G.cars[k];
            c.y = p.y;
            c.lane = type == C_RICKSHAW || type == C_BUS ? (q.oneway ? 5 : 0) : lane;
            c.path[0] = d;
            c.ways = 1;
            c.vx = w.dx * c.cruise * .6f;
            c.vz = w.dz * c.cruise * .6f;
        }
        return;
    }
}
static void cityWalkers() {
    const Player &pl = G.pl;
    int n = 0;
    for (const Ped &p : G.peds) n += p.active && dist2d(p.x, p.z, pl.x, pl.z) < 165;
    for (int t = 0; t < 6 && n < 64 * crowd(); t++) {
        float a = rng.f() * 2 * PI, r = rng.range(G.time < 1 ? 6.f : 30.f, 125), at = 0;
        int e = nearRoad(pl.x + std::sin(a) * r, pl.z + std::cos(a) * r, 0, &at, 0, 1, true);
        if (e < 0 || roads[e].deck) continue;
        Ped p;
        p.nc = rng.f() < .5f ? 1 : -1;
        p.bx = e * 2;
        V3 q = wayPoint(e * 2, at, p.nc * (roads[e].half + (roads[e].rank > 1 ? 1.f : .15f)));
        float d = dist2d(q.x, q.z, pl.x, pl.z);
        if (d < (G.time < 1 ? 5 : 28) || d > 135 || insideBuilding(q.x, 1, q.z) || (G.time > 1 && d < 90 && onScreen(q.x, q.z)))
            continue;
        if (rng.f() < .5f) {
            p.bx ^= 1;
            p.nc = -p.nc;
        }
        p.active = true;
        p.look = randomLook();
        p.x = q.x;
        p.z = q.z;
        p.y = groundH(p.x, p.z);
        p.pace = rng.range(1.0f, 1.7f);
        p.phase = rng.f() * 6;
        freshGait(p);
        size_t k = 0;
        while (k < G.peds.size() && G.peds[k].active) k++;
        if (k == G.peds.size())
            G.peds.push_back(p);
        else
            G.peds[k] = p;
        return;
    }
}
static void populate() {
    const Player &pl = G.pl;
    int traffic = 0, patrol = 0, walkers = 0;
    for (size_t i = 0; i < G.cars.size(); i++) {
        Car &c = G.cars[i];
        if (!c.active) continue;
        float d = dist2d(c.x, c.z, pl.x, pl.z);
        if (c.owner >= 0) {  // its owner decides, but it counts here
            if (d < 235 && c.ai == AI_TRAFFIC) traffic++;
            if (d < 235 && c.ai == AI_PATROL && G.heat < .5f) patrol++;
            continue;
        }
        if (!c.keep && (int)i != pl.car && d > (c.ai == AI_PATROL ? 300 : 235)) {
            c.active = false;
            for (Spot &s : spots)
                if (s.car == (int)i) s.car = -1;
            continue;
        }
        if (c.ai == AI_TRAFFIC && c.jams > 2 && d > 40 && !onScreen(c.x, c.z)) {
            c.active = false;
            continue;
        }
        if (c.ai == AI_TRAFFIC) traffic++;
        if (c.ai == AI_PATROL && c.health > 0) patrol++;
    }
    int want = G.heat < .5f ? 1 : (int)std::ceil(G.heat) + (G.heat > 4 ? 1 : 0);
    bool cop = patrol < want && !(opOn() && !opHeat());
    if (cityOn) {
        cityTraffic(traffic, cop);
        cityWalkers();
    }
    if ((traffic < 24 || cop) && !cityOn)
        for (int t = 0; t < 8; t++) {
            int i = rng.i(N + 1), j = rng.i(N + 1), d = rng.i(4);
            if (!nodeOk(i - DX[d], j - DZ[d])) continue;
            float back = rng.range(22, 60);
            V3 r = rightOf(d * PI / 2);
            float x = i * P - DX[d] * back + r.x * LANE, z = j * P - DZ[d] * back + r.z * LANE,
                  dd = dist2d(x, z, pl.x, pl.z);
            if (dd < (cop ? 90 : 60) || dd > 200 || !roadClear(x, z, 11) || (dd < 150 && G.time > 1 && onScreen(x, z)))
                continue;
            static const int T[] = {C_COMPACT, C_SEDAN, C_FIT, C_SWIFT, C_CRV, C_CROSS, C_PICKUP, C_SUV, C_VAN, C_TAXI, C_LUXURY};
            int k = spawnCar(cop ? C_POLICE : T[rng.i(11)], x, z, d * PI / 2, cop ? AI_PATROL : AI_TRAFFIC);
            if (k >= 0) {
                Car &c = G.cars[k];
                c.ni = i;
                c.nj = j;
                c.d = d;
                float v = cop ? 14.f : 8.f;
                c.vx = DX[d] * v;
                c.vz = DZ[d] * v;
            }
            break;
        }
    for (Spot &s : spots)
        if (s.car < 0) {
            float d = dist2d(s.x, s.z, pl.x, pl.z);
            if (d < 190 && (d > 110 || G.time < 1) && roadClear(s.x, s.z, 6)) {
                int k = spawnCar(s.type, s.x, s.z, s.yaw, AI_PARKED);
                if (k >= 0) s.car = k;
            }
        }
    for (const Ped &p : G.peds) walkers += p.active;
    if (walkers < 46 && !cityOn)
        for (int t = 0; t < 6; t++) {
            int bx = rng.i(N), bz = rng.i(N), c = rng.i(4);
            V3 a = corner(bx, bz, c), b = corner(bx, bz, (c + 1) % 4), q = mix(a, b, rng.f());
            float d = dist2d(q.x, q.z, pl.x, pl.z);
            if (d < (G.time < 1 ? 8 : 35) || d > 140 || (G.time > 1 && d < 90 && onScreen(q.x, q.z))) continue;
            Zone z = zoneOf(bx, bz);
            if (z == Z_WORKS && rng.f() < .7f) continue;
            Ped p;
            p.active = true;
            p.look = randomLook();
            p.x = q.x;
            p.z = q.z;
            p.bx = p.nbx = bx;
            p.bz = p.nbz = bz;
            p.c = c;
            p.nc = rng.f() < .5f ? (c + 1) % 4 : c;
            p.pace = rng.range(1.1f, 1.8f);
            p.phase = rng.f() * 6;
            freshGait(p);
            size_t k = 0;
            while (k < G.peds.size() && G.peds[k].active) k++;
            if (k == G.peds.size())
                G.peds.push_back(p);
            else
                G.peds[k] = p;
            break;
        }
}

// ---------- missions ----------
enum StepType { S_GOTO, S_TAKE, S_BRING, S_LOSE, S_VAN, S_END };
struct Step {
    StepType type;
    float x, z;
    std::string text;
    const char *who, *line;
    float time;
    float heat;
};  // time > 0 starts a clock, -1 keeps it running, 0 clears it
struct Mission {
    const char *name;
    int pay;
    std::vector<Step> steps;
};
static std::vector<Mission> MISSIONS;
// The same five kinds of job on real streets. Names and people are invented.
static void writeCityMissions() {
    auto metres = [](V3 a, V3 b) {
        std::vector<V3> r = cityRoute(a, b);
        float l = 0;
        for (size_t i = 0; i + 1 < r.size(); i++) l += dist2d(r[i].x, r[i].z, r[i + 1].x, r[i + 1].z);
        return l;
    };
    // closest places first, so early jobs are short; 0 depot, 2 lake and 9 traffic police are fixed
    std::vector<std::pair<float, int>> order;
    static const char *const KEYS[] = {"SATMASJID", "TOWNHALL", "ASADGATE", "MANIKMIA", "RINGROAD", "BOSILA", "RAYERBAZAR"};
    for (int i = 0; i < 7; i++) order.push_back(std::make_pair(metres(DEPOT, cityPlace(KEYS[i])), i));
    std::sort(order.begin(), order.end());
    std::vector<V3> at(10, DEPOT);
    static const int SLOT[] = {1, 3, 4, 5, 6, 7, 8};
    for (int i = 0; i < 7; i++) at[SLOT[i]] = cityPlace(KEYS[order[i].second]);
    at[2] = cityPlace("LAKE");
    at[9] = STATION;
    auto on = [&](const char *a, int i, const char *b) {
        std::string n = streetAt(at[i].x, at[i].z, 0);
        return a + (n.empty() ? std::string("the marked street") : n) + b;
    };
    auto secs = [&](int a, int b, float speed, float extra) { return std::floor(metres(at[a], at[b]) / speed + extra); };
    Mission m;
    m.name = "First Shift";
    m.pay = 250;
    m.steps = {{S_GOTO, at[1].x, at[1].z, on("Collect the parcel on ", 1, ""), "Mitu",
                "Sakib, take the Fielder. The parcel is waiting, and mind the rickshaws.", 0, 0},
               {S_GOTO, at[3].x, at[3].z, on("Deliver the sweets to ", 3, ""), "Mitu",
                "Two kilos of roshmalai for a wedding. If you spill it, you explain it to the bride.", secs(1, 3, 4.5f, 45), 0},
               {S_GOTO, DEPOT.x, DEPOT.z, "Return to the depot", "Mitu", "They loved it. Come back for tea.", 0, 0}};
    MISSIONS.push_back(m);
    m.name = "Borrowed Wheels";
    m.pay = 600;
    m.steps = {{S_TAKE, at[2].x, at[2].z, "Take the orange Supra " + maps[mapNow].waterside, "Mitu",
                "A client lost his keys at the lake. He pays well and asks us not to ask.", 0, 0},
               {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Sakib", "Apa, his story has a siren in it.", 0, 2},
               {S_BRING, at[6].x, at[6].z, on("Bring the Supra to ", 6, ""), "Mitu",
                "Good driving. Now leave it where he can find it, without a scratch.", 0, 0}};
    MISSIONS.push_back(m);
    m.name = "Friday Morning";
    m.pay = 900;
    int GATES[5], from = 0;
    bool used[10] = {true, false, false, false, false, false, false, false, false, true};
    for (int &g : GATES) {  // always on to the nearest gate that is left
        float best = 1e9f;
        g = 1;
        for (int k = 1; k < 9; k++) {
            float d = used[k] ? 1e9f : metres(at[from], at[k]);
            if (d < best) {
                best = d;
                g = k;
            }
        }
        used[g] = true;
        from = g;
    }
    m.steps.clear();
    for (int i = 0; i < 5; i++) {
        char t[40];
        std::snprintf(t, sizeof t, i == 4 ? "Final gate" : "Gate %d of 5", i + 1);
        Step s = {S_GOTO, at[GATES[i]].x, at[GATES[i]].z, t, i == 0 || i == 4 ? "Babu" : "",
                  i == 0   ? "Empty roads only happen once a week. Five gates. Loser buys the paratha."
                  : i == 4 ? "Last one. I can smell the tea already."
                           : "",
                  secs(i ? GATES[i - 1] : 0, GATES[i], 4.f, i ? 30 : 60), 0};
        m.steps.push_back(s);
    }
    MISSIONS.push_back(m);
    m.name = "The White Van";
    m.pay = 1200;
    m.steps = {{S_VAN, at[4].x, at[4].z, "Zap the white van until it stalls, then pull up beside it", "Mitu",
                "Someone in a white Suzuki van keeps taking our parcels. Use the stunner, not your bumper.", 0, 0},
               {S_GOTO, at[9].x, at[9].z, "Drop the parcels outside the traffic police box", "Sakib",
                "Nine parcels and one very angry parrot.", 0, 1},
               {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Mitu",
                "They think you stole them. Shake them off and I will make the call.", 0, 0}};
    MISSIONS.push_back(m);
    m.name = "Load Shedding";
    m.pay = 3000;
    m.steps = {{S_GOTO, at[5].x, at[5].z, on("Pick up the ledger on ", 5, ""), "Mitu",
                "This one is personal. The ledger shows who has been squeezing every shop on our street.", 0, 0},
               {S_GOTO, at[7].x, at[7].z, on("Get the ledger to ", 7, ""), "Babu",
                "Half the city is looking for you. I am at the meeting point with the engine running.", secs(5, 7, 5, 60), 4},
               {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Babu", "Got it. Every newspaper will have this by dawn. Now vanish.", 0, 0},
               {S_GOTO, DEPOT.x, DEPOT.z, "Go home to the depot", "Mitu", "Front page, every one of them. Tea is on me.", 0, 0}};
    MISSIONS.push_back(m);
}
static void writeMissions() {
    MISSIONS.clear();
    if (cityOn) {
        writeCityMissions();
        return;
    }
    Mission m;
    m.name = "First Shift";
    m.pay = 250;
    m.steps = {{S_GOTO, 153.2f, 440, "Collect the parcel on Gull Street", "Odessa",
                "You're Juno, right? Grab any car you like the look of. Parcel's waiting out west.", 0, 0},
               {S_GOTO, 476.8f, 520, "Deliver the parcel before it melts", "Odessa",
                "It's a wedding cake. Ice cream. Please drive like you've met a cake before.", 75, 0},
               {S_GOTO, DEPOT.x, DEPOT.z, "Return to the depot", "Odessa",
                "Cake's intact and nobody's crying. Come on home.", 0, 0}};
    MISSIONS.push_back(m);
    m.name = "Borrowed Wheels";
    m.pay = 600;
    m.steps = {
        {S_TAKE, 73.2f, 120, "Take the orange Supra", "Odessa",
         "A client locked himself out of his own car. That's his story, and he pays well.", 0, 0},
        {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Juno", "Odessa, the owner's story has a siren in it.", 0, 2},
        {S_BRING, 566.8f, 600, "Bring the Supra to the docks", "Odessa",
         "Nicely shaken off. Leave it by the docks, and try not to scratch it.", 0, 0}};
    MISSIONS.push_back(m);
    m.name = "Morning Tide";
    m.pay = 900;
    m.steps = {{S_GOTO, 163.2f, 280, "Reach the first checkpoint", "Rook",
                "So you're the new courier. Round the city, eight gates. Loser buys breakfast.", 26, 0},
               {S_GOTO, 163.2f, 120, "Gate 2 of 8", "", "", 19, 0},
               {S_GOTO, 280, 76.8f, "Gate 3 of 8", "", "", 18, 0},
               {S_GOTO, 440, 76.8f, "Gate 4 of 8", "", "", 18, 0},
               {S_GOTO, 556.8f, 200, "Gate 5 of 8", "", "", 21, 0},
               {S_GOTO, 556.8f, 360, "Gate 6 of 8", "", "", 18, 0},
               {S_GOTO, 440, 563.2f, "Gate 7 of 8", "", "", 26, 0},
               {S_GOTO, 243.2f, 520, "Final gate", "Rook", "One left. I can smell the pancakes.", 23, 0}};
    MISSIONS.push_back(m);
    m.name = "Static";
    m.pay = 1200;
    m.steps = {{S_VAN, 0, 0, "Zap the white van until it stalls, then pull up beside it", "Odessa",
                "Someone's been lifting our parcels. White van. Use the stunner, not your bumper.", 0, 0},
               {S_GOTO, 396.8f, 120, "Drop the parcels at the patrol station side door", "Juno",
                "Twelve parcels, one parrot. The parrot says thank you.", 0, 1},
               {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Odessa",
                "They think you're the thief. Shake them, and I'll make the call.", 0, 0}};
    MISSIONS.push_back(m);
    m.name = "Lights Out";
    m.pay = 3000;
    m.steps = {{S_GOTO, 236.8f, 280, "Pick up the ledger at the Spindle", "Odessa",
                "This one's personal. The ledger proves who's been squeezing every shop on our street.", 0, 0},
               {S_GOTO, 643.2f, 600, "Get the ledger to the lighthouse road", "Rook",
                "Whole harbor's looking for you, Juno. I'll be at the lighthouse with a boat.", 110, 4},
               {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Rook",
                "Got it. This goes to every paper in Port Calder. Now vanish.", 0, 0},
               {S_GOTO, DEPOT.x, DEPOT.z, "Go home to the depot", "Odessa",
                "It's on every front page. Breakfast is on me.", 0, 0}};
    MISSIONS.push_back(m);
}
int missionCount() {
    return 5;
}
void missionName(int i, std::string &n) {
    n = i < (int)MISSIONS.size() ? MISSIONS[i].name : "Courier run";
}
void banner(const std::string &t, const std::string &s, bool good) {
    G.bannerTitle = t;
    G.bannerSub = s;
    G.banner = 4.5f;
    G.bannerGood = good;
}
static std::string saveFile() {  // every map keeps its own progress
    return mapNow >= 0 && !maps[mapNow].file.empty() ? "portcalder-" + maps[mapNow].file + ".sav" : "portcalder.sav";
}
void eraseSave() {
    std::remove(saveFile().c_str());
}
void save() {
    FILE *f = std::fopen(saveFile().c_str(), "w");
    if (f) {
        std::fprintf(f, "%d %d\n", G.mission, G.pl.cash);
        for (int k = 1; k < G_KINDS; k++) std::fprintf(f, "%d %d %d\n", (int)G.pl.own[k], G.pl.mag[k], G.pl.ammo[k]);
        std::fclose(f);
    }
}
static void dropMissionCar() {
    if (G.missionCar >= 0) {
        Car &c = G.cars[G.missionCar];
        c.keep = false;
        if (c.ai == AI_VAN) c.ai = AI_TRAFFIC;
    }
    G.missionCar = -1;
}
static bool gig;
static V3 gigTo;
static std::string depotName() {
    return cityOn ? "Shapla Courier" : "Lantern Couriers";
}
static void depotGoal() {
    G.goal.on = true;
    G.goal.pos = DEPOT;
    G.goal.targetCar = -1;
    G.goal.text = "Visit " + depotName() + (G.mission < missionCount() ? " for the next job" : " for a courier run");
}
static void enterStep() {
    if (gig) {
        G.goal.pos = gigTo;
        G.goal.text = "Deliver the parcel";
        return;
    }
    const Step &s = MISSIONS[G.mission].steps[G.step];
    G.goal.on = true;
    G.goal.pos = V3(s.x, 0, s.z);
    G.goal.text = s.text;
    G.goal.targetCar = -1;
    if (*s.line) say(s.who, s.line, 7);
    if (s.time >= 0) G.missionTimer = s.time > 0 ? s.time : -1;
    if (s.heat > 0) {
        G.heat = std::max(G.heat, s.heat * (cityOn ? .7f : 1));
        G.evade = 0;
    }
    if (s.type == S_TAKE) {
        for (size_t i = 0; i < G.cars.size(); i++)
            if (G.cars[i].active && (int)i != G.pl.car && dist2d(G.cars[i].x, G.cars[i].z, s.x, s.z) < 7)
                G.cars[i].active = false;
        int k = spawnCar(C_SPORT, s.x, s.z, PI, AI_PARKED);
        if (k >= 0) {
            G.cars[k].paint = V3(.96f, .42f, .10f);
            G.cars[k].keep = true;
        }
        G.missionCar = k;
        G.goal.targetCar = k;
    }
    if (s.type == S_VAN) {
        V3 at(4 * P + 40, 0, 6 * P + LANE);
        float yaw = PI / 2;
        if (cityOn) {
            int d = nearWay(s.x, s.z, 0, G.pl.yaw);
            at = V3(s.x, 0, s.z);
            yaw = std::atan2(wayOf(d).dx, wayOf(d).dz);
        }
        int k = spawnCar(C_VAN, at.x, at.z, yaw, AI_VAN);
        if (k >= 0) {
            Car &c = G.cars[k];
            c.paint = V3(.95f, .95f, .93f);
            c.keep = true;
            snapToRoad(c);
        }
        G.missionCar = k;
        G.goal.targetCar = k;
    }
}
static void failMission(const char *why) {
    if (G.step < 0) return;
    banner("JOB FAILED", why, false);
    soundPlay(S_LOSE_JINGLE);
    G.step = -1;
    G.missionTimer = -1;
    gig = false;
    dropMissionCar();
    depotGoal();
}
static void nextStep() {
    soundPlay(!gig && G.step + 1 < (int)MISSIONS[G.mission].steps.size() ? S_CASH : S_WIN);
    G.step++;
    if (!gig && G.step < (int)MISSIONS[G.mission].steps.size()) {
        if (G.step > 0) notify("Objective complete");
        enterStep();
        return;
    }
    int pay = gig ? G.gigPay : MISSIONS[G.mission].pay;
    char b[64];
    std::snprintf(b, sizeof b, "Paid $%d", pay);
    G.pl.cash += pay;
    banner(gig ? "DELIVERED" : "JOB COMPLETE", b, true);
    if (!gig) G.mission++;
    gig = false;
    G.step = -1;
    G.missionTimer = -1;
    dropMissionCar();
    depotGoal();
    save();
}
static void updateMission(float dt) {
    if (online()) {  // the jobs of the story are for one player
        opUpdate(dt);
        opShow();
        return;
    }
    float px = G.pl.x, pz = G.pl.z, v = G.pl.car >= 0 ? G.cars[G.pl.car].speed() : 0;
    if (G.step < 0) {
        depotGoal();
        if (G.heat > 0) {
            if (dist2d(px, pz, DEPOT.x, DEPOT.z) < 5) G.prompt = "Lose the patrol before taking a job";
            return;
        }
        if (dist2d(px, pz, DEPOT.x, DEPOT.z) < 5 && v < 3 && G.banner <= 0) {
            if (G.mission < missionCount()) {
                banner(MISSIONS[G.mission].name, "New job from " + depotName(), true);
                G.banner = 3;
                gig = false;
                G.step = 0;
                enterStep();
            } else {
                gig = true;
                float d;
                if (cityOn)
                    do {
                        int e = nearRoad(rng.range(mapX0, mapX1), rng.range(mapZ0, mapZ1), 0, 0, 0, 2, true);
                        gigTo = e < 0 ? DEPOT : wayPoint(e * 2, roads[e].len / 2, (roads[e].half - 1.3f) * cityHand);
                        d = std::fabs(gigTo.x - px) + std::fabs(gigTo.z - pz);
                    } while (d < 400 || d > 2600 || !nodes[roads[nearRoad(gigTo.x, gigTo.z, 0)].a].core);
                else do {
                    int i = rng.i(N + 1), j = rng.i(N);
                    gigTo = V3(i * P + (i ? -LANE : LANE), 0, j * P + 40);
                    d = std::fabs(gigTo.x - px) + std::fabs(gigTo.z - pz);
                } while (d < 200);
                G.missionTimer = cityOn ? 40 + d / 6 : 18 + d / 11;
                G.gigPay = (int)(d * .6f) / 10 * 10;
                G.step = 0;
                G.goal.targetCar = -1;
                enterStep();
                say(cityOn ? "Mitu" : "Odessa", "Hot parcel, cold clock. Off you go.");
            }
        }
        return;
    }
    if (G.missionTimer > 0) {
        G.missionTimer -= dt;
        if (G.missionTimer <= 0) {
            failMission("You ran out of time");
            return;
        }
    }
    if (gig) {
        if (dist2d(px, pz, gigTo.x, gigTo.z) < 6 && v < 14) nextStep();
        return;
    }
    const Step &s = MISSIONS[G.mission].steps[G.step];
    Car *mc = G.missionCar >= 0 ? &G.cars[G.missionCar] : 0;
    float gd = dist2d(px, pz, s.x, s.z);
    if (mc && mc->health <= 0 && G.mission == 1) {
        failMission("The Supra was wrecked");
        return;
    }
    switch (s.type) {
        case S_GOTO:
            if (gd < (G.mission == 2 ? 8.5f : 6.5f)) {
                if (G.mission == 2 || v < 12)
                    nextStep();
                else
                    G.prompt = "Slow down to stop here";
            }
            break;
        case S_TAKE:
            if (G.pl.car == G.missionCar) nextStep();
            break;
        case S_BRING:
            if (G.pl.car != G.missionCar) {
                G.goal.pos = V3(mc->x, 0, mc->z);
                G.goal.text = "Get back in the Supra";
            } else {
                G.goal.pos = V3(s.x, 0, s.z);
                G.goal.text = s.text;
                if (gd < 6.5f) {
                    if (v < 6)
                        nextStep();
                    else
                        G.prompt = "Slow down to stop here";
                }
            }
            break;
        case S_LOSE:
            G.goal.text = "Lose the patrol: break line of sight or use the respray garage";
            if (G.heat <= 0) nextStep();
            break;
        case S_VAN:
            if (!mc) break;
            G.goal.pos = V3(mc->x, 0, mc->z);
            G.goal.text = mc->stall > 0 || mc->health <= 0 ? std::string("Pull up beside the stalled van") : s.text;
            if ((mc->stall > 0 || mc->health <= 0) && dist2d(px, pz, mc->x, mc->z) < 8) nextStep();
            break;
        case S_END:
            break;
    }
}

// ---------- player ----------
void leaveCar() {
    G.pl.climb = false;
    soundPlay(S_DOOR);
    Player &p = G.pl;
    if (p.car < 0) return;
    Car &c = G.cars[p.car];
    V3 r = rightOf(c.yaw);
    for (int k = 0; k < 4; k++) {
        float side = (k % 2 != 0) != p.rides ? 1.f : -1.f, off = SPEC[c.type].halfW + .7f;
        float x = c.x + r.x * side * off - (k > 1 ? fwdOf(c.yaw).x * 2 : 0),
              z = c.z + r.z * side * off - (k > 1 ? fwdOf(c.yaw).z * 2 : 0), ax = x, az = z;
        pushOut(ax, az, .35f, c.y + .5f, 0);
        p.x = ax;
        p.z = az;
        if (dist2d(x, z, ax, az) < .3f) break;
    }
    p.y = c.y;
    p.vy = 0;
    p.yaw = c.yaw;
    if (p.rides) {  // the friend drives on
        p.rides = false;
        p.car = -1;
        return;
    }
    c.ai = AI_PARKED;
    c.occupied = false;
    c.throttle = 0;
    c.steer = 0;
    p.car = -1;
}
static void takeCar(int i) {
    soundPlay(S_DOOR);
    Car &c = G.cars[i];
    G.pl.rides = false;
    if (c.ai == AI_MATE) {
        if (pillionOf(c) >= 0 && isBike(c.type)) {
            notify("That seat is taken");
            return;
        }
        G.pl.rides = true;
        G.pl.car = i;
        notify("Riding with " + playerName(c.owner) + ". You can shoot, F gets out");
        return;
    }
    if (c.ai == AI_FOE || c.ai == AI_CONVOY) return;
    takeFromOwner(c);
    c.lights = 0;
    bool hadDriver = c.occupied;
    if (hadDriver) {
        Ped d;
        d.active = true;
        d.look = c.driver;
        V3 r = rightOf(c.yaw);
        d.x = c.x - r.x * 1.9f;
        d.z = c.z - r.z * 1.9f;
        pushOut(d.x, d.z, .4f, 1, 0);
        d.state = PED_FLEE;
        d.timer = 7;
        d.yaw = std::atan2(-r.x, -r.z);
        G.peds.push_back(d);
        addHeat(c.ai == AI_PATROL ? 2.f : .7f);
        scare(c.x, c.z, 14);
    }
    c.ai = AI_PLAYER;
    c.occupied = true;
    c.stall = 0;
    c.reverse = 0;
    c.lying = c.thrown = 0;
    c.tilt = -c.roll;
    c.tiltV = 0;
    G.pl.car = i;
    notify(SPEC[c.type].name);
}
static int nearestCar(float r) {
    int b = -1;
    float bd = r;
    for (size_t i = 0; i < G.cars.size(); i++) {
        const Car &c = G.cars[i];
        if (!c.active || c.health <= 0 || std::fabs(c.y - G.pl.y) > 2 || c.speed() > 9 || c.ai == AI_FOE || c.ai == AI_CONVOY) continue;
        V3 f = fwdOf(c.yaw);
        float a = clampf((G.pl.x - c.x) * f.x + (G.pl.z - c.z) * f.z, -1.5f, 1.5f),
              d = dist2d(c.x + f.x * a, c.z + f.z * a, G.pl.x, G.pl.z);
        if (d < bd) {
            bd = d;
            b = (int)i;
        }
    }
    return b;
}
static void fallen(float dt) {
    Player &p = G.pl;
    shove(p.gait);
    ragStep(p.gait, dt);
    V3 m = ragMiddle(p.gait);
    p.x = m.x;
    p.z = m.z;
    p.y = groundH(p.x, p.z, m.y);
}
static void knockPlayer(float vx, float vz, float up, float secs) {
    Player &p = G.pl;
    if (!havePeople() || p.car >= 0 || p.gait.down) return;
    p.climb = false;
    fallGait(p.gait, p.look, V3(p.x, p.y + .12f, p.z), p.yaw, V3(vx, up, vz), rng.range(-2, 2));
    p.downFor = secs;
    p.vx = p.vz = p.vy = 0;
}
void hurt(float h) {
    G.pl.health -= h;
    G.pl.hurtAgo = 0;
    G.shake = std::max(G.shake, .3f);
}
static void zap() {
    Player &p = G.pl;
    if (p.energy < 20) {
        notify("Stunner recharging");
        return;
    }
    p.energy -= 20;
    soundPlay(S_ZAP, .8f);
    V3 o(p.x, p.y + 1.35f, p.z), dir = fwdOf(G.camYaw);
    if (p.car < 0) {
        p.yaw = G.camYaw;
        p.aim = 1.3f;
        o = o + dir * .7f + rightOf(p.yaw) * .22f;
    } else
        o.y += .4f;
    float bt = 48;
    int hc = -1, hp = -1;
    float reach = p.car >= 0 ? .30f : .06f;  // aim assist is wider while driving
    for (size_t i = 0; i < G.cars.size(); i++) {
        const Car &c = G.cars[i];
        if (!c.active || (int)i == p.car || c.health <= 0 || c.ai == AI_CONVOY || (c.ai == AI_MATE && !opHurts(c.owner))) continue;
        float dx = c.x - o.x, dz = c.z - o.z, a = dx * dir.x + dz * dir.z, b = std::fabs(dx * dir.z - dz * dir.x);
        if (!c.occupied && p.car >= 0) continue;
        if (a > 0 && a < bt && b < 1.5f + a * reach && !sightBlocked(o.x, o.z, c.x, c.z)) {
            bt = a;
            hc = (int)i;
            hp = -1;
        }
    }
    if (p.car < 0)
        for (size_t i = 0; i < G.peds.size(); i++) {
            const Ped &c = G.peds[i];
            if (!c.active || c.state == PED_DOWN) continue;
            float dx = c.x - o.x, dz = c.z - o.z, a = dx * dir.x + dz * dir.z, b = std::fabs(dx * dir.z - dz * dir.x);
            if (a > 0 && a < bt && b < .5f + a * .03f && !sightBlocked(o.x, o.z, c.x, c.z)) {
                bt = a;
                hp = (int)i;
                hc = -1;
            }
        }
    V3 e = o + dir * bt;
    if (hc >= 0) {
        Car &c = G.cars[hc];
        e = V3(c.x, c.y + .9f, c.z);
        c.stall = c.ai == AI_VAN ? 9.f : c.ai == AI_MATE || c.ai == AI_FOE ? 2.5f : 6.f;
        if (c.owner >= 0) hitTheirCar(c, 0, c.stall);
        if (c.ai == AI_PATROL)
            addHeat(.6f);
        else if (c.occupied && c.ai != AI_VAN && c.ai < AI_MATE)
            addHeat(.4f);
    } else if (hp >= 0) {
        Ped &c = G.peds[hp];
        e = V3(c.x, 1.1f, c.z);
        if (c.owner >= 0)
            hitTheirPed(c, 0, false, dir);
        else
            knock(c, dir.x * 2, dir.z * 2, 1);
        if (!c.foe) addHeat(.5f);
    } else
        for (float t = 1; t < bt; t += 1)
            if (insideBuilding(o.x + dir.x * t, o.y, o.z + dir.z * t)) {
                e = o + dir * t;
                break;
            }
    Bolt b = {o, e, .22f};
    G.bolts.push_back(b);
    shotSeen(o, e, G_STUNNER);
    for (int i = 0; i < 10; i++)
        puff(e, V3(rng.range(-3, 3), rng.range(-1, 4), rng.range(-3, 3)), .3f, .12f, .1f, V3(.4f, .95f, 1), true);
    scare(p.x, p.z, 22);
}
// ---------- guns ----------
void pickGun(int kind) {
    Player &p = G.pl;
    if (kind < 0 || kind >= G_KINDS || kind == p.gun) return;
    if (!p.own[kind]) {
        notify(std::string("You don't have the ") + GUNS[kind].name + ". " + (cityOn ? "Jonaki Arms" : "Saltwind Arms") + " sells it.");
        return;
    }
    p.gun = kind;
    p.reload = 0;
    p.gunWait = std::max(p.gunWait, .25f);
    soundPlay(S_CLICK, .7f);
    notify(GUNS[kind].name);
}
void nextGun(int by) {
    int k = G.pl.gun;
    for (int i = 0; i < G_KINDS; i++) {
        k = (k + by + G_KINDS) % G_KINDS;
        if (G.pl.own[k]) break;
    }
    pickGun(k);
}
void buyGun(int k) {
    Player &p = G.pl;
    if (k < 1 || k >= G_KINDS) return;
    const Gun &g = GUNS[k];
    int price = p.own[k] ? g.boxPrice : g.price;
    if (p.cash < price) {
        notify("Not enough money. A job from the depot pays well.");
        soundPlay(S_CLICK);
        return;
    }
    if (p.own[k] && p.ammo[k] >= g.box * 10) {
        notify("You can't carry more of that");
        return;
    }
    p.cash -= price;
    if (p.own[k])
        p.ammo[k] += g.box;
    else {
        p.own[k] = true;
        p.mag[k] = g.mag;
        p.ammo[k] = g.box;
        p.gun = k;
        p.reload = 0;
    }
    soundPlay(S_CASH, .8f);
    soundPlay(S_RELOAD, .7f);
    save();
}
static bool visitShop(bool use) {  // true when the key was meant for the shop
    Player &p = G.pl;
    int near = p.car < 0 ? gunShopNear(p.x, p.z) : -1;
    if (G.shop >= 0) {
        if (near < 0 || use || G.heat > 0) G.shop = -1;
        return use;
    }
    if (near < 0 || opOn()) return false;
    if (G.heat > 0) {
        G.prompt = "Lose the patrol before you shop here";
        return false;
    }
    G.prompt = "E    see the guns";
    if (use) {
        G.shop = near;
        soundPlay(S_UI);
    }
    return use;
}
// Where a straight line first meets a car: distance along it, or a negative number.
static float hitCar(const Car &c, V3 o, V3 d) {
    V3 f = fwdOf(c.yaw), r = rightOf(c.yaw), q = o - V3(c.x, c.y, c.z);
    const CarSpec &s = SPEC[c.type];
    float at[3] = {q.x * r.x + q.z * r.z, q.y, q.x * f.x + q.z * f.z}, go[3] = {d.x * r.x + d.z * r.z, d.y, d.x * f.x + d.z * f.z};
    float best = -1;
    for (int part = 0; part < 2; part++) {  // the body, then the cabin
        float lo[3] = {-s.halfW, .25f, -s.halfL * (part ? .6f : 1)}, hi[3] = {s.halfW, s.height * (part ? 1 : .62f), s.halfL * (part ? .5f : 1)};
        float t0 = 0, t1 = 1e9f;
        for (int k = 0; k < 3; k++) {
            if (std::fabs(go[k]) < 1e-5f) {
                if (at[k] < lo[k] || at[k] > hi[k]) t1 = -1;
                continue;
            }
            float a = (lo[k] - at[k]) / go[k], b = (hi[k] - at[k]) / go[k];
            t0 = std::max(t0, std::min(a, b));
            t1 = std::min(t1, std::max(a, b));
        }
        if (t0 <= t1 && (best < 0 || t0 < best)) best = t0;
    }
    return best;
}
static float sqr(float x) { return x * x; }
static float hitPed(const Ped &p, V3 o, V3 d, bool &head) {
    float dx = p.x - o.x, dz = p.z - o.z, flat = d.x * d.x + d.z * d.z;
    if (p.state == PED_DOWN || flat < 1e-6f) return -1;
    float t = (dx * d.x + dz * d.z) / flat, y = o.y + d.y * t - p.y, off = std::sqrt(sqr(o.x + d.x * t - p.x) + sqr(o.z + d.z * t - p.z));
    head = y > 1.52f;
    return t > 0 && y > .1f && y < 1.86f && off < (head ? .17f : .30f) ? t : -1;
}
void hitPerson(Ped &c, float damage, int pellets, V3 dir, bool head, int by) {
    bool lived = c.health > 0;
    c.health -= damage * (head ? 3 : 1);
    if (!c.foe && by == myId) addHeat(c.health <= 0 ? .8f : .35f);
    if (c.foe && lived && c.health <= 0) opKill(by, false);
    if (c.health <= 0 || damage > 60) {
        float push = clampf(damage * pellets * .035f, 1.2f, 4);
        knock(c, dir.x * push, dir.z * push, .8f);
        if (c.health <= 0) c.timer = c.foe ? 14 : 40;
    } else if (c.foe) {
        c.gait.land = .5f;
        c.fireT = std::max(c.fireT, .25f);
    } else {
        c.gait.land = .7f;  // flinches, then runs
        c.gait.act = ACT_FREE;
        c.state = PED_FLEE;
        c.timer = 9;
        c.yaw = std::atan2(dir.x, dir.z);
    }
}
static void fire() {
    Player &p = G.pl;
    const Gun &g = GUNS[p.gun];
    bool drive = p.car >= 0;
    V3 body(p.x, p.y + (drive ? SPEC[G.cars[p.car].type].height * .72f : 1.45f), p.z), eye = G.eye, dir = G.ahead;
    if (len(dir) < .5f) {  // no camera while testing
        eye = body;
        dir = fwdOf(G.camYaw);
    }
    float skip = std::max(0.f, dot(body - eye, dir)) + (drive ? 1.2f : .5f);  // nothing between the camera and the player counts
    V3 side = norm(cross(dir, V3(0, 1, 0))), up = cross(side, dir), from = body + dir * (drive ? 1.4f : .35f + g.muzzle) + side * (drive ? .9f : .10f);
    float moving = drive ? .02f : len(V3(p.vx, 0, p.vz)) * .004f, wide = g.spread * (G.aiming ? .45f : 1) + moving + (p.gun == G_MARKSMAN && !G.aiming ? .04f : 0);
    float hurtCar[2] = {-1, 0};
    for (int shot = 0; shot < g.pellets; shot++) {
        float a = rng.f() * 2 * PI, s = std::sqrt(rng.f()) * wide;
        V3 d = norm(dir + side * (std::cos(a) * s) + up * (std::sin(a) * s)), o = eye + d * skip;
        float t = g.range;
        int car = -1, ped = -1, mate = -1;
        bool head = false, wall = false;
        for (size_t i = 0; i < G.cars.size(); i++) {
            const Car &c = G.cars[i];
            if (!c.active || (int)i == p.car || (c.ai == AI_MATE && !opHurts(c.owner)) || sqr(c.x - o.x) + sqr(c.z - o.z) > sqr(t + 8)) continue;
            float h = hitCar(c, o, d);
            if (h >= 0 && h < t) {
                t = h;
                car = (int)i;
            }
        }
        for (size_t i = 0; i < G.peds.size(); i++) {
            bool top = false;
            float h = G.peds[i].active ? hitPed(G.peds[i], o, d, top) : -1;
            if (h >= 0 && h < t) {
                t = h;
                ped = (int)i;
                car = -1;
                head = top;
            }
        }
        for (int i = 0; i < NET_MAX; i++) {  // the other players, where they can be hurt
            if (!opHurts(i) || mates[i].car >= 0 || mates[i].down || mates[i].fly >= 0) continue;
            Ped q;
            q.x = mates[i].x, q.y = mates[i].y + .1f - mates[i].gait.low * .3f, q.z = mates[i].z;
            bool top = false;
            float h = hitPed(q, o, d, top);
            if (h >= 0 && h < t) t = h, mate = i, car = ped = -1, head = top;
        }
        for (float q = 0; q < t; q += .35f) {
            V3 at = o + d * q;
            if (at.y > 90) break;
            if (at.y < groundH(at.x, at.z, at.y + .5f) + .1f || insideBuilding(at.x, at.y, at.z)) {
                t = q;
                car = ped = mate = -1;
                wall = true;
                break;
            }
        }
        V3 e = o + d * t;
        if (mate >= 0) {
            hitMate(mate, g.damage * (head ? 1.4f : .62f));
            G.hitMark = .25f;
            for (int i = 0; i < 4; i++) puff(e, V3(rng.range(-1, 1), rng.range(0, 1.4f), rng.range(-1, 1)), .35f, .07f, .5f, V3(.55f, .50f, .46f));
        } else if (car >= 0) {
            Car &c = G.cars[car];
            float harm = g.damage * (c.ai == AI_FOE ? .62f : c.ai == AI_CONVOY ? 0 : .30f);
            bool ran = c.health > 0;
            c.health -= harm;
            if (c.ai >= AI_MATE) G.hitMark = .15f;
            if (c.owner >= 0)
                hitTheirCar(c, harm, 0);
            else if (c.ai == AI_FOE && ran && c.health <= 0)
                opKill(myId, true);
            sparks(e, 5);
            if (c.ai == AI_VAN) c.stall = std::max(c.stall, 5.f);
            if (hurtCar[0] < 0) hurtCar[0] = (float)car;
            if (c.ai == AI_PARKED && c.health < 35) c.health = std::max(c.health, 5.f);
        } else if (ped >= 0) {
            if (G.peds[ped].foe) G.hitMark = head ? .4f : .2f;
            if (G.peds[ped].owner >= 0) {
                hitTheirPed(G.peds[ped], g.damage, head, d);
                G.peds[ped].gait.land = .5f;
                if (!G.peds[ped].foe) addHeat(.4f);
            } else
                hitPerson(G.peds[ped], g.damage, g.pellets, d, head, myId);
            for (int i = 0; i < 4; i++) puff(e, V3(rng.range(-1, 1), rng.range(0, 1.4f), rng.range(-1, 1)), .35f, .07f, .5f, V3(.55f, .50f, .46f));
        } else if (wall) {
            for (int i = 0; i < 4; i++)
                puff(e, V3(rng.range(-.8f, .8f), rng.range(.2f, 1.6f), rng.range(-.8f, .8f)) - d * 1.2f, .6f, .08f, .9f, V3(.62f, .59f, .54f));
            if (shot < 3) sparks(e, 2);
        }
        if (shot % 2 == 0) {
            Bolt b = {from, e, .07f, true};
            G.bolts.push_back(b);
            if (!shot) shotSeen(from, e, p.gun);
        }
    }
    if (hurtCar[0] >= 0) {
        const Car &c = G.cars[(int)hurtCar[0]];
        if (c.ai == AI_PATROL)
            addHeat(.5f);
        else if (c.occupied && c.ai != AI_VAN && c.ai < AI_MATE)
            addHeat(.25f);
    }
    puff(from, dir * 1.5f, .06f, g.pellets > 1 ? .55f : .34f, 1, V3(1, .78f, .38f), true);
    puff(from, dir * 1.2f + V3(0, .5f, 0), .5f, .08f, .8f, V3(.6f, .6f, .6f));
    soundPlay(g.sound);
    G.kick += g.kick;
    bool heard = false;
    for (const Ped &c : G.peds) heard = heard || (c.active && c.state != PED_DOWN && dist2d(c.x, c.z, p.x, p.z) < 30);
    if (heard) addHeat(.06f);
    scare(p.x, p.z, 45);
    p.firedAgo = 0;
}
static void useGun(const Input &in, float dt) {
    Player &p = G.pl;
    p.gunWait -= dt;
    p.firedAgo += dt;
    bool drive = p.car >= 0, press = in.zap && !prevIn.zap;
    G.aiming = in.aim && !drive && p.reload <= 0;
    if (G.aiming) p.aim = std::max(p.aim, .2f);
    if (p.gun == G_STUNNER) {
        if (press) zap();
        return;
    }
    const Gun &g = GUNS[p.gun];
    if (p.reload > 0) {
        p.reload -= dt;
        if (p.reload <= 0) {
            int n = std::min(g.mag - p.mag[p.gun], p.ammo[p.gun]);
            p.mag[p.gun] += n;
            p.ammo[p.gun] -= n;
        }
        return;
    }
    bool wants = in.reload && !prevIn.reload && p.mag[p.gun] < g.mag;
    if ((wants || (press && !p.mag[p.gun])) && p.ammo[p.gun] > 0) {
        p.reload = g.reload;
        soundPlay(S_RELOAD);
        return;
    }
    if (press && !p.mag[p.gun]) {
        soundPlay(S_CLICK);
        notify("Out of ammo. The gun shop sells more.");
    }
    if (!(g.automatic ? in.zap : press) || p.gunWait > 0 || !p.mag[p.gun]) return;
    if (drive && !g.small) {
        notify("Too long to use in a car. Try the pistol or the Sparrow.");
        return;
    }
    if (!drive) {
        p.aim = 1.3f;
        if (p.gait.aim < .8f && havePeople()) {  // the gun comes up first
            if (std::fabs(wrapPi(G.camYaw - p.yaw)) > .5f || p.gait.aim < .35f) return;
        }
    }
    p.mag[p.gun]--;
    p.gunWait = g.gap;
    fire();
}
// Patrol cars shoot back, but only at somebody who fires a gun and is badly wanted.
static void returnFire(float dt) {
    static float wait = 0;
    wait -= dt;
    Player &p = G.pl;
    if (G.heat < 2.5f || p.firedAgo > 15 || wait > 0) return;
    for (const Car &c : G.cars) {
        float d = dist2d(c.x, c.z, p.x, p.z);
        if (!c.active || c.owner >= 0 || c.ai != AI_PATROL || c.health <= 0 || c.stall > 0 || d > 40 || sightBlocked(c.x, c.z, p.x, p.z)) continue;
        wait = rng.range(.7f, 1.5f);
        bool behind = p.cover && p.aim <= 0 && hidden(c.x, c.z);  // the cover takes the shot
        V3 a(c.x, c.y + 1.3f, c.z), b(p.x + rng.range(-.8f, .8f), p.y + rng.range(.6f, behind ? 1.f : 1.7f), p.z + rng.range(-.8f, .8f));
        if (behind) b = b - p.coverN * .4f, sparks(b, 4);
        Bolt q = {a + norm(b - a) * 1.6f, b, .08f, true};
        G.bolts.push_back(q);
        shotSeen(q.a, q.b, G_PISTOL);
        sfxAt(S_SHOT, c.x, c.z, .8f);
        if (!behind && rng.f() < clampf(.75f - d * .012f, .2f, .7f)) {
            p.hitBy = -1;
            if (p.car >= 0 && !p.rides)
                G.cars[p.car].health -= 3;
            else
                hurt(7);
        }
        return;
    }
}
static void respawn(V3 at, const char *why) {
    Player &p = G.pl;
    if (p.car >= 0) leaveCar();
    failMission(why);
    p.x = at.x;
    p.z = at.z + (cityOn ? 0 : at.z < 200 ? -3.6f : 3.6f);
    p.y = 0;
    p.vy = 0;
    p.health = 100;
    p.energy = 100;
    p.car = -1;
    G.heat = 0;
    G.capture = 0;
    G.camYaw = p.yaw = at.z < 200 ? 0 : PI;
    int fee = std::min(p.cash, 100);
    p.y = groundH(p.x, p.z);
    p.cash -= fee;
    char b[64];
    std::snprintf(b, sizeof b, "Fees: $%d", fee);
    notify(b);
    for (Car &c : G.cars)
        if (c.active && (c.ai == AI_PATROL || dist2d(c.x, c.z, p.x, p.z) < 5) && !c.keep) c.active = false;
    G.mode = M_PLAY;
}
// Everything about how the player's body follows what the player does.
// Aiming starts on the person or patrol car closest to the cross. Moving the mouse frees it.
static void lockOn(float dt) {
    static bool was = false;
    Player &p = G.pl;
    bool on = G.aiming && p.gun != G_MARKSMAN && p.car < 0, fresh = on && !was;
    was = on;
    if (!on) {
        G.lock = -1;
        return;
    }
    V3 eye = len(G.ahead) > .5f ? G.eye : V3(p.x, p.y + 1.5f, p.z);
    auto toward = [&](V3 t, float &yaw, float &pitch) {
        V3 d = t - eye;
        yaw = wrapPi(std::atan2(d.x, d.z) - G.camYaw);
        pitch = -std::atan2(d.y, std::sqrt(d.x * d.x + d.z * d.z)) - G.camPitch;
    };
    auto pedAt = [&](const Ped &q) { return V3(q.x, q.y + 1.3f, q.z); };
    auto carAt = [&](const Car &c) { return V3(c.x, c.y + SPEC[c.type].height * .65f, c.z); };
    float yaw = 0, pitch = 0;
    if (fresh) {
        float best = .30f;
        auto look = [&](V3 t, int id, float less) {
            float d = dist2d(t.x, t.z, p.x, p.z);
            if (d > 48 || d < 1.2f) return;
            toward(t, yaw, pitch);
            float score = std::fabs(yaw) + .5f * std::fabs(pitch) + d * .0015f;
            if (std::fabs(yaw) > .30f || score * less > best || sightBlocked(p.x, p.z, t.x, t.z)) return;
            best = score * less;
            G.lock = id;
            G.lockPull = 1;
        };
        for (size_t i = 0; i < G.peds.size(); i++)
            if (G.peds[i].active && !G.peds[i].gait.down && G.peds[i].health > 0) look(pedAt(G.peds[i]), (int)i, G.peds[i].foe ? .4f : 1);
        for (size_t i = 0; i < G.cars.size(); i++)
            if (G.cars[i].active && ((G.cars[i].ai == AI_PATROL && G.heat > 0) || G.cars[i].ai == AI_FOE) && G.cars[i].health > 0) look(carAt(G.cars[i]), LOCK_CAR + (int)i, .5f);
    }
    if (G.lock < 0) return;
    int c = G.lock - LOCK_CAR;
    bool good = c >= 0 ? c < (int)G.cars.size() && G.cars[c].active && G.cars[c].health > 0 : G.lock < (int)G.peds.size() && G.peds[G.lock].active && !G.peds[G.lock].gait.down;
    V3 t = !good ? V3() : c >= 0 ? carAt(G.cars[c]) : pedAt(G.peds[G.lock]);
    if (!good || G.lockPull <= 0 || dist2d(t.x, t.z, p.x, p.z) > 60) {
        G.lock = -1;
        return;
    }
    G.lockPull = std::min(1.f, G.lockPull + dt);
    toward(t, yaw, pitch);
    float k = std::min(1.f, 14 * dt);
    G.camYaw += yaw * k;
    G.camPitch += pitch * k;
}
static void animatePlayer(float run, float faced, bool stand, float dt) {
    Player &p = G.pl;
    Gait &g = p.gait;
    float turned = wrapPi(p.yaw - faced) / std::max(dt, 1e-4f), off = run > .4f ? wrapPi(std::atan2(p.vx, p.vz) - p.yaw) : 0, was = g.speed;
    bool back = std::fabs(off) > 1.75f;
    if (back) off = wrapPi(off + PI);
    if (p.aim <= 0 && !G.firstPerson()) {
        back = false;
        off = 0;
    }
    g.act = ACT_FREE;
    float low = p.cover ? (p.aim > 0 ? 0 : p.coverTop < p.y + 1.7f ? 1.15f : .30f) : p.sneak ? (p.aim > 0 ? .55f : .85f) : 0;
    g.low += (low - g.low) * std::min(1.f, 11 * dt);
    moveGait(g, p.look, back ? -run : run, dt);
    float e = std::min(1.f, 8 * dt), push = (std::fabs(g.speed) - std::fabs(was)) / std::max(dt, 1e-4f);
    g.twist += (clampf(off, -1.2f, 1.2f) - g.twist) * e;
    g.lean += (clampf(push * .022f + run * .008f, -.16f, .22f) - g.lean) * e;
    g.bank += (clampf(-turned * run * .011f, -.24f, .24f) - g.bank) * e;
    g.air += ((stand ? 0.f : 1.f) - g.air) * std::min(1.f, (stand ? 14 : 9) * dt);
    g.mine = G.firstPerson();
    bool ready = g.mine && p.gun && p.reload <= 0 && run < 5;  // one sees the gun one holds
    g.sight += ((G.aiming ? 1.f : 0.f) - g.sight) * std::min(1.f, 14 * dt);
    g.aim += ((p.aim > 0 || ready ? 1.f : 0.f) - g.aim) * std::min(1.f, 16 * dt);
    if (g.aim < .01f) g.aim = 0;
    if (g.air < .01f) g.air = 0;
    g.pitch = -G.camPitch + (g.mine ? 0 : p.gun ? .02f : .10f);
    g.hold = p.gun && !GUNS[p.gun].small;
    float look = run < .5f && p.aim <= 0 && !g.mine ? clampf(wrapPi(G.camYaw - p.yaw), -1.1f, 1.1f) : 0;
    if (std::fabs(wrapPi(G.camYaw - p.yaw)) > 2.2f) look = 0;
    g.look += (look - g.look) * std::min(1.f, 4 * dt);
}
// Something to hide behind: a wall or a standing car, at most far away.
static bool coverNear(float x, float z, float y, float far, V3 &n, float &gap, float &top, int &car) {
    gap = far;
    car = -1;
    bool found = wallNear(x, z, far, y + .8f, n, gap, top);
    if (!found) gap = far;
    for (size_t i = 0; i < G.cars.size(); i++) {
        const Car &c = G.cars[i];
        if (!c.active || c.speed() > 1.2f || std::fabs(c.y - y) > 1 || std::fabs(c.x - x) > 9 || std::fabs(c.z - z) > 9 || isBike(c.type) || c.type == C_RICKSHAW) continue;
        V3 f = fwdOf(c.yaw), r = rightOf(c.yaw);
        float a = (x - c.x) * f.x + (z - c.z) * f.z, b = (x - c.x) * r.x + (z - c.z) * r.z, oa = std::fabs(a) - SPEC[c.type].halfL, ob = std::fabs(b) - SPEC[c.type].halfW;
        if (ob > 0 && ob < gap && oa < -.15f)
            n = r * (b < 0 ? -1.f : 1.f), gap = ob;
        else if (oa > 0 && oa < gap && ob < -.1f)
            n = f * (a < 0 ? -1.f : 1.f), gap = oa;
        else
            continue;
        found = true;
        car = (int)i;
        top = c.y + (SPEC[c.type].height > 2 ? 3 : 1.4f);
    }
    return found;
}
static void flyPlane(const Input &in, float dt);
static void boardPlane(int i);
static float standH(float x, float z, float y) { return std::max(groundH(x, z, y), roofUnder(x, z, y)); }  // streets, and roofs that one can climb onto
// Climbing: Space at a wall starts it. W and S go up and down, A and D sideways, Space lets go.
static bool climbable(const Player &p, V3 to, float reach, V3 &n, float &gap, float &top) {
    if (p.car >= 0 || airportGround(p.x, p.z, true) || !wallNear(p.x, p.z, reach, p.y + .3f, n, gap, top)) return false;
    return top > p.y + 1.0f && dot(to, n) < -.5f;
}
// Cover: T goes behind the nearest wall or car and leaves it again. A and D move along it. Aiming rises over a low
// cover, or leans out past the end of a high one.
static bool covering(const Input &in, float dt) {
    Player &p = G.pl;
    V3 n;
    float gap = 0, top = 0;
    int car = -1;
    bool press = in.cover && !prevIn.cover;
    if (!p.cover) {
        if (!press) return false;
        if (p.y > standH(p.x, p.z, p.y) + .1f || !coverNear(p.x, p.z, p.y, 2.2f, n, gap, top, car)) {
            notify("No wall or car here to hide behind");
            return false;
        }
        p.cover = car < 0 ? 1 : 2;
        p.peek = V3();
        p.coverSide = p.leave = 0;
        p.vx = p.vz = 0;
        p.sneak = false;
        press = false;
        notify("In cover. A and D move along it, right mouse aims out, T leaves");
    }
    V3 mv = fwdOf(G.camYaw) * in.fwd + rightOf(G.camYaw) * in.side;
    if (len(mv) > .1f) mv = norm(mv);
    float bx = p.x - p.peek.x, bz = p.z - p.peek.z;  // where one stands without leaning out
    bool aims = p.aim > 0;
    p.leave = !aims && dot(mv, p.coverN) > .75f ? p.leave + dt : 0;
    bool there = coverNear(bx, bz, p.y, 2.3f, n, gap, top, car);
    if (press || in.jump || !there || p.leave > .18f || (in.sprint && len(mv) > .1f)) {
        p.cover = 0;
        p.x = bx + p.peek.x;
        p.z = bz + p.peek.z;
        p.peek = V3();
        return false;
    }
    p.coverN = n;
    p.coverTop = top;
    p.coverCar = car;
    p.cover = car < 0 ? 1 : 2;
    V3 along(-n.z, 0, n.x);
    float s = dot(mv, along), run = 0, faced = p.yaw;
    auto stays = [&](float by) {
        V3 m;
        float g, t;
        int k;
        return coverNear(bx + along.x * by, bz + along.z * by, p.y, 1.2f + gap, m, g, t, k) && dot(m, n) > .8f;
    };
    if (!aims && std::fabs(s) > .3f) {
        float by = (s > 0 ? 1.8f : -1.8f) * dt;
        p.coverSide = s > 0 ? 1.f : -1.f;
        if (stays(by + p.coverSide * .12f)) {
            bx += along.x * by;
            bz += along.z * by;
            run = 1.8f;
        }
    }
    bool high = top > p.y + 1.7f;
    float close = ((car < 0 ? .40f : .35f) - gap) * std::min(1.f, 9 * dt);
    bx += n.x * close;
    bz += n.z * close;
    V3 out;
    if (aims && high) {  // round the corner, if one is close
        float side = p.coverSide != 0 && !stays(p.coverSide * .8f) ? p.coverSide : !stays(.8f) ? 1.f : !stays(-.8f) ? -1.f : 0;
        out = along * (side * .85f);
    }
    p.peek = p.peek + (out - p.peek) * std::min(1.f, 9 * dt);
    p.x = bx + p.peek.x;
    p.z = bz + p.peek.z;
    pushOut(p.x, p.z, .38f, p.y + .3f, 0);
    p.y = standH(p.x, p.z, p.y);
    p.vx = p.vz = p.vy = 0;
    float face = aims || G.firstPerson() ? G.camYaw : run > 0 ? std::atan2(along.x * s, along.z * s) : std::atan2(n.x, n.z);  // the back to the wall
    p.yaw = wrapPi(p.yaw + wrapPi(face - p.yaw) * std::min(1.f, 12 * dt));
    float was = p.gait.cycle;
    animatePlayer(run, faced, true, dt);
    if (run > 0 && std::floor(was * 2) != std::floor(p.gait.cycle * 2)) soundPlay(S_STEP, .10f);
    return true;
}
static void climbing(const Input &in, float dt) {
    Player &p = G.pl;
    Gait &g = p.gait;
    float was = p.y;
    p.vx = p.vz = p.vy = p.aim = 0;
    p.stride = 0;
    p.yaw += wrapPi(std::atan2(-p.wall.x, -p.wall.z) - p.yaw) * std::min(1.f, 14 * dt);
    moveGait(g, p.look, 0, dt);
    g.air += (0 - g.air) * std::min(1.f, 12 * dt);
    g.lean = g.bank = g.twist = g.aim = g.look = 0;
    g.mine = G.firstPerson();
    if (p.mantle > 0) {  // up, and then onto the roof
        p.mantle = std::min(1.f, p.mantle + dt / .62f);
        V3 q = p.ledge - p.wall * (1.08f * smooth(.40f, 1, p.mantle));
        p.x = q.x;
        p.z = q.z;
        p.y = mix(p.ledge.y, p.wallTop + .02f, smooth(0, .62f, p.mantle));
        g.act = p.mantle < .45f ? ACT_CLIMB : ACT_FREE;
        g.land = p.mantle < .45f ? 0 : .55f;
        if (p.mantle < 1) return;
        p.climb = false;
        p.mantle = 0;
        return;
    }
    g.act = ACT_CLIMB;
    V3 n;
    float gap = 0, top = 0;
    if (in.jump && !prevIn.jump) {  // pushes off
        p.climb = false;
        p.vx = p.wall.x * 3.6f;
        p.vz = p.wall.z * 3.6f;
        p.vy = 2.4f;
        return;
    }
    float up = in.fwd * (in.sprint ? 3.3f : 2.1f) * dt, ox = p.x, oz = p.z;
    V3 r = rightOf(std::atan2(-p.wall.x, -p.wall.z));
    p.x += r.x * in.side * 1.5f * dt;
    p.z += r.z * in.side * 1.5f * dt;
    if (!wallNear(p.x, p.z, .75f, p.y + .3f, n, gap, top) || dot(n, p.wall) < .8f) {  // the end of the wall
        p.x = ox;
        p.z = oz;
        if (!wallNear(p.x, p.z, .75f, p.y + .3f, n, gap, top)) {
            p.climb = false;
            return;
        }
    }
    p.wall = n;
    p.wallTop = top;
    p.x += n.x * (.36f - gap);
    p.z += n.z * (.36f - gap);
    if (up > 0 && groundH(p.x, p.z, p.y + 2.2f) > p.y + 1) up = 0;  // a flyover above
    p.y += up;
    float gh = standH(p.x, p.z, p.y);
    if (p.y <= gh) {
        p.y = gh;
        if (up < 0) p.climb = false;
    }
    float went = p.y - was + std::fabs(in.side) * 1.0f * dt, step = g.cycle;
    g.cycle = std::fmod(g.cycle + went / 1.05f + 1, 1.f);
    if (std::floor(step * 2) != std::floor(g.cycle * 2)) soundPlay(S_STEP, .28f);
    if (up > 0 && p.y > top - 1.35f) {
        p.mantle = .001f;
        p.ledge = V3(p.x, p.y, p.z);
    }
}
static void updatePlayer(const Input &in, float dt) {
    Player &p = G.pl;
    p.energy = std::min(100.f, p.energy + 14 * dt);
    p.hurtAgo += dt;
    if (p.hurtAgo > 6) p.health = std::min(100.f, p.health + 6 * dt);
    p.aim = std::max(0.f, p.aim - dt);
    if (p.car >= 0 || G.fly >= 0 || p.gait.down || p.climb) {
        p.cover = 0;
        p.sneak = false;
        p.gait.low = 0;
    }
    if (p.gait.down) {  // knocked over: nothing to do but wait
        fallen(dt);
        p.downFor -= dt;
        if (p.downFor <= 0) p.yaw = riseGait(p.gait, V3(p.x, p.y + .12f, p.z));
        return;
    }
    bool use = in.enter && !prevIn.enter;  // of a vehicle
    visitShop(in.use && !prevIn.use);
    if (G.fly >= 0) {
        flyPlane(in, dt);
        return;
    }
    if (p.climb) {
        climbing(in, dt);
        return;
    }
    useGun(in, dt);
    lockOn(dt);
    if (p.car >= 0) {
        Car &c = G.cars[p.car];
        if (!p.rides) {
            c.throttle = in.fwd;
            c.steer = -in.side;
            c.hand = in.hand;
            c.braking = false;
        }
        p.x = c.x;
        p.y = c.y;
        p.z = c.z;
        p.yaw = c.yaw;
        p.stride = 0;
        if (in.horn && !prevIn.horn) {
            scare(c.x + std::sin(c.yaw) * 8, c.z + std::cos(c.yaw) * 8, 9);
            soundPlay(S_HORN);
        }
        if (use && c.speed() < 7) {
            leaveCar();
            return;
        }
        if (p.rides && c.ai == AI_PARKED && G.prompt.empty()) G.prompt = "F   get out";
        if (c.health <= 0) {
            for (int i = 0; i < 16; i++)
                puff(V3(c.x, 1, c.z), V3(rng.range(-3, 3), rng.range(1, 5), rng.range(-3, 3)), 1.3f, .8f, 2.5f,
                     i % 2 ? V3(1, .55f, .2f) : V3(.15f, .15f, .15f), i % 2);
            leaveCar();
            hurt(25);
            notify("That car is finished");
            return;
        }
        if (p.rides) return;
        if (dist2d(c.x, c.z, GARAGE.x, GARAGE.z) < 8) {
            if (c.health < 99 || G.heat > 0) {
                G.prompt = p.cash >= 100 ? "Stop here to respray and repair for $100" : "A respray costs $100";
            }
        }
        if (c.y < 1 && inWater(c.x, c.z, c.y)) {
            for (int i = 0; i < 20; i++)
                puff(V3(c.x, .3f, c.z), V3(rng.range(-3, 3), rng.range(3, 7), rng.range(-3, 3)), 1, .5f, 1.5f,
                     V3(.85f, .95f, 1));
            if (G.missionCar == p.car && G.mission == 1 && G.step >= 0) failMission("The Supra went for a swim");
            c.active = false;
            for (Spot &s : spots)
                if (s.car == p.car) s.car = -1;
            p.car = -1;
            p.hitBy = -1;
            float a = std::atan2(CITY / 2 - p.x, CITY / 2 - p.z);
            for (int i = 0; i < 40 && !cityOn && isWater(p.x, p.z); i++) {
                p.x += std::sin(a) * 2;
                p.z += std::cos(a) * 2;
            }
            p.x += std::sin(a) * 6;
            p.z += std::cos(a) * 6;
            if (cityOn) {
                float t = 0;
                int e = nearRoad(c.x, c.z, 0, &t, 0, 1, true);
                V3 q = e < 0 ? DEPOT : wayPoint(e * 2, t, 0);
                p.x = q.x;
                p.z = q.z;
            }
            hurt(20);
            soundPlay(S_SPLASH);
            notify(cityOn ? "The lake keeps the car" : "The sea keeps the car");
        }
        return;
    }
    if (havePeople() && !use && covering(in, dt)) return;
    p.cover = 0;
    if (in.sneak && !prevIn.sneak) {
        p.sneak = !p.sneak;
        notify(p.sneak ? "Stealth mode" : "Stealth mode off");
    }
    V3 f = fwdOf(G.camYaw), r = rightOf(G.camYaw), mv = f * in.fwd + r * in.side;
    if (in.sprint && len(mv) > .1f && p.aim <= 0) p.sneak = false;
    float m = len(mv), sp = 0, faced = p.yaw;
    bool stand = p.y <= standH(p.x, p.z, p.y) + .05f;
    if (m > .1f && p.gait.up < .25f) {
        mv = mv * (1 / m);
        sp = in.sprint && p.aim <= 0 && p.reload <= 0 ? 7.2f : p.sneak ? 1.7f : p.aim > 0 ? 2.2f : 3.4f;
    } else
        mv = V3();
    if (havePeople()) {  // weight: it takes time to start, to stop and to change direction
        float dvx = mv.x * sp - p.vx, dvz = mv.z * sp - p.vz, d = std::sqrt(dvx * dvx + dvz * dvz),
              most = (stand ? (sp > 0 ? 17.f : 22.f) : 4.f) * dt, k = d > most ? most / d : 1;
        p.vx += dvx * k;
        p.vz += dvz * k;
    } else {
        p.vx = mv.x * sp;
        p.vz = mv.z * sp;
    }
    float run = std::sqrt(p.vx * p.vx + p.vz * p.vz);
    if (p.aim > 0 || G.firstPerson())
        p.yaw += wrapPi(G.camYaw - p.yaw) * std::min(1.f, (G.firstPerson() ? 40 : 16) * dt);
    else if (sp > 0)
        p.yaw = wrapPi(p.yaw + clampf(wrapPi(std::atan2(mv.x, mv.z) - p.yaw) * 14, -11.f, 11.f) * dt);
    p.x += p.vx * dt;
    p.z += p.vz * dt;
    float gh = standH(p.x, p.z, p.y);
    if (gh > p.y + .7f) {
        p.x -= p.vx * dt;
        p.z -= p.vz * dt;
        gh = standH(p.x, p.z, p.y);
    }
    V3 wn;
    float wgap = 0, wtop = 0;
    if (havePeople() && p.aim <= 0 && climbable(p, m > .1f ? mv : fwdOf(p.yaw), p.y > gh + .05f ? .75f : .95f, wn, wgap, wtop)) {
        if (G.prompt.empty()) G.prompt = "Space   climb the wall";
        if (in.jump && !prevIn.jump) {
            p.climb = true;
            p.mantle = 0;
            p.wall = wn;
            p.wallTop = wtop;
            p.y += .05f;
            notify("W and S climb, A and D move sideways, Space lets go");
            return;
        }
    }
    if (in.jump && !prevIn.jump && p.y <= gh + .05f) p.vy = 5.2f;
    p.vy -= 14 * dt;
    p.y += p.vy * dt;
    float drop = p.vy, stepWas = p.gait.cycle;
    if (p.y <= gh) {
        p.y = gh;
        p.vy = 0;
        if (drop < -3.5f) p.gait.land = clampf(-drop / 8, .3f, 1);
        if (drop < -11) {
            hurt((-drop - 11) * 7);
            knockPlayer(p.vx, p.vz, 1, 1.6f);
            if (p.gait.down) return;
        }
    }
    animatePlayer(run, faced, stand, dt);
    p.stride += (clampf(run / 5.2f + (run > .3f ? .15f : 0), 0, 1.35f) - p.stride) * std::min(1.f, 10 * dt);
    float before = std::sin(p.phase);
    p.phase = std::fmod(p.phase + (run > .3f ? 4.2f + run * 1.25f : 0) * dt, 2 * PI);
    bool stepped = havePeople() ? std::floor(stepWas * 2) != std::floor(p.gait.cycle * 2) : before * std::sin(p.phase) < 0;
    if (run > .3f && p.y <= gh + .05f && stepped) soundPlay(S_STEP, in.sprint ? .55f : p.sneak ? .06f : .32f);
    pushOut(p.x, p.z, .38f, p.y + .3f, 0);
    if (p.y < 1 && inWater(p.x, p.z, p.y)) {
        p.x -= p.vx * dt * 1.05f;
        p.z -= p.vz * dt * 1.05f;
        p.vx = p.vz = 0;
    }
    for (Car &c : G.cars)
        if (c.active && std::fabs(c.x - p.x) < 5 && std::fabs(c.z - p.z) < 5 && p.y < c.y + 1.3f) {
            V3 cf = fwdOf(c.yaw), cr = rightOf(c.yaw);
            float dx = p.x - c.x, dz = p.z - c.z, a = dx * cf.x + dz * cf.z, b = dx * cr.x + dz * cr.z,
                  L = SPEC[c.type].halfL + .32f, W = SPEC[c.type].halfW + .32f;
            if (std::fabs(a) >= L || std::fabs(b) >= W) continue;
            float v = c.vx * dx + c.vz * dz > 0 ? c.speed() : 0;
            if (v > 5 && p.hurtAgo > .7f) {
                hurt(v * 2.6f);
                p.vy = 3;
                knockPlayer(c.vx * .85f, c.vz * .85f, 1.5f + v * .12f, clampf(v * .16f, 1.4f, 3));
                if (p.gait.down) return;
            }
            if (L - std::fabs(a) < W - std::fabs(b)) {
                float s = (a > 0 ? 1 : -1) * L - a;
                p.x += cf.x * s;
                p.z += cf.z * s;
            } else {
                float s = (b > 0 ? 1 : -1) * W - b;
                p.x += cr.x * s;
                p.z += cr.z * s;
            }
        }
    int plane = cityOn ? flyerNear(p.x, p.z, 13) : -1;
    for (int i = 0; i < NET_MAX; i++)
        if (isMate(i) && mates[i].fly == plane) plane = -1;  // a friend sits in it
    if (plane >= 0 && G.prompt.empty()) {
        G.prompt = std::string("F   fly the ") + PLANE_SPECS[flyers[plane].kind].name;
        if (use) {
            G.prompt.clear();
            boardPlane(plane);
            return;
        }
    }
    int k = nearestCar(2.6f), type = 0;
    V3 at, paint;
    float yaw = 0;
    if (k < 0 && carParkCar(V3(p.x, p.y, p.z), false, type, at, yaw, paint)) {  // one from the car park
        if (G.prompt.empty()) G.prompt = std::string("F   take the ") + SPEC[type].name;
        int c = use ? spawnCar(type, at.x, at.z, yaw, AI_PARKED) : -1;
        if (c >= 0) {
            carParkCar(V3(p.x, p.y, p.z), true, type, at, yaw, paint);
            G.cars[c].y = at.y;
            G.cars[c].paint = paint;
            G.cars[c].keep = true;
            takeCar(c);
            G.prompt.clear();
            return;
        }
    }
    if (k >= 0) {
        if (G.prompt.empty()) G.prompt = G.cars[k].ai == AI_MATE ? "F   ride with " + playerName(G.cars[k].owner) : std::string("F   take the ") + SPEC[G.cars[k].type].name;
        if (use) {
            takeCar(k);
            G.prompt.clear();
        }
    }
}
static void updateHeat(float dt) {
    G.seen = false;
    if (G.heat <= 0) {
        G.capture = 0;
        return;
    }
    float nearest = 999;
    for (const Car &c : G.cars)
        if (c.active && c.owner < 0 && c.ai == AI_PATROL && c.health > 0) {
            float d = dist2d(c.x, c.z, G.pl.x, G.pl.z);
            if (c.stall <= 0) nearest = std::min(nearest, d + c.speed() * .5f);
            if (d < 75 && !hidden(c.x, c.z) && !sightBlocked(c.x, c.z, G.pl.x, G.pl.z)) G.seen = true;
        }
    if (G.seen)
        G.evade = 0;
    else {
        G.evade += dt * (G.pl.sneak ? 1.6f : 1);
        if (G.evade > (cityOn ? 4 + G.heat : 7 + G.heat * 1.5f)) {
            G.heat = 0;
            G.evade = 0;
            notify("You lost them");
        }
    }
    float v = G.pl.car >= 0 ? G.cars[G.pl.car].speed() : 0;
    if (nearest < 7 && v < 2 && G.heat > (cityOn ? .75f : 0))
        G.capture += dt / ((G.pl.car >= 0 ? 4.f : 3.f) + (cityOn ? 2 : 0));
    else
        G.capture = std::max(0.f, G.capture - dt);
    if (G.capture >= 1) {
        G.mode = M_CAUGHT;
        G.modeTime = 0;
    }
}

// ---------- main update ----------
const char *const WEATHER_NAMES[W_KINDS] = {"Automatic", "Clear", "Cloudy", "Rain", "Fog"};
int weather = W_AUTO;
void setWeather(int kind) {
    weather = kind;
    if (kind != W_AUTO) G.sky = kind;
}
void moveWeather(float dt, bool atOnce) {
    float d = atOnce ? 1 : dt * (weather == W_AUTO ? .12f : .6f);
    G.rain += clampf((G.sky == W_RAIN) - G.rain, -d, d);
    G.cloud += clampf((G.sky == W_CLOUDY) - G.cloud, -d, d);
    G.fog += clampf((G.sky == W_FOG) - G.fog, -d, d);
}
void newGame() {
    writeMissions();
    int walk = G.viewWalk, drive = G.viewDrive;
    G = Game();
    G.viewWalk = walk;
    G.viewDrive = drive;
    if (weather != W_AUTO) {
        G.sky = weather;
        moveWeather(0, true);
    }
    prevIn = Input();
    G.pl.look = {V3(.72f, .50f, .36f), V3(.10f, .50f, .54f), V3(.20f, .21f, .27f), V3(.14f, .09f, .10f), true, 0};
    for (Spot &s : spots) s.car = -1;
    if (cityOn) flyersBuild();
    for (Prop &l : lamps) l.fall = 0;
    FILE *f = std::fopen(saveFile().c_str(), "r");
    if (f) {
        int m, c;
        if (std::fscanf(f, "%d %d", &m, &c) == 2) {
            G.mission = (int)clampf((float)m, 0, 5);
            G.pl.cash = std::max(0, c);
        }
        int own, mag, ammo;
        for (int k = 1; k < G_KINDS && std::fscanf(f, "%d %d %d", &own, &mag, &ammo) == 3; k++) {
            G.pl.own[k] = own == 1;
            G.pl.mag[k] = (int)clampf((float)mag, 0, (float)GUNS[k].mag);
            G.pl.ammo[k] = (int)clampf((float)ammo, 0, 999);
        }
        std::fclose(f);
    }
    placeGunShops();
    if (cityOn) {
        int d = nearWay(DEPOT.x, DEPOT.z, 0, 0);
        Way w = wayOf(d);
        G.pl.x = DEPOT.x - w.dx * 5;
        G.pl.z = DEPOT.z - w.dz * 5;
        G.pl.yaw = G.camYaw = std::atan2(w.dx, w.dz);
        int k = spawnCar(C_WAGON, DEPOT.x + w.dx * 5, DEPOT.z + w.dz * 5, G.pl.yaw, AI_PARKED);  // the player's own car
        G.cars[k].paint = V3(.64f, .67f, .71f);
        G.cars[k].plate = "Dhaka Metro GA,|26-6327";
        G.cars[k].keep = true;
        k = spawnCar(C_RBIKE, DEPOT.x + w.dx * 9.2f, DEPOT.z + w.dz * 9.2f, G.pl.yaw, AI_PARKED);  // and a motorbike
        G.cars[k].keep = true;
    }
    for (int i = 0; i < (cityOn ? 160 : 90); i++) populate();
    depotGoal();
}
// A hard knock throws people off a motorbike, and the bike slides away on its side.
static void throwRiders() {
    for (size_t i = 0; i < G.cars.size(); i++) {
        if (!G.cars[i].active || G.cars[i].thrown <= 0) continue;
        float hit = G.cars[i].thrown;
        G.cars[i].thrown = 0;
        if (G.cars[i].owner >= 0 || G.cars[i].ai == AI_FOE || G.cars[i].ai == AI_CONVOY) continue;
        if (!G.cars[i].occupied) {
            if (G.cars[i].lying == 0) G.cars[i].lying = rng.f() < .5f ? 1.f : -1.f;
            continue;
        }
        float vx = clampf(G.cars[i].vx * .8f, -12, 12), vz = clampf(G.cars[i].vz * .8f, -12, 12);
        if (G.pl.car == (int)i) {
            G.pl.hitBy = -1;
            leaveCar();
            hurt(hit * 1.4f);
            knockPlayer(vx, vz, 1.4f + hit * .10f, clampf(hit * .16f, 1.4f, 3));
        } else {
            Ped d;
            d.active = true;
            d.look = G.cars[i].driver;
            V3 r = rightOf(G.cars[i].yaw);
            d.x = G.cars[i].x + r.x * .7f;
            d.z = G.cars[i].z + r.z * .7f;
            d.y = G.cars[i].y;
            d.yaw = G.cars[i].yaw;
            freshGait(d);
            knock(d, vx, vz, 1.4f + hit * .10f);
            G.peds.push_back(d);
            G.cars[i].occupied = false;
            G.cars[i].ai = AI_PARKED;
            G.cars[i].throttle = G.cars[i].steer = 0;
        }
        G.cars[i].lying = rng.f() < .5f ? 1.f : -1.f;
    }
}
// ---------- flying ----------
static void leavePlane() {
    Player &p = G.pl;
    Flyer &f = flyers[G.fly];
    V3 q = flyerPoint(f, V3(PLANE_SPECS[f.kind].bodyW / 2 + 2.5f, 0, -PLANE_SPECS[f.kind].door[0]));
    p.x = q.x;
    p.z = q.z;
    pushOut(p.x, p.z, .4f, f.p.y + .5f, 0);
    p.y = groundH(p.x, p.z, f.p.y + 1);
    p.vx = p.vz = p.vy = 0;
    p.yaw = G.camYaw = f.yaw;
    f.throttle = 0;
    guide.on = false;
    G.fly = -1;
}
static void boardPlane(int i) {
    Flyer &f = flyers[i];
    G.fly = i;
    G.pl.yaw = G.camYaw = f.yaw;
    G.camPitch = .10f;
    soundPlay(S_DOOR);
    notify("Hold W for power. Pull the nose up with the down arrow at " + std::to_string((int)(liftOff(f) * 3.6f / 10) * 10) + " km/h");
}
static void flyPlane(const Input &in, float dt) {
    Player &p = G.pl;
    Flyer &f = flyers[G.fly];
    float hit = 0;
    float power = in.fwd, side = in.side, pull = in.pull;
    bool brake = in.hand;
    static bool held = true;  // a key that is still down from before does not end the guided landing
    bool any = power != 0 || side != 0 || pull != 0 || brake;
    if (!guide.on)
        held = true;
    else if (any && !held) {
        guide.on = false;
        notify("You have the controls");
    } else {
        held = held && any;
        if (!guideStep(f, power, side, pull, brake)) {
            notify("Landed at Hazrat Shahjalal International Airport");
            power = side = pull = 0;
            held = true;
        }
    }
    int e = flightStep(f, power, side, pull, brake, dt, hit);
    p.x = f.p.x;
    p.y = f.p.y;
    p.z = f.p.z;
    p.yaw = f.yaw;
    p.stride = 0;
    if (e == F_TOUCH) {
        soundPlay(S_THUD, clampf(.3f + hit * .12f, 0, 1));
        G.shake = std::max(G.shake, clampf(hit * .06f, .05f, .4f));
        for (int k = -1; k <= 1; k += 2)
            for (int i = 0; i < 7; i++)
                puff(flyerPoint(f, V3(k * PLANE_SPECS[f.kind].track / 2, .3f, -PLANE_SPECS[f.kind].mainGear)), V3(rng.range(-2, 2), rng.range(.5f, 2), rng.range(-2, 2)), 1.6f, 1.2f, 3, V3(.82f, .82f, .82f));
        if (hit < 9 && f.speed > 40) notify(hit < 1.8f ? "A very smooth landing" : hit < 4 ? "A good landing" : "A hard landing");
    }
    if (e == F_CRASH || e == F_WATER) {
        V3 mid = flyerPoint(f, V3(0, 3, -PLANE_SPECS[f.kind].mainGear));
        for (int i = 0; i < 90; i++) {
            V3 q = flyerPoint(f, V3(rng.range(-14, 14), rng.range(0, 7), -rng.f() * PLANE_SPECS[f.kind].length));
            if (e == F_WATER)
                puff(q, V3(rng.range(-5, 5), rng.range(6, 16), rng.range(-5, 5)), 2, 2, 3, V3(.85f, .95f, 1));
            else
                puff(q, V3(rng.range(-9, 9), rng.range(3, 16), rng.range(-9, 9)), rng.range(1.5f, 4), 2.5f, 6, i % 2 ? V3(1, .55f, .18f) : V3(.10f, .10f, .10f), i % 2);
        }
        soundPlay(e == F_WATER ? S_SPLASH : S_CRASH, 1);
        G.shake = .9f;
        leavePlane();
        f.gone = 25;
        p.x = mid.x;
        p.z = mid.z;
        pushOut(p.x, p.z, .4f, 1, 0);
        p.y = groundH(p.x, p.z, 2);
        G.pl.health = 0;
        G.pl.hurtAgo = 0;
        return;
    }
    if (!f.air && std::fabs(f.speed) < 1.5f) {
        G.prompt = "F   leave the plane";
        if (in.enter && !prevIn.enter) leavePlane();
    }
}
// Picked on the map or with Enter: the plane takes itself to the runway. The second time it is put right before it.
void landPlane() {
    if (G.fly < 0 || !airfield.on || G.mode != M_PLAY) return;
    Flyer &f = flyers[G.fly];
    if (!f.air) {
        notify(guide.on ? "Already on the ground" : "Take off first, then pick the runway to land");
        return;
    }
    if (!guide.on) {
        gpsOff();
        guideStart(f);
        notify("The plane flies itself to the runway. Any flying key gives you the controls back");
        return;
    }
    if (guide.phase == 1 && guide.left < 4500) return;
    guideSkip(f);
    notify("Lined up with the runway");
}
// Puts the player, and the car they sit in, on the street at one of the places of the spawn menu.
void goToPlace(int i) {
    if (i < 0 || i >= (int)spawnPlaces.size() || G.mode != M_PLAY) return;
    if (opOn()) {
        notify("Not during a mission");
        return;
    }
    if (G.pl.rides) leaveCar();
    const SpawnPlace &s = spawnPlaces[i];
    Player &p = G.pl;
    if (G.fly >= 0) {
        Flyer &f = flyers[G.fly];
        leavePlane();
        f.gone = .01f;  // and the plane is back on the apron
    }
    p.climb = false;
    if (s.rank == 255) {  // beside the Dreamliner, on foot
        if (p.car >= 0) leaveCar();
        const Flyer &f = flyers[0];
        V3 q = airfield.at(f.homeU + 15, f.homeV - 34);
        p.x = q.x;
        p.y = 0;
        p.z = q.z;
        p.vx = p.vz = p.vy = 0;
        V3 d = airfield.at(f.homeU, f.homeV - 10) - q;
        p.yaw = G.camYaw = std::atan2(d.x, d.z);
        G.heat = G.capture = 0;
        notify("Walk up to a plane and press F");
        return;
    }
    float at = 0;
    int e = nearRoad(s.x, s.z, s.name.find("Padma Bridge") == 0 ? 32.f : s.name == "Airport, Terminal 3" ? TERMINAL_DECK : s.name.find("Bridge") != std::string::npos ? 8.f : 0.f, &at, 0, s.rank);
    if (e < 0) return;
    p.climb = false;
    Way w = wayOf(e * 2);
    at = clampf(at, std::min(3.f, w.len / 2), std::max(w.len - 3, w.len / 2));
    V3 q = wayPoint(e * 2, at, p.car >= 0 ? laneOffset(e * 2, 0) : (w.half + (w.e->deck ? -.7f : .8f)) * cityHand);
    if (p.car < 0 && !w.e->deck && insideBuilding(q.x, 1, q.z)) q = wayPoint(e * 2, at, (w.half - .6f) * cityHand);
    auto clear = [&]() {
        for (size_t i = 0; i < G.cars.size(); i++)
            if (G.cars[i].active && (int)i != p.car && dist2d(G.cars[i].x, G.cars[i].z, q.x, q.z) < 14) {
                G.cars[i].active = false;
                for (Spot &o : spots)
                    if (o.car == (int)i) o.car = -1;
            }
    };
    clear();
    p.x = q.x;
    p.z = q.z;
    p.y = q.y;
    p.vx = p.vz = p.vy = 0;
    p.yaw = G.camYaw = std::atan2(w.dx, w.dz);
    if (p.car < 0 && s.name == "Airport, Terminals 1 and 2") {  // look at the building
        V3 d = airfield.at(40, 950) - q;
        p.yaw = G.camYaw = std::atan2(d.x, d.z);
    }
    if (p.car >= 0) {
        Car &c = G.cars[p.car];
        c.x = q.x;
        c.y = q.y;
        c.z = q.z;
        c.yaw = p.yaw;
        c.vx = c.vz = c.vy = c.spin = 0;
    }
    G.heat = G.capture = 0;
    float t = G.time;
    G.time = 0;  // fill the streets at once, also where the player looks
    for (int k = 0; k < 160; k++) populate();
    G.time = t;
    clear();
    notify(s.name);
}
int shifts = 0;
void keepNear() {
    if (!cityOn || std::max(std::fabs(G.pl.x), std::fabs(G.pl.z)) < 5500) return;
    float dx = -STEP * std::floor(G.pl.x / STEP + .5f), dz = -STEP * std::floor(G.pl.z / STEP + .5f);
    V3 d(dx, 0, dz);
    shifts++;
    cityShift(dx, dz);
    shiftWorld(dx, dz);
    shiftBatches(dx, dz);
    onlineShift(d);
    for (Ped &p : G.peds) p.spot = p.spot + d;
    for (GunShop &s : gunShops) {
        s.at = s.at + d;
        s.table = s.table + d;
    }
    for (Mission &m : MISSIONS)
        for (Step &s : m.steps) {
            s.x += dx;
            s.z += dz;
        }
    gigTo = gigTo + d;
    G.pl.ledge = G.pl.ledge + d;
    auto body = [&](Gait &g) {
        for (V3 &p : g.pt) p = p + d;
        for (V3 &p : g.was) p = p + d;
    };
    for (Car &c : G.cars) {
        c.x += dx;
        c.z += dz;
    }
    for (Ped &p : G.peds) {
        p.x += dx;
        p.z += dz;
        body(p.gait);
    }
    flyersShift(d);
    for (Particle &p : G.parts) p.p = p.p + d;
    for (Skid &s : G.skids)
        for (V3 *p : {&s.a, &s.b, &s.c, &s.d}) *p = *p + d;
    for (Bolt &b : G.bolts) {
        b.a = b.a + d;
        b.b = b.b + d;
    }
    G.pl.x += dx;
    G.pl.z += dz;
    body(G.pl.gait);
    G.goal.pos = G.goal.pos + d;
    gpsShift(d);
    G.eye = G.eye + d;
}
void startPlay() {
    G.mode = M_PLAY;
    G.modeTime = 0;
    notify("Follow the amber beacon to the depot door");
}
void updateGame(const Input &pressed, float dt) {
    Input in = pressed;
    onlineUse = pressed.use && G.mode == M_PLAY;
    G.hitMark -= dt;
    if (opOn() && !op.phase && G.mode == M_PLAY) {  // get ready
        in = Input();
        in.hand = true;
    }
    if (G.shop >= 0) {  // busy at the counter
        in = Input();
        in.use = pressed.use;
    }
    Player &me = G.pl;
    if (in.special && !prevIn.special && online())
        notify("No slow motion online: time is the same for everybody");
    else if (in.special && !prevIn.special && G.mode == M_PLAY) {
        if (!G.slowOn && me.special < .15f)
            notify("Slow motion is still filling up");
        else {
            G.slowOn = !G.slowOn;
            notify(G.slowOn ? "Slow motion" : "Slow motion off");
        }
    }
    if (G.mode != M_PLAY) G.slowOn = false;
    if (G.slowOn) {  // lasts 8 seconds, and fills again in 40, or twice as fast on a quick drive
        me.special -= dt / 8;
        if (me.special <= 0) G.slowOn = false, me.special = 0;
    } else
        me.special = std::min(1.f, me.special + dt / (me.car >= 0 && G.cars[me.car].speed() > 18 ? 20 : 40));
    float pace = G.mode != M_PLAY || online() ? 1 : G.wheel ? .12f : G.slowOn ? .35f : 1;
    G.pace += (pace - G.pace) * std::min(1.f, 12 * dt);
    if (std::fabs(G.pace - pace) < .01f) G.pace = pace;
    dt *= G.pace;
    G.time += dt;
    G.modeTime += dt;
    G.clock = std::fmod(G.clock + dt * 24 / 720, 24.f);
    G.shake = std::max(0.f, G.shake - dt);
    G.banner -= dt;
    G.sayTime -= dt;
    G.noteTime -= dt;
    gpsUpdate(dt);
    G.prompt.clear();
    if (rng.f() < dt / 150 && (!online() || hosting())) {  // the weather changes by itself every few minutes
        float r = rng.f();
        int next = r < .35f ? W_RAIN : r < .55f ? W_CLOUDY : r < .65f ? W_FOG : W_CLEAR;
        if (weather == W_AUTO) G.sky = G.sky == W_CLEAR ? next : W_CLEAR;
    }
    moveWeather(dt);
    static float acc = 0;
    acc += dt;
    if (acc > .12f) {
        acc = 0;
        populate();
    }
    for (size_t i = 0; i < G.cars.size(); i++)
        if (G.cars[i].active) think((int)i, dt);
    if (G.mode == M_PLAY)
        updatePlayer(in, dt);
    else if (G.pl.car >= 0) {
        G.cars[G.pl.car].throttle = 0;
        G.cars[G.pl.car].hand = true;
    }
    if (cityOn) flyersIdle(G.fly, dt);
    onlineMoves(dt);
    for (Car &c : G.cars) {
        if (!c.active) continue;
        float yaw = c.yaw;
        if (c.owner >= 0)
            followCar(c, dt);
        else {
            carPhysics(c, dt);
            if (dt > 0) c.turning += (wrapPi(c.yaw - yaw) / dt - c.turning) * std::min(1.f, 15 * dt);
        }
    }
    carPairs();
    throwRiders();
    updatePeds(dt);
    if (G.mode != M_PLAY && G.pl.gait.down) fallen(dt);
    if (G.pl.car >= 0) {
        const Car &c = G.cars[G.pl.car];
        G.pl.x = c.x;
        G.pl.y = c.y;
        G.pl.z = c.z;
    }
    if (G.mode == M_PLAY) {
        updateMission(dt);
        updateHeat(dt);
        returnFire(dt);
        if (G.pl.health <= 0) {
            G.mode = M_DOWN;
            if (opOn()) {
                if (G.pl.car >= 0) leaveCar();
                tellDown(G.pl.hitBy);
            }
            knockPlayer(G.pl.vx, G.pl.vz, .5f, opOn() ? 60 : 9);
            G.modeTime = 0;
        }
        if (G.pl.car >= 0 && !G.pl.rides) {
            Car &c = G.cars[G.pl.car];
            if (dist2d(c.x, c.z, GARAGE.x, GARAGE.z) < 8 && c.speed() < 2 && G.pl.cash >= 100 &&
                (c.health < 99 || G.heat > 0)) {
                G.pl.cash -= 100;
                c.health = 100;
                c.stall = 0;
                G.heat = 0;
                G.evade = 0;
                if (G.pl.car != G.missionCar && c.type != C_POLICE && c.type != C_TAXI) c.paint = PAINTS[rng.i(9)];
                soundPlay(S_CASH);
                notify("Resprayed and repaired, $100");
            }
        }
    }
    if (online() && (G.mode == M_DOWN || G.mode == M_CAUGHT)) {  // the mission goes on without me
        opUpdate(dt);
        opShow();
    }
    static bool told = false;
    if (G.mode == M_CAUGHT && opOn() && !told) tellDown(-1);
    told = G.mode == M_CAUGHT;
    if (G.mode == M_CAUGHT && G.modeTime > 3.2f && !opOn()) respawn(STATION, "You were caught");
    if (G.mode == M_DOWN && G.modeTime > 3.2f && !opOn()) respawn(CLINIC, "You were knocked out");
    for (int i : nearLamps()) {
        Prop &l = lamps[i];
        if (l.fall > 0 && l.fall < 1) l.fall = std::min(1.f, l.fall + dt * (.4f + l.fall * 4));
    }
    for (size_t i = 0; i < G.parts.size();) {
        Particle &p = G.parts[i];
        p.life -= dt;
        if (p.life <= 0) {
            p = G.parts.back();
            G.parts.pop_back();
            continue;
        }
        p.p = p.p + p.v * dt;
        p.size += p.grow * dt;
        if (p.add) p.v.y -= 9 * dt;
        i++;
    }
    for (size_t i = 0; i < G.bolts.size();) {
        G.bolts[i].t -= dt;
        if (G.bolts[i].t <= 0) {
            G.bolts[i] = G.bolts.back();
            G.bolts.pop_back();
        } else
            i++;
    }
    for (size_t i = 0; i < G.skids.size(); i++) G.skids[i].t -= dt;
    while (!G.skids.empty() && G.skids.front().t <= 0) G.skids.erase(G.skids.begin());
    prevIn = in;
    onlineSend(dt);
}
const char *streetName() {
    static const char *name = "";
    static float x, z;
    static int m = -1;
    if (!cityOn) return "";
    if (m != mapNow || dist2d(x, z, G.pl.x, G.pl.z) > 5) {
        m = mapNow;
        x = G.pl.x;
        z = G.pl.z;
        name = streetAt(x, z, G.pl.y);
    }
    return name;
}
static std::vector<V3> gridRoute(V3 a, V3 b) {
    std::vector<V3> r;
    auto entry = [](V3 p, V3 o, int &i, int &j) {
        float gx = std::floor(p.x / P + .5f), gz = std::floor(p.z / P + .5f);
        if (std::fabs(p.x - gx * P) < std::fabs(p.z - gz * P)) {
            i = (int)gx;
            j = (int)(o.z > p.z ? std::ceil(p.z / P) : std::floor(p.z / P));
        } else {
            j = (int)gz;
            i = (int)(o.x > p.x ? std::ceil(p.x / P) : std::floor(p.x / P));
        }
        i = (int)clampf((float)i, 0, N);
        j = (int)clampf((float)j, 0, N);
    };
    r.push_back(a);
    if (dist2d(a.x, a.z, b.x, b.z) > 45) {
        int i, j, k, l;
        entry(a, b, i, j);
        entry(b, a, k, l);
        r.push_back(V3(i * P, 0, j * P));
        if (i != k && j != l) r.push_back(V3(k * P, 0, j * P));
        r.push_back(V3(k * P, 0, l * P));
    }
    r.push_back(b);
    return r;
}
std::vector<V3> routeTo(V3 a, V3 b) {  // street route for the minimap
    if (cityOn) {
        static std::vector<V3> last;
        static V3 fa, fb;
        static int m = -1;
        if (m != mapNow || len(a - fa) > 4 || len(b - fb) > 4) {
            last = cityRoute(a, b);
            fa = a;
            fb = b;
            m = mapNow;
        }
        if (!last.empty()) last[0] = a;
        return last;
    }
    return gridRoute(a, b);
}
std::vector<V3> streetRoute(V3 a, V3 b) { return cityOn ? cityRoute(a, b) : gridRoute(a, b); }
V3 streetStep(V3 from, V3 to) {
    if (cityOn) return cityStep(from, to);
    std::vector<V3> r = gridRoute(from, to);
    for (size_t i = 1; i < r.size(); i++)
        if (dist2d(from.x, from.z, r[i].x, r[i].z) > 5) return r[i];
    return to;
}
// Puts the player somewhere else, on foot or in a new car.
void placePlayer(V3 at, float yaw, int type, float clear) {
    Player &p = G.pl;
    if (G.fly >= 0) {
        Flyer &f = flyers[G.fly];
        leavePlane();
        f.gone = .01f;
    }
    int old = p.rides ? -1 : p.car;
    if (p.car >= 0) leaveCar();
    if (old >= 0) removeCar(old);
    p.gait = Gait();
    p.climb = p.sneak = false;
    p.cover = 0;
    p.downFor = p.vx = p.vz = p.vy = p.reload = p.aim = 0;
    p.x = at.x, p.y = at.y, p.z = at.z;
    p.yaw = G.camYaw = yaw;
    G.camPitch = .16f;
    p.health = p.energy = 100;
    p.hurtAgo = 99;
    G.heat = G.capture = G.evade = 0;
    G.shop = -1;
    G.mode = M_PLAY;
    auto sweep = [&]() {
        for (size_t i = 0; i < G.cars.size(); i++)
            if (G.cars[i].active && G.cars[i].owner < 0 && !G.cars[i].keep && (int)i != p.car && dist2d(G.cars[i].x, G.cars[i].z, at.x, at.z) < clear) removeCar((int)i);
    };
    sweep();
    if (clear > 0 && hosting()) {  // one PC fills the streets
        float t = G.time;
        G.time = 0;
        for (int k = 0; k < 160; k++) populate();
        G.time = t;
        sweep();
    }
    if (type < 0) return;
    int k = spawnCar(type, at.x, at.z, yaw, AI_PLAYER);
    if (k < 0) return;
    G.cars[k].y = at.y;
    G.cars[k].occupied = true;
    p.car = k;
    p.rides = false;
}

// ---------- test bot: plays with the same controls as a person ----------
int botResets = 0;
Input botInput() {
    Input in;
    static Car nav;
    static int lastCar = -1;
    static float zapT = 0, use = 0, rev = 0, slow = 0;
    const float dt = 1 / 60.f;
    zapT -= dt;
    use -= dt;
    Player &p = G.pl;
    // the test driver is no good at getting out of alleys, so put it back on the street and count it
    static float still = 0, sx = 0, sz = 0;
    still += dt;
    if (dist2d(p.x, p.z, sx, sz) > 25) {
        still = 0;
        sx = p.x;
        sz = p.z;
    }
    if (cityOn && still > 40) {
        still = 0;
        botResets++;
        float at = 0;
        int e = nearRoad(p.x, p.z, 0, &at);
        if (e >= 0) {
            V3 q = wayPoint(e * 2, at, laneOffset(e * 2, 0));
            if (p.car >= 0) {
                Car &c = G.cars[p.car];
                c.x = q.x;
                c.z = q.z;
                c.y = cityHeight(q.x, q.z, 0);
                c.yaw = std::atan2(wayOf(e * 2).dx, wayOf(e * 2).dz);
                c.vx = c.vz = 0;
                lastCar = -1;
            }
            p.x = q.x;
            p.z = q.z;
        }
    }
    V3 t = G.goal.pos;
    if (G.goal.targetCar >= 0 && G.goal.targetCar != p.car)
        t = V3(G.cars[G.goal.targetCar].x, 0, G.cars[G.goal.targetCar].z);
    bool lose = G.heat > 0 && !opOn() && (G.step < 0 || G.goal.text.find("Lose") == 0) && p.cash >= 100;
    if (lose) t = GARAGE;
    float gd = dist2d(p.x, p.z, t.x, t.z);
    bool wantTake =
        G.goal.targetCar >= 0 && G.goal.targetCar == G.missionCar && G.mission == 1 && p.car != G.missionCar;
    if (p.car < 0) {
        lastCar = -1;
        int best = -1;
        float bd = 1e9f;
        if (wantTake && gd < 40)
            best = G.missionCar;
        else
            for (size_t i = 0; i < G.cars.size(); i++) {
                const Car &c = G.cars[i];
                if (c.active && c.health > 50 && c.ai != AI_VAN && c.speed() < 3 && c.type != C_POLICE) {
                    float d = dist2d(c.x, c.z, p.x, p.z) + (c.occupied ? 30 : 0) + (c.type == C_RICKSHAW || isBike(c.type) ? 200 : 0);
                    if (d < bd) {
                        bd = d;
                        best = (int)i;
                    }
                }
            }
        if (G.step < 0 && gd < 30) best = -1;
        float x = t.x, z = t.z;
        if (best >= 0) {
            x = G.cars[best].x;
            z = G.cars[best].z;
            if (dist2d(x, z, p.x, p.z) < 3 && use < 0) {
                in.enter = true;
                use = .3f;
            }
        }
        G.camYaw = std::atan2(x - p.x, z - p.z);
        if (sightBlocked(p.x, p.z, p.x + std::sin(G.camYaw) * 2, p.z + std::cos(G.camYaw) * 2)) G.camYaw += 1.3f;
        static float chk = 0, dodge = 0, cx = 0, cz = 0;
        static int sgn = 1;
        chk += dt;
        if (chk > 1.5f) {
            if (dist2d(cx, cz, p.x, p.z) < 2.5f) {
                dodge = 1.6f;
                sgn = -sgn;
            }
            cx = p.x;
            cz = p.z;
            chk = 0;
        }
        if (dodge > 0) {
            dodge -= dt;
            G.camYaw += sgn * 1.7f;
        }
        in.fwd = 1;
        in.jump = cityOn && std::fmod(still, 1.2f) < .1f && still > 2;
        in.sprint = true;
        return in;
    }
    Car &c = G.cars[p.car];
    if (wantTake && gd < 12) {
        in.hand = true;
        in.fwd = c.speed() > 1 ? -1.f : 0.f;
        if (c.speed() < 2 && use < 0) {
            in.enter = true;
            use = .3f;
        }
        return in;
    }
    if (lastCar != p.car) {
        nav = c;
        snapToRoad(nav);
        lastCar = p.car;
    }
    int ni = nav.ni, nj = nav.nj, d = nav.d, nd = nav.nd, ways = nav.ways, path[8];
    std::copy(nav.path, nav.path + 8, path);
    nav = c;
    std::copy(path, path + 8, nav.path);
    nav.ways = ways;
    nav.ni = ni;
    nav.nj = nj;
    nav.d = d;
    nav.nd = nd;
    if (G.step >= 0 && G.missionCar >= 0 && G.cars[G.missionCar].ai == AI_VAN && gd < 38 && zapT < 0) {
        G.camYaw = std::atan2(t.x - c.x, t.z - c.z);
        in.zap = true;
        zapT = 1.5f;
    }
    if (G.step < 0 && !lose && gd < 4.5f) {
        in.hand = true;
        in.fwd = c.fwdSpeed() > 1 ? -1.f : 0.f;
        return in;
    }
    if (rev > 0) {
        rev -= dt;
        in.fwd = -1;
        in.side = .8f;
        if (rev <= 0) snapToRoad(nav);
        return in;
    }
    if (gd < 34 && !sightBlocked(c.x, c.z, t.x, t.z)) {
        steerAt(nav, t.x, t.z, lose && gd < 7 ? 0 : clampf(gd * .7f, 4, 13));
        nav.nd = -2;
    } else {
        if (nav.nd == -2) snapToRoad(nav);
        if (cityOn && nav.ways > 0) {
            Way w = wayOf(nav.path[0]);
            float q = std::fabs((c.x - nodes[w.from].x) * w.dz - (c.z - nodes[w.from].z) * w.dx),
                  a = (c.x - nodes[w.from].x) * w.dx + (c.z - nodes[w.from].z) * w.dz;
            if (q > w.half + 5 || a < -15 || a > w.len + 15) snapToRoad(nav);
        }
        float al = cityOn ? 0 : std::fabs((nav.ni * P - c.x) * DX[nav.d] + (nav.nj * P - c.z) * DZ[nav.d]);
        V3 rel(c.x - nav.ni * P, 0, c.z - nav.nj * P);
        if (!cityOn) if (al > 100 || std::fabs(rel.x * DZ[nav.d] + rel.z * DX[nav.d]) > 20) snapToRoad(nav);
        followRoad(nav, &t, !cityOn ? 21 : nav.ways > 0 && wayOf(nav.path[0]).e->rank < 2 ? 8 : nav.ways > 0 && wayOf(nav.path[0]).e->rank > 5 ? 22 : 13, false);
        float ov, g = gapAhead(c, p.car, ov);
        overtake(nav, g, ov, dt);  // nav knows the street, the car keeps the result
        c.pass = nav.pass;
        c.passT = nav.passT;
        static float wait = 0, push = 0;
        push -= dt;
        if (cityOn && G.heat < 1 && push < 0) {  // brake for people and queues, and squeeze past after a while
            float v = c.fwdSpeed(), want = g < 2.4f ? 0 : std::max(0.f, ov) + (g - 2.4f) * .9f;
            if (g < 4 + v * 1.1f && v > want) nav.throttle = clampf((want - v) * .4f - .15f, -1, 0);
            if (g < 4 && v < .6f) {
                nav.throttle = 0;
                nav.hand = true;
                wait += dt;
                if (wait > 5) {
                    wait = 0;
                    push = 2.5f;
                }
            }
        } else if (G.heat < 1 && g < c.speed() * .9f && ov < c.fwdSpeed()) nav.steer = clampf(nav.steer + .35f, -1, 1);
    }
    in.fwd = nav.throttle;
    in.side = -nav.steer;
    in.hand = nav.hand;
    if (std::fabs(in.fwd) > .2f && c.speed() < 1) {
        slow += dt;
        if (slow > 1.2f) {
            slow = 0;
            rev = 1.2f;
        }
    } else
        slow = 0;
    return in;
}
void showCars() {
    G.cars.clear();
    G.peds.clear();
    V3 f = fwdOf(G.camYaw), r = rightOf(G.camYaw);
    for (int t = 0; t < C_TYPES; t++) {
        float a = 0, b = 10 + t * 14.f;  // far enough apart for a photo
        int k = spawnCar(t, G.pl.x + r.x * a + f.x * b, G.pl.z + r.z * a + f.z * b, G.camYaw + PI, AI_PARKED);
        if (t == C_WAGON) {
            G.cars[k].plate = "Dhaka Metro GA,|26-6327";
            G.cars[k].paint = V3(.64f, .67f, .71f);
        }
        G.cars[k].occupied = t == C_RICKSHAW || t == C_CNG || isBike(t);
    }
}
