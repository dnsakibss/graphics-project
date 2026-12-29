// The online missions. The host's PC runs them: it moves the gunmen, keeps the score and tells every player what
// to do. What a player sees of it is an OpView.
#include "online.h"
#include "city.h"

const OpInfo OPS[OP_KINDS] = {
    {"", "", 1, false},
    {"Midnight Grand Prix", "A street race through the traffic. The first through every gate wins.", 1, true},
    {"Gang War", "Five waves of gunmen come for you. Hold the street together.", 1, false},
    {"The Big Heist", "Beat the guards, grab the money and lose the whole police force.", 1, false},
    {"Medicine Run", "Protect a van full of medicine from gunmen in fast cars.", 1, false},
    {"The Bus Must Not Stop", "A bomb sits under a bus. One drives, the others bring the tools to defuse it.", 2, false},
    {"Manhunt", "One of you runs. Everybody else is the police.", 2, true},
    {"Hot Suitcase", "Hold the suitcase for 60 seconds. Ram whoever has it to steal it.", 2, true},
    {"Shootout", "Everybody against everybody. The first to 10 wins.", 2, true},
};
OpView op;
int opMenu = -1;

struct Run {  // the mission as the host knows it
    int kind = OP_NONE, phase = 0, step = 0, wave = 0, lives = -1, star = -1, need = 0, got = 0;
    float t = 0, timer = -1, wait = 0, bar = 0, away = 0, sent = 0, van = 100, grace = 0;
    bool in[NET_MAX] = {}, down[NET_MAX] = {}, done[NET_MAX] = {}, has[NET_MAX] = {};
    int score[NET_MAX] = {}, gate[NET_MAX] = {}, place = 0;
    float downT[NET_MAX] = {}, help[NET_MAX] = {}, lost[NET_MAX] = {}, points[NET_MAX] = {};
    V3 site, drop, seen;             // on the map's own axes, like everything here that lasts
    std::vector<V3> course, marks;   // gates of a race, or things that lie around
    std::vector<int> owner;          // of each mark: -1 lies there, -2 used up, or who carries it
    int car = -1;                    // the van
};
static Run R;
static Rng dice(4711);

bool opVersus() { return opOn() && op.phase == 1 && OPS[op.kind].versus && op.kind != OP_RACE; }
bool opHeat() { return op.kind == OP_HEIST && op.phase == 1 && op.role == 1; }
bool opHurts(int id) { return isMate(id) && opVersus() && (op.in >> id & 1) && (op.in >> myId & 1); }

static V3 toMap(V3 p) { return p + V3(originX, 0, originZ); }
static V3 toHere(V3 p) { return p - V3(originX, 0, originZ); }

// ---------- the players, seen by the host ----------
struct Who {
    V3 at, v;  // at: here
    float speed;
    bool down, uses;
    int car;
    bool rides;
};
static Who who(int id) {
    Who w;
    if (id == 0) {
        const Player &p = G.pl;
        w.at = V3(p.x, p.y, p.z);
        w.down = G.mode == M_DOWN || G.mode == M_CAUGHT;
        w.uses = onlineUse;
        w.car = p.car;
        w.rides = p.rides;
        w.v = V3(p.vx, 0, p.vz);
    } else {
        const Mate &m = mates[id];
        w.at = V3(m.x, m.y, m.z);
        w.down = m.down;
        w.uses = m.uses;
        w.car = m.car;
        w.rides = m.rides;
        w.v = V3(m.vx, 0, m.vz);
    }
    if (w.car >= 0) w.v = V3(G.cars[w.car].vx, 0, G.cars[w.car].vz);
    w.speed = len(w.v);
    return w;
}
static bool there(int id) { return id == 0 || isMate(id); }
static bool plays(int id) { return R.in[id] && there(id); }
static bool fit(int id) { return plays(id) && !R.down[id]; }
static int count(bool standing = false) {
    int n = 0;
    for (int i = 0; i < NET_MAX; i++) n += standing ? fit(i) : plays(i);
    return n;
}
static int nearestPlayer(V3 at, float &d, bool sight = false) {
    int best = -1;
    d = 1e9f;
    for (int i = 0; i < NET_MAX; i++) {
        if (!fit(i)) continue;
        Who w = who(i);
        float e = dist2d(w.at.x, w.at.z, at.x, at.z);
        if (sight && sightBlocked(w.at.x, w.at.z, at.x, at.z)) e += 60;
        if (e < d) d = e, best = i;
    }
    return best;
}
static void tellAll(OrderKind k, const std::string &a = "", const std::string &b = "", float v = 0) {
    for (int i = 0; i < NET_MAX; i++)
        if (plays(i)) order(i, k, a, b, v);
}

