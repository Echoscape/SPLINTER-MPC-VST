// Vis.h - ECHOSCAPE visualizer core for MPC skins (shared by Meltdown, Rift, Warp Zone and Supernova).
//
// The MPC touch UI can't draw, so visualizers are "film strips": a stack of radio buttons bound to a
// display-only parameter, one button per value, each showing a complete pre-rendered frame. The
// plugin moves those parameters from the audio thread about 30 times a second through VisOut.
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>

namespace vis {

// a level in 0..steps-1 for an amplitude, floorDb..0 dB
inline int level (float a, float floorDb, int steps)
{
    const float db = 20.0f * std::log10 (std::max (1.0e-6f, a));
    return std::clamp ((int) std::floor ((db - floorDb) / -floorDb * (float) (steps - 1) + 0.5f), 0, steps - 1);
}
inline int step (float v01, int steps) { return std::clamp ((int) std::floor (v01 * (float) (steps - 1) + 0.5f), 0, steps - 1); }

// peak meter with ~300 ms fall
struct Meter
{
    float env = 0, rel = 0.9995f;
    void prepare (double sr) { rel = (float) std::exp (-1.0 / (0.3 * sr)); env = 0; }
    void push (float x) { const float a = std::fabs (x); env = a > env ? a : env * rel; }
    void flush() { if (env < 1e-20f) env = 0; }
};

// 12-band spectrum on the mono sum, run at half rate (cheap enough for the MPC)
struct Spectrum
{
    static constexpr int kBands = 12;
    struct Bp { float g = 0, k = 1, a1 = 0, a2 = 0, a3 = 0, s1 = 0, s2 = 0, env = 0; };
    Bp b[kBands];
    float rel = 0.999f, tilt[kBands] {};
    bool odd = false;
    void prepare (double sr)
    {
        const double half = sr * 0.5;
        for (int i = 0; i < kBands; ++i)
        {
            const double f = 40.0 * std::pow (2.0, i * 0.73);       // 40 Hz .. ~10 kHz
            const double fc = std::min (f, half * 0.45);
            Bp& p = b[i];
            p.g = (float) std::tan (3.14159265358979 * fc / half);
            p.k = 1.0f / 1.6f;
            p.a1 = 1.0f / (1.0f + p.g * (p.g + p.k));
            p.a2 = p.g * p.a1;
            p.a3 = p.g * p.a2;
            p.s1 = p.s2 = p.env = 0;
            tilt[i] = std::pow (1.22f, (float) i);                    // +1.7 dB/band so music reads level
        }
        rel = (float) std::exp (-1.0 / (0.18 * half));
    }
    void push (float l, float r)
    {
        odd = ! odd;
        if (odd) return;
        const float m = 0.5f * (l + r);
        for (auto& p : b)
        {
            const float v3 = m - p.s2, v1 = p.a1 * p.s1 + p.a2 * v3, v2 = p.s2 + p.a2 * p.s1 + p.a3 * v3;
            p.s1 = 2 * v1 - p.s1; p.s2 = 2 * v2 - p.s2;
            const float a = std::fabs (v1);
            p.env = a > p.env ? a : p.env * rel;
        }
    }
    int band (int i, int steps) const { return level (b[i].env * tilt[i] * 2.0f, -48.0f, steps); }
    void flush() { for (auto& p : b) { if (std::fabs (p.s1) < 1e-20f) p.s1 = 0; if (std::fabs (p.s2) < 1e-20f) p.s2 = 0; if (p.env < 1e-20f) p.env = 0; } }
};

// paces visual updates and holds them for a while after a state load (so restored values stick)
struct Clock
{
    int count = 0, period = 1323;
    std::atomic<int> hold { 0 };
    void prepare (double sr) { period = (int) (sr * 0.033); count = 0; }
    void holdFor (double sr, double sec) { hold.store ((int) (sr * sec), std::memory_order_relaxed); }
    bool tick (int n)
    {
        const int h = hold.load (std::memory_order_relaxed);
        if (h > 0) { hold.store (std::max (0, h - n), std::memory_order_relaxed); return false; }
        count += n;
        if (count < period) return false;
        count = 0;
        return true;
    }
};

} // namespace vis
