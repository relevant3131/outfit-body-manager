// SolaceVI 2.0.0 beta 29 - a friend (Hanna, 30 Dec: "create a ped then make them our friend", "just needs to get in cars w
// us attack if we get attacked sorta keep that jason or lucia depending who you are behavior", "just freeroam lets not overcomplicate it").
//
// One of your saved peds comes along: a ped of that person's own model wearing the save (faces::dressFriend). What makes them a
// companion is what the game does for its own: its scripts put whoever tags along (the other lead too) in the player's buddy group with
// one native that takes any ped (kJoin). With that the ped is known as yours: the buddy blip, the buddy way of fighting, following. Nobody has
// published what it does for a ped the game didn't cast, so nothing here counts on it. Every step is looked at as it happens: do
// they walk with you, are they getting in, are they fighting back? When the game doesn't do it by itself within a moment, they are told
// to with the ordinary task for it, and the log says which of the two it was.
//
// What this never does: touch the ped you play (its look, clothes, saves, swaps, Undo), the story's own other lead, or the game's save.
// Who's with you is this session's; only the name of the last one is kept (friend.ini), for the Bring Back row.
//
// Beta 30 (Hanna, 30 Dec: "can we add make nearest person a friend?"): or somebody in the street, the very person standing there. They're
// joined on the spot, then read as they are, so they can come back as themselves after a mission or a restart (friend_person.json).
// Let go, they walk off and are the street's again. Nobody the game or another mod has plans for is taken (canCome).
//
// Beta 32 (Hanna, 30 Dec: "anything that involves friend put it in friend category. like put on x outfit on friend. make friend do x
// animation"; "make the someone you saved characters and outfits available", "same LB and RB function as well"): everybody in My Looks can
// come, and the outfits there go on whoever is with you (library.cpp has the two pages); Animation and Pose are the Director's own pages.
//
// They step away by themselves (gone from the world, not hidden in it) for missions, activities and cutscenes, and in a ZexM game; and
// come back when it's quiet again.
#include "friend.h"

#include "faces.h"
#include "director.h"
#include "library.h"
#include "omui.h"
#include "../engine/src/svi_engine.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <set>

