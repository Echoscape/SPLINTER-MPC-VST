// SPLINTER — loop data, slicing, feature + key analysis, built-in procedural loops.
// Runs on the message thread (allocates); results are immutable and shared with audio.
#pragma once
#include "Params.h"
#include "DSP.h"
#include <complex>
#include <memory>
#include <string>
#include <numeric>

namespace sl {

struct Loop {
    std::vector<float> L, R;
    double sampleRate = 44100.0;
    float beats = 8.f;              // detected or given musical length
    int keyRoot = -1;               // 0..11, -1 unknown
    bool keyMinor = false;
    float flatness = 0;
    std::string name;
    bool builtIn = false; int builtInId = -1;
    std::vector<int> sliceStart;    // slice i spans [sliceStart[i], sliceStart[i+1]) (last ends at len)
    std::vector<float> sliceEnergy, sliceBright, sliceLow;
    std::vector<float> overview;    // 512 peak values (0..1)
    int length() const { return (int)L.size(); }
    int numSlices() const { return (int)sliceStart.size(); }
    int sliceEnd(int i) const { return i + 1 < numSlices() ? sliceStart[(size_t)i + 1] : length(); }
    double bpm() const { return length() > 0 ? beats * 60.0 * sampleRate / length() : 120.0; }
};
using LoopPtr = std::shared_ptr<const Loop>;

// ---------------- FFT ----------------
inline void fft(std::vector<std::complex<float>>& a) {
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i) {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1) {
        float ang = -2.f * kPi / float(len);
        std::complex<float> wl(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len) {
            std::complex<float> w(1);
            for (size_t j = 0; j < len / 2; ++j) {
                auto u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v; a[i + j + len / 2] = u - v; w *= wl;
            }
        }
    }
}

inline std::vector<float> monoOf(const Loop& lp) {
    std::vector<float> m(lp.L.size());
    for (size_t i = 0; i < m.size(); ++i) m[i] = 0.5f * (lp.L[i] + lp.R[i]);
    return m;
}

// ---------------- musical length guess ----------------
inline float guessBeats(double seconds) {
    float best = 8; double bestScore = 1e9;
    for (float b : {1.f, 2.f, 4.f, 8.f, 16.f, 32.f}) {
        double bpm = b * 60.0 / seconds;
        if (bpm < 60 || bpm > 200) continue;
        double score = std::fabs(std::log2(bpm / 122.0));
        if (score < bestScore) { bestScore = score; best = b; }
    }
    return best;
}

constexpr float kFlatnessLimit = 0.35f;
// ---------------- key detection (Krumhansl-Schmuckler on chroma) ----------------
inline void detectKey(Loop& lp, const std::vector<float>& mono) {
    const int N = 4096; const float sr = float(lp.sampleRate);
    std::vector<double> chroma(12, 0.0);
    std::vector<std::complex<float>> buf(N);
    double flatSum = 0; int frames = 0;
    for (size_t start = 0; start + N <= mono.size(); start += N / 2) {
        for (int i = 0; i < N; ++i) { float w = 0.5f - 0.5f * std::cos(kTwoPi * i / N); buf[(size_t)i] = mono[start + (size_t)i] * w; }
        fft(buf);
        double lg = 0, ar = 0; int cnt = 0;
        for (int k = 8; k < N / 2; ++k) { double m = std::abs(buf[(size_t)k]) + 1e-9; lg += std::log(m); ar += m; ++cnt; }
        flatSum += std::exp(lg / cnt) / (ar / cnt); ++frames;
        for (int k = 4; k < N / 2; ++k) {
            float f = k * sr / N; if (f < 60 || f > 2000) continue;
            float midi = 69.f + 12.f * std::log2(f / 440.f);
            int pc = ((int)std::lround(midi) % 12 + 12) % 12;
            chroma[(size_t)pc] += std::abs(buf[(size_t)k]);
        }
    }
    double tot = std::accumulate(chroma.begin(), chroma.end(), 0.0);
    lp.flatness = frames ? float(flatSum / frames) : 1.f;
    if (tot < 1e-6 || lp.flatness > kFlatnessLimit) { lp.keyRoot = -1; return; }   // noisy/percussive: no key
    static const double maj[12] = {6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88};
    static const double mnr[12] = {6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17};
    double best = -1e9;
    for (int root = 0; root < 12; ++root)
        for (int m = 0; m < 2; ++m) {
            const double* prof = m ? mnr : maj;
            double mx = 0, my = 0;
            for (int i = 0; i < 12; ++i) { mx += chroma[(size_t)((i + root) % 12)]; my += prof[i]; }
            mx /= 12; my /= 12;
            double num = 0, dx = 0, dy = 0;
            for (int i = 0; i < 12; ++i) {
                double x = chroma[(size_t)((i + root) % 12)] - mx, y = prof[i] - my;
                num += x * y; dx += x * x; dy += y * y;
            }
            double r = num / std::sqrt(dx * dy + 1e-12);
            if (r > best) { best = r; lp.keyRoot = root; lp.keyMinor = m == 1; }
        }
    if (best < 0.6) lp.keyRoot = -1;   // too ambiguous (e.g. drums)
}

