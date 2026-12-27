    // 2.0.0 beta 5 (Nate: "a clean or reliable way we could make it so we aren't neither jason or lucia", "our jason and lucia edits will be
    // separate without issue", "if we spawn as a gender we dont need to be prevously a male or female ped it should fully swap"): a ped of
    // your own in story mode. Part of loadTests: Lucia is ped 0x1234, the people and their pieces are its own.
    {
        printf("== a ped of your own (2.0.0 beta 5)\n");
        uint64_t kMan = 0, kWoman = 0, kMan2 = 0;
        for (const models::Model& m : models::list(models::PEDS)) {
            const char b = game::leadOfModel(m.key) >= 0 ? 0 : wearlook::grownBody(m.key);
            if (b == 'm' && !kMan) kMan = m.key;
            else if (b == 'm' && !kMan2 && m.name.rfind("cs_", 0) == 0 && m.key != kMan) kMan2 = m.key;
            if (b == 'f' && !kWoman && m.name.rfind("cs_", 0) == 0) kWoman = m.key;
        }
        g_men = {kMan, kMan2};
        CHECK(kMan && kWoman && kMan2, "two men and a woman out of the game's list");
        const uint32_t mHead = 0xD5000001u, mEyes = 0xD5000002u, mUp = 0xD5000003u, mLow = 0xD5000004u, mHair = 0xD5000005u, mTee = 0xD5000006u, mPants = 0xD5000007u, mShoes = 0xD5000008u;
        for (const auto& x : std::map<uint32_t, uint32_t>{{mHead, kHead}, {mEyes, kEyes}, {mUp, kUpper}, {mLow, kLower}, {mHair, kHair}, {mTee, kTee}, {mPants, kPants}, {mShoes, kShoes}}) g_fakeCat[x.first] = x.second;
        auto lookOfAny = [&](uint64_t model, int look) {
            if (model == kMan) return std::vector<uint32_t>{mHead, mEyes, mUp, mLow, mHair, mTee, mPants, mShoes};
            if (model == kMan2) return std::vector<uint32_t>{cHead, cEyes, cUp, cLow, cHair, cTee, cPants};
            if (model == kWoman) return std::vector<uint32_t>{aHead, aEyes, aUp, aLow, aHair, red, aTee, cutoffs};
            return lookOfPerson(model, look);
        };
        const auto lookWas = metaped::simLookOf;
        const auto dressWas = looks::simDress;
        std::map<uint64_t, std::vector<uint32_t>> kept;  // what each ped you aren't has on
        auto now = [&] { std::vector<uint32_t> v; for (uint64_t d : simDefs) v.push_back(uint32_t(d)); return v; };
        auto sorted = [](std::vector<uint32_t> v) { std::sort(v.begin(), v.end()); return v; };
        const std::vector<uint32_t> hers = {lHead, lEyes, lUp, lLow, lHair, tank, jeans, lShoes};  // Lucia with an edit or two
        g_onSwitch = [&](uint64_t was, uint64_t is) {
            if (was == is) return;
            kept[was] = now();
            g_wearer = is == 0x1234 ? 0 : is;
            dressLucia(kept.count(is) ? kept[is] : lookOfAny(g_peds[is], 0));
        };
        metaped::simLookOf = [&](const Ped& p, std::vector<metaped::Component>* out) {
            if (p.a == g_playerNow) return false;  // simLook: what the player has on
            if (p.a == 0x1234) { for (uint32_t i : kept[0x1234]) out->push_back({g_fakeCat[i], i}); return true; }
            for (uint32_t i : lookOfAny(g_peds.count(p.a) ? g_peds[p.a] : 0, 0)) out->push_back({g_fakeCat[i], i});
            return true;
        };
        looks::simDress = [&](const Ped& p, int look) {
            if (p.a == g_playerNow) dressLucia(lookOfAny(looks::simLastDonor, look));
            else dressWas(p, look);
        };
        for (uint64_t k : {kMan, kMan2, kWoman}) looks::simLooks[k] = 2;
        auto run = [&](double secs) { for (const double until = g_simTime + secs; g_simTime < until;) frame(), game::transformTick(g_simTime), session::tick(g_simTime), wardrobe::tick(g_simTime), faces::tick(g_simTime), jobs::runPosted(); };
        auto has = [&](uint32_t i) { return std::count(simDefs.begin(), simDefs.end(), uint64_t(i)) == 1; };
        auto meIs = [&](uint64_t model) { return game::modelOf(game::me()) == model && session::story() && game::lead() < 0; };
        auto herself = [&] { return game::lead() == 0 && !session::story() && sorted(now()) == sorted(hers); };
        auto file = [](const std::string& p) { std::string t; if (FILE* f = fopen(p.c_str(), "rb")) { char b[4096]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) t.append(b, k); fclose(f); } return t; };
        auto files = [&](const std::string& dir) { std::vector<std::string> v; if (DIR* d = opendir((g_root + "mods/OutfitBodyManager/library/" + dir).c_str())) { while (dirent* e = readdir(d)) if (std::string(e->d_name).find(".json") != std::string::npos) v.push_back(e->d_name); closedir(d); } return v; };
        const std::string last = g_root + "mods/OutfitBodyManager/last_ped.json", state = g_root + "mods/OutfitBodyManager/";
        remove(last.c_str());
        g_onRespawn(), faces::forgetSwaps(0), wearlook::testReset(), dressLucia(hers), settle(300);
        bodyshape::setBodyText("size=100;hip_width=20", "lucia");
        const std::string shapeWas = bodyshape::bodyText("lucia");
        settle(200);
        const std::string leadIni = file(state + "faces.ini");
        *faces::realOn() = true;

        // ---- a woman becomes a man, and back
        g_logged.clear();
        const size_t herSteps = library::undoSteps();
        faces::testWhole(kMan), jobs::runPosted(), run(3);
        CHECK(meIs(kMan) && has(mHead) && has(mUp) && has(mTee) && !has(lHead) && !has(jeans), "Lucia takes all of a man: you're a ped of his, neither Jason nor Lucia");
        CHECK(sorted(kept[0x1234]) == sorted(hers) && bodyshape::bodyText("lucia") == shapeWas, "Lucia has on what she had on, and her sliders are hers");
        CHECK(!faces::pedName().empty() && faces::lastPedName() == faces::pedName() && faces::leadBehind() == "Lucia", "you're called what he's called (%s), and Lucia is who you go back to", faces::pedName().c_str());
        CHECK(library::undoSteps() == 1, "Undo has one step: who you were");
        CHECK(failsafe::savesHeld() || logged("can't hold the game's saves") || logged("Don't save in the pause menu"), "saving is held or warned about");
        CHECK(bodyshape::bodyText() == "size=100", "his sliders start at his own body");
        g_onOthers = 0;
        wardrobe::wearHairColour(hat, "Cap"), jobs::runPosted(), run(14);
        CHECK(has(hat) && has(mHead) && !g_onOthers && sorted(kept[0x1234]) == sorted(hers), "a hat goes on him, not on the Lucia nobody sees");
        CHECK(logged("own ped: ") && !logged("zexm:"), "the log calls him a ped of your own, not ZexM's");
        CHECK(library::undoSteps() == 2, "and that's a step of its own (%zu)", library::undoSteps());
        library::undoLast(), jobs::runPosted(), run(3);
        CHECK(!has(hat) && meIs(kMan), "Undo: the hat's off, you're still him");
        bodyshape::setBodyText("size=104;hip_width=10"), run(6);
        CHECK(bodyshape::bodyText() == "size=104;hip_width=10" && bodyshape::bodyText("lucia") == shapeWas, "sliders work on him and aren't Lucia's");
        const std::string lastText = file(last);
        CHECK(lastText.find("\"look_of\"") != std::string::npos && lastText.find("hip_width") != std::string::npos, "the last person you were is kept as you left him, sliders too");
        faces::backToLead(), jobs::runPosted(), run(4);
        CHECK(herself() && bodyshape::bodyText("lucia") == shapeWas, "Back to Lucia: her, exactly as she was");
        CHECK(library::undoSteps() == herSteps, "her own Undo steps are hers (%zu)", library::undoSteps());
        CHECK(file(state + "faces.ini") == leadIni, "no face or body swap was written down for her");
        CHECK(g_peds.empty() || std::none_of(g_peds.begin(), g_peds.end(), [&](const auto& x) { return x.second == kMan && x.first == g_wearer; }), "his ped isn't left standing there");

        // ---- the last one again, then somebody else from there, and Undo
        CHECK(!faces::lastPedName().empty(), "who you were last is offered: %s", faces::lastPedName().c_str());
        faces::bePedAgain(), jobs::runPosted(), run(4);
        CHECK(meIs(kMan) && has(mHead) && has(mTee) && bodyshape::bodyText() == "size=104;hip_width=10", "him again, with his clothes and sliders");
        faces::testWhole(kWoman), jobs::runPosted(), run(4);
        CHECK(meIs(kWoman) && has(aHead) && has(cutoffs) && !has(mHead) && bodyshape::bodyText() == "size=100", "from him to a woman, straight there; his sliders don't come along");
        CHECK(sorted(kept[0x1234]) == sorted(hers), "Lucia still untouched");
        library::undoLast(), jobs::runPosted(), run(4);
        CHECK(meIs(kMan) && has(mHead) && bodyshape::bodyText() == "size=104;hip_width=10", "Undo: him again");
        library::undoLast(), jobs::runPosted(), run(4);
        CHECK(herself(), "and once more: Lucia");

        // ---- saving one, and being them from the save
        faces::testWhole(kMan2), jobs::runPosted(), run(4);
        wardrobe::wearHairColour(shades, "Shades"), jobs::runPosted(), run(4);
        bodyshape::setBodyText("size=100;belly_fat=30"), run(3);
        const auto before = files("both");
        const size_t mpWas = files("mp/characters").size();
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        ui::refresh(), frames(3);
        CHECK(rowOf("Back to Lucia") >= 0 && rowOf("Back to Lucia") <= 1, "Home starts with the way back");
        capture("7a-ped-home-old");
        press("SP Characters", "Save My Character"), jobs::runPosted(), run(3);
        std::string mine;
        for (const std::string& f : files("both")) if (std::find(before.begin(), before.end(), f) == before.end()) mine = f;
        const std::string saved = file(both + mine);
        CHECK(!mine.empty() && files("mp/characters").size() == mpWas && saved.find("\"ped\"") != std::string::npos && saved.find("\"body_of\"") != std::string::npos, "saved with the others, as him and as a look Jason can have (%s)", mine.c_str());
        const size_t at = saved.find("\"name\": \"");
        const std::string title = at == std::string::npos ? "" : saved.substr(at + 9, saved.find('"', at + 9) - at - 9);
        faces::backToLead(), jobs::runPosted(), run(4);
        CHECK(herself(), "Lucia again");
        load("SP Characters", title), run(4);
        CHECK(meIs(kMan2) && has(cHead) && has(cTee) && has(shades) && bodyshape::bodyText() == "size=100;belly_fat=30", "picked as Lucia: him, with everything that was on (\"%s\")", title.c_str());
        CHECK(faces::pedName() == title, "called what the save is called");
        CHECK(library::onYou().size() == 2 && (frames(200), library::onYou()[1].second == title), "On you says so (%s)", library::onYou()[1].second.c_str());
        load("SP Outfits", "Load Outfit"), run(4);
        CHECK(meIs(kMan2) && has(cutoffs) && has(cHead) && sorted(kept[0x1234]) == sorted(hers), "a saved outfit goes on him");
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        goTo("SP Characters"), key(VK_RETURN), frames(3), goTo("Convert All to MP"), key(VK_RETURN), jobs::runPosted(), frames(3);
        const std::string mpCopy = file(g_root + "mods/OutfitBodyManager/library/mp/characters/" + mine);
        CHECK(mpCopy.find("\"mp\": true") != std::string::npos && mpCopy.find("\"ped\":") == std::string::npos && mpCopy.find("\"parts\"") != std::string::npos, "converted for ZexM: all of him, the way ZexM's saves are");

        // ---- one of Lucia's own while you're somebody else
        load("SP Characters", "Default Lucia"), run(6);
        CHECK(game::lead() == 0 && has(lHead) && !has(cHead), "her own body picked while you're him: back to her, and it goes on her");
        dressLucia(hers), bodyshape::setBodyText("size=100;hip_width=20", "lucia"), run(4);

        // ---- a mission
        faces::testWhole(kMan), jobs::runPosted(), run(4);
        CHECK(meIs(kMan), "him");
        g_logged.clear(), weatherfix::simMission = 1, run(6);
        CHECK(herself() && logged("a mission or activity started") == 1 && logged("A mission needs Lucia") == 1, "a mission starts: you're Lucia again by yourself, said once");
        faces::bePedAgain(), jobs::runPosted(), run(2);
        CHECK(herself() && logged("You're on a mission") == 1, "not him again before it's over");
        g_logged.clear();
        faces::testWhole(kMan), jobs::runPosted(), run(2);
        CHECK(herself() && logged("that one needs") == 1, "a man on a mission, as Lucia: says why not");
        faces::testWhole(kWoman), jobs::runPosted(), run(4);
        CHECK(game::lead() == 0 && has(aHead), "a woman: only how Lucia looks changes, the story safe way");
        weatherfix::simMission = 0;
        faces::forgetSwaps(0), wearlook::testReset(), dressLucia(hers), settle(300), bodyshape::setBodyText("size=100;hip_width=20", "lucia"), run(2);
        faces::bePedAgain(), jobs::runPosted(), run(4);
        CHECK(meIs(kMan), "over: him again");

        // ---- he dies
        g_logged.clear(), g_deadPed = g_playerNow, run(6), g_deadPed = 0, run(3);
        CHECK(herself() && logged("Your ped died") == 1, "he dies: you're Lucia, as she was");
        faces::bePedAgain(), jobs::runPosted(), run(4);
        CHECK(meIs(kMan) && has(mHead), "and he can be had again");

        // ---- the game loads a save
        const uint64_t his = g_playerNow;
        g_fadedOut = true, run(1);
        g_onSwitch(his, 0x1234), g_playerNow = 0x1234, g_peds.erase(his), run(2);
        g_fadedOut = false, run(8);
        CHECK(herself() && bodyshape::bodyText("lucia") == shapeWas, "a game load while you're him: Lucia, with nothing of his on her");
        CHECK(faces::lastPedName().size() && library::undoSteps() == herSteps, "he's still the last one, and no step of his is in her Undo");

