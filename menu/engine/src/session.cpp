// Outfit & Body Manager 1.4.1: a game that ZexM runs (its multiplayer, beta 0.4.2 of 25 December 2026).
//
// Nate, 26 Dec: "multiplayer mod just released would like to fix so menu can be capable with it", and "i think it only works if the
// server allows it or its in a self hosted server which is what im expecting".
//
// What its own pages say, read that day: the launcher starts the player's own runner with its engine, 6m.dll, in the game; the
// server dresses each player from its database when they join, looks at the clothes for about 9 seconds after that and asks for
// them again up to twice; F8 is its console. There's no setting a server could allow or refuse other mods with
// (sv_scriptHookAllowed is read and does nothing), and the server a player makes with the launcher runs on their own PC, for
// them alone (6m-serveur.exe). None of this file has been tried in the game.
//
// So, when 6m.dll is in the game:
//  * the menu works only while the game is connected to 6m-serveur.exe on this same PC: your own server. Anywhere else, and
//    whenever that can't be told, it does nothing at all and its Home says why. That's for the owner of a server to decide, and
//    ZexM gives them no way to say yes yet.
//  * nothing goes back on by itself there (a look after a load, a repair, Keep It On, Stay Undressed, waiting saves): the
//    server dresses the player, and the two would undress each other.
//  * what the menu remembers of a character is kept apart from story mode (OutfitBodyManager\zexm, empty at each start), so
//    a story look doesn't land on the character of a server, nor theirs on Jason or Lucia. Outfits, characters and settings
//    are the same ones.
//  * it stays off until ZexM is done with your arrival (Nate, 26 Dec: "i cant load in now i think zexm is getting confused why my ped
//    i spawn in normally as isnt loading"): ZexM keeps its loading screen until the person and the clothes it keeps are on, and
//    looks at them for some seconds more. Nothing of ours runs in that time. It's over when you walk or drive by yourself and
//    the same person has had the same things on for kCalm seconds. Another ped or model (its character screen, a new join): again.
// Without 6m.dll nothing here does anything.
#include "obm_engine.h"
#include "core.h"

#ifdef _WIN32
#include <tlhelp32.h>
#endif
#include <algorithm>
#include <cstring>

