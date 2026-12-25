// SPLINTER for the MPC (standalone) by ECHOSCAPE - slice sequencer instrument.
//
// The engine (src/core) is the same framework-free code as the desktop JUCE build. This file wraps it
// for the MPC Plugin Builder SDK:
//   * the core parameter table becomes MPC parameters (same ids, ranges and skews);
//   * loading, analysis, slicing and ROLL run on a background worker thread, never in process();
//   * loop sources: the 6 built-in loops, or any WAV in these folders at the root of an MPC drive:
//         Splinter Loops/   Loops/   Samples/      (sub-folders are fine)
//   * presets: the 12 factory presets plus .splinter files (exported from the desktop Splinter, audio
//     embedded) in <drive>/Splinter Presets/ or the plugin's Content/Presets/;
//   * the step editor: pick a step (tap it on the PERFORM page) and edit on / slice / loop / ratchet /
//     pitch / reverse / fade / split / bus / lock;
//   * MIDI: pads from C1 (36) play slices; hold C3 (60) or higher to run the sequence (transposed);
//     the sequence also follows the MPC transport.

#include "mpc_plugin.h"
#include "dsp/wav.h"
#include "core/Presets.h"
#include "PresetLib.h"
#include "Vis.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <thread>

using namespace sl;

namespace {

constexpr int kEmbedded = 4095;          // "Loop X Sound" value for audio that came embedded in a .splinter preset
constexpr int kNumBuiltIn = 6;
constexpr int kWaveCols = 32;
const char* const kStepSplit[3] = { "Full", "1st Half", "2nd Half" };
const char* const kStepBus[3] = { "Dry", "Bus A", "Bus B" };
const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

int b64val (char c)
{
    if (c >= 'A' && c <= 'Z') return c - 'A';
    if (c >= 'a' && c <= 'z') return c - 'a' + 26;
    if (c >= '0' && c <= '9') return c - '0' + 52;
    if (c == '+') return 62;
    if (c == '/') return 63;
    return -1;
}
std::vector<uint8_t> b64decode (const std::string& s)
{
    std::vector<uint8_t> out;
    out.reserve (s.size() * 3 / 4);
    int buf = 0, bits = 0;
    for (char c : s)
    {
        const int v = b64val (c);
        if (v < 0) continue;
        buf = (buf << 6) | v; bits += 6;
        if (bits >= 8) { bits -= 8; out.push_back ((uint8_t) ((buf >> bits) & 0xFF)); }
    }
    return out;
}
std::string attr (const std::string& tag, const std::string& name)
{
    const std::string key = " " + name + "=\"";
    const size_t a = tag.find (key);
    if (a == std::string::npos) return std::string();
    const size_t b = tag.find ('"', a + key.size());
    return b == std::string::npos ? std::string() : tag.substr (a + key.size(), b - a - key.size());
}

} // namespace

