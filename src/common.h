// Shared includes, maths and random helpers.
#pragma once
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#undef near
#undef far
#endif
#ifdef __APPLE__
#define GL_SILENCE_DEPRECATION
#include <GLUT/glut.h>
#else
#include <GL/glut.h>
#endif
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif
#ifndef GL_MULTISAMPLE
#define GL_MULTISAMPLE 0x809D
#endif

const float PI = 3.14159265f;

struct V3 {
    float x = 0, y = 0, z = 0;
    V3() {}
    V3(float a, float b, float c) : x(a), y(b), z(c) {}
    V3 operator+(const V3 &o) const { return V3(x + o.x, y + o.y, z + o.z); }
    V3 operator-(const V3 &o) const { return V3(x - o.x, y - o.y, z - o.z); }
    V3 operator*(float s) const { return V3(x * s, y * s, z * s); }
};
inline float dot(V3 a, V3 b) {
    return a.x * b.x + a.y * b.y + a.z * b.z;
}
inline V3 cross(V3 a, V3 b) {
    return V3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline float len(V3 a) {
    return std::sqrt(dot(a, a));
}
inline V3 norm(V3 a) {
    float l = len(a);
    return l > 1e-6f ? a * (1 / l) : V3(0, 1, 0);
}
inline V3 mix(V3 a, V3 b, float t) {
    return a + (b - a) * t;
}
inline float mix(float a, float b, float t) {
    return a + (b - a) * t;
}
inline float clampf(float v, float a, float b) {
    return v < a ? a : v > b ? b : v;
}
inline float smooth(float a, float b, float v) {
    float t = clampf((v - a) / (b - a), 0, 1);
    return t * t * (3 - 2 * t);
}
inline float dist2d(float ax, float az, float bx, float bz) {
    return std::sqrt((ax - bx) * (ax - bx) + (az - bz) * (az - bz));
}
inline float wrapPi(float a) {
    while (a > PI) a -= 2 * PI;
    while (a < -PI) a += 2 * PI;
    return a;
}
inline float deg(float r) {
    return r * 180 / PI;
}

// Small deterministic generator: the city is identical on every computer.
struct Rng {
    unsigned s;
    explicit Rng(unsigned seed) : s(seed * 2654435761u + 12345u) {}
    unsigned next() {
        s ^= s << 13;
        s ^= s >> 17;
        s ^= s << 5;
        return s;
    }
    float f() { return (next() & 0xFFFFFF) / 16777216.0f; }
    float range(float a, float b) { return a + (b - a) * f(); }
    int i(int n) { return (int)(f() * n); }
};
extern Rng rng;  // gameplay randomness

// Heading convention: yaw 0 looks along +z, and yaw grows towards +x (a left turn).
inline V3 fwdOf(float yaw) {
    return V3(std::sin(yaw), 0, std::cos(yaw));
}
inline V3 rightOf(float yaw) {
    return V3(-std::cos(yaw), 0, std::sin(yaw));
}
