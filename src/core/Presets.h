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
        // ---- 1.2. Loops: 0-5 the first six, 6 Jungle Rinse, 7 Trap Hats, 8 House Four, 9 Boom Bap, 10 Techno Pulse, 11 Electro Box, 12 Garage Skip,
        // 13 Shaker Sun, 14 Click Lab, 15 Sub Glide, 16 Acid Wire, 17 Funk Fingers, 18 Dusk Rhodes, 19 Rave Stabs, 20 String Swell, 21 Pluck Garden,
        // 22 Bell Tower, 23 Vapor Pad, 24 Vox Chops, 25 Chip Lead. "Repitch" is only used with drums: it moves the pitch with the tempo.
        P("Jungle Pressure", {6, 15, -1, -1}, {{"glitch", .4f}, {"density", .95f}, {"glue", .5f}, {"stretchMode", 0}}, 201),
        P("Rinse Out", {6, 0, 19, -1}, {{"glitch", .5f}, {"density", .9f}, {"b_reverbMix", .4f}}, 202),
        P("Trap Cathedral", {7, 22, 15, -1}, {{"glitch", .3f}, {"tighten", .15f}, {"b_reverbMix", .75f}, {"b_level", 1.1f}}, 203),
        P("Hat Machine", {7, -1, -1, -1}, {{"glitch", .8f}, {"seqRate", 2}, {"seqLength", 2}, {"tighten", .6f}, {"stretchMode", 0}}, 204),
        P("House Party", {8, 19, 17, -1}, {{"glitch", .2f}, {"density", .85f}, {"glue", .55f}}, 205),
        P("Deep Four", {8, 18, -1, -1}, {{"glitch", .15f}, {"swing", .2f}, {"b_reverbMix", .6f}, {"b_cutoff", 350}}, 206),
        P("Dusty Crates", {9, 18, 17, -1}, {{"swing", .3f}, {"glitch", .2f}, {"a_crush", .45f}, {"lowCut", 35}}, 207),
        P("Head Nodder", {9, -1, -1, -1}, {{"swing", .22f}, {"glitch", .15f}, {"density", .6f}, {"stretchMode", 0}, {"glue", .6f}}, 208),
        P("Warehouse", {10, 16, -1, -1}, {{"glitch", .35f}, {"density", .95f}, {"a_drive", .65f}, {"glue", .6f}}, 209),
        P("Rumble Room", {10, 15, 14, -1}, {{"glitch", .3f}, {"tighten", .5f}, {"b_reverbMix", .7f}}, 210),
        P("Electro Shock", {11, 25, -1, -1}, {{"glitch", .45f}, {"a_crush", .5f}, {"tighten", .55f}}, 211),
        P("Robot Boulevard", {11, 24, 15, -1}, {{"glitch", .35f}, {"density", .8f}, {"b_delayMix", .5f}}, 212),
        P("Garage Nights", {12, 24, 18, -1}, {{"swing", .3f}, {"glitch", .25f}, {"b_reverbMix", .45f}}, 213),
        P("Two Step Slice", {12, 15, -1, -1}, {{"swing", .35f}, {"glitch", .3f}, {"density", .75f}, {"glue", .5f}}, 214),
        P("Sunset Shakers", {13, 21, 18, -1}, {{"glitch", .15f}, {"density", .85f}, {"b_delayMix", .4f}, {"b_reverbMix", .55f}}, 215),
        P("Conga Scramble", {13, 0, -1, -1}, {{"glitch", .55f}, {"density", 1.f}, {"stretchMode", 0}}, 216),
        P("Click Surgery", {14, -1, -1, -1}, {{"glitch", .75f}, {"seqRate", 2}, {"seqLength", 2}, {"tighten", .8f}, {"master", 5}, {"b_delayMix", .6f}}, 217),
        P("Micro Garden", {14, 21, -1, -1}, {{"glitch", .4f}, {"tighten", .6f}, {"b_delayMix", .55f}}, 218),
        P("Sub Terrain", {15, 9, -1, -1}, {{"tighten", 0}, {"glitch", .2f}, {"density", .55f}, {"a_drive", .6f}}, 219),
        P("Acid Surgery", {16, -1, -1, -1}, {{"glitch", .5f}, {"density", 1.f}, {"a_drive", .7f}, {"a_cutoff", 3200}, {"a_reso", .55f}}, 220),
        P("Acid Jungle", {16, 6, -1, -1}, {{"glitch", .45f}, {"density", .95f}, {"b_delayMix", .35f}}, 221),
        P("Funk Splinters", {17, 5, 9, -1}, {{"swing", .22f}, {"glitch", .25f}, {"density", .8f}}, 222),
        P("Slap Happy", {17, 11, -1, -1}, {{"glitch", .35f}, {"tighten", .5f}, {"density", .9f}}, 223),
        P("Rhodes Alone", {18, -1, -1, -1}, {{"sliceMode", 2}, {"gridDiv", 1}, {"seqRate", 0}, {"glitch", .2f}, {"tighten", 0}, {"b_reverbMix", .7f}, {"lowCut", 40}}, 224),
        P("Late Night Loops", {18, 9, 22, -1}, {{"swing", .25f}, {"glitch", .2f}, {"density", .6f}, {"b_reverbMix", .6f}}, 225),
        P("Hands Up", {19, 10, -1, -1}, {{"glitch", .35f}, {"density", .95f}, {"glue", .6f}, {"keyLock", 3}}, 226),
        P("Stab Storm", {19, 6, 16, -1}, {{"glitch", .6f}, {"density", 1.f}, {"a_drive", .55f}}, 227),
        P("Silk Screens", {20, 21, -1, -1}, {{"sliceMode", 2}, {"gridDiv", 1}, {"seqRate", 0}, {"tighten", 0}, {"glitch", .2f}, {"b_reverbMix", .7f}}, 228),
        P("Film Cutter", {20, 15, 22, -1}, {{"sliceMode", 3}, {"sliceCount", 16}, {"glitch", .25f}, {"density", .6f}, {"tighten", .1f}, {"b_reverbMix", .8f}, {"keyLock", 6}}, 229),
        P("Pluck Patrol", {21, 8, -1, -1}, {{"glitch", .3f}, {"density", .9f}, {"b_delayMix", .5f}}, 230),
        P("Clock Tower", {22, 12, -1, -1}, {{"glitch", .25f}, {"density", .7f}, {"b_reverbMix", .65f}, {"keyLock", 11}}, 231),
        P("Vapor Trail", {23, 9, -1, -1}, {{"sliceMode", 2}, {"gridDiv", 1}, {"tighten", .05f}, {"glitch", .15f}, {"density", .5f}, {"b_reverbMix", .7f}, {"master", 2}}, 232),
        P("Mall Ghosts", {23, 24, 22, -1}, {{"sliceMode", 3}, {"sliceCount", 16}, {"seqRate", 0}, {"tighten", 0}, {"glitch", .3f}, {"b_reverbMix", .85f}, {"b_level", 1.1f}}, 233),
        P("Vox Popcorn", {24, 8, -1, -1}, {{"glitch", .55f}, {"density", .95f}, {"tighten", .6f}, {"b_delayMix", .5f}}, 234),
        P("Arcade Riot", {25, 11, 14, -1}, {{"glitch", .6f}, {"density", .95f}, {"a_crush", .6f}, {"tighten", .5f}}, 235),
        P("Everything Breaks", {6, 24, 16, 18}, {{"glitch", .5f}, {"density", .9f}, {"glue", .5f}}, 236),
        P("Init", {0, -1, -1, -1}, {{"glitch", 0}}, 1),
    };
    return v;
}

} // namespace sl
