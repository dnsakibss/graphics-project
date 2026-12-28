// GLSL sources for render.cpp.
#pragma once
static const char *GLSL_COMMON = R"(#version 330 compatibility
uniform mat4 uInvView, uShadow; uniform vec3 uEye, uSunDir, uSun, uAmb, uSky, uHorizon; uniform vec2 uScreen, uFogR;
uniform float uTime, uNight, uRain; uniform int uPass;
uniform sampler2DArray uAlb, uNrm; uniform sampler2DShadow uShad; uniform sampler2D uRefl;
uniform vec4 uL[16]; uniform vec3 uLC[16]; uniform int uLN; uniform float uOpen;
const float PI = 3.14159265;
float h1(vec2 p) { vec3 q = fract(vec3(p.xyx) * .1031); q += dot(q, q.yzx + 33.33); return fract((q.x + q.y) * q.z); }
float vn(vec2 p) { vec2 i = floor(p), f = fract(p); f = f * f * (3. - 2. * f); return mix(mix(h1(i), h1(i + vec2(1, 0)), f.x), mix(h1(i + vec2(0, 1)), h1(i + vec2(1, 1)), f.x), f.y); }
vec3 skyCol(vec3 d) { float t = max(d.y, 0.); vec3 c = mix(uHorizon, uSky, smoothstep(0., .55, t)); float s = max(dot(d, uSunDir), 0.); return c + uSun * (.10 * pow(s, 6.) + .25 * pow(s, 60.)) * (1. - uRain); }
float shadowAt(vec3 p) { vec4 s = uShadow * vec4(p, 1); vec3 c = s.xyz * .5 + .5; if (any(lessThan(c, vec3(0))) || any(greaterThan(c, vec3(1)))) return 1.; return texture(uShad, c); }
float shadowSoft(vec3 p, vec3 n) { float s = 0.; p += n * .07; if (uPass == 1) return shadowAt(p); for (int i = 0; i < 4; i++) { vec2 o = vec2(i & 1, i >> 1) - .5; s += shadowAt(p + (cross(uSunDir, vec3(0, 1, .01)) * o.x + vec3(0, 1, 0) * o.y) * .16); } return s * .25; }
vec3 fresnel(vec3 f0, float c) { return f0 + (1. - f0) * pow(1. - c, 5.); }
vec3 brdf(vec3 alb, vec3 f0, float r, vec3 N, vec3 V, vec3 l, float metal) {
    vec3 H = normalize(V + l); float nl = max(dot(N, l), 0.), nv = max(dot(N, V), .05), nh = max(dot(N, H), 0.), a = r * r, a2 = a * a, k = (r + 1.) * (r + 1.) / 8.;
    float D = a2 / (PI * pow(nh * nh * (a2 - 1.) + 1., 2.)), Gg = 1. / ((nl * (1. - k) + k) * (nv * (1. - k) + k)) * .25; vec3 F = fresnel(f0, max(dot(H, V), 0.));
    return ((1. - F) * (1. - metal) * alb / PI + min(D * Gg, 40.) * F) * nl; }
vec3 envCol(vec3 d) { vec3 g = (uSun * .30 + uSky * .45 + uHorizon * .15) * vec3(.24, .22, .20); vec3 town = mix(uHorizon, uSky, .4) * vec3(.46, .43, .40) + g * .4; vec3 c = mix(g, town, smoothstep(-.18, .02, d.y)); return mix(c, skyCol(d), smoothstep(.10, .34, d.y)); }  // sky, a row of buildings and the road
vec3 fogged(vec3 c, vec3 p) { float d = length(p - uEye); float f = smoothstep(uFogR.x, uFogR.y, d); return mix(c, skyCol(normalize(vec3(p.x - uEye.x, max(p.y - uEye.y, 0.) * .4, p.z - uEye.z))), f); }
vec3 shade(vec3 alb, vec3 N, vec3 p, float rough, float metal, float ao, vec3 emis, bool ground) {
    ao *= uOpen; vec3 V = normalize(uEye - p), f0 = mix(vec3(.04), alb, metal); float nd = dot(N, V); if (nd < .05) N = normalize(N + V * (.05 - nd)); float nv = max(dot(N, V), .05);
    vec3 c = dot(N, uSunDir) > 0. ? brdf(alb, f0, rough, N, V, uSunDir, metal) * uSun * PI * shadowSoft(p, N) : vec3(0);
    vec3 amb = mix(uAmb * vec3(.62, .58, .55), uAmb, N.y * .5 + .5); c += amb * alb * (1. - metal) * ao;
    vec3 F = fresnel(f0, nv) * (1. - rough * .75); c += (ground ? skyCol(reflect(-V, N)) : envCol(reflect(-V, N))) * F * ao;
    if (!ground) for (int i = 0; i < uLN; i++) { vec3 d = uL[i].xyz - p; float q = dot(d, d), R = uL[i].w; if (q > R * R) continue; float w = 1. - q / (R * R); c += min(brdf(alb, f0, max(rough, .2), N, V, d / sqrt(q + .001), metal) * uLC[i] * uOpen * w * w * PI * 6. / (q + 4.), vec3(2.5)); }
    c += emis; return any(isnan(c)) || any(isinf(c)) ? vec3(0) : min(c, vec3(24)); }
