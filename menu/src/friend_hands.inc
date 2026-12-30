// Outfit & Body Manager 2.0.0 beta 32 - hand in hand with a friend (part of friend.cpp). Nothing here runs until Hold Hands is picked.
// Nobody has seen yet which way works for somebody the game didn't cast, so there are three, tried one after the other while you walk. Whether
// one works is measured, not guessed: your hand and theirs have to be in the same place for a while. What works is kept for the rest of the
// session, and each try is in the log before and after it's asked for. The ones that turn out not to work come out again.
//   1, 2  the game's own walk for two (the task it calls follow and converse), in the style it has for holding hands. The style is a number;
//         the game's data has it 5th with "hangout" counted and 4th without
//   3     ours: they walk right beside you, and both arms reach for one point between you
constexpr uint64_t kWalkWith = 0xF78CE8CD753892EBull;   // TASK_WANDER_AND_CONVERSE_WITH_PED (ped, with whom, bool, bool); it reads the first two only
constexpr uint64_t kWalkStyle = 0xEA9D86AA43C6E811ull;  // (ped, number of the style): on a ped who has that task
constexpr int kWalkTask = 60;                           // the task's number for GET_SCRIPT_TASK_STATUS
constexpr int kLeftHand = 34606, kRightHand = 22798;    // SKEL_L_Hand and SKEL_R_Hand, numbered GTA VI's way (director.cpp, boneTag)
constexpr int kLeftArm = 3, kRightArm = 4;              // which arm SET_IK_TARGET moves
constexpr float kTouch = 0.17f;                         // hands this close hold each other

struct HandWay { const char* name; int style; double secs; };  // secs: how long it gets while you walk
constexpr HandWay kHandWays[] = {{"the game's own walk, style 4", 4, 6.0}, {"the game's own walk, style 3", 3, 6.0}, {"ours, arms reaching for each other", -1, 9.0}};
constexpr int kHandWayCount = 3;

struct Hands {
    bool on = false, styled = false, held = false;
    int way = 0;
    double askedAt = 0, last = 0, walked = 0, touched = 0, pacedAt = -1e9;
    float best = 99.f, pace = 0;
    Vector3 mid{};       // where the hands meet, from you
    bool reaching = false;
} g_hands;
int g_handWay = 0;           // the way to start with: what worked last time

