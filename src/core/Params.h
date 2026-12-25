// SPLINTER by ECHOSCAPE — parameter table (framework independent)
#pragma once
#include <string>
#include <vector>

namespace sl {

constexpr int kLoops = 4;
constexpr int kMaxSlices = 32;
constexpr int kMaxSteps = 32;

enum class PType { Float, Choice, Bool, Int };
struct ParamDef {
    std::string id, name; PType type; float min, max, def, skew; std::vector<std::string> choices;
};

enum GlobalParam {
    gMaster, gDry, gSwing, gChance, gNudge, gRandPitch, gTighten, gGlitch, gDensity,
    gSeqLength, gSeqRate, gChoke, gStretchMode, gKeyLock,
    gSliceMode, gSliceSens, gSliceCount, gGridDiv, gLowCut, gGlue,
    gNumGlobals
};
enum BusParam { bDrive, bCrush, bFilterType, bCutoff, bReso, bDelayMix, bDelayFb, bDelayDiv, bReverbMix, bLevel, bNumBusParams };
enum LoopParam { lpOn, lpGain, lpBeats, lpPitch, lpNumLoopParams };

constexpr int kBusBase = gNumGlobals;
constexpr int kLoopBase = kBusBase + 2 * bNumBusParams;
constexpr int kNumParams = kLoopBase + kLoops * lpNumLoopParams;
inline int busIdx(int bus, int p) { return kBusBase + bus * bNumBusParams + p; }
inline int loopIdx(int loop, int p) { return kLoopBase + loop * lpNumLoopParams + p; }

inline const std::vector<std::string>& keyNames() {
    static const std::vector<std::string> v = {"Off", "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return v;
}
inline int seqLengthSteps(int c) { static const int t[3] = {8, 16, 32}; return t[(c < 0 || c > 2) ? 1 : c]; }
inline double seqRateBeats(int c) { static const double t[4] = {0.5, 0.25, 0.125, 1.0 / 6.0}; return t[(c < 0 || c > 3) ? 1 : c]; }
inline double gridDivBeats(int c) { static const double t[4] = {1.0, 0.5, 0.25, 0.125}; return t[(c < 0 || c > 3) ? 2 : c]; }

inline const std::vector<ParamDef>& paramDefs() {
    static std::vector<ParamDef> d;
    if (!d.empty()) return d;
    auto F = [](std::string id, std::string n, float a, float b, float df, float sk = 1.f) { return ParamDef{id, n, PType::Float, a, b, df, sk, {}}; };
    auto C = [](std::string id, std::string n, std::vector<std::string> c, int df) { return ParamDef{id, n, PType::Choice, 0, float(c.size() - 1), float(df), 1, c}; };
    auto B = [](std::string id, std::string n, bool df) { return ParamDef{id, n, PType::Bool, 0, 1, df ? 1.f : 0.f, 1, {}}; };
    auto I = [](std::string id, std::string n, int a, int b, int df) { return ParamDef{id, n, PType::Int, float(a), float(b), float(df), 1, {}}; };
    d = {
        F("master", "Master", -24, 6, 0),
        F("dry", "Dry Level", 0, 1, 0.85f),
        F("swing", "Swing", 0, 0.6f, 0),
        F("chance", "Chance", 0, 1, 1),
        F("nudge", "Nudge", 0, 1, 0),
        F("randPitch", "Random Pitch", 0, 1, 0),
        F("tighten", "Tighten", 0, 1, 0.3f),
        F("glitch", "Glitch", 0, 1, 0.35f),
        F("density", "Density", 0, 1, 0.8f),
        C("seqLength", "Steps", {"8", "16", "32"}, 1),
        C("seqRate", "Rate", {"1/8", "1/16", "1/32", "1/16T"}, 1),
        B("choke", "Choke", true),
        C("stretchMode", "Time Mode", {"Repitch", "Stretch"}, 1),
        C("keyLock", "Key", keyNames(), 0),
        C("sliceMode", "Slice Mode", {"Transient", "RMS", "Grid", "Fixed"}, 0),
        F("sliceSens", "Sensitivity", 0, 1, 0.55f),
        I("sliceCount", "Slice Count", 2, 32, 16),
        C("gridDiv", "Grid", {"1/4", "1/8", "1/16", "1/32"}, 2),
        F("lowCut", "Low Cut", 20, 400, 20, 0.4f),
        F("glue", "Glue", 0, 1, 0.3f),
    };
    for (int b = 0; b < 2; ++b) {
        std::string p = b == 0 ? "a_" : "b_", n = b == 0 ? "Bus A " : "Bus B ";
        bool A = b == 0;
        std::vector<ParamDef> bd = {
            F(p + "drive", n + "Drive", 0, 1, A ? 0.45f : 0.1f),
            F(p + "crush", n + "Crush", 0, 1, A ? 0.35f : 0.f),
            C(p + "filterType", n + "Filter", {"Low Pass", "Band Pass", "High Pass"}, A ? 0 : 2),
            F(p + "cutoff", n + "Cutoff", 40, 20000, A ? 6000.f : 500.f, 0.25f),
            F(p + "reso", n + "Resonance", 0, 1, 0.25f),
            F(p + "delayMix", n + "Delay", 0, 1, A ? 0.1f : 0.45f),
            F(p + "delayFb", n + "Delay Feedback", 0, 0.95f, A ? 0.3f : 0.55f),
            C(p + "delayDiv", n + "Delay Time", {"1/8", "1/16", "1/8T", "3/16"}, A ? 1 : 3),
            F(p + "reverbMix", n + "Reverb", 0, 1, A ? 0.1f : 0.5f),
            F(p + "level", n + "Level", 0, 1.5f, 0.9f),
        };
        d.insert(d.end(), bd.begin(), bd.end());
    }
    for (int l = 0; l < kLoops; ++l) {
        std::string p = "loop" + std::string(1, char('A' + l)) + "_", n = "Loop " + std::string(1, char('A' + l)) + " ";
        std::vector<ParamDef> ld = {
            B(p + "on", n + "On", l == 0),
            F(p + "gain", n + "Gain", 0, 1.5f, 1.f),
            I(p + "beats", n + "Beats", 0, 32, 0),
            I(p + "pitch", n + "Pitch", -12, 12, 0),
        };
        d.insert(d.end(), ld.begin(), ld.end());
    }
    return d;
}

} // namespace sl