// world or object position -> texture layer, with a bumped normal
void layer(int L, float scale, vec3 p, inout vec3 N, float bump, out vec3 alb, out float rough, out float ao, out float hgt) {
    vec3 a = abs(N), T, B; vec2 uv; if (a.y > a.x && a.y > a.z) { uv = p.xz; T = vec3(1, 0, 0); B = vec3(0, 0, 1); } else if (a.x > a.z) { uv = p.zy; T = vec3(0, 0, 1); B = vec3(0, 1, 0); } else { uv = p.xy; T = vec3(1, 0, 0); B = vec3(0, 1, 0); }
    uv /= scale; vec4 t = texture(uAlb, vec3(uv, L)), n = texture(uNrm, vec3(uv, L)); alb = t.rgb; hgt = t.a; rough = n.b; ao = n.a; N = normalize(N + (T * (n.r * 2. - 1.) + B * (n.g * 2. - 1.)) * bump); }
)";

static const char *VS_LIST = R"(
out vec3 vP, vO, vN, vON; out vec4 vC; out float vM; out vec2 vT; invariant gl_Position;
void main() { vec4 v = gl_ModelViewMatrix * gl_Vertex; vP = (uInvView * v).xyz; vN = mat3(uInvView) * (gl_NormalMatrix * gl_Normal); vO = gl_Vertex.xyz; vON = gl_Normal; vC = gl_Color; vM = gl_MultiTexCoord0.x; vT = gl_MultiTexCoord0.xy; gl_Position = gl_ProjectionMatrix * v; }
)";
static const char *FS_DEPTH = "#version 330 compatibility\nvoid main() {}\n";

