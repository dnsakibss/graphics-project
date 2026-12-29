// Port Calder: an original open-world driving game in C++ and GLUT.
#include "airport.h"
#include "bikes.h"
#include "flight.h"
#include "carlamps.h"
#include "city.h"
#include "cockpit.h"
#include "hud.h"
#include "online.h"
#include "render.h"
#include "sound.h"
#include <cctype>
#include <chrono>
#include <ctime>
#include <map>
#ifndef _WIN32
#include <unistd.h>
#endif
static int winW = 1280, winH = 720;
static bool keys[256], special[256], mouseFire, mouseAim, bigMap, wantMouse = true, shiftHeld;
static bool mapDrag, mapMoved;          // the big map is being pulled with the mouse
static int mapX, mapY, clickX, clickY;  // where the pointer was last, and where it was pressed
static double lastClick = -1;           // for double clicks on the map
static bool botMode, quiet, shaders;
static float camDist = 5, lookIdle = 9, fov = 62;
static int skipWarp;
static bool showSpeed = true, limit60, covered, fullscreen = true;
static double lastTime;
static View view;
static V3 camPos;
static bool haveCam;
static float airView = 0;  // only for test pictures from above
static V3 airEye;
static View rearLook;     // out of the back window
static bool lookingBack;  // while the picture for the rear-view mirror is made
static bool ownEyes() { return G.firstPerson() && airView <= 0; }
static int insidePlane() { return G.fly >= 0 && ownEyes() ? G.fly : -1; }
static bool lookBack() { return keys['c'] && G.mode == M_PLAY && !bigMap && !botMode; }  // while C is held
static bool inCabin() { return ownEyes() && G.pl.car >= 0 && !lookBack(); }

static float greySky() {
    return std::max(G.rain, std::max(G.cloud * .85f, G.fog));
}
static Light lightNow() {
    Light L;
    float h = G.clock, el = std::sin((h - 6) / 12 * PI);
    L.day = smooth(-.08f, .30f, el);
    L.night = 1 - smooth(-.10f, .16f, el);
    float dusk = smooth(-.22f, .04f, el) * (1 - smooth(.10f, .50f, el)), wet = greySky();
    L.sun = mix(mix(V3(.22f, .28f, .44f), V3(.86f, .80f, .69f), L.day), V3(1.0f, .58f, .34f), dusk * .8f) *
            (1 - .55f * wet - .2f * G.fog);
    L.amb = mix(mix(V3(.21f, .24f, .36f), V3(.47f, .53f, .62f), L.day), V3(.50f, .42f, .48f), dusk * .6f);
    L.sky = mix(mix(V3(.03f, .05f, .13f), V3(.22f, .48f, .80f), L.day), V3(.30f, .34f, .58f), dusk * .7f);
    L.horizon = mix(mix(V3(.10f, .14f, .25f), V3(.72f, .84f, .92f), L.day), V3(.98f, .64f, .44f), dusk * .85f);
    V3 grey = mix(V3(.10f, .12f, .16f), V3(.52f, .57f, .61f), L.day);
    L.sky = mix(L.sky, grey * .85f, wet * .85f);
    L.horizon = mix(L.horizon, grey, wet * .85f);
    L.sky = mix(L.sky, L.horizon, G.fog * .9f);
    if (cityOn) {  // dust over the city
        L.horizon = mix(L.horizon, V3(.80f, .77f, .70f), .45f * L.day * (1 - wet));
        L.sky = mix(L.sky, V3(.56f, .62f, .68f), .5f * L.day * (1 - G.fog));
        float g = (L.amb.x + L.amb.y + L.amb.z) / 3;
        L.amb = mix(L.amb, V3(g * 1.06f, g, g * .92f), .75f * L.day);
    }
    float a = (h - 6) / 12 * PI;
    if (el < -.03f) a = std::fmod(h + 6, 24.f) / 12 * PI - PI + .9f;
    float e = std::fabs(std::sin(a));
    L.dir = norm(V3(std::cos(a) * .9f, std::max(.10f, e * .95f), .45f));
    return L;
}
static bool sunUp() {
    return G.clock > 5.8f && G.clock < 18.2f;
}

