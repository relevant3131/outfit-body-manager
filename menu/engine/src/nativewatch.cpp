// Engine - Record the Game's Natives (Research), 1.3.2. Settings > Research: while it's on, every call a game script makes
// to a native the ViceHook SDK names is counted (ViceHook's nativeWatch), with the arguments and results of its first
// calls. When it's switched off, ViceHook.log gets the natives that were called only a few times in that window (a
// wardrobe save, a barber's chair, a makeup pick: the steps a script takes once), oldest first, each with its calls.
// Natives called every frame are left out by count. This is how the game's own way of saving an outfit into a wardrobe
// slot is found, without guessing (Nate offered to do any function in game for a log).
//
// Safety: the watcher only counts and copies cells into fixed memory (no natives, no locks, no allocation). ViceHook
// can't take a watcher away, so they stay registered (and do nothing while recording is off) until the plugins are
// reloaded (Insert) or the game restarts; the menu says so.
// Speed (Nate, 21 Dec: the game at one frame every other second with all 6,829 natives watched): every watched native
// a game script calls goes through ViceHook's watcher, and the per-frame natives (peds, tasks, cameras, drawing, sound)
// are called many thousands of times a frame. So those families are never watched; the rest are watched in order of
// how likely they are to hold an outfit save, ten a frame, and no more are added once the frame time grows by half. A native called more than kSat times is only checked, never counted again (no shared write), and every
// such one is written to research_skip.txt and left out of the next recording, so each recording gets further.
#include "obm_engine.h"

#include <atomic>
#include <cstring>
#include <set>