static const char *FS_LIT = R"(
in vec3 vP, vO, vN, vON; in vec4 vC; in float vM; in vec2 vT; uniform sampler2D uTex; uniform int uLocal; layout(location = 0) out vec4 o;
void main() {
    int m = int(vM + .5); vec3 N = normalize(vN), p = vP, a = pow(vC.rgb, vec3(2.2)), t; float r = .75, ao = 1., h, metal = 0., al = vC.a; vec3 em = vec3(0); bool ground = false; float mir = 0.;
    vec3 tp = uLocal == 1 ? vO : p; vec3 tn = uLocal == 1 ? normalize(vON) : N, b = tn; float rr;
    if (m == 1) { layer(3, 5., tp, b, .35, t, r, ao, h); a *= t * 2.2; float pud = smoothstep(.40, .62, vn(p.xz * .11) * .6 + vn(p.xz * .37) * .4); mir = mix(.42, .92, max(pud, uRain)); r = mix(r, .12, mir); N = normalize(mix(b, N, .5 + .5 * mir)); ground = true; }
    else if (m == 2) { layer(4, 3., tp, b, .6, t, r, ao, h); a *= t * 1.5; N = b; ground = true; mir = .10 + .4 * uRain; }
    else if (m == 3) { layer(5, 5., tp, b, .28, t, r, ao, h); a *= t * mix(.75, 1.2, vn(p.xz * .05)); N = b; ground = true; }
    else if (m == 4) { layer(6, 6., tp, b, .6, t, r, ao, h); a *= t; N = b; ground = true; }
    else if (m == 5) { layer(1, 4., tp, b, .6, t, r, ao, h); a *= t * 1.3; N = b; ground = tn.y > .9; mir = ground ? .12 + .3 * uRain : 0.; }
    else if (m == 6) { layer(3, 5., tp, b, .3, t, rr, ao, h); a *= mix(.45, 1., smoothstep(.18, .5, h + vn(p.xz * 1.3) * .35)); r = .45; mir = .30; ground = true; }
    else if (m == 7) { layer(8, 2.4, tp, b, .10, t, rr, ao, h); float scr = 1. - t.r, rust = t.g; a = mix(a, vec3(.42, .42, .43), scr * .8); a = mix(a, vec3(.16, .055, .02), rust); r = mix(.26, .85, max(rust, scr * .5)); metal = mix(.25, 0., rust); }
    else if (m == 8) { r = .06; metal = 0.; a *= .5; }
    else if (m == 9) { layer(2, 2.4, tp, b, .9, t, r, ao, h); float ru = t.g < .5 * t.r ? 1. : 0.; a = mix(a * 1.15 * t.r / max(t.r, .3), t, smoothstep(.10, .30, t.r - t.g)); metal = .2; if (uLocal == 0) N = b; }
    else if (m == 10) { r = .8; a *= .85 + .4 * vn(vO.xz * 3. + vO.y * 2.); float back = pow(max(dot(normalize(p - uEye), uSunDir), 0.), 3.); em = a * uSun * back * .35 * shadowAt(p + N * .5); }
    else if (m == 11) r = .85;
    else if (m == 12) { layer(0, 2.2, tp, b, 1., t, r, ao, h); a *= t * 1.6; N = b; }
    else if (m == 13) { layer(7, 5., tp, b, .5, t, r, ao, h); a *= t * 1.25; N = b; }
#ifndef GROUND  // without a discard the card can skip hidden layers before it shades them
    else if (m == 30) { vec4 x = texture(uTex, vec2((vM - 30.) / .45, vT.y)); if (x.a < .45) discard; a *= pow(x.rgb, vec3(2.2)); r = mix(vC.a, .9, smoothstep(.25, .6, dot(x.rgb, vec3(.333)))); al = 1.; }
#endif
    else if (m == 14) { em = a * (1. + 7. * uNight); }
    else if (m == 15) { r = .22; metal = .9; }
    else if (m == 19) { float dust = (1. - smoothstep(.20, .62, tp.y)) * (.35 + .5 * vn(tp.xz * 3. + tp.y * 5.)); a = mix(a, vec3(.26, .22, .17), dust * .22); r = mix(.15, .6, dust * .4); metal = .45; }
    else if (m == 17) { layer(3, 5., tp, b, .25, t, r, ao, h); float d1 = vn(p.xz * .07), d2 = vn(p.xz * .6); a *= mix(t, vec3(.10), .45) * mix(1.5, 2.2, d1); a = mix(a, vec3(.20, .17, .135), smoothstep(.35, .9, d2 * .5 + d1 * .5) * .45); float pud = smoothstep(.52, .70, vn(p.xz * .09) * .6 + vn(p.xz * .33) * .4); mir = mix(.05, .85, max(pud, uRain)); r = mix(max(r, .82), .12, max(pud, uRain)); N = normalize(mix(b, N, .4 + .6 * max(pud, uRain))); ground = true; }
    else if (m == 18) { layer(1, 6., tp, b, .5, t, r, ao, h); a *= t * mix(vec3(.84, .82, .78), vec3(1.16, 1.10, 1.01), vn(p.xz * .16) * .6 + vn(p.xz * 1.1) * .4); N = b; ground = true; mir = .25 * uRain; }
    else if (m == 16) { vec2 q = p.xz; float w1 = vn(q * .35 + uTime * .5), w2 = vn(q * 1.1 - uTime * .7); vec2 g = vec2(vn(q * .35 + vec2(.2, 0) + uTime * .5) - w1, vn(q * .35 + vec2(0, .2) + uTime * .5) - w1) + vec2(vn(q * 1.1 + vec2(.2, 0) - uTime * .7) - w2, vn(q * 1.1 + vec2(0, .2) - uTime * .7) - w2) * .6; float fd = 1. / (1. + length(p - uEye) * .006); N = normalize(vec3(-g.x * 1.6 * fd, 1, -g.y * 1.6 * fd)); r = .08; mir = .85; ground = true; }
    vec3 c = shade(a, N, p, r, metal, ao, em, ground);
    if (mir > 0. && uPass == 0) { vec3 V = normalize(uEye - p); float f = mix(m == 16 ? .05 : .28, 1., pow(1. - max(dot(vec3(0, 1, 0), V), 0.), 3.)); vec2 uv = gl_FragCoord.xy / uScreen + (N.xz) * vec2(.05, .09) * (m == 16 ? 1.6 : .35); uv.y += (uRain > 0. ? (vn(p.xz * 9. + uTime * 6.) - .5) * .012 * uRain : 0.); vec3 rc = p.y > .4 || (p.y < -.4 && m != 16) ? skyCol(reflect(-V, N)) : textureLod(uRefl, uv, (1. - mir) * 3.5).rgb; c = mix(c, rc, clamp(f * mir, 0., 1.)); }
    o = vec4(fogged(c, p), al);
})";