// ---------- places on the map ----------
struct Place {
    V3 at;  // here
    float yaw = 0;
    bool ok = false;
};
static Place street(V3 near, float from, float to, int minRank, float longest = 0) {  // a spot on a street, that far away
    Place r;
    for (int t = 0; t < 400; t++) {
        float a = dice.range(0, 2 * PI), d = dice.range(from, to), x = near.x + std::sin(a) * d, z = near.z + std::cos(a) * d;
        if (t > 200) minRank = 1, longest = 0;
        if (!cityOn) {
            int i = 1 + dice.i(N - 1), j = 1 + dice.i(N - 1), way = dice.i(4);
            V3 f = fwdOf(way * PI / 2), s = rightOf(way * PI / 2);
            r.at = V3(i * P, 0, j * P) + f * 40 + s * LANE;
            r.yaw = way * PI / 2;
            if (r.at.x < 20 || r.at.z < 20 || r.at.x > CITY - 20 || r.at.z > CITY - 20) continue;
            d = dist2d(r.at.x, r.at.z, near.x, near.z);
            if ((d < from || d > to) && t < 300) continue;
            r.ok = true;
            return r;
        }
        float at = 0;
        int e = nearRoad(x, z, 0, &at, 0, minRank, true);
        if (e < 0) continue;
        const RoadEdge &q = roads[e];
        if (q.deck || !nodes[q.a].core || !nodes[q.b].core || q.half < 2.6f || q.len < longest) continue;
        if (longest > 0) at = clampf(at, longest * .75f, std::max(longest * .75f, q.len - 5));
        int way = e * 2 + (q.oneway || longest > 0 ? 0 : dice.i(2));
        V3 p = wayPoint(way, way & 1 ? q.len - at : at, laneOffset(way, 0));
        float dd = dist2d(p.x, p.z, near.x, near.z);
        if (dd < from * .8f || dd > to * 1.25f || isWater(p.x, p.z) || insideBuilding(p.x, p.y + 1, p.z)) continue;
        r.at = p;
        r.yaw = std::atan2(wayOf(way).dx, wayOf(way).dz);
        r.ok = true;
        return r;
    }
    r.at = near;
    return r;
}
static float along(const std::vector<V3> &r) {
    float l = 0;
    for (size_t i = 0; i + 1 < r.size(); i++) l += dist2d(r[i].x, r[i].z, r[i + 1].x, r[i + 1].z);
    return l;
}
// A way through the city of about that length, with a point every `gap` metres. On the map's own axes.
static std::vector<V3> makeCourse(const Place &start, float metres, float gap) {
    std::vector<V3> line(1, start.at), best;
    float total = 0;
    V3 heading = fwdOf(start.yaw);
    for (int leg = 0; leg < 12 && total < metres; leg++) {
        float score = -1e9f;
        best.clear();
        for (int k = 0; k < 5; k++) {
            float d = cityOn ? clampf(metres - total, 350, 1500) : 300;
            Place t = street(line.back() + heading * (cityOn ? d * .5f : 0), d * .3f, d, cityOn ? 3 : 1);
            if (!t.ok) continue;
            std::vector<V3> r = streetRoute(line.back(), t.at);
            float l = along(r), out = 0;
            if (r.size() < 3 || l < 120) continue;
            V3 f = r[1] - r[0];
            if (dist2d(r[0].x, r[0].z, r[1].x, r[1].z) < 3) f = r[2] - r[0];
            f.y = 0;
            out = dot(norm(f), heading) * 400 - std::fabs(l - d);  // no turning around
            if (out > score) score = out, best = r;
        }
        if (best.empty()) break;
        total += along(best);
        line.insert(line.end(), best.begin() + 1, best.end());
        V3 f = line.back() - line[line.size() - 2];
        f.y = 0;
        if (len(f) > .5f) heading = norm(f);
    }
    std::vector<V3> out;
    float due = gap, gone = 0;
    for (size_t i = 0; i + 1 < line.size(); i++) {
        float l = dist2d(line[i].x, line[i].z, line[i + 1].x, line[i + 1].z);
        while (l > .1f && gone + l >= due && due <= metres + gap) {
            out.push_back(toMap(mix(line[i], line[i + 1], (due - gone) / l)));
            due += gap;
        }
        gone += l;
    }
    if (out.empty()) out.push_back(toMap(line.back()));
    return out;
}
static void put(int id, V3 at, float yaw, int car, int gun, int clear = 40) {  // at: here
    PlaceOrder o = {toMap(at), yaw, car, gun, clear};
    R.down[id] = false;
    R.downT[id] = R.help[id] = R.lost[id] = 0;
    orderPlace(id, o);
}
static void putRow(const Place &p, int car, int gun, int but = -1) {  // everybody on a grid, two and two
    int n = 0;
    V3 f = fwdOf(p.yaw), r = rightOf(p.yaw);
    for (int i = 0; i < NET_MAX; i++) {
        if (!plays(i) || i == but) continue;
        V3 q = p.at - f * (n / 2 * (car < 0 ? 2.f : 7.5f)) + r * (n % 2 ? 1.6f : -1.6f);
        if (count() == 1) q = p.at;
        q.y = groundH(q.x, q.z, p.at.y);
        put(i, q, p.yaw, car, gun);
        n++;
    }
}

