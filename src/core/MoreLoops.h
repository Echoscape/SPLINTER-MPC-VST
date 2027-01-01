// SPLINTER by ECHOSCAPE - the built-in loops added in 1.2 (numbers 7 to 26). Included by Analysis.h.
// All are made in code, two bars of 4/4, and the musical ones share C major / A minor, so any of them fit together.
// Every sound wraps round the end of the loop, so loops and their last slices have no gap.
#pragma once

namespace sl {

struct LoopInfo { const char* name; float bpm; };
inline const std::vector<LoopInfo>& moreLoops() {
    static const std::vector<LoopInfo> v = {
        {"Jungle Rinse", 172}, {"Trap Hats", 140}, {"House Four", 124}, {"Boom Bap", 90}, {"Techno Pulse", 132}, {"Electro Box", 118}, {"Garage Skip", 132},
        {"Shaker Sun", 112}, {"Click Lab", 125}, {"Sub Glide", 140}, {"Acid Wire", 128}, {"Funk Fingers", 108}, {"Dusk Rhodes", 88}, {"Rave Stabs", 130},
        {"String Swell", 100}, {"Pluck Garden", 120}, {"Bell Tower", 110}, {"Vapor Pad", 84}, {"Vox Chops", 122}, {"Chip Lead", 140},
    };
    return v;
}

// Draws sounds into a loop. Times are in beats.
struct LoopMaker {
    Loop& lp; float sr, spb; int len; Rng r;
    LoopMaker(Loop& l, float rate, float bpm, uint32_t seed) : lp(l), sr(rate), spb(60.f / bpm * rate), len((int)l.L.size()), r(seed) {}

    void add(int at, float l, float rr) { at %= len; lp.L[(size_t)at] += l; lp.R[(size_t)at] += rr; }
    int at(float beat) const { return int(beat * spb); }

    void kick(float beat, float g, float low = 46, float high = 150, float decay = 7, float drive = 1.8f) {
        const int s = at(beat), n = int(std::min(0.9f, 5.f / decay) * sr); float ph = 0;
        for (int i = 0; i < n; ++i) {
            const float t = i / sr; ph += (low + high * std::exp(-t * 32.f)) / sr;
            const float click = i < 90 ? r.bi() * 0.5f * (1 - i / 90.f) : 0.f;
            const float v = std::tanh((std::sin(kTwoPi * ph) * std::exp(-t * decay) + click) * drive) * g; add(s + i, v, v);
        }
    }
    void snare(float beat, float g, float tone = 185, float body = 0.6f, float decay = 16, float bright = 2400) {
        const int s = at(beat); SVF bp, hp; bp.set(bright, 0.7f, sr); hp.set(400, 0.7f, sr); float p1 = 0, p2 = 0;
        for (int i = 0; i < int(0.32f * sr); ++i) {
            const float t = i / sr; p1 += tone * (1 + 0.5f * std::exp(-t * 60)) / sr; p2 += tone * 1.78f / sr;
            const float x = r.bi(); bp.tick(x); hp.tick(x);
            const float v = fastTanh(((std::sin(kTwoPi * p1) + 0.5f * std::sin(kTwoPi * p2)) * std::exp(-t * 28) * body + (bp.bp * 1.4f + hp.hp * 0.35f) * std::exp(-t * decay)) * 1.3f) * g;
            add(s + i, v, v * 0.94f);
        }
    }
    void clap(float beat, float g) {
        const int s = at(beat); SVF a, b; a.set(1300, 1.6f, sr); b.set(1500, 1.6f, sr);
        for (int i = 0; i < int(0.3f * sr); ++i) {
            const float t = i / sr; float e = 0; for (int k = 0; k < 3; ++k) { const float u = t - k * 0.011f; if (u >= 0) e = std::max(e, std::exp(-u * 160)); }
            const float u = t - 0.033f; if (u >= 0) e = std::max(e, std::exp(-u * 17));
            a.tick(r.bi()); b.tick(r.bi()); add(s + i, a.bp * 2.2f * e * g, b.bp * 2.2f * e * g);
        }
    }
    // metal = 0 is a noise hat, 1 the ringing squares of an analogue drum machine
    void hat(float beat, float g, float decay = 0.03f, float metal = 0.4f, float pan = 0, float cut = 7500) {
        const int s = at(beat); SVF hp; hp.set(cut, 0.8f, sr); static const float f[6] = {2053, 3042, 3693, 5222, 5400, 8001}; float ph[6] = {};
        for (int i = 0; i < int(decay * 6 * sr); ++i) {
            float m = 0; for (int k = 0; k < 6; ++k) { ph[k] += f[k] / sr; if (ph[k] >= 1) ph[k] -= 1; m += ph[k] < 0.5f ? 0.16f : -0.16f; }
            hp.tick(r.bi() * (1 - metal) + m * metal * 2); const float v = hp.hp * std::exp(-i / (decay * sr)) * g * std::min(1.f, i / 20.f); add(s + i, v * (1 - pan), v * (1 + pan));
        }
    }
    void shaker(float beat, float g, float pan) {
        const int s = at(beat); SVF bp; bp.set(6200, 0.9f, sr);
        for (int i = 0; i < int(0.11f * sr); ++i) { const float t = i / sr, e = std::min(1.f, t * 45) * std::exp(-std::max(0.f, t - 0.02f) * 42); bp.tick(r.bi()); add(s + i, bp.bp * e * g * (1 - pan), bp.bp * e * g * (1 + pan)); }
    }
    void tom(float beat, float g, float note, float decay = 9, float pan = 0) {       // tuned: conga, tom, woodblock
        const int s = at(beat); const float f = mtof(note); float ph = 0;
        for (int i = 0; i < int(0.5f * sr); ++i) { const float t = i / sr; ph += f * (1 + 0.35f * std::exp(-t * 45)) / sr; const float v = (std::sin(kTwoPi * ph) * std::exp(-t * decay) + (i < 60 ? r.bi() * 0.3f : 0)) * g; add(s + i, v * (1 - pan), v * (1 + pan)); }
    }
    void click(float beat, float g, float freq, float pan) {
        const int s = at(beat); SVF bp; bp.set(freq, 7, sr);
        for (int i = 0; i < int(0.05f * sr); ++i) { bp.tick(i < 8 ? 1.f : 0.f); const float v = bp.bp * g * 2.4f; add(s + i, v * (1 - pan), v * (1 + pan)); }
    }

