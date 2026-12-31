// SolaceVI - the Director (1.3.2, Jamie Cross: "menus can spawn NPCs but they suck at dressing them, playing
// animations and placing them. If I want Jason and another character to drink at the bar, it's almost impossible to set
// up the scene"). Home > Director: add people to a scene, dress them in any saved outfit or one of their own looks, put
// them exactly where they go (a step at a time, turned, brought in front of you, frozen in place), and play one of the
// game's animation sets on them or on you.
//
// Animations: GTA VI plays its ambient animations through scenarios (a scenario info picks the clips), so the list is
// the game's scenario sets, each labelled from the clips it plays (scenarios_data.inc).
#include "director.h"

#include "emotes.h"
#include "faces.h"
#include "friend.h"
#include "library.h"
#include "omui.h"
#include "../engine/src/engine.h"
#include "../engine/src/svi_engine.h"

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <map>

namespace director {
namespace {
struct AnimEntry { uint32_t hash; uint8_t group; const char* name; };
#include "scenarios_data.inc"
const int kAnimCount = int(sizeof(kAnims) / sizeof(kAnims[0]));
const int kGroupCount = int(sizeof(kGroups) / sizeof(kGroups[0]));

// 1.3.3: what they're wearing and playing is kept too, for Save This Scene
struct Actor {
    Ped ped;
    uint64_t model = 0;
    std::string name;
    bool frozen = false;
    int look = 0;
    std::string outfit;          // the saved outfit put on them ("" none)
    uint32_t anim = 0;           // the animation they play (0 none)
    std::string animName;
    int animGroup = -1;
};

std::vector<Actor> g_cast;
Actor* actorOf(const Ped& p) {
    for (Actor& a : g_cast)
        if (a.ped == p) return &a;
    return nullptr;
}
int g_sel = 0;                  // 0 you, 1.. the cast
int g_weatherMenu = -1, g_dressMenu = -1;
int g_root = -1, g_people = -1, g_peopleList = -1, g_anims = -1, g_animList = -1, g_outfits = -1;
bool g_asFriend = false;  // the people lists are open for the Friend page: a pick comes along (friendPeople)
std::string g_peopleCat, g_search;
int g_animGroup = 0;
bool g_atPosition = false;      // play the animation where they stand (off: the animation may move them into place)
float g_step = 0.25f;

const int kMaxCast = 12;

// 1.3.2 (Nate: "under the who option in director add all"): Who's last two choices are everyone in the scene, and
// everyone and you. Every row then works on each of them.
int everyoneIdx() { return int(g_cast.size()) + 1; }
int everyoneAndMeIdx() { return int(g_cast.size()) + 2; }
// 2.0.0 beta 32 (Hanna, 30 Dec: "maybe a way in poses to apply to friend"; "anything that involves friend put it in friend category"):
// after those, the friend at your side (friend.cpp), and the friend and you. Only the Friend page picks these (friendAnims, friendPose),
// for Animation and Pose; the scene's own pages go back to you. They're no part of the scene: nothing there saves, moves or removes them.
bool hasFriend() { return pal::out().valid(); }
int friendIdx() { return int(g_cast.size()) + 3; }
int friendAndMeIdx() { return int(g_cast.size()) + 4; }
bool onFriend() { return g_sel >= friendIdx(); }
bool isFriend(const Ped& p) { return hasFriend() && p == pal::out(); }
bool many() { return g_sel == everyoneIdx() || g_sel == everyoneAndMeIdx() || g_sel == friendAndMeIdx(); }
Ped selected() {
    if (g_sel == friendIdx()) return pal::out();
    if (g_sel <= 0 || g_sel > int(g_cast.size())) return game::me();
    return g_cast[size_t(g_sel - 1)].ped;
}
std::string selectedName() {
    if (g_sel == everyoneIdx()) return "Everyone";
    if (g_sel == everyoneAndMeIdx()) return "Everyone and you";
    if (onFriend()) return (hasFriend() ? pal::who() : std::string("Your friend")) + (g_sel == friendAndMeIdx() ? " and you" : "");
    if (g_sel <= 0 || g_sel > int(g_cast.size())) return "You";
    return g_cast[size_t(g_sel - 1)].name;
}
bool friendGone() {  // true: said so
    if (!onFriend() || hasFriend()) return false;
    util::notify("Your friend isn't with you right now.");
    return true;
}
bool cantPose(const Ped& p) {  // your friend, in a car or a fight: true, and said so
    if (!isFriend(p) || pal::stay()) return false;
    util::notify("%s can't right now. On foot and out of a fight, they can.", pal::who().c_str());
    return true;
}
struct Target { Ped ped; std::string name; int cast; };  // cast: index into g_cast, -1 you or your friend
std::vector<Target> targets() {
    std::vector<Target> v;
    if (onFriend()) {
        if (g_sel == friendAndMeIdx()) v.push_back({game::me(), "You", -1});
        v.push_back({pal::out(), pal::who(), -1});
    } else if (many()) {
        if (g_sel == everyoneAndMeIdx()) v.push_back({game::me(), "You", -1});
        for (size_t i = 0; i < g_cast.size(); ++i) v.push_back({g_cast[i].ped, g_cast[i].name, int(i)});
    } else if (g_sel <= 0 || g_sel > int(g_cast.size())) v.push_back({game::me(), "You", -1});
    else v.push_back({g_cast[size_t(g_sel - 1)].ped, g_cast[size_t(g_sel - 1)].name, g_sel - 1});
    return v;
}
// 1.3.3: someone gone from the game (left behind, cleared by the game) leaves the scene; Who stays on the same person, or
// on "everyone" / "everyone and you", rather than sliding onto someone else
void prune() {
    const int oldCount = int(g_cast.size());
    const bool all = g_sel == oldCount + 1, allAndMe = g_sel == oldCount + 2;
    const int withFriend = g_sel > oldCount + 2 ? g_sel - oldCount : 0;
    if (withFriend) g_sel = 0;
    for (size_t i = 0; i < g_cast.size();) {
        if (!game::exists(g_cast[i].ped)) {
            if (!all && !allAndMe && g_sel > int(i) + 1) --g_sel;          // someone before them went
            else if (!all && !allAndMe && g_sel == int(i) + 1) g_sel = 0;  // they went: back to you
            g_cast.erase(g_cast.begin() + long(i));
        } else ++i;
    }
    if (all) g_sel = everyoneIdx();
    else if (allAndMe) g_sel = everyoneAndMeIdx();
    if (g_sel < 0 || g_sel > everyoneAndMeIdx()) g_sel = 0;
    if (withFriend) g_sel = int(g_cast.size()) + withFriend;
}
Ped g_before;                   // 2.0.1: who of the scene was picked when the Friend page took over
int beforeIdx() {
    for (size_t i = 0; g_before.valid() && i < g_cast.size(); ++i) if (g_cast[i].ped == g_before) return int(i) + 1;
    return 0;
}
void sceneOnly() {  // a page or a row of the scene's
    if (onFriend()) g_sel = beforeIdx();
    prune();
}
// In front of you: `dist` metres ahead, facing you.
void inFront(float dist, Vector3* pos, float* heading) {
    const Ped me = game::me();
    const Vector3 c = game::coords(me);
    const float h = game::heading(me);  // radians
    // heading 0 faces +Y; positive turns left (counter-clockwise), as GTA's
    pos->x = c.x - std::sin(h) * dist;
    pos->y = c.y + std::cos(h) * dist;
    pos->z = c.z;
    *heading = h + 3.14159265f;
}
// 1.3.3 (Nate: "allow the player to set the pose and work from there ... instead of the pose resetting once tampered
// with"): moving someone used SET_ENTITY_COORDS with its keep-tasks flag off, which ends what they're doing (their
// animation snaps back to standing). place() uses SET_ENTITY_COORDS_NO_OFFSET with keep tasks and keep IK on and no warp,
// so a sitting or leaning person stays in their animation while you slide them into place. The flags follow GTA V's
// (bKeepTasks, bKeepIK, bDoWarp): an inference for GTA VI. NO_OFFSET also takes the spot GET_ENTITY_COORDS gives, so they
// no longer rise a metre and drop with each step.
void satMoved(const Ped& p, const Vector3& to);  // sit.inc
void place(const Ped& p, Vector3 c) {
    if (!game::exists(p)) return;
    satMoved(p, c);
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, c, TRUE, TRUE, FALSE, -1.0f);
}
void move(float fwd, float side, float up) {
  for (const Target& t : targets()) {
    const Ped p = t.ped;
    if (!game::exists(p)) continue;
    Vector3 c = game::coords(p);
    const float h = game::heading(p);
    c.x += -std::sin(h) * fwd + std::cos(h) * side;
    c.y += std::cos(h) * fwd + std::sin(h) * side;
    c.z += up;
    place(p, c);
    ENTITY::SET_ENTITY_HEADING(p, h);
  }
}
void turn(float degrees) {
    for (const Target& t : targets())
        if (game::exists(t.ped)) ENTITY::SET_ENTITY_HEADING(t.ped, game::heading(t.ped) + degrees * 3.14159265f / 180.f);
}
void add(uint64_t model, const std::string& name) {
    prune();
    if (int(g_cast.size()) >= kMaxCast) return util::notify("The scene has %d people already. Remove one first.", kMaxCast);
    jobs::post("Adding to the scene", [model, name] {
        Vector3 pos;
        float h = 0;
        inFront(2.0f + 0.6f * float(g_cast.size() % 4), &pos, &h);
        Ped p;
        if (!game::createPed(model, pos, h, &p)) return util::notify("%s couldn't be made here. Try another person or another spot.", name.c_str());
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);  // they stay in the scene: no running off when something happens
        PED::SET_PED_KEEP_TASK(p, TRUE);
        TASK::TASK_STAND_STILL(p, -1);
        g_cast.push_back(Actor{p, model, name});
        g_sel = int(g_cast.size());
        util::toast("%s is in the scene", name.c_str());
        ui::refresh();
    });
}
void removeAll();
void clearPose(const Ped& p);
void clearSizes(const Ped& p);
void removeSel() {
    sceneOnly();
    if (many()) return removeAll();
    if (g_sel <= 0) return util::notify("Pick someone in the scene first (Who: one of them, not You).");
    Actor a = g_cast[size_t(g_sel - 1)];
    clearPose(a.ped), clearSizes(a.ped);
    game::deleteEntity(a.ped);
    g_cast.erase(g_cast.begin() + long(g_sel - 1));
    g_sel = std::min(g_sel, int(g_cast.size()));
    ui::refresh();
}
void removeAll() {
    for (Actor& a : g_cast) clearPose(a.ped), clearSizes(a.ped), game::deleteEntity(a.ped);
    g_cast.clear();
    g_sel = 0;
    ui::refresh();
}
// A man's or a woman's body (by the model's body), for the animations made for one only. 'm' / 'f', 0 not known.
char sexOf(const Ped& p) {
    const char b = wearlook::bodyOf(game::modelOf(p));
    return b == 'm' || b == 'M' || b == 'b' ? 'm' : b == 'f' || b == 'F' ? 'f' : 0;
}
// 1.3.2 (Nate: "the twerk one played. the other sit ones didnt"): the at-position call's first flag after the duration is
// its "sitting scenario" flag (the same call in RAGE's other games: TASK_START_SCENARIO_AT_POSITION(ped, scenario, x, y, z,
// heading, duration, sittingScenario, teleport, ...)). Off, a seated set looks for a seat where they stand and does
// nothing without one; on, they sit right where they are. Sit and Lying Down sets go that way first.
// 2.0.0 beta 33: at, head: where that is (sit.inc for the ones that sit or lie; else where they stand).
void startOn(const Ped& p, uint32_t hash, bool atPosition, bool enter, bool seated, const Vector3& at, float head) {
    TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
    if (atPosition)
        TASK::TASK_START_SCENARIO_AT_POSITION(p, hash, at, head, -1, seated ? TRUE : FALSE, TRUE, 0, -1.0f, FALSE);
    else
        TASK::TASK_START_SCENARIO_IN_PLACE_HASH(p, hash, -1, enter ? TRUE : FALSE, 0, -1.0f, FALSE);
}
bool playing(const Ped& p, uint32_t hash) {
    return PED::IS_PED_USING_SCENARIO_HASH(p, hash) || TASK::IS_PED_ACTIVE_IN_SCENARIO(p, FALSE) || PED::IS_PED_USING_ANY_SCENARIO(p, FALSE);
}
#include "sit.inc"
// 1.3.2 (Nate: "some animations dont work"): each animation is checked a moment after it starts; one that didn't start is
// tried the other way (where they stand / in place, then with no walk-in), and when nothing works you're told why it
// likely didn't (made for the other body, or it needs a seat, a wall or a prop where they stand), and the log says so.
void playOn(const Ped p, const std::string& who, uint32_t hash, const std::string& name, bool quiet, bool seated, int group, bool exact = false);
void play(uint32_t hash, const std::string& name, int group) {
    if (friendGone()) return;
    for (const Target& t : targets()) playOn(t.ped, t.name, hash, name, many(), sitsOrLies(group, name), group);
}
void playOn(const Ped p, const std::string& who, uint32_t hash, const std::string& name, bool quiet, bool seated, int group, bool exact) {
    if (!game::exists(p)) return;
    const char sex = sexOf(p);
    const bool onlyF = name.find("(Female)") != std::string::npos, onlyM = name.find("(Male)") != std::string::npos;
    if ((onlyF && sex == 'm') || (onlyM && sex == 'f')) {
        util::log("director: %s (%08X) is made for a %s's body; %s has a %s's", name.c_str(), hash, onlyF ? "woman" : "man",
                  who.c_str(), sex == 'm' ? "man" : "woman");
        if (quiet) return;  // with everyone: the ones it's made for play it
        return util::notify("%s is only made for a %s. Pick one marked %s.", name.c_str(), onlyF ? "woman" : "man", sex == 'm' ? "(Male)" : "(Female)");
    }
    if (cantPose(p)) return;
    jobs::post("Starting an animation", [p, hash = hash, name = name, who, seated, group, quiet, exact]() mutable {
        // {at position, walk in, sit where they are}; a seated set first sits where they stand
        const bool plain[4][3] = {{g_atPosition, true, false}, {!g_atPosition, true, false}, {false, false, false}, {true, true, true}};
        const bool sit[4][3] = {{true, true, true}, {true, false, true}, {g_atPosition, true, false}, {false, false, false}};
        const auto& tries = seated ? sit : plain;
        const int count = seated ? 4 : 3;
        // 2.0.0 beta 33: where they are, or where they stood before the seat they're on now; and where this one goes (sit.inc). exact: a saved
        // scene's people, exactly where it has them
        if (!game::exists(p)) return;
        const bool asIs = exact || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE) || PED::IS_PED_SWIMMING(p);
        Sat was;
        if (const Sat* s = satOf(p)) was = *s, g_sat.erase(g_sat.begin() + (s - g_sat.data()));
        const bool up = was.sits && !asIs;
        const Vector3 from = up ? backUp(was) : game::coords(p);
        const float head = up && !was.moved ? was.stoodHead : game::heading(p);
        const std::string asked = name;
        const Kind& kind = kindOf(name, group == 3 || name.find("Lying ") != std::string::npos);
        Seat seat;
        seat.at = from, seat.head = head;
        if (!asIs) {
            seat = seatFor(p, from, head, seated ? kind : kindOf("Ground", false), seated && g_atPosition);
            if (!seated) seat.at = from;
            if (const AnimEntry* g = seat.nothing ? groundOne(name) : nullptr) hash = g->hash, name = g->name;
        }
        for (int t = 0; t < count; ++t) {
            if (!game::exists(p)) return;
            if (up && !tries[t][0]) TASK::CLEAR_PED_TASKS(p, TRUE, FALSE), put(p, from), ENTITY::SET_ENTITY_HEADING(p, head);  // off the seat first
            startOn(p, hash, tries[t][0], tries[t][1], tries[t][2], seat.at, seat.head);
            for (int i = 0; i < 30 && !playing(p, hash); ++i) WAIT(50);
            if (playing(p, hash)) {
                util::log("director: %s plays %s (%08X), try %d (%s%s%s)", who.c_str(), name.c_str(), hash, t + 1,
                          tries[t][0] ? "where they stand" : "in place", tries[t][1] ? "" : ", no walk-in", tries[t][2] ? ", seated" : "");
                if (Actor* a = actorOf(p)) a->anim = hash, a->animName = name, a->animGroup = seated ? 1 : 0;
                if (seated || (seat.known && group != 15 && group != 16 && group != 17)) {  // (cars, swimming, animals)
                    Sat s;
                    s.ped = p, s.hash = hash, s.who = who, s.sits = seated, s.since = util::now();
                    s.stood = from, s.stoodHead = head, s.at = seat.at, s.moved = asIs, s.looks = asIs ? 2 : 0;
                    s.leave = asked.find("Onbackrest") != std::string::npos || !seat.known;
                    if (seated && !tries[t][0]) s.at.x = from.x, s.at.y = from.y, s.leave = s.leave || kind.on == On::Seat;  // the game chose the spot
                    if (seat.known && from.z - seat.floor > 0.6f && from.z - seat.floor < 1.3f) s.tall = from.z - seat.floor;
                    g_sat.push_back(s);
                    if (seated && !asIs) util::log("director: %s is %s: %.2f, the floor %.2f, their middle was at %.2f%s", who.c_str(), seat.what, seat.at.z, seat.floor, from.z,
                                                   seat.nothing ? (", instead of " + asked + ": nothing to sit on there").c_str() : "");
                }
                if (seat.nothing && !quiet)
                    return util::notify("Nothing to sit on here, so it's %s. For %s, stand right at a chair, a bench or a ledge and play it again.", emotes::shortName(name).c_str(), emotes::shortName(asked).c_str());
                if (seat.flat && !quiet && name.rfind("scenario", 0) != 0)
                    return util::notify("%s is on the ground here. To lie on a bed, a sofa or a lounger, get on it first and play it again.", emotes::shortName(name).c_str());
                return util::toast("%s: %s", who.c_str(), name.c_str());
            }
        }
        if (up && game::exists(p)) put(p, from), ENTITY::SET_ENTITY_HEADING(p, head);
        const bool loaded = STREAMING::_HAS_SCENARIO_TYPE_LOADED(hash, FALSE) != FALSE;
        util::log("director: %s didn't start on %s (%08X) after every try; its files %s", name.c_str(), who.c_str(), hash,
                  loaded ? "are loaded (it most likely needs a seat, a wall, a counter or a prop right where they are)" : "aren't loaded");
        if (p == game::me())  // 2.0.0 beta 4: the emote wheel plays them on you anywhere
            return util::notify("%s didn't start here. It most likely needs something right where you stand (a seat, a wall, a bar or a prop). Try it next to one.", emotes::shortName(name).c_str());
        util::notify("%s didn't start on %s. It most likely needs something where they stand (a seat, a wall, a bar or a prop): "
                     "move them next to one and try again.", name.c_str(), who.c_str());
        if (isFriend(p)) return pal::comeAlong();
        if (p != game::me()) TASK::TASK_STAND_STILL(p, -1);
    });
}
void stopAnim() {
    for (const Target& t : targets()) {
        if (!game::exists(t.ped)) continue;
        if (isFriend(t.ped)) { pal::comeAlong(); continue; }
        TASK::CLEAR_PED_TASKS(t.ped, TRUE, FALSE);
        if (t.ped != game::me()) TASK::TASK_STAND_STILL(t.ped, -1);
        if (Actor* a = actorOf(t.ped)) a->anim = 0, a->animName.clear(), a->animGroup = -1;
    }
}