// ---------- the enemies ----------
static int foesLeft() {
    int n = 0;
    for (const Ped &p : G.peds) n += p.active && p.foe && p.owner < 0 && p.health > 0;
    for (const Car &c : G.cars) n += c.active && c.ai == AI_FOE && c.owner < 0 && c.health > 0;
    return n;
}
static void clearFoes() {
    for (Ped &p : G.peds)
        if (p.foe && p.owner < 0) p.active = false;
    for (size_t i = 0; i < G.cars.size(); i++)
        if (G.cars[i].active && G.cars[i].owner < 0 && (G.cars[i].ai == AI_FOE || G.cars[i].ai == AI_CONVOY)) removeCar((int)i);
    R.car = -1;
}
static void addFoe(V3 at, int gun, float health) {  // at: here
    Ped p;
    p.active = p.foe = true;
    p.look = randomLook();
    if (firstWoman() > 2) p.look.body = 1 + dice.i(firstWoman() - 1);
    p.x = at.x + dice.range(-1, 1);
    p.z = at.z + dice.range(-1, 1);
    p.y = groundH(p.x, p.z, at.y);
    p.phase = dice.f() * 5;
    freshGait(p);
    p.state = PED_FOE;
    p.gun = gun;
    p.health = health;
    p.fireT = dice.range(1, 2.5f);
    p.spot = V3(p.x, p.y, p.z);
    size_t k = 0;
    while (k < G.peds.size() && G.peds[k].active) k++;
    if (k == G.peds.size())
        G.peds.push_back(p);
    else
        G.peds[k] = p;
}
static bool addFoeCar(V3 near, float from, float to) {
    static const int KIND[] = {C_SUV, C_CIVIC, C_RBIKE, C_CROSS};
    for (int t = 0; t < 12; t++) {
        Place p = street(near, from, to, 2);
        float d;
        if (!p.ok) continue;
        nearestPlayer(p.at, d);
        bool clear = d > 45;
        for (const Car &c : G.cars) clear = clear && !(c.active && dist2d(c.x, c.z, p.at.x, p.at.z) < 7);
        if (!clear) continue;
        int k = spawnCar(KIND[dice.i(4)], p.at.x, p.at.z, p.yaw, AI_FOE);
        if (k < 0) return false;
        Car &c = G.cars[k];
        c.y = p.at.y;
        c.paint = V3(.05f, .05f, .06f);
        c.keep = c.occupied = true;
        c.roll = 0;
        c.foeT = 2;
        snapToRoad(c);
        return true;
    }
    return false;
}
static float shotHurt(int gun) { return gun == G_SHOTGUN ? 15 : gun == G_RIFLE ? 8.5f : gun == G_SMG ? 4.5f : 7; }
static void foeFires(V3 from, int gun, int target, float d) {
    Who w = who(target);
    float chance = clampf(.60f - d * .011f, .10f, .52f) * (w.speed > 6 ? .55f : 1) * (count() == 1 ? .8f : 1);
    if (gun == G_SHOTGUN) chance = clampf(.85f - d * .035f, .05f, .8f);
    bool hit = dice.f() < chance;
    V3 to = w.at + V3(0, w.car >= 0 ? .9f : 1.2f, 0) + V3(dice.range(-1, 1), dice.range(-.4f, .5f), dice.range(-1, 1)) * (hit ? .15f : 1.1f);
    Bolt b = {from, to, .07f, true};
    G.bolts.push_back(b);
    puff(from, norm(to - from) * 1.5f, .06f, .34f, 1, V3(1, .78f, .38f), true);
    sfxAt(GUNS[gun].sound, from.x, from.z, 1);
    shotSeen(from, to, gun);
    if (hit) hurtPlayer(target, shotHurt(gun), from, -1);
}
static void shootVan(V3 from, int gun) {
    Car &v = G.cars[R.car];
    V3 to(v.x + dice.range(-.7f, .7f), v.y + dice.range(.6f, 1.5f), v.z + dice.range(-.7f, .7f));
    Bolt b = {from, to, .07f, true};
    G.bolts.push_back(b);
    sfxAt(GUNS[gun].sound, from.x, from.z, 1);
    shotSeen(from, to, gun);
    sparks(to, 3);
    R.van -= .5f;
}
float foeWalk(Ped &p, float dt) {
    p.lost += dt;
    p.planT -= dt;
    p.fireT -= dt;
    V3 at(p.x, p.y, p.z);
    float d;
    if (p.prey < 0 || !fit(p.prey) || p.planT <= 0) p.prey = nearestPlayer(at, d, true);
    float aim = 0, run = 0;
    if (p.prey >= 0 && R.phase == 1) {
        Who w = who(p.prey);
        d = dist2d(w.at.x, w.at.z, p.x, p.z);
        float reach = p.gun == G_SHOTGUN ? 13.f : p.gun == G_RIFLE ? 42.f : 26.f;
        static int turn = 0;
        if (p.planT <= 0) {  // look again, a few times a second for each
            p.planT = dice.range(.35f, .6f);
            p.aims = d < reach + 8 && std::fabs(w.at.y - p.y) < 14 && !sightBlocked(p.x, p.z, w.at.x, w.at.z);
            if (p.aims) p.lost = 0;
            if (!p.aims || d > reach)
                p.spot = p.aims ? w.at : streetStep(at, w.at);
            else if (dist2d(p.spot.x, p.spot.z, p.x, p.z) > 14 || ++turn % 6 == 0) {  // a few steps to the side now and then
                V3 s = rightOf(std::atan2(w.at.x - p.x, w.at.z - p.z)) * dice.range(-6, 6);
                p.spot = at + s;
            }
            if (p.lost > 25 && d > 40) {  // stuck somewhere: comes from another side
                Place q = street(w.at, 35, 70, 1);
                float e;
                nearestPlayer(q.at, e);
                if (q.ok && e > 30) p.x = q.at.x, p.z = q.at.z, p.y = q.at.y, p.lost = 0, p.spot = q.at;
            }
        }
        float left = dist2d(p.spot.x, p.spot.z, p.x, p.z);
        bool stands = p.aims && d < reach && left < 1.2f;
        if (p.burst > 0) stands = true;
        if (!stands && left > .8f) {
            run = p.aims && d < reach ? 3.0f : 4.6f;
            float want = std::atan2(p.spot.x - p.x, p.spot.z - p.z);
            p.yaw += wrapPi(want - p.yaw) * std::min(1.f, 8 * dt);
        } else {
            aim = p.aims ? 1.f : 0.f;
            p.yaw += wrapPi(std::atan2(w.at.x - p.x, w.at.z - p.z) - p.yaw) * std::min(1.f, 10 * dt);
        }
        p.gait.pitch = std::atan2(w.at.y - p.y, std::max(1.f, d));
        if (aim > 0 && p.gait.aim > .85f && p.fireT <= 0 && p.gait.up <= .05f) {
            if (p.burst <= 0) p.burst = p.gun == G_SMG ? 4 : p.gun == G_RIFLE ? 3 : 1;
            V3 f = fwdOf(p.yaw);
            foeFires(V3(p.x, p.y + 1.42f, p.z) + f * (.35f + GUNS[p.gun].muzzle), p.gun, p.prey, d);
            p.burst--;
            p.fireT = p.burst > 0 ? .13f : dice.range(.9f, 2.0f) - .06f * R.wave;
        }
    }
    p.gait.act = ACT_FREE;
    p.gait.hold = p.gun && !GUNS[p.gun].small;
    p.gait.aim += (aim - p.gait.aim) * std::min(1.f, 9 * dt);
    if (p.gait.aim < .01f) p.gait.aim = 0;
    return run;
}
void foeDrive(int i, float dt) {
    if (R.phase != 1) {
        G.cars[i].throttle = 0;
        G.cars[i].hand = true;
        return;
    }
    if (unstick(G.cars[i], dt)) return;
    Car &c = G.cars[i];
    float d;
    int t = nearestPlayer(V3(c.x, c.y, c.z), d);
    bool van = R.kind == OP_ESCORT && R.car >= 0;
    V3 to, v;
    if (van)
        to = V3(G.cars[R.car].x, G.cars[R.car].y, G.cars[R.car].z), v = V3(G.cars[R.car].vx, 0, G.cars[R.car].vz);
    else if (t >= 0)
        to = who(t).at, v = who(t).v;
    else
        return;
    float far = dist2d(c.x, c.z, to.x, to.z), sp = len(v);
    bool sees = far < 60 && !sightBlocked(c.x, c.z, to.x, to.z);
    if (sees) {
        float lead = clampf(far / 25, 0, 1.2f);
        V3 side = rightOf(std::atan2(v.x, v.z)) * (i % 2 ? 3.f : -3.f);  // beside it, not into its back
        if (sp < 3) side = V3();
        steerAt(c, to.x + v.x * lead + side.x, to.z + v.z * lead + side.z, far < 11 ? (sp < 3 ? 0 : sp + .5f) : far < 26 ? std::max(sp + 6, 9.f) : 21);
        c.nd = -2;
    } else {
        if (c.nd == -2) snapToRoad(c);
        followRoad(c, &to, 20, false);
    }
    c.foeFar = far > 130 ? c.foeFar + dt : std::max(0.f, c.foeFar - dt);
    if (c.foeFar > 14) {  // left behind: comes back into play closer by
        Place q = street(to, 60, 120, 2);
        float e;
        nearestPlayer(q.at, e);
        if (q.ok && e > 45) {
            c.x = q.at.x, c.y = q.at.y, c.z = q.at.z, c.yaw = q.yaw;
            c.vx = c.vz = 0;
            snapToRoad(c);
        }
        c.foeFar = 0;
    }
    c.foeT -= dt;
    if (c.foeT > 0) return;
    V3 from(c.x, c.y + SPEC[c.type].height * .8f, c.z);
    if (van && sees && far < 34 && dice.f() < .62f)
        shootVan(from, G_SMG);
    else if (t >= 0 && d < 38) {
        Who w = who(t);
        if (!sightBlocked(c.x, c.z, w.at.x, w.at.z)) foeFires(from, G_SMG, t, d + 6);
    }
    c.lane = (c.lane + 1) % 5;
    c.foeT = c.lane ? .16f : dice.range(1.2f, 2.2f);
}
void vanDrive(int i, float dt) {
    if (R.phase != 1 || R.course.empty()) {
        G.cars[i].throttle = 0;
        G.cars[i].hand = true;
        return;
    }
    if (unstick(G.cars[i], dt)) return;
    Car &c = G.cars[i];
    V3 to = toHere(R.course.back());
    followRoad(c, &to, 10, false);
    float ov, g = gapAhead(c, i, ov), v = c.fwdSpeed();
    overtake(c, g, ov, dt);
    c.foeFar += dt;  // how long it has been waiting
    if (v > 3) c.foeFar = 0;
    if (g < 4 + v * 1.1f && c.foeFar < 5) {
        float want = g < 2.2f ? 0 : std::max(0.f, ov) + (g - 2.2f) * .8f;
        if (v > want) c.throttle = clampf((want - v) * .4f - .15f, -1, 0);
    }
    if (c.foeFar > 22) {  // hopeless traffic: the cars in its way are gone
        c.foeFar = 0;
        for (size_t k = 0; k < G.cars.size(); k++)
            if (G.cars[k].active && G.cars[k].owner < 0 && (int)k != G.pl.car && G.cars[k].ai != AI_FOE && (int)k != i && dist2d(G.cars[k].x, G.cars[k].z, c.x, c.z) < 16) removeCar((int)k);
        c.reverse = 1.2f;
    }
}
void opKill(int by, bool car) {
    if (!hosting() || R.kind == OP_NONE || R.phase != 1 || by < 0 || by >= NET_MAX) return;
    R.score[by] += car ? 2 : 1;
}