namespace pal {
#ifdef SVI_TEST
std::function<std::vector<Ped>()> simNear;  // the simulator: who's around you
#endif
namespace {
// ---- the game's own calls for a companion (names after ViceHook's native list; what they do is read from the game's code and scripts) --
constexpr uint64_t kJoin = 0xC753288C9B024633ull;       // (ped, player's ped, bool, bool): into the player's buddy group. Scripts pass true, false
constexpr uint64_t kLeave = 0xF3043095112DFF9Full;      // (ped, player's ped, bool, bool): out of it. true, true
constexpr uint64_t kTogether = 0xAB7822DC01A10F2Dull;   // (ped, ped) -> bool: in one buddy group
constexpr uint64_t kBlip = 0xBF113FA5B6CEF325ull;       // (ped, bool): the blip a buddy has
constexpr uint64_t kCutscene = 0x5729033625EDA6F2ull;   // () -> bool: a cutscene runs
constexpr uint64_t kOtherHere = 0x11826210DD9800F0ull;  // () -> bool: the other lead is around as your partner
constexpr uint64_t kOther = 0xDA47D31E9BE29968ull;      // () -> ped: who that is

constexpr double kEvery = 0.25;       // how often they're looked at
constexpr double kCalm = 5.0;         // quiet for this long before they come back
constexpr float kNear = 6.f, kFar = 70.f, kLost = 140.f;

enum Stage { NONE, COMING, WITH, AWAY, DOWN };
struct Friend {
    library::PedSave save;            // file kStreet: somebody from the street; shape "" while they haven't been read
    faces::FriendLook look;
    std::string hairWas;              // (see kPicked)
    std::string outfit, outfitFile, outfitList;  // the saved outfit they were put in: its name, its file and what's in it ("" as they came)
    bool picking = false;             // 2.0.2: their Clothing page was opened: what's picked there is kept like an outfit
    std::vector<uint32_t> wore;       // and what they had on when that was last looked at
    int lookAt = -1;                  // Next Look: the last one
    bool street = false;
    Hash side = 0;                    // whose side they were on before yours
    int full = 0;                     // and their own full health
    Ped ped, with;                    // with: the ped of yours they were joined to
    Stage stage = NONE;
    bool buddy = false;
    std::string why;                  // AWAY: what for
};
Friend g_f;
constexpr const char* kStreet = "*street";
// 2.0.3 (Hanna: "i want to be able to choose if it does including hair or not"): outfitList also holds the hair they have on over their own, whatever
// outfit it came with, so they come back in it. hairWas: the one from before the outfit they wear now, for when it's put on again without its hair.
constexpr const char* kPicked = "*picked";  // outfitFile: single clothes, or a look of the game's
std::string g_last;                   // the save's file name, kept over a restart
library::PedSave g_person;            // the last one from the street
bool g_lastRead = false;
Ped g_walked;                         // the one from the street who was let go last
std::string g_walkedShape;            // and who that is
std::vector<Ped> g_leaving;           // let go while in your car: they get out when it stops
unsigned g_run = 0;                   // who was asked for: a job of an earlier ask stops
int g_page = -1;
bool g_gone = false;                  // unloading

struct Watch {                        // what's been seen since they joined
    double next = 0, calmAt = 0, joinAt = 0, bodyAt = 0, hairAt = 0;
    double readAt = 0, woreAt = 0;
    int bodyTries = 0, joins = 0, losses = 0, reads = 0;
    double lossAt = -1e9;
    // walking
    Vector3 at{};
    double stillAt = 0, orderAt = -1e9, farAt = 0;
    int order = 0;                    // 0 the game's own way, 1 told to follow, 2 told where to go
    float pace = 0;
    bool posed = false;               // the Director has them in a pose or an animation: nothing else is asked of them
    double poseEnd = 0;               // when that's over by itself (Give), 0 never
    // cars
    double inAt = 0, outAt = 0, seatAt = -1e9, leaveAt = -1e9;
    int seatTries = 0, leaveTries = 0;
    bool noSeat = false, rode = false;
    // fights
    double fightAt = -1e9, attackAt = -1e9, attackSeen = 0, hurtAt = 0, lowAt = 0;
    bool fists = false, fighting = false, helped = false;
} g_w;

std::map<std::string, int> g_said;    // each thing worth knowing goes in the log once per friend, not every quarter second
bool first(const char* what) { return g_said[what]++ == 0; }
bool has(uint64_t native) { return game::nativeOk(native); }
bool alive(const Ped& p) { return game::exists(p) && !ENTITY::IS_ENTITY_DEAD(p); }
const char* name() { return g_f.save.name.c_str(); }

void keepIni(const char* key, const std::string& value) {
    util::Ini ini;
    ini.load(util::stateDir() + L"friend.ini");
    ini.set(key, value);
    ini.save(util::stateDir() + L"friend.ini", "# SolaceVI: who came along last (Friend > Bring Back), and the saved outfits that go on a friend without their hair\n");
}
void keepLast(const std::string& file) {
    g_last = file, g_lastRead = true;
    keepIni("last", file);
}
std::wstring personPath() { return util::stateDir() + L"friend_person.json"; }
void keepPerson(const library::PedSave& s) {
    g_person = s;
    json::Value v = json::Value::object();
    v.set("name", json::Value::string(s.name)), v.set("who", json::Value::string(s.who)), v.set("list", json::Value::string(s.list)), v.set("shape", json::Value::string(s.shape));
    if (!util::writeFile(personPath(), json::write(v, false))) util::log("friend: friend_person.json couldn't be written");
    keepLast(kStreet);
}
const std::string& lastOne() {
    if (!g_lastRead) {
        g_lastRead = true;
        util::Ini ini;
        if (ini.load(util::stateDir() + L"friend.ini")) g_last = ini.get("last");
        json::Value v, shape;
        std::string text;
        if (g_last == kStreet) for (const std::string& l : util::readLines(personPath())) text += l;
        if (!text.empty() && json::parse(text, &v) && v.type == json::Value::Object && json::parse(v.s("shape"), &shape) && faces::friendModel(shape, v.s("who")))
            g_person = {kStreet, v.s("name").empty() ? "Your friend" : v.s("name"), v.s("who"), v.s("list"), v.s("shape")};
    }
    return g_last;
}

// ---- where you are ----------------------------------------------------------------------------------------------------------------
Vehicle myCar(const Ped& me) { return PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) ? PED::GET_VEHICLE_PED_IS_USING(me, FALSE) : Vehicle{}; }
bool cutscene() { return has(kCutscene) && vh::invoke<BOOL>(kCutscene); }
// Not now: they'd be in the way (AWAY), or the world isn't settled (just wait: ""). nullptr: free roam.
const char* stepAside() {
    if (session::on()) return "ZexM";
    if (weatherfix::missionNow() == 1) return "the mission";
    if (cutscene()) return "the scene";
    return nullptr;
}
bool unsettled(const Ped& me) {
    return !alive(me) || CAM::IS_SCREEN_FADED_OUT() || CAM::IS_SCREEN_FADING_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || game::changing();
}
Ped partner() {
    if (!has(kOther) || !has(kOtherHere) || !vh::invoke<BOOL>(kOtherHere)) return Ped{};
    const Ped p = vh::invoke<Ped>(kOther);
    return game::exists(p) && !(p == game::me()) ? p : Ped{};
}

// ---- joining and leaving ------------------------------------------------------------------------------------------------------------
bool together(const Ped& p, const Ped& me) { return has(kTogether) && vh::invoke<BOOL>(kTogether, p, me); }
void leaveYou(const Ped& p) {
    if (!game::exists(p)) return;
    if (has(kBlip) && g_f.buddy) vh::invoke<void>(kBlip, p, BOOL(FALSE));
    if (has(kLeave) && game::exists(g_f.with) && together(p, g_f.with)) vh::invoke<void>(kLeave, p, g_f.with, BOOL(TRUE), BOOL(TRUE));
    PED::REMOVE_PED_FROM_GROUP(p);
    g_f.buddy = false;
}
void join(const Ped& me, const char* when) {
    const Ped p = g_f.ped;
    if (!g_w.joins) util::log("friend: %s is made; joining you now", name());
    if (g_f.with.valid() && !(g_f.with == me)) leaveYou(p);  // the ped you were
    // your side: whoever is against you is against them, and nobody of yours is
    if (const Hash side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(me)) PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, side);
    // the ordinary group of peds that walk with somebody
    const Entity group = PED::GET_PED_GROUP_INDEX(me);
    bool member = false;
    if (group.valid() && PED::DOES_GROUP_EXIST(group)) {
        if (!PED::IS_PED_GROUP_MEMBER(p, group, FALSE)) PED::SET_PED_AS_GROUP_MEMBER(p, group);
        PED::SET_PED_CAN_TELEPORT_TO_GROUP_LEADER(p, group, FALSE);  // done here, out of your sight
        member = PED::IS_PED_GROUP_MEMBER(p, group, FALSE);
    }
    // and the game's own companions
    if (has(kJoin)) {
        if (!together(p, me)) vh::invoke<void>(kJoin, p, me, BOOL(TRUE), BOOL(FALSE));
        g_f.buddy = together(p, me);
        if (g_f.buddy && has(kBlip)) vh::invoke<void>(kBlip, p, BOOL(TRUE));
    }
    g_f.with = me;
    ++g_w.joins;
    if (g_w.joins <= 8) util::log("friend: %s joined you (%s): the game's buddy group %s, ped group %s, side %08X, the other lead %s", name(), when,
                                  g_f.buddy ? "yes" : has(kJoin) ? "NO" : "unknown here", member ? "yes" : group.valid() ? "no" : "none", PED::GET_PED_RELATIONSHIP_GROUP_HASH(p),
                                  partner().valid() ? "is with you too" : "isn't around");
}
void removePed(Ped& p) {
    if (game::exists(p) && !(p == game::me())) {
        leaveYou(p);
        director::dropSizes(p), director::dropPose(p);
        if (!game::deleteEntity(p)) util::log("friend: the game didn't let go of %s", name());
    }
    p = Ped{};
}
// Somebody from the street goes back to their own life: what they were made for you is taken back, and they walk off.
void walkOff(const Ped& p) {
    TASK::TASK_WANDER_STANDARD(p, 10.0f, 10);
    Entity ref = p;
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));  // the street's again
}
void letGo(Ped& p) {
    if (alive(p) && !(p == game::me())) {
        leaveYou(p);
        director::dropPose(p);
        for (int on : {7, 23, 43, 61, 102, 107, 6}) PED::SET_PED_COMBAT_ATTRIBUTES(p, on, FALSE);
        PED::SET_PED_COMBAT_ATTRIBUTES(p, 75, TRUE);
        for (int on : {7, 51, 209, 222}) PED::SET_PED_CONFIG_FLAG(p, on, FALSE);
        if (g_f.side) PED::SET_PED_RELATIONSHIP_GROUP_HASH(p, g_f.side);
        if (g_f.full > 0 && ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE) > g_f.full) ENTITY::SET_ENTITY_MAX_HEALTH(p, g_f.full);
        TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
        if (const Hash fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)) WEAPON::SET_CURRENT_PED_WEAPON(p, fists, TRUE, 0, FALSE, FALSE, 0);
        if (PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) && !g_gone) g_leaving.push_back(p);
        else walkOff(p);
        g_walked = p, g_walkedShape = g_f.save.shape;
    }
    p = Ped{};
}
void leavingTick() {
    for (size_t i = 0; i < g_leaving.size();) {
        const Ped p = g_leaving[i];
        const Vehicle car = alive(p) ? myCar(p) : Vehicle{};
        const bool out = alive(p) && !car.valid();
        if (alive(p) && !out && ENTITY::GET_ENTITY_SPEED(car) < 1.5f) TASK::TASK_LEAVE_ANY_VEHICLE(p, 0, 0);
        if (out) walkOff(p);
        if (out || !alive(p)) g_leaving.erase(g_leaving.begin() + long(i));
        else ++i;
    }
}
// What a companion can do in a fight. Worker or UI fiber.
void strengthen(const Ped& p, const Ped& me) {
    if (!g_f.full) g_f.full = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    if (!g_f.side) g_f.side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(p);
    PED::SET_PED_FLEE_ATTRIBUTES(p, 0, FALSE);
    for (int on : {7 /*always fights*/, 23 /*fights the armed with fists*/, 43 /*doesn't run from a fight*/, 61 /*shoots from cars*/, 102 /*takes cover*/, 107 /*never out of bullets*/})
        PED::SET_PED_COMBAT_ATTRIBUTES(p, on, TRUE);
    PED::SET_PED_COMBAT_ATTRIBUTES(p, 75 /*gets out to fight*/, FALSE);
    PED::SET_PED_COMBAT_ABILITY(p, 2);
    PED::SET_PED_ACCURACY(p, 60);
    PED::SET_PED_CONFIG_FLAG(p, 7, TRUE);    // what they do brings you no police
    PED::SET_PED_CONFIG_FLAG(p, 51, TRUE);   // stays off the driver's seat
    PED::SET_PED_CONFIG_FLAG(p, 209, TRUE);  // no single shot ends it
    PED::SET_PED_CONFIG_FLAG(p, 222, TRUE);  // never leaves the group by itself
    if (const Hash style = PED::_GET_PED_BRAWLING_STYLE(me)) PED::_SET_PED_BRAWLING_STYLE(p, style);
    const int mine = ENTITY::GET_ENTITY_MAX_HEALTH(me, FALSE), theirs = ENTITY::GET_ENTITY_MAX_HEALTH(p, FALSE);
    if (mine > theirs && mine < 5000) ENTITY::SET_ENTITY_MAX_HEALTH(p, mine);
    ENTITY::SET_ENTITY_HEALTH(p, std::max(mine < 5000 ? mine : 0, theirs), Entity{}, FALSE, FALSE);
    game::giveWeaponSet(p, 0);
    if (const Hash fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(p)) WEAPON::SET_CURRENT_PED_WEAPON(p, fists, TRUE, 0, FALSE, FALSE, 0);
}

