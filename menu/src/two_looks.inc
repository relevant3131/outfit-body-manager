// SolaceVI 2.0.0 beta 23 - two looks each for Jason and Lucia, part of library.cpp.
//
// Nate, 29 Dec: "i think as just the 2 protagonist is fine but how can we make it so i my changes to lucia and jason save and my ped
// changes save and can easily switch between them".
//
// You're always really Jason or Lucia. Each of them has two looks: their own, and a ped's (somebody else's face and body, drawn on
// them). The one that's on is kept by itself, all of it, whenever something about it changes; the other one waits in two_looks.json as
// it was left. A flip keeps the one that's on and puts the other one on, by the same code that puts a saved character on. Who's who
// follows from the look itself: with neither their own face nor their own body it's the ped's. A saved character of the other kind goes
// to its own place, so the look you were in stays as it was. My Looks holds what you save yourself; nothing here changes those files.
//
// What's kept is what is seen, like in every save. Nothing is kept on a mission (it dresses them its own way), in a fade, while they're
// down, while something still changes, or just after a load, a switch or a sleep, until what the menu puts back is on again.
//
// 2.0.0 beta 27: while you play that's all of it, also what another mod (Leonida Outfitters) or the game put on. two_looks.json gets it without
// those pieces, and with yours that they took the place of, until you save an outfit or a character (fornow.h).
struct Look {
    std::string name, data, shape;
    uint64_t sig = 0;
    std::string fileData, fileShape;  // as two_looks.json has it
    fornow::Marks marks;              // what of it is only for now, as of when it was kept
    bool read = false;                // from the file, not seen on them yet in this session
    bool any() const { return !shape.empty(); }
};
struct Two { int on = 0; bool half = false; Look look[2]; };  // on: 0 their own, 1 the ped's; half: that one didn't get to go on fully (a crash, a switch)
std::string g_twoFound;          // two_looks.json as this session found it
Two g_two[2];                    // 0 Lucia, 1 Jason
bool g_twoRead = false;
struct Flip { bool on = false; int w = 0, to = 0; std::function<void()> then; } g_flip;
std::string g_nextName;          // the saved character going on: what its ped is called
std::function<void()> g_twoNext; // on the menu's own fiber, once nothing runs any more
constexpr double kSettle = 45.0; // after a load, a switch, a fade: what the menu puts back is on by then

