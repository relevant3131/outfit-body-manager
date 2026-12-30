// Outfit & Body Manager 2.0.0 beta 33 - give a friend what's in your hand (part of friend.cpp; Hanna, 30 Dec 2026: "can you also add feature to give
// drinks or items? vanilla way if possible", "see if we can do vanilla way tho like jason and lucia"). Nothing here runs until a row of Give is picked.
// Jason and Lucia share a drink or a snack by handing over what they hold (hold it, aim at the other, press the button). The game's story script does
// that with three calls: may these two hand things over now, is there something to hand over, and the handing over itself. Each takes two people, so
// yours can be the friend. The script only ever passes the other lead; nobody has seen what the game does with anybody else, so what happens is
// watched and logged: whose hand the thing is in, and what they do with it. It's the thing itself that changes hands, never a copy.
constexpr uint64_t kMayHand = 0xAE3B9966F92561B0ull;    // (ped, ped) -> bool: near enough, on foot, nothing in the way
constexpr uint64_t kCanHand = 0x1D6795A831C2BBC8ull;    // (ped, ped, kind) -> bool
constexpr uint64_t kHandOver = 0x4FC294013F87E677ull;   // (ped, ped, kind): the script passes 1 or 2. 1 looks at what's in the first one's hands
constexpr int kHandTask = 49;                           // the task's number for GET_SCRIPT_TASK_STATUS

struct Held {  // what the game says somebody has in their hand
    Hash item = 0;
    Entity thing{};
    bool uses = false;
    bool any() const { return item || uses || thing.valid(); }
};
struct Give {
    bool on = false, ran = false, took = false;
    Ped me{}, who{};
    Held mine, theirs;                                  // before it was asked for
    int kind = 0;
    double askedAt = 0, tookAt = 0, emptyAt = 0;
    int task = -1;
    Hash state = 0;
} g_give;