namespace session {
namespace {
constexpr double kLookEvery = 2.0;
constexpr double kGoneFor = 4.0;  // no connection to the own server for this long: not there any more
bool g_on = false;    // ZexM runs this game
bool g_late = false;  // its engine came after the menu had read story mode's files: hands off until the next start
bool g_mine = false;
double g_next = 0, g_mineAt = -1e9;
constexpr double kCalm = 12.0;  // (ZexM looks for 9 s)
bool g_arrived = false, g_moved = false;
Ped g_ped;
uint64_t g_model = 0;
double g_calmAt = -1;
std::vector<uint32_t> g_worn;
std::string g_said;
#ifdef OBM_TEST
bool g_testEngine = false, g_testWalks = true;
std::vector<Link> g_testLinks;
#endif

bool engineHere(std::string* where) {
#ifdef OBM_TEST
    if (where) *where = "6m.dll";
    return g_testEngine;
#elif defined(_WIN32)
    const HMODULE m = GetModuleHandleW(L"6m.dll");
    if (!m) return false;
    wchar_t p[MAX_PATH] = {};
    const DWORD n = GetModuleFileNameW(m, p, MAX_PATH);
    if (where) *where = n && n < MAX_PATH ? util::toUtf8(p) : "6m.dll";
    return true;
#else
    (void)where;
    return false;
#endif
}

#if defined(_WIN32) && !defined(OBM_TEST)
// iphlpapi.dll's tables, laid out as Windows documents them (its header needs winsock2.h before windows.h)
struct Row4 { DWORD state, la, lp, ra, rp, pid; };
struct Row6 { BYTE la[16]; DWORD ls, lp; BYTE ra[16]; DWORD rs, rp, state, pid; };
using TableFn = DWORD(WINAPI*)(void*, DWORD*, BOOL, ULONG, int, ULONG);
constexpr DWORD kEstablished = 5;
uint16_t port(DWORD p) { return uint16_t(((p & 0xFF) << 8) | ((p >> 8) & 0xFF)); }
bool table(TableFn fn, ULONG family, std::vector<BYTE>* out) {
    DWORD size = 0;
    for (int i = 0; i < 4; ++i) {  // it can grow between two calls
        const DWORD r = fn(out->empty() ? nullptr : out->data(), &size, FALSE, family, 5 /* TCP_TABLE_OWNER_PID_ALL */, 0);
        if (r == NO_ERROR && !out->empty()) return true;
        if (r != ERROR_INSUFFICIENT_BUFFER || size > 16u << 20) return false;
        out->assign(size_t(size) + 1024, 0);
        size = DWORD(out->size());
    }
    return false;
}
std::vector<Link> links() {
    std::vector<Link> v;
    static const HMODULE lib = LoadLibraryW(L"iphlpapi.dll");
    static const TableFn fn = lib ? reinterpret_cast<TableFn>(reinterpret_cast<void*>(GetProcAddress(lib, "GetExtendedTcpTable"))) : nullptr;
    if (!fn) return v;
    std::vector<BYTE> b;
    if (table(fn, 2 /* AF_INET */, &b) && b.size() >= 4) {
        const DWORD n = *reinterpret_cast<const DWORD*>(b.data());
        const Row4* r = reinterpret_cast<const Row4*>(b.data() + 4);
        for (DWORD i = 0; i < n && 4 + (size_t(i) + 1) * sizeof(Row4) <= b.size(); ++i) {
            if (r[i].state != kEstablished) continue;
            Link l;  // as IPv6 writes an IPv4 address, so the two tables compare
            l.la[10] = l.la[11] = l.ra[10] = l.ra[11] = 0xFF;
            memcpy(&l.la[12], &r[i].la, 4), memcpy(&l.ra[12], &r[i].ra, 4);
            l.lp = port(r[i].lp), l.rp = port(r[i].rp), l.pid = r[i].pid;
            v.push_back(l);
        }
    }
    b.clear();
    if (table(fn, 23 /* AF_INET6 */, &b) && b.size() >= 4) {
        const DWORD n = *reinterpret_cast<const DWORD*>(b.data());
        const Row6* r = reinterpret_cast<const Row6*>(b.data() + 4);
        for (DWORD i = 0; i < n && 4 + (size_t(i) + 1) * sizeof(Row6) <= b.size(); ++i) {
            if (r[i].state != kEstablished) continue;
            Link l;
            memcpy(l.la.data(), r[i].la, 16), memcpy(l.ra.data(), r[i].ra, 16);
            l.lp = port(r[i].lp), l.rp = port(r[i].rp), l.pid = r[i].pid;
            v.push_back(l);
        }
    }
    return v;
}
std::string programOf(uint32_t pid) {
    std::string name;
    const HANDLE h = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (h == INVALID_HANDLE_VALUE) return name;
    PROCESSENTRY32W e{};
    e.dwSize = sizeof e;
    for (BOOL ok = Process32FirstW(h, &e); ok; ok = Process32NextW(h, &e))
        if (e.th32ProcessID == pid) { name = util::toUtf8(e.szExeFile); break; }
    CloseHandle(h);
    return name;
}
uint32_t self() { return GetCurrentProcessId(); }
#elif defined(OBM_TEST)
std::vector<Link> links() { return g_testLinks; }
std::string programOf(uint32_t pid) { return pid == 77 ? "6m-serveur.exe" : pid == 78 ? "6M.exe" : ""; }
uint32_t self() { return 1; }
#else
std::vector<Link> links() { return {}; }
std::string programOf(uint32_t) { return {}; }
uint32_t self() { return 0; }
#endif

// The game's connections: is one of them to ZexM's server on this PC?
bool ownServer() {
    const std::vector<Link> all = links();
    const std::vector<uint32_t> ends = localEnds(all, self());
    bool mine = false;
    std::string here;
    for (uint32_t pid : ends) {
        const std::string n = programOf(pid);
        mine = mine || util::lower(n) == "6m-serveur.exe";
        here += (here.empty() ? "" : ", ") + (n.empty() ? std::string("a program that can't be named") : n);
    }
    const size_t game = size_t(std::count_if(all.begin(), all.end(), [](const Link& l) { return l.pid == self(); }));
    const std::string say = util::fmt("%s; the game's connections that end on this PC: %s%s", mine ? "your own server" : "not your own server",
                                      here.empty() ? "none" : here.c_str(), game ? "" : " (it has no connection at all now)");
    if (say != g_said) g_said = say, util::log("zexm: %s", say.c_str());
    return mine;
}
}  // namespace

namespace {
bool walks(const Ped& p) {
#ifdef OBM_TEST
    (void)p;
    return g_testWalks;
#else
    return TASK::IS_PED_WALKING(p) || TASK::IS_PED_RUNNING(p) || TASK::IS_PED_SPRINTING(p) ||
           (PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) && ENTITY::GET_ENTITY_SPEED(p) > 1.f);
#endif
}
void arrivalAgain() { g_arrived = g_moved = false, g_ped = Ped{}, g_model = 0, g_calmAt = -1, g_worn.clear(); }
// Only looks, and reads what's worn only once you walk.
void arrivalTick(double now) {
    const Ped me = game::me();
    if (!g_mine || !game::exists(me) || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) {
        if (!g_mine || !g_arrived) arrivalAgain();  // (a fade in the middle of the game changes nobody)
        return;
    }
    const uint64_t model = game::modelOf(me);
    if (me != g_ped || model != g_model) {
        if (g_arrived) util::log("zexm: another person now (model 0x%016llX): the menu waits until ZexM is done with them", (unsigned long long)model);
        arrivalAgain();
        g_ped = me, g_model = model;
    }
    if (g_arrived) return;
    if (!g_moved) {
        if (!walks(me)) return;
        g_moved = true;
    }
    std::vector<metaped::Worn> on;
    if (!metaped::worn(me, &on, nullptr)) on.clear();
    std::vector<uint32_t> items;
    for (const metaped::Worn& x : on) if (x.item) items.push_back(x.item);
    std::sort(items.begin(), items.end());
    if (g_calmAt < 0 || items != g_worn) {
        g_worn = items, g_calmAt = now;
        return;
    }
    if (now - g_calmAt < (items.empty() ? 3 * kCalm : kCalm)) return;  // (what's worn can't be read: walking about has to do)
    g_arrived = true;
    util::log("zexm: ZexM is done loading you (model 0x%016llX, %zu pieces on, the same for %.0f s): the menu is ready", (unsigned long long)model, g_worn.size(), now - g_calmAt);
}
}  // namespace

