// The pad corners and the mod matrix (1.1), and that a 1.0 project sounds exactly as it did.
// The comparison with 1.0 needs an idle machine: under load the presets load at different moments, and even 1.0 differs from itself.
//   g++ -std=c++17 -O2 -I<sdk>/framework -Isrc tests/pads_test.cpp -o pads_test -lpthread -ldl && ./pads_test [splinter-1.0.so]
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <vector>
#include <dlfcn.h>
#include "mpc_plugin.h"
#include "dsp/wav.h"
#include "dsp/mpe.h"
#define private public
#include "../src/Splinter.cpp"
#undef private

static int bad = 0;
static void check (bool ok, const char* what) { std::printf ("%s %s\n", ok ? "ok  " : "FAIL", what); std::fflush (stdout); bad += ! ok; }
static void nap (int ms) { std::this_thread::sleep_for (std::chrono::milliseconds (ms)); }
static mpc::MidiEvent ev (int a, int b, int c, int at = 0) { mpc::MidiEvent e; e.sampleOffset = at; e.size = 3; e.data[0] = (uint8_t) a; e.data[1] = (uint8_t) b; e.data[2] = (uint8_t) c; return e; }

struct Rig
{
    Splinter p; double ppq = 0; std::vector<float> out; bool playing = false;
    Rig() { p.prepare (44100, 256); nap (150); }
    void run (int blocks, std::vector<mpc::MidiEvent> midi = {})
    {
        static float L[256], R[256]; float* o[2] = { L, R };
        for (int b = 0; b < blocks; ++b)
        {
            mpc::ProcessContext c; c.outputs = o; c.numOutputs = 2; c.numFrames = 256; c.sampleRate = 44100;
            c.transport.valid = c.transport.ppqValid = c.transport.tempoValid = true; c.transport.playing = playing; c.transport.bpm = 120; c.transport.ppqPos = ppq;
            c.midi = midi.data(); c.numMidiEvents = b == 0 ? (int) midi.size() : 0;
            p.process (c);
            for (int i = 0; i < 256; ++i) { if (! std::isfinite (L[i]) || std::fabs (L[i]) > 1.0f) { std::puts ("FAIL bad sample"); std::exit (1); } out.push_back (L[i]); }
            if (playing) ppq += 256 * 2.0 / 44100;
        }
    }
    std::vector<mpc::MidiEvent> at (int ch, double x, double y) { const int b = 8192 + (int) (x * 170); return { ev (0xE0 | ch, b & 127, b >> 7), ev (0xB0 | ch, 74, (int) std::lround (64 + y * 63)) }; }
    void hit (int ch, int note, double x, double y, int blocks = 4) { auto m = at (ch, x, y); m.push_back (ev (0x90 | ch, note, 100)); run (blocks, m); }
    void late (int ch, int note, double x, double y, int blocks = 4) { auto m = at (ch, x, y); m.insert (m.begin(), ev (0x90 | ch, note, 100)); run (blocks, m); }
    void move (int ch, double x, double y, int blocks = 12) { run (blocks, at (ch, x, y)); }
    void lift (int ch, int note, int blocks = 60) { run (blocks, { ev (0x80 | ch, note, 0) }); }
    void cable (int c, int from, int to, float amt) { p.set (p.pCable + 3 * c, (float) from); p.set (p.pCable + 3 * c + 1, (float) to); p.set (p.pCable + 3 * c + 2, amt); }
    Engine::Voice* voice (int ch) { Engine::Voice* b = nullptr; for (auto& v : p.engine.voices) if (v.active && ! v.releasing && v.ch == ch && v.keyNote >= 0 && (! b || v.age > b->age)) b = &v; return b; }
    double level (size_t from) { double s = 0; for (size_t i = from; i < out.size(); ++i) s += out[i] * out[i]; return std::sqrt (s / (double) std::max<size_t> (1, out.size() - from)); }
};

