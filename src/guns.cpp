#include "guns.h"
#include "city.h"
#include "people.h"
#include "render.h"
#include <algorithm>

// name, about, price, ammo, damage and timing, spread and range, pellets, automatic, small, barrel, sound
const Gun GUNS[G_KINDS] = {
    {"Stunner", "Stops a car or a person for a while. Recharges by itself.", 0, 0, 0, 0, 0, 0, 0, 0, 48, 0, 1, false, true, .17f, S_ZAP},
    {"Kestrel 9", "Pistol. Light, accurate and cheap to feed.", 100, 36, 20, 12, 34, .17f, 1.2f, .010f, 90, .012f, 1, false, true, .15f, S_SHOT},
    {"Sparrow", "Submachine gun. Hold the trigger, also from a car.", 450, 90, 45, 30, 20, .075f, 1.6f, .026f, 75, .008f, 1, true, true, .27f, S_SMG},
    {"Boar 12", "Pump shotgun. Nothing beats it up close.", 700, 18, 40, 6, 17, .85f, 2.3f, .055f, 38, .05f, 8, false, false, .60f, S_BOOM},
    {"Heron", "Assault rifle. Quick, steady and good at any distance.", 1200, 90, 80, 30, 34, .105f, 1.9f, .012f, 160, .011f, 1, true, false, .56f, S_RIFLE},
    {"Longreach", "Marksman rifle with a scope. Aim before you fire.", 1800, 15, 75, 5, 130, 1.15f, 2.4f, .002f, 320, .06f, 1, false, false, .78f, S_RIFLE},
};

// ---------- models ----------
static const V3 STEEL(.13f, .135f, .15f), DARK(.055f, .057f, .065f), GRIP(.09f, .085f, .08f), WOOD(.42f, .22f, .10f), SAND_(.45f, .39f, .28f),
    TEALISH(.10f, .50f, .55f), LENS(.16f, .30f, .48f);