static const char *VS_INST = R"(
layout(location = 0) in vec3 iV; layout(location = 1) in vec3 iN; layout(location = 2) in vec4 iA; layout(location = 3) in vec4 iB; layout(location = 4) in vec4 iC;
uniform mat4 uVP; out vec3 vP, vN, vL; flat out vec3 vCol, vSize; flat out float vM, vSeed; out vec2 vUV; flat out vec3 vTan; invariant gl_Position;
void main() { vec3 q = iV * iB.xyz; float c = cos(iA.w), s = sin(iA.w); vP = vec3(q.x * c + q.z * s, q.y, q.z * c - q.x * s) + iA.xyz; vN = vec3(iN.x * c + iN.z * s, iN.y, iN.z * c - iN.x * s);
    bool xf = abs(iN.x) > .5; vec3 t = xf ? vec3(0, 0, -iN.x) : vec3(iN.z, 0, 0); vTan = vec3(t.x * c + t.z * s, 0, t.z * c - t.x * s); float w = xf ? iB.z : iB.x; vUV = vec2(dot(q, t) + w * .5, q.y); vSize = vec3(w, iB.y, iB.w); vL = q;
    vCol = iC.rgb; vM = iB.w; vSeed = iC.w; gl_Position = uVP * vec4(vP, 1); }
)";

