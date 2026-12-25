// SPLINTER — small DSP building blocks (no allocations in process paths)
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>
#include <algorithm>

namespace sl {

constexpr float kPi = 3.14159265358979f;
constexpr float kTwoPi = 6.28318530717959f;

struct Rng {
    uint32_t s = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 1) : s(seed ? seed : 1) {}
    inline uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    inline float uni() { return (next() >> 8) * (1.0f / 16777216.0f); }   // [0,1)
    inline float bi() { return uni() * 2.f - 1.f; }                       // [-1,1)
};

// Topology-preserving state variable filter (Zavalishin)
struct SVF {
    float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, ic1 = 0, ic2 = 0;
    float lp = 0, bp = 0, hp = 0;
    void set(float fc, float q, float sr) {
        fc = std::clamp(fc, 10.f, sr * 0.45f);
        g = std::tan(kPi * fc / sr);
        k = 1.f / std::max(q, 0.05f);
        a1 = 1.f / (1.f + g * (g + k)); a2 = g * a1; a3 = g * a2;
    }
    inline void tick(float x) {
        float v3 = x - ic2;
        float v1 = a1 * ic1 + a2 * v3;
        float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2 * v1 - ic1; ic2 = 2 * v2 - ic2;
        lp = v2; bp = v1; hp = x - k * v1 - v2;
    }
    void reset() { ic1 = ic2 = lp = bp = hp = 0; }
};

struct OnePole {
    float a = 0, z = 0;
    void setHz(float hz, float sr) { a = std::exp(-kTwoPi * std::clamp(hz, 1.f, sr * 0.49f) / sr); }
    inline float lp(float x) { z = x + a * (z - x); return z; }
};

inline float polyblep(float t, float dt) {
    if (t < dt) { t /= dt; return t + t - t * t - 1.f; }
    if (t > 1.f - dt) { t = (t - 1.f) / dt; return t * t + t + t + 1.f; }
    return 0.f;
}
inline float sawBL(float ph, float dt) { return (2.f * ph - 1.f) - polyblep(ph, dt); }

inline float fastTanh(float x) {
    x = std::clamp(x, -3.f, 3.f);
    float x2 = x * x;
    return x * (27.f + x2) / (27.f + 9.f * x2);
}

inline float mtof(float m) { return 440.f * std::exp2((m - 69.f) / 12.f); }
inline float t60coef(float seconds, float sr) { return std::exp(-6.9078f / (std::max(seconds, 0.001f) * sr)); }

// Simple delay line with fractional read
struct DelayLine {
    std::vector<float> buf; int w = 0, mask = 0;
    void init(int minSize) { int n = 1; while (n < minSize) n <<= 1; buf.assign(n, 0.f); mask = n - 1; w = 0; }
    inline void push(float x) { buf[w] = x; w = (w + 1) & mask; }
    inline float read(float d) const {     // d samples behind most recent write
        float rp = float(w) - 1.f - d;
        while (rp < 0) rp += float(mask + 1);
        int i = int(rp); float f = rp - i;
        float a = buf[i & mask], b = buf[(i + 1) & mask];
        return a + (b - a) * f;
    }
    void clear() { std::fill(buf.begin(), buf.end(), 0.f); }
};

struct Allpass {
    DelayLine d; float len = 100, g = 0.6f;
    inline float tick(float x) {
        float z = d.read(len);
        float y = -g * x + z;
        d.push(x + g * y);
        return y;
    }
};

// Octave-up pitch shifter (two crossfaded taps)
struct PitchShifter {
    DelayLine d; float ph = 0, win = 2048, ratio = 2.f;
    void init() { d.init(8192); }
    inline float tick(float x) {
        d.push(x);
        ph += (ratio - 1.f) / win; if (ph >= 1.f) ph -= 1.f;
        float p2 = ph + 0.5f; if (p2 >= 1.f) p2 -= 1.f;
        float d1 = (1.f - ph) * win + 2.f, d2 = (1.f - p2) * win + 2.f;
        float w1 = std::sin(kPi * ph), w2 = std::sin(kPi * p2);
        return d.read(d1) * w1 + d.read(d2) * w2;
    }
};

} // namespace sl
