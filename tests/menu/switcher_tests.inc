            // ---- the other look in the game's character switch (switcher.inc; it was beta 5's third pick). Part of twolooks_tests: Lucia as
            // herself, with a ped waiting
            {
                printf("== the other look in the character switch\n");
                const WORD R = 0x0008, LB = 0x0100, RB = 0x0200;
                while (ui::isOpen()) key(VK_F3);
                frames(20);
                auto hold = [&](WORD b, int n) { g_padNow.buttons = b; for (int i = 0; i < n; ++i) { pads::g_simGuardHide = 0; frame(); } };
                const std::string who = library::pedLookName(0), first = who.substr(0, who.find(' '));
                const std::vector<uint32_t> own = now();
                CHECK(library::lookSlot(0) == 0 && !who.empty(), "Lucia, and %s waits", who.c_str());
                hold(0, 3), hold(R, 2);
                CHECK(!drawn("LB") && !(pads::g_simGuardHide & R), "a tap of D-pad Right: nothing of ours, and it's the game's");
                hold(R, 12);
                const auto exact = [](const char* t) { return std::find(g_texts.begin(), g_texts.end(), t) != g_texts.end(); };
                CHECK(drawn(first) && exact("LB") && !exact("RB"), "held: one more square, with LB");
                capture("7h-switch-lead");
                hold(R | RB, 2);
                CHECK(!(pads::g_simGuardHide & RB) && !jobs::runPosted() && library::lookSlot(0) == 0, "RB is the game's own switch: it gets it, and nothing of ours happens");
                hold(R, 2), hold(R | LB, 1);
                CHECK(pads::g_simGuardHide & LB, "LB isn't the game's meanwhile");
                jobs::runPosted();
                hold(LB, 3);
                CHECK(pads::g_simGuardHide & LB, "nor until it's let go: no weapon wheel comes up");
                hold(0, 3), run(6);
                CHECK(library::lookSlot(0) == 1 && has(aHead), "you're %s", who.c_str());
                hold(R, 14);
                CHECK(exact("LB") && !exact("RB") && drawn("My Lucia"), "as the ped: the square is My Lucia");
                capture("7i-switch-ped");
                hold(R | RB, 2);
                CHECK(!(pads::g_simGuardHide & RB) && !jobs::runPosted(), "RB still is the game's");
                hold(0, 3), hold(R, 12), hold(R | LB, 1), jobs::runPosted(), hold(0, 3), run(6);
                CHECK(library::lookSlot(0) == 0 && sorted(now()) == sorted(own), "LB: Lucia again, as she was (%s)", missing(own).c_str());
                hold(LB, 6), hold(LB | R, 14);
                CHECK(!(pads::g_simGuardHide & LB), "LB held before (the weapon wheel): left to the game");
                hold(0, 3), weatherfix::simMission = 1, hold(R, 14);
                CHECK(!drawn(first) && !pads::g_simGuardHide, "on a mission it isn't there");
                hold(0, 3), weatherfix::simMission = 0, omui::keys().switchSlot = false, hold(R, 14);
                CHECK(!drawn(first), "switched off in Settings: it isn't there");
                omui::keys().switchSlot = true, hold(0, 3);
                key(VK_F3), hold(R, 14);
                CHECK(!pads::g_simGuardHide, "nor while the menu is open");
                hold(0, 3), run(4);
            }