static float aimZoom = 0;
static bool sunUp();
static float restPitch(const Car &c) { return c.type == C_BIKE ? .34f : c.type == C_RBIKE ? .46f : c.type == C_RICKSHAW ? .40f : c.type == C_CNG ? .24f : c.type == C_BUS ? .16f : .10f; }  // where the driver looks
static bool openRide(int t) { return t == C_CNG || t == C_RICKSHAW || isBike(t); }
static float riderSize(int t) { return isBike(t) ? 1 : .86f; }
static V3 riderAt(const Car &c) { return isBike(c.type) ? V3() : c.type == C_CNG ? V3(0, .02f, .02f) : V3(0, .22f, .10f); }  // on the driver's seat of a CNG or a rickshaw
static Gait riderGait(const Car &c, bool pillion = false) {
    Gait g;
    if (isBike(c.type)) {
        g.act = ACT_RIDE;
        g.clock = G.time * .5f + c.lane + pillion * 3;
        g.seat = bikeSeat(c.type, pillion);
        bikeHands(c.type, bikeSteer(c.steerNow, c.speed()), g.grip, g.pedals);
        g.lean = pillion ? .16f : c.type == C_RBIKE ? .62f : .30f;
        g.side = -c.roll;
        if (pillion) {  // holds on to the rider's sides
            for (int k = 0; k < 2; k++) g.grip[k] = bikeSeat(c.type, false) + V3(k ? -.19f : .19f, .27f, .04f);
            g.pedals = g.pedals + V3(-.02f, .10f, -.29f);
        } else {
            g.grips = true;
            g.foot = 1 - smooth(.6f, 2.6f, c.speed());
        }
        return g;
    }
    g.act = c.type == C_CNG ? ACT_DRIVE : ACT_PEDAL;
    g.clock = G.time + c.type;
    g.cycle = std::fmod(c.wheel * .8f / (2 * PI) + 10, 1.f);
    return g;
}
// The player's plane, from behind or from the captain's seat.
static void planeView(float dt) {
    const Flyer &f = flyers[G.fly];
    const PlaneSpec &s = PLANE_SPECS[f.kind];
    static float yaw = 0, side = 0;
    static int was = -1;
    if (!haveCam || was != G.fly) {
        yaw = f.yaw;
        side = 0;
        G.camYaw = f.yaw;
        G.camPitch = ownEyes() ? .13f : .12f;
    }
    was = G.fly;
    haveCam = true;
    side = wrapPi(G.camYaw - yaw);  // what the mouse added
    if (lookIdle > 1.8f) {
        side -= side * std::min(1.f, 2.2f * dt);
        G.camPitch += ((ownEyes() ? .13f : .12f) - G.camPitch) * std::min(1.f, 1.6f * dt);
    }
    G.camPitch = clampf(G.camPitch, -.8f, 1.1f);
    if (ownEyes()) {
        side = clampf(side, -2.0f, 2.0f);
        yaw = f.yaw;
        float cp = std::cos(G.camPitch);
        view.fwd = flyerTurn(f, V3(std::sin(side) * cp, -std::sin(G.camPitch), std::cos(side) * cp));
        view.up = flyerTurn(f, V3(0, 1, 0));
        view.eye = flyerPoint(f, planeSeat(f.kind));
        fov += (64 - fov) * std::min(1.f, 4 * dt);
        camDist = 1.2f;
    } else {
        yaw = wrapPi(yaw + wrapPi(f.yaw - yaw) * std::min(1.f, 2.6f * dt));
        float a = yaw + side, b = G.camPitch - f.pitch * .55f, cp = std::cos(b);
        if (lookBack()) a += PI;
        view.fwd = V3(std::sin(a) * cp, -std::sin(b), std::cos(a) * cp);
        V3 mid = flyerPoint(f, V3(0, s.belly + s.bodyH * .75f, -s.length * .48f));
        camDist = s.length * (G.viewDrive == VIEW_FAR ? 1.75f : 1.12f);
        view.eye = mid - view.fwd * camDist;
        view.eye.y = std::max(view.eye.y, groundH(view.eye.x, view.eye.z, view.eye.y) + 1.2f);
        view.fwd = norm(mid + V3(0, s.length * .05f, 0) - view.eye);
        fov += (58 + f.speed * .05f - fov) * std::min(1.f, 4 * dt);
    }
    if (G.shake > 0) view.eye = view.eye + V3(std::sin(G.time * 71), std::sin(G.time * 83), std::cos(G.time * 67)) * (G.shake * .10f);
    G.camYaw = wrapPi(yaw + side);
    G.eye = view.eye;
    G.ahead = view.fwd;
}
// Through the player's own eyes. In a car the view belongs to the car: it turns, tilts and leans with it.
static void ownView(float dt) {
    Player &p = G.pl;
    static float carYaw = 0, bob = 0, lean = 0;
    static int carWas = -1;
    view.up = V3(0, 1, 0);
    if (p.car >= 0) {
        const Car &c = G.cars[p.car];
        if (carWas != p.car || !haveCam) {
            carYaw = c.yaw;
            G.camYaw = c.yaw;
            G.camPitch = restPitch(c);
        }
        carWas = p.car;
        G.camYaw = wrapPi(G.camYaw + wrapPi(c.yaw - carYaw));
        carYaw = c.yaw;
        float side = wrapPi(G.camYaw - c.yaw), into = clampf(c.steerNow * .16f * clampf(c.speed() / 6, 0, 1), -.12f, .12f);
        if (lookIdle > 1.4f && c.speed() > 1) {
            side += (into - side) * std::min(1.f, 3.2f * dt);
            G.camPitch += (restPitch(c) - G.camPitch) * std::min(1.f, 2 * dt);
        }
        bool open = c.type == C_RICKSHAW || isBike(c.type) || !hasCabin(c.type);
        side = clampf(side, open ? -2.8f : -2.3f, open ? 2.8f : 2.3f);
        G.camPitch = clampf(G.camPitch, -.70f, .85f);
        G.camYaw = wrapPi(c.yaw + side);
        lean += (clampf(side * .5f, -1, 1) - lean) * std::min(1.f, 10 * dt);  // looking round takes the shoulders along
        float cp = std::cos(G.camPitch), turn = clampf(std::fabs(side) - 1.5f, 0, .8f);
        V3 seat = driverEye(c.type);
        if (openRide(c.type) && havePeople()) seat = headOf(p.look, riderGait(c)) * riderSize(c.type) + riderAt(c) + V3(0, .02f, isBike(c.type) ? .03f : .05f);
        V3 eye = seat + V3(lean * .05f + (side > 0 ? 1 : -1) * turn * .10f, 0, std::fabs(lean) * .04f);
        view.fwd = carTurn(c, V3(std::sin(side) * cp, -std::sin(G.camPitch), std::cos(side) * cp));
        view.up = carTurn(c, V3(0, 1, 0));
        if (isBike(c.type)) view.up = norm(view.up + V3(0, 1.8f, 0));  // a rider keeps the head nearly level in a bend
        view.eye = carPoint(c, eye);
        rearLook = view;
        rearLook.eye = carPoint(c, V3(0, SPEC[c.type].height * .80f, -SPEC[c.type].halfL * .75f));
        rearLook.fwd = carTurn(c, norm(V3(0, -.035f, -1)));
        rearLook.right = norm(cross(rearLook.fwd, view.up));
        rearLook.up = cross(rearLook.right, rearLook.fwd);
        if (lookBack()) {  // from the tail
            view.eye = carPoint(c, V3(0, SPEC[c.type].height * (isBike(c.type) ? 1.1f : .82f), -SPEC[c.type].halfL - .15f));
            view.fwd = rearLook.fwd;
        }
        return;
    }
    carWas = -1;
    float cp = std::cos(G.camPitch);
    view.fwd = V3(std::sin(G.camYaw) * cp, -std::sin(G.camPitch), std::cos(G.camYaw) * cp);
    if (lookBack()) view.fwd = V3(-view.fwd.x, view.fwd.y, -view.fwd.z);
    V3 at(p.x, p.y + .12f, p.z);
    if (!havePeople()) {
        view.eye = at + V3(0, 1.58f, 0);
        return;
    }
    V3 h = headOf(p.look, p.gait);
    if (p.gait.down) {  // on the ground: from where the head really is
        view.eye = mix(view.eye, h + V3(0, .06f, 0), std::min(1.f, 18 * dt));
        bob = view.eye.y - at.y;
        return;
    }
    if (!haveCam || std::fabs(bob - h.y) > .6f) bob = h.y;
    bob += (h.y - bob) * std::min(1.f, (p.gait.up > 0 ? 30 : 9) * dt);  // half of the bouncing is enough
    V3 f = fwdOf(p.yaw), l = rightOf(p.yaw) * -1;
    float down = clampf(G.camPitch, 0, 1.1f);  // looking down one bends forward, over the chest
    view.eye = at + f * (.10f + .10f * down + clampf(h.z - .09f, 0, .22f)) + l * (h.x * .3f) + V3(0, bob, 0);
    if (insideBuilding(view.eye.x + f.x * .15f, view.eye.y, view.eye.z + f.z * .15f)) view.eye = at + V3(0, bob, 0) - f * .05f;
}
static void updateCamera(float dt) {
    view.up = V3(0, 1, 0);
    if (G.mode == M_TITLE) {
        float a = G.time * .05f + 2.2f;
        camPos = V3(320 + std::cos(a) * 330, 78, 320 + std::sin(a) * 330);
        V3 t(320, 34, 320);
        if (cityOn) {
            t = DEPOT + V3(0, 6, 0);
            camPos = DEPOT + V3(std::cos(a) * 170, 105, std::sin(a) * 170);
        }
        view.eye = camPos;
        view.fwd = norm(t - camPos);
        haveCam = false;
    } else {
        Player &p = G.pl;
        bool drive = p.car >= 0;
        lookIdle += dt;
        float ks = G.fly >= 0 ? 0 : 2.0f * dt;  // in a plane the arrow keys fly it
        if (special[GLUT_KEY_LEFT]) {
            G.camYaw += ks;
            lookIdle = 0;
        }
        if (special[GLUT_KEY_RIGHT]) {
            G.camYaw -= ks;
            lookIdle = 0;
        }
        if (special[GLUT_KEY_UP]) {
            G.camPitch -= ks * .5f;
            lookIdle = 0;
        }
        if (special[GLUT_KEY_DOWN]) {
            G.camPitch += ks * .5f;
            lookIdle = 0;
        }
        float jolt = G.kick * std::min(1.f, 18 * dt);  // recoil, spread over a few frames
        static float settle = 0;  // most of the climb comes back by itself
        settle = std::min(.12f, settle + jolt * .75f);
        float back = settle * std::min(1.f, 5 * dt);
        settle -= back;
        G.kick -= jolt;
        G.camPitch = clampf(G.camPitch - jolt + back, G.aiming || p.gun || ownEyes() ? (ownEyes() ? -1.2f : -.75f) : -.35f, ownEyes() ? 1.25f : 1.1f);
        bool scope = G.aiming && p.gun == G_MARKSMAN;
        aimZoom += ((!drive && (G.aiming || (p.gun && p.aim > 0)) ? 1.f : 0.f) - aimZoom) * std::min(1.f, 9 * dt);
        float dist = mix(4.1f, scope ? .5f : 2.1f, aimZoom), high = mix(1.55f, 1.60f, aimZoom);
        fov += ((drive ? (inCabin() ? 66 : 62) + clampf(G.cars[p.car].speed() * .42f, 0, inCabin() ? 9.f : 20.f) : scope ? 16.f : G.aiming ? 46.f : ownEyes() ? 68.f : 62.f) - fov) *
               std::min(1.f, (drive ? 4 : 9) * dt);
        if (drive) {
            const Car &c = G.cars[p.car];
            dist = (isBike(c.type) ? 4.7f : 6.6f + SPEC[c.type].height * .5f) * (G.viewDrive == VIEW_FAR ? 1.65f : 1);
            high = (isBike(c.type) ? 1.45f : SPEC[c.type].height) + (G.viewDrive == VIEW_FAR ? .9f : .35f);
            if (!ownEyes() && lookIdle > 1.4f && c.speed() > 2) {
                float want = c.fwdSpeed() > -1 ? c.yaw : c.yaw + PI;
                G.camYaw += wrapPi(want - G.camYaw) * std::min(1.f, 3.4f * dt);
                G.camPitch += (.16f - G.camPitch) * std::min(1.f, 2 * dt);
            }
        }
        if (G.fly >= 0) {
            planeView(dt);
        } else if (ownEyes()) {
            ownView(dt);
            haveCam = true;
            camDist = 1.2f;
            if (G.shake > 0) view.eye = view.eye + V3(std::sin(G.time * 71), std::sin(G.time * 83), std::cos(G.time * 67)) * (G.shake * .05f);
            G.eye = view.eye;
            G.ahead = view.fwd;
        } else {
        G.camYaw = wrapPi(G.camYaw);
        float cp = std::cos(G.camPitch), sp = std::sin(G.camPitch);
        float yaw = G.camYaw + (lookBack() ? PI : 0);
        view.fwd = V3(std::sin(yaw) * cp, -sp, std::cos(yaw) * cp);
        if (drive && isBike(G.cars[p.car].type)) view.up = norm(V3(0, 1, 0) - rightOf(yaw) * std::sin(G.cars[p.car].tilt) * (lookBack() ? -.14f : .14f));  // tips a little into the bend
        V3 r = rightOf(yaw), focus(p.x, p.y + high, p.z);
        if (!drive) focus = focus + r * mix(.55f, .62f, aimZoom);
        if (insideBuilding(focus.x, focus.y, focus.z)) focus = V3(p.x, p.y + high, p.z);
        float d = dist;
        for (float t = .4f; t < dist + .3f; t += .2f) {
            V3 q = focus - view.fwd * t;
            if (insideBuilding(q.x, q.y, q.z)) {
                d = std::max(.6f, t - .4f);
                break;
            }
        }
        camDist = d < camDist ? d : camDist + (d - camDist) * std::min(1.f, 5 * dt);
        if (!haveCam) {
            camDist = d;
            haveCam = true;
        }
        view.eye = focus - view.fwd * camDist;
        float roof = cityOn ? carParkCeiling(view.eye.x, view.eye.z, p.y + 1) : 1e9f;
        view.eye.y = std::min(view.eye.y, roof - .25f);
        view.eye.y = std::max(view.eye.y, (cityOn ? groundH(view.eye.x, view.eye.z, view.eye.y - (roof < 1e8f ? .6f : 0)) : 0) + .45f);
        if (G.shake > 0)
            view.eye =
                view.eye + V3(std::sin(G.time * 71), std::sin(G.time * 83), std::cos(G.time * 67)) * (G.shake * .16f);
        G.eye = view.eye;
        if (airView > 0) {
            view.fwd = norm(fwdOf(G.camYaw) + V3(0, -std::tan(airView), 0));
            view.eye = airEye - V3(originX, 0, originZ);
            G.eye = view.eye;
        }
        G.ahead = view.fwd;
        }
    }
    view.right = norm(cross(view.fwd, view.up));
    view.up = cross(view.right, view.fwd);
    float open = cityOn && mapZ1 - mapZ0 > 30000 ? 1 - smooth(-12500, -9500, view.eye.z + originZ) : 0, field = airportOpen(view.eye.x, view.eye.z);  // over the fields and the river one sees far
    view.fogEnd = mix(cityOn ? mix(mix(720.f, 1500.f, open), 340.f, G.rain) : mix(1150.f, 430.f, G.rain), 105.f, G.fog);
    view.fogEnd = mix(view.fogEnd, std::max(view.fogEnd, mix(2300.f, 340.f, G.rain) * (1 - G.fog)), field);
    float up = cityOn ? smooth(35, 260, view.eye.y) : 0;  // from the air one sees far too
    view.fogEnd = mix(view.fogEnd, std::max(view.fogEnd, mix(2500.f, 700.f, G.rain) * (1 - .8f * G.fog)), up);
    field = std::max(field, up);
    view.fogStart = mix(mix(mix(140.f, 420.f, field), 20.f, G.rain), -12.f, G.fog);
    rearLook.fogEnd = std::min(view.fogEnd, 260.f);
    rearLook.fogStart = std::min(view.fogStart, 60.f);
}
static void drawSky(const Light &L) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    fx(1, false);
    useTex(0);
    glPushMatrix();
    glTranslatef(view.eye.x, std::max(0.f, view.eye.y - 45), view.eye.z);
    const float hs[6] = {view.eye.y > 45 ? -1500.f : -60.f, 0, 130, 420, 1000, 1700}, ms[6] = {0, 0, .28f, .62f, .9f, 1};
    V3 sd = L.dir;
    for (int j = 0; j < 5; j++) {
        glBegin(GL_QUAD_STRIP);
        for (int i = 0; i <= 48; i++) {
            float a = i * 2 * PI / 48;
            for (int k = 0; k < 2; k++) {
                float R = std::sqrt(std::max(0.f, 1 - (hs[j + k] / 1750) * (hs[j + k] / 1750))) * 1750;
                V3 c = mix(L.horizon, L.sky, ms[j + k]);
                float to = std::max(0.f, std::cos(a) * sd.x + std::sin(a) * sd.z);
                if (sunUp() && j + k < 4)
                    c = c + V3(.20f, .10f, .02f) * (to * to * to * (1 - L.day * .6f) * (1 - greySky()));
                col(c);
                glVertex3f(std::cos(a) * R, hs[j + k], std::sin(a) * R);
            }
        }
        glEnd();
    }
    glEnable(GL_BLEND);
    fx(1.6f, false);
    if (L.night > .05f) {
        Rng g(42);
        glPointSize(1.8f);
        glBegin(GL_POINTS);
        for (int i = 0; i < 700; i++) {
            float a = g.f() * 2 * PI, y = g.range(.08f, 1), r = std::sqrt(1 - y * y), k = g.range(.3f, 1);
            glColor4f(.9f, .94f, 1, k * L.night * (1 - greySky()));
            glVertex3f(std::cos(a) * r * 1700, y * 1700, std::sin(a) * r * 1700);
        }
        glEnd();
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    useTex(tex[T_GLOW]);
    V3 sp = V3(-view.eye.x * 0, 0, 0) + sd * 1500;
    sp.y += 20;
    glBegin(GL_QUADS);
    float cl = 1 - greySky();
    glEnd();
    fx(sunUp() ? 5.f : 2.f, false);
    glBegin(GL_QUADS);
    if (sunUp()) {
        billboard(sp, 420, L.sun, (modern ? .10f : .40f) * cl, view.right, view.up);
        billboard(sp, 95, V3(1, .96f, .84f), cl, view.right, view.up);
        billboard(sp, 60, V3(1, 1, .95f), cl, view.right, view.up);
    } else {
        billboard(sp, 160, V3(.45f, .55f, .75f), .4f * cl, view.right, view.up);
        billboard(sp, 48, V3(.92f, .95f, 1), cl, view.right, view.up);
        billboard(sp, 40, V3(.92f, .95f, 1), cl, view.right, view.up);
    }
    glEnd();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    fx(1, false);
    useTex(tex[T_CLOUD]);
    V3 cc = mix(mix(V3(.12f, .15f, .24f), V3(1, 1, 1), L.day), L.horizon, .35f);
    float o = G.time * .0012f;
    glBegin(GL_QUADS);
    const int M = 10;
    const float S = 3000;
    for (int i = 0; i < M; i++)
        for (int j = 0; j < M; j++)
            for (int k = 0; k < 4; k++) {
                float x = (i + (k == 1 || k == 2)) * 2.f / M - 1, z = (j + (k > 1)) * 2.f / M - 1,
                      d = std::sqrt(x * x + z * z);
                glColor4f(cc.x, cc.y, cc.z, clampf(1.05f - d * 1.1f, 0, 1) * (.75f + .25f * greySky()) * (1 - .9f * G.fog));
                glTexCoord2f(x * 2.2f + o, z * 2.2f + o * .4f);
                glVertex3f(x * S, 330 * (1 - d * d * .45f), z * S);
            }
    glEnd();
    useTex(0);
    drawBackdrop(L.horizon, L.sky);
    glPopMatrix();
    glDisable(GL_BLEND);
}
static void placeCar(const Car &c) {
    glTranslatef(c.x, c.y + (c.lying != 0 ? .17f : isBike(c.type) ? .05f : 0) * std::fabs(std::sin(c.roll)), c.z);  // round tyres
    glRotatef(deg(c.yaw), 0, 1, 0);
    glRotatef(deg(c.pitch), 1, 0, 0);
    glRotatef(deg(c.roll), 0, 0, 1);
}
static void placePed(const Ped &p) {
    glTranslatef(p.x, p.y + .15f + p.fall * .12f, p.z);
    glRotatef(deg(p.yaw), 0, 1, 0);
    glRotatef(-88 * p.fall, 1, 0, 0);
}
static void drawHeld(const Gait &g, const void *who, V3 at, float yaw, int gun) {
    V3 h, f, u;
    if ((!gun && g.aim < .3f) || g.down || !handAt(who, false, h, f, u)) return;
    V3 r = cross(u, f);
    float m[16] = {r.x, r.y, r.z, 0, u.x, u.y, u.z, 0, f.x, f.y, f.z, 0, h.x, h.y, h.z, 1};
    glPushMatrix();
    glTranslatef(at.x, at.y, at.z);
    glRotatef(deg(yaw), 0, 1, 0);
    glMultMatrixf(m);
    drawGun(gun);
    glPopMatrix();
}
static float engineRpm(const Car &c) {  // a gearbox: revs climb, then drop at each change
    float v = std::fabs(c.fwdSpeed()), g = v / 11, throttle = c.stall > 0 ? 0 : std::fabs(c.throttle);
    int gear = std::min((int)g, 4);
    return c.stall > 0 || c.health <= 0 ? 0 : clampf(.12f + (g - gear) * (gear ? .45f : .7f) + (gear ? .28f : 0) + .08f * throttle, 0, 1.1f);
}
static void helmetOn(const void *who, int pick, float d) {
    static const V3 SHELL[] = {V3(.030f, .030f, .034f), V3(.60f, .04f, .04f), V3(.82f, .82f, .80f), V3(.030f, .030f, .034f), V3(.05f, .12f, .40f), V3(.85f, .55f, .04f), V3(.30f, .31f, .33f)};
    V3 p, f, u;
    if (headAt(who, p, f, u)) drawHelmet(p, f, u, SHELL[pick % 7], d < 60);
}
static GLuint classicRear = 0;  // the picture in the rear-view mirror when there are no shaders
static void drawActors(Pass pass, const View &view) {
    bool shadow = pass == PASS_SHADOW;
    float carsTo = shadow ? 130 : pass == PASS_MIRROR ? 200 : 330, pedsTo = shadow ? 60 : pass == PASS_MIRROR ? 90 : 170;
    drawGunShops(view, G.time, shadow);
    for (const Car &c : G.cars) {
        if (!c.active || !visible(view, c.x, c.z, 4)) continue;
        bool own = inCabin() && &c == &G.cars[G.pl.car];
        if (own && (pass == PASS_MAIN || lookingBack)) continue;  // drawn by drawOwn
        float d = dist2d(c.x, c.z, ::view.eye.x, ::view.eye.z);  // the player's eye, also when the sun looks
        if (d > carsTo) continue;
        glPushMatrix();
        placeCar(c);
        V3 pc = c.health <= 0 ? V3(.10f, .10f, .10f) : c.paint;
        lit(true);
        drawCarBody(c.type, pc, isBike(c.type) ? c.occupied ? bikeSteer(c.steerNow, c.speed()) : .45f : c.steerNow * .5f, c.wheel, shadow ? (own && modern && hasCarModel(c.type) ? -1 : 99) : pass == PASS_MIRROR ? d * 4 : d);
        if (!shadow && d < 34) drawPlates(c.type, c.plate, d);
        if (!shadow && d < 130) drawLampLight(c, lightNow().night);
        if (openRide(c.type)) {  // open vehicles show who is inside
            int friendly = pillionOf(c);  // a player on the back seat
            bool guest = friendly >= 0 && !(friendly == myId ? G.mode == M_DOWN : mates[friendly].down);
            bool played = c.ai == AI_PLAYER || c.ai == AI_MATE;
            bool cng = c.type == C_CNG;
            float turn = c.wheel * .8f;
            if (c.occupied && d < 110) {
                glPushMatrix();
                V3 at = riderAt(c);
                glTranslatef(at.x, at.y, at.z);
                float size = riderSize(c.type);
                glScalef(size, size, size);
                if (havePeople()) {
                    drawBody(c.ai == AI_PLAYER ? G.pl.look : c.driver, riderGait(c), V3(), 0, d, &c, shadow);
                    if (isBike(c.type)) helmetOn(&c, played ? 0 : (int)(c.cruise * 1000), d);
                } else if (cng)
                    drawPerson(c.ai == AI_PLAYER ? G.pl.look : c.driver, 0, 0, 0, true);
                else
                    drawPerson(c.ai == AI_PLAYER ? G.pl.look : c.driver, turn, .75f, 0, false);
                glPopMatrix();
                if (isBike(c.type)) {
                    if (havePeople() && (guest || (!played && (int)(c.cruise * 1000) % 5 < 2))) {  // two people on some of them
                        Look l = c.driver;
                        l.body = 1 + (l.body * 7 + c.lane + 3) % (peopleCount() - 1);
                        if (guest) l = friendly == myId ? G.pl.look : mates[friendly].look;
                        drawBody(l, riderGait(c, true), V3(), 0, d, &c.driver, shadow);
                        helmetOn(&c.driver, (int)(c.cruise * 1000) / 7, d);
                    }
                } else if (guest || (!played && c.lane != 3 && c.lane != 4)) {  // a passenger on most of them
                    glPushMatrix();
                    glTranslatef(c.lane % 2 ? .2f : -.2f, cng ? -.02f : .12f, cng ? -.86f : -.74f);
                    glScalef(.84f, .84f, .84f);
                    Look l = {c.driver.skin, c.paint, c.driver.legs, c.driver.hair, false};
                    l.body = c.driver.body * 7 + c.lane + 3;
                    if (havePeople()) {
                        Gait g;
                        g.act = ACT_SIT;
                        g.clock = G.time * .8f + c.lane;
                        l.body = 1 + l.body % (peopleCount() - 1);
                        if (guest) l = friendly == myId ? G.pl.look : mates[friendly].look;
                        drawBody(l, g, V3(), 0, d, &c.driver, shadow);
                    } else
                        drawPerson(l, 0, 0, 0, true);
                    glPopMatrix();
                }
            }
        }
        glPopMatrix();
    }
    lit(true);
    for (const Ped &p : G.peds) {
        if (!p.active || !visible(view, p.x, p.z, 2)) continue;
        float d = dist2d(p.x, p.z, ::view.eye.x, ::view.eye.z);
        if (d > pedsTo) continue;
        if (havePeople()) {
            drawBody(p.look, p.gait, V3(p.x, p.gait.down ? 0 : p.y + sole(), p.z), p.yaw, d, &p, shadow);
            drawHeld(p.gait, &p, V3(p.x, p.y + sole(), p.z), p.yaw, p.foe ? p.gun : 0);
            continue;
        }
        glPushMatrix();
        placePed(p);
        drawPerson(p.look, p.phase, p.stride, 0, false);
        glPopMatrix();
    }
    for (int i = 0; i < NET_MAX; i++) {  // friends on foot
        const Mate &m = mates[i];
        if (!isMate(i) || m.car >= 0 || m.carNet || m.fly >= 0 || !visible(view, m.x, m.z, 2)) continue;
        float d = dist2d(m.x, m.z, ::view.eye.x, ::view.eye.z);
        if (d > pedsTo * 1.5f) continue;
        if (havePeople()) {
            drawBody(m.look, m.gait, V3(m.x, m.gait.down ? 0 : m.y + .12f, m.z), m.yaw, d, &m, shadow);
            drawHeld(m.gait, &m, V3(m.x, m.y + .12f, m.z), m.yaw, m.gun);
            continue;
        }
        glPushMatrix();
        glTranslatef(m.x, m.y + .12f + (m.down ? .15f : 0), m.z);
        glRotatef(deg(m.yaw), 0, 1, 0);
        if (m.down) glRotatef(-88, 1, 0, 0);
        drawPerson(m.look, m.gait.cycle * 2 * PI, clampf(m.run / 4, 0, 1), m.aim, false);
        glPopMatrix();
    }
    if (G.pl.car < 0 && G.fly < 0 && G.mode != M_TITLE && (shadow || (ownEyes() ? pass == PASS_MIRROR : camDist > 1.1f))) {
        const Player &p = G.pl;
        if (havePeople()) {
            drawBody(p.look, p.gait, V3(p.x, p.gait.down ? 0 : p.y + .12f, p.z), p.yaw, 0, &p, shadow);
            drawHeld(p.gait, &p, V3(p.x, p.y + .12f, p.z), p.yaw, p.gun);
            return;
        }
        glPushMatrix();
        glTranslatef(p.x, p.y + .12f, p.z);
        glRotatef(deg(p.yaw), 0, 1, 0);
        drawPerson(p.look, p.phase, p.stride, clampf(p.aim * 3, 0, 1), false);
        glPopMatrix();
    }
}
static void drawDeck() {  // the flight deck around the player
    const Flyer &f = flyers[G.fly];
    nearLens(true);
    Light L = lightNow();
    glPushMatrix();
    placeFlyer(f);
    V3 e = planeSeat(f.kind);
    glTranslatef(e.x, e.y, e.z);
    lit(true, mix(1.f, 5.f, L.night));
    DeckView d = {std::fabs(f.speed), f.p.y - groundH(f.p.x, f.p.z, f.p.y), f.vy, f.yaw, f.pitch, f.roll, f.throttle, f.thrust, f.gear, f.flaps, f.steer, f.pull, L.night, e.x, liftOff(f)};
    drawFlightDeck(d);
    if (havePeople()) {
        Gait b;
        b.clock = G.time * .6f;
        b.act = ACT_DRIVE;
        V3 at = V3(0, 0, 0) - headOf(G.pl.look, b) - V3(0, .03f, .11f);
        deckHands(d, b.grip, b.pedals);
        b.pedals = b.pedals - at;
        b.grips = true;
        for (int k = 0; k < 2; k++) b.grip[k] = b.grip[k] - at;
        drawBody(G.pl.look, b, at, 0, 0, &G.pl, false, true);
    }
    glPopMatrix();
    lit(true);
    nearLens(false);
}
// The car around the player, or the player's own arms and legs: closer than anything else in the picture.
static void drawOwn() {
    if (!ownEyes() || G.mode == M_TITLE) return;
    if (G.fly >= 0) {
        drawDeck();
        return;
    }
    const Player &p = G.pl;
    glEnable(GL_DEPTH_TEST);
    glDepthMask(1);
    glDepthFunc(GL_LEQUAL);
    nearLens(true);
    if (p.car < 0) {
        lit(true);
        bool scope = G.aiming && p.gun == G_MARKSMAN && p.gait.aim > .6f;
        if (havePeople() && !scope && !p.gait.down && p.downFor <= 0 && p.gait.up <= .02f) {
            drawBody(p.look, p.gait, V3(p.x, p.gait.down ? 0 : p.y + .12f, p.z), p.yaw, 0, &p, false, true);
            drawHeld(p.gait, &p, V3(p.x, p.y + .12f, p.z), p.yaw, p.gun);
        }
        nearLens(false);
        return;
    }
    const Car &c = G.cars[p.car];
    Light L = lightNow();
    float sun[4], amb[4], dim = .95f;
    if (!modern) {  // no shadows from the roof here, so the light inside is turned down
        glGetLightfv(GL_LIGHT0, GL_DIFFUSE, sun);
        float s[4] = {sun[0] * .55f, sun[1] * .55f, sun[2] * .55f, 1};
        glGetFloatv(GL_LIGHT_MODEL_AMBIENT, amb);
        float up = mix(1.15f, 1.7f, L.night), a[4] = {amb[0] * up, amb[1] * up, amb[2] * up, 1};
        glLightfv(GL_LIGHT0, GL_DIFFUSE, s);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, a);
    }
    glPushMatrix();
    placeCar(c);
    V3 paint = c.health <= 0 ? V3(.10f, .10f, .10f) : c.paint;
    bool roof = hasCarModel(c.type) || c.type == C_BUS;
    lit(true, roof ? dim * mix(1.f, 2.4f, L.night) : 1);
    if (c.type != C_BUS) drawCarBody(c.type, paint, isBike(c.type) ? bikeSteer(c.steerNow, c.speed()) : c.steerNow * .5f, c.wheel, -1);
    static float wiped = 0;
    if (G.rain > .05f || wiped > .06f) wiped = wipeAngle(G.time);
    Gauges g = {G.mode == M_PAUSE ? 0 : engineRpm(c), L.night, G.clock, modern ? rearPicture() : classicRear, wiped, G.rain > .05f};
    drawCockpit(c, g);
    if (havePeople()) {
        Gait b;
        b.clock = G.time * .6f;
        V3 eye = driverEye(c.type);
        if (openRide(c.type)) {  // as everyone else sees the driver
            b = riderGait(c);
            V3 at = riderAt(c);
            glTranslatef(at.x, at.y, at.z);
            float size = riderSize(c.type);
            glScalef(size, size, size);
            drawBody(p.look, b, V3(), 0, 0, &c, false, true);
        } else if (hasCabin(c.type)) {
            b.act = ACT_DRIVE;
            b.lean = .02f;
            V3 at = eye - headOf(p.look, b) - V3(0, .02f, .09f);
            gripWheel(c, b.grip, b.pedals);
            b.pedals = b.pedals - at;
            b.grips = true;
            for (int k = 0; k < 2; k++) b.grip[k] = b.grip[k] - at;
            drawBody(p.look, b, at, 0, 0, &c, false, true);
        }
    }
    glPopMatrix();
    lit(true);
    if (!modern) {
        glLightfv(GL_LIGHT0, GL_DIFFUSE, sun);
        glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    }
    nearLens(false);
}
static void drawShadows(const Light &L) {
    V3 s(-L.dir.x / L.dir.y, 0, -L.dir.z / L.dir.y);
    float l = len(s);
    if (l > 2.6f) s = s * (2.6f / l);
    float dark = mix(.20f, .46f, L.day) * (1 - .75f * greySky());
    glDisable(GL_LIGHTING);
    glColorMask(0, 0, 0, 0);
    glDepthMask(0);
    glDepthFunc(GL_ALWAYS);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    drawShadowsStatic(view, s);
    float m[16] = {1, 0, 0, 0, s.x, 0, s.z, 0, 0, 0, 1, 0, 0, .15f, 0, 1};
    glPushMatrix();
    glMultMatrixf(m);
    drawActors(PASS_SHADOW, view);
    if (cityOn) airportDraw(view, 0, G.time, true);
    glPopMatrix();
    glColorMask(1, 1, 1, 1);
    glStencilFunc(GL_EQUAL, 1, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    glDisable(GL_FOG);
    glEnable(GL_BLEND);
    glMatrixMode(GL_PROJECTION);
    glPushMatrix();
    glLoadIdentity();
    glMatrixMode(GL_MODELVIEW);
    glPushMatrix();
    glLoadIdentity();
    glColor4f(.04f, .06f, .14f, dark);
    glBegin(GL_QUADS);
    glVertex2f(-1, -1);
    glVertex2f(1, -1);
    glVertex2f(1, 1);
    glVertex2f(-1, 1);
    glEnd();
    glPopMatrix();
    glMatrixMode(GL_PROJECTION);
    glPopMatrix();
    glMatrixMode(GL_MODELVIEW);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_FOG);
}
static void groundGlow(V3 c, V3 f, float len_, float wid) {
    V3 r(f.z, 0, -f.x);
    V3 a = c - r * wid, b = c + r * wid, d = c + f * len_ + r * wid, e = c + f * len_ - r * wid;
    glTexCoord2f(0, 0);
    glVertex3f(a.x, .15f, a.z);
    glTexCoord2f(1, 0);
    glVertex3f(b.x, .15f, b.z);
    glTexCoord2f(1, 1);
    glVertex3f(d.x, .15f, d.z);
    glTexCoord2f(0, 1);
    glVertex3f(e.x, .15f, e.z);
}
static float beamShare(const Car &c) {  // in a queue the beams overlap, so each one adds less
    V3 f = fwdOf(c.yaw);
    float x = c.x + f.x * 14, z = c.z + f.z * 14, sum = 1;
    for (const Car &o : G.cars) {
        if (&o == &c || !o.active || std::fabs(o.x - c.x) > 60 || std::fabs(o.z - c.z) > 60 || !headsOn(o)) continue;
        V3 g = fwdOf(o.yaw);
        sum += .75f * clampf(1.6f - dist2d(x, z, o.x + g.x * 14, o.z + g.z * 14) / 16, 0, 1);
    }
    return 1 / sum;
}
static bool headlightsShow(const Light &L) {  // after dark, or by day when the player has switched them on
    return L.night > .1f || (G.pl.car >= 0 && G.cars[G.pl.car].lights == 1);
}
static void drawGroundLight(const Light &L) {
    float black[4] = {0, 0, 0, 1}, fog[4];
    glGetFloatv(GL_FOG_COLOR, fog);
    glFogfv(GL_FOG_COLOR, black);
    useTex(tex[T_GLOW]);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    float k = quality == Q_CLASSIC ? 1 : .45f;  // the shaders add bloom on top
    if (L.night > .03f) drawLampPools(view, L.night * (.4f + .6f * k));
    glBegin(GL_QUADS);
    for (const Car &c : G.cars) {
        if (!c.active || !visible(view, c.x, c.z, 20) || dist2d(c.x, c.z, view.eye.x, view.eye.z) > 260) continue;
        V3 f = fwdOf(c.yaw), o(c.x, 0, c.z);
        if (c.occupied && c.health > 0 && c.stall <= 0 && c.y < 1) {
            if (L.night > .1f && (headsOn(c) || c.brakeLight)) {
                float back = c.brakeLight ? .55f : .22f;
                glColor4f(1, .12f, .08f, back * L.night * k);
                groundGlow(o - f * (SPEC[c.type].halfL - .3f), f * -1, c.brakeLight ? 5.f : 3.5f, 2.f);
            }
            if (sirenOn(c)) {
                if (std::fmod(G.time, .44f) < .22f)
                    glColor4f(1, .08f, .05f, .5f * k);
                else
                    glColor4f(.08f, .25f, 1, .6f * k);
                groundGlow(o - f * 7, f, 14, 7);
            }
        }
    }
    glEnd();
    if (headlightsShow(L))
        for (const Car &c : G.cars)
            if (c.active && headPower(c, L.night) > .1f && c.y < .5f && visible(view, c.x, c.z, 36) && dist2d(c.x, c.z, view.eye.x, view.eye.z) < 260)
                drawBeam(c, headPower(c, L.night) * beamShare(c) * (quality == Q_CLASSIC ? .50f : c.ai == AI_PLAYER ? .32f : .14f), .15f);
    useTex(tex[T_GLOW]);
    if (G.goal.on && G.mode == M_PLAY && G.goal.targetCar < 0) {
        float r = 4.2f + .3f * std::sin(G.time * 4);
        glColor4f(1, .68f, .2f, .9f);
        glBegin(GL_QUADS);
        groundGlow(G.goal.pos - V3(0, 0, r * 1.3f), V3(0, 0, 1), r * 2.6f, r * 1.3f);
        glEnd();
    }
    glFogfv(GL_FOG_COLOR, fog);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    useTex(0);
}
static void beam(V3 p, float base, V3 c) {  // a column of light over a target
    float d = dist2d(p.x, p.z, view.eye.x, view.eye.z), w = 1.1f + d * .004f;
    for (int k = 0; k < 14; k++) {
        float a = k * 2 * PI / 14, b = (k + 1) * 2 * PI / 14, t = 9 + d * .16f;
        glBegin(GL_QUADS);
        glColor4f(c.x, c.y, c.z, .34f);
        glVertex3f(p.x + std::cos(a) * w, base, p.z + std::sin(a) * w);
        glVertex3f(p.x + std::cos(b) * w, base, p.z + std::sin(b) * w);
        glColor4f(c.x, c.y, c.z, 0);
        glVertex3f(p.x + std::cos(b) * w, base + t, p.z + std::sin(b) * w);
        glVertex3f(p.x + std::cos(a) * w, base + t, p.z + std::sin(a) * w);
        glEnd();
    }
}
static void drawTransparent(const Light &L) {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(0);
    fx(1, true);
    useTex(tex[T_SMOKE]);
    glBegin(GL_QUADS);
    for (const Particle &p : G.parts)
        if (!p.add) billboard(p.p, p.size, p.color * (.45f + .55f * L.day), .55f * p.life / p.max, view.right, view.up);
    glEnd();
    glDisable(GL_FOG);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    useTex(tex[T_GLOW]);
    fx(modern ? 2.6f : 1, true);
    drawPropGlows(view, G.time, L.night);
    glBegin(GL_QUADS);
    for (const Particle &p : G.parts)
        if (p.add) billboard(p.p, p.size * 1.6f, p.color, p.life / p.max, view.right, view.up);
    for (const Car &c : G.cars) {
        if (!c.active || c.health <= 0 || (!c.occupied && c.stall <= 0) || !visible(view, c.x, c.z, 4)) continue;
        const CarSpec &s = SPEC[c.type];
        V3 r = rightOf(c.yaw), o(c.x, c.y, c.z);
        float halo = quality == Q_CLASSIC ? 1 : .6f;  // bloom widens it again
        if (inCabin() && &c == &G.cars[G.pl.car]) continue;
        drawLampHalos(c, L.night, view, halo, quality == Q_CLASSIC ? 1 : .32f);
        if (sirenOn(c)) {
            bool k = std::fmod(G.time, .44f) < .22f;
            billboard(o + r * (k ? .3f : -.3f) + fwdOf(c.yaw) * .25f + V3(0, s.height + .14f, 0), 1.3f * halo,
                      k ? V3(1, .10f, .06f) : V3(.12f, .3f, 1), .9f, view.right, view.up);
        }
    }
    glEnd();
    if (headlightsShow(L))  // on flyovers the light has to follow the deck
        for (const Car &c : G.cars)
            if (c.active && headPower(c, L.night) > .1f && c.y >= .5f && visible(view, c.x, c.z, 36) && dist2d(c.x, c.z, view.eye.x, view.eye.z) < 160)
                drawBeam(c, headPower(c, L.night) * beamShare(c) * (quality == Q_CLASSIC ? .50f : .06f), .10f);
    useTex(0);
    if (G.goal.on && G.mode == M_PLAY) beam(G.goal.pos, opOn() ? G.goal.pos.y + (op.kind == OP_ESCORT || (op.kind == OP_CASE && op.role == 0) ? 2.6f : 0) : G.goal.targetCar >= 0 ? 2.4f : 0, V3(1, .66f, .2f));
    if (opOn() && G.mode == M_PLAY)
        for (V3 m : op.marks) {
            m = m - V3(originX, 0, originZ);
            if (dist2d(m.x, m.z, G.goal.pos.x, G.goal.pos.z) > 3) beam(m, m.y, op.kind == OP_RACE ? V3(.8f, .9f, 1) * .45f : V3(.25f, .85f, .8f));
        }
    if (G.gps.on && G.mode == M_PLAY) beam(G.gps.pos, G.gps.pos.y, V3(.62f, .32f, 1));
    fx(9, true);
    for (const Bolt &b : G.bolts) {
        if (b.bullet) {
            glLineWidth(1.6f);
            glBegin(GL_LINES);
            glColor4f(1, .85f, .5f, 0);
            glVertex3f(b.a.x, b.a.y, b.a.z);
            glColor4f(1, .88f, .6f, clampf(b.t * 11, 0, .8f));
            glVertex3f(b.b.x, b.b.y, b.b.z);
            glEnd();
            continue;
        }
        for (int pass = 0; pass < 3; pass++) {
            glLineWidth(pass == 0 ? 7.f : 2.f);
            if (pass)
                glColor4f(.85f, 1, 1, b.t * 4.5f);
            else
                glColor4f(.25f, .8f, 1, b.t * 2);
            glBegin(GL_LINE_STRIP);
            for (int i = 0; i <= 12; i++) {
                V3 p = mix(b.a, b.b, i / 12.f);
                if (i && i < 12) p = p + V3(rng.range(-.22f, .22f), rng.range(-.22f, .22f), rng.range(-.22f, .22f));
                glVertex3f(p.x, p.y, p.z);
            }
            glEnd();
        }
    }
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    fx(1, false);
    if (G.rain > .03f) {
        const Car *own = inCabin() && !lookingBack ? &G.cars[G.pl.car] : 0;
        if (own && (own->type == C_RICKSHAW || isBike(own->type))) own = 0;
        if (own) {
            nearLens(true);
            useTex(tex[T_GLOW]);
            drawDrops(*own, G.time, G.rain);
            useTex(0);
            nearLens(false);
        }
        V3 ax = own ? rightOf(own->yaw) : V3(), az = own ? fwdOf(own->yaw) : V3();
        glLineWidth(1);
        glBegin(GL_LINES);
        int n = (int)(1100 * G.rain);
        for (int i = 0; i < n; i++) {
            Rng g(i + 1);
            g.next();
            float x = g.range(-16, 16), z = g.range(-16, 16),
                  y = std::fmod(g.range(0, 14) - G.time * 17 + 14000, 14.f) - 4;
            V3 q = view.eye + view.fwd * 9 + V3(x, y, z);
            if (own) {  // the roof keeps it out
                float a = (q.x - own->x) * ax.x + (q.z - own->z) * ax.z, b = (q.x - own->x) * az.x + (q.z - own->z) * az.z;
                const CarSpec &s = SPEC[own->type];
                if (std::fabs(a) < s.halfW && std::fabs(b) < s.halfL && q.y < own->y + s.height) continue;
            }
            glColor4f(.75f, .84f, .92f, .10f);
            glVertex3f(q.x + .05f, q.y + .55f, q.z);
            glColor4f(.80f, .88f, .95f, .38f);
            glVertex3f(q.x, q.y, q.z);
        }
        glEnd();
    }
    glDepthMask(1);
    glDisable(GL_BLEND);
}
// ---------- passes for the shader renderer ----------
static void drawSkids() {
    glBegin(GL_QUADS);
    for (const Skid &s : G.skids) {
        glColor4f(.04f, .04f, .05f, .55f * clampf(s.t / 6, 0, 1));
        const V3 *v = &s.a;
        for (int i = 0; i < 4; i++) glVertex3f(v[i].x, .02f, v[i].z);
    }
    glEnd();
}
static void drawContact() {  // the soft dark patch under every car, it keeps them on the ground in the shade too
    glBegin(GL_QUADS);
    for (const Car &c : G.cars) {
        if (!c.active || c.type == C_RICKSHAW || !visible(view, c.x, c.z, 4) || dist2d(c.x, c.z, view.eye.x, view.eye.z) > 140) continue;
        const CarSpec &s = SPEC[c.type];
        V3 f = fwdOf(c.yaw), r = rightOf(c.yaw), o(c.x, c.y + .025f, c.z);
        float w = isBike(c.type) ? .12f : s.halfW, X[4] = {-w - .30f, -w * .72f, w * .72f, w + .30f},
              Z[4] = {-s.halfL - .30f, -s.halfL * .82f, s.halfL * .82f, s.halfL + .30f};
        for (int i = 0; i < 3; i++)
            for (int j = 0; j < 3; j++) {
                bool turn = (i == 0) == (j == 0);  // corner patches fold along the diagonal that keeps them round
                for (int k = 0; k < 4; k++) {
                    int q = turn ? k : (k + 1) % 4, a = i + (q == 1 || q == 2), b = j + (q > 1);
                    glColor4f(.01f, .01f, .015f, a % 3 && b % 3 ? .78f : 0.f);
                    V3 p = o + r * X[a] + f * (Z[b]) + V3(0, -std::sin(c.pitch) * Z[b], 0);
                    glVertex3f(p.x, p.y, p.z);
                }
            }
    }
    glEnd();
}
static void passGround(const View &v, bool counting) {
    if (v.eye.y < -.05f) return;  // down in an underpass all of it lies behind the walls
    drawSea(G.time);
    if (!counting) drawShallows();
    drawGround(v);
}
static void passHoles(const View &v) {
    if (cityOn && v.eye.y > -.05f) cityDrawHoles(v);
}
static void passMarks(const Light &L) {
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_BLEND);
    glDepthMask(0);
    fx(1, true);
    useTex(0);
    drawSkids();
    drawContact();
    fx(.42f, true);
    drawGroundLight(L);
}
static void passSolids(const View &v, Pass pass) {
    lit(false);
    drawDetails(v);
    lit(true);
    drawProps(v, G.time);
    if (cityOn) airportDraw(v, lightNow().night, G.time, pass == PASS_SHADOW, pass == PASS_MAIN ? insidePlane() : -1);
    drawActors(pass, v);
}
static void passGlows(const Light &L) {
    useTex(0);
    drawSigns(view, L.night);
    drawGunShopSigns(view, L.night);
    drawTransparent(L);
}
static void queueLights(const Light &L) {
    if (L.night > .05f) {
        for (const Prop &p : lamps) {
            if (p.fall > 0 || dist2d(p.x, p.z, view.eye.x, view.eye.z) > 110) continue;
            V3 f = fwdOf(p.yaw);
            if (p.kind)
                pointLight(V3(p.x, p.y + 8.6f, p.z), 34, V3(1, .88f, .68f), 4.4f * L.night);
            else
                pointLight(V3(p.x + f.x * 1.75f, p.y + 6.1f, p.z + f.z * 1.75f), 24, V3(1, .74f, .42f), 2.6f * L.night);
        }
        for (const Car &c : G.cars) {
            if (!c.active || !c.occupied || c.health <= 0 || c.stall > 0) continue;
            if (dist2d(c.x, c.z, view.eye.x, view.eye.z) > 70) continue;
            V3 f = fwdOf(c.yaw);
            if (headsOn(c)) pointLight(V3(c.x + f.x * 5, c.y + 1.f, c.z + f.z * 5), 10, V3(1, .93f, .80f), .42f * headPower(c, L.night));
            if (headsOn(c)) pointLight(V3(c.x + f.x * 11, c.y + 1.3f, c.z + f.z * 11), 15, V3(1, .93f, .80f), .50f * headPower(c, L.night));
            if (c.brakeLight) pointLight(V3(c.x - f.x * 3.2f, c.y + .8f, c.z - f.z * 3.2f), 6, V3(1, .10f, .06f), .22f * L.night);
        }
    }
    if (G.heat > 0 || online())
        for (const Car &c : G.cars)
            if (c.active && sirenOn(c) && dist2d(c.x, c.z, view.eye.x, view.eye.z) < 80) {
                bool k = std::fmod(G.time, .44f) < .22f;
                pointLight(V3(c.x, c.y + 2, c.z), 20, k ? V3(1, .10f, .06f) : V3(.12f, .3f, 1), 1.f);
            }
}
static void shineAhead(const Light &L) {  // the player's headlights on people, cars and trees in the classic look
    if (G.pl.car < 0) return;
    const Car &c = G.cars[G.pl.car];
    float power = headPower(c, L.night);
    if (power < .1f) return;
    V3 f = fwdOf(c.yaw), p = V3(c.x, c.y + .8f, c.z) + f * (SPEC[c.type].halfL + .3f);
    float pos[4] = {p.x, p.y, p.z, 1}, dir[3] = {f.x, -.02f, f.z}, k = 1.5f * power, dif[4] = {k, k * .95f, k * .82f, 1};
    glLightfv(GL_LIGHT1, GL_POSITION, pos);
    glLightfv(GL_LIGHT1, GL_SPOT_DIRECTION, dir);
    glLightfv(GL_LIGHT1, GL_DIFFUSE, dif);
    glLightf(GL_LIGHT1, GL_SPOT_CUTOFF, 38);
    glLightf(GL_LIGHT1, GL_SPOT_EXPONENT, 9);
    glLightf(GL_LIGHT1, GL_LINEAR_ATTENUATION, .05f);
    glLightf(GL_LIGHT1, GL_QUADRATIC_ATTENUATION, .002f);
    glEnable(GL_LIGHT1);
}
// Tells the renderer where the nearest cars and people were a frame ago, so that they stay sharp while they move.
struct Was {
    V3 at;
    float yaw;
    int frame;
};
static std::map<const void *, Was> was;
static void queueMovers() {
    static int frameNo = 0;
    struct Near {
        float d;
        const void *who;
        V3 at, half;
        float yaw;
    };
    std::vector<Near> all;
    frameNo++;
    for (const Car &c : G.cars) {
        float d = dist2d(c.x, c.z, view.eye.x, view.eye.z);
        const CarSpec &s = SPEC[c.type];
        Near n = {d, &c, V3(c.x, c.y, c.z), V3(s.halfW + .25f, s.height + .25f, s.halfL + .15f), c.yaw};
        if (c.active && d < 60 && visible(view, c.x, c.z, 4)) all.push_back(n);
    }
    for (const Ped &p : G.peds) {
        float d = dist2d(p.x, p.z, view.eye.x, view.eye.z);
        Near n = {d + 4, &p, V3(p.x, p.y + sole(), p.z), V3(.5f, 2, .5f), p.yaw};
        if (p.active && d < 25 && visible(view, p.x, p.z, 2)) all.push_back(n);
    }
    for (int i = 0; i < NET_MAX; i++) {
        const Mate &m = mates[i];
        if (!isMate(i) || m.car >= 0 || m.fly >= 0) continue;
        float d = dist2d(m.x, m.z, view.eye.x, view.eye.z);
        Near n = {d + 2, &m, V3(m.x, m.y + .12f, m.z), V3(.5f, 2, .5f), m.yaw};
        if (d < 40 && visible(view, m.x, m.z, 2)) all.push_back(n);
    }
    if (G.pl.car < 0 && G.fly < 0) {
        Near n = {0, &G.pl, V3(G.pl.x, G.pl.y + .12f, G.pl.z), V3(.5f, 2, .5f), G.pl.yaw};
        all.push_back(n);
    }
    std::sort(all.begin(), all.end(), [](const Near &a, const Near &b) { return a.d < b.d; });
    for (size_t i = 0; i < all.size(); i++) {
        const Near &n = all[i];
        Was &w = was[n.who];
        if (i < 8 && w.frame == frameNo - 1 && dist2d(w.at.x, w.at.z, n.at.x, n.at.z) < 6)
            movingBox(n.at, n.yaw, w.at, w.yaw, n.half);
        w.at = n.at;
        w.yaw = n.yaw;
        w.frame = frameNo;
    }
}
static void lookBehind(bool on) {
    static View ahead;
    if (on) ahead = view;
    view = on ? rearLook : ahead;
    lookingBack = on;
}
static bool hasMirror() { return inCabin() && G.mode != M_TITLE && hasCarModel(G.cars[G.pl.car].type); }
static void classicWorld(const Light &L, int w, int h, float angle, float wide);
static void renderWorld() {
    peopleFrame();
    Light L = lightNow();
    if (quality != Q_CLASSIC) {
        queueLights(L);
        queueMovers();
        ScenePasses p = {drawSky, passGround, passMarks, passHoles, passSolids, drawOwn, lookBehind, passGlows};
        renderModern(L, view, G.mode == M_TITLE ? 50 : fov, winW, winH, G.time, G.rain, p, hasMirror() ? &rearLook : 0);
        if (quality != Q_CLASSIC) return;
    }
    if (!hasMirror())
        classicRear = 0;
    else {
        static GLuint picture = 0;
        static int turn = 0;
        const int W = std::min(448, winW), H = std::min(112, winH);
        if (!picture) glGenTextures(1, &picture);
        if (!classicRear || ++turn % 2 == 0) {  // drawn in a corner first, then the real picture goes over it
            lookBehind(true);
            classicWorld(L, W, H, REAR_FOV, REAR_WIDE);
            lookBehind(false);
            glBindTexture(GL_TEXTURE_2D, picture);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, 0, 0, W, H, 0);
            glBindTexture(GL_TEXTURE_2D, 0);
            classicRear = picture;
        }
    }
    classicWorld(L, winW, winH, G.mode == M_TITLE ? 50 : fov, (float)winW / winH);
}
static void classicWorld(const Light &L, int w, int h, float angle, float wide) {
    lineScale = h / 720.f;
    glViewport(0, 0, w, h);
    glClearColor(L.horizon.x, L.horizon.y, L.horizon.z, 1);
    glDepthMask(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(angle, wide, .25, 3600);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    V3 t = view.eye + view.fwd;
    gluLookAt(view.eye.x, view.eye.y, view.eye.z, t.x, t.y, t.z, view.up.x, view.up.y, view.up.z);
    drawSky(L);
    float pos[4] = {L.dir.x, L.dir.y, L.dir.z, 0}, dif[4] = {L.sun.x, L.sun.y, L.sun.z, 1},
          amb[4] = {L.amb.x, L.amb.y, L.amb.z, 1}, zero[4] = {0, 0, 0, 1},
          fogc[4] = {L.horizon.x, L.horizon.y, L.horizon.z, 1};
    glLightfv(GL_LIGHT0, GL_POSITION, pos);
    glLightfv(GL_LIGHT0, GL_DIFFUSE, dif);
    glLightfv(GL_LIGHT0, GL_AMBIENT, zero);
    glLightModelfv(GL_LIGHT_MODEL_AMBIENT, amb);
    glEnable(GL_LIGHTING);
    glEnable(GL_LIGHT0);
    glColorMaterial(GL_FRONT_AND_BACK, GL_AMBIENT_AND_DIFFUSE);
    glEnable(GL_COLOR_MATERIAL);
    glEnable(GL_NORMALIZE);
    glShadeModel(GL_SMOOTH);
    glEnable(GL_FOG);
    glFogi(GL_FOG_MODE, GL_LINEAR);
    glFogfv(GL_FOG_COLOR, fogc);
    glFogf(GL_FOG_START, view.fogStart);
    glFogf(GL_FOG_END, view.fogEnd);
    glHint(GL_FOG_HINT, GL_NICEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(0);
    drawSea(G.time);
    glDepthMask(1);
    if (view.eye.y > -.05f) drawGround(view);  // the ground is painted back to front, so markings never flicker
    if (cityOn && view.eye.y > -.05f) cityDrawHoles(view);
    glDisable(GL_LIGHTING);
    glDepthMask(0);
    glEnable(GL_BLEND);
    drawSkids();
    drawContact();
    if (!lookingBack) drawShadows(L);
    drawGroundLight(L);
    glDisable(GL_BLEND);
    glDepthMask(1);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_LIGHTING);
    drawBuildings(view, L.night);
    shineAhead(L);
    drawProps(view, G.time);
    if (cityOn) airportDraw(view, L.night, G.time, false, insidePlane());
    drawActors(lookingBack ? PASS_MIRROR : PASS_MAIN, view);
    glDisable(GL_LIGHT1);
    if (!lookingBack) drawOwn();
    drawTransparent(L);
}
static void updateSound() {
    SoundScene s;
    std::memset(&s, 0, sizeof s);
    const Player &p = G.pl;
    s.paused = G.mode == M_TITLE || (!online() && (G.mode == M_PAUSE || bigMap || placeMenu >= 0));
    s.driving = p.car >= 0;
    if (s.driving) {
        const Car &c = G.cars[p.car];
        s.engine = c.type;
        s.speed = c.speed();
        s.throttle = c.stall > 0 ? 0 : std::fabs(c.throttle);
        s.rpm = engineRpm(c);
        V3 r = rightOf(c.yaw);
        s.skid = c.y < .2f ? clampf((std::fabs(c.vx * r.x + c.vz * r.z) - 2.5f) / 6, 0, 1) : 0;
    }
    float nearest = 999;
    for (const Car &c : G.cars) {
        if (!c.active) continue;
        float d = dist2d(c.x, c.z, p.x, p.z);
        if (sirenOn(c) && c.health > 0) nearest = std::min(nearest, d);
        if (c.ai == AI_TRAFFIC && d < 60) s.traffic += (1 - d / 60) * clampf(c.speed() / 12, 0, 1) * .35f;
    }
    s.traffic = std::min(1.f, s.traffic);
    s.siren = nearest < 200 ? 1 / (1 + nearest * .05f) : 0;
    s.rain = G.rain;
    float edge = std::max(std::max(-p.x, p.x - CITY), std::max(-p.z, p.z - CITY));
    s.sea = cityOn ? 0 : smooth(-90, 55, edge);
    s.night = lightNow().night;
    s.jet = cityOn ? airportNoise(p.x, p.z, s.jetPan) : 0;
    if (G.fly >= 0) {
        s.jet = std::max(s.jet, .16f + (ownEyes() ? .50f : .80f) * flyers[G.fly].thrust);
        s.speed = std::fabs(flyers[G.fly].speed) * .22f;
        s.jetPan = 0;
    }
    soundScene(s);
}
// Steps the graphics down once if the computer can't keep up. G changes it back.
static void watchSpeed() {
    static int since = 0, frames = 0, slow = 0;
    static bool done = false;
    int now = glutGet(GLUT_ELAPSED_TIME);
    if (done || quality == Q_CLASSIC || G.mode != M_PLAY || now - since > 1000 * 20) {
        since = now;
        frames = 0;
        return;
    }
    frames++;
    if (now - since < 4000) return;
    float fps = frames * 1000.f / (now - since);
    since = now;
    frames = 0;
    slow = fps > 24 ? 0 : slow + 1;
    if (slow < 2) return;  // one slow moment is only loading
    slow = 0;
    quality = quality == Q_FULL ? Q_FAST : Q_CLASSIC;
    if (quality == Q_CLASSIC) done = true;
    G.note = quality == Q_FAST ? "Graphics set to fast. G changes it" : "Graphics set to classic. G changes it";
    G.noteTime = 5;
}
static const char *SETTINGS = "portcalder-settings.sav";
static void loadSettings() {
    char name[32];
    int v;
    if (FILE *f = std::fopen(SETTINGS, "r")) {
        while (std::fscanf(f, "%31s %d", name, &v) == 2) {
            if (!std::strcmp(name, "limit60")) limit60 = v != 0;
            if (!std::strcmp(name, "fullscreen")) fullscreen = v != 0;
            if (!std::strcmp(name, "weather") && v >= 0 && v < W_KINDS) setWeather(v);
            if (!std::strcmp(name, "viewwalk")) G.viewWalk = v == VIEW_FIRST ? VIEW_FIRST : VIEW_THIRD;
            if (!std::strcmp(name, "viewdrive") && v >= 0 && v <= VIEW_FIRST) G.viewDrive = v;
        }
        std::fclose(f);
    }
}
static void saveSettings() {
    if (FILE *f = std::fopen(SETTINGS, "w")) {
        std::fprintf(f, "limit60 %d\nfullscreen %d\nweather %d\nviewwalk %d\nviewdrive %d\n", (int)limit60, (int)fullscreen, weather, G.viewWalk, G.viewDrive);
        std::fclose(f);
    }
}
// The player's name and the last address, for playing online.
static const char *ONLINE_FILE = "portcalder-online.sav";
static std::string netSaved;
static void loadNet() {
    char line[80];
    std::string *to[] = {&netMenu.name, &netMenu.address};
    if (FILE *f = std::fopen(ONLINE_FILE, "r")) {
        for (std::string *t : to) {
            if (!std::fgets(line, sizeof line, f)) break;
            for (char *c = line; *c && t->size() < 40; c++)
                if (*c >= 32 && *c < 127) *t += *c;
        }
        std::fclose(f);
    }
    if (netMenu.name.size() > 14) netMenu.name.resize(14);
    netSaved = netMenu.name + "\n" + netMenu.address;
}
static void saveNet() {
    std::string now = netMenu.name + "\n" + netMenu.address;
    if (now == netSaved) return;
    netSaved = now;
    if (FILE *f = std::fopen(ONLINE_FILE, "w")) {
        std::fprintf(f, "%s\n", now.c_str());
        std::fclose(f);
    }
}
static double seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}
static void countFrames() {  // twice a second
    static int frames = 0;
    static double since = 0;
    double now = seconds();
    frames++;
    if (now - since < .5) return;
    float fps = frames / (now - since), ms = gpuMs();
    char b[96] = "";
    int rows = quality == Q_CLASSIC ? winH : sceneHeight();
    if (showSpeed && ms > 0)
        std::snprintf(b, sizeof b, "%.0f fps   GPU %.1f ms, %.0f%% busy   %d lines", fps, ms, std::min(100.f, ms * fps / 10), rows);
    else if (showSpeed)
        std::snprintf(b, sizeof b, "%.0f fps", fps);
    speedText = b;
    frames = 0;
    since = now;
}
static void display() {
    if (botMode && quiet) return;
    watchSpeed();
    countFrames();
    gpuTimer(true);
    renderWorld();
    drawHud(winW, winH, bigMap);
    gpuTimer(false);
    glutSwapBuffers();
}

