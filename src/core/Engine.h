// SPLINTER by ECHOSCAPE — slice sequencer engine. Framework-free C++17, no allocation in process().
#pragma once
#include "Analysis.h"
#include <atomic>
#include <array>

namespace sl {

struct Step {
    bool on = false; int loop = 0, slice = 0, ratchet = 1, pitch = 0; bool reverse = false;
    float fade = 0; int split = 0, bus = 0; bool lock = false; float vel = 0.85f;
    uint32_t pack() const {
        auto q = [](float v, int mx) { return uint32_t(std::clamp(int(std::lround(v * mx)), 0, mx)); };
        return (on ? 1u : 0u) | (uint32_t(loop & 3) << 1) | (uint32_t(slice & 31) << 3) |
               (uint32_t(std::clamp(ratchet, 1, 4) - 1) << 8) | (uint32_t(std::clamp(pitch, -24, 24) + 32) << 10) |
               (reverse ? 1u << 16 : 0u) | (q(fade, 15) << 17) | (uint32_t(split & 3) << 21) |
               (uint32_t(bus & 3) << 23) | (lock ? 1u << 25 : 0u) | (q(vel, 15) << 26);
    }
    static Step unpack(uint32_t v) {
        Step s; s.on = v & 1u; s.loop = (v >> 1) & 3; s.slice = (v >> 3) & 31; s.ratchet = int((v >> 8) & 3) + 1;
        s.pitch = int((v >> 10) & 63) - 32; s.reverse = (v >> 16) & 1; s.fade = float((v >> 17) & 15) / 15.f;
        s.split = (v >> 21) & 3; s.bus = (v >> 23) & 3; s.lock = (v >> 25) & 1; s.vel = float((v >> 26) & 15) / 15.f;
        return s;
    }
};

struct Sequence {
    std::atomic<uint32_t> steps[kMaxSteps];
    Sequence() { for (auto& s : steps) s.store(0); }
    Step get(int i) const { return Step::unpack(steps[i].load(std::memory_order_relaxed)); }
    void set(int i, const Step& s) { steps[i].store(s.pack(), std::memory_order_relaxed); }
};

// What a pad corner does to the slice (or to the running sequence) while the pad is held
enum PadFx { fxNone = 0, fxRoll, fxReverse, fxOctUp, fxOctDown, fxBusA, fxBusB, kNumPadFx };

class Engine {
public:
    Sequence seq;
    // GUI feedback
    std::atomic<int> curStep{-1}, lastLoop{-1}, lastSlice{-1};
    std::atomic<uint32_t> triggerCount{0};
    std::atomic<float> meter{0}, playhead{0};   // playhead: position (0..1) inside last triggered slice's loop

    Engine() {
        const auto& d = paramDefs();
        for (int i = 0; i < kNumParams; ++i) params[i].store(d[i].def);
    }
    void setParam(int i, float v) { if (i >= 0 && i < kNumParams) params[i].store(v, std::memory_order_relaxed); }
    float getParam(int i) const { return params[i].load(std::memory_order_relaxed); }

    void setLoop(int i, LoopPtr p) { std::atomic_store(&loops[i], std::move(p)); }
    LoopPtr getLoop(int i) const { return std::atomic_load(&loops[i]); }

    void prepare(double sampleRate) {
        sr = float(sampleRate);
        for (auto& v : voices) v.active = false;
        for (auto& b : bus) b.init(sr);
        lastIdx = -1; glueEnv = 0; limEnv = 0;
        hpL.reset(); hpR.reset();
    }

