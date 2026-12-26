#include "game.h"
#include "sound.h"
Game G;
Rng rng(20261);
static Input prevIn;
static const V3 PAINTS[] = {V3(.80f, .24f, .18f), V3(.16f, .36f, .52f), V3(.88f, .88f, .85f),
                            V3(.20f, .21f, .23f), V3(.55f, .58f, .60f), V3(.18f, .48f, .42f),
                            V3(.90f, .62f, .20f), V3(.46f, .22f, .32f), V3(.62f, .72f, .74f)};

// ---------- small effects ----------
static void puff(V3 p, V3 v, float life, float size, float grow, V3 c, bool add = false) {
    if (G.parts.size() < 500) {
        Particle q = {p, v, life, life, size, grow, c, add};
        G.parts.push_back(q);
    }
}
static void sparks(V3 p, int n) {
    for (int i = 0; i < n; i++)
        puff(p, V3(rng.range(-5, 5), rng.range(1, 5), rng.range(-5, 5)), rng.range(.2f, .5f), .09f, 0,
             V3(1, .75f, .35f), true);
}
static void sfxAt(Sfx s, float x, float z, float vol) {  // quieter with distance, panned by direction
    float dx = x - G.pl.x, dz = z - G.pl.z, d = std::sqrt(dx * dx + dz * dz);
    if (d > 90) return;
    V3 r = rightOf(G.camYaw);
    soundPlay(s, vol / (1 + d * .09f), d < 1 ? 0 : (dx * r.x + dz * r.z) / d * .7f);
}
static void say(const char *who, const char *text, float t = 6) {
    G.sayWho = who;
    G.sayText = text;
    G.sayTime = t;
}
static void notify(const std::string &t) {
    G.note = t;
    G.noteTime = 3.5f;
}
static void addHeat(float h) {
    G.heat = clampf(G.heat + h, 0, 5);
    G.evade = 0;
}
static Look randomLook() {
    static const V3 SK[] = {V3(.95f, .78f, .65f), V3(.80f, .60f, .45f), V3(.58f, .40f, .28f), V3(.38f, .26f, .19f),
                            V3(.88f, .69f, .52f)};
    static const V3 TP[] = {V3(.85f, .32f, .25f), V3(.24f, .45f, .62f), V3(.92f, .88f, .80f), V3(.35f, .55f, .38f),
                            V3(.93f, .70f, .28f), V3(.42f, .33f, .50f), V3(.28f, .30f, .33f), V3(.72f, .50f, .56f)};
    static const V3 LG[] = {V3(.22f, .27f, .38f), V3(.18f, .18f, .20f), V3(.58f, .50f, .38f), V3(.38f, .40f, .42f)};
    static const V3 HR[] = {V3(.12f, .09f, .08f), V3(.33f, .20f, .12f), V3(.72f, .55f, .30f), V3(.62f, .60f, .58f),
                            V3(.52f, .22f, .12f)};
    Look l = {SK[rng.i(5)], TP[rng.i(8)], LG[rng.i(4)], HR[rng.i(5)], false};
    return l;
}

// ---------- cars ----------
static int spawnCar(int type, float x, float z, float yaw, Ai ai) {
    size_t i = 0;
    while (i < G.cars.size() && G.cars[i].active) i++;
    if (i == G.cars.size()) {
        if (i >= 110) return -1;
        G.cars.push_back(Car());
    }
    Car c;
    c.active = true;
    c.type = type;
    c.x = x;
    c.z = z;
    c.yaw = yaw;
    c.ai = ai;
    c.driver = randomLook();
    c.occupied = ai == AI_TRAFFIC || ai == AI_PATROL || ai == AI_VAN;
    c.cruise = rng.range(10, 14);
    c.paint = type == C_TAXI ? V3(.95f, .56f, .14f) : type == C_POLICE ? V3(.13f, .28f, .34f) : PAINTS[rng.i(9)];
    G.cars[i] = c;
    return (int)i;
}
static bool roadClear(float x, float z, float r) {
    for (const Car &c : G.cars)
        if (c.active && dist2d(c.x, c.z, x, z) < r) return false;
    return true;
}

