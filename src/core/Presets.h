// SPLINTER — factory presets: built-in loops per slot + settings + a roll seed (deterministic pattern)
#pragma once
#include "Engine.h"
#include <map>

namespace sl {

struct PresetData {
    std::string name;
    std::array<int, kLoops> builtIn{{-1, -1, -1, -1}};   // built-in loop id per slot (-1 = keep/none)
    std::map<std::string, float> values;
    uint32_t seed = 1;
};

inline const std::vector<PresetData>& factoryPresets() {
    static std::vector<PresetData> v;
    if (!v.empty()) return v;
    auto P = [](std::string n, std::array<int, kLoops> b, std::map<std::string, float> vals, uint32_t seed) {
        for (int l = 0; l < kLoops; ++l) vals["loop" + std::string(1, char('A' + l)) + "_on"] = b[(size_t)l] >= 0 ? 1.f : 0.f;
        return PresetData{n, b, vals, seed}; };
    v = {
        P("Riot Chop", {0, -1, -1, -1}, {{"glitch", .45f}, {"a_crush", .4f}}, 11),
        P("Prism Flip", {1, 0, -1, -1}, {{"keyLock", 1}, {"glitch", .3f}, {"b_reverbMix", .45f}}, 23),
        P("Halo Stutter", {2, 4, -1, -1}, {{"sliceMode", 2}, {"glitch", .6f}, {"b_delayMix", .6f}, {"tighten", .6f}}, 5),
        P("Reese Mangle", {3, 0, -1, -1}, {{"a_drive", .8f}, {"a_cutoff", 2500}, {"glitch", .5f}, {"glue", .5f}}, 42),
        P("Dust Diggers", {5, 1, -1, -1}, {{"stretchMode", 0}, {"swing", .25f}, {"a_crush", .55f}, {"lowCut", 40}}, 77),
        P("Glass Rain", {4, -1, -1, -1}, {{"seqLength", 2}, {"seqRate", 2}, {"randPitch", .4f}, {"b_reverbMix", .7f}}, 9),
        P("Four Loop Frenzy", {0, 1, 2, 3}, {{"glitch", .55f}, {"density", .9f}, {"keyLock", 1}}, 101),
        P("Chopped Halo", {2, -1, -1, -1}, {{"sliceMode", 3}, {"sliceCount", 16}, {"randPitch", .35f}, {"b_delayMix", .5f}}, 64),
        P("Tight Breaks", {0, 5, -1, -1}, {{"tighten", .85f}, {"density", 1.f}, {"glitch", .25f}, {"glue", .6f}}, 31),
        P("Half-Time Haze", {2, 1, -1, -1}, {{"seqRate", 0}, {"b_reverbMix", .8f}, {"b_level", 1.2f}, {"tighten", 0}}, 15),
        P("Ratchet Riot", {0, 3, -1, -1}, {{"glitch", .95f}, {"a_crush", .5f}, {"nudge", .2f}}, 88),
        P("Swing Keys", {1, 5, -1, -1}, {{"swing", .4f}, {"stretchMode", 0}, {"glitch", .2f}}, 56),
    };
    return v;
}

} // namespace sl