bool onPicture(V3 p, float &x, float &y) {
    V3 d = p - view.eye;
    float z = dot(d, view.fwd), t = std::tan(fov * PI / 360) * z * 2;
    if (z < .6f) return false;
    x = winW / 2.f + dot(d, view.right) / t * winH;
    y = winH / 2.f + dot(d, view.up) / t * winH;
    return x > -50 && x < winW + 50 && y > -50 && y < winH + 50;
}

// ---------- input ----------
static bool captured() {
    return wantMouse && !netMenu.open && opMenu < 0 && G.mode != M_PAUSE && G.mode != M_TITLE && !bigMap && placeMenu < 0 && !botMode;
}
static void landNow();
static void applyCursor() {
    glutSetCursor(captured() ? GLUT_CURSOR_NONE : GLUT_CURSOR_LEFT_ARROW);
    if (captured()) {
        skipWarp = 1;
        glutWarpPointer(winW / 2, winH / 2);
    }
}
static void openPlaces() {
    if (spawnPlaces.empty()) {
        G.note = "This map has no list of places";
        G.noteTime = 3;
        return;
    }
    placeMenu = 0;
    float best = 1e9f;
    for (size_t i = 0; i < spawnPlaces.size(); i++) {  // start at the nearest one
        float d = dist2d(spawnPlaces[i].x, spawnPlaces[i].z, G.pl.x, G.pl.z);
        if (d < best) best = d, placeMenu = (int)i;
    }
    bigMap = false;
    applyCursor();
}
static void choosePlace(int i) {
    placeMenu = -1;
    G.mode = M_PLAY;
    goToPlace(i);
    haveCam = false;
    applyCursor();
}
static void movePlace(int k) {
    int n = (int)spawnPlaces.size();
    if (k == GLUT_KEY_UP || k == GLUT_KEY_DOWN) placeMenu = (placeMenu + (k == GLUT_KEY_UP ? n - 1 : 1)) % n;
    if (k != GLUT_KEY_LEFT && k != GLUT_KEY_RIGHT) return;
    int step = k == GLUT_KEY_LEFT ? n - 1 : 1, i = placeMenu;  // to the top of the next column
    while (spawnPlaces[i].group == spawnPlaces[placeMenu].group) {
        i = (i + step) % n;
        if (i == placeMenu) return;
    }
    while (i > 0 && spawnPlaces[i - 1].group == spawnPlaces[i].group) i--;
    placeMenu = i;
}
static void clearKeys() {  // before the letters go somewhere else
    std::memset(keys, 0, sizeof keys);
    std::memset(special, 0, sizeof special);
    mouseFire = mouseAim = shiftHeld = false;
}
static void openOnline() {
    clearKeys();
    bigMap = false;
    openNetMenu(true);
    applyCursor();
}
static void openMissions(bool on) {
    clearKeys();
    opMenu = on ? opOn() ? 0 : 1 : -1;
    bigMap = false;
    applyCursor();
}
static void chooseMission(int i) {
    if (i < 0 || i >= OP_KINDS || (i > 0) == opOn()) return;
    if (i && playersOn() < OPS[i].least) {
        G.note = "This mission needs at least two players";
        G.noteTime = 3;
        soundPlay(S_CLICK, .5f);
        return;
    }
    openMissions(false);
    opAsk(i);
}
static bool ownTime() {  // online the clock and the weather belong to the host
    if (!online() || hosting()) return true;
    G.note = "Only the host can change the time and the weather";
    G.noteTime = 3;
    return false;
}
static void saveAndQuit() {
    saveNet();
    onlineLeave();
    soundClose();
    std::exit(0);
}
static void changeMap(int by) {
    int n = (int)maps.size();
    if (n < 2) return;
    loadMap((mapNow + by + n) % n);
    newGame();
    haveCam = false;
}
static void chooseWeather(int kind) {
    if (!ownTime()) return;
    setWeather(kind);
    saveSettings();
    G.note = std::string("Weather: ") + WEATHER_NAMES[kind];
    G.noteTime = 3;
}
static void changeView() {  // V: on foot over the shoulder or own eyes; in a car near, far, or from the driver's seat
    static const char *const NAMES[] = {"Camera: third person", "Camera: third person, further away", "Camera: first person"};
    bool ride = G.pl.car >= 0 || G.fly >= 0;
    int &v = ride ? G.viewDrive : G.viewWalk;
    v = ride ? (v + 1) % 3 : VIEW_FIRST - v;
    haveCam = false;
    if (v != VIEW_FIRST) G.camPitch = .16f;
    G.note = NAMES[v];
    G.noteTime = 2.5f;
    saveSettings();
}
// The wheels: weapons while Tab is held, radio stations while Q is. The mouse marks, letting go takes it.
static double wheelSince = 0;
static void openWheel(int kind) {
    if (G.wheel) return;
    G.wheel = kind;
    G.wheelAt = kind == W_GUNS ? G.pl.gun : radioNow();
    G.wheelPull = V3();
    wheelSince = seconds();
}
static void closeWheel(int kind) {
    if (G.wheel != kind) return;
    G.wheel = 0;
    if (G.mode != M_PLAY) return;
    bool tap = seconds() - wheelSince < .22 && len(G.wheelPull) < 12;  // a short press takes the next one
    if (kind == W_GUNS) {
        if (tap)
            nextGun(1);
        else
            pickGun(G.wheelAt);
        return;
    }
    if (tap)
        radioNext();
    else
        radioSet(G.wheelAt);
    G.note = radioName();
    G.noteTime = 3;
}
static int wheelParts() { return G.wheel == W_GUNS ? (int)G_KINDS : RADIO_KINDS; }
static void pullWheel(float dx, float dy) {
    G.wheelPull = G.wheelPull + V3(dx, dy, 0) * (1 / screenScale);
    float l = len(G.wheelPull);
    if (l > 90) G.wheelPull = G.wheelPull * (90 / l);
    if (l < 22) return;
    int n = wheelParts();
    G.wheelAt = ((int)std::floor(std::atan2(G.wheelPull.x, -G.wheelPull.y) / (2 * PI) * n + .5f) + n) % n;
}
// While Ctrl is held the letters arrive as control codes.
static unsigned char plainKey(unsigned char k) {
    if (k >= 1 && k <= 26 && k != 8 && k != 9 && k != 13 && (glutGetModifiers() & GLUT_ACTIVE_CTRL)) k += 'a' - 1;
    return (unsigned char)std::tolower(k);
}
static bool capsHeld() {  // GLUT does not report this key
#ifdef _WIN32
    return (GetAsyncKeyState(VK_CAPITAL) & 0x8000) && GetForegroundWindow() == WindowFromDC(wglGetCurrentDC());
#else
    return false;
#endif
}
static void keyDown(unsigned char k, int, int) {
    if (netMenu.open || netMenu.writing) {  // these letters are text
#ifdef _WIN32
        if (k == 22) {  // Ctrl+V
            if (OpenClipboard(0)) {
                if (HANDLE h = GetClipboardData(CF_TEXT))
                    if (const char *t = (const char *)GlobalLock(h)) {
                        for (int i = 0; i < 80 && t[i]; i++)
                            if (t[i] > 32) netMenuKey((unsigned char)t[i]);
                        GlobalUnlock(h);
                    }
                CloseClipboard();
            }
            return;
        }
#endif
        netMenuKey(k);
        applyCursor();
        return;
    }
    shiftHeld = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    k = plainKey(k);
    if (opMenu >= 0) {
        if (k == 27 || k == 'o' || k == 'p')
            openMissions(false);
        else if (k == 13 || k == ' ')
            chooseMission(opMenu);
        else if (k >= '1' && k < '0' + OP_KINDS && !opOn())
            chooseMission(k - '0');
        else if ((k == 'w' || k == 's') && !opOn())
            opMenu = 1 + (opMenu - 1 + (k == 's' ? 1 : OP_KINDS - 2)) % (OP_KINDS - 1);
        return;
    }
    keys[k] = true;
    if (k == 'o' && placeMenu < 0 && G.shop < 0) {
        if (online() && G.mode != M_PAUSE)
            openMissions(true);
        else
            openOnline();
        return;
    }
    if (G.mode == M_TITLE) {
        if (k == 'a' || k == 'd') changeMap(k == 'd' ? 1 : -1);
        if (k == 13 || k == ' ') {
            startPlay();
            applyCursor();
        }
        if (k == 27) saveAndQuit();
        return;
    }
    if (placeMenu >= 0) {
        if (k == 13)
            choosePlace(placeMenu);
        else if (k == 27 || k == 'j' || k == 'p') {
            placeMenu = -1;
            applyCursor();
        }
        return;
    }
    if (k == 'j' && G.shop < 0 && (G.mode == M_PLAY || G.mode == M_PAUSE)) {
        openPlaces();
        return;
    }
    if (k == 27 && G.shop >= 0) {
        G.shop = -1;
        return;
    }
    if (G.mode == M_PLAY && k >= '1' && k < '0' + (G.shop >= 0 ? G_KINDS : G_KINDS + 1)) {
        if (G.shop >= 0)
            buyGun(k - '0');
        else
            pickGun(k - '1');
    }
    if (k == 'i' && online()) {
        clearKeys();
        netMenu.writing = true;
        netMenu.line.clear();
        return;
    }
    if (k == 27 || k == 'p') {
        if (bigMap)
            bigMap = false;
        else if (G.mode == M_PAUSE)
            G.mode = M_PLAY;
        else if (G.mode == M_PLAY)
            G.mode = M_PAUSE;
        applyCursor();
    }
    if (k == 'b') chooseWeather((weather + 1) % W_KINDS);
    if (G.mode == M_PAUSE) {
        if (k == 13) {
            G.mode = M_PLAY;
            applyCursor();
        }
        if (k == 'q') saveAndQuit();
        if (k == 'n' && online()) {
            G.note = "Leave the online game first (O)";
            G.noteTime = 3;
        } else if (k == 'n') {
            eraseSave();
            newGame();
            haveCam = false;
            startPlay();
            applyCursor();
        }
        return;
    }
    if (k == 'm') {
        if (bigMap && longMap() && !bigMapWhole)  // the second press shows the whole route
            bigMapWhole = true;
        else {
            bigMap = !bigMap;
            bigMapWhole = false;
        }
        if (bigMap) mapReset();
        mapDrag = false;
        lastClick = -1;
        applyCursor();
    }
    if (bigMap && (k == '+' || k == '=' || k == '-' || k == '_')) mapZoom(k == '-' || k == '_' ? 1.3f : 1 / 1.3f, winW / 2.f, winH / 2.f, winW, winH);
    if (k == 'g' && shaders) {
        quality = (Quality)((quality + 2) % 3);  // classic, fast, full
        static const char *NAMES[] = {"Graphics: full", "Graphics: fast", "Graphics: classic"};
        G.note = NAMES[quality];
        G.noteTime = 3;
    }
    if (k == 'l') {
        limit60 = !limit60;
        screenSync(limit60);
        saveSettings();
        G.note = limit60 ? "60 fps limit on" : "No fps limit";
        G.noteTime = 3;
    }
    if (k == 9 && !bigMap && G.shop < 0 && G.fly < 0) openWheel(W_GUNS);
    if (k == 'q' && !bigMap && G.pl.car >= 0) openWheel(W_RADIO);
    if ((k == '.' || k == ',' || k == '<' || k == '>') && G.pl.car >= 0) {
        radioNext(k == '.' || k == '>' ? 1 : -1);
        G.note = radioName();
        G.noteTime = 3;
    }
    if (k == 13 && G.fly >= 0) landNow();
    if ((k == 'k' || k == 'h') && G.pl.car >= 0 && !G.pl.rides && G.mode == M_PLAY) {
        Car &c = G.cars[G.pl.car];
        if (c.type == C_RICKSHAW)
            G.note = "A rickshaw has no headlights";
        else {
            bool on = c.lights == 1 || (!c.lights && lightNow().night > .1f);
            c.lights = on ? 2 : 1;
            G.note = on ? "Headlights off" : "Headlights on";
            soundPlay(S_CLICK, .5f);
        }
        G.noteTime = 2;
    }
    if (k == 'n' && G.fly >= 0 && G.mode == M_PLAY) {
        G.note = gearKey(flyers[G.fly]);
        G.noteTime = 2.5f;
    }
    if (k == 'v' && !bigMap) changeView();
    if (k == 'u') {
        soundMute(!soundMuted());
        G.note = soundMuted() ? "Sound off" : "Sound on";
        G.noteTime = 2;
    }
    if (k == 'y' && ownTime()) G.clock = std::fmod(G.clock + 2, 24.f);
}
static void keyUp(unsigned char k, int, int) {
    shiftHeld = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    k = plainKey(k);
    keys[k] = false;
    if (k == 9) closeWheel(W_GUNS);
    if (k == 'q') closeWheel(W_RADIO);
}
static void specDown(int k, int, int) {
    if (netMenu.open || opMenu >= 0) {
        int by = k == GLUT_KEY_UP ? -1 : k == GLUT_KEY_DOWN ? 1 : 0;
        if (netMenu.open && by) netMenuMove(by);
        if (opMenu > 0 && by) opMenu = 1 + (opMenu - 1 + by + OP_KINDS - 1) % (OP_KINDS - 1);
        return;
    }
    if (placeMenu >= 0) movePlace(k);
    if (k >= 0 && k < 256) special[k] = true;
    if (G.mode == M_TITLE && (k == GLUT_KEY_LEFT || k == GLUT_KEY_RIGHT)) changeMap(k == GLUT_KEY_RIGHT ? 1 : -1);
    if (k == 0x70 || k == 0x71) shiftHeld = true;
    if (k == GLUT_KEY_F3) showSpeed = !showSpeed;
    if (k == GLUT_KEY_F11) {
        fullscreen = !fullscreen;
        saveSettings();
        if (fullscreen)
            glutFullScreen();
        else {
            glutReshapeWindow((int)(1280 * screenScale), (int)(720 * screenScale));
            glutPositionWindow(80, 60);
        }
    }
}
static void specUp(int k, int, int) {
    if (k >= 0 && k < 256) special[k] = false;
    if (k == 0x70 || k == 0x71) shiftHeld = false;
}
static void hoverPlace(int x, int y) {
    int i = placeMenu >= 0 ? placeAt((float)x, (float)y, winW, winH) : -1;
    if (i >= 0) placeMenu = i;
    i = opMenu >= 0 ? missionAt((float)x, (float)y, winW, winH) : -1;
    if (i >= 0) opMenu = i;
}
static void landNow() {  // and back from the map to the plane, to watch it
    landPlane();
    if (guide.on && bigMap) {
        bigMap = false;
        applyCursor();
    }
}
static void mapMouse(int b, int s, int x, int y) {
    if ((b == 3 || b == 4) && s == GLUT_DOWN) mapZoom(b == 3 ? 1 / 1.2f : 1.2f, (float)x, (float)y, winW, winH);
    if (b != GLUT_LEFT_BUTTON) return;
    if (s != GLUT_DOWN) {
        mapDrag = false;
        mouseFire = false;
        return;
    }
    int k = mapButtonAt((float)x, (float)y, winW, winH);
    if (k >= 0) {
        lastClick = -1;
        if (k < 2)
            mapZoom(k ? 1.4f : 1 / 1.4f, winW / 2.f, winH / 2.f, winW, winH);
        else
            mapCentre();
        return;
    }
    if (landButtonAt((float)x, (float)y, winW, winH)) {
        lastClick = -1;
        landNow();
        return;
    }
    double now = seconds();
    float near = 8 * screenScale;
    bool twice = lastClick >= 0 && now - lastClick < .45 && !mapMoved && std::abs(x - clickX) < near && std::abs(y - clickY) < near;
    lastClick = twice ? -1 : now;
    mapDrag = !twice;
    mapMoved = false;
    clickX = mapX = x;
    clickY = mapY = y;
    if (twice && mapPick((float)x, (float)y, winW, winH)) landNow();
}
static void mouseBtn(int b, int s, int x, int y) {
    bool click = b == GLUT_LEFT_BUTTON && s == GLUT_DOWN;
    if (netMenu.open) {
        int i = netRowAt((float)x, (float)y, winW, winH);
        if (click && i >= 0) {
            netMenu.row = i;
            if (online() || (i != NR_NAME && i != NR_ADDRESS)) netMenuPress(i);
            applyCursor();
        }
        return;
    }
    if (opMenu >= 0) {
        int i = missionAt((float)x, (float)y, winW, winH);
        if (click && i >= 0) chooseMission(i);
        return;
    }
    if (click && (G.mode == M_PAUSE || G.mode == M_TITLE) && placeMenu < 0 && onlineButtonAt((float)x, (float)y, winW, winH)) {
        openOnline();
        return;
    }
    if (placeMenu >= 0) {
        int i = placeAt((float)x, (float)y, winW, winH);
        if (i >= 0 && b == GLUT_LEFT_BUTTON && s == GLUT_DOWN) choosePlace(i);
        return;
    }
    if (bigMap && G.mode != M_PAUSE) {
        mapMouse(b, s, x, y);
        return;
    }
    if (G.mode == M_PAUSE && b == GLUT_LEFT_BUTTON && s == GLUT_DOWN && placesButtonAt((float)x, (float)y, winW, winH)) {
        openPlaces();
        return;
    }
    if (G.mode == M_PAUSE && b == GLUT_LEFT_BUTTON && s == GLUT_DOWN) {
        int kind = weatherButtonAt((float)x, (float)y, winW, winH);
        if (kind >= 0) chooseWeather(kind);
    }
    if (b == GLUT_LEFT_BUTTON) mouseFire = s == GLUT_DOWN && G.mode == M_PLAY;
    if (b == GLUT_RIGHT_BUTTON) mouseAim = s == GLUT_DOWN && G.mode == M_PLAY;
    if ((b == 3 || b == 4) && s == GLUT_DOWN && G.mode == M_PLAY && G.shop < 0) {
        if (G.wheel)
            G.wheelAt = (G.wheelAt + (b == 3 ? -1 : 1) + wheelParts()) % wheelParts();
        else
            nextGun(b == 3 ? -1 : 1);
    }
}
static void mouseMove(int x, int y) {
    hoverPlace(x, y);
    if (bigMap && mapDrag) {
        if (std::max(std::abs(x - clickX), std::abs(y - clickY)) > 5 * screenScale) mapMoved = true;  // a shaky click moves nothing
        if (mapMoved) {
            mapPan((float)(x - mapX), (float)(y - mapY), winW, winH);
            mapX = x;
            mapY = y;
        }
    }
    if (!captured()) return;
    int dx = x - winW / 2, dy = y - winH / 2;
    if (!dx && !dy) return;
    if (skipWarp > 0)
        skipWarp--;
    else if (G.wheel)
        pullWheel((float)dx, (float)dy);
    else {
        G.lockPull -= (std::abs(dx) + std::abs(dy)) * .010f / screenScale;
        float slow = fov < 30 ? .3f : fov < 52 ? .65f : 1;
        slow /= screenScale;  // finer while aiming
        G.camYaw -= dx * .0026f * slow;
        G.camPitch += dy * .0022f * slow;
        lookIdle = 0;
    }
    glutWarpPointer(winW / 2, winH / 2);
}
static Input readInput() {
    Input in;
    in.fwd = (float)keys['w'] - keys['s'];
    in.side = (float)keys['d'] - keys['a'];
    in.pull = (float)special[GLUT_KEY_DOWN] - special[GLUT_KEY_UP];
    if (G.fly >= 0 && !in.side) in.side = (float)special[GLUT_KEY_RIGHT] - special[GLUT_KEY_LEFT];
    if (bigMap) in.pull = 0, in.side = (float)keys['d'] - keys['a'];  // there the arrows move the map
    in.sprint = shiftHeld;
    in.hand = in.jump = keys[' '];
    in.use = keys['e'] && G.pl.car < 0;
    in.horn = keys['e'] && G.pl.car >= 0;
    in.enter = keys['f'];
    in.zap = mouseFire && !G.wheel;
    in.aim = mouseAim;
    in.reload = keys['r'];
    in.sneak = special[0x72];  // left Ctrl
    in.cover = keys['t'];
    in.special = keys['x'] || capsHeld();
    return in;
}
static void step(float dt) {
    if (G.wheel && (G.mode != M_PLAY || bigMap || placeMenu >= 0 || (G.wheel == W_RADIO && G.pl.car < 0))) G.wheel = 0;
    bool busy = G.mode == M_PAUSE || placeMenu >= 0 || netMenu.open || opMenu >= 0;
    if (!online()) {
        if (G.mode == M_PAUSE) moveWeather(dt);  // so that a choice shows at once
        if (bigMap || (busy && !(G.mode == M_TITLE))) return;
    }
    Input in = G.mode == M_TITLE || busy ? Input() : botMode ? botInput() : readInput();
    bool paused = online() && G.mode == M_PAUSE;  // the others play on, and so does the city
    if (paused) G.mode = M_PLAY;
    updateGame(in, dt);
    if (paused && G.mode == M_PLAY) G.mode = M_PAUSE;
    if (cityOn) airportUpdate(G.time);
}
static void nap() {  // one millisecond
#ifdef _WIN32
    Sleep(1);
#else
    usleep(1000);
#endif
}
static void windowStatus(int st) {
    covered = st == GLUT_HIDDEN || st == GLUT_FULLY_COVERED;
}
static void stayNear() {
    V3 before(originX, 0, originZ);
    keepNear();
    V3 d = before - V3(originX, 0, originZ);
    if (len(d) < 1) return;
    view.eye = view.eye + d;
    for (auto &w : was) w.second.at = w.second.at + d;
    mapShift(d);
}
static void frame() {
    static double due = 0;
    double now = seconds(), gap = covered ? .05 : limit60 ? 1 / 60.5 : .002;  // .002: only so that no step is empty
    while (now < due) {
        if (due - now > .0015) nap();
        now = seconds();
    }
    due = std::max(due + gap, now);
    float dt = clampf((float)(now - lastTime), 0, .1f);
    lastTime = now;
    onlinePoll(now);
    stayNear();
    if (cameraMoved()) haveCam = false;
    if (!netMenu.open) saveNet();
    static bool held = false;
    if (held != captured()) applyCursor();
    held = captured();
    int n = std::max(1, (int)std::ceil(dt / .0168f));
    for (int i = 0; i < n; i++) step(dt / n);
    if (bigMap) {
        float m = 700 * dt * screenScale;
        mapPan(m * (special[GLUT_KEY_LEFT] - special[GLUT_KEY_RIGHT]), m * (special[GLUT_KEY_UP] - special[GLUT_KEY_DOWN]), winW, winH);
        G.noteTime -= dt;
    }
    updateCamera(dt);
    updateSound();
    glutPostRedisplay();
}
static void reshape(int w, int h) {
    winW = std::max(1, w);
    winH = std::max(1, h);
}