// Worker: who somebody from the street is, for later. They're at your side meanwhile.
void read(const Ped& p) {
    const unsigned run = g_run;
    library::PedSave s = g_f.save;
    if (!alive(p) || !s.shape.empty()) return;
    const bool ok = faces::readPerson(p, &s.who, &s.list, &s.shape);
    if (run != g_run || !g_f.street) return;
    util::log("friend: %s %s", s.name.c_str(), ok ? "read as they are: they can come back as themselves" : "couldn't be read: once they leave, they can't be brought back");
    if (ok) g_f.save = s, keepPerson(s), ui::refresh();
}

// ---- coming --------------------------------------------------------------------------------------------------------------------------
// Behind you, a little to the side. (heading 0 faces +Y; positive turns left)
Vector3 behind(const Ped& me, float back, float side) {
    Vector3 c = game::coords(me);
    const float h = game::heading(me);
    c.x += std::sin(h) * back + std::cos(h) * side;
    c.y += -std::cos(h) * back + std::sin(h) * side;
    return c;
}
void away(const std::string& why) {
    g_f.stage = AWAY, g_f.why = why;
    g_w.calmAt = 0;
    ui::refresh();
}
void come(bool asked) {
    const unsigned run = g_run;
    const library::PedSave save = g_f.save;
    const std::string outfit = g_f.outfit, outfitList = g_f.outfitList;  // they come back in what they had on
    g_f.stage = COMING, g_f.why.clear();
    ui::refresh();
    const std::string title = asked ? "Getting " + save.name + " ready" : std::string();
    const auto say = [title](const char* step) { if (!title.empty()) omui::working(title, step); };
    say("Asking the game for them");
    if (!jobs::post(asked ? "Getting your friend ready" : "Your friend comes back", [run, save, say, asked, outfit, outfitList] {
            const double t0 = util::now();
            Ped p;
            std::string gone;
            faces::FriendLook look;
            int left = 0;
            const auto stopped = [&] {
                if (g_gone || run != g_run) gone = "called off";
                else if (const char* w = stepAside()) gone = w;
                else if (p.valid() && !alive(p)) gone = "they didn't stay";
                return !gone.empty();
            };
            json::Value shape;
            const Ped me0 = game::me();
            if (!json::parse(save.shape, &shape) || !faces::friendModel(shape, save.who)) gone = "the save";
            else if (!stopped()) {
                const uint64_t model = faces::friendModel(shape, save.who);
                if (!game::createHelperPed(model, behind(me0, 2.f, 0.8f), game::heading(me0), &p)) gone = "the game didn't make them";
                else {
                    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
                    PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);  // while they're dressed
                    TASK::TASK_STAND_STILL(p, -1);
                    if (!stopped()) left = faces::dressFriend(p, shape, save.who, save.name, save.list, &look, say);
                    if (!stopped() && !outfitList.empty()) faces::outfitFriend(p, shape, save.who, save.name, save.list, outfitList, outfit, &look, say);
                    stopped();
                }
            }
            omui::working("");
            if (run != g_run) {  // someone else was asked for, or nobody
                if (game::exists(p) && !(p == game::me())) director::dropSizes(p), game::deleteEntity(p);
                return;
            }
            if (!gone.empty()) {
                const bool wait = stepAside() != nullptr;
                util::log("friend: %s didn't come: %s", save.name.c_str(), gone.c_str());
                if (game::exists(p) && !(p == game::me())) director::dropSizes(p), game::deleteEntity(p);
                if (wait) return away(gone);
                g_f = Friend{};
                util::notify("%s couldn't come just now. Try again in a moment.", save.name.c_str());
                return ui::refresh();
            }
            const Ped me = game::me();
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE);
            TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);
            g_f.ped = p, g_f.look = look, g_f.stage = WITH, g_f.picking = false;
            const double lossAt = g_w.lossAt;
            const int losses = g_w.losses;
            g_w = Watch{};
            g_w.lossAt = lossAt, g_w.losses = losses;
            strengthen(p, me);
            join(me, asked ? "you asked" : "back again");
            util::log("friend: %s (model 0x%016llX, %s) came in %.1f s", save.name.c_str(), (unsigned long long)game::modelOf(p), PED::IS_PED_MALE(p) ? "a man" : "a woman", util::now() - t0);
            if (asked && left > 0) util::notify("%s is with you. %d of their pieces didn't go on.", save.name.c_str(), left);
            else if (asked) util::toast("%s is with you", save.name.c_str());
            ui::refresh();
        }))
        omui::working(""), away("a moment");
}
void sendHome(const char* why) {
    ++g_run;
    if (g_f.stage != NONE) util::log("friend: %s left (%s)", name(), why);
    g_f.street && g_f.stage == WITH ? letGo(g_f.ped) : removePed(g_f.ped);
    g_f = Friend{};
    g_said.clear();
}
void ask(const Ped& p, const library::PedSave& save, const char* how);
void start(const library::PedSave save) {
    if (session::on()) return util::notify("Friends are for story mode. They don't work in ZexM yet.");
    if (weatherfix::missionNow() == 1) return util::notify("Not on a mission or an activity. Pick them after it.");
    if (unsettled(game::me()) || cutscene()) return util::notify("Not right now. Try again in a moment.");
    if (g_f.stage == COMING) return util::toast("%s is on the way", name());
    if (PED::IS_PED_IN_ANY_VEHICLE(game::me(), FALSE, FALSE, FALSE)) return util::notify("Get out of the car first, then pick them.");
    sendHome("someone else was picked");
    g_w = Watch{};
    if (save.file == kStreet && save.shape == g_walkedShape && alive(g_walked) && game::dist(game::coords(g_walked), game::coords(game::me())) < 80.f && !PED::IS_PED_IN_ANY_VEHICLE(g_walked, FALSE, FALSE, FALSE))
        return ask(g_walked, save, "you asked them back");  // still around: the same person, never a second one of them
    g_f.save = save;
    g_f.street = save.file == kStreet;
    save.file == kStreet ? keepPerson(save) : keepLast(save.file);
    come(true);
}