    struct Tone {
        int voices = 2; float detune = 0.08f, square = 0;             // oscillators; square 0..1 mixes saw to pulse
        float cut = 800, env = 3000, envDecay = 6, reso = 1;         // filter
        float attack = 0.003f, decay = 3, sustain = 0, release = 0.06f, drive = 1, vib = 0, width = 0.5f, slideFrom = 0;
        float fm = 0, ratio = 1, fmDecay = 5;                         // over 0: two sines instead. Whole ratios stay in tune.
    };
    void note(float beat, float beats, float n, float g, const Tone& p) {
        const int s = at(beat), hold = int(beats * spb), rel = int(p.release * sr), total = std::min(hold + rel, len); const float f = mtof(n);
        float ph[7], pan[7]; const int nv = std::clamp(p.voices, 1, 7); SVF fl, fr; float c = 0, m = 0;
        for (int k = 0; k < nv; ++k) { ph[k] = r.uni(); pan[k] = nv > 1 ? p.width * (2.f * k / (nv - 1) - 1) : 0; }
        float ratio[7]; for (int k = 0; k < nv; ++k) ratio[k] = std::exp2((nv > 1 ? p.detune * (2.f * k / (nv - 1) - 1) : 0) / 12);
        const float norm = g / std::sqrt((float)nv); float bend = 1;
        for (int i = 0; i < total; ++i) {
            const float t = i / sr;
            if (i % 16 == 0) {
                bend = std::exp2((p.slideFrom * std::exp(-t * 22) + p.vib * std::sin(kTwoPi * 5.2f * t) * std::min(1.f, t * 3)) / 12);
                if (p.fm <= 0) { const float fc = p.cut + p.env * std::exp(-t * p.envDecay); fl.set(fc, p.reso, sr); fr.set(fc, p.reso, sr); }
            }
            float a = std::min(1.f, t / p.attack) * (p.sustain + (1 - p.sustain) * std::exp(-t * p.decay));
            if (i >= hold) a *= 1 - float(i - hold) / float(rel);
            float l = 0, rr = 0; const float inc = f * bend / sr;
            if (p.fm > 0) {
                c += inc; m += inc * p.ratio; if (c >= 1) c -= 1; if (m >= 1) m -= std::floor(m);
                l = rr = std::sin(kTwoPi * c + p.fm * std::exp(-t * p.fmDecay) * std::sin(kTwoPi * m));
            } else {
                for (int k = 0; k < nv; ++k) {
                    const float d = inc * ratio[k]; float v = sawBL(ph[k], d);
                    if (p.square > 0) { const float q = ph[k] + 0.5f; v += p.square * -sawBL(q >= 1 ? q - 1 : q, d); }
                    ph[k] += d; if (ph[k] >= 1) ph[k] -= 1; l += v * (1 - pan[k]); rr += v * (1 + pan[k]);
                }
                fl.tick(l); fr.tick(rr); l = fl.lp; rr = fr.lp;
            }
            if (p.drive > 1) { l = fastTanh(l * p.drive) / std::sqrt(p.drive); rr = fastTanh(rr * p.drive) / std::sqrt(p.drive); }
            add(s + i, l * a * norm, rr * a * norm);
        }
    }
    void voice(float beat, float beats, float n, float g, int vowel) {                 // a sung "ah", "eh", "oo" or "oh"
        static const float F[4][3] = {{830, 1250, 2900}, {600, 1950, 2750}, {370, 900, 2500}, {520, 920, 2600}};
        const int s = at(beat), hold = int(beats * spb), total = hold + int(0.05f * sr); const float f = mtof(n); SVF a, b, c; float p1 = r.uni(), p2 = r.uni();
        a.set(F[vowel][0], 7, sr); b.set(F[vowel][1], 9, sr); c.set(F[vowel][2], 10, sr);
        for (int i = 0; i < total; ++i) {
            const float t = i / sr, inc = f * std::exp2((0.13f * std::sin(kTwoPi * 5.4f * t) * std::min(1.f, t * 2.5f) - 0.8f * std::exp(-t * 40)) / 12) / sr;
            float x = sawBL(p1, inc) + 0.6f * sawBL(p2, inc * 1.005f) + r.bi() * 0.06f; p1 += inc; p2 += inc * 1.005f; if (p1 >= 1) p1 -= 1; if (p2 >= 1) p2 -= 1;
            a.tick(x); b.tick(x); c.tick(x); float e = std::min(1.f, t * 60); if (i > hold) e *= 1 - float(i - hold) / float(total - hold);
            const float v = (a.bp + b.bp * 0.55f + c.bp * 0.25f) * e * g * 0.35f; add(s + i, v, v * 0.97f);
        }
    }

