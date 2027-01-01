// LoopFiles.h - the way to the drives: which drives there are, what is in a folder, reading a WAV or MP3.
// Taken from ECHOSCAPE's Chop Lab (chop_files.h). Everything here can wait on a drive, so only background threads call it.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 ECHOSCAPE
//
// An MPC mounts every SD card, USB drive and SSD as a folder in /media, and a plugin may read them like any other folder.
// MP3s are decoded by dr_mp3 (David Reid, public domain or MIT-0; https://github.com/mackron/dr_libs), see dr_mp3.h.

#ifndef SPLINTER_LOOP_FILES_H
#define SPLINTER_LOOP_FILES_H

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dirent.h>
#include <memory>
#include <string>
#include <sys/stat.h>
#include <vector>

namespace chop {
struct Sample { double sr = 44100.0, from = 0, total = 0; std::vector<float> L, R; };
static const double kMaxSeconds = 30.0;
}

#define DR_MP3_IMPLEMENTATION
#define DRMP3_API static
#define DR_MP3_NO_STDIO
#if defined(__GNUC__)
  #pragma GCC diagnostic push
  #pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "dr_mp3.h"
#if defined(__GNUC__)
  #pragma GCC diagnostic pop
#endif

namespace chop { namespace files {

struct Entry { std::string name, path; bool folder = false; };

inline std::string lower(std::string s) { for (auto& c : s) c = (char)std::tolower((unsigned char)c); return s; }
inline bool endsWith(const std::string& s, const char* e) { const size_t n = std::strlen(e); return s.size() > n && s.compare(s.size() - n, n, e) == 0; }
inline bool isAudio(const std::string& name) { const std::string l = lower(name); return endsWith(l, ".wav") || endsWith(l, ".mp3"); }

#if defined(_WIN32)
static const char kSlash = '\\';
inline std::wstring wide(const std::string& s)
{
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, nullptr, 0); std::wstring w((size_t)std::max(1, n), 0);
    MultiByteToWideChar(CP_UTF8, 0, s.c_str(), -1, &w[0], n); w.resize((size_t)std::max(1, n) - 1); return w;
}
inline std::string narrow(const wchar_t* w)
{
    const int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr); std::string s((size_t)std::max(1, n), 0);
    WideCharToMultiByte(CP_UTF8, 0, w, -1, &s[0], n, nullptr, nullptr); s.resize((size_t)std::max(1, n) - 1); return s;
}
#else
static const char kSlash = '/';
#endif

inline std::string join(const std::string& dir, const std::string& name)
{
    return !dir.empty() && (dir.back() == '/' || dir.back() == '\\') ? dir + name : dir + kSlash + name;
}