static const char *FS_INST = R"(
in vec3 vP, vN, vL; flat in vec3 vCol, vSize; flat in float vM, vSeed; in vec2 vUV; flat in vec3 vTan; layout(location = 0) out vec4 o;
float band(float x, float a, float b, float w) { return smoothstep(a - w, a + w, x) * (1. - smoothstep(b - w, b + w, x)); }
void main() {
    int m = int(vM + .5); vec3 N = normalize(vN), p = vP, a = pow(vCol, vec3(2.2)), t, b = N, em = vec3(0); float r = .7, ao = 1., h, metal = 0.;
    if (distance(p, uEye) > uFogR.y) { o = vec4(fogged(vec3(0), p), 1); return; }
    if (N.y > .5 && m >= 100) { layer(1, 5., p, b, .7, t, r, ao, h); a = t * .55; N = b; }
    else if (m >= 100) {
        int st = m - 100; bool shop = st == 5; float cw = shop ? 4.4 : 3.2, fh = shop ? vSize.y : 3.4; vec2 cells = max(vec2(1), floor(vSize.xy / vec2(cw, fh) + .5)), q = vUV / vSize.xy * cells, id = floor(q), f = fract(q), fw = fwidth(q) * .75 + .0015, cs = vSize.xy / cells;
        float rnd = h1(id + vSeed * 13.7), win = 0.; vec4 rc = st == 0 ? vec4(.05, .95, .10, .97) : st == 1 ? vec4(.22, .78, .24, .80) : st == 2 ? vec4(.28, .72, .22, .82) : st == 3 ? vec4(.02, .98, .34, .84) : vec4(.05, .95, .12, .68);
        if (st != 4) win = band(f.x, rc.x, rc.y, fw.x) * band(f.y, rc.z, rc.w, fw.y);
        vec3 wt = st == 0 ? vec3(.55, .60, .64) : vec3(1); vec3 n0 = N;
        // wall material
        if (st == 2) { layer(0, 2.2, vec3(vUV, vUV.x).xyx, b, 0., t, r, ao, h); vec4 tx = texture(uAlb, vec3(vUV / 2.2, 0)), nx = texture(uNrm, vec3(vUV / 2.2, 0)); t = tx.rgb; r = nx.b; ao = nx.a; N = normalize(n0 + (vTan * (nx.r * 2. - 1.) + vec3(0, 1, 0) * (nx.g * 2. - 1.)) * 1.1); a *= t * 1.7; }
        else { float L = st == 4 ? 2. : st == 1 ? 7. : 1., sc = st == 4 ? 3.2 : 5.; vec4 tx = texture(uAlb, vec3(vUV / sc + vSeed, L)), nx = texture(uNrm, vec3(vUV / sc + vSeed, L)); t = st == 1 ? mix(vec3(.62), tx.rgb, .45) : tx.rgb; r = nx.b; ao = nx.a; N = normalize(n0 + (vTan * (nx.r * 2. - 1.) + vec3(0, 1, 0) * (nx.g * 2. - 1.)) * (st == 4 ? 1. : .5)); if (st == 4) { float ru = smoothstep(.08, .26, t.r - t.g); a = mix(a * .8 * dot(t, vec3(.33)) * 2., t, ru); metal = mix(.35, 0., ru); } else a *= t * 1.35 * wt; }
        // rain streaks under each window and grime near the street
        float str = vn(vec2(vUV.x * 3.1, vUV.y * .22) + vSeed) * smoothstep(rc.z, 0., f.y) * step(.5, float(st != 4)); a *= mix(vec3(1), vec3(.55, .50, .45), clamp(str * .9 + (1. - smoothstep(0., 2.5, p.y)) * .45 * vn(vUV * 1.7), 0., .8));
        if (shop && vUV.y / vSize.y > .72) { a = pow(vCol, vec3(2.2)) * .9; r = .5; N = n0; em += a * uNight * .35; }
        if (win > .001) {
            // interior mapping: every window looks into its own little room
            vec3 V = normalize(p - uEye); vec3 d = vec3(dot(V, vTan), V.y, -dot(V, n0)); d.z = max(d.z, .05); vec3 rs = vec3(cs, shop ? 6. : 4.2), o3 = vec3(f * cs, 0); vec3 inv = 1. / d, tt = max((vec3(0) - o3) * inv, (rs - o3) * inv); float tm = min(tt.x, min(tt.y, tt.z)); vec3 hp = o3 + d * tm; vec3 u3 = hp / rs;
            bool on = shop ? rnd < .93 : rnd < .46; vec3 warm = h1(id + 3.1 + vSeed) < .72 ? vec3(1, .66, .32) : vec3(.62, .82, 1); vec3 wall = mix(vec3(.62, .55, .46), vec3(.45, .52, .56), h1(id + 9.)); vec3 ic = tm == tt.y ? (d.y > 0. ? vec3(.8) : vec3(.30, .20, .13)) : wall;
            if (tm == tt.z) { float sh = shop ? step(.5, fract(u3.y * 5.)) * step(.12, fract(u3.x * 6.)) : 0.; ic = mix(ic, .5 + .5 * cos(vec3(0, 2, 4) + floor(u3.x * 6.) * 2.1 + floor(u3.y * 5.) * 1.3 + rnd * 6.), sh * .7); if (!shop && u3.y < .42 && abs(u3.x - .5) < .3) ic *= .35; }
            ic *= .35 + .65 * exp(-length(u3 - vec3(.5, .95, .4)) * 1.4); float cur = shop ? 0. : step(f.x, rc.x + (rc.y - rc.x) * .32 * h1(id + 5.)) + step(rc.y - (rc.y - rc.x) * .32 * h1(id + 6.), f.x); ic = mix(ic, mix(vec3(.75, .68, .55), vec3(.45, .22, .2), h1(id + 8.)) * .7, clamp(cur, 0., 1.));
            float nite = smoothstep(.12, .75, uNight); vec3 inside = ic * (uAmb * .35 + (on ? warm * nite * (shop ? 1.5 : 2.1) : vec3(0)));
            vec3 gn = normalize(n0 + (vTan * (vn(vUV * .45 + rnd * 9.) - .5) + vec3(0, 1, 0) * (vn(vUV * .4 + rnd * 5.) - .5)) * .035); vec3 rv = reflect(V, gn); float F = mix(st == 0 ? .30 : .08, 1., pow(1. - max(dot(-V, gn), 0.), 4.)); vec3 gl = inside * (st == 0 ? vec3(.62, .82, .88) : vec3(.9)) * (1. - F) + skyCol(rv) * F * mix(vec3(1), pow(vCol, vec3(2.2)), st == 0 ? .5 : 0.) + brdf(vec3(0), vec3(.04), .12, gn, -V, uSunDir, 0.) * uSun * 2. * shadowAt(p + n0 * .2);
            float mull = st == 2 ? band(f.x, .485, .515, fw.x) + band(f.y, .5, .53, fw.y) : st == 3 ? band(fract(f.x * 2.), .0, .04, fw.x * 2.) : st == 0 ? band(f.x, .49, .51, fw.x) : shop ? band(fract(f.x * 2.), .0, .03, fw.x * 2.) : band(f.x, .49, .51, fw.x); gl = mix(gl, vec3(.05) * uAmb + .01, clamp(mull, 0., 1.));
            float edge = 1. - .6 * (1. - smoothstep(0., .07, rc.w - f.y)); vec3 wc = win > .999 ? vec3(0) : shade(a, N, p, r, metal, ao, em, false); o = vec4(fogged(mix(wc, gl * edge, win), p), 1); return;
        }
    }
    else if (m == 9) { vec3 q = N.y > .5 ? p : vec3(vUV, vUV.x); vec4 tx = texture(uAlb, vec3((N.y > .5 ? p.xz : vUV) / 2.4 + vSeed, 2)), nx = texture(uNrm, vec3((N.y > .5 ? p.xz : vUV) / 2.4 + vSeed, 2)); float ru = smoothstep(.08, .26, tx.r - tx.g); a = mix(a * dot(tx.rgb, vec3(.33)) * 1.9, tx.rgb, ru); r = nx.b; ao = nx.a; metal = mix(.4, 0., ru); N = normalize(N + (vTan * (nx.r * 2. - 1.)) * .8); }
    else if (m == 15) { r = .3; metal = .8; }
    else if (m == 14) em = a * (1. + 6. * uNight);
    else if (m == 8) { r = .08; }
    else { float L = m == 12 ? 0. : m == 13 ? 7. : 1.; vec2 uv = (N.y > .5 ? p.xz : vUV) / 4. + vSeed; vec4 tx = texture(uAlb, vec3(uv, L)), nx = texture(uNrm, vec3(uv, L)); a *= tx.rgb * 1.4; r = nx.b; }
    o = vec4(fogged(shade(a, N, p, r, metal, ao, em, false), p), 1);
})";

