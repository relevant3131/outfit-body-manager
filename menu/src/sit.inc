// 2.0.0 beta 33 (Hanna, 30 Dec: "the emotes for sitting are all floating"): where a sitting or lying animation goes. Part of director.cpp.
//
// The game puts such an animation's seat at the very height it's asked for, and it was asked for at the middle of somebody standing, about a
// metre up. Now: ground ones start on the ground under them; seat ones on the seat that's there (behind them, in front, beside, or the edge
// they stand on), found with lines straight down; with nothing to sit on, a ground one plays instead. Then the hips are read, and somebody
// still over the ground (or in it) is moved onto it once. The log says each height.
int boneTag(const char* name);

struct Under { float z = 0; bool hit = false, person = false; };
Under under(const Ped& p, float x, float y, float top, float bottom) {
    engine::Vec3 at;
    engine::Handle on;
    Under u;
    if (engine::world::probe({x, y, top}, {x, y, bottom}, {p.a, p.b}, &at, &on) != engine::world::Probe::Hit) return u;
    u.person = on.valid() && game::isPed(Ped{on.a, on.b});
    u.hit = !u.person && std::isfinite(at.z), u.z = at.z;
    return u;
}

// What a set is made for, by its name: how high such a seat is over the floor (m), how deep at least, and for an edge they stand on, how far
// it goes down there and a bit further out (the legs).
enum class On { Ground, Lie, Seat };
struct Kind { const char* word; On on; float lo, hi, usual, deep, drop, legs; bool edge; };
const Kind& kindOf(const std::string& name, bool lying) {
    static const Kind kKinds[] = {
        {"Ground", On::Ground, 0, 0, 0, 0, 0, 0, false},
        {"Beach Chair", On::Lie, 0, 0, 0, 0, 0.15f, 0.15f, false},
        {"Sit Bed", On::Seat, 0.28f, 0.75f, 0.45f, 0.15f, 0.25f, 0.25f, false},
        {"Bed ", On::Lie, 0, 0, 0, 0, 0.15f, 0.15f, false},
        {"Onpicnictable", On::Seat, 0.60f, 0.95f, 0.75f, 0.15f, 0.25f, 0.25f, false},
        {"Ontable", On::Seat, 0.60f, 0.95f, 0.75f, 0.15f, 0.25f, 0.25f, false},
        {"Bar Stool", On::Seat, 0.60f, 0.95f, 0.75f, 0.15f, 0.40f, 0.40f, false},
        {"Railing", On::Seat, 0.70f, 1.20f, 0.95f, 0, 0.40f, 0.40f, false},
        {"Ledge", On::Seat, 0.30f, 1.25f, 0.50f, 0.15f, 0.30f, 0.30f, true},
        {"Bleachers", On::Seat, 0.28f, 0.95f, 0.45f, 0.15f, 0.25f, 0.25f, true},
        {"Curb", On::Seat, 0.08f, 0.32f, 0.15f, 0.15f, 0.07f, 0.07f, true},
        {"Steps", On::Seat, 0.14f, 0.62f, 0.34f, 0.15f, 0.10f, 0.25f, true},
        {"", On::Seat, 0.28f, 0.64f, 0.45f, 0.15f, 0.25f, 0.25f, false},  // chairs, benches, sofas
    };
    static const Kind kLie = {"", On::Lie, 0, 0, 0, 0, 0.15f, 0.15f, false};
    for (const Kind& k : kKinds)
        if (name.find(k.word) != std::string::npos) return lying && k.on == On::Seat ? kLie : k;
    return kLie;
}
// Sit and Lying Down, and the ones that sit or lie in the other groups (a drink on a bench, a phone on the sofa)
bool sitsOrLies(int group, const std::string& name) {
    if (group == 1 || group == 3) return true;
    return name.rfind("Vehicle", 0) != 0 && (name.rfind("Sit ", 0) == 0 || name.rfind("Lying ", 0) == 0 || name.find(" Sit ") != std::string::npos || name.find(" Lying ") != std::string::npos);
}

