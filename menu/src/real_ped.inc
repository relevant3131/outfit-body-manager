// Outfit & Body Manager 2.0.0 beta 5 - a ped of your own in story mode, part of faces.cpp (included in its own-ped section).
//
// Nate, 27 Dec: "is there a clean or reliable way we could make it so we aren't neither jason or lucia ... our jason and lucia edits
// will be separate without issue", and "if we spawn as a gender we dont need to be prevously a male or female ped it should fully swap".
//
// Up to beta 4 a Full Swap, a clone or a saved character with somebody's body only changed how Jason or Lucia looked. Here you
// become a ped of that person's own model (game::setPlayerModel: the game's own way to hand the player another ped), and their look,
// clothes and the rest go on it the way they go on the ped a ZexM server gave you. The Jason or Lucia you were waits out of sight,
// untouched, and is handed back as they were left. Saves of the game wait while you're somebody else (failsafe.cpp), and a mission
// gets its Jason or Lucia back by itself. What only Jason and Lucia have stays theirs: missions, the game's own wardrobe, the
// weapon wheel's own guns, a face or a body by itself.
struct Before { bool lead = true; json::Value shape; std::string who, list, name; };  // who you were, for Undo and the last ped
struct Real { bool on = false; Ped ped; uint64_t model = 0; std::string name; } g_real;
std::function<void()> g_afterBack;  // on the menu's own fiber, once you're Jason or Lucia again
bool g_undoingPed = false;          // Undo's own way back is no new step
bool g_lastRead = false;
Before g_last;                      // the last one you were (last_ped.json); lead: nobody yet
std::string g_lastText;

