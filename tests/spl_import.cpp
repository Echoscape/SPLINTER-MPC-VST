#include "../src/Splinter.cpp"
#include <thread>
int main (int, char** argv)
{
    Splinter p; p.prepare (44100, 256);
    p.importForTest (argv[1]);
    std::this_thread::sleep_for (std::chrono::milliseconds (800));
    for (int i = 0; i < p.numParams(); ++i)
    {
        const std::string id = p.param (i).id;
        if (id == "glitch" || id == "keyLock" || id == "loopA_src" || id == "loopB_src" || id == "loopC_src" || id == "edit_step" || id == "st_slice" || id == "st_on")
        { std::string t; p.formatValue (i, p.get (i), t); std::printf ("%-10s = %.2f  (%s)\n", id.c_str(), p.get (i), t.c_str()); }
    }
    for (int s = 0; s < 2; ++s) std::printf ("slot %d info: %s\n", s, p.infoForTest (s).c_str());
    // save -> new instance -> load: the embedded audio must survive
    std::vector<uint8_t> st; p.saveExtraState (st);
    Splinter q; q.prepare (44100, 256); q.loadExtraState (st.data(), st.size());
    std::this_thread::sleep_for (std::chrono::milliseconds (500));
    std::printf ("state %zu bytes; restored slot A info: %s\n", st.size(), q.infoForTest (0).c_str());
}
