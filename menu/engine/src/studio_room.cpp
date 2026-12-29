// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: where it opens, and the way back.
//
// Where you stand (2.0.0 beta 19; Nate, 28 Dec: "instead of teleporting can the studio just open where we are?"), facing the way that has room
// for the screen's camera; a few steps aside when there's none, or when you're on a road. Nothing has to load for that.
// Only when there's no such place near you: a room of the game ("if not then do a studio room in the game somewhere"). You're held still while
// it loads. It counts only when you're really in it: until beta 18 the photo studio said it was ready while you stood in the yard before its
// door, and every visit was out there ("i spawn outside of a building in the studio"). Your car comes along then, unseen and out of the way,
// since the game takes away a car that's left kilometres behind.
// The way back is the exact spot and facing you had. Time and weather aren't touched.
// Nothing here waits longer than a frame but roomStart, roomReady, roomStand and roomLeave: the rest of a visit goes on meanwhile. Worker fiber.
#include "studio.h"

#include <algorithm>
#include <cstring>

namespace studio {
namespace {
// Where the game has them on its map, at the door: the place to stand is looked for inside. The white photo studio (Nate, 28 Dec, a picture of
// it: "i want that") is a back room of Venus Fitness in Ocean Beach, on no map; its lamps say where. The other one is a studio too, with a
// set of its own (Jet Set Photography, in Salton).
struct Room { const char* name; float x, y, z; };
constexpr Room kRooms[] = {{"the white photo studio", 1599.9f, 365.8f, 4.3f}, {"the Jet Set studio", -1669.2f, 246.4f, 3.5f}};
constexpr uint64_t kSoftbox = 0xA717D14357068406ull, kLamp = 0xB53647402D887B9Eull;  // prop_am_light_studio_softbox_01a, prop_am_light_studio_01a
constexpr int kRoomCount = int(sizeof kRooms / sizeof kRooms[0]);
constexpr float kFloor = 1.027f;      // from the floor to where a standing lead's position is
constexpr double kReadyMost = 8.0;    // s for a room to load: it took 4 on Nate's PC
constexpr double kInsideMost = 1.5;   // s until the game says you're in it
constexpr double kSettle = 2.5;       // s since the move before the screen opens: one opened right after it can close by itself
enum class Phase { None, Loading, Search, There, NoRoom, Home };
Phase g_phase = Phase::None;
int g_room = 0, g_interior = 0;       // the one being tried
double g_from = 0, g_since = -1, g_nextLook = 0, g_nextSay = 0, g_movedAt = -1e9;
bool g_asked = false;                 // asked for once more
bool g_warm[kRoomCount] = {};         // asked for, and never let go again while the game runs
bool g_away = false, g_held = false, g_here = false;  // here: where you stood, or a few steps from it
bool g_still = false;                 // 2.0.0 beta 24: on the very spot: nobody is moved, so nothing is hidden and nothing waited for
Place g_home;                         // where you were
Vector3 g_spot{};                     // where you are held
float g_spotHeading = 0;
struct Car { Vehicle v; Vector3 at{}, turn{}; float heading = 0; uint64_t model = 0; bool ours = false; } g_car;

void put(const Ped& me, Vector3 at, float heading) {
    ENTITY::SET_ENTITY_COORDS_NO_OFFSET(me, at, FALSE, FALSE, FALSE, -1.0f);
    ENTITY::SET_ENTITY_HEADING(me, heading);
}
void hold(const Ped& me, bool on) {
    if (g_held == on) return;
    g_held = on;
    ENTITY::FREEZE_ENTITY_POSITION(me, on ? TRUE : FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(me, on ? TRUE : FALSE);
}
#ifdef OBM_TEST
const RoomWorld* g_world = nullptr;   // the tests' own walls and floors
#endif
bool hit(Vector3 from, Vector3 to, int what, const Ped& but, Vector3* at) {
#ifdef OBM_TEST
    if (g_world) return g_world->hit(from, to, at);
#endif
    const int h = SHAPETEST::START_EXPENSIVE_SYNCHRONOUS_SHAPE_TEST_LOS_PROBE(from, to, what, but, 7);
    alignas(16) uint64_t yes[2] = {}, end[2] = {}, normal[2] = {}, ent[2] = {};
    const uint32_t r = SHAPETEST::GET_SHAPE_TEST_RESULT(h, reinterpret_cast<Any>(yes), reinterpret_cast<Any>(end), reinterpret_cast<Any>(normal), reinterpret_cast<Any>(ent), FALSE);
    if (r != 2 || !(yes[0] & 0xFF)) return false;
    float e[3];
    memcpy(e, end, sizeof e);
    *at = game::vec(e[0], e[1], e[2]);
    return true;
}
// How far it's free from `at` towards `heading` (radians), at three heights and a little to each side.
float freeWay(Vector3 at, float heading, float reach, const Ped& me, bool wide, int what = 1 | 2 | 16) {
    float room = reach;
    for (const float side : {-0.16f, 0.f, 0.16f}) {
        if (!wide && side != 0.f) continue;
        for (const float up : {0.6f, 0.1f, -0.5f}) {
            const float a = heading + side;
            const Vector3 from = game::vec(at.x, at.y, at.z + up), to = game::vec(at.x - std::sin(a) * reach, at.y + std::cos(a) * reach, at.z + up);
            Vector3 e;
            if (hit(from, to, what, me, &e)) room = std::min(room, game::dist(from, e));
        }
    }
    return room;
}
float floorUnder(Vector3 at, const Ped& me) {  // how far down it is; below 0: none within 2.5 m
    Vector3 e;
    return hit(at, game::vec(at.x, at.y, at.z - 2.5f), 1 | 16, me, &e) ? at.z - e.z : -1.f;
}
struct Spot { Vector3 at{}; float heading = 0, score = -1, front = 0, back = 0; };  // heading: radians
bool onRoad(Vector3 at) {
#ifdef OBM_TEST
    if (g_world) return g_world->road && g_world->road(at);
#endif
    return PATHFIND::IS_POINT_ON_ROAD(at, Entity{}) != 0;
}
bool insideAt(Vector3 at) {  // the floor there is a building's (each storey is an interior of its own)
#ifdef OBM_TEST
    if (g_world) return g_world->inside && g_world->inside(at);
#endif
    const int in = INTERIOR::GET_INTERIOR_FROM_COLLISION(at);
    return in != 0 && in != -1;
}
bool objectNear(Vector3 at, float reach, uint64_t model, Vector3* where) {
#ifdef OBM_TEST
    if (g_world) return g_world->object && g_world->object(at, reach, model, where);
#endif
    const Entity e = vh::invoke<Entity>(0xB6C9BC961EBC05DDull, at, reach, model, FALSE, FALSE, FALSE);  // OBJECT::GET_CLOSEST_OBJECT_OF_TYPE (a place, not an entity, comes first)
    if (!game::exists(e)) return false;
    *where = game::coords(e);
    return game::dist(*where, at) <= reach + 1.f;
}
// The best way to face at this very spot. wish: a way that's kept when it has room itself.
Spot facing(Vector3 at, const float* wish, const Ped& me) {
    Spot best;
    for (int d = wish ? -1 : 0; d < 12; ++d) {
        Spot s;
        s.at = at, s.heading = d < 0 ? *wish : float(d) * 0.5235988f;
        s.front = freeWay(at, s.heading, 6.f, me, true);
        if (s.front < 3.4f) continue;
        s.back = freeWay(at, s.heading + 3.1415927f, 5.f, me, false);
        s.score = spotScore(s.front, s.back, freeWay(at, s.heading + 1.5707963f, 2.f, me, false), freeWay(at, s.heading - 1.5707963f, 2.f, me, false));
        if (s.score > best.score) best = s;
        if (d < 0 && best.score > 0) break;
    }
    return best;
}
// The best spot within `reach` metres of `from`. from: standing height over the floor. interior: only inside a building, wherever its walls are; else
// what can be walked to in a straight line, and no road.
Spot bestSpot(Vector3 from, float reach, float step, bool interior, const Ped& me) {
    std::vector<Spot> good;
    int asked = 0, floors = 0;
    const int steps = int(reach / step);
    for (int ix = -steps; ix <= steps; ++ix)
        for (int iy = -steps; iy <= steps; ++iy) {
            Vector3 at = game::vec(from.x + float(ix) * step, from.y + float(iy) * step, from.z);
            Vector3 e;
            if (++asked % 12 == 0) WAIT(0);
            if (interior ? !insideAt(at) : (ix || iy) && hit(from, at, 1, me, &e)) continue;  // behind a wall: another room
            if (!interior && onRoad(at)) continue;
            const float down = floorUnder(game::vec(at.x, at.y, at.z + 0.3f), me);
            if (down < 0.f) continue;
            at.z = at.z + 0.3f - down + kFloor;
            if (std::fabs(at.z - from.z) > 0.6f) continue;  // on a table, a step, or a floor below
            if (hit(at, game::vec(at.x, at.y, at.z + 1.2f), 1 | 16, me, &e)) continue;  // no headroom
            ++floors;
            if (const Spot s = facing(at, nullptr, me); s.score > 0) good.push_back(s);
        }
    std::sort(good.begin(), good.end(), [](const Spot& a, const Spot& b) { return a.score > b.score; });
    util::log("studio: %d places to stand looked at, %zu of them with room for the camera", floors, good.size());
    for (size_t i = 0; i < good.size() && i < 5; ++i)
        util::log("studio:   (%.2f, %.2f, %.2f) facing %.2f: %.1f m before, %.1f m behind, score %.2f", good[i].at.x, good[i].at.y, good[i].at.z, good[i].heading,
                  good[i].front, good[i].back, good[i].score);
    return good.empty() ? Spot{} : good.front();
}
// The middle of the backdrop in the white studio: its two lamps stand before it, one at each side, so it's on the line between them and away
// from the camera's side: the side with a wall close behind. You face the camera; lamps and tripod may stand in the way of a ray, they're no wall.
Spot whiteSpot(Vector3 from, float reach, const Ped& me) {
    Vector3 box, lamp;
    if (!objectNear(from, reach, kSoftbox, &box)) return util::log("studio: no softbox within %.0f m of (%.1f, %.1f, %.1f)", reach, from.x, from.y, from.z), Spot{};
    const bool two = objectNear(box, 7.f, kLamp, &lamp) && game::dist(box, lamp) > 1.5f;
    util::log("studio: a softbox at (%.2f, %.2f, %.2f)%s", box.x, box.y, box.z, two ? util::fmt(", a lamp at (%.2f, %.2f, %.2f)", lamp.x, lamp.y, lamp.z).c_str() : ", no other lamp by it");
    const Vector3 mid = two ? game::vec((box.x + lamp.x) / 2, (box.y + lamp.y) / 2, (std::min)(box.z, lamp.z)) : box;
    const float line = two ? std::atan2(lamp.y - box.y, lamp.x - box.x) : 0.f;
    Spot best;
    float bestOff = 1e9f;
    for (int d = 0; d < (two ? 2 : 12); ++d) for (const float away : {1.6f, 2.2f, 2.8f, 3.4f}) {
        const float dir = two ? line + (d ? 1.5707963f : -1.5707963f) : float(d) * 0.5235988f;
        Vector3 at = game::vec(mid.x + std::cos(dir) * away, mid.y + std::sin(dir) * away, mid.z + 1.3f);
        const float down = floorUnder(at, me);
        if (down < 0.f) continue;
        at.z += kFloor - down;
        if (!insideAt(at)) continue;
        Spot s;
        s.at = at, s.heading = std::atan2(-(mid.x - at.x), mid.y - at.y);
        s.front = freeWay(at, s.heading, 6.f, me, true, 1), s.back = freeWay(at, s.heading + 3.1415927f, 5.f, me, false, 1);
        if (s.front < 3.4f || s.back < 0.6f || s.back > 4.5f) continue;
        const float off = std::fabs(s.back - 1.5f) + (two ? 0.f : std::fabs(away - 2.8f));
        if (off < bestOff) bestOff = off, s.score = 9.f, best = s;
    }
    return best;
}
// Is there a floor right under this spot, and headroom?
bool stands(Vector3 at, const Ped& me) {
    const float down = floorUnder(game::vec(at.x, at.y, at.z + 0.3f), me);
    if (down < 0.f || std::fabs(down - 0.3f - kFloor) > 0.15f) return false;
    Vector3 e;
    return !hit(at, game::vec(at.x, at.y, at.z + 1.2f), 1 | 16, me, &e);
}
// Where you stand, or as near to it as there's room. Nothing on something that moves, in water or on a road.
Spot nearYou(const Ped& me, Vector3 pos, float heading) {
    if (!onRoad(pos) && stands(pos, me)) if (const Spot s = facing(pos, &heading, me); s.score > 0) return s;
    for (const float reach : {3.f, 8.f}) if (const Spot s = bestSpot(pos, reach, reach < 4.f ? 1.f : 2.f, false, me); s.score > 0) return s;
    return Spot{};
}
bool steady(const Ped& me) {
#ifdef OBM_TEST
    if (g_world) return true;
#endif
    return !PED::IS_PED_ON_VEHICLE(me, TRUE) && !ENTITY::IS_ENTITY_IN_WATER(me) && !ENTITY::IS_ENTITY_IN_AIR(me);
}
int interiorOf(const Room& r) {
    const int in = INTERIOR::GET_INTERIOR_AT_COORDS(game::vec(r.x, r.y, r.z + 1.f));
    return in != 0 && in != -1 && INTERIOR::IS_VALID_INTERIOR(in) ? in : 0;
}
void warm(int room) {
    if (g_warm[room]) return;
    if (const int in = interiorOf(kRooms[room])) INTERIOR::PIN_INTERIOR_IN_MEMORY(in), g_warm[room] = true, util::log("studio: room: %s asked for (interior %d)", kRooms[room].name, in);
}
void moveTo(const Ped& me, Vector3 at, float heading) {
    g_spot = at, g_spotHeading = heading;
    g_movedAt = util::now();
    put(me, at, heading);
}
// The car, unseen, over your head: near you the game keeps it
void carAlong(const Ped& me) {
    g_car = Car{};
    const Vehicle v = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    if (!game::exists(v) || game::dist(game::coords(v), g_home.pos) > 150.f || ENTITY::GET_ENTITY_SPEED(v) > 0.5f) return;
    (void)me;
    g_car.v = v, g_car.at = game::coords(v), g_car.turn = ENTITY::GET_ENTITY_ROTATION(v, 2), g_car.heading = game::heading(v), g_car.model = game::modelOf(v), g_car.ours = true;
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(v, TRUE, TRUE);
    ENTITY::FREEZE_ENTITY_POSITION(v, TRUE);
    ENTITY::SET_ENTITY_COLLISION(v, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_VISIBLE(v, FALSE);
    util::log("studio: your car at (%.2f, %.2f, %.2f) comes along", g_car.at.x, g_car.at.y, g_car.at.z);
}
void carAt(Vector3 at) {
    if (g_car.ours && game::exists(g_car.v)) ENTITY::SET_ENTITY_COORDS_NO_OFFSET(g_car.v, at, FALSE, FALSE, FALSE, -1.0f);
}
void carHome(bool letGo) {
    if (!g_car.ours) return;
    if (game::exists(g_car.v)) {
        carAt(g_car.at);
        ENTITY::SET_ENTITY_ROTATION(g_car.v, g_car.turn, 2, TRUE);
        if (!letGo) return;
        ENTITY::SET_ENTITY_COLLISION(g_car.v, TRUE, TRUE, FALSE);
        ENTITY::SET_ENTITY_VISIBLE(g_car.v, TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(g_car.v, FALSE);  // (it stays kept in the world: one too many is better than yours gone)
        util::log("studio: your car is where it was (%.2f m off)", game::dist(game::coords(g_car.v), g_car.at));
    } else if (letGo) {
        Vehicle made;
        const bool ok = g_car.model && game::createVehicle(g_car.model, g_car.at, g_car.heading, &made);
        util::log("studio: your car was taken away by the game: %s", ok ? "a new one like it is there" : "and it couldn't be made again");
        util::notify(ok ? "%s: the game took your car away meanwhile. There's a new one like it in its place" : "%s: the game took your car away meanwhile, and it couldn't be put back", kName);
    }
    if (letGo) g_car = Car{};
}
void tryRoom(const Ped& me) {
    for (; g_room < kRoomCount; ++g_room) {
        const Room& r = kRooms[g_room];
        g_interior = interiorOf(r);
        if (!g_interior) { util::log("studio: room: %s isn't known to the game now", r.name); continue; }
        warm(g_room);
        g_from = util::now(), g_since = -1, g_nextLook = 0, g_nextSay = g_from + 1.0, g_asked = false;
        moveTo(me, game::vec(r.x, r.y, r.z + 1.f), 0.f);
        carAt(game::vec(g_spot.x, g_spot.y, g_spot.z + 12.f));
        g_phase = Phase::Loading;
        return;
    }
    g_phase = Phase::NoRoom;
}
}  // namespace

// Before a visit, while its row is chosen: when there's no room for the camera right here, a room loads meanwhile. Looked at once a place.
void roomWarm() {
#ifdef OBM_TEST
    if (sim.on) return void(++sim.warmed);
#endif
    static Vector3 seen = game::vec(1e9f, 0, 0);
    const Ped me = game::me();
    const Vector3 at = game::coords(me);
    if (g_warm[0] || game::dist(at, seen) < 2.f) return;
    seen = at;
    const float h = game::heading(me);
    if (!steady(me) || onRoad(at) || facing(at, &h, me).score <= 0) warm(0);
}
bool roomAway() {
#ifdef OBM_TEST
    if (sim.on) return sim.away;
#endif
    return g_away;
}
bool roomStill() {
#ifdef OBM_TEST
    if (sim.on) return sim.still && sim.away;
#endif
    return g_away && g_still;
}
// Before anything is done: will it be right here?
bool roomWillStay(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return sim.still;
#endif
    const Vector3 at = game::coords(me);
    const float h = game::heading(me);
    return steady(me) && !onRoad(at) && stands(at, me) && facing(at, &h, me).score > 0;
}
void roomStart(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return void((sim.away = true, sim.movedAt = util::now()));
#endif
    g_home.pos = game::coords(me), g_home.heading = game::heading(me);
    util::log("studio: you're at (%.2f, %.2f, %.2f) facing %.2f", g_home.pos.x, g_home.pos.y, g_home.pos.z, g_home.heading);
    g_away = true, g_room = 0, g_here = g_still = false;
    hold(me, true);
    if (steady(me)) {
        if (const Spot s = nearYou(me, g_home.pos, g_home.heading); s.score > 0) {
            g_here = true;
            g_still = game::dist(s.at, g_home.pos) <= 0.05f;
            if (game::dist(s.at, g_home.pos) > 0.05f || std::fabs(s.heading - g_home.heading) > 0.01f) moveTo(me, s.at, s.heading);
            else g_spot = g_home.pos, g_spotHeading = g_home.heading;
            g_movedAt = -1e9;  // a few steps: nothing has to load after it
            g_phase = Phase::There;
            util::log("studio: where you stand: (%.2f, %.2f, %.2f) facing %.2f, %.1f m from where you were: %.1f m before, %.1f m behind", s.at.x, s.at.y, s.at.z, s.heading, game::dist(s.at, g_home.pos),
                      s.front, s.back);
            return;
        }
        util::log("studio: no room for the camera within 8 m of you: a room of the game");
    } else util::log("studio: you stand on something that moves, or in water: a room of the game");
    carAlong(me);
    tryRoom(me);
}
void roomStep(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return;
#endif
    if (!g_away || !game::exists(me) || (g_phase != Phase::Loading && g_phase != Phase::Home)) return;
    const double now = util::now();
    STREAMING::REQUEST_COLLISION_AT_COORD(g_spot);
    put(me, g_spot, g_spotHeading);
    const bool ground = ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me) != 0;
    if (g_phase == Phase::Home) {
        if (!ground) g_since = -1;
        else if (g_since < 0) g_since = now;
        return;
    }
    const bool ready = INTERIOR::IS_INTERIOR_READY(g_interior) != 0;
    const double waited = now - g_from;
    if (now >= g_nextSay) {
        g_nextSay = now + 1.0;
        util::log("studio: room: %.1f s: ready %d, ground %d, you're in interior %d", waited, int(ready), int(ground), INTERIOR::GET_INTERIOR_FROM_ENTITY(me));
    }
    // Its walls are there and the ground at its door: a moment for what stands in it, then a place inside is looked for
    if (!ground || !ready) g_since = -1;
    else if (g_since < 0) g_since = now;
    else if (now - g_since > 1.0) { g_phase = Phase::Search; return; }
    if (!ready && !g_asked && waited > 3.5) {
        g_asked = true;
        INTERIOR::UNPIN_INTERIOR(g_interior), INTERIOR::PIN_INTERIOR_IN_MEMORY(g_interior);
        util::log("studio: room: asked for once more");
    }
    if (waited > kReadyMost && g_phase == Phase::Loading) {
        util::log("studio: room: %s didn't load in %.0f s", kRooms[g_room].name, waited);
        ++g_room;
        tryRoom(me);
    }
}
bool roomReady(const Ped& me, std::string* where, bool* fallback) {
    *fallback = false;
#ifdef OBM_TEST
    if (sim.on) {
        while (util::now() - sim.movedAt < sim.loadsFor && !leaving()) WAIT(0);
        *where = "the test";
        return sim.room;
    }
#endif
    for (;;) {
        while (g_phase == Phase::Loading) { roomStep(me); WAIT(0); if (leaving() || !game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) return false; }
        if (g_phase == Phase::Search) {
            const Room& r = kRooms[g_room];
            bool in = false;
            auto take = [&](const Spot& s) {
                if (s.score <= 0) return false;
                moveTo(me, s.at, s.heading), g_movedAt = g_from;  // a few metres: not a move that anything has to load after
                int now = 0;
                for (const double from = util::now(); util::now() - from < kInsideMost && !in; WAIT(0)) put(me, g_spot, g_spotHeading), now = INTERIOR::GET_INTERIOR_FROM_ENTITY(me), in = now != 0 && now != -1;
                util::log("studio: %s: at (%.2f, %.2f, %.2f) facing %.2f the game says you're %s (%d)", r.name, g_spot.x, g_spot.y, g_spot.z, g_spotHeading, in ? "inside" : "outside", now);
                return in;
            };
            // its lamps come with the room they're in, which can be a moment after its walls
            for (const double from = util::now(); g_room == 0 && !in && util::now() - from < 3.0 && !leaving(); WAIT(200)) take(whiteSpot(game::vec(r.x, r.y, r.z + 1.f), 60.f, me));
            for (const float up : {0.f, 4.f, -4.f})  // its floor can be another than the door's
                if (!in && !leaving()) take(bestSpot(game::vec(r.x, r.y, r.z + 0.3f + kFloor + up), 14.f, 2.f, true, me));
            if (in) {
                g_phase = Phase::There;
            } else {
                util::log("studio: room: %s has no spot inside with room for the camera", r.name);
                ++g_room;
                tryRoom(me);
            }
            continue;
        }
        break;
    }
    *fallback = !g_here;
    if (g_phase == Phase::There) return *where = g_here ? "where you stand" : kRooms[g_room].name, true;
    return false;  // (nowhere: the way back is the visit's own)
}
// Let go before the screen opens (it has work to do with you): you have to stay standing there.
bool roomStand(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return sim.holdsFloor;
#endif
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    if (g_still) return true;  // (they stood there before)
    for (const double from = util::now(); util::now() - from < 0.4 || util::now() - g_movedAt < kSettle; WAIT(0))
        if (!game::exists(me) || std::fabs(game::coords(me).z - g_spot.z) > 0.8f) {
            util::log("studio: you didn't stay standing there");
            return false;
        }
    put(me, g_spot, g_spotHeading);
    return true;
}
void roomHome(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return;
#endif
    if (!g_away || !game::exists(me) || g_still) return;
    ENTITY::FREEZE_ENTITY_POSITION(me, TRUE);
    moveTo(me, g_home.pos, g_home.heading);
    carHome(false);
    g_since = -1;
    g_phase = Phase::Home;
}
void roomLeave(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return void(sim.away = false);
#endif
    if (!g_away) return;
    if (g_still) {  // where they are now is where they want to be: only what held them goes
        if (game::exists(me)) {
            g_held = true, hold(me, false);
            if (const Vector3 at = game::coords(me); game::dist(at, g_home.pos) > 8.f) put(me, g_home.pos, g_home.heading), util::log("studio: the game had put you %.1f m off: back", game::dist(at, g_home.pos));
        }
    } else if (game::exists(me)) {
        if (g_phase != Phase::Home) roomHome(me);
        bool ok = false;
        for (const double from = util::now(); util::now() - from < 20.0 && !ok;) {
            roomStep(me);
            WAIT(0);
            // the ground under the car too, though not for ever: it can stand a street away
            const bool car = !g_car.ours || !game::exists(g_car.v) || util::now() - from > 5.0 || ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(g_car.v);
            ok = car && g_since > 0 && util::now() - g_since > 0.3;
        }
        carHome(true);
        put(me, g_home.pos, g_home.heading);
        g_held = true;  // (another ped object of yours may not know it's held)
        hold(me, false);
        util::log("studio: back at (%.2f, %.2f, %.2f)%s", g_home.pos.x, g_home.pos.y, g_home.pos.z, ok ? "" : ", though the ground there was slow to load");
    } else {
        carHome(true);
    }
    g_phase = Phase::None;
    g_held = false;
    g_away = g_here = g_still = false;
}
// Out in the dark there's nothing to see by: two soft lights before you while the screen is open, as a photographer has them. Every frame.
void roomLight() {
#ifdef OBM_TEST
    if (sim.on) return;
#endif
    if (!g_away || !g_here || g_phase != Phase::There) return;
    const int hour = CLOCK::GET_CLOCK_HOURS();
    if (hour >= 7 && hour < 19) return;
    for (const float side : {-0.7f, 0.7f}) {
        const float a = g_spotHeading + side;
        GRAPHICS::DRAW_LIGHT_WITH_RANGE(game::vec(g_spot.x - std::sin(a) * 2.2f, g_spot.y + std::cos(a) * 2.2f, g_spot.z + 1.1f), 255, 244, 230, 7.f, side < 0 ? 90.f : 55.f);
    }
}
#ifdef OBM_TEST
bool roomTestNear(const RoomWorld& w, Vector3 pos, float heading, Place* at) {
    g_world = &w;
    const Spot s = nearYou(Ped{}, pos, heading);
    g_world = nullptr;
    *at = {s.at, s.heading};
    return s.score > 0;
}
bool roomTestWhite(const RoomWorld& w, Vector3 door, Place* at) {
    g_world = &w;
    const Spot s = whiteSpot(door, 60.f, Ped{});
    g_world = nullptr;
    *at = {s.at, s.heading};
    return s.score > 0;
}
bool roomTestInside(const RoomWorld& w, Vector3 door, Place* at) {
    g_world = &w;
    const Spot s = bestSpot(game::vec(door.x, door.y, door.z + 0.3f + kFloor), 14.f, 2.f, true, Ped{});
    g_world = nullptr;
    *at = {s.at, s.heading};
    return s.score > 0;
}
#endif
}  // namespace studio