class Splinter : public mpc::Plugin
{
public:
    Splinter() : mpc::Plugin (makeInfo())
    {
        // Preset first: a project restores parameters in index order, so a preset change lands before the rest
        pPreset = addParam (mpc::intParam ("preset", "Preset", 1, 4096, 1));
        pRoll = addParam (mpc::boolParam ("roll", "Roll", false));
        pReroll = addParam (mpc::boolParam ("reroll", "Re-Roll", false));
        // the core table, unchanged
        const auto& defs = paramDefs();
        kSl = numParams();
        for (const auto& d : defs)
        {
            switch (d.type)
            {
                case PType::Float: addParam (mpc::floatParam (keep (d.id), keep (d.name), d.min, d.max, d.def, "", 2, d.skew)); break;
                case PType::Choice: addParam (mpc::choiceParam (keep (d.id), keep (d.name), d.choices, (int) d.def)); break;
                case PType::Bool: addParam (mpc::boolParam (keep (d.id), keep (d.name), d.def > 0.5f)); break;
                case PType::Int: addParam (mpc::intParam (keep (d.id), keep (d.name), (int) d.min, (int) d.max, (int) d.def)); break;
            }
        }
        for (int s = 0; s < kLoops; ++s)
        {
            const std::string L (1, char ('A' + s));
            pSrc[s] = addParam (mpc::intParam (keep ("loop" + L + "_src"), keep ("Loop " + L + " Sound"), 0, kEmbedded, s == 0 ? 1 : 0));
            auto p = mpc::intParam (keep ("loop" + L + "_info"), keep ("Loop " + L + " Info"), 0, 999, 0);
            p.automatable = false;
            pInfo[s] = addParam (p);
        }
        // step editor
        pEdit = addParam (mpc::intParam ("edit_step", "Edit Step", 1, kMaxSteps, 1));
        pStOn = addParam (mpc::boolParam ("st_on", "Step On", false));
        pStLoop = addParam (mpc::choiceParam ("st_loop", "Step Loop", { "A", "B", "C", "D" }, 0));
        pStSlice = addParam (mpc::intParam ("st_slice", "Step Slice", 1, kMaxSlices, 1));
        pStRatchet = addParam (mpc::intParam ("st_ratchet", "Step Ratchet", 1, 4, 1));
        pStPitch = addParam (mpc::intParam ("st_pitch", "Step Pitch", -24, 24, 0, "st"));
        pStRev = addParam (mpc::boolParam ("st_rev", "Step Reverse", false));
        pStFade = addParam (mpc::floatParam ("st_fade", "Step Fade", 0.0f, 1.0f, 0.0f, "", 2));
        pStSplit = addParam (mpc::choiceParam ("st_split", "Step Split", { kStepSplit, kStepSplit + 3 }, 0));
        pStBus = addParam (mpc::choiceParam ("st_bus", "Step Bus", { kStepBus, kStepBus + 3 }, 0));
        pStLock = addParam (mpc::boolParam ("st_lock", "Step Lock", false));
        pStVel = addParam (mpc::floatParam ("st_vel", "Step Velocity", 0.0f, 1.0f, 0.85f, "", 2));
        // performance
        pStrip = addParam (mpc::floatParam ("xy_strip", "XY Strip", 0.0f, 1.0f, 0.0f, "", 3));
        pStripPath = addParam (mpc::choiceParam ("strip_path", "Strip Path", { "Diagonal", "Cutoff", "Delay", "Orbit", "Zig-Zag" }, 0));
        pView = addParam (mpc::choiceParam ("view_loop", "View Loop", { "Auto", "A", "B", "C", "D" }, 0));
        // visualizers (display only)
        auto vis = [&] (const std::string& id, const std::string& name, int steps)
        {
            std::vector<std::string> v; for (int i = 0; i < steps; ++i) v.push_back (std::to_string (i));
            auto p = mpc::choiceParam (keep (id), keep (name), v, 0); p.automatable = false; return addParam (p);
        };
        pVisStep = vis ("vis_step_1", "Vis Step 1", 9);
        for (int i = 1; i < kMaxSteps; ++i) vis ("vis_step_" + std::to_string (i + 1), "Vis Step " + std::to_string (i + 1), 9);
        pVisLoop = vis ("vis_loop_1", "Vis Loop 1", 8);
        for (int i = 1; i < kLoops; ++i) vis ("vis_loop_" + std::to_string (i + 1), "Vis Loop " + std::to_string (i + 1), 8);
        pVisWave = vis ("vis_wave_1", "Vis Wave 1", 12);
        for (int i = 1; i < kWaveCols; ++i) vis ("vis_wave_" + std::to_string (i + 1), "Vis Wave " + std::to_string (i + 1), 12);
        pVisMark = vis ("vis_mark_1", "Vis Mark 1", 2);
        for (int i = 1; i < kWaveCols; ++i) vis ("vis_mark_" + std::to_string (i + 1), "Vis Mark " + std::to_string (i + 1), 2);
        pVisHead = vis ("vis_head", "Vis Head", kWaveCols + 1);
        pVisViewed = vis ("vis_viewed", "Vis Viewed", 5);
        pVisSpec = vis ("vis_spec_1", "Vis Spec 1", 12);
        for (int b = 1; b < vis::Spectrum::kBands; ++b) vis ("vis_spec_" + std::to_string (b + 1), "Vis Spec " + std::to_string (b + 1), 12);
        pVisOut = vis ("vis_out", "Vis Out", 16);
        for (int& v : lastVis) v = -1;

        presets.scan ({ "Splinter Presets" }, { ".splinter" });
        mpc::log ("Splinter: %d preset files", presets.size());
        std::vector<float> init;
        for (int i = 0; i < numParams(); ++i) init.push_back (get (i));
        addProgram ("Init", init);
        applyPresetIndex (0);                              // Riot Chop, so it plays the moment it opens
        {   // ...and load + slice + roll it right now, so the first note already sounds
            std::lock_guard<std::mutex> l (workMutex);
            for (int s = 0; s < kLoops; ++s)
            {
                const int v = getInt (pSrc[s]);
                if (v > 0 && v <= kNumBuiltIn) { auto lp = makeBuiltIn (v - 1, 44100.0); analyseLoop (*lp, lp->beats); setSourceLocked (s, lp, v, std::string()); }
                else setSourceLocked (s, nullptr, 0, std::string());
            }
            for (int i = 0; i < kNumParams; ++i) engine.setParam (i, get (kSl + i));
            engine.roll (presetSeed.exchange (0), false);
            srcDirty.store (0);
            syncEditor();
        }
        worker = std::thread ([this] { workerLoop(); });
    }