// ---------- going down, getting up ----------
void opDown(int id, int by) {
    if (!hosting() || R.kind == OP_NONE || !plays(id) || R.down[id]) return;
    R.down[id] = true;
    R.downT[id] = R.help[id] = 0;
    if (R.phase != 1) return;
    if (R.kind == OP_DUEL && by >= 0 && by != id && plays(by)) {
        R.score[by]++;
        order(by, OR_SAY, "Shootout", "You got " + playerName(id));
    }
    for (int i = 0; i < NET_MAX; i++)
        if (plays(i) && i != id && !OPS[R.kind].versus) order(i, OR_SAY, playerName(id), "I'm down! Hold E beside me to help me up.");
}
void opLeft(int id) {
    if (R.kind == OP_NONE) return;
    R.in[id] = false;
    for (int &o : R.owner)
        if (o == id) o = -1;
}
static void finish(bool good, const std::string &title, const std::string &text) {
    if (R.phase == 2) return;
    R.phase = 2;
    R.t = 0;
    R.timer = -1;
    if (!title.empty()) tellAll(good ? OR_BANNER : OR_BADBANNER, title, text);
    tellAll(OR_HEAT);
    clearFoes();
}
static void payAll(int cash, bool good, const std::string &title) {
    char b[64];
    std::snprintf(b, sizeof b, "Everybody gets $%d", cash);
    finish(good, title, b);
    tellAll(OR_CASH, "", "", (float)cash);
}
static void winner(const char *title) {  // the best score takes the prize
    int best = -1, n = count();
    for (int i = 0; i < NET_MAX; i++)
        if (plays(i) && (best < 0 || R.score[i] > R.score[best])) best = i;
    if (best < 0) return finish(false, title, "Nobody is left");
    finish(true, title, playerName(best) + " wins $1500");
    if (n > 1) order(best, OR_CASH, "", "", 1500);
}

