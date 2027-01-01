// 1.2: presets as programs, the LOAD page, what the XY pad moves, and projects that keep their own edits.
//   g++ -std=c++17 -O2 -I<sdk>/framework -Isrc tests/load_test.cpp -o load_test -lpthread -ldl && ./load_test
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <functional>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>
#include <dlfcn.h>
#include "mpc_plugin.h"
#include "dsp/wav.h"
#include "dsp/mpe.h"
#define private public
#define protected public
#include "../src/Splinter.cpp"
#undef private
#undef protected

static int bad = 0;
static void check (bool ok, const std::string& what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what.c_str()); std::fflush (stdout); bad += ! ok; }
static void nap (int ms) { std::this_thread::sleep_for (std::chrono::milliseconds (ms)); }
static void sh (const std::string& c) { if (std::system (c.c_str())) std::printf ("FAIL %s\n", c.c_str()), ++bad; }

static const int kSlow = std::getenv ("SLOW") ? std::atoi (std::getenv ("SLOW")) : 1;      // for an emulator
struct Rig
{
    Splinter p; double ppq = 0; bool playing = false; double rms = 0, peak = 0;
    Rig (bool on = true) { p.prepare (44100, 256); nap (100 * kSlow); if (on) run (4); }
    void run (int blocks)
    {
        static float L[256], R[256]; float* o[2] = { L, R }; double e = 0; peak = 0;
        for (int b = 0; b < blocks; ++b)
        {
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = 256; c.sampleRate = 44100;
            c.transport.valid = c.transport.ppqValid = c.transport.tempoValid = true; c.transport.playing = playing; c.transport.bpm = 120; c.transport.ppqPos = ppq;
            p.process (c);
            for (int i = 0; i < 256; ++i) { if (! std::isfinite (L[i])) { std::puts ("FAIL bad sample"); std::exit (1); } e += L[i] * L[i]; peak = std::max (peak, (double) std::fabs (L[i])); }
            if (playing) ppq += 256 * 2.0 / 44100;
        }
        rms = std::sqrt (e / (blocks * 256.0));
    }
    void wait (int ms) { for (int i = 0; i < ms; i += 20) { run (2); nap (20 * kSlow); } }
    void tap (int t) { p.set (p.pTap, (float) t); wait (250); }
    std::string text (int i) { return p.displayText (i); }
    std::string row (int r) { return text (p.pWords + Splinter::wRow + r); }
    void open (const std::string& n) { for (int pg = 0; pg < 9; ++pg) { for (int r = 0; r < kRows; ++r) if (row (r) == n) { tap (tRow + r); return; } tap (tNext); } check (false, "found " + n); }
    std::vector<uint32_t> seq() { std::vector<uint32_t> v; for (auto& s : p.engine.seq.steps) v.push_back (s.load()); return v; }
    std::vector<uint8_t> save() { return p.internalSaveState(); }
    void nudge() { const float was = p.getNormalised (0); p.setNormalised (0, 1); p.setNormalised (0, 0); p.setNormalised (0, was); }      // what the MPC does each time it prepares
};