// ---- Pose (1.3.2, Nate: "specific limb adjusting in the director mode ... sit him down in a chair ... bend his legs adjust
// his arms") -----------------------------------------------------------------------------------------------------------
// ViceHook turns a ped's bone on top of its animation every frame (pedBoneRotationSet: X, then Y, then Z degrees about
// the bone's own axes, the bones under it following), until it's cleared. The bone tags are the game's: (ElfHash of the
// upper-case name % 0xFE8F) + 0x170, as ViceHook's header gives them (SKEL_HEAD 0x5226, SKEL_R_FOREARM 0xD3AB). Each
// part turns about its own axes, which point different ways on different bones, so the rows say X, Y and Z and the
// player tries them. ViceHook keeps at most 64 turned bones.
// 1.3.3: the tags are worked out from the bone names (boneTag), and the neck and back use GTA VI's own skeleton
// (SKEL_Neck0-2, SKEL_Spine0-6: GTA V's SKEL_Neck_1 isn't in it). A part may have a second bone tried when the first
// isn't on that body.
int boneTag(const char* name) {
    uint32_t h = 0;
    for (const char* c = name; *c; ++c) {
        const char u = (*c >= 'a' && *c <= 'z') ? char(*c - 32) : *c;
        h = (h << 4) + uint8_t(u);
        const uint32_t g = h & 0xF0000000u;
        if (g) h ^= g >> 24;
        h &= ~g;
    }
    return int(h % 0xFE8Fu) + 0x170;
}
struct PosePart { const char* name; int tag; int alt; };
const PosePart kParts[] = {
    {"Head", boneTag("SKEL_Head"), 0}, {"Neck", boneTag("SKEL_Neck1"), boneTag("SKEL_Neck_1")},
    {"Upper Back", boneTag("SKEL_Spine5"), boneTag("SKEL_Spine3")}, {"Mid Back", boneTag("SKEL_Spine3"), 0},
    {"Lower Back", boneTag("SKEL_Spine1"), 0}, {"Waist", boneTag("SKEL_Spine0"), 0}, {"Hips", boneTag("SKEL_Pelvis"), 0},
    {"Left Shoulder", boneTag("SKEL_L_Clavicle"), 0}, {"Left Upper Arm", boneTag("SKEL_L_UpperArm"), 0},
    {"Left Forearm", boneTag("SKEL_L_Forearm"), 0}, {"Left Hand", boneTag("SKEL_L_Hand"), 0},
    {"Right Shoulder", boneTag("SKEL_R_Clavicle"), 0}, {"Right Upper Arm", boneTag("SKEL_R_UpperArm"), 0},
    {"Right Forearm", boneTag("SKEL_R_Forearm"), 0}, {"Right Hand", boneTag("SKEL_R_Hand"), 0},
    {"Left Thigh", boneTag("SKEL_L_Thigh"), 0}, {"Left Knee", boneTag("SKEL_L_Calf"), 0}, {"Left Foot", boneTag("SKEL_L_Foot"), 0},
    {"Right Thigh", boneTag("SKEL_R_Thigh"), 0}, {"Right Knee", boneTag("SKEL_R_Calf"), 0}, {"Right Foot", boneTag("SKEL_R_Foot"), 0},
};
constexpr int kPartCount = int(sizeof(kParts) / sizeof(kParts[0]));
struct Turn { float x = 0, y = 0, z = 0; };
std::map<std::pair<uint64_t, uint64_t>, std::map<int, Turn>> g_pose;  // ped -> part index -> its turn
std::pair<uint64_t, uint64_t> pk(const Ped& p) { return {p.a, p.b}; }
int g_part = 0, g_poseMenu = -1, g_placeMenu = -1, g_poseStepMenu = -1;
float g_rot[3] = {0, 0, 0};
using BoneSetFn = BOOL (*)(Ped, int, float, float, float);
using BoneClearFn = void (*)(Ped, int);
BoneSetFn boneSet() {
#if defined(_WIN32) && defined(_MSC_VER)
    static BoneSetFn f = reinterpret_cast<BoneSetFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "pedBoneRotationSet")));
    return f;
#else
    return nullptr;
#endif
}
BoneClearFn boneClear() {
#if defined(_WIN32) && defined(_MSC_VER)
    static BoneClearFn f = reinterpret_cast<BoneClearFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "pedBoneRotationClear")));
    return f;
#else
    return nullptr;
