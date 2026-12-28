// Engine - the story's mission icons while you're somebody else (2.0.0 beta 9).
//
// Nate, 27 Dec: "you can remove the mission icons for the ped too. its not relevant for it". Missions need Jason or Lucia, so while
// you're a ped of your own the map and the minimap leave their icons out. Nothing of the story changes: the icons stay where they are,
// with the game's own "hidden" modifier on them (BLIP_ADD_MODIFIER, blip_modifier_hidden, as its scripts hide one), and that comes off
// again the moment you're Jason or Lucia. Icons aren't in a save of the game: a load or a restart makes them all again, shown.
//
// Which ones are missions: the game keeps every icon in one table, each with the name of its style. blip_style_mission and the grey one
// with a clock are the story's; shops, safehouses, activities, your waypoint and other mods' icons are of other styles and stay.
// Where the table is and how an icon lies in it: viper (GPL-3.0-or-later), VI-MP (GPL-3.0-or-later) and ViceHook, facts only, no code.
// It must never cost you a mission's icon (28 Dec, Nate: a drop-off that didn't show; that was beta 5, without this): only when it's
// certain that no mission runs, everything back at once otherwise, and before the first ones go, one is hidden and brought back to see
// that it does come back. If not, none is ever hidden.
// Game build 1.0.2.1 only: the instruction that reads the table is checked first, and without it the icons are left alone.
#include "obm_engine.h"

#include "gameimage.h"

#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <set>