// A bar from one point to another in the gun's middle plane: w is half its width, a and b its thickness at the ends.
static void bar(V3 c, float w, float z0, float y0, float z1, float y1, float a, float b) {
    col(c);
    V3 d = norm(V3(0, y1 - y0, z1 - z0)), n(0, d.z, -d.y), p(0, y0, z0), q(0, y1, z1), x(w, 0, 0), m = (p + q) * .5f;
    V3 p0 = p - n * (a / 2), p1 = p + n * (a / 2), q0 = q - n * (b / 2), q1 = q + n * (b / 2);
    quadOut(p0 - x, p1 - x, q1 - x, q0 - x, m);
    quadOut(p0 + x, p1 + x, q1 + x, q0 + x, m);
    quadOut(p0 - x, p0 + x, q0 + x, q0 - x, m);
    quadOut(p1 - x, p1 + x, q1 + x, q1 - x, m);
    quadOut(p0 - x, p0 + x, p1 + x, p1 - x, m);
    quadOut(q0 - x, q0 + x, q1 + x, q1 - x, m);
}
static void tube(V3 c, float r, float y, float z0, float z1) {  // eight sides are enough at this size
    col(c);
    for (int i = 0; i < 8; i++) {
        float a = (i + .5f) * PI / 4, b = (i + 1.5f) * PI / 4;
        V3 p(std::cos(a) * r, y + std::sin(a) * r, z0), q(std::cos(b) * r, y + std::sin(b) * r, z0), l(0, 0, z1 - z0), m(0, y, (z0 + z1) / 2);
        quadOut(p, q, q + l, p + l, m);
        V3 e(0, y, z0);
        quadOut(e, p, q, e, m);
        quadOut(e + l, p + l, q + l, e + l, m);
    }
}
static void guard(float z, float y) {  // the trigger and the loop round it
    bar(DARK, .004f, z, y, z + .052f, y - .004f, .005f, .005f);
    bar(DARK, .004f, z + .052f, y - .004f, z + .056f, y + .032f, .005f, .005f);
    bar(STEEL, .003f, z + .026f, y + .030f, z + .020f, y + .006f, .007f, .005f);
}
void drawGun(int kind) {
    material(MAT_CLEANPAINT);
    glBegin(GL_QUADS);
    switch (kind) {
        case G_STUNNER:
            bar(DARK, .015f, .005f, .035f, -.022f, -.070f, .042f, .046f);
            bar(TEALISH, .019f, -.045f, .058f, .125f, .058f, .050f, .044f);
            bar(DARK, .014f, .125f, .070f, .168f, .070f, .012f, .010f);
            bar(DARK, .014f, .125f, .046f, .168f, .046f, .012f, .010f);
            bar(LENS, .020f, -.02f, .064f, .06f, .064f, .010f, .010f);
            guard(.022f, .006f);
            break;
        case G_PISTOL:
            bar(GRIP, .0145f, .004f, .030f, -.026f, -.072f, .046f, .048f);
            bar(DARK, .0125f, -.030f, .034f, .118f, .034f, .022f, .018f);
            bar(STEEL, .0135f, -.046f, .058f, .140f, .058f, .032f, .032f);
            tube(DARK, .0075f, .058f, .140f, .148f);
            for (int i = 0; i < 5; i++) bar(DARK, .0140f, -.038f + i * .007f, .046f, -.036f + i * .007f, .070f, .003f, .003f);
            bar(DARK, .0030f, .126f, .074f, .134f, .074f, .008f, .008f);
            bar(DARK, .0080f, -.042f, .074f, -.034f, .074f, .008f, .008f);
            guard(.024f, .002f);
            break;
        case G_SMG:
            bar(GRIP, .015f, .002f, .025f, -.024f, -.075f, .044f, .046f);
            bar(STEEL, .021f, -.115f, .058f, .150f, .058f, .062f, .062f);
            bar(DARK, .018f, .150f, .055f, .215f, .055f, .046f, .040f);
            tube(DARK, .010f, .058f, .215f, .268f);
            bar(DARK, .013f, .092f, .030f, .080f, -.125f, .036f, .036f);
            bar(DARK, .006f, -.115f, .074f, -.290f, .062f, .010f, .010f);
            bar(DARK, .006f, -.115f, .040f, -.285f, .010f, .010f, .010f);
            bar(DARK, .010f, -.288f, .075f, -.283f, -.035f, .014f, .014f);
            bar(DARK, .008f, -.090f, .093f, .130f, .093f, .008f, .008f);
            bar(DARK, .004f, .125f, .097f, .125f, .118f, .008f, .006f);
            guard(.020f, .0f);
            break;
        case G_SHOTGUN:
            bar(WOOD, .016f, .010f, .036f, -.090f, -.020f, .050f, .046f);
            bar(WOOD, .018f, -.085f, -.012f, -.330f, -.050f, .058f, .115f);
            bar(DARK, .019f, -.330f, -.050f, -.345f, -.052f, .118f, .118f);
            bar(STEEL, .019f, -.030f, .045f, .170f, .045f, .058f, .058f);
            tube(STEEL, .0125f, .062f, .170f, .600f);
            tube(DARK, .0130f, .032f, .170f, .540f);
            bar(WOOD, .022f, .260f, .032f, .410f, .032f, .042f, .042f);
            bar(DARK, .004f, .585f, .078f, .597f, .078f, .008f, .008f);
            guard(.020f, .0f);
            break;
        case G_RIFLE:
            bar(GRIP, .015f, .002f, .022f, -.036f, -.078f, .040f, .044f);
            bar(STEEL, .020f, -.090f, .050f, .140f, .050f, .062f, .062f);
            bar(SAND_, .024f, .140f, .054f, .360f, .054f, .056f, .048f);
            for (int i = 0; i < 5; i++) bar(DARK, .0246f, .165f + i * .036f, .054f, .185f + i * .036f, .054f, .012f, .012f);
            tube(DARK, .009f, .058f, .360f, .520f);
            tube(DARK, .013f, .058f, .520f, .560f);
            bar(DARK, .012f, .085f, .024f, .105f, -.070f, .056f, .054f);
            bar(DARK, .012f, .105f, -.066f, .140f, -.135f, .054f, .050f);
            tube(STEEL, .014f, .055f, -.200f, -.090f);
            bar(SAND_, .017f, -.180f, .040f, -.315f, .026f, .070f, .110f);
            bar(DARK, .009f, -.080f, .086f, .330f, .086f, .008f, .008f);
            tube(DARK, .017f, .112f, -.020f, .060f);
            tube(LENS, .014f, .112f, .058f, .063f);
            bar(DARK, .004f, .345f, .080f, .345f, .118f, .008f, .006f);
            guard(.018f, -.002f);
            break;
        default:
            bar(WOOD, .016f, .012f, .030f, -.070f, -.030f, .048f, .044f);
            bar(WOOD, .019f, -.060f, -.014f, -.350f, -.030f, .060f, .120f);
            bar(DARK, .020f, -.350f, -.030f, -.366f, -.030f, .124f, .124f);
            bar(WOOD, .021f, .000f, .030f, .420f, .042f, .050f, .034f);
            bar(STEEL, .016f, -.050f, .062f, .180f, .062f, .036f, .036f);
            tube(STEEL, .0115f, .064f, .180f, .730f);
            tube(DARK, .0160f, .064f, .730f, .780f);
            bar(DARK, .012f, .075f, .020f, .078f, -.040f, .060f, .058f);
            tube(DARK, .0145f, .120f, -.060f, .180f);
            tube(DARK, .0230f, .120f, .180f, .250f);
            tube(LENS, .0200f, .120f, .248f, .252f);
            tube(DARK, .0190f, .120f, -.110f, -.060f);
            bar(DARK, .008f, .000f, .080f, .000f, .108f, .018f, .018f);
            bar(DARK, .008f, .130f, .080f, .130f, .108f, .018f, .018f);
            tube(STEEL, .0060f, .062f, -.075f, -.050f);
            guard(.018f, -.002f);
    }
    glEnd();
}

