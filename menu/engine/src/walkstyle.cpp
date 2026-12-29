// Outfit & Body Manager 2.0.0 beta 10 - walking styles: the way you walk is somebody else's (Nate, 28 Dec: "i want walking styles").
//
// How the game picks a walk (game build 1.0.2.1), from the research published with the Modmee Character Editor (GPL-3.0; this file is
// written here from those facts, none of its code is used): the walk, stand and run animations of a person are one named set. A ped's
// moving part (found by the number at ped +0x9C) has, 0x1FD0 in, the name of the set it wants at +0x150 and the set in use at +0x158
// (its name 8 in). The game compares the two at every update and changes over by itself, and leaves things as they are for a name it
// doesn't know. A person's own set comes from their model: model info +0x1FC names a group, the group gives a set; +0x43F9 = 1 asks the
// game to pick again that way. Model info +0x254 names how fast they walk, which a script call can give anybody.
//
// So one name is written, on the one you play and nobody else, and only a name the game gave for a model of its own. The bytes of every
// routine used are checked first, each read and write is under SEH, and a fault or a set the game doesn't change over to switches it off
// or takes it back. Aiming, a weapon in your hands, a fight, cover, vehicles, swimming, climbing, falling and missions have your own walk:
// somebody in the street has no animations for those.
// Kept for Jason, for Lucia and for each ped of your own apart (walks.ini). Saved outfits and characters know nothing about it.
// Not tried in the game yet.
#include "obm_engine.h"

#include <cstring>
#include <map>
#include <set>