const char* leadName() { return game::lead() >= 0 ? (game::lead() ? "Jason" : "Lucia") : game::originalCharacter() == 0xD058819Fu ? "Lucia" : "Jason"; }
std::wstring lastPath() { return util::dataDir() + L"last_ped.json"; }
void readLast() {
    if (g_lastRead) return;
    g_lastRead = true;
    std::string t;
    for (const std::string& line : util::readLines(lastPath())) t += line + "\n";
    json::Value v;
    if (t.empty() || t.size() > 512 * 1024 || !json::parse(t, &v) || !v.get("shape") || v.s("name").empty()) return;
    if (!modelFromText(v.get("shape")->s("look_of"))) return;
    g_last.lead = false, g_last.shape = *v.get("shape"), g_last.who = v.s("who"), g_last.list = v.s("outfit"), g_last.name = v.s("name");
    g_lastText = t;
}
void keepAsLast(const Before& b) {
    if (b.lead) return;
    readLast();
    g_last = b;
    json::Value v = json::Value::object();
    v.set("name", json::Value::string(b.name)), v.set("who", json::Value::string(b.who)), v.set("shape", b.shape), v.set("outfit", json::Value::string(b.list));
    const std::string t = json::write(v, true) + "\n";
    if (t == g_lastText) return;
    g_lastText = t;
    util::writeFileSoon(lastPath(), t);
}
// The menu's own fiber: who you are now, all of them, as a save has it.
Before whoBefore() {
    Before b;
    if (!session::story()) return b;
    std::string why;
    const std::vector<std::string> held = g_notHeld;
    b.shape = json::Value::object();
    if (!ownToShape(&b.shape) || !wardrobe::serviceCurrent(&b.who, &b.list, &why)) return Before{};
    g_notHeld = held;
    b.lead = false, b.name = pedName();
    keepAsLast(b);
    return b;
}
// On the menu's own fiber: whether you can become that person now.
bool realFits(uint64_t model, bool say) {
    const Ped me = game::me();
    std::string why;
    if (!game::exists(me) || ENTITY::IS_ENTITY_DEAD(me)) why = "Not while you're down.";
    else if (CAM::IS_SCREEN_FADED_OUT() || STREAMING::IS_PLAYER_SWITCH_IN_PROGRESS()) why = "Wait for the loading screen or the character switch to finish.";
    else if (game::leadOfModel(model) >= 0) why = util::fmt("That's %s. Go back to them, or switch to them the game's own way.", game::leadOfModel(model) ? "Jason" : "Lucia");
    else if (!model || !wearlook::grownBody(model)) why = "You can't be them: this works for grown men and women.";
    if (why.empty()) return true;
    if (say) util::notify("%s", why.c_str());
    return false;
}
// On a mission, or with Really Become Them off: only how Jason or Lucia looks changes, so it has to be somebody with a body like theirs.
bool safeFits(uint64_t model) {
    const int w = game::lead(), its = sexOf(model);
    if (w >= 0 && its >= 0 && its != sexOfLead(w))
        return util::notify(g_realOn ? "You're on a mission, and that one needs %s. You can be %s after it." : "Your swaps are set to story safe, so %s can't be %s. Switch on Really Become Them for that.", whoName(w),
                            its ? "a woman" : "a man"), false;
    if (g_realOn && weatherfix::missionNow() == 1) util::toast("On a mission you stay %s and only look like them.", w == 1 ? "Jason" : "Lucia");
    return true;
}
void goBackTo(const Before& b);
// Worker: you're that person, before their clothes go on. On a ZexM server that's their look on the ped it gave you; in story mode
// a ped of theirs. 0: you're who you were (said why).
int beThem(const OwnWant& w, const Before& before) {
    if (session::on()) return wearOwn(w);
    const std::string shown = !g_ownShown.empty() ? g_ownShown : !w.name.empty() ? w.name : std::string("them");
    g_ownShown.clear();
    const Ped was = game::me();
    const uint64_t from = game::modelOf(was);
    util::log("real ped: becoming \"%s\" (model 0x%016llX, look %d) from %s (model 0x%016llX, %s)", shown.c_str(), (unsigned long long)w.model, w.look,
              before.lead ? leadName() : before.name.c_str(), (unsigned long long)from, session::story() ? "a ped of your own" : "a lead");
    const bool same = session::story() && from == w.model;
    if (!same) {
        step("Making " + shown);
        if (!game::setPlayerModel(w.model)) return util::notify("The game didn't let you become %s. Nothing changed. Try again in a moment.", shown.c_str()), 0;
        for (int i = 0; i < 60 && (!session::story() || !vh::invoke<BOOL>(0x273014C35F437051ull, game::me())); ++i) WAIT(50);  // IS_PED_READY_TO_RENDER
    }
    if (!session::story()) {
        util::log("real ped: control isn't on a ped of theirs (lead %d, away %d)", game::lead(), game::transformed() ? 1 : 0);
        return util::notify("Becoming %s didn't work. If anything looks wrong, use Undo & Fix.", shown.c_str()), 0;
    }
    bodyshape::newPed(same && was == game::me());
    g_ownWas = OwnWas{}, g_ownNow = OwnNow{};
    g_real = Real{true, game::me(), w.model, shown};
    if (!g_undoingPed) library::notePed([before] { goBackTo(before); });
    g_undoingPed = false;
    if (!wearOwn(w, true)) {
        util::log("real ped: you're %s, but the look itself didn't go on: they stay as the game made them", shown.c_str());
        g_ownNow = OwnNow{game::me(), w.model, 0, w.name};
    }
    return 1;
}
// Worker: the sliders of a save on a ped of your own: its own ones, else those it had over that person's look on Jason or Lucia.
void slidersFrom(const json::Value& shape, const OwnWant& w, int its) {
    if (!session::story()) return;
    json::Value set = json::Value::object();
    const int lead = its == 0 ? 1 : 0;
    bodyshape::PedBody b;
    bodyshape::playedBody(&b);
    if (const json::Value* v = shape.get("sliders")) {
        set = *v;
        // beta 5 could save a ped with that person's body twice (slidersToPed)
        if (const json::Value* body = v->get("body"); body && v->s("over") != "ped") set.set("body", bodyshape::slidersToPed(json::Value(*body), b, b, lead, true));
    } else if (!shape.flag("mp") && w.model && slidersGoOnAfter(shape, true)) {
        set = shape;
        set.set("size", json::Value::number(sizeFromSwap(shape) ? 100.f : bodyshape::sizeAcross(float(shape.n("size", 100)), lead, b.size, true)));
        const json::Value* part = shape.get("body_part");
        const std::string saved = part && part->type == json::Value::Object ? part->s("shape") : "";
        if (const json::Value* body = shape.get("body")) set.set("body", bodyshape::slidersToPed(json::Value(*body), saved.empty() ? b : bodyFrom(saved), b, lead));
    }
    if (shape.get("sizes") && !shape.s("sizes").empty()) director::putLeadSizes(shape.s("sizes"));
    std::string why;
    if (!bodyshape::serviceSet("ped", set, &why)) util::log("real ped: the sliders didn't go on: %s", why.c_str());
}
void saidBecame(const std::string& name, int left) {
    if (session::on()) return util::toast("You're %s now, exactly as they are. Your height stays as ZexM has it.", name.c_str());
    if (left > 0) util::notify("You're %s now, except %d of the clothing pieces that wouldn't go on.", name.c_str(), left);
    else util::toast("You're %s now. %s stays untouched.%s", name.c_str(), leadName(), omui::switchHint(true).c_str());
    static bool told = false;
    if (told) return;
    told = true;
    if (failsafe::pauseSavesHeld()) util::notify("The game can't save while you're somebody else. Go back to %s first when you want to save.", leadName());
    else util::notify("Don't save in the pause menu while you're somebody else: go back to %s first. Autosaves wait by themselves.", leadName());
}
void goBackTo(const Before& b) {
    if (b.lead) return backToLead();
    g_undoingPed = true;
    ownFromShape(b.shape, b.who, b.name, [list = b.list, name = b.name] { return std::max(0, wardrobe::dressMe(list, name, nullptr)); });
}

