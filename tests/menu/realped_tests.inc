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
        // beta 10 (Nate, 28 Dec: "tattoos on my outfit are gone again"; his log, 20:26:12: "Hanna - Tattoos" on a ped of their own, "0 of 6
        // pieces didn't go on", and nothing said of the tattoos): what an outfit has besides clothes and hair goes on a ped of yours too
        {
            const std::string outs = g_root + "mods/OutfitBodyManager/library/outfits/";
            auto self = [&](uint32_t it) { return util::fmt(",self:%08X:%08X:44E21C90%08X:FF0F0411:1", it, g_fakeCat[it], it); };
            outfitFile("rp-tat.json", "Ped Tattoos", "only:clothes,self:worn,under:worn," + tokens({tank, hat, cutoffs}) + self(cTat) + self(aLips) + ",hairset:00000000:00000000");
            outfitFile("rp-bare.json", "Ped Bare Skin", "only:clothes,self:worn,under:worn," + tokens({tank, cutoffs}) + ",hairset:00000000:00000000");
            outfitFile("rp-old.json", "Ped Old Save", "only:clothes," + tokens({tank, hat}));
            g_logged.clear();
            load("SP Outfits", "Ped Tattoos"), run(6);
            CHECK(meIs(kMan2) && has(tank) && has(cTat) && has(aLips) && has(cHead) && has(cHair), "an outfit's tattoo and makeup go on him with its clothes, his face and hair stay");
            CHECK(logged("tattoos, makeup, facial hair") >= 1, "and the log says so");
            load("SP Outfits", "Ped Old Save"), run(6);
            CHECK(has(cTat) && has(aLips), "an older outfit that says nothing about them leaves them on");
            const auto had = files("outfits");
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            press("SP Outfits", "Save My Outfit"), jobs::runPosted(), run(3);
            std::string fresh;
            for (const std::string& f : files("outfits")) if (std::find(had.begin(), had.end(), f) == had.end()) fresh = f;
            const std::string kept1 = file(outs + fresh);
            CHECK(!fresh.empty() && kept1.find("self:87327A77") != std::string::npos && kept1.find("self:D100000B") != std::string::npos, "saved as him: the tattoo and the makeup are in it (%s)", fresh.c_str());
            load("SP Outfits", "Ped Bare Skin"), run(6);
            CHECK(has(cutoffs) && !has(cTat) && !has(aLips) && has(cHead) && has(cHair), "one saved with bare skin: bare skin, nothing else of him gone");
            library::undoLast(), jobs::runPosted(), run(4);
            CHECK(has(cTat) && has(aLips), "Undo: both back");
            load("SP Outfits", "Ped Bare Skin"), run(6);
            const size_t t0 = kept1.find("\"name\": \"") + 9;
            load("SP Outfits", kept1.substr(t0, kept1.find('"', t0) - t0)), run(6);
            CHECK(has(cTat) && has(aLips) && has(hat), "and the one he saved brings them back");
            faces::backToLead(), jobs::runPosted(), run(4);
            CHECK(herself(), "none of it on Lucia");
            faces::bePedAgain(), jobs::runPosted(), run(4);
            CHECK(meIs(kMan2) && has(cTat) && has(aLips), "him again: still on");
            load("SP Outfits", "Ped Bare Skin"), run(6);
            g_fakeNever = {cTat}, g_logged.clear();
            load("SP Outfits", "Ped Tattoos"), run(6);
            CHECK(!has(cTat) && has(aLips) && logged("of its") >= 1, "a tattoo the game refuses: told, never left out without a word");
            g_fakeNever.clear();
            load("SP Outfits", "Load Outfit"), run(6);
            // Put Clothes Back is about clothes (his log, 20:17:21: the hair he had picked was gone again)
            const uint32_t hair2 = 0xD5000015u;
            g_fakeCat[hair2] = kHair;
            wardrobe::wearHairColour(hair2, "Other Hair"), jobs::runPosted(), run(4);
            CHECK(has(hair2) && !has(cHair), "another hairstyle on him");
            ui::push(wardrobe::menuId()), frames(3);
            { const int r = rowOf("Put Clothes Back"); CHECK(r >= 0, "Put Clothes Back is there"); ui::select(r), key(VK_RETURN), jobs::runPosted(), run(4); }
            CHECK(has(hair2) && !has(cHair) && has(aLips) && has(cTee) && !has(cutoffs), "Put Clothes Back: his first clothes, the hair and makeup he has now");
            load("SP Outfits", "Load Outfit"), run(6);
            for (const std::string& f : {std::string("rp-tat.json"), std::string("rp-bare.json"), std::string("rp-old.json"), fresh}) remove((outs + f).c_str());
        }
        // beta 10 and 11 (Nate, 28 Dec: "hair color is still being weird for this same one ... it showed when i did a different style then put
        // this style after i changed the color and when i did remove all it also changed then"; his log): a colour is worn at once, and the
        // game only draws it when it builds the person as a whole. The game here does the same
        {
            const uint32_t pink = 0x88F3B695u, green = 0xCAB3FBD3u, blonde = 0x20C79673u, own = 0x3A2A20u, pinkSet = 0x8A2A50u, greenSet = 0x325142u, blondeSet = 0xC0A070u;
            const std::vector<uint32_t> shops = wardrobe::testShopHair();
            const uint32_t shop = shops[0], shop2 = shops[1], pigtails = 0xA226AE63u, stubborn = cHair;  // (his own hair here: one that keeps its colour, a build and all)
            CHECK(shop && shop2 && !wardrobe::isCatalog(cHair) && !wardrobe::isCatalog(pigtails), "two of the shops' hairstyles, Andy's pigtails, and his own");
            for (uint32_t h : {shop, shop2, pigtails}) g_fakeCat[h] = kHair;
            for (uint32_t c : {pink, green, blonde}) g_fakeCat[c] = kHairColour;
            haircolour::testSets({own, pinkSet, greenSet, blondeSet, 0x101010u});
            uint32_t shown = own;
            int builds = 0;
            bool refuse = false;
            const auto simWas = metaped::simRebuild;
            metaped::simRebuild = [&](const Ped&) {
                if (refuse) return false;
                ++builds, shown = has(stubborn) ? own : has(pink) ? pinkSet : has(green) ? greenSet : has(blonde) ? blondeSet : own;
                return true;
            };
            uint32_t styleWas = 0;
            haircolour::simGameSets = [&](std::vector<uint32_t>* out) {
                uint32_t style = 0;
                for (uint32_t i : now()) if (g_fakeCat[i] == kHair) style = i;
                if (style != styleWas && !builds) shown = own;  // another hairstyle comes in its own colour until it's built
                return styleWas = style, *out = {shown}, true;
            };
            hairfollow::testReset(true);
            auto look = [&](double secs) { for (const double until = g_simTime + secs; g_simTime < until;) frame(), hairfollow::tick(g_simTime), jobs::runPosted(); };
            auto put = [&](uint32_t it, const char* n) { builds = 0, wardrobe::wearHairColour(it, n), jobs::runPosted(), look(4); };
            auto drawn = [&] { const uint32_t f = haircolour::following(game::me()); return f ? f : shown; };
            auto written = [&] { return haircolour::following(game::me()) != 0; };
            uint32_t luciaHair = 0, luciaFacial = 0;
            haircolour::chosen(0, &luciaHair, &luciaFacial);
            look(3);
            put(pigtails, "Pigtails");
            for (const auto& c : {std::make_pair(pink, pinkSet), std::make_pair(green, greenSet), std::make_pair(blonde, blondeSet), std::make_pair(green, greenSet)}) {
                const std::vector<uint32_t> was = now();
                put(c.first, "Color");
                CHECK(has(c.first) && has(pigtails) && drawn() == c.second && !written() && builds == 1 && now().size() >= was.size(),
                      "%08X on the pigtails: drawn by the game itself, by one build (%08X, %d builds)", c.first, drawn(), builds);
            }
            CHECK(!hairfollow::testKeeps(pigtails) && hairfollow::testSetOf(blonde) == blondeSet && hairfollow::testSetOf(green) == greenSet, "which set goes with a colour is learned from that");
            for (uint32_t h : {shop, shop2, pigtails, shop}) {
                put(h, "Hair");
                CHECK(has(h) && has(green) && drawn() == greenSet && !written() && builds <= 1, "another hairstyle: in the colour that's on (%d builds)", builds);
                put(pink, "Bright Pink");
                CHECK(drawn() == pinkSet && builds == 1, "and the next colour on it");
                put(green, "Green");
            }
            {   // three picked in a row: only the last is built, nothing lost
                const size_t pieces = now().size();
                builds = 0;
                for (uint32_t c : {pink, blonde, pink}) wardrobe::wearHairColour(c, "Color");
                jobs::runPosted(), look(4);
                CHECK(has(pink) && !has(blonde) && !has(green) && drawn() == pinkSet && builds == 1 && now().size() == pieces, "three colors picked quickly: the last one, one build (%d), nothing lost", builds);
            }
            {   // put on some other way of ours, with no build after it: seen to once things are still
                builds = 0;
                jobs::post("Test", [&] { wardrobe::wearColours(game::me(), [&] { metaped::Worn x; x.item = blonde, x.cat = kHairColour, x.keyAt = 0; metaped::pieceKey(game::me(), blonde, &x.key, nullptr); return std::vector<metaped::Worn>{x}; }(), "test"); });
                jobs::runPosted();
                CHECK(has(blonde) && drawn() == pinkSet && builds == 0, "worn and not drawn yet");
                look(5);
                CHECK(drawn() == blondeSet && builds == 1 && !written(), "a moment later it is, by one build (%d)", builds);
                look(10);
                CHECK(builds == 1, "and no more builds than that (%d)", builds);
            }
            {   // another mod's doing: left to it
                builds = 0;
                for (size_t i = simDefs.size(); i-- > 0;) if (uint32_t(simDefs[i]) == blonde) simDefs[i] = pink;
                look(5);
                CHECK(has(pink) && builds == 0, "a colour another mod puts on isn't built by ours");
            }
            put(green, "Green");
            put(stubborn, "His Own Hair");
            CHECK(has(stubborn) && !has(shop) && has(green), "hair that keeps its own color, whatever is built");
            put(pink, "Bright Pink");
            CHECK(has(pink) && shown == own && drawn() == pinkSet && builds == 1 && hairfollow::testKeeps(stubborn), "the color is drawn on it, in the set the game has for it on other hair (%08X, %d builds)", drawn(), builds);
            put(shop2, "Shop Hair 2");
            CHECK(has(shop2) && !written() && drawn() == pinkSet, "a shop's hairstyle after it: goes on, and nothing is written on it");
            put(stubborn, "His Own Hair");
            CHECK(drawn() == pinkSet && written(), "and back: his hair in the color he has on");
            look(1), hairfollow::testReset(false), look(4);
            CHECK(drawn() == pinkSet && written(), "known from then on, also after a restart");
            {   // beta 10's wrong marks are gone
                look(2);
                const std::string f = file(g_root + "mods/OutfitBodyManager/hair_follow.ini");
                if (FILE* o = fopen((g_root + "mods/OutfitBodyManager/hair_follow.ini").c_str(), "wb")) fputs((f + "\nkeeps_A226AE63 = 1\nset_CAB3FBD3 = 00101010\n").c_str(), o), fclose(o);
                hairfollow::testReset(false), look(4);
                CHECK(!f.empty() && !hairfollow::testKeeps(pigtails) && hairfollow::testSetOf(green) == greenSet, "what beta 10 had written down about the pigtails isn't believed any more");
            }
            {   // a beard or its colour picked for him: built in the same way. A hat isn't: nothing changes for the rest
                std::vector<std::vector<std::string>> people;
                wardrobe::testPeople(&people);
                uint32_t beard = 0;
                for (const auto& r : people) if (!beard && r[0] == "Facial Hair") beard = uint32_t(strtoul(r[3].c_str(), nullptr, 16));
                g_fakeCat[beard] = 0x44D2709Fu;
                const uint32_t col = drawn();
                put(beard, "Beard");
                CHECK(beard && has(beard) && builds == 1 && drawn() == col, "a beard: built, the hair's color stays (%08X on %d, %d builds, %08X, was %08X)", beard, int(has(beard)), builds, drawn(), col);
                metaped::removeItem(game::me(), beard, nullptr);
                builds = 0, wardrobe::testWear(game::me(), hat), look(3);
                CHECK(builds == 0, "a hat builds nothing new (%d)", builds);
            }
            {   // the game won't build: nothing is guessed, nothing is said over and over
                put(pigtails, "Pigtails"), put(green, "Green");
                refuse = true;
                hairfollow::testReset(true), look(3);
                put(blonde, "Blonde"), look(5);
                CHECK(has(blonde) && !written() && !hairfollow::testKeeps(pigtails), "a build the game refuses: no color made up, no mark on the hairstyle");
                refuse = false;
                put(green, "Green");
                CHECK(drawn() == greenSet, "and the next pick is right again");
            }
            {   // saved with an outfit, put on later, undone
                put(pink, "Bright Pink");
                const auto had = files("outfits");
                while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
                press("SP Outfits", "Save My Outfit"), jobs::runPosted(), run(3);
                std::string fresh, name;
                for (const std::string& f : files("outfits")) if (std::find(had.begin(), had.end(), f) == had.end()) fresh = f;
                const std::string kept1 = file(g_root + "mods/OutfitBodyManager/library/outfits/" + fresh);
                if (const size_t t0 = kept1.find("\"name\": \""); t0 != std::string::npos) name = kept1.substr(t0 + 9, kept1.find('"', t0 + 9) - t0 - 9);
                CHECK(kept1.find("A226AE63") != std::string::npos && kept1.find("88F3B695") != std::string::npos, "an outfit saved with the pigtails and pink");
                put(shop, "Shop Hair"), put(green, "Green");
                builds = 0, load("SP Outfits", name), look(4);
                CHECK(has(pink) && has(pigtails) && drawn() == pinkSet && !written() && builds == 1, "an outfit with its own hair and color: drawn as saved, one build (%d)", builds);
                builds = 0, library::undoLast(), jobs::runPosted(), look(4);
                CHECK(has(green) && has(shop) && drawn() == greenSet && builds == 1, "Undo: the hair and the color from before, drawn (%d)", builds);
                builds = 0, load("SP Outfits", name), look(4), builds = 0, load("SP Outfits", name), look(4);
                CHECK(drawn() == pinkSet && builds == 0, "the same one again: nothing to build (%d)", builds);
                remove((g_root + "mods/OutfitBodyManager/library/outfits/" + fresh).c_str());
            }
            {   // whatever hair is on, the next one takes its place: the shops' and the ones the game's people wear, Andy's pigtails among them
                std::vector<std::vector<std::string>> people;
                std::vector<uint32_t> theirs = {0xA226AE63u};
                wardrobe::testPeople(&people);
                for (const auto& r : people) if (r[0] == "Hairstyles" && theirs.size() < 25) theirs.push_back(uint32_t(strtoul(r[3].c_str(), nullptr, 16)));
                int n = 0;
                std::string bad;
                for (size_t k = 0; k < theirs.size() * 2; ++k) {
                    const uint32_t h = k % 2 ? shops[(k * 7) % shops.size()] : theirs[k / 2];
                    if (g_fakeCat[h] = kHair, has(h)) continue;
                    wardrobe::wearHairColour(h, "Hair"), jobs::runPosted(), look(1);
                    int hairs = 0;
                    for (uint32_t i : now()) hairs += g_fakeCat[i] == kHair;
                    ++n;
                    if (hairs != 1 || !has(h)) bad += util::fmt(" %08X(%d)", h, hairs);
                }
                CHECK(n > 40 && bad.empty(), "%d switches between the shops' hair and the game's people's: always the one picked, never two (%s)", n, bad.c_str());
            }
            put(cHair, "His Own Hair");
            const uint32_t him = drawn();
            faces::backToLead(), jobs::runPosted(), run(4), look(3);
            uint32_t h2 = 0, f2 = 0;
            haircolour::chosen(0, &h2, &f2);
            CHECK(him && herself() && !written() && h2 == luciaHair && f2 == luciaFacial, "none of it is on Lucia");
            {   // Lucia: a colour that's worn and not drawn on her is built once too, and one that's drawn is left alone
                const std::vector<uint64_t> herDefs = simDefs;
                const std::vector<uint32_t> herLook = simLook;
                auto wear = [&](uint32_t c) {
                    jobs::post("Test", [&, c] { metaped::Worn x; x.item = c, x.cat = kHairColour, x.keyAt = 0; metaped::pieceKey(game::me(), c, &x.key, nullptr); wardrobe::wearColours(game::me(), {x}, "test"); });
                    jobs::runPosted(), look(5);
                };
                int hairs = 0;
                for (uint32_t i : now()) hairs += g_fakeCat[i] == kHair;
                if (!hairs) simDefs.push_back(shop), simLook.push_back(kHair);
                shown = pinkSet, look(3), wear(pink);
                builds = 0, wear(green);
                CHECK(game::lead() == 0 && has(green) && drawn() == greenSet && builds == 1 && !written(), "Lucia: a color worn and not drawn is built once (%08X, %d)", drawn(), builds);
                builds = 0, look(10);
                CHECK(builds == 0, "and that's all (%d)", builds);
                simDefs = herDefs, simLook = herLook, look(3);
            }
            haircolour::simGameSets = nullptr, haircolour::testSets({}), hairfollow::testReset(true), metaped::simRebuild = simWas;
            faces::bePedAgain(), jobs::runPosted(), run(4);
            { metaped::removeItem(game::me(), pink, nullptr); load("SP Outfits", "Load Outfit"), run(6); }
        }
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        goTo("SP Characters"), key(VK_RETURN), frames(3), goTo("Convert All to MP"), key(VK_RETURN), jobs::runPosted(), frames(3);
        const std::string mpCopy = file(g_root + "mods/OutfitBodyManager/library/mp/characters/" + mine);
        CHECK(mpCopy.find("\"mp\": true") != std::string::npos && mpCopy.find("\"ped\":") == std::string::npos && mpCopy.find("\"parts\"") != std::string::npos, "converted for ZexM: all of him, the way ZexM's saves are");

        // ---- one of Lucia's own while you're somebody else
        load("SP Characters", "Default Lucia"), run(6);
        CHECK(game::lead() == 0 && has(lHead) && !has(cHead), "her own body picked while you're him: back to her, and it goes on her");
        dressLucia(hers), bodyshape::setBodyText("size=100;hip_width=20", "lucia"), run(4);

        // ---- the body of a save, on her who has it already (beta 7; Hanna's log, 27 Dec 17:33:38: "why the hell are my boobs and butt
        // twice as big now"): the values are the ones in it, hers and Lucia's
        {
            const std::vector<std::string> keys = {"chest_fat", "breast_size", "breast_spacing", "butt_fat", "butt_size", "hip_width", "thigh_fat", "belly_fat", "neck_fat"};
            const std::vector<float> full = {0.5f, 0.3f, 0.4f, 0.6f, 0.2f, 0.2f, 0.4f, 0.2f, 0.2f};
            bodyshape::PedBody herBody;
            herBody.size = 0.971f;
            for (size_t i = 0; i < keys.size(); ++i) herBody.controls[bodyshape::testControls({keys[i]})[0]] = full[i];
            std::map<uint32_t, float> lucias;
            for (const auto& c : herBody.controls) lucias[c.first] = 0.02f;
            bodyshape::testOwnBody(1, lucias), bodyshape::testOwnSize(1, 0.942f);
            bodyshape::simBody = [&](const Ped& p, bodyshape::PedBody* out) { if (game::modelOf(p) != kWoman) return false; *out = herBody; return true; };
            auto slider = [](const std::string& text, const std::string& key) { const size_t i = (";" + text).find(";" + key + "="); return i == std::string::npos ? 0.f : strtof(text.c_str() + i + key.size() + 1, nullptr); };
            // how much of it is on the body: her own (0.02 as Lucia) and the slider
            auto shows = [&](const std::string& text, bool lead) { std::vector<float> v; for (size_t i = 0; i < keys.size(); ++i) v.push_back((lead ? 0.02f : full[i]) + slider(text, keys[i]) / 100.f); return v; };
            auto same = [](const std::vector<float>& a, const std::vector<float>& b, float by) { for (size_t i = 0; i < a.size(); ++i) if (std::fabs(a[i] - b[i]) > by) return false; return true; };
            auto text = [](const std::vector<float>& v) { std::string t; for (float x : v) { char b[16]; snprintf(b, sizeof b, " %.2f", x); t += b; } return t; };
            auto newest2 = [&](const std::vector<std::string>& was) { for (const std::string& f : files("both")) if (std::find(was.begin(), was.end(), f) == was.end()) return f; return std::string(); };
            auto titleOf = [](const std::string& t) { const size_t i = t.find("\"name\": \""); return i == std::string::npos ? std::string() : t.substr(i + 9, t.find('"', i + 9) - i - 9); };
            auto hex = [](uint64_t m) { char b[24]; snprintf(b, sizeof b, "0x%016llX", (unsigned long long)m); return std::string(b); };
            auto home2 = [&] { while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK); ui::refresh(), frames(3); };
            const std::string leadWas = bodyshape::bodyText("lucia");

            // as up to beta 4: Lucia looks like her, with one slider of your own on top
            *faces::realOn() = false;
            faces::testWhole(kWoman), jobs::runPosted(), run(4);
            CHECK(game::lead() == 0 && slider(bodyshape::bodyText("lucia"), "chest_fat") > 35, "story safe: her shape is on Lucia's sliders (%s)", bodyshape::bodyText("lucia").c_str());
            { std::string t = bodyshape::bodyText("lucia"); const float now = slider(t, "belly_fat"); char b[32]; snprintf(b, sizeof b, ";belly_fat=%g", now + 20); const size_t i = t.find(";belly_fat="); if (i != std::string::npos) t.erase(i, t.find(';', i + 1) == std::string::npos ? std::string::npos : t.find(';', i + 1) - i); bodyshape::setBodyText(t + b, "lucia"), run(3); }
            const std::vector<float> saved = shows(bodyshape::bodyText("lucia"), true);
            auto was = files("both");
            std::string leadTitle;
            home2(), saveNow(false, "", &leadTitle), run(3);
            const std::string leadFile = newest2(was), leadText = file(both + leadFile);
            CHECK(!leadFile.empty() && leadText.find("\"own_body\"") != std::string::npos, "saved the way Hanna's was (\"%s\")", leadTitle.c_str());
            faces::forgetSwaps(0), wearlook::testReset(), dressLucia(hers), settle(300), bodyshape::setBodyText(leadWas, "lucia"), run(2);
            *faces::realOn() = true;

            home2(), load("SP Characters", leadTitle), run(6);
            const std::string first = bodyshape::bodyText();
            CHECK(meIs(kWoman) && same(shows(first, false), saved, 0.025f), "that save on a ped of hers: the same body, not twice of it (%s; on her:%s, saved:%s)", first.c_str(), text(shows(first, false)).c_str(), text(saved).c_str());
            CHECK(std::fabs(slider(first, "size") - 100) < 0.1f, "and her own size");
            CHECK(bodyshape::bodyText("lucia") == leadWas, "Lucia's sliders are Lucia's");
            for (int k = 0; k < 3; ++k) home2(), load("SP Characters", leadTitle), run(6);
            CHECK(meIs(kWoman) && bodyshape::bodyText() == first, "put on again three times while you're her: the same (%s)", bodyshape::bodyText().c_str());
            home2(), load("SP Outfits", "Load Outfit"), run(6);
            CHECK(bodyshape::bodyText() == first, "an outfit changes nothing on her body");
            faces::backToLead(), jobs::runPosted(), run(4);
            CHECK(herself() && bodyshape::bodyText("lucia") == leadWas, "back to Lucia: her own body");
            for (int k = 0; k < 3; ++k) faces::bePedAgain(), jobs::runPosted(), run(4), faces::backToLead(), jobs::runPosted(), run(4);
            faces::bePedAgain(), jobs::runPosted(), run(4);
            CHECK(meIs(kWoman) && bodyshape::bodyText() == first, "to and fro with the switch: the same (%s)", bodyshape::bodyText().c_str());

            // the game started again: the third slot has her as she was left, clothes, body and hair
            wardrobe::wearHairColour(hat, "Cap"), jobs::runPosted(), run(8);
            const std::vector<uint32_t> herClothes = sorted(now());
            const std::string herName = faces::pedName();
            faces::backToLead(), jobs::runPosted(), run(4);
            faces::testRestart(), run(2);
            CHECK(faces::lastPedName() == herName, "after a restart the third slot still has her (%s)", faces::lastPedName().c_str());
            faces::bePedAgain(), jobs::runPosted(), run(4);
            CHECK(meIs(kWoman) && sorted(now()) == herClothes && has(hat) && bodyshape::bodyText() == first, "and she's as she was left: clothes, hair, body");
            library::undoLast(), jobs::runPosted(), run(4);
            faces::bePedAgain(), jobs::runPosted(), run(4);

            // saved as her, and put on both ways
            was = files("both");
            home2(), press("SP Characters", "Save My Character"), jobs::runPosted(), run(3);
            const std::string pedFile = newest2(was), pedText = file(both + pedFile), pedTitle = titleOf(pedText);
            CHECK(!pedFile.empty() && pedText.find("\"over\": \"ped\"") != std::string::npos, "saved as her (\"%s\")", pedTitle.c_str());
            faces::backToLead(), jobs::runPosted(), run(4);
            home2(), load("SP Characters", pedTitle), run(6);
            CHECK(meIs(kWoman) && bodyshape::bodyText() == first, "from that save: the same (%s)", bodyshape::bodyText().c_str());
            faces::testWhole(kMan), jobs::runPosted(), run(4);
            CHECK(meIs(kMan) && bodyshape::bodyText() == "size=100", "somebody else from there: none of it on him");
            library::undoLast(), jobs::runPosted(), run(4);
            CHECK(meIs(kWoman) && bodyshape::bodyText() == first, "Undo: her, the same (%s)", bodyshape::bodyText().c_str());
            faces::backToLead(), jobs::runPosted(), run(4);
            *faces::realOn() = false;
            home2(), load("SP Characters", pedTitle), run(6);
            CHECK(game::lead() == 0 && same(shows(bodyshape::bodyText("lucia"), true), saved, 0.16f) && std::fabs(slider(bodyshape::bodyText("lucia"), "size") - 103.1f) < 0.3f, "that save story safe: her shape on Lucia, once (%s)", bodyshape::bodyText("lucia").c_str());
            faces::forgetSwaps(0), wearlook::testReset(), dressLucia(hers), settle(300), bodyshape::setBodyText(leadWas, "lucia"), run(2);
            *faces::realOn() = true;

            // a save beta 5 made with her body on twice: put right as it goes on
            {
                json::Value whole;
                CHECK(json::parse(pedText, &whole), "read");
                json::Value lead;
                json::parse(leadText, &lead);
                json::Value shape = *whole.get("shape"), ped = *shape.get("ped"), sliders = json::Value::object();
                sliders.set("body", *lead.get("shape")->get("body")), sliders.set("size", json::Value::number(100));
                ped.set("sliders", sliders), shape.set("ped", ped), whole.set("shape", shape), whole.set("name", json::Value::string("Twice Of Her"));
                FILE* f = fopen((both + "twice.json").c_str(), "wb");
                const std::string t = json::write(whole, true);
                fwrite(t.data(), 1, t.size(), f), fclose(f);
                home2(), frames(60), load("SP Characters", "Twice Of Her"), run(6);
                CHECK(meIs(kWoman) && same(shows(bodyshape::bodyText(), false), saved, 0.025f), "a save from beta 5 with her body on it twice comes out right (%s)", bodyshape::bodyText().c_str());
                // and one with sliders really set on her stays as it was set
                json::Value own = json::Value::object();
                own.set("chest_fat", json::Value::number(30)), own.set("butt_fat", json::Value::number(-20));
                sliders.set("body", own), ped.set("sliders", sliders), shape.set("ped", ped), whole.set("shape", shape), whole.set("name", json::Value::string("Set On Her"));
                f = fopen((both + "set.json").c_str(), "wb");
                const std::string t2 = json::write(whole, true);
                fwrite(t2.data(), 1, t2.size(), f), fclose(f);
                home2(), frames(60), load("SP Characters", "Set On Her"), run(6);
                CHECK(bodyshape::bodyText() == "size=100;chest_fat=30;butt_fat=-20", "sliders set by hand in beta 5 stay (%s)", bodyshape::bodyText().c_str());
            }
            {   // all of a person saved by their pieces (Hanna 2: the game refused two of them on Lucia, 17:33:22): a ped of theirs too
                const auto part = [&](std::vector<uint32_t> items, bool face) {
                    std::string t;
                    for (uint32_t i : items) { char b[80]; snprintf(b, sizeof b, "%s%08X:%08X:44E21C90%08X:FF0F0001:1:1", t.empty() ? "" : ";", i, g_fakeCat[i], i); t += b; }
                    char b[600];
                    snprintf(b, sizeof b, "{\"model\":\"0x%016llX\",\"id\":\"\",\"name\":\"Her\",\"pieces\":\"%s\"%s}", (unsigned long long)kWoman, t.c_str(), face ? "" : ",\"shape\":\"size=0.971\"");
                    return std::string(b);
                };
                const auto shape = [&](const std::string& face) {
                    char b[1600];
                    snprintf(b, sizeof b, "{\"who\":\"lucia\",\"body\":{\"butt_fat\":60},\"size\":100,\"face_of\":\"%s\",\"body_of\":\"0x%016llX\",%s\"body_part\":%s,\"style\":[]}", face.empty() ? "" : hex(kWoman).c_str(), (unsigned long long)kWoman,
                             face.empty() ? "" : ("\"face_part\":" + face + ",").c_str(), part({aUp, aLow}, false).c_str());
                    return std::string(b);
                };
                faces::backToLead(), jobs::runPosted(), run(4);
                character("byparts.json", "By Her Pieces", tokens({tank, jeans}), shape(part({aHead, aEyes}, true)));
                character("bodyonly.json", "Only Her Body", tokens({tank, jeans}), shape(""));
                home2(), frames(60), load("SP Characters", "By Her Pieces"), run(6);
                CHECK(meIs(kWoman) && has(aHead) && has(aUp) && has(aLow) && has(tank) && bodyshape::bodyText() == "size=100", "a person saved by their pieces, face and body: a ped of theirs, in their own shape (%s)", bodyshape::bodyText().c_str());
                home2(), load("SP Characters", "Only Her Body"), run(6);
                CHECK(game::lead() == 0 && !session::story(), "only somebody's body: on Lucia, as ever");
                faces::forgetSwaps(0), wearlook::testReset(), dressLucia(hers), settle(300), bodyshape::setBodyText(leadWas, "lucia"), run(2);
                remove((both + "byparts.json").c_str()), remove((both + "bodyonly.json").c_str());
            }
            faces::backToLead(), jobs::runPosted(), run(4);
            for (const std::string& f : {std::string("twice.json"), std::string("set.json"), pedFile, leadFile}) remove((both + f).c_str());
            home2(), frames(60);
            CHECK(herself() && bodyshape::bodyText("lucia") == leadWas, "and after all of it Lucia's body is Lucia's (%s)", bodyshape::bodyText("lucia").c_str());

            // the minus side ("the - number does nothing"), on a body like hers: chest 0.5 more, 0 less; butt size 0.2, no less
            const auto idOf = [](const char* k) { return bodyshape::testControls({k})[0]; };
            const uint32_t chest = idOf("chest_fat"), butt = idOf("butt_size"), chestLess = 0x47164EB7u;
            bodyshape::testBody([&](bodyshape::BodyStand& b) {
                const auto is = [&](uint32_t id, float v) { return std::fabs(b.values[id] - v) < 1e-3f; };
                b.values = {{chest, 0.5f}, {chestLess, 0.f}, {butt, 0.2f}};
                b.slider("chest_fat", -30), b.frames(5);
                CHECK(is(chest, 0.2f) && is(chestLess, 0), "minus takes from what she has first (%.2f, %.2f)", b.values[chest], b.values[chestLess]);
                b.slider("chest_fat", -80), b.frames(5);
                CHECK(is(chest, 0) && is(chestLess, 0.3f), "then goes below it (%.2f, %.2f)", b.values[chest], b.values[chestLess]);
                b.slider("butt_size", -20), b.frames(5);
                CHECK(is(butt, 0), "a slider with no less: to none (%.2f)", b.values[butt]);
                b.slider("butt_size", 0), b.slider("chest_fat", 40), b.frames(5);
                CHECK(is(chest, 0.9f) && is(chestLess, 0) && is(butt, 0.2f), "plus and 0 as ever (%.2f, %.2f)", b.values[chest], b.values[chestLess]);
                bodyshape::newPed(true), b.slider("chest_fat", 40), b.frames(5);
                CHECK(is(chest, 0.9f), "the same save on the same ped: not on top of itself (%.2f)", b.values[chest]);
                bodyshape::newPed(true), b.frames(5);
                CHECK(is(chest, 0.5f) && is(chestLess, 0), "her own again (%.2f)", b.values[chest]);
            }, true);
            bodyshape::testBody([&](bodyshape::BodyStand& b) {
                b.values = {{chest, 0.5f}, {chestLess, 0.f}};
                b.slider("chest_fat", -30), b.frames(5);
                CHECK(std::fabs(b.values[chest] - 0.5f) < 1e-3f && std::fabs(b.values[chestLess] - 0.3f) < 1e-3f, "Jason's and Lucia's sliders mean what they meant");
            });
            bodyshape::simBody = nullptr, bodyshape::testOwnBody(1, {}), bodyshape::testOwnSize(1, 0);
            dressLucia(hers), bodyshape::setBodyText(leadWas, "lucia"), run(4);
        }

        // ---- the story's icons on the map ("you can remove the mission icons for the ped too")
        {
            const uint32_t kMission = util::joaat("blip_style_mission"), kStore = util::joaat("blip_style_store"), kTimed = 0x50A12A3A;
            mapicons::testReset(false), g_iconCalls = 0;
            g_icons = {{0x101, kMission, false}, {0x202, kStore, false}, {0x301, kTimed, false}, {0x405, kMission, true}, {0x501, util::joaat("blip_style_waypoint"), false}};
            mapicons::simRead = [&](std::vector<mapicons::Icon>* out) { *out = g_icons; return true; };
            auto icons = [&](double secs, bool away) { for (const double until = g_simTime + secs; g_simTime < until;) frame(), mapicons::tick(g_simTime, away); };
            auto shown = [&](int id) { for (const auto& x : g_icons) if (x.id == id) return !x.hidden; return false; };
            icons(3, false);
            CHECK(g_iconCalls == 0, "as Jason or Lucia no icon is touched");
            icons(3, true);
            CHECK(logged("one was hidden and came back") == 1, "one is tried first");
            CHECK(!shown(0x101) && !shown(0x301) && mapicons::hiddenNow() == 2, "as a ped: the missions are off the map");
            CHECK(shown(0x202) && shown(0x501), "shops and your waypoint stay");
            g_icons.push_back({0x601, kMission, false}), icons(2, true);
            CHECK(!shown(0x601), "one the story puts up meanwhile goes too");
            const int calls = g_iconCalls;
            icons(5, true);
            CHECK(g_iconCalls == calls, "and they're asked once each, not over and over");
            frame(), mapicons::tick(g_simTime, false);
            CHECK(shown(0x101) && shown(0x301) && shown(0x601), "Jason or Lucia again: they're back at once");
            icons(2, false);
            CHECK(!shown(0x405) && mapicons::hiddenNow() == 0, "one the story hid itself stays hidden");
            icons(3, true), mapicons::testReset(true);
            icons(1, false);
            CHECK(shown(0x101) && shown(0x301) && shown(0x601) && mapicons::hiddenNow() == 0, "the mod loaded again in between: back all the same");
            icons(3, true);
            g_icons = {{0x102, kMission, false}, {0x203, kStore, false}};
            icons(1, false);
            CHECK(shown(0x102) && mapicons::hiddenNow() == 0, "a game load makes them all anew: nothing left to bring back");
            // an icon that won't come back when it's tried: none is hidden after it
            g_icons = {{0x101, kMission, false}, {0x301, kTimed, false}}, mapicons::testReset(false), g_logged.clear(), g_iconStuck = true;
            icons(12, true);
            CHECK(logged("didn't come back when it was tried") == 1 && shown(0x301), "one that doesn't come back: no other is touched");
            g_iconStuck = false, icons(2, true);
            CHECK(shown(0x101), "and that one is asked back till it is");
            // the whole way: the ped, a mission that takes Lucia back, its drop-off, and over
            g_icons = {{0x101, kMission, false}, {0x202, kStore, false}}, mapicons::testReset(false);
            auto real = [&](double secs) { for (const double until = g_simTime + secs; g_simTime < until;) run(0.2), mapicons::frame(g_simTime, true); };
            auto allShown = [&] { for (const auto& x : g_icons) if (x.hidden) return false; return true; };
            weatherfix::simMission = 0, real(4);
            CHECK(allShown(), "as Lucia: every icon shows");
            faces::testWhole(kMan), jobs::runPosted(), real(6);
            CHECK(meIs(kMan) && !shown(0x101) && shown(0x202), "as him: the mission is off the map");
            weatherfix::simMission = 1, mapicons::frame(g_simTime, true);
            CHECK(meIs(kMan) && allShown(), "a mission starts: they're back in that very frame, before she is");
            g_icons.push_back({0x701, util::joaat("blip_style_objective"), false}), g_icons.push_back({0x801, kMission, false}), real(8);
            CHECK(herself() && allShown() && mapicons::hiddenNow() == 0, "on the mission as Lucia: the drop-off and all the others show");
            weatherfix::simMission = -1, faces::bePedAgain(), jobs::runPosted(), real(4);
            CHECK(meIs(kMan) && allShown(), "not known if a mission runs: none is hidden");
            weatherfix::simMission = 0, real(4);
            CHECK(!shown(0x101) && shown(0x701), "over, as him: missions go, an objective never does");
            g_deadPed = g_playerNow, real(6), g_deadPed = 0, real(2);
            CHECK(herself() && allShown(), "he dies: Lucia, and every icon shows");
            mapicons::simRead = nullptr, g_icons.clear(), mapicons::testReset(false);
        }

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
        CHECK(rowOf("Back to Lucia") < 0 && rowOf("My Looks") == 0, "as him the new Home has no way back on it either: it's on Characters");
        capture("7d-ped-home-new");
        for (const char* tile : {"My Looks", "Swap", "Clothes", "Hair & Makeup", "Body & Face", "Director", "Undo & Fix", "Settings"}) {
            home(), pickRow(tile), frames(4);
            CHECK(page().image != "home_new" && !page().items.empty() && rowOf("Play as Jason or Lucia") < 0 && rowOf("Not Available") < 0, "%s works as him (%zu rows, first: %s)", tile, page().items.size(), page().items[0].label.c_str());
            if (!strcmp(tile, "Clothes")) capture("7e-ped-clothes-new");
            if (!strcmp(tile, "Body & Face")) capture("7f-ped-body-new");
            if (!strcmp(tile, "Hair & Makeup")){
                capture("7j-ped-hair-new");
                CHECK(rowOf("Hairstyles") >= 0 && rowOf("Hair Color") == rowOf("Hairstyles") + 1, "as him Hair Color is right under Hairstyles (%d, %d)", rowOf("Hairstyles"), rowOf("Hair Color"));
            }
        }
        ui::push(faces::swapMinePage()), frames(3);
        CHECK(rowOf("Back to Lucia") >= 0 && rowOf("Really Become Them") > 0, "On You: who you are, the way back, and the story safe switch");
        capture("7g-ped-onyou-new");
        ui::push(library::bothPage()), frames(3);
        CHECK(rowOf("Back to Lucia") == 0 && rowOf("Save My Character") == 1, "Characters starts with the way back (%d)", rowOf("Back to Lucia"));
        capture("7k-ped-characters-new");
        pickRow("Back to Lucia"), jobs::runPosted(), run(4);
        CHECK(herself(), "one press there: Lucia");
        ui::refresh(), frames(3);
        CHECK(rowOf("Back to Lucia") < 0 && rowOf("Save My Character") >= 0, "as Lucia it isn't there");
        // beta 10 (Nate, 28 Dec: "i want walking styles ... move it to the characters tab and under bodies"): somebody else's walk on the one
        // you play, Jason, Lucia and each ped apart, and your own whenever the game needs it
        {
            uint64_t boobie = 0, cop = 0, copMan = 0;
            for (const models::Model& m : models::list(models::PEDS)) {
                if (m.name == "cs_boobie_ike") boobie = m.key;
                if (m.name == "s_f_x_pg_policeambient_00") cop = m.key;
                if (m.name == "s_m_x_pg_policeambient_00") copMan = m.key;
            }
            const uint32_t hersOwn = 0x11110000u;
            walkstyle::testReset(true);
            walkstyle::simSet = [&](uint64_t model, uint32_t* pace) { *pace = 0x77; return model == boobie ? 0xB00B1Eu : model == cop ? 0xC0Fu : model == copMan ? 0xC0Au : model % 50 == 3 ? uint32_t(model | 1) : 0x5A5Au; };
            walkstyle::simWant = walkstyle::simUse = hersOwn;
            auto walk = [&](double secs, bool takes = true) {
                for (const double until = g_simTime + secs; g_simTime < until;) {
                    frame(), walkstyle::tick(g_simTime), jobs::runPosted();
                    if (walkstyle::simAgain) walkstyle::simWant = hersOwn, walkstyle::simAgain = false;  // the game picks hers again
                    if (takes) walkstyle::simUse = walkstyle::simWant;
                }
            };
            walk(3);
            CHECK(walkstyle::simWant == hersOwn && !walkstyle::on(), "nothing picked: nothing is written");
            ui::push(library::bothPage()), frames(3);
            CHECK(rowOf("Walking Styles") == rowOf("Bodies") + 1 && rowOf("Bodies") > 0, "Walking Styles is right under Bodies (%d, %d)", rowOf("Bodies"), rowOf("Walking Styles"));
            capture("7l-lucia-characters-new");
            pickRow("Walking Styles");
            CHECK(rowOf("Your Own Walk") == 0 && rowOf("Boobie Ike") > 0 && rowOf("Cop") > rowOf("Boobie Ike") && rowOf("More Walks") > rowOf("Cop"), "your own first, then the people, the kinds, and everybody else's on one page");
            capture("7m-walks-new");
            pickRow("Boobie Ike"), walk(2);
            CHECK(walkstyle::simWant == 0xB00B1Eu && walkstyle::on() && page().items[size_t(rowOf("Boobie Ike"))].worn(), "picked: his walk is on her, and the row says so");
            walkstyle::simBusy = true, walk(1);
            CHECK(walkstyle::simWant == hersOwn && !walkstyle::on(), "a weapon out: her own at once");
            walkstyle::simBusy = false, walk(3);
            CHECK(walkstyle::simWant == 0xB00B1Eu, "put away: his again");
            weatherfix::simMission = 1, walk(1);
            CHECK(walkstyle::simWant == hersOwn, "a mission: her own");
            weatherfix::simMission = 0, walk(3);
            CHECK(walkstyle::simWant == 0xB00B1Eu, "over: his");
            pickRow("Cop"), walk(3);
            CHECK(walkstyle::simWant == 0xC0Fu, "another one: a policewoman's, since she's a woman");
            pickRow("More Walks");
            CHECK(page().items.size() > 5 && rowOf("Boobie Ike") < 0, "%zu others, each walk once", page().items.size());
            capture("7n-walks-more-new");
            key(VK_BACK), frames(3);
            faces::testWhole(kMan), jobs::runPosted(), run(4);
            const uint32_t his = 0x22220000u;
            walkstyle::simWant = walkstyle::simUse = his, walk(3);
            CHECK(walkstyle::simWant == his && !walkstyle::picked(nullptr), "a ped of your own walks his own way: hers is hers");
            ui::refresh(), frames(3), pickRow("Cop"), walk(3);
            CHECK(walkstyle::simWant == 0xC0Au, "the same row on him: a policeman's");
            faces::backToLead(), jobs::runPosted(), run(4);
            walkstyle::simWant = walkstyle::simUse = hersOwn, walk(3);
            std::string whoseWalk;
            CHECK(walkstyle::simWant == 0xC0Fu && walkstyle::picked(&whoseWalk) == cop && whoseWalk == "Cop", "back to Lucia: the one she had");
            walkstyle::testReset(false), walkstyle::simWant = walkstyle::simUse = hersOwn, walk(3);
            CHECK(walkstyle::simWant == 0xC0Fu, "and after a restart");
            for (int k = 0; k < 8; ++k) walkstyle::simWant = hersOwn, walk(4);
            CHECK(walkstyle::simWant == hersOwn, "a game that keeps putting hers back is let be");
            pickRow("Your Own Walk"), walk(3);
            CHECK(walkstyle::simWant == hersOwn && !walkstyle::picked(nullptr), "Your Own Walk: hers, for good");
            g_logged.clear(), pickRow("Boobie Ike"), walk(6, false);
            CHECK(walkstyle::simWant == hersOwn && logged("didn't take that walk") == 1, "one the game doesn't change over to: taken back, and said once");
            walkstyle::pick(0, ""), walkstyle::simSet = nullptr, walkstyle::testReset(true);
            ui::refresh(), frames(3);
            CHECK(rowOf("Not in This Game Version") >= 0 && rowOf("Cop") < 0, "another version of the game: says so, no rows that do nothing");
            home();
        }
        CHECK(!g_onOthers, "in all of it nothing went on anybody you weren't (%d)", g_onOthers);
        omui::useNewMenu(false), frames(2);

#define OBM_SAVES_OWN
#include "saves_tests.inc"
#undef OBM_SAVES_OWN
        *faces::realOn() = false;
        weatherfix::simMission = -1;
        remove((both + mine).c_str());
        for (const std::string& f : files("mp/characters")) remove((g_root + "mods/OutfitBodyManager/library/mp/characters/" + f).c_str());
        remove(last.c_str());
        g_onSwitch = nullptr, g_men.clear(), g_wearer = 0, metaped::simLookOf = lookWas, looks::simDress = dressWas;
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes}), settle(300);
    }