#include "switcher_tests.inc"
        // ---- the new menu
        omui::useNewMenu(true), frames(2);
        auto pickRow = [](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(3); return r >= 0; };
        auto home = [&] { while (ui::currentMenu() >= 0 && page().image != "home_new") key(VK_BACK); frames(3); };
        home();
        CHECK(rowOf("Back to Lucia") < 0, "as Lucia the new Home has no way back on it");
        pickRow("Swap");
        CHECK(rowOf("Show Everyone") < 0 && rowOf("Men in the Street") > 0 && rowOf("Women in the Street") > 0, "Swap lists men and women");
        capture("7b-ped-swap-new");
        pickRow("Men in the Street"), key(VK_RETURN), frames(3);
        CHECK(rowOf("Everything") >= 0 && rowOf("Outfit") > 0 && rowOf("Face") < 0, "a man, as Lucia: Everything or his outfit");
        capture("7c-ped-person-new");
        home();
        faces::testWhole(kMan2), jobs::runPosted(), run(4), ui::refresh(), frames(3);
        CHECK(rowOf("Back to Lucia") == 0, "as him the new Home starts with the way back");
        capture("7d-ped-home-new");
        for (const char* tile : {"My Looks", "Swap", "Clothes", "Hair & Makeup", "Body & Face", "Director", "Undo & Fix", "Settings"}) {
            home(), pickRow(tile), frames(4);
            CHECK(page().image != "home_new" && !page().items.empty() && rowOf("Play as Jason or Lucia") < 0 && rowOf("Not Available") < 0, "%s works as him (%zu rows, first: %s)", tile, page().items.size(), page().items[0].label.c_str());
            if (!strcmp(tile, "Clothes")) capture("7e-ped-clothes-new");
            if (!strcmp(tile, "Body & Face")) capture("7f-ped-body-new");
        }
        ui::push(faces::swapMinePage()), frames(3);
        CHECK(rowOf("Back to Lucia") >= 0 && rowOf("Really Become Them") > 0, "On You: who you are, the way back, and the story safe switch");
        capture("7g-ped-onyou-new");
        home(), pickRow("Back to Lucia"), jobs::runPosted(), run(4);
        CHECK(herself(), "one press on Home: Lucia");
        CHECK(!g_onOthers, "in all of it nothing went on anybody you weren't (%d)", g_onOthers);
        omui::useNewMenu(false), frames(2);

        *faces::realOn() = false;
        weatherfix::simMission = -1;
        remove((both + mine).c_str());
        for (const std::string& f : files("mp/characters")) remove((g_root + "mods/OutfitBodyManager/library/mp/characters/" + f).c_str());
        remove(last.c_str());
        g_onSwitch = nullptr, g_men.clear(), g_wearer = 0, metaped::simLookOf = lookWas, looks::simDress = dressWas;
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes}), settle(300);
    }