inline bool isFile(const std::string& p)
{
#if defined(_WIN32)
    const DWORD a = GetFileAttributesW(wide(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st; return stat(p.c_str(), &st) == 0 && S_ISREG(st.st_mode);
#endif
}
inline bool isFolder(const std::string& p)
{
#if defined(_WIN32)
    const DWORD a = GetFileAttributesW(wide(p).c_str()); return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
#else
    struct stat st; return stat(p.c_str(), &st) == 0 && S_ISDIR(st.st_mode);
#endif
}
// The same folder can be reached by two names (the MPC's internal drive is); this tells them apart from two folders.
inline std::string identity(const std::string& p)
{
#if defined(_WIN32)
    return lower(p);
#else
    struct stat st; if (stat(p.c_str(), &st)) return p;
    return std::to_string((unsigned long long)st.st_dev) + ":" + std::to_string((unsigned long long)st.st_ino);
#endif
}

// Folders first, then WAV and MP3 files, each by name. False when the folder can't be read.
inline bool list(const std::string& dir, std::vector<Entry>& out, bool folders)
{
    static const size_t kMost = 5000;
    const auto want = [](const std::string& n) {
        if (n.empty() || n[0] == '.' || n[0] == '$') return false;
        const std::string l = lower(n); return l != "system volume information" && l != "lost+found";
    };
#if defined(_WIN32)
    WIN32_FIND_DATAW fd; HANDLE h = FindFirstFileW(wide(join(dir, "*")).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        const std::string name = narrow(fd.cFileName); const bool f = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if (want(name) && !(fd.dwFileAttributes & FILE_ATTRIBUTE_HIDDEN) && (f ? folders : isAudio(name))) out.push_back({name, join(dir, name), f});
    } while (out.size() < kMost && FindNextFileW(h, &fd));
    FindClose(h);
#else
    DIR* d = opendir(dir.c_str()); if (!d) return false;
    while (dirent* e = readdir(d)) {
        const std::string name = e->d_name; if (!want(name)) continue;
        const std::string full = join(dir, name); bool f = e->d_type == DT_DIR;
        if (e->d_type != DT_DIR && e->d_type != DT_REG) {   // a link, or a drive that doesn't say
            f = isFolder(full); if (!f && !isFile(full)) continue;
        }
        if (f ? folders : isAudio(name)) out.push_back({name, full, f});
        if (out.size() >= kMost) break;
    }
    closedir(d);
#endif
    std::sort(out.begin(), out.end(), [](const Entry& a, const Entry& b) {
        if (a.folder != b.folder) return a.folder;
        const std::string x = lower(a.name), y = lower(b.name); return x != y ? x < y : a.path < b.path; });
    return true;
}

// Where drives appear. On an MPC that is /media, and the internal drive has names of its own there.
inline std::string mediaFolder()
{
#if defined(__APPLE__)
    return "/Volumes";
#else
    return "/media";
#endif
}
inline std::vector<Entry> drives(const std::string& media)
{
    std::vector<Entry> v; std::vector<std::string> seen;
    const auto add = [&](const std::string& name, const std::string& path) {
        if (!isFolder(path)) return;
        const std::string id = identity(path); if (std::find(seen.begin(), seen.end(), id) != seen.end()) return;
        seen.push_back(id); v.push_back({name, path, true});
    };
#if defined(_WIN32)
    (void)media; wchar_t home[MAX_PATH]; const DWORD n = GetEnvironmentVariableW(L"USERPROFILE", home, MAX_PATH);
    if (n && n < MAX_PATH) add("Home", narrow(home));
    const DWORD bits = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) if (bits & (1u << i)) {
        const std::string root = std::string(1, (char)('A' + i)) + ":\\"; const UINT t = GetDriveTypeW(wide(root).c_str());
        if (t == DRIVE_FIXED || t == DRIVE_REMOVABLE) add(root.substr(0, 2), root);
    }
#else
  #if defined(__APPLE__)
    if (const char* home = std::getenv("HOME")) add("Home", home);
  #else
    const auto docs = [](const std::string& p) { return isFolder(p + "/MPC Documents") || isFolder(p + "/Force Documents"); };
    add("Internal drive", media + "/az01-internal-sd");
    if (media == "/media") { add("Internal drive", "/nvme"); if (docs("/sdcard")) add("Internal drive", "/sdcard"); }
    if (docs(media + "/az01-internal")) add("Internal storage", media + "/az01-internal");
  #endif
    std::vector<Entry> found; list(media, found, true);
    for (const Entry& e : found) {
        if (!e.folder || e.name.compare(0, 5, "acvs-") == 0 || e.name.compare(0, 13, "az01-internal") == 0) continue;
        DIR* d = opendir(e.path.c_str()); if (!d) continue;      // a place kept for a drive that isn't plugged in is empty
        bool any = false; while (dirent* x = readdir(d)) if (std::strcmp(x->d_name, ".") && std::strcmp(x->d_name, "..")) { any = true; break; }
        closedir(d); if (any) add(e.name, e.path);
    }
#endif
    return v;
}

// ---- reading sound: at most kMaxSeconds, starting "from" seconds in -----------------------------------------------
struct File {
    std::FILE* f = nullptr;
    explicit File(const std::string& p, bool write = false)
    {
#if defined(_WIN32)
        f = _wfopen(wide(p).c_str(), write ? L"wb" : L"rb");
#else
        f = std::fopen(p.c_str(), write ? "wb" : "rb");
#endif
    }
    ~File() { if (f) std::fclose(f); }
    File(const File&) = delete; File& operator=(const File&) = delete;
    bool seek(int64_t at, int whence = SEEK_SET)
    {
#if defined(_WIN32)
        return _fseeki64(f, at, whence) == 0;
#else
        return fseeko(f, (off_t)at, whence) == 0;
#endif
    }
    int64_t tell()
    {
#if defined(_WIN32)
        return _ftelli64(f);
#else
        return (int64_t)ftello(f);
#endif
    }
    size_t read(void* to, size_t n) { return std::fread(to, 1, n, f); }
};

// The first frame to read, so that there is always something left to hear.
inline uint64_t firstFrame(double from, uint64_t total, double sr)
{
    if (!(from > 0) || total <= (uint64_t)(kMaxSeconds * sr)) return 0;
    return std::min((uint64_t)(from * sr), total - std::min(total, (uint64_t)sr));
}

inline bool loadWav(File& in, Sample& s, double from)
{
    uint8_t h[40];
    const auto u16 = [&](size_t o) { return (uint32_t)h[o] | ((uint32_t)h[o + 1] << 8); };
    const auto u32 = [&](size_t o) { return u16(o) | (u16(o + 2) << 16); };
    if (!in.seek(0, SEEK_END)) return false;
    const int64_t size = in.tell();
    if (size < 44 || !in.seek(0) || in.read(h, 12) != 12 || std::memcmp(h, "RIFF", 4) || std::memcmp(h + 8, "WAVE", 4)) return false;
    int fmt = 0, ch = 0, bits = 0; uint32_t sr = 0; int64_t dataPos = 0, dataLen = 0;
    for (int64_t pos = 12; pos + 8 <= size;) {
        if (!in.seek(pos)) break;
        const size_t got = in.read(h, sizeof h); if (got < 8) break;
        const uint32_t len = u32(4);
        if (!std::memcmp(h, "fmt ", 4) && got >= 24) {
            fmt = (int)u16(8); ch = (int)u16(10); sr = u32(12); bits = (int)u16(22);
            if (fmt == 0xFFFE && len >= 40 && got >= 34) fmt = (int)u16(32);
        } else if (!std::memcmp(h, "data", 4)) { dataPos = pos + 8; dataLen = std::min<int64_t>(len, size - dataPos); if (sr) break; }
        pos += 8 + (int64_t)len + (len & 1);
    }
    if (!dataPos || ch < 1 || sr < 4000 || sr > 384000) return false;
    if (!((fmt == 1 && (bits == 8 || bits == 16 || bits == 24 || bits == 32)) || (fmt == 3 && (bits == 32 || bits == 64)))) return false;
    const size_t bps = (size_t)bits / 8, frameBytes = bps * (size_t)ch;
    const uint64_t total = (uint64_t)dataLen / frameBytes, first = firstFrame(from, total, sr);
    size_t n = (size_t)std::min<uint64_t>(total - first, (uint64_t)(kMaxSeconds * sr));
    if (n < 16 || !in.seek(dataPos + (int64_t)(first * frameBytes))) return false;
    s.sr = sr; s.total = (double)total / sr; s.from = (double)first / sr; s.L.assign(n, 0.f); s.R.assign(n, 0.f);
    const size_t some = std::max<size_t>(1, 65536 / frameBytes); std::vector<uint8_t> d(some * frameBytes);
    for (size_t at = 0; at < n;) {
        const size_t got = in.read(d.data(), std::min(some, n - at) * frameBytes) / frameBytes; if (!got) break;
        for (size_t i = 0; i < got; ++i, ++at) {
            for (int c = 0; c < std::min(ch, 2); ++c) {
                const uint8_t* p = d.data() + i * frameBytes + (size_t)c * bps; float v = 0.f;
                if (fmt == 3 && bits == 32) { float f; std::memcpy(&f, p, 4); v = f; }
                else if (fmt == 3) { double f; std::memcpy(&f, p, 8); v = (float)f; }
                else if (bits == 8) v = ((float)p[0] - 128.f) / 128.f;
                else if (bits == 16) v = (float)(int16_t)(p[0] | (p[1] << 8)) / 32768.f;
                else if (bits == 24) { int32_t x = (int32_t)((uint32_t)p[0] << 8 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 24) >> 8; v = (float)x / 8388608.f; }
                else { int32_t x; std::memcpy(&x, p, 4); v = (float)x / 2147483648.f; }
                (c == 0 ? s.L : s.R)[at] = std::isfinite(v) ? v : 0.f;
            }
            if (ch == 1) s.R[at] = s.L[at];
        }
    }
    return true;
}

inline bool loadMp3(File& in, Sample& s, double from)
{
    const auto read = [](void* u, void* to, size_t n) -> size_t { return static_cast<File*>(u)->read(to, n); };
    const auto seek = [](void* u, int by, drmp3_seek_origin o) -> drmp3_bool32 {
        return static_cast<File*>(u)->seek(by, o == DRMP3_SEEK_SET ? SEEK_SET : o == DRMP3_SEEK_CUR ? SEEK_CUR : SEEK_END); };
    const auto tell = [](void* u, drmp3_int64* at) -> drmp3_bool32 { *at = static_cast<File*>(u)->tell(); return *at >= 0; };
    auto mp3 = std::make_unique<drmp3>();                        // large: not on a small thread's stack
    if (!drmp3_init(mp3.get(), read, seek, tell, nullptr, &in, nullptr)) return false;
    struct Close { drmp3* m; ~Close() { drmp3_uninit(m); } } close{mp3.get()};
    const uint32_t sr = mp3->sampleRate; const size_t ch = mp3->channels;
    if (sr < 4000 || sr > 384000 || ch < 1 || ch > 2) return false;
    const uint64_t total = drmp3_get_pcm_frame_count(mp3.get()), first = firstFrame(from, total, sr);
    std::vector<drmp3_seek_point> table;
    if (first) {
        drmp3_uint32 points = 256; table.resize(points);         // jump near the place instead of decoding all that comes before
        if (drmp3_calculate_seek_points(mp3.get(), &points, table.data())) drmp3_bind_seek_table(mp3.get(), points, table.data());
        if (!drmp3_seek_to_pcm_frame(mp3.get(), first)) return false;
    }
    const size_t most = (size_t)(kMaxSeconds * sr); std::vector<float> buf(4096 * ch);
    const size_t expect = total > first ? (size_t)std::min<uint64_t>(most, total - first) : 0; s.L.clear(); s.R.clear(); s.L.reserve(expect); s.R.reserve(expect);
    while (s.L.size() < most) {
        const size_t got = (size_t)drmp3_read_pcm_frames_f32(mp3.get(), std::min<size_t>(4096, most - s.L.size()), buf.data()); if (!got) break;
        for (size_t i = 0; i < got; ++i) {
            const float l = buf[i * ch], r = buf[i * ch + ch - 1];
            s.L.push_back(std::isfinite(l) ? l : 0.f); s.R.push_back(std::isfinite(r) ? r : 0.f);
        }
    }
    s.sr = sr; s.from = (double)first / sr; s.total = std::max((double)total / sr, s.from + (double)s.L.size() / sr);
    return s.L.size() >= 16;
}

inline bool load(const std::string& path, Sample& s, double from = 0)
{
    File in(path); if (!in.f) return false;
    return endsWith(lower(path), ".mp3") ? loadMp3(in, s, from) : loadWav(in, s, from);
}

}} // namespace chop::files
#endif
