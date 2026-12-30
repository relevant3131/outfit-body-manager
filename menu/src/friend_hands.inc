// Outfit & Body Manager 2.0.0 beta 33 - hand in hand with a friend (part of friend.cpp). Nothing here runs until Hold Hands is picked.
// You lead the way and the pace, as with Jason and Lucia: the friend gets the game's own task for following somebody at their side (it calls it
// follow and converse) in the style it has for holding hands, and keeps it until you let go. Beta 32 asked for the same task through the game's
// "wander and converse", where the friend is the one who picks the way and the pace: "too fast for walking and too slow for speed walking" (Hanna,
// 30 Dec 2026), and the hands slipped apart.
// If the friend still doesn't keep your pace by then, their speed over the ground is held to yours: the gait that gives it for their legs (the game
// works that out per ped), then the rate of their steps for what's left. It's measured, never a table, so it goes for any two adults.
constexpr uint64_t kFollowWith = 0x18C6D4AAB7600333ull; // TASK_FOLLOW_AND_CONVERSE_WITH_PED (ped, whom, bool, bool, float, float, flags, float x4, style, entity)
constexpr uint64_t kWalkStyle = 0xEA9D86AA43C6E811ull;  // (ped, number of the style): on a ped who has that task
constexpr uint64_t kGaitFor = 0xF9862919B940D57Eull;    // (ped, metres a second) -> the gait: 1 walks, 2 runs, 3 sprints
constexpr uint64_t kGaitMin = 0x966C42A658E1B4E8ull, kGaitMax = 0xBD882D146BFE0D2Dull;          // (ped, gait)
constexpr uint64_t kGaitMinOff = 0xE15FC0E50D632A34ull, kGaitMaxOff = 0x213B0A1D34B279B2ull;    // (ped)
constexpr uint64_t kStepRate = 0x5AF5C62EF7A407F0ull, kStepRateOff = 0xA61F8F084BE6748Aull;     // (ped, rate) and (ped): it stays until taken off
constexpr int kWalkTask = 60;                           // the task's number for GET_SCRIPT_TASK_STATUS
constexpr int kHandStyle = 4, kBuddyStyle = 1;          // among that task's styles: holding hands, and two friends side by side
constexpr int kLeftHand = 34606, kRightHand = 22798;    // SKEL_L_Hand and SKEL_R_Hand, numbered GTA VI's way (director.cpp, boneTag)
constexpr float kTouch = 0.2f, kApart = 0.35f;          // wrists this close can hold hands, and this far they can't
constexpr float kRunning = 3.3f, kWalking = 2.9f;       // metres a second: above the first you run, below the second you walk again

struct Hands {
    bool on = false, styled = false, held = false, runs = false, paced = false, ours = false;  // ours: the friend didn't keep your pace by themselves
    Ped who{}, with{};                                  // the friend, and your ped when it was asked for
    int asks = 0;                                       // in a row, without the game keeping to it
    double askedAt = 0, styledAt = 0, last = 0;
    double same = 0, gait = 0;                          // how long the hands, and your gait, have been the other way than held and runs say
    float mine = 0, theirs = 0, rate = 1;               // both speeds, smoothed, and the rate of their steps
    double off = 0;                                     // how long the two speeds have been apart
    double bands[3][2] = {};                            // seconds walked under 1.2 m/s, under 1.9 and faster, and those with the hands together
    double saidAt = 0, sumMine = 0, sumTheirs = 0, sumOff = 0, sumGap = 0, sumJoined = 0, n = 0;  // for the log
} g_hands;