#endif
}
Ped poseTarget() { return many() ? Ped() : selected(); }
void loadPart() {
    const Ped p = poseTarget();
    const auto& pose = g_pose[pk(p)];
    const auto it = pose.find(g_part);
    const Turn t = it == pose.end() ? Turn{} : it->second;
    g_rot[0] = t.x, g_rot[1] = t.y, g_rot[2] = t.z;
}
void applyPart() {
    const Ped p = poseTarget();
    if (!game::exists(p) || g_part < 0 || g_part >= kPartCount) return;
    if (!boneSet()) return util::notify("Posing needs ViceHook 0.20.0 or newer (yours is %u.%u.%u). Close the game and run update.bat in the "
                                         "SolaceVI folder: it puts in a new ViceHook.", (getHookVersion() >> 16) & 255,
                                         (getHookVersion() >> 8) & 255, getHookVersion() & 255);
    if (cantPose(p)) return;
    const int tag = kParts[g_part].tag, alt = kParts[g_part].alt;
    auto& pose = g_pose[pk(p)];
    if (g_rot[0] == 0 && g_rot[1] == 0 && g_rot[2] == 0) {
        if (boneClear()) boneClear()(p, tag), alt ? boneClear()(p, alt) : void();
        pose.erase(g_part);
        return;
    }
    if (!boneSet()(p, tag, g_rot[0], g_rot[1], g_rot[2]) && !(alt && boneSet()(p, alt, g_rot[0], g_rot[1], g_rot[2]))) {
        util::log("director: pose: %s %04X not turned (no such bone, or 64 bones turned already)", kParts[g_part].name, tag);
        return util::notify("%s couldn't be turned on them (that body may not have it, or 64 parts are turned already).", kParts[g_part].name);
    }
    pose[g_part] = Turn{g_rot[0], g_rot[1], g_rot[2]};
}
// ---- 1.3.3 (Nate: "the joystick rotation can be reworked to not be so damn confusing ... it was rotating in weird
// directions"): Pose Live turns a part the way the stick is pushed on screen. Push right and the part's end goes right
// on screen, up and it goes up, the same for every part and both sides; LB / RB twist it about itself. Each frame the
// part's own axes are read from the game (its bone's position with an offset along each axis), the push is made a turn
// about a world axis (the part's direction crossed with the push), and that turn is put into the part's own X, Y, Z
// turn (ViceHook turns X, then Y, then Z about the bone's own axes, on top of the animation). Where the axes can't be
// read, the stick turns the part's own axes as 1.3.2 did.
struct V3 { float x, y, z; };
V3 v3(const Vector3& v) { return {v.x, v.y, v.z}; }
V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
V3 operator*(V3 a, float k) { return {a.x * k, a.y * k, a.z * k}; }
float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float len(V3 a) { return std::sqrt(dot(a, a)); }
V3 unit(V3 a) { const float l = len(a); return l > 1e-6f ? a * (1.f / l) : V3{0, 0, 0}; }
struct M3 { float m[3][3]; };
M3 mul(const M3& a, const M3& b) {
    M3 r{};
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.m[i][j] = a.m[i][0] * b.m[0][j] + a.m[i][1] * b.m[1][j] + a.m[i][2] * b.m[2][j];
    return r;
}
M3 axisAngle(V3 u, float rad) {  // about unit axis u
    const float c = std::cos(rad), s = std::sin(rad), t = 1 - c;
    return M3{{{t * u.x * u.x + c, t * u.x * u.y - s * u.z, t * u.x * u.z + s * u.y},
               {t * u.x * u.y + s * u.z, t * u.y * u.y + c, t * u.y * u.z - s * u.x},
               {t * u.x * u.z - s * u.y, t * u.y * u.z + s * u.x, t * u.z * u.z + c}}};
}
constexpr float kDeg = 3.14159265f / 180.f;
M3 eulerXYZ(float x, float y, float z) {  // X, then Y, then Z about the turning axes: Rx * Ry * Rz
    return mul(mul(axisAngle({1, 0, 0}, x * kDeg), axisAngle({0, 1, 0}, y * kDeg)), axisAngle({0, 0, 1}, z * kDeg));
}
void toEulerXYZ(const M3& r, float* out) {
    const float sb = std::max(-1.f, std::min(1.f, r.m[0][2]));
    out[1] = std::asin(sb) / kDeg;
    if (std::fabs(sb) < 0.9999f) {
        out[0] = std::atan2(-r.m[1][2], r.m[2][2]) / kDeg;
        out[2] = std::atan2(-r.m[0][1], r.m[0][0]) / kDeg;
    } else {  // straight up or down: the Z turn folded into X
        out[0] = std::atan2(r.m[2][1], r.m[1][1]) / kDeg;
        out[2] = 0.f;
    }
}
// Each part's end: the bone it points at (0: it carries on from the bone before it, BASE)
struct Tip { const char* tip; const char* base; };
const Tip kTips[] = {
    {nullptr, "SKEL_Neck1"}, {"SKEL_Head", nullptr}, {"SKEL_Neck1", nullptr}, {"SKEL_Spine5", nullptr}, {"SKEL_Spine3", nullptr},
    {"SKEL_Spine1", nullptr}, {"SKEL_Spine0", nullptr},
    {"SKEL_L_UpperArm", nullptr}, {"SKEL_L_Forearm", nullptr}, {"SKEL_L_Hand", nullptr}, {nullptr, "SKEL_L_Forearm"},
    {"SKEL_R_UpperArm", nullptr}, {"SKEL_R_Forearm", nullptr}, {"SKEL_R_Hand", nullptr}, {nullptr, "SKEL_R_Forearm"},
    {"SKEL_L_Calf", nullptr}, {"SKEL_L_Foot", nullptr}, {"SKEL_L_Toe0", "SKEL_L_Calf"},
    {"SKEL_R_Calf", nullptr}, {"SKEL_R_Foot", nullptr}, {"SKEL_R_Toe0", "SKEL_R_Calf"},
};
static_assert(sizeof(kTips) / sizeof(kTips[0]) == sizeof(kParts) / sizeof(kParts[0]), "a tip for each part");
bool boneAt(const Ped& p, int tag, V3 off, V3* out) {
    if (!tag) return false;
    const Vector3 r = PED::GET_PED_BONE_COORDS(p, tag, Vector3{off.x, off.y, off.z});
    const V3 v = v3(r);
    if (!std::isfinite(v.x + v.y + v.z) || (v.x == 0 && v.y == 0 && v.z == 0)) return false;
    *out = v;
    return true;
}
int g_screenState = 0;   // 1.3.3: 1 the stick works on screen, -1 the axes couldn't be read (the old way), 0 not tried
std::string g_screenWhy;
// The turn a push of (sx, sy) on screen and a twist tw make, put into g_rot. False: do it the old way.
bool turnOnScreen(const Ped& p, float sx, float sy, float tw, float degrees) {
    const PosePart& part = kParts[g_part];
    int tag = part.tag;
    V3 o{}, ex{}, ey{}, ez{};
    if (!boneAt(p, tag, {0, 0, 0}, &o) && !(part.alt && boneAt(p, tag = part.alt, {0, 0, 0}, &o))) {
        g_screenWhy = util::fmt("%s's bone can't be read", part.name);
        return false;
    }
    if (!boneAt(p, tag, {0.1f, 0, 0}, &ex) || !boneAt(p, tag, {0, 0.1f, 0}, &ey) || !boneAt(p, tag, {0, 0, 0.1f}, &ez)) {
        g_screenWhy = "the bone's axes can't be read";
        return false;
    }
    ex = (ex - o) * 10.f, ey = (ey - o) * 10.f, ez = (ez - o) * 10.f;  // the bone's own axes in the world
    if (std::fabs(len(ex) - 1.f) > 0.2f || std::fabs(len(ey) - 1.f) > 0.2f || std::fabs(dot(ex, ey)) > 0.2f || std::fabs(dot(ex, ez)) > 0.2f) {
        g_screenWhy = util::fmt("the axes read back wrong (%.2f %.2f %.2f, %.2f)", len(ex), len(ey), len(ez), dot(ex, ey));
        return false;
    }
    if (std::fabs(ez.z) > 0.9995f && std::fabs(ex.z) < 0.001f && std::fabs(ey.z) < 0.001f) {  // upright to the hair: the
        g_screenWhy = "the offsets come back in the world's axes, not the bone's";                // game read them as world ones
        return false;
    }
    ex = unit(ex), ey = unit(cross(ez, ex)), ez = unit(cross(ex, ey));
    // where the part points
    const Tip& t = kTips[g_part];
    V3 end{}, dir{};
    if (t.tip && boneAt(p, boneTag(t.tip), {0, 0, 0}, &end) && len(end - o) > 0.02f) dir = unit(end - o);
    else if (t.base && boneAt(p, boneTag(t.base), {0, 0, 0}, &end) && len(o - end) > 0.02f) dir = unit(o - end);
    else dir = ex;
    // the screen's right and up
    const V3 fwd = unit(v3(game::rotToDir(CAM::GET_FINAL_RENDERED_CAM_ROT(2))));
    V3 right = unit(V3{fwd.y, -fwd.x, 0.f});
    if (len(right) < 0.5f) right = {1, 0, 0};
    const V3 up = unit(cross(right, fwd));
    M3 turn{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
    bool any = false;
    const V3 push = right * sx + up * sy;
    if (len(push) > 0.01f) {
        const V3 axis = cross(dir, unit(push));
        if (len(axis) > 0.15f) {  // a push along the part itself moves nothing
            const V3 a = unit(axis);
            const V3 local{dot(a, ex), dot(a, ey), dot(a, ez)};  // the world axis in the bone's own axes
            turn = mul(turn, axisAngle(unit(local), degrees * std::min(1.f, len(push)) * kDeg));
            any = true;
        }
    }
    if (tw != 0.f) {
        const V3 local{dot(dir, ex), dot(dir, ey), dot(dir, ez)};
        turn = mul(turn, axisAngle(unit(local), -tw * degrees * kDeg));  // RB turns it clockwise as you look along it
        any = true;
    }
    if (!any) return true;
    toEulerXYZ(mul(eulerXYZ(g_rot[0], g_rot[1], g_rot[2]), turn), g_rot);
    return true;
}
void clearPose(const Ped& p) {
    if (boneClear() && game::exists(p)) boneClear()(p, 0);
    g_pose.erase(pk(p));
}
bool setPartOn(const Ped& p, int part, const Turn& t) {
    if (!boneSet() || part < 0 || part >= kPartCount) return false;
    return boneSet()(p, kParts[part].tag, t.x, t.y, t.z) || (kParts[part].alt && boneSet()(p, kParts[part].alt, t.x, t.y, t.z));
}

// ---- 1.3.3: speed of Pose Live and Move Live (Nate: "allow the player to adjust the sensitivity of the movement"), kept
// in the engine's folder (director.ini) -------------------------------------------------------------------------------
float g_poseSpeed = 1.f, g_moveSpeed = 1.f;
std::wstring iniPath() { return util::dataDir() + L"director.ini"; }
void loadSpeeds() {
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    g_poseSpeed = std::max(0.1f, std::min(4.f, ini.getf("pose_speed", 1.f)));
    g_moveSpeed = std::max(0.1f, std::min(4.f, ini.getf("move_speed", 1.f)));
}
void saveSpeeds() {
    util::Ini ini;
    ini.load(iniPath());
    ini.setf("pose_speed", g_poseSpeed);
    ini.setf("move_speed", g_moveSpeed);
    ini.saveSoon(iniPath(), "; SolaceVI: the Director's Pose Live and Move Live speeds");
}

// ---- 1.3.3: My Poses and My Scenes, files of the library (library\poses, library\scenes) like the outfits, so the
// desktop app shares them as codes (POSE1-, SCENE1-) and a code imported there shows here at once ------------------------
int g_posesMenu = -1, g_scenesMenu = -1, g_sceneMenu = -1;
std::wstring libDir(const wchar_t* sub) {
    std::wstring d = util::dataDir() + L"library\\";
    CreateDirectoryW(d.c_str(), nullptr);
    d += sub;
    d += L"\\";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}
bool readJson(const std::wstring& path, json::Value* out) {
    std::string text;
    for (const std::string& l : util::readLines(path)) text += l + "\n";
    return !text.empty() && json::parse(text, out) && out->type == json::Value::Object;
}
struct LibEntry { std::string name; std::wstring file; json::Value data; };
// The library's entries of TYPE ("pose" or "scene"), by name.
std::vector<LibEntry> listLib(const wchar_t* sub, const char* type) {
    std::vector<LibEntry> out;
    const std::wstring dir = libDir(sub);
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((dir + L"*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        json::Value v;
        if (!readJson(dir + fd.cFileName, &v) || v.s("type") != type) continue;
        const json::Value* d = v.get("data");
        if (!d || d->type != json::Value::Object) continue;
        out.push_back(LibEntry{v.s("name"), fd.cFileName, *d});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const LibEntry& a, const LibEntry& b) { return util::lower(a.name) < util::lower(b.name); });
    return out;
}
bool writeLib(const wchar_t* sub, const char* type, const std::string& name, json::Value data) {
    const std::wstring dir = libDir(sub);
    std::string slug;
    for (char c : util::lower(name)) slug += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-';
    while (slug.find("--") != std::string::npos) slug.erase(slug.find("--"), 1);
    if (slug.empty() || slug == "-") slug = type;
    std::wstring file = util::toWide(slug) + L".json";
    for (int n = 2; util::fileExists(dir + file); ++n) file = util::toWide(slug + "-" + std::to_string(n)) + L".json";
    json::Value v = json::Value::object();
    v.set("type", json::Value::string(type));
    v.set("format", json::Value::number(1));
    v.set("name", json::Value::string(name));
    v.set("data", std::move(data));
    v.set("created", json::Value::number(double(std::time(nullptr))));
    v.set("saved_by", json::Value::string("game"));
    return util::writeFile(dir + file, json::write(v));
}
// A pose as text, part by name (names, not places in the list, so a later list keeps every pose)
std::string poseText(const std::map<int, Turn>& pose) {
    std::string t;
    for (const auto& kv : pose)
        t += util::fmt("%s%s:%.1f,%.1f,%.1f", t.empty() ? "" : ";", kParts[kv.first].name, kv.second.x, kv.second.y, kv.second.z);
    return t;
}
std::map<int, Turn> poseOf(const std::string& text) {
    std::map<int, Turn> pose;
    for (const std::string& part : util::split(text, ';')) {
        const size_t c = part.find(':');
        if (c == std::string::npos) continue;
        const std::string name = part.substr(0, c);
        Turn t;
        if (sscanf(part.c_str() + c + 1, "%f,%f,%f", &t.x, &t.y, &t.z) != 3) continue;
        auto clamp = [](float v) { return std::isfinite(v) ? std::max(-180.f, std::min(180.f, v)) : 0.f; };
        t.x = clamp(t.x), t.y = clamp(t.y), t.z = clamp(t.z);
        for (int i = 0; i < kPartCount; ++i)
            if (name == kParts[i].name) pose[i] = t;
    }
    return pose;
}
void putPose(const Ped& p, const std::map<int, Turn>& pose) {
    clearPose(p);
    for (const auto& kv : pose)
        if (setPartOn(p, kv.first, kv.second)) g_pose[pk(p)][kv.first] = kv.second;
}

// ---- 1.3.3: Body Part Sizes (Nate: "i want everything to be customizable down the the small details"): a part's length
// and thickness on anyone, through ViceHook's bone transforms (pedBoneTransformSet, newer than 0.28.0: a bone's scale on
// top of its animation, the bones under it following). The scale goes along the bone (x, its length) and across it (y and
// z, its thickness); each sized bone's child is given the inverse, so a longer upper arm doesn't make the forearm and hand
// longer too. ADULTS ONLY, fixed in code: the head can only change a little and the limbs stay in adult proportions
// (the ranges below); do not widen them.
struct SizeBone { const char* name; const char* parent; };  // parent: the bone above it in this table, or null
const SizeBone kSizeBones[] = {
    {"SKEL_Neck1", nullptr}, {"SKEL_Neck2", "SKEL_Neck1"}, {"SKEL_Head", "SKEL_Neck2"},
    {"SKEL_Spine2", nullptr}, {"SKEL_Spine3", "SKEL_Spine2"}, {"SKEL_Spine5", nullptr}, {"SKEL_Spine6", "SKEL_Spine5"},
    {"SKEL_L_Clavicle", nullptr}, {"SKEL_L_UpperArm", "SKEL_L_Clavicle"}, {"SKEL_L_Forearm", "SKEL_L_UpperArm"}, {"SKEL_L_Hand", "SKEL_L_Forearm"},
    {"SKEL_R_Clavicle", nullptr}, {"SKEL_R_UpperArm", "SKEL_R_Clavicle"}, {"SKEL_R_Forearm", "SKEL_R_UpperArm"}, {"SKEL_R_Hand", "SKEL_R_Forearm"},
    {"SKEL_L_Thigh", nullptr}, {"SKEL_L_Calf", "SKEL_L_Thigh"}, {"SKEL_L_Foot", "SKEL_L_Calf"},
    {"SKEL_R_Thigh", nullptr}, {"SKEL_R_Calf", "SKEL_R_Thigh"}, {"SKEL_R_Foot", "SKEL_R_Calf"},
};
struct SizePart { const char* name; const char* left; const char* right; float lenLo, lenHi, thkLo, thkHi; const char* desc; };
const SizePart kSizeParts[] = {
    {"Head", "SKEL_Head", nullptr, 0.94f, 1.06f, 0.94f, 1.06f, "A little bigger or smaller, for adults only."},
    {"Neck", "SKEL_Neck1", nullptr, 0.8f, 1.3f, 0.75f, 1.5f, "Longer or shorter, thicker or thinner."},
    {"Chest", "SKEL_Spine5", nullptr, 0.85f, 1.2f, 0.75f, 1.4f, "The upper body: taller or shorter, broader or slimmer."},
    {"Belly", "SKEL_Spine2", nullptr, 0.85f, 1.2f, 0.75f, 1.5f, "The middle: longer or shorter, wider or slimmer."},
    {"Shoulders", "SKEL_L_Clavicle", "SKEL_R_Clavicle", 0.8f, 1.3f, 0.75f, 1.5f, "Wider or narrower shoulders."},
    {"Upper Arms", "SKEL_L_UpperArm", "SKEL_R_UpperArm", 0.8f, 1.3f, 0.6f, 1.8f, "Longer or shorter, bigger or slimmer."},
    {"Forearms", "SKEL_L_Forearm", "SKEL_R_Forearm", 0.8f, 1.3f, 0.6f, 1.8f, "Longer or shorter, bigger or slimmer."},
    {"Hands", "SKEL_L_Hand", "SKEL_R_Hand", 0.8f, 1.3f, 0.7f, 1.5f, "Longer or shorter hands and fingers, wider or narrower."},
    {"Thighs", "SKEL_L_Thigh", "SKEL_R_Thigh", 0.85f, 1.25f, 0.6f, 1.8f, "Longer or shorter, thicker or slimmer."},
    {"Lower Legs", "SKEL_L_Calf", "SKEL_R_Calf", 0.85f, 1.25f, 0.6f, 1.8f, "Longer or shorter, thicker or slimmer calves."},
    {"Feet", "SKEL_L_Foot", "SKEL_R_Foot", 0.8f, 1.3f, 0.7f, 1.5f, "Longer or shorter, wider or narrower feet."},
};
constexpr int kSizePartCount = int(sizeof(kSizeParts) / sizeof(kSizeParts[0]));
struct Size2 { float len = 1.f, thk = 1.f; };
std::map<std::pair<uint64_t, uint64_t>, std::map<std::string, Size2>> g_size;  // ped -> bone name -> its size
int g_sizeMenu = -1, g_sizePart = 0, g_sizeSide = 0;  // side: 0 both, 1 left, 2 right
void leadSizesKeep(const Ped& p);  // 1.3.4, below: the played lead's sizes kept for them (a load, a restore, a restart)
float g_len = 1.f, g_thk = 1.f;
using XfSetFn = BOOL (*)(Ped, int, float, float, float, float, float, float);
using XfClearFn = void (*)(Ped, int);
XfSetFn xfSet() {
#if defined(_WIN32) && defined(_MSC_VER)
    static XfSetFn f = reinterpret_cast<XfSetFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "pedBoneTransformSet")));
    return f;