// ---------- shops ----------
std::vector<GunShop> gunShops;
const char *gunShopName() { return cityOn ? "JONAKI ARMS" : "SALTWIND ARMS"; }

static bool shopFits(const GunShop &s) {
    const V3 busy[4] = {DEPOT, GARAGE, CLINIC, STATION};
    for (const V3 &b : busy)
        if (dist2d(b.x, b.z, s.at.x, s.at.z) < 26) return false;
    V3 r = rightOf(s.yaw);
    for (int k = -2; k <= 2; k++)
        for (float y = .5f; y < 5; y += 1)
            if (insideBuilding(s.table.x + r.x * k * .9f, y, s.table.z + r.z * k * .9f)) return false;
    if (cityOn)
        for (int k = -1; k <= 1; k++)
            if (roadGap(s.table.x + r.x * k * 1.4f, s.table.z + r.z * k * 1.4f) < .35f) return false;
    return !isWater(s.table.x, s.table.z);
}
void placeGunShops() {
    gunShops.clear();
    std::vector<GunShop> all;
    if (cityOn) {
        for (size_t i = 0; i < roads.size(); i++) {
            const RoadEdge &e = roads[i];
            if (e.deck || e.rank < 2 || e.rank > 4 || e.len < 30 || !nodes[e.a].core || !nodes[e.b].core || nodes[e.a].y > .1f || nodes[e.b].y > .1f)
                continue;
            GunShop s;
            s.at = wayPoint((int)i * 2, e.len / 2, (e.half - .8f) * cityHand);
            s.table = wayPoint((int)i * 2, e.len / 2, (e.half + 1.25f) * cityHand);
            s.yaw = std::atan2(s.at.x - s.table.x, s.at.z - s.table.z);
            all.push_back(s);
        }
    } else
        for (int i = 0; i < N; i++)
            for (int j = 0; j < N; j++) {
                Zone z = zoneOf(i, j);
                if (z != Z_MID && z != Z_TOWER && z != Z_HOME) continue;
                GunShop s;  // between two street trees
                s.at = V3(i * P + 48, 0, j * P + 7.6f);
                s.table = V3(i * P + 48, 0, j * P + 9.6f);
                s.yaw = PI;
                all.push_back(s);
            }
    // the first one near the start, the others far from each other
    for (int n = 0; n < 4; n++) {
        int best = -1;
        float bs = -1e9f;
        for (size_t i = 0; i < all.size(); i++) {
            float score;
            if (n == 0)
                score = -std::fabs(dist2d(all[i].at.x, all[i].at.z, DEPOT.x, DEPOT.z) - 75);
            else {
                score = 1e9f;
                for (const GunShop &s : gunShops) score = std::min(score, dist2d(all[i].at.x, all[i].at.z, s.at.x, s.at.z));
                score = std::min(score, 900.f) - .3f * dist2d(all[i].at.x, all[i].at.z, DEPOT.x, DEPOT.z);  // not at the very edge of the map
            }
            if (score > bs && shopFits(all[i])) {
                bs = score;
                best = (int)i;
            }
        }
        if (best >= 0 && (n == 0 || bs > -1e8f)) gunShops.push_back(all[best]);
    }
}
int gunShopNear(float x, float z) {
    for (size_t i = 0; i < gunShops.size(); i++)
        if (dist2d(x, z, gunShops[i].table.x, gunShops[i].table.z) < 3.4f) return (int)i;
    return -1;
}
void drawGunShops(const View &v, float time, bool shadow) {
    for (size_t i = 0; i < gunShops.size(); i++) {
        const GunShop &s = gunShops[i];
        float d = dist2d(s.table.x, s.table.z, v.eye.x, v.eye.z);
        if (d > 160 || !visible(v, s.table.x, s.table.z, 4)) continue;
        glPushMatrix();
        glTranslatef(s.table.x, .13f, s.table.z);
        glRotatef(deg(s.yaw), 0, 1, 0);
        material(MAT_CLEANPAINT);
        glBegin(GL_QUADS);
        glColor3f(.16f, .17f, .19f);
        box(-1.25f, 0, -.32f, 1.25f, .86f, .32f);
        glColor3f(.62f, .16f, .10f);
        box(-1.27f, .62f, .30f, 1.27f, .80f, .335f);
        glColor3f(.10f, .22f, .16f);
        box(-1.30f, .86f, -.36f, 1.30f, .90f, .36f);
        glColor3f(.26f, .27f, .30f);
        for (int k = -1; k <= 1; k += 2) box(k * 1.55f - .05f, 0, -.75f, k * 1.55f + .05f, 3.5f, -.65f);
        glColor3f(.62f, .16f, .10f);
        quadOut(V3(-1.75f, 2.55f, .75f), V3(1.75f, 2.55f, .75f), V3(1.75f, 2.95f, -.80f), V3(-1.75f, 2.95f, -.80f), V3(0, 0, 0));
        quadOut(V3(-1.75f, 2.54f, .75f), V3(1.75f, 2.54f, .75f), V3(1.75f, 2.94f, -.80f), V3(-1.75f, 2.94f, -.80f), V3(0, 9, 0));
        glEnd();
        if (d < 60 && !shadow) {
            static const float X[] = {0, -.98f, -.62f, .30f, .30f, .30f}, Z[] = {0, .10f, .16f, -.18f, .02f, .22f};
            for (int k = G_PISTOL; k < G_KINDS; k++) {  // lying on their sides
                glPushMatrix();
                glTranslatef(X[k], .925f, Z[k]);
                glRotatef(90, 0, 1, 0);
                glRotatef(90, 0, 0, 1);
                drawGun(k);
                glPopMatrix();
            }
        }
        glPopMatrix();
        if (havePeople() && d < 90) {
            Look l = {V3(), V3(), V3(), V3(), false, 1 + (int)(i * 3 + 5) % std::max(1, firstWoman() - 1)};
            Gait g;
            g.clock = time + i * 9;
            V3 f = fwdOf(s.yaw);
            drawBody(l, g, V3(s.table.x - f.x * .72f, .13f, s.table.z - f.z * .72f), s.yaw, d, &s, shadow);
        }
    }
}
void drawGunShopSigns(const View &v, float night) {
    for (const GunShop &s : gunShops) {
        float d = dist2d(s.table.x, s.table.z, v.eye.x, v.eye.z);
        if (d > 260 || !visible(v, s.table.x, s.table.z, 5)) continue;
        V3 f = fwdOf(s.yaw);
        Sign q = {s.table.x - f.x * .55f, 3.65f, s.table.z - f.z * .55f, s.yaw, .78f, gunShopName(), V3(1, .80f, .35f), V3(.36f, .07f, .05f), 0};
        drawSign(q, d, night);
    }
}
