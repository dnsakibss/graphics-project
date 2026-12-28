#include "flight.h"
#include "city.h"
#include "world.h"

std::vector<Flyer> flyers;
Guide guide;
static const float G0 = 9.81f, TOP = 185, CEILING = 1500;

static void home(Flyer &f) {
    V3 d = airfield.v * -1;
    f.p = airfield.at(f.homeU, f.homeV);
    f.yaw = std::atan2(d.x, d.z);
    f.pitch = f.roll = f.speed = f.vy = f.throttle = f.thrust = f.steer = f.pull = f.gone = f.reverse = 0;
    f.gear = 1;
    f.gearSet = 0;
    f.flaps = .35f;
    f.air = false;
}
void flyersBuild() {
    flyers.clear();
    guide.on = false;
    if (!airfield.on) return;
    static const float PLACE[2][4] = {{P_788, 0, 1350, 828}, {P_77W, 0, 1245, 836}};
    for (const float *q : PLACE) {
        Flyer f = Flyer();
        f.kind = (int)q[0];
        f.livery = (int)q[1];
        f.homeU = q[2];
        f.homeV = q[3];
        home(f);
        flyers.push_back(f);
    }
}
void flyersShift(V3 d) {
    for (Flyer &f : flyers) f.p = f.p + d;
}
void flyersIdle(int but, float dt) {
    for (size_t i = 0; i < flyers.size(); i++) {
        Flyer &f = flyers[i];
        if ((int)i == but) continue;
        if (f.gone > 0) {
            f.gone -= dt;
            if (f.gone <= 0) home(f);
            continue;
        }
        f.throttle = 0;
        f.thrust -= f.thrust * std::min(1.f, .5f * dt);
        f.fan = std::fmod(f.fan + f.thrust * 30 * dt, 2 * PI);
        f.reverse = 0;
        f.speed -= clampf(f.speed, -3 * dt, 3 * dt);
    }
}
V3 flyerTurn(const Flyer &f, V3 v) {  // roll, pitch, yaw
    float s = std::sin(f.roll), c = std::cos(f.roll);
    v = V3(v.x * c - v.y * s, v.x * s + v.y * c, v.z);
    s = std::sin(-f.pitch), c = std::cos(f.pitch);
    v = V3(v.x, v.y * c - v.z * s, v.y * s + v.z * c);
    s = std::sin(f.yaw), c = std::cos(f.yaw);
    return V3(v.x * c + v.z * s, v.y, v.z * c - v.x * s);
}
V3 flyerPoint(const Flyer &f, V3 p) { return f.p + flyerTurn(f, p + V3(0, 0, PLANE_SPECS[f.kind].mainGear)); }
void placeFlyer(const Flyer &f) {
    glTranslatef(f.p.x, f.p.y, f.p.z);
    glRotatef(deg(f.yaw), 0, 1, 0);
    glRotatef(-deg(f.pitch), 1, 0, 0);
    glRotatef(deg(f.roll), 0, 0, 1);
    glTranslatef(0, 0, PLANE_SPECS[f.kind].mainGear);
}
const char *gearKey(Flyer &f) {
    if (!f.air) return "The landing gear stays down on the ground";
    bool down = f.gearSet ? f.gearSet > 0 : f.gearSpeed ? f.gearSpeed > 0 : f.gear > .5f;
    f.gearSet = down ? -1 : 1;
    return down ? "Landing gear up" : "Landing gear down";
}
float liftOff(const Flyer &f) { return f.kind == P_77W ? 80 : 74; }
int flyerNear(float x, float z, float r) {
    int best = -1;
    for (size_t i = 0; i < flyers.size(); i++) {
        const Flyer &f = flyers[i];
        const PlaneSpec &p = PLANE_SPECS[f.kind];
        if (f.gone > 0) continue;
        V3 d = fwdOf(f.yaw), nose = f.p + d * p.mainGear;
        float a = clampf((nose.x - x) * d.x + (nose.z - z) * d.z, 0, p.length);
        float far = dist2d(nose.x - d.x * a, nose.z - d.z * a, x, z);
        if (far < r) r = far, best = (int)i;
    }
    return best;
}
static bool touches(const Flyer &f) {  // walls, roofs and towers against the nose, the wings, the body and the tail
    const PlaneSpec &p = PLANE_SPECS[f.kind];
    float w = p.span / 2 - 1, back = -p.wing - w * std::tan(p.sweep * PI / 180) - 2, mid = p.belly + p.bodyH / 2;
    const V3 AT[] = {V3(0, p.belly + p.bodyH * .4f, -1), V3(0, mid, -p.length * .35f), V3(0, mid, -p.length * .7f), V3(0, p.height - 1, 3 - p.length), V3(w, p.wingY + p.rise, back), V3(-w, p.wingY + p.rise, back),
                     V3(w * .5f, p.wingY + 1, (back - p.wing) / 2), V3(-w * .5f, p.wingY + 1, (back - p.wing) / 2)};
    for (const V3 &a : AT) {
        V3 q = flyerPoint(f, a);
        if (q.y < 60 && insideBuilding(q.x, q.y, q.z)) return true;
    }
    return false;
}
int flightStep(Flyer &f, float power, float side, float pull, bool brake, float dt, float &hit) {
    const PlaneSpec &p = PLANE_SPECS[f.kind];
    int event = F_NOTHING;
    float unit = liftOff(f) * 1.03f, v = f.speed;
    // near the edge of the map the plane turns back by itself
    float rim = std::min(std::min(f.p.x - mapX0, mapX1 - f.p.x), std::min(f.p.z - mapZ0, mapZ1 - f.p.z));
    if (f.air && rim < 600) {
        float by = wrapPi(std::atan2((mapX0 + mapX1) / 2 - f.p.x, (mapZ0 + mapZ1) / 2 - f.p.z) - f.yaw);
        if (std::fabs(by) > .5f) side = by > 0 ? -1.f : 1.f;
    }
    f.throttle = clampf(f.throttle + power * .45f * dt, 0, 1);
    // S on the ground: the engines push backwards, first to brake and then to back up at a walking pace
    bool down = !f.air && power < 0 && f.throttle <= .02f, back = down && !brake && v < .4f;
    f.reverse += clampf((down ? 1.f : 0.f) - f.reverse, -1.5f * dt, 1.5f * dt);
    f.thrust += ((down ? back ? .30f : v > 15 ? .60f : .15f : f.throttle) - f.thrust) * std::min(1.f, .9f * dt);  // big fans take their time
    f.fan = std::fmod(f.fan + (.8f + f.thrust * 30) * dt, 2 * PI);
    f.steer += clampf(side - f.steer, -3 * dt, 3 * dt);
    f.pull += clampf(pull - f.pull, -3 * dt, 3 * dt);
    float ground = cityHeight(f.p.x, f.p.z, f.p.y), high = f.p.y - ground;
    float gearTo = high > 45 && f.vy > 0 ? 0 : high < 260 && v < 125 && f.vy < 1 ? 1 : f.gear;
    if (!f.air) f.gearSet = 0, gearTo = 1;
    if (f.gearSet) gearTo = f.gearSet > 0 ? 1.f : 0.f;
    f.gearSpeed = gearTo > f.gear + .01f ? 1 : gearTo < f.gear - .01f ? -1 : 0;
    f.gear += clampf(gearTo - f.gear, -.16f * dt, .16f * dt);
    float flapsTo = !f.air ? (f.throttle > .5f || v < 20 ? .35f : f.flaps) : f.vy > 1 || v > 125 ? clampf((135 - v) / 45, 0, .35f) : clampf((125 - v) / 40, 0, 1);
    f.flaps += clampf(flapsTo - f.flaps, -.12f * dt, .12f * dt);
    float gamma = std::atan2(f.vy, std::max(v, 1.f)), aoa = f.pitch - gamma, cl = .30f + f.flaps * .55f + 5.2f * aoa;
    if (aoa > .27f) cl = std::max(.7f, .30f + f.flaps * .55f + 1.40f - (aoa - .27f) * 4);
    float lift = G0 * (v / unit) * (v / unit) * clampf(cl, -.6f, 2.4f);
    lift = std::min(lift, G0 * 2.2f);
    if (high > CEILING - 200 && lift > G0) lift = mix(lift, G0, clampf((high - CEILING + 200) / 200, 0, 1));
    // along the way it flies
    float a = (down || f.reverse > .3f ? 0 : f.thrust) * 3.6f * std::max(0.f, 1 - v / TOP) - v * v * (.000050f + .000090f * f.flaps + .000040f * f.gear + (brake && f.air ? .00010f : 0)) - G0 * std::sin(gamma) * (f.air ? 1.f : 0.f);
    if (!f.air) {
        a -= v > .05f ? .12f : 0;
        if (brake || (down && !back)) a -= 3.8f + (down ? 1.4f : 0);
    }
    if (back)
        v = std::max(v - .9f * dt, -5.f);
    else if (v < 0 && !f.air)  // rolls out, or stops as soon as there is power or the brake
        v = std::min(0.f, v + (brake ? 3.f : f.throttle > .02f ? 2.f : .7f) * dt);
    else
        v = std::max(f.air ? 25.f : 0.f, v + a * dt);
    f.speed = v;
    if (!f.air) {
        float rate = std::min(v * 1.5f / (p.mainGear - p.noseGear), 2.6f / std::max(v, 1.f));  // below 0 when it backs up
        f.yaw = wrapPi(f.yaw - f.steer * rate * dt);
        f.roll += (0 - f.roll) * std::min(1.f, 4 * dt);
        float up = v > unit * .72f ? clampf(f.pitch + f.pull * .075f * dt, 0, .17f) : f.pitch;
        if (f.pull <= .05f || v < unit * .72f) up = std::max(0.f, f.pitch - .06f * dt);
        f.pitch = up;
        f.vy = 0;
        if (lift > G0) {
            f.vy = (lift - G0) * dt;
            f.air = true;
            event = F_LIFT;
        }
    } else {
        float to = f.steer * .62f;
        f.roll += clampf((to - f.roll) * 1.6f, -.42f, .42f) * dt;
        f.pitch = clampf(f.pitch + f.pull * .16f * dt, -.42f, .42f);
        if (std::fabs(f.pull) < .05f) {  // let go: it settles on the angle that keeps its way through the air
            float level = clampf((G0 / std::max(.2f, (v / unit) * (v / unit) * G0) - .30f - f.flaps * .55f) / 5.2f, -.05f, .22f);
            f.pitch += clampf(level + clampf(gamma, -.052f, .17f) - f.pitch, -.05f, .05f) * dt;
        }
        f.yaw = wrapPi(f.yaw - G0 * std::tan(f.roll) / std::max(v, 40.f) * 1.5f * dt);
        f.vy += (lift - G0) * dt;
        if (high < 22 && f.pull > -.3f && f.gear > .7f) {  // the cushion of air over the runway softens the last metres
            if (f.vy < -2.0f) f.vy += (-2.0f - f.vy) * std::min(1.f, 1.3f * dt);
            f.pitch += (std::max(f.pitch, .035f) - f.pitch) * std::min(1.f, 1.5f * dt);
        }
    }
    V3 d = fwdOf(f.yaw), was = f.p;
    float flat = std::sqrt(std::max(0.f, v * v - f.vy * f.vy));
    f.p = f.p + d * ((v < 0 ? v : flat) * dt) + V3(0, f.vy * dt, 0);
    f.p.x = clampf(f.p.x, mapX0 + 60, mapX1 - 60);
    f.p.z = clampf(f.p.z, mapZ0 + 60, mapZ1 - 60);
    ground = cityHeight(f.p.x, f.p.z, std::max(f.p.y, 0.f) + .5f);
    if (f.air && f.p.y <= ground) {
        hit = -f.vy;
        f.p.y = ground;
        bool bad = hit > 7.5f || std::fabs(f.roll) > .24f || f.pitch < -.10f || f.gear < .7f;
        f.vy = 0;
        f.air = false;
        if (cityWater(f.p.x, f.p.z)) return F_WATER;
        if (bad) return F_CRASH;
        event = F_TOUCH;
    } else if (!f.air) {
        if (std::fabs(ground - f.p.y) > 1.2f) {  // a ditch or a wall
            hit = v;
            if (v > 9) return F_CRASH;
            f.p = was;
            f.speed = 0;
        } else
            f.p.y = ground;
        if (cityWater(f.p.x, f.p.z)) {
            hit = v;
            if (v > 9) return F_WATER;
            f.p = was;
            f.speed = 0;
        }
    }
    if (high < 70 && touches(f)) {
        hit = v;
        if (v > 9) return F_CRASH;
        f.p = was;
        f.speed = 0;
        f.yaw = wrapPi(f.yaw + f.steer * .02f * dt);
    }
    return event;
}