int main()
{
    sh ("rm -rf /tmp/spl && mkdir -p '/tmp/spl/plug' '/tmp/spl/media/My SSD/Breaks/Old' '/tmp/spl/media/USB/Splinter Loops' /tmp/spl/media/acvs-x/hidden '/tmp/spl/media/My SSD/Splinter Presets'");
    sh ("ffmpeg -v error -y -f lavfi -i 'sine=220:d=4' -af 'tremolo=4:0.9' '/tmp/spl/media/My SSD/Breaks/Dusty 90bpm.wav' && ffmpeg -v error -y -f lavfi -i 'sine=330:d=5.333' -af 'tremolo=3:0.9' '/tmp/spl/media/My SSD/Breaks/Dusty 2 90bpm.wav' "
        "&& ffmpeg -v error -y -f lavfi -i 'sine=440:d=3' '/tmp/spl/media/My SSD/Breaks/Tone.mp3' && ffmpeg -v error -y -f lavfi -i 'sine=550:d=2' '/tmp/spl/media/USB/Splinter Loops/Mine.wav'");
    for (int i = 0; i < 23; ++i) sh ("cp '/tmp/spl/media/USB/Splinter Loops/Mine.wav' '/tmp/spl/media/My SSD/Breaks/Old/Hit " + std::to_string (100 + i) + ".wav'");
    sh ("head -c 3000 /dev/urandom > '/tmp/spl/media/My SSD/Breaks/Broken.wav'; echo x > '/tmp/spl/media/acvs-x/hidden/a'");
    setenv ("MPC_PLUGIN_FOLDER", "/tmp/spl/plug", 1); setenv ("SPLINTER_TEST_MEDIA", "/tmp/spl/media", 1);

    {   // ---- presets
        Rig r; auto& p = r.p; const int nf = (int) factoryPresets().size();
        check (p.numPrograms() == nf && nf == 49, "the preset browser lists " + std::to_string (p.numPrograms()) + " presets");
        std::set<std::string> names; bool fits = true; for (int i = 0; i < nf; ++i) { names.insert (p.programName (i)); fits &= std::string (p.programName (i)).size() <= 24; }
        check ((int) names.size() == nf && fits, "every name is different and fits");
        const auto before = r.seq(); p.setProgram (12); r.wait (400);
        check (r.text (p.pPreset) == "13 Jungle Pressure" && r.text (p.pSrc[0]) == "Jungle Rinse" && r.seq() != before, "picking one loads it: " + r.text (p.pPreset));
        const auto fresh = r.seq(); p.set (p.pEdit, 3); r.wait (60); p.set (p.pStPitch, 7); p.set (p.kSl + gSwing, 0.5f); r.wait (60); const auto edited = r.seq();
        check (edited != fresh, "a step was edited");
        r.nudge(); r.wait (400); check (r.seq() == edited && p.get (p.kSl + gSwing) == 0.5f, "the MPC's nudge of parameter 0 leaves the edit alone");
        p.set (p.pRoll, 1); r.wait (100); const auto rolled = r.seq(); p.set (p.pReroll, 1); r.wait (300); check (r.seq() != rolled && p.get (p.kSl + gSwing) == 0.5f, "Roll and Re-Roll roll, and don't load the preset again");
        p.setProgram (12); r.wait (400); check (r.seq() == fresh && p.get (p.kSl + gSwing) == 0, "picking the same preset again brings it back");
        r.tap (tPresetNext); r.wait (200); check (r.text (p.pPreset) == "14 Rinse Out", "the right arrow goes to the next preset");
        r.tap (tPresetPrev); r.tap (tPresetPrev); r.wait (200); check (r.text (p.pPreset) == "12 Swing Keys", "the left arrow goes back");
        p.set (p.pPreset, 1); r.wait (20); r.tap (tPresetPrev); r.wait (200); check (r.text (p.pPreset) == "49 Init", "and round the end");
        r.playing = true; double lo = 9, hi = 0, pk = 0; std::string q, l;
        for (int i = 0; i < nf; ++i) { p.setProgram (i); r.wait (260); r.ppq = 0; r.run (690); if (r.rms < lo) { lo = r.rms; q = p.programName (i); } if (r.rms > hi) { hi = r.rms; l = p.programName (i); } pk = std::max (pk, r.peak); if (r.rms < 0.05) std::printf ("     %s %.3f\n", p.programName (i), r.rms); }
        check (lo > 0.035 && hi < 0.45 && pk <= 1.0, "all sound: quietest " + q + " " + std::to_string (lo) + ", loudest " + l + " " + std::to_string (hi));
    }
    std::vector<uint8_t> project; std::vector<uint32_t> steps;
    {   // ---- the LOAD page
        Rig r; auto& p = r.p; r.wait (200);
        check (r.row (0) == "Neon Break" && p.getInt (p.pRowKind) == kRowLoaded && r.text (p.pWords + Splinter::wPage) == "1 of 3", "opens on the built-in loops, the loaded one lit, " + r.text (p.pWords + Splinter::wPage));
        r.tap (tPrev); check (r.row (5) == "Chip Lead" && r.row (6).empty(), "the last page ends with Chip Lead"); r.tap (tNext); check (r.row (0) == "Neon Break", "and turns round to the first");
        r.tap (tMine); check (r.row (0) == "Mine", "My Loops: what is in Splinter Loops on any drive");
        r.tap (tDrives); check (r.row (0) == "My SSD" && r.row (1) == "USB" && r.row (2).empty(), "drives: " + r.row (0) + ", " + r.row (1) + " (the MPC's own hidden one isn't shown)");
        r.open ("My SSD"); r.open ("Breaks"); check (r.row (0) == "Old" && p.getInt (p.pRowKind) == kRowFolder && r.text (p.pWords + Splinter::wPath) == "My SSD / Breaks", r.text (p.pWords + Splinter::wPath));
        r.open ("Old"); check (r.text (p.pWords + Splinter::wPage) == "1 of 3", "23 files are three pages"); r.tap (tUp); check (r.row (0) == "Old", "up a folder");
        r.tap (tSlot + 1); const auto was = r.seq(); r.open ("Dusty 90bpm.wav"); r.wait (200);
        auto lp = p.engine.getLoop (1); check (lp && lp->length() == 4 * 44100 && p.getBool (p.kSl + loopIdx (1, lpOn)), "a WAV goes into slot B and the slot is on: " + r.text (p.pInfo[1]));
        check (lp && lp->beats == 6 && r.text (p.pWords + 1) == "Dusty 90bpm", "the tempo in its name counts: " + r.text (p.pInfo[1]));
        bool used = false; for (int i = 0; i < 16; ++i) { const Step st = p.engine.seq.get (i); used |= st.on && st.loop == 1; } check (used && r.seq() != was, "the sequence plays it");
        const auto now = r.seq(); r.open ("Tone.mp3"); r.wait (300); lp = p.engine.getLoop (1); check (lp && lp->length() > 2.8 * lp->sampleRate && r.seq() == now, "an MP3 takes its place and the steps stay: " + r.text (p.pInfo[1]));
        r.tap (tHalf); check (std::fabs (p.engine.getLoop (1)->beats - p.get (p.kSl + loopIdx (1, lpBeats))) < 1e-6 && p.get (p.kSl + loopIdx (1, lpBeats)) >= 1, "half time: " + r.text (p.pInfo[1]));
        r.open ("Broken.wav"); check (r.text (p.pInfo[1]) == "Can't read this file" && ! p.engine.getLoop (1), "a broken file says so");
        r.tap (tClear); check (r.text (p.pInfo[1]) == "Empty" && r.text (p.pWords + 1) == "Off", "clear");
        r.tap (tSlot + 2); r.run (900); r.open ("Dusty 2 90bpm.wav"); r.run (20); check (r.rms > 0.01, "the new loop is heard at once"); r.run (1100); r.run (20); check (r.rms < 1e-4, "once through");
        check (p.engine.getLoop (2)->beats == 8, "8 beats"); p.set (p.pHear, 0); r.open ("Tone.mp3"); r.run (20); check (r.rms < 1e-4, "Hear It off: silent"); r.open ("Dusty 2 90bpm.wav"); r.wait (200);
        r.tap (tBuiltIn); p.set (p.pTap, tNext); r.run (2); nap (60); p.set (p.pTap, tNext); r.wait (200); check (p.top == kRows, "a touch that arrives as two presses counts once");
        // ---- XY
        const int cut = p.kSl + busIdx (0, bCutoff), verb = p.kSl + busIdx (1, bReverbMix);
        p.set (p.pXy, 0.2f); r.run (2); check (std::fabs (p.getNormalised (cut) - 0.2f) < 1e-4, "XY moves A Cutoff at first: " + r.text (p.pXy));
        p.set (cut, 9000); r.run (2); check (std::fabs (p.getNormalised (p.pXy) - p.getNormalised (cut)) < 1e-4, "and follows the knob");
        p.set (p.pXyTo + 1, 14); r.run (2); check (r.text (p.pXyTo + 1) == "B Reverb" && std::fabs (p.getNormalised (p.pXy + 1) - p.getNormalised (verb)) < 1e-4, "another target: the dot jumps to where it is");
        p.set (p.pXy + 1, 0.9f); r.run (2); check (std::fabs (p.get (verb) - 0.9f) < 1e-4, "and then moves it");
        p.set (p.pStrip, 0.35f); r.run (2); check (std::fabs (p.getNormalised (cut) - 0.35f) < 1e-4 && std::fabs (p.get (verb) - 0.35f) < 1e-4, "the strip moves both");
        for (int t = 0; t < (int) xyTargets().size(); ++t) { p.set (p.pXyTo, (float) t); r.run (1); p.set (p.pXy, 0.6f); r.run (1); const auto& d = paramDefs()[(size_t) xyTargets()[(size_t) t].param]; if (std::fabs (p.getNormalised (p.xyParam (0)) - 0.6f) > 1e-3 || d.type != PType::Float) check (false, xyTargets()[(size_t) t].name); }
        r.tap (tXNext); r.tap (tYBack); check (p.getInt (p.pXyTo) == 0 && r.text (p.pXyTo + 1) == "B Feedback", "arrows step through the targets"); p.set (p.pXyTo, 22); r.run (2); p.set (p.pStPitch, 5); r.wait (60); steps = r.seq(); project = r.save();
    }
    {   // ---- a project, opened again
        Splinter* q = new Splinter; q->setProgram (0); check (q->internalLoadState (project.data(), project.size()), "the project loads");
        { const float was = q->getNormalised (0); q->setNormalised (0, 1); q->setNormalised (0, 0); q->setNormalised (0, was); } delete q;
        Rig r (false); auto& p = r.p; p.setProgram (0); p.internalLoadState (project.data(), project.size()); r.nudge(); r.wait (600);
        check (r.seq() == steps && p.engine.getLoop (2) && p.engine.getLoop (2)->length() > 5.2 * 44100, "with its steps and its own loop: " + r.text (p.pWords + 2));
        auto old = project; for (size_t i = 0; i + 4 <= old.size(); ++i) if (! std::memcmp (&old[i], "SPL2", 4)) old[i + 3] = '1';
        Rig o (false); o.p.internalLoadState (old.data(), old.size()); o.p.set (o.p.pPreset, 13); auto pre = o.save(); for (size_t i = 0; i + 4 <= pre.size(); ++i) if (! std::memcmp (&pre[i], "SPL2", 4)) pre[i + 3] = '1';
        o.p.internalLoadState (pre.data(), pre.size()); o.wait (400); check (o.p.getInt (o.p.pPreset) == 50 && o.seq() == steps && o.p.engine.getLoop (2), "a 1.1 project: its own preset files moved up, steps and loops stay");
        check (p.getInt (p.pXyTo) == 22 && std::fabs (p.getNormalised (p.pXy) - p.getNormalised (p.xyParam (0))) < 1e-4, "and the XY pad's choice");
    }
    sh ("mv '/tmp/spl/media/My SSD' '/tmp/spl/media/Renamed'");
    { Rig r (false); auto& p = r.p; p.internalLoadState (project.data(), project.size()); r.wait (500); check (p.engine.getLoop (2) != nullptr, "the drive has another name: still found"); }
    sh ("mv '/tmp/spl/media/Renamed' /tmp/spl/away");
    {
        Rig r (false); auto& p = r.p; p.internalLoadState (project.data(), project.size()); r.wait (500);
        check (! p.engine.getLoop (2) && r.text (p.pInfo[2]) == "Not found: plug its drive in" && r.text (p.pWords + 2) == "Dusty 2 90bpm", "the drive is away: the slot says so and stays silent");
        const auto again = r.save(); sh ("mv /tmp/spl/away '/tmp/spl/media/My SSD'"); r.wait (2600 / kSlow + 400); check (p.engine.getLoop (2) != nullptr, "it is found when the drive comes back");
        Rig o (false); o.p.internalLoadState (again.data(), again.size()); o.wait (500); check (o.p.engine.getLoop (2) != nullptr, "saving without the drive didn't lose the file");
    }
    {   // ---- every control comes back from a project (host_sim's own check also sets sounds and touches that can't occur)
        Rig r; auto& p = r.p; Rng g { 99 };
        for (int i = 0; i < p.numParams(); ++i) if (p.param (i).automatable && i != p.pRoll && i != p.pReroll && ! (i >= p.pSrc[0] && i <= p.pInfo[3])) p.setNormalised (i, p.param (i).toNormalised (p.param (i).toPlain (g.uni())));
        for (int s = 0; s < kLoops; ++s) p.set (p.pSrc[s], (float) (4 + s * 7));
        r.wait (500); const auto saved = r.save(); std::vector<float> v; for (int i = 0; i < p.numParams(); ++i) v.push_back (p.getNormalised (i));
        Rig o; o.p.internalLoadState (saved.data(), saved.size()); o.nudge(); o.wait (500); int off = 0;
        for (int i = 0; i < p.numParams(); ++i) if (p.param (i).automatable && std::fabs (o.p.getNormalised (i) - v[(size_t) i]) > 1e-4) { ++off; std::printf ("     %s %f %f\n", p.param (i).name.c_str(), v[(size_t) i], o.p.getNormalised (i)); }
        check (! off && o.seq() == r.seq(), "every control and step comes back from a project");
    }
    std::printf (bad ? "%d FAILED\n" : "all good\n", bad); return bad;
}