// ---- what they wear --------------------------------------------------------------------------------------------------------------------
bool woman(const Ped& p) { const char b = wearlook::grownBody(game::modelOf(p)); return b == 'f' || b == 'F'; }
bool canDress() {
    if (g_f.stage != WITH || !alive(g_f.ped)) return util::notify(g_f.stage == NONE ? "Nobody is with you yet. Pick someone first." : "%s isn't here right now.", name()), false;
    if (jobs::busy()) return util::toast("Still changing: try again in a moment."), false;
    return true;
}
// A list with the hair that another one has, if it has any.
std::string withHairOf(const std::string& from, const std::string& list) {
    const std::string hair = wardrobe::headHairOf(from);
    return hair.empty() ? list : hair + "," + list;
}
// A saved outfit on them; an empty list: as they came.
void wear(const std::string& file, const std::string& outfit, const std::string& saved, bool hair) {
    if (!canDress()) return;
    g_f.picking = false;
    const unsigned run = g_run;
    const std::string wasOn = g_f.outfit, wasFile = g_f.outfitFile, wasList = g_f.outfitList, hairWas = g_f.hairWas;
    const auto put = [](const std::string& n, const std::string& f, const std::string& l, const std::string& h) { g_f.outfit = n, g_f.outfitFile = f, g_f.outfitList = l, g_f.hairWas = h; };
    // what goes on now, and what they come back in. Without its hair, theirs isn't touched; only when it's this outfit's own, from before, does the
    // one they had come back: their own (back), or another outfit's
    std::string list = saved, kept = saved;
    const std::string its = wardrobe::headHairOf(saved, hair ? nullptr : &list), now = wardrobe::headHairOf(wasList), old = saved.empty() ? "" : wasFile == file ? hairWas : now;
    const bool stays = !saved.empty() && (!hair || its.empty()), back = stays && now != old && old.empty();
    if (stays) kept = old.empty() ? list : old + "," + list;
    if (stays && now != old) list = kept;
    const std::string title = "Dressing " + g_f.save.name;
    const auto say = [title](const char* step) { omui::working(title, step); };
    say("Getting the clothes ready");
    if (!jobs::post("Dressing your friend", [run, p = g_f.ped, file, outfit, list, kept, old, back, wasOn, wasFile, wasList, hairWas, put, say] {
            const auto theirs = [&] { return run == g_run && alive(p) && g_f.ped == p; };
            if (theirs() && g_f.street && g_f.save.shape.empty()) read(p);  // who they are, before their clothes change
            const library::PedSave save = g_f.save;
            faces::FriendLook look = g_f.look;
            json::Value shape;
            int left = -1;
            const bool known = json::parse(save.shape, &shape) && faces::friendModel(shape, save.who);
            if (theirs()) put(outfit, file, kept, old);  // from now on, also when the game takes them away meanwhile
            if (theirs() && back && known) faces::dressFriend(p, shape, save.who, save.name, save.list, &look, say);
            if (theirs() && !list.empty()) left = faces::outfitFriend(p, shape, save.who, save.name, save.list, list, outfit, &look, say);
            else if (theirs() && known) left = faces::dressFriend(p, shape, save.who, save.name, save.list, &look, say);
            omui::working("");
            if (!theirs()) return;
            g_f.look = look, g_w.bodyTries = 0;
            if (left == -2) back ? put("", "", "", "") : put(wasOn, wasFile, wasList, hairWas), util::notify("\"%s\" has no clothes to put on.", outfit.c_str());
            else if (left < 0) util::notify("%s couldn't change just now. Try again in a moment.", save.name.c_str());
            else if (left > 0) util::notify("%s changed. %d of the pieces didn't go on.", save.name.c_str(), left);
            else util::toast(list.empty() ? "%s has their own clothes on" : "%s has \"%s\" on", save.name.c_str(), outfit.c_str());
            ui::refresh();
        }))
        omui::working("");
}
// 2.0.2 (Jamie Cross: whoever is a friend isn't in the Director's scene any more, so they couldn't be dressed there): the Wardrobe's clothing
// lists on them, and their next look. Kept with them as a saved outfit is: they come back in it, and Their Own Clothes takes it off again.
std::vector<uint32_t> itemsOn(const Ped& p) {
    std::vector<metaped::Worn> on;
    std::vector<uint32_t> v;
    metaped::worn(p, &on, nullptr);
    for (const metaped::Worn& x : on) v.push_back(x.item);
    std::sort(v.begin(), v.end());
    return v;
}
void pickClothes() {
    if (!out().valid()) return;
    wardrobe::pedClothingFor(g_f.ped, g_f.save.name);
    if (!g_f.picking) g_f.picking = true, g_f.wore = itemsOn(g_f.ped);
}
void seePicks() {
    std::vector<uint32_t> on = itemsOn(g_f.ped);
    if (on.empty() || on == g_f.wore) return;
    g_f.wore = std::move(on);
    jobs::post("Remembering their clothes", [run = g_run, p = g_f.ped] {
        if (run != g_run || !alive(p) || !g_f.picking) return;
        const std::string list = faces::clothesList(p);
        if (list.empty()) return;
        g_f.outfit = "Clothes you picked", g_f.outfitFile = kPicked, g_f.outfitList = withHairOf(g_f.outfitList, list);
    });
}
void nextLook() {
    if (!canDress()) return;
    const std::string title = "Dressing " + g_f.save.name;
    omui::working(title, "Getting the clothes ready");
    if (!jobs::post("Dressing your friend", [run = g_run, p = g_f.ped, title] {
            const auto theirs = [&] { return run == g_run && alive(p) && g_f.ped == p; };
            if (theirs() && g_f.street && g_f.save.shape.empty()) read(p);  // who they are, before their clothes change
            const int n = theirs() ? looks::count(p, nullptr) : 0;
            const std::string now = theirs() ? faces::clothesList(p) : std::string();
            std::string list;
            for (int i = 0; i < std::min(n, 4) && theirs() && (list.empty() || list == now); ++i) {  // one that isn't what they have on already
                std::vector<metaped::Worn> pieces;
                g_f.lookAt = (g_f.lookAt + 1) % n, list.clear();
                wearlook::piecesOfModel(game::modelOf(p), g_f.lookAt, &pieces, [&list](const Ped& h) { list = faces::clothesList(h); });
            }
            json::Value shape;
            const library::PedSave save = g_f.save;
            faces::FriendLook look = g_f.look;
            const bool other = theirs() && !list.empty() && list != now && json::parse(save.shape, &shape);
            const int left = other ? faces::outfitFriend(p, shape, save.who, save.name, save.list, list, util::fmt("Look %d", g_f.lookAt + 1), &look, [title](const char* step) { omui::working(title, step); }) : -1;
            omui::working("");
            if (!theirs()) return;
            if (!other) return util::notify("They have no other looks.");
            if (left < 0) return util::notify("%s couldn't change just now. Try again in a moment.", save.name.c_str());
            g_f.look = look, g_w.bodyTries = 0, g_f.picking = false;
            g_f.outfit = util::fmt("Look %d", g_f.lookAt + 1), g_f.outfitFile = kPicked, g_f.outfitList = withHairOf(g_f.outfitList, list);
            if (left > 0) util::notify("%s changed. %d of the pieces didn't go on.", save.name.c_str(), left);
            else util::toast("%s has \"%s\" on", save.name.c_str(), g_f.outfit.c_str());
            ui::refresh();
        }))
        omui::working("");
}