#else
    return nullptr;
#endif
}
XfClearFn xfClear() {
#if defined(_WIN32) && defined(_MSC_VER)
    static XfClearFn f = reinterpret_cast<XfClearFn>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "pedBoneTransformClear")));
    return f;
#else
    return nullptr;
#endif
}
// Every bone of the table on P as its size asks, each child given the inverse of its parent's.
int applySizes(const Ped& p) {
    if (!xfSet() || !game::exists(p)) return -1;
    const auto& want = g_size[pk(p)];
    auto get = [&want](const char* b) { const auto it = b ? want.find(b) : want.end(); return it == want.end() ? Size2{} : it->second; };
    int refused = 0;
    for (const SizeBone& b : kSizeBones) {
        const Size2 me = get(b.name), up = get(b.parent);
        const float lx = me.len / up.len, ly = me.thk / up.thk;
        const int tag = boneTag(b.name);
        if (std::fabs(lx - 1.f) < 0.001f && std::fabs(ly - 1.f) < 0.001f) {
            if (xfClear()) xfClear()(p, tag);
            continue;
        }
        if (!xfSet()(p, tag, 0.f, 0.f, 0.f, lx, ly, ly)) {
            ++refused;
            util::log("director: sizes: %s (%04X) not changed to %.2f / %.2f (no such bone, or 64 bones changed already)", b.name, tag, lx, ly);
        }
    }
    return refused;
}
void clearSizes(const Ped& p) {
    if (xfClear() && game::exists(p)) xfClear()(p, 0);
    g_size.erase(pk(p));
    leadSizesKeep(p);
}
const char* sizeBoneOf(int part, int side) {
    const SizePart& sp = kSizeParts[part];
    return side == 2 && sp.right ? sp.right : sp.left;
}
void loadSize() {
    const Ped p = poseTarget();
    const auto& want = g_size[pk(p)];
    const auto it = want.find(sizeBoneOf(g_sizePart, g_sizeSide));
    const Size2 v = it == want.end() ? Size2{} : it->second;
    g_len = v.len, g_thk = v.thk;
}
void applySize() {
    const Ped p = poseTarget();
    if (!game::exists(p) || g_sizePart < 0 || g_sizePart >= kSizePartCount) return;
    if (!xfSet()) {
        const uint32_t v = getHookVersion();
#if defined(_WIN32) && defined(_MSC_VER)
        if (GetProcAddress(GetModuleHandleW(L"ViceHook.dll"), "vise_compat_vicehook_init"))  // the one that comes with VISE: no update of ours brings it
            return util::notify("Body Part Sizes needs VISE 1.0.0 or newer. Update VISE with its own installer, then start the game again.");
#endif
        return util::notify("Body Part Sizes needs ViceHook 0.28.1 or newer (yours is %u.%u.%u). Close the game and run update.bat "
                            "in the SolaceVI folder: it puts in a new ViceHook.", (v >> 16) & 255, (v >> 8) & 255, v & 255);
    }
    const SizePart& sp = kSizeParts[g_sizePart];
    g_len = std::max(sp.lenLo, std::min(sp.lenHi, g_len));
    g_thk = std::max(sp.thkLo, std::min(sp.thkHi, g_thk));
    auto& want = g_size[pk(p)];
    for (int k = 0; k < 2; ++k) {
        const char* b = k == 0 ? sp.left : sp.right;
        if (!b || (g_sizeSide == 1 && k == 1) || (g_sizeSide == 2 && k == 0 && sp.right)) continue;
        want[b] = Size2{g_len, g_thk};
    }
    if (applySizes(p) > 0) util::notify("Some of %s couldn't be changed on them (that body may not have it).", sp.name);
    leadSizesKeep(p);
}
void liveStart(bool move);
void mirrorPart() {
    const std::string n = kParts[g_part].name;
    const bool left = n.rfind("Left ", 0) == 0, right = n.rfind("Right ", 0) == 0;
    if (!left && !right) return util::notify("%s has no other side.", n.c_str());
    const std::string other = (left ? "Right " : "Left ") + n.substr(left ? 5 : 6);
    for (int i = 0; i < kPartCount; ++i)
        if (other == kParts[i].name) {
            const float x = g_rot[0], y = -g_rot[1], z = -g_rot[2];
            g_part = i;
            g_rot[0] = x, g_rot[1] = y, g_rot[2] = z;
            applyPart();
            return;
        }
}
void posePage(ui::Menu& m) {
    prune();
    if (many()) {
        m.info("Pick One Person", "Posing works on one person at a time: pick them in Who on the Director page.");
        return;
    }
    if (onFriend() && !hasFriend()) return void(m.info("Your Friend Isn't Here", "Pick them on the Friend page first."));
    const Ped p = poseTarget();
    // 1.3.3 (Nate: "set the pose and work from there"): the animation stays; the turns go on top of it
    m.info("Posing", util::fmt("Play an animation on %s first (sit, lean, dance) and build on it: every turn goes on top of "
           "it, and moving keeps it. Or Stop Animation for a standing start.", g_sel <= 0 ? "yourself" : selectedName().c_str()),
           [] { return selectedName(); });
    m.action("Pose Live (Pad or Keyboard)", "The menu closes and you pose them directly: pick a part with Left / Right and push "
             "the stick (W A S D) the way you want it to go. LB / RB (Q / E) twist it. B (Enter) when you're done.",
             [] { liveStart(false); });
    m.real("Pose Speed", &g_poseSpeed, 0.25f, 3.f, 0.25f, "%.2fx", "How fast Pose Live moves a part (1x: a quarter turn a second; "
           "LT / RT or - / = change it while you pose too). Kept for next time.", [] { saveSpeeds(); }).noSave();
    m.link("Step by Step", g_poseStepMenu, "One part at a time with rows: bend, twist and tilt in steps of 5 degrees, reset it, or "
           "mirror it to the other side.", [] { loadPart(); });
    m.action("Save This Pose...", "Keeps every turned part under a name, to put on anyone later (My Poses). The desktop app "
             "shares it as a code.", [p] {
        if (g_pose[pk(p)].empty()) return util::notify("Turn a part first: this pose has nothing turned yet.");
        ui::textInput("Name this pose:", "", [p](const std::string& s) {
            const std::string name = util::trim(s);
            if (name.empty()) return util::notify("Give it a name.");
            json::Value d = json::Value::object();
            d.set("v", json::Value::number(1));
            d.set("pose", json::Value::string(poseText(g_pose[pk(p)])));
            if (!writeLib(L"poses", "pose", name, std::move(d))) return util::notify("The pose couldn't be saved (the disk refused it).");
            util::toast("Pose \"%s\" saved", name.c_str());
        });
    });
    m.link("My Poses", g_posesMenu, "Your saved poses: pick one to put it on them.");
    if (!onFriend()) m.action("Copy This Pose to Everyone", "Every turned part of this person on everyone else in the scene (and not you).", [p] {
        if (!boneSet()) return;
        const auto pose = g_pose[pk(p)];
        int n = 0;
        for (const Actor& a : g_cast) {
            if (a.ped == p || !game::exists(a.ped)) continue;
            putPose(a.ped, pose);
            ++n;
        }
        util::toast("Pose copied to %d %s", n, n == 1 ? "person" : "people");
    });
    m.action("Reset Whole Pose", "Every part back to how the animation has it.", [p] {
        clearPose(p);
        if (isFriend(p) && !PED::IS_PED_USING_ANY_SCENARIO(p, FALSE)) pal::comeAlong();
        loadPart();
        ui::refresh();
    });
    m.action("Stop Animation", onFriend() ? "They're out of the animation and the pose, and come along again." : "They stop what they're doing and stand (your turns stay).", [] { stopAnim(); });
}
// 1.3.3 (Nate: "make sure director mode is simple to use and it looks simple"): the rows for one part, off the Pose page
void poseStepPage(ui::Menu& m) {
    prune();
    if (many()) return void(m.info("Pick One Person", "Posing works on one person at a time: pick them in Who on the Director page."));
    const Ped p = poseTarget();
    std::vector<std::string> names;
    for (const PosePart& x : kParts) names.push_back(x.name);
    m.list("Body Part", &g_part, names, "The part the rows below turn. Parts you've turned keep their turn.", [] { loadPart(); ui::refresh(); })
        .noSave()
        .val([p] { return g_pose[pk(p)].count(g_part) ? std::string("turned") : std::string(); });
    static const char* const kAxis[3] = {"Bend (X)", "Twist (Y)", "Tilt (Z)"};
    for (int a = 0; a < 3; ++a)
        m.real(kAxis[a], &g_rot[a], -180.f, 180.f, 5.f, "%.0f deg", "Turns the part about one of its own axes, in steps of 5 degrees. The "
               "axes point different ways on different parts: try each. The parts under it go with it.", [] { applyPart(); }).noSave();
    m.action("Reset This Part", "This part back to how the animation has it.", [] {
        g_rot[0] = g_rot[1] = g_rot[2] = 0;
        applyPart();
        ui::refresh();
    });
    m.action("Mirror to the Other Side", "The same turn on the other side (left to right or right to left).", [] { mirrorPart(); ui::refresh(); });
}
void posesPage(ui::Menu& m) {
    const auto list = listLib(L"poses", "pose");
    if (list.empty()) return void(m.info("No saved poses", "Pose someone, then Save This Pose. Codes from friends go in with the desktop app."));
    for (const LibEntry& e : list) {
        m.action(e.name, "Puts this pose on who you picked (Right: delete it).", [text = e.data.s("pose"), name = e.name] {
            if (many()) return util::notify("Pick one person in Who first.");
            if (!boneSet()) return util::notify("Posing needs ViceHook 0.20.0 or newer (yours is %u.%u.%u). Close the game and run update.bat in the "
                                         "SolaceVI folder: it puts in a new ViceHook.", (getHookVersion() >> 16) & 255,
                                         (getHookVersion() >> 8) & 255, getHookVersion() & 255);
            if (friendGone() || cantPose(poseTarget())) return;
            putPose(poseTarget(), poseOf(text));
            loadPart();
            util::toast("%s: %s", selectedName().c_str(), name.c_str());
        });
        m.items.back().onRight = [file = e.file, name = e.name] {
            DeleteFileW((libDir(L"poses") + file).c_str());
            util::toast("Pose \"%s\" deleted", name.c_str());
            ui::refresh();
        };
        m.items.back().rightHint = "Delete", m.written();
    }
}
void sizesPage(ui::Menu& m) {
    sceneOnly();
    if (many()) return void(m.info("Pick One Person", "Sizes work on one person at a time: pick them in Who on the Director page."));
    const Ped p = poseTarget();
    m.info("Body Part Sizes", util::fmt("Make %s parts longer or shorter, thicker or slimmer, one at a time. They stay while "
           "you play (saved with SP Characters).", g_sel <= 0 ? "your" : (selectedName() + "'s").c_str()), [] { return selectedName(); });
    std::vector<std::string> names;
    for (const SizePart& x : kSizeParts) names.push_back(x.name);
    m.list("Body Part", &g_sizePart, names, "The part the rows below change.", [] { loadSize(); ui::refresh(); }).noSave()
        .val([p] {
            const auto& w = g_size[pk(p)];
            return w.count(sizeBoneOf(g_sizePart, 1)) || (kSizeParts[g_sizePart].right && w.count(kSizeParts[g_sizePart].right))
                       ? std::string("changed") : std::string();
        });
    m.list("Side", &g_sizeSide, {"Both", "Left", "Right"}, "Both sides alike, or one side only.", [] { loadSize(); ui::refresh(); }).noSave();
    const SizePart& sp = kSizeParts[std::max(0, std::min(kSizePartCount - 1, g_sizePart))];  // each part's own adult range
    m.real("Length", &g_len, sp.lenLo, sp.lenHi, 0.02f, "%.2fx", "Longer or shorter (within adult proportions).", [] { applySize(); }).noSave();
    m.real("Thickness", &g_thk, sp.thkLo, sp.thkHi, 0.02f, "%.2fx", "Thicker or slimmer (within adult proportions).", [] { applySize(); }).noSave();
    m.action("Reset This Part", "This part back to its own size.", [] {
        g_len = g_thk = 1.f;
        applySize();
        ui::refresh();
    });
    m.action("Reset All Sizes", "Every part back to its own size.", [p] {
        clearSizes(p);
        loadSize();
        ui::refresh();
    });
}
void placePage(ui::Menu& m) {
    sceneOnly();
    m.action("Move Live (Pad or Keyboard)", "The easy way: the menu closes and you walk them into place. Left stick (W A S D) moves "
             "them, LB / RB (Q / E) turns them, LT / RT (Page Down / Up) lowers and raises them: onto a stool, into a chair. "
             "Their animation keeps playing.", [] { liveStart(true); });
    m.real("Move Speed", &g_moveSpeed, 0.25f, 3.f, 0.25f, "%.2fx", "How fast Move Live moves and turns them (d-pad Left / Right or - / = "
           "change it while you move them too). Kept for next time.", [] { saveSpeeds(); }).noSave();
    m.action("Bring to My Spot", "Puts them exactly where you stand, facing the way you face, and steps you aside. Walk to the bar "
             "stool or the chair, then press this.", [] {
        if (many()) return util::notify("Pick one person in Who first.");
        const Ped p = selected(), me = game::me();
        if (p == me || !game::exists(p)) return;
        const Vector3 c = game::coords(me);
        const float h = game::heading(me);
        Vector3 aside = c;
        aside.x += std::cos(h) * 1.0f, aside.y += std::sin(h) * 1.0f;
        game::teleport(me, aside);
        place(p, c);
        ENTITY::SET_ENTITY_HEADING(p, h);
    });
    m.action("Bring In Front of Me", "Puts them two metres in front of you, facing you (with everyone: side by side).", [] {
        const Ped me = game::me();
        int n = 0;
        for (const Target& t : targets()) {
            if (!game::exists(t.ped) || t.ped == me) continue;
            Vector3 pos;
            float h = 0;
            inFront(2.0f, &pos, &h);
            const float side = 0.8f * float((n + 1) / 2) * (n % 2 ? 1.f : -1.f);  // 0, right, left, further right...
            pos.x += std::cos(h) * side, pos.y += std::sin(h) * side;
            place(t.ped, pos);
            ENTITY::SET_ENTITY_HEADING(t.ped, h);
            ++n;
        }
    });
    m.action("Face Me", "Turns them toward you.", [] {
        const Ped me = game::me();
        for (const Target& t : targets()) {
            if (!game::exists(t.ped) || t.ped == me) continue;
            const Vector3 a = game::coords(t.ped), b = game::coords(me);
            ENTITY::SET_ENTITY_HEADING(t.ped, std::atan2(-(b.x - a.x), b.y - a.y));
        }
    });
    m.action("Face Where I Face", "Turns them the way you're facing.", [] {
        for (const Target& t : targets())
            if (game::exists(t.ped)) ENTITY::SET_ENTITY_HEADING(t.ped, game::heading(game::me()));
    });
    m.action("Hold Still / Let Go", "Freezes them exactly where they are (again to let them move).", [] {
        if (g_sel <= 0) return util::notify("You can't be frozen: pick someone in the scene.");
        for (const Target& t : targets()) {
            if (t.cast < 0 || !game::exists(t.ped)) continue;
            Actor& a = g_cast[size_t(t.cast)];
            a.frozen = !a.frozen;
            ENTITY::FREEZE_ENTITY_POSITION(t.ped, a.frozen ? TRUE : FALSE);
            if (!many()) util::toast("%s %s", a.name.c_str(), a.frozen ? "holds still" : "can move again");
        }
        if (many()) util::toast("Everyone in the scene held still or let go");
    });
    m.real("Step", &g_step, 0.05f, 2.0f, 0.05f, "%.2f m", "How far each Move row below moves them.").noSave();
    m.action("Move Forward", "One step the way they face.", [] { move(g_step, 0, 0); });
    m.action("Move Back", "One step back.", [] { move(-g_step, 0, 0); });
    m.action("Move Left", "One step to their left.", [] { move(0, -g_step, 0); });
    m.action("Move Right", "One step to their right.", [] { move(0, g_step, 0); });
    m.action("Move Up", "Up a step (onto a stool, a step, a bar top).", [] { move(0, 0, g_step); });
    m.action("Move Down", "Down a step.", [] { move(0, 0, -g_step); });
    m.action("Turn Left", "15 degrees to the left.", [] { turn(15.f); });
    m.action("Turn Right", "15 degrees to the right.", [] { turn(-15.f); });
}

