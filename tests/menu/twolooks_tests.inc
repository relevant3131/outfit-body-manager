        // ---- 2.0.0 beta 23 (Nate, 29 Dec: "just the 2 protagonist is fine but how can we make it so i my changes to lucia and jason save and
        // my ped changes save and can easily switch between them"): two looks each. Part of realped_tests: Lucia is ped 0x1234, kWoman is
        // somebody's model, `both` the characters' folder, `state` the menu's own files
        {
            printf("== two looks each for Jason and Lucia (2.0.0 beta 23)\n");
            const std::string twoFile = state + "two_looks.json", lastFile = g_root + "mods/SolaceVI/last_ped.json";
            auto body = [&] { return bodyshape::bodyText("lucia"); };
            auto lucia = [&](const std::vector<uint32_t>& look, const std::string& shape) { return game::lead() == 0 && !session::story() && sorted(now()) == sorted(look) && body() == shape; };
            auto top = [&] { while (ui::isOpen() && ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK); ui::refresh(), frames(3); };
            auto slider = [](const std::string& text, const std::string& k) { const size_t i = (";" + text).find(";" + k + "="); return i == std::string::npos ? 0.f : strtof(text.c_str() + i + k.size() + 1, nullptr); };
            auto twoText = [&] { return file(twoFile); };
            auto put = [&](uint32_t it, const char* n) { faces::stopHairWatch(), wardrobe::wearHairColour(it, n), jobs::runPosted(), run(6); };
            auto flip = [&] { library::flipLook(), jobs::runPosted(), run(6); };
            auto missing = [&](const std::vector<uint32_t>& want) { std::string t; for (uint32_t i : want) if (!has(i)) t += util::fmt(" -%08X", i); for (uint32_t i : now()) if (!std::count(want.begin(), want.end(), i)) t += util::fmt(" +%08X", i); return t; };
            if (!ui::isOpen()) key(VK_F3);
            const auto respawnWas = g_onRespawn;  // built afresh by the game: her own face, body and story clothes
            g_onRespawn = [&, respawnWas] { respawnWas(), kept[0x1234] = now(); };
            faces::forgetSwaps(0), wearlook::testReset(), g_onRespawn(), dressLucia(hers), run(2);
            bodyshape::setBodyText("size=100;hip_width=20", "lucia");
            remove(lastFile.c_str()), library::testTwo(true);
            top(), run(4);
            const std::string own0 = "size=100;hip_width=20";
            CHECK(library::lookSlot(0) == 0 && twoText().find("\"own\"") != std::string::npos, "her own look is kept by itself");
            // beta 31 (Hanna, 30 Dec, on the switch on Home: "remove this"): the looks are in Characters, in the folder each belongs in
            auto inFolder = [&](const char* folder) { top(), goTo("SP Characters"), key(VK_RETURN), frames(4), goTo(folder), key(VK_RETURN), frames(4); };
            auto worn = [&](const char* row) { const int r = rowOf(row); return r >= 0 && page().items[size_t(r)].worn && page().items[size_t(r)].worn(); };
            CHECK(rowOf("My Lucia") < 0 && !drawn("Add a ped") && !drawn("Your own look"), "Home has no switch of looks");
            inFolder("Lucia");
            CHECK(rowOf("My Lucia") == 0 && worn("My Lucia"), "Characters, Lucia: her own look is the first row, and it's the one that's on");
            inFolder("Jason");
            CHECK(rowOf("My Lucia") < 0 && rowOf("My Jason") < 0, "not in Jason's folder while you're Lucia");
            top(), goTo("SP Characters"), key(VK_RETURN), frames(4), goTo("Peds"), key(VK_RETURN), frames(4);
            CHECK(rowOf("Lucia's Ped") < 0, "and no ped in Peds yet");
            ui::push(faces::swapMinePage()), frames(4);

            capture("8a-home-own");
            goTo("My Lucia"), key(VK_RETURN), frames(4), jobs::runPosted();
            CHECK(page().title == "Swap" || page().title == "Full Swap" || page().title == "Choose Someone", "pressed with none yet: the people to pick from (\"%s\")", page().title.c_str());
            capture("8b-add-a-ped");
            top();

            // ---- becoming one
            g_logged.clear(), faces::testWhole(kWoman), jobs::runPosted(), run(6);
            CHECK(game::lead() == 0 && has(aHead) && has(aUp) && has(cutoffs) && !has(lHead) && library::lookSlot(0) == 1, "somebody else's everything: that's Lucia's Ped, and you're still Lucia to the game");
            const std::string asPed = body();
            top();
            CHECK(rowOf("Lucia's Ped") < 0 && !drawn("Switch to My Lucia"), "nothing of it on Home");
            inFolder("Lucia");
            CHECK(rowOf("My Lucia") == 0 && !worn("My Lucia"), "her own look waits in Lucia");
            inFolder("Peds");
            CHECK(rowOf("Lucia's Ped") == 0 && worn("Lucia's Ped") && drawn(library::pedLookName(0).c_str()), "and the ped is the first row in Peds, by name, and on");
            top();
            capture("8c-home-ped");
            put(hat, "Cap");
            { std::string t = body(); const float was = slider(t, "belly_fat"); const size_t i = t.find(";belly_fat="); if (i != std::string::npos) t.erase(i, t.find(';', i + 1) == std::string::npos ? std::string::npos : t.find(';', i + 1) - i); bodyshape::setBodyText(t + util::fmt(";belly_fat=%g", was + 25), "lucia"); }
            run(6);
            const std::vector<uint32_t> ped1 = now();
            const std::string pedShape = body();
            CHECK(has(hat) && slider(pedShape, "belly_fat") >= 25, "a hat and a slider on the ped");

            // ---- the flip, both ways, with an edit in each
            flip();
            CHECK(lucia(hers, own0), "back: Lucia as she was, to the piece and the slider (%s; %s)", missing(hers).c_str(), body().c_str());
            CHECK(library::lookSlot(0) == 0 && library::pedLookName(0).size(), "and %s waits", library::pedLookName(0).c_str());
            put(lTee, "Her Top");
            faces::stopHairWatch(), metaped::removeItem(game::me(), tank, nullptr);
            bodyshape::setBodyText("size=100;hip_width=35", "lucia"), run(6);
            const std::vector<uint32_t> own1 = now();
            flip();
            CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped1) && body() == pedShape, "the ped: with the hat and the slider, nothing of Lucia's edit (%s; %s, was %s)", missing(ped1).c_str(), body().c_str(), pedShape.c_str());
            flip();
            CHECK(lucia(own1, "size=100;hip_width=35"), "Lucia: with hers (%s; %s)", missing(own1).c_str(), body().c_str());
            for (int k = 0; k < 6; ++k) flip();
            CHECK(lucia(own1, "size=100;hip_width=35"), "six more flips: nothing has crept in (%s; %s)", missing(own1).c_str(), body().c_str());
            flip();
            CHECK(sorted(now()) == sorted(ped1) && body() == pedShape, "nor on the ped (%s; %s)", missing(ped1).c_str(), body().c_str());

            // ---- the game started again, on either
            library::testTwo(false), run(4);
            CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped1), "started again on the ped: still the ped");
            flip();
            CHECK(lucia(own1, "size=100;hip_width=35"), "and Lucia's still there to go back to");
            library::testTwo(false), run(4), flip();
            CHECK(sorted(now()) == sorted(ped1) && body() == pedShape, "started again on her own: the ped's still there");
            flip();

            // ---- stopped in the middle of a flip: the look that was going on goes on
            {
                library::flipLook();  // not run: the game ends here
                
                const std::string cut = file(twoFile);
                CHECK(cut.find("\"half\": true") != std::string::npos, "a flip is written down before it starts");
                jobs::runPosted(), run(4), flip();
                CHECK(lucia(own1, "size=100;hip_width=35"), "(Lucia)");
                
                if (FILE* f = fopen(twoFile.c_str(), "wb")) fwrite(cut.data(), 1, cut.size(), f), fclose(f);
                library::testTwo(false), run(20);
                CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped1) && twoText().find("\"half\"") == std::string::npos, "cut off by a crash: it goes on by itself, once (%s)", missing(ped1).c_str());
                flip();
                CHECK(lucia(own1, "size=100;hip_width=35"), "and hers wasn't touched by it (%s; %s)", missing(own1).c_str(), body().c_str());
            }

            // ---- Jason meanwhile
            {
                flip();
                const uint32_t hash = g_leadHash;
                const uint64_t model = g_leadModel;
                const std::string before = twoText();
                kept[0x1234] = now();
                library::flipLook();
                g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull;  // the game's switch, with the flip still to run
                dressLucia({mHead, mEyes, mUp, mLow, mHair, mTee, mPants, mShoes});
                const std::vector<uint32_t> his = now();
                jobs::runPosted(), run(2);
                CHECK(game::lead() == 1 && sorted(now()) == sorted(his), "switched to Jason in the middle of a flip: nothing of it goes on Jason (%s)", missing(his).c_str());
                run(50);
                CHECK(library::lookSlot(1) == 0 && sorted(now()) == sorted(his), "Jason has two looks of his own, and is in his own");
                g_leadHash = hash, g_leadModel = model, dressLucia(kept[0x1234]);
                run(30);
                CHECK(lucia(own1, "size=100;hip_width=35") && library::lookSlot(0) == 0, "back on Lucia: the flip is finished (%s; %s)", missing(own1).c_str(), body().c_str());
                flip();
                CHECK(sorted(now()) == sorted(ped1) && body() == pedShape, "and her ped is as it was (%s; %s)", missing(ped1).c_str(), body().c_str());
                flip();
            }

            // ---- a mission, a death, a fade
            {
                const std::string was = twoText();
                g_logged.clear(), weatherfix::simMission = 1, flip();
                CHECK(lucia(own1, "size=100;hip_width=35") && logged("Not on a mission") == 1, "on a mission it says why not, and nothing changes");
                dressLucia({lHead, lEyes, lUp, lLow, lHair, cTee, cPants}), run(60);
                CHECK(twoText() == was, "what a mission dresses her in isn't kept");
                weatherfix::simMission = 0, dressLucia(own1), run(4);
                g_deadPed = g_playerNow, dressLucia({lHead, lEyes, lUp, lLow, lHair, cTee}), run(5);
                g_logged.clear(), flip();
                CHECK(logged("Not while you're down") == 1, "nor while she's down");
                g_deadPed = 0, dressLucia(own1), run(5);
                g_fadedOut = true, dressLucia({lHead, lEyes, lUp, lLow, lHair}), run(3);
                g_logged.clear(), flip();
                CHECK(logged("Wait for the loading screen") == 1, "nor in a fade");
                g_fadedOut = false, run(3), dressLucia(own1), run(60);
                CHECK(twoText() == was && lucia(own1, "size=100;hip_width=35"), "none of it was kept as her look");
                run(60);
            }

            // ---- the game loads a save while she's the ped, and leaves pieces of it out
            {
                flip(), run(10);
                const std::string was = twoText();
                g_fadedOut = true, run(1), dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes}), run(1), g_fadedOut = false, run(70);
                CHECK(twoText() == was, "a load as the ped: what the game had on her is kept neither as the ped nor as Lucia");
                flip();
                CHECK(lucia(own1, "size=100;hip_width=35"), "one press: Lucia as she was (%s; %s)", missing(own1).c_str(), body().c_str());
                flip();
                CHECK(sorted(now()) == sorted(ped1) && body() == pedShape, "another: the ped, all of it (%s)", missing(ped1).c_str());
                flip();
            }

            // ---- a mission that starts while she's the ped: the story has Lucia, nothing to give back
            {
                flip();
                weatherfix::simMission = 1, run(10);
                CHECK(game::lead() == 0 && has(aHead), "a mission as the ped: you're Lucia to the story, looking like the ped");
                weatherfix::simMission = 0, run(10);
                CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped1), "over: the same");
                flip();
            }

            // ---- saved characters go to their own place
            {
                std::string pedTitle, ownTitle;
                flip(), top(), saveNow(false, "", &pedTitle), run(2);
                flip(), top(), saveNow(false, "", &ownTitle), run(2);
                const std::string pedSave = made[made.size() - 2], ownSave = made.back(), pedText = file(pedSave), ownText = file(ownSave);
                top(), goTo("SP Characters"), key(VK_RETURN), frames(4);
                CHECK(rowOf("Jason") > 0 && rowOf("Lucia") == rowOf("Jason") + 1 && rowOf("Peds") == rowOf("Lucia") + 1, "My Characters: Jason, Lucia, Peds");
                capture("8d-characters");
                CHECK(rowOf(pedTitle) < 0 && rowOf(ownTitle) < 0, "and no long list under them");
                goTo("Peds"), key(VK_RETURN), frames(4);
                CHECK(rowOf(pedTitle) >= 0 && rowOf(ownTitle) < 0 && drawn("On Lucia"), "the ped's save is in Peds, and says who it goes on (\"%s\")", pedTitle.c_str());
                capture("8e-peds");
                key(VK_BACK), frames(3), goTo("Lucia"), key(VK_RETURN), frames(4);
                CHECK(rowOf(ownTitle) >= 0 && rowOf(pedTitle) < 0, "Lucia's is in Lucia");
                capture("8f-lucias");
                // from her own look, the ped's save
                put(cTee, "Another Top"), run(4);
                const std::vector<uint32_t> own2 = now();
                const size_t steps = library::undoSteps();
                top(), load("SP Characters", pedTitle), run(6);
                CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped1) && body() == pedShape, "a ped's save picked as Lucia: it's the ped (%s; %s)", missing(ped1).c_str(), body().c_str());
                flip();
                CHECK(lucia(own2, "size=100;hip_width=35"), "and Lucia with her unsaved edit is there to go back to (%s)", missing(own2).c_str());
                CHECK(library::undoSteps() == steps, "her Undo is hers (%zu, was %zu)", library::undoSteps(), steps);
                flip(), put(jeans, "Jeans"), run(4);
                const std::vector<uint32_t> ped2 = now();
                // from the ped, one of hers
                top(), load("SP Characters", ownTitle), run(6);
                CHECK(library::lookSlot(0) == 0 && lucia(own1, "size=100;hip_width=35"), "one of Lucia's picked as the ped: it's Lucia (%s; %s)", missing(own1).c_str(), body().c_str());
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped2), "Undo: the ped, with what it had on (%s)", missing(ped2).c_str());
                flip();
                CHECK(lucia(own2, "size=100;hip_width=35"), "and Lucia's own look from before that save (%s)", missing(own2).c_str());
                // an outfit goes on whichever is on
                load("SP Outfits", "Load Outfit"), run(6);
                const std::vector<uint32_t> own3 = now();
                flip();
                CHECK(sorted(now()) == sorted(ped2), "an outfit on Lucia changes nothing on the ped (%s)", missing(ped2).c_str());
                load("SP Outfits", "Load Outfit"), run(6);
                CHECK(library::lookSlot(0) == 1 && has(aHead) && has(cutoffs), "the same outfit on the ped: still the ped");
                flip();
                CHECK(sorted(now()) == sorted(own3), "and Lucia is as she was (%s)", missing(own3).c_str());
                CHECK(file(pedSave) == pedText && file(ownSave) == ownText, "in all of it neither saved file was written to");

                // a man, as Lucia
                const auto wrong = [&](const char* title, const char* who, const char* says) {
                    json::Value v;
                    json::parse(pedText, &v);
                    json::Value shape = *v.get("shape");
                    shape.set("who", json::Value::string(who));
                    char m[24];
                    snprintf(m, sizeof m, "0x%016llX", (unsigned long long)kMan);
                    shape.set("face_of", json::Value::string(m)), shape.set("body_of", json::Value::string(m));
                    v.set("shape", shape), v.set("who", json::Value::string(who)), v.set("name", json::Value::string(title));
                    const std::string path = both + "wrong-lead.json", text = json::write(v, true);
                    if (FILE* f = fopen(path.c_str(), "wb")) fwrite(text.data(), 1, text.size(), f), fclose(f);
                    const std::vector<uint32_t> was = now();
                    g_logged.clear(), top(), frames(70), load("SP Characters", title), run(4);
                    CHECK(logged(says) == 1 && sorted(now()) == sorted(was) && file(path) == text, "a man's save as Lucia: says who it needs, and nothing changes, on her or in the file");
                    remove(path.c_str());
                };
                wrong("Wrong Lead", "jason", "Switch to Jason");
                g_logged.clear(), faces::testWhole(kMan), jobs::runPosted(), run(3);
                CHECK(sorted(now()) == sorted(own3) && logged("men go on Jason") == 1, "a man out of the list, as Lucia: says he goes on Jason");
            }

            // ---- one part of somebody is still your own look; a ped with your own face too is still the ped
            {
                const std::vector<uint32_t> was = now();
                faces::testPart(1, kWoman), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 0 && has(aUp) && has(lHead), "somebody's body alone: still My Lucia");
                const std::vector<uint32_t> mix = now();
                flip(), flip();
                CHECK(library::lookSlot(0) == 0 && has(aUp) && has(lHead) && !has(lUp), "to the ped and back: with that body on (%s)", missing(mix).c_str());
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(has(lUp) && !has(aUp), "Undo takes that body off, not the look (%s)", missing(was).c_str());
            }

            // ---- becoming somebody, undone
            {
                const std::vector<uint32_t> was = now();
                const std::string shapeWas2 = body(), pedWas = library::pedLookName(0);
                faces::testWhole(kWoman), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 1 && !has(hat), "somebody picked as Lucia: the ped's look is them, new");
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(sorted(now()) == sorted(was) && body() == shapeWas2 && library::lookSlot(0) == 0, "Undo: Lucia (%s; %s)", missing(was).c_str(), body().c_str());
            }

            // ---- back to your own, part by part, and the ways that start over
            {
                const std::vector<uint32_t> own = now();
                const std::string ownShape = body();
                flip();
                const std::vector<uint32_t> ped = now();
                faces::testBack(0), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 1 && has(lHead) && has(aUp), "Face, Back to mine, as the ped: her face on that body, still the ped");
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(sorted(now()) == sorted(ped), "Undo right away: that person's face again (%s)", missing(ped).c_str());
                faces::testBack(0), jobs::runPosted(), run(6);
                faces::testBack(1), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 0 && sorted(now()) == sorted(own) && body() == ownShape, "the body too: nothing of the ped is left, so it's Lucia as she was (%s; %s)", missing(own).c_str(), body().c_str());
                flip();
                CHECK(library::lookSlot(0) == 1 && has(lHead) && has(aUp), "and that ped is still there");
                library::undoLast(), jobs::runPosted(), run(6);
                CHECK(has(aHead) && sorted(now()) == sorted(ped), "its own Undo gives it that person's face again (%s)", missing(ped).c_str());
                faces::backToDefault();
                for (int i = 0; i < 4; ++i) jobs::runPosted(), run(4);
                CHECK(library::lookSlot(0) == 0 && has(lHead) && has(lUp) && !has(aUp), "Reset to Original Lucia as the ped: it's Lucia that starts over");
                flip();
                CHECK(library::lookSlot(0) == 1 && sorted(now()) == sorted(ped), "not the ped (%s)", missing(ped).c_str());
                flip();
                dressLucia(own), run(6), flip();
                // restored some other way (the game's own Lucia, Restore Character)
                faces::forgetSwaps(0), wearlook::testReset(), dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts}), run(60);
                CHECK(library::lookSlot(0) == 0 && !has(aHead), "restored as the ped: it's Lucia");
                library::undoLast(), jobs::runPosted(), run(6);
                for (int i = 0; i < 3 && sorted(now()) != sorted(own); ++i) library::undoLast(), jobs::runPosted(), run(6);
                CHECK(sorted(now()) == sorted(own), "Undo: Lucia as she was kept (%s)", missing(own).c_str());
            }
