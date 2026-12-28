#include "flight.h"
#include "city.h"
#include "world.h"

std::vector<Flyer> flyers;
static const float G0 = 9.81f, TOP = 185, CEILING = 1500;

static void home(Flyer &f) {
    V3 d = airfield.v * -1;
    f.p = airfield.at(f.homeU, f.homeV);
    f.yaw = std::atan2(d.x, d.z);
    f.pitch = f.roll = f.speed = f.vy = f.throttle = f.thrust = f.steer = f.pull = f.gone = 0;
    f.gear = 1;
    f.flaps = .35f;
    f.air = false;
}
void flyersBuild() {
    flyers.clear();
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
        f.speed = std::max(0.f, f.speed - 3 * dt);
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
    f.thrust += (f.throttle - f.thrust) * std::min(1.f, .9f * dt);  // big fans take their time
    f.fan = std::fmod(f.fan + (.8f + f.thrust * 30) * dt, 2 * PI);
    f.steer += clampf(side - f.steer, -3 * dt, 3 * dt);
    f.pull += clampf(pull - f.pull, -3 * dt, 3 * dt);
    float ground = cityHeight(f.p.x, f.p.z, f.p.y), high = f.p.y - ground;
    float gearTo = high > 45 && f.vy > 0 ? 0 : high < 260 && v < 125 && f.vy < 1 ? 1 : f.gear;
    f.gear += clampf(gearTo - f.gear, -.16f * dt, .16f * dt);
    float flapsTo = !f.air ? (f.throttle > .5f || v < 20 ? .35f : f.flaps) : f.vy > 1 || v > 125 ? clampf((135 - v) / 45, 0, .35f) : clampf((125 - v) / 40, 0, 1);
    f.flaps += clampf(flapsTo - f.flaps, -.12f * dt, .12f * dt);
    float gamma = std::atan2(f.vy, std::max(v, 1.f)), aoa = f.pitch - gamma, cl = .30f + f.flaps * .55f + 5.2f * aoa;
    if (aoa > .27f) cl = std::max(.7f, .30f + f.flaps * .55f + 1.40f - (aoa - .27f) * 4);
    float lift = G0 * (v / unit) * (v / unit) * clampf(cl, -.6f, 2.4f);
    lift = std::min(lift, G0 * 2.2f);
    if (high > CEILING - 200 && lift > G0) lift = mix(lift, G0, clampf((high - CEILING + 200) / 200, 0, 1));
    // along the way it flies
    float a = f.thrust * 3.6f * std::max(0.f, 1 - v / TOP) - v * v * (.000050f + .000090f * f.flaps + .000040f * f.gear + (brake && f.air ? .00010f : 0)) - G0 * std::sin(gamma) * (f.air ? 1.f : 0.f);
    if (!f.air) {
        a -= v > .05f ? .12f : 0;
        if (brake || (power < 0 && f.throttle <= .02f)) a -= 3.8f;
    }
    f.speed = v = std::max(f.air ? 25.f : 0.f, v + a * dt);
    if (!f.air) {
        float rate = std::min(v * 1.5f / (p.mainGear - p.noseGear), 2.6f / std::max(v, 1.f));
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
    f.p = f.p + d * (flat * dt) + V3(0, f.vy * dt, 0);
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