// ---- 1.3.3: Scenes (Nate: "say someone has 4 people drinking at a bar. they can import the code and load the scene or
// spawn the scene infront of them"): everyone in the scene saved with who they are, where they stand (from where you
// stood, turned with you), what they wear, play and how they're posed and sized. Load Here puts the scene in front of
// you as it was around you; Go There takes you to the spot it was saved at and puts everyone exactly where they were.
std::string sizesText(const std::map<std::string, Size2>& w) {
    std::string t;
    for (const auto& kv : w) t += util::fmt("%s%s:%.3f,%.3f", t.empty() ? "" : ";", kv.first.c_str(), kv.second.len, kv.second.thk);
    return t;
}
std::map<std::string, Size2> sizesOf(const std::string& text) {
    std::map<std::string, Size2> w;
    for (const std::string& part : util::split(text, ';')) {
        const size_t c = part.find(':');
        if (c == std::string::npos) continue;
        const std::string bone = part.substr(0, c);
        Size2 v;
        if (sscanf(part.c_str() + c + 1, "%f,%f", &v.len, &v.thk) != 2 || !std::isfinite(v.len) || !std::isfinite(v.thk)) continue;
        for (const SizeBone& b : kSizeBones)
            if (bone == b.name) {
                // the same adult limits as the rows: a code can't go past them
                for (const SizePart& sp : kSizeParts)
                    if ((sp.left && bone == sp.left) || (sp.right && bone == sp.right))
                        v.len = std::max(sp.lenLo, std::min(sp.lenHi, v.len)), v.thk = std::max(sp.thkLo, std::min(sp.thkHi, v.thk));
                w[bone] = v;
            }
    }
    return w;
}
// 1.3.4 (Ednight: "the body sizes resets too"): Jason's and Lucia's Body Part Sizes were kept only on the ped they were
// set on, so a load, a restore that builds them afresh, a respawn or a restart lost them. They're kept per lead in
// director.ini now and put back on whatever ped the lead has (on a new ped at once, and every 15 s in case the game
// built theirs again).
std::map<std::string, Size2> g_leadSize[2];
bool g_leadSizeRead = false;
const char* leadSizeKey(int w) { return w == 1 ? "sizes_jason" : "sizes_lucia"; }
void leadSizesRead() {
    if (g_leadSizeRead) return;
    g_leadSizeRead = true;
    util::Ini ini;
    if (!ini.load(iniPath())) return;
    for (int w = 0; w < 2; ++w) g_leadSize[w] = sizesOf(ini.get(leadSizeKey(w)));
}
void leadSizesKeep(const Ped& p) {
    const int w = game::lead();
    if ((w != 0 && w != 1) || !(p == game::me())) return;
    leadSizesRead();
    const auto it = g_size.find(pk(p));
    g_leadSize[w] = it == g_size.end() ? std::map<std::string, Size2>{} : it->second;
    util::Ini ini;
    ini.load(iniPath());
    ini.set(leadSizeKey(w), sizesText(g_leadSize[w]));
    ini.saveSoon(iniPath(), "; SolaceVI: the Director's Pose Live and Move Live speeds, and Jason's and Lucia's Body Part Sizes");
}
std::string leadSizesTextNow() {
    const int w = game::lead();
    if (w != 0 && w != 1 && !session::story()) return "";
    const Ped me = game::me();
    const auto it = g_size.find(pk(me));
    if (w < 0) return it == g_size.end() ? "" : sizesText(it->second);  // 2.0.0 beta 5: a ped of your own: only on them, and in their save
    if (it != g_size.end()) return sizesText(it->second);
    leadSizesRead();
    return sizesText(g_leadSize[w]);
}
void putLeadSizesNow(const std::string& text) {
    const int w = game::lead();
    const Ped me = game::me();
    if ((w != 0 && w != 1 && !session::story()) || !game::exists(me)) return;
    g_size[pk(me)] = sizesOf(text);  // the same adult limits as the rows
    const int refused = xfSet() ? applySizes(me) : -1;
    leadSizesKeep(me);
    util::log("director: sizes: a body type's Body Part Sizes on %s (%zu bones%s)", w == 1 ? "Jason" : w == 0 ? "Lucia" : "your ped", g_size[pk(me)].size(),
              refused < 0 ? ", ViceHook too old to show them" : "");
}
void leadSizesTick(double now) {
    static double next = 0;
    static std::pair<uint64_t, uint64_t> last{0, 0};
    if (now < next) return;
    next = now + 1.0;
    const int w = game::lead();
    if ((w != 0 && w != 1) || !xfSet()) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    leadSizesRead();
    if (g_leadSize[w].empty()) return;
    static double again = 0;
    static int lastRefused = 0;
    const bool newPed = pk(me) != last;
    // the 15 s check only while every bone took its size (a body without one of the bones would log it every time)
    if (!newPed && (now < again || lastRefused > 0)) return;
    again = now + 15.0;
    last = pk(me);
    g_size[pk(me)] = g_leadSize[w];
    const int refused = applySizes(me);
    lastRefused = refused;
    if (newPed) util::log("director: sizes: %s's Body Part Sizes put back on their ped (%zu bones, %d refused)", w ? "Jason" : "Lucia", g_leadSize[w].size(), refused);
}
json::Value sceneNow() {
    const Ped me = game::me();
    const Vector3 o = game::coords(me);
    const float oh = game::heading(me), c = std::cos(-oh), sn = std::sin(-oh);
    json::Value d = json::Value::object(), spot = json::Value::object(), people = json::Value::array();
    d.set("v", json::Value::number(1));
    spot.set("x", json::Value::number(o.x)), spot.set("y", json::Value::number(o.y)), spot.set("z", json::Value::number(o.z));
    spot.set("h", json::Value::number(oh));
    d.set("spot", std::move(spot));
    for (const Actor& a : g_cast) {
        if (!game::exists(a.ped)) continue;
        const Vector3 p = game::coords(a.ped);
        const float dx = p.x - o.x, dy = p.y - o.y;
        json::Value x = json::Value::object();
        x.set("model", json::Value::string(util::fmt("%016llX", (unsigned long long)a.model)));
        x.set("name", json::Value::string(a.name));
        x.set("x", json::Value::number(dx * c - dy * sn));  // in your frame: turned with you
        x.set("y", json::Value::number(dx * sn + dy * c));
        x.set("z", json::Value::number(p.z - o.z));
        x.set("h", json::Value::number(game::heading(a.ped) - oh));
        if (a.frozen) x.set("frozen", json::Value::boolean(true));
        if (!a.outfit.empty()) x.set("outfit", json::Value::string(a.outfit));
        else if (a.look) x.set("look", json::Value::number(a.look));
        if (a.anim) {
            x.set("anim", json::Value::string(util::fmt("%08X", a.anim)));
            x.set("anim_name", json::Value::string(a.animName));
            x.set("seated", json::Value::boolean(a.animGroup == 1));
        }
        const auto pit = g_pose.find(pk(a.ped));
        if (pit != g_pose.end() && !pit->second.empty()) x.set("pose", json::Value::string(poseText(pit->second)));
        const auto sit = g_size.find(pk(a.ped));
        if (sit != g_size.end() && !sit->second.empty()) x.set("sizes", json::Value::string(sizesText(sit->second)));
        people.arr.push_back(std::move(x));
    }
    d.set("people", std::move(people));
    if (!weather::current().empty()) d.set("weather", json::Value::string(weather::current()));
    return d;
}
void loadScene(const json::Value& d, const std::string& name, bool goThere) {
    const auto& people = d.list("people");
    if (people.empty()) return util::notify("\"%s\" has nobody in it.", name.c_str());
    const json::Value* spot = d.get("spot");
    if (goThere && !spot) return util::notify("\"%s\" has no place saved: use Load Here.", name.c_str());
    removeAll();
    jobs::post("Loading the scene", [d, name, goThere] {
        const Ped me = game::me();
        const json::Value* spot = d.get("spot");
        Vector3 o = game::coords(me);
        float oh = game::heading(me);
        if (goThere) {
            o.x = float(spot->n("x")), o.y = float(spot->n("y")), o.z = float(spot->n("z")), oh = float(spot->n("h"));
            if (!std::isfinite(o.x) || !std::isfinite(o.y) || !std::isfinite(o.z)) return util::notify("\"%s\" has a broken place in it.", name.c_str());
            place(me, o);
            ENTITY::SET_ENTITY_HEADING(me, oh);
            WAIT(1500);  // the place's world loads around you
        } else {
            // Here: the scene a step further in front of you, so nobody stands where you are
            o.x -= std::sin(oh) * 1.5f, o.y += std::cos(oh) * 1.5f;
        }
        if (!d.s("weather").empty()) weather::applyName(d.s("weather"));
        const float c = std::cos(oh), sn = std::sin(oh);
        int made = 0, missing = 0;
        struct Later { Ped p; std::map<int, Turn> pose; std::map<std::string, Size2> sizes; };
        std::vector<Later> later;
        for (const json::Value& x : d.list("people")) {
            if (int(g_cast.size()) >= kMaxCast) break;
            const uint64_t key = std::strtoull(x.s("model").c_str(), nullptr, 16);
            const float lx = float(x.n("x")), ly = float(x.n("y")), lz = float(x.n("z")), lh = float(x.n("h"));
            if (!key || !std::isfinite(lx + ly + lz + lh) || std::fabs(lx) > 200 || std::fabs(ly) > 200 || std::fabs(lz) > 50) { ++missing; continue; }
            Vector3 pos{o.x + lx * c - ly * sn, o.y + lx * sn + ly * c, o.z + lz, 0.f};
            Ped p;
            if (!game::createPed(key, pos, oh + lh, &p)) { ++missing; continue; }
            ENTITY::SET_ENTITY_AS_MISSION_ENTITY(p, TRUE, TRUE);
            PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, TRUE);
            PED::SET_PED_KEEP_TASK(p, TRUE);
            TASK::TASK_STAND_STILL(p, -1);
            Actor a{p, key, x.s("name", "Someone")};
            g_cast.push_back(a);
            const std::string outfit = x.s("outfit");
            if (!outfit.empty()) {
                wardrobe::dressPed(p, outfit);
                if (Actor* q = actorOf(p)) q->outfit = outfit;
            } else if (const int look = int(x.n("look")); look > 0) {
                std::string why;
                const int n = looks::count(p, &why);
                if (n > 0) looks::wear(p, look % n, &why);
                if (Actor* q = actorOf(p)) q->look = look;
            }
            place(p, pos);
            ENTITY::SET_ENTITY_HEADING(p, oh + lh);
            if (boneSet()) putPose(p, poseOf(x.s("pose")));
            const auto sizes = sizesOf(x.s("sizes"));
            if (!sizes.empty()) g_size[pk(p)] = sizes, applySizes(p);
            const uint32_t anim = uint32_t(std::strtoul(x.s("anim").c_str(), nullptr, 16));
            if (anim) playOn(p, a.name, anim, x.s("anim_name", "the animation"), true, x.flag("seated"), x.flag("seated") ? 1 : 0, true);
            if (x.flag("frozen")) {
                ENTITY::FREEZE_ENTITY_POSITION(p, TRUE);
                if (Actor* q = actorOf(p)) q->frozen = true;
            }
            later.push_back({p, poseOf(x.s("pose")), sizes});
            ++made;
        }
        // a person just made may not have every bone ready yet: the pose and sizes go on once more a moment later, so
        // none of them is lost
        WAIT(500);
        for (const Later& l : later) {
            if (!game::exists(l.p)) continue;
            if (boneSet() && !l.pose.empty() && g_pose[pk(l.p)].size() < l.pose.size()) putPose(l.p, l.pose);
            if (!l.sizes.empty()) applySizes(l.p);
        }
        g_sel = 0;
        util::log("director: scene \"%s\" loaded %s: %d people, %d couldn't be made", name.c_str(), goThere ? "where it was saved" : "here", made, missing);
        if (missing) util::notify("\"%s\": %d of the people couldn't be made here.", name.c_str(), missing);
        else util::toast("\"%s\" is here: %d %s", name.c_str(), made, made == 1 ? "person" : "people");
        ui::refresh();
    });
}
LibEntry g_scene;  // the scene its page is about
void scenesPage(ui::Menu& m) {
    m.section("Save the one you've set up");
    m.action("Save This Scene...", "Everyone in your scene (who, where, outfit, animation, pose and sizes) under a name. The desktop "
             "app shares it as a code.", [] {
        prune();
        if (g_cast.empty()) return util::notify("Add someone to the scene first.");
        ui::textInput("Name this scene:", "", [](const std::string& s) {
            const std::string name = util::trim(s);
            if (name.empty()) return util::notify("Give it a name.");
            if (!writeLib(L"scenes", "scene", name, sceneNow())) return util::notify("The scene couldn't be saved (the disk refused it).");
            util::toast("Scene \"%s\" saved", name.c_str());
            ui::refresh();
        });
    });
    const auto list = listLib(L"scenes", "scene");
    m.section("Your scenes", "select one to load it");
    if (list.empty()) return void(m.info("No saved scenes", "Set a scene, then Save This Scene. Codes from friends go in with the desktop app."));
    for (const LibEntry& e : list)
        m.link(e.name, g_sceneMenu, util::fmt("%zu %s. Load it here or go where it was made.", e.data.list("people").size(),
               e.data.list("people").size() == 1 ? "person" : "people"), [e] { g_scene = e; }).written();
}
void scenePage(ui::Menu& m) {
    m.title = g_scene.name.empty() ? "Scene" : g_scene.name, m.asWritten = !g_scene.name.empty();
    m.action("Load Here", "The scene in front of you, everyone placed around you as they were around whoever saved it. Your scene "
             "now is cleared first.", [] { loadScene(g_scene.data, g_scene.name, false); });
    m.action("Go There", "Takes you to where the scene was made and puts everyone exactly where they were. Your scene now is "
             "cleared first.", [] { loadScene(g_scene.data, g_scene.name, true); });
    m.action("Delete This Scene", "Takes it out of My Scenes (and the desktop app).", [] {
        DeleteFileW((libDir(L"scenes") + g_scene.file).c_str());
        util::toast("Scene \"%s\" deleted", g_scene.name.c_str());
        ui::pop();
    });
}