int main (int argc, char** argv)
{
    setenv ("MPC_PLUGIN_FOLDER", "/tmp/spl_plugfolder", 1); if (std::system ("mkdir -p /tmp/spl_plugfolder")) return 1;
    {   // Hit, on a pad that plays a slice
        Rig r; auto& p = r.p; p.set (p.pPads, 1); r.run (4);
        check (p.getInt (p.pPadShow) == kShowReady, "pads on: ready");
        r.hit (1, 38, -.8, .8); auto* v = r.voice (1); check (v && ! v->rev && v->pitchRatio == 1 && p.getInt (p.pPadShow) == kShowCorner, "top left plays the slice straight"); r.lift (1, 38);
        r.hit (2, 38, -.8, -.8); v = r.voice (2); check (v && v->rev, "low left plays it backwards"); const float held = r.p.engine.lastSlice; r.lift (2, 38);
        r.hit (3, 38, .8, -.8); v = r.voice (3); check (v && std::fabs (v->pitchRatio - 2) < 1e-6 && held == r.p.engine.lastSlice, "low right plays the same slice an octave up"); r.lift (3, 38);
        uint32_t t = p.triggers(); r.hit (4, 38, .8, .8, 173); check (p.triggers() - t == 9, "top right rolls sixteenths: nine hits in a second and a bit of hold"); r.lift (4, 38, 1); t = p.triggers(); r.run (100); check (p.triggers() == t, "the roll stops when the pad is lifted");
        r.late (5, 38, -.8, -.8); v = r.voice (5); check (v && v->rev && v->played > 500, "a position that arrives just after the note still counts"); r.move (5, .8, -.8); check (v->rev && v->semis == 0, "Hit keeps the corner while the finger moves"); r.lift (5, 38);
        r.hit (6, 38, 0, 0); v = r.voice (6); check (v && ! v->rev && p.getInt (p.pPadShow) == kShowReady, "the middle plays it plain"); r.lift (6, 38);
        p.set (p.pCorner, fxBusB); r.hit (7, 38, -.8, .8); v = r.voice (7); check (v && v->busId == 2, "a corner can send the slice to Bus B"); r.lift (7, 38);
        r.hit (8, 38, .8, .8, 1); r.hit (9, 40, -.8, -.8, 1); check (r.voice (8) && ! r.voice (8)->rev && r.voice (9) && r.voice (9)->rev, "two pads keep their own corners"); r.lift (8, 38); r.lift (9, 40);
        r.hit (1, 38, .8, .8, 1); r.p.reset(); t = p.triggers(); r.run (60); check (p.triggers() == t, "nothing rolls after a reset");
        p.set (p.pPads, 0); r.run (2); r.hit (1, 38, -.8, -.8); v = r.voice (1); check (v && ! v->rev, "pads off: the corner changes nothing");
    }
    {   // Slide
        Rig r; auto& p = r.p; p.set (p.pPads, 1); p.set (p.pPadStyle, 1); r.run (4);
        r.hit (1, 36, -.8, .8, 2); auto* v = r.voice (1); check (v && ! v->rev, "slide: starts straight"); const double before = v->pos; r.move (1, -.8, -.8, 9); (void) before; v = r.voice (1);
        check (v && v->rev, "slide: turns round under the finger"); r.move (1, -.8, .8, 9); v = r.voice (1); check (v && ! v->rev, "slide: and back again"); 
        uint32_t t = p.triggers(); r.move (1, .8, .8, 60); check (p.triggers() > t + 1, "slide: into Roll starts rolling"); r.move (1, .8, -.8, 7); t = p.triggers(); r.run (60); check (p.triggers() == t, "slide: out of Roll stops it"); r.lift (1, 36);
    }
    {   // the pads that run the sequence
        Rig r; auto& p = r.p; p.set (p.pPads, 1); r.run (4); auto live = [&] (int want) { int n = 0, m = 0; for (auto& v : p.engine.voices) if (v.active && v.seqVoice && ! v.releasing) { ++n; m += want == 0 ? v.pitchRatio >= 1.99f || v.pitchRatio < .6f : want == 1 ? v.rev : v.ratchetInterval > 0; } return n == 0 || m == n; };
        for (int i = 0; i < 32; ++i) { Step s; s.on = true; s.slice = i % 8; p.engine.seq.set (i, s); }
        r.hit (1, 60, .8, -.8, 80); check (p.engine.running() && live (0), "held on a sequence pad, Octave Up lifts every step"); r.lift (1, 60);
        r.hit (2, 62, -.8, -.8, 80); check (live (1), "Reverse turns every step round"); r.lift (2, 62);
        r.hit (3, 60, .8, .8, 80); check (live (2), "Roll ratchets every step"); r.lift (3, 60); r.run (400); const size_t z = r.out.size(); r.run (50); check (r.level (z) < 2e-3, "quiet after the pads are lifted");
        r.playing = true; r.run (20); r.hit (4, 60, -.8, -.8, 80); check (live (1), "also while the MPC plays"); r.lift (4, 60, 80); check (! live (1), "and the sequence goes on plain once it is lifted");
        p.set (p.pRollRate, 4); const uint32_t t = p.triggers(); Rig q; q.playing = true; q.p.set (q.p.pPads, 1); for (auto& s : q.p.engine.seq.steps) s = 0; q.run (3); q.hit (1, 37, .8, .8, 173); (void) t; check (q.p.triggers() >= 8 && q.p.triggers() <= 10, "a roll lands on the MPC's beat");
    }
    {   // cables
        Rig a, b; for (Rig* r : { &a, &b }) { r->playing = true; }
        b.cable (0, kSSeq, kDSlice, 100); a.run (300); b.run (300); check (a.out != b.out, "Sequence into Slice moves the slices");
        b.cable (0, 0, 0, 50); b.run (2); bool raw = true; for (int i = 0; i < kNumParams; ++i) raw &= b.p.engine.getParam (i) == b.p.get (b.p.kSl + i); check (raw && b.p.engine.gainNow == 1 && b.p.engine.modSemis == 0 && b.p.engine.modSlice == 0, "unplugged, every setting is back where it was");
        Rig v; v.playing = true; v.p.set (v.p.kSl + gChance, 1); v.cable (0, kSWheel, kDVolume, -100); v.run (100, { ev (0xB0, 1, 127) }); const size_t z = v.out.size(); v.run (100); check (v.level (z) < 1e-4, "Mod Wheel into Volume closes it"); check (v.p.get (v.p.kSl + gMaster) == 0, "the knobs themselves don't move");
        Rig s; s.cable (0, kSWheel, kDPitch, 100); s.run (12, { ev (0xB0, 1, 127) }); s.run (4, { ev (0x90, 36, 100) }); auto* q = s.voice (0); check (q && std::fabs (q->pitchRatio - 2) < .01, "full Pitch is an octave, also on a slice that is already playing");
        Rig e; e.playing = true; int k = 0; for (int f = 1; f < kNumSrc; ++f) for (int t = 1; t < kNumDst; ++t) { e.cable (k % kCables, f, t, (f + t) & 1 ? 100.f : -100.f); ++k; e.p.set (e.p.pLfo, (float) (k % 7)); e.p.set (e.p.pLfo + 3, (float) (k % 8)); if (k == 60) e.p.set (e.p.pPads, 1); e.run (12, { ev (0xB0, 1, (k * 13) & 127), ev (0xD0, (k * 29) & 127, 0), ev (0x91, 36 + k % 40, 100), ev (0x81, 35 + k % 40, 0) }); }
        check (true, "every source into every target: no bad samples");
        const auto t0 = std::chrono::steady_clock::now(); e.run (1723); std::printf ("     ten seconds with six cables and pads: %.0f ms\n", std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count());
    }
    if (argc > 1)
    {   // against 1.0, through the plugin interface: every factory preset, notes on the pads and the sequence, stopped and playing, then a project saved by 1.0
        void* lib = dlopen (argv[1], RTLD_NOW | RTLD_LOCAL); auto entry = lib ? (AEffect* (*) (audioMasterCallback)) dlsym (lib, "VSTPluginMain") : nullptr; check (entry != nullptr, "loads 1.0"); if (! entry) return 1;
        struct H { static bool& on() { static bool b = false; return b; } static double& pos() { static double p = 0; return p; }
            static VstIntPtr cb (AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { static VstTimeInfo t; if (op == audioMasterVersion) return 2400; if (op == audioMasterGetTime) { t.samplePos = pos(); t.sampleRate = 44100; t.tempo = 124; t.ppqPos = pos() * 124 / 60 / 44100; t.flags = (on() ? kVstTransportPlaying : 0) | kVstTempoValid | kVstPpqPosValid; return (VstIntPtr) &t; } return 0; } };
        AEffect *fx[2] = { entry (H::cb), VSTPluginMain (H::cb) }; const int old = fx[0]->numParams;
        auto up = [] (AEffect* f) { f->dispatcher (f, effOpen, 0, 0, nullptr, 0); f->dispatcher (f, effSetSampleRate, 0, 0, nullptr, 44100); f->dispatcher (f, effSetBlockSize, 0, 256, nullptr, 0); f->dispatcher (f, effMainsChanged, 0, 1, nullptr, 0); };
        auto play = [&] (AEffect* f, bool playing) {
            std::vector<float> out; f->dispatcher (f, effMainsChanged, 0, 0, nullptr, 0); f->dispatcher (f, effMainsChanged, 0, 1, nullptr, 0); H::pos() = 0; H::on() = playing;
            for (int b = 0; b < 400; ++b)
            {
                float L[256] = {}, R[256] = {}; float* o[2] = { L, R }; float* in[2] = { L, R };
                VstMidiEvent m[2] = {}; struct { VstInt32 n; VstIntPtr r; VstEvent* e[2]; } list = { 0, 0, {} };
                auto add = [&] (int a, int c, int d, int at) { auto& x = m[list.n]; x.type = kVstMidiType; x.byteSize = sizeof x; x.deltaFrames = at; x.midiData[0] = (char) a; x.midiData[1] = (char) c; x.midiData[2] = (char) d; list.e[list.n++] = (VstEvent*) &x; };
                if (b % 40 == 5) add (0x90 | (b / 40) % 3, 36 + b / 40, 90, 77); if (b % 40 == 30) add (0x80 | (b / 40) % 3, 36 + b / 40, 0, 10); if (b == 100) add (0x90, 63, 100, 0); if (b == 260) add (0x80, 63, 0, 5); if (b == 150) add (0xB0, 1, 90, 3); if (b == 170) add (0xE0, 0, 90, 3);
                if (list.n) f->dispatcher (f, effProcessEvents, 0, 0, &list, 0);
                if (b == 200) f->setParameter (f, 26, .4f); if (b == 220) f->setParameter (f, 79, .7f);
                f->processReplacing (f, in, o, 256); out.insert (out.end(), L, L + 256); out.insert (out.end(), R, R + 256); H::pos() += 256;
            }
            return out; };
        for (auto* f : fx) up (f); nap (200);
        int same = 0, sound = 0, trips = 0;
        for (int k = 0; k < 12; ++k)
        {
            for (auto* f : fx) f->setParameter (f, 0, (float) k / 4095.f); nap (700);
            const auto a = play (fx[0], k & 1), b = play (fx[1], k & 1); double s = 0; for (float x : a) s = std::max (s, (double) std::fabs (x)); same += a == b; sound += s > .05;
            if (k % 4 == 1)
            {   // a 1.0 project opened in 1.1, into plugins that have just been switched on
                void* d = nullptr; const VstIntPtr n = fx[0]->dispatcher (fx[0], effGetChunk, 0, 0, &d, 0); std::vector<char> c ((char*) d, (char*) d + n);
                AEffect *x = entry (H::cb), *y = VSTPluginMain (H::cb); for (auto* f : { x, y }) { up (f); f->dispatcher (f, effSetChunk, 0, (VstIntPtr) c.size(), c.data(), 0); } nap (900);
                bool par = true; for (int i = 0; i < old; ++i) par &= x->getParameter (x, i) == y->getParameter (y, i); trips += par && play (x, true) == play (y, true);
                for (auto* f : { x, y }) f->dispatcher (f, effClose, 0, 0, nullptr, 0);
            }
        }
        std::printf ("     %d of 12 identical, %d with sound; %d of 3 projects identical\n", same, sound, trips); check (same == 12 && sound == 12 && trips == 3, "the twelve presets and three 1.0 projects sound identical, sample for sample");
        {   // 1.1 round trip
            AEffect* f = fx[1]; auto* p = (Splinter*) f->object; (void) p; std::vector<float> want; for (int i = old; i < f->numParams; ++i) { f->setParameter (f, i, .6f); } for (int i = 0; i < f->numParams; ++i) want.push_back (f->getParameter (f, i));
            void* d = nullptr; const VstIntPtr n = f->dispatcher (f, effGetChunk, 0, 0, &d, 0); std::vector<char> c ((char*) d, (char*) d + n); AEffect* y = VSTPluginMain (H::cb); up (y); y->dispatcher (y, effSetChunk, 0, (VstIntPtr) c.size(), c.data(), 0); nap (400);
            bool ok = true; for (int i = old; i < f->numParams; ++i) ok &= std::fabs (y->getParameter (y, i) - want[(size_t) i]) < 1e-5; check (ok, "a 1.1 project keeps its pads and cables"); y->dispatcher (y, effClose, 0, 0, nullptr, 0);
        }
        for (auto* f : fx) f->dispatcher (f, effClose, 0, 0, nullptr, 0);
    }
    std::puts (bad ? "FAILED" : "ok"); return bad != 0;
}
