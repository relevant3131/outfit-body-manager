// Outfit & Body Manager 2.0.0 beta 2 - the new menu's Swap, part of faces.cpp (included at its end): one place for what used to be
// Face Swap, Body Swap, Full Swap, Makeup From Someone, Body Hair From Someone, Ready-Made Outfits and Copy Someone's Outfit.
// You pick a person first, then tick what to take from them. What goes on is the same code as before.
namespace {
int g_spPage = -1, g_spMine = -1, g_spPerson = -1;
struct Take { bool all = false, face = false, body = false, skin = true, makeup = false, bodyHair = false, outfit = false; } g_take;
struct Who { uint64_t model = 0; std::string name; bool live = false; Near close; } g_who;
std::string g_spCat, g_spSearch;
std::vector<std::pair<std::string, uint64_t>> g_spRows;  // the list the person came from

std::string groupName(const std::string& c) { return c == "Ambient Female" ? "Women in the Street" : c == "Ambient Male" ? "Men in the Street" : c == "Mission & Other" ? "Everyone Else" : c == "Random Events" ? "Chance Meetings" : c; }
// 2.0.0 beta 5: as a ped of your own (or ZexM's) all of somebody and their outfit; a face, a body and the rest by itself is Jason's and Lucia's
bool canPick() { return game::lead() >= 0 || session::ownPed(); }
bool anyone() { return g_rmEveryone || realNow(); }  // becoming somebody doesn't ask whether you were a man or a woman
bool otherSex() { const int s = sexOf(g_who.model); return s >= 0 && s != sexNow(); }  // only their clothes, or all of them
bool partly() { return game::lead() >= 0 && !otherSex(); }
std::vector<std::pair<std::string, uint64_t>> peopleRows() {
    const int sex = sexNow();
    const std::string q = util::lower(g_spSearch);
    std::vector<std::pair<std::string, uint64_t>> rows;
    for (const models::Category& c : models::categories(models::PEDS)) {
        if ((q.empty() && c.name != g_spCat) || !listedCategory(c.name)) continue;
        for (int i : c.items) {
            const models::Model& md = models::list(models::PEDS)[size_t(i)];
            if (md.state < 0 || (anyone() ? sexOf(md.key) < 0 : sexOf(md.key) != sex)) continue;
            const std::string shown = personName(md.name);
            if (!q.empty() && util::lower(shown).find(q) == std::string::npos && util::lower(md.name).find(q) == std::string::npos) continue;
            if (std::none_of(rows.begin(), rows.end(), [&md](const auto& r) { return r.second == md.key; })) rows.emplace_back(shown, md.key);
        }
    }
    std::sort(rows.begin(), rows.end());
    std::map<std::string, int> seen;  // two of the same name: numbered
    for (auto& r : rows) if (const int n = ++seen[r.first]; n > 1) r.first += util::fmt(" %d", n);
    return rows;
}
void setWho(const std::pair<std::string, uint64_t>& r) {
    g_who = Who{};
    g_who.model = r.second, g_who.name = r.first;
    readyCount(r.second);
}
std::vector<std::string> everyCategory(int sex) {
    if (!anyone()) return categories(sex);
    std::vector<std::string> v = categories(sex);
    for (const std::string& c : categories(1 - sex)) if (std::find(v.begin(), v.end(), c) == v.end()) v.push_back(c);
    return v;
}
void spPick(ui::Menu& m) {
    const int sex = sexNow();
    if (!canPick()) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    m.action("Search by Name...", "Type part of a name, like Valentina or bartender.", [] {
        ui::textInput("Search people:", g_spSearch, [](const std::string& s) {
            g_spSearch = util::trim(s);
            g_spCat.clear();
            if (!g_spSearch.empty()) ui::push(g_spList);
        });
    });
    m.action("Nearest Person", "The person in front of you, or the one you aim at.", [] {
        g_nearAt = -1;
        const Near n = nearest(realNow());
        if (!n.valid()) return util::notify("Nobody close enough. Walk up to someone (within 25 m), or aim at them, and try again.");
        const models::Model* md = models::find(models::PEDS, n.model);
        g_who = Who{};
        g_who.model = n.model, g_who.name = md ? personName(md->name) : "Someone", g_who.live = true, g_who.close = n;
        ui::push(g_spPerson);
    }).val([] { return nearText(realNow()); });
    m.items.back().icon = "near";
    if (!realNow()) m.toggle("Show Everyone", &g_rmEveryone, "On: men and women are both listed. From the other ones you can take the outfit; it may not fit.", [] { ui::refresh(); }).saveAs("Show Everyone's Outfits");
    if (!realNow()) m.items.back().icon = "group";
    m.section("Everyone, by group");
    for (const std::string& c : everyCategory(sex)) m.link(groupName(c), g_spList, "Everyone in this group.", [c] { g_spCat = c, g_spSearch.clear(); }).saveAs(c), m.items.back().icon = "group";
}
void spPeople(ui::Menu& m) {
    m.title = g_spSearch.empty() ? groupName(g_spCat) : "\"" + g_spSearch + "\"";
    const int sex = sexNow();
    if (!canPick()) return void(m.info("Play as Jason or Lucia", "People are listed for the character you play."));
    const auto rows = peopleRows();
    g_rowKeys.clear();
    for (const auto& r : rows) {
        g_rowKeys.push_back(r.second);
        m.link(r.first, g_spPerson, "Select, then tick what you want from them.", [r, rows] { g_spRows = rows, setWho(r); });
        m.items.back().icon = "person";
        if (anyone() && sexOf(r.second) != sex) m.val([s = sexOf(r.second)] { return std::string(s == 1 ? "Woman" : "Man"); });
    }
    if (rows.empty()) m.info("Nobody found", g_spSearch.empty() ? "No one here fits your character." : "Try part of the name.");
}

// ---- Put On ----
// The tattoos, makeup and body hair on them now, for one Undo of everything a Put On changes.
std::function<void()> wayBack(int w) {
    std::vector<Worn> on, selves, hair;
    metaped::worn(game::me(), &on, nullptr);
    for (const Worn& x : on) {
        if (bodyHairCat(x.cat)) hair.push_back(x);
        else if (wardrobe::selfPiece(x.item, x.cat) || wardrobe::loosePiece(x.item, x.cat)) selves.push_back(x);
    }
    return [w, selves, hair] {
        const Ped me = game::me();
        if (!game::exists(me) || game::lead() != w) return;
        giveSelf(me, selves, "Undo");
        std::vector<Worn> now, back;
        metaped::worn(me, &now, nullptr);
        for (const Worn& y : now)
            if (bodyHairCat(y.cat) && !hasItem(hair, y.item)) metaped::removeItem(me, y.item, nullptr), wearlook::pieceOff(me, y.item);
        for (const Worn& x : hair) if (!hasItem(now, x.item)) back.push_back(x);
        if (!back.empty()) wearBatch(me, back);
        g_bodyHairOn[w].clear();  // what's kept on after a load is what was there before
    };
}
void copyLive(const Ped& ped, const std::string& name) {  // worker: their clothes as they stand there (copyNearestOutfit's own job)
    const int w = game::lead();
    if (!game::exists(ped)) return util::notify("They walked off, so their outfit stayed with them.");
    std::string label;
    const int left = wardrobe::copyOutfitOf(ped, &label);
    if (left == -2) util::notify("%s has no clothes to copy.", name.c_str());
    else if (left >= 0) util::toast("You're wearing %s's outfit.", name.c_str());
    if (left >= 0 && w >= 0 && (g_lead[w].now.part[FACE].byLook || g_lead[w].now.part[BODY].byLook)) metaped::worn(game::me(), &g_lead[w].mine, nullptr);
}
std::string ticked() {
    const Take& t = g_take;
    if (t.all) return "Everything";
    const bool some = partly(), listed = some && !g_who.live;
    std::vector<std::string> v;
    if (t.face && some) v.push_back("Face");
    if (t.body && some) v.push_back("Body");
    if (t.skin && some && (t.face || t.body)) v.push_back("Skin Tone");
    if (t.makeup && listed) v.push_back("Makeup");
    if (t.bodyHair && listed) v.push_back("Body Hair");
    if (t.outfit) v.push_back("Outfit");
    std::string out;
    for (size_t i = 0; i < v.size(); ++i) out += (i == 0 ? "" : i + 1 == v.size() ? " and " : ", ") + v[i];
    return out;
}
void putOnTicked() {
    const Take t = g_take;
    const Who who = g_who;
    const bool some = partly(), listed = some && !who.live;
    if (ticked().empty()) return util::notify("Couldn't put anything on: tick what you want from %s first.", who.name.c_str());
    if (who.live && !game::exists(who.close.ped)) return util::notify("Couldn't find %s any more: they walked off. Go back and pick someone else.", who.name.c_str());
    if (t.all) return who.live ? cloneNearest(&who.close) : chooseWhole(who.model);
    const bool face = t.face && some, body = t.body && some, makeup = t.makeup && listed, bodyHair = t.bodyHair && listed, outfit = t.outfit;
    if (body) g_bodySkin = t.skin;
    if (face) g_faceSkin = t.skin && (!body || g_bodySkin);
    if (face || body) save();
    const int n = face + body + makeup + bodyHair + outfit;
    if (n == 1 && (face || body)) return who.live ? chooseNearest(face ? FACE : BODY, &who.close) : choose(face ? FACE : BODY, who.model);
    if (n == 1 && outfit) return who.live ? copyNearestOutfit(&who.close) : wearReady(who.model, -1, who.name + "'s outfit");

    // several at once: one job, and one Undo for all of it
    if (leadNow() < 0) return;
    if (outfit) {
        std::string whose, list, why;
        if (wardrobe::serviceCurrent(&whose, &list, &why)) g_outfitBefore = list, g_outfitWho = whose;
    }
    const auto rest = [=] {
        if (makeup) step("Their makeup"), makeupWork(who.model, who.name, false, Ped());
        if (bodyHair) step("Their body hair"), bodyHairWork(who.model, who.name);
        if (outfit) step("Their outfit"), who.live ? copyLive(who.close.ped, who.name) : readyWork(who.model, -1, who.name + "'s outfit");
    };
    const std::string title = util::fmt("Putting on %s's %s", who.name.c_str(), util::lower(ticked()).c_str());
    if (face || body) {
        run("Several swaps", title, [=](int w) {
            State s = g_lead[w].now;
            Donor live;
            if (who.live) {
                if (!game::exists(who.close.ped)) return util::notify("They walked off before it started, so nothing changed. Try someone else.");
                step("Reading them as they are");
                if (!liveDonor(who.close.ped, &live)) return util::notify("Couldn't read them. Walk up to someone else and try again.");
                liveLookPed = &who.close.ped;
            }
            Part f, b;
            const bool got = (!face || partOf(w, FACE, who.model, &f, who.live ? &live : nullptr)) && (!body || partOf(w, BODY, who.model, &b, who.live ? &live : nullptr));
            liveLookPed = nullptr;
            if (!got) return;
            if (face && body && f.byLook && b.byLook) b.look = f.look;  // both with the same look of theirs
            if (face) s.part[FACE] = f;
            if (body) s.part[BODY] = b;
            if (makeup || bodyHair) library::undoAlso(wayBack(w));
            const bool ok = change(w, s, outfit);
            library::undoAlso(nullptr);  // no step came: nothing to take back
            if (!ok) return;
            if (face && body) { if (g_composeFailed == 0) util::toast("%s has %s's face and body.", whoName(w), who.name.c_str()); }
            else saidDone(w, face ? FACE : BODY);
            rest();
        });
        return;
    }
    g_working = true;
    omui::working(title, "Your face and body stay");
    if (!jobs::post("Putting on several things", [=] {
            const int w = game::lead();
            if (w >= 0 && game::exists(game::me())) {
                failsafe::beforeChange("Swap");
                library::undoHair(true);
                if (bodyHair) library::undoAlso(wayBack(w));
                g_title = title;
                rest();
                g_title.clear();
            }
            omui::working("");
            g_working = false;
            ui::refresh();
        }))
        g_working = false, omui::working("");
}
bool g_skinShown = false;  // Skin Tone's square: only on with a face or body to come with
void tickedNow(bool* it) {  // Everything stands alone: ticking it takes the others off, and the other way round
    if (it == &g_take.all && g_take.all) g_take.face = g_take.body = g_take.makeup = g_take.bodyHair = g_take.outfit = false;
    else if (it != &g_take.all && *it) g_take.all = false;
    ui::refresh();
}
void spPersonPage(ui::Menu& m) {
    m.grid = true;
    m.title = g_who.name.empty() ? "Someone" : g_who.name;
    if (!canPick()) return void(m.info("Play as Jason or Lucia", "Go back to your story character first."));
    const bool some = partly(), live = g_who.live, listed = some && !live, real = realNow() || session::on(), all = some || real;
    if (!all) g_take.all = false;
    auto part = [&m](const char* name, bool* b, const char* help, int span, const char* icon, const char* sub = "") {
        m.toggle(name, b, help, [b] { tickedNow(b); }).noSave().tile(span, 0, icon, sub);
    };
    if (all)
        m.toggle("Everything", &g_take.all, session::on() ? "All of them on the character ZexM gave you." : real ? util::fmt("You really become them, and %s stays untouched. Undo puts you back.", leadBehind().c_str())
                 : live ? "All of them, exactly as they stand there. Undo puts you back." : "Become them: all of it at once. Undo puts you back.", [] { tickedNow(&g_take.all); })
            .noSave().tile(12, 84, "all", "Face, body, skin tone, hair and clothes").testing();
    m.section(all ? "Or pick what you like" : "What you can take");
    if (some) {
        const int span = listed ? 4 : 6;
        part("Face", &g_take.face, "Only their face. Your hair and the rest stay.", span, "face");
        m.testing();
        part("Body", &g_take.body, "Only their body shape and skin. Your face, hair and clothes stay.", span, "body");
        g_skinShown = g_take.skin && (g_take.face || g_take.body);
        m.toggle("Skin Tone", &g_skinShown, "Their skin tone. It only comes along with their face or body.", [] {
            if (!g_take.face && !g_take.body) util::notify("Couldn't take only the skin tone: tick Face or Body too, it comes with them.");
            else g_take.skin = g_skinShown;
            ui::refresh();
        }).noSave().tile(span, 0, "tone", "with face or body");
        if (listed) {
            part("Makeup", &g_take.makeup, "Their lipstick, eyeshadow, eyeliner and blush.", 4, "makeup");
            part("Body Hair", &g_take.bodyHair, "Their chest, arm and leg hair, if they have any.", 4, "chest");
        }
        part("Outfit", &g_take.outfit, "Their clothes and accessories. Your face, body and hair stay.", span, "hanger", live ? "as they wear it" : "as they come");
    } else part("Outfit", &g_take.outfit, "Their clothes and accessories. They may not fit you.", 12, "hanger", live ? "as they wear it" : "as they come");
    const std::string what = ticked();
    m.action(what.empty() ? "Tick What You Want" : "Put On " + what, what.empty() ? "Tick one or more squares above, then come back here." : "Puts on everything you ticked. Undo takes all of it off again.", [] { putOnTicked(); })
        .saveAs("Put On").tile(12, 62, "check");
    m.items.back().strong = true;
    if (!live) {
        m.link("All Their Outfits", g_rmLooks, "Every outfit they have in the game. Pick one, and choose what comes with it.", [] { g_rmModel = g_who.model, g_rmName = g_who.name, readyCount(g_who.model); })
            .val([] { const auto it = g_rmCount.find(g_who.model); return it == g_rmCount.end() || it->second < 0 ? std::string() : util::fmt("%d", it->second + 1); })
            .tile(12, 56, "hanger");
    }
}

void spMine(ui::Menu& m) {
    const int w = game::lead();
    if (session::ownPed()) {  // 2.0.0 beta 5
        const std::string n = ownName();
        m.section("Who you are");
        m.info(n.empty() ? "Your ZexM Character" : n, session::on() ? "On the character ZexM gave you." : util::fmt("A character of your own, not Jason or Lucia. What you change never touches %s. Missions, saving the game and %s's guns stay with %s.", leadBehind().c_str(), leadBehind().c_str(), leadBehind().c_str()));
        m.items.back().icon = "person";
        if (session::on() && ownWasHere()) m.action("Back to My ZexM Character", "The face, body, hair and clothes ZexM gave you.", [] { backToOwnPed(); });
        realRows(m);
        m.section("When you take everything");
        realToggle(m);
        m.section("Put it back");
        undoRow(m);
        return;
    }
    if (w < 0) return void(m.info("Play as Jason or Lucia", "Go back to your story character first."));
    const Lead& L = g_lead[w];
    m.section("From someone else");
    for (int k = 0; k < 2; ++k) {
        const Part& p = L.now.part[k];
        const char* name = k == FACE ? "Face" : "Body";
        if (p.on()) {
            m.action(name, k == FACE ? "Select to get your own face back. The rest stays." : "Select to get your own body back. The rest stays.", [k] { backToOwn(k); })
                .val([] { return std::string("Back to mine"); }).saveAs(k == FACE ? "Back to My Own Face" : "Back to My Own Body");
            m.items.back().sub = p.name + "'s" + (p.matched ? ", matched on your own" : "");
        } else {
            m.info(name, k == FACE ? "This is your own face. Pick Someone gives you another." : "This is your own body. Pick Someone gives you another.").val([] { return std::string("Your own"); });
        }
        m.items.back().icon = k == FACE ? "face" : "body";
    }
    auto skin = [](bool* on, int k) {
        return [on, k] {
            (void)on;
            save();
            const int lead = game::lead();
            if (lead >= 0 && g_lead[lead].now.part[k].on()) run("Skin tone", util::fmt("Changing %s's skin tone", whoName(lead)), [](int l) { change(l, g_lead[l].now); });
        };
    };
    m.toggle("Skin Tone of Their Body", &g_bodySkin, "Off if your neck and body don't match: the skin tone then follows your face.", skin(&g_bodySkin, BODY)).saveAs("Apply Their Skin Tone (body)");
    m.toggle("Skin Tone of Their Face", &g_faceSkin, "On: a face you take brings its skin tone. It may not match your body.", skin(&g_faceSkin, FACE)).saveAs("Apply Their Skin Tone (face)");
    if (L.paused) m.info("Paused", "The game kept putting it back the way it was. Pick it again to try once more.");
    if (L.now.part[BODY].matched)
        m.info("Matched Body", util::fmt("%s's real body only comes with their whole look, so it's matched on yours: their shape and skin tone. Your own comes back with your own body.", L.now.part[BODY].name.c_str()));
    m.section("When you take everything");
    realRows(m);
    realToggle(m);
    m.section("Put it back");
    if (!g_outfitBefore.empty()) {
        m.action("Put My Outfit Back", "What you wore before the last outfit you took from someone.", [] {
            std::string why;
            if (!wardrobe::serviceWear(g_outfitWho, g_outfitBefore, "your outfit", &why)) return util::notify("Couldn't put it back: %s", why.c_str());
            keepAfterOutfit();
        });
        m.items.back().icon = "hanger";
    }
    undoRow(m);
    resetRow(m);
}
}  // namespace