// Test helpers: --bot plays the jobs without drawing and prints what happened. --shot FILE saves one frame.
static void landTest(int n) {  // guided landings from anywhere, with LANDINGS=20 --bot
    Rng r(5);
    r.next();
    int good = 0;
    for (int i = 0; i < n; i++) {
        Flyer &f = flyers[i % 2];
        f.p = V3(r.range(mapX0 + 700, mapX1 - 700), r.range(120, 1400), r.range(i % 3 ? mapZ1 - 22000 : mapZ0 + 700, mapZ1 - 700));
        if (i % 4 == 3) f.p = airfield.at(r.range(-3000, 3000), r.range(-1500, 1500), r.range(60, 500));
        f.yaw = r.range(-PI, PI);
        f.speed = r.range(85, 160);
        f.air = true;
        f.vy = f.pitch = f.roll = f.steer = f.pull = f.reverse = f.gear = f.flaps = 0;
        f.throttle = f.thrust = .4f;
        V3 from = f.p;
        guideStart(f);
        if (i % 5 == 4) guideSkip(f);
        float hit = 0, power, side, pull, t = 0, off = 0, u = 0;
        bool brake, end = false;
        int e = 0, rounds = 0, phase = 0;
        for (; t < 900 && !end; t += 1 / 60.f) {
            end = !guideStep(f, power, side, pull, brake);
            if (phase == 1 && guide.phase == 0) rounds++;
            phase = guide.phase;
            if (end) break;
            int q = flightStep(f, power, side, pull, brake, 1 / 60.f, hit);
            if (q == F_TOUCH) {
                V3 d = f.p - airfield.o;
                off = dot(d, airfield.v), u = dot(d, airfield.u) * guide.way, e = q;
                std::printf("   touch %.1f m/s down at %.0f m/s\n", hit, f.speed);
            }
            if (q == F_CRASH || q == F_WATER) {
                e = q;
                break;
            }
            if (std::getenv("TRACE") && (int)(t * 60) % 600 == 0) std::printf("   %4.0f s phase %d left %6.0f high %5.0f speed %4.0f vy %5.1f roll %.2f power %.2f\n", t, guide.phase, guide.left, f.p.y, f.speed, f.vy, f.roll, f.throttle);
        }
        bool ok = end && e == F_TOUCH && std::fabs(off) < 12 && onRunway(f.p, 0);
        good += ok;
        std::printf("%2d %s from %.0f %.0f %.0f way %d: event %d after %.0f s, %.1f m beside the line at u %.0f, %d more rounds, stops at %.0f\n", i, ok ? "ok " : "BAD", from.x, from.y, from.z, guide.way, e, t, off, u, rounds, dot(f.p - airfield.o, airfield.u) * guide.way);
        guide.on = false;
    }
    std::printf("%d of %d landed\n", good, n);
}
static void runBot() {
    eraseSave();
    newGame();
    startPlay();
    botMode = quiet = true;
    if (std::getenv("LANDINGS")) return landTest(std::atoi(std::getenv("LANDINGS")));
    if (std::getenv("SEED")) rng = Rng(std::atoi(std::getenv("SEED")));
    if (std::getenv("JOB")) G.mission = std::atoi(std::getenv("JOB")) - 1;
    int last = -9, lastM = -1, fails = 0;
    float t0 = 0;
    Mode lm = M_PLAY;
    int limit = std::getenv("MINUTES") ? std::atoi(std::getenv("MINUTES")) : 45, every = std::getenv("TRACE") ? 300 : 6000;
    int drive = std::getenv("DRIVE") ? std::atoi(std::getenv("DRIVE")) : -1;  // only drives to this place of the list
    if (std::getenv("FROM")) {
        G.pl.car = 0;
        G.cars[0].ai = AI_PLAYER;
        G.cars[0].occupied = true;
        goToPlace(std::atoi(std::getenv("FROM")));
    }  // and starts there, in the car
    for (int i = 0; i < 60 * 60 * limit && G.mission < missionCount(); i++) {
        if (drive >= 0 && drive < (int)spawnPlaces.size()) {
            const SpawnPlace &s = spawnPlaces[drive];
            G.goal.pos = V3(s.x, s.name.find("Padma Bridge") == 0 ? 32 : 0, s.z);
            static bool locked = false;
            if (std::getenv("GPS") && !locked) {
                double t = seconds();
                locked = gpsLock(G.goal.pos, 60);
                std::printf("gps %d to %s: %.0f m in %.1f ms\n", locked, G.gps.name.c_str(), G.gps.metres, (seconds() - t) * 1000);
            }
            static int turn = -1;
            if (locked && (G.gps.turn != turn || !G.gps.on)) {
                turn = G.gps.turn;
                if (G.gps.on) std::printf("   %5.0f s, %6.0f m to go: turn %d in %.0f m onto %s (%d new routes)\n", G.time, G.gps.metres, turn, G.gps.turnIn, G.gps.street.c_str(), G.gps.searches);
            }
            if (locked && !G.gps.on) {
                std::printf("%s\n", G.note.c_str());
                return;
            }
            if (!locked && dist2d(G.pl.x, G.pl.z, s.x, s.z) < 40) {
                std::printf("reached %s after %.0f s, %d shifts of the zero point, %d resets\n", s.name.c_str(), G.time, shifts, botResets);
                return;
            }
        }
        step(1 / 60.f);
        keepNear();
        if (i % every == every - 1) {
            int a = 0, st = 0;
            for (const Car &c : G.cars)
                if (c.active && c.ai == AI_TRAFFIC) {
                    a++;
                    st += c.speed() < .3f;
                }
            std::printf("    .. %.0fs at (%.0f,%.0f) %.0f m/s car %d heat %.1f, goal %.0f m, traffic %d, %d stopped\n", G.time,
                        G.pl.x + originX, G.pl.z + originZ, G.pl.car < 0 ? 0 : G.cars[G.pl.car].speed(), G.pl.car, G.heat, dist2d(G.pl.x, G.pl.z, G.goal.pos.x, G.goal.pos.z), a, st);
        }
        if (G.mode != lm) {
            if (G.mode != M_PLAY)
                std::printf("  [%.0fs] %s at (%.0f,%.0f)\n", G.time, G.mode == M_CAUGHT ? "caught" : "knocked out",
                            G.pl.x, G.pl.z);
            lm = G.mode;
        }
        if (G.step != last || G.mission != lastM) {
            if (last >= 0 && G.step < 0 && G.mission == lastM) {
                fails++;
                std::printf("  [%.0fs] FAILED: %s\n", G.time, G.bannerSub.c_str());
            } else if (G.step >= 0)
                std::printf("[%.0fs] job %d step %d after %.0fs, clock %.0f: %s\n", G.time, G.mission + 1, G.step,
                            G.time - t0, G.missionTimer, G.goal.text.c_str());
            t0 = G.time;
            last = G.step;
            lastM = G.mission;
        }
    }
    int act = 0, stopped = 0;
    for (const Car &c : G.cars)
        if (c.active && c.ai == AI_TRAFFIC) {
            act++;
            stopped += c.speed() < .3f;
        }
    std::printf("RESULT jobs %d/%d, failures %d, time %.0fs, cash $%d, traffic %d (%d stopped), "
                "put back on the street %d times\n", G.mission,
                missionCount(), fails, G.time, G.pl.cash, act, stopped, botResets);
    eraseSave();
}
// --netbot: a copy of the game without a picture that plays online by itself. --host or --join ADDRESS, --name,
// --mission N (0: only walks about), --players N: the host waits for them. RATE=4 plays faster than real time.
static Input netBotInput() {
    Input in;
    Player &p = G.pl;
    static float zap = 0;
    static V3 roam;
    static float roamT = 0;
    zap -= 1 / 60.f;
    if (const char *ride = std::getenv("NETRIDE")) {  // the host drives, the others get in
        static int n = 0;
        n++;
        if (hosting()) {
            if (p.car < 0) return botInput();
            if (n < 60 * 45) return in;
            G.goal.pos = V3(p.x + 300, 0, p.z);
            return n > 60 * 90 ? in : botInput();
        }
        const Mate &m = mates[0];
        if (p.car >= 0) {
            in.enter = n > 60 * std::atoi(ride) && n % 30 == 0;  // and out again
            in.zap = p.gun && n % 20 == 0;
            return in;
        }
        if (!isMate(0) || m.car < 0 || n > 60 * std::atoi(ride)) return in;
        float d = dist2d(m.x, m.z, p.x, p.z);
        G.camYaw = std::atan2(m.x - p.x, m.z - p.z);
        in.fwd = d > 2.4f;
        in.enter = d < 3 && n % 30 == 0;
        return in;
    }
    if (op.phase != 1 || G.mode != M_PLAY) return in;
    bool prey = (op.kind == OP_HUNT && op.role) || (op.kind == OP_CASE && op.role) || (op.kind == OP_BUS && op.role);
    if (prey && std::getenv("NETSTILL")) return in;  // waits to be caught
    if (prey || !G.goal.on) {  // somewhere far away
        V3 r = roam - V3(originX, 0, originZ);
        if ((roamT -= 1 / 60.f) < 0 || dist2d(r.x, r.z, p.x, p.z) < 40) {
            float a = rng.range(0, 6.28f);
            roam = V3(p.x + std::sin(a) * 900 + originX, 0, p.z + std::cos(a) * 900 + originZ);
            roamT = 60;
        }
        G.goal.pos = roam - V3(originX, 0, originZ);
    }
    V3 best;
    float bd = 45;
    int help = -1;
    for (int i = 0; i < NET_MAX; i++) {
        if (!isMate(i)) continue;
        float d = dist2d(mates[i].x, mates[i].z, p.x, p.z);
        if (mates[i].down && !OPS[op.kind].versus && d < 90) help = i;
        if (opHurts(i) && !mates[i].down && d < bd && mates[i].car < 0) bd = d, best = V3(mates[i].x, mates[i].y + 1.2f, mates[i].z);
    }
    for (const Ped &q : G.peds)
        if (q.active && q.foe && q.health > 0 && dist2d(q.x, q.z, p.x, p.z) < bd) bd = dist2d(q.x, q.z, p.x, p.z), best = V3(q.x, q.y + 1.2f, q.z);
    for (const Car &q : G.cars)
        if (q.active && q.ai == AI_FOE && q.health > 0 && dist2d(q.x, q.z, p.x, p.z) < bd) bd = dist2d(q.x, q.z, p.x, p.z), best = V3(q.x, q.y + .8f, q.z);
    bool fight = bd < std::min(44.f, GUNS[p.gun].range - 8) && p.gun && !sightBlocked(p.x, p.z, best.x, best.z), foot = op.kind == OP_GANGS || op.kind == OP_DUEL || (op.kind == OP_HEIST && !op.role);
    if (help >= 0 && p.car < 0 && !(fight && bd < 9)) {
        V3 t(mates[help].x, 0, mates[help].z);
        float d = dist2d(t.x, t.z, p.x, p.z);
        in.use = d < 2;
        in.fwd = d > 1.5f;
        if (d > 15) t = streetStep(V3(p.x, p.y, p.z), t);
        G.camYaw = std::atan2(t.x - p.x, t.z - p.z);
        in.sprint = d > 8;
        return in;
    }
    if (fight && (foot || (p.car >= 0 && op.kind == OP_ESCORT))) {
        V3 d = best - V3(p.x, p.y + 1.6f, p.z);
        if (p.car < 0) {
            G.camYaw = std::atan2(d.x, d.z);
            G.camPitch = -std::atan2(d.y, len(V3(d.x, 0, d.z)));
            in.aim = true;
        }
        in.zap = zap < .1f;
        if (zap < 0) zap = .2f;
        in.reload = p.mag[p.gun] == 0;
        if (p.car < 0) return in;
    }
    if (foot && p.car < 0) {  // walks there
        V3 t = G.goal.on ? G.goal.pos : best;
        if (!G.goal.on) {
            float far = 1e9f;
            for (const Ped &q : G.peds)
                if (q.active && q.foe && q.health > 0 && dist2d(q.x, q.z, p.x, p.z) < far) far = dist2d(q.x, q.z, p.x, p.z), t = V3(q.x, q.y, q.z);
            for (int i = 0; i < NET_MAX; i++)
                if (opHurts(i) && dist2d(mates[i].x, mates[i].z, p.x, p.z) < far) far = dist2d(mates[i].x, mates[i].z, p.x, p.z), t = V3(mates[i].x, 0, mates[i].z);
        }
        float d = dist2d(t.x, t.z, p.x, p.z);
        in.use = d < 1.9f;
        in.fwd = d > 1.4f;
        if (d > 12) t = streetStep(V3(p.x, p.y, p.z), t);
        G.camYaw = std::atan2(t.x - p.x, t.z - p.z);
        in.sprint = d > 12;
        return in;
    }
    Input b = botInput();
    if (op.kind == OP_HUNT || op.kind == OP_CASE) b.enter = b.enter && p.car < 0;
    if (in.zap) b.zap = true;
    return b;
}
static void runNetBot(const char *join, int mission, int players, float secs) {
    botMode = quiet = true;
    if (std::getenv("SEED")) rng = Rng(std::atoi(std::getenv("SEED")));
    if (join)
        onlineJoin(join);
    else
        onlineHost();
    double rate = std::getenv("RATE") ? std::atof(std::getenv("RATE")) : 1, begin = seconds(), t = 0;
    bool was = false, asked = false;
    int phase = -1, kind = 0, steps = 0;
    float ready = 0;
    std::string said, title;
    const char *me = netMenu.name.c_str();
    while (t < secs) {
        double now = seconds();
        onlinePoll(now);
        if (!was && online()) std::printf("%s: in the game as %d on %s after %.1f s\n", me, myId, maps[mapNow].title.c_str(), now - begin), begin = now, was = true, std::fflush(stdout);
        if (was && !online()) {
            std::printf("%s: out of the game: %s\n", me, netMenu.status.c_str());
            return;
        }
        if (!was) {
            if (now - begin > 40 || (join && netState() == NET_OFF)) {
                std::printf("%s: could not join: %s\n", me, netMenu.status.c_str());
                return;
            }
            nap();
            continue;
        }
        if ((now - begin) * rate < t) {
            nap();
            continue;
        }
        t += 1 / 60.;
        steps++;
        stayNear();
        Input in = netBotInput();
        if (std::getenv("NETDIE") && op.phase == 1 && steps == 60 * std::atoi(std::getenv("NETDIE"))) G.pl.health = 0;
        updateGame(in, 1 / 60.f);
        if (cityOn) airportUpdate(G.time);
        G.ahead = V3(std::sin(G.camYaw) * std::cos(G.camPitch), -std::sin(G.camPitch), std::cos(G.camYaw) * std::cos(G.camPitch));
        G.eye = V3(G.pl.x, G.pl.y + 1.6f, G.pl.z);
        for (V3 *v : {&G.eye, &G.ahead})
            if (v->x != v->x) std::printf("%s: NOT A NUMBER\n", me), std::exit(1);
        if (hosting() && mission && !asked && playersOn() >= players && (ready += 1 / 60.f) > 3) asked = true, opAsk(mission), begin = now - 9 / rate, t = 9;
        if (op.phase != phase || op.kind != kind) {
            std::printf("%s [%.0fs] mission %d phase %d in %d at %.0f,%.0f car %d\n", me, t, op.kind, op.phase, op.in, G.pl.x + originX, G.pl.z + originZ, G.pl.car);
            if (kind && !op.kind && mission) {
                t = std::max(t, secs - 3.);
                begin = seconds() - t / rate;
            }
            phase = op.phase, kind = op.kind;
        }
        if (G.bannerTitle != title) std::printf("%s [%.0fs] banner %s: %s\n", me, t, G.bannerTitle.c_str(), G.bannerSub.c_str()), title = G.bannerTitle;
        if (hosting() && G.sayText != said) std::printf("%s [%.0fs] %s: %s\n", me, t, G.sayWho.c_str(), G.sayText.c_str()), said = G.sayText;
        static Mode mode = M_PLAY;
        if (G.mode != mode) std::printf("%s [%.1fs] %s, lives %d\n", me, t, G.mode == M_PLAY ? "up again" : G.mode == M_CAUGHT ? "caught" : "down", op.lives), mode = G.mode;
        if (steps % (std::getenv("NETTRACE") ? 600 : 2400) == 0 && (playersOn() >= players)) {
            int own = 0, copies = 0, foes = 0, folk = 0, theirs = 0;
            for (const Car &c : G.cars)
                if (c.active) c.owner < 0 ? own++ : copies++;
            for (const Ped &c : G.peds)
                if (c.active) foes += c.foe, c.owner < 0 ? folk++ : theirs++;
            std::printf("%s [%.0fs] mode %d health %.0f car %d %.0f km/h goal %.0f m '%s' bar %.2f lives %d score", me, t, G.mode, G.pl.health, G.pl.car, G.pl.car >= 0 ? G.cars[G.pl.car].speed() * 3.6f : 0,
                        G.goal.on ? dist2d(G.pl.x, G.pl.z, G.goal.pos.x, G.goal.pos.z) : -1, op.text.c_str(), op.bar, op.lives);
            for (int i = 0; i < NET_MAX; i++)
                if (op.in >> i & 1) std::printf(" %d", op.score[i]);
            std::printf(" | cars %d+%d people %d+%d foes %d", own, copies, folk, theirs, foes);
            for (int i = 0; i < NET_MAX; i++)
                if (isMate(i)) std::printf(" | %s at %.0f,%.0f car %d", mates[i].name.c_str(), mates[i].x + originX, mates[i].z + originZ, mates[i].car);
            std::printf(" | me %.0f,%.0f\n", G.pl.x + originX, G.pl.z + originZ);
        }
        std::fflush(stdout);
    }
    std::printf("%s: done, cash $%d, %.0f s for %.0f s\n", me, G.pl.cash, seconds() - begin, t);
    onlineLeave();
}
// --check drives an imaginary car along every lane and reports walls and steps in the way.
static void runCheck() {
    cityCheckPosts();
    int blocked = 0, border = 0, steps = 0, all = 0;
    bool list = std::getenv("ALL") != 0;
    for (size_t i = 0; i < roads.size(); i++)
        for (int r = 0; r < (roads[i].oneway ? 1 : 2); r++) {
            Way w = wayOf((int)i * 2 + r);
            if (!nodes[w.from].core || !nodes[w.to].core) continue;
            float last = nodes[w.from].y;
            for (float t = 0; t <= w.len; t += 1.5f, all++) {
                V3 p = wayPoint((int)i * 2 + r, t, laneOffset((int)i * 2 + r, 0));
                float x = p.x, z = p.z, h = cityHeight(x, z, last);
                bool hit = pushOut(x, z, .95f, h + .5f, 0) && dist2d(x, z, p.x, p.z) > .15f;
                bool rim = p.x < mapX0 + 8 || p.x > mapX1 - 8 || p.z < mapZ0 + 8 || p.z > mapZ1 - 8;
                border += hit && rim;
                if (hit && !rim && (++blocked % 211 == 3 || list))
                    std::printf("blocked street %d rank %d deck %d at (%.0f,%.0f) y %.1f by %.1f m\n", (int)i, w.e->rank, w.e->deck, p.x, p.z, h, dist2d(x, z, p.x, p.z));
                if (std::fabs(h - last) > .8f && (++steps < 8 || list))
                    std::printf("step on street %d at (%.0f,%.0f) from %.1f to %.1f, road %.1f\n", (int)i, p.x, p.z, last, h, p.y);
                last = h;
            }
        }
    std::printf("%d points, %d blocked, %d at the map border, %d steps\n", all, blocked, border, steps);
}
static void flyTest(int i, int which, float start) {  // --scene fly: takes off from the runway, --turn 3: starts in the air
    if (flyers.empty()) return;
    if (!i) {
        G.fly = clampf((float)which, 0, 1) > 0;
        Flyer &f = flyers[G.fly];
        f.p = start > 2 ? V3(G.pl.x, 260, G.pl.z) : airfield.at(-1450, 0);
        f.yaw = start > 2 ? G.camYaw : std::atan2(airfield.u.x, airfield.u.z);
        if (start > 2) f.air = true, f.speed = 105, f.thrust = f.throttle = .42f, f.gear = f.flaps = 0;
        haveCam = false;
    }
    Flyer &f = flyers[std::max(0, G.fly)];
    if (start < -2) {  // --turn -3: comes in to land
        if (!i) {
            f.p = airfield.at(6300, 0, 260);
            f.yaw = std::atan2(-airfield.u.x, -airfield.u.z);
            f.air = true;
            f.speed = 95;
            f.thrust = f.throttle = .35f;
        }
        V3 d = f.p - airfield.o;
        float u = -dot(d, airfield.u), want = f.p.y > 12 ? -std::max(0.f, (f.p.y - (-1250 - u) * .052f) * .1f) - f.speed * .052f : -1.2f;
        float nose = .02f + want / 90;
        special[GLUT_KEY_DOWN] = f.air && f.p.y > 15 && f.pitch < nose - .012f;
        special[GLUT_KEY_UP] = f.air && f.p.y > 15 && f.pitch > nose + .012f;
        keys['w'] = f.air && f.speed < 74 && f.p.y > 12;
        keys['s'] = f.speed > 78 || f.p.y < 12;
        if (i % 30 == 0) std::printf("%4.1f s u %6.0f high %5.1f speed %5.1f vy %5.1f pitch %.3f flaps %.2f gear %.2f power %.2f air %d fly %d\n", i / 60.f, u, f.p.y, f.speed, f.vy, f.pitch, f.flaps, f.gear, f.throttle, f.air, G.fly);
        return;
    }
    if (i % 60 == 0) std::printf("%3d s high %5.1f speed %5.1f vy %5.1f pitch %.3f roll %.2f flaps %.2f gear %.2f\n", i / 60, f.p.y, f.speed, f.vy, f.pitch, f.roll, f.flaps, f.gear);
    keys['w'] = start <= 2;
    special[GLUT_KEY_DOWN] = start <= 2 && f.speed > liftOff(f) && f.pitch < .19f;
    keys['d'] = start > 3;
}
static void savePpm(const char *path) {
    std::vector<unsigned char> px(winW * winH * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, winW, winH, GL_RGB, GL_UNSIGNED_BYTE, &px[0]);
    FILE *f = std::fopen(path, "wb");
    if (!f) return;
    std::fprintf(f, "P6 %d %d 255\n", winW, winH);
    for (int y = winH - 1; y >= 0; y--) std::fwrite(&px[y * winW * 3], 3, winW, f);
    std::fclose(f);
}
// Without this Windows draws the game small and stretches it on screens with display scaling, which looks jagged.
static void useRealPixels() {
#ifdef _WIN32
    typedef BOOL(WINAPI * Fn)();
    Fn f = (Fn)(void *)GetProcAddress(GetModuleHandleA("user32.dll"), "SetProcessDPIAware");
    if (f) f();
    HDC dc = GetDC(0);
    screenScale = clampf(GetDeviceCaps(dc, LOGPIXELSX) / 96.f, 1, 3);
    ReleaseDC(0, dc);
#endif
}
int main(int argc, char **argv) {
    useRealPixels();
    for (int i = 1; i + 1 < argc; i++)
        if (!std::strcmp(argv[i], "--dpi")) screenScale = (float)std::atof(argv[i + 1]);  // for tests
    winW = (int)(winW * screenScale);
    winH = (int)(winH * screenScale);
    glutInit(&argc, argv);
    // pixels this small need no extra samples, and those would cost a lot of memory traffic
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_STENCIL | (screenScale < 1.5f ? GLUT_MULTISAMPLE : 0));
    float fit = std::min(1.f, std::min(glutGet(GLUT_SCREEN_WIDTH) * .95f / winW, glutGet(GLUT_SCREEN_HEIGHT) * .88f / winH));
    for (int i = 1; i < argc; i++)
        if (!std::strcmp(argv[i], "--shot")) fit = 1;
    winW = (int)(winW * fit);
    winH = (int)(winH * fit);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("Port Calder");
    glEnable(GL_MULTISAMPLE);
    const char *city = "", *wav = 0, *shot = 0, *scene = "walk";
    bool full = false, fast = false;
    float hour = -1, px = -1e6f, pz = 0, yaw = 9, secs = 4, pick = C_WAGON, turn = .6f;
    int frames = 0, sky = 0, startView = 0;
    float lookSide = 0, lookDown = -9;
    bool check = false, bot = false, rain = false, map = false, host = false, netBot = false;
    const char *join = 0;
    int mission = 0, players = 1;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--bot") bot = true;
        if (a == "--check") check = true;
        if (a == "--rain") rain = true;
        if (a == "--map") map = true;
        if (a == "--full") full = true;
        if (a == "--fast") fast = true;
        if (a == "--nohud") hudOff = true;
        if (a == "--host") host = true;
        if (a == "--netbot") bot = netBot = true;
        if (i + 1 < argc) {
            if (a == "--join") join = argv[i + 1];
            if (a == "--name") netMenu.name = argv[i + 1];
            if (a == "--mission") mission = std::atoi(argv[i + 1]);
            if (a == "--players") players = std::atoi(argv[i + 1]);
            if (a == "--city")
                city = argv[++i];
            else if (a == "--shot")
                shot = argv[++i];
            else if (a == "--wav")
                wav = argv[++i];
            else if (a == "--scene")
                scene = argv[++i];
            else if (a == "--car")
                pick = (float)std::atof(argv[++i]);
            else if (a == "--view")
                startView = std::atoi(argv[++i]);
            else if (a == "--down")
                lookDown = (float)std::atof(argv[++i]);
            else if (a == "--look")
                lookSide = (float)std::atof(argv[++i]);
            else if (a == "--turn")
                turn = (float)std::atof(argv[++i]);
            else if (a == "--weather")
                sky = std::atoi(argv[++i]);
            else if (a == "--frames")
                frames = std::atoi(argv[++i]);
            else if (a == "--hour")
                hour = (float)std::atof(argv[++i]);
            else if (a == "--secs")
                secs = (float)std::atof(argv[++i]);
            else if (a == "--yaw")
                yaw = (float)std::atof(argv[++i]);
            else if (a == "--eye" && i + 2 < argc) {  // a free camera: x y z, looking --yaw and --down
                airView = .01f;
                airEye.x = px = (float)std::atof(argv[++i]);
                airEye.y = (float)std::atof(argv[++i]);
                airEye.z = pz = (float)std::atof(argv[++i]);
            } else if (a == "--at" && i + 2 < argc) {
                px = (float)std::atof(argv[++i]);
                pz = (float)std::atof(argv[++i]);
            }
        }
    }
    if (airView > 0 && lookDown > -9) airView = std::max(1e-4f, lookDown);
    glClear(GL_COLOR_BUFFER_BIT);
    initGfx();
    initWorld();
    int start = 0;
    for (size_t i = 0; i < maps.size(); i++)  // --city NAME, or --city port
        if (*city && (maps[i].file == std::string(city) + ".city" || (maps[i].file.empty() && std::string(city) == "port")))
            start = (int)i;
    loadMap(start);
    if (check) {
        runCheck();
        return 0;
    }
    shaders = !bot && initRenderer();
    quality = shaders && full ? Q_FULL : shaders && fast ? Q_FAST : Q_CLASSIC;
    glGetError();
    if (!bot && !shot) rng = Rng((unsigned)std::time(0) | 1);
    newGame();
    if (netBot) {
        runNetBot(join, mission, players, secs);
        return 0;
    }
    if (bot) {
        runBot();
        return 0;
    }
    if (shot) {
        std::string s = scene;
        if (px > -1e5f) {
            G.pl.x = px;
            G.pl.z = pz;
        }
        if (yaw < 9) G.camYaw = G.pl.yaw = yaw;
        if (hour >= 0) G.clock = hour;
        if (rain) sky = W_RAIN;
        if (sky) {
            setWeather(sky);
            moveWeather(0, true);
        }
        if (s != "title") {
            startPlay();
            botMode = s == "bot" || s == "heat";
        }
        if (s == "heat") G.heat = 4;
        if (s == "pause") G.mode = M_PAUSE;
        if (s == "places") openPlaces();
        if (s == "goto") goToPlace((int)pick);
        if (s == "drive") {  // --car N, and --turn 2 to steer
            Car &c = G.cars[0];
            c.active = c.occupied = true;
            c.type = (int)pick;
            c.ai = AI_PLAYER;
            c.x = G.pl.x;
            c.z = G.pl.z;
            c.yaw = G.camYaw;
            G.pl.car = 0;
            if (!spawnPlaces.empty() && px < -1e5f) goToPlace(3);
        }
        G.viewWalk = G.viewDrive = startView;
        if (host || join) {  // a picture of an online game: plays along like --netbot
            if (!netMenu.name.size()) netMenu.name = "Camera";
            join ? onlineJoin(join) : onlineHost();
            for (double until = seconds() + 30; !online() && seconds() < until; nap()) onlinePoll(seconds());
            quiet = true;
        }
        double from = seconds();
        for (int i = 0; i < secs * 60; i++) {
            if (online()) {
                while (seconds() < from + i / 60.) nap();
                onlinePoll(seconds());
                stayNear();
                if (hosting() && mission && i == 240) opAsk(mission);
                if (cameraMoved()) haveCam = false;
                updateGame(netBotInput(), 1 / 60.f);
                updateCamera(1 / 60.f);
                continue;
            }
            if (s == "heat") G.heat = std::max(G.heat, 3.f);
            if (s == "run") keys['w'] = true, shiftHeld = true, keys[' '] = pick == 2 && i > secs * 60 - 18;
            if (s == "climb") keys['w'] = true, keys[' '] = i == 40;
            if (s == "fly") flyTest(i, (int)pick, turn);
            if (s == "drive") keys['w'] = true, keys['a'] = turn > 1 && i > secs * 60 - 25;
            if (s == "aim") keys['w'] = pick < 2, keys['d'] = pick == 1, mouseFire = i % 20 == 0;
            if (s == "range") {  // shoots at a person and a car, --turn 1 at the car only
                static float was = 0;
                int g = (int)pick;
                Ped &t = G.peds[0];
                Car &c = G.cars[0];
                if (!i) {
                    V3 f = fwdOf(G.camYaw), r = rightOf(G.camYaw);
                    G.camPitch = .02f;
                    for (Ped &q : G.peds) q.active = false;
                    t.active = turn < 1;
                    t.x = G.pl.x + f.x * 9 + r.x * .55f;
                    t.z = G.pl.z + f.z * 9 + r.z * .55f;
                    t.state = PED_WAIT;
                    t.timer = 99;
                    c.active = true;
                    c.ai = AI_PARKED;
                    c.x = G.pl.x + f.x * 14 + r.x * .55f;
                    c.z = G.pl.z + f.z * 14 + r.z * .55f;
                    c.vx = c.vz = 0;
                    c.health = was = 100;
                    G.pl.own[g] = true;
                    G.pl.mag[g] = GUNS[g].mag;
                    G.pl.ammo[g] = GUNS[g].box;
                    G.pl.gun = g;
                    G.time = 14;
                }
                mouseFire = i % 20 < 10;
                mouseAim = true;
                if (t.health + c.health != was)
                    std::printf("%.2fs person %.0f car %.0f, %d + %d rounds, heat %.1f\n", i / 60.f, t.health, c.health, G.pl.mag[g], G.pl.ammo[g], G.heat);
                was = t.health + c.health;
            }
            if (s == "gun" || s == "shop") {  // --car N: which gun
                for (int k = 1; k < G_KINDS; k++) G.pl.own[k] = true, G.pl.mag[k] = 99;
                G.pl.gun = pick;
                G.time = std::max(G.time, 14.f);
                mouseFire = s == "gun" && i > secs * 60 - 40 && i % 12 < 6;
                mouseAim = s == "gun" && turn > 1;
                if (s == "shop" && !i) {
                    const GunShop &g = gunShops[(size_t)pick % gunShops.size()];
                    G.pl.x = g.table.x + fwdOf(g.yaw).x * 2.6f;
                    G.pl.z = g.table.z + fwdOf(g.yaw).z * 2.6f;
                    G.pl.yaw = G.camYaw = g.yaw + PI + turn;
                }
                if (s == "shop" && i == (int)(secs * 60) - 2 && G.pl.gun == 5) G.shop = 0;
            }
            if (s == "hit" && i == (int)(secs * 60) - pick) {  // --car N frames ago a car ran the player over
                Car *c = 0;
                for (Car &k : G.cars)
                    if (k.active) c = &k;
                V3 r = rightOf(G.pl.yaw);
                c->x = G.pl.x - r.x * 3;
                c->z = G.pl.z - r.z * 3;
                c->yaw = std::atan2(r.x, r.z);
                c->vx = r.x * 13;
                c->vz = r.z * 13;
            }
            stayNear();
            step(1 / 60.f);
            updateCamera(1 / 60.f);
        }
        if (s == "online") netMenu.open = true;
        if (s == "missions") opMenu = opOn() ? 0 : 3;
        if (s == "pause" && online()) G.mode = M_PAUSE;
        bigMap = map;
        bigMapWhole = std::getenv("WHOLE") != 0;
        mapReset();
        if (std::getenv("ZOOM")) mapZoom((float)std::atof(std::getenv("ZOOM")), winW / 2.f, winH / 2.f, winW, winH);
        if (std::getenv("DBG")) std::printf("y %.3f ground %.3f\n", G.pl.y, groundH(G.pl.x, G.pl.z));
        if (s == "air") airView = .75f, airEye = V3(px, pick, pz);  // from above, --car N metres up
        if (s == "cars" || s == "lamps") {
            showCars();
            for (Car &c : G.cars)
                if (s == "lamps") {  // everything switched on
                    c.occupied = c.brakeLight = true;
                    c.blink = 1;
                }
            G.camPitch = .30f;
            G.mode = M_TITLE;
            G.time = 20;
            quiet = true;
        }
        if (s.compare(0, 6, "people") == 0) {
            hudOff = true;
            // everyone in a row, --car N looks at one, --turn A walks round
            G.cars.clear();
            G.peds.assign(peopleCount(), Ped());
            for (size_t i = 0; i < G.peds.size(); i++) {
                Ped &p = G.peds[i];
                V3 r = rightOf(G.camYaw), f = fwdOf(G.camYaw);
                p.active = true;
                p.look.body = (int)i;
                p.x = G.pl.x + f.x * 12 + r.x * ((float)i - G.peds.size() / 2.f) * .8f;
                p.z = G.pl.z + f.z * 12 + r.z * ((float)i - G.peds.size() / 2.f) * .8f;
                p.yaw = G.camYaw + PI;
                p.gait.clock = i * 1.3f;
                if (s == "people-run") p.gait.speed = i * .4f;
                if (s == "people-aim") p.gait.aim = 1, p.gait.hold = (int)i % 2;
                for (int k = 0; k < 40; k++) moveGait(p.gait, p.look, p.gait.speed, .02f + i * .003f);
                if (s == "people-fall") {
                    fallGait(p.gait, p.look, V3(p.x, sole(), p.z), p.yaw, V3(3, 2, 3), (float)i - 8);
                    for (int k = 0; k < (int)i * 6; k++) ragStep(p.gait, 1 / 60.f);
                }
            }
        }
        updateCamera(0);
        if (wav) {  // --wav FILE writes what the player would hear
            soundInit();
            std::vector<short> out;
            for (int i = 0; i < 60 * 12; i++) {
                step(1 / 60.f);
                updateSound();
                short b[735 * 2];
                soundRender(b, 735);
                out.insert(out.end(), b, b + 735 * 2);
            }
            FILE *f = std::fopen(wav, "wb");
            if (f) {
                std::fwrite(&out[0], 2, out.size(), f);
                std::fclose(f);
            }
        }
        if (s == "cars" || s == "lamps") {  // --car N picks one, --turn A walks round it
            const Car &c = G.cars[(int)clampf(pick, 0, C_TYPES - 1.f)];
            float a = c.yaw + turn, d = SPEC[c.type].halfL * 2.1f + 1.4f;
            view.eye = V3(c.x + std::sin(a) * d, 1.35f + SPEC[c.type].height * .3f, c.z + std::cos(a) * d);
            view.fwd = norm(V3(c.x, SPEC[c.type].height * .42f, c.z) - view.eye);
            view.right = norm(cross(view.fwd, V3(0, 1, 0)));
            view.up = cross(view.right, view.fwd);
        }
        if (s.compare(0, 6, "people") == 0) {
            const Ped &p = G.peds[(size_t)clampf(pick, 0, G.peds.size() - 1.f)];
            float a = p.yaw + turn, d = secs;
            view.eye = V3(p.x + std::sin(a) * d, 1.5f, p.z + std::cos(a) * d);
            view.fwd = norm(V3(p.x, d < 2 ? 1.55f : 1.0f, p.z) - view.eye);
            view.right = norm(cross(view.fwd, V3(0, 1, 0)));
            view.up = cross(view.right, view.fwd);
        }
        if (s == "gun" && turn > 2) {
            float a = G.pl.yaw + turn;
            hudOff = true;
            view.eye = V3(G.pl.x + std::sin(a) * 1.7f, 1.7f, G.pl.z + std::cos(a) * 1.7f);
            view.fwd = norm(V3(G.pl.x, 1.35f, G.pl.z) - view.eye);
            view.right = norm(cross(view.fwd, V3(0, 1, 0)));
            view.up = cross(view.right, view.fwd);
            quiet = true;
        }
        if (startView == VIEW_FIRST) {
            G.camYaw += lookSide;
            if (lookDown > -9) G.camPitch = lookDown;
            lookIdle = 0;
            updateCamera(0);
        }
        for (int k = 0; k < std::max(5, frames); k++) {
            if (k && k < frames && !quiet) {  // --frames N: the last N frames as in a running game
                step(1 / 60.f);
                updateCamera(1 / 60.f);
            }
            renderWorld();
        }
        int t0 = glutGet(GLUT_ELAPSED_TIME);
        renderWorld();
        if (airView <= 0 && s != "cars" && s != "lamps") drawHud(winW, winH, bigMap);
        glFinish();
        std::printf("frame %d ms, gl error %d\n", glutGet(GLUT_ELAPSED_TIME) - t0, glGetError());
        savePpm(shot);
        return 0;
    }
    if (px > -1e5f) {  // --at X Z also works in a normal run
        G.pl.x = px;
        G.pl.z = pz;
    }
    soundInit();
    glutDisplayFunc(display);
    glutReshapeFunc(reshape);
    glutKeyboardFunc(keyDown);
    glutKeyboardUpFunc(keyUp);
    glutSpecialFunc(specDown);
    glutSpecialUpFunc(specUp);
    glutMouseFunc(mouseBtn);
    glutMotionFunc(mouseMove);
    glutPassiveMotionFunc(mouseMove);
    glutSetKeyRepeat(GLUT_KEY_REPEAT_OFF);
    glutIgnoreKeyRepeat(1);
    glutWindowStatusFunc(windowStatus);
    loadSettings();
    loadNet();
    screenSync(limit60);
    if (host) onlineHost();
    if (join) {
        openNetMenu(true);
        onlineJoin(join);
    }
    if (fullscreen) glutFullScreen();
#ifdef _WIN32
    timeBeginPeriod(1);  // so that the 60 fps limit can wait in small steps
#endif
    lastTime = seconds();
    glutIdleFunc(frame);
    glutMainLoop();
    return 0;
}
