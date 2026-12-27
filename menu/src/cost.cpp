// Outfit & Body Manager 1.3.9 - what the menu costs in the game, for ViceHook.log (Nate, Dec 24: "my game has lowered fps a
// little and stuff around the map like everything is loading very slowly"; no log could say what each part took, or whether
// the PC was busy with something else).
//
// Counted every frame: two clock reads a part and a few additions. Written a minute after the start and then every 5
// minutes: the frames, this mod's own time by part and what it holds, each plugin's time as ViceHook counts it, and how
// full the PC is (people and cars around, video memory, memory, what the game read from disk). Nothing leaves the PC: it's
// only in the player's own ViceHook.log.
//
// 1.4.1 (CloudyySkies: 1.4.0 closes the game about a minute in): the first lines come at 60 s, and asking for the video memory
// makes a graphics factory of our own inside the game, where a runner's own graphics code may sit in between. Not shown to be
// the cause (no log), but it's only for the log: test builds alone ask now, guarded, with a line before it.
#include "cost.h"

#include "obm_engine.h"

#include <algorithm>
#include <cstring>
#if defined(_WIN32) && defined(_MSC_VER)
#if OBM_CLOTHES_SCAN  // a test build
#include <dxgi1_4.h>
#endif
#include <psapi.h>
#endif