static const char *FS_FX = R"(
in vec3 vP, vO, vN, vON; in vec4 vC; in float vM; in vec2 vT; uniform sampler2D uTex; uniform float uGain; uniform int uFogOn; layout(location = 0) out vec4 o;
void main() { vec4 t = texture(uTex, vT); vec3 c = pow(max(vC.rgb, 0.), vec3(2.2)) * t.rgb * uGain; float a = vC.a * t.a; if (uFogOn == 1) a *= 1. - smoothstep(uFogR.x, uFogR.y, length(vP - uEye)); o = vec4(c, a); }
)";

static const char *VS_FULL = "#version 330 compatibility\nout vec2 uv; void main() { uv = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2); gl_Position = vec4(uv * 2. - 1., 0, 1); }\n";
static const char *FS_VOL = R"(
in vec2 uv; uniform sampler2D uDepth; uniform mat4 uInvVP; layout(location = 0) out vec4 o;
void main() {
    float z = texture(uDepth, uv).r; vec4 w = uInvVP * vec4(vec3(uv, z) * 2. - 1., 1); vec3 e = w.xyz / w.w - uEye; float D = length(e); vec3 d = e / D; D = min(D, 190.);
    float j = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(.06711056, .00583715)))), S = D / 16., acc = 0.;
    for (int i = 0; i < 16; i++) { vec3 p = uEye + d * (float(i) + j) * S; float den = exp(-max(p.y, 0.) * .022) * (.7 + .6 * vn(p.xz * .06 + uTime * .12)); acc += shadowAt(p) * den * S; }
    float c = dot(d, uSunDir), g = .72, ph = (1. - g * g) / pow(1. + g * g - 2. * g * c, 1.5) * .08 + .035; float low = 1. - smoothstep(.1, .8, uSunDir.y); vec3 sum = uSun * ph * acc * mix(.0035, .012, low) * (1. + uRain);
    // lamps and headlights: exact integral of an inverse-square light along the ray
    for (int i = 0; i < uLN; i++) { vec3 q = uEye - uL[i].xyz; float b = dot(d, q), cc = dot(q, q), s = 1. / sqrt(max(cc - b * b, .02)); float l = s * (atan((D + b) * s) - atan(b * s)); sum += uLC[i] * min(l, 6.) * .013 * (1. + uRain * .5) * uNight; }
    o = vec4(sum, 1);
})";
static const char *FS_VOLBLUR = R"(#version 330 compatibility
in vec2 uv; uniform sampler2D uTex; uniform vec2 uPx; layout(location = 0) out vec4 o;
void main() { vec3 v = vec3(0); for (int x = -1; x <= 2; x++) for (int y = -1; y <= 2; y++) v += texture(uTex, uv + (vec2(x, y) - .5) * uPx * 2.).rgb; o = vec4(v / (16. * .16), 1); }
)";  // the grade adds the glow at .16
static const char *FS_DOWN = R"(#version 330 compatibility
in vec2 uv; uniform sampler2D uTex; uniform vec2 uPx; uniform float uCut; layout(location = 0) out vec4 o;
void main() { vec3 c = vec3(0); for (int x = -1; x <= 1; x += 2) for (int y = -1; y <= 1; y += 2) { vec3 s = min(texture(uTex, uv + vec2(x, y) * uPx).rgb, vec3(24)); if (uCut > 0.) { float l = max(s.r, max(s.g, s.b)); s *= smoothstep(uCut, uCut * 2.2, l); } c += s; } o = vec4(c * .25, 1); }
)";
static const char *FS_UP = R"(#version 330 compatibility
in vec2 uv; uniform sampler2D uTex; uniform vec2 uPx; layout(location = 0) out vec4 o;
void main() { vec3 c = texture(uTex, uv).rgb * 4.; c += (texture(uTex, uv + vec2(uPx.x, 0)).rgb + texture(uTex, uv - vec2(uPx.x, 0)).rgb + texture(uTex, uv + vec2(0, uPx.y)).rgb + texture(uTex, uv - vec2(0, uPx.y)).rgb) * 2.; c += texture(uTex, uv + uPx).rgb + texture(uTex, uv - uPx).rgb + texture(uTex, uv + uPx * vec2(1, -1)).rgb + texture(uTex, uv + uPx * vec2(-1, 1)).rgb; o = vec4(c / 16., 1); }
)";
static const char *FS_GRADE = R"(#version 330 compatibility
in vec2 uv; uniform sampler2D uTex, uBloom; uniform vec3 uGrade; layout(location = 0) out vec4 o;
vec3 film(vec3 x) { return clamp(x * (2.51 * x + .03) / (x * (2.43 * x + .59) + .14), 0., 1.); }
void main() {
    vec3 c = min(texture(uTex, uv).rgb, vec3(40));
    c += texture(uBloom, uv).rgb * .16; float night = uGrade.x, dusk = uGrade.y, rain = uGrade.z; c = film(c * mix(.82, 1.25, night)); c = pow(c, vec3(1. / 2.2));
    float l = dot(c, vec3(.2126, .7152, .0722)); vec3 sh = mix(vec3(.96, 1.0, 1.06), mix(vec3(.90, .92, 1.16), vec3(.92, 1.0, 1.08), night), max(night, dusk)), hi = mix(vec3(1.04, 1.01, .95), mix(vec3(1.12, 1.0, .86), vec3(1.07, 1.0, .92), night), max(night, dusk));
    c *= mix(sh, hi, smoothstep(.12, .72, l)); c = mix(vec3(dot(c, vec3(.2126, .7152, .0722))), c, mix(1.16, .82, rain)); c = mix(c, c * c * (3. - 2. * c), .32);
    vec2 q = uv - .5; c *= 1. - dot(q, q) * .55; o = vec4(clamp(c, 0., 1.), dot(c, vec3(.299, .587, .114)));
})";
// Every frame looks through a slightly shifted pixel grid. This puts the last frames together into one picture at the
// full size of the window, so bars and edges thinner than a pixel come out whole.
static const char *FS_JOIN = R"(#version 330 compatibility
in vec2 uv; uniform sampler2D uTex, uDepth, uOld; uniform vec2 uSize, uOldSize, uShift; uniform float uKeep; uniform mat4 uBack, uToBox[8], uBoxBack[8]; uniform vec3 uBox[8]; uniform int uBoxes;
layout(location = 0) out vec4 o;
vec3 old(vec2 p) { vec2 s = p * uOldSize, c = floor(s - .5) + .5, f = s - c, w0 = f * (-.5 + f * (1. - .5 * f)), w1 = 1. + f * f * (-2.5 + 1.5 * f), w2 = f * (.5 + f * (2. - 1.5 * f)), w3 = f * f * (-.5 + .5 * f), w = w1 + w2;
    vec2 a = (c - 1.) / uOldSize, b = (c + w2 / w) / uOldSize, d = (c + 2.) / uOldSize; vec4 r = vec4(texture(uOld, b).rgb, 1) * w.x * w.y;
    r += vec4(texture(uOld, vec2(b.x, a.y)).rgb, 1) * w.x * w0.y + vec4(texture(uOld, vec2(a.x, b.y)).rgb, 1) * w0.x * w.y + vec4(texture(uOld, vec2(d.x, b.y)).rgb, 1) * w3.x * w.y + vec4(texture(uOld, vec2(b.x, d.y)).rgb, 1) * w.x * w3.y; return max(r.rgb / r.a, 0.); }