// ---- somebody in the street ------------------------------------------------------------------------------------------------------------
std::vector<Ped> around(const Ped& me) {
#ifdef SVI_TEST
    return simNear ? simNear() : std::vector<Ped>{};
#endif
    return game::pedsNear(me, 24);
}
// How somebody near you can come along. 2.0.1 (Jamie Cross: Vinny, made with the menu, was turned away and a stranger further off was taken; Hanna,
// 31 Dec: "all story characters all peds period should be available at any point"): themselves, when they're from the street or were made with the
// menu; else a copy of them, made as they look, and the real one stays where the game needs them (somebody of a scene the game runs, taken over,
// crashed it: game.cpp, streetEntity). Children never.
enum class Can { No, Themselves, Copy };
struct Near {
    Ped ped;
    float away = 0;
    std::string name;
    Can can = Can::No;
    const char* why = nullptr;  // Copy, No: what you're told
};
// false: nobody to speak of.
bool howTheyCan(const Ped& p, const Ped& me, Near* n) {
    if (!alive(p) || p == me || p == g_f.ped || PED::IS_PED_A_PLAYER(p) || std::find(g_leaving.begin(), g_leaving.end(), p) != g_leaving.end()) return false;
    const uint64_t model = game::modelOf(p);
    if (!model || !PED::IS_PED_HUMAN(p) || !ENTITY::IS_ENTITY_VISIBLE(p)) return false;  // (hidden: the lead you aren't, and helpers of ours)
    const auto say = [n](Can can, const char* why) { return n->can = can, n->why = why, true; };
    if (!wearlook::grownBody(model)) {  // by the game's own data
        const char body = wearlook::bodyOf(model);
        return say(Can::No, body == 'k' || body == 'i' ? "%s is a child, and only grown-ups can come along. Look at someone else and try again." : "The menu doesn't know %s, so they can't come along. Look at someone else and try again.");
    }
    const bool ours = game::spawnedByUs(p);
    const Entity story = PERSCHAR::_GET_PERSCHAR_INDEX_FROM_PED_INDEX(p);
    if (!ours && (game::leadOfModel(model) >= 0 || p == partner() || (story.valid() && PERSCHAR::VI_GET_PERSCHAR_CHARACTER_HASH(story)))) return say(Can::Copy, "%s is part of the story, so the real one stays. A copy of them comes along.");
    if (!ours && ENTITY::GET_ENTITY_POPULATION_TYPE(p) >= 7) return say(Can::Copy, "The game needs %s right where they are. A copy of them comes along.");  // 7 and up: made by a script of the game's, or by another mod
    const Hash side = PED::GET_PED_RELATIONSHIP_GROUP_HASH(p);
    if (!ours && side && (side == util::joaat("COP") || side == util::joaat("ARMY"))) return say(Can::Copy, "%s is on duty and stays. A copy of them comes along.");
    if (PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) return say(Can::Copy, "%s is in a car and stays in it. A copy of them comes along.");
    if (PED::IS_PED_IN_COMBAT(p, Entity{})) return say(Can::Copy, "%s is in a fight. A copy of them comes along.");
    return say(Can::Themselves, nullptr);
}
Near g_near;
double g_nearAt = -1e9;
constexpr float kReach = 12.f;
// The one you look at, else the closest, whoever that is. Looked for twice a second at most.
const Near& nearest(bool now = false) {
    if (!now && util::now() - g_nearAt < 0.5) return g_near;
    g_nearAt = util::now(), g_near = Near{};
    const Ped me = game::me();
    if (!alive(me)) return g_near;
    const Vector3 at = game::coords(me), cam = CAM::GET_GAMEPLAY_CAM_COORD(), fwd = game::rotToDir(CAM::GET_GAMEPLAY_CAM_ROT(2));
    float best = 1e9f;
    for (const Ped& p : around(me)) {
        const float d = game::exists(p) ? game::dist(at, game::coords(p)) : 1e9f;
        Near n;
        if (d > kReach || !howTheyCan(p, me, &n)) continue;
        const Vector3 c = game::coords(p);
        const float dx = c.x - cam.x, dy = c.y - cam.y, dz = c.z - cam.z, l = std::sqrt(dx * dx + dy * dy + dz * dz);
        const bool ahead = l > 0.1f && (dx * fwd.x + dy * fwd.y + dz * fwd.z) / l > 0.82f;
        const float score = ahead ? d : d + kReach;
        if (score < best) best = score, g_near = n, g_near.ped = p, g_near.away = d;
    }
    if (g_near.ped.valid()) {
        const models::Model* m = models::find(models::PEDS, game::modelOf(g_near.ped));
        g_near.name = m ? faces::personLabel(m->name) : std::string("Someone");
    }
    return g_near;
}
// Somebody who looks just like them, at your side; they stay where they are.
void copyOf(const Near& n) {
    omui::working("Getting " + n.name + " ready", "Looking at them");
    if (!jobs::post("Looking at who's next to you", [n] {
            library::PedSave s{kStreet, n.name, "", "", ""};
            const bool ok = alive(n.ped) && faces::readPerson(n.ped, &s.who, &s.list, &s.shape);
            omui::working("");
            util::log("friend: %s (kind %u) %s", n.name.c_str(), alive(n.ped) ? unsigned(ENTITY::GET_ENTITY_POPULATION_TYPE(n.ped)) : 0u, ok ? "stays; a copy as they look is made" : "couldn't be read: no copy");
            if (!ok) return util::notify("%s couldn't be copied. Pick them in Anyone in the Game instead.", n.name.c_str());
            util::notify(n.why, n.name.c_str());
            start(s);
        }))
        omui::working("");
}
void bringAlong(const Near& n) {
    if (n.can == Can::No) return util::notify(n.why, n.name.c_str());
    if (n.can == Can::Copy) return copyOf(n);
    director::leaveScene(n.ped);
    sendHome("someone else was picked");
    g_w = Watch{};
    ask(n.ped, {kStreet, n.name, "", "", ""}, "you asked them");
}
bool canAskNow() {
    const Ped me = game::me();
    if (session::on()) return util::notify("Friends are for story mode. They don't work in ZexM yet."), false;
    if (weatherfix::missionNow() == 1) return util::notify("Not on a mission or an activity. Ask them after it."), false;
    if (unsettled(me) || cutscene()) return util::notify("Not right now. Try again in a moment."), false;
    if (g_f.stage == COMING) return util::toast("%s is on the way", name()), false;
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return util::notify("Get out of the car first, then walk up to someone."), false;
    return true;
}
void startNearest() {
    if (!canAskNow()) return;
    const Ped me = game::me();
    const Near n = nearest(true);
    if (!n.ped.valid()) {
        std::string seen;
        for (const Ped& p : around(me)) if (game::exists(p) && seen.size() < 300) seen += util::fmt(" %.0fm/%u", game::dist(game::coords(me), game::coords(p)), unsigned(ENTITY::GET_ENTITY_POPULATION_TYPE(p)));
        util::log("friend: nobody near to ask; around, by distance and kind:%s", seen.empty() ? " nobody" : seen.c_str());
        return util::notify("Nobody is close enough. Walk up to someone and try again.");
    }
    bringAlong(n);
}
// 2.0.1 (Jamie Cross): whoever is picked in the Director, wherever they stand.
void startPicked() {
    if (!canAskNow()) return;
    Near n;
    if (!director::workingOn(&n.ped, &n.name)) return startNearest();
    if (!howTheyCan(n.ped, game::me(), &n)) return util::notify("%s can't come along right now.", n.name.c_str());
    bringAlong(n);
}
// A person who's standing there, at your side from now on.
void ask(const Ped& p, const library::PedSave& save, const char* how) {
    const Ped me = game::me();
    g_f.save = save;
    g_f.street = true, g_f.ped = p, g_f.stage = WITH;
    g_leaving.erase(std::remove(g_leaving.begin(), g_leaving.end(), p), g_leaving.end());
    util::log("friend: %s, right there, is asked (model 0x%016llX, kind %u, %.1f m away%s)", name(), (unsigned long long)game::modelOf(p), unsigned(ENTITY::GET_ENTITY_POPULATION_TYPE(p)),
              game::dist(game::coords(me), game::coords(p)), PED::IS_PED_FLEEING(p) ? ", running away" : "");
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);  // the street doesn't clear them away
    strengthen(p, me);
    TASK::CLEAR_PED_TASKS(p, FALSE, FALSE);  // whatever they were at, running from you too
    join(me, how);
    util::toast("%s is with you", name());
    ui::refresh();
}

// ---- at your side --------------------------------------------------------------------------------------------------------------------
void moveTo(const Vector3& c, float heading) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_f.ped, c, FALSE, FALSE, TRUE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(g_f.ped, heading);
}
void walkAgain(double now) { g_w.order = 0, g_w.pace = 0, g_w.orderAt = now, g_w.stillAt = now, g_w.farAt = 0, g_w.at = game::coords(g_f.ped); }
// A pose or an animation of the Director's is over: they come along again.
void endPose(const char* why) {
    if (!g_w.posed) return;
    g_w.posed = false;
    util::log("friend: %s is out of their pose (%s)", name(), why);
    if (g_f.stage != WITH || !alive(g_f.ped)) return;
    director::dropPose(g_f.ped);
    TASK::CLEAR_PED_TASKS(g_f.ped, FALSE, FALSE);
    walkAgain(util::now());
}
void bring(const Ped& me, double now, const char* why) {
    endPose(why);
    if (PED::IS_PED_IN_ANY_VEHICLE(g_f.ped, FALSE, FALSE, FALSE)) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g_f.ped, FALSE, FALSE);
    if (first("bring") || g_said["bring"] % 10 == 0) util::log("friend: %s brought to you (%s, %.0f m)", name(), why, game::dist(game::coords(me), game::coords(g_f.ped)));
    moveTo(behind(me, 1.6f, 0.5f), game::heading(me));
    walkAgain(now);
}
// The seat for them: the first free one, the front left for the other lead when they're coming along too. -1: none.
int seatFor(const Vehicle& car) {
    const int most = std::min(VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(car), 15);
    const Ped other = partner();
    const bool front = other.valid() && !PED::IS_PED_IN_VEHICLE(other, car, FALSE, FALSE, FALSE) && game::dist(game::coords(other), game::coords(car)) < 40.f;
    for (int seat = front ? 1 : 0; seat < most; ++seat)
        if (VEHICLE::IS_VEHICLE_SEAT_FREE(car, seat)) return seat;
    return -1;
}
bool rides(const Vehicle& car) { return PED::IS_PED_IN_VEHICLE(g_f.ped, car, FALSE, FALSE, FALSE); }