namespace cost {
namespace {
constexpr double kFirst = 60.0, kEvery = 300.0;
constexpr double kPause = 3.0;    // a frame longer than this is a loading screen or the game paused, not a slow frame
constexpr double kHitchMs = 100;  // a frame a player feels

struct Tally { const char* what; double ms, most; };
std::vector<Tally> g_parts;
double g_from = -1, g_last = -1, g_next = 0;
double g_ours = 0;                     // this frame's work so far, ms
double g_oursAll = 0, g_oursMost = 0;  // since the last lines
double g_time[2] = {0, 0};             // seconds with the menu closed, open
int g_frames[2] = {0, 0};
double g_slowest = 0;
int g_hitches = 0, g_pauses = 0;

void clear(double now) {
    for (Tally& t : g_parts) t.ms = t.most = 0;
    g_from = now, g_ours = g_oursAll = g_oursMost = g_slowest = 0;
    g_time[0] = g_time[1] = 0;
    g_frames[0] = g_frames[1] = g_hitches = g_pauses = 0;
}
std::string framesLine(double now) {
    const double t = g_time[0] + g_time[1];
    std::string s = util::fmt("speed: the last %.1f min: %.1f frames a second", (now - g_from) / 60.0, t > 0 ? (g_frames[0] + g_frames[1]) / t : 0.0);
    if (g_time[1] >= 1.0 && g_time[0] >= 1.0)
        s += util::fmt(" (menu closed %.1f, open %.1f for %.0f s)", g_frames[0] / g_time[0], g_frames[1] / g_time[1], g_time[1]);
    s += util::fmt("; the slowest frame %.0f ms, %d over %.0f ms", g_slowest, g_hitches, kHitchMs);
    if (g_pauses) s += util::fmt("; loading screens and pauses left out: %d", g_pauses);
    return s;
}
std::string oursLine() {
    const int n = std::max(1, g_frames[0] + g_frames[1]);
    std::string s = util::fmt("speed: this mod's work each frame: %.3f ms, the most %.1f ms (its jobs, such as a look going on, are in ViceHook's count below)", g_oursAll / n, g_oursMost);
    std::vector<Tally> by = g_parts;
    std::sort(by.begin(), by.end(), [](const Tally& a, const Tally& b) { return a.ms > b.ms; });
    for (size_t i = 0; i < by.size() && i < 4 && by[i].ms > 0; ++i)
        s += util::fmt("%s %s %.3f (%.1f)", i ? "," : "; most of it:", by[i].what, by[i].ms / n, by[i].most);
    int moves = 0;
    const int hidden = wearlook::hiddenKept(&moves);
    s += util::fmt("; holds %d hidden character%s (moved along %d times), %zu kits, %zu late spawns; %d head searches", hidden, hidden == 1 ? "" : "s", moves,
                   wardrobe::pinCount(), vspawn::lateCount(), facemesh::searches());
    return s;
}

#if defined(_WIN32) && defined(_MSC_VER)
constexpr double kGB = 1024.0 * 1024.0 * 1024.0;
template <class F> F hookFn(const char* name) {
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
// 1.4.3: VISE stands in for ViceHook with a bridge of its own, which has no times to give.
bool bridged() {
    static const auto build = hookFn<int (*)(char*, int)>("getHookBuild");
    char text[128] = {};
    return build && build(text, int(sizeof text)) > 0 && strstr(text, "VISE");
}
// Every plugin's time, the dearest first (ViceHook's own count: a running average, and the most in the last 2 s).
void pluginsLine() {
    static const auto count = hookFn<int (*)()>("getPluginCount");
    static const auto info = hookFn<int (*)(int, char*, int, uint32_t*)>("getPluginInfo");
    static const auto time = hookFn<float (*)(int, float*)>("getPluginTime");
    if (!count || !info || !time || bridged()) return;
    struct One { std::string name; float ms, most; };
    std::vector<One> all;
    for (int i = 0, n = std::min(count(), 128); i < n; ++i) {
        One o{};
        char name[128] = {};
        uint32_t error = 0;
        if (info(i, name, int(sizeof name), &error) < 0) continue;
        o.ms = time(i, &o.most);
        if (o.ms < 0) continue;
        o.name = name;
        all.push_back(std::move(o));
    }
    std::sort(all.begin(), all.end(), [](const One& a, const One& b) { return a.ms > b.ms; });
    std::string s;
    for (size_t i = 0; i < all.size() && i < 8; ++i) s += util::fmt("%s%s %.2f (%.1f)", i ? ", " : "", all[i].name.c_str(), all[i].ms, all[i].most);
    if (!s.empty()) util::log("speed: all plugins, ms a frame just now (the most in 2 s): %s%s", s.c_str(), all.size() > 8 ? ", the rest less" : "");
}
#if OBM_CLOTHES_SCAN
// The graphics card's memory: what the game has of it, and what Windows lets it have. False: can't be asked.
bool videoMemory(double* used, double* budget) {
    static IDXGIAdapter3* card = nullptr;
    static bool looked = false;
    if (!looked) {
        looked = true;
        const HMODULE dxgi = GetModuleHandleW(L"dxgi.dll");  // the game's own; never loaded for this
        using MakeFn = HRESULT(WINAPI*)(REFIID, void**);
        const auto make = dxgi ? reinterpret_cast<MakeFn>(reinterpret_cast<void*>(GetProcAddress(dxgi, "CreateDXGIFactory1"))) : nullptr;
        IDXGIFactory1* factory = nullptr;
        if (!make || FAILED(make(__uuidof(IDXGIFactory1), reinterpret_cast<void**>(&factory))) || !factory) return false;
        SIZE_T most = 0;
        IDXGIAdapter1* a = nullptr;
        for (UINT i = 0; i < 8 && SUCCEEDED(factory->EnumAdapters1(i, &a)) && a; ++i) {  // the card with the most memory of its own
            DXGI_ADAPTER_DESC1 d{};
            IDXGIAdapter3* a3 = nullptr;
            if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d.DedicatedVideoMemory > most &&
                SUCCEEDED(a->QueryInterface(__uuidof(IDXGIAdapter3), reinterpret_cast<void**>(&a3))) && a3) {
                if (card) card->Release();
                card = a3, most = d.DedicatedVideoMemory;
            }
            a->Release();
            a = nullptr;
        }
        factory->Release();
    }
    DXGI_QUERY_VIDEO_MEMORY_INFO m{};
    if (!card || FAILED(card->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &m)) || !m.Budget) return false;
    *used = double(m.CurrentUsage) / kGB, *budget = double(m.Budget) / kGB;
    return true;
}
bool videoGuarded(double* used, double* budget) {
    static bool off = false;
    if (off) return false;
    __try {
        return videoMemory(used, budget);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        off = true;
        return false;
    }
}
#endif
void worldLine() {
    std::string s;
    // 1.4.3: how many people, vehicles and objects are around is not asked for any more. That was new in 1.4.0 and only for this
    // line, and a log from Vodka 0.9.2 with VISE's bridge ends right here, a minute in ("the game crashes after a few minutes";
    // 1.3.8, without these lines, is fine there): the bridge asks the game for a script handle of every single thing in the world
    // in the way that makes one for each that has none. Nothing here may do more than read Windows' own counters.
#if OBM_CLOTHES_SCAN
    double used = 0, budget = 0;
    static bool said = false;
    if (!said) said = true, util::log("speed: asking Windows for the video memory (a crash right after this line is about that)");
    if (videoGuarded(&used, &budget)) s += util::fmt("%svideo memory %.1f of %.1f GB", s.empty() ? "" : "; ", used, budget);
#endif
    MEMORYSTATUSEX ms{};
    ms.dwLength = sizeof ms;
    PROCESS_MEMORY_COUNTERS pm{};
    using MemFn = BOOL(WINAPI*)(HANDLE, PPROCESS_MEMORY_COUNTERS, DWORD);
    static const HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    static const auto procMem = k32 ? reinterpret_cast<MemFn>(reinterpret_cast<void*>(GetProcAddress(k32, "K32GetProcessMemoryInfo"))) : nullptr;
    if (procMem && procMem(GetCurrentProcess(), &pm, sizeof pm) && GlobalMemoryStatusEx(&ms))
        s += util::fmt("%sthe game uses %.1f GB of memory, %.1f of %.1f GB free", s.empty() ? "" : "; ", double(pm.WorkingSetSize) / kGB,
                       double(ms.ullAvailPhys) / kGB, double(ms.ullTotalPhys) / kGB);
    static ULONGLONG readBefore = 0;
    IO_COUNTERS io{};
    if (GetProcessIoCounters(GetCurrentProcess(), &io)) {
        s += util::fmt("%s%.2f GB read from disk %s", s.empty() ? "" : "; ", double(io.ReadTransferCount - readBefore) / kGB, readBefore ? "since the last of these lines" : "since the start");
        readBefore = io.ReadTransferCount;
    }
    if (!s.empty()) util::log("speed: %s", s.c_str());
}
#else
void pluginsLine() {}
void worldLine() {}
#endif
}  // namespace

