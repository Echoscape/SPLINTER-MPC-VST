// renders every factory preset (and optional .splinter files) through the MPC wrapper: note 60 held 8 s
#include "../src/Splinter.cpp"
#include <thread>
static int pid (Splinter& p, const char* id) { for (int i = 0; i < p.numParams(); ++i) if (p.param (i).id == id) return i; return -1; }
int main (int argc, char** argv)
{
    const double sr = 44100; const int block = 256;
    Splinter plug; plug.prepare (sr, block);
    const int pp = pid (plug, "preset");
    const int total = (int) (sr * 9);
    std::vector<float> l (block), r (block);
    int n = (int) sl::factoryPresets().size() + plug.presetsCount();
    for (int k = 0; k < n; ++k)
    {
        plug.set (pp, (float) (k + 1));
        std::this_thread::sleep_for (std::chrono::milliseconds (600));      // let the worker load + slice + roll
        plug.reset();
        double peak = 0, rms = 0; bool bad = false;
        const uint32_t t0 = plug.triggers();
        for (int s = 0; s < total; s += block)
        {
            float* outs[2] = { l.data(), r.data() };
            mpc::MidiEvent ev[1]; int ne = 0;
            if (s == 0) ev[ne++] = mpc::MidiEvent::noteOn (0, 60, 110, 0);
            if (s == (int) (sr * 8) / block * block) ev[ne++] = mpc::MidiEvent::noteOff (0, 60, 0);
            mpc::ProcessContext ctx; ctx.outputs = outs; ctx.numOutputs = 2; ctx.numFrames = block; ctx.sampleRate = sr; ctx.midi = ev; ctx.numMidiEvents = ne;
            ctx.transport.valid = ctx.transport.tempoValid = true; ctx.transport.bpm = 128;
            plug.process (ctx);
            for (int i = 0; i < block; ++i) { if (! std::isfinite (l[i])) bad = true; peak = std::max (peak, (double) std::fabs (l[i])); rms += l[i] * l[i]; }
        }
        std::string name; plug.formatValue (pp, (float) (k + 1), name);
        std::printf ("%-28s peak %.2f rms %.3f triggers %4u %s\n", name.c_str(), peak, std::sqrt (rms / total), plug.triggers() - t0, bad ? "NaN!" : "");
    }
}