Held inHand(const Ped& p) {
    Held h;
    h.uses = TASK::IS_PED_RUNNING_TASK_ITEM_INTERACTION(p, FALSE) != FALSE;
    h.item = TASK::GET_ITEM_INTERACTION_ITEM_ID(p, FALSE);
    if (h.uses) h.thing = TASK::_GET_ITEM_INTERACTION_ENTITY_FROM_PED(p, 0);  // 0: the thing itself
    if (!game::exists(h.thing)) h.thing = Entity{};
    return h;
}
std::string saysHeld(const Held& h) {
    if (!h.any()) return "nothing";
    return util::fmt("item %08X, thing %s, %s", h.item, h.thing.valid() ? util::fmt("%016llX", (unsigned long long)game::modelOf(h.thing)).c_str() : "unknown", h.uses ? "in use" : "not in use");
}
void endGive(const char* why) {
    if (!g_give.on) return;
    util::log("friend: giving is over (%s)", why);
    g_give = Give{};
    if (g_f.stage == WITH && alive(g_f.ped)) walkAgain(util::now());  // no task is taken off them: what they hold stays with them
}
void askGive(int kind, double now) {
    Give& g = g_give;
    g.kind = kind, g.askedAt = now, g.ran = false, g.task = -1;
    util::log("friend: handing it to %s, kind %d: asking now", name(), kind);
    vh::invoke<void>(kHandOver, g.me, g.who, kind);
    util::log("friend: kind %d asked", kind);
}
void giveHeld() {
    const Ped me = game::me();
    if (g_f.stage != WITH || !alive(g_f.ped) || !alive(me) || unsettled(me) || stepAside()) return util::toast("Not right now");
    if (g_give.on) return util::toast(g_give.took ? "%s still has something" : "Handing it to %s", name());
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::IS_PED_IN_ANY_VEHICLE(g_f.ped, FALSE, FALSE, FALSE)) return util::toast("On foot only");
    if (g_w.fighting) return util::toast("Not in a fight");
    if (!has(kMayHand) || !has(kCanHand) || !has(kHandOver)) return util::notify("This version of the game doesn't have it.");
    if (WEAPON::IS_PED_ARMED(me, 4)) return util::notify("Put your gun away first. This is for drinks, food and other things you hold.");  // (a gun would be gone with them)
    util::log("friend: Give: looking at what you hold");
    const Held mine = inHand(me);
    util::log("friend: Give: you hold %s; asking the game whether %s can have it", saysHeld(mine).c_str(), name());
    const float d = game::dist(game::coords(me), game::coords(g_f.ped));
    const bool may = vh::invoke<BOOL>(kMayHand, me, g_f.ped) != FALSE;
    bool can[4] = {};
    for (int kind : {1, 2}) can[kind] = vh::invoke<BOOL>(kCanHand, me, g_f.ped, kind) != FALSE;
    util::log("friend: Give: %s is %.1f m away; the game says %s, kind 1 %s, kind 2 %s", name(), d, may ? "you may" : "you may NOT", can[1] ? "yes" : "no", can[2] ? "yes" : "no");
    if (!mine.any() && !can[1]) return util::notify("Your hands are empty. Take out a drink or a snack first, then pick this again.");
    if (!may || (!can[1] && !can[2])) return util::notify(d > 2.5f ? "%s is too far away. Stand next to them and try again." : "The game won't let you hand it to %s right now. The log says why.", name());
    letGoHands("giving something");
    endPose("getting something");
    if (g_w.order) TASK::CLEAR_PED_TASKS(g_f.ped, FALSE, FALSE);  // told to follow by us: free for the game's own
    g_give = Give{};
    g_give.on = true, g_give.me = me, g_give.who = g_f.ped, g_give.mine = mine, g_give.theirs = inHand(g_f.ped);
    askGive(can[1] ? 1 : 2, util::now());
}
// Every frame while it's on.
void giveTick(double now) {
    Give& g = g_give;
    if (g_f.stage != WITH || !(g.who == g_f.ped)) return void(g = Give{});  // gone, down or away
    const Ped me = game::me();
    if (!(g.me == me) || !alive(me) || !alive(g_f.ped) || unsettled(me) || stepAside()) return endGive("not now");
    if (g_w.fighting) return endGive("a fight");
    if (PED::IS_PED_IN_ANY_VEHICLE(me, FALSE, FALSE, FALSE) || PED::IS_PED_GETTING_INTO_A_VEHICLE(me)) return endGive("a car");
    const Held theirs = inHand(g_f.ped);
    if (!g.took) {
        const int task = TASK::GET_SCRIPT_TASK_STATUS(me, kHandTask, FALSE);
        if (task != g.task) util::log("friend: the handing over: %d after %.1f s", task, now - g.askedAt), g.task = task;
        g.ran = g.ran || task == 1;
        const bool same = g.mine.thing.valid() && game::exists(g.mine.thing) && ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(g.mine.thing, g_f.ped);
        if (same || (theirs.any() && !g.theirs.any())) {
            g.took = true, g.tookAt = now;
            util::log("friend: %s took it after %.1f s, kind %d (%s): they hold %s, you hold %s", name(), now - g.askedAt, g.kind, same ? "the very thing you held" : "something they didn't have before", saysHeld(theirs).c_str(), saysHeld(inHand(me)).c_str());
            return util::toast("%s took it", name());
        }
        const double t = now - g.askedAt;
        if (t < 4.0 || (task == 1 && t < 12.0)) return;
        const Held mine = inHand(me);
        util::log("friend: kind %d: %s didn't take it in %.0f s (it %s); you hold %s", g.kind, name(), t, g.ran ? "began" : "never began", saysHeld(mine).c_str());
        if (task == 1) TASK::CLEAR_PED_TASKS(me, FALSE, FALSE);  // it began and doesn't end: you aren't held up by it
        if (g.kind == 1 && !g.ran && mine.any() && vh::invoke<BOOL>(kMayHand, me, g_f.ped) && vh::invoke<BOOL>(kCanHand, me, g_f.ped, 2)) return askGive(2, now);
        endGive("they didn't take it");
        return util::notify("%s didn't take it. The log has what happened.", name());
    }
    // theirs now: what they do with it is up to the game
    if (const Hash state = TASK::GET_ITEM_INTERACTION_STATE(g_f.ped); state != g.state) {
        g.state = state;
        if (g_said["give state"]++ < 20) util::log("friend: what %s does with it: %08X after %.1f s", name(), state, now - g.tookAt);
    }
    const bool holds = theirs.any() || (g.mine.thing.valid() && game::exists(g.mine.thing) && ENTITY::IS_ENTITY_ATTACHED_TO_ENTITY(g.mine.thing, g_f.ped));
    if (holds) g.emptyAt = 0;
    else if (!g.emptyAt) g.emptyAt = now;
    if (!holds && now - g.emptyAt > 1.0) return endGive(util::fmt("their hands are empty again after %.0f s", now - g.tookAt).c_str());
    if (game::dist(game::coords(me), game::coords(g_f.ped)) > 8.f) return endGive("you walked off");
    if (now - g.tookAt > 90.0) endGive("they still hold it");
}
// Without anything in your hand: they get one out and use it, one of the Director's animations. For a while, then they come along again.
void useOwn(const char* what, uint32_t set) {
    if (g_f.stage != WITH || !alive(g_f.ped)) return util::toast("Not right now");
    if (g_give.on) return util::toast(g_give.took ? "%s still has something" : "Handing it to %s", name());
    director::playOnFriend(set, what);
    if (g_w.posed) g_w.poseEnd = util::now() + 40.0;
}
void giveRows(ui::Menu& m) {
    m.action("What You're Holding", "Hand it over the way Jason and Lucia do. Take out a drink, a snack or a cigarette first, then stand next to them.", [] { giveHeld(); });
    m.items.back().badge = ui::Badge::Early;
    m.items.back().icon = "near";
    m.section("Nothing in your hand?");
    const char* help = "They get one out themselves, have it for a while and come along again. Nothing of yours is used up.";
    m.action("A Drink", help, [] { useOwn("A Drink", 0x68AA60CBu); });          // Stand Drink
    m.items.back().icon = "drink";
    m.action("A Sandwich", help, [] { useOwn("A Sandwich", 0xA399EA23u); });    // Eat Handheld Food Sandwich
    m.items.back().icon = "box";
    m.action("A Cigarette", help, [] { useOwn("A Cigarette", 0x53C5566Fu); });  // Stand Smoke
    m.items.back().icon = "wind";
}
int givePage() {
    static int page = -1;
    if (page < 0) {
        page = ui::create("Give", "friend_give");
        ui::get(page).rebuild = [](ui::Menu& m) { giveRows(m); };
    }
    return page;
}