// ---- ZexM: somebody of the other gender --------------------------------------------------------------------------------------------
// The ped there is ZexM's to change, never ours (its engine and the server know it by its model). So the menu says how, and what you
// picked goes on by itself once ZexM has given you a ped of that gender and is done with it.
struct Pending { json::Value shape; uint64_t model = 0; std::string who, name; std::function<int()> given; int its = -1; double until = 0; } g_pendingPed;
bool askZexm(int its, uint64_t model, const std::string& name) {
    const int sex = sexNow();
    if (!session::on() || sex < 0 || its < 0 || its == sex) return g_pendingPed = Pending{}, false;
    g_pendingPed = Pending{};
    g_pendingPed.its = its, g_pendingPed.name = name, g_pendingPed.model = model, g_pendingPed.until = util::now() + 300.0;  // (as long as ZexM may take, and a while to type it)
    const models::Model* m = models::find(models::PEDS, model);
    if (!m) m = models::find(models::PEDS, game::leadBody(its ? 0 : 1));  // Jason's or Lucia's own body: theirs
    const std::string cmd = "/obmped" + (m ? " " + m->name : std::string());
    util::log("zexm: \"%s\" is a %s, the ped ZexM gave you a %s: waiting for one that fits (%s)", name.c_str(), its ? "woman" : "man", sex ? "woman" : "man", cmd.c_str());
    util::notify("%s is a %s and ZexM has you as a %s. Type %s in the chat (needs our obm_ped script on your server), or change it in ZexM's own /perso. Then walk around: %s goes on by itself.",
                 name.c_str(), its ? "woman" : "man", sex ? "woman" : "man", cmd.c_str(), name.c_str());
    return true;
}
bool pedForSex(uint64_t model, const std::string& name) { return askZexm(sexOf(model), model, name); }
uint64_t bodyOfShape(const json::Value& shape) {  // whose body a save has; 0: Jason's or Lucia's own, or it isn't known
    if (shape.flag("mp")) { const uint64_t m = modelFromText(shape.s("look_of")); return game::leadOfModel(m) >= 0 ? 0 : m; }
    Part b;
    if (partFrom(-1, BODY, shape.get("body_part"), &b, true)) {
        // (by its pieces: only with the same person's face, so a body on its own stays Jason's or Lucia's)
        Part f;
        const bool all = b.byLook || (partFrom(-1, FACE, shape.get("face_part"), &f, true) && !f.matched && f.model == b.model);
        return all && !b.matched && b.model < 0xFFFFFFFF00000000ull && game::leadOfModel(b.model) < 0 ? b.model : 0;
    }
    return shape.get("body_part") ? 0 : modelFromText(shape.s("body_of"));
}
bool pedForSave(const json::Value& shape, const std::string& who, const std::string& name, const std::function<int()>& given) {
    const uint64_t body = bodyOfShape(shape), any = shape.flag("mp") ? modelFromText(shape.s("look_of")) : body;
    int its = sexOf(any);
    if (its < 0) its = who == "jason" ? 0 : who == "lucia" ? 1 : -1;
    if (!askZexm(its, body, name)) return false;
    g_pendingPed.shape = shape, g_pendingPed.who = who, g_pendingPed.given = given;
    return true;
}
void pendingTick(double now) {
    if (g_pendingPed.its < 0) return;
    if (!session::on() || now > g_pendingPed.until) return void(g_pendingPed = Pending{});
    if (!session::allowed() || !session::ownPed() || sexNow() != g_pendingPed.its || jobs::busy() || g_working) return;
    const Pending p = std::move(g_pendingPed);
    g_pendingPed = Pending{};
    util::log("zexm: a ped of the right gender now: \"%s\" goes on", p.name.c_str());
    if (p.shape.type == json::Value::Object) ownFromShape(p.shape, p.who, p.name, p.given);
    else becomeOwn(p.model);
}
}  // namespace