namespace mapicons {
#ifdef OBM_TEST
std::function<bool(std::vector<Icon>*)> simRead;
#endif
namespace {
constexpr uint32_t kMission = 0x63B83205u;  // blip_style_mission
constexpr uint32_t kTimed = 0x50A12A3Au;    // its name isn't known: the grey one with a clock, for a mission that waits for its hour
constexpr uint32_t kHidden = 0xB946AEF0u;   // blip_modifier_hidden
constexpr uint64_t kAdd = 0x40E921D099D2C9B5ull, kRemove = 0xC2873E904FA62842ull;

bool g_read = false;
int g_state = 0;  // 0 not looked at, 1 the table is there, -1 not on this game
std::set<int> g_hid;
int g_back = 0;    // how often they were asked back since you're Jason or Lucia
double g_next = 0;
// The try with one icon: 0 not made, 1 asked to hide, 2 asked back, 3 it works, -1 it doesn't.
int g_try = 0, g_tryId = 0;
double g_tryTill = 0;

std::wstring path() { return util::dataDir() + L"hidden_icons.txt"; }
std::string session() {  // this run of the game
#if defined(_WIN32)
    FILETIME made{}, a, b, c;
    GetProcessTimes(GetCurrentProcess(), &made, &a, &b, &c);
    return util::fmt("%lu-%08lX%08lX", GetCurrentProcessId(), made.dwHighDateTime, made.dwLowDateTime);
#else
    return "test";
#endif
}
// Kept in a file for this run only: the mod loaded again while you were a ped still brings them back.
void keep() {
    std::string t = session() + "\n";
    for (int id : g_hid) t += util::fmt("%d\n", id);
    util::writeFileSoon(path(), t);
}
void readKept() {
    if (g_read) return;
    g_read = true;
    const std::vector<std::string> l = util::readLines(path());
    if (l.empty() || util::trim(l[0]) != session()) return;
    for (size_t i = 1; i < l.size() && i < 4096; ++i)
        if (const int id = atoi(l[i].c_str())) g_hid.insert(id);
    if (!g_hid.empty()) util::log("map icons: %zu of the story's were left out when the mod was loaded again", g_hid.size());
}

#if defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kSite = 0x00C1C166u, kTable = 0x07BC6828u;  // mov rcx, [table]
constexpr uint8_t kSiteBytes[] = {0x48, 0x8B, 0x0D, 0xBB, 0xA6, 0xFA, 0x06};
constexpr uint32_t kSize = 0x150, kStyle = 0x88, kMods = 0x48, kModCount = 0x44, kId = 0x140, kGoing = 0x14A;
bool peek(uint64_t at, void* out, size_t n) {
    if (at < 0x10000) return false;
    __try {
        memcpy(out, reinterpret_cast<const void*>(at), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool read(std::vector<Icon>* out) {
    const uint64_t base = reinterpret_cast<uint64_t>(getGameBase());
    if (!g_state) {
        uint8_t is[sizeof kSiteBytes] = {};
        uint32_t pe = 0, stamp = 0, size = 0;
        const bool ok = base && peek(base + 0x3C, &pe, 4) && pe < 0x1000 && peek(base + pe + 8, &stamp, 4) && peek(base + pe + 0x50, &size, 4) && gameimage::known(stamp, size) && peek(base + kSite, is, sizeof is) && !memcmp(is, kSiteBytes, sizeof is);
        g_state = ok ? 1 : -1;
        if (!ok) util::log("map icons: the game's table of them isn't where 1.0.2.1 has it: the mission icons stay on the map");
    }
    if (g_state < 0) return false;
    struct { uint64_t at; uint32_t stride, count; } t{};
    uint64_t table = 0;
    if (!peek(base + kTable, &table, 8) || !table || !peek(table, &t, sizeof t) || t.stride != kSize || !t.at || t.count > 200000) return false;
    for (uint32_t i = 0; i < t.count; ++i) {
        const uint64_t b = t.at + uint64_t(i) * kSize;
        uint32_t id = 0;
        uint8_t going = 0;
        if (!peek(b + kId, &id, 4)) return false;
        if (!id || (id >> 8) != i || !peek(b + kGoing, &going, 1) || going) continue;  // (an icon's id has its own place in it)
        Icon x;
        x.id = int(id);
        uint32_t n = 0;
        uint64_t mods = 0;
        if (!peek(b + kStyle, &x.style, 4) || !peek(b + kModCount, &n, 4) || !peek(b + kMods, &mods, 8)) continue;
        for (uint32_t k = 0; k < n && k < 16; ++k) {
            uint32_t m = 0;
            if (!peek(mods + k * 4, &m, 4)) break;
            x.hidden = x.hidden || m == kHidden;
        }
        out->push_back(x);
    }
    return true;
}
#else
bool read(std::vector<Icon>* out) {
#ifdef OBM_TEST
    return simRead && simRead(out);
#else
    (void)out;
    return false;
#endif
}
#endif

bool story(uint32_t style) { return style == kMission || style == kTimed; }
void sayKinds(const std::vector<Icon>& v) {  // once a session: which kinds are on the map, for the ones still to be named
    static bool said = false;
    if (said) return;
    said = true;
    static const std::map<uint32_t, const char*> names = [] {
        std::map<uint32_t, const char*> m;
        for (const char* n : {"blip_style_mission", "blip_style_activity", "blip_style_safehouse", "blip_style_store", "blip_style_waypoint", "blip_style_objective", "blip_style_personal_vehicle",
                              "blip_style_investigation", "blip_style_friendly", "blip_style_enemy", "blip_style_neutral", "blip_style_companion", "blip_style_parking_spot", "blip_style_objective_minor"})
            m[util::joaat(n)] = n + 11;
        return m;
    }();
    std::map<uint32_t, int> n;
    for (const Icon& x : v) ++n[x.style];
    std::string t;
    int k = 0;
    for (const auto& s : n) {
        if (++k > 40) break;
        const auto is = names.find(s.first);
        t += util::fmt("%s%08X%s%s%s %d", t.empty() ? "" : ", ", s.first, is != names.end() ? " (" : "", is != names.end() ? is->second : "", is != names.end() ? ")" : "", s.second);
    }
    util::log("map icons: %zu on the map, by kind: %s", v.size(), t.c_str());
}
void show() {  // the ones that were left out are there again
    std::vector<Icon> v;
    const bool known = read(&v);
    std::map<int, bool> hidden;
    for (const Icon& x : v) hidden[x.id] = x.hidden;
    int back = 0, gone = 0;
    for (auto it = g_hid.begin(); it != g_hid.end();) {
        const auto x = hidden.find(*it);
        if (known && x == hidden.end()) { ++gone, it = g_hid.erase(it); continue; }     // the game took it off, or a load made them all anew
        if (known && !x->second) { ++back, it = g_hid.erase(it); continue; }            // shown
        vh::invoke<BOOL>(kRemove, *it, kHidden);
        ++it;
    }
    ++g_back;
    if (g_hid.empty() || g_back > 20) {
        util::log("map icons: the story's icons are back (%d looked at, %d gone meanwhile%s)", back, gone, g_hid.empty() ? "" : util::fmt(", %zu wouldn't come back", g_hid.size()).c_str());
        g_hid.clear(), g_back = 0;
    }
    keep();
}
bool tried(const std::vector<Icon>& v, double now) {
    if (g_try == 3 || g_try < 0) return g_try == 3;
    if (!g_try) {
        for (const Icon& x : v)
            if (story(x.style) && !x.hidden) {
                g_try = 1, g_tryId = x.id, g_tryTill = now + 5.0;
                g_hid.insert(x.id), keep();
                vh::invoke<BOOL>(kAdd, x.id, kHidden);
                break;
            }
        return false;
    }
    const Icon* it = nullptr;
    for (const Icon& x : v) if (x.id == g_tryId) it = &x;
    if (!it) { g_hid.erase(g_tryId), keep(), g_try = 0; return false; }  // gone: with another one
    if (g_try == 1 && it->hidden) g_try = 2, g_tryTill = now + 5.0;
    if (g_try == 2 && !it->hidden) {
        g_hid.erase(g_tryId), keep(), g_try = 3;
        util::log("map icons: one was hidden and came back: the story's can be left out");
        return true;
    }
    if (g_try == 2 || now > g_tryTill) vh::invoke<BOOL>(kRemove, g_tryId, kHidden);
    if (now > g_tryTill) {
        util::log("map icons: one %s when it was tried: the mission icons stay on the map", g_try == 1 ? "wasn't hidden" : "didn't come back");
        g_try = -1;
    }
    return false;
}
}  // namespace

int hiddenNow() { return int(g_hid.size()); }
// UI fiber, every frame, also where the rest of the menu is off. setting: Hide Mission Icons as a Ped.
void frame(double now, bool setting) {
    tick(now, setting && session::story() && weatherfix::missionNow() == 0 && !CAM::IS_SCREEN_FADED_OUT());  // (not known: no)
}
// away: you're somebody else, in free roam, and the setting is on.
void tick(double now, bool away) {
    readKept();
    if (!away) {
        if (g_try == 1 || g_try == 2) g_try = 0;  // cut short: tried afresh next time
        if (!g_hid.empty() && (g_back == 0 || now >= g_next)) show(), g_next = now + 0.5;
        else if (g_hid.empty()) g_next = 0;
        return;
    }
    g_back = 0;
    if (now < g_next) return;
    if (g_try < 0) {  // the one it was tried with: asked back till it is
        if (!g_hid.empty()) show(), g_next = now + 0.5;
        return;
    }
    g_next = now + (g_try == 3 ? 1.0 : 0.2);  // the story puts new ones up as it goes
    std::vector<Icon> v;
    if (!read(&v) || !tried(v, now)) return;
    int fresh = 0;
    for (const Icon& x : v) {
        if (!story(x.style) || x.hidden) continue;  // (one the story itself hides is the story's to show)
        if (!vh::invoke<BOOL>(kAdd, x.id, kHidden)) continue;
        fresh += g_hid.insert(x.id).second;
    }
    if (!v.empty()) sayKinds(v);
    if (fresh) util::log("map icons: %d of the story's left out while you're a ped of your own (%zu in all)", fresh, g_hid.size()), keep();
}
#ifdef OBM_TEST
void testReset(bool keepFile) { g_hid.clear(), g_read = false, g_back = 0, g_next = 0, g_try = 0; if (!keepFile) util::writeFileSoon(path(), ""); }
#endif
}  // namespace mapicons