// semitone shift (-6..+5) to bring loop's key to target major key (relative minor aware)
inline int keyShift(const Loop& lp, int targetRoot /*0..11 or -1*/) {
    if (targetRoot < 0 || lp.keyRoot < 0) return 0;
    int src = lp.keyMinor ? (lp.keyRoot + 3) % 12 : lp.keyRoot;   // relative major
    int d = ((targetRoot - src) % 12 + 12) % 12;
    return d > 6 ? d - 12 : d;
}

// ---------------- slicing ----------------
enum SliceMode { SliceTransient, SliceRMS, SliceGrid, SliceFixed };

inline void computeFeatures(Loop& lp, const std::vector<float>& mono) {
    const int n = lp.numSlices(); const float sr = float(lp.sampleRate);
    lp.sliceEnergy.assign((size_t)n, 0); lp.sliceBright.assign((size_t)n, 0); lp.sliceLow.assign((size_t)n, 0);
    const int N = 2048; std::vector<std::complex<float>> buf(N);
    float maxE = 1e-9f;
    for (int s = 0; s < n; ++s) {
        int a = lp.sliceStart[(size_t)s], b = std::min(lp.sliceEnd(s), a + N);
        double e = 0;
        for (int i = 0; i < N; ++i) {
            float x = (a + i < b) ? mono[(size_t)(a + i)] : 0.f;
            e += x * x; buf[(size_t)i] = x * (0.5f - 0.5f * std::cos(kTwoPi * i / N));
        }
        fft(buf);
        double tot = 1e-9, cen = 0, low = 0;
        for (int k = 1; k < N / 2; ++k) {
            double m = std::abs(buf[(size_t)k]); double f = k * sr / N;
            tot += m; cen += m * f; if (f < 180) low += m;
        }
        lp.sliceEnergy[(size_t)s] = float(std::sqrt(e / N));
        lp.sliceBright[(size_t)s] = float(std::clamp(std::log2(cen / tot / 200.0 + 1.0) / 5.0, 0.0, 1.0));
        lp.sliceLow[(size_t)s] = float(low / tot);
        maxE = std::max(maxE, lp.sliceEnergy[(size_t)s]);
    }
    for (auto& e : lp.sliceEnergy) e /= maxE;
}

inline void computeOverview(Loop& lp, const std::vector<float>& mono) {
    lp.overview.assign(512, 0.f);
    if (mono.empty()) return;
    float mx = 1e-9f;
    for (size_t b = 0; b < 512; ++b) {
        size_t a = b * mono.size() / 512, e = std::max(a + 1, (b + 1) * mono.size() / 512);
        float p = 0; for (size_t i = a; i < e && i < mono.size(); ++i) p = std::max(p, std::fabs(mono[i]));
        lp.overview[b] = p; mx = std::max(mx, p);
    }
    for (auto& v : lp.overview) v /= mx;
}