    void noteOn(int note, float vel, int ch = 0) {
        Hold& h = holds[ch & 15]; h.held = true; h.note = note; h.vel = vel; armRoll(h);
        if (note >= 60) {
            if (heldCount < 16) { heldCh[heldCount] = ch & 15; held[heldCount++] = note; }
            transpose = note - 60;
            if (!seqActive() && !hostPlaying) { beat = 0; lastIdx = -1; }
            seqHeld = true;
        } else playSliceKey(note, vel, ch & 15);
    }
    void noteOff(int note, int ch = 0) {
        if (holds[ch & 15].note == note) holds[ch & 15].held = false;
        if (note >= 60) {
            for (int i = 0; i < heldCount; ++i) if (held[i] == note) { held[i] = held[--heldCount]; heldCh[i] = heldCh[heldCount]; break; }
            if (heldCount > 0) transpose = held[heldCount - 1] - 60; else seqHeld = false;
        } else for (auto& v : voices) if (v.active && v.keyNote == note) v.releasing = true;
    }
    void allNotesOff() { for (auto& h : holds) h.held = false; heldCount = 0; seqHeld = false; for (auto& v : voices) v.releasing = true; }
    void setTransport(bool playing, double ppq, double bpmIn) {
        if (bpmIn > 20 && bpmIn < 400) bpm = bpmIn;
        if (playing && !hostPlaying) lastIdx = -1;
        hostPlaying = playing; if (playing) beat = ppq;
    }
    double getBpm() const { return bpm; }
    bool holding(int ch) const { return holds[ch & 15].held; }
    double getBeat() const { return beat; }
    bool running() const { return seqActive(); }

    // ---- pad corners and the mod matrix (1.1). At their defaults the engine plays exactly as it did in 1.0. ----
    void setRollBeats(double b) { rollBeats = b; }
    void setPadFx(int ch, int fx, bool strike = false) {
        Hold& h = holds[ch & 15]; if (h.fx == fx) return;
        h.fx = fx; if (fx == fxRoll) armRoll(h);
        const bool back = fx == fxReverse; bool playing = false;
        for (auto& v : voices) if (v.active && !v.releasing && v.keyNote >= 0 && v.ch == (ch & 15)) {
            // turned round so early that there is hardly anything to play back: let it strike again from the other end
            if (back != (v.rev != v.baseRev) && v.played > (long long)(0.03f * sr) && v.pos < 0.1 * sr) { v.releasing = true; v.fadeOutLen = 0.004f * sr; continue; }
            applyFx(v, fx); playing = true;
        }
        // the finger slid into another corner after the slice had ended: strike it again, the new way
        if (strike && !playing && h.held && h.note < 60 && fx != fxRoll) playSliceKey(h.note, h.vel, ch & 15);
    }
    void setModPitch(float semis) {
        if (std::fabs(semis - modSemis) < 1e-4f) return;
        modSemis = semis; for (auto& v : voices) if (v.active) retune(v);
    }
    void setModSlice(float shift) { modSlice = shift; }      // -1..1: how far round the loop the sequence reaches for its slices
    void setModGain(float g) { gainTo = g; }

    // Map flat slice index (keyboard) -> (loop, slice)
    bool flatSlice(int flat, int& loopOut, int& sliceOut) const {
        for (int l = 0; l < kLoops; ++l) {
            auto lp = getLoop(l);
            if (!lp || getParam(loopIdx(l, lpOn)) < 0.5f) continue;
            if (flat < lp->numSlices()) { loopOut = l; sliceOut = flat; return true; }
            flat -= lp->numSlices();
        }
        return false;
    }

    // One-click pattern generator (message thread). Locked steps are kept.
    void roll(uint32_t seed, bool keepLocks = true);
    void audition(int loop, int slice) { pendingAudLoop.store(loop); pendingAudSlice.store(slice); }

