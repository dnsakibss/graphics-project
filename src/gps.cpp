// The GPS: a place locked on the big map, the way there and the next turn.
#include "city.h"
#include "game.h"

const float ON_ROUTE = 24;  // metres from the line before a new way is worked out

// Closest point of the streets to a click. slack is how many metres a finger's width covers on the map:
// from far away the big roads win, because only those can be seen there.
static bool snap(V3 p, float slack, bool coreOnly, V3 *out) {
    if (!cityOn) {
        float x = clampf(p.x, 0, CITY), z = clampf(p.z, 0, CITY), gx = std::floor(x / P + .5f) * P, gz = std::floor(z / P + .5f) * P;
        *out = std::fabs(x - gx) < std::fabs(z - gz) ? V3(gx, 0, z) : V3(x, 0, gz);
        return true;
    }
    float best = 1e9f;
    for (size_t i = 0; i < roads.size(); i++) {
        const RoadEdge &e = roads[i];
        const RoadNode &a = nodes[e.a];
        if (coreOnly && !(a.core && nodes[e.b].core)) continue;
        float t = clampf((p.x - a.x) * e.dx + (p.z - a.z) * e.dz, 0, e.len),
              d = dist2d(a.x + e.dx * t, a.z + e.dz * t, p.x, p.z) - (e.rank - 1) * slack * .15f;
        if (d < best) {
            best = d;
            *out = wayPoint((int)i * 2, t, 0);
        }
    }
    return best < 1e8f;
}
static bool findWay() {
    Gps &g = G.gps;
    V3 me(G.pl.x, G.pl.y, G.pl.z);
    g.ids.clear();
    g.route = cityOn ? cityRoute(me, g.pos, &g.ids) : routeTo(me, g.pos);
    g.at = 0;
    g.left.assign(g.route.size(), 0);
    for (size_t i = g.route.size() - 1; i-- > 0;)
        g.left[i] = g.left[i + 1] + dist2d(g.route[i].x, g.route[i].z, g.route[i + 1].x, g.route[i + 1].z);
    if (!cityOn || dist2d(me.x, me.z, g.pos.x, g.pos.z) < 60) return true;
    // without a street all the way, the line ends in a jump to the target
    const V3 &a = g.route[g.route.size() - 2];
    return g.route.size() > 2 && dist2d(a.x, a.z, g.pos.x, g.pos.z) < 700;
}
static V3 along(float s) {  // the point s metres further on
    const Gps &g = G.gps;
    V3 a = g.here;
    for (size_t i = g.at + 1; i < g.route.size(); i++) {
        float l = dist2d(a.x, a.z, g.route[i].x, g.route[i].z);
        if (s < l) return mix(a, g.route[i], s / l);
        s -= l;
        a = g.route[i];
    }
    return a;
}
static V3 flat(V3 a, V3 b) {
    V3 d(b.x - a.x, 0, b.z - a.z);
    float l = len(d);
    return l > .01f ? d * (1 / l) : V3();
}
static float bend(V3 in, V3 out) {  // radians, positive to the right
    return std::atan2(in.x * out.z - in.z * out.x, in.x * out.x + in.z * out.z);
}
static const char *wayName(size_t i) {  // the first street name on the route from point i on
    const Gps &g = G.gps;
    float s = 0;
    for (; i + 1 < g.ids.size() && s < 90; i++) {
        if (g.ids[i] < 0 || g.ids[i + 1] < 0) break;
        for (int o : nodes[g.ids[i]].out)
            if (wayOf(o).to == g.ids[i + 1] && roads[o >> 1].name) return streetNames[roads[o >> 1].name].c_str();
        s += dist2d(g.route[i].x, g.route[i].z, g.route[i + 1].x, g.route[i + 1].z);
    }
    return "";
}
static void findTurn() {
    Gps &g = G.gps;
    g.turn = T_AHEAD;
    g.turnIn = g.metres;
    g.street.clear();
    V3 f = fwdOf(G.pl.yaw), first = flat(g.here, along(12));
    if (G.pl.car >= 0 && g.metres > 40 && f.x * first.x + f.z * first.z < -.6f) {
        g.turn = T_BACK;
        g.turnIn = 0;
        return;
    }
    float s = 0;
    V3 a = g.here;
    for (size_t i = g.at + 1; i + 1 < g.route.size() && s < 5000; i++) {
        s += dist2d(a.x, a.z, g.route[i].x, g.route[i].z);
        a = g.route[i];
        int n = i < g.ids.size() ? g.ids[i] : -1;
        if (s < 3 || (n >= 0 && nodes[n].out.size() < 3)) continue;  // only where there is a choice
        V3 in = flat(along(std::max(0.f, s - 20)), a), out = flat(a, along(s + 22));
        float b = bend(in, out);
        int t = std::fabs(b) > 2.6f ? T_BACK : b > .7f ? T_RIGHT : b < -.7f ? T_LEFT : T_AHEAD;
        if (t == T_AHEAD && n >= 0 && std::fabs(b) > .1f) {  // a fork whose other arm goes straighter
            float mine = bend(in, flat(a, g.route[i + 1])), other = 9;
            for (int o : nodes[n].out) {
                Way w = wayOf(o);
                float q = bend(in, V3(w.dx, 0, w.dz));
                if (!w.wrong && w.to != g.ids[i + 1] && w.e->rank > 1 && std::fabs(q) < std::fabs(other)) other = q;
            }
            if (std::fabs(other) < std::fabs(mine) - .1f) t = mine > 0 ? T_KEEP_RIGHT : T_KEEP_LEFT;
        }
        if (t == T_AHEAD) continue;
        g.turn = t;
        g.turnIn = s;
        g.street = wayName(i);
        return;
    }
}
// Where on the route the player is. False when the route is too far away.
static bool follow() {
    Gps &g = G.gps;
    float best = 1e9f;
    int at = g.at;
    V3 here;
    size_t i = g.at;
    for (float back = 0; i > 0 && back < 60; i--) back += g.left[i - 1] - g.left[i];
    for (; i + 1 < g.route.size() && g.left[i] > g.left[g.at] - 400; i++) {
        V3 a = g.route[i], d = g.route[i + 1] - a;
        float l2 = d.x * d.x + d.z * d.z,
              t = l2 > 0 ? clampf(((G.pl.x - a.x) * d.x + (G.pl.z - a.z) * d.z) / l2, 0, 1) : 0;
        V3 q = a + d * t;
        float m = dist2d(q.x, q.z, G.pl.x, G.pl.z);
        // the ends of the line are only known roughly in height; between them another level is another road
        if (i > 0 && i + 2 < g.route.size() && std::fabs(q.y - G.pl.y) > 4) m += 50;
        if (m < best - .01f) {
            best = m;
            at = (int)i;
            here = q;
        }
    }
    if (best > ON_ROUTE) return false;
    g.at = at;
    g.here = here;
    g.metres = g.left[at + 1] + dist2d(here.x, here.z, g.route[at + 1].x, g.route[at + 1].z);
    return true;
}
void gpsOff() {
    G.gps = Gps();
}
bool gpsLock(V3 click, float slack) {
    Gps g;
    float best = slack;
    V3 p = click;
    for (const SpawnPlace &s : spawnPlaces) {
        float d = dist2d(s.x, s.z, click.x, click.z);
        if (d < best) {
            best = d;
            g.name = s.name;
            p = V3(s.x, 0, s.z);
        }
    }
    for (int k = 0; k < 2; k++) {
        if (!snap(p, g.name.empty() ? slack : 20, k > 0, &g.pos)) break;
        G.gps = g;
        G.gps.on = true;
        if (!findWay()) continue;  // an alley that no street leads to: take the nearest one that is connected
        if (g.name.empty()) {
            const char *n = cityOn ? streetAt(g.pos.x, g.pos.z, g.pos.y) : "";
            G.gps.name = *n ? n : "Marked place";
        }
        G.gps.here = G.gps.route[0];
        G.gps.metres = G.gps.left[0];
        findTurn();
        return true;
    }
    gpsOff();
    return false;
}
void gpsUpdate(float dt) {
    Gps &g = G.gps;
    if (!g.on) return;
    if (dist2d(G.pl.x, G.pl.z, g.pos.x, g.pos.z) < 22 && std::fabs(G.pl.y - g.pos.y) < 6) {
        G.note = "GPS: you have arrived at " + g.name;
        G.noteTime = 5;
        gpsOff();
        return;
    }
    g.wait -= dt;
    if (g.wait > 0) return;
    g.wait = .1f;
    if (!follow()) {
        findWay();
        g.searches++;
        g.here = g.route[0];
        g.metres = g.left[0];
        g.wait = 1;
    }
    findTurn();
}
void gpsShift(V3 d) {
    Gps &g = G.gps;
    g.pos = g.pos + d;
    g.here = g.here + d;
    for (V3 &p : g.route) p = p + d;
}
std::vector<V3> gpsLine() {  // what is left of the way, from the player on
    std::vector<V3> r(1, V3(G.pl.x, G.pl.y, G.pl.z));
    r.push_back(G.gps.here);
    r.insert(r.end(), G.gps.route.begin() + std::min((size_t)G.gps.at + 1, G.gps.route.size()), G.gps.route.end());
    return r;
}