// How far your hand is from theirs, the closer pair of the two. 99: a hand that can't be found.
float handGap(const Ped& me) {
    const auto gap = [&](int mine, int theirs) {
        const Vector3 a = PED::GET_PED_BONE_COORDS(me, mine, Vector3{}), b = PED::GET_PED_BONE_COORDS(g_f.ped, theirs, Vector3{});
        return game::dist(a, game::coords(me)) < 2.f && game::dist(b, game::coords(g_f.ped)) < 2.f ? game::dist(a, b) : 99.f;
    };
    return std::min(gap(kLeftHand, kRightHand), gap(kRightHand, kLeftHand));
}
void askWay(double now) {
    const Ped me = game::me();
    const HandWay& way = kHandWays[g_hands.way];
    const int which = g_hands.way;
    g_hands = Hands{};
    g_hands.on = true, g_hands.way = which, g_hands.askedAt = g_hands.last = now;
    util::log("friend: holding hands with %s, way %d of %d (%s): asking now", name(), which + 1, kHandWayCount, way.name);
    if (way.style >= 0) {
        vh::invoke<void>(kWalkWith, g_f.ped, me, BOOL(FALSE), BOOL(FALSE));
        util::log("friend: way %d asked", which + 1);
    }
}
void letGoHands(const char* why) {
    if (!g_hands.on) return;
    util::log("friend: hands let go (%s)%s", why, g_hands.held ? "" : ", before they held");
    g_hands = Hands{};
    if (g_f.stage == WITH && alive(g_f.ped)) TASK::CLEAR_PED_TASKS(g_f.ped, FALSE, FALSE), walkAgain(util::now());
    ui::refresh();
}
void holdHands() {
    const Ped me = game::me();
    if (g_f.stage != WITH || !alive(g_f.ped) || !alive(me) || unsettled(me)) return util::toast("Not right now");
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::IS_PED_IN_ANY_VEHICLE(g_f.ped, FALSE, FALSE, FALSE)) return util::toast("On foot only");
    if (g_w.fighting) return util::toast("Not in a fight");
    if (game::dist(game::coords(me), game::coords(g_f.ped)) > 12.f) return util::toast("%s is too far away", name());
    endPose("hand in hand");
    g_hands.way = g_handWay;
    askWay(util::now());
    util::toast("Walk slowly with %s", name());
    ui::refresh();
}
void nextWay(double now, const char* why, float d) {
    util::log("friend: way %d doesn't hold hands: %s (hands %.2f m apart at best, %s %.1f m away)", g_hands.way + 1, why, g_hands.best, name(), d);
    TASK::CLEAR_PED_TASKS(g_f.ped, FALSE, FALSE);
    if (++g_hands.way < kHandWayCount) return askWay(now);
    g_handWay = 0;
    letGoHands("no way worked");
    util::notify("Holding hands didn't work here. The log has what happened.");
}
// Ours: right beside you on your left, your left hand and their right one at one point between you.
void reach(const Ped& me, double now, float speed) {
    const float pace = speed > 4.5f ? 3.f : speed > 2.2f ? 2.f : 1.f;
    if (pace != g_hands.pace && now - g_hands.pacedAt > 0.7) {
        TASK::TASK_FOLLOW_TO_OFFSET_OF_ENTITY(g_f.ped, me, Vector3{-0.6f, 0.1f, 0.f, 0.f}, pace, -1, 0.15f, TRUE, FALSE, FALSE, FALSE, FALSE);
        g_hands.pace = pace, g_hands.pacedAt = now;
    }
    const Vector3 rel = ENTITY::GET_OFFSET_FROM_ENTITY_GIVEN_WORLD_COORDS(me, game::coords(g_f.ped));
    const bool beside = rel.x < -0.25f && rel.x > -1.15f && std::fabs(rel.y) < 0.65f && std::fabs(rel.z) < 0.5f && speed < 3.f;
    if (!beside) return void(g_hands.reaching = false);  // no arm is asked for: the game brings both back by itself
    const Vector3 mid{rel.x * 0.5f, rel.y * 0.5f + 0.05f, rel.z * 0.5f - 0.2f, 0.f};
    if (!g_hands.reaching) g_hands.mid = mid, g_hands.reaching = true;
    g_hands.mid.x += (mid.x - g_hands.mid.x) * 0.15f, g_hands.mid.y += (mid.y - g_hands.mid.y) * 0.15f, g_hands.mid.z += (mid.z - g_hands.mid.z) * 0.15f;
    const bool say = first("arms");
    if (say) util::log("friend: way 3: the arms are asked for now");
    PED::SET_IK_TARGET(me, kLeftArm, me, -1, g_hands.mid, 0, 400, 400);
    PED::SET_IK_TARGET(g_f.ped, kRightArm, me, -1, g_hands.mid, 0, 400, 400);
    if (say) util::log("friend: way 3: the arms were asked for");
}
// Every frame while it's on.
void handsTick(double now) {
    Hands& h = g_hands;
    if (g_f.stage != WITH) return void(h = Hands{});  // gone, down or away: there's nobody to let go of
    const Ped me = game::me();
    if (!alive(me) || !alive(g_f.ped) || unsettled(me) || stepAside()) return letGoHands("not now");
    if (g_w.fighting) return letGoHands("a fight");
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) return letGoHands("a car");
    if (PED::IS_PED_SWIMMING(me)) return letGoHands("water");
    const float d = game::dist(game::coords(me), game::coords(g_f.ped)), speed = ENTITY::GET_ENTITY_SPEED(me);
    if (d > 25.f) return letGoHands("too far apart");
    const double dt = std::min(std::max(now - h.last, 0.0), 0.1);
    h.last = now;
    const HandWay& way = kHandWays[h.way];
    if (way.style < 0) reach(me, now, speed);
    else if (!h.styled) {
        const int task = TASK::GET_SCRIPT_TASK_STATUS(g_f.ped, kWalkTask, FALSE);
        if (task != 1) return now - h.askedAt > 2.5 ? nextWay(now, util::fmt("the task didn't start (%d)", task).c_str(), d) : void();
        if (now - h.askedAt < 0.5) return;
        util::log("friend: way %d: style %d is asked for now", h.way + 1, way.style);
        vh::invoke<void>(kWalkStyle, g_f.ped, way.style);
        util::log("friend: way %d: style %d was asked for", h.way + 1, way.style);
        h.styled = true;
    }
    if (h.held) return;
    const float gap = handGap(me);
    h.best = std::min(h.best, gap);
    h.touched = gap < kTouch ? h.touched + dt : 0;
    if (h.touched > 1.2) {
        h.held = true, g_handWay = h.way;
        util::log("friend: hand in hand with %s: way %d (%s) works, hands %.2f m apart", name(), h.way + 1, way.name, gap);
        return;
    }
    if (speed > 0.4f && speed < 3.f) h.walked += dt;
    if (way.style >= 0 && d > 9.f && now - h.askedAt > 3.0) return nextWay(now, "they walk off", d);
    if (h.walked > way.secs) nextWay(now, "not in all that walking", d);
}