void riding(const Ped& me, const Vehicle& car, double now) {
    Watch& w = g_w;
    endPose("a car");
    w.outAt = 0;
    if (!w.inAt) w.inAt = now, w.seatTries = 0, w.noSeat = false, w.seatAt = -1e9;
    if (rides(car)) {
        if (!w.rode) {
            w.rode = true;
            if (first("rode")) util::log("friend: %s got in with you (%s)", name(), w.seatTries ? "told to" : "the game's own way");
        }
        return;
    }
    const double in = now - w.inAt;
    if (in < 1.5) return;
    if (PED::IS_PED_GETTING_INTO_A_VEHICLE(g_f.ped) && PED::GET_VEHICLE_PED_IS_USING(g_f.ped, TRUE) == car && in < 14.0) return;
    const int seat = seatFor(car);
    if (seat < 0) {
        if (!w.noSeat) {
            w.noSeat = true;
            util::log("friend: no seat for %s in this one (%d besides the driver's)", name(), VEHICLE::GET_VEHICLE_MAX_NUMBER_OF_PASSENGERS(car));
            util::toast("No seat for %s. They'll catch up when you get out.", name());
        }
        return;
    }
    w.noSeat = false;
    const float d = game::dist(game::coords(car), game::coords(g_f.ped));
    if ((d > 45.f || w.seatTries >= 2) && now - w.seatAt > 6.0) {  // you drove off, or they can't get to the door
        PED::SET_PED_INTO_VEHICLE(g_f.ped, car, seat);
        w.seatAt = now, ++w.seatTries;
        if (first("putin")) util::log("friend: %s was put in seat %d (%.0f m away)", name(), seat, d);
    } else if (now - w.seatAt > 6.0) {
        TASK::TASK_ENTER_VEHICLE(g_f.ped, car, 20000, seat, 2.0f, 1);
        w.seatAt = now, ++w.seatTries;
        if (first("getin")) util::log("friend: %s told to get in seat %d (the game didn't by itself)", name(), seat);
    }
}
#include "friend_hands.inc"
#include "friend_give.inc"
// Somebody who's fighting you or them, the closest first.
Ped attacker(const Ped& me, bool* armed) {
    Ped best;
    float bestD = 60.f;
    const Vector3 c = game::coords(me);
    const Ped other = partner();
    for (const Ped& e : around(me)) {
        if (e == g_f.ped || e == other || !alive(e)) continue;
        if (!PED::IS_PED_IN_COMBAT(e, me) && !PED::IS_PED_IN_COMBAT(e, g_f.ped)) continue;
        *armed = *armed || WEAPON::IS_PED_ARMED(e, 4);
        const float d = game::dist(c, game::coords(e));
        if (d < bestD) bestD = d, best = e;
    }
    return best;
}
// true: they're busy with it, so nothing else is asked of them.
bool fight(const Ped& me, double now, bool inCar) {
    Watch& w = g_w;
    if (now < w.fightAt) return w.fighting;
    w.fightAt = now + 0.5;
    bool armed = false;
    const Ped foe = attacker(me, &armed);
    const bool busy = PED::IS_PED_IN_COMBAT(g_f.ped, Entity{}) != FALSE;
    if (!foe.valid()) {
        if (!w.fighting) return false;
        if (busy && now - w.attackSeen < 6.0) return true;
        w.fighting = false;  // over: they put it away and come along again
        TASK::CLEAR_PED_TASKS(g_f.ped, FALSE, FALSE);
        if (const Hash fists = WEAPON::_GET_DEFAULT_UNARMED_WEAPON_HASH(g_f.ped)) WEAPON::SET_CURRENT_PED_WEAPON(g_f.ped, fists, TRUE, 0, FALSE, FALSE, 0);
        walkAgain(now);
        return false;
    }
    w.attackSeen = now;
    if (!w.fighting) w.fighting = true, w.helped = false, w.attackAt = now - 1.6, w.fists = !armed, PED::SET_PED_COMBAT_ATTRIBUTES(g_f.ped, 6 /*takes out the best they have*/, armed ? TRUE : FALSE);
    if (armed && w.fists) w.fists = false, PED::SET_PED_COMBAT_ATTRIBUTES(g_f.ped, 6, TRUE);  // it was fists, and now it isn't
    if (busy) {
        if (!w.helped && first("fights")) util::log("friend: %s fights back by themselves (%s)", name(), armed ? "guns" : "fists");
        return true;
    }
    if (now - w.attackAt > 3.0 && (armed || !inCar)) {  // (nobody jumps out of the car over fists)
        w.attackAt = now, w.helped = true;
        TASK::TASK_COMBAT_PED(g_f.ped, foe, 0, 0, 0, 0);
        if (first("told")) util::log("friend: %s told to help (%s): the game didn't by itself", name(), armed ? "guns" : "fists");
    }
    return true;
}
void walking(const Ped& me, double now) {
    Watch& w = g_w;
    if (!w.outAt) w.outAt = now, w.leaveTries = 0;
    w.inAt = 0, w.noSeat = false;
    if (PED::IS_PED_IN_ANY_VEHICLE(g_f.ped, FALSE, FALSE, FALSE)) {  // you got out: so do they
        if (now - w.outAt < 1.0 || PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) return;
        if (w.leaveTries >= 3 && now - w.leaveAt > 4.0) return bring(me, now, "still in the car"), void(w.leaveTries = 0);
        if (now - w.leaveAt > 4.0) {
            TASK::TASK_LEAVE_ANY_VEHICLE(g_f.ped, 0, 0);
            w.leaveAt = now, ++w.leaveTries;
            if (first("getout")) util::log("friend: %s told to get out (the game didn't by itself)", name());
        }
        walkAgain(now);
        return;
    }
    if (w.rode) w.rode = false, walkAgain(now);
    if (fight(me, now, false)) {
        endPose("a fight");
        if (game::dist(game::coords(me), game::coords(g_f.ped)) > 45.f) {  // not after somebody across the town
            w.fighting = false, w.fightAt = now + 8.0;
            TASK::CLEAR_PED_TASKS(g_f.ped, FALSE, FALSE);
            walkAgain(now);
        } else return;
    }
    if (g_hands.on || g_give.on) return void(w.stillAt = now);  // hand in hand: that's what moves them. Or they're handed something
    const Vector3 mine = game::coords(me), theirs = game::coords(g_f.ped);
    const float d = game::dist(mine, theirs);
    if (w.posed) {
        if (w.poseEnd && now > w.poseEnd) return endPose("finished what they had");
        if (d < 10.f) return void(w.stillAt = now);
        endPose("you walked off");
    }
    // far behind, or somewhere they can't get out of: brought along when you aren't looking at them
    if (d > kFar) {
        if (!w.farAt) w.farAt = now;
        const bool seen = ENTITY::IS_ENTITY_ON_SCREEN(g_f.ped) != FALSE;
        if ((d > kLost || !seen || now - w.farAt > 8.0) && now - w.farAt > 1.5 && !PED::IS_PED_FALLING(me) && !ENTITY::IS_ENTITY_IN_AIR(me)) return bring(me, now, "too far behind");
    } else w.farAt = 0;
    if (game::dist(theirs, w.at) > 0.6f || d < kNear) {  // they're on their way, or there
        if (d >= kNear && !w.order && first("walks")) util::log("friend: %s walks with you the game's own way", name());
        w.at = theirs, w.stillAt = now;
    }
    const float speed = ENTITY::GET_ENTITY_SPEED(me), pace = d > 14.f || speed > 4.5f ? 3.f : d > 8.f || speed > 2.2f ? 2.f : 1.f;
    const bool still = now - w.stillAt > (w.order ? 3.0 : 1.5);
    if (w.order < 2 && still && now - w.orderAt > 2.5) {  // the game's own way doesn't move them: a task, and if that doesn't either, a place to go to
        ++w.order, w.stillAt = now, w.pace = 0;
        if (first(w.order == 1 ? "follow" : "goto")) util::log("friend: %s stood still %.0f m away: %s", name(), d, w.order == 1 ? "told to follow you" : "told where to go instead");
    } else if (w.order == 2 && still && d > 20.f && now - w.stillAt > 9.0) return bring(me, now, "stuck");
    if (w.order == 1 && pace != w.pace && now - w.orderAt > 1.0) {
        const Vector3 beside{0.9f, -1.1f, 0.f, 0.f};
        TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(g_f.ped, me, beside, pace, -1, 0.75f, TRUE, FALSE, FALSE, FALSE, FALSE);
        w.pace = pace, w.orderAt = now;
    }
    if (w.order == 2 && d > 3.f && now - w.orderAt > 1.5) {
        TASK::TASK_GO_TO_COORD_ANY_MEANS(g_f.ped, behind(me, 1.2f, 0.8f), pace, Entity{}, FALSE, 0, -1.0f);
        w.orderAt = now;
    }
}
void wentDown() {
    util::log("friend: %s went down", name());
    leaveYou(g_f.ped);
    director::dropSizes(g_f.ped);
    Entity ref = g_f.ped;  // the game clears it away in its own time
    ENTITY::SET_ENTITY_AS_NO_LONGER_NEEDED(reinterpret_cast<Any>(&ref));
    g_f.ped = Ped{}, g_f.stage = DOWN;
    if (g_f.save.shape.empty()) {  // never read: nobody to bring back
        util::notify("%s went down.", name());
        g_f = Friend{}, ++g_run;
        return ui::refresh();
    }
    util::notify("%s went down. Bring them back in Friend when you want.", name());
    ui::refresh();
}

