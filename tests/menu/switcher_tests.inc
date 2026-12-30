            // ---- 2.0.0 beta 28: the game's character switch is its own again (Nate, 30 Dec: "try and get rid of that 3rd option switch too"). Part of
            // twolooks_tests: Lucia as herself, with a ped waiting, and then as the ped
            {
                printf("== the game's character switch: nothing of ours in it\n");
                const WORD R = 0x0008, LB = 0x0100, RB = 0x0200;
                while (ui::isOpen()) key(VK_F3);
                frames(20);
                { util::Ini old; const std::wstring at = util::dataDir() + L"settings.ini"; old.load(at), old.seti("switch_slot", 1), old.save(at, ""); }  // an old file with the setting on
                omui::loadSettings();
                uint32_t kept = 0;
                bool any = false;
                std::string seen;
                auto hold = [&](WORD b, int n) { g_padNow.buttons = b; for (int i = 0; i < n; ++i) pads::g_simGuardHide = 0, frame(), kept |= pads::g_simGuardHide, any = any || !g_texts.empty() || jobs::runPosted(), seen = g_texts.empty() ? seen : g_texts[0]; };
                const std::string who = library::pedLookName(0);
                hold(0, 400), any = false, seen.clear();  // a notice from before gone
                for (int as : {0, 1}) {
                    const std::vector<uint32_t> was = now();
                    kept = 0, hold(R, 14), hold(R | LB, 4), hold(R, 3), hold(R | RB, 4), hold(R, 3), hold(0, 3), hold(LB, 2), hold(0, 3), hold(LB, 20), hold(LB | R, 14), hold(0, 20);
                    CHECK(!any && !(kept & (R | LB)) && library::lookSlot(0) == as && sorted(now()) == sorted(was), "as %s: D-pad Right, with LB or RB, and LB alone: nothing drawn, nothing kept from the game, nobody changed (%d, %X, %d, \"%s\")", as ? who.c_str() : "Lucia", int(any), kept, library::lookSlot(0), seen.c_str());
                    flip();
                    hold(0, 200), any = false;
                }
                CHECK(library::lookSlot(0) == 0 && !who.empty(), "Home still switches between the two");
            }
