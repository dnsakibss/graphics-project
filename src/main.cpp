// Port Calder: an original open-world driving game in C++ and GLUT.
#include "hud.h"
#include <cctype>
#include <ctime>
static int winW = 1280, winH = 720;
static bool keys[256], special[256], mouseFire, bigMap, wantMouse = true, fullscreen, shiftHeld;
static bool botMode, quiet;
static float camDist = 5, lookIdle = 9, fov = 62;
static int lastMs, skipWarp;
static View view;
static V3 camPos;
static bool haveCam;

struct Light {
    V3 sun, amb, sky, horizon, dir;
    float night, day;
};
static Light lightNow() {
    Light L;
    float h = G.clock, el = std::sin((h - 6) / 12 * PI);
    L.day = smooth(-.08f, .30f, el);
    L.night = 1 - smooth(-.10f, .16f, el);
    float dusk = smooth(-.22f, .04f, el) * (1 - smooth(.10f, .50f, el)), wet = G.rain;
    L.sun = mix(mix(V3(.22f, .28f, .44f), V3(.86f, .80f, .69f), L.day), V3(1.0f, .58f, .34f), dusk * .8f) *
            (1 - .55f * wet);
    L.amb = mix(mix(V3(.21f, .24f, .36f), V3(.47f, .53f, .62f), L.day), V3(.50f, .42f, .48f), dusk * .6f);
    L.sky = mix(mix(V3(.03f, .05f, .13f), V3(.22f, .48f, .80f), L.day), V3(.30f, .34f, .58f), dusk * .7f);
    L.horizon = mix(mix(V3(.10f, .14f, .25f), V3(.72f, .84f, .92f), L.day), V3(.98f, .64f, .44f), dusk * .85f);
    V3 grey = mix(V3(.10f, .12f, .16f), V3(.52f, .57f, .61f), L.day);
    L.sky = mix(L.sky, grey * .85f, wet * .85f);
    L.horizon = mix(L.horizon, grey, wet * .85f);
    float a = (h - 6) / 12 * PI;
    if (el < -.03f) a = std::fmod(h + 6, 24.f) / 12 * PI - PI + .9f;
    float e = std::fabs(std::sin(a));
    L.dir = norm(V3(std::cos(a) * .9f, std::max(.10f, e * .95f), .45f));
    return L;
}
static bool sunUp() {
    return G.clock > 5.8f && G.clock < 18.2f;
}