namespace research {
namespace {
struct Named { uint64_t id; const char* name; };
const Named kNatives[] = {
#include "native_ids.inc"
};
constexpr int kN = int(sizeof kNatives / sizeof kNatives[0]);
constexpr int kKeep = 6;       // calls kept per native (arguments and results)
constexpr int kCells = 8;      // argument cells kept per call
constexpr uint32_t kRare = 40; // a native called this often or less in the window is logged
constexpr uint32_t kSat = 300; // a native called this often: hot (no more counting; skipped next time)
struct Call { double at; int argc; uint64_t args[kCells]; uint64_t ret; bool hasRet; };
struct Slot { std::atomic<uint32_t> count{0}; Call calls[kKeep]; };
Slot* g_slots = nullptr;
std::atomic<bool> g_recording{false};
std::atomic<double> g_t0{0};
bool g_on = false, g_was = false;
int g_registered = 0, g_refused = 0;
double g_startedAt = 0;

int indexOf(uint64_t id) {
    int lo = 0, hi = kN - 1;
    while (lo <= hi) {
        const int mid = (lo + hi) / 2;
        if (kNatives[mid].id == id) return mid;
        if (kNatives[mid].id < id) lo = mid + 1;
        else hi = mid - 1;
    }
    return -1;
}
double clockNow() { return double(GetTickCount64()) / 1000.0; }
void watcher(uint64_t id, const uint64_t* args, int argc, const uint64_t* ret) {
    if (!g_recording.load(std::memory_order_relaxed) || !g_slots) return;
    const int i = indexOf(id);
    if (i < 0) return;
    Slot& s = g_slots[i];
    if (s.count.load(std::memory_order_relaxed) >= kSat) return;  // hot: read only, so threads don't fight over the line
    const uint32_t n = s.count.fetch_add(1, std::memory_order_relaxed);
    if (n >= uint32_t(kKeep)) return;
    Call& c = s.calls[n];
    c.at = clockNow() - g_t0.load(std::memory_order_relaxed);
    c.argc = argc;
    for (int k = 0; k < kCells; ++k) c.args[k] = k < argc && args ? args[k] : 0;
    c.hasRet = ret != nullptr;
    c.ret = ret ? ret[0] : 0;
}
using WatchFn = BOOL (*)(uint64_t, NativeWatcher);
WatchFn watchFn() {
    static WatchFn f = reinterpret_cast<WatchFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "nativeWatch")));
    return f;
}
// Families whose natives game scripts call every frame: never watched (they hold nothing about outfits).
bool hot(const char* name) {
    static const char* const kHot[] = {"PED::", "ENTITY::", "TASK::", "VEHICLE::", "AUDIO::", "MISC::", "GRAPHICS::", "CAM::",
                                       "OBJECT::", "WEAPON::", "NETWORK::", "STREAMING::", "PATHFIND::", "HUD::", "SCRIPT::",
                                       "MAP::", "INTERIOR::", "VOLUME::", "CLOCK::", "FIRE::", "PAD::", "LAW::", "DECORATOR::",
                                       "EVENT::", "AITRANSPORT::", "SHAPETEST::", "POPULATION::", "COLLECTABLE::", "PHYSICS::",
                                       "DEBUG::", "PROPSET::", "BUILTIN::", "SYSTEM::", "ZONE::", "WATER::", "BRAIN::"};
    for (const char* h : kHot)
        if (strncmp(name, h, strlen(h)) == 0) return true;
    return false;
}
// The order natives are watched in: inventory, items, characters, the outfit natives already known, the player, then the
// unnamed ones.
int rank(const char* name, uint64_t id) {
    // (F3C87E2F, a new look, and 8D7FC247, its release, are left out: the game calls them hundreds of times a minute,
    // Nate's third recording)
    static const uint64_t kKnown[] = {0xFE3B247C095DE5E5ull, 0x191BF9A5317725A0ull, 0xC4A66B60B1AB2291ull, 0x01905CE10F8F2159ull};
    for (uint64_t k : kKnown)
        if (k == id) return 0;
    // the game's outfit natives found so far are all unnamed (Nate's recording, 21 Dec: the save is FE3B247C into
    // slot FD375F91; how it names and deletes an outfit is still to be found)
    if (strncmp(name, "_UNNAMED::", 10) == 0) return 1;
    static const char* const kNext[] = {"PERSCHAR::", "ITEMSET::", "UNLOCK::", "DATABINDING::", "STATS::", "INVENTORY::", "ITEMDATABASE::"};
    for (const char* f : kNext)
        if (strncmp(name, f, strlen(f)) == 0) return 2;
    if (strncmp(name, "PLAYER::", 8) == 0) return 3;
    return 4;
}
std::vector<int> g_order;      // indices into kNatives, in the order they're watched
size_t g_at = 0;               // how many of g_order are registered
double g_frameBase = 0, g_frameAvg = 0, g_lastFrame = 0;
int g_frames = 0;
bool g_capped = false;
std::wstring skipPath() { return util::dataDir() + L"research_skip.txt"; }
std::set<uint64_t> readSkip() {
    std::set<uint64_t> out;
    for (const std::string& l : util::readLines(skipPath()))
        if (!l.empty() && l[0] != '#') out.insert(strtoull(l.c_str(), nullptr, 16));
    return out;
}
void report() {
    const double len = clockNow() - g_t0.load();
    // hot ones: logged, and left out next time
    std::set<uint64_t> skip = readSkip();
    int hotNew = 0;
    for (int i = 0; i < kN; ++i)
        if (g_slots[i].count.load() >= kSat) {
            util::log("research: hot (called %u+ times, left out next time): %s 0x%016llX", kSat, kNatives[i].name, (unsigned long long)kNatives[i].id);
            if (skip.insert(kNatives[i].id).second) ++hotNew;
        }
    if (hotNew) {
        std::string text = "# natives the recorder leaves out (called too often to watch)\n";
        for (uint64_t id : skip) text += util::fmt("%016llX\n", (unsigned long long)id);
        util::writeFile(skipPath(), text);
    }
    struct Row { int i; uint32_t n; double first; };
    std::vector<Row> rows;
    for (int i = 0; i < kN; ++i) {
        const uint32_t n = g_slots[i].count.load();
        if (n == 0 || n > kRare) continue;
        rows.push_back({i, n, g_slots[i].calls[0].at});
    }
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.first < b.first; });
    util::log("research: recorded %.1f s, %d natives watched (%d refused by ViceHook); %zu called %u times or fewer, oldest first:",
              len, g_registered, g_refused, rows.size(), kRare);
    for (const Row& r : rows) {
        util::log("research: %7.2fs %s 0x%016llX x%u", r.first, kNatives[r.i].name, (unsigned long long)kNatives[r.i].id, r.n);
        const int shown = int(std::min<uint32_t>(r.n, kKeep));
        for (int k = 0; k < shown; ++k) {
            const Call& c = g_slots[r.i].calls[k];
            std::string a;
            for (int j = 0; j < std::min(c.argc, kCells); ++j) a += util::fmt("%s%llX", j ? " " : "", (unsigned long long)c.args[j]);
            if (c.argc > kCells) a += " ...";
            util::log("research:     at %.2fs (%s)%s", c.at, a.c_str(), c.hasRet ? util::fmt(" -> %llX", (unsigned long long)c.ret).c_str() : "");
        }
    }
    util::log("research: end of the recording");
}
}  // namespace