#include "switcher_tests.inc"
            // ---- the new menu
            {
                if (!ui::isOpen()) key(VK_F3);
                omui::useNewMenu(true), frames(2);
                auto home = [&] { while (ui::currentMenu() >= 0 && page().image != "home_new") key(VK_BACK); ui::refresh(), frames(4); };
                auto pickRow = [](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(4); return r >= 0; };
                home();
                CHECK(rowOf("My Lucia") < 0 && rowOf("My Looks") == 0, "the new Home starts with My Looks");
                capture("8g-home-new-own");
                const std::vector<uint32_t> own = now();
                ui::push(library::bothPage()), frames(4), pickRow("Peds"), pickRow("Lucia's Ped"), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 1 && worn("Lucia's Ped"), "one press in Characters, Peds: the ped");
                pickRow("Lucia's Ped"), jobs::runPosted(), run(2);
                CHECK(library::lookSlot(0) == 1, "pressed again: nothing changes");
                home(), ui::push(library::bothPage()), frames(4), pickRow("Lucia"), capture("8h-lucia-new"), pickRow("My Lucia"), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 0 && worn("My Lucia"), "and My Lucia in Lucia: herself");
                home(), ui::push(library::bothPage()), frames(4), pickRow("Peds"), pickRow("Lucia's Ped"), jobs::runPosted(), run(6), home();
                ui::push(library::bothPage()), frames(4);
                CHECK(rowOf("Peds") > rowOf("Lucia") && rowOf("Lucia") > rowOf("Jason") && rowOf("Jason") > 0, "Characters: the three folders");
                capture("8i-characters-new");
                pickRow("Peds"), capture("8j-peds-new");
                ui::push(faces::swapMinePage()), frames(4);
                CHECK(rowOf("Lucia's Ped") >= 0, "Swap, On You: which look is on, and the switch");
                capture("8k-onyou-new");
                pickRow("Lucia's Ped"), jobs::runPosted(), run(6);
                CHECK(library::lookSlot(0) == 0 && sorted(now()) == sorted(own), "pressed there: Lucia (%s)", missing(own).c_str());
                home(), omui::useNewMenu(false), frames(2), top();
            }