void main() {
    vec2 s = (uv + uShift) * uSize; ivec2 c = ivec2(floor(s)), top = ivec2(uSize) - 1; vec3 sum = vec3(0), m1 = vec3(0), m2 = vec3(0); float ws = 0., best = 0., z = 1.;
    for (int y = -1; y <= 1; y++) for (int x = -1; x <= 1; x++) { ivec2 q = clamp(c + ivec2(x, y), ivec2(0), top); vec3 k = texelFetch(uTex, q, 0).rgb; vec2 d = vec2(c + ivec2(x, y)) + .5 - s; float w = exp(-2.6 * dot(d, d)); sum += k * w; ws += w; best = max(best, w); m1 += k; m2 += k * k; if (x * y == 0) z = min(z, texelFetch(uDepth, q, 0).r); }
    vec3 now = sum / ws; m1 /= 9.; vec3 dev = sqrt(max(m2 / 9. - m1 * m1, 0.)) * 1.35 + .004;
    vec4 at = vec4(vec3(uv, z) * 2. - 1., 1), was = uBack * at;
    for (int i = 0; i < uBoxes; i++) { vec4 l = uToBox[i] * at; vec3 b = l.xyz / l.w; if (abs(b.x) < uBox[i].x && b.y > .03 && b.y < uBox[i].y && abs(b.z) < uBox[i].z) { was = uBoxBack[i] * at; break; } }
    vec2 p = was.xy / was.w * .5 + .5; vec3 h = now; float a = 1.;
    if (uKeep > 0. && was.w > 0. && p.x > 0. && p.y > 0. && p.x < 1. && p.y < 1.) { h = old(p); vec3 t = (h - m1) / dev; float far = max(abs(t.x), max(abs(t.y), abs(t.z))); if (far > 1.) h = m1 + (h - m1) / far; a = mix(.03, .13, best); }
    o = vec4(mix(h, now, a), 1);
})";
static const char *FS_SHOW = R"(#version 330 compatibility
in vec2 uv; uniform sampler2D uTex; uniform vec2 uPx; uniform float uTime; layout(location = 0) out vec4 o;
void main() { vec3 c = texture(uTex, uv).rgb, a = texture(uTex, uv + vec2(uPx.x, 0)).rgb, b = texture(uTex, uv - vec2(uPx.x, 0)).rgb, d = texture(uTex, uv + vec2(0, uPx.y)).rgb, e = texture(uTex, uv - vec2(0, uPx.y)).rgb;
    vec3 lo = min(c, min(min(a, b), min(d, e))), hi = max(c, max(max(a, b), max(d, e))); c = clamp(c + (c * 4. - a - b - d - e) * .16, lo, hi); o = vec4(c + (fract(sin(dot(uv * 900. + uTime, vec2(12.9898, 78.233))) * 43758.5453) - .5) * .012, 1); }
)";