    ~Splinter() override
    {
        { std::lock_guard<std::mutex> l (wakeMutex); quit = true; }
        wake.notify_all();
        if (worker.joinable()) worker.join();
    }

    void prepare (double sampleRate, int) override
    {
        sr = sampleRate;
        engine.prepare (sampleRate);
        spec.prepare (sr); mOut[0].prepare (sr); mOut[1].prepare (sr); clock.prepare (sr);
    }

    void reset() override
    {
        engine.allNotesOff();
        clock.holdFor (sr, 3.0);
    }

    void process (mpc::ProcessContext& ctx) override
    {
        if (ctx.numOutputs < 2) return;
        const int n = ctx.numFrames;
        float* L = ctx.outputs[0];
        float* R = ctx.outputs[1];
        applyStrip();
        if (editorDirty.exchange (false)) syncEditor();
        if (getBool (pRoll)) set (pRoll, 0.0f);
        if (getBool (pReroll)) set (pReroll, 0.0f);
        for (int i = 0; i < kNumParams; ++i) engine.setParam (i, get (kSl + i));
        const auto& t = ctx.transport;
        engine.setTransport (t.valid && t.playing, t.ppqValid ? t.ppqPos : 0.0, (t.valid && t.tempoValid) ? t.bpm : 120.0);
        int pos = 0;
        for (int e = 0; e < ctx.numMidiEvents; ++e)
        {
            const auto& ev = ctx.midi[e];
            const int at = std::clamp (ev.sampleOffset, 0, n);
            if (at > pos) { engine.process (L + pos, R + pos, at - pos); pos = at; }
            const int st = ev.data[0] & 0xF0;
            if (st == 0x90 && ev.data[2] > 0) engine.noteOn (ev.data[1], ev.data[2] / 127.0f);
            else if (st == 0x80 || st == 0x90) engine.noteOff (ev.data[1]);
            else if (st == 0xB0 && (ev.data[1] == 120 || ev.data[1] == 123)) engine.allNotesOff();
        }
        if (pos < n) engine.process (L + pos, R + pos, n - pos);
        for (int i = 0; i < n; ++i) { mOut[0].push (L[i]); mOut[1].push (R[i]); spec.push (L[i], R[i]); }
        if (clock.tick (n)) updateVisuals();
    }

    void parameterChanged (int index, float plain) override
    {
        if (index == pPreset)
        {
            if (! applying) applyPresetIndex ((int) std::lround (plain) - 1);
            return;
        }
        if (index == pRoll || index == pReroll)
        {
            if (plain >= 0.5f) { rollReq.store (index == pRoll ? 1 : 2); poke(); }
            return;
        }
        for (int s = 0; s < kLoops; ++s)
            if (index == pSrc[s]) { srcDirty.fetch_or (1u << s); poke(); return; }
        if (index == kSl + gSliceMode || index == kSl + gSliceSens || index == kSl + gSliceCount || index == kSl + gGridDiv) { sliceDirty.store (true); poke(); return; }
        for (int s = 0; s < kLoops; ++s)
            if (index == kSl + loopIdx (s, lpBeats) || index == kSl + loopIdx (s, lpOn)) { sliceDirty.store (true); poke(); return; }
        if (index == pEdit) { if (! syncing.load()) syncEditor(); return; }
        if (index >= pStOn && index <= pStVel && ! syncing.load()) writeEditor();
    }

    bool formatValue (int index, float plain, std::string& out) override
    {
        if (index == pPreset) { out = presetLabel ((int) std::lround (plain) - 1); return true; }
        for (int s = 0; s < kLoops; ++s)
        {
            if (index == pSrc[s]) { out = sourceLabel (s, (int) std::lround (plain)); return true; }
            if (index == pInfo[s]) { std::lock_guard<std::mutex> l (infoMutex); out = info[s].empty() ? "-" : info[s]; return true; }
        }
        if (index == pStSlice) { out = std::to_string ((int) std::lround (plain)); return true; }
        if (index == pStRatchet) { out = "x" + std::to_string ((int) std::lround (plain)); return true; }
        return false;
    }