// ---- Live mode (1.3.2, Nate: "a more efficient and better way to do it rather than 5 sliders moving x y z"): the menu
// closes and the pad or keyboard moves and poses the person picked directly, with a card that says which part and how.
//   Pose: d-pad Left / Right (Left / Right arrows) picks the part; the left stick (W A S D) bends and turns it; LB / RB
//         (Q / E) twist it; X (R) puts the part back; View / Back (M) mirrors it to the other side.
//   Move: the left stick (W A S D) moves them, LB / RB (Q / E) turn them, LT / RT (Page Down / Page Up) lower and raise.
//   Y (Tab) switches Pose and Move; d-pad Up / Down (Up / Down arrows) the person; L3 (Shift) held: fine steps;
//   B or A (Backspace, Enter, Esc): done, back to the Director.
bool g_live = false, g_liveMove = false;
double g_liveLast = 0;
WORD g_livePrev = 0;
std::string g_liveShown;
void liveHint() {
    const Ped p = selected();
    const auto& pose = g_pose[pk(p)];
    const auto it = pose.find(g_part);
    const Turn t = it == pose.end() ? Turn{} : it->second;
    const bool pad = omui::padInUse();
    // 1.3.3: short lines (the card is 420 wide): which part, its numbers and the speed first
    std::string title = g_liveMove ? util::fmt("Moving %s", selectedName().c_str())
                                   : util::fmt("Posing %s: %s", selectedName().c_str(), kParts[g_part].name);
    std::vector<std::string> lines;
    if (g_liveMove) {
        lines.push_back(util::fmt("Speed %.2gx", g_moveSpeed));
        lines.push_back(pad ? "Left stick: move   LB / RB: turn" : "W A S D: move   Q / E: turn");
        lines.push_back(pad ? "LT / RT: down / up" : "Page Down / Up: down / up");
        lines.push_back(pad ? "D-pad Left / Right: slower / faster" : "- / =: slower / faster");
        lines.push_back(onFriend() ? (pad ? "Y: pose them" : "Tab: pose them") : pad ? "Y: pose them   D-pad Up / Down: person" : "Tab: pose them   Up / Down: person");
    } else {
        (void)t;
        lines.push_back(util::fmt("Part %d of %d   Speed %.2gx", g_part + 1, kPartCount, g_poseSpeed));
        lines.push_back(pad ? "D-pad Left / Right: body part" : "Left / Right: body part");
        lines.push_back(g_screenState < 0 ? (pad ? "Left stick: bend and tilt   LB / RB: twist" : "W A S D: bend and tilt   Q / E: twist")
                                          : (pad ? "Left stick: move it the way you push   LB / RB: twist" : "W A S D: move it that way   Q / E: twist"));
        lines.push_back(pad ? "X: put back   View: mirror" : "R: put back   M: mirror");
        lines.push_back(pad ? "LT / RT: slower / faster" : "- / =: slower / faster");
        lines.push_back(onFriend() ? (pad ? "Y: move them" : "Tab: move them") : pad ? "Y: move them   D-pad Up / Down: person" : "Tab: move them   Up / Down: person");
    }
    lines.push_back(pad ? "L3 held: fine   B: done" : "Shift held: fine   Enter: done");
    std::string key = title;
    for (const std::string& l : lines) key += l;
    if (key == g_liveShown) return;
    g_liveShown = key;
    omui::hint(title, lines);
}
void liveStop(bool reopen) {
    g_live = false;
    g_liveShown.clear();
    omui::hint("");
    if (reopen) {
        ui::open();
        ui::push(g_poseMenu);
    }
}
bool g_keyWas[256] = {};
bool keyDown(int vk) {
#if defined(_WIN32) && defined(_MSC_VER)
    return vk > 0 && vk < 256 && (GetAsyncKeyState(vk) & 0x8000) != 0;
#else
    (void)vk;
    return false;
#endif
}
// down now and not on the last call for this key (each key asked once a frame)
bool keyPressed(int vk) {
    const bool d = keyDown(vk);
    const bool was = vk > 0 && vk < 256 && g_keyWas[vk];
    if (vk > 0 && vk < 256) g_keyWas[vk] = d;
    return d && !was;
}
void liveStart(bool move) {
    prune();
    if (many()) return util::notify("Pick one person in Who first: live posing works on one at a time.");
    if (friendGone() || cantPose(selected())) return;
    if (!move && !boneSet()) return util::notify("Posing needs ViceHook 0.20.0 or newer (yours is %u.%u.%u). Close the game and run update.bat in the "
                                         "SolaceVI folder: it puts in a new ViceHook.", (getHookVersion() >> 16) & 255,
                                         (getHookVersion() >> 8) & 255, getHookVersion() & 255);
    g_live = true, g_liveMove = move, g_liveLast = util::now(), g_livePrev = 0xFFFF;
    for (int vk = 1; vk < 256; ++vk) g_keyWas[vk] = keyDown(vk);  // the Enter that chose this row isn't a press in live mode
    loadPart();
    ui::close();
    liveHint();
}
}  // namespace