    void process(float* outL, float* outR, int n);

private:
    struct Voice {
        bool active = false, releasing = false; LoopPtr loop;    // shared ptr keeps data alive (freed off-thread by owner)
        int loopIdx = 0, keyNote = -1; double pos = 0, start = 0, end = 0; float rate = 1, pitchRatio = 1, timeRatio = 1;
        bool rev = false, stretch = false, seqVoice = false; float gain = 1, env = 0, fadeOutLen = 0;
        int gate = 0, age = 0, busId = 0; long long played = 0;
        int ch = -1, baseBus = 0; bool baseRev = false; float basePitch = 1, srRatio = 1, semis = 0;      // for pad corners
        int ratchetLeft = 0, ratchetInterval = 0, ratchetCounter = 0; int ratchetGate = 0;
        double gPos[2]{}, gStart[2]{}; float gAge[2]{0.f, 0.5f};
    };
    struct Bus {
        float sr = 44100; SVF fL, fR; DelayLine dL, dR; DelayLine rv[4]; float rvLp[4]{}, rvLen[4]{}; float crushHold[2]{}; int crushCount = 0;
        void init(float s) { sr = s; dL.init(int(s * 2.f)); dR.init(int(s * 2.f));
            static const int ln[4] = {1557, 1617, 1491, 1422}; for (int i = 0; i < 4; ++i) { rvLen[i] = ln[i] * s / 44100.f; rv[i].init(int(rvLen[i]) + 8); rvLp[i] = 0; }
            fL.reset(); fR.reset(); }
    };

    std::atomic<float> params[kNumParams];
    LoopPtr loops[kLoops];
    Voice voices[16];
    Bus bus[2];
    float sr = 44100.f; double bpm = 120.0, beat = 0;
    bool hostPlaying = false, seqHeld = false, wasActive = false;
    struct Hold { bool held = false; int note = -1, fx = fxNone; float vel = 0; double wait = 0; long long grid = 0; };
    Hold holds[16];                                          // one per MIDI channel: with MPE every pad has its own
    int heldCh[16]{}; double rollBeats = 0.25; float modSemis = 0, modSlice = 0, gainNow = 1, gainTo = 1;
    int held[16]{}, heldCount = 0, transpose = 0;
    long long lastIdx = -1; int voiceAge = 0;
    struct Pending { int delay = -1; Step st; int stepSamples = 0; };
    Pending pend[8];
    std::atomic<int> pendingAudLoop{-1}, pendingAudSlice{-1};
    Rng rng{777};
    float glueEnv = 0, limEnv = 0; SVF hpL, hpR;

    float P(int i) const { return params[i].load(std::memory_order_relaxed); }
    bool seqActive() const { return seqHeld || hostPlaying; }