    // state: sequence + embedded audio + the file each slot came from (so a re-sorted folder still finds it)
    void saveExtraState (std::vector<uint8_t>& out) override
    {
        std::lock_guard<std::mutex> l (workMutex);
        out.assign ({ 'S', 'P', 'L', '1' });
        auto put32 = [&] (uint32_t v) { out.insert (out.end(), (const uint8_t*) &v, (const uint8_t*) &v + 4); };
        for (int i = 0; i < kMaxSteps; ++i) put32 (engine.seq.steps[i].load());
        for (int s = 0; s < kLoops; ++s)
        {
            const std::string path = srcPath[s];
            put32 ((uint32_t) path.size()); out.insert (out.end(), path.begin(), path.end());
            const auto& lp = source[s];
            const bool emb = lp && srcKind[s] == kEmbedded;
            put32 (emb ? (uint32_t) lp->length() : 0u);
            if (emb)
            {
                put32 ((uint32_t) lp->sampleRate);
                const std::string nm = lp->name; put32 ((uint32_t) nm.size()); out.insert (out.end(), nm.begin(), nm.end());
                for (int i = 0; i < lp->length(); ++i)
                {
                    const int16_t a = (int16_t) std::clamp ((int) (lp->L[(size_t) i] * 32767.0f), -32767, 32767);
                    const int16_t b = (int16_t) std::clamp ((int) (lp->R[(size_t) i] * 32767.0f), -32767, 32767);
                    out.insert (out.end(), (const uint8_t*) &a, (const uint8_t*) &a + 2);
                    out.insert (out.end(), (const uint8_t*) &b, (const uint8_t*) &b + 2);
                }
            }
        }
    }
    void loadExtraState (const uint8_t* d, size_t size) override
    {
        std::lock_guard<std::mutex> l (workMutex);
        clock.holdFor (sr, 3.0);
        rollReq.store (0); presetSeed.store (0);          // the saved sequence wins over any pending roll
        lastStrip = get (pStrip);
        if (size < 4 + 4 * kMaxSteps || std::memcmp (d, "SPL1", 4) != 0) return;
        size_t at = 4;
        auto get32 = [&] (uint32_t& v) { if (at + 4 > size) return false; std::memcpy (&v, d + at, 4); at += 4; return true; };
        for (int i = 0; i < kMaxSteps; ++i) { uint32_t v = 0; get32 (v); engine.seq.steps[i].store (v); }
        for (int s = 0; s < kLoops; ++s)
        {
            uint32_t len = 0;
            if (! get32 (len) || at + len > size) break;
            const std::string path ((const char*) d + at, len); at += len;
            uint32_t frames = 0;
            if (! get32 (frames)) break;
            if (frames > 0)
            {
                uint32_t rate = 44100, nl = 0;
                get32 (rate); get32 (nl);
                if (at + nl > size) break;
                auto lp = std::make_shared<Loop>();
                lp->name.assign ((const char*) d + at, nl); at += nl;
                if (at + (size_t) frames * 4 > size) break;
                lp->sampleRate = rate; lp->L.resize (frames); lp->R.resize (frames);
                for (uint32_t i = 0; i < frames; ++i)
                {
                    int16_t a, b; std::memcpy (&a, d + at, 2); std::memcpy (&b, d + at + 2, 2); at += 4;
                    lp->L[i] = a / 32767.0f; lp->R[i] = b / 32767.0f;
                }
                analyseLoop (*lp, 0);
                setSourceLocked (s, lp, kEmbedded, std::string());
                applying = true; set (pSrc[s], (float) kEmbedded); applying = false;
                srcDirty.fetch_and (~(1u << s));
            }
            else if (! path.empty())
            {
                pendingPath[s] = path;                    // the worker re-finds the file by path
                srcDirty.fetch_or (1u << s);
            }
        }
        editorDirty.store (false);                        // the restored editor fields stay as saved
        poke();
    }