void tick(double now) {
    leadSizesTick(now);  // 1.3.4
    satTick(now);        // 2.0.0 beta 33
    if (!g_live) return;
    float u0 = 0, u1 = 0;
    if (omui::screenUsed(&u0, &u1)) return liveStop(false);  // the menu opened (its key): live mode ends
    prune();
    const Ped p = selected();
    if (many() || !game::exists(p) || (isFriend(p) && !pal::stay())) return liveStop(true);
    const float dt = float(std::max(0.0, std::min(0.1, now - g_liveLast)));
    g_liveLast = now;
    util::Pad pad{};
    const bool hasPad = util::padState(&pad);
    const WORD b = hasPad ? pad.buttons : 0;
    const WORD pressed = g_livePrev == 0xFFFF ? 0 : WORD(b & ~g_livePrev);  // nothing counts as pressed on the first frame
    g_livePrev = b;
    // each key's press read once this frame
    static const int kKeys[] = {'R', 'M', VK_TAB, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_RETURN, VK_BACK, VK_ESCAPE, 0xBD, 0xBB, 0x6D, 0x6B};
    std::map<int, bool> kp;
    for (int vk : kKeys) kp[vk] = keyPressed(vk);
    auto keyPressedNow = [&kp](int vk) { return kp[vk]; };
    pads::keepCameraPad(false);  // the game gets no pad buttons or left stick: the character stays put
    for (int vk : std::initializer_list<int>{'W', 'A', 'S', 'D', 'Q', 'E', 'R', 'M', VK_TAB, VK_LEFT, VK_RIGHT, VK_UP, VK_DOWN, VK_PRIOR, VK_NEXT, VK_RETURN, VK_BACK, VK_ESCAPE, 0xBD, 0xBB, 0x6D, 0x6B})
        pads::blockKey(vk);
    if ((pressed & (0x2000 | 0x1000)) || keyPressedNow(VK_BACK) || keyPressedNow(VK_RETURN) || keyPressedNow(VK_ESCAPE)) return liveStop(true);
    if ((pressed & 0x8000) || keyPressedNow(VK_TAB)) g_liveMove = !g_liveMove;
    if ((pressed & 0x0001) || keyPressedNow(VK_UP) || (pressed & 0x0002) || keyPressedNow(VK_DOWN)) {  // the next or previous person
        const int n = int(g_cast.size()) + 1;  // you, then the cast
        const int dir = ((pressed & 0x0002) || keyPressedNow(VK_DOWN)) ? 1 : -1;
        if (!onFriend()) g_sel = ((g_sel + dir) % n + n) % n;
        loadPart();
    }
    // 1.3.3: speed, live (Nate: "allow the player to adjust the sensitivity of the movement"): - / = on the keyboard; on the
    // pad LT / RT while posing (they lower and raise while moving), the d-pad Left / Right while moving
    {
        static bool trigWas[2] = {false, false};
        const bool lt = hasPad && pad.leftTrigger > 160, rt = hasPad && pad.rightTrigger > 160;
        int dir = 0;
        if (keyPressedNow(0xBD) || keyPressedNow(0x6D)) dir = -1;
        if (keyPressedNow(0xBB) || keyPressedNow(0x6B)) dir = 1;
        if (!g_liveMove && lt && !trigWas[0]) dir = -1;
        if (!g_liveMove && rt && !trigWas[1]) dir = 1;
        if (g_liveMove && (pressed & 0x0004)) dir = -1;
        if (g_liveMove && (pressed & 0x0008)) dir = 1;
        trigWas[0] = lt, trigWas[1] = rt;
        if (dir) {
            float& sp = g_liveMove ? g_moveSpeed : g_poseSpeed;
            sp = std::max(0.25f, std::min(3.f, sp + 0.25f * float(dir)));
            saveSpeeds();
        }
    }
    const Ped q = selected();
    const bool fine = (b & 0x0040) || keyDown(VK_SHIFT);
    const float k = fine ? 0.25f : 1.f;
    auto axis = [](SHORT v) { const float f = float(v) / 32767.f; return std::fabs(f) < 0.2f ? 0.f : f; };
    float sx = hasPad ? axis(pad.lx) : 0.f, sy = hasPad ? axis(pad.ly) : 0.f;
    if (keyDown('D')) sx = 1.f;
    if (keyDown('A')) sx = -1.f;
    if (keyDown('W')) sy = 1.f;
    if (keyDown('S')) sy = -1.f;
    const float tw = ((b & 0x0200) || keyDown('E') ? 1.f : 0.f) - ((b & 0x0100) || keyDown('Q') ? 1.f : 0.f);
    if (g_liveMove) {
        const float up = (hasPad ? float(pad.rightTrigger) / 255.f - float(pad.leftTrigger) / 255.f : 0.f) +
                         (keyDown(VK_PRIOR) ? 1.f : 0.f) - (keyDown(VK_NEXT) ? 1.f : 0.f);
        if (sx != 0 || sy != 0 || up != 0) {
            Vector3 c = game::coords(q);
            const float h = game::heading(q), step = 1.2f * k * g_moveSpeed * dt;
            c.x += (-std::sin(h) * sy + std::cos(h) * sx) * step;
            c.y += (std::cos(h) * sy + std::sin(h) * sx) * step;
            c.z += up * 0.6f * k * g_moveSpeed * dt;
            place(q, c);
            ENTITY::SET_ENTITY_HEADING(q, h);
        }
        if (tw != 0) ENTITY::SET_ENTITY_HEADING(q, game::heading(q) - tw * 1.6f * k * g_moveSpeed * dt);  // RB / E turns right
    } else {
        if ((pressed & 0x0008) || keyPressedNow(VK_RIGHT)) g_part = (g_part + 1) % kPartCount, loadPart();
        if ((pressed & 0x0004) || keyPressedNow(VK_LEFT)) g_part = (g_part + kPartCount - 1) % kPartCount, loadPart();
        if ((pressed & 0x4000) || keyPressedNow('R')) {
            g_rot[0] = g_rot[1] = g_rot[2] = 0;
            applyPart();
        }
        if ((pressed & 0x0020) || keyPressedNow('M')) mirrorPart();  // as the row does
        if (sx != 0 || sy != 0 || tw != 0) {
            const float rate = 90.f * k * g_poseSpeed * dt;
            const bool onScreen = g_screenState >= 0 && turnOnScreen(q, sx, sy, tw, rate);
            if (g_screenState == 0) {
                g_screenState = onScreen ? 1 : -1;
                util::log("director: pose live: the stick turns parts %s%s%s", onScreen ? "as pushed on screen" : "about their own axes (",
                          onScreen ? "" : g_screenWhy.c_str(), onScreen ? "" : ")");
            }
            if (!onScreen) {  // 1.3.2's way: the part's own axes
                auto wrap = [](float a) { return a > 180.f ? a - 360.f : a < -180.f ? a + 360.f : a; };
                g_rot[0] = wrap(g_rot[0] + sy * rate);
                g_rot[1] = wrap(g_rot[1] + tw * rate);
                g_rot[2] = wrap(g_rot[2] + sx * rate);
            }
            applyPart();
        }
    }
    liveHint();
}

