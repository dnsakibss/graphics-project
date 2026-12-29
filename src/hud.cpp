// Everything drawn flat on the screen: map, meters, messages, title and pause screens.
#include "hud.h"
#include "online.h"
#include "airport.h"
#include "city.h"
#include "sound.h"
#include "flight.h"
static const V3 AMBER(1, .72f, .25f), TEAL(.30f, .85f, .82f), CREAM(.98f, .95f, .88f), CORAL(1, .42f, .32f), VIOLET(.74f, .46f, 1);
static float textW(const char *s, float size) {
    float w = 0;
    for (; *s; s++) w += glutStrokeWidth(GLUT_STROKE_ROMAN, *s);
    return w * size / 119.05f;
}
static float hudScale = 1;  // window pixels per HUD unit
static void text(float x, float y, float size, const char *s, V3 c, float a = 1, int align = 0,
                 float weight = .11f) {  // align -1 right, 0 left, 1 centre
    float k = size / 119.05f, w = textW(s, size);
    if (align == 1) x -= w / 2;
    if (align == -1) x -= w;
    if (size > 28) {  // thick lettering: many thin strokes give rounded corners
        float rad = size * weight * .5f;
        for (int pass = 0; pass < 2; pass++)
            for (int i = 0; i < 24; i++) {
                float t = i * 2 * PI / 12, q = (rad + (pass ? 0 : 1.6f)) * (i < 12 ? 1 : .5f);
                glPushMatrix();
                glTranslatef(x + std::cos(t) * q, y + std::sin(t) * q, 0);
                glScalef(k, k, 1);
                glLineWidth(std::max(1.5f, size * .035f * hudScale));
                if (pass)
                    glColor4f(c.x, c.y, c.z, a);
                else
                    glColor4f(.03f, .05f, .07f, a * .35f);
                for (const char *p = s; *p; p++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
                glPopMatrix();
            }
        return;
    }
    for (int pass = 0; pass < 2; pass++) {
        glPushMatrix();
        glTranslatef(x, y, 0);
        glScalef(k, k, 1);
        glLineWidth(std::max(1.2f, (size * weight + (pass ? 0 : 2.6f)) * hudScale));
        if (pass)
            glColor4f(c.x, c.y, c.z, a);
        else
            glColor4f(.03f, .05f, .07f, a * .65f);
        for (const char *p = s; *p; p++) glutStrokeCharacter(GLUT_STROKE_ROMAN, *p);
        glPopMatrix();
    }
}
static void rect(float x, float y, float w, float h, V3 c, float a) {
    glColor4f(c.x, c.y, c.z, a);
    glBegin(GL_QUADS);
    glVertex2f(x, y);
    glVertex2f(x + w, y);
    glVertex2f(x + w, y + h);
    glVertex2f(x, y + h);
    glEnd();
}
static void disc(float x, float y, float r, V3 c, float a, int n = 40) {
    glColor4f(c.x, c.y, c.z, a);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(x, y);
    for (int i = 0; i <= n; i++) glVertex2f(x + std::cos(i * 2 * PI / n) * r, y + std::sin(i * 2 * PI / n) * r);
    glEnd();
}
static void arc(float x, float y, float r, float a0, float a1, float w, V3 c, float a) {
    glLineWidth(w * hudScale);
    glColor4f(c.x, c.y, c.z, a);
    glBegin(GL_LINE_STRIP);
    for (int i = 0; i <= 48; i++) {
        float t = mix(a0, a1, i / 48.f);
        glVertex2f(x + std::cos(t) * r, y + std::sin(t) * r);
    }
    glEnd();
}

// Map coordinates: world x grows left on screen when looking along +z, hence the minus.
static void mapQuad(float x0, float z0, float x1, float z1) {
    glVertex2f(-x0, z0);
    glVertex2f(-x1, z0);
    glVertex2f(-x1, z1);
    glVertex2f(-x0, z1);
}
static void portMap() {
    glColor3f(.66f, .62f, .50f);
    glBegin(GL_TRIANGLE_FAN);
    glVertex2f(-CITY / 2, CITY / 2);
    for (int i = 0; i <= 90; i++) {
        float a = i * 2 * PI / 90, r = 300;
        while (r < 800 && !isWater(CITY / 2 + std::cos(a) * r, CITY / 2 + std::sin(a) * r)) r += 4;
        glVertex2f(-(CITY / 2 + std::cos(a) * r), CITY / 2 + std::sin(a) * r);
    }
    glEnd();
    glBegin(GL_QUADS);
    glColor3f(.30f, .33f, .37f);
    mapQuad(-9, -9, CITY + 9, CITY + 9);
    for (int i = 0; i < N; i++)
        for (int j = 0; j < N; j++) {
            Zone z = zoneOf(i, j);
            V3 c = z == Z_PARK                    ? V3(.38f, .58f, .34f)
                   : z == Z_HOME                  ? V3(.52f, .62f, .46f)
                   : z == Z_WORKS                 ? V3(.55f, .52f, .50f)
                   : z == Z_TOWER || z == Z_PLAZA ? V3(.54f, .57f, .63f)
                                                  : V3(.60f, .56f, .52f);
            col(c);
            mapQuad(i * P + 8, j * P + 8, i * P + P - 8, j * P + P - 8);
        }
    for (const Box3 &b : solids)
        if (b.big) {
            col(V3(.74f, .72f, .70f), b.y1 > 30 ? 1.1f : .92f);
            mapQuad(b.x0, b.z0, b.x1, b.z1);
        }
    glEnd();
}
static void mapWorld(float x, float z, float range) {
    if (cityOn)
        cityDrawMap(x, z, range);
    else
        portMap();
    if (online() && !G.gps.on && !G.goal.on) return;
    std::vector<V3> r = G.gps.on ? gpsLine() : routeTo(V3(G.pl.x, G.pl.y, G.pl.z), G.goal.pos);  // a locked GPS comes first
    for (int pass = G.gps.on ? 0 : 1; pass < 2; pass++) {
        glLineWidth((pass ? 5 : 8) * hudScale);
        col(!pass ? V3(.16f, .06f, .26f) : G.gps.on ? VIOLET : AMBER);
        glBegin(GL_LINE_STRIP);
        for (size_t i = 0; i < r.size(); i++) glVertex2f(-r[i].x, r[i].z);
        glEnd();
    }
}
static void pin(float x, float y, float s) {  // its point stands on the place
    for (int k = 0; k < 2; k++) {
        V3 c = k ? VIOLET : V3(.10f, .03f, .17f);
        float e = k ? 1 : 1.3f;
        glColor3f(c.x, c.y, c.z);
        glBegin(GL_TRIANGLES);
        glVertex2f(x, y - (k ? 0 : .3f) * 6 * s);
        glVertex2f(x + 5.4f * e * s, y + 11 * s);
        glVertex2f(x - 5.4f * e * s, y + 11 * s);
        glEnd();
        disc(x, y + 13 * s, 6 * e * s, c, 1, 20);
    }
    disc(x, y + 13 * s, 2.4f * s, CREAM, 1, 14);
}
static void mapDots(float s) {
    for (const Car &c : G.cars)
        if (c.active && sirenOn(c) && c.health > 0) {
            bool f = std::fmod(G.time, .5f) < .25f;
            disc(-c.x, c.z, 4.5f * s, f ? CORAL : TEAL, 1, 12);
        }
    for (const GunShop &g : gunShops) {
        disc(-g.at.x, g.at.z, 6 * s, V3(.12f, .04f, .03f), .9f, 4);
        disc(-g.at.x, g.at.z, 4.4f * s, V3(1, .42f, .26f), 1, 4);
    }
    disc(-GARAGE.x, GARAGE.z, 5 * s, TEAL, 1, 4);
    disc(-CLINIC.x, CLINIC.z, 4 * s, V3(.6f, 1, .7f), 1, 4);
    if (opOn()) {
        for (const Ped &p : G.peds)
            if (p.active && p.foe && p.health > 0) disc(-p.x, p.z, 3.4f * s, CORAL, 1, 10);
        for (const Car &c : G.cars)
            if (c.active && c.ai == AI_FOE && c.health > 0) disc(-c.x, c.z, 5 * s, CORAL, 1, 12);
        for (const V3 &m : op.marks) disc(-(m.x - originX), m.z - originZ, 4 * s, TEAL, 1, 12);
    }
    for (int i = 0; i < NET_MAX; i++)
        if (isMate(i)) {
            disc(-mates[i].x, mates[i].z, 5.6f * s, V3(1, 1, 1), 1, 14);
            disc(-mates[i].x, mates[i].z, 4.2f * s, playerColour(i), 1, 14);
        }
    if (G.goal.on) {
        disc(-G.goal.pos.x, G.goal.pos.z, 6.5f * s, V3(.1f, .1f, .1f), .8f, 16);
        disc(-G.goal.pos.x, G.goal.pos.z, 5 * s, AMBER, 1, 16);
    }
}
static void rimDot(V3 p, V3 c, float cx, float cy, float R, float k) {  // the way to a place beyond the small map
    float dx = p.x - G.pl.x, dz = p.z - G.pl.z;
    if (std::sqrt(dx * dx + dz * dz) * k <= R - 4) return;
    float a = std::atan2(dz, -dx) - G.camYaw;
    disc(cx + std::cos(a) * R, cy + std::sin(a) * R, 8, V3(.05f, .06f, .08f), .9f, 16);
    disc(cx + std::cos(a) * R, cy + std::sin(a) * R, 6, c, 1, 16);
}
static void arrow(float x, float y, float yaw, float s) {
    glPushMatrix();
    glTranslatef(x, y, 0);
    glRotatef(deg(yaw), 0, 0, 1);
    for (int k = 0; k < 2; k++) {
        float e = k ? s : s * 1.35f;
        if (k)
            glColor3f(1, 1, 1);
        else
            glColor3f(.05f, .08f, .1f);
        glBegin(GL_TRIANGLES);
        glVertex2f(0, e * 1.3f);
        glVertex2f(-e * .85f, -e * .9f);
        glVertex2f(0, -e * .4f);
        glVertex2f(0, e * 1.3f);
        glVertex2f(0, -e * .4f);
        glVertex2f(e * .85f, -e * .9f);
        glEnd();
    }
    glPopMatrix();
}
static void miniMap(float cx, float cy, float R) {
    disc(cx, cy, R + 5, V3(.05f, .08f, .10f), .75f, 60);
    glClear(GL_STENCIL_BUFFER_BIT);
    glEnable(GL_STENCIL_TEST);
    glStencilFunc(GL_ALWAYS, 1, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
    disc(cx, cy, R, V3(.16f, .42f, .50f), 1, 60);
    glStencilFunc(GL_EQUAL, 1, 255);
    glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    float k = R / (G.pl.car >= 0 ? 125.f : 85.f);
    glPushMatrix();
    glTranslatef(cx, cy, 0);
    glScalef(k, k, 1);
    glRotatef(-deg(G.camYaw), 0, 0, 1);
    glTranslatef(G.pl.x, -G.pl.z, 0);
    mapWorld(G.pl.x, G.pl.z, R / k);
    mapDots(1.2f);
    if (G.gps.on) {
        glPushMatrix();
        glTranslatef(-G.gps.pos.x, G.gps.pos.z, 0);
        glRotatef(deg(G.camYaw), 0, 0, 1);  // upright, however the map turns
        pin(0, 0, 1.2f);
        glPopMatrix();
    }
    glPopMatrix();
    glDisable(GL_STENCIL_TEST);
    if (G.goal.on) rimDot(G.goal.pos, AMBER, cx, cy, R, k);
    if (G.gps.on) rimDot(G.gps.pos, VIOLET, cx, cy, R, k);
    for (int i = 0; i < NET_MAX; i++)
        if (isMate(i)) rimDot(V3(mates[i].x, 0, mates[i].z), playerColour(i), cx, cy, R, k);
    arrow(cx, cy, G.pl.yaw - G.camYaw, 8);
    float a = PI / 2 - G.camYaw;
    text(cx + std::cos(a) * (R - 2), cy + std::sin(a) * (R - 2) - 6, 13, "N", CREAM, 1, 1);
}
static void meter(float x, float y, float w, float v, V3 c) {
    rect(x - 2, y - 2, w + 4, 11, V3(.04f, .06f, .08f), .6f);
    rect(x, y, w, 7, c * .3f, .8f);
    rect(x, y, w * clampf(v, 0, 1), 7, c, 1);
}
static void wrapText(float x, float y, float size, const std::string &s, float maxw, V3 c, int align = 1) {
    std::vector<std::string> lines(1);
    size_t i = 0;
    while (i < s.size()) {
        size_t j = s.find(' ', i);
        if (j == std::string::npos) j = s.size();
        std::string w = s.substr(i, j - i), t = lines.back().empty() ? w : lines.back() + " " + w;
        if (textW(t.c_str(), size) > maxw && !lines.back().empty())
            lines.push_back(w);
        else
            lines.back() = t;
        i = j + 1;
    }
    for (size_t k = 0; k < lines.size(); k++)
        text(x, y + (lines.size() - 1 - k) * size * 1.55f, size, lines[k].c_str(), c, 1, align);
}
static void controls(float x, float y, float s) {
    static const char *K[][2] = {{"W A S D", "Walk, drive or fly (arrow keys fly too)"},
                                 {"Mouse", "Look around (arrow keys work too)"},
                                 {"Left Shift", "Sprint"},
                                 {"Space", "Jump, climb a wall, or handbrake"},
                                 {"Left Ctrl", "Stealth mode"},
                                 {"Mouse buttons", "Right: aim and lock on. Left: fire"},
                                 {"R / T", "Reload / take cover"},
                                 {"Tab (hold)", "Weapon wheel, or 1 to 6"},
                                 {"Caps Lock or X", "Special ability: slow motion"},
                                 {"F", "Get in or out, also with a friend who drives"},
                                 {"E", "Horn, gun shop, or hold: help up a friend"},
                                 {"Q (hold)", "Radio wheel, or dot and comma"},
                                 {"C", "Look behind"},
                                 {"H or K", "Headlights on or off"},
                                 {"M / N", "Map, GPS and landing / landing gear"},
                                 {"J", "Go to a place in the city"},
                                 {"V", "Camera: third or first person"},
                                 {"G / B", "Better graphics / weather"},
                                 {"Y / U", "Skip ahead two hours / sound on or off"},
                                 {"O", "Play online with friends, and its missions"},
                                 {"I", "Online: write to your friends"},
                                 {"F3 / L / F11", "Fps / 60 fps limit / full screen"},
                                 {"P or Esc", "Pause"}};
    for (size_t i = 0; i < sizeof K / sizeof *K; i++) {
        text(x - 16, y - i * s * 2, s, K[i][0], AMBER, 1, -1);
        text(x + 16, y - i * s * 2, s, K[i][1], CREAM);
    }
}
static void gunIcon(int kind, float x, float y, float s) {  // seen from the side
    glPushMatrix();
    glTranslatef(x, y, 0);
    glScalef(s, s, .001f);
    glRotatef(90, 0, 1, 0);
    drawGun(kind);
    glPopMatrix();
}
static void gunReadout(float W) {
    if (G.fly >= 0) return;
    const Player &p = G.pl;
    const Gun &g = GUNS[p.gun];
    float x = W - 28, y = p.car >= 0 ? 196 : 34;
    char b[64];
    rect(x - 196, y - 14, 208, 66, V3(.62f, .66f, .70f), .42f);
    float len = GUNS[p.gun].muzzle + (p.gun >= G_SHOTGUN ? .36f : p.gun == G_SMG ? .30f : .05f), s = std::min(105 / len, 330.f);
    gunIcon(p.gun, x - 186 + (len - g.muzzle) * s, y + 14, s);
    if (p.gun) {
        std::snprintf(b, sizeof b, "%d", p.mag[p.gun]);
        text(x - 34, y + 16, 24, b, p.mag[p.gun] ? CREAM : CORAL, 1, -1);
        std::snprintf(b, sizeof b, "%d", p.ammo[p.gun]);
        text(x, y + 16, 13, b, CREAM, 1, -1);
    }
    text(x, y - 6, 11, p.reload > 0 ? "Reloading" : g.name, p.reload > 0 ? AMBER : CREAM, 1, -1);
}
static void scopeView(float W, float H) {
    float cx = W / 2, cy = H / 2, R = H * .44f;
    glColor4f(.01f, .012f, .015f, 1);
    glBegin(GL_QUAD_STRIP);
    for (int i = 0; i <= 64; i++) {
        float a = i * 2 * PI / 64;
        glVertex2f(cx + std::cos(a) * R, cy + std::sin(a) * R);
        glVertex2f(cx + std::cos(a) * (W + H), cy + std::sin(a) * (W + H));
    }
    glEnd();
    rect(cx - R, cy - .6f, R - 10, 1.2f, V3(), .9f);
    rect(cx + 10, cy - .6f, R - 10, 1.2f, V3(), .9f);
    rect(cx - .6f, cy - R, 1.2f, R - 10, V3(), .9f);
    rect(cx - .6f, cy + 10, 1.2f, R - 10, V3(), .9f);
    disc(cx, cy, 1.6f, CORAL, 1, 10);
}
static void pickWheel(float W, float H) {  // the weapons, or the radio stations
    bool guns = G.wheel == W_GUNS;
    int n = guns ? (int)G_KINDS : RADIO_KINDS;
    float x = W / 2, y = H / 2, R = 236, r = 84, part = 2 * PI / n;
    rect(0, 0, W, H, V3(.02f, .05f, .07f), .35f);
    for (int i = 0; i < n; i++) {
        float mid = PI / 2 - i * part, a0 = mid - part / 2 + .02f, a1 = mid + part / 2 - .02f;
        bool at = i == G.wheelAt, own = !guns || G.pl.own[i];
        V3 c = at ? V3(.16f, .42f, .46f) : V3(.05f, .08f, .10f);
        glColor4f(c.x, c.y, c.z, at ? .92f : .74f);
        glBegin(GL_QUAD_STRIP);
        for (int k = 0; k <= 24; k++) {
            float a = mix(a0, a1, k / 24.f);
            glVertex2f(x + std::cos(a) * r, y + std::sin(a) * r);
            glVertex2f(x + std::cos(a) * R, y + std::sin(a) * R);
        }
        glEnd();
        if (at) arc(x, y, R + 5, a0, a1, 5, AMBER, 1);
        float mx = x + std::cos(mid) * (R + r) / 2, my = y + std::sin(mid) * (R + r) / 2;
        if (guns) {
            float len = GUNS[i].muzzle + (i >= G_SHOTGUN ? .36f : i == G_SMG ? .30f : .05f), s = std::min(96 / len, 300.f);
            gunIcon(i, mx - 48 + (len - GUNS[i].muzzle) * s, my, s);
            char b[48];
            if (own && i)
                std::snprintf(b, sizeof b, "%d / %d", G.pl.mag[i], G.pl.ammo[i]);
            else
                std::snprintf(b, sizeof b, "%s", own ? "" : "not bought");
            text(mx, my - 36, 11, b, own ? CREAM : CORAL, 1, 1);
        } else
            text(mx, my - 6, 14, radioName(i), CREAM, 1, 1);
    }
    disc(x, y, r - 5, V3(.04f, .06f, .08f), .85f);
    wrapText(x, y + 2, 14, guns ? GUNS[G.wheelAt].name : radioName(G.wheelAt), 130, AMBER);
    text(x, y - 26, 10, guns ? "Let go of Tab" : "Let go of Q", CREAM, .8f, 1);
}
static void gunCross(float x, float y) {
    float k = 5 + G.kick * 260 + GUNS[G.pl.gun].spread * (G.aiming ? 180 : 420) + len(V3(G.pl.vx, 0, G.pl.vz)) * 1.4f;
    for (int pass = 0; pass < 2; pass++) {
        V3 c = pass ? G.lock >= 0 ? CORAL : CREAM : V3(.03f, .04f, .05f);
        float t = pass ? .8f : 1.8f, a = pass ? .95f : .5f;
        rect(x - k - 8, y - t, 8, 2 * t, c, a);
        rect(x + k, y - t, 8, 2 * t, c, a);
        rect(x - t, y - k - 8, 2 * t, 8, c, a);
        rect(x - t, y + k, 2 * t, 8, c, a);
    }
}
static void gunList(float W, float H) {
    float w = std::min(W - 60, 860.f), x = (W - w) / 2, row = 74, top = H / 2 + 150;
    char b[96];
    rect(0, 0, W, H, V3(.03f, .06f, .08f), .55f);
    rect(x, top - 5 * row - 60, w, 5 * row + 132, V3(.05f, .08f, .10f), .93f);
    rect(x, top + 68, w, 4, V3(.75f, .20f, .12f), 1);
    text(x + 24, top + 24, 26, gunShopName(), AMBER);
    std::snprintf(b, sizeof b, "$%d", G.pl.cash);
    text(x + w - 24, top + 24, 26, b, V3(.62f, .95f, .62f), 1, -1);
    for (int k = 1; k < G_KINDS; k++) {
        const Gun &g = GUNS[k];
        float y = top - k * row;
        int price = G.pl.own[k] ? g.boxPrice : g.price;
        bool can = G.pl.cash >= price;
        rect(x + 12, y + 3, w - 24, row - 7, G.pl.own[k] ? V3(.13f, .30f, .24f) : V3(.55f, .60f, .64f), G.pl.own[k] ? .55f : .16f);
        rect(x + 58, y + 7, 196, row - 15, V3(.70f, .74f, .77f), .75f);
        std::snprintf(b, sizeof b, "%d", k);
        text(x + 34, y + 28, 22, b, AMBER, 1, 1);
        gunIcon(k, x + (k < G_SHOTGUN ? 142 : 130), y + 34, k == G_PISTOL ? 235.f : k == G_SMG ? 190.f : 150.f);
        text(x + 272, y + 42, 17, g.name, CREAM);
        text(x + 272, y + 20, 10.5f, g.about, CREAM);
        std::snprintf(b, sizeof b, "$%d", price);
        text(x + w - 28, y + 40, 18, b, can ? V3(.62f, .95f, .62f) : CORAL, 1, -1);
        if (G.pl.own[k])
            std::snprintf(b, sizeof b, "+%d rounds, you have %d", g.box, G.pl.mag[k] + G.pl.ammo[k]);
        else
            std::snprintf(b, sizeof b, "with %d rounds", g.mag + g.box);
        text(x + w - 28, y + 20, 10.5f, b, CREAM, 1, -1);
    }
    text(W / 2, top - 5 * row - 36, 14, "Press 1 to 5 to buy, E to leave", TEAL, 1, 1);
}
bool hudOff;
std::string speedText;
// The weather buttons of the pause screen, in HUD units.
static const float WB_W = 118, WB_H = 34, WB_GAP = 10, WB_Y = 98;
static float hudUnit(int w, int h) {
    return clampf(std::min(h / 720.f, w / 900.f), .7f, 3.f);
}
static float weatherX(int i, float W) {
    return W / 2 + (i - W_KINDS / 2.f) * (WB_W + WB_GAP) + WB_GAP / 2;
}
int weatherButtonAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h);
    x /= u;
    y = (h - y) / u;
    for (int i = 0; i < W_KINDS; i++)
        if (x >= weatherX(i, w / u) && x < weatherX(i, w / u) + WB_W && y >= WB_Y && y < WB_Y + WB_H) return i;
    return -1;
}
static void weatherButtons(float W) {
    text(W / 2, WB_Y + WB_H + 12, 15, "Weather (click, or press B)", CREAM, 1, 1);
    for (int i = 0; i < W_KINDS; i++) {
        float x = weatherX(i, W);
        bool on = i == weather;
        rect(x, WB_Y, WB_W, WB_H, on ? V3(.72f, .42f, .06f) : V3(.16f, .26f, .31f), 1);
        text(x + WB_W / 2, WB_Y + 11, 14, WEATHER_NAMES[i], CREAM, 1, 1);
    }
}
// The list of places to go to, one column for each part of the city.
int placeMenu = -1;
bool bigMapWhole = false;
bool longMap() { return cityOn && mapZ1 - mapZ0 > 30000; }
// The part of the world on the big map: its centre and how many metres 800 map units cover.
static float mvX, mvZ, mvRange = 800;
static float wholeRange() { return cityOn ? 1.04f * std::max(mapZ1 - mapZ0, mapX1 - mapX0) : 800; }
static float mapUnits(int h, float u) { return (h / u - 80) / mvRange; }  // HUD units per metre
static V3 mapPoint(float x, float y, int w, int h) {
    float u = hudUnit(w, h), k = mapUnits(h, u);
    return V3(mvX - (x - w / 2.f) / u / k, 0, mvZ + (h / 2.f - y) / u / k);
}
static void mapKeep() {  // some of the map always stays in sight
    mvX = cityOn ? clampf(mvX, mapX0, mapX1) : clampf(mvX, 0, CITY);
    mvZ = cityOn ? clampf(mvZ, mapZ0, mapZ1) : clampf(mvZ, 0, CITY);
}
void mapReset() {
    bool near = longMap() && !bigMapWhole;
    mvRange = near ? 9500 : wholeRange();
    mvX = near ? G.pl.x : cityOn ? (mapX0 + mapX1) / 2 : CITY / 2;
    mvZ = near ? G.pl.z : cityOn ? (mapZ0 + mapZ1) / 2 : CITY / 2;
}
void mapCentre() {
    mvX = G.pl.x;
    mvZ = G.pl.z;
}
void mapZoom(float by, float x, float y, int w, int h) {
    V3 a = mapPoint(x, y, w, h);
    mvRange = clampf(mvRange * by, cityOn ? 300.f : 160.f, wholeRange());
    V3 b = mapPoint(x, y, w, h);
    mvX += a.x - b.x;
    mvZ += a.z - b.z;
    mapKeep();
}
void mapPan(float dx, float dy, int w, int h) {
    float u = hudUnit(w, h), k = mapUnits(h, u);
    mvX += dx / u / k;
    mvZ += dy / u / k;
    mapKeep();
}
void mapShift(V3 d) {
    mvX += d.x;
    mvZ += d.z;
}
static const float MB = 44;
static float mapButtonY(int i, float H) { return H / 2 + 50 - i * (MB + 8); }
int mapButtonAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h);
    x /= u;
    y = (h - y) / u;
    for (int i = 0; i < 3; i++)
        if (x > w / u - 24 - MB && x < w / u - 24 && y > mapButtonY(i, h / u) && y < mapButtonY(i, h / u) + MB) return i;
    return -1;
}
bool mapPick(float x, float y, int w, int h) {
    float u = hudUnit(w, h), k = mapUnits(h, u);
    V3 p = mapPoint(x, y, w, h);
    if (G.fly >= 0 && onRunway(p, std::max(60.f, 16 / k))) {
        return true;
    }
    if (G.gps.on) {  // on the pin, from its point to its round head
        float dx = (p.x - G.gps.pos.x) * k, dy = (p.z - G.gps.pos.z) * k;
        if (std::fabs(dx) < 20 && dy > -18 && dy < 42) {
            gpsOff();
            return false;
        }
    }
    if (!gpsLock(p, 16 / k)) {
        G.note = "No street leads there";
        G.noteTime = 3;
    }
    return false;
}
static void distText(char *b, size_t n, float m) {
    if (m < 995)
        std::snprintf(b, n, "%d m", (int)(m < 100 ? m / 10 + .5f : m / 50 + .5f) * (m < 100 ? 10 : 50));
    else
        std::snprintf(b, n, "%.1f km", m / 1000);
}
static const float LB_W = 330, LB_H = 42, LB_Y = 44;
static bool canLand() { return G.fly >= 0 && airfield.on && flyers[G.fly].air && !(guide.on && guide.left < 4500); }
bool landButtonAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h);
    return canLand() && std::fabs(x / u - w / u / 2) < LB_W / 2 && (h - y) / u > LB_Y && (h - y) / u < LB_Y + LB_H;
}
static void landingMap(float midX, float midZ, float k, float W, float H) {  // the runway, and the way in
    auto put = [&](V3 p) { return V3(W / 2 + (midX - p.x) * k, H / 2 + (p.z - midZ) * k, 0); };
    auto line = [&](V3 a, V3 b, float w, V3 c) {
        glLineWidth(w * hudScale);
        col(c);
        glBegin(GL_LINES);
        glVertex2f(a.x, a.y);
        glVertex2f(b.x, b.y);
        glEnd();
    };
    V3 a = put(airfield.at(-1600, 0)), b = put(airfield.at(1600, 0));
    line(a, b, 7, VIOLET);
    line(a, b, 3, CREAM);
    if (guide.on) {
        V3 p = put(V3(G.pl.x, 0, G.pl.z)), q = put(guidePoint(0)), r = put(guidePoint(1));
        if (guide.phase == 0) line(p, q, 3, VIOLET);
        line(guide.phase == 0 ? q : p, r, 3, VIOLET);
    }
    if (!canLand()) return;
    V3 m = (a + b) * .5f;
    const char *s = guide.on ? "Landing here" : "Runway: double-click to land";
    float tw = textW(s, 12) / 2 + 6;
    rect(m.x - tw, m.y + 14, tw * 2, 20, V3(.30f, .16f, .50f), .92f);
    text(m.x, m.y + 19, 12, s, CREAM, 1, 1);
    rect(W / 2 - LB_W / 2, LB_Y, LB_W, LB_H, V3(.42f, .22f, .70f), .96f);
    text(W / 2, LB_Y + 15, 15, guide.on ? "Go straight to the runway (Enter)" : "Land at the airport (Enter)", CREAM, 1, 1);
}
static void landingPanel(float x, float y) {
    static const char *const SAY[] = {"Flying to the airport", "On the approach", "Rolling out"};
    char d[32];
    distText(d, sizeof d, guide.left);
    std::string to = std::string("Runway, ") + d + (guide.left > 4500 ? "   Enter: go there now" : "");
    float w = std::max(236.f, 28 + textW(to.c_str(), 11));
    rect(x, y, w, 70, V3(.05f, .06f, .10f), .78f);
    rect(x, y, 4, 70, VIOLET, 1);
    text(x + 18, y + 47, 15, SAY[guide.phase], CREAM);
    text(x + 18, y + 29, 11, guide.phase == 2 ? "Dhaka airport" : to.c_str(), VIOLET);
    text(x + 18, y + 11, 11, "Steer to take the controls back", CREAM);
}
static void mapButtons(float W, float H) {
    for (int i = 0; i < 3; i++) {
        float x = W - 24 - MB, y = mapButtonY(i, H), cx = x + MB / 2, cy = y + MB / 2;
        rect(x, y, MB, MB, V3(.05f, .08f, .10f), .9f);
        if (i < 2) rect(cx - 10, cy - 1.8f, 20, 3.6f, CREAM, 1);
        if (!i) rect(cx - 1.8f, cy - 10, 3.6f, 20, CREAM, 1);
        if (i == 2) arrow(cx, cy, 0, 9);
    }
}
static void turnSign(float x, float y, int t) {  // an arrow of about 40 by 40 units
    std::vector<V3> p;
    float s = t == T_LEFT || t == T_KEEP_LEFT ? -1.f : 1.f;
    p.push_back(V3(t == T_AHEAD ? 0 : -7 * s, -17, 0));
    if (t == T_AHEAD)
        p.push_back(V3(0, 7, 0));
    else if (t == T_LEFT || t == T_RIGHT) {
        p.push_back(V3(-7 * s, 6, 0));
        p.push_back(V3(6 * s, 6, 0));
    } else if (t == T_BACK) {
        for (int i = 0; i <= 10; i++) p.push_back(V3(-std::cos(i * PI / 10) * 7, 5 + std::sin(i * PI / 10) * 8, 0));
        p.push_back(V3(7, -5, 0));
    } else {
        p.push_back(V3(-7 * s, -4, 0));
        p.push_back(V3(4 * s, 9, 0));
    }
    V3 e = p.back(), d = norm(e - p[p.size() - 2]), n(-d.y, d.x, 0);
    glLineWidth(5.5f * hudScale);
    glColor3f(CREAM.x, CREAM.y, CREAM.z);
    glBegin(GL_LINE_STRIP);
    for (const V3 &q : p) glVertex2f(x + q.x, y + q.y);
    glEnd();
    glBegin(GL_TRIANGLES);
    V3 a = e + d * 12, b = e + n * 9, c = e - n * 9;
    glVertex2f(x + a.x, y + a.y);
    glVertex2f(x + b.x, y + b.y);
    glVertex2f(x + c.x, y + c.y);
    glEnd();
}
static void gpsPanel(float x, float y) {
    static const char *const SAY[] = {"Straight on", "Turn left", "Turn right", "Keep left", "Keep right", "Turn around"};
    const Gps &g = G.gps;
    char d[32], b[96];
    distText(d, sizeof d, g.turnIn);
    if (g.turn == T_BACK && g.turnIn < 5)
        std::snprintf(b, sizeof b, "Turn around");
    else if (g.turn == T_AHEAD)
        std::snprintf(b, sizeof b, "Straight on");
    else
        std::snprintf(b, sizeof b, "%s in %s", SAY[g.turn], d);
    std::string to = g.name;
    distText(d, sizeof d, g.metres);
    to += std::string(", ") + d;
    std::string street = g.street.empty() ? "" : "onto " + g.street;
    float w = std::max(196.f, 72 + std::max(textW(b, 15), std::max(textW(to.c_str(), 11), textW(street.c_str(), 11))));
    rect(x, y, w, 70, V3(.05f, .06f, .10f), .78f);
    rect(x, y, 4, 70, VIOLET, 1);
    turnSign(x + 32, y + 35, g.turn);
    text(x + 60, y + 47, 15, b, CREAM);
    if (!street.empty()) text(x + 60, y + 29, 11, street.c_str(), CREAM);
    text(x + 60, y + 11, 11, to.c_str(), VIOLET);
}
static const float PB_W = 178, PB_H = 34;
static bool placeBox(int i, float W, float H, float *x, float *y, float *cw) {
    std::vector<std::string> groups;
    int col = 0, row = 0;
    for (int k = 0; k <= i; k++) {
        const std::string &g = spawnPlaces[k].group;
        col = (int)(std::find(groups.begin(), groups.end(), g) - groups.begin());
        if (col == (int)groups.size()) groups.push_back(g);
        row = 0;
        for (int j = 0; j < k; j++) row += spawnPlaces[j].group == g;
    }
    int n = (int)groups.size();
    for (size_t k = i; k < spawnPlaces.size(); k++)
        if (std::find(groups.begin(), groups.end(), spawnPlaces[k].group) == groups.end()) {
            groups.push_back(spawnPlaces[k].group);
            n++;
        }
    *cw = std::min(280.f, (W - 48) / n);
    *x = W / 2 + (col - n / 2.f) * *cw;
    *y = H - 210 - row * 36;
    return row == 0;
}
int placeAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h), bx, by, cw;
    x /= u;
    y = (h - y) / u;
    for (size_t i = 0; i < spawnPlaces.size(); i++) {
        placeBox((int)i, w / u, h / u, &bx, &by, &cw);
        if (x >= bx + 5 && x < bx + cw - 5 && y >= by && y < by + 32) return (int)i;
    }
    return -1;
}
bool placesButtonAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h);
    x /= u;
    y = (h - y) / u;
    return !spawnPlaces.empty() && x > w / u - 28 - PB_W && x < w / u - 28 && y > h / u - 74 && y < h / u - 74 + PB_H;
}
static void placeList(float W, float H) {
    rect(0, 0, W, H, V3(.03f, .08f, .11f), .90f);
    text(W / 2, H - 78, 34, "GO TO A PLACE", AMBER, 1, 1);
    text(W / 2, H - 112, 14, G.pl.car >= 0 ? "The car comes with you" : "You arrive on foot", CREAM, 1, 1);
    for (size_t i = 0; i < spawnPlaces.size(); i++) {
        float x, y, cw;
        const char *group = spawnPlaces[i].group.c_str();
        if (placeBox((int)i, W, H, &x, &y, &cw)) text(x + 8, y + 44, 13 * std::min(1.f, (cw - 16) / textW(group, 13)), group, TEAL);
        bool on = (int)i == placeMenu;
        rect(x + 5, y, cw - 10, 32, on ? V3(.72f, .42f, .06f) : V3(.16f, .26f, .31f), 1);
        const char *name = spawnPlaces[i].name.c_str();
        text(x + 13, y + 11, 12 * std::min(1.f, (cw - 26) / textW(name, 12)), name, CREAM);
    }
    text(W / 2, 40, 15, "Click a place, or use the arrow keys and Enter. J closes the list.", TEAL, 1, 1);
}
// ---------- playing online ----------
static const float ROW_H = 40, MISSION_H = 50;
static float netRowY(int i, float H) { return H - 196 - i * (ROW_H + 8) - (i >= NR_GAMES ? 34 : 0); }
int netRowAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h);
    x = x / u - w / u / 2;
    y = (h - y) / u;
    for (int i = 0; i < netRows(); i++)
        if (std::fabs(x) < 270 && y >= netRowY(i, h / u) && y < netRowY(i, h / u) + ROW_H) return i;
    return -1;
}
static float missionY(int i, float H) { return H - 118 - std::max(1, i) * (MISSION_H + 6); }
int missionAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h);
    x = x / u - w / u / 2;
    y = (h - y) / u;
    for (int i = opOn() ? 0 : 1; i < (opOn() ? 1 : (int)OP_KINDS); i++)
        if (std::fabs(x) < 370 && y >= missionY(i, h / u) && y < missionY(i, h / u) + MISSION_H) return i;
    return -1;
}
static void onlineButton(float H, float &x, float &y, float &bw) {
    x = G.mode == M_TITLE ? 74 : 28;
    y = G.mode == M_TITLE ? 62 : H - 74;
    bw = G.mode == M_TITLE ? 300 : 178;
}
bool onlineButtonAt(float x, float y, int w, int h) {
    float u = hudUnit(w, h), bx, by, bw;
    onlineButton(h / u, bx, by, bw);
    x /= u;
    y = (h - y) / u;
    return x >= bx && x < bx + bw && y >= by && y < by + PB_H;
}
static void drawOnlineButton(float H) {
    float x, y, w;
    onlineButton(H, x, y, w);
    rect(x, y, w, PB_H, V3(.16f, .26f, .31f), 1);
    text(x + w / 2, y + 11, 14, G.mode == M_TITLE ? "Play online with friends (O)" : online() ? "Online game (O)" : "Play online (O)", CREAM, 1, 1);
}
static std::string addressLine() {
    std::vector<std::string> a = netAddresses();
    std::string s;
    for (size_t i = 0; i < a.size() && i < 4; i++) s += (i ? "   or   " : "") + a[i];
    return s.empty() ? "no network found" : s;
}
static void netScreen(float W, float H) {
    rect(0, 0, W, H, V3(.03f, .08f, .11f), .92f);
    text(W / 2, H - 82, 36, "PLAY ONLINE", AMBER, 1, 1);
    bool blink = std::fmod(lastPoll(), 1.f) < .55f;
    text(W / 2, H - 116, 14, online() ? hosting() ? "You are the host of this game" : "You are in a friend's game" : "One of you hosts, the others join. Up to 8 players, all with the same version.", CREAM, 1, 1);
    std::vector<NetGame> none;
    const std::vector<NetGame> &games = online() ? none : netGames(lastPoll());
    if (!online()) text(W / 2 - 266, netRowY(NR_GAMES, H) + ROW_H + 10, 13, games.empty() ? "Games on your network: looking for some ..." : "Games on your network", TEAL);
    for (int i = 0; i < netRows(); i++) {
        float y = netRowY(i, H);
        bool on = i == netMenu.row, field = !online() && (i == NR_NAME || i == NR_ADDRESS);
        rect(W / 2 - 270, y, 540, ROW_H, on ? V3(.72f, .42f, .06f) : V3(.16f, .26f, .31f), field && !on ? .6f : 1);
        std::string s = online() ? "Leave the online game" : i == NR_HOST ? "Host a game on this PC" : i == NR_JOIN ? "Join the friend at this address" : i >= NR_GAMES ? "Join " + games[i - NR_GAMES].name : "";
        if (field) {
            text(W / 2 - 254, y + 14, 14, i == NR_NAME ? "Your name" : "Friend's address", CREAM);
            std::string v = i == NR_NAME ? netMenu.name : netMenu.address;
            bool empty = v.empty() && !on;
            if (on && blink) v += "_";
            text(W / 2 - 80, y + 13, 16, empty ? i == NR_NAME ? "type it here" : "such as 26.14.80.7" : v.c_str(), CREAM, empty ? .5f : 1);
        } else
            text(W / 2, y + 13, 16, s.c_str(), CREAM, 1, 1);
    }
    float y = netRowY(netRows() - 1, H) - 36;
    if (!online() && games.empty()) y -= 30;
    if (online()) {
        for (int i = 0; i < NET_MAX; i++) {
            if (i != myId && !mates[i].on) continue;
            disc(W / 2 - 252, y + 5, 7, playerColour(i), 1, 16);
            text(W / 2 - 232, y, 15, (playerName(i) + (i == 0 ? ", host" : "") + (i == myId ? " (you)" : "")).c_str(), CREAM);
            y -= 26;
        }
        if (hosting()) {
            text(W / 2, y - 14, 15, ("Your address: " + addressLine()).c_str(), AMBER, 1, 1);
            y -= 34;
        }
    }
    if (!netMenu.status.empty()) wrapText(W / 2, y - 36, 15, netMenu.status, 640, netState() == NET_OFF ? CORAL : TEAL);
    text(W / 2, 104, 12.5f, "Same Wi-Fi: the host's game shows up in the list by itself.", CREAM, 1, 1);
    text(W / 2, 82, 12.5f, "Different homes: everybody installs the free Radmin VPN and joins the same network there.", CREAM, 1, 1);
    text(W / 2, 60, 12.5f, "Then type the address that Radmin VPN shows for the host. It begins with 26.", CREAM, 1, 1);
    text(W / 2, 28, 14, "Arrow keys and Enter, or the mouse. Esc closes this.", TEAL, 1, 1);
}
static void missionList(float W, float H) {
    rect(0, 0, W, H, V3(.03f, .08f, .11f), .88f);
    text(W / 2, H - 70, 34, "ONLINE MISSIONS", AMBER, 1, 1);
    char b[128];
    std::snprintf(b, sizeof b, opOn() ? "A mission is running" : playersOn() > 1 ? "%d players are here. Anybody can start one for everybody." : "You are alone here. Your friends can join at any time.", playersOn());
    text(W / 2, H - 100, 13, b, CREAM, 1, 1);
    for (int i = opOn() ? 0 : 1; i < (opOn() ? 1 : (int)OP_KINDS); i++) {
        float x = W / 2 - 370, y = missionY(i, H);
        bool on = i == opMenu, can = !i || playersOn() >= OPS[i].least;
        rect(x, y, 740, MISSION_H, on ? V3(.72f, .42f, .06f) : V3(.16f, .26f, .31f), can ? 1 : .5f);
        float a = can ? 1 : .55f;
        if (!i) {
            text(W / 2, y + 18, 17, (std::string("End this mission: ") + OPS[op.kind].name).c_str(), CREAM, 1, 1);
            break;
        }
        std::snprintf(b, sizeof b, "%d", i);
        text(x + 26, y + 16, 20, b, on ? CREAM : AMBER, a, 1);
        text(x + 54, y + 28, 16, OPS[i].name, CREAM, a);
        text(x + 54, y + 9, 11.5f, OPS[i].about, CREAM, a);
        text(x + 724, y + 29, 11.5f, OPS[i].versus ? "Against each other" : "Together", OPS[i].versus ? V3(1, .72f, .62f) : V3(.62f, .95f, .72f), a, -1);
        if (OPS[i].least > 1) text(x + 724, y + 9, 11, "2 players or more", CREAM, a, -1);
    }
    if (hosting()) text(W / 2, 62, 14, ("Friends join you at: " + addressLine()).c_str(), AMBER, 1, 1);
    if (G.noteTime > 0) text(W / 2, 86, 15, G.note.c_str(), TEAL, 1, 1);
    text(W / 2, 30, 14, "Arrow keys and Enter, a number, or the mouse. O closes this. To leave the online game: Esc, then O.", TEAL, 1, 1);
}
static void nameTags(float u) {
    for (int i = 0; i < NET_MAX; i++) {
        if (!isMate(i)) continue;
        const Mate &m = mates[i];
        float x, y, d = dist2d(m.x, m.z, G.pl.x, G.pl.z), up = m.fly >= 0 ? 8 : m.car >= 0 ? SPEC[G.cars[m.car].type].height + .5f : m.down ? .9f : 2.15f;
        if (m.car >= 0 && m.car == G.pl.car) continue;
        if (m.rides) up += .55f;
        if ((d > 400 && !m.down) || d > 1500 || !onPicture(V3(m.x, m.y + up, m.z), x, y)) continue;
        if (opVersus() && op.kind == OP_DUEL && d > 25) continue;  // no hints in a shootout
        if (op.kind == OP_HUNT && op.phase == 1 && d > 60) continue;
        x /= u, y /= u;
        float a = d < 200 ? 1 : .7f;
        char b[48];
        std::snprintf(b, sizeof b, d > 60 ? "%s  %d m" : "%s", m.name.c_str(), (int)d);
        text(x, y + 10, 13, b, m.down ? CORAL : playerColour(i), a, 1);
        if (m.down)
            text(x, y + 28, 12, std::fmod(G.time, .8f) < .5f ? "NEEDS HELP" : "", CORAL, 1, 1);
        else {
            rect(x - 25, y + 1, 50, 5, V3(.04f, .06f, .08f), .6f * a);
            rect(x - 24, y + 2, 48 * clampf(m.health / 100, 0, 1), 3, m.health < 35 ? CORAL : V3(.42f, .85f, .48f), a);
        }
    }
}
static void onlinePanel(float W, float H) {
    char b[96];
    if (opOn()) {
        float y = H - 44;
        text(28, y, 17, op.text.c_str(), CREAM);
        if (G.goal.on) {
            std::snprintf(b, sizeof b, "%d m", (int)dist2d(G.pl.x, G.pl.z, G.goal.pos.x, G.goal.pos.z));
            text(28, y - 24, 14, b, AMBER);
        }
        if (op.lives >= 0) {
            std::snprintf(b, sizeof b, "Team lives: %d", op.lives);
            text(G.goal.on ? 100 : 28, y - 24, 14, b, op.lives < 2 ? CORAL : TEAL);
        }
        if (op.phase == 1 && op.timer > 0) {
            std::snprintf(b, sizeof b, "%d:%02d", (int)op.timer / 60, (int)op.timer % 60);
            text(W / 2, H - 52, 30, b, op.timer < 10 ? CORAL : CREAM, 1, 1);
        }
        if (op.phase == 1 && op.bar >= 0 && !op.barName.empty()) {
            bool bad = op.kind == OP_HUNT || ((op.kind == OP_BUS || op.kind == OP_ESCORT) && op.bar < .4f);
            text(W / 2, H - 78, 13, op.barName.c_str(), CREAM, 1, 1);
            rect(W / 2 - 112, H - 96, 224, 12, V3(.04f, .06f, .08f), .7f);
            rect(W / 2 - 110, H - 94, 220 * clampf(op.bar, 0, 1), 8, bad ? CORAL : AMBER, 1);
        }
        if (op.phase == 0 && op.timer < 3.5f) {
            std::snprintf(b, sizeof b, "%d", std::max(1, (int)std::ceil(op.timer)));
            text(W / 2, H / 2 - 60, 90, b, AMBER, 1, 1);
        }
    }
    std::vector<int> who;
    for (int i = 0; i < NET_MAX; i++)
        if (i == myId || mates[i].on) who.push_back(i);
    if (opOn()) std::stable_sort(who.begin(), who.end(), [](int a, int c) { return op.score[a] > op.score[c]; });
    float y = H - (G.heat > 0 ? 172 : 108);
    for (int i : who) {
        bool down = i == myId ? G.mode == M_DOWN || G.mode == M_CAUGHT : mates[i].down;
        disc(W - 34, y + 5, 5, playerColour(i), 1, 12);
        std::string s = playerName(i);
        if (opOn() && !(op.in >> i & 1)) s += " (waits)";
        if (opOn() && op.kind != OP_RACE && op.kind != OP_HUNT && (op.in >> i & 1)) std::snprintf(b, sizeof b, "%s  %d", s.c_str(), op.score[i]);
        else std::snprintf(b, sizeof b, "%s", s.c_str());
        text(W - 48, y, 13, b, down ? CORAL : CREAM, i == myId ? 1 : .85f, -1);
        y -= 20;
    }
    y = H - 104;
    for (const ChatLine &l : chat) {
        text(28, y, 13, l.text.c_str(), CREAM, clampf(l.t, 0, 1));
        y -= 20;
    }
    if (G.hitMark > 0) {
        glLineWidth(2.4f * hudScale);
        glColor4f(1, .35f, .25f, clampf(G.hitMark * 6, 0, 1));
        glBegin(GL_LINES);
        for (int k = 0; k < 4; k++) {
            float dx = k & 1 ? 1.f : -1.f, dy = k & 2 ? 1.f : -1.f;
            glVertex2f(W / 2 + dx * 9, H / 2 + dy * 9);
            glVertex2f(W / 2 + dx * 17, H / 2 + dy * 17);
        }
        glEnd();
    }
}
static void writingLine(float W) {
    rect(W / 2 - 330, 214, 660, 34, V3(.04f, .07f, .09f), .85f);
    std::string s = "To everybody: " + netMenu.line + (std::fmod(lastPoll(), 1.f) < .55f ? "_" : "");
    text(W / 2 - 316, 225, 14, s.c_str(), CREAM);
}
void drawHud(int w, int h, bool bigMap) {
    if (hudOff) return;
    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    gluOrtho2D(0, w, 0, h);
    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_LIGHTING);
    glDisable(GL_FOG);
    glDisable(GL_TEXTURE_2D);
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glEnable(GL_LINE_SMOOTH);
    float u = hudUnit(w, h), W = w / u, H = h / u;
    hudScale = u;
    glScalef(u, u, 1);
    char b[128];
    if (netMenu.open || (opMenu >= 0 && G.mode != M_TITLE)) {
        if (netMenu.open)
            netScreen(W, H);
        else
            missionList(W, H);
        glDisable(GL_LINE_SMOOTH);
        return;
    }
    if (G.mode == M_TITLE) {
        glBegin(GL_QUADS);
        glColor4f(.03f, .08f, .11f, .88f);
        glVertex2f(0, 0);
        glVertex2f(0, H);
        glColor4f(.03f, .08f, .11f, 0);
        glVertex2f(W * .72f, H);
        glVertex2f(W * .72f, 0);
        glEnd();
        if (cityOn) {
            text(70, H - 230, maps[mapNow].city.size() > 6 ? 78 : 96, maps[mapNow].city.c_str(), AMBER, 1, 0, .13f);
            text(74, H - 278, 17, "Real streets, honking rickshaws and one silver Fielder", CREAM);
            text(74, 40, 10, "Map data: OpenStreetMap contributors, Overture Maps Foundation. License ODbL", CREAM);
        } else {
            text(70, H - 190, 78, "PORT", CREAM, 1, 0, .13f);
            text(70, H - 290, 78, "CALDER", AMBER, 1, 0, .13f);
            text(74, H - 330, 17, "An open city, a fast courier and a lot of bad parking", CREAM);
        }
        text(W - 24, 24, 12, GAME_VERSION, CREAM, 1, -1);
        if (maps.size() > 1) {
            text(74, 236, 13, "Choose a map with the left and right arrows", CREAM);
            text(74, 204, 21, ("<  " + maps[mapNow].title + "  >").c_str(), AMBER);
        }
        if (std::fmod(G.time, 1.4f) < 1) text(74, 150, 24, "Press Enter to start", TEAL);
        std::string n;
        if (G.mission > 0) {
            missionName(G.mission, n);
            std::snprintf(b, sizeof b, "Continues your save: %s, $%d", n.c_str(), G.pl.cash);
            text(74, 112, 14, b, CREAM);
        }
        drawOnlineButton(H);
        glDisable(GL_LINE_SMOOTH);
        return;
    }
    if (placeMenu >= 0) {
        placeList(W, H);
        glDisable(GL_LINE_SMOOTH);
        return;
    }
    if (bigMap) {
        rect(0, 0, W, H, V3(.07f, .20f, .26f), .94f);
        float k = (H - 80) / 800;
        glPushMatrix();
        glTranslatef(W / 2, H / 2, 0);
        glScalef(k, k, 1);
        float z = mvRange / 800, midX = mvX, midZ = mvZ;  // metres per map unit
        glScalef(1 / z, 1 / z, 1);
        glTranslatef(midX, -midZ, 0);
        mapWorld(midX, midZ, std::sqrt(W * W + H * H) / 2 * z / k);
        mapDots(1.8f * z);
        arrow(-G.pl.x, G.pl.z, G.pl.yaw, 13 * z);
        glPopMatrix();
        if (cityOn) {  // names of the main streets, once each
            std::vector<int> best(streetNames.size(), -1);
            int minRank = mvRange < 2000 ? 1 : mvRange < 5000 ? 3 : spawnPlaces.empty() ? 3 : 4;  // smaller streets close up
            float hw = W / 2 * z / k, hh = H / 2 * z / k;
            for (size_t i = 0; i < roads.size(); i++) {
                int n = roads[i].name;
                const RoadNode &a = nodes[roads[i].a];
                if (n && roads[i].rank >= minRank && std::fabs(a.x - midX) < hw && std::fabs(a.z - midZ) < hh && (best[n] < 0 || roads[i].len > roads[best[n]].len)) best[n] = (int)i;
            }
            std::vector<V3> used;  // x, y, half a width: no name covers another
            auto name = [&](float x, float zz, const char *s, V3 c, float size) {
                float sx = W / 2 + (-x + midX) * k / z, sy = H / 2 + (zz - midZ) * k / z, tw = textW(s, size) / 2 + 4;
                if (sx < 330 || sx > W - 10 || sy < 90 || sy > H - 20) return;
                for (const V3 &u : used)
                    if (std::fabs(u.x - sx) < u.z + tw && std::fabs(u.y - sy) < 17) return;
                used.push_back(V3(sx, sy, tw));
                rect(sx - tw, sy - 4, tw * 2, 17, V3(.05f, .08f, .10f), .72f);
                text(sx, sy, size, s, c, 1, 1);
            };
            if (airfield.on && mvRange < 6000) name(carParkDoor().x, carParkDoor().z, "Car park entrance", AMBER, 10);
            for (const SpawnPlace &s : spawnPlaces) name(s.x, s.z, s.name.c_str(), AMBER, 10);
            for (size_t n = 1; n < best.size(); n++)
                if (best[n] >= 0) {
                    V3 m = wayPoint(best[n] * 2, roads[best[n]].len / 2, 0);
                    name(m.x, m.z, streetNames[n].c_str(), CREAM, spawnPlaces.empty() ? 10 : 8);
                }
            text(40, 66, 9, "Map data: OpenStreetMap contributors, Overture Maps Foundation", CREAM);
        }
        if (G.fly >= 0 && airfield.on) landingMap(midX, midZ, k / z, W, H);
        if (G.gps.on)  // over the names
            pin(W / 2 + (midX - G.gps.pos.x) * k / z, H / 2 + (G.gps.pos.z - midZ) * k / z, 1.8f * k);
        rect(24, H - (G.gps.on ? 330 : 256), 300, G.gps.on ? 330 : 256, V3(.05f, .08f, .10f), .78f);
        wrapText(40, H - 120, 26, maps[mapNow].title, 260, CREAM, 0);
        disc(50, H - 150, 7, AMBER, 1);
        text(68, H - 156, 14, "Current job", CREAM);
        disc(50, H - 178, 7, TEAL, 1, 4);
        text(68, H - 184, 14, "Respray garage", CREAM);
        disc(50, H - 206, 7, V3(.6f, 1, .7f), 1, 4);
        text(68, H - 212, 14, "Clinic", CREAM);
        disc(50, H - 234, 7, V3(1, .42f, .26f), 1, 4);
        text(68, H - 240, 14, "Gun shop", CREAM);
        if (G.gps.on) {
            char d[32];
            distText(d, sizeof d, G.gps.metres);
            pin(50, H - 270, .75f);
            text(68, H - 268, 14, ("GPS, " + std::string(d)).c_str(), VIOLET);
            wrapText(68, H - 306, 12, G.gps.name, 230, CREAM, 0);
        }
        mapButtons(W, H);
        rect(0, 0, W, 30, V3(.05f, .08f, .10f), .85f);
        text(W / 2, 10, 12, "Wheel or + and -: zoom.   Drag or arrow keys: move.   Double-click: set the GPS, double-click the pin to remove it.   M: close", CREAM, 1, 1);
        if (G.noteTime > 0) text(W / 2, H - 40, 18, G.note.c_str(), TEAL, clampf(G.noteTime, 0, 1), 1);
        glDisable(GL_LINE_SMOOTH);
        return;
    }
    if (G.shop >= 0) {
        gunList(W, H);
        if (G.noteTime > 0) text(W / 2, 40, 18, G.note.c_str(), TEAL, clampf(G.noteTime, 0, 1), 1);
        glDisable(GL_LINE_SMOOTH);
        return;
    }
    bool scope = G.aiming && G.pl.gun == G_MARKSMAN && G.pl.gait.aim > .6f && G.pl.car < 0;
    if (scope) scopeView(W, H);
    if (online()) nameTags(u);
    miniMap(124, 136, 96);
    gunReadout(W);
    if (*streetName()) text(28, 246, 14, streetName(), CREAM);
    if (G.fly >= 0 && guide.on)
        landingPanel(28, 272);
    else if (G.gps.on)
        gpsPanel(28, 272);
    meter(28, 20, 59, G.pl.health / 100, V3(.42f, .85f, .48f));
    meter(95, 20, 58, G.pl.energy / 100, TEAL);
    meter(161, 20, 59, G.pl.special, G.slowOn && std::fmod(G.modeTime, .2f) < .1f ? CREAM : AMBER);
    if (G.pl.cover || G.pl.sneak) text(236, 20, 14, G.pl.cover ? "In cover" : "Stealth", TEAL);
    std::snprintf(b, sizeof b, "$%d", G.pl.cash);
    text(W - 28, H - 48, 26, b, V3(.62f, .95f, .62f), 1, -1);
    int hh = (int)G.clock, mm = (int)((G.clock - hh) * 60);
    std::snprintf(b, sizeof b, "%02d:%02d", hh, mm);
    text(W - 28, H - 76, 16, b, CREAM, 1, -1);
    if (G.heat > 0) {
        int lv = (int)std::ceil(G.heat);
        bool blink = !G.seen && std::fmod(G.time, .6f) < .3f;
        for (int i = 0; i < 5; i++) {
            float x = W - 40 - i * 26, y = H - 118;
            V3 c = i < lv ? CORAL : V3(.2f, .22f, .25f);
            glColor4f(c.x, c.y, c.z, i < lv ? (blink ? .35f : 1) : .55f);
            glBegin(GL_QUADS);
            glVertex2f(x - 10, y);
            glVertex2f(x, y + 9);
            glVertex2f(x, y + 18);
            glVertex2f(x - 10, y + 9);
            glVertex2f(x, y + 9);
            glVertex2f(x + 10, y);
            glVertex2f(x + 10, y + 9);
            glVertex2f(x, y + 18);
            glEnd();
        }
        text(W - 28, H - 142, 13, G.seen ? "Patrol has eyes on you" : "Out of sight, stay hidden", CREAM, 1, -1);
    }
    if (online()) onlinePanel(W, H);
    if (G.goal.on && !opOn()) {
        float d = dist2d(G.pl.x, G.pl.z, G.goal.pos.x, G.goal.pos.z);
        text(28, H - 44, 17, G.goal.text.c_str(), CREAM);
        std::snprintf(b, sizeof b, "%d m", (int)d);
        text(28, H - 68, 14, b, AMBER);
        if (G.missionTimer > 0) {
            std::snprintf(b, sizeof b, "%d:%04.1f", (int)G.missionTimer / 60, std::fmod(G.missionTimer, 60.f));
            text(W / 2, H - 52, 30, b, G.missionTimer < 10 ? CORAL : CREAM, 1, 1);
        }
    }
    if (G.pl.car >= 0) {
        const Car &c = G.cars[G.pl.car];
        float x = W - 104, y = 96, v = c.speed() * 3.6f;
        disc(x, y, 76, V3(.04f, .06f, .08f), .5f);
        arc(x, y, 64, PI * 1.25f, -PI * .25f, 6, V3(.3f, .34f, .38f), .8f);
        arc(x, y, 64, PI * 1.25f, PI * 1.25f - PI * 1.5f * clampf(v / 220, 0, 1), 6, AMBER, 1);
        std::snprintf(b, sizeof b, "%d", (int)v);
        text(x, y - 10, 34, b, CREAM, 1, 1);
        text(x, y - 32, 12, "km/h", CREAM, 1, 1);
        meter(x - 36, y - 54, 72, c.health / 100, c.health < 35 ? CORAL : V3(.85f, .87f, .88f));
    } else if (G.fly >= 0) {
        const Flyer &f = flyers[G.fly];
        float x = W - 104, y = 96, high = f.p.y - groundH(f.p.x, f.p.z, f.p.y);
        disc(x, y, 76, V3(.04f, .06f, .08f), .5f);
        arc(x, y, 64, PI * 1.25f, -PI * .25f, 6, V3(.3f, .34f, .38f), .8f);
        arc(x, y, 64, PI * 1.25f, PI * 1.25f - PI * 1.5f * clampf(std::fabs(f.speed) / 185, 0, 1), 6, f.air || f.speed < liftOff(f) ? AMBER : TEAL, 1);
        std::snprintf(b, sizeof b, "%d", (int)(std::fabs(f.speed) * 3.6f));
        text(x, y - 10, 34, b, CREAM, 1, 1);
        text(x, y - 32, 12, "km/h", CREAM, 1, 1);
        std::snprintf(b, sizeof b, "%d m high", (int)high);
        text(x, y + 88, 15, b, CREAM, 1, 1);
        bool low = f.air && high < 200 && f.vy < -1 && f.gear < .7f && f.gearSet < 0;
        const char *wheels = low ? "GEAR IS UP: PRESS N" : f.gearSpeed ? "gear moving" : f.gear > .5f ? "gear down" : "gear up";
        text(std::min(x, W - 24 - textW(wheels, low ? 15 : 12) / 2), y + 110, low ? 15 : 12, wheels, low ? (std::fmod(G.time, .6f) < .4f ? CORAL : CREAM) : f.gear > .97f ? TEAL : AMBER, 1, 1);
        bool back = f.reverse > .1f;
        text(x, y - 58, 11, back ? "reverse" : "power", back ? CORAL : CREAM, .9f, 1);
        meter(x - 36, y - 68, 72, back ? f.reverse : f.throttle, back ? CORAL : AMBER);
        const char *tip = !f.air ? f.speed < -.2f ? "Backing up     A D steer     W or Space stop" : f.speed < liftOff(f) * .3f ? "W power     A D steer     S brake, then reverse     Space brake" : f.speed < liftOff(f) ? "Keep it straight" : "Down arrow: pull the nose up"
                                 : f.speed < liftOff(f) * .86f ? "Too slow: W for power, and let the nose down" : high < 150 && f.vy < 0 ? "Wings level, sink slowly, nose a little up" : "Arrows: nose up or down     A D turn     W S power     N gear     Enter or M: land";
        if (!guide.on) text(W / 2, 40, 14, tip, CREAM, .85f, 1);
    } else if (G.pl.gun) {
        if (!scope) gunCross(W / 2, H / 2);
    } else {
        float x = W / 2, y = H / 2;
        glColor4f(1, 1, 1, .55f);
        disc(x, y, 2.2f, CREAM, .8f, 10);
        arc(x, y, 9, 0, 2 * PI, G.lock >= 0 ? 3 : 1.5f, G.lock >= 0 ? CORAL : TEAL, G.lock >= 0 ? 1 : .6f);
    }
    if (!G.prompt.empty() && !G.wheel) {
        float tw = textW(G.prompt.c_str(), 16);
        rect(W / 2 - tw / 2 - 16, 168, tw + 32, 36, V3(.04f, .07f, .09f), .7f);
        text(W / 2, 180, 16, G.prompt.c_str(), CREAM, 1, 1);
    }
    if (G.sayTime > 0 && !G.wheel) {
        text(W / 2, 128, 14, G.sayWho.c_str(), AMBER, 1, 1);
        wrapText(W / 2, 78, 17, G.sayText, std::min(620.f, W - 480), CREAM);
    }
    if (G.noteTime > 0 && G.banner <= 0) text(W / 2, H - 110, 18, G.note.c_str(), TEAL, clampf(G.noteTime, 0, 1), 1);
    if (G.banner > 0) {
        float a = clampf(G.banner, 0, 1);
        rect(0, H * .60f, W, 104, V3(.03f, .07f, .10f), .72f * a);
        rect(0, H * .60f + 104, W, 3, G.bannerGood ? AMBER : CORAL, a);
        text(W / 2, H * .60f + 46, 36, G.bannerTitle.c_str(), G.bannerGood ? AMBER : CORAL, a, 1);
        text(W / 2, H * .60f + 16, 16, G.bannerSub.c_str(), CREAM, a, 1);
    }
    if (G.capture > .05f && G.mode == M_PLAY) {
        rect(W / 2 - 110, H * .5f + 38, 220, 10, V3(.04f, .06f, .08f), .7f);
        rect(W / 2 - 110, H * .5f + 38, 220 * G.capture, 10, CORAL, 1);
        text(W / 2, H * .5f + 58, 15, "Move, or you'll be caught", CREAM, 1, 1);
    }
    if (G.pl.hurtAgo < .6f) rect(0, 0, W, H, CORAL, .25f * (1 - G.pl.hurtAgo / .6f));
    if ((G.mode == M_CAUGHT || G.mode == M_DOWN) && opOn()) {
        bool alone = OPS[op.kind].versus || playersOn() < 2;
        rect(0, 0, W, H, V3(.25f, .04f, .03f), clampf(G.modeTime / 3, 0, .35f));
        text(W / 2, H / 2 + 40, 40, G.mode == M_CAUGHT ? "THEY GOT YOU" : "YOU ARE DOWN", CORAL, 1, 1);
        text(W / 2, H / 2 + 8, 16, op.phase != 1 ? "" : alone ? "You are back in a moment" : "A friend can help you up: they stand beside you and hold E", CREAM, 1, 1);
    } else if (G.mode == M_CAUGHT || G.mode == M_DOWN) {
        rect(0, 0, W, H, V3(.03f, .06f, .09f), clampf(G.modeTime / 3, 0, .92f));
        text(W / 2, H / 2, 44, G.mode == M_CAUGHT ? "PULLED OVER" : "OUT COLD", CORAL, 1, 1);
        text(W / 2, H / 2 - 40, 16, G.mode == M_CAUGHT ? cityOn ? "The traffic police want a word" : "The Harbor Patrol wants a word" : "Someone called the clinic",
             CREAM, 1, 1);
    }
    if (G.wheel) pickWheel(W, H);
    if (G.mode == M_PAUSE) {
        rect(0, 0, W, H, V3(.03f, .08f, .11f), .84f);
        text(W / 2, H - 80, 40, "PAUSED", AMBER, 1, 1);
        controls(W / 2 - 60, H - 112, 9.8f);
        if (!spawnPlaces.empty()) {
            rect(W - 28 - PB_W, H - 74, PB_W, PB_H, V3(.16f, .26f, .31f), 1);
            text(W - 28 - PB_W / 2, H - 63, 14, "Go to a place (J)", CREAM, 1, 1);
        }
        drawOnlineButton(H);
        weatherButtons(W);
        text(W / 2, 56, 16, online() ? "Enter or P resumes. The others play on. O: leave the online game. Q quits." : "Enter or P resumes. Q saves and quits. N starts a new game.", TEAL, 1, 1);
    }
    if (G.mode == M_PLAY && G.time < 14 && G.mission == 0 && G.step < 0) {
        rect(W - 474, H - 664, 458, 502, V3(.04f, .07f, .09f), .72f);
        controls(W - 326, H - 186, 10.3f);
    }
    if (netMenu.writing) writingLine(W);
    if (!speedText.empty()) {
        rect(W / 2 - 200, 6, 400, 26, V3(.04f, .07f, .09f), .72f);
        text(W / 2, 13, 13, speedText.c_str(), CREAM, 1, 1);
    }
    glDisable(GL_LINE_SMOOTH);
}