Part::Part(const char* what) : what_(what), from_(util::now()) {}
Part::~Part() {
    const double ms = (util::now() - from_) * 1000.0;
    g_ours += ms;
    for (Tally& t : g_parts)
        if (!strcmp(t.what, what_)) { t.ms += ms, t.most = std::max(t.most, ms); return; }
    g_parts.push_back({what_, ms, ms});
}

void frame(double now, bool menuOpen) {
    if (g_from < 0) clear(now), g_next = now + kFirst;
    else {
        const double dt = now - g_last;
        g_oursAll += g_ours, g_oursMost = std::max(g_oursMost, g_ours);
        if (dt > kPause) ++g_pauses;
        else if (dt > 0) {
            g_time[menuOpen] += dt, ++g_frames[menuOpen];
            g_slowest = std::max(g_slowest, dt * 1000.0);
            g_hitches += dt * 1000.0 > kHitchMs;
        }
    }
    g_last = now, g_ours = 0;
    if (now < g_next) return;
    g_next = now + kEvery;
    util::log("%s", framesLine(now).c_str());
    util::log("%s", oursLine().c_str());
    pluginsLine();
    worldLine();
    clear(now);
}
#ifdef OBM_TEST
void testReset() { g_from = -1, g_parts.clear(); }
std::vector<std::string> testLines(double now) { return {framesLine(now), oursLine()}; }
#endif
}  // namespace cost