inline void sliceLoop(Loop& lp, int mode, float sens, int count, double gridBeats) {
    std::vector<float> mono = monoOf(lp);
    const int len = (int)mono.size(); const float sr = float(lp.sampleRate);
    std::vector<int> starts{0};
    if (mode == SliceGrid || mode == SliceFixed) {
        int n = mode == SliceFixed ? count : std::max(1, (int)std::lround(lp.beats / gridBeats));
        n = std::clamp(n, 1, kMaxSlices);
        for (int i = 1; i < n; ++i) starts.push_back((int)((long long)len * i / n));
    } else {
        const int hop = 256, N = 1024;
        std::vector<float> odf;
        std::vector<std::complex<float>> buf(N);
        std::vector<float> prevMag(N / 2, 0.f);
        float prevRms = 0;
        for (int pos = 0; pos + N <= len; pos += hop) {
            if (mode == SliceTransient) {
                for (int i = 0; i < N; ++i) buf[(size_t)i] = mono[(size_t)(pos + i)] * (0.5f - 0.5f * std::cos(kTwoPi * i / N));
                fft(buf);
                float flux = 0;
                for (int k = 1; k < N / 2; ++k) {
                    float m = std::log1p(10.f * std::abs(buf[(size_t)k]));
                    flux += std::max(0.f, m - prevMag[(size_t)k]); prevMag[(size_t)k] = m;
                }
                odf.push_back(flux);
            } else {
                double e = 0; for (int i = 0; i < N; ++i) e += mono[(size_t)(pos + i)] * mono[(size_t)(pos + i)];
                float r = float(std::sqrt(e / N));
                odf.push_back(std::max(0.f, r - prevRms)); prevRms = r;
            }
        }
        const int W = 12; const float k = 1.f + (1.f - sens) * 2.5f;
        const int minGap = int(0.07f * sr / hop);
        std::vector<std::pair<float, int>> peaks;
        for (int i = 1; i + 1 < (int)odf.size(); ++i) {
            if (odf[(size_t)i] < odf[(size_t)i - 1] || odf[(size_t)i] < odf[(size_t)i + 1]) continue;
            double m = 0; int c = 0;
            for (int j = std::max(0, i - W); j < std::min((int)odf.size(), i + W); ++j) { m += odf[(size_t)j]; ++c; }
            m /= std::max(1, c);
            if (odf[(size_t)i] > m * k + 1e-4) peaks.push_back({odf[(size_t)i], i});
        }
        std::sort(peaks.begin(), peaks.end(), [](auto& a, auto& b) { return a.first > b.first; });
        std::vector<int> chosen;
        for (auto& p : peaks) {
            bool ok = true; for (int c : chosen) if (std::abs(c - p.second) < minGap) { ok = false; break; }
            if (ok) chosen.push_back(p.second);
            if ((int)chosen.size() >= kMaxSlices - 1) break;
        }
        for (int c : chosen) {
            int s = std::max(0, c * hop + N / 4 - int(0.004f * sr));   // a hair before the onset
            if (s > int(0.03f * sr) && s < len - int(0.03f * sr)) starts.push_back(s);
        }
        std::sort(starts.begin(), starts.end());
        starts.erase(std::unique(starts.begin(), starts.end()), starts.end());
        if (starts.size() < 2) { starts = {0}; for (int i = 1; i < 8; ++i) starts.push_back(len * i / 8); }
    }
    // snap to nearest low-energy zero crossing (within 2 ms) to avoid clicks
    const int snap = int(0.002f * sr);
    for (size_t i = 1; i < starts.size(); ++i) {
        int best = starts[i]; float bv = 1e9f;
        for (int j = std::max(1, starts[i] - snap); j < std::min(len - 1, starts[i] + snap); ++j)
            if (std::fabs(mono[(size_t)j]) < bv && ((mono[(size_t)j - 1] <= 0) != (mono[(size_t)j] <= 0) || bv > 0.01f)) { bv = std::fabs(mono[(size_t)j]); best = j; }
        starts[i] = best;
    }
    lp.sliceStart = starts;
    computeFeatures(lp, mono);
    computeOverview(lp, mono);
}