// ---- the page ------------------------------------------------------------------------------------------------------------------------
void rows(ui::Menu& m) {
    const bool any = g_f.stage != NONE;
    m.info("With You", "Someone at your side: they follow you, ride with you and help in a fight. It's new, so some things may still go wrong.", [] { return says(); });
    m.items.back().badge = ui::Badge::Early;
    m.items.back().icon = "group";
    if (g_f.stage == WITH) {
        m.action("Call Them Over", "Puts them right next to you, if they're stuck or lost.", [] {
            const Ped me = game::me();
            if (g_f.stage != WITH || !alive(g_f.ped) || !alive(me)) return util::toast("Not right now");
            if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE)) return util::toast("Not in a car. They get in by themselves when there's a seat.");
            bring(me, util::now(), "you called");
        });
        m.items.back().icon = "near";
    }
    if (g_f.stage == DOWN) {
        m.action("Bring " + g_f.save.name + " Back", "They come back as good as new.", [] { if (g_f.stage == DOWN) { const library::PedSave s = g_f.save; start(s); } }).saveAs("Bring Back");
        m.items.back().icon = "undo";
    }
    library::PedSave last;
    if (any) {
        m.action("Send Them Home", g_f.street ? "They walk off, back to their own day." : "They leave. What you saved stays saved.", [] {
            const std::string n = g_f.save.name;
            sendHome("you sent them home");
            omui::working("");
            util::toast("%s went home", n.c_str());
            ui::refresh();
        });
        m.items.back().icon = "person";
    } else if (lastOne() == kStreet && !g_person.shape.empty()) {
        m.action("Bring " + g_person.name + " Back", "Who came along last time, just as they looked.", [] { start(g_person); }).saveAs("Bring Back");
        m.items.back().icon = "undo";
    } else if (library::friendSave(lastOne(), &last)) {
        m.action("Bring " + last.name + " Back", "Who came along last time.", [last] { start(last); }).saveAs("Bring Back");
        m.items.back().icon = "undo";
    }
    m.section("Who comes, and what they wear");
    m.link("Your Saved Looks", g_f.stage == WITH ? library::friendOutfits() : library::friendCharacters(),
           omui::newMenu() ? "Your saved characters, to come along, and your saved outfits, to put on them. LB and RB flip between the two." : "Your saved characters: pick who comes along.");
    if (!omui::newMenu()) {  // (no two pages side by side there)
        m.items.back().label = "SP Characters", m.items.back().target = library::friendCharacters();
        m.link("SP Outfits", library::friendOutfits(), "Your saved outfits: pick one for whoever is with you.");
    }
    m.items.back().icon = "hanger";
    if (g_f.stage == WITH && wardrobe::pedClothesPage() >= 0) {
        m.link("Clothing", wardrobe::pedClothesPage(), "Dress them piece by piece. Select something they have on to take it off.", [] { pickClothes(); });
        m.items.back().icon = "shirt";
        m.action("Next Look", "Another outfit the game has for them. Their face and hair stay.", [] { nextLook(); });
        m.items.back().icon = "star";
    }
    m.link("Anyone in the Game", director::friendPeople(), "Everyone the game has, story characters too: search a name or pick a group. The real one stays where they are.", [] { director::pickPeople(); });
    m.items.back().icon = "group";
    std::string picked;
    if (director::workingOn(nullptr, &picked)) m.action("Make " + picked + " Your Friend", "The one you picked in Director. To ask whoever is next to you instead, pick You there.", [] { startPicked(); }).saveAs("Make Nearest Person a Friend");
    else m.action("Make Nearest Person a Friend", "The person you look at, or the one next to you, just as they look. Send them home and they walk off again.", [] { startNearest(); })
        .val([] { const Near& n = nearest(); return !n.ped.valid() ? std::string("Nobody close") : n.name.size() <= 12 ? n.name : util::fmt("%.0f m away", double(n.away)); });  // (a long name leaves no room for the row's own)
    m.items.back().icon = "near";
    if (g_f.stage != WITH) return;
    m.section("What they do");
    m.link("Animation", director::friendAnims(), "Sit, lean, drink, dance and many more, on them or on both of you. They come along again when you stop it or walk off.", [] { director::pickFriend(); });
    m.items.back().icon = "play";
    m.link("Pose", director::friendPose(), "Turn their head, back, arms, hands and legs, or put on one of My Poses.", [] { director::pickFriend(); });
    m.items.back().icon = "person";
    m.link("Give", givePage(), "Hand them the drink or the snack in your hand, or have them get one out.");
    m.items.back().badge = ui::Badge::Early;
    m.items.back().icon = "drink";
    if (!g_hands.on) m.action("Hold Hands", "Walk hand in hand, at your pace. Run and they run with you, then take your hand again.", [] { endGive("hand in hand"), holdHands(); });
    else m.action("Let Go", "You walk next to each other again.", [] { letGoHands("you let go"); }).saveAs("Hold Hands");
    m.items.back().badge = ui::Badge::Early;
    m.items.back().icon = "group";
}
}  // namespace