// How far your hand is from theirs, the closer pair of the two. 99: a hand that can't be found.
float handGap(const Ped& me) {
    const auto gap = [&](int mine, int theirs) {
        const Vector3 a = PED::GET_PED_BONE_COORDS(me, mine, Vector3{}), b = PED::GET_PED_BONE_COORDS(g_f.ped, theirs, Vector3{});
        return game::dist(a, game::coords(me)) < 2.f && game::dist(b, game::coords(g_f.ped)) < 2.f ? game::dist(a, b) : 99.f;
    };
    return std::min(gap(kLeftHand, kRightHand), gap(kRightHand, kLeftHand));
}
// Their own pace again.
void paceOff() {
    if (!g_hands.paced) return;
    g_hands.paced = false, g_hands.rate = 1;
    if (!alive(g_hands.who)) return;
    vh::invoke<void>(kGaitMinOff, g_hands.who), vh::invoke<void>(kGaitMaxOff, g_hands.who), vh::invoke<void>(kStepRateOff, g_hands.who);
}
// Your pace, for a friend who doesn't keep it. ahead: how far they are in front of you, behind is less than 0.
void pace(float ahead, double dt) {
    Hands& h = g_hands;
    const float off = std::fabs(ahead) < 0.35f ? 0.f : ahead > 0 ? ahead - 0.35f : ahead + 0.35f;  // a little either way is how people walk
    const float want = h.mine - std::min(std::max(0.7f * off, -0.8f), 0.5f);
    if (h.mine < 0.4f || want < 0.3f) return paceOff();  // you stand: they stop the game's own way
    const float gait = vh::invoke<float>(kGaitFor, g_f.ped, want);
    if (gait > 0.f && gait <= 3.f) vh::invoke<void>(kGaitMin, g_f.ped, gait), vh::invoke<void>(kGaitMax, g_f.ped, gait);
    if (h.theirs > 0.2f) h.rate = std::min(std::max(h.rate + float((want - h.theirs) / want * 1.5 * dt), 0.6f), 1.35f);
    vh::invoke<void>(kStepRate, g_f.ped, h.rate);
    h.paced = true;
}
void askHands(double now, const char* why) {
    paceOff();
    g_hands.styled = false, g_hands.askedAt = now, g_hands.with = game::me(), ++g_hands.asks;
    util::log("friend: %s is told to walk with you hand in hand (%s)", name(), why);
    // -1: as far as the style says. 1.5 and 2 are what the game's scripts give this task in the game before this one
    vh::invoke<void>(kFollowWith, g_f.ped, g_hands.with, BOOL(FALSE), BOOL(FALSE), -1.f, -1.f, uint64_t(0), 0.f, 0.f, 1.5f, 2.f, kHandStyle, Entity{});
}
void letGoHands(const char* why) {
    if (!g_hands.on) return;
    std::string how;
    const char* names[] = {"a slow walk", "a walk", "a fast walk"};
    for (int i = 0; i < 3; ++i) if (const auto& b = g_hands.bands[i]; b[0] > 1) how += util::fmt("; %s: %.0f s, hands together %.0f%% of it", names[i], b[0], 100 * b[1] / b[0]);
    util::log("friend: hands let go (%s)%s", why, how.empty() ? "; hardly walked" : how.c_str());
    paceOff();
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
    g_hands = Hands{};
    g_hands.on = true, g_hands.who = g_f.ped, g_hands.last = g_hands.saidAt = util::now();
    const auto who = [](const Ped& p) { return PED::IS_PED_MALE(p) ? "a man" : "a woman"; };
    util::log("friend: hand in hand: you are %s, %.2f m tall, %s is %s, %.2f m tall", who(me), PED::_GET_PED_HEIGHT(me), name(), who(g_f.ped), PED::_GET_PED_HEIGHT(g_f.ped));
    askHands(g_hands.last, "you asked");
    util::toast("Walk with %s", name());
    ui::refresh();
}
// Every frame while it's on.
void handsTick(double now) {
    Hands& h = g_hands;
    if (g_f.stage != WITH || !(h.who == g_f.ped)) return paceOff(), void(h = Hands{});  // gone, down or away
    const Ped me = game::me();
    if (!alive(me) || !alive(g_f.ped) || unsettled(me) || stepAside()) return letGoHands("not now");
    if (g_w.fighting) return letGoHands("a fight");
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) return letGoHands("a car");
    if (PED::IS_PED_SWIMMING(me)) return letGoHands("water");
    const Vector3 a = game::coords(me), b = game::coords(g_f.ped), front = ENTITY::GET_ENTITY_FORWARD_VECTOR(me);
    const float d = game::dist(a, b);
    if (d > 25.f) return letGoHands("too far apart");
    const double dt = std::min(std::max(now - h.last, 0.0), 0.1);
    h.last = now;
    const float ease = float(std::min(dt / 0.3, 1.0));
    h.mine += (ENTITY::GET_ENTITY_SPEED(me) - h.mine) * ease, h.theirs += (ENTITY::GET_ENTITY_SPEED(g_f.ped) - h.theirs) * ease;
    const int task = TASK::GET_SCRIPT_TASK_STATUS(g_f.ped, kWalkTask, FALSE);
    if (task != 1) {  // not begun yet, or the game gave it up
        if (now - h.askedAt < 2.5) return;
        if (h.asks < 3) return askHands(now, util::fmt("it wasn't running, %d", task).c_str());
        letGoHands("the game doesn't keep to it");
        return util::notify("The game won't let you hold hands here. Try again somewhere open.");
    }
    if (!(h.with == me)) return askHands(now, "your ped was built again");
    if (h.asks && now - h.askedAt > 10.0) h.asks = 0;
    // you run: they run with you the way friends do, and take your hand again when you walk
    h.gait = (h.runs ? h.mine < kWalking : h.mine > kRunning) ? h.gait + dt : 0;
    if (h.gait > 0.4) h.runs = !h.runs, h.gait = 0, h.styled = false;
    const float gap = handGap(me);
    // the style, half a second after the task began, and again whenever the hands stay apart while you walk (a jump, a wall between you)
    if (!h.styled ? now - h.askedAt >= 0.5 : !h.runs && !h.held && gap > kApart && h.mine > 0.4f && now - h.styledAt > 4.0) {
        vh::invoke<void>(kWalkStyle, g_f.ped, h.runs ? kBuddyStyle : kHandStyle);
        h.styled = true, h.styledAt = now;
    }
    const float ahead = (b.x - a.x) * front.x + (b.y - a.y) * front.y, right = (b.x - a.x) * front.y - (b.y - a.y) * front.x;
    // the game's own following comes first. Ours starts when their speed stays off yours beside you; further off they come up to you by themselves
    if (h.styled && !h.runs && !h.ours && d < 3.f && h.mine > 0.4f) {
        h.off = std::fabs(h.mine - h.theirs) > 0.2f ? h.off + dt : std::max(0.0, h.off - dt);
        if (h.off > 3.0) h.ours = true, util::log("friend: %s doesn't keep your pace by themselves (you %.2f m/s, they %.2f): held to it from here", name(), h.mine, h.theirs);
    }
    if (h.ours && h.styled && !h.runs && d < 3.f) pace(ahead, dt);
    else paceOff();
    // Whether they hold is measured. It counts while you walk: two people standing close can look the same.
    h.same = (h.held ? gap > kApart : gap < kTouch && h.mine > 0.4f) ? h.same + dt : 0;
    if (h.same > 1.2) {
        h.held = !h.held, h.same = 0;
        if (g_said["hands"]++ < 30) util::log("friend: %s %s (%.2f m between the hands, %.1f m apart, %s)", name(), h.held ? "holds your hand" : "doesn't hold your hand any more", gap, d, h.runs ? "you run" : "you walk");
    }
    if (h.runs || h.mine < 0.4f) return;
    h.sumMine += h.mine * dt, h.sumTheirs += h.theirs * dt, h.sumOff += std::fabs(h.mine - h.theirs) * dt, h.sumGap += std::min(gap, 2.f) * dt, h.n += dt;
    double* band = h.bands[h.mine < 1.2f ? 0 : h.mine < 1.9f ? 1 : 2];
    band[0] += dt;
    if (gap < kTouch) h.sumJoined += dt, band[1] += dt;
    if (h.n < 4.0 || now - h.saidAt < 6.0) return;
    if (g_said["pace"]++ < 40)
        util::log("friend: pace: you %.2f m/s, %s %.2f, %.2f off on average, %s; hands together %.0f%% of the time, %.2f m between them, %s %.1f m %s and %.1f m %s you", h.sumMine / h.n, name(), h.sumTheirs / h.n, h.sumOff / h.n,
                  h.ours ? util::fmt("held to it, steps at %.2f", h.rate).c_str() : "by themselves", 100 * h.sumJoined / h.n, h.sumGap / h.n, name(), std::fabs(right), right < 0 ? "left" : "right", std::fabs(ahead), ahead < 0 ? "behind" : "ahead of");
    h.saidAt = now, h.sumMine = h.sumTheirs = h.sumOff = h.sumGap = h.sumJoined = h.n = 0;
}