static void carPhysics(Car &c, float dt) {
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
    float gh = groundH(c.x, c.z);
    bool ground = c.y <= gh + .06f;
    c.brakeLight = false;
    float th = dead ? 0 : c.throttle;
    bool hand = c.hand || (dead && std::fabs(vf) < 4) || c.ai == AI_PARKED;
    if (ground) {
        if (th > 0)
            vf += (vf < -1 ? 20 : s.accel * std::max(0.f, 1 - vf / s.top)) * th * dt;
        else if (th < 0) {
            if (vf > .6f) {
                vf = std::max(0.f, vf + th * 21 * dt);
                c.brakeLight = true;
            } else if (!c.braking)
                vf = std::max(-9.f, vf + th * 7 * dt);
        }
        if (hand) {
            float b = 9 * dt;
            vf = vf > b ? vf - b : vf < -b ? vf + b : 0;
            c.brakeLight = true;
        }
        vf -= vf * (.05f + (th == 0 ? .28f : 0) + (dead ? .8f : 0)) * dt;
        c.steerNow += clampf(c.steer - c.steerNow, -4.5f * dt, 4.5f * dt);
        float lock = .60f / (1 + std::pow(std::fabs(vf) / 13, 1.5f));
        if (hand) lock *= 1.45f;
        float want = std::tan(c.steerNow * lock) * vf / (s.wheelZ * 2);
        c.yaw += want * dt;
        float wet = 1 - .3f * G.rain, grip = hand && std::fabs(vf) > 3 ? 1.5f : s.grip * wet;
        float before = std::fabs(vl);
        vl *= std::exp(-grip * dt);
        if (std::fabs(vf) > 4) vf += (vf > 0 ? 1 : -1) * (before - std::fabs(vl)) * .35f;
        if (before > 3.6f && c.y < .1f && dist2d(c.x, c.z, G.pl.x, G.pl.z) < 90) {  // tyre marks and smoke
            for (int k = -1; k <= 1; k += 2) {
                V3 p = V3(c.x, 0, c.z) - f * s.wheelZ + r * (k * s.halfW * .85f), q = p + V3(c.vx, 0, c.vz) * dt * 1.2f;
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
    c.spin *= std::exp(-3.2f * dt);
    c.wheel = std::fmod(c.wheel + vf / s.wheelR * dt, 2 * PI);
    float ox = c.x, oz = c.z;
    c.x += c.vx * dt;
    c.z += c.vz * dt;
    float ng = groundH(c.x, c.z);
    if (ng > c.y + .9f) {
        c.x = ox;
        c.z = oz;
        c.vx *= -.3f;
        c.vz *= -.3f;
        ng = groundH(c.x, c.z);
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
        c.vy = ng > .02f && rise > 0 ? std::min(rise, 12.f) : 0;
    }
    float hf = groundH(c.x + f.x * s.wheelZ, c.z + f.z * s.wheelZ),
          hb = groundH(c.x - f.x * s.wheelZ, c.z - f.z * s.wheelZ);
    float want =
        c.y > ng + .1f
            ? -std::atan2(c.vy, std::max(6.f, std::fabs(vf))) * .7f
            : -std::atan2(hf - hb, s.wheelZ * 2) -
                  clampf((th > 0 ? th : 0) * .018f - (c.brakeLight ? .025f : 0) * (std::fabs(vf) > 2), -.05f, .05f);
    c.pitch += (want - c.pitch) * std::min(1.f, 9 * dt);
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
        c.vx *= .97f;
        c.vz *= .97f;
        c.spin += clampf((f.x * n.z - f.z * n.x) * e * vn * .07f, -2, 2);
        if (vn < -5) {
            sfxAt(S_CRASH, c.x, c.z, -vn * .07f);
            c.health -= (-vn - 5) * (c.ai == AI_PLAYER ? 1.f : 1.5f);
            sparks(V3(px - n.x, c.y + .6f, pz - n.z), 8);
            if (c.ai == AI_PLAYER) G.shake = std::min(.8f, -vn * .035f);
        }
    }
    if (c.health < 40 && rng.f() < dt * (c.health <= 0 ? 16 : 7))
        puff(V3(c.x + f.x * s.halfL * .7f, c.y + 1, c.z + f.z * s.halfL * .7f),
             V3(rng.range(-.4f, .4f), 2, rng.range(-.4f, .4f)), 1.8f, .4f, 1.4f,
             c.health <= 0 ? V3(.12f, .12f, .12f) : V3(.55f, .55f, .56f));
    for (Prop &l : lamps)
        if (l.fall == 0 && std::fabs(l.x - c.x) < 3 && std::fabs(l.z - c.z) < 3 && c.speed() > 5) {
            float dx = l.x - c.x, dz = l.z - c.z;
            if (std::fabs(dx * f.x + dz * f.z) < s.halfL + .2f && std::fabs(dx * r.x + dz * r.z) < s.halfW + .15f) {
                l.fall = .01f;
                l.fallYaw = std::atan2(c.vx, c.vz);
                c.vx *= .85f;
                c.vz *= .85f;
                c.health -= 3;
                sparks(V3(l.x, 1, l.z), 10);
                if (c.ai == AI_PLAYER) {
                    addHeat(.15f);
                    G.shake = .25f;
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
            if (!b.active || std::fabs(a.x - b.x) > 6 || std::fabs(a.z - b.z) > 6 || std::fabs(a.y - b.y) > 1.6f)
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
                    if (rv < -4) {
                        sfxAt(S_CRASH, a.x, a.z, -rv * .08f);
                        float dm = (-rv - 4) * 1.5f;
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
static void snapToRoad(Car &c) {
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
static void steerAt(Car &c, float x, float z, float speed) {
    float a = wrapPi(std::atan2(x - c.x, z - c.z) - c.yaw), vf = c.fwdSpeed();
    c.steer = clampf(a * 2.4f, -1, 1);
    if (std::fabs(a) > .7f) speed = std::min(speed, 8.f);
    float e = speed - vf;
    c.hand = false;
    c.throttle = e > 0 ? clampf(e * .5f, 0, 1) : (e < -1.2f ? clampf(e * .25f, -1, 0) : 0);
    if (speed < .3f && vf < 1) c.throttle = 0, c.hand = true;
}
static void followRoad(Car &c, const V3 *target, float cruise, bool lawful) {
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
static bool unstick(Car &c, float dt) {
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
static float gapAhead(const Car &c, int self, float &other) {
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
            if (facing < -.5f && std::fabs((o.x - c.x) * r.x + (o.z - c.z) * r.z) > 1.6f) continue;
            if (o.occupied && o.ai != AI_PLAYER && self < (int)i && facing < .6f && ba > 0 && bb < 2.2f) continue;
            test(o.x, o.z, side ? 1.f : 2.3f, side ? 1.9f : .85f, o.vx, o.vz);
        }
    for (const Ped &p : G.peds)
        if (p.active) test(p.x, p.z, .4f, .5f, 0, 0);
    if (G.pl.car < 0) test(G.pl.x, G.pl.z, .4f, .6f, 0, 0);
    return best;
}
static void think(int i, float dt) {
    Car &c = G.cars[i];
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
    float pd = dist2d(c.x, c.z, G.pl.x, G.pl.z);
    if (c.ai == AI_PATROL && G.heat > 0) {
        if (unstick(c, dt)) return;
        float pvx = 0, pvz = 0;
        if (G.pl.car >= 0) {
            pvx = G.cars[G.pl.car].vx;
            pvz = G.cars[G.pl.car].vz;
        }
        bool sight = pd < 60 && !sightBlocked(c.x, c.z, G.pl.x, G.pl.z);
        float top = 17 + G.heat * 2.2f;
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
    followRoad(c, 0, c.ai == AI_VAN ? 15 : c.cruise, c.ai != AI_VAN);
    float ov, g = gapAhead(c, i, ov), v = c.fwdSpeed();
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
static void pedNext(Ped &p) {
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
static void knock(Ped &p, float vx, float vz, float up) {
    if (p.state != PED_DOWN) sfxAt(S_THUD, p.x, p.z, .9f);
    if (p.state == PED_DOWN && p.fall > .5f) return;
    p.state = PED_DOWN;
    p.timer = 5;
    p.vx = vx;
    p.vz = vz;
    p.vy = up;
    p.y = std::max(p.y, .05f);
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
        if (dist2d(p.x, p.z, pl.x, pl.z) > 165) {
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
            V3 t = corner(p.nbx, p.nbz, p.nc);
            float a = std::atan2(t.x - p.x, t.z - p.z);
            p.yaw += wrapPi(a - p.yaw) * std::min(1.f, 6 * dt);
            sp = p.pace;
            if (dist2d(p.x, p.z, t.x, t.z) < .8f) pedNext(p);
        } else if (p.state == PED_FLEE) {
            sp = 4.6f;
            p.timer -= dt;
            if (p.timer <= 0) {
                p.state = PED_WALK;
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
        } else {
            p.x += p.vx * dt;
            p.z += p.vz * dt;
            p.vy -= 14 * dt;
            p.y += p.vy * dt;
            if (p.y <= 0) {
                p.y = 0;
                p.vy = p.vy < -3 ? -p.vy * .3f : 0;
                p.vx *= std::exp(-5 * dt);
                p.vz *= std::exp(-5 * dt);
            }
            p.fall = std::min(1.f, p.fall + dt * 4);
            p.timer -= dt;
            pushOut(p.x, p.z, .4f, 1, 0);
            if (p.timer <= 0) {
                p.state = PED_FLEE;
                p.timer = 7;
                p.yaw = std::atan2(p.x - pl.x, p.z - pl.z);
            }
        }
        if (p.state != PED_DOWN) {
            p.fall = std::max(0.f, p.fall - dt * 1.6f);
            if (p.fall > .1f) sp = 0;
            V3 f = fwdOf(p.yaw);
            p.x += f.x * sp * dt;
            p.z += f.z * sp * dt;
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
                if (p.y < 1.2f && c.y < 1.5f && std::fabs(a) < SPEC[c.type].halfL + .3f &&
                    std::fabs(b) < SPEC[c.type].halfW + .3f) {
                    if (v > 3 && p.state != PED_DOWN) {
                        knock(p, c.vx * .8f + r.x * b * 2, c.vz * .8f + r.z * b * 2, 2 + v * .14f);
                        c.vx *= .94f;
                        c.vz *= .94f;
                        if (c.ai == AI_PLAYER) {
                            addHeat(.6f);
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
static void populate() {
    const Player &pl = G.pl;
    int traffic = 0, patrol = 0, walkers = 0;
    for (size_t i = 0; i < G.cars.size(); i++) {
        Car &c = G.cars[i];
        if (!c.active) continue;
        float d = dist2d(c.x, c.z, pl.x, pl.z);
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
    bool cop = patrol < want;
    if (traffic < 24 || cop)
        for (int t = 0; t < 8; t++) {
            int i = rng.i(N + 1), j = rng.i(N + 1), d = rng.i(4);
            if (!nodeOk(i - DX[d], j - DZ[d])) continue;
            float back = rng.range(22, 60);
            V3 r = rightOf(d * PI / 2);
            float x = i * P - DX[d] * back + r.x * LANE, z = j * P - DZ[d] * back + r.z * LANE,
                  dd = dist2d(x, z, pl.x, pl.z);
            if (dd < (cop ? 90 : 60) || dd > 200 || !roadClear(x, z, 11) || (dd < 150 && G.time > 1 && onScreen(x, z)))
                continue;
            static const int T[] = {0, 0, 1, 1, 1, 2, 3, 3, 4, 5, 5};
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
    if (walkers < 46)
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
    const char *text, *who, *line;
    float time;
    float heat;
};  // time > 0 starts a clock, -1 keeps it running, 0 clears it
struct Mission {
    const char *name;
    int pay;
    std::vector<Step> steps;
};
static std::vector<Mission> MISSIONS;
static void writeMissions() {
    MISSIONS.clear();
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
        {S_TAKE, 73.2f, 120, "Take the orange Kestrel GT", "Odessa",
         "A client locked himself out of his own car. That's his story, and he pays well.", 0, 0},
        {S_LOSE, GARAGE.x, GARAGE.z, "Lose the patrol", "Juno", "Odessa, the owner's story has a siren in it.", 0, 2},
        {S_BRING, 566.8f, 600, "Bring the Kestrel to the docks", "Odessa",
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
static void banner(const std::string &t, const std::string &s, bool good) {
    G.bannerTitle = t;
    G.bannerSub = s;
    G.banner = 4.5f;
    G.bannerGood = good;
}
static void save() {
    FILE *f = std::fopen("portcalder.sav", "w");
    if (f) {
        std::fprintf(f, "%d %d\n", G.mission, G.pl.cash);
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
static void depotGoal() {
    G.goal.on = true;
    G.goal.pos = DEPOT;
    G.goal.targetCar = -1;
    G.goal.text = G.mission < missionCount() ? "Visit Lantern Couriers for the next job"
                                             : "Visit Lantern Couriers for a courier run";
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
        G.heat = std::max(G.heat, s.heat);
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
        int k = spawnCar(C_VAN, 4 * P - LANE * 0 + 40, 4 * P + 2 * P + LANE, PI / 2, AI_VAN);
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
    float px = G.pl.x, pz = G.pl.z, v = G.pl.car >= 0 ? G.cars[G.pl.car].speed() : 0;
    if (G.step < 0) {
        depotGoal();
        if (G.heat > 0) {
            if (dist2d(px, pz, DEPOT.x, DEPOT.z) < 5) G.prompt = "Lose the patrol before taking a job";
            return;
        }
        if (dist2d(px, pz, DEPOT.x, DEPOT.z) < 5 && v < 3 && G.banner <= 0) {
            if (G.mission < missionCount()) {
                banner(MISSIONS[G.mission].name, "New job from Lantern Couriers", true);
                G.banner = 3;
                gig = false;
                G.step = 0;
                enterStep();
            } else {
                gig = true;
                float d;
                do {
                    int i = rng.i(N + 1), j = rng.i(N);
                    gigTo = V3(i * P + (i ? -LANE : LANE), 0, j * P + 40);
                    d = std::fabs(gigTo.x - px) + std::fabs(gigTo.z - pz);
                } while (d < 200);
                G.missionTimer = 18 + d / 11;
                G.gigPay = (int)(d * .6f) / 10 * 10;
                G.step = 0;
                G.goal.targetCar = -1;
                enterStep();
                say("Odessa", "Hot parcel, cold clock. Off you go.");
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
        failMission("The Kestrel was wrecked");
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
                G.goal.text = "Get back in the Kestrel";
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
            G.goal.text = mc->stall > 0 || mc->health <= 0 ? "Pull up beside the stalled van" : s.text;
            if ((mc->stall > 0 || mc->health <= 0) && dist2d(px, pz, mc->x, mc->z) < 8) nextStep();
            break;
        case S_END:
            break;
    }
}

// ---------- player ----------
static void leaveCar() {
    soundPlay(S_DOOR);
    Player &p = G.pl;
    if (p.car < 0) return;
    Car &c = G.cars[p.car];
    V3 r = rightOf(c.yaw);
    for (int k = 0; k < 4; k++) {
        float side = k % 2 ? 1.f : -1.f, off = SPEC[c.type].halfW + .7f;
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
    c.ai = AI_PARKED;
    c.occupied = false;
    c.throttle = 0;
    c.steer = 0;
    p.car = -1;
}
static void takeCar(int i) {
    soundPlay(S_DOOR);
    Car &c = G.cars[i];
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
    G.pl.car = i;
    notify(SPEC[c.type].name);
}
static int nearestCar(float r) {
    int b = -1;
    float bd = r;
    for (size_t i = 0; i < G.cars.size(); i++) {
        const Car &c = G.cars[i];
        if (!c.active || c.health <= 0 || std::fabs(c.y - G.pl.y) > 2 || c.speed() > 9) continue;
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
static void hurt(float h) {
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
        if (!c.active || (int)i == p.car || c.health <= 0) continue;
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
        c.stall = c.ai == AI_VAN ? 9.f : 6.f;
        if (c.ai == AI_PATROL)
            addHeat(.6f);
        else if (c.occupied && c.ai != AI_VAN)
            addHeat(.4f);
    } else if (hp >= 0) {
        Ped &c = G.peds[hp];
        e = V3(c.x, 1.1f, c.z);
        knock(c, dir.x * 2, dir.z * 2, 1);
        addHeat(.5f);
    } else
        for (float t = 1; t < bt; t += 1)
            if (insideBuilding(o.x + dir.x * t, o.y, o.z + dir.z * t)) {
                e = o + dir * t;
                break;
            }
    Bolt b = {o, e, .22f};
    G.bolts.push_back(b);
    for (int i = 0; i < 10; i++)
        puff(e, V3(rng.range(-3, 3), rng.range(-1, 4), rng.range(-3, 3)), .3f, .12f, .1f, V3(.4f, .95f, 1), true);
    scare(p.x, p.z, 22);
}
static void respawn(V3 at, const char *why) {
    Player &p = G.pl;
    if (p.car >= 0) leaveCar();
    failMission(why);
    p.x = at.x;
    p.z = at.z + (at.z < 200 ? -3.6f : 3.6f);
    p.y = 0;
    p.vy = 0;
    p.health = 100;
    p.energy = 100;
    p.car = -1;
    G.heat = 0;
    G.capture = 0;
    G.camYaw = p.yaw = at.z < 200 ? 0 : PI;
    int fee = std::min(p.cash, 100);
    p.cash -= fee;
    char b[64];
    std::snprintf(b, sizeof b, "Fees: $%d", fee);
    notify(b);
    for (Car &c : G.cars)
        if (c.active && (c.ai == AI_PATROL || dist2d(c.x, c.z, p.x, p.z) < 5) && !c.keep) c.active = false;
    G.mode = M_PLAY;
}
static void updatePlayer(const Input &in, float dt) {
    Player &p = G.pl;
    p.energy = std::min(100.f, p.energy + 14 * dt);
    p.hurtAgo += dt;
    if (p.hurtAgo > 6) p.health = std::min(100.f, p.health + 6 * dt);
    p.aim = std::max(0.f, p.aim - dt);
    bool use = in.use && !prevIn.use;
    if (in.zap && !prevIn.zap) zap();
    if (p.car >= 0) {
        Car &c = G.cars[p.car];
        c.throttle = in.fwd;
        c.steer = -in.side;
        c.hand = in.hand;
        c.braking = false;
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
        if (c.health <= 0) {
            for (int i = 0; i < 16; i++)
                puff(V3(c.x, 1, c.z), V3(rng.range(-3, 3), rng.range(1, 5), rng.range(-3, 3)), 1.3f, .8f, 2.5f,
                     i % 2 ? V3(1, .55f, .2f) : V3(.15f, .15f, .15f), i % 2);
            leaveCar();
            hurt(25);
            notify("That car is finished");
            return;
        }
        if (dist2d(c.x, c.z, GARAGE.x, GARAGE.z) < 8) {
            if (c.health < 99 || G.heat > 0) {
                G.prompt = p.cash >= 100 ? "Stop here to respray and repair for $100" : "A respray costs $100";
            }
        }
        if (isWater(c.x, c.z)) {
            for (int i = 0; i < 20; i++)
                puff(V3(c.x, .3f, c.z), V3(rng.range(-3, 3), rng.range(3, 7), rng.range(-3, 3)), 1, .5f, 1.5f,
                     V3(.85f, .95f, 1));
            if (G.missionCar == p.car && G.mission == 1 && G.step >= 0) failMission("The Kestrel went for a swim");
            c.active = false;
            for (Spot &s : spots)
                if (s.car == p.car) s.car = -1;
            p.car = -1;
            float a = std::atan2(CITY / 2 - p.x, CITY / 2 - p.z);
            for (int i = 0; i < 40 && isWater(p.x, p.z); i++) {
                p.x += std::sin(a) * 2;
                p.z += std::cos(a) * 2;
            }
            p.x += std::sin(a) * 6;
            p.z += std::cos(a) * 6;
            hurt(20);
            soundPlay(S_SPLASH);
            notify("The sea keeps the car");
        }
        return;
    }
    V3 f = fwdOf(G.camYaw), r = rightOf(G.camYaw), mv = f * in.fwd + r * in.side;
    float m = len(mv), sp = 0;
    if (m > .1f) {
        mv = mv * (1 / m);
        float a = std::atan2(mv.x, mv.z);
        if (p.aim < .9f) p.yaw += wrapPi(a - p.yaw) * std::min(1.f, 12 * dt);
        sp = in.sprint ? 7.2f : 3.4f;
        p.x += mv.x * sp * dt;
        p.z += mv.z * sp * dt;
    }
    float gh = groundH(p.x, p.z);
    if (gh > p.y + .7f) {
        p.x -= mv.x * sp * dt;
        p.z -= mv.z * sp * dt;
        gh = groundH(p.x, p.z);
    }
    if (in.jump && !prevIn.jump && p.y <= gh + .05f) p.vy = 5.2f;
    p.vy -= 14 * dt;
    p.y += p.vy * dt;
    if (p.y <= gh) {
        p.y = gh;
        p.vy = 0;
    }
    p.stride += (clampf(sp / 5.2f + (sp > 0 ? .15f : 0), 0, 1.35f) - p.stride) * std::min(1.f, 10 * dt);
    float before = std::sin(p.phase);
    p.phase = std::fmod(p.phase + (sp > 0 ? 4.2f + sp * 1.25f : 0) * dt, 2 * PI);
    if (sp > 0 && p.y <= gh + .05f && before * std::sin(p.phase) < 0) soundPlay(S_STEP, in.sprint ? .55f : .32f);
    pushOut(p.x, p.z, .38f, p.y + .3f, 0);
    if (isWater(p.x, p.z)) {
        p.x -= mv.x * sp * dt * 1.05f;
        p.z -= mv.z * sp * dt * 1.05f;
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
    int k = nearestCar(2.6f);
    if (k >= 0) {
        if (G.prompt.empty()) G.prompt = std::string("E   take the ") + SPEC[G.cars[k].type].name;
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
        if (c.active && c.ai == AI_PATROL && c.health > 0) {
            float d = dist2d(c.x, c.z, G.pl.x, G.pl.z);
            if (c.stall <= 0) nearest = std::min(nearest, d + c.speed() * .5f);
            if (d < 75 && !sightBlocked(c.x, c.z, G.pl.x, G.pl.z)) G.seen = true;
        }
    if (G.seen)
        G.evade = 0;
    else {
        G.evade += dt;
        if (G.evade > 7 + G.heat * 1.5f) {
            G.heat = 0;
            G.evade = 0;
            notify("You lost them");
        }
    }
    float v = G.pl.car >= 0 ? G.cars[G.pl.car].speed() : 0;
    if (nearest < 7 && v < 2)
        G.capture += dt / (G.pl.car >= 0 ? 4.f : 3.f);
    else
        G.capture = std::max(0.f, G.capture - dt);
    if (G.capture >= 1) {
        G.mode = M_CAUGHT;
        G.modeTime = 0;
    }
}

// ---------- main update ----------
void newGame() {
    writeMissions();
    G = Game();
    prevIn = Input();
    G.pl.look = {V3(.72f, .50f, .36f), V3(.10f, .50f, .54f), V3(.20f, .21f, .27f), V3(.14f, .09f, .10f), true};
    for (Spot &s : spots) s.car = -1;
    for (Prop &l : lamps) l.fall = 0;
    FILE *f = std::fopen("portcalder.sav", "r");
    if (f) {
        int m, c;
        if (std::fscanf(f, "%d %d", &m, &c) == 2) {
            G.mission = (int)clampf((float)m, 0, 5);
            G.pl.cash = std::max(0, c);
        }
        std::fclose(f);
    }
    for (int i = 0; i < 90; i++) populate();
    depotGoal();
}
void startPlay() {
    G.mode = M_PLAY;
    G.modeTime = 0;
    notify("Follow the amber beacon to the depot door");
}
void updateGame(const Input &in, float dt) {
    G.time += dt;
    G.modeTime += dt;
    G.clock = std::fmod(G.clock + dt * 24 / 720, 24.f);
    G.shake = std::max(0.f, G.shake - dt);
    G.banner -= dt;
    G.sayTime -= dt;
    G.noteTime -= dt;
    G.prompt.clear();
    if (rng.f() < dt / 150) G.rainGoal = G.rainGoal > 0 ? 0 : (rng.f() < .5f ? 1.f : 0);
    G.rain += clampf(G.rainGoal - G.rain, -.12f * dt, .12f * dt);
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
    for (Car &c : G.cars)
        if (c.active) carPhysics(c, dt);
    carPairs();
    updatePeds(dt);
    if (G.pl.car >= 0) {
        const Car &c = G.cars[G.pl.car];
        G.pl.x = c.x;
        G.pl.y = c.y;
        G.pl.z = c.z;
    }
    if (G.mode == M_PLAY) {
        updateMission(dt);
        updateHeat(dt);
        if (G.pl.health <= 0) {
            G.mode = M_DOWN;
            G.modeTime = 0;
        }
        if (G.pl.car >= 0) {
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
    if (G.mode == M_CAUGHT && G.modeTime > 3.2f) respawn(STATION, "You were caught");
    if (G.mode == M_DOWN && G.modeTime > 3.2f) respawn(CLINIC, "You were knocked out");
    for (Prop &l : lamps)
        if (l.fall > 0 && l.fall < 1) l.fall = std::min(1.f, l.fall + dt * (.4f + l.fall * 4));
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
}
std::vector<V3> routeTo(V3 a, V3 b) {  // street route for the minimap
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

// ---------- test bot: plays with the same controls as a person ----------
Input botInput() {
    Input in;
    static Car nav;
    static int lastCar = -1;
    static float zapT = 0, use = 0, rev = 0, slow = 0;
    const float dt = 1 / 60.f;
    zapT -= dt;
    use -= dt;
    Player &p = G.pl;
    V3 t = G.goal.pos;
    if (G.goal.targetCar >= 0 && G.goal.targetCar != p.car)
        t = V3(G.cars[G.goal.targetCar].x, 0, G.cars[G.goal.targetCar].z);
    bool lose = G.heat > 0 && (G.step < 0 || G.goal.text.find("Lose") == 0) && p.cash >= 100;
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
                    float d = dist2d(c.x, c.z, p.x, p.z) + (c.occupied ? 30 : 0);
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
                in.use = true;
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
        in.sprint = true;
        return in;
    }
    Car &c = G.cars[p.car];
    if (wantTake && gd < 12) {
        in.hand = true;
        in.fwd = c.speed() > 1 ? -1.f : 0.f;
        if (c.speed() < 2 && use < 0) {
            in.use = true;
            use = .3f;
        }
        return in;
    }
    if (lastCar != p.car) {
        nav = c;
        snapToRoad(nav);
        lastCar = p.car;
    }
    int ni = nav.ni, nj = nav.nj, d = nav.d, nd = nav.nd;
    nav = c;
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
        float al = std::fabs((nav.ni * P - c.x) * DX[nav.d] + (nav.nj * P - c.z) * DZ[nav.d]);
        V3 rel(c.x - nav.ni * P, 0, c.z - nav.nj * P);
        if (al > 100 || std::fabs(rel.x * DZ[nav.d] + rel.z * DX[nav.d]) > 20) snapToRoad(nav);
        followRoad(nav, &t, 21, false);
        float ov, g = gapAhead(c, p.car, ov);
        if (G.heat < 1 && g < c.speed() * .9f && ov < c.fwdSpeed()) nav.steer = clampf(nav.steer + .35f, -1, 1);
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