// Which programs on this PC hold the other end of a connection of process `pid` (each once). A connection within one PC is in the
// table twice, once from each end.
std::vector<uint32_t> localEnds(const std::vector<Link>& all, uint32_t pid) {
    std::vector<uint32_t> out;
    for (const Link& a : all) {
        if (a.pid != pid) continue;
        for (const Link& b : all)
            if (b.pid != pid && b.lp == a.rp && b.rp == a.lp && b.la == a.ra && b.ra == a.la && std::find(out.begin(), out.end(), b.pid) == out.end())
                out.push_back(b.pid);
    }
    return out;
}

// UI fiber, once, before anything reads or writes what the menu remembers.
void start() {
    std::string where;
    g_on = engineHere(&where);
    if (!g_on) return;
    const std::wstring dir = util::stateDir();
    CreateDirectoryW(dir.c_str(), nullptr);
    for (const wchar_t* f : {L"wear_look.ini", L"state.ini", L"outfits.ini", L"picks.ini", L"body_layers.ini", L"game_slots.ini", L"restore_point.ini",
                             L"haircolour.ini", L"bodyshape.ini", L"keep_on.ini", L"faces.ini"})
        DeleteFileW((dir + f).c_str());
    util::log("zexm: ZexM runs this game (%s): the menu works on a server of your own on this PC only, puts nothing back by itself, and keeps story mode's looks out of it",
              where.c_str());
}

bool on() { return g_on; }
// Also as Jason or Lucia (a server without a character script can have you as one of them): what the story does with its two leads,
// another ped in their place among it, is not for a ped that ZexM made.
bool ownPed() { return g_on ? game::exists(game::me()) : story(); }
// 2.0.0 beta 5 (Nate: "a clean or reliable way we could make it so we aren't neither jason or lucia"): a ped of your own in story mode is
// dressed, saved and changed the way a ZexM server's is; the Jason or Lucia you were waits out of sight, with nothing of it on them.
bool story() { return !g_on && game::transformed() && game::exists(game::me()) && game::lead() < 0; }
bool allowed() { return !g_on || (g_mine && !g_late && g_arrived); }
bool arriving() { return g_on && g_mine && !g_late && !g_arrived; }
bool late() { return g_late; }

// UI fiber, every frame. True: the rest of the menu runs this frame.
bool tick(double now) {
    if (now < g_next) return allowed();
    g_next = now + kLookEvery;
    if (!g_on) {
        std::string where;
        if (!engineHere(&where)) return true;
        g_on = g_late = true;
        util::log("zexm: ZexM's engine (%s) came after the menu had started: the menu stays off until the game is started again", where.c_str());
    }
    if (g_late) return false;
    if (ownServer()) g_mineAt = now, g_mine = true;
    else if (g_mine && now - g_mineAt >= kGoneFor) g_mine = false;
    arrivalTick(now);
    return allowed();
}

#ifdef OBM_TEST
void testEngine(bool here, const std::vector<Link>& l) { g_testEngine = here, g_testLinks = l, g_next = 0; }
void testWalks(bool on) { g_testWalks = on; }
void testReset() { arrivalAgain(), g_testWalks = true, g_on = g_late = g_mine = g_testEngine = false, g_testLinks.clear(), g_next = 0, g_mineAt = -1e9, g_said.clear(); }
#endif
}  // namespace session