inline void analyseLoop(Loop& lp, float beatsOverride) {
    std::vector<float> mono = monoOf(lp);
    lp.beats = beatsOverride > 0 ? beatsOverride : guessBeats(lp.length() / lp.sampleRate);
    detectKey(lp, mono);
}

} // namespace sl
#include "MoreLoops.h"
namespace sl {

// ---------------- built-in procedural loops (the first six: 120 BPM, 2 bars) ----------------
inline const std::vector<std::string>& builtInNames() {
    static const std::vector<std::string> v = [] {
        std::vector<std::string> n = {"Neon Break", "Prism Keys", "Halo Vox", "Riot Bass", "Glass Arp", "Dust Groove"};
        for (const auto& m : moreLoops()) n.push_back(m.name);
        return n;
    }();
    return v;
}

inline std::shared_ptr<Loop> makeBuiltIn(int id, double sr = 44100.0) {
    if (id >= 6) return makeMore(std::min(id - 6, (int)moreLoops().size() - 1), sr);
    auto lp = std::make_shared<Loop>();
    const double bpm = 120.0, beats = 8.0;
    const int len = int(beats * 60.0 / bpm * sr);
    lp->L.assign((size_t)len, 0.f); lp->R.assign((size_t)len, 0.f);
    lp->sampleRate = sr; lp->beats = float(beats); lp->builtIn = true; lp->builtInId = id;
    lp->name = builtInNames()[(size_t)id];
    Rng r(1234 + id);
    const float spb = float(60.0 / bpm * sr);
    auto add = [&](int at, float l, float rr) { if (at >= 0 && at < len) { lp->L[(size_t)at] += l; lp->R[(size_t)at] += rr; } };
    auto kick = [&](float beat, float g) {
        int s = int(beat * spb); float ph = 0;
        for (int i = 0; i < int(0.45 * sr); ++i) {
            float t = float(i / sr), f = 45.f + 120.f * std::exp(-t * 28.f);
            ph += f / float(sr); float v = std::sin(kTwoPi * ph) * std::exp(-t * 6.5f) * g;
            v += (i < 40 ? r.bi() * 0.4f * g : 0.f);
            v = std::tanh(v * 1.6f); add(s + i, v, v);
        } };
    auto snare = [&](float beat, float g) {
        int s = int(beat * spb); SVF bp; bp.set(2200, 0.8f, float(sr)); float ph = 0;
        for (int i = 0; i < int(0.3 * sr); ++i) {
            float t = float(i / sr); ph += 190.f / float(sr);
            bp.tick(r.bi());
            float v = (std::sin(kTwoPi * ph) * std::exp(-t * 30.f) * 0.6f + bp.bp * 2.2f * std::exp(-t * 14.f)) * g;
            add(s + i, v, v * 0.95f);
        } };
    auto hat = [&](float beat, float g, float dec) {
        int s = int(beat * spb); SVF hp; hp.set(8000, 0.7f, float(sr));
        float pan = 0.5f + r.bi() * 0.2f;
        for (int i = 0; i < int(dec * 6 * sr); ++i) {
            float t = float(i / sr); hp.tick(r.bi());
            float v = hp.hp * std::exp(-t / dec) * g * 0.5f; add(s + i, v * (1 - pan) * 2, v * pan * 2);
        } };
    auto chordNotes = [](int bar2) {   // C major-ish progression: Fmaj7 G6 Em7 Am9 (half bars)
        static const int ch[4][4] = {{53, 57, 60, 64}, {55, 59, 62, 64}, {52, 55, 59, 62}, {57, 60, 64, 71}};
        return ch[bar2 & 3];
    };
    switch (id) {
    case 0: { // Neon Break
        const float K[] = {0, 1.5f, 2.75f, 4, 5.5f, 6.5f, 7.25f};
        for (float b : K) kick(b, 0.9f);
        for (float b : {1.f, 3.f, 5.f, 7.f}) snare(b, 0.8f);
        for (float b : {2.25f, 3.75f, 6.75f}) snare(b, 0.25f);
        for (int i = 0; i < 32; ++i) hat(i * 0.25f, (i % 2 ? 0.25f : 0.5f) * (0.8f + 0.2f * r.uni()), i % 8 == 6 ? 0.08f : 0.018f);
        break; }
    case 1: case 4: { // Prism Keys (chord plucks) / Glass Arp (arpeggio)
        for (int step = 0; step < 32; ++step) {
            float beat = step * 0.25f;
            const int* ch = chordNotes(int(beat / 2));
            bool arp = id == 4;
            if (!arp && !(step % 4 == 0 || step % 8 == 3 || step % 8 == 6)) continue;
            int s = int(beat * spb);
            int nn = arp ? 1 : 4;
            for (int k = 0; k < nn; ++k) {
                int note = arp ? ch[(step * 3) % 4] + 12 * (1 + (step / 4) % 2) : ch[k] + 12;
                float f = mtof(float(note)); SVF lp2; float ph[3] = {r.uni(), r.uni(), r.uni()};
                for (int i = 0; i < int((arp ? 0.35 : 0.5) * sr); ++i) {
                    float t = float(i / sr);
                    lp2.set(400.f + 5000.f * std::exp(-t * (arp ? 18.f : 10.f)), 1.2f, float(sr));
                    float v = 0;
                    for (int d = 0; d < 3; ++d) { float inc = f * std::exp2((d - 1) * 0.08f / 12.f) / float(sr); v += sawBL(ph[d], inc); ph[d] += inc; if (ph[d] >= 1) ph[d] -= 1; }
                    lp2.tick(v / 3.f);
                    float a = lp2.lp * std::exp(-t * (arp ? 7.f : 5.f)) * 0.22f;
                    add(s + i, a * (k % 2 ? 0.7f : 1.f), a * (k % 2 ? 1.f : 0.7f));
                }
            }
        }
        break; }
    case 2: { // Halo Vox: formant choir chords, half-bar each
        for (int c = 0; c < 4; ++c) {
            const int* ch = chordNotes(c);
            int s = int(c * 2 * spb), n = int(2 * spb);
            for (int k = 0; k < 3; ++k) {
                float f = mtof(float(ch[k + 1] + 12)); float ph = r.uni();
                SVF f1, f2, f3; float sc = 1.15f;
                f1.set(800 * sc, 6, float(sr)); f2.set(1150 * sc, 8, float(sr)); f3.set(2900 * sc, 10, float(sr));
                for (int i = 0; i < n; ++i) {
                    float t = float(i / sr);
                    float vib = std::sin(kTwoPi * 5.3f * t) * 0.12f * std::min(1.f, t * 2.f);
                    float inc = f * std::exp2(vib / 12.f) / float(sr);
                    float v = sawBL(ph, inc); ph += inc; if (ph >= 1) ph -= 1;
                    f1.tick(v); f2.tick(v); f3.tick(v);
                    float env = std::min(1.f, t * 8.f) * std::min(1.f, (n - i) / float(0.05 * sr));
                    float o = (f1.bp + f2.bp * 0.6f + f3.bp * 0.3f) * env * 0.28f;
                    add(s + i, o * (k == 0 ? 1.f : 0.7f), o * (k == 2 ? 1.f : 0.7f));
                }
            }
        }
        break; }
    case 3: { // Riot Bass: reese 1/8 line
        for (int step = 0; step < 16; ++step) {
            if (step % 4 == 3) continue;
            float beat = step * 0.5f; int root = chordNotes(int(beat / 2))[0] - 24;
            int s = int(beat * spb), n = int(0.45f * spb);
            float f = mtof(float(root + (step % 8 == 6 ? 12 : 0))); float p1 = 0, p2 = 0.3f; SVF lp2;
            for (int i = 0; i < n; ++i) {
                float t = float(i / sr);
                float i1 = f * 1.006f / float(sr), i2 = f * 0.994f / float(sr);
                float v = sawBL(p1, i1) + sawBL(p2, i2); p1 += i1; p2 += i2; if (p1 >= 1) p1 -= 1; if (p2 >= 1) p2 -= 1;
                lp2.set(300.f + 1800.f * (0.5f + 0.5f * std::sin(kTwoPi * 3.f * t)) * std::exp(-t * 3.f), 2.f, float(sr));
                lp2.tick(v * 0.5f);
                float env = std::min(1.f, t * 200.f) * std::min(1.f, (n - i) / float(0.01 * sr));
                float o = std::tanh(lp2.lp * 2.f) * env * 0.5f; add(s + i, o, o);
            }
        }
        break; }
    case 5: { // Dust Groove: lofi drums + vinyl
        for (float b : {0.f, 2.5f, 4.f, 6.5f, 7.f}) kick(b, 0.75f);
        for (float b : {1.f, 3.f, 5.f, 7.f}) snare(b, 0.6f);
        for (int i = 0; i < 16; ++i) hat(i * 0.5f + (i % 2 ? 0.06f : 0.f), 0.35f, 0.03f);
        SVF lpv; lpv.set(3500, 0.7f, float(sr));
        for (int i = 0; i < len; ++i) {
            float crackle = r.uni() < 0.0006f ? r.bi() * 0.3f : 0.f;
            lpv.tick(lp->L[(size_t)i]); float v = lpv.lp * 0.9f + crackle + r.bi() * 0.004f;
            lp->L[(size_t)i] = v; lp->R[(size_t)i] = v;
        }
        break; }
    default: break;
    }
    float pk = 1e-6f; for (int i = 0; i < len; ++i) pk = std::max({pk, std::fabs(lp->L[(size_t)i]), std::fabs(lp->R[(size_t)i])});
    for (int i = 0; i < len; ++i) { lp->L[(size_t)i] *= 0.89f / pk; lp->R[(size_t)i] *= 0.89f / pk; }
    return lp;
}

// A built-in loop, ready to slice. The key of the newer ones is known, so it isn't guessed.
constexpr int kNumBuiltIn = 26, kFirstTonal = 15;
inline std::shared_ptr<Loop> readyBuiltIn(int id, double sr = 44100.0) {
    auto lp = makeBuiltIn(id, sr); analyseLoop(*lp, lp->beats);
    if (id >= 6) { lp->keyRoot = id < kFirstTonal ? -1 : 9; lp->keyMinor = id >= kFirstTonal; }
    return lp;
}

} // namespace sl