#include "size_tests.inc"
#include "clothesfit_tests.inc"
#include "missing_tests.inc"
            // ---- the ped you were up to beta 22
            {
                
                std::string made22;  // as those builds wrote it: all of that ped, from a save they made
                *faces::realOn() = true, faces::testWhole(kWoman), jobs::runPosted(), run(4), bodyshape::setBodyText("size=100;hip_width=10"), run(3);
                saveNow(false, "", &made22);
                const std::string savedAs = file(made.back());
                faces::backToLead(), jobs::runPosted(), run(4), *faces::realOn() = false;
                json::Value v, is = json::Value::object();
                json::parse(savedAs, &v);
                is.set("name", json::Value::string("Old Third Ped")), is.set("who", json::Value::string("lucia")), is.set("outfit", json::Value::string(v.s("outfit")));
                CHECK(v.get("shape") && v.get("shape")->get("ped"), "(a real ped's save)");
                if (v.get("shape") && v.get("shape")->get("ped")) is.set("shape", *v.get("shape")->get("ped"));
                const std::string old = json::write(is, true) + "\n";
                if (FILE* f = fopen(lastFile.c_str(), "wb")) fwrite(old.data(), 1, old.size(), f), fclose(f);
                faces::forgetSwaps(0), wearlook::testReset(), dressLucia(own1), run(2);
                library::testTwo(true), run(6);
                CHECK(library::lookSlot(0) == 0 && library::pedLookName(0) == "Old Third Ped", "the third ped from before is Lucia's Ped now (%s)", library::pedLookName(0).c_str());
                flip(), run(6);
                CHECK(library::lookSlot(0) == 1 && has(aHead) && has(aUp), "and goes on her (%s)", missing(ped1).c_str());
                CHECK(file(lastFile) == old, "the old file is left as it was");
                flip();
                CHECK(sorted(now()) == sorted(own1), "and off again (%s)", missing(own1).c_str());
                // beta 25: read off the look they were saved in, not the first one of that model (hanna 4 is look 12)
                if (v.get("shape") && v.get("shape")->get("ped")) {
                    json::Value pedIs = *v.get("shape")->get("ped");
                    pedIs.set("look", json::Value::number(1)), is.set("shape", pedIs);
                }
                const std::string old2 = json::write(is, true) + "\n";
                if (FILE* f = fopen(lastFile.c_str(), "wb")) fwrite(old2.data(), 1, old2.size(), f), fclose(f);
                const uint32_t belly = bodyshape::testControls({"belly_fat"})[0];
                int hiddenLook = 0;
                const auto dressOf = looks::simDress;
                const auto bodyOf = bodyshape::simBody;
                looks::simDress = [&](const Ped& p, int look) { if (p.a != g_playerNow) hiddenLook = look; dressOf(p, look); };
                bodyshape::simBody = [&](const Ped& p, bodyshape::PedBody* out) { if (game::modelOf(p) != kWoman) return false; out->controls[belly] = hiddenLook == 1 ? 0.6f : 0.1f, out->size = 1.f; return true; };
                faces::forgetSwaps(0), wearlook::testReset(), dressLucia(own1), run(2);
                library::testTwo(true), run(6), g_logged.clear(), flip(), run(6);
                const float right = slider(body(), "belly_fat");
                CHECK(library::lookSlot(0) == 1 && has(aHead) && right > 35 && twoText().find("\"ped_look\": 1") != std::string::npos, "a ped saved in another look of theirs: that look's body (belly %.0f%%)", right);
                flip();
                // what beta 24 had filled in from the first look
                json::Value two;
                CHECK(json::parse(twoText(), &two), "(two_looks.json)");
                json::Value lu = *two.get("lucia"), pe = *lu.get("ped"), sh = *pe.get("shape"), cut = json::Value::object(), thin = json::Value::object();
                for (const auto& m : sh.obj) if (m.first != "ped_look" && m.first != "body") cut.set(m.first, m.second);
                thin.set("belly_fat", json::Value::number(5)), cut.set("body", thin);
                pe.set("shape", cut), lu.set("ped", pe), two.set("lucia", lu);
                const std::string wrong = json::write(two, true) + "\n";
                if (FILE* f = fopen(twoFile.c_str(), "wb")) fwrite(wrong.data(), 1, wrong.size(), f), fclose(f);
                remove((state + "two_looks.beta24.json").c_str());
                library::testTwo(false), run(4), flip(), run(6);
                CHECK(has(aHead) && std::fabs(slider(body(), "belly_fat") - right) < 1.f, "the thin body beta 24 gave her: put right from the save in it (belly %.0f%%)", slider(body(), "belly_fat"));
                CHECK(file(state + "two_looks.beta24.json") == wrong, "and the file from before is kept");
                { std::string t = body(); const size_t i = t.find("belly_fat="); t.replace(i, t.find(';', i) == std::string::npos ? std::string::npos : t.find(';', i) - i, "belly_fat=70"); bodyshape::setBodyText(t, "lucia"); }
                run(60), flip(), flip();
                CHECK(std::fabs(slider(body(), "belly_fat") - 70) < 1.f, "a slider moved after that is never read over (%.0f%%)", slider(body(), "belly_fat"));
                flip();
                looks::simDress = dressOf, bodyshape::simBody = bodyOf;
                remove(lastFile.c_str());
            }
            // ---- beta 25 (Hanna's log, 29 Dec 00:28:32 to 00:29:37): another mod's record has the body this ped comes with, and it builds
            // Lucia afresh each time it sees it: 4 times in 5 minutes, then it says in its record that it has stopped
            {
                const std::string rec = g_root + "mods/AnotherMod/";
                CHECK(system(("mkdir -p '" + rec + "'").c_str()) == 0, "(another mod's folder)");
                auto record = [&](bool paused) { if (FILE* f = fopen((rec + "wear_look.ini").c_str(), "wb")) fprintf(f, "lucia_model=1\nlucia_on=0\nlucia_guard=1\nlucia_paused=%d\nlucia_donor=%08X,%08X\njason_guard=0\n", paused, aUp, aLow), fclose(f); };
                bool paused = false, inJob = false, midJob = false;
                int fixes = 0, bad = 0, ofOurs = 0;
                double next = 0, doneAt = -1;
                const std::string ownShape = body();
                const std::vector<uint32_t> own = now();
                const auto timeWas = g_onTime;
                record(false), outside::testReset(), metaped::simObject = 1;
                g_onTime = [&] {
                    if (doneAt > 0 && g_simTime >= doneAt) doneAt = -1, dressLucia(own);
                    if (!paused && doneAt < 0 && g_simTime >= next) {
                        next = g_simTime + 1.0;
                        bad = has(aUp) || has(aLow) ? bad + 1 : 0;
                        if (bad >= 2) {
                            bad = 0;
                            if (++fixes > 4) paused = true, --fixes, record(true);
                            else ++metaped::simObject, midJob = midJob || inJob, dressLucia(own), doneAt = g_simTime + 2.0;
                        }
                    } else if (doneAt > 0 && has(aHead) && !ofOurs) ++ofOurs;
                    outside::tick(g_simTime, faces::swappedNow() || wearlook::lookOn(game::me()), inJob);
                };
                auto live = [&](double secs) { for (const double until = g_simTime + secs; g_simTime < until;) { frame(), g_onTime(), wardrobe::tick(g_simTime), faces::tick(g_simTime), wearlook::tick(g_simTime); inJob = true, jobs::runPosted(), inJob = false; } };
                live(20), g_logged.clear();
                library::flipLook(), live(60);
                CHECK(library::lookSlot(0) == 0 && lucia(own, ownShape) && logged("Another mod keeps changing Lucia back") == 1, "it turns her back twice: Lucia then, all of her, her own sliders too, and it's said once (%s; %s; %d times)", missing(own).c_str(), body().c_str(), fixes);
                CHECK(fixes == 2 && !has(aHead), "and nothing more is tried by itself (%d)", fixes);
                CHECK(outside::testLearned(0) == 0, "its record says what it watches for: no hair colour, brow or lash is blamed for it (%d)", int(outside::testLearned(0)));
                library::flipLook(), live(60);
                library::flipLook(), live(90);
                CHECK(paused && library::lookSlot(0) == 1 && has(aHead) && has(aUp), "pressed again, and again: the other mod has stopped by itself after its four, and the ped's on");
                live(60);
                CHECK(has(aHead) && has(aUp) && fixes == 4, "and stays on (%d)", fixes);
                library::flipLook(), live(10);
                CHECK(lucia(own, ownShape), "Lucia is there to go back to (%s; %s)", missing(own).c_str(), body().c_str());
                g_onTime = timeWas, remove((rec + "wear_look.ini").c_str()), outside::testReset();
            }
#include "fornow_tests.inc"
#include "shared_tests.inc"
#include "preview_tests.inc"
            g_onRespawn = respawnWas;
            faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(hers), run(2);
            bodyshape::setBodyText("size=100;hip_width=20", "lucia"), run(4);
        }