// ---------- the missions ----------
void opStart(int kind, int by) {
    if (!hosting() || !there(by)) return;
    if (kind == OP_NONE) {
        if (R.kind != OP_NONE) finish(false, "MISSION ENDED", playerName(by) + " ended it");
        return;
    }
    if (kind >= OP_KINDS || R.kind != OP_NONE) return;
    if (playersOn() < OPS[kind].least) {
        order(by, OR_SAY, OPS[kind].name, "This one needs at least two players.");
        return;
    }
    static unsigned salt = 0;
    dice = Rng((unsigned)(G.time * 60) + ++salt * 7919 + rng.next() % 9973);
    dice.next();
    R = Run();
    R.kind = kind;
    int n = 0;
    for (int i = 0; i < NET_MAX; i++) n += R.in[i] = there(i);
    V3 at = who(by).at;
    bool wide = kind == OP_RACE || kind == OP_ESCORT || kind == OP_BUS;
    Place p = street(at, 0, cityOn ? 260 : 300, wide ? 3 : 2, wide ? 45 : 25);
    if (!p.ok) p = street(at, 0, 2500, 1);
    if (!p.ok) p = street(DEPOT, 0, 900, 1);
    R.site = toMap(p.at);
    float k = cityOn ? 1 : .7f;
    if (kind == OP_RACE) {
        R.course = makeCourse(p, 2800 * k, 200);
        putRow(p, dice.f() < .3f ? C_RBIKE : C_SPORT, -1);
        R.timer = 600;
    } else if (kind == OP_GANGS) {
        R.lives = 1 + n * 2;
        putRow(p, -1, G_RIFLE);
    } else if (kind == OP_HEIST) {
        Place q = street(p.at, 90, 150, 1);
        R.lives = 1 + n * 2;
        R.site = toMap(q.at);
        putRow(p, -1, G_RIFLE);
        V3 f = fwdOf(q.yaw);
        for (int i = 0; i < std::min(3, n + 1); i++) R.marks.push_back(toMap(q.at + f * (i * 4.f - 4)));
        R.owner.assign(R.marks.size(), -1);
        R.need = (int)R.marks.size();
        for (int i = 0; i < 4 + n * 2; i++) {
            Place g = street(q.at, 0, 22, 1);
            addFoe(g.ok && dist2d(g.at.x, g.at.z, q.at.x, q.at.z) < 40 ? g.at : q.at, i % 3 == 2 ? G_SMG : G_PISTOL, 100);
        }
        std::vector<V3> way = makeCourse(q, 1500 * k, 100);
        R.drop = way.back();
    } else if (kind == OP_ESCORT) {
        R.lives = 1 + n * 2;
        R.course = makeCourse(p, 2300 * k, 100);
        Place back = p;
        back.at = p.at - fwdOf(p.yaw) * 11;
        back.at.y = groundH(back.at.x, back.at.z, p.at.y);
        putRow(back, C_SUV, G_SMG);
        int c = spawnCar(C_VAN, p.at.x, p.at.z, p.yaw, AI_CONVOY);
        if (c < 0) {
            clearFoes();
            R = Run();
            return;
        }
        G.cars[c].y = p.at.y;
        G.cars[c].paint = V3(.95f, .95f, .93f);
        G.cars[c].keep = G.cars[c].occupied = true;
        snapToRoad(G.cars[c]);
        R.car = c;
        R.wait = 10;
    } else if (kind == OP_BUS) {
        do R.star = dice.i(NET_MAX);
        while (!plays(R.star));
        Place back = p;
        back.at = p.at - fwdOf(p.yaw) * 16;
        back.at.y = groundH(back.at.x, back.at.z, p.at.y);
        putRow(back, C_CIVIC, -1, R.star);
        put(R.star, p.at, p.yaw, C_BUS, -1);
        R.need = std::min(4, n + 1);
        for (int i = 0; i < R.need; i++) R.marks.push_back(toMap(street(p.at, 220, 520, 2).at));
        R.owner.assign(R.marks.size(), -1);
        R.timer = 420;
        R.bar = 1;
        R.grace = 14;
    } else if (kind == OP_HUNT) {
        do R.star = dice.i(NET_MAX);
        while (!plays(R.star));
        Place q = street(p.at, 90, 150, 2);
        putRow(p, C_POLICE, G_STUNNER, R.star);
        put(R.star, q.at, q.yaw, C_SPORT, G_STUNNER);
        R.timer = 240;
        R.seen = toMap(q.at);
    } else if (kind == OP_CASE) {
        for (int i = 0; i < NET_MAX; i++)
            if (plays(i)) {
                Place q = street(p.at, 90, 160, 2);
                put(i, q.at, q.yaw, C_CROSS, G_PISTOL, 20);
            }
        R.marks.assign(1, R.site);
        R.owner.assign(1, -1);
        R.timer = 480;
    } else if (kind == OP_DUEL) {
        int gun = 1 + dice.i(4);
        R.need = gun;
        for (int i = 0; i < NET_MAX; i++)
            if (plays(i)) {
                Place q = street(p.at, 10, 60, 1);
                put(i, q.at, q.yaw, -1, gun, 12);
            }
        R.timer = 480;
    }
    tellAll(OR_BANNER, OPS[kind].name, OPS[kind].about);
}
static void tick(float dt) {  // while it runs
    int n = count();
    float d;
    char b[96];
    if (R.timer > 0 && (R.timer -= dt) <= 0) {
        R.timer = -1;
        if (R.kind == OP_RACE) return winner("RACE OVER");
        if (R.kind == OP_BUS) return finish(false, "TOO LATE", "The bomb had its own clock");
        if (R.kind == OP_HEIST) return finish(false, "TOO LATE", "The buyer drove off without you");
        if (R.kind == OP_HUNT) {
            R.score[R.star] = 10;
            finish(true, "GOT AWAY", playerName(R.star) + " escaped and wins $1500");
            order(R.star, OR_CASH, "", "", 1500);
            return;
        }
        return winner("TIME IS UP");
    }
    if (R.kind == OP_RACE) {
        int left = 0;
        for (int i = 0; i < NET_MAX; i++) {
            if (!plays(i) || R.done[i]) continue;
            left++;
            Who w = who(i);
            V3 g = toHere(R.course[R.gate[i]]);
            if (dist2d(w.at.x, w.at.z, g.x, g.z) < 15 && std::fabs(w.at.y - g.y) < 5 && !R.down[i]) {
                R.gate[i]++;
                R.score[i] = R.gate[i] * 10;
                if (R.gate[i] >= (int)R.course.size()) {
                    static const int PAY[] = {1500, 900, 500, 200};
                    static const char *const TH[] = {"1st", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th"};
                    R.done[i] = true;
                    R.score[i] = 1000 - R.place * 10;
                    std::snprintf(b, sizeof b, "$%d", n > 1 ? PAY[std::min(R.place, 3)] : 600);
                    order(i, OR_BANNER, std::string("YOU ARE ") + TH[R.place], b);
                    order(i, OR_CASH, "", "", (float)(n > 1 ? PAY[std::min(R.place, 3)] : 600));
                    if (!R.place) R.timer = std::min(R.timer, 60.f);
                    R.place++;
                    left--;
                    continue;
                }
            }
            R.lost[i] = w.car < 0 ? R.lost[i] + dt : 0;
            if (R.lost[i] > 4 || (R.down[i] && R.downT[i] > 3)) {  // a new car at the last gate
                V3 q = R.gate[i] ? toHere(R.course[R.gate[i] - 1]) : toHere(R.site), h = toHere(R.course[R.gate[i]]) - q;
                put(i, q, std::atan2(h.x, h.z), C_SPORT, -1, 10);
            }
        }
        if (!left) finish(true, "", "");  // everybody has just read their place
        return;
    }
    if (R.kind == OP_GANGS) {
        if (R.wave && foesLeft()) return;
        if ((R.wait -= dt) > 0) return;
        if (R.wave == 5) return payAll(2500, true, "THE STREET IS YOURS");
        if (R.wave && R.step == R.wave) {  // a moment to breathe
            R.step++;
            R.wait = 7;
            tellAll(OR_SAY, "Rahim", "That was only the first of them. Reload, more are coming!");
            tellAll(OR_REVIVE);
            for (int i = 0; i < NET_MAX; i++) R.down[i] = false;
            return;
        }
        R.wave++;
        R.step = R.wave;
        for (int i = 0; i < 1 + R.wave + n * 2; i++) {
            Place p = street(toHere(R.site), 34, 75, 1);
            for (int t = 0; t < 8; t++) {
                nearestPlayer(p.at, d);
                if (d > 24) break;
                p = street(toHere(R.site), 34, 75, 1);
            }
            static const int KIT[] = {G_PISTOL, G_PISTOL, G_SMG, G_PISTOL, G_SHOTGUN, G_RIFLE, G_SMG};
            addFoe(p.at, KIT[dice.i(std::min(7, 2 + R.wave))], 60 + R.wave * 12.f);
        }
        if (R.wave == 3 || R.wave == 5)
            for (int i = 0; i < 1 + n / 3; i++) addFoeCar(toHere(R.site), 90, 170);
        std::snprintf(b, sizeof b, "%d gunmen are coming", foesLeft());
        tellAll(OR_BANNER, R.wave == 5 ? "LAST WAVE" : "WAVE " + std::to_string(R.wave), b);
        R.wait = 2;
        return;
    }
    if (R.kind == OP_HEIST) {
        if (R.step == 0 && !foesLeft()) {
            R.step = 1;
            tellAll(OR_SAY, "Rahim", "Guards are down. Grab the bags: stand beside one and hold E.");
        }
        if (R.step == 1) {
            R.bar = 0;
            for (size_t k = 0; k < R.marks.size(); k++) {
                if (R.owner[k] != -1) continue;
                V3 m = toHere(R.marks[k]);
                bool busy = false;
                for (int i = 0; i < NET_MAX; i++) {
                    if (!fit(i) || who(i).car >= 0 || !who(i).uses || dist2d(who(i).at.x, who(i).at.z, m.x, m.z) > 2.2f) continue;
                    busy = true;
                    R.points[k] += dt / 3;
                    if (R.points[k] < 1) break;
                    R.owner[k] = i;
                    R.got++;
                    R.score[i] += 3;
                    break;
                }
                if (!busy) R.points[k] = 0;
                if (R.owner[k] == -1) R.bar = std::max(R.bar, R.points[k]);
            }
            if (R.got < R.need) return;
            R.step = 2;
            R.timer = 420;
            R.wait = 12;
            tellAll(OR_BANNER, "RUN!", "Take a car and bring the money to the buyer");
            tellAll(OR_HEAT, "", "", 3.6f);
            opUpdate(0);
        }
        if (R.step == 2) {
            V3 to = toHere(R.drop);
            if ((R.wait -= dt) <= 0 && foesLeft() < 1 + n) {
                V3 at = who(nearestPlayer(to, d) < 0 ? 0 : nearestPlayer(to, d)).at;
                addFoeCar(at, 80, 150);
                R.wait = 25;
            }
            int here = 0, up = 0;
            for (int i = 0; i < NET_MAX; i++)
                if (fit(i)) up++, here += dist2d(who(i).at.x, who(i).at.z, to.x, to.z) < 16;
            R.away = here ? R.away + dt : 0;
            if (here && (here == up || R.away > 75)) payAll(4000, true, "CLEAN GETAWAY");
        }
        return;
    }
    if (R.kind == OP_ESCORT) {
        if (R.car < 0 || !G.cars[R.car].active) return finish(false, "THE VAN IS LOST", "The clinic waits in vain");
        Car &v = G.cars[R.car];
        v.health = 100;  // only the gunmen can harm it
        v.stall = 0;
        V3 to = toHere(R.course.back());
        if (R.van <= 0) {
            for (int i = 0; i < 16; i++) puff(V3(v.x, v.y + 1, v.z), V3(rng.range(-3, 3), rng.range(1, 5), rng.range(-3, 3)), 1.3f, .8f, 2.5f, i % 2 ? V3(1, .55f, .2f) : V3(.15f, .15f, .15f), i % 2);
            return finish(false, "THE VAN IS WRECKED", "Stay closer to it next time");
        }
        if (dist2d(v.x, v.z, to.x, to.z) < 22) return payAll(2200, true, "MEDICINE DELIVERED");
        if ((R.wait -= dt) <= 0 && foesLeft() < 1 + n) {
            for (int i = 0; i < 1 + n / 3; i++) addFoeCar(V3(v.x, v.y, v.z), 70, 140);
            R.wait = std::max(9.f, 20.f - n * 2);
        }
        return;
    }
    if (R.kind == OP_BUS) {
        if (!plays(R.star)) return finish(false, "NO DRIVER", "Nobody drives the bus any more");
        Who w = who(R.star);
        bool aboard = w.car >= 0 && !w.rides && G.cars[w.car].type == C_BUS;
        R.grace -= dt;
        if (R.grace < 0) R.bar += aboard && w.speed > 5.6f ? dt * .06f : aboard ? -dt / 10 : -dt / 3;
        R.bar = std::min(1.f, R.bar);
        if (R.bar <= 0) {
            hurtPlayer(R.star, 200, w.at, -1);
            return finish(false, "BOOM", aboard ? "The bus went below 20 km/h" : "The driver left the bus");
        }
        for (int i = 0; i < NET_MAX; i++) {
            if (!fit(i) || i == R.star) continue;
            Who o = who(i);
            for (size_t k = 0; k < R.marks.size(); k++) {
                V3 m = toHere(R.marks[k]);
                if (R.owner[k] == -1 && !R.has[i] && dist2d(o.at.x, o.at.z, m.x, m.z) < 9) {
                    R.owner[k] = i;
                    R.has[i] = true;
                    order(i, OR_SAY, "Rahim", "You have a tool. Now get right beside the bus!");
                } else if (R.owner[k] == i && dist2d(o.at.x, o.at.z, w.at.x, w.at.z) < 11) {
                    R.owner[k] = -2;
                    R.has[i] = false;
                    R.got++;
                    R.score[i]++;
                    R.bar = 1;
                    std::snprintf(b, sizeof b, "One wire cut, %d to go", R.need - R.got);
                    tellAll(OR_SAY, "Rahim", b);
                }
            }
        }
        if (R.got >= R.need) payAll(3000, true, "BOMB DEFUSED");
        return;
    }
    if (R.kind == OP_HUNT) {
        if (!plays(R.star)) return finish(false, "NOBODY TO HUNT", "The runner has left");
        Who w = who(R.star);
        float near = 1e9f;
        int cop = -1;
        for (int i = 0; i < NET_MAX; i++) {
            if (!fit(i) || i == R.star) continue;
            float e = dist2d(who(i).at.x, who(i).at.z, w.at.x, w.at.z);
            if (e < near) near = e, cop = i;
        }
        if ((R.wait -= dt) <= 0) R.wait = 2.5f, R.seen = toMap(w.at);
        R.bar = clampf(R.bar + (near < 9 && w.speed < 3.5f ? dt / 3 : -dt / 4), 0, 1);
        if (R.bar >= 1 || R.down[R.star]) {
            if (cop >= 0) R.score[cop] = 10;
            finish(true, "CAUGHT", playerName(R.star) + " is caught. Every officer gets $800");
            for (int i = 0; i < NET_MAX; i++)
                if (plays(i) && i != R.star) order(i, OR_CASH, "", "", 800);
        }
        return;
    }
    if (R.kind == OP_CASE) {
        R.grace -= dt;
        int o = R.owner[0];
        if (o >= 0 && !fit(o)) {  // it falls to the ground
            R.owner[0] = o = -1;
            R.grace = 1.5f;
        }
        if (o >= 0) {
            Who w = who(o);
            R.marks[0] = toMap(w.at);
            R.points[o] += dt;
            R.score[o] = (int)R.points[o];
            if (R.points[o] >= 60) return winner("CASE CLOSED");
        }
        V3 m = toHere(R.marks[0]);
        for (int i = 0; i < NET_MAX && R.grace <= 0; i++) {
            if (!fit(i) || i == o) continue;
            Who w = who(i);
            float e = dist2d(w.at.x, w.at.z, m.x, m.z);
            bool grab = o < 0 ? e < 5 : w.car < 0 && who(o).car < 0 ? e < 1.6f : e < 5.2f && len(w.v - who(o).v) > 3;
            if (!grab || std::fabs(w.at.y - m.y) > 4) continue;
            R.owner[0] = i;
            R.grace = 3;
            tellAll(OR_SAY, "Suitcase", playerName(i) + " has it!");
            break;
        }
        return;
    }
    if (R.kind == OP_DUEL)
        for (int i = 0; i < NET_MAX; i++)
            if (plays(i) && R.score[i] >= 10) return winner("SHOOTOUT OVER");
}
static void rescue(float dt) {  // those who are down
    bool versus = OPS[R.kind].versus;
    for (int i = 0; i < NET_MAX; i++) {
        if (!plays(i) || !R.down[i]) continue;
        R.downT[i] += dt;
        Who w = who(i);
        bool helped = false;
        for (int k = 0; k < NET_MAX && !versus; k++) {
            if (k == i || !fit(k)) continue;
            Who h = who(k);
            if (h.car < 0 && h.uses && dist2d(h.at.x, h.at.z, w.at.x, w.at.z) < 2.6f) helped = true;
            if (helped && R.help[i] + dt / 2.5f >= 1) R.score[k]++;
            if (helped) break;
        }
        R.help[i] = helped ? R.help[i] + dt / 2.5f : 0;
        if (R.help[i] >= 1) {
            R.down[i] = false;
            order(i, OR_REVIVE);
            continue;
        }
        if (R.kind == OP_RACE || helped || R.downT[i] < (versus || R.kind == OP_BUS ? 4.f : 11.f)) continue;
        if (R.lives == 0) return finish(false, "WIPED OUT", "No lives left");
        if (R.lives > 0) R.lives--;
        V3 at = toHere(R.site);
        if (R.kind == OP_ESCORT && R.car >= 0) at = V3(G.cars[R.car].x, 0, G.cars[R.car].z);
        if (R.kind == OP_HEIST) at = w.at;
        if (R.kind == OP_BUS) at = who(R.star).at;
        if (R.kind == OP_CASE) at = toHere(R.marks[0]);
        float from = R.kind == OP_GANGS ? 0.f : 30.f;
        Place p = street(at, from, from + (R.kind == OP_DUEL ? 45 : 25), 1);
        int car = R.kind == OP_ESCORT ? C_SUV : R.kind == OP_BUS ? C_CIVIC : R.kind == OP_CASE ? C_CROSS : R.kind == OP_HUNT ? C_POLICE : -1;
        int gun = R.kind == OP_DUEL ? R.need : -1;
        put(i, p.at, p.yaw, car, gun, 8);
        if (R.kind == OP_HEIST && R.step == 2) order(i, OR_HEAT, "", "", 2.6f);
    }
}
static OpView viewFor(int id) {
    OpView v;
    char b[128];
    if (!R.in[id]) return v;
    v.kind = R.kind;
    v.phase = R.phase;
    v.timer = R.phase ? R.timer : 6 - R.t;
    v.lives = R.lives;
    for (int i = 0; i < NET_MAX; i++) {
        if (plays(i)) v.in |= 1 << i;
        v.score[i] = R.score[i];
    }
    if (R.phase == 2) {
        v.text = "Press O for the next mission";
        return v;
    }
    auto goal = [&](V3 p) { v.goalOn = true, v.goal = p; };
    int need = 0;
    if (R.kind == OP_RACE) {
        if (!R.done[id]) goal(R.course[R.gate[id]]);
        std::snprintf(b, sizeof b, R.done[id] ? "Finished. Wait for the others" : "Gate %d of %d", R.gate[id] + 1, (int)R.course.size());
        v.text = b;
        if (!R.done[id])
            for (size_t i = R.gate[id] + 1; i < R.course.size() && i < (size_t)R.gate[id] + 3; i++) v.marks.push_back(R.course[i]);
    } else if (R.kind == OP_GANGS) {
        std::snprintf(b, sizeof b, foesLeft() ? "Wave %d of 5: %d gunmen left" : "Get ready for the next wave", R.wave, foesLeft());
        v.text = b;
    } else if (R.kind == OP_HEIST) {
        v.role = R.step == 2;
        goal(R.step == 2 ? R.drop : R.site);
        if (R.step == 0) {
            std::snprintf(b, sizeof b, "Take out the guards: %d left", foesLeft());
            v.text = b;
        } else if (R.step == 1) {
            std::snprintf(b, sizeof b, "Hold E beside the bags: %d of %d", R.got, R.need);
            v.text = b;
            v.bar = R.bar;
            v.barName = "Grabbing the money";
            Who w = who(id);
            float best = 1e9f;
            for (size_t k = 0; k < R.marks.size(); k++) {
                if (R.owner[k] != -1) continue;
                v.marks.push_back(R.marks[k]);
                V3 m = toHere(R.marks[k]);
                float e = dist2d(m.x, m.z, w.at.x, w.at.z);
                if (e < best) best = e, goal(R.marks[k]);
            }
        } else
            v.text = R.away > 0 ? "Wait for everybody at the buyer" : "Bring the money to the buyer";
    } else if (R.kind == OP_ESCORT) {
        if (R.car >= 0) goal(toMap(V3(G.cars[R.car].x, G.cars[R.car].y, G.cars[R.car].z)));
        v.marks.push_back(R.course.back());
        float m = R.car >= 0 ? dist2d(G.cars[R.car].x, G.cars[R.car].z, toHere(R.course.back()).x, toHere(R.course.back()).z) : 0;
        std::snprintf(b, sizeof b, "Protect the van, %d m to the clinic", (int)m);
        v.text = b;
        v.bar = clampf(R.van / 100, 0, 1);
        v.barName = "The van";
    } else if (R.kind == OP_BUS) {
        bool drives = id == R.star;
        v.role = drives;
        v.bar = R.bar;
        v.barName = "The fuse";
        need = R.need - R.got;
        if (drives)
            std::snprintf(b, sizeof b, R.grace > 0 ? "Get moving! Never go below 20 km/h, %d wires to cut" : "Keep the bus above 20 km/h, %d wires to cut", need);
        else if (R.has[id])
            std::snprintf(b, sizeof b, "Get right beside the bus with the tool");
        else
            std::snprintf(b, sizeof b, "Fetch a tool for the bomb, %d wires to cut", need);
        v.text = b;
        if (!drives) {
            Who w = who(id);
            float best = 1e9f;
            if (R.has[id]) {
                goal(toMap(who(R.star).at));
            } else
                for (size_t k = 0; k < R.marks.size(); k++) {
                    if (R.owner[k] != -1) continue;
                    V3 m = toHere(R.marks[k]);
                    v.marks.push_back(R.marks[k]);
                    float e = dist2d(m.x, m.z, w.at.x, w.at.z);
                    if (e < best) best = e, goal(R.marks[k]);
                }
        }
    } else if (R.kind == OP_HUNT) {
        v.role = id == R.star;
        v.text = v.role ? "Stay ahead of the police until the time is up" : "Stop the runner: block the car and stay beside it";
        if (!v.role) goal(R.seen);
        if (R.bar > .02f) v.bar = R.bar, v.barName = v.role ? "They have you, move!" : "Making the arrest";
    } else if (R.kind == OP_CASE) {
        int o = R.owner[0];
        v.role = o == id;
        v.text = o < 0 ? "Get the suitcase" : o == id ? "You have it: keep away from everybody" : playerName(o) + " has the suitcase: ram the car to take it";
        if (o != id) goal(R.marks[0]);
        v.bar = clampf(R.points[id] / 60, 0, 1);
        v.barName = "Your time with it";
    } else if (R.kind == OP_DUEL)
        v.text = "First to 10 wins";
    return v;
}
void opUpdate(float dt) {
    if (!hosting()) return;
    if (R.kind != OP_NONE) {
        R.t += dt;
        if (R.phase == 0 && R.t > 6) {
            R.phase = 1;
            R.t = 0;
        } else if (R.phase == 1) {
            if (count() < OPS[R.kind].least)
                finish(false, "MISSION ENDED", "Too few players are left");
            else {
                rescue(dt);
                if (R.phase == 1) tick(dt);
            }
        } else if (R.phase == 2 && R.t > 7) {
            tellAll(OR_END);
            clearFoes();
            R = Run();
            for (int i = 0; i < NET_MAX; i++)
                if (there(i)) sendView(i, OpView());
        }
    }
    if (R.kind == OP_NONE) return;
    sendView(0, viewFor(0));
    if ((R.sent += dt) < .1f && dt > 0) return;
    R.sent = 0;
    for (int i = 1; i < NET_MAX; i++)
        if (there(i)) sendView(i, viewFor(i));
}
void opReset() {
    op = OpView();
    R = Run();
    opMenu = -1;
}
void opShow() {
    G.goal.on = op.goalOn && opOn();
    G.goal.targetCar = -1;
    G.goal.pos = toHere(op.goal);
    G.goal.text = op.text;
    if (!hosting() && op.timer > 0) op.timer -= 0;
    G.missionTimer = op.phase == 1 ? op.timer : -1;
}

// ---------- what the host tells this PC to do ----------
static bool lent = false;  // guns for the mission only
static int ownGun, ownMag[G_KINDS], ownAmmo[G_KINDS];
static bool ownOwn[G_KINDS];
static void giveBack() {
    if (!lent) return;
    Player &p = G.pl;
    lent = false;
    p.gun = ownGun;
    for (int k = 0; k < G_KINDS; k++) p.own[k] = ownOwn[k], p.mag[k] = ownMag[k], p.ammo[k] = ownAmmo[k];
}
void placeMe(const PlaceOrder &o) {
    Player &p = G.pl;
    placePlayer(toHere(o.at), o.yaw, o.car, (float)o.clear);
    if (p.car >= 0 && !p.rides && o.car != C_POLICE && o.car != C_BUS && o.car != C_CNG) G.cars[p.car].paint = playerColour(myId);  // so that everybody knows whose it is
    if (o.gun >= 0) {
        if (!lent) {
            ownGun = p.gun;
            for (int k = 0; k < G_KINDS; k++) ownOwn[k] = p.own[k], ownMag[k] = p.mag[k], ownAmmo[k] = p.ammo[k];
            lent = true;
        }
        for (int k = 1; k < G_KINDS; k++) p.own[k] = false;
        for (int k : {o.gun, o.gun == G_STUNNER ? (int)G_STUNNER : (int)G_PISTOL}) p.own[k] = true, p.mag[k] = GUNS[k].mag, p.ammo[k] = GUNS[k].mag * 12;
        p.gun = o.gun;
    } else if (lent)
        for (int k = 1; k < G_KINDS; k++)
            if (p.own[k]) p.ammo[k] = std::max(p.ammo[k], GUNS[k].mag * 6);
    cameraReset();
}
void reviveMe() {
    Player &p = G.pl;
    p.health = std::max(p.health, 60.f);
    if (lent)
        for (int k = 1; k < G_KINDS; k++)
            if (p.own[k]) p.ammo[k] = std::max(p.ammo[k], GUNS[k].mag * 8);
    if (G.mode != M_DOWN && G.mode != M_CAUGHT) return;
    G.mode = M_PLAY;
    G.capture = 0;
    p.health = 60;
    p.hurtAgo = 0;
    p.downFor = 0;  // gets up now
}
void endOfMission() {
    giveBack();
    reviveMe();
    G.pl.health = 100;
    G.heat = 0;
    op = OpView();
    G.goal.on = false;
    G.missionTimer = -1;
    save();
}