Ped out() { return g_f.stage == WITH && alive(g_f.ped) ? g_f.ped : Ped{}; }
bool stay() {
    g_w.poseEnd = 0;
    if (g_w.posed) return true;
    if (!out().valid() || g_w.fighting || PED::IS_PED_IN_ANY_VEHICLE(g_f.ped, FALSE, FALSE, FALSE)) return false;
    letGoHands("a pose"), endGive("a pose");
    g_w.posed = true;
    util::log("friend: %s stays put for the Director", name());
    TASK::TASK_STAND_STILL(g_f.ped, -1);
    return true;
}
void comeAlong() { endPose("the Director is done"); }
void pick(const library::PedSave& s) { start(s); }
void pickPerson(uint64_t model, const std::string& called) {  // 2.0.1: anyone in the lists, in the first of their own looks
    library::PedSave s{kStreet, called, "", "", ""};
    if (!faces::listedPerson(model, &s.who, &s.shape)) return util::notify("%s can't come along.", called.c_str());
    start(s);
}
bool isWith(const std::string& file) { return g_f.stage != NONE && g_f.save.file == file; }
const char* wontFit(const std::string& who) {
    if (!out().valid() || who.empty()) return "";
    const bool hers = woman(g_f.ped);
    return hers == (who == "lucia") ? "" : hers ? "Made for a man" : "Made for a woman";
}
void wearOutfit(const std::string& file, const std::string& outfit, const std::string& who, const std::string& list, bool hair) {
    if (*wontFit(who)) return util::notify("\"%s\" was saved on a %s, and the game's clothes for one don't fit the other. %s needs one saved on a %s.", outfit.c_str(), who == "lucia" ? "woman" : "man", name(), who == "lucia" ? "man" : "woman");
    wear(file, outfit, list, hair);
}
void ownClothes() { wear("", "", "", true); }
std::set<std::string>& noHair() {
    static std::set<std::string> v;
    static bool read = false;
    util::Ini ini;
    if (!std::exchange(read, true) && ini.load(util::stateDir() + L"friend.ini"))
        for (const std::string& s : util::split(ini.get("no_hair"), '|')) if (!s.empty()) v.insert(s);
    return v;
}
bool withHair(const std::string& save) { return !noHair().count(save); }
void setWithHair(const std::string& save, bool on) {
    std::string all;
    if (on) noHair().erase(save); else noHair().insert(save);
    for (const std::string& s : noHair()) all += (all.empty() ? "" : "|") + s;
    keepIni("no_hair", all);
}
bool wears(const std::string& file) { return g_f.stage != NONE && g_f.outfitFile == file; }
std::vector<std::pair<const char*, std::string>> strip() {
    if (g_f.stage == NONE) return {{"person", "Nobody yet"}};
    return {{"hanger", g_f.outfit.empty() ? std::string("Their own clothes") : g_f.outfit}, {"person", says()}};
}
std::string who() { return g_f.stage == NONE ? std::string() : g_f.save.name; }
std::string says() {
    switch (g_f.stage) {
    case NONE: return "Nobody yet";
    case COMING: return g_f.save.name + " is coming";
    case DOWN: return g_f.save.name + " is down";
    case AWAY: return g_f.save.name + (g_f.why == "a moment" ? " is coming" : " waits: " + g_f.why);
    case WITH: return g_w.noSeat ? g_f.save.name + " has no seat" : g_f.save.name;
    }
    return "";
}
int page() {
    if (g_page < 0) {
        g_page = ui::create("Friend", "friend");
        ui::get(g_page).remember = false;
        ui::get(g_page).rebuild = [](ui::Menu& m) { rows(m); };
    }
    return g_page;
}
void tick(double now) {
    if (g_hands.on) handsTick(now);
    if (g_give.on) giveTick(now);
    if (!g_leaving.empty()) { static double next = 0; if (now >= next || next > now + 5.0) next = now + 0.5, leavingTick(); }
    if (g_f.stage == NONE || g_f.stage == DOWN || g_f.stage == COMING || now < g_w.next) return;
    g_w.next = now + kEvery;
    static bool hooked = false;
    if (!hooked) hooked = true, util::onPluginUnload([] { shutdown(); });
    const Ped me = game::me();
    if (const char* why = stepAside()) {
        if (g_f.stage == AWAY && g_f.why == why) return void(g_w.calmAt = 0);
        util::log("friend: %s steps away for %s", name(), why);
        if (g_f.save.shape.empty()) {  // from the street and not read: they can't come back as themselves, so they go their way
            letGo(g_f.ped);
            g_f = Friend{}, ++g_run, g_said.clear();
            return ui::refresh();
        }
        removePed(g_f.ped);
        return away(why);
    }
    if (unsettled(me)) return void(g_w.calmAt = 0);  // a load, a switch, you're down: they stay where they are until it's over
    if (!g_w.calmAt) g_w.calmAt = now;
    if (g_f.stage == AWAY) {
        // on foot and in peace: they walk up to you
        if (myCar(me).valid()) return void(g_f.why = "you're driving");
        if (now - g_w.calmAt < kCalm || jobs::busy() || PED::IS_PED_GETTING_INTO_A_VEHICLE(me) || ENTITY::IS_ENTITY_IN_AIR(me) || PED::IS_PED_SWIMMING(me)) return;
        return come(false);
    }
    if (now - g_w.calmAt < 1.0) return;
    if (!game::exists(g_f.ped)) {
        g_w.losses = now - g_w.lossAt < 120.0 ? g_w.losses + 1 : 1, g_w.lossAt = now;
        util::log("friend: the game took %s away (%d in two minutes)", name(), g_w.losses);
        g_f.ped = Ped{};
        if (g_w.losses < 4 && !g_f.save.shape.empty()) return away("a moment");
        util::notify("The game keeps taking %s away here. Pick them again somewhere else.", name());
        return sendHome("lost too often"), ui::refresh();
    }
    if (!alive(g_f.ped)) return wentDown();
    const int health = ENTITY::GET_ENTITY_HEALTH(g_f.ped), full = ENTITY::GET_ENTITY_MAX_HEALTH(g_f.ped, FALSE);
    if (full > 60 && health <= 10) {  // left with next to nothing, the game's way of being down
        if (!g_w.lowAt) g_w.lowAt = now;
        if (now - g_w.lowAt > 25.0) return wentDown();
    } else g_w.lowAt = 0;
    if (!(g_f.with == me)) join(me, "you're another ped now");  // a character switch, or your ped was built again
    else if (now > g_w.joinAt) {
        g_w.joinAt = now + 5.0;
        if (has(kTogether) && g_f.buddy && !together(g_f.ped, me)) join(me, "the game let them go");
    }
    if (g_f.street && g_f.save.shape.empty() && g_w.reads < 3 && now > g_w.readAt && !jobs::busy()) g_w.readAt = now + 8.0, ++g_w.reads, jobs::post("Remembering your friend", [run = g_run, p = g_f.ped] { if (run == g_run) read(p); });
    if (g_f.look.hair && now > g_w.hairAt) {
        std::vector<uint32_t> sets;
        g_w.hairAt = now + 0.25;
        haircolour::friendSets(g_f.ped, &sets, g_f.look.hair);
    }
    if (!g_f.look.body.empty() && now > g_w.bodyAt) {
        const int put = bodyshape::holdFriendBody(g_f.ped, g_f.look.body);
        g_w.bodyAt = now + (g_w.bodyTries++ < 10 ? 1.0 : 5.0);
        if (put != 0 && first(put < 0 ? "nobody" : "body")) util::log("friend: %s's body sliders: %s", name(), put < 0 ? "can't be set on them" : util::fmt("%d set", put).c_str());
        if (put > 0 && g_w.bodyTries == 9) util::log("friend: the game keeps putting %s's own body back (%d again)", name(), put);
        if (put < 0 && g_w.bodyTries > 5) g_f.look.body.clear();
    }
    if (g_f.picking && now > g_w.woreAt && !jobs::busy()) g_w.woreAt = now + 1.0, seePicks();
    if (!g_w.fighting && now - g_w.attackSeen > 15.0 && health < full && health > 10 && now > g_w.hurtAt) {  // catches their breath
        g_w.hurtAt = now + 2.0;
        ENTITY::SET_ENTITY_HEALTH(g_f.ped, std::min(full, health + std::max(1, full / 10)), Entity{}, FALSE, FALSE);
    }
    const Vehicle car = myCar(me);
    if (car.valid() && game::exists(car)) {
        riding(me, car, now);
        if (rides(car)) fight(me, now, true);
    } else walking(me, now);
}
void shutdown() {
    g_gone = true;
    ++g_run;
    for (const Ped& p : g_leaving) if (alive(p)) walkOff(p);
    g_leaving.clear();
    g_f.street && g_f.stage == WITH ? letGo(g_f.ped) : removePed(g_f.ped);
    g_f = Friend{};
}
#ifdef SVI_TEST
void testReset() { ++g_run, g_f = Friend{}, g_w = Watch{}, g_hands = Hands{}, g_give = Give{}, g_said.clear(), g_leaving.clear(), g_walked = Ped{}, g_near = Near{}, g_nearAt = -1e9, g_person = {}, g_last.clear(), g_lastRead = false, g_gone = false; }
void testForgetSaid() { g_said.clear(); }
Peek peek() { return {g_f.ped.valid(), g_f.ped.a, int(g_f.stage)}; }
#endif
}  // namespace pal
