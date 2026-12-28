// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: where it opens, and the way back.
//
// The game has a photo studio of its own (Jet Set Photography, an interior in Vice City with a backdrop and softboxes). You're
// held still while it loads, on a spot in it that's known to have room for the screen's camera and a wall behind you; when that
// spot doesn't hold, a better one is looked for. A room is asked for as soon as its row is chosen in the menu and then stays in the
// game's memory: on Nate's PC it loaded in 4 s the first time and not at all the second, after it had been let go in between.
// When it can't be used, where you stand is the place. The way back is the exact spot and facing you had. Your car comes along,
// unseen and out of the way, since the game takes away a car that's left kilometres behind. Time and weather aren't touched.
// Nothing here waits longer than a frame but roomReady, roomStand and roomLeave: the rest of a visit goes on meanwhile. Worker fiber.
#include "studio.h"

#include <algorithm>
#include <cstring>

namespace studio {
namespace {
// The spot: of the 939 ways to stand there that were looked at in the game, the best (6 m free before you, a wall 1.8 m behind).
struct Room { const char* name; float x, y, z; float sx, sy, sz, facing; };
constexpr Room kRooms[] = {{"Jet Set Photography", -1669.2f, 246.4f, 3.5f, -1662.20f, 250.40f, 3.37f, 4.19f}, {"Car Showroom", -1719.9f, 240.3f, -78.0f, 0, 0, 0, 0}};
constexpr int kRoomCount = int(sizeof kRooms / sizeof kRooms[0]);
constexpr float kFloor = 1.027f;      // from the floor to where a standing lead's position is
constexpr double kReadyMost = 8.0;    // s for a room to load: it took 4 on Nate's PC
constexpr double kSettle = 2.5;       // s since the move before the screen opens: one opened right after it can close by itself
enum class Phase { None, Loading, Search, There, NoRoom, Home };
Phase g_phase = Phase::None;
int g_room = 0, g_interior = 0;       // the one being tried
double g_from = 0, g_since = -1, g_nextLook = 0, g_nextSay = 0, g_movedAt = -1e9;
bool g_asked = false;                 // asked for once more
bool g_warm[kRoomCount] = {};         // asked for, and never let go again while the game runs
bool g_away = false, g_held = false;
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
bool hit(Vector3 from, Vector3 to, int what, const Ped& but, Vector3* at) {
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
float freeWay(Vector3 at, float heading, float reach, const Ped& me, bool wide) {
    float room = reach;
    for (const float side : {-0.16f, 0.f, 0.16f}) {
        if (!wide && side != 0.f) continue;
        for (const float up : {0.6f, 0.1f, -0.5f}) {
            const float a = heading + side;
            const Vector3 from = game::vec(at.x, at.y, at.z + up), to = game::vec(at.x - std::sin(a) * reach, at.y + std::cos(a) * reach, at.z + up);
            Vector3 e;
            if (hit(from, to, 1 | 2 | 16, me, &e)) room = std::min(room, game::dist(from, e));
        }
    }
    return room;
}
float floorUnder(Vector3 at, const Ped& me) {  // how far down it is; below 0: none within 2.5 m
    Vector3 e;
    return hit(at, game::vec(at.x, at.y, at.z - 2.5f), 1 | 16, me, &e) ? at.z - e.z : -1.f;
}
struct Spot { Vector3 at{}; float heading = 0, score = -1, front = 0, back = 0; };
// The best spot within `reach` metres of `from` that's in the same room. from: standing height over the floor.
Spot bestSpot(Vector3 from, float reach, const Ped& me) {
    std::vector<Spot> good;
    int asked = 0, floors = 0;
    const int steps = int(reach);
    for (int ix = -steps; ix <= steps; ++ix)
        for (int iy = -steps; iy <= steps; ++iy) {
            Vector3 at = game::vec(from.x + float(ix), from.y + float(iy), from.z);
            Vector3 e;
            if ((ix || iy) && hit(from, at, 1, me, &e)) continue;  // behind a wall: another room
            const float down = floorUnder(game::vec(at.x, at.y, at.z + 0.3f), me);
            if (down < 0.f) continue;
            at.z = at.z + 0.3f - down + kFloor;
            if (std::fabs(at.z - from.z) > 0.6f) continue;  // on a table, a step, or a floor below
            if (hit(at, game::vec(at.x, at.y, at.z + 1.2f), 1 | 16, me, &e)) continue;  // no headroom
            ++floors;
            for (int d = 0; d < 12; ++d) {
                const float h = float(d) * 0.5235988f;
                Spot s;
                s.at = at, s.heading = h;
                s.front = freeWay(at, h, 6.f, me, true);
                if (s.front < 3.4f) continue;
                s.back = freeWay(at, h + 3.1415927f, 5.f, me, false);
                s.score = spotScore(s.front, s.back, freeWay(at, h + 1.5707963f, 2.f, me, false), freeWay(at, h - 1.5707963f, 2.f, me, false));
                if (s.score > 0) good.push_back(s);
            }
            if (++asked % 6 == 0) WAIT(0);
        }
    std::sort(good.begin(), good.end(), [](const Spot& a, const Spot& b) { return a.score > b.score; });
    util::log("studio: %d places to stand looked at, %zu ways to face with room for the camera", floors, good.size());
    for (size_t i = 0; i < good.size() && i < 5; ++i)
        util::log("studio:   (%.2f, %.2f, %.2f) facing %.2f: %.1f m before, %.1f m behind, score %.2f", good[i].at.x, good[i].at.y, good[i].at.z, good[i].heading,
                  good[i].front, good[i].back, good[i].score);
    return good.empty() ? Spot{} : good.front();
}
// Is there a floor right under this spot, headroom, and space for the camera?
bool holds(Vector3 at, float heading, const Ped& me) {
    const float down = floorUnder(game::vec(at.x, at.y, at.z + 0.3f), me);
    if (down < 0.f || std::fabs(down - 0.3f - kFloor) > 0.15f) return false;
    Vector3 e;
    if (hit(at, game::vec(at.x, at.y, at.z + 1.2f), 1 | 16, me, &e)) return false;
    return spotScore(freeWay(at, heading, 6.f, me, true), freeWay(at, heading + 3.1415927f, 5.f, me, false), freeWay(at, heading + 1.5707963f, 2.f, me, false),
                     freeWay(at, heading - 1.5707963f, 2.f, me, false)) > 0;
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
        moveTo(me, r.sx != 0.f ? game::vec(r.sx, r.sy, r.sz) : game::vec(r.x, r.y, r.z + 1.f), r.facing);
        carAt(game::vec(g_spot.x, g_spot.y, g_spot.z + 12.f));
        g_phase = Phase::Loading;
        return;
    }
    g_phase = Phase::NoRoom;
}
}  // namespace

// Before a visit, while its row is chosen: the room loads meanwhile, and you stay where you are.
void roomWarm() {
#ifdef OBM_TEST
    if (sim.on) return void(++sim.warmed);
#endif
    warm(0);
}
bool roomAway() {
#ifdef OBM_TEST
    if (sim.on) return sim.away;
#endif
    return g_away;
}
void roomStart(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return void((sim.away = true, sim.movedAt = util::now()));
#endif
    g_home.pos = game::coords(me), g_home.heading = game::heading(me);
    util::log("studio: you're at (%.2f, %.2f, %.2f) facing %.2f", g_home.pos.x, g_home.pos.y, g_home.pos.z, g_home.heading);
    g_away = true, g_room = 0;
    hold(me, true);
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
    // What it says about itself counts, and after a while what's really there: walls and a floor where they should be
    if (ground && (ready || (waited > 2.0 && INTERIOR::GET_INTERIOR_FROM_ENTITY(me) == g_interior))) {
        if (g_since < 0) g_since = now;
        if (now < g_nextLook) return;
        g_nextLook = now + 0.1;
        const Room& r = kRooms[g_room];
        const bool good = r.sx != 0.f && holds(g_spot, g_spotHeading, me);
        if (good && now - g_since > 0.2) {
            g_phase = Phase::There;
            util::log("studio: in %s at (%.2f, %.2f, %.2f) after %.1f s%s", r.name, g_spot.x, g_spot.y, g_spot.z, waited, ready ? "" : ", though it doesn't say it's ready");
            return;
        }
        if (!good && now - g_since > 1.0) { g_phase = Phase::Search; return; }  // furniture comes after the walls: a moment, then another spot
    } else {
        g_since = -1;
    }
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
            const float down = floorUnder(game::vec(r.x, r.y, r.z + 1.3f), me);
            const Spot s = down < 0.f ? Spot{} : bestSpot(game::vec(r.x, r.y, r.z + 1.3f - down + kFloor), 7.f, me);
            if (s.score > 0) {
                moveTo(me, s.at, s.heading), g_movedAt = g_from;  // a few metres: not a move that anything has to load after
                g_phase = Phase::There;
                util::log("studio: in %s at (%.2f, %.2f, %.2f), another spot than the known one", r.name, g_spot.x, g_spot.y, g_spot.z);
            } else {
                util::log("studio: room: %s has no spot with room for the camera", r.name);
                ++g_room;
                tryRoom(me);
            }
            continue;
        }
        break;
    }
    if (g_phase == Phase::There) return *where = kRooms[g_room].name, true;
    if (leaving()) return false;
    // Where you stand, when there's room for the camera
    *fallback = true;
    roomHome(me);
    for (const double from = util::now(); util::now() - from < 15.0 && !(g_since > 0 && util::now() - g_since > 0.3); WAIT(0)) roomStep(me);
    carHome(true);
    const Spot s = bestSpot(g_home.pos, 2.f, me);
    if (s.score <= 0) return util::log("studio: no room for the camera here either"), false;
    moveTo(me, s.at, s.heading);
    g_phase = Phase::There;
    *where = "where you stand";
    return true;
}
// Let go before the screen opens (it has work to do with you): you have to stay standing there.
bool roomStand(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return sim.holdsFloor;
#endif
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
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
    if (!g_away || !game::exists(me)) return;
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
    if (game::exists(me)) {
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
    g_away = false;
}
}  // namespace studio