// ---------- the guided landing ----------
static const float RUN = 1600, TOUCH = 340, SLOPE = .0524f, CRUISE_UP = 420;  // half the runway, the touchdown point behind its start, 3 degrees
static V3 along(const Flyer &f) {  // x: metres before the touchdown point, z: beside the line, to the right of it
    V3 d = f.p - airfield.o;
    float u = dot(d, airfield.u) * guide.way, v = dot(d, airfield.v);
    V3 r = rightOf(std::atan2(airfield.u.x * guide.way, airfield.u.z * guide.way));
    return V3(-(RUN - TOUCH) - u, 0, v * (dot(r, airfield.v) > 0 ? 1.f : -1.f));
}
static V3 onLine(float x, float c) {  // back to the map
    V3 r = rightOf(std::atan2(airfield.u.x * guide.way, airfield.u.z * guide.way));
    V3 p = airfield.at((-(RUN - TOUCH) - x) * guide.way, 0);
    return p + r * c;
}
static float farOut() {  // how far before the runway the approach can begin: the map has an end
    float x = 9000;
    while (x > 5000) {
        V3 p = onLine(x + 2200, 0);
        if (p.x > mapX0 + 700 && p.x < mapX1 - 700 && p.z > mapZ0 + 700 && p.z < mapZ1 - 700) break;
        x -= 250;
    }
    return x;
}
V3 guidePoint(int i) { return onLine(i ? 0 : farOut(), 0); }
bool onRunway(V3 p, float slack) {
    if (!airfield.on) return false;
    V3 d = p - airfield.o;
    return std::fabs(dot(d, airfield.u)) < RUN + slack && std::fabs(dot(d, airfield.v)) < 30 + slack;
}
static bool canJoin(V3 q) { return q.x > 4600 + 1.2f * std::fabs(q.z); }
void guideStart(const Flyer &f) {
    float best = 1e9f;
    int way = 1;
    for (int k = -1; k <= 1; k += 2) {  // from the side that is the shorter way
        guide.way = k;
        V3 q = along(f), w = onLine(farOut(), 0), d = w - f.p;
        float turn = std::fabs(wrapPi(std::atan2(d.x, d.z) - f.yaw)), far = (canJoin(q) ? q.x : dist2d(w.x, w.z, f.p.x, f.p.z) + farOut() + 3000) + turn * 1500;
        if (farOut() < 7500) far += 1e6f;  // no room there before the map ends
        if (far < best) best = far, way = k;
    }
    guide.way = way;
    guide.phase = 0;
    guide.on = true;
    guide.left = along(f).x;
}
void guideSkip(Flyer &f) {
    V3 p = onLine(3800, 0);
    f.p = V3(p.x, 3800 * SLOPE + 1, p.z);
    f.yaw = std::atan2(airfield.u.x * guide.way, airfield.u.z * guide.way);
    f.speed = liftOff(f) * 1.10f;
    f.vy = -f.speed * SLOPE;
    f.flaps = .9f;
    f.gear = 1;
    f.roll = f.steer = f.pull = 0;
    f.pitch = .0f;
    f.throttle = f.thrust = .45f;
    guide.phase = 1;
}
bool guideStep(Flyer &f, float &power, float &side, float &pull, bool &brake) {
    const float unit = liftOff(f) * 1.03f, way = std::atan2(airfield.u.x * guide.way, airfield.u.z * guide.way);
    V3 q = along(f);
    float v = f.speed, beside = std::fabs(q.z), high = f.p.y - cityHeight(f.p.x, f.p.z, f.p.y);
    guide.left = std::max(0.f, q.x);
    if (guide.phase || high < 260) f.gearSet = 0;  // it lowers the wheels itself
    power = side = pull = 0;
    brake = false;
    if (!f.air) {  // rolling out
        guide.phase = 2;
        float err = wrapPi(way + clampf(q.z * .012f, -.15f, .15f) - f.yaw);
        side = clampf(-err * 5, -1, 1);
        power = -1;
        if (v > 1.2f) return true;
        f.speed = f.throttle = f.steer = 0;
        guide.on = false;
        return false;
    }
    V3 aim;
    if (guide.phase == 0) {
        float out = farOut();
        if (canJoin(q) || (q.x > out - 700 && beside < 5200))
            guide.phase = 1;
        else
            aim = onLine(out, (q.z < 0 ? -1.f : 1.f) * std::min(4300.f, std::max(beside, 3800.f)));
        if (guide.phase == 0) guide.left = dist2d(aim.x, aim.z, f.p.x, f.p.z) + out;
    }
    if (guide.phase == 1) {
        if (q.x < 2600 && q.x > 900 && (beside > 90 || high > q.x * SLOPE + 110)) guide.phase = 0;  // not lined up: once more around
        aim = onLine(q.x - std::max(clampf(q.x * .32f, 850, 2200), 1.2f * beside), 0);
    }
    V3 d = aim - f.p;
    side = clampf(-wrapPi(std::atan2(d.x, d.z) - f.yaw) * 3, -.72f, .72f);
    if (high < 25) side = clampf(-wrapPi(way + clampf(q.z * .004f, -.08f, .08f) - f.yaw) * 3 - f.roll, -.25f, .25f);  // wings nearly level over the runway
    // the height: level at first, then down the slope that ends on the touchdown point
    float line = guide.phase == 1 ? std::max(0.f, q.x) * SLOPE : 1e9f, want = std::min(line, CRUISE_UP), climb;
    bool slope = line < CRUISE_UP + 20;
    climb = clampf((want - f.p.y) * .16f, -11, 9) - (slope ? v * SLOPE : 0);
    climb = std::max(climb, slope ? -8.5f : -11.f);
    bool flare = high < 14 && guide.phase == 1 && q.x < 700;
    if (flare) climb = -1.1f - high * .18f;
    float cl = 1 / std::max(.2f, (v / unit) * (v / unit)), level = (cl - .30f - f.flaps * .55f) / 5.2f;
    float nose = clampf(level + climb / std::max(v, 30.f) + (climb - f.vy) * .010f, -.20f, .22f);
    if (high < 4 && flare) nose = std::max(nose, .025f);
    pull = clampf((nose - f.pitch) * 14, -1, 1);
    if (std::fabs(pull) < .06f) pull = pull < 0 ? -.06f : .06f;
    float fast = guide.phase == 0 ? 125 : q.x > 14000 ? 160 : q.x > 7000 ? 115 : q.x > 4500 ? 98 : unit * 1.06f;
    float drag = v * v * (.000050f + .000090f * f.flaps + .000040f * f.gear) + G0 * f.vy / std::max(v, 30.f);
    float need = flare ? 0 : clampf((drag + (fast - v) * .22f) / (3.6f * std::max(.1f, 1 - v / TOP)), 0, 1);
    power = clampf((need - f.throttle) * 6, -1, 1);
    brake = v > fast + 7;
    return true;
}