bool* on() { return &g_on; }
bool recording() { return g_recording.load(); }

// UI fiber, every frame: registers the watchers a few hundred a frame, starts and ends the recording with the switch.
void tick(double now) {
    if (g_on && !g_was) {
        g_was = true;
        if (!watchFn()) {
            g_on = g_was = false;
            util::notify(i18n::tr("Recording needs a newer ViceHook (0.10.0 or later)").c_str());
            return;
        }
        if (!g_slots) g_slots = new Slot[kN];
        for (int i = 0; i < kN; ++i) g_slots[i].count.store(0);
        g_t0 = clockNow();
        g_startedAt = now;
        g_recording = true;
        util::log("research: recording the game's natives (%d known)", kN);
        util::notify(i18n::tr("Recording. Do the thing in the game, then switch this off").c_str());
    } else if (!g_on && g_was) {
        g_was = false;
        g_recording = false;
        report();
        util::notify(i18n::tr("Recording saved in ViceHook.log. Press Insert (or restart the game) before playing on").c_str());
    }
    // the frame time, averaged (to stop adding watchers before the game slows down)
    if (g_lastFrame > 0) {
        const double dt = now - g_lastFrame;
        g_frameAvg = g_frameAvg <= 0 ? dt : g_frameAvg * 0.9 + dt * 0.1;
        ++g_frames;
    }
    g_lastFrame = now;
    if (g_order.empty() && g_on) {
        const std::set<uint64_t> skip = readSkip();
        for (int i = 0; i < kN; ++i)
            if (!hot(kNatives[i].name) && !skip.count(kNatives[i].id) && kNatives[i].id != 0xF3C87E2F9F2FF6B1ull &&
                kNatives[i].id != 0x8D7FC24751107432ull && kNatives[i].id != 0x0067EE82A39D21CFull)  // known busy ones
                g_order.push_back(i);
        util::log("research: %zu natives to watch (%zu left out as hot by earlier recordings)", g_order.size(), skip.size());
        std::stable_sort(g_order.begin(), g_order.end(), [](int a, int b) { return rank(kNatives[a].name, kNatives[a].id) < rank(kNatives[b].name, kNatives[b].id); });
    }
    static int settle = 0;  // frames to let the average catch up after a batch
    if (settle > 0) --settle;
    if (g_was && !g_capped && g_at < g_order.size() && g_frames > 30 && settle == 0) {  // registered once per session, spread over frames
        if (g_frameBase <= 0) g_frameBase = g_frameAvg;
        if (g_frameAvg > g_frameBase * 1.5 + 0.008) {  // relative only: Nate's game runs at 36 ms a frame to begin with
            g_capped = true;
            util::log("research: frames went from %.1f to %.1f ms: no more natives watched (%d of %zu); the last ten added:", g_frameBase * 1000,
                      g_frameAvg * 1000, g_registered, g_order.size());
            for (size_t j = g_at >= 10 ? g_at - 10 : 0; j < g_at; ++j)
                util::log("research:   %s 0x%016llX", kNatives[g_order[j]].name, (unsigned long long)kNatives[g_order[j]].id);
        } else {
            WatchFn f = watchFn();
            settle = 6;
            for (int k = 0; k < 10 && g_at < g_order.size(); ++k, ++g_at) {
                if (f(kNatives[g_order[g_at]].id, watcher)) ++g_registered;
                else ++g_refused;
            }
            if (g_at >= g_order.size())
                util::log("research: watching %d natives (%d refused); frames %.1f ms (%.1f before)", g_registered, g_refused,
                          g_frameAvg * 1000, g_frameBase * 1000);
        }
    }
    if (g_was && now - g_startedAt > 600) {  // ten minutes at most
        g_on = false;
        util::log("research: stopped after ten minutes");
    }
}

}  // namespace research
