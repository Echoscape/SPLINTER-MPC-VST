// PresetLib.h - preset file discovery for ECHOSCAPE MPC plugins (Warp Zone, Supernova).
// Scans <plugin>/Content/Presets plus folders on the MPC drive root for files with given
// extensions, sorted folder by folder; skips macOS junk ("._" files, __MACOSX).
#pragma once

#include "mpc_plugin.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <dirent.h>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace plib {

constexpr int kMaxFiles = 4096;

inline std::string parentDir (const std::string& p) { const size_t i = p.find_last_of ('/'); return (i == std::string::npos || i == 0) ? std::string() : p.substr (0, i); }
inline std::string baseName (const std::string& p) { const size_t i = p.find_last_of ('/'); return i == std::string::npos ? p : p.substr (i + 1); }
inline std::string stem (const std::string& p) { std::string b = baseName (p); const size_t d = b.find_last_of ('.'); return d == std::string::npos ? b : b.substr (0, d); }
inline uint32_t hashText (const std::string& s) { uint32_t h = 2166136261u; for (unsigned char c : s) h = (h ^ c) * 16777619u; return h; }
inline std::string lower (std::string s) { for (auto& c : s) c = (char) std::tolower ((unsigned char) c); return s; }

inline bool lessCI (const std::string& a, const std::string& b)
{
    for (size_t i = 0; i < a.size() && i < b.size(); ++i)
    {
        const int x = std::tolower ((unsigned char) a[i]), y = std::tolower ((unsigned char) b[i]);
        if (x != y) return x < y;
    }
    return a.size() < b.size();
}

inline void find (const std::string& dir, const std::vector<std::string>& exts, std::vector<std::string>& out, int depth = 0, const std::atomic<bool>* stop = nullptr)
{
    if (depth > 5 || (stop && stop->load()) || (int) out.size() >= kMaxFiles) return;
    DIR* d = opendir (dir.c_str());
    if (! d) return;
    std::vector<std::string> files, dirs;
    while (dirent* e = readdir (d))
    {
        const std::string n = e->d_name;
        if (n.empty() || n[0] == '.' || n == "__MACOSX") continue;
        const std::string full = dir + "/" + n;
        struct stat st {};
        if (stat (full.c_str(), &st) != 0) continue;
        if (S_ISDIR (st.st_mode)) { dirs.push_back (full); continue; }
        const std::string ln = lower (n);
        for (const auto& x : exts)
            if (ln.size() > x.size() && ln.compare (ln.size() - x.size(), x.size(), x) == 0) { files.push_back (full); break; }
    }
    closedir (d);
    std::sort (files.begin(), files.end(), lessCI);
    std::sort (dirs.begin(), dirs.end(), lessCI);
    for (auto& f : files) if ((int) out.size() < kMaxFiles) out.push_back (f);
    for (auto& s : dirs) find (s, exts, out, depth + 1, stop);
}

// the MPC drive root: the folder that holds "VST2 Plugins/<this plugin>"
inline std::string driveRoot()
{
    const std::string vst = parentDir (mpc::pluginFolder());
    if (baseName (vst) == "VST2 Plugins") return parentDir (vst);
    return std::string();
}

struct Library
{
    std::vector<std::string> files;

    void scan (const std::vector<std::string>& driveFolders, const std::vector<std::string>& exts)
    {
        files.clear();
        find (mpc::contentPath ("Presets"), exts, files);
        const std::string drive = driveRoot();
        if (! drive.empty()) for (const auto& f : driveFolders) find (drive + "/" + f, exts, files);
    }
    void add (const std::string& folder, const std::vector<std::string>& exts)
    {
        std::vector<std::string> more; find (folder, exts, more);
        for (auto& f : more) if (std::find (files.begin(), files.end(), f) == files.end()) files.push_back (f);
    }
    int size() const { return (int) files.size(); }
    int wrap (int i) const { const int n = size(); return n <= 0 ? 0 : ((i % n) + n) % n; }
    static std::string relName (const std::string& path) { return baseName (parentDir (path)) + "/" + baseName (path); }
    std::string label (int v1) const          // "12 Name" for the 1-based knob value
    {
        if (files.empty()) return "No presets";
        const int i = wrap (v1 - 1);
        return std::to_string (i + 1) + " " + stem (files[(size_t) i]);
    }
    std::string folder (int v1) const
    {
        if (files.empty()) return "Copy presets to the drive";
        return baseName (parentDir (files[(size_t) wrap (v1 - 1)]));
    }
    int indexOf (const std::string& rel) const
    {
        for (size_t i = 0; i < files.size(); ++i) if (relName (files[i]) == rel) return (int) i;
        return -1;
    }
};

} // namespace plib