bool realNow() { return g_realOn && !session::on() && weatherfix::missionNow() != 1; }
bool* realOn() { return &g_realOn; }
bool wholePerson(const json::Value& shape) {
    const json::Value* ped = shape.get("ped");
    const uint64_t body = bodyOfShape(ped && ped->type == json::Value::Object ? *ped : shape);
    return body && wearlook::grownBody(body);  // (somebody the list doesn't know is only put on Jason or Lucia, as before)
}
std::string pedName() {
    if (!session::story()) return "";
    if (g_real.on && g_real.ped == game::me() && !g_real.name.empty()) return g_real.name;
    const models::Model* m = models::find(models::PEDS, game::modelOf(game::me()));
    return m ? personName(m->name) : "Someone";
}
std::string leadBehind() { return leadName(); }
void backToLead(std::function<void()> then) {
    if (!session::story()) { if (then) then(); return; }
    whoBefore();
    const std::string was = pedName();
    runOwn(util::fmt("Going back to %s", leadName()), [then, was] {
        std::string why;
        const std::string name = leadName();
        if (!game::restoreOriginal(&why)) return util::notify("Couldn't go back to %s: %s.", name.c_str(), why.empty() ? "try again in a moment" : why.c_str());
        g_real = Real{};
        util::log("real ped: %s again, after \"%s\"", name.c_str(), was.c_str());
        if (then) g_afterBack = then;
        else util::toast("You're %s again. Nothing on %s has changed.%s", name.c_str(), name.c_str(), omui::switchHint(false).c_str());
    });
}
std::string lastPedName() {
    if (session::story()) return pedName();
    readLast();
    return g_last.lead ? "" : g_last.name;
}
#ifdef OBM_TEST
void testRestart() { g_lastRead = false, g_last = Before{}, g_lastText.clear(), g_real = Real{}; }  // the game started again: only the files are left
#endif
uint64_t lastPedModel() {
    if (session::story()) return game::modelOf(game::me());
    readLast();
    return g_last.lead ? 0 : modelFromText(g_last.shape.s("look_of"));
}
void bePedAgain() {
    if (session::on() || session::story()) return;
    readLast();
    if (g_last.lead) return util::notify("There's nobody yet: become someone first, with Everything in Swap or a saved character.");
    if (weatherfix::missionNow() == 1) return util::notify("You're on a mission, and that needs Jason or Lucia. You can be %s after it.", g_last.name.c_str());
    const Before b = g_last;
    ownFromShape(b.shape, b.who, b.name, [list = b.list, name = b.name] { return std::max(0, wardrobe::dressMe(list, name, nullptr)); });
}
void realRows(ui::Menu& m) {
    if (session::on()) return;
    if (session::story()) {
        m.action(util::fmt("Back to %s", leadName()), util::fmt("You're %s now. %s is untouched, with all your edits.", pedName().c_str(), leadName()), [] { backToLead(); });
        m.items.back().icon = "undo";
    } else if (const std::string n = lastPedName(); !n.empty()) {
        m.action(util::fmt("Be %s Again", n.c_str()), "The last person you were, as you left them.", [] { bePedAgain(); });
        m.items.back().icon = "person";
    }
}
void realToggle(ui::Menu& m) {
    if (session::on()) return;
    m.toggle("Really Become Them", &g_realOn, "On: taking Everything makes you that person, man or woman, and Jason and Lucia stay as they are. Missions still need Jason or Lucia. "
             "Off, story safe: Jason or Lucia only looks like them, so it works on missions.", [] { save(); ui::refresh(); }).noSave();
    m.items.back().icon = "person";
}
void realTick(double now) {
    if (g_afterBack && !jobs::busy() && !g_working) {
        const auto then = std::move(g_afterBack);
        g_afterBack = nullptr;
        then();
    }
    pendingTick(now);
    if (session::on()) return;
    static double missionAt = -1, nextKeep = 0, nextBack = 0;
    static std::vector<uint32_t> seen;
    static bool told = false;
    if (!session::story()) {
        if (g_real.on && !jobs::busy() && !g_working) {  // a death, a load, the game's own switch
            util::log("real ped: you're %s now, \"%s\" ended without the menu", game::lead() == 1 ? "Jason" : game::lead() == 0 ? "Lucia" : "somebody else", g_real.name.c_str());
            g_real = Real{};
        }
        missionAt = -1, told = false;
        return;
    }
    if (jobs::busy() || g_working) return;
    if (!g_real.on || g_real.ped != game::me()) g_real = Real{true, game::me(), game::modelOf(game::me()), ""}, g_real.name = pedName(), seen.clear();
    if (now < nextKeep) return;
    nextKeep = now + 0.5;
    if (weatherfix::missionNow() == 1) {  // the story knows Jason and Lucia only
        if (missionAt < 0) missionAt = now;
        if (now - missionAt < 0.9 || now < nextBack) return;
        nextBack = now + 6.0;
        if (!told) told = true, util::log("real ped: a mission or activity started: back to %s", leadName());
        const std::string was = pedName(), lead = leadName();
        return backToLead([was, lead] { util::notify("A mission needs %s, so you're %s again. You can be %s again after it.", lead.c_str(), lead.c_str(), was.c_str()); });
    }
    missionAt = -1, told = false;
    if (ENTITY::IS_ENTITY_DEAD(game::me()) || CAM::IS_SCREEN_FADED_OUT()) return;
    static double keepAt = 0;
    if (now < keepAt) return;
    keepAt = now + 4.0;
    std::vector<Worn> on;
    if (!metaped::worn(game::me(), &on, nullptr)) return;
    std::vector<uint32_t> is;
    for (const Worn& x : on) is.push_back(x.item);
    for (char c : bodyshape::bodyText()) is.push_back(uint32_t(c));
    if (is == seen) return;  // kept as they are (last_ped.json), so a death or a load doesn't lose what you changed
    seen = is;
    whoBefore();
}
namespace {