const char* leadIs(int w) { return w == 1 ? "Jason" : "Lucia"; }
const char* leadKey(int w) { return w == 1 ? "jason" : "lucia"; }
int slotOf(int w) { return w == 0 || w == 1 ? g_two[w].on : 0; }
std::wstring twoPath() { return util::stateDir() + L"two_looks.json"; }
void twoWrite() {
    json::Value v = json::Value::object();
    v.set("format", json::Value::number(1));
    for (int w = 0; w < 2; ++w) {
        json::Value t = json::Value::object();
        t.set("on", json::Value::string(g_two[w].on ? "ped" : "own"));
        if (g_two[w].half) t.set("half", json::Value::boolean(true));
        for (int s = 0; s < 2; ++s) {
            const Look& l = g_two[w].look[s];
            json::Value shape;
            if (!l.any() || !json::parse(l.fileShape, &shape)) continue;
            json::Value one = json::Value::object();
            one.set("name", json::Value::string(l.name)), one.set("outfit", json::Value::string(l.fileData)), one.set("shape", std::move(shape));
            one.set("mark", json::Value::string(util::fmt("%016llX", (unsigned long long)(l.fileData == l.data && l.fileShape == l.shape ? l.sig : 0))));
            t.set(s ? "ped" : "own", std::move(one));
        }
        v.set(leadKey(w), std::move(t));
    }
    util::writeFileSoon(twoPath(), json::write(v, true) + "\n");
}
Look lookOf(const std::string& name, const std::string& data, const std::string& shape, uint64_t sig) {  // all of it is yours
    Look l;
    l.name = name, l.data = l.fileData = data, l.shape = l.fileShape = shape, l.sig = sig;
    return l;
}
// The pieces a look holds: clothes in the outfit, hair, makeup and tattoos in the shape as well
std::vector<metaped::Worn> piecesOf(const std::string& data, const std::string& shape) {
    std::vector<metaped::Worn> v = fornow::pieces(data);
    json::Value s;
    if (json::parse(shape, &s))
        for (const char* key : {"style", "layers_on", "look_pieces"})
            for (const json::Value& t : s.list(key)) if (t.type == json::Value::String) wardrobe::savedPiece("=" + t.str, &v);
    return v;
}
// The shape for the file: NOW without what's only for now, with the pieces of BEFORE that are yours but not on
std::string shapeKept(const fornow::Marks& m, const std::string& now, const std::string& before) {
    json::Value s, old;
    if (!m.ready || (m.loose.empty() && m.away.empty()) || !json::parse(now, &s)) return now;
    json::parse(before, &old);
    for (const char* key : {"style", "layers_on", "look_pieces"}) {
        if (!s.get(key) && !old.get(key)) continue;
        json::Value v = json::Value::array();
        std::set<std::string> in;
        const auto add = [&](const json::Value& from, bool those) {
            for (const json::Value& t : from.list(key)) {
                std::vector<metaped::Worn> one;
                if (t.type != json::Value::String || !wardrobe::savedPiece("=" + t.str, &one) || one.empty()) { if (!those) v.arr.push_back(t); continue; }
                if ((those ? fornow::isAway(m, one[0]) : !fornow::isLoose(m, one[0])) && in.insert(t.str.substr(0, 8)).second) v.arr.push_back(t);
            }
        };
        add(s, false), add(old, true);
        s.set(key, std::move(v));
    }
    return json::write(s, false);
}
// Once: the ped you were up to beta 22 (last_ped.json), as the ped's look of the one whose body fits. The file stays as it is.
void lastPedIn() {
    std::string t;
    for (const std::string& line : util::readLines(util::dataDir() + L"last_ped.json")) t += line + "\n";
    json::Value v;
    if (t.empty() || t.size() > 512 * 1024 || !json::parse(t, &v) || !v.get("shape")) return;
    const json::Value ped = *v.get("shape");
    json::Value shape = ped;
    const std::string who = !v.s("who").empty() ? v.s("who") : ped.s("who");
    const int w = who == "jason" ? 1 : who == "lucia" ? 0 : -1;
    if (w < 0 || v.s("name").empty() || g_two[w].look[1].any() || !faces::storyShape(&shape) || shape.s("body_of").empty()) return;
    shape.set("ped", ped);
    g_two[w].look[1] = lookOf(v.s("name"), v.s("outfit"), json::write(shape, false), 0);
    util::log("two looks: \"%s\", the ped you were last, is %s's ped now", v.s("name").c_str(), leadIs(w));
}
void twoRead() {
    if (g_twoRead) return;
    g_twoRead = true;
    std::string t;
    json::Value v;
    if (!readText(twoPath(), &t) || !json::parse(t, &v) || v.type != json::Value::Object) {
        if (!t.empty()) util::log("two looks: two_looks.json can't be read: started anew");
        for (int w = 0; w < 2; ++w) g_two[w].on = faces::someoneElse(w) ? 1 : 0;
        lastPedIn();
        return twoWrite();
    }
    for (int w = 0; w < 2; ++w) {
        const json::Value* one = v.get(leadKey(w));
        if (!one || one->type != json::Value::Object) continue;
        g_two[w].on = one->s("on") == "ped" ? 1 : 0, g_two[w].half = one->flag("half");
        for (int s = 0; s < 2; ++s) {
            const json::Value* l = one->get(s ? "ped" : "own");
            if (!l || l->type != json::Value::Object || !l->get("shape") || l->get("shape")->type != json::Value::Object) continue;
            g_two[w].look[s] = lookOf(l->s("name"), l->s("outfit"), json::write(*l->get("shape"), false), strtoull(l->s("mark").c_str(), nullptr, 16));
            g_two[w].look[s].read = true;
        }
        if (const Look& l = g_two[w].look[g_two[w].on]; l.any()) fornow::start(&fornow::of(w), piecesOf(l.data, l.shape), true);
        util::log("two looks: %s: %s on; own look %s, ped %s%s", leadIs(w), g_two[w].on ? "the ped is" : "their own is", g_two[w].look[0].any() ? "kept" : "not kept yet",
                  g_two[w].look[1].any() ? g_two[w].look[1].name.c_str() : "nobody yet", g_two[w].half ? "; it was cut off while going on" : "");
    }
    g_twoFound = t;
    util::writeFileSoon(util::stateDir() + L"two_looks.before.json", t);  // as this session found them: a way back by hand
}
// Everything about them, in one number: a change of any of it is a change of the look.
uint64_t lookSig() {
    std::vector<metaped::Worn> on;
    if (!metaped::worn(game::me(), &on, nullptr) || on.empty()) return 0;
    std::vector<std::pair<uint32_t, uint64_t>> v;
    for (const metaped::Worn& x : on) if (x.item) v.emplace_back(x.item, x.key.lo);
    std::sort(v.begin(), v.end());
    uint64_t h = 1469598103934665603ull;
    auto mix = [&h](uint64_t x) { h ^= x, h *= 1099511628211ull; };
    for (const auto& x : v) mix(x.first), mix(x.second);
    std::string face, body;
    faces::swapIds(&face, &body);
    for (char c : bodyshape::shapeText() + "|" + face + "|" + body + "|" + director::leadSizesText()) mix(uint8_t(c));
    uint32_t set = 0, facial = 0;
    haircolour::chosen(game::lead(), &set, &facial);
    mix(set), mix(facial);
    return h ? h : 1;
}
struct Watch { Ped ped; int lead = -1; double arrived = 0, calm = 0, since = 0, next = 0, mission = -1e9; uint64_t sig = 0, base = 0; bool changed = false; int tries = 0; } g_watch;
// What comes on or goes off while something you pressed here is at work is yours, the rest is another mod's or the game's (fornow.h). Twice a
// second, also while a job nobody asked for runs (a pick made in the game going on the look); not while a piece is only shown.
struct Hand { bool ours = false, mine = false, busy = false; double busyFrom = 0, busyAt = -1e9, next = 0; } g_hand;
void marksMoved(int w) {
    wearlook::writeAgain();
    faces::writeAgain();
    if (Look& l = g_two[w].look[g_two[w].on]; l.any()) l.sig = 0;  // kept again: the file has to say it
}
// Of WAS, what isn't kept for its place any more: something of yours is there now. The look it belongs to doesn't bring it back either.
void gaveUp(int w, const std::map<uint32_t, metaped::Worn>& was) {
    std::vector<metaped::Worn> on;
    if (was.empty() || !metaped::worn(game::me(), &on, nullptr)) return;
    const fornow::Marks& m = fornow::of(w);
    for (const auto& x : was)
        if (!m.away.count(x.first) && std::none_of(on.begin(), on.end(), [&](const metaped::Worn& y) { return y.item == x.first; })) wearlook::pieceOff(game::me(), x.first);
}
bool seeNow(int w, bool ours) {
    std::vector<metaped::Worn> on;
    if (!metaped::worn(game::me(), &on, nullptr) || on.empty()) return false;
    const auto known = [w](const metaped::Worn& x) { return wearlook::keptWith(game::me(), x.item) || faces::dressedHas(w, x.item); };
    const std::map<uint32_t, metaped::Worn> away = fornow::of(w).away;
    const bool landing = fornow::of(w).landing && (jobs::busy() || omui::workingShown() || g_flip.on);  // (2.0.1: not all of it is on yet)
    const std::vector<metaped::Worn> save = fornow::of(w).save;
    const bool changed = fornow::seen(&fornow::of(w), on, ours, known);
    if (landing) fornow::of(w).landing = true, fornow::of(w).save = save;
    if (!changed) return true;
    if (ours) gaveUp(w, away);
    marksMoved(w);
    return true;
}
void anotherNow(int w) {  // the look that's on is somebody new: the other one keeps the marks it was kept with
    std::vector<metaped::Worn> on;
    if (metaped::worn(game::me(), &on, nullptr) && !on.empty()) fornow::another(&fornow::of(w), on);
}
void handTick(int w, double now) {
    Hand& H = g_hand;
    const bool busy = jobs::busy() || omui::workingShown() || wearlook::applying(), pressed = now - faces::pressedAt() < 3.0;
    if (busy && !H.busy) H.busyFrom = now, H.mine = false;
    if (busy && (pressed || faces::pressedAt() >= H.busyFrom)) H.mine = true;
    H.busy = busy;
    if (busy) H.busyAt = now;
    if (wardrobe::previewing()) return;  // a piece shown while browsing isn't a change
    if (pressed || (busy && H.mine)) H.ours = true;
    if (now < H.next || (H.ours && (busy || now - H.busyAt < 1.0))) return;
    H.next = now + 0.5;
    if (seeNow(w, H.ours)) H.ours = false;
}
// You saved what's on: it's yours now. K, DATA: what kind of save, and what an outfit holds.
void keptNowOn(int k, const std::string& data) {
    const int w = game::lead();
    if (session::on() || w < 0) return;
    twoRead();
    seeNow(w, g_hand.ours);
    const std::map<uint32_t, metaped::Worn> loose = fornow::of(w).loose, away = fornow::of(w).away;
    const bool hair = !outfits(k) || wardrobe::outfitHasHair(data), self = !outfits(k) || wardrobe::outfitHasSelf(data);
    fornow::saved(&fornow::of(w), k != BODIES, hair, self);
    fornow::savedWithout(&fornow::of(w), g_stillIn, k != BODIES, hair, self);
    std::vector<metaped::Worn> kept;  // over somebody's look they go on again with it, hair, makeup and tattoos too
    for (const auto& x : loose) if (!fornow::of(w).loose.count(x.first)) kept.push_back(x.second);
    wardrobe::keyAll(game::me(), &kept);
    kept.erase(std::remove_if(kept.begin(), kept.end(), [](const metaped::Worn& x) { return x.keyAt < 0; }), kept.end());
    if (!kept.empty()) wearlook::keepWorn(game::me(), kept);
    gaveUp(w, away);
    marksMoved(w);
    g_watch.changed = true;
}
// A save of yours goes on in the look that's on (a flip has marks of its own)
void goesOn(int k, const Entry& e) {
    const int w = game::lead();
    if (session::on() || w < 0) return;
    const std::map<uint32_t, metaped::Worn> was = fornow::of(w).missing;
    fornow::putOn(&fornow::of(w), piecesOf(k == BODIES ? "" : e.data, k == BODIES ? e.data : e.shape), notHereOf(k, e), k != BODIES, !outfits(k) || wardrobe::outfitHasHair(e.data), !outfits(k) || wardrobe::outfitHasSelf(e.data));
    const auto same = [](const auto& x, const auto& y) { return x.first == y.first; };
    if (const auto& is = fornow::of(w).missing; was.size() != is.size() || !std::equal(was.begin(), was.end(), is.begin(), same)) marksMoved(w);  // 2.0.1
}
const char* unreadable() {  // why what's on them can't be kept now (null: it can)
    const Ped me = game::me();
    if (session::on() || game::lead() < 0 || !game::exists(me)) return "not Jason or Lucia";
    if (ENTITY::IS_ENTITY_DEAD(me)) return "down";
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) return "a fade or a switch";
    if (weatherfix::missionNow() == 1) return "a mission";
    if (jobs::busy() || omui::workingShown() || wearlook::applying() || outside::waiting(game::lead())) return "still changing";
    if (failsafe::broken()) return "the game took them apart";
    return faces::lookHolds(game::lead()) ? nullptr : "their swap isn't on whole";
}
// (2.0.1: a slider too: moved in the first 45 s after a look went on, it was taken for what the look had brought, and never kept)
bool settled(double now) { return now - g_watch.arrived > kSettle || std::max(faces::pressedAt(), omui::slidAt()) > g_watch.arrived; }
bool notKept(int w, const char* why, const char* no) {  // the same answer over and over is said once
    static std::string last;
    const std::string is = util::fmt("%s not kept (%s): %s", leadIs(w), why, no);
    if (is != last) util::log("two looks: %s", (last = is).c_str());
    return false;
}
// The menu's own fiber: the look that's on, kept. false: it can't be read now, what was kept stays.
bool keepLook(int w, const char* why) {
    twoRead();
    if (w != game::lead()) return notKept(w, why, "not the one you play");
    if (const char* no = unreadable()) return notKept(w, why, no);
    Two& T = g_two[w];
    const uint64_t sig = lookSig();
    Look& l = T.look[T.on];
    if (!sig) return notKept(w, why, "what's on can't be read");
    if (l.any() && sig == l.sig) return true;
    Look is;
    std::string who;
    if (!capture(BOTH, &who, &is.data, &is.shape, true) || who != leadKey(w)) return notKept(w, why, "it couldn't be read");
    seeNow(w, g_hand.ours);
    is.sig = sig, is.marks = fornow::of(w);
    is.fileData = fornow::kept(is.marks, is.data, l.fileData), is.fileShape = shapeKept(is.marks, is.shape, l.fileShape);
    is.name = !T.on ? "" : !l.name.empty() ? l.name : faces::personNow();
    l = std::move(is);
    g_watch.changed = false, g_watch.base = sig;
    twoWrite();
    if (!l.marks.loose.empty() || !l.marks.away.empty()) why = "it changed; without what another mod or the game put on, until you save";
    util::log("two looks: %s kept (%s)", T.on ? (std::string(leadIs(w)) + "'s ped, \"" + l.name + "\",").c_str() : (std::string(leadIs(w)) + "'s own look").c_str(), why);
    return true;
}
// Before something changes who they look like, or a flip. A ped's look a load didn't fully bring back isn't kept over the whole one.
void keepBefore(int w) {
    if (w != 0 && w != 1) return;
    twoRead();
    if (g_flip.on) return;
    if (g_two[w].on && g_two[w].look[1].any() && !g_watch.changed && (!g_watch.base || lookSig() == g_watch.base)) return;
    keepLook(w, "before a change");
}
std::string lookName(int w, int s) { return s == 0 ? std::string("My ") + leadIs(w) : std::string(leadIs(w)) + "'s Ped"; }
std::string pedCalled(int w) { return !g_two[w].on ? g_two[w].look[1].name : !g_two[w].look[1].name.empty() ? g_two[w].look[1].name : faces::personNow(); }
void putOnNow(int k, const Entry& e);
void undoTo(int w, int from, int to, const Look& was);
// The menu's own fiber: look TO of lead W goes on. AS: this saved one takes its place first. STEP: with an Undo step.
void goLook(int w, int to, const Entry* as, bool step, std::function<void()> then = nullptr) {
    Two& T = g_two[w];
    const int from = T.on;
    const Look was = T.look[to];
    if (as) T.look[to] = lookOf(to ? as->name : "", as->data, as->shape, 0);
    if (T.look[to].any()) {
        if (!T.look[to].marks.ready) fornow::start(&T.look[to].marks, piecesOf(T.look[to].data, T.look[to].shape));
        fornow::of(w) = T.look[to].marks;
        fornow::of(w).landing = true;
        fornow::onlyThese(&fornow::of(w), piecesOf(T.look[to].data, T.look[to].shape));
    }  // (else their own face and body, and the clothes stay)
    T.look[to].read = false;
    T.on = to, T.half = true;
    twoWrite();
    g_flip = Flip{true, w, to, std::move(then)};
    util::log("two looks: %s: from %s to %s%s", leadIs(w), from ? "the ped" : "their own look", to ? "the ped" : "their own look", as ? (", \"" + as->name + "\"").c_str() : T.look[to].any() ? "" : " (not kept yet: their own face and body)");
    util::muteToasts(true);
    jobs::post("Changing looks", [w, to] { if (game::lead() == w) faces::undoSlot(w, to); });
    const Look& l = T.look[to];
    Entry e;
    e.who = leadKey(w), e.name = to ? pedCalled(w) : lookName(w, 0), e.data = l.data, e.shape = l.shape;
    if (l.any()) {
        faces::saveStarts();
        putOnNow(BOTH, e);
        faces::saveEnds([e] { putOnNow(BOTH, e); });
    } else if (!to) faces::ownPerson();
    jobs::post("Changing looks", [w, to, from, was, step, bare = !l.any()] {
        Two& T = g_two[w];
        const bool there = game::lead() == w && game::exists(game::me());
        util::muteToasts(false);
        if (there) {
            const bool ped = faces::someoneElse(w), any = ped || faces::swappedNow();
            if (to && !any) T.on = 0;           // it didn't go on (the notice says why): they're themselves
            else if (!to && ped) T.on = 1;
            T.half = false;
        } else util::log("two looks: cut off: %s isn't the one you play any more; it goes on once you're back", leadIs(w));
        twoWrite();
        g_watch.arrived = util::now(), g_watch.base = g_watch.sig = 0, g_watch.changed = false;
        const bool ok = there && T.on == to;
        if (ok) {
            if (step) undoTo(w, from, to, was);
            if (outside::waiting(w)) util::log("two looks: %s: another mod is changing them right now: it goes on again after", leadIs(w));
            else if (step) {}
            else if (to) util::toast("You're %s now. Your own %s is kept as it was.", pedCalled(w).c_str(), leadIs(w));
            else util::toast(bare ? "%s's own face and body again. The clothes stay: this look is kept from now on." : "%s again, as you left them.", leadIs(w));
            if (outside::waiting(w)) {}
            else if (step && to) util::toast("You're %s now. Your own %s is kept: switch back in My Looks, Characters, %s.", pedCalled(w).c_str(), leadIs(w), leadIs(w));
            else if (step) util::toast("That's your %s now. The ped is kept: switch in My Looks, Characters, Peds.", leadIs(w));
        }
        std::function<void()> next = std::move(g_flip.then);
        g_flip = Flip{};
        if (ok && next) g_twoNext = std::move(next);
        ui::refresh();
    });
}
// The menu's own fiber, nothing of ours running: another mod built lead W again after the ped went back on, too. Up to beta 24 only the
// clothes went on then, and the ped's body sliders stayed on Lucia's own body (Hanna's log, 29 Dec 00:29:05). Now it's one of the two looks,
// whole: the ped, when that mod says it has stopped looking (once), and else their own as it was kept. The ped's stays kept.
bool turnedBack(int w) {
    if (session::on() || w != game::lead() || !slotOf(w) || g_flip.on) return false;
    static double again[2] = {-1e9, -1e9};
    const double now = util::now();
    if (!outside::watched(w) && g_two[w].look[1].any() && now - again[w] > 600.0) {
        again[w] = now;
        util::log("two looks: %s: the other mod has stopped changing them back by itself: the ped goes on once more", leadIs(w));
        goLook(w, 1, nullptr, false);
        return true;
    }
    wearlook::standDown(w);  // they've been built as themselves already: no look to take off them first
    util::notify("Another mod keeps changing %s back, so %s is in their own look again. The ped is kept: switch in My Looks, Characters, Peds to try once more.", leadIs(w), leadIs(w));
    goLook(w, 0, nullptr, false);
    return true;
}
// The flip can't be now: said why.
bool canFlip() {
    const int w = game::lead();
    const Ped me = game::me();
    const char* why = nullptr;
    if (session::on()) why = "This is for story mode.";
    else if (w < 0 || !game::exists(me)) why = "Play as Jason or Lucia first.";
    else if (ENTITY::IS_ENTITY_DEAD(me)) why = "Not while you're down.";
    else if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) why = "Wait for the loading screen or the character switch to finish.";
    else if (weatherfix::missionNow() == 1) why = "Not on a mission or an activity. You can switch after it.";
    else if (failsafe::saveGoing()) why = "The game is saving. Try again in a moment.";
    else if (g_flip.on || changing() || outside::waiting(w)) why = "Still changing. Try again in a moment.";
    if (why) util::notify("%s", why);
    return !why;
}
int pedSave(int k, const Entry& e) {  // 1: a ped's look; 0: Jason or Lucia, with their own face or their own body
    static std::map<uint64_t, int> seen;
    const auto it = seen.find(e.mark);
    if (e.mark && it != seen.end()) return it->second;
    json::Value shape;
    int is = 0;
    if (!outfits(k) && json::parse(k == BODIES ? e.data : e.shape, &shape)) is = shape.get("ped") || shape.flag("mp") || (!shape.s("face_of").empty() && !shape.s("body_of").empty());
    if (e.mark) seen[e.mark] = is;
    return is;
}
void undoTo(int w, int from, int to, const Look& was) {
    noteLook([w, from, to, was] {
        if (game::lead() != w || !canFlip()) return;
        g_two[w].look[to] = was;
        goLook(w, from, nullptr, false);
    });
}
void twoTick(double now) {
    if (g_twoNext && !jobs::busy() && !omui::workingShown() && !g_flip.on) {
        const auto next = std::move(g_twoNext);
        g_twoNext = nullptr;
        g_hand.ours = true;  // beta 28: asked for by you before the flip (Default Lucia while she's the ped)
        return next();
    }
    if (session::on() || !session::allowed()) return;
    twoRead();
    Watch& W = g_watch;
    const int w = game::lead();
    const Ped me = game::me();
    if (!(me == W.ped) || w != W.lead) {
        W = Watch{}, W.ped = me, W.lead = w, W.arrived = W.calm = W.since = now;
        return;
    }
    // (2.0.3: while they're built afresh here somebody hidden stands in for them: what goes on after that is still what you pressed)
    if (w < 0 || g_flip.on) { W.calm = now; if (g_flip.on || !game::changing()) g_hand = Hand{}; return; }
    if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS() || ENTITY::IS_ENTITY_DEAD(me)) { W.arrived = W.calm = now, W.sig = W.base = 0, g_hand = Hand{}; return; }
    if (weatherfix::missionNow() == 1) { W.mission = W.calm = now, W.sig = 0, g_hand = Hand{}; return; }
    handTick(w, now);
    if (jobs::busy() || omui::workingShown() || wearlook::applying() || outside::waiting(w)) { W.calm = now; return; }
    if (now < W.next || now - W.calm < 1.5) return;
    W.next = now + 0.75;
    Two& T = g_two[w];
    if (T.half && (now - W.arrived <= 6.0 || now - W.mission <= 6.0)) return;
    if (T.half) {  // it was going on when the game stopped, or you switched to the other one
        if (++W.tries > 2) { T.half = false, twoWrite(); return util::log("two looks: %s: tried twice, left as it is", leadIs(w)); }
        util::log("two looks: %s: %s was cut off while going on: once more", leadIs(w), T.on ? "the ped" : "their own look");
        return goLook(w, T.on, nullptr, false);
    }
    const uint64_t sig = lookSig();
    if (!sig) return;
    if (sig != W.sig) { W.sig = sig, W.since = now; return; }
    if (now - W.since < 2.0) return;
    const bool ped = faces::someoneElse(w), any = ped || faces::swappedNow();
    if (T.on && !any) {  // Restore Character, the game's own look, the setting that loads them as themselves
        util::log("two looks: %s is back in their own face and body another way: that's their own look now (the ped is kept)", leadIs(w));
        T.on = 0, W.base = 0, anotherNow(w), twoWrite();
        if (T.look[0].any()) undoTo(w, 0, 0, T.look[0]);  // what they have on now becomes their own look: Undo brings back the one that was kept
        faces::undoSlot(w, 0);  // nothing of ours runs now (above)
        return;
    }
    if (!T.on && ped) {
        util::log("two looks: %s has somebody else's face and body: that's the ped's look", leadIs(w));
        T.on = 1, W.base = 0, anotherNow(w), twoWrite();
        faces::undoSlot(w, 1);  // nothing of ours runs now (above)
        return;
    }
    if (sig == T.look[T.on].sig) { W.base = sig, W.changed = false; return; }
    // The ped's look: a load can leave pieces of it out. That's no change of yours, so the whole one stays kept until you change something:
    // what's on once it has settled is what a change is measured from.
    if (T.on && T.look[1].any() && (T.look[1].sig || T.look[1].read) && !W.changed && (!settled(now) || !W.base || W.base == sig)) { W.base = sig; return; }
    if (!settled(now)) return;
    W.changed = true;
    keepLook(w, "it changed");
}