    void echo(float beats, float amount, int times) {                                 // ping-pong, wraps round
        const int d = at(beats); const std::vector<float> L = lp.L, R = lp.R; float g = amount;
        for (int k = 1; k <= times; ++k, g *= amount) for (int i = 0; i < len; ++i) { add(i + k * d, (k & 1 ? R : L)[(size_t)i] * g, (k & 1 ? L : R)[(size_t)i] * g); }
    }
    void room(float mix, float seconds, float bright = 5000) {                       // run twice, so that the tail wraps round too
        static const int C[4] = {1557, 1617, 1491, 1422}; DelayLine dl[2][4]; float z[2][4] = {}; Allpass ap[2][2]; OnePole tone[2];
        const float k = sr / 44100; for (int c = 0; c < 2; ++c) {
            for (int j = 0; j < 4; ++j) dl[c][j].init(int((C[j] + c * 23) * k) + 8);
            for (int j = 0; j < 2; ++j) { ap[c][j].d.init(1200); ap[c][j].len = (j ? 225.f : 556.f) * k + c * 11; ap[c][j].g = 0.55f; }
            tone[c].setHz(bright, sr);
        }
        float delay[2][4], fall[2][4]; for (int c = 0; c < 2; ++c) for (int j = 0; j < 4; ++j) { delay[c][j] = (C[j] + c * 23) * k; fall[c][j] = std::pow(0.001f, delay[c][j] / (seconds * sr)); }
        std::vector<float> wL((size_t)len), wR((size_t)len);
        for (int pass = 0; pass < 2; ++pass) for (int i = 0; i < len; ++i) for (int c = 0; c < 2; ++c) {
            const float x = (c ? lp.R : lp.L)[(size_t)i] * 0.25f; float y = 0;
            for (int j = 0; j < 4; ++j) { const float v = dl[c][j].read(delay[c][j]); z[c][j] += (v - z[c][j]) * 0.6f; dl[c][j].push(x + z[c][j] * fall[c][j]); y += v; }
            for (auto& a : ap[c]) y = a.tick(y);
            (c ? wR : wL)[(size_t)i] = tone[c].lp(y);
        }
        for (int i = 0; i < len; ++i) { lp.L[(size_t)i] += wL[(size_t)i] * mix; lp.R[(size_t)i] += wR[(size_t)i] * mix; }
    }
    void dust(float amount, float cut) {                                             // tape: duller, warmer, some crackle
        SVF l, rr; l.set(cut, 0.7f, sr); rr.set(cut, 0.7f, sr);
        for (int i = 0; i < len; ++i) { const float c = (r.uni() < 0.0004f ? r.bi() * 0.25f : 0) * amount + r.bi() * 0.003f * amount; l.tick(fastTanh(lp.L[(size_t)i] * 1.4f)); rr.tick(fastTanh(lp.R[(size_t)i] * 1.4f)); lp.L[(size_t)i] = l.lp + c; lp.R[(size_t)i] = rr.lp + c; }
    }
};

inline std::shared_ptr<Loop> makeMore(int k, double rate) {
    const LoopInfo& info = moreLoops()[(size_t)k]; auto lp = std::make_shared<Loop>();
    const float sr = (float)rate; const int len = int(8 * 60.0 / info.bpm * rate);
    lp->L.assign((size_t)len, 0.f); lp->R.assign((size_t)len, 0.f); lp->sampleRate = rate; lp->beats = 8; lp->builtIn = true; lp->builtInId = k + 6; lp->name = info.name;
    LoopMaker m(*lp, sr, info.bpm, 4321u + (uint32_t)k * 97u); LoopMaker::Tone t; Rng& r = m.r;
    using V = std::vector<float>;
    // half a bar each: Am9 Fmaj7 Cmaj7 G6
    static const int ch[4][4] = {{57, 60, 64, 71}, {53, 57, 60, 64}, {55, 60, 64, 71}, {55, 59, 62, 64}}; static const int root[4] = {33, 29, 36, 31};
    switch (k) {
    case 0:   // Jungle Rinse
        for (float b : V{0, 0.5f, 2.5f, 4, 4.5f, 6.25f, 6.75f}) m.kick(b, 0.85f, 52, 130, 11, 1.6f);
        for (float b : V{1, 3, 5, 7}) m.snare(b, 0.85f, 215, 0.7f, 15, 3200);
        for (float b : V{1.75f, 2.25f, 3.75f, 5.75f, 6.5f, 7.5f, 7.75f}) m.snare(b, 0.3f, 215, 0.5f, 24, 3600);
        for (int i = 0; i < 16; ++i) m.hat(i * 0.5f, i % 2 ? 0.28f : 0.42f, i % 8 == 7 ? 0.12f : 0.035f, 0.3f, 0.15f, 6000);
        m.room(0.28f, 0.5f, 6000); break;
    case 1:   // Trap Hats: half time, rolling hats
        for (float b : V{0, 1.5f, 4.5f, 5.25f}) m.kick(b, 0.95f, 44, 170, 5, 2.2f);
        for (float b : V{2, 6}) { m.clap(b, 0.8f); m.snare(b, 0.45f, 200, 0.5f, 18, 3000); }
        for (int i = 0; i < 32; ++i) { const float b = i * 0.25f; if ((i >= 12 && i < 14) || (i >= 28 && i < 31)) for (int q = 0; q < 3; ++q) m.hat(b + q / 12.f, 0.25f + q * 0.07f, 0.016f, 0.6f, -0.2f + q * 0.15f); else if (i % 2 == 0 || i % 8 == 3) m.hat(b, 0.42f, 0.022f, 0.6f); }
        m.hat(3.5f, 0.3f, 0.16f, 0.6f, 0.2f); m.room(0.12f, 0.6f); break;
    case 2:   // House Four
        for (int b = 0; b < 8; ++b) { m.kick((float)b, 0.95f, 48, 140, 7.5f, 1.9f); m.hat(b + 0.5f, 0.42f, 0.09f, 0.55f, 0.08f); }
        for (float b : V{1, 3, 5, 7}) m.clap(b, 0.7f);
        for (int i = 0; i < 32; ++i) m.shaker(i * 0.25f, 0.2f + 0.14f * (i % 2), i % 2 ? 0.3f : -0.2f);
        for (float b : V{1.75f, 4.75f, 7.75f}) m.tom(b, 0.28f, 69, 24, -0.25f);
        m.room(0.14f, 0.5f); break;
    case 3:   // Boom Bap: late and lazy
        for (float b : V{0, 1.52f, 2.55f, 4, 5.52f, 6.3f}) m.kick(b, 0.9f, 50, 110, 8, 2.2f);
        for (float b : V{1.02f, 3.02f, 5.02f, 7.02f}) m.snare(b, 0.9f, 175, 0.8f, 13, 1900);
        m.snare(3.8f, 0.22f, 175, 0.4f, 25, 1900);
        for (int i = 0; i < 16; ++i) m.hat(i * 0.5f + (i % 2 ? 0.07f : 0), i % 2 ? 0.25f : 0.4f, i == 13 ? 0.11f : 0.03f, 0.1f, 0.1f, 5500);
        m.room(0.15f, 0.4f, 3000); m.dust(1, 7500); break;
    case 4:   // Techno Pulse: rumble between the kicks
        for (int b = 0; b < 8; ++b) { m.kick((float)b, 1, 47, 190, 7, 2.6f); m.hat(b + 0.5f, 0.38f, 0.06f, 0.8f); for (int q = 1; q < 4; ++q) m.tom(b + q * 0.25f, 0.34f, 33, 12); }
        for (int i = 0; i < 32; ++i) m.hat(i * 0.25f, i % 4 == 2 ? 0 : 0.14f, 0.015f, 0.8f, 0.3f);
        for (float b : V{0.75f, 2.25f, 3.5f, 4.75f, 6.25f, 7.25f}) m.click(b, 0.5f, 1760, b > 3 ? 0.4f : -0.4f);
        for (float b : V{3, 7}) m.clap(b, 0.45f);
        m.room(0.2f, 0.9f, 3500); break;
    case 5:   // Electro Box
        for (float b : V{0, 0.75f, 2.5f, 4, 4.75f, 5.5f, 6.5f}) m.kick(b, 0.95f, 42, 90, 4.5f, 1.5f);
        for (float b : V{1, 3, 5, 7}) { m.snare(b, 0.6f, 190, 0.5f, 20, 4200); m.clap(b, 0.4f); }
        for (int i = 0; i < 32; ++i) m.hat(i * 0.25f, i % 4 == 2 ? 0.42f : 0.22f, i % 8 == 6 ? 0.1f : 0.02f, 1);
        for (float b : V{1.5f, 2.25f, 3.75f, 5.75f, 7.5f}) { const float s = b; t = {}; t.voices = 2; t.detune = 0; t.square = 1; t.cut = 2600; t.env = 0; t.decay = 16; m.note(s, 0.2f, 81, 0.13f, t); m.note(s, 0.2f, 88, 0.09f, t); }
        break;
    case 6:   // Garage Skip: two-step, swung
        for (float b : V{0, 1.62f, 2.75f, 4, 5.62f, 7.12f}) m.kick(b, 0.9f, 50, 130, 9, 1.7f);
        for (float b : V{1, 3, 5, 7}) { m.snare(b, 0.7f, 230, 0.5f, 22, 3500); m.click(b, 0.5f, 2200, 0); }
        for (float b : V{1.87f, 3.37f, 5.37f, 6.12f}) m.snare(b, 0.2f, 260, 0.4f, 34, 4200);
        for (int i = 0; i < 32; ++i) { const float b = (i / 2) * 0.5f + (i % 2 ? 0.31f : 0); if (i % 4 != 0) m.hat(b, i % 4 == 2 ? 0.42f : 0.2f, i % 4 == 2 ? 0.05f : 0.016f, 0.5f, i % 2 ? 0.25f : -0.1f); }
        m.room(0.16f, 0.45f); break;
    case 7:   // Shaker Sun: congas on the chord notes
        for (float b : V{0, 1.5f, 3, 4, 5.5f, 7}) m.kick(b, 0.75f, 52, 100, 9, 1.4f);
        for (int i = 0; i < 32; ++i) m.shaker(i * 0.25f + (i % 2 ? 0.03f : 0), i % 4 == 0 ? 0.5f : 0.28f, i % 2 ? 0.25f : -0.25f);
        { const float n[] = {57, 60, 57, 64, 60, 57, 67, 64, 60, 57}; int q = 0; for (float b : V{0.5f, 0.75f, 1.25f, 2, 2.75f, 3.5f, 4.5f, 4.75f, 6, 6.75f}) { m.tom(b, 0.5f, n[q], 13, q % 2 ? 0.35f : -0.35f); ++q; } }
        for (float b : V{1, 2.5f, 3.5f, 5, 6.5f, 7.5f}) m.click(b, 0.7f, 1318, 0.1f);
        m.room(0.2f, 0.6f); break;
    case 8:   // Click Lab: small, sharp and wide
        for (float b : V{0, 2.75f, 4, 5.5f}) m.kick(b, 0.7f, 55, 220, 13, 1.5f);
        for (int i = 0; i < 64; ++i) if (r.uni() < (i % 4 ? 0.34f : 0.7f)) { static const float f[5] = {880, 1318.5f, 1760, 2637, 3520}; m.click(i * 0.125f, 0.3f + r.uni() * 0.5f, f[r.next() % 5], r.bi() * 0.8f); }
        for (float b : V{1, 3, 5, 7}) { m.snare(b, 0.35f, 300, 0.3f, 45, 5000); m.hat(b, 0.3f, 0.03f, 1, -0.3f); }
        for (float b : V{3.5f, 7.25f}) for (int q = 0; q < 6; ++q) m.hat(b + q / 16.f, 0.1f + q * 0.05f, 0.01f, 1, -0.6f + q * 0.24f);
        m.echo(0.375f, 0.25f, 2); break;
    case 9:   // Sub Glide: long sliding low notes
        t.fm = 0.9f; t.ratio = 1; t.fmDecay = 9; t.decay = 1.1f; t.sustain = 0.25f; t.drive = 2.4f; t.release = 0.03f; t.voices = 1; t.slideFrom = 7;
        { const float n[][3] = {{0, 1.4f, 33}, {1.5f, 0.45f, 33}, {2, 1.4f, 29}, {3.5f, 0.45f, 41}, {4, 1.9f, 36}, {6, 1.2f, 31}, {7.25f, 0.3f, 43}, {7.5f, 0.45f, 31}}; for (auto& x : n) { t.slideFrom = x[2] > 40 ? -12.f : 3.f; m.note(x[0], x[1], x[2], 0.9f, t); } } break;
    case 10: { // Acid Wire
        const int n[16] = {0, 0, 12, 0, 3, 0, 7, 10, 0, 12, 0, 7, 0, 3, 10, 12};
        for (int i = 0; i < 32; ++i) {
            if (i % 16 == 5 || i % 16 == 13) continue;
            const bool up = i % 16 == 2 || i % 16 == 7 || i % 16 == 11; t = {}; t.voices = 1; t.square = i >= 16 ? 0.0f : 0.15f; t.cut = 260 + 500 * (0.5f - 0.5f * std::cos(kTwoPi * i / 32));
            t.env = up ? 3800 : 1900; t.envDecay = up ? 9 : 14; t.reso = 7; t.decay = 5; t.drive = 2.2f; t.slideFrom = up ? -5 : 0; t.release = 0.015f; m.note(i * 0.25f, up ? 0.25f : 0.17f, 45.f + n[i % 16], 0.7f, t);
        } m.echo(0.75f, 0.2f, 2); break; }
    case 11:  // Funk Fingers
        t.voices = 1; t.square = 0.3f; t.cut = 260; t.env = 2600; t.envDecay = 17; t.reso = 1.6f; t.decay = 4; t.drive = 1.7f; t.release = 0.02f;
        { const float n[][3] = {{0, 0.4f, 0}, {0.75f, 0.15f, 12}, {1, 0.15f, 0}, {1.5f, 0.25f, 7}, {1.75f, 0.2f, 12}}, *e = nullptr; (void)e;
          for (int h = 0; h < 4; ++h) for (auto& x : n) m.note(h * 2 + x[0], x[1], (float)root[h] + x[2], x[2] == 12 ? 0.75f : 0.95f, t);
          m.note(7.5f, 0.2f, 33, 0.7f, t); m.note(7.75f, 0.2f, 35, 0.7f, t); } break;
    case 12:  // Dusk Rhodes
        t.fm = 1.3f; t.ratio = 1; t.fmDecay = 5; t.decay = 1.5f; t.release = 0.18f; t.attack = 0.002f;
        for (int h = 0; h < 4; ++h) { for (int q = 0; q < 4; ++q) { m.note(h * 2 + q * 0.02f, 1.35f, (float)ch[h][q], 0.3f, t); m.note(h * 2 + 1.5f + q * 0.01f, 0.4f, (float)ch[h][q], 0.2f, t); } }
        { LoopMaker::Tone b = t; b.ratio = 7; b.fm = 0.5f; b.fmDecay = 16; b.decay = 5; for (int h = 0; h < 4; ++h) m.note(h * 2.f, 0.6f, (float)ch[h][3] + 12, 0.07f, b); }
        { const float n[][2] = {{0.75f, 76}, {1, 79}, {3.25f, 72}, {5, 74}, {5.25f, 76}, {7, 71}}; for (auto& x : n) m.note(x[0], 0.45f, x[1], 0.2f, t); }
        m.room(0.45f, 1.4f, 3500); m.dust(0.7f, 6500); break;
    case 13:  // Rave Stabs: one minor chord moved in step with the key
        t.voices = 5; t.detune = 0.16f; t.square = 0.35f; t.cut = 700; t.env = 6500; t.envDecay = 9; t.reso = 1.3f; t.decay = 6; t.drive = 1.4f; t.width = 0.7f;
        { const float n[][2] = {{0, 0}, {0.75f, 0}, {1.5f, 0}, {2.5f, 1}, {3.25f, 1}, {4, 2}, {4.75f, 2}, {5.5f, 2}, {6.5f, 3}, {7, 3}, {7.5f, 3}}; for (auto& x : n) for (int q = 0; q < 4; ++q) m.note(x[0], 0.3f, (float)ch[(int)x[1]][q] + (q == 0 ? 0 : 12), 0.2f, t); }
        m.room(0.3f, 1.0f, 6000); break;
    case 14:  // String Swell
        t.voices = 5; t.detune = 0.14f; t.cut = 1900; t.env = 0; t.reso = 0.7f; t.attack = 0.35f; t.sustain = 1; t.release = 0.35f; t.vib = 0.07f; t.width = 0.7f;
        for (int h = 0; h < 4; ++h) for (int q = 0; q < 4; ++q) m.note(h * 2.f, 1.85f, (float)ch[h][q] + (q == 0 ? 0 : 12) , 0.16f, t);
        m.room(0.5f, 1.8f, 4500); break;
    case 15: { // Pluck Garden
        const int o[8] = {0, 2, 1, 3, 2, 0, 3, 1}; t.voices = 2; t.square = 0.5f; t.detune = 0.05f; t.cut = 350; t.env = 4200; t.envDecay = 22; t.decay = 9; t.reso = 1.8f; t.release = 0.05f;
        for (int i = 0; i < 32; ++i) if (i % 16 != 7 && i % 16 != 14) m.note(i * 0.25f, 0.24f, (float)ch[i / 8][o[i % 8]] + (i % 4 == 2 ? 24 : 12), i % 4 ? 0.3f : 0.42f, t);
        m.echo(0.75f, 0.33f, 3); m.room(0.2f, 0.9f); break; }
    case 16: { // Bell Tower: whole ratios, so the overtones stay in key
        const float n[][2] = {{0, 76}, {0.75f, 72}, {1.5f, 69}, {2, 77}, {2.75f, 72}, {3.5f, 69}, {4, 79}, {4.75f, 76}, {5.5f, 72}, {6, 74}, {6.5f, 71}, {7, 67}, {7.5f, 71}}; t.fm = 2.2f; t.ratio = 2; t.fmDecay = 4; t.decay = 2.4f; t.release = 0.5f; t.attack = 0.001f;
        for (auto& x : n) { m.note(x[0], 1, x[1], 0.34f, t); LoopMaker::Tone h = t; h.ratio = 4; h.fm = 1; h.decay = 6; m.note(x[0], 0.5f, x[1] + 12, 0.1f, h); }
        m.room(0.5f, 2.0f, 6500); break; }
    case 17:  // Vapor Pad: slow wide chords under a soft lead
        t.voices = 7; t.detune = 0.2f; t.square = 0.3f; t.cut = 500; t.env = 1500; t.envDecay = 1.6f; t.reso = 0.9f; t.attack = 0.06f; t.sustain = 0.8f; t.decay = 1; t.release = 0.3f; t.width = 0.9f; t.vib = 0.1f;
        for (int h = 0; h < 4; ++h) { for (int q = 0; q < 4; ++q) m.note(h * 2.f, 1.9f, (float)ch[h][q], 0.2f, t); m.note(h * 2.f, 1.9f, (float)root[h] + 12, 0.2f, t); }
        t = {}; t.fm = 0.6f; t.decay = 1.2f; t.release = 0.2f; t.attack = 0.03f; t.vib = 0.15f; { const float n[][3] = {{1, 0.9f, 76}, {3, 0.9f, 72}, {4.5f, 1.4f, 79}, {7, 0.9f, 74}}; for (auto& x : n) m.note(x[0], x[1], x[2], 0.2f, t); }
        m.room(0.5f, 2.0f, 3500); m.dust(0.3f, 7000); break;
    case 18: { // Vox Chops
        const float n[][4] = {{0, 0.4f, 69, 0}, {0.5f, 0.2f, 72, 1}, {1, 0.45f, 76, 0}, {1.75f, 0.2f, 72, 3}, {2, 0.4f, 69, 2}, {2.75f, 0.4f, 72, 0}, {3.5f, 0.4f, 77, 1}, {4, 0.6f, 76, 0}, {4.75f, 0.2f, 79, 1}, {5, 0.4f, 76, 3}, {5.75f, 0.2f, 72, 0}, {6, 0.4f, 74, 2}, {6.5f, 0.2f, 71, 0}, {7, 0.3f, 74, 1}, {7.5f, 0.4f, 71, 0}};
        for (auto& x : n) { m.voice(x[0], x[1], x[2], 0.9f, (int)x[3]); m.voice(x[0], x[1], x[2] - 12, 0.4f, (int)x[3]); }
        m.echo(0.75f, 0.28f, 2); m.room(0.35f, 1.1f, 6000); break; }
    default: { // Chip Lead
        t.voices = 1; t.square = 1; t.cut = 9000; t.env = 0; t.reso = 0.7f; t.decay = 3; t.sustain = 0.4f; t.release = 0.01f;
        const float n[][3] = {{0, 0.5f, 81}, {0.5f, 0.25f, 76}, {0.75f, 0.25f, 79}, {1, 0.5f, 81}, {1.5f, 0.5f, 84}, {2, 0.75f, 81}, {2.75f, 0.25f, 79}, {3, 0.5f, 77}, {3.5f, 0.5f, 76}, {4, 0.5f, 79}, {4.5f, 0.25f, 76}, {4.75f, 0.25f, 72}, {5, 0.5f, 76}, {5.5f, 0.5f, 79}, {6, 0.75f, 74}, {6.75f, 0.25f, 71}, {7, 0.5f, 74}, {7.5f, 0.5f, 79}};
        for (auto& x : n) { LoopMaker::Tone v = t; v.vib = x[1] > 0.45f ? 0.15f : 0; m.note(x[0], x[1] * 0.92f, x[2], 0.4f, v); }
        for (int i = 0; i < 64; ++i) { LoopMaker::Tone v = t; v.decay = 14; m.note(i * 0.125f, 0.11f, (float)ch[i / 16][i % 4] , 0.13f, v); }
        m.echo(0.5f, 0.22f, 2); break; }
    }
    float pk = 1e-6f; for (int i = 0; i < len; ++i) pk = std::max({pk, std::fabs(lp->L[(size_t)i]), std::fabs(lp->R[(size_t)i])});
    // even loudness: drums keep their peaks, sustained sounds don't get louder than them
    double e = 0; for (int i = 0; i < len; ++i) e += lp->L[(size_t)i] * lp->L[(size_t)i] + lp->R[(size_t)i] * lp->R[(size_t)i];
    const float rms = std::sqrt(float(e / (2 * len))) + 1e-6f, g = std::min(0.89f / pk, 0.19f / rms);
    for (int i = 0; i < len; ++i) { lp->L[(size_t)i] *= g; lp->R[(size_t)i] *= g; }
    return lp;
}

} // namespace sl