    // for the offline tests
    int presetsCount() const { return presets.size(); }
    uint32_t triggers() const { return engine.triggerCount.load(); }
    void importForTest (const std::string& f) { std::lock_guard<std::mutex> l (workMutex); applySplinterFileLocked (f); }
    std::string infoForTest (int s) { std::string o; formatValue (pInfo[s], 0, o); return o; }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "Splinter";
        info.vendor = "ECHOSCAPE";
        info.uniqueId = MPC_FOURCC ('E', 'S', 'p', 'l');
        info.version = 1000;
        info.isInstrument = true;
        info.numInputs = 0;
        info.numOutputs = 2;
        info.tailSamples = 44100 * 4;
        return info;
    }

    std::vector<std::unique_ptr<std::string>> strings;
    const char* keep (const std::string& s) { strings.push_back (std::make_unique<std::string> (s)); return strings.back()->c_str(); }

    // ------------------------------------------------------------ presets
    int numPresets() const { return (int) factoryPresets().size() + presets.size(); }
    std::string presetLabel (int i) const
    {
        const int nf = (int) factoryPresets().size();
        const int n = numPresets();
        i = ((i % n) + n) % n;
        if (i < nf) return std::to_string (i + 1) + " " + factoryPresets()[(size_t) i].name;
        return std::to_string (i + 1) + " " + plib::stem (presets.files[(size_t) (i - nf)]);
    }
    void applyPresetIndex (int i)
    {
        const int nf = (int) factoryPresets().size(), n = numPresets();
        i = ((i % n) + n) % n;
        if (i < nf) applyFactory (factoryPresets()[(size_t) i]);
        else
        {
            std::lock_guard<std::mutex> l (workMutex);
            pendingSplinterFile = presets.files[(size_t) (i - nf)];
            poke();
        }
    }
    void applyFactory (const PresetData& p)
    {
        applying = true;
        const auto& defs = paramDefs();
        for (int i = 0; i < kNumParams; ++i)
        {
            auto it = p.values.find (defs[(size_t) i].id);
            set (kSl + i, it != p.values.end() ? it->second : defs[(size_t) i].def);
        }
        for (int s = 0; s < kLoops; ++s) set (pSrc[s], (float) (p.builtIn[(size_t) s] >= 0 ? p.builtIn[(size_t) s] + 1 : 0));
        applying = false;
        presetSeed.store (p.seed);
        poke();
    }

    // a desktop .splinter file: JUCE ValueTree XML with PARAM children, a sequence and LOOP elements
    void applySplinterFileLocked (const std::string& path)
    {
        std::vector<uint8_t> bytes;
        if (! mpc::readFile (path, bytes)) return;
        const std::string x (bytes.begin(), bytes.end());
        const size_t root = x.find ("<SPLINTER");
        if (root == std::string::npos) return;
        const auto& defs = paramDefs();
        applying = true;
        size_t at = root;
        while ((at = x.find ("<PARAM ", at)) != std::string::npos)
        {
            const size_t e = x.find ('>', at);
            const std::string tag = x.substr (at, e - at);
            const std::string id = attr (tag, "id"), v = attr (tag, "value");
            for (int i = 0; i < kNumParams; ++i) if (defs[(size_t) i].id == id) { set (kSl + i, (float) std::atof (v.c_str())); break; }
            at = e;
        }
        const size_t re = x.find ('>', root);
        const std::string rootTag = x.substr (root, re - root);
        const std::string seqStr = attr (rootTag, "sequence");
        if (! seqStr.empty())
        {
            const char* s = seqStr.c_str();
            for (int i = 0; i < kMaxSteps && *s; ++i) { char* end = nullptr; const unsigned long v = std::strtoul (s, &end, 10); if (end == s) break; engine.seq.steps[i].store ((uint32_t) v); s = end; }
        }
        at = root;
        bool had[kLoops] {};
        while ((at = x.find ("<LOOP", at)) != std::string::npos)
        {
            const size_t e = x.find ('>', at);
            const std::string tag = x.substr (at, e - at);
            at = e;
            const int s = std::atoi (attr (tag, "slot").c_str());
            if (s < 0 || s >= kLoops || attr (tag, "empty") == "1") continue;
            had[s] = true;
            if (! attr (tag, "builtIn").empty()) { set (pSrc[s], (float) (std::clamp (std::atoi (attr (tag, "builtIn").c_str()), 0, kNumBuiltIn - 1) + 1)); continue; }
            const std::vector<uint8_t> pcm = b64decode (attr (tag, "audio"));
            if (pcm.size() < 1024) continue;
            auto lp = std::make_shared<Loop>();
            lp->sampleRate = std::atof (attr (tag, "sampleRate").c_str());
            if (lp->sampleRate < 8000) lp->sampleRate = 44100;
            lp->name = attr (tag, "name");
            const size_t frames = pcm.size() / 4;
            lp->L.resize (frames); lp->R.resize (frames);
            for (size_t i = 0; i < frames; ++i)
            {
                const int16_t a = (int16_t) (pcm[4 * i] | (pcm[4 * i + 1] << 8)), b = (int16_t) (pcm[4 * i + 2] | (pcm[4 * i + 3] << 8));
                lp->L[i] = a / 32767.0f; lp->R[i] = b / 32767.0f;
            }
            analyseLoop (*lp, 0);
            set (pSrc[s], (float) kEmbedded);
            setSourceLocked (s, lp, kEmbedded, std::string());
            srcDirty.fetch_and (~(1u << s));
        }
        for (int s = 0; s < kLoops; ++s) if (! had[s]) set (pSrc[s], 0.0f);
        applying = false;
        presetSeed.store (0); rollReq.store (0);          // keep the preset's own sequence
        editorDirty.store (true);
    }

    // ------------------------------------------------------------ loop sources
    std::string sourceLabel (int s, int v) const
    {
        if (v <= 0) return "Off";
        if (v <= kNumBuiltIn) return builtInNames()[(size_t) v - 1];
        if (v == kEmbedded) { std::lock_guard<std::mutex> l (infoMutex); return srcName[s].empty() ? "Embedded" : srcName[s]; }
        std::lock_guard<std::mutex> l (infoMutex);
        const int k = v - kNumBuiltIn - 1;
        if (! scanned) return "Scanning...";
        if (k < 0 || k >= (int) userFiles.size()) return "-";
        return plib::stem (userFiles[(size_t) k]);
    }

    std::shared_ptr<Loop> loadUserWav (const std::string& path)
    {
        dsp::WavData w;
        if (! dsp::loadWav (path, w) || w.numFrames() < 256) return nullptr;
        auto lp = std::make_shared<Loop>();
        lp->sampleRate = w.sampleRate;
        const size_t len = std::min (w.numFrames(), (size_t) (w.sampleRate * 30.0));
        lp->L.assign (w.channels[0].begin(), w.channels[0].begin() + (long) len);
        const auto& rc = w.channels[w.numChannels() > 1 ? 1 : 0];
        lp->R.assign (rc.begin(), rc.begin() + (long) len);
        lp->name = plib::stem (path);
        analyseLoop (*lp, 0);
        return lp;
    }

    void setSourceLocked (int s, std::shared_ptr<Loop> lp, int kind, const std::string& path)
    {
        source[s] = std::move (lp);
        srcKind[s] = kind;
        srcPath[s] = path;
        { std::lock_guard<std::mutex> l (infoMutex); srcName[s] = source[s] ? source[s]->name : std::string(); }
        installSlicedLocked (s);
    }

    void installSlicedLocked (int s)
    {
        if (auto old = engine.getLoop (s)) graveyard.push_back (old);
        if (! source[s]) { engine.setLoop (s, nullptr); updateInfo (s); return; }
        auto lp = std::make_shared<Loop> (*source[s]);
        const float beats = get (kSl + loopIdx (s, lpBeats));
        if (beats > 0) lp->beats = beats;
        sliceLoop (*lp, getInt (kSl + gSliceMode), get (kSl + gSliceSens), getInt (kSl + gSliceCount), gridDivBeats (getInt (kSl + gGridDiv)));
        engine.setLoop (s, lp);
        updateInfo (s);
        waveDirty.store (true);
    }

    void updateInfo (int s)
    {
        auto lp = engine.getLoop (s);
        std::string t;
        if (lp)
        {
            char b[96];
            const std::string key = lp->keyRoot < 0 ? "drums" : std::string (kNoteNames[lp->keyRoot % 12]) + (lp->keyMinor ? " min" : " maj");
            std::snprintf (b, sizeof b, "%.0f beats  %.0f BPM  %s  %d slices", lp->beats, lp->bpm(), key.c_str(), lp->numSlices());
            t = b;
        }
        { std::lock_guard<std::mutex> l (infoMutex); info[s] = t; }
        if (t == pubInfo[s]) return;                      // the label's value never changes; ask the MPC to re-read its text
        pubInfo[s] = t;
        requestDisplayUpdate();
    }

    // ------------------------------------------------------------ the worker
    void poke() { wake.notify_all(); }

    void workerLoop()
    {
        {   // first job: find the user's loops (can take a moment on a full drive)
            std::vector<std::string> files;
            const std::string drive = plib::driveRoot();
            plib::find (mpc::contentPath ("Loops"), { ".wav" }, files);
            if (! drive.empty()) for (const char* f : { "Splinter Loops", "Loops", "Samples" }) plib::find (drive + "/" + f, { ".wav" }, files);
            std::lock_guard<std::mutex> l (infoMutex);
            userFiles = std::move (files); scanned = true;
            srcDirty.fetch_or (0xF);
        }
        while (true)
        {
            {
                std::unique_lock<std::mutex> lk (wakeMutex);
                wake.wait_for (lk, std::chrono::milliseconds (40));
                if (quit) return;
            }
            std::lock_guard<std::mutex> l (workMutex);
            if (! pendingSplinterFile.empty()) { const std::string f = pendingSplinterFile; pendingSplinterFile.clear(); applySplinterFileLocked (f); }
            const uint32_t dirty = srcDirty.exchange (0);
            for (int s = 0; s < kLoops; ++s)
            {
                if (! (dirty & (1u << s))) continue;
                const int v = getInt (pSrc[s]);
                if (! pendingPath[s].empty())                       // restoring a project: find the file by path
                {
                    const std::string want = pendingPath[s]; pendingPath[s].clear();
                    int k = -1;
                    { std::lock_guard<std::mutex> il (infoMutex); for (size_t i = 0; i < userFiles.size(); ++i) if (userFiles[i] == want) k = (int) i; }
                    if (k >= 0) { applying = true; set (pSrc[s], (float) (k + kNumBuiltIn + 1)); applying = false; if (auto lp = loadUserWav (want)) { setSourceLocked (s, lp, k + kNumBuiltIn + 1, want); continue; } }
                }
                if (v == srcKind[s] && v != kEmbedded && source[s]) continue;     // already loaded
                if (v <= 0) setSourceLocked (s, nullptr, 0, std::string());
                else if (v <= kNumBuiltIn) { auto lp = makeBuiltIn (v - 1, 44100.0); analyseLoop (*lp, lp->beats); setSourceLocked (s, lp, v, std::string()); }
                else if (v == kEmbedded) { if (! source[s]) setSourceLocked (s, nullptr, 0, std::string()); }
                else
                {
                    std::string path;
                    { std::lock_guard<std::mutex> il (infoMutex); const int k = v - kNumBuiltIn - 1; if (k >= 0 && k < (int) userFiles.size()) path = userFiles[(size_t) k]; }
                    auto lp = path.empty() ? nullptr : loadUserWav (path);
                    setSourceLocked (s, lp, lp ? v : 0, lp ? path : std::string());
                }
            }
            if (sliceDirty.exchange (false))
            {
                char h[160];
                std::snprintf (h, sizeof h, "%d %.3f %d %d %.0f %.0f %.0f %.0f", getInt (kSl + gSliceMode), get (kSl + gSliceSens), getInt (kSl + gSliceCount), getInt (kSl + gGridDiv),
                               get (kSl + loopIdx (0, lpBeats)), get (kSl + loopIdx (1, lpBeats)), get (kSl + loopIdx (2, lpBeats)), get (kSl + loopIdx (3, lpBeats)));
                if (sliceHash != h) { sliceHash = h; for (int s = 0; s < kLoops; ++s) installSlicedLocked (s); }
                waveDirty.store (true);
            }
            const uint32_t seed = presetSeed.exchange (0);
            const int req = rollReq.exchange (0);
            if (seed || req)
            {
                for (int i = 0; i < kNumParams; ++i) engine.setParam (i, get (kSl + i));
                rng = rng * 1664525u + 1013904223u + (uint32_t) std::chrono::steady_clock::now().time_since_epoch().count();
                engine.roll (seed ? seed : rng, req == 2);
                editorDirty.store (true);
            }
            graveyard.erase (std::remove_if (graveyard.begin(), graveyard.end(), [] (const LoopPtr& p) { return p.use_count() <= 1; }), graveyard.end());
        }
    }

    // ------------------------------------------------------------ step editor
    void syncEditor()
    {
        const Step st = engine.seq.get (std::clamp (getInt (pEdit) - 1, 0, kMaxSteps - 1));
        syncing.store (true);
        set (pStOn, st.on ? 1.0f : 0.0f); set (pStLoop, (float) st.loop); set (pStSlice, (float) (st.slice + 1));
        set (pStRatchet, (float) st.ratchet); set (pStPitch, (float) st.pitch); set (pStRev, st.reverse ? 1.0f : 0.0f);
        set (pStFade, st.fade); set (pStSplit, (float) std::min (st.split, 2)); set (pStBus, (float) std::min (st.bus, 2));
        set (pStLock, st.lock ? 1.0f : 0.0f); set (pStVel, st.vel);
        syncing.store (false);
    }
    void writeEditor()
    {
        Step st;
        st.on = getBool (pStOn); st.loop = getInt (pStLoop); st.slice = getInt (pStSlice) - 1; st.ratchet = getInt (pStRatchet);
        st.pitch = getInt (pStPitch); st.reverse = getBool (pStRev); st.fade = get (pStFade); st.split = getInt (pStSplit);
        st.bus = getInt (pStBus); st.lock = getBool (pStLock); st.vel = get (pStVel);
        engine.seq.set (std::clamp (getInt (pEdit) - 1, 0, kMaxSteps - 1), st);
    }

    // ------------------------------------------------------------ XY strip: X = Bus A cutoff, Y = Bus B delay
    void applyStrip()
    {
        const float s = get (pStrip);
        if (s == lastStrip) return;
        lastStrip = s;
        const int px = kSl + busIdx (0, bCutoff), py = kSl + busIdx (1, bDelayMix);
        float x = getNormalised (px), y = getNormalised (py);
        const float a = 2.0f * 3.14159265f * s;
        switch (getInt (pStripPath))
        {
            case 0: x = s; y = s; break;
            case 1: x = s; break;
            case 2: y = s; break;
            case 3: x = 0.5f + 0.45f * std::sin (a); y = 0.5f - 0.45f * std::cos (a); break;
            default: { x = s; const float t = std::fmod (s * 4.0f, 2.0f); y = t < 1.0f ? t : 2.0f - t; break; }
        }
        setNormalised (px, std::clamp (x, 0.0f, 1.0f)); setNormalised (py, std::clamp (y, 0.0f, 1.0f));
    }

    // ------------------------------------------------------------ visuals
    void show (int index, int value, int slot) { if (lastVis[slot] != value) { lastVis[slot] = value; set (index, (float) value); } }
    void updateVisuals()
    {
        const int len = seqLengthSteps (getInt (kSl + gSeqLength));
        const int cur = engine.curStep.load();
        for (int i = 0; i < kMaxSteps; ++i)
        {
            const Step st = engine.seq.get (i);
            const int v = i >= len ? 8 : (st.on ? 1 : 0) + (i == cur ? 2 : 0) + (st.lock ? 4 : 0);
            show (pVisStep + i, v, i);
        }
        const uint32_t tc = engine.triggerCount.load();
        const int ll = engine.lastLoop.load();
        if (tc != lastTrig) { lastTrig = tc; if (ll >= 0 && ll < kLoops) loopFlash[ll] = 7; }
        for (int s = 0; s < kLoops; ++s) { show (pVisLoop + s, loopFlash[s], 32 + s); if (loopFlash[s] > 0) --loopFlash[s]; }
        // waveform of the viewed loop, with its slice points and the playhead
        int view = getInt (pView) - 1;
        if (view < 0) view = ll >= 0 ? ll : 0;
        if (view != lastView) { lastView = view; waveDirty.store (true); }
        show (pVisViewed, view + 1, 36);
        if (waveDirty.exchange (false))
        {
            auto lp = engine.getLoop (view);
            for (int c = 0; c < kWaveCols; ++c)
            {
                int lvl = 0, mark = 0;
                if (lp && ! lp->overview.empty())
                {
                    const size_t o = lp->overview.size();
                    float pk = 0;
                    for (size_t k = c * o / kWaveCols; k < (c + 1) * o / kWaveCols; ++k) pk = std::max (pk, lp->overview[k]);
                    lvl = vis::step (pk, 12);
                    for (int sl = 0; sl < lp->numSlices(); ++sl)
                        if ((int) ((long long) lp->sliceStart[(size_t) sl] * kWaveCols / std::max (1, lp->length())) == c) mark = 1;
                }
                show (pVisWave + c, lvl, 37 + c);
                show (pVisMark + c, mark, 69 + c);
            }
        }
        const bool headHere = ll == view && engine.curStep.load() >= 0;
        show (pVisHead, headHere ? 1 + std::clamp ((int) (engine.playhead.load() * kWaveCols), 0, kWaveCols - 1) : 0, 101);
        for (int b = 0; b < vis::Spectrum::kBands; ++b) show (pVisSpec + b, spec.band (b, 12), 102 + b);
        show (pVisOut, vis::level (std::max (mOut[0].env, mOut[1].env), -48.0f, 16), 114);
        spec.flush(); mOut[0].flush(); mOut[1].flush();
    }

    // params
    int kSl = 0, pPreset, pRoll, pReroll, pSrc[kLoops], pInfo[kLoops], pEdit, pStOn, pStLoop, pStSlice, pStRatchet, pStPitch, pStRev, pStFade,
        pStSplit, pStBus, pStLock, pStVel, pStrip, pStripPath, pView;
    int pVisStep, pVisLoop, pVisWave, pVisMark, pVisHead, pVisViewed, pVisSpec, pVisOut;
    // engine + sources (sources and the graveyard belong to the worker, under workMutex)
    Engine engine;
    double sr = 44100;
    std::shared_ptr<Loop> source[kLoops];
    int srcKind[kLoops] {};
    std::string srcPath[kLoops], pendingPath[kLoops], srcName[kLoops], info[kLoops], pubInfo[kLoops], sliceHash, pendingSplinterFile;
    std::vector<LoopPtr> graveyard;
    std::vector<std::string> userFiles;
    bool scanned = false, quit = false;
    std::atomic<bool> applying { false }, syncing { false }, editorDirty { true }, sliceDirty { false }, waveDirty { true };
    std::atomic<uint32_t> srcDirty { 0xF }, presetSeed { 0 };
    std::atomic<int> rollReq { 0 };
    uint32_t rng = 0x5eed, lastTrig = 0;
    int loopFlash[kLoops] {}, lastView = -1;
    float lastStrip = 0;
    mutable std::mutex infoMutex;
    std::mutex workMutex, wakeMutex;
    std::condition_variable wake;
    std::thread worker;
    plib::Library presets;
    // visuals
    vis::Spectrum spec;
    vis::Meter mOut[2];
    vis::Clock clock;
    int lastVis[128];
};

MPC_PLUGIN_ENTRY (Splinter)
