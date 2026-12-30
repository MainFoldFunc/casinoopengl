// Small math / color / utility toolbox shared by the whole game.
#pragma once

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static constexpr int VW = 480;  // virtual resolution (pixel-art framebuffer)
static constexpr int VH = 270;

struct Color {
    uint8_t r = 255, g = 255, b = 255, a = 255;
    constexpr Color() = default;
    constexpr Color(uint8_t r_, uint8_t g_, uint8_t b_, uint8_t a_ = 255) : r(r_), g(g_), b(b_), a(a_) {}
};

constexpr Color hexc(uint32_t rgb, uint8_t a = 255) {
    return Color((uint8_t)((rgb >> 16) & 0xFF), (uint8_t)((rgb >> 8) & 0xFF), (uint8_t)(rgb & 0xFF), a);
}

inline Color withA(Color c, uint8_t a) { c.a = a; return c; }
inline Color fade(Color c, float f) {
    float v = c.a * f;
    if (v < 0) v = 0;
    if (v > 255) v = 255;
    c.a = (uint8_t)v;
    return c;
}
inline Color mixc(Color a, Color b, float t) {
    t = std::clamp(t, 0.0f, 1.0f);
    return Color((uint8_t)(a.r + (b.r - a.r) * t), (uint8_t)(a.g + (b.g - a.g) * t),
                 (uint8_t)(a.b + (b.b - a.b) * t), (uint8_t)(a.a + (b.a - a.a) * t));
}
inline Color mulc(Color c, float f) {
    auto k = [&](uint8_t v) { return (uint8_t)std::clamp((float)v * f, 0.0f, 255.0f); };
    return Color(k(c.r), k(c.g), k(c.b), c.a);
}

// Palette anchors (see tools/ art scripts for the full palette)
namespace pal {
constexpr Color ink = hexc(0x171224);
constexpr Color plum = hexc(0x140d20);
constexpr Color plum2 = hexc(0x1e1435);
constexpr Color plum3 = hexc(0x2a1f44);
constexpr Color plum4 = hexc(0x3b2a55);
constexpr Color gold = hexc(0xffd866);
constexpr Color gold2 = hexc(0xf2b632);
constexpr Color gold3 = hexc(0xc98a2e);
constexpr Color goldDark = hexc(0x6a3f1c);
constexpr Color pink = hexc(0xff4d8d);
constexpr Color pinkHi = hexc(0xff9ac2);
constexpr Color cyan = hexc(0x4de8ff);
constexpr Color cream = hexc(0xf6ead2);
constexpr Color lavender = hexc(0xa493bd);
constexpr Color lavenderDim = hexc(0x7a6a92);
constexpr Color mint = hexc(0x7ee2a8);
constexpr Color red = hexc(0xff5c6a);
constexpr Color green = hexc(0x5fe08c);
}  // namespace pal

inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float easeOutCubic(float t) { t = clampf(t, 0.0f, 1.0f); float u = 1 - t; return 1 - u * u * u; }
inline float easeInCubic(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * t; }
inline float easeInOutQuad(float t) {
    t = clampf(t, 0.0f, 1.0f);
    return t < 0.5f ? 2 * t * t : 1 - std::pow(-2 * t + 2, 2) * 0.5f;
}
inline float easeOutBack(float t) {
    t = clampf(t, 0.0f, 1.0f);
    const float c1 = 1.70158f, c3 = c1 + 1;
    float u = t - 1;
    return 1 + c3 * u * u * u + c1 * u * u;
}
inline float smooth01(float t) { t = clampf(t, 0.0f, 1.0f); return t * t * (3 - 2 * t); }
inline float pulse01(float t) { return 0.5f + 0.5f * std::sin(t); }

// Deterministic RNG (xorshift64*)
struct Rng {
    uint64_t s;
    explicit Rng(uint64_t seed = 0x9e3779b97f4a7c15ULL) : s(seed ? seed : 0x9e3779b97f4a7c15ULL) {}
    uint32_t next() {
        s ^= s << 13;
        s ^= s >> 7;
        s ^= s << 17;
        return (uint32_t)(s >> 32);
    }
    uint32_t range(uint32_t n) { return n ? next() % n : 0; }
    float unit() { return (next() >> 8) * (1.0f / 16777216.0f); }
    float range(float a, float b) { return a + (b - a) * unit(); }
    int irange(int a, int b) { return a + (int)(next() % (uint32_t)(b - a + 1)); }
    bool chance(float p) { return unit() < p; }
};

struct Rect {
    float x = 0, y = 0, w = 0, h = 0;
    bool contains(float px, float py) const { return px >= x && py >= y && px < x + w && py < y + h; }
    float cx() const { return x + w * 0.5f; }
    float cy() const { return y + h * 0.5f; }
};

// "$1,250" / "-$20"
inline std::string fmtMoney(long long v) {
    bool neg = v < 0;
    unsigned long long a = neg ? (unsigned long long)(-v) : (unsigned long long)v;
    std::string digits = std::to_string(a);
    std::string out;
    int n = (int)digits.size();
    for (int i = 0; i < n; ++i) {
        if (i > 0 && (n - i) % 3 == 0) out.push_back(',');
        out.push_back(digits[i]);
    }
    return (neg ? "-$" : "$") + out;
}

// "+$15" / "-$20"
inline std::string fmtSigned(long long v) {
    if (v > 0) return "+$" + fmtMoney(v).substr(1);
    if (v < 0) return "-$" + fmtMoney(-v).substr(1);
    return "$0";
}
