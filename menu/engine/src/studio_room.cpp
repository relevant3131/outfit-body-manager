// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: where it opens, and the way back.
//
// The game has a photo studio of its own (Jet Set Photography, an interior in Vice City with a backdrop and softboxes). You're
// held still while it loads, and put on the spot in it that has room for the screen's camera and a wall behind you. When it
// can't be used the next room is tried, and where you stand is the last one. The way back is the exact spot and facing you
// had; the car you came in is held where it is meanwhile. Time and weather aren't touched. Worker fiber.
#include "studio.h"

#include <algorithm>
#include <cstring>

namespace studio {
namespace {
constexpr Room kRooms[] = {{"Jet Set Photography", -1669.2f, 246.4f, 3.5f}, {"Car Showroom", -1719.9f, 240.3f, -78.0f}};
constexpr float kFloor = 1.027f;  // from the floor to where a standing lead's position is
bool g_away = false, g_held = false, g_carHeld = false;
Place g_home;                     // where you were
Vector3 g_spot{};                 // where you are held
float g_spotHeading = 0;
Vehicle g_car{};
Vector3 g_carAt{};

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
// Held at `at` until what's around it has loaded.
bool loaded(const Ped& me, Vector3 at, float heading, int interior, double most) {
    const double from = util::now();
    double since = -1;
    while (util::now() - from < most) {
        if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) return false;
        STREAMING::REQUEST_COLLISION_AT_COORD(at);
        put(me, at, heading);
        const bool in = !interior || INTERIOR::IS_INTERIOR_READY(interior);
        if (in && ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me)) {
            if (since < 0) since = util::now();
            if (util::now() - since > 0.7) return true;  // a moment more: furniture comes after the walls
        } else since = -1;
        WAIT(0);
    }
    return false;
}
bool enterRoom(const Ped& me, const Room& r) {
    const Vector3 at = game::vec(r.x, r.y, r.z + 1.f);
    const int in = INTERIOR::GET_INTERIOR_AT_COORDS(at);
    const bool valid = in != 0 && in != -1 && INTERIOR::IS_VALID_INTERIOR(in);
    util::log("studio: room: %s, interior %d%s", r.name, in, valid ? "" : " (not known to the game now)");
    if (valid) INTERIOR::PIN_INTERIOR_IN_MEMORY(in);
    g_away = true;
    hold(me, true);
    bool ok = loaded(me, at, 0.f, valid ? in : 0, 20.0);
    int now = INTERIOR::GET_INTERIOR_FROM_ENTITY(me);
    if (ok && !valid) ok = now != 0 && now != -1;  // it has to be indoors
    Spot s;
    if (ok) {
        const float down = floorUnder(game::vec(at.x, at.y, at.z + 0.3f), me);
        if (down < 0.f) util::log("studio: room: no floor under it"), ok = false;
        else s = bestSpot(game::vec(at.x, at.y, at.z + 0.3f - down + kFloor), 7.f, me), ok = s.score > 0;
    } else util::log("studio: room: it didn't load (interior ready %d, ground %d)", valid ? int(INTERIOR::IS_INTERIOR_READY(in)) : -1, int(ENTITY::HAS_COLLISION_LOADED_AROUND_ENTITY(me)));
    if (valid) INTERIOR::UNPIN_INTERIOR(in);
    if (!ok) return false;
    g_spot = s.at, g_spotHeading = s.heading;
    put(me, g_spot, g_spotHeading);
    return true;
}
}  // namespace

bool roomAway() { return g_away; }
// Let go before the screen opens (it has work to do with you): you have to stay standing there.
bool roomStand(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return sim.holdsFloor;
#endif
    ENTITY::FREEZE_ENTITY_POSITION(me, FALSE);
    for (const double from = util::now(); util::now() - from < 0.7; WAIT(0))
        if (!game::exists(me) || std::fabs(game::coords(me).z - g_spot.z) > 0.8f) {
            util::log("studio: you didn't stay standing there");
            return false;
        }
    put(me, g_spot, g_spotHeading);
    return true;
}
bool roomEnter(const Ped& me, std::string* where) {
#ifdef OBM_TEST
    if (sim.on) return *where = "the test", sim.away = sim.room;
#endif
    g_home.pos = game::coords(me), g_home.heading = game::heading(me);
    util::log("studio: you're at (%.2f, %.2f, %.2f) facing %.2f", g_home.pos.x, g_home.pos.y, g_home.pos.z, g_home.heading);
    g_car = PLAYER::GET_PLAYERS_LAST_VEHICLE();
    g_carHeld = game::exists(g_car) && game::dist(game::coords(g_car), g_home.pos) < 150.f;
    if (g_carHeld) {  // where it stands while you're away: nothing under it is loaded then, and the game would tidy it up
        g_carAt = game::coords(g_car);
        ENTITY::SET_ENTITY_AS_MISSION_ENTITY(g_car, TRUE, TRUE);
        ENTITY::FREEZE_ENTITY_POSITION(g_car, TRUE);
    }
    for (const Room& r : kRooms)
        if (enterRoom(me, r)) {
            *where = r.name;
            util::log("studio: in %s at (%.2f, %.2f, %.2f)", r.name, g_spot.x, g_spot.y, g_spot.z);
            return true;
        }
    roomLeave(me);
    // Where you stand, when there's room for the camera
    g_away = true;
    const Spot s = bestSpot(g_home.pos, 2.f, me);
    if (s.score <= 0) return g_away = false, util::log("studio: no room for the camera here either"), false;
    g_spot = s.at, g_spotHeading = s.heading;
    hold(me, true);
    put(me, g_spot, g_spotHeading);
    *where = "where you stand";
    return true;
}
void roomLeave(const Ped& me) {
#ifdef OBM_TEST
    if (sim.on) return void(sim.away = false);
#endif
    if (!g_away) return;
    if (game::exists(me)) {
        const bool ok = loaded(me, g_home.pos, g_home.heading, 0, 20.0);
        put(me, g_home.pos, g_home.heading);
        g_held = true;  // (another ped object of yours may not know it's held)
        hold(me, false);
        util::log("studio: back at (%.2f, %.2f, %.2f)%s", g_home.pos.x, g_home.pos.y, g_home.pos.z, ok ? "" : ", though the ground there was slow to load");
    }
    if (g_carHeld) {
        if (game::exists(g_car)) {
            ENTITY::FREEZE_ENTITY_POSITION(g_car, FALSE);  // (it stays kept in the world: one too many is better than yours gone)
            util::log("studio: the car is where it was (%.1f m off)", game::dist(game::coords(g_car), g_carAt));
        } else util::log("studio: the car is gone");
    }
    g_carHeld = false;
    g_held = false;
    g_away = false;
}
}  // namespace studio