struct Sat {
    Ped ped;
    uint32_t hash = 0;
    std::string who;
    bool sits = false;          // hips on the surface; else feet on the floor
    bool leave = false;         // only told in the log (on a backrest, or put there by a scene)
    bool moved = false;         // moved by you since: where they stood before says nothing any more
    Vector3 stood{}, at{};      // where they stood (their middle), and where the animation is
    float stoodHead = 0, tall = 0.95f;  // tall: their middle over the floor, standing
    int looks = 0;              // 0 not read yet, 1 moved once and to be read again, 2 done
    double since = 0, windowAt = 0, overAt = 0;
    float low = 0, high = 0;
};
std::vector<Sat> g_sat;
Sat* satOf(const Ped& p) {
    for (Sat& s : g_sat)
        if (s.ped == p) return &s;
    return nullptr;
}
void put(const Ped& p, const Vector3& at) { ENTITY::SET_ENTITY_COORDS_NO_OFFSET(p, at, TRUE, TRUE, FALSE, -1.0f); }

struct Seat {
    Vector3 at{};
    float head = 0, floor = 0;
    bool known = false;     // there's something under them
    bool nothing = false;   // nothing to sit on
    bool flat = false;      // lying, on the bare ground
    const char* what = "as they are";
};
// from, head: where they stand and face. asTheyAre: Play Where They Stand (no looking around: a chair's height at their very spot).
Seat seatFor(const Ped& p, const Vector3& from, float head, const Kind& kind, bool asTheyAre) {
    Seat r;
    r.at = from, r.head = head;
    const Under own = under(p, from.x, from.y, from.z + 0.3f, from.z - 4.f);
    if (own.hit) r.floor = own.z;
    else {
        const float up = ENTITY::GET_ENTITY_HEIGHT_ABOVE_GROUND(p, FALSE);  // the game's own measure
        if (!(up > 0.2f && up < 4.f)) return r;
        r.floor = game::coords(p).z - up;
    }
    r.known = true, r.at.z = r.floor, r.what = "on the ground";
    const float floor = r.floor;
    constexpr float kNone = -99.f, kPerson = 99.f;
    auto rise = [&](float x, float y) {  // how much higher than their floor it is there
        const Under u = under(p, x, y, floor + 1.35f, floor - 1.2f);
        return u.person ? kPerson : u.hit ? u.z - floor : kNone;
    };
    struct Way { float x, y; };
    auto way = [&](float turn) { return Way{-std::sin(head + turn), std::cos(head + turn)}; };
    constexpr float kHalf = 3.14159265f, kQuarter = kHalf / 2;
    // the edge of what they stand on, that way (0: none), and how far down it goes
    float down = 0;
    auto edge = [&](Way w) {
        for (float d = 0.05f; d < 0.85f; d += 0.05f) {
            const float z = rise(from.x + w.x * d, from.y + w.y * d);
            if (z <= -kind.drop) return down = -rise(from.x + w.x * (d + 0.3f), from.y + w.y * (d + 0.3f)), down >= kind.legs ? d : 0.f;
            if (std::fabs(z) > 0.06f) return 0.f;
        }
        return 0.f;
    };
    if (kind.on == On::Ground) return r;
    if (asTheyAre || kind.on == On::Lie) {
        bool raised = false;
        for (float t : {0.f, kHalf, kQuarter, -kQuarter}) raised = raised || edge(way(t)) > 0;
        if (raised) r.what = "on what they stand on";
        else if (kind.on == On::Lie) r.flat = true;
        else r.at.z += kind.usual, r.what = "at a seat's height, where they stand";
        return r;
    }
    auto free = [&](float x, float y) {
        for (const Sat& s : g_sat)
            if (!(s.ped == p) && s.sits && std::hypot(s.at.x - x, s.at.y - y) < 0.45f) return false;
        return true;
    };
    auto onEdge = [&](float most) {  // most: no further down than that
        for (float t : {0.f, kQuarter, -kQuarter, kHalf}) {
            const Way w = way(t);
            const float e = edge(w);
            if (e <= 0 || down > most) continue;
            const float d = e - 0.2f;
            if (!free(from.x + w.x * d, from.y + w.y * d)) continue;
            r.at.x += w.x * d, r.at.y += w.y * d, r.head = head + t, r.what = "on the edge they stood on";
            return true;
        }
        return false;
    };
    auto onSeat = [&] {
        for (float t : {kHalf, 0.f, kQuarter, -kQuarter}) {
            const Way w = way(t);
            float first = 0, last = 0, z0 = 0;
            for (float d = 0.15f; d < 1.05f; d += 0.05f) {
                const float z = rise(from.x + w.x * d, from.y + w.y * d);
                if (z == kPerson) break;
                const bool fits = z >= kind.lo && z <= kind.hi && (first == 0 || std::fabs(z - z0) < 0.07f);
                if (fits && first == 0) first = d, z0 = z;
                if (fits) last = d;
                if (first > 0 && (!fits || last - first > 0.24f)) {
                    if (last - first >= kind.deep - 0.01f) break;
                    first = 0;  // too narrow: the top of something
                }
            }
            if (first == 0 || last - first < kind.deep - 0.01f) continue;
            const float d = kind.deep > 0 ? last : (first + last) / 2;
            const float x = from.x + w.x * d, y = from.y + w.y * d;
            if (!free(x, y)) continue;
            engine::Vec3 wall;
            if (engine::world::probe({from.x, from.y, floor + 1.28f}, {x, y, floor + 1.28f}, {p.a, p.b}, &wall, nullptr) == engine::world::Probe::Hit) continue;  // on the other side of a wall
            const float z = rise(x, y);
            // facing: away from a backrest or a wall; without one, to where they stood
            float bx = 0, by = 0;
            for (int i = 0; i < 8; ++i) {
                const float a = head + float(i) * kHalf / 4, ax = -std::sin(a), ay = std::cos(a), h = rise(x + ax * 0.4f, y + ay * 0.4f);
                if (h != kPerson && h > z + 0.34f) bx += ax, by += ay;
            }
            float fx = -w.x, fy = -w.y;
            if (const float l = std::hypot(bx, by); l > 0.7f && rise(x - bx / l * 0.4f, y - by / l * 0.4f) < z + 0.34f) fx = -bx / l, fy = -by / l;
            r.at.x = x, r.at.y = y, r.at.z = floor + z, r.head = std::atan2(-fx, fy);
            r.what = t == kHalf ? "on the seat behind them" : t == 0 ? "on the seat in front of them" : "on the seat beside them";
            return true;
        }
        return false;
    };
    constexpr float kAny = 1000.f;
    // on a chair already (you put them on it): that one, and not the table next to it
    if (kind.edge ? onEdge(kAny) || onSeat() : onEdge(kind.hi + 0.1f) || onSeat() || onEdge(kAny)) return r;
    r.nothing = true;
    return r;
}
// Nothing to sit on: the ground one that does the same, or just sitting there.
const AnimEntry* groundOne(const std::string& name) {
    static const char* const kLike[][2] = {
        {"Passedout", "Ground Passedout (Female, Male)"}, {"Drink", "Sit Ground Drink (Female, Male)"}, {"Smoke", "Sit Ground Smoke (Female, Male) #1"},
        {"Cellphone", "Sit Ground Cellphone (Female, Male) #1"}, {"Read", "Ground Read Book (Female, Male)"}, {"Eat Handheld", "Ground Eat Handheld Food Sandwich (Female, Male)"},
        {"Sun Lotion", "Ground Apply Sun Lotion (Female, Male)"}, {"Exhausted", "Ground Exhausted (Female, Male)"}, {"Bored", "Ground Bored (Female, Male)"}, {"", "Ground (Female, Male) #1"},
    };
    for (const auto& l : kLike) {
        if (name.find(l[0]) == std::string::npos) continue;
        for (const AnimEntry& a : kAnims)
            if (!std::strcmp(a.name, l[1])) return &a;
    }
    return nullptr;
}