static void updateCamera(float dt) {
    if (G.mode == M_TITLE) {
        float a = G.time * .05f + 2.2f;
        camPos = V3(320 + std::cos(a) * 330, 78, 320 + std::sin(a) * 330);
        V3 t(320, 34, 320);
        view.eye = camPos;
        view.fwd = norm(t - camPos);
        haveCam = false;
    } else {
        Player &p = G.pl;
        bool drive = p.car >= 0;
        lookIdle += dt;
        float ks = 2.0f * dt;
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
        G.camPitch = clampf(G.camPitch, -.35f, 1.1f);
        float dist = 4.1f, high = 1.55f;
        fov += ((drive ? 62 + clampf(G.cars[p.car].speed() * .42f, 0, 20) : 62) - fov) * std::min(1.f, 4 * dt);
        if (drive) {
            const Car &c = G.cars[p.car];
            dist = 6.6f + SPEC[c.type].height * .5f;
            high = SPEC[c.type].height + .35f;
            if (lookIdle > 1.4f && c.speed() > 2) {
                float want = c.fwdSpeed() > -1 ? c.yaw : c.yaw + PI;
                G.camYaw += wrapPi(want - G.camYaw) * std::min(1.f, 3.4f * dt);
                G.camPitch += (.16f - G.camPitch) * std::min(1.f, 2 * dt);
            }
        }
        G.camYaw = wrapPi(G.camYaw);
        float cp = std::cos(G.camPitch), sp = std::sin(G.camPitch);
        view.fwd = V3(std::sin(G.camYaw) * cp, -sp, std::cos(G.camYaw) * cp);
        V3 r = rightOf(G.camYaw), focus(p.x, p.y + high, p.z);
        if (!drive) focus = focus + r * .55f;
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
        if (view.eye.y < .45f) view.eye.y = .45f;
        if (G.shake > 0)
            view.eye =
                view.eye + V3(std::sin(G.time * 71), std::sin(G.time * 83), std::cos(G.time * 67)) * (G.shake * .16f);
    }
    view.right = norm(cross(view.fwd, V3(0, 1, 0)));
    view.up = cross(view.right, view.fwd);
    view.fogEnd = mix(1150.f, 430.f, G.rain);
}
static void drawSky(const Light &L) {
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glPushMatrix();
    glTranslatef(view.eye.x, 0, view.eye.z);
    static const float hs[6] = {-60, 0, 130, 420, 1000, 1700}, ms[6] = {0, 0, .28f, .62f, .9f, 1};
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
                    c = c + V3(.20f, .10f, .02f) * (to * to * to * (1 - L.day * .6f) * (1 - G.rain));
                col(c);
                glVertex3f(std::cos(a) * R, hs[j + k], std::sin(a) * R);
            }
        }
        glEnd();
    }
    glEnable(GL_BLEND);
    if (L.night > .05f) {
        Rng g(42);
        glPointSize(1.8f);
        glBegin(GL_POINTS);
        for (int i = 0; i < 700; i++) {
            float a = g.f() * 2 * PI, y = g.range(.08f, 1), r = std::sqrt(1 - y * y), k = g.range(.3f, 1);
            glColor4f(.9f, .94f, 1, k * L.night * (1 - G.rain));
            glVertex3f(std::cos(a) * r * 1700, y * 1700, std::sin(a) * r * 1700);
        }
        glEnd();
    }
    glEnable(GL_TEXTURE_2D);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBindTexture(GL_TEXTURE_2D, tex[T_GLOW]);
    V3 sp = V3(-view.eye.x * 0, 0, 0) + sd * 1500;
    sp.y += 20;
    glBegin(GL_QUADS);
    float cl = 1 - G.rain;
    if (sunUp()) {
        billboard(sp, 420, L.sun, .40f * cl, view.right, view.up);
        billboard(sp, 95, V3(1, .96f, .84f), cl, view.right, view.up);
        billboard(sp, 60, V3(1, 1, .95f), cl, view.right, view.up);
    } else {
        billboard(sp, 160, V3(.45f, .55f, .75f), .4f * cl, view.right, view.up);
        billboard(sp, 48, V3(.92f, .95f, 1), cl, view.right, view.up);
        billboard(sp, 40, V3(.92f, .95f, 1), cl, view.right, view.up);
    }
    glEnd();
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glBindTexture(GL_TEXTURE_2D, tex[T_CLOUD]);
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
                glColor4f(cc.x, cc.y, cc.z, clampf(1.05f - d * 1.1f, 0, 1) * (.75f + .25f * G.rain));
                glTexCoord2f(x * 2.2f + o, z * 2.2f + o * .4f);
                glVertex3f(x * S, 330 * (1 - d * d * .45f), z * S);
            }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    drawBackdrop(L.horizon, L.sky);
    glPopMatrix();
    glDisable(GL_BLEND);
}
static void placeCar(const Car &c) {
    glTranslatef(c.x, c.y, c.z);
    glRotatef(deg(c.yaw), 0, 1, 0);
    glRotatef(deg(c.pitch), 1, 0, 0);
    glRotatef(deg(c.roll), 0, 0, 1);
}
static void placePed(const Ped &p) {
    glTranslatef(p.x, p.y + .15f + p.fall * .12f, p.z);
    glRotatef(deg(p.yaw), 0, 1, 0);
    glRotatef(-88 * p.fall, 1, 0, 0);
}
static void drawActors(bool shadow) {
    for (const Car &c : G.cars) {
        if (!c.active || !visible(view, c.x, c.z, 4)) continue;
        float d = dist2d(c.x, c.z, view.eye.x, view.eye.z);
        if (d > (shadow ? 130 : 330)) continue;
        glPushMatrix();
        placeCar(c);
        V3 pc = c.health <= 0 ? V3(.10f, .10f, .10f) : c.paint;
        drawCarBody(c.type, pc, c.steerNow * .5f, c.wheel);
        if (!shadow && c.occupied && d < 60 && c.type != C_VAN) {
            const CarSpec &s = SPEC[c.type];
            glTranslatef(s.halfW * .42f, s.height - 1.72f, 0);
            glPushMatrix();
            glTranslatef(0, .1f, .05f);
            glScalef(.8f, .8f, .8f);
            drawPerson(c.ai == AI_PLAYER ? G.pl.look : c.driver, 0, 0, 0, true);
            glPopMatrix();
        }
        glPopMatrix();
    }
    for (const Ped &p : G.peds) {
        if (!p.active || !visible(view, p.x, p.z, 2)) continue;
        float d = dist2d(p.x, p.z, view.eye.x, view.eye.z);
        if (d > (shadow ? 60 : 170)) continue;
        glPushMatrix();
        placePed(p);
        drawPerson(p.look, p.phase, p.stride, 0, false);
        glPopMatrix();
    }
    if (G.pl.car < 0 && G.mode != M_TITLE && (shadow || camDist > 1.1f)) {
        const Player &p = G.pl;
        glPushMatrix();
        glTranslatef(p.x, p.y + .12f, p.z);
        glRotatef(deg(p.yaw), 0, 1, 0);
        drawPerson(p.look, p.phase, p.stride, clampf(p.aim * 3, 0, 1), false);
        glPopMatrix();
    }
}
static void drawShadows(const Light &L) {
    V3 s(-L.dir.x / L.dir.y, 0, -L.dir.z / L.dir.y);
    float l = len(s);
    if (l > 2.6f) s = s * (2.6f / l);
    float dark = mix(.20f, .46f, L.day) * (1 - .75f * G.rain);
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
    drawActors(true);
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
static void drawGroundLight(const Light &L) {
    float black[4] = {0, 0, 0, 1}, fog[4];
    glGetFloatv(GL_FOG_COLOR, fog);
    glFogfv(GL_FOG_COLOR, black);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex[T_GLOW]);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    if (L.night > .03f) drawLampPools(view, L.night);
    glBegin(GL_QUADS);
    for (const Car &c : G.cars) {
        if (!c.active || !visible(view, c.x, c.z, 20) || dist2d(c.x, c.z, view.eye.x, view.eye.z) > 260) continue;
        V3 f = fwdOf(c.yaw), o(c.x, 0, c.z);
        if (c.occupied && c.health > 0 && c.stall <= 0 && c.y < 1) {
            if (L.night > .1f) {
                glColor4f(1, .95f, .80f, .75f * L.night);
                groundGlow(o + f * 1.2f, f, 20, 5.5f);
                glColor4f(1, .15f, .1f, .35f * L.night);
                groundGlow(o - f * 1.2f, f * -1, 5, 2.2f);
            }
            if (c.ai == AI_PATROL && G.heat > 0) {
                bool k = std::fmod(G.time, .44f) < .22f;
                if (k)
                    glColor4f(1, .45f, .08f, .5f);
                else
                    glColor4f(.1f, .8f, .9f, .5f);
                groundGlow(o - f * 7, f, 14, 7);
            }
        }
    }
    glEnd();
    if (G.goal.on && G.mode == M_PLAY && G.goal.targetCar < 0) {
        float r = 4.2f + .3f * std::sin(G.time * 4);
        glColor4f(1, .68f, .2f, .9f);
        glBegin(GL_QUADS);
        groundGlow(G.goal.pos - V3(0, 0, r * 1.3f), V3(0, 0, 1), r * 2.6f, r * 1.3f);
        glEnd();
    }
    glFogfv(GL_FOG_COLOR, fog);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_TEXTURE_2D);
}
static void drawTransparent(const Light &L) {
    glDisable(GL_LIGHTING);
    glEnable(GL_BLEND);
    glDepthMask(0);
    glEnable(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, tex[T_SMOKE]);
    glBegin(GL_QUADS);
    for (const Particle &p : G.parts)
        if (!p.add) billboard(p.p, p.size, p.color * (.45f + .55f * L.day), .55f * p.life / p.max, view.right, view.up);
    glEnd();
    glDisable(GL_FOG);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE);
    glBindTexture(GL_TEXTURE_2D, tex[T_GLOW]);
    drawPropGlows(view, G.time, L.night);
    glBegin(GL_QUADS);
    for (const Particle &p : G.parts)
        if (p.add) billboard(p.p, p.size * 1.6f, p.color, p.life / p.max, view.right, view.up);
    for (const Car &c : G.cars) {
        if (!c.active || !c.occupied || c.health <= 0 || c.stall > 0 || !visible(view, c.x, c.z, 4)) continue;
        const CarSpec &s = SPEC[c.type];
        V3 f = fwdOf(c.yaw), r = rightOf(c.yaw), o(c.x, c.y, c.z);
        bool front = dot(f, view.eye - o) > 0;
        for (int k = -1; k <= 1; k += 2) {
            if (front && L.night > .1f)
                billboard(o + f * (s.halfL + .06f) + r * (k * s.halfW * .62f) + V3(0, .62f, 0), .75f, V3(1, .95f, .8f),
                          .8f * L.night, view.right, view.up);
            if (!front && (c.brakeLight || L.night > .1f))
                billboard(o - f * (s.halfL + .06f) + r * (k * s.halfW * .68f) + V3(0, .78f, 0),
                          c.brakeLight ? .55f : .38f, V3(1, .15f, .08f), c.brakeLight ? .9f : .6f * L.night, view.right,
                          view.up);
        }
        if (c.ai == AI_PATROL && G.heat > 0) {
            bool k = std::fmod(G.time, .44f) < .22f;
            billboard(o + r * (k ? .3f : -.3f) + V3(0, s.height + .14f, 0), 1.3f,
                      k ? V3(1, .45f, .08f) : V3(.1f, .8f, .95f), .9f, view.right, view.up);
        }
    }
    glEnd();
    glDisable(GL_TEXTURE_2D);
    if (G.goal.on && G.mode == M_PLAY) {
        V3 p = G.goal.pos;
        float d = dist2d(p.x, p.z, view.eye.x, view.eye.z), w = 1.1f + d * .004f,
              base = G.goal.targetCar >= 0 ? 2.4f : 0;
        for (int k = 0; k < 14; k++) {
            float a = k * 2 * PI / 14, b = (k + 1) * 2 * PI / 14;
            glBegin(GL_QUADS);
            glColor4f(1, .66f, .2f, .34f);
            glVertex3f(p.x + std::cos(a) * w, base, p.z + std::sin(a) * w);
            glVertex3f(p.x + std::cos(b) * w, base, p.z + std::sin(b) * w);
            glColor4f(1, .66f, .2f, 0);
            float t = 9 + d * .16f;
            glVertex3f(p.x + std::cos(b) * w, base + t, p.z + std::sin(b) * w);
            glVertex3f(p.x + std::cos(a) * w, base + t, p.z + std::sin(a) * w);
            glEnd();
        }
    }
    for (const Bolt &b : G.bolts)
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
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    if (G.rain > .03f) {
        glLineWidth(1);
        glBegin(GL_LINES);
        int n = (int)(1100 * G.rain);
        for (int i = 0; i < n; i++) {
            Rng g(i + 1);
            g.next();
            float x = g.range(-16, 16), z = g.range(-16, 16),
                  y = std::fmod(g.range(0, 14) - G.time * 17 + 14000, 14.f) - 4;
            V3 q = view.eye + view.fwd * 9 + V3(x, y, z);
            q.y -= view.eye.y * 0;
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
static void renderWorld() {
    Light L = lightNow();
    glViewport(0, 0, winW, winH);
    glClearColor(L.horizon.x, L.horizon.y, L.horizon.z, 1);
    glDepthMask(1);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluPerspective(G.mode == M_TITLE ? 50 : fov, (float)winW / winH, .25, 3600);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    V3 t = view.eye + view.fwd;
    gluLookAt(view.eye.x, view.eye.y, view.eye.z, t.x, t.y, t.z, 0, 1, 0);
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
    glFogf(GL_FOG_START, mix(140.f, 20.f, G.rain));
    glFogf(GL_FOG_END, view.fogEnd);
    glHint(GL_FOG_HINT, GL_NICEST);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_ALWAYS);
    glDepthMask(0);
    drawSea(G.time);
    glDepthMask(1);
    drawGround();  // the ground is painted back to front, so markings never flicker
    glDisable(GL_LIGHTING);
    glDepthMask(0);
    glEnable(GL_BLEND);
    glBegin(GL_QUADS);
    for (const Skid &s : G.skids) {
        glColor4f(.04f, .04f, .05f, .55f * clampf(s.t / 6, 0, 1));
        const V3 *v = &s.a;
        for (int i = 0; i < 4; i++) glVertex3f(v[i].x, .02f, v[i].z);
    }
    glEnd();
    drawShadows(L);
    drawGroundLight(L);
    glDisable(GL_BLEND);
    glDepthMask(1);
    glDepthFunc(GL_LEQUAL);
    glEnable(GL_LIGHTING);
    drawBuildings(view, L.night);
    drawProps(view, G.time);
    drawActors(false);
    drawTransparent(L);
}
static void display() {
    if (botMode && quiet) return;
    renderWorld();
    drawHud(winW, winH, bigMap);
    glutSwapBuffers();
}

// ---------- input ----------
static bool captured() {
    return wantMouse && G.mode != M_PAUSE && G.mode != M_TITLE && !bigMap && !botMode;
}
static void applyCursor() {
    glutSetCursor(captured() ? GLUT_CURSOR_NONE : GLUT_CURSOR_LEFT_ARROW);
    if (captured()) {
        skipWarp = 1;
        glutWarpPointer(winW / 2, winH / 2);
    }
}
static void saveAndQuit() {
    std::exit(0);
}
static void keyDown(unsigned char k, int, int) {
    shiftHeld = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    k = (unsigned char)std::tolower(k);
    keys[k] = true;
    if (G.mode == M_TITLE) {
        if (k == 13 || k == ' ') {
            startPlay();
            applyCursor();
        }
        if (k == 27) saveAndQuit();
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
    if (G.mode == M_PAUSE) {
        if (k == 13) {
            G.mode = M_PLAY;
            applyCursor();
        }
        if (k == 'q') saveAndQuit();
        if (k == 'n') {
            std::remove("portcalder.sav");
            newGame();
            haveCam = false;
            startPlay();
            applyCursor();
        }
        return;
    }
    if (k == 'm') {
        bigMap = !bigMap;
        applyCursor();
    }
    if (k == 't') G.clock = std::fmod(G.clock + 2, 24.f);
}
static void keyUp(unsigned char k, int, int) {
    shiftHeld = (glutGetModifiers() & GLUT_ACTIVE_SHIFT) != 0;
    keys[(unsigned char)std::tolower(k)] = false;
}
static void specDown(int k, int, int) {
    if (k >= 0 && k < 256) special[k] = true;
    if (k == 0x70 || k == 0x71) shiftHeld = true;
    if (k == GLUT_KEY_F11) {
        fullscreen = !fullscreen;
        if (fullscreen)
            glutFullScreen();
        else {
            glutReshapeWindow(1280, 720);
            glutPositionWindow(80, 60);
        }
    }
}
static void specUp(int k, int, int) {
    if (k >= 0 && k < 256) special[k] = false;
    if (k == 0x70 || k == 0x71) shiftHeld = false;
}
static void mouseBtn(int b, int s, int, int) {
    if (b == GLUT_LEFT_BUTTON) mouseFire = s == GLUT_DOWN && G.mode == M_PLAY;
}
static void mouseMove(int x, int y) {
    if (!captured()) return;
    int dx = x - winW / 2, dy = y - winH / 2;
    if (!dx && !dy) return;
    if (skipWarp > 0)
        skipWarp--;
    else {
        G.camYaw -= dx * .0026f;
        G.camPitch += dy * .0022f;
        lookIdle = 0;
    }
    glutWarpPointer(winW / 2, winH / 2);
}
static Input readInput() {
    Input in;
    in.fwd = (float)keys['w'] - keys['s'];
    in.side = (float)keys['d'] - keys['a'];
    in.sprint = shiftHeld;
    in.hand = in.jump = keys[' '];
    in.use = keys['e'];
    in.zap = keys['f'] || mouseFire;
    in.horn = keys['h'];
    return in;
}
static void step(float dt) {
    if (G.mode == M_PAUSE || bigMap) return;
    Input in = G.mode == M_TITLE ? Input() : botMode ? botInput() : readInput();
    updateGame(in, dt);
}
static void tick(int) {
    int now = glutGet(GLUT_ELAPSED_TIME);
    float dt = clampf((now - lastMs) / 1000.f, 0, .1f);
    lastMs = now;
    int n = std::max(1, (int)std::ceil(dt / .0168f));
    for (int i = 0; i < n; i++) step(dt / n);
    updateCamera(dt);
    glutPostRedisplay();
    glutTimerFunc(12, tick, 0);
}
static void reshape(int w, int h) {
    winW = std::max(1, w);
    winH = std::max(1, h);
}

// Test helpers: --bot plays the jobs without drawing and prints what happened. --shot FILE saves one frame.
static void runBot() {
    std::remove("portcalder.sav");
    newGame();
    startPlay();
    botMode = quiet = true;
    if (std::getenv("SEED")) rng = Rng(std::atoi(std::getenv("SEED")));
    int last = -9, lastM = -1, fails = 0;
    float t0 = 0;
    Mode lm = M_PLAY;
    for (int i = 0; i < 60 * 60 * 45 && G.mission < missionCount(); i++) {
        step(1 / 60.f);
        if (i % 6000 == 5999) {
            int a = 0, st = 0;
            for (const Car &c : G.cars)
                if (c.active && c.ai == AI_TRAFFIC) {
                    a++;
                    st += c.speed() < .3f;
                }
            std::printf("    .. %.0fs at (%.0f,%.0f) car %d heat %.1f, goal %.0f m, traffic %d, %d stopped\n", G.time,
                        G.pl.x, G.pl.z, G.pl.car, G.heat, dist2d(G.pl.x, G.pl.z, G.goal.pos.x, G.goal.pos.z), a, st);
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
    std::printf("RESULT jobs %d/%d, failures %d, time %.0fs, cash $%d, traffic %d (%d stopped)\n", G.mission,
                missionCount(), fails, G.time, G.pl.cash, act, stopped);
    std::remove("portcalder.sav");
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
int main(int argc, char **argv) {
    glutInit(&argc, argv);
    glutInitDisplayMode(GLUT_DOUBLE | GLUT_RGB | GLUT_DEPTH | GLUT_STENCIL | GLUT_MULTISAMPLE);
    glutInitWindowSize(winW, winH);
    glutCreateWindow("Port Calder");
    glEnable(GL_MULTISAMPLE);
    const char *shot = 0, *scene = "walk";
    float hour = -1, px = -1, pz = 0, yaw = 9, secs = 4;
    bool bot = false, rain = false, map = false;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        if (a == "--bot") bot = true;
        if (a == "--rain") rain = true;
        if (a == "--map") map = true;
        if (i + 1 < argc) {
            if (a == "--shot")
                shot = argv[++i];
            else if (a == "--scene")
                scene = argv[++i];
            else if (a == "--hour")
                hour = (float)std::atof(argv[++i]);
            else if (a == "--secs")
                secs = (float)std::atof(argv[++i]);
            else if (a == "--yaw")
                yaw = (float)std::atof(argv[++i]);
            else if (a == "--at" && i + 2 < argc) {
                px = (float)std::atof(argv[++i]);
                pz = (float)std::atof(argv[++i]);
            }
        }
    }
    glClear(GL_COLOR_BUFFER_BIT);
    initGfx();
    initWorld();
    if (!bot && !shot) rng = Rng((unsigned)std::time(0) | 1);
    newGame();
    if (bot) {
        runBot();
        return 0;
    }
    if (shot) {
        std::string s = scene;
        if (px >= 0) {
            G.pl.x = px;
            G.pl.z = pz;
        }
        if (yaw < 9) G.camYaw = G.pl.yaw = yaw;
        if (hour >= 0) G.clock = hour;
        if (rain) G.rain = G.rainGoal = 1;
        if (s != "title") {
            startPlay();
            botMode = s == "bot" || s == "heat";
        }
        if (s == "heat") G.heat = 4;
        if (s == "pause") G.mode = M_PAUSE;
        for (int i = 0; i < secs * 60; i++) {
            if (s == "heat") G.heat = std::max(G.heat, 3.f);
            step(1 / 60.f);
            updateCamera(1 / 60.f);
        }
        bigMap = map;
        updateCamera(0);
        for (int k = 0; k < 5; k++) renderWorld();
        int t0 = glutGet(GLUT_ELAPSED_TIME);
        renderWorld();
        drawHud(winW, winH, bigMap);
        glFinish();
        std::printf("frame %d ms, gl error %d\n", glutGet(GLUT_ELAPSED_TIME) - t0, glGetError());
        savePpm(shot);
        return 0;
    }
    if (px >= 0) {  // --at X Z also works in a normal run
        G.pl.x = px;
        G.pl.z = pz;
    }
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
    lastMs = glutGet(GLUT_ELAPSED_TIME);
    glutTimerFunc(12, tick, 0);
    glutMainLoop();
    return 0;
}
