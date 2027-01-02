                // ---- 2.0.3 (Hanna, 2 Jan: "outfit does not save when going into leonida outfitters on saved character saves from our menu"). Her log,
                // 02:39:15 to 02:39:30: the game takes no more pieces in the middle of a saved character, so she's built afresh in the look, and the
                // rest goes on then. She's another ped to the game after that. The menu went on with the one that was gone: the ped's own top
                // stayed on, the saved makeup, nails and brows didn't come back, and what was saved counted as somebody else's. Part of fornow_tests.
                {
                    printf("-- a saved character the game stops taking pieces for halfway (2.0.3)\n");
                    const auto respawnWas = g_onRespawn;
                    const uint32_t lash = 0x1B5C71F5u, ownLash = 0xDC8C5595u;
                    g_fakeCat[lash] = g_fakeCat[ownLash] = 0x83A664E7u;
                    const std::vector<uint32_t> worn = {theirPants, lTee, specs, hat}, self = {lips, nails, ink, lash};
                    std::vector<uint32_t> herOwn;  // the ped as the game builds her: her own clothes, bra and lashes with them
                    const auto stopAt = std::make_shared<int>(-1);
                    const auto logWas = g_onLog;
                    const auto start = [&](int at) {
                        g_fakeStuck = g_newEach = false, g_gameRule = g_oneEach = false, g_onLog = nullptr;
                        pedOn(), come(bra), come(ownLash), run(3);
                        herOwn = now();
                        run(70), frames(40);
                        g_onRespawn = [&] { respawnWas(), dressLucia(herOwn), kept[0x1234] = now(); };
                        g_newEach = true, *stopAt = at;
                        if (at >= 0) g_onLog = [stopAt](const char* l) { if (strstr(l, "put on over") && strstr(l, "wear look:") && (*stopAt)-- == 0) g_fakeStuck = true; };
                        g_respawns = 0;
                    };
                    const auto stray = [&] {
                        std::string t = differs(worn);
                        for (uint32_t i : self) if (!has(i)) t += " -" + hexed(i);
                        if (has(ownLash)) t += " +" + hexed(ownLash);
                        return t;
                    };
                    character("xhalf.json", "xhalf", tokens(worn), shapeOf(kWoman, 0, style(self), true)), made.push_back(both + "xhalf.json");
                    wardrobe::simKeeps = true, wardrobe::simWardrobe = [&] { return listed; };
                    listed = {0x465039C2u};
                    for (const int at : {-1, 0, 1, 2}) {
                        const std::string who = at < 0 ? "all taken" : util::fmt("stopped after %d", at + 1);
                        start(at), g_logged.clear();
                        top(), load("SP Characters", "xhalf"), run(12);
                        CHECK(at < 0 ? !g_respawns : g_respawns == 1, "%s: built afresh %s (%d)", who.c_str(), at < 0 ? "never" : "once", g_respawns);
                        CHECK(stray().empty(), "%s: all that was saved and nothing of the ped's own (%s)", who.c_str(), stray().c_str());
                        CHECK(!logged("cut off"), "%s: not taken for another mod's work", who.c_str());
                        CHECK(!logged("for now: put on by the game"), "%s: none of it counts as somebody else's", who.c_str());
                        run(60);
                        CHECK(written(worn).size() == worn.size() * 9 && written({aTee, bra, ownLash}).empty(), "%s: it's yours, in the menu's files too (%s; not%s)", who.c_str(), written(worn).c_str(), written({aTee, bra, ownLash}).c_str());
                        // their menu: what's worn is listed, the game saves while it's open, a coat picked, and out again
                        for (uint32_t i : worn) listed.push_back(i);
                        run(12), autosave();
                        CHECK(stray().empty(), "%s: their menu open, and the game saves: nothing changes (%s)", who.c_str(), stray().c_str());
                        listed.push_back(coat), run(0.35), come(coat), run(12), autosave(), live(60);
                        go(coat);
                        CHECK(stray().empty(), "%s: a coat picked there: the rest stays (%s)", who.c_str(), stray().c_str());
                        come(coat), run(12);
                        CHECK(has(coat) && written({coat}).empty(), "%s: the coat is on when you leave, and saved nowhere (%s)", who.c_str(), written({coat}).c_str());
                        flip(), flip(), go(coat);
                        CHECK(stray().empty(), "%s: as Lucia and back: as saved (%s)", who.c_str(), stray().c_str());
                        restart(herOwn);
                        CHECK(stray().empty(), "%s: the game started again: the saved character, whole (%s)", who.c_str(), stray().c_str());
                        listed = {0x465039C2u};
                    }
                    {   // and saved with what was picked there
                        start(1), top(), load("SP Characters", "xhalf"), run(12);
                        come(coat), run(12);
                        std::string title;
                        const std::string saved = saveNow(false, "", &title);
                        CHECK(saved.find(hexed(coat)) != std::string::npos && saved.find(hexed(bra)) == std::string::npos && saved.find(hexed(lash)) != std::string::npos, "saved with the coat picked there: it's in, and nothing of the ped's own");
                        restart(herOwn);
                        CHECK(has(coat) && (go(coat), stray().empty()), "and it's on after a restart (%s)", stray().c_str());
                    }
                    g_onLog = logWas, g_onRespawn = respawnWas, g_fakeStuck = g_newEach = false, g_herTurn = 0;
                    wardrobe::simKeeps = false, wardrobe::simWardrobe = nullptr, faces::forgetSwaps(0), wearlook::testReset();
                }