// Where they'd stand if they got up now.
Vector3 backUp(const Sat& s) {
    if (!s.moved) return s.stood;
    Vector3 c = game::coords(s.ped);
    const Under u = under(s.ped, c.x, c.y, c.z + 0.3f, c.z - 1.5f);
    c.z = (u.hit ? u.z : c.z) + s.tall;
    return c;
}
void satMoved(const Ped& p, const Vector3& to) {  // place(): you put them somewhere else, and that's where they stay
    if (Sat* s = satOf(p)) s->moved = true, s->looks = 2, s->at = to;
}
// A bone's height, by the pair of them. False: that body doesn't have them.
bool heightOf(const Ped& p, const char* left, const char* right, float* a, float* b) {
    const Vector3 c = game::coords(p), l = PED::GET_PED_BONE_COORDS(p, boneTag(left), Vector3{}), r = PED::GET_PED_BONE_COORDS(p, boneTag(right), Vector3{});
    *a = l.z, *b = r.z;
    const float x = game::dist(c, l), y = game::dist(c, r);
    return x > 0.02f && x < 2.f && y > 0.02f && y < 2.f;
}
void satTick(double now) {
    for (size_t i = 0; i < g_sat.size();) {
        Sat& s = g_sat[i];
        const Ped p = s.ped;
        auto drop = [&] { g_sat.erase(g_sat.begin() + long(i)); };
        if (!game::exists(p) || ENTITY::IS_ENTITY_DEAD(p) || PED::IS_PED_IN_ANY_VEHICLE(p, FALSE, FALSE, FALSE)) { drop(); continue; }
        const Vector3 c = game::coords(p);
        if (!playing(p, s.hash)) {  // got up: on their feet, and not with their middle down where the seat was
            if (s.overAt == 0) s.overAt = now;
            if (now - s.overAt < 0.6 && c.z > s.at.z - 0.5f) { ++i; continue; }
            const Vector3 to = s.sits ? backUp(s) : c;
            if (to.z - c.z > s.tall * 0.4f && std::hypot(c.x - s.at.x, c.y - s.at.y) < 3.f && !PED::IS_PED_RAGDOLL(p)) {
                put(p, to);
                util::log("director: %s got up %.2f m too low and was put on their feet", s.who.c_str(), to.z - c.z);
            }
            drop();
            continue;
        }
        s.overAt = 0;
        if (s.looks == 2) {
            if (s.sits) ++i;
            else drop();
            continue;
        }
        const double in = now - s.since;
        if (in < 1.0) { ++i; continue; }
        // the hips (standing: the lowest of the feet and the hips), once they've been still for a moment; ones that never are, their lowest
        float z = 0, other = 0, footL = 0, footR = 0;
        if (!heightOf(p, "SKEL_L_Thigh", "SKEL_R_Thigh", &z, &other) || (!s.sits && !heightOf(p, "SKEL_L_Foot", "SKEL_R_Foot", &footL, &footR))) {
            util::log("director: %s's bones can't be read: left as it is, their middle at %.2f, asked for at %.2f", s.who.c_str(), c.z, s.at.z);
            s.looks = 2, ++i;
            continue;
        }
        z = s.sits ? (z + other) / 2 : std::min({z, other, footL, footR});
        if (s.windowAt == 0 || (in < 4.5 && std::max(s.high, z) - std::min(s.low, z) > 0.05f)) s.windowAt = now, s.low = s.high = z;
        s.low = std::min(s.low, z), s.high = std::max(s.high, z);
        if (!(now - s.windowAt > 0.8 && (in > 6.0 || s.high - s.low <= 0.05f))) { ++i; continue; }
        float ground = s.at.z;
        if (!s.sits) {  // what's under them now: a lift or a boat may have moved
            const Under u = under(p, c.x, c.y, c.z + 0.3f, c.z - 4.f);
            if (!u.hit) { drop(); continue; }
            ground = u.z;
        }
        const float over = s.low - ground;
        // sitting or lying, the hips' joint is 5 to 20 cm over what they're on; a foot's joint about 10
        const float off = s.sits ? (over > 0.24f || over < -0.03f ? over - 0.11f : 0.f) : over > 0.3f ? over - 0.1f : 0.f;
        const bool move = off != 0 && s.looks == 0 && !s.leave && std::fabs(off) < 2.5f;
        if (s.sits || off != 0)
            util::log("director: %s's %s %.2f m over the %s (%.2f), their middle at %.2f%s", s.who.c_str(), s.sits ? "hips are" : "feet are", over, s.sits ? "surface" : "floor", ground, c.z,
                      move ? util::fmt(": moved %.2f m %s", std::fabs(off), off > 0 ? "down" : "up").c_str() : s.looks == 1 ? off != 0 ? ", after the move: it didn't help" : ", after the move" : "");
        s.looks = move ? 1 : 2;
        if (move) put(p, Vector3{c.x, c.y, c.z - off, 0.f}), s.since = now, s.windowAt = 0;
        ++i;
    }
}