namespace walkstyle {
namespace {
constexpr uint32_t kUnread = 0xFFFFFFFFu;
struct Pick { uint64_t model = 0; std::string name; };
std::map<std::string, Pick> g_picks;  // "lucia", "jason", "ped_<model>"
bool g_read = false;
struct Live {
    Ped ped;
    uint32_t set = 0, was = 0;  // what's written on them (0 nothing), and what the game had there
    double at = 0;              // when; -1: seen in use
    bool pace = false;
    int taken = 0;              // how often the game put its own back
} g_live;
double g_next = 0, g_quiet = 0;
std::set<uint32_t> g_refused;  // sets the game didn't change over to, this session

// ---- the game
#ifdef OBM_TEST
}  // namespace
std::function<uint32_t(uint64_t, uint32_t*)> simSet;  // a model's set, and its pace
uint32_t simWant = 0, simUse = 0;                      // on the one you play
bool simAgain = false, simBusy = false;
namespace {
bool ready() { return bool(simSet); }
uint32_t setOf(uint64_t model, uint32_t* pace) { return simSet ? simSet(model, pace) : 0; }
bool now(const Ped&, uint32_t* want, uint32_t* use) { return *want = simWant, *use = simUse, true; }
bool put(const Ped&, uint32_t set) { return simWant = set, simAgain = false, true; }
bool again(const Ped&) { return simAgain = true, simWant = 0, true; }
#elif defined(_WIN32) && defined(_MSC_VER)
constexpr uint32_t kMoving = 0x04D9F7C0, kSwitch = 0x0087B1A0, kSetByName = 0x004F8BC0, kGroupByName = 0x004F8BE0, kGroupPick = 0x004F8C60, kInfoOf = 0x000BF810;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[32]; };
const Sig kSigs[] = {
    {kMoving, 32, {0x89, 0xc8, 0x25, 0x00, 0x00, 0x3e, 0x00, 0x3d, 0x00, 0x00, 0x06, 0x00, 0x75, 0x3a, 0x81, 0xe1, 0xff, 0xff, 0x01, 0x00, 0x0f, 0xaf, 0x0d, 0xf1, 0xf6, 0xe1, 0x05, 0x48, 0x8b, 0x05, 0xf6, 0xf6}},
    {kSwitch, 32, {0x56, 0x48, 0x83, 0xec, 0x20, 0x48, 0x89, 0xce, 0x8b, 0x89, 0x50, 0x01, 0x00, 0x00, 0x48, 0x8b, 0x86, 0x58, 0x01, 0x00, 0x00, 0x48, 0x85, 0xc0, 0x74, 0x05, 0x3b, 0x48, 0x08, 0x74, 0x31, 0xe8}},  // the change over: reads +0x150, +0x158 and 8 in
    {kSetByName, 28, {0x48, 0x8b, 0x05, 0x61, 0xd1, 0x8c, 0x09, 0x41, 0x89, 0xc8, 0x8b, 0x88, 0x40, 0x06, 0x00, 0x00, 0x48, 0x8b, 0x90, 0x48, 0x06, 0x00, 0x00, 0xe9, 0x64, 0xef, 0x67, 0x02}},
    {kGroupByName, 28, {0x48, 0x8b, 0x05, 0x41, 0xd1, 0x8c, 0x09, 0x41, 0x89, 0xc8, 0x8b, 0x88, 0x60, 0x06, 0x00, 0x00, 0x48, 0x8b, 0x90, 0x68, 0x06, 0x00, 0x00, 0xe9, 0x44, 0xef, 0x67, 0x02}},
    {kGroupPick, 32, {0x56, 0x44, 0x8b, 0x51, 0x18, 0x49, 0x89, 0xd1, 0x45, 0x85, 0xd2, 0x74, 0x49, 0x41, 0x0f, 0xb7, 0xc0, 0x31, 0xd2, 0x41, 0xf7, 0xf2, 0x44, 0x0f, 0xb7, 0x51, 0x10, 0x31, 0xc0, 0x4d, 0x85, 0xd2}},
    {kInfoOf, 16, {0x56, 0x57, 0x55, 0x53, 0x48, 0x85, 0xc9, 0x74, 0x4b, 0x44, 0x8b, 0x15, 0xb4, 0x64, 0x61, 0x07}},
};
uint64_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 ready, -1 off
void fault(const char* what) { g_state = -1, util::log("walk: %s faulted: off for this session", what); }
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE)) return false;
    return true;
}
bool ready() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !readable(g_base + 0x3C, 4)) return false;
    memcpy(&pe, reinterpret_cast<const void*>(g_base + 0x3C), 4);
    if (pe < 0x40 || pe > 0x1000 || !readable(g_base + pe, 0x60)) return false;
    memcpy(&stamp, reinterpret_cast<const void*>(g_base + pe + 8), 4);
    memcpy(&size, reinterpret_cast<const void*>(g_base + pe + 0x18 + 0x38), 4);
    if (!gameimage::known(stamp, size)) return util::log("walk: off: not game build 1.0.2.1"), false;
    for (const Sig& s : kSigs)
        if (!gameimage::same(s.rva, s.b, s.n)) return util::log("walk: off: the game's code at %08X isn't the expected one (another mod may have changed it)", s.rva), false;
    g_state = 1;
    return true;
}
// (no C++ objects with destructors in these: SEH)
int guardedSetOf(uint64_t model, uint32_t* set, uint32_t* pace) {
    __try {
        uint32_t id = 0xFFFFFFFFu;
        const uint64_t info = reinterpret_cast<uint64_t (*)(uint64_t, uint32_t*, uint8_t)>(g_base + kInfoOf)(model, &id, 0);
        if (info < 0x10000) return 0;
        const uint32_t group = *reinterpret_cast<const uint32_t*>(info + 0x1FC);
        *pace = *reinterpret_cast<const uint32_t*>(info + 0x254);
        if (!group) return 0;
        const uint64_t g = reinterpret_cast<uint64_t (*)(uint32_t)>(g_base + kGroupByName)(group);
        if (g < 0x10000) return 0;
        reinterpret_cast<void (*)(uint64_t, uint32_t*, uint16_t)>(g_base + kGroupPick)(g, set, 0);
        if (*set && reinterpret_cast<uint64_t (*)(uint32_t)>(g_base + kSetByName)(*set) < 0x10000) *set = 0;  // the game doesn't know it
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
int guardedPart(uint64_t ped, uint64_t* part, uint32_t* want, uint32_t* use) {
    __try {
        const uint64_t c = reinterpret_cast<uint64_t (*)(uint32_t)>(g_base + kMoving)(*reinterpret_cast<const uint32_t*>(ped + 0x9C));
        if (c < 0x10000) return 0;
        *part = c + 0x1FD0;
        *want = *reinterpret_cast<volatile const uint32_t*>(*part + 0x150);
        const uint64_t in = *reinterpret_cast<volatile const uint64_t*>(*part + 0x158);
        *use = in < 0x10000 ? 0 : *reinterpret_cast<const uint32_t*>(in + 8);
        return 1;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
}
bool guardedPut(uint64_t part, uint32_t set) {  // 0: the game picks again
    __try {
        if (set) *reinterpret_cast<volatile uint32_t*>(part + 0x150) = set;
        else *reinterpret_cast<volatile uint8_t*>(part + 0x43F9) = 1;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
uint32_t setOf(uint64_t model, uint32_t* pace) {
    uint32_t set = 0;
    if (!ready() || !model) return 0;
    const int r = guardedSetOf(model, &set, pace);
    if (r < 0) return fault("reading a person's walk"), 0u;
    return r ? set : 0;
}
bool part(const Ped& p, uint64_t* at, uint32_t* want, uint32_t* use) {
    if (!ready()) return false;
    const uint64_t ped = metaped::pedObject(p);
    if (!ped) return false;
    const int r = guardedPart(ped, at, want, use);
    if (r < 0) return fault("reading your walk"), false;
    return r > 0;
}
bool now(const Ped& p, uint32_t* want, uint32_t* use) { uint64_t at = 0; return part(p, &at, want, use); }
bool put(const Ped& p, uint32_t set) {
    uint64_t at = 0;
    uint32_t w = 0, u = 0;
    if (!part(p, &at, &w, &u)) return false;
    if (!guardedPut(at, set)) return fault("changing your walk"), false;
    return true;
}
bool again(const Ped& p) { return put(p, 0); }
#else
bool ready() { return false; }
uint32_t setOf(uint64_t, uint32_t*) { return 0; }
bool now(const Ped&, uint32_t*, uint32_t*) { return false; }
bool put(const Ped&, uint32_t) { return false; }
bool again(const Ped&) { return false; }
#endif

// ---- who has which
std::wstring path() { return util::stateDir() + L"walks.ini"; }
void read() {
    if (g_read) return;
    g_read = true;
    util::Ini f;
    if (!f.load(path())) return;
    for (const auto& kv : f.kv) {
        const size_t at = kv.second.find('|');
        Pick p;
        p.model = strtoull(kv.second.c_str(), nullptr, 16);
        if (at != std::string::npos) p.name = kv.second.substr(at + 1);
        if (p.model && !p.name.empty()) g_picks[kv.first] = p;
    }
}
void write() {
    util::Ini f;
    for (const auto& x : g_picks) f.set(x.first, util::fmt("%016llX|%s", (unsigned long long)x.second.model, x.second.name.c_str()));
    f.saveSoon(path(), "# Outfit & Body Manager: whose walk Jason, Lucia and each ped of your own has");
}
bool (*g_pedOn)(int) = nullptr;
std::string whose() {
    const int w = game::lead();
    if (w == 0 || w == 1) return std::string(w ? "jason" : "lucia") + (g_pedOn && g_pedOn(w) ? "_ped" : "");
    return session::story() ? util::fmt("ped_%016llX", (unsigned long long)game::modelOf(game::me())) : "";
}
// Why your own walk is on for now (nullptr: nothing in the way).
const char* busy(const Ped& me) {
#ifdef OBM_TEST
    if (simBusy) return "a weapon in hand";
#endif
    if (weatherfix::missionNow() == 1) return "a mission";
    if (ENTITY::IS_ENTITY_DEAD(me)) return "down";
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) return "a vehicle";
#ifndef OBM_TEST
    if (WEAPON::IS_PED_ARMED(me, 7) || vh::invoke<BOOL>(0x4A3021953243129Dull, me) || PED::IS_PED_SHOOTING(me)) return "a weapon in hand";  // (the call: IS_PED_AIMING)
    if (PED::IS_PED_IN_MELEE_COMBAT(me) || PED::IS_PED_GOING_INTO_COVER(me)) return "a fight";
    if (PED::IS_PED_SWIMMING(me) || PED::IS_PED_SWIMMING_UNDER_WATER(me)) return "swimming";
    if (PED::IS_PED_CLIMBING(me) || PED::_IS_PED_CLIMBING_LADDER(me) || PED::IS_PED_VAULTING(me)) return "climbing";
    if (PED::IS_PED_FALLING(me) || PED::IS_PED_RAGDOLL(me) || TASK::IS_PED_GETTING_UP(me) || PED::IS_PED_IN_PARACHUTE_FREE_FALL(me)) return "falling";
#endif
    return nullptr;
}
void off(const Ped& me, const char* why) {
    if (!g_live.set) return;
    uint32_t want = 0, use = 0;
    const bool ours = now(me, &want, &use) && want == g_live.set;
    if (ours) g_live.was && g_live.was != g_live.set ? put(me, g_live.was) : again(me);
    if (g_live.pace) PED::_0xBA5FD42BD0178906(me);  // _CLEAR_PED_WALK_STYLE
    static double said = -100;
    static std::string last;
    if (last != why || util::now() - said > 30) util::log("walk: your own walk again: %s (%s)", why, ours ? util::fmt("%08X, was %08X", g_live.was, g_live.set).c_str() : "the game had changed it already");
    said = util::now(), last = why;
    const int taken = g_live.taken;
    g_live = Live{}, g_live.ped = me, g_live.taken = taken;
}
}  // namespace

bool works() { return ready(); }
void setPedOn(bool (*ped)(int)) { g_pedOn = ped; }
uint32_t setFor(uint64_t model) { uint32_t pace = 0; return setOf(model, &pace); }
uint64_t picked(std::string* name) {
    read();
    const auto it = g_picks.find(whose());
    if (it == g_picks.end()) return 0;
    if (name) *name = it->second.name;
    return it->second.model;
}
bool on() { return g_live.set && g_live.ped == game::me(); }
void pick(uint64_t model, const std::string& name) {
    read();
    const std::string w = whose();
    if (w.empty()) return;
    if (model) g_picks[w] = Pick{model, name};
    else g_picks.erase(w);
    write();
    g_next = 0, g_quiet = 0, g_live.taken = 0;
    uint32_t pace = 0;
    const uint32_t set = model ? setOf(model, &pace) : 0;
    g_refused.erase(set);
    util::log("walk: %s: %s (model 0x%016llX, set %08X, pace %08X)", w.c_str(), model ? name.c_str() : "their own", (unsigned long long)model, set, pace);
}
void tick(double t) {
    if (t < g_next) return;
    g_next = t + 0.15;
    if (session::on() || !session::allowed()) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const uint64_t model = picked(nullptr);
    if (!model && !g_live.set) return;
    if (!(g_live.ped == me)) g_live = Live{}, g_live.ped = me, g_quiet = t + 1.0;  // another body: nothing of ours is on it
    if (!ready() || CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return void(g_quiet = t + 1.0);
    if (!model) return off(me, "picked");
    if (const char* why = busy(me)) { off(me, why); g_quiet = t + 0.8; return; }
    if (t < g_quiet) return;
    uint32_t pace = 0, want = 0, use = 0;
    const uint32_t set = setOf(model, &pace);
    if (!set || g_refused.count(set)) return off(me, "that walk isn't there");
    if (g_live.set && g_live.set != set) return off(me, "another one was picked");
    if (!now(me, &want, &use)) return;
    if (!g_live.set) {
        if (g_live.taken > 5) return;  // the game wants its own now: left alone until the next pick or body
        g_live.was = want == set ? 0 : want;  // (ours from before the mod was loaded again isn't the game's)
        if (!put(me, set)) return;
        g_live.set = set, g_live.at = t;
        if (pace) PED::_0x8FF7D24E3A0C8899(me, int(pace)), g_live.pace = true;  // _SET_PED_WALK_STYLE
        return;
    }
    if (want != set) {  // a scene, or the game picked again
        ++g_live.taken;
        util::log("walk: the game wants %08X now, not %08X (%d)", want, set, g_live.taken);
        if (g_live.pace) PED::_0xBA5FD42BD0178906(me);
        const int taken = g_live.taken;
        g_live = Live{}, g_live.ped = me, g_live.taken = taken, g_quiet = t + 3.0;
        return;
    }
    if (g_live.at < 0) return;
    if (use == set) {
        static uint32_t said = 0;
        if (said != set) said = set, util::log("walk: the game changed over to %08X (it was %08X)", set, g_live.was);
        g_live.at = -1;
    } else if (t - g_live.at > 3.0) {
        util::log("walk: the game didn't change over to %08X in 3 s (it uses %08X): taken back", set, use);
        g_refused.insert(set);
        off(me, "it didn't take");
        util::notify("The game didn't take that walk. Yours is back.");
    }
}
#ifdef OBM_TEST
void testReset(bool files) { g_live = Live{}, g_next = g_quiet = 0, g_refused.clear(), g_read = false, g_picks.clear(); if (files) g_read = true; }
#endif
}  // namespace walkstyle
