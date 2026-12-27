        // ---- 2.0.0 beta 5, the third pick in the game's character switch (switcher.inc). Part of realped_tests: Lucia, with Abe the last one
        {
            printf("== the third pick in the character switch (2.0.0 beta 5)\n");
            const WORD R = 0x0008, LB = 0x0100, RB = 0x0200;
            while (ui::isOpen()) key(VK_F3);
            frames(20);
            auto hold = [&](WORD b, int n) { g_padNow.buttons = b; for (int i = 0; i < n; ++i) { pads::g_simGuardHide = 0; frame(); } };
            const std::string who = faces::lastPedName(), first = who.substr(0, who.find(' '));
            CHECK(herself() && !who.empty(), "Lucia, and %s was the last one", who.c_str());
            hold(0, 3), hold(R, 2);
            CHECK(!drawn("LB") && !(pads::g_simGuardHide & R), "a tap of D-pad Right: nothing of ours, and it's the game's");
            hold(R, 12);
            const auto exact = [](const char* t) { return std::find(g_texts.begin(), g_texts.end(), t) != g_texts.end(); };
            CHECK(drawn(first) && exact("LB") && !exact("RB"), "held: the third square, with LB");
            if (const char* d = getenv("OBM_TEST_FRAMES")) { (void)d; capture("7h-switch-lead"); }
            hold(R | RB, 2);
            CHECK(!(pads::g_simGuardHide & RB) && !jobs::runPosted() && herself(), "RB is the game's own switch: it gets it, and nothing of ours happens");
            hold(R, 2), hold(R | LB, 1);
            CHECK(pads::g_simGuardHide & LB, "LB isn't the game's meanwhile");
            jobs::runPosted();
            hold(LB, 3);
            CHECK(pads::g_simGuardHide & LB, "nor until it's let go: no weapon wheel comes up");
            hold(0, 3), run(4);
            CHECK(meIs(kMan) && faces::pedName() == who, "you're %s", who.c_str());
            hold(R, 14);
            CHECK(drawn(first) && exact("RB") && exact("Back to Lucia"), "as him: his square, and RB goes back");
            if (const char* d = getenv("OBM_TEST_FRAMES")) { (void)d; capture("7i-switch-ped"); }
            hold(R | LB, 2);
            CHECK(!jobs::runPosted() && meIs(kMan), "LB as him changes nothing");
            hold(0, 3), hold(R, 10), hold(R | RB, 1);
            CHECK(pads::g_simGuardHide & RB, "RB isn't the game's now: its switch is between the other two");
            jobs::runPosted(), hold(0, 3), run(4);
            CHECK(herself(), "Lucia again, as she was");
            hold(LB, 6), hold(LB | R, 14);
            CHECK(!(pads::g_simGuardHide & LB), "LB held before (the weapon wheel): left to the game");
            hold(0, 3), weatherfix::simMission = 1, hold(R, 14);
            CHECK(!drawn(first) && !pads::g_simGuardHide, "on a mission it isn't there");
            hold(0, 3), weatherfix::simMission = 0, omui::keys().switchSlot = false, hold(R, 14);
            CHECK(!drawn(first), "switched off in Settings: it isn't there");
            omui::keys().switchSlot = true, hold(0, 3);
            key(VK_F3), hold(R, 14);
            CHECK(!pads::g_simGuardHide || !drawn("Back to Lucia"), "nor while the menu is open");
            hold(0, 3);
        }