int swapPage() {
    if (g_spPage >= 0) return g_spPage;
    facePage(), readyPage();  // their pages: the outfits' own one is used here too
    g_spPage = ui::create("Pick Someone", "swap_new");
    g_spMine = ui::create("On You", "swap_new_mine");
    g_spList = ui::create("People", "swap_new_people");
    g_spPerson = ui::create("Someone", "swap_new_person");
    for (int p : {g_spPage, g_spMine, g_spList, g_spPerson}) ui::get(p).remember = false;
    ui::get(g_spPage).rebuild = [](ui::Menu& m) { spPick(m); };
    ui::get(g_spMine).rebuild = [](ui::Menu& m) { spMine(m); };
    ui::get(g_spList).rebuild = [](ui::Menu& m) { spPeople(m); };
    ui::get(g_spPerson).rebuild = [](ui::Menu& m) { spPersonPage(m); };
    return g_spPage;
}
int swapMinePage() { return swapPage(), g_spMine; }
int personPage() { return swapPage(), g_spPerson; }
bool personNext(int dir) {
    if (g_who.live || g_spRows.size() < 2) return false;
    const auto it = std::find_if(g_spRows.begin(), g_spRows.end(), [](const auto& r) { return r.second == g_who.model; });
    if (it == g_spRows.end()) return false;
    const int n = int(g_spRows.size()), i = (int(it - g_spRows.begin()) + dir + n) % n;
    setWho(g_spRows[size_t(i)]);
    return true;
}
void swapFor(const char* part) {
    const std::string p = part ? part : "";
    g_take = Take{};
    g_take.outfit = p == "outfit", g_take.makeup = p == "makeup", g_take.bodyHair = p == "bodyhair";
}
std::vector<std::pair<const char*, std::string>> swapStrip() {
    if (session::ownPed()) return {{"person", ownName().empty() ? std::string("Your ZexM character") : ownName()}};
    const std::string f = faceSummary(), b = bodySummary();
    return {{"face", f.empty() ? "Your own" : f}, {"body", b.empty() ? "Your own" : b}};
}
