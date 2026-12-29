// Outfit & Body Manager 2.0.0 beta - Solace Hair Salon and Solace Tattoo Parlor: a visit's part of it. See salon.h; the logic is in salon_views.cpp.
//
// The chair: made where you stand, in the dark. How high its seat is and which way it faces isn't written anywhere we can read, so it's felt for:
// probes straight down onto it. You're put on it by where your hips are, not by where the clip says you are, so it fits every body. An object a
// mod makes is in no save, and goes with the game when that stops; ours also goes when the visit ends however it ends, when the menu is reloaded
// and when a save is loaded meanwhile (clear()). When there's no chair to be had you stand, as in the clothing studio, and the log says why.
//
// Nothing in here changes anybody for good before keep(): until then it's a look, as with the menu's own Preview While Browsing.
#include "salon.h"

#include "engine.h"
#include "studio.h"
#include "studio_page.h"
#include "studio_pieces.h"

#include <algorithm>
#include <atomic>
#include <map>
#include <mutex>
#include <set>

namespace studio {
namespace salon {
#ifdef OBM_TEST
World world;
int blocked = 0;
#endif
namespace {
constexpr float kFloor = 1.027f;                                      // from the floor to where a standing person's position is
constexpr int kPelvis = 56200, kNeck = 14283, kHead = 21030, kThighL = 65478, kThighR = 6884, kCalfL = 55120, kCalfR = 43312;
struct Clip { const char* dict; const char* clip; };
constexpr Clip kSit[2] = {{"ambient@scenarios@itemuse@sit@armchair@bhandonarmrest@female_a@average@base", "base"},
                          {"ambient@scenarios@itemuse@sit@armchair@lhandonlthigh@relbowonarmrest@male_a@average@base", "base"}};
constexpr Clip kLie[2] = {{"ambient@scenarios@lying@beachchair@flat@sunbathe@facedown@female_a@average@base", "base"},
                          {"ambient@scenarios@lying@beachchair@flat@sunbathe@facedown@male_a@average@base", "base"}};
struct Model { const char* name; uint64_t key; };
constexpr Model kChairs[2][2] = {{{"prop_am_chair_hair_01a", 0x7D9D869ABD9E198Eull}, {"prop_am_chair_barber_01a", 0xC219AE313022EC1Dull}},   // for a woman, for a man
                                 {{"prop_am_chair_barber_01a", 0xC219AE313022EC1Dull}, {"prop_am_chair_hair_01a", 0x7D9D869ABD9E198Eull}}};
constexpr Model kInkChairs[2] = {{"prop_am_chair_tattoo_01a", 0x0D1924E4F4E2B221ull}, {"prop_am_chair_tattoo_02a", 0x5DF4C3E5E248593Eull}};
constexpr Model kTable = {"prop_am_table_massage_01a", 0xAE7A7615736DEFFBull};

struct Thing {                                                         // a chair or a table of ours
    Object o;
    const char* name = "";
    Seat seat;
    Vector3 at{};                                                      // where it stands
    float heading = 0;
    bool seen = false;
    bool there() const { return !(o == Object{}) && seat.ok; }
};
enum class Pose { Stands, Sits, Lies };

struct State {
    Kind kind = Kind::None;
    bool over = false;                                                 // standReal is done with it
    bool real = false, bare = false;                                   // on the game's own page; what's in the way of hair is off
    std::set<uint32_t> sections;                                       // that page's, by number
    std::vector<Good> others;                                          // what the game has on its shelves and we don't know by name
    std::vector<wardrobe::Owned> had;                                  // of them in the game's save, besides the wardrobe
    Thing stool;
    int pins[2] = {0, 0};
    Shelves shelves;
    std::map<uint32_t, const Good*> by;
    Ped ped;
    bool male = false, up = false, ready = false;                      // up: they're in the picture; ready: they can be, once the page is there
    double upAt = 0;
    Vector3 spot{};                                                    // where they stood, and facing
    float heading = 0;
    std::vector<metaped::Worn> first, base, have;                      // as they came (for the salon undressed); with what's picked; as they are now
    std::vector<uint32_t> picks;                                       // in order, by stand-in
    uint32_t at = 0, shown = 0, not_ = 0, slot = 0, aheadOf = 0;                    // highlighted; on for a look; just taken off again; where the last one went
    std::string list;                                                  // which list the one that's on is of
    double since = 0, lookAt = 0;
    int mends = 0, looked = 0, failed = 0;
    Thing chair, table;
    std::string dict;                                                  // the clip's file that's asked for
    Pose pose = Pose::Stands, want = Pose::Stands;
    double posedAt = 0, playAt = 0;
    int replayed = 0;
    bool placed = false;
    Vector3 body{};                                                    // where they're put so that their hips are on the seat
    float turn = 0;
    View view;
    float round = 0, zoom = 1;                                         // the stick and the triggers
};
State g;
const wchar_t* const kLeftFile = L"studio_chair.txt";                  // what's put down now: for after a reload of the menu in the middle of a visit

bool lentOne() { return game::lent(); }
#ifdef OBM_TEST
bool fake() { return bool(world.make); }
#else
constexpr bool fake() { return false; }
#endif
Vector3 bone(const Ped& p, int which) {
#ifdef OBM_TEST
    if (fake()) return world.bone ? world.bone(p, which) : Vector3{};
#endif
    return PED::GET_PED_BONE_COORDS(p, which, Vector3{});
}
bool nothingAt(Vector3 v) { return v.x == 0.f && v.y == 0.f; }
bool hit(Vector3 from, Vector3 to, const Ped& but, Vector3* at) {
#ifdef OBM_TEST
    if (fake()) return world.hit(from, to, at);
#endif
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, 16, but, 7);  // objects only
    alignas(16) uint64_t yes[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, yes, end, normal, ent, FALSE) != 2 || !(yes[0] & 0xFF)) return false;  // GET_SHAPE_TEST_RESULT
    memcpy(at, end, sizeof *at);
    return true;
}
// Where a thing stands and whether it's seen. Out of sight it's also not in anybody's way.
void put(Thing& t, bool seen) {
    t.seen = seen;
    const Vector3 at = seen ? t.at : game::vec(t.at.x, t.at.y, t.at.z - 6.f);
#ifdef OBM_TEST
    if (fake()) return void(world.put && (world.put(t.o, at, t.heading, seen), true));
#endif
    if (!game::exists(t.o)) return;
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(t.o, at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(t.o, t.heading);
    ENTITY::SET_ENTITY_VISIBLE(t.o, seen ? TRUE : FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(t.o, TRUE);
}
void noted();
void gone(Thing& t) {
    if (!(t.o == Object{})) {
#ifdef OBM_TEST
        if (fake()) world.gone(t.o);
        else
#endif
        if (game::exists(t.o)) {  // (the game may take a frame or two over it. One it keeps all the same is out of sight and under the ground)
            Entity e = t.o;
            int n = 0;
            for (; !game::deleteEntity(e) && n < 5; ++n) WAIT(0);
            const bool ok = !game::exists(t.o);
            if (!ok) t.at.z -= 60.f, put(t, false), ENTITY::SET_ENTITY_COLLISION(t.o, FALSE, FALSE, FALSE);
            util::log("salon: %s is gone again: %s", t.name, ok ? n ? util::fmt("after %d frames", n).c_str() : "at once" : "no, the game keeps it: out of sight");
        }
    }
    t = Thing{};
    noted();
}
void noted() {
    std::string s;
    for (const Thing* t : {&g.chair, &g.table, &g.stool})
        if (!(t->o == Object{})) s += util::fmt("%016llX %016llX %s\n", (unsigned long long)t->o.a, (unsigned long long)t->o.b, util::gameSessionId().c_str());
    if (s.empty()) DeleteFileW((util::dataDir() + kLeftFile).c_str());
    else util::writeFile(util::dataDir() + kLeftFile, s);
}
bool make(Thing& t, const Model& m, bool table) {
    t = Thing{};
    t.name = m.name;
    t.at = game::vec(g.spot.x, g.spot.y, g.spot.z - kFloor);
#ifdef OBM_TEST
    if (fake() ? !world.make(m.key, t.at, &t.o) : !game::createObject(m.key, t.at, &t.o)) return t = Thing{}, false;
#else
    if (!game::createObject(m.key, t.at, &t.o)) return util::log("salon: %s couldn't be made", m.name), t = Thing{}, false;
#endif
    noted();
    if (!fake()) {
        ENTITY::SET_ENTITY_COLLISION(t.o, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_COORDS_NO_OFFSET(t.o, t.at, FALSE, FALSE, FALSE, -1.0f);
        ENTITY::SET_ENTITY_HEADING(t.o, 0.f);
        OBJECT::PLACE_OBJECT_ON_GROUND_PROPERLY(t.o, FALSE, FALSE);
        ENTITY::FREEZE_ENTITY_POSITION(t.o, TRUE);
        t.at = game::coords(t.o);
        if (std::fabs(t.at.z - (g.spot.z - kFloor)) > 1.5f) t.at.z = g.spot.z - kFloor, ENTITY::SET_ENTITY_COORDS_NO_OFFSET(t.o, t.at, FALSE, FALSE, FALSE, -1.0f);
    }
    const float floor = g.spot.z - kFloor;
    std::vector<Cell> grid(size_t(kSide * kSide));
    int hits = 0;
    for (const double from = util::now(); util::now() - from < 1.5 && hits < 9; WAIT(50)) {  // it's solid a moment after it's there
        hits = 0;
        for (int i = 0; i < kSide * kSide; ++i) {
            Cell& c = grid[size_t(i)];
            c.x = float(i % kSide - kHalf) * kStep, c.y = float(i / kSide - kHalf) * kStep;
            Vector3 at;
            c.hit = hit(game::vec(t.at.x + c.x, t.at.y + c.y, floor + 1.7f), game::vec(t.at.x + c.x, t.at.y + c.y, floor + 0.12f), g.ped, &at);
            c.z = c.hit ? at.z - floor : 0.f;
            hits += c.hit;
        }
    }
    t.seat = table ? tableOf(grid) : seatOf(grid);
    util::log("salon: %s: %d of %d probes met it; %s", m.name, hits, kSide * kSide,
              t.seat.ok ? util::fmt("its %s is %.2f m high, %d cells, (%.2f, %.2f) from its middle, facing %.2f", table ? "top" : "seat", t.seat.z, t.seat.cells, t.seat.x, t.seat.y, t.seat.facing).c_str() : "NO seat found on it");
    if (!t.seat.ok) return gone(t), false;
    const Stand s = standFor(t.seat, g.spot.x, g.spot.y, g.heading);
    t.at.x = s.x, t.at.y = s.y, t.heading = s.heading;
    put(t, false);
    return true;
}

// ---- The pose. A clip on the ped, and their place put right by where their hips are ----------------------------------------------------------
void play(const Ped& p, const Clip& c, float rate) {
#ifdef OBM_TEST
    if (fake()) return void(world.play && world.play(p, c.dict));
#endif
    // PLAY_ENTITY_SCRIPTED_ANIM's block: +8 the clip's file, +C the clip, +10 from where, +14 how fast, +18 how much, +20 / +24 in and out, +28 how
    // long (-1: on and on), +50 -1 (the engine's pull request #446)
    alignas(16) static uint8_t blocks[8][0x100];
    static int next = 0;
    uint8_t* b = blocks[next++ & 7];
    memset(b, 0, 0x100);
    const auto set = [b](int at, auto v) { memcpy(b + at, &v, sizeof v); };
    set(0x08, uint32_t(util::joaat(c.dict))), set(0x0C, uint32_t(util::joaat(c.clip)));
    set(0x10, 0.1f), set(0x14, rate), set(0x18, 1.0f), set(0x20, 0.05f), set(0x24, 0.05f), set(0x28, int32_t(-1)), set(0x50, -1.0f);
    TASK::PLAY_ENTITY_SCRIPTED_ANIM(p, reinterpret_cast<Any>(b));
}
const Clip& clipOf(Pose p) { return (p == Pose::Lies ? kLie : kSit)[g.male ? 1 : 0]; }
void letDict() {
    if (!g.dict.empty() && !fake()) STREAMING::REMOVE_ANIM_DICT(int(util::joaat(g.dict.c_str())));
    g.dict.clear();
}
bool dictIn(const Clip& c) {
    if (fake()) return true;
    const int h = int(util::joaat(c.dict));
    if (g.dict != c.dict) letDict(), g.dict = c.dict, STREAMING::REQUEST_ANIM_DICT(h);
    if (STREAMING::HAS_ANIM_DICT_LOADED(h)) return true;
    STREAMING::REQUEST_ANIM_DICT(h);
    return false;
}
void placeAt(Vector3 at, float heading) { game::lentPlace(true, at, heading); }
float towards(float is, float to) { float d = std::fmod(to - is, 6.2831853f); if (d > 3.1415927f) d -= 6.2831853f; if (d < -3.1415927f) d += 6.2831853f; return d; }
// Every frame of the picture
void poseStep(double now) {
    const Pose want = g.want == Pose::Lies && g.table.there() ? Pose::Lies : g.want != Pose::Stands && g.chair.there() ? Pose::Sits : Pose::Stands;
    if (want != g.pose) {
        if (want != Pose::Stands && !dictIn(clipOf(want))) {
            if (g.playAt == 0) g.playAt = now;
            if (now - g.playAt < 4.0) return;
            util::log("salon: the clip for %s didn't load: standing", want == Pose::Lies ? "the table" : "the chair");
            (want == Pose::Lies ? g.table : g.chair).seat.ok = false;
            return void(g.playAt = 0);
        }
        g.pose = want, g.posedAt = now, g.playAt = 0, g.placed = false, g.replayed = 0;
        if (g.chair.there()) put(g.chair, want == Pose::Sits);
        if (g.table.there()) put(g.table, want == Pose::Lies);
        g.body = g.spot, g.turn = g.heading;
        if (want == Pose::Stands) { if (!fake()) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.ped, FALSE, FALSE); }
        else play(g.ped, clipOf(want), 1.f);
        placeAt(g.body, g.turn);
        util::log("salon: %s", want == Pose::Lies ? "on the table" : want == Pose::Sits ? "in the chair" : "standing");
        return;
    }
    if (g.pose == Pose::Stands) return placeAt(g.spot, g.heading);
    if (!fake() && now - g.posedAt > 1.0 && now - g.playAt > 0.5) {
        g.playAt = now;
        const Clip& c = clipOf(g.pose);
        if (!ENTITY::IS_ENTITY_PLAYING_ANIM(g.ped, int(util::joaat(c.dict)), int(util::joaat(c.clip)), 3)) {
            if (++g.replayed <= 40) play(g.ped, c, g.replayed > 3 ? 0.f : 1.f);  // one that ends by itself: held still then
            if (g.replayed == 1 || g.replayed == 4) util::log("salon: the pose was over: again%s", g.replayed > 3 ? ", held still" : "");
        }
    }
    const Thing& on = g.pose == Pose::Lies ? g.table : g.chair;
    const Vector3 hips = bone(g.ped, kPelvis), l = bone(g.ped, kCalfL), r = bone(g.ped, kCalfR), neck = bone(g.ped, kNeck);
    if (nothingAt(hips) || now - g.posedAt < 0.15) return placeAt(g.body, g.turn);
    // Which way they face: their knees before them; lying down, their head
    const Vector3 ahead = g.pose == Pose::Lies ? neck : game::vec((l.x + r.x) / 2, (l.y + r.y) / 2, 0);
    if (!nothingAt(ahead)) {
        const float is = std::atan2(-(ahead.x - hips.x), ahead.y - hips.y), off = towards(is, g.heading);
        const float far_ = std::hypot(ahead.x - hips.x, ahead.y - hips.y);
        if (far_ > 0.15f && std::fabs(off) > 0.02f) g.turn += off * (g.placed ? 0.1f : 1.f);
    }
    // (the hips' own middle is about 10 cm over what they're on, and lying on the front 12)
    const Vector3 to = game::vec(g.spot.x, g.spot.y, g.spot.z - kFloor + on.seat.z + (g.pose == Pose::Lies ? 0.12f : 0.10f));
    const Vector3 off = game::vec(to.x - hips.x, to.y - hips.y, to.z - hips.z);
    const float far_ = std::sqrt(off.x * off.x + off.y * off.y + off.z * off.z), k = g.placed ? (far_ > 0.04f ? 0.15f : 0.f) : 1.f;  // breathing doesn't move them
    g.body = game::vec(g.body.x + off.x * k, g.body.y + off.y * k, g.body.z + off.z * k);
    if (!g.placed && now - g.posedAt > 0.5) {
        g.placed = true;
        util::log("salon: placed: the hips were %.2f m from the seat at the end, at (%.2f, %.2f, %.2f) facing %.2f", far_, g.body.x, g.body.y, g.body.z, g.turn);
    }
    placeAt(g.body, g.turn);
}

// ---- The camera: our own over the page's, which knows hats only. How it's kept there: the engine's pull request #446 -----------------------------
int g_cam = -1;
std::vector<int> g_cams;
int g_camsAt = 0;
Vector3 g_camPos{}, g_camTarget{};
bool g_camSet = false;
void camOff() {
    if (g_cam < 0) return;
    CAM::SET_CAM_ACTIVE(g_cam, FALSE);
    CAM::DESTROY_CAM(g_cam, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    g_cam = -1, g_camSet = false, g_cams.clear();
}
void camKeep() {
    const bool ours = CAM::IS_CAM_RENDERING(g_cam) != 0;
    for (int i = 0; i < (ours ? 32 : 1024); ++i, g_camsAt = (g_camsAt + 1) & 1023)
        if (CAM::DOES_CAM_EXIST(g_camsAt) && std::find(g_cams.begin(), g_cams.end(), g_camsAt) == g_cams.end()) g_cams.push_back(g_camsAt);
    g_cams.erase(std::remove_if(g_cams.begin(), g_cams.end(), [](int c) { return !CAM::DOES_CAM_EXIST(c); }), g_cams.end());
    int others = 0;
    for (const int c : g_cams) if (c != g_cam && CAM::IS_CAM_ACTIVE(c)) ++others, CAM::SET_CAM_ACTIVE(c, FALSE);
    if (others || !ours) CAM::SET_CAM_ACTIVE(g_cam, TRUE), CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
}
void camStep(float dt) {
    if (fake() || freecam::active() || !game::nativeOk(0x15B993B9A8320786ull)) return;
    if (g_cam < 0) {
        g_cam = CAM::CREATE_CAMERA(util::joaat("DEFAULT_SCRIPTED_CAMERA"), FALSE);
        if (g_cam < 0) return;
        CAM::SET_CAM_FOV(g_cam, 38.f);
        util::log("salon: our camera (%d) is on", g_cam);
    }
    util::Pad pad{};
    if (util::padState(&pad)) {
        const float x = std::max(-1.f, std::min(1.f, float(pad.rx) / 32767.f));
        if (std::fabs(x) > 0.15f) g.round += x * 80.f * dt;
        const float z = (float(pad.leftTrigger) - float(pad.rightTrigger)) / 255.f;
        if (std::fabs(z) > 0.05f) g.zoom = std::max(0.5f, std::min(2.2f, g.zoom + z * 0.9f * dt));
    }
    const Frame f = frameOf(bone(g.ped, kPelvis), bone(g.ped, kNeck), bone(g.ped, kThighL), bone(g.ped, kThighR));
    const View v = g.view.from ? g.view : viewOf("");
    Shot s = shotOf(v, bone(g.ped, v.from), bone(g.ped, v.to), f, g.round, v.far_ * g.zoom);
    if (!s.ok && g_camSet) return camKeep();
    if (!s.ok) {
        const Vector3 at = game::coords(g.ped);
        s.target = game::vec(at.x, at.y, at.z + 0.3f), s.pos = game::vec(at.x - std::sin(g.heading) * 1.8f, at.y + std::cos(g.heading) * 1.8f, at.z + 0.5f);
    }
    Vector3 wall;
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(s.target, s.pos, 1, g.ped, 7);  // a wall of the world between: nearer
    alignas(16) uint64_t yes[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    if (vh::invoke<uint32_t>(0xAEF704E212175383ull, h, yes, end, normal, ent, FALSE) == 2 && (yes[0] & 0xFF)) {
        memcpy(&wall, end, sizeof wall);
        s.pos = game::vec(wall.x + (s.target.x - wall.x) * 0.15f, wall.y + (s.target.y - wall.y) * 0.15f, wall.z + (s.target.z - wall.z) * 0.15f);
    }
    const float k = g_camSet && game::dist(g_camPos, s.pos) < 6.f ? 1.f - std::exp(-6.f * dt) : 1.f;
    const auto mix = [k](Vector3 a, Vector3 b) { return game::vec(a.x + (b.x - a.x) * k, a.y + (b.y - a.y) * k, a.z + (b.z - a.z) * k); };
    g_camPos = mix(g_camPos, s.pos), g_camTarget = mix(g_camTarget, s.target), g_camSet = true;
    CAM::SET_CAM_COORD(g_cam, g_camPos, FALSE);
    CAM::POINT_CAM_AT_COORD(g_cam, g_camTarget);
    camKeep();
}

// ---- What's on them ------------------------------------------------------------------------------------------------------------------------------
wardrobe::SalonPiece pieceOf(const Good& x) { return {x.id, x.pack, x.section, x.group, x.label, 0}; }
bool wears(const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); }
// Whose list the wardrobe's code goes by: all tattoos are one, wherever they are on our shelves
std::string listOf(const Good& x) { return g.kind == Kind::Ink && x.section != "Piercings & Earrings" && x.section != "Grillz" ? std::string("Tattoos") : x.section; }
wardrobe::SalonOn tryOn(const Good& x, const std::vector<metaped::Worn>& base, bool same, bool pressed) {
    wardrobe::SalonPiece p = pieceOf(x);
    p.list = listOf(x);
#ifdef OBM_TEST
    if (world.on && !world.on(x.id)) return {};
#endif
    return wardrobe::salonTry(g.ped, base, p, same, [key = x.key, pressed] { const uint32_t is = pressed ? key : page::highlighted(); return is && is != key; });
}
void viewFor(const Good* x) {
    if (!x) return;
    const std::string place = placeOf(g.slot);
    const View v = g.kind == Kind::Ink && !place.empty() ? viewOf(place) : viewOfGroup(g.kind == Kind::Ink && x->section != "Piercings & Earrings" && x->section != "Grillz" ? x->section : x->section);
    if (memcmp(&v, &g.view, sizeof v)) g.view = v, g.round = 0, g.zoom = 1;
    g.want = g.kind == Kind::Ink && lying(place, x->section) ? Pose::Lies : Pose::Sits;
}
void look(uint32_t key) {
    const Good* x = good(key);
    if (!x) {
        if (g.shown) wardrobe::salonAs(g.ped, g.base), g.shown = 0, g.list.clear();
        g.have = wardrobe::salonWorn(g.ped);
        return;
    }
    const std::string list = listOf(*x);
    const auto r = tryOn(*x, g.base, g.shown && g.list == list, false);
    const bool passed = page::highlighted() != key && !r.on;
    if (passed) return void((g.shown = 0xFFFFFFFFu, g.list = list));                 // scrolled on: the next one puts it right
    g.shown = key, g.list = r.on ? list : "", g.slot = r.slot;
    r.on ? ++g.looked : ++g.failed;
    if (!r.on) util::log("salon: %08X (%s) didn't go on", x->id, x->label.c_str());
    viewFor(x);
    g.have = wardrobe::salonWorn(g.ped);
}
// Everything as they came, and the picks over it in their order
void again() {
    wardrobe::salonAs(g.ped, g.first);
    g.base = wardrobe::salonWorn(g.ped);
    for (const uint32_t k : g.picks) if (const Good* x = good(k)) tryOn(*x, g.base, false, true), g.base = wardrobe::salonWorn(g.ped);
    g.have = g.base, g.shown = 0, g.list.clear();
}
void press(uint32_t key) {
    const Good* x = good(key);
    if (!x) return;
    if (const auto had = std::find(g.picks.begin(), g.picks.end(), key); had != g.picks.end()) {
        g.picks.erase(had), g.not_ = key;
        again();
        util::log("salon: taken off again: %08X (%s), %zu picked", x->id, x->label.c_str(), g.picks.size());
        return util::toast(util::fmt("Taken off: %s", x->label.c_str()).c_str());
    }
    if (wears(g.first, x->id) && wears(g.base, x->id)) return util::toast(util::fmt("You have it on already: %s", x->label.c_str()).c_str());
    if (g.shown != key) {
        const auto r = tryOn(*x, g.base, false, true);
        if (!r.on) return util::log("salon: picked, but it didn't go on: %08X (%s)", x->id, x->label.c_str()), util::toast(util::fmt("It doesn't go on this body: %s", x->label.c_str()).c_str());
        g.slot = r.slot;
    } else if (g.list.empty()) return util::toast(util::fmt("It doesn't go on this body: %s", x->label.c_str()).c_str());
    g.base = g.have = wardrobe::salonWorn(g.ped);
    // One it took the place of isn't picked any more: another hairstyle, or a tattoo on the same spot
    const std::string list = listOf(*x);
    g.picks.erase(std::remove_if(g.picks.begin(), g.picks.end(), [&](uint32_t k) { const Good* y = good(k); return !y || (listOf(*y) == list && y->group == x->group && list != "Makeup" && !wears(g.base, y->id)) ||
                                                                                                        (listOf(*y) == list && (list == "Hairstyles" || list == "Hair Color" || list == "Beards & Mustaches" || list == "Beard & Brow Color")); }), g.picks.end());
    g.picks.push_back(key);
    g.shown = 0, g.not_ = key;  // (it's theirs now: on it already, nothing more to look at)
    viewFor(x);
    util::log("salon: picked: %08X (%s), %zu in all", x->id, x->label.c_str(), g.picks.size());
    util::toast(util::fmt("Picked: %s", x->label.c_str()).c_str());
}
// The names, for the game's own threads as well: one that was given once stays where it is as long as the game runs
std::mutex g_textLock;
std::map<uint32_t, const std::string*>& texts() { static auto* m = new std::map<uint32_t, const std::string*>; return *m; }
void name(uint32_t key, const std::string& s) {
    std::lock_guard<std::mutex> l(g_textLock);
    const auto at = texts().find(key);
    if (at == texts().end()) texts().emplace(key, new std::string(s));
}
}  // namespace

// ---- 2.0.0 beta 24: on the game's own page ------------------------------------------------------------------------------------------------------
bool real() { return g.real; }
bool shelf(uint32_t key) { return key && (g.real ? !g.sections.count(key) : good(key) != nullptr); }
bool stockReal(bool male, size_t* n, std::string* why) {
    const bool ink = g.kind == Kind::Ink;
    if (!looksKnown(why)) return false;
    looks(true);  // 2.0.0 beta 26: before anything is asked about them. (Hanna's log, 29 Dec: "0 put in, 2720 without a place": people's had no place yet)
    struct Off { bool on = true; ~Off() { if (on) looks(false); } } off;
    g.male = male;
    std::vector<wardrobe::SalonPiece> pieces = wardrobe::salonPieces(ink, male);
    if (ink) for (wardrobe::SalonPiece& p : pieces) p.slot = pieceSlot(p.id);
    g.shelves = shelvesOf(pieces, male, ink);
    // What people wear goes on tabs of its own, by our names, beside the game's; a tattoo on the shelf of its place on the body
    std::vector<shops::Want> wants;
    std::vector<shops::Section> sections;
    std::map<std::string, int> tabs, lists;
    for (Good& x : g.shelves.goods) {
        x.key = x.id;
        const bool own = !ink && x.pack;
        const std::string tab = !own ? "" : x.group.empty() || x.group == x.section ? "More " + x.section : x.section == "Makeup" ? "More " + x.group : x.group;
        const auto at = tabs.emplace(x.section + "/" + tab, int(sections.size()));
        if (at.second) {
            const bool drawn = ink && x.group != "Piercings & Earrings" && x.section != "Piercings & Earrings" && x.section != "Grillz";  // a tattoo, wherever it is
            const std::string by = own ? tab : x.section;
            const uint32_t key = own || drawn ? util::joaat(("solace shop " + by).c_str()) : 0;
            sections.push_back({key, lists.emplace(x.section, int(lists.size())).first->second, own, drawn ? 0 : -1});
            if (key) name(key, by);
        }
        wants.push_back({x.id, at.first->second, !x.pack});
        name(x.name, x.label), name(x.colour, x.group);
    }
    std::map<uint32_t, const Good*> by;
    for (const Good& x : g.shelves.goods) by.emplace(x.id, &x);
    shops::Tree has;
    const auto in = [&](const std::vector<shops::Made>& made, std::vector<uint32_t>* is, std::string* w) {
        std::vector<kitread::Piece> v;
        for (const shops::Made& m : made) if (const auto x = by.find(m.item); x != by.end()) v.push_back({m.item, 0, (male ? 1u : 2u) | (x->second->pack ? kLike : 0), x->second->name, x->second->colour, x->second->abgr, m.twin});
        return looksIn(male, std::move(v), is, w);
    };
    if (!store::shopIn(male, ink, wants, sections, pieceSlot, in, n, &has, why)) return false;
    size_t placed[2] = {0, 0}, all[2] = {0, 0};  // the shops', people's: how many the game says the place of
    for (const Good& x : g.shelves.goods) ++all[x.pack != 0], placed[x.pack != 0] += pieceSlot(x.id) != 0;
    util::log("salon: the game says where they go of %zu of %zu of the shops' and %zu of %zu of people's", placed[0], all[0], placed[1], all[1]);
    g.by.clear(), g.sections.clear(), g.others.clear();
    std::map<uint32_t, const Good*> bySlot;
    std::vector<std::pair<uint32_t, uint32_t>> unknown;
    for (const shops::Node& s : has.nodes) {
        g.sections.insert(s.key());
        for (const auto& e : s.items) {
            uint32_t id;
            memcpy(&id, e.data(), 4);
            const uint32_t slot = pieceSlot(id);
            if (const auto x = by.find(id); x != by.end()) { g.by.emplace(id, x->second); if (slot) bySlot.emplace(slot, x->second); }
            else unknown.push_back({id, slot});
        }
    }
    for (const auto& [id, slot] : unknown) if (const auto like = bySlot.find(slot); like != bySlot.end()) {
        Good x = *like->second;
        x.key = x.id = id, x.pack = 0, x.label = wardrobe::itemLabel(id);
        g.others.push_back(x);
    }
    for (const Good& x : g.others) g.by.emplace(x.id, &x);
    g.real = true, off.on = false;
    util::log("salon: %s on the game's own page for %s: %zu of %zu of ours are on its shelves, %zu more of the game's own (%zu of a kind we don't know), %zu in all", title(g.kind), male ? "Jason" : "Lucia",
              size_t(std::count_if(g.shelves.goods.begin(), g.shelves.goods.end(), [](const Good& x) { return g.by.count(x.id) != 0; })), g.shelves.goods.size(), unknown.size(), unknown.size() - g.others.size(), *n);
    return true;
}
bool seatReal(const Ped& p, float heading, int pins[2], std::string* why) {
    const bool ink = g.kind == Kind::Ink;
    g.ped = p, g.spot = game::coords(p), g.heading = heading, g.over = false;
    g.first = g.base = g.have = wardrobe::salonWorn(p);
    g.had = wardrobe::salonRecords(p, g.male ? 1 : 0);
    static constexpr Model kReal[3] = {{"prop_am_chair_barber_01a", 0xC219AE313022EC1Dull}, {"prop_am_chair_tattoo_02a", 0x5DF4C3E5E248593Eull}, {"the parlor's stool", 0x655DF4512E92C0A5ull}};
    const auto stands = [&](Thing& t, const Model& m, float aside) {
        t = Thing{};
        t.name = m.name, t.heading = heading;
        t.at = game::vec(g.spot.x + aside * std::cos(heading), g.spot.y + aside * std::sin(heading), g.spot.z - 1.0325f);
#ifdef OBM_TEST
        if (fake()) {
            if (!world.make(m.key, t.at, &t.o)) return t = Thing{}, false;
            put(t, true), noted();
            return true;
        }
#endif
        if (!game::createObject(m.key, t.at, &t.o)) return t = Thing{}, false;
        ENTITY::SET_ENTITY_COLLISION(t.o, FALSE, FALSE, FALSE);
        put(t, true), noted();
        return true;
    };
    if (!stands(g.chair, kReal[ink ? 1 : 0], 0.f)) return *why = "the chair couldn't be made", false;
    if (!ink) return util::log("salon: the chair stands where you do, facing %.2f", heading), true;
    if (!stands(g.stool, kReal[2], 0.8f)) return *why = "the stool couldn't be made", false;
    if (fake()) return pins[0] = 1, pins[1] = 2, true;
    // The parlor's scene moves the chair and the stool itself, and knows them by the number the game gives a thing it's to keep
    g.pins[0] = ENTITY::_PIN_MAP_ENTITY(g.chair.o), g.pins[1] = ENTITY::_PIN_MAP_ENTITY(g.stool.o);
    const auto held = [](int pin) { return pin && ENTITY::IS_MAP_ENTITY_PINNED(pin); };
    for (int i = 0; i < 120 && !(held(g.pins[0]) && held(g.pins[1])); ++i) WAIT(0);
    pins[0] = g.pins[0], pins[1] = g.pins[1];
    const bool ok = held(pins[0]) && held(pins[1]);
    util::log("salon: the parlor's chair and stool stand where you do, facing %.2f; the game %s them (%d, %d)", heading, ok ? "holds" : "does NOT hold", pins[0], pins[1]);
    if (!ok) *why = "the game didn't take the chair";
    return ok;
}
static void standReal() {
    if (std::exchange(g.over, true)) return;
    if (game::exists(g.ped) && !fake()) {
        // Getting up is a scene of the game's own: it's played to its end. Then they're where they were
        int n = 0;
        while (n < 480 && game::exists(g.ped) && !ENTITY::IS_ENTITY_DEAD(g.ped) && vh::invoke<BOOL>(0x44F20B4EC549384Full, g.ped, 31, Ped{})) WAIT(0), ++n;
        const float off = game::dist(game::coords(g.ped), g.spot);
        util::log("salon: over on the game's own page: %zu picked; out of the chair after %d frames, %.2f m from where they stood", g.picks.size(), n, off);
        if (off > 0.3f && !ENTITY::IS_ENTITY_DEAD(g.ped)) {
            if (n >= 480) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.ped, FALSE, FALSE);
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.ped, g.spot, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(g.ped, g.heading);
        }
    }
    for (int& pin : g.pins) { if (pin && !fake()) ENTITY::_UNPIN_MAP_ENTITY(pin); pin = 0; }
    gone(g.chair), gone(g.stool);
    looks(false);
}
void notReal() {
    if (!g.real) return;
    standReal();
    const Kind k = g.kind;
    g = State{};
    g.kind = k;
}
// Pressed on the page: on the player, then on the page's picture of them
static void pressReal(uint32_t key) {
    if (!good(key)) return util::log("salon: pressed on %08X, which we don't know: nothing done", key), util::toast("That one can't be put on from here");
    if (!g.bare && g.kind == Kind::Hair) {  // a hat has hair of its own under it: off until you're out again (the page shows nobody in one either)
        wardrobe::salonBare(g.ped, false, g.male);
        g.first = g.base = g.have = wardrobe::salonWorn(g.ped);
    }
    g.bare = true;
    press(key);
    g.have = wardrobe::salonWorn(g.ped);
    page::anew();
}
// One the game put on them by itself, however that came: a pick like any other
static void adoptReal() {
    const std::vector<metaped::Worn> is = wardrobe::salonWorn(g.ped);
    if (is.empty()) return;
    bool any = false;
    for (const metaped::Worn& x : is) {
        const Good* y = x.item && !wears(g.have, x.item) ? good(x.item) : nullptr;
        if (!y || std::find(g.picks.begin(), g.picks.end(), y->key) != g.picks.end()) continue;
        util::log("salon: the game put %08X (%s) on by itself: it counts as picked", y->id, y->label.c_str());
        g.picks.push_back(y->key), any = true;
    }
    if (any) g.base = is;
    g.have = is;
}
static std::vector<wardrobe::Owned> s_open;  // what it should be, when it couldn't be made so
static int s_openLead = 0;
bool nothingBought(const Ped& p, int lead, std::string* why) {
    if (!g.real) return true;
    if (g.had.empty()) return util::log("salon: what the game's save has of them couldn't be read before the visit: not compared"), true;
    const auto has = [](const std::vector<wardrobe::Owned>& v, const wardrobe::Owned& o) { return std::find_if(v.begin(), v.end(), [&o](const wardrobe::Owned& x) { return x.guid[0] == o.guid[0] && x.guid[1] == o.guid[1]; }); };
    for (int round = 0; round < 3; ++round) {
        const std::vector<wardrobe::Owned> is = wardrobe::salonRecords(p, lead);
        if (is.empty()) return *why = "what the game has of them can't be read", false;
        int left = 0, lost = 0;
        for (const wardrobe::Owned& o : is) if (has(g.had, o) == g.had.end()) {
            ++left;
            util::log("salon: %08X (%s) is new in the game's save: taken out again: %d", o.item, wardrobe::itemLabel(o.item).c_str(), wallet::removeItemAt(p, o.item, o.guid, round > 0));
        }
        for (const wardrobe::Owned& o : g.had) {
            const auto now = has(is, o);
            if (now == is.end()) ++lost, util::log("salon: %08X (%s) isn't in the game's save any more", o.item, wardrobe::itemLabel(o.item).c_str());
            else if (now->worn != o.worn) ++left, wardrobe::equip(wardrobe::inventoryOf(p), o.guid, o.worn);
        }
        if (!left && lost) return s_open = g.had, s_openLead = lead, *why = "something they had is gone from the game's save", false;
        if (!left) return util::log("salon: the game's save has of them what it had: %zu records", g.had.size()), true;
        WAIT(400);
    }
    s_open = g.had, s_openLead = lead;
    return *why = "something of the visit stays in the game's save", false;
}
bool allRight(const Ped& p) {
    const std::vector<wardrobe::Owned> is = wardrobe::salonRecords(p, s_openLead);
    const auto same = [](const wardrobe::Owned& a, const wardrobe::Owned& b) { return a.item == b.item && a.slot == b.slot && a.worn == b.worn; };
    return !is.empty() && is.size() == s_open.size() && std::is_permutation(is.begin(), is.end(), s_open.begin(), same);
}

Kind kind() { return g.kind; }
const char* title(Kind k) { return k == Kind::Hair ? "Solace Hair Salon" : k == Kind::Ink ? "Solace Tattoo Parlor" : kName; }
uint32_t titleKey() { return g.kind == Kind::None ? 0 : util::joaat(title(g.kind)); }
void start(Kind k) {
    clear();
    g.kind = k;
}
void done() { clear(); }
bool left() { return util::fileExists(util::dataDir() + kLeftFile); }
void leftover() {  // the menu was reloaded in the middle of a visit: the chair goes, and whoever sat in it can move again
    const auto lines = util::readLines(util::dataDir() + kLeftFile);
    DeleteFileW((util::dataDir() + kLeftFile).c_str());
    bool ours = false;
    for (const std::string& l : lines) {
        unsigned long long a = 0, b = 0;
        int at = 0;
        if (sscanf(l.c_str(), "%llx %llx %n", &a, &b, &at) != 2 || !at || l.substr(size_t(at)) != util::gameSessionId()) continue;  // (another run of the game: it went with that)
        Object o;
        o.a = a, o.b = b;
        ours = true;
        if (game::exists(o)) { Entity e = o; util::log("salon: a chair left from a visit cut short goes: %d", game::deleteEntity(e) ? 1 : 0); }
    }
    if (!ours) return;
    const Ped me = game::me();
    TASK::CLEAR_PED_TASKS_IMMEDIATELY(me, FALSE, FALSE);
    ENTITY::SET_ENTITY_COLLISION(me, TRUE, TRUE, FALSE);
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
}
const Good* good(uint32_t key) {
    const auto at = g.by.find(key);
    return at == g.by.end() ? nullptr : at->second;
}
const char* text(uint32_t key) {
    std::lock_guard<std::mutex> l(g_textLock);
    const auto at = texts().find(key);
    return at == texts().end() ? nullptr : at->second->c_str();
}
bool stock(bool male, size_t* n, std::string* why) {
    g.male = male;
    std::vector<wardrobe::SalonPiece> pieces = wardrobe::salonPieces(g.kind == Kind::Ink, male);
    if (std::string w; g.kind == Kind::Ink && looksKnown(&w)) {
        looks(true);
        for (wardrobe::SalonPiece& p : pieces) p.slot = pieceSlot(p.id);
        looks(false);
    }
    g.shelves = shelvesOf(pieces, male, g.kind == Kind::Ink);
    name(titleKey(), title(g.kind));
    for (const store::Section& s : g.shelves.lists.sections) name(s.key, s.name);
    for (const Good& x : g.shelves.goods) name(x.name, x.label), name(x.colour, x.group);
    std::vector<kitread::Piece> in;
    for (const Good& x : g.shelves.goods) in.push_back({x.key, 0, male ? 1u : 2u, x.name, x.colour, x.abgr, x.id});
    if (!standInsIn(male, in, why)) return false;
    g.by.clear();
    for (const Good& x : g.shelves.goods) g.by.emplace(x.key, &x);
    if (!store::inLists(g.shelves.lists, male, [](uint32_t id) { return piece(id) != nullptr; }, n, why)) return false;
    util::log("salon: %s for %s: %zu of %zu on the shelves, %zu sections", title(g.kind), male ? "a man" : "a woman", *n, g.shelves.goods.size(), g.shelves.lists.sections.size());
    return true;
}
static void sit() {
    if (g.up || !g.ready || !game::exists(g.ped)) return;
    if (!lentOne()) game::selfShown(true);
    else game::lentShow(true);  // (behind the curtain: one that's out of sight may not be posed at all)
    if (!fake()) ENTITY::FREEZE_ENTITY_POSITION(g.ped, TRUE), ENTITY::SET_ENTITY_COLLISION(g.ped, FALSE, FALSE, FALSE);  // (else the chair and they push each other away)
    g.up = true, g.upAt = util::now();
}
void seat(const Ped& p, float heading) {
    g.ped = p, g.spot = game::coords(game::me()), g.heading = heading;
    wardrobe::salonBare(p, g.kind == Kind::Ink, g.male);
    g.first = g.base = g.have = wardrobe::salonWorn(p);
    // As Jason or Lucia the page has work of its own to do with them before it's there: they stand free for that, and sit down behind the curtain
    // once it's up. A ped of your own it knows nothing of: that one sits at once.
    if (!fake()) ENTITY::FREEZE_ENTITY_POSITION(p, TRUE), ENTITY::SET_ENTITY_COLLISION(p, FALSE, FALSE, FALSE);  // (the chair stands where they do for a moment)
    bool ok = false;
    for (int i = 0; i < 2 && !ok; ++i) ok = make(g.chair, g.kind == Kind::Ink ? kInkChairs[i] : kChairs[g.male ? 1 : 0][i], false);
    if (g.kind == Kind::Ink) make(g.table, kTable, true);
    g.view = viewOfGroup(g.kind == Kind::Ink ? "Whole Torso" : "Hairstyles");
    g.want = Pose::Sits, g.ready = true;
    if (!lentOne()) {
        if (!fake()) ENTITY::SET_ENTITY_COLLISION(p, TRUE, TRUE, FALSE), ENTITY::FREEZE_ENTITY_POSITION(p, FALSE);
        return;
    }
    sit();
    for (const double from = util::now(); util::now() - from < 5.0 && !seated(); WAIT(0)) {}  // (frame() does it, still in the dark)
}
bool seated() { return g.real || (g.up && (!g.chair.there() || g.placed) && util::now() - g.upAt > 0.2); }
void step(double now, uint32_t highlighted, std::vector<uint32_t>* pressed) {
    if (!(g.up || g.real) || !game::exists(g.ped)) return;
    std::vector<uint32_t> p;
    p.swap(*pressed);
    if (g.real) {
        for (const uint32_t k : p) pressReal(k);
        if (now - g.lookAt >= 1.0) g.lookAt = now, adoptReal();
        return;
    }
    for (const uint32_t k : p) press(k);
    if (highlighted != g.at) {
        g.at = highlighted, g.since = now;
        if (g.not_ && highlighted != g.not_) g.not_ = 0;
    }
    const uint32_t want = good(g.at) && g.at != g.not_ && std::find(g.picks.begin(), g.picks.end(), g.at) == g.picks.end() ? g.at : 0;
    if (want == g.shown) {
        if (want && now - g.since > 0.1 && g.aheadOf != want) {  // the rows next to it, so they're in when you get there
            g.aheadOf = want;
            std::vector<uint32_t> ids;
            for (const uint32_t k : store::beside(g.shelves.lists, g.male ? 1 : 2, want, 3)) if (const Good* x = good(k); x && !x->pack) ids.push_back(x->id);
            wardrobe::studioAhead(g.ped, ids);
        }
        // The game may dress Jason or Lucia again by itself (a click of the mouse can still buy): as they were a moment before, then
        if (now - g.lookAt < 1.0 || g.mends >= 12) return;
        g.lookAt = now;
        const std::vector<metaped::Worn> is = wardrobe::salonWorn(g.ped);
        if (is.empty() || (std::all_of(is.begin(), is.end(), [](const metaped::Worn& x) { return !x.item || wears(g.have, x.item); }) && std::all_of(g.have.begin(), g.have.end(), [&](const metaped::Worn& x) { return !x.item || wears(is, x.item); }))) return;
        ++g.mends;
        util::log("salon: something else dressed them: put right, %d left", wardrobe::salonAs(g.ped, g.have));
        g.have = wardrobe::salonWorn(g.ped);
        return;
    }
    if (now - g.since < 0.06) return;  // passing by
    look(want);
}
void frame(double now, bool up) {
    static double last = 0;
    const float dt = std::min(0.1f, std::max(0.f, float(now - last)));
    last = now;
    if (g.kind == Kind::None) return;
    // The button picks nothing of the game's while a stand-in is highlighted. On a section it's the page's own: that's how you go into one.
    if (up && shelf(page::highlighted())) {
        for (const int k : {VK_RETURN, VK_SPACE}) pads::blockKey(k);
        pads::keepPick();
        // (its own pages also take a click of the mouse: the commands themselves, for this frame)
        if (g.real && !fake()) for (const uint32_t c : {0xC7B5340Au, 0x43DBF61Fu, 0x5734A944u}) for (const int pad : {0, 2}) PAD::DISABLE_CONTROL_ACTION(pad, c, TRUE);
#ifdef OBM_TEST
        ++blocked;
#endif
    }
    if (g.real) return;
    if (up) sit();
    if (!g.up || !game::exists(g.ped)) return;
    poseStep(now);
    if (up) camStep(dt);
}
bool taken() { return !g.picks.empty(); }
void stand() {
    g.ready = false;
    if (g.real) return standReal();
    if (!g.up) return gone(g.chair), gone(g.table);
    g.up = false;
    util::log("salon: over: %d looked at, %d didn't go on, %zu picked", g.looked, g.failed, g.picks.size());
    camOff();
    if (game::exists(g.ped)) {
        if (g.shown) wardrobe::salonAs(g.ped, g.base);
        if (!fake() && g.pose != Pose::Stands) TASK::CLEAR_PED_TASKS_IMMEDIATELY(g.ped, FALSE, FALSE);
        game::lentPlace(true, g.spot, g.heading);
        WAIT(0);
        if (!lentOne() && !fake()) {
            ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g.ped, g.spot, FALSE, FALSE, FALSE, -1.0f);
            ENTITY::SET_ENTITY_HEADING(g.ped, g.heading);
            ENTITY::SET_ENTITY_COLLISION(g.ped, TRUE, TRUE, FALSE);
            ENTITY::FREEZE_ENTITY_POSITION(g.ped, FALSE);
        }
    }
    game::lentPlace(false);
    game::selfShown(false);
    letDict();
    gone(g.chair), gone(g.table);
    g.pose = g.want = Pose::Stands;
}
int keep(const Ped& p, const std::vector<metaped::Worn>& came) {
    if (!game::exists(p) || g.first.empty()) return 0;
    wardrobe::salonAs(p, g.first);
    const int left = wardrobe::studioWear(p, came, wardrobe::salonWorn(p), {}, {});
    int on = 0;
    std::string off;
    for (size_t i = 0; i < g.picks.size(); ++i) {
        const Good* x = good(g.picks[i]);
        if (!x) continue;
        wardrobe::SalonPiece s = pieceOf(*x);
        s.list = listOf(*x);
        const bool hair = std::none_of(g.picks.begin() + long(i) + 1, g.picks.end(), [](uint32_t k) { const Good* y = good(k); return y && (y->section == "Hairstyles" || y->section.find("Color") != std::string::npos || y->section == "Beards & Mustaches"); });
        if (wardrobe::salonKeep(game::me() == p ? game::me() : p, s, hair)) ++on;
        else off += util::fmt(" %08X (%s)", x->id, x->label.c_str());
    }
    util::log("salon: kept: %d of %zu picked are on; %d of their own clothes aren't%s%s", on, g.picks.size(), left > 0 ? left : 0, off.empty() ? "" : "; not on:", off.c_str());
    return on;
}
void clear() {
    if (g.kind == Kind::None) return;
    stand();
    letDict();
    game::lentPlace(false);
    if (game::selfIsShown()) game::selfShown(false);
    g = State{};
}
}  // namespace salon
}  // namespace studio