    Voice& allocVoice() {
        Voice* v = nullptr;
        for (auto& c : voices) if (!c.active) { v = &c; break; }
        if (!v) { v = &voices[0]; for (auto& c : voices) if (c.age < v->age) v = &c; }
        return *v;
    }
    Voice* startSlice(const Step& st, int stepSamples, bool seqVoice, int keyNote, float vel);
    void armRoll(Hold& h) { h.wait = rollBeats * 60.0 / bpm * sr; h.grid = (long long)std::floor(beat / rollBeats + 0.35); }
    void retune(Voice& v) {
        const float s = v.semis + modSemis;
        v.pitchRatio = s == 0 ? v.basePitch : v.basePitch * std::exp2(s / 12.f);
        if (!v.stretch) v.rate = v.timeRatio * v.pitchRatio * v.srRatio;
    }
    void applyFx(Voice& v, int fx) {
        const bool rev = v.baseRev != (fx == fxReverse);
        if (rev != v.rev) {
            const double len = v.end - v.start;
            // turned round while it plays: carry on from the same spot. Just struck: play it from the other end.
            if (v.played > (long long)(0.03f * sr)) {
                v.pos = std::max(0.0, len - 1 - v.pos);
                for (int g = 0; g < 2; ++g) { v.gStart[g] = std::max(0.0, len - 1 - v.gStart[g] - v.gPos[g]); v.gPos[g] = 0; }
            } else { v.pos = 0; for (int g = 0; g < 2; ++g) v.gStart[g] = v.gPos[g] = 0; }
            v.rev = rev;
        }
        v.busId = fx == fxBusA ? 1 : fx == fxBusB ? 2 : v.baseBus;
        const float s = fx == fxOctUp ? 12.f : fx == fxOctDown ? -12.f : 0.f;
        if (s != v.semis) { v.semis = s; retune(v); }
    }
    void playSliceKey(int note, float vel, int ch) {
        int l, s; if (!flatSlice(note - 36, l, s) || note < 36) return;
        Step st; st.on = true; st.loop = l; st.slice = s; st.vel = vel;
        if (Voice* v = startSlice(st, int(sr * 30), false, note, vel)) { v->ch = ch; if (holds[ch].fx != fxNone) applyFx(*v, holds[ch].fx); }
    }
    // a held pad in a Roll corner strikes its slice again and again, on the beat while the MPC plays
    void rollHolds() {
        for (int c = 0; c < 16; ++c) {
            Hold& h = holds[c]; if (!h.held || h.fx != fxRoll || h.note >= 60) continue;
            bool hit;
            if (hostPlaying) { const long long g = (long long)std::floor(beat / rollBeats); hit = g > h.grid || g < h.grid - 1; if (hit) h.grid = g; }
            else { hit = (h.wait -= 1.0) <= 0; if (hit) h.wait += rollBeats * 60.0 / bpm * sr; }
            if (!hit) continue;
            for (auto& v : voices) if (v.active && !v.releasing && v.keyNote >= 0 && v.ch == c) { v.releasing = true; v.fadeOutLen = 0.004f * sr; }
            playSliceKey(h.note, h.vel, c);
        }
    }
    inline float readLoop(const Loop& lp, double p, int ch) const {
        int i = int(p); if (i < 0 || i + 1 >= lp.length()) return 0.f;
        float f = float(p - i); const auto& b = ch ? lp.R : lp.L;
        return b[(size_t)i] + (b[(size_t)i + 1] - b[(size_t)i]) * f;
    }
};

// =====================================================================================
inline Engine::Voice* Engine::startSlice(const Step& st, int stepSamples, bool seqVoice, int keyNote, float vel) {
    LoopPtr lp = std::atomic_load(&loops[st.loop]);
    if (!lp || lp->numSlices() == 0 || P(loopIdx(st.loop, lpOn)) < 0.5f) return nullptr;
    int s = std::clamp(st.slice, 0, lp->numSlices() - 1);
    if (seqVoice && modSlice != 0) { const int c = lp->numSlices(); s = (((s + int(std::lround(modSlice * float(c - 1)))) % c) + c) % c; }
    if (seqVoice && P(gChoke) > 0.5f)
        for (auto& v : voices) if (v.active && v.seqVoice) { v.releasing = true; v.fadeOutLen = 0.004f * sr; }
    Voice& v = allocVoice();
    double a = lp->sliceStart[(size_t)s], b = lp->sliceEnd(s);
    if (st.split == 1) b = (a + b) * 0.5; else if (st.split == 2) a = (a + b) * 0.5;
    int keyLock = int(P(gKeyLock));
    float semis = float(st.pitch + int(P(loopIdx(st.loop, lpPitch))) + keyShift(*lp, keyLock - 1) + (seqVoice ? transpose : 0));
    if (seqVoice && P(gRandPitch) > 0 && rng.uni() < P(gRandPitch) * 0.5f) {
        static const int jumps[6] = {-12, -5, -7, 5, 7, 12}; semis += float(jumps[rng.next() % 6]);
    }
    v = Voice();
    v.active = true; v.loop = lp; v.loopIdx = st.loop; v.keyNote = keyNote; v.seqVoice = seqVoice;
    v.start = a; v.end = b; v.rev = st.reverse; v.pos = 0;
    v.pitchRatio = std::exp2(semis / 12.f);
    v.timeRatio = float(bpm / lp->bpm());
    float srRatio = float(lp->sampleRate / sr);
    v.stretch = int(P(gStretchMode)) == 1;
    v.rate = v.stretch ? v.timeRatio * srRatio : v.timeRatio * v.pitchRatio * srRatio;
    v.gain = vel * st.vel * P(loopIdx(st.loop, lpGain)) * 1.1f;
    v.busId = st.bus; v.age = ++voiceAge;
    v.baseBus = st.bus; v.baseRev = st.reverse; v.basePitch = v.pitchRatio; v.srRatio = srRatio; if (modSemis != 0) retune(v);
    // gate: slice natural length (in output samples) limited by tighten
    double natural = (b - a) / v.rate;
    int gate = int(natural);
    if (seqVoice) {
        float tight = P(gTighten);
        int tg = int(stepSamples * (1.f + (1.f - tight) * 3.f));
        gate = std::min(gate, tg);
        if (st.ratchet > 1) {
            v.ratchetLeft = st.ratchet - 1; v.ratchetInterval = stepSamples / st.ratchet; v.ratchetCounter = v.ratchetInterval;
            gate = std::min(gate, v.ratchetInterval);
        }
    }
    v.gate = std::max(gate, 64); v.ratchetGate = v.gate;
    v.fadeOutLen = std::max(0.003f * sr, st.fade * v.gate * 0.9f);
    v.env = st.fade > 0.05f ? 0.f : 1.f;
    lastLoop.store(st.loop); lastSlice.store(s); triggerCount.fetch_add(1);
    return &v;
}

inline void Engine::roll(uint32_t seed, bool keepLocks) {
    Rng r(seed * 2246822519u + 3);
    struct Cand { int loop, slice; float low, bright, energy; };
    std::vector<Cand> cands;
    for (int l = 0; l < kLoops; ++l) {
        auto lp = getLoop(l);
        if (!lp || getParam(loopIdx(l, lpOn)) < 0.5f) continue;
        for (int s = 0; s < lp->numSlices(); ++s)
            cands.push_back({l, s, lp->sliceLow[(size_t)s], lp->sliceBright[(size_t)s], lp->sliceEnergy[(size_t)s]});
    }
    if (cands.empty()) return;
    const int len = seqLengthSteps(int(getParam(gSeqLength)));
    const float density = getParam(gDensity), glitch = getParam(gGlitch);
    auto pickBy = [&](auto score) {
        float best = -1e9f; int bi = 0;
        for (int i = 0; i < (int)cands.size(); ++i) { float sc = score(cands[(size_t)i]) + r.uni() * 0.35f; if (sc > best) { best = sc; bi = i; } }
        return cands[(size_t)bi];
    };
    Step prev; bool havePrev = false;
    for (int i = 0; i < kMaxSteps; ++i) {
        Step old = seq.get(i);
        if (keepLocks && old.lock) { prev = old; havePrev = old.on; continue; }
        Step st;
        int pos16 = (i * 16 / std::max(len, 1)) % 16;
        bool down = pos16 % 4 == 0, back = pos16 == 4 || pos16 == 12;
        float pOn = down ? 0.95f : (pos16 % 2 == 0 ? 0.55f + density * 0.4f : density * 0.75f);
        st.on = r.uni() < pOn;
        if (st.on) {
            Cand c;
            if (pos16 == 0 || pos16 == 8) c = pickBy([](const Cand& k) { return k.low * 2.f + k.energy; });
            else if (back) c = pickBy([](const Cand& k) { return k.bright * 1.5f + k.energy - k.low; });
            else c = cands[r.next() % cands.size()];
            st.loop = c.loop; st.slice = c.slice;
            if (havePrev && r.uni() < glitch * 0.35f) { st.loop = prev.loop; st.slice = prev.slice; }     // stutter repeats
            if (r.uni() < glitch * 0.3f) st.ratchet = 2 + int(r.uni() * 3);
            if (r.uni() < glitch * 0.15f) st.reverse = true;
            if (r.uni() < glitch * 0.15f) { static const int pj[5] = {-12, -5, 5, 7, 12}; st.pitch = pj[r.next() % 5]; auto lp = getLoop(st.loop); if (lp && lp->keyRoot >= 0) st.pitch = st.pitch < 0 ? -12 : 12; }   // loops with notes only jump by octaves, which stays in key
            if (r.uni() < 0.2f) st.split = 1 + int(r.uni() * 2);
            if (r.uni() < 0.18f) st.bus = 1 + int(r.uni() * 2);
            if (r.uni() < 0.15f) st.fade = 0.3f + r.uni() * 0.6f;
            st.vel = down ? 1.f : 0.65f + r.uni() * 0.3f;
        }
        seq.set(i, st);
        prev = st; havePrev = st.on;
    }
}

inline void Engine::process(float* outL, float* outR, int n) {
    const double spb = 60.0 / bpm * sr;
    const bool active = seqActive();
    if (active && !wasActive && !hostPlaying) { beat = 0; lastIdx = -1; }
    if (!active && wasActive) for (auto& v : voices) if (v.seqVoice) v.releasing = true;
    wasActive = active;

    const int len = seqLengthSteps(int(P(gSeqLength)));
    const double stepBeats = seqRateBeats(int(P(gSeqRate)));
    const int stepSamples = int(stepBeats * spb);
    const float swing = P(gSwing), chance = P(gChance), nudge = P(gNudge);
    const float dry = P(gDry), master = std::pow(10.f, P(gMaster) / 20.f);
    hpL.set(P(gLowCut), 0.7f, sr); hpR.set(P(gLowCut), 0.7f, sr);
    const float glue = P(gGlue);
    const float glueAtt = std::exp(-1.f / (0.01f * sr)), glueRel = std::exp(-1.f / (0.15f * sr)), limRel = std::exp(-1.f / (0.12f * sr));

    // bus settings
    float xDrive[2], xCrush[2], bDM[2], bDF[2], bRM[2], bLvl[2], bDT[2]; int bFT[2], crushRate[2];
    static const double dd[4] = {0.5, 0.25, 1.0 / 3.0, 0.75};
    for (int b = 0; b < 2; ++b) {
        xDrive[b] = P(busIdx(b, bDrive)); xCrush[b] = P(busIdx(b, bCrush)); bFT[b] = int(P(busIdx(b, bFilterType)));
        float q = 0.6f + P(busIdx(b, bReso)) * 9.f;
        bus[b].fL.set(P(busIdx(b, bCutoff)), q, sr); bus[b].fR.set(P(busIdx(b, bCutoff)), q, sr);
        bDM[b] = P(busIdx(b, bDelayMix)); bDF[b] = P(busIdx(b, bDelayFb)); bRM[b] = P(busIdx(b, bReverbMix)); bLvl[b] = P(busIdx(b, bLevel));
        bDT[b] = float(std::min(dd[std::clamp(int(P(busIdx(b, bDelayDiv))), 0, 3)] * spb, double(sr) * 1.9));
        crushRate[b] = 1 + int(xCrush[b] * xCrush[b] * 24.f);
    }

    { int al = pendingAudLoop.exchange(-1), as = pendingAudSlice.load();
      if (al >= 0) { Step st; st.on = true; st.loop = al; st.slice = as; startSlice(st, int(sr * 10), false, -2, 0.9f); } }

    float pk = 0;
    bool rolling = false; for (auto& h : holds) rolling |= h.held && h.fx == fxRoll;
    const float gainInc = (gainTo - gainNow) / float(std::max(n, 1)); const bool gained = gainNow != 1.f || gainTo != 1.f;
    for (int i = 0; i < n; ++i) {
        if (rolling) rollHolds();
        // ---- sequencer ----
        if (active) {
            long long idx = (long long)std::floor(beat / stepBeats);
            double frac = beat / stepBeats - double(idx);
            if (idx != lastIdx && ((idx & 1) == 0 || frac >= swing * 0.5)) {
                lastIdx = idx;
                int pos = int((idx < 0 ? 0 : idx) % len);
                curStep.store(pos);
                Step st = seq.get(pos);
                if (heldCount > 0) switch (holds[heldCh[heldCount - 1]].fx) {      // the corner of the pad that runs the sequence
                    case fxRoll:    st.ratchet = std::max(st.ratchet, std::clamp(int(std::lround(stepBeats / rollBeats)), 2, 4)); break;
                    case fxReverse: st.reverse = !st.reverse; break;
                    case fxOctUp:   st.pitch += 12; break;
                    case fxOctDown: st.pitch -= 12; break;
                    case fxBusA:    st.bus = 1; break;
                    case fxBusB:    st.bus = 2; break;
                    default: break;
                }
                if (st.on && rng.uni() < chance) {
                    int delay = nudge > 0 ? int(rng.uni() * nudge * 0.03f * sr) : 0;
                    for (auto& p : pend) if (p.delay < 0) { p.delay = delay; p.st = st; p.stepSamples = stepSamples; break; }
                }
            }
        }
        for (auto& p : pend) if (p.delay >= 0 && p.delay-- == 0) { startSlice(p.st, p.stepSamples, true, -1, 1.f); p.delay = -1; }

        // ---- voices ----
        float dL = 0, dR = 0, sL[2] = {0, 0}, sR[2] = {0, 0};
        for (auto& v : voices) {
            if (!v.active) continue;
            const Loop& lp = *v.loop;
            if (v.ratchetLeft > 0 && --v.ratchetCounter <= 0) {   // ratchet retrigger
                v.ratchetLeft--; v.ratchetCounter = v.ratchetInterval; v.pos = 0; v.played = 0; v.gate = v.ratchetGate; v.env = 1; v.releasing = false;
                v.gAge[0] = 0; v.gAge[1] = 0.5f;
            }
            double sliceLen = v.end - v.start;
            float l = 0, r = 0;
            if (!v.stretch) {
                double p = v.rev ? v.end - 1 - v.pos : v.start + v.pos;
                if (v.pos < sliceLen) { l = readLoop(lp, p, 0); r = readLoop(lp, p, 1); }
                v.pos += v.rate;
            } else {
                const float glen = 0.045f * sr;
                for (int g = 0; g < 2; ++g) {
                    v.gAge[g] += 1.f / glen;
                    if (v.gAge[g] >= 1.f) { v.gAge[g] -= 1.f; v.gStart[g] = v.pos; v.gPos[g] = 0; }
                    double rel = v.gStart[g] + v.gPos[g];
                    if (rel < sliceLen) {
                        double p = v.rev ? v.end - 1 - rel : v.start + rel;
                        float w = std::sin(kPi * v.gAge[g]); w *= w;
                        l += readLoop(lp, p, 0) * w; r += readLoop(lp, p, 1) * w;
                    }
                    v.gPos[g] += v.pitchRatio * (lp.sampleRate / sr);
                }
                v.pos += v.rate;
            }
            // envelope: short fade-in, fade-out over the end of the gate
            v.played++;
            if (v.env < 1.f && !v.releasing) v.env = std::min(1.f, v.env + 1.f / (0.002f * sr));
            long long remain = (long long)v.gate - v.played;
            float g = v.env;
            if (v.releasing) { v.env -= 1.f / std::max(v.fadeOutLen, 16.f); g = std::max(0.f, v.env); if (v.env <= 0) v.active = false; }
            else if (v.keyNote < 0 && remain < v.fadeOutLen) { g *= std::max(0.f, float(remain) / v.fadeOutLen); if (remain <= 0 && v.ratchetLeft == 0) v.active = false; }
            if (v.pos >= sliceLen + 2 && v.ratchetLeft == 0) v.active = false;
            l *= g * v.gain; r *= g * v.gain;
            if (v.busId == 0) { dL += l; dR += r; } else { sL[v.busId - 1] += l; sR[v.busId - 1] += r; }
            if (!v.active) v.loop.reset();   // refcount drop only; owner retires memory off-thread
        }

        // ---- FX buses ----
        float L = dL * dry, R = dR * dry;
        for (int b = 0; b < 2; ++b) {
            Bus& B = bus[b];
            float x = sL[b], y = sR[b];
            if (xDrive[b] > 0.001f) { float d = 1.f + xDrive[b] * 8.f; x = fastTanh(x * d) / fastTanh(d * 0.5f) * 0.5f; y = fastTanh(y * d) / fastTanh(d * 0.5f) * 0.5f; }
            if (xCrush[b] > 0.001f) {
                if (++B.crushCount >= crushRate[b]) { B.crushCount = 0; B.crushHold[0] = x; B.crushHold[1] = y; }
                float steps = std::exp2(16.f - xCrush[b] * 12.f);
                x = std::round(B.crushHold[0] * steps) / steps; y = std::round(B.crushHold[1] * steps) / steps;
            }
            B.fL.tick(x); B.fR.tick(y);
            x = bFT[b] == 0 ? B.fL.lp : (bFT[b] == 1 ? B.fL.bp * 1.5f : B.fL.hp);
            y = bFT[b] == 0 ? B.fR.lp : (bFT[b] == 1 ? B.fR.bp * 1.5f : B.fR.hp);
            float el = B.dL.read(bDT[b]), er = B.dR.read(bDT[b]);
            B.dL.push(x + er * bDF[b]); B.dR.push(y + el * bDF[b]);
            x += el * bDM[b]; y += er * bDM[b];
            // small FDN reverb
            float in = (x + y) * 0.5f, o[4];
            for (int k = 0; k < 4; ++k) { float d = B.rv[k].read(B.rvLen[k]); B.rvLp[k] += (d - B.rvLp[k]) * 0.6f; o[k] = B.rvLp[k]; }
            float s = (o[0] + o[1] + o[2] + o[3]) * 0.5f;
            for (int k = 0; k < 4; ++k) B.rv[k].push(in * 0.4f + (o[k] - s) * 0.82f);
            x += (o[0] + o[2]) * bRM[b]; y += (o[1] + o[3]) * bRM[b];
            L += x * bLvl[b]; R += y * bLvl[b];
        }
        // ---- master: low cut, glue, limiter ----
        hpL.tick(L); hpR.tick(R); L = hpL.hp; R = hpR.hp;
        float e = std::max(std::fabs(L), std::fabs(R));
        glueEnv = e > glueEnv ? e + (glueEnv - e) * glueAtt : e + (glueEnv - e) * glueRel;
        float thr = 0.5f - glue * 0.35f;
        float gg = glueEnv > thr ? std::pow(thr / glueEnv, glue * 0.6f) : 1.f;
        L *= gg * (1.f + glue * 0.6f) * master; R *= gg * (1.f + glue * 0.6f) * master;
        if (gained) { gainNow += gainInc; L *= gainNow; R *= gainNow; }
        float p2 = std::max(std::fabs(L), std::fabs(R));
        limEnv = p2 > limEnv ? p2 : p2 + (limEnv - p2) * limRel;
        float lg = limEnv > 0.92f ? 0.92f / limEnv : 1.f;
        L = fastTanh(L * lg); R = fastTanh(R * lg);
        if (!std::isfinite(L) || !std::isfinite(R)) L = R = 0;
        outL[i] = L; outR[i] = R; pk = std::max(pk, p2);
        beat += 1.0 / spb;
    }
    gainNow = gainTo;
    meter.store(pk);
    if (!active) curStep.store(-1);
    // playhead for GUI: progress of most recent voice in its loop
    for (auto& v : voices) if (v.active && v.age == voiceAge && v.loop) {
        double p = v.rev ? v.end - std::min(v.pos, v.end - v.start) : v.start + std::min(v.pos, v.end - v.start);
        playhead.store(float(p / std::max(1, v.loop->length())));
    }
}

} // namespace sl