namespace {
void rootPage(ui::Menu& m) {
    sceneOnly();
    std::vector<std::string> who = {"You"};
    for (const Actor& a : g_cast) who.push_back(a.name);
    who.push_back("Everyone in the Scene");
    who.push_back("Everyone and Me");
    // 2.0.1 (Jamie Cross): on top, and whoever is picked is the one Friend asks too
    m.list("Who", &g_sel, who, "Who the rows below work on, Friend too: you, someone in the scene, everyone in the scene, or everyone and you.").noSave();
    m.info("Scene", "The people you added. Each stays where you put them until you remove them or leave the area.",
           [] { return util::fmt("%zu", g_cast.size()); });
    m.link("Add a Person", g_people, "Anyone in the game: pick a group, then a person. They appear in front of you, facing you.", [] { g_asFriend = false; });
    if (!session::on()) {  // 2.0.0 beta 30 (Hanna, 30 Dec: "move friend to whos in the scene"); it was on Home in beta 29
        m.link("Friend", pal::page(), "Someone at your side: one of your saved peds, or the person next to you. They follow you, ride with you and help in a fight.").val([] { return pal::who(); });
        m.items.back().badge = ui::Badge::Early;
    }
    // 1.3.3 (Nate: "make it way easier to use"): the main things first, each a page of its own; the step-by-step moving
    // rows went to Place Them, behind Move Live
    m.link("Animation", g_anims, "Play one of the game's animations on them: sit, lean, drink, smoke, dance, work, talk on the phone...");
    m.link("Pose", g_poseMenu, "Bend and turn their head, back, arms, hands, legs and feet on top of their animation: sit them in a "
           "chair, cross their arms, anything. Pose Live does it with the pad or keyboard.", [] { loadPart(); });
    m.link("Place Them", g_placeMenu, "Move Live (walk them into place with the pad or keyboard), Bring to My Spot, face you, hold still, "
           "step by step.").markNew("1.3.3");
    m.link("Body Part Sizes", g_sizeMenu, "Longer or shorter, thicker or slimmer: head, neck, chest, belly, shoulders, arms, hands, legs "
           "and feet, on anyone.", [] { loadSize(); }).markNew("1.3.3");
    // 1.3.3 (Nate: "it shouldnt look cluttered"): Clothing, a saved outfit and Next Look on one page of their own
    m.link("Dress Them", g_dressMenu, "Every piece of clothing on them, one of your saved outfits, or their own next look.");
    m.link("Weather", g_weatherMenu, "Every weather the game has, kept as long as you like: sun, clouds, fog, rain, storms, snow "
           "falling. Saved with your scenes.").markNew("1.3.3");
    m.link("My Scenes", g_scenesMenu, "Save this scene, or load one: here in front of you, or where it was made. Share them as "
           "codes with the desktop app.").markNew("1.3.3");
    m.action("Remove This Person", "Takes them out of the scene (with everyone picked: everyone).", [] { removeSel(); });
    m.action("Remove Everyone", "Clears the scene.", [] { removeAll(); });
}
void dressPage(ui::Menu& m) {
    sceneOnly();
    // 1.3.9 (Hanna, in Nate's picture: with Who on You, Clothing opened Lucia's own Wardrobe and nothing said so; she thought
    // she was dressing someone in the scene): Who is here too, and the page and Clothing say whose clothes change
    {
        std::vector<std::string> who = {"You"};
        for (const Actor& a : g_cast) who.push_back(a.name);
        who.push_back("Everyone in the Scene");
        who.push_back("Everyone and Me");
        m.list("Who", &g_sel, who, "Whose clothes the rows below change. You: your own character, in your own Wardrobe.").noSave();
        if (g_cast.empty())
            m.link("Add a Person", g_people, "Nobody is in the scene yet: add someone to dress them. Until then, these rows dress you.", [] { g_asFriend = false; });
    }
    m.title = g_sel == 0 ? std::string("Dress Them: You") : many() ? std::string("Dress Them: Everyone") : "Dress " + selectedName();
    // 1.3.2 (Nate: "add clothing stuff in director aswell that applys to whoevers selected. but it cant be all"): the
    // Wardrobe's pages on the one person picked (for you: your own Wardrobe). Not with everyone picked.
    m.action(g_sel == 0 ? "Clothing (Your Own Wardrobe)" : "Clothing",
             g_sel == 0 ? "You're picked in Who, so this opens your own character's Wardrobe. Pick someone in Who to dress them instead."
                        : "Every piece of clothing, hair and accessory, put on the one person picked in Who (not everyone at once).", [] {
        if (many()) return util::notify("Clothing works on one person at a time: pick them in Who.");
        const Ped p = selected();
        if (!game::exists(p)) return;
        if (p == game::me()) { if (wardrobe::menuId() >= 0) ui::push(wardrobe::menuId()); return; }
        wardrobe::pedClothingFor(p, selectedName());
        ui::push(wardrobe::pedClothingMenu());
    }).markNew("1.3.2");
    // 1.3.3 (Jamie Cross: an undressed man in the scene has "the ken-doll effect"): a try, for grown men only
    if (g_sel > 0 && !many() && sexOf(selected()) == 'm')
        m.action("His Anatomy (Try)", "Undressed men the game makes have no anatomy. This tries the body layers a nudist man "
                 "has and he lacks. Grown men only. If nothing shows, the game log says what was tried.", [] {
            const Ped p = selected();
            const std::string who = selectedName();
            jobs::post("Trying his anatomy", [p, who] {
                std::string why;
                const int n = faces::anatomyOn(p, who, &why);
                if (n > 0) util::toast("%s: %d body %s put on", who.c_str(), n, n == 1 ? "layer" : "layers");
                else util::notify("%s: nothing went on (%s).", who.c_str(), why.empty() ? "the game didn't take them" : why.c_str());
            });
        }).markNew("1.3.3");
    // 1.3.3 (Hanna: the Makeup page's pieces are "not for the body" of anyone but Lucia): the catalog's makeup is made for
    // Jason's and Lucia's faces; this puts another person's makeup on them, made for their face
    if (g_sel > 0 && !many() && game::exists(selected()))
        m.link("Makeup From Someone", faces::makeupPeoplePage(), "Another person's makeup on them: lipstick, eyeshadow, eyeliner, "
               "blush. Pick someone with a similar face (a woman for a woman).", [] {
            const Ped p = selected();
            faces::makeupPageFor(p, selectedName(), sexOf(p) == 'm' ? 0 : 1);
        }).markNew("1.3.3");
    m.link("Dress in a Saved Outfit", g_outfits, "One of SP Outfits on them: its clothes and accessories (their face, body and hair stay).");
    m.action("Next Look", "Their own next outfit, as the game dresses them.", [] {
        if (g_sel <= 0) return util::notify("Pick someone in the scene first.");
        for (const Target& t : targets()) {
            if (t.cast < 0) continue;
            Actor& a = g_cast[size_t(t.cast)];
            const Ped p = a.ped;
            const int idx = ++a.look;
            a.outfit.clear();
            const bool quiet = many();
            jobs::post("Changing their look", [p, idx, quiet] {
                std::string why;
                const int n = looks::count(p, &why);
                if (n <= 0) { if (!quiet) util::notify("They have no other looks."); return; }
                looks::wear(p, idx % n, &why);
            });
        }
    });
}
void peoplePage(ui::Menu& m) {
    m.title = g_asFriend ? "Anyone in the Game" : "Add a Person";
    m.action("Search by Name...", "Type part of a name: bartender, Cal, Boobie, police...", [] {
        ui::textInput("Search people:", g_search, [](const std::string& s) {
            g_search = util::trim(s);
            g_peopleCat.clear();
            if (!g_search.empty()) ui::push(g_peopleList);
        });
    });
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (g_asFriend && std::none_of(c.items.begin(), c.items.end(), [](int i) { return wearlook::grownBody(models::list(models::PEDS)[size_t(i)].key) != 0; })) continue;
        m.link(g_asFriend ? faces::groupLabel(c.name) : c.name, g_peopleList, "Everyone in this group.", [n = c.name] { g_peopleCat = n, g_search.clear(); });
    }
}
void peopleList(ui::Menu& m) {
    m.title = !g_search.empty() ? "\"" + g_search + "\"" : g_asFriend ? faces::groupLabel(g_peopleCat) : g_peopleCat;
    const std::string q = util::lower(g_search);
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if (q.empty() && c.name != g_peopleCat) continue;
        for (int i : c.items) {
            const models::Model& md = models::list(models::PEDS)[size_t(i)];
            if (md.state < 0 || (g_asFriend && !wearlook::grownBody(md.key))) continue;
            const std::string shown = faces::personLabel(md.name);
            if (!q.empty() && util::lower(shown).find(q) == std::string::npos && util::lower(md.name).find(q) == std::string::npos) continue;
            rows.emplace_back(shown, md.key);
        }
    }
    std::sort(rows.begin(), rows.end());
    rows.erase(std::unique(rows.begin(), rows.end()), rows.end());
    for (const auto& r : rows) {
        if (g_asFriend) m.action(r.first, "They come along with you.", [key = r.second, name = r.first] { pal::pickPerson(key, name); });
        else m.action(r.first, "Adds them to the scene, in front of you.", [key = r.second, name = r.first] { add(key, name); });
    }
    if (rows.empty()) m.info("Nobody found", "Try part of the name.");
}
void animsPage(ui::Menu& m) {
    if (onFriend()) {  // from the Friend page: on them, or on the two of you
        static int both = 0;
        both = g_sel == friendAndMeIdx() ? 1 : 0;
        m.list("Who", &both, {hasFriend() ? pal::who() : std::string("Your friend"), "Both of You"}, "Who the animations go on.", [] { g_sel = both ? friendAndMeIdx() : friendIdx(); ui::refresh(); }).noSave();
        m.items.back().icon = "person";
    }
    // 1.3.3: the animation's own options here, with the animations (the Director's first page stays short)
    m.toggle("Play Where They Stand", &g_atPosition, "On: the animation plays exactly where they are, and one for a chair at a chair's height, ready "
             "to be moved onto it. Off: they take the seat next to them, and may step to a bar to lean on it.");
    m.action("Stop Animation", onFriend() ? "They stop and come along again." : "They stop and stand.", [] { stopAnim(); });
    // 2.0.0 beta 4 (Nate: "an emote wheel, sort of like Fortnite")
    m.link("Emote Wheel", emotes::page(), "Your favorite animations, on a wheel you open while you play. Press Right on any animation to add it.")
        .val([] { return util::fmt("%zu", emotes::all().size()); });
    m.items.back().icon = "star";
    for (int g = 0; g < kGroupCount; ++g)
        m.link(kGroups[g], g_animList, "The animations in this group.", [g] { g_animGroup = g; });
}
void animList(ui::Menu& m) {
    m.title = g_animGroup >= 0 && g_animGroup < kGroupCount ? kGroups[g_animGroup] : "Animations";
    for (int i = 0; i < kAnimCount; ++i) {
        if (kAnims[i].group != g_animGroup) continue;
        m.action(kAnims[i].name, "Plays on who you picked. Press Right to put it on your emote wheel, or take it off.", [h = kAnims[i].hash, n = std::string(kAnims[i].name), g = kAnims[i].group] { play(h, n, g); });
        emotes::starRow(m, kAnims[i].hash, kAnims[i].group, kAnims[i].name);
    }
}
void outfitsPage(ui::Menu& m) {
    const auto list = library::outfitList();
    if (list.empty()) return void(m.info("No saved outfits", "Save some in SP Outfits first."));
    for (const auto& o : list)
        m.action(o.first, "Puts its clothes and accessories on who you picked.", [name = o.first, data = o.second] {
          for (const Target& t : targets()) {
            const Ped p = t.ped;
            if (!game::exists(p)) continue;
            if (p == game::me()) { if (!many()) util::notify("For yourself, use %s > %s > Wear.", library::outfitsName(), name.c_str()); continue; }
            jobs::post("Dressing them", [p, name, data] {
                const int left = wardrobe::dressPed(p, data);
                if (Actor* a = actorOf(p)) a->outfit = data;
                if (left == -2) util::notify("\"%s\" has no clothes to put on someone.", name.c_str());
                else if (left > 0) util::notify("\"%s\" on them: %d pieces didn't fit their body.", name.c_str(), left);
                else util::toast("They're wearing \"%s\"", name.c_str());
            });
          }
        });
}
}  // namespace

int page() {
    if (g_root >= 0) return g_root;
    g_root = ui::create("Director", "director");
    g_people = ui::create("Add a Person", "director_people");
    g_peopleList = ui::create("People", "director_people_list");
    g_anims = ui::create("Animation", "director_anims");
    g_animList = ui::create("Animations", "director_anim_list");
    g_outfits = ui::create("Dress in a Saved Outfit", "director_outfits");
    g_poseStepMenu = ui::create("Step by Step", "director_pose_step");
    ui::get(g_poseStepMenu).remember = false;
    ui::get(g_poseStepMenu).rebuild = [](ui::Menu& m) { poseStepPage(m); };
    g_poseMenu = ui::create("Pose", "director_pose");
    ui::get(g_poseMenu).remember = false;
    ui::get(g_poseMenu).rebuild = [](ui::Menu& m) { posePage(m); };
    g_dressMenu = ui::create("Dress Them", "director_dress");
    ui::get(g_dressMenu).remember = false;
    ui::get(g_dressMenu).rebuild = [](ui::Menu& m) { dressPage(m); };
    g_weatherMenu = ui::create("Weather", "weather");  // 1.3.3 (Nate: "add weather to our menu aswell")
    weather::addItems(g_weatherMenu);
    g_scenesMenu = ui::create("My Scenes", "director_scenes");
    ui::get(g_scenesMenu).remember = false;
    ui::get(g_scenesMenu).rebuild = [](ui::Menu& m) { scenesPage(m); };
    g_sceneMenu = ui::create("Scene", "director_scene");
    ui::get(g_sceneMenu).remember = false;
    ui::get(g_sceneMenu).rebuild = [](ui::Menu& m) { scenePage(m); };
    g_posesMenu = ui::create("My Poses", "director_poses");
    ui::get(g_posesMenu).remember = false;
    ui::get(g_posesMenu).rebuild = [](ui::Menu& m) { posesPage(m); };
    g_placeMenu = ui::create("Place Them", "director_place");
    ui::get(g_placeMenu).remember = false;
    ui::get(g_placeMenu).rebuild = [](ui::Menu& m) { placePage(m); };
    g_sizeMenu = ui::create("Body Part Sizes", "director_sizes");
    ui::get(g_sizeMenu).remember = false;
    ui::get(g_sizeMenu).rebuild = [](ui::Menu& m) { sizesPage(m); };
    loadSpeeds();
    ui::get(g_peopleList).remember = ui::get(g_animList).remember = false;
    ui::get(g_root).rebuild = [](ui::Menu& m) { rootPage(m); };
    ui::get(g_people).rebuild = [](ui::Menu& m) { peoplePage(m); };
    ui::get(g_peopleList).rebuild = [](ui::Menu& m) { peopleList(m); };
    ui::get(g_anims).rebuild = [](ui::Menu& m) { animsPage(m); };
    ui::get(g_animList).rebuild = [](ui::Menu& m) { animList(m); };
    ui::get(g_outfits).rebuild = [](ui::Menu& m) { outfitsPage(m); };
    return g_root;
}

int friendAnims() { return page(), g_anims; }
int friendPose() { return page(), g_poseMenu; }
void pickFriend() {
    if (!onFriend()) g_before = g_sel > 0 && !many() ? selected() : Ped{};
    g_sel = friendIdx(), loadPart();
}
bool workingOn(Ped* ped, std::string* name) {
    const int at = onFriend() ? beforeIdx() : g_sel;
    if (at < 1 || at > int(g_cast.size()) || !game::exists(g_cast[size_t(at - 1)].ped)) return false;
    if (ped) *ped = g_cast[size_t(at - 1)].ped;
    if (name) *name = g_cast[size_t(at - 1)].name;
    return true;
}
int friendPeople() { return page(), g_people; }
void pickPeople() { g_asFriend = true; }
void leaveScene(const Ped& p) {
    for (size_t i = 0; i < g_cast.size(); ++i) {
        if (!(g_cast[i].ped == p)) continue;
        clearPose(p);
        if (g_cast[i].frozen) ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        PED::SET_BLOCKING_OF_NON_TEMPORARY_EVENTS(p, FALSE), PED::SET_PED_KEEP_TASK(p, FALSE);  // (add)
        g_cast.erase(g_cast.begin() + long(i));
        g_sel = 0;
        return util::log("director: someone of the scene is your friend now: %zu left in it", g_cast.size());
    }
}
int sizesPage() { return page(), g_sizeMenu; }
int weatherPage() { return page(), g_weatherMenu; }
void pickMe() { g_sel = 0, loadSize(); }
bool animation(uint32_t hash, int* group, std::string* name) {
    for (const AnimEntry& a : kAnims)
        if (a.hash == hash) return *group = a.group, *name = a.name, true;
    return false;
}
void playOnMe(uint32_t hash) {
    int group = 0;
    std::string name;
    if (!animation(hash, &group, &name)) return util::notify("This version doesn't have that animation any more.");
    playOn(game::me(), "You", hash, name, false, sitsOrLies(group, name), group);
}
void playOnFriend(uint32_t hash, const char* what) { if (hasFriend()) playOn(pal::out(), pal::who(), hash, what, false, false, 0); }
void stopMe() {
    const Ped p = game::me();
    if (game::exists(p)) TASK::CLEAR_PED_TASKS(p, TRUE, FALSE);
}
char mySex() { return sexOf(game::me()); }
bool live() { return g_live; }
std::string leadSizesText() { return leadSizesTextNow(); }
void putLeadSizes(const std::string& text) { putLeadSizesNow(text); }
// 2.0.0 beta 29: Body Part Sizes of a save on a friend (friend.cpp), and forgotten again
void giveSizes(const Ped& p, const std::string& text) {
    if (p == game::me() || !game::exists(p)) return;
    const auto want = sizesOf(text);
    if (want.empty()) return;
    g_size[pk(p)] = want;
    applySizes(p);
}
void dropPose(const Ped& p) { if (!(p == game::me()) && g_pose.count(pk(p))) clearPose(p); }
void dropSizes(const Ped& p) { if (!(p == game::me())) g_size.erase(pk(p)); }

void shutdown() {
    g_sat.clear();
    // the scene's people are the game's mission entities: they're left to the game (it clears them when you leave)
    g_cast.clear();
}

}  // namespace director
