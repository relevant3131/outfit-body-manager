        // ---- 2.0.0 beta 29 (Hanna, 30 Dec: "just needs to get in cars w us attack if we get attacked", "doesnt need to work in missions or in
        // cutscenes just freeroam"): one of the saved peds as a friend. Part of realped_tests: Lucia is ped 0x1234, `title` a saved ped (kMan2)
        {
            printf("== a friend (2.0.0 beta 29)\n");
            constexpr uint64_t kMe = 0x1234, kPartner = 0x7001, kFoe = 0x7002, kCar = 0xCA01, kGroup = 0x6601;
            struct World {
                bool raced = false, meIn = false, palIn = false, cutscene = false, partnerHere = false, fading = false, buddy = false, blip = false, groupIn = false, ownWay = true, ownRide = true, ownFight = false, seen = false, armed = false, foeOnMe = false, busy = false;
                uint64_t joinedTo = 0;
                int seats = 3, health = 100, full = 100;
                std::set<int> taken;
                std::map<uint64_t, int> asked;      // natives called on the friend
                std::vector<int> enter;             // seats they were told to take
                std::set<uint64_t> cars;
                int onHer = 0;                      // anything of a friend's asked of Lucia
            } W;
            auto pal_ = [] { return pal::peek().ped; };
            const std::set<uint64_t> changes = {0x7D62226D37F58B53ull, 0x9A24CE4A60CB7F01ull, 0xF86A1FE660886B8Cull, 0xF8453B7B0E991B7Bull, 0xCA847381CFB51BD1ull, 0x8705C177A43BB734ull, 0xB92F63573DF1AF55ull, 0x61E3F9C208A4F29Dull,
                                                0xE9500D321E10C3EDull, 0x834CDF67555CB075ull, 0x742054EA53D89812ull, 0x7A68274AE9918309ull, 0x338DA2FB7665FB50ull, 0x40BE3B9CE6EC01B3ull, 0xAB6883F352096D4Dull, 0x53E25C7ADC65CCAEull, 0x33E80177B03DA5B6ull};
            g_answer = [&](uint64_t n, const std::vector<uint64_t>& a, uint64_t* r) {
                const uint64_t who = a.empty() ? 0 : a[0], p = pal_();
                const bool his = p && who == p;
                if (his) ++W.asked[n];
                if (who == kMe && changes.count(n)) ++W.onHer;
                switch (n) {
                case 0xC753288C9B024633ull: W.buddy = true, W.joinedTo = a[2]; return true;                                   // joined (ped, player's ped)
                case 0xF3043095112DFF9Full: W.buddy = false; return true;
                case 0xAB7822DC01A10F2Dull: return r[0] = W.buddy && W.joinedTo == a[2], true;
                case 0xBF113FA5B6CEF325ull: W.blip = a[2] != 0; return true;
                case 0x5729033625EDA6F2ull: return r[0] = W.cutscene, true;
                case 0x11826210DD9800F0ull: return r[0] = W.partnerHere, true;
                case 0xDA47D31E9BE29968ull: return r[0] = W.partnerHere ? kPartner : 0, true;
                case 0x4B18598A0E9D1ECCull: return r[0] = kGroup, true;                                                       // GET_PED_GROUP_INDEX
                case 0x060BF4418394F3DDull: return r[0] = 1, true;
                case 0x9A24CE4A60CB7F01ull: W.groupIn = true; return true;
                case 0x04EB943D128BFF80ull: W.groupIn = false; return true;
                case 0xCB98EE6E644FE1C7ull: return r[0] = W.groupIn, true;
                case 0xE2DA35F466854298ull: return r[0] = who == kMe ? W.meIn : his ? W.palIn : false, true;                   // in any vehicle
                case 0xE5D157829F6B52FEull: return r[0] = who == kMe || W.palIn ? kCar : 0, true;                             // which one
                case 0xD86446245C11B5F8ull: return r[0] = his ? W.palIn : false, true;                                        // in this one
                case 0x355B131B1FAD3E4Eull: return r[0] = int(a[2]) < W.seats && !W.taken.count(int(a[2])), true;
                case 0xEA19D1F9563AA0E3ull: return r[0] = uint64_t(W.seats), true;
                case 0xB92F63573DF1AF55ull: W.enter.push_back(int(a[5])); return true;                                        // told to get in (and does nothing)
                case 0x61E3F9C208A4F29Dull: W.palIn = true; return true;                                                      // put in
                case 0xC090DDB8AFB2AB20ull: W.palIn = false; return true;                                                     // told to get out
                case 0x9959D871B7A60E03ull: return r[0] = his ? W.busy : who == kFoe && W.foeOnMe && (a[2] == kMe || a[2] == p), true;  // fighting whom
                case 0xF8453B7B0E991B7Bull: W.busy = true; return true;
                case 0xF5C1568E3496F097ull: return r[0] = W.armed, true;
                case 0x272487E09EC3EA2Aull: return r[0] = W.seen, true;                                                       // on screen
                case 0x158C3F087DC97878ull: return r[0] = uint64_t(W.health), true;
                case 0x92E8F3C3EA28A89Full: return r[0] = uint64_t(W.full), true;
                case 0x742054EA53D89812ull: W.health = int(a[2]); return true;
                case 0x184772FFFD0C6410ull: return r[0] = W.fading, true;
                case 0x53E25C7ADC65CCAEull: memcpy(&g_where[who], &a[2], sizeof(Vector3)); return true;
                case 0xD1F0E9882BD42914ull: if (who == kCar) return r[0] = 1, true; break;
                default: break;
                }
                return false;
            };
            pal::simNear = [&] { std::vector<Ped> v; if (W.foeOnMe) v.push_back(Ped{kFoe, 0}); if (W.partnerHere) v.push_back(Ped{kPartner, 0}); return v; };
            g_peds[kFoe] = kMan, g_peds[kPartner] = kMan;
            const auto lookWas2 = metaped::simLookOf;
            metaped::simLookOf = [&, lookWas2](const Ped& p, std::vector<metaped::Component>* out) { return metaped::simBodies.count(p.a) ? false : lookWas2(p, out); };
            auto bodiesFor = [&](uint64_t model) {  // the next peds made have pieces of their own to change
                for (uint64_t k = g_nextPed; k < g_nextPed + 6; ++k) {
                    metaped::SimBody b;
                    for (uint32_t i : lookOfAny(model, 0)) b.cats.push_back(g_fakeCat[i]), b.defs.push_back(i);
                    metaped::simBodies[k] = b;
                }
            };
            auto his = [&](uint32_t i) { const auto b = metaped::simBodies.find(pal_()); return b != metaped::simBodies.end() && std::count(b->second.defs.begin(), b->second.defs.end(), uint64_t(i)); };
            // the world's clock: he walks after her at a run when the game (or a task) moves him
            auto live = [&](double secs) {
                for (const double until = g_simTime + secs; g_simTime < until;) {
                    if (!W.raced) g_where[kCar] = g_where[kMe];
                    const uint64_t p = pal_();
                    const bool told = W.asked[0xCA847381CFB51BD1ull] || W.asked[0x8705C177A43BB734ull];
                    if (p && !W.palIn && !W.meIn && !W.busy && (W.ownWay || told)) {
                        Vector3 &a = g_where[p], &b = g_where[kMe];
                        const float d = game::dist(a, b);
                        if (d > 2.f) a.x += (b.x - a.x) / d * 0.15f, a.y += (b.y - a.y) / d * 0.15f;
                    }
                    if (p && W.meIn && W.ownRide && W.taken.size() < size_t(W.seats)) W.palIn = true;
                    if (W.foeOnMe && W.ownFight) W.busy = true;
                    frame(), pal::tick(g_simTime), jobs::runPosted();
                }
            };
            auto friendPage = [&] { while (ui::isOpen() && ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK); if (!ui::isOpen()) key(VK_F3); ui::push(pal::page()), ui::refresh(), frames(3); };
            auto pickRow = [&](const std::string& l) { friendPage(); const int r = rowOf(l); if (r >= 0) ui::select(r), key(VK_RETURN); return r >= 0; };
            auto dist = [&] { return game::dist(g_where[pal_()], g_where[kMe]); };
            auto files3 = [&] { return file(state + "faces.ini") + file(both + mine) + file(state + "settings.ini") + file(state + "last_outfit.ini"); };

            weatherfix::simMission = 0, g_inCar = false;
            if (game::me().a != kMe) faces::backToLead(), jobs::runPosted(), run(4);
            faces::forgetSwaps(0), wearlook::testReset(), g_onRespawn(), dressLucia(hers), run(3);
            const std::string bodyWas = bodyshape::bodyText("lucia"), filesWas = files3();
            const size_t stepsWas = library::undoSteps();
            const std::vector<uint32_t> herWas = now();
            const Vector3 zero{};
            g_where[kMe] = zero;
            pal::testReset();

            // ---- the page
            friendPage();
            CHECK(page().title == "Friend" && rowOf("With You") == 0 && drawn("Nobody yet"), "the page: nobody yet");
            CHECK(rowOf(title) > 0 && rowOf("Beach Look") < 0 && rowOf("Send Them Home") < 0, "the saved ped is there to pick (\"%s\"), a look of Lucia's own isn't", title.c_str());
            CHECK(page().items[0].badge == ui::Badge::Early && (drawn("Early beta") || drawn("EARLY BETA")), "and it says it's an early beta");

            // ---- he comes
            bodiesFor(kMan2), W = World{}, g_logged.clear();
            CHECK(pickRow(title), "picked");
            CHECK(pal::peek().stage == 1 && pal::says().find("is coming") != std::string::npos, "coming: %s", pal::says().c_str());
            const int made = g_pedsMade;
            jobs::runPosted();
            CHECK(pal::peek().out && g_peds[pal_()] == kMan2 && g_pedsMade == made + 1, "one ped of his own model is made");
            CHECK(his(cHead) && his(cTee) && his(shades), "he's as he was saved: his face, his shirt and the shades");
            CHECK(W.buddy && W.joinedTo == kMe && W.blip && W.groupIn, "in the game's own buddy group with you, with its blip");
            CHECK(W.asked[0x338DA2FB7665FB50ull] == 1 && W.asked[0xF86A1FE660886B8Cull] >= 6, "he can hold his own");
            CHECK(!W.onHer && game::lead() == 0 && sorted(now()) == sorted(herWas) && bodyshape::bodyText("lucia") == bodyWas && library::undoSteps() == stepsWas && files3() == filesWas, "Lucia, her look, her sliders, her Undo steps and every file are as they were");
            CHECK(logged("friend: ") >= 3 && logged("buddy group yes") == 1, "the log says what the game made of him");
            friendPage();
            CHECK(rowOf("Call Them Over") > 0 && rowOf("Send Them Home") > 0 && pal::who() == title, "the page has the way to call him and to send him home");

            // ---- walking
            g_where[kMe] = Vector3{25, 0, 0, 0}, live(12);
            CHECK(dist() < 7.f && !W.asked[0xCA847381CFB51BD1ull] && !W.asked[0x8705C177A43BB734ull] && logged("the game's own way") >= 1, "he walks with you the game's own way: nothing is asked of him (%.1f m)", dist());
            W.ownWay = false, g_where[kMe] = Vector3{60, 0, 0, 0}, live(3.5);
            CHECK(W.asked[0xCA847381CFB51BD1ull] >= 1, "the game doesn't move him: he's told to follow");
            live(12);
            CHECK(dist() < 7.f && !W.asked[0x8705C177A43BB734ull], "and comes (%.1f m)", dist());
            {   // neither the game nor the first task moves him
                const uint64_t p = pal_();
                Vector3 stuck = g_where[p];
                const auto was = g_answer;
                W.asked.clear(), g_where[kMe] = Vector3{90, 0, 0, 0};
                for (int i = 0; i < 420; ++i) g_where[p] = stuck, frame(), pal::tick(g_simTime), jobs::runPosted();
                CHECK(W.asked[0x8705C177A43BB734ull] >= 2, "still standing there: told where to go");
                for (int i = 0; i < 700 && game::dist(g_where[p], g_where[kMe]) > 5.f; ++i) { if (game::dist(g_where[p], stuck) < 1.f) g_where[p] = stuck; frame(), pal::tick(g_simTime), jobs::runPosted(); }
                CHECK(dist() < 5.f, "and stuck for good: brought to you (%.1f m)", dist());
                g_answer = was;
            }
            W.ownWay = true, W.asked.clear(), W.seen = true, g_where[pal_()] = Vector3{0, 0, 0, 0}, g_where[kMe] = Vector3{100, 0, 0, 0};
            live(2.5);
            CHECK(dist() > 60.f, "far behind, but you're looking at him: he isn't moved under your eyes");
            W.seen = false, live(2.5);
            CHECK(dist() < 5.f, "you look away: he's with you (%.1f m)", dist());

            // ---- cars
            W.asked.clear(), W.enter.clear(), W.meIn = true, live(3);
            CHECK(W.palIn && W.enter.empty() && logged("got in with you (the game's own way)") == 1, "you get in, he gets in: the game's own way, nothing asked");
            W.meIn = false, live(4);
            CHECK(!W.palIn && W.asked[0xC090DDB8AFB2AB20ull] == 1, "you get out, he stays: told to get out, once");
            W.ownRide = false, W.enter.clear(), W.meIn = true, live(3);
            CHECK(W.enter.size() == 1 && W.enter[0] == 0, "the game leaves him standing: told to take the front seat");
            live(16);
            CHECK(W.palIn, "he can't get to the door: he's put in");
            W.meIn = W.palIn = false, live(3), W.enter.clear(), W.partnerHere = true, g_where[kPartner] = g_where[kMe], W.meIn = true, live(3);
            CHECK(W.enter.size() == 1 && W.enter[0] == 1, "with the other lead along: the front is theirs, he takes the back");
            W.meIn = W.palIn = false, live(3), W.enter.clear(), W.asked.clear(), W.seats = 1, W.meIn = true, live(12);
            CHECK(W.enter.empty() && !W.palIn && pal::says().find("no seat") != std::string::npos && logged("no seat for") == 1, "two seats and the other lead along: no seat, said once, and he isn't squeezed in");
            W.partnerHere = false, W.meIn = false, g_where[kMe] = Vector3{400, 0, 0, 0}, live(6);
            CHECK(dist() < 6.f, "you get out across town: he's caught up (%.1f m)", dist());
            W.seats = 1, W.taken = {0}, W.meIn = true, live(4);
            CHECK(!W.palIn && W.enter.empty(), "a full car: the same");
            W.taken.clear(), W.seats = 3, W.meIn = false, live(4);
            W.meIn = W.raced = true, g_where[kCar] = Vector3{500, 0, 0, 0}, live(3);
            CHECK(W.palIn, "you race off before he's in: he's put in the free seat");
            W.meIn = W.palIn = W.raced = false, W.ownRide = true, live(3);

            // ---- fights
            g_where[kFoe] = g_where[kMe], W.asked.clear(), live(3);
            CHECK(!W.asked[0xF8453B7B0E991B7Bull], "nobody's fighting you: he starts nothing");
            W.partnerHere = true, live(2), W.partnerHere = false;
            W.foeOnMe = true, live(2.4);
            CHECK(W.asked[0xF8453B7B0E991B7Bull] == 1 && logged("told to help (fists)") == 1, "somebody hits you: he helps, with his fists");
            live(3);
            CHECK(W.asked[0xF8453B7B0E991B7Bull] == 1, "once is enough while he's at it");
            W.foeOnMe = W.busy = false, live(3);
            CHECK(W.asked[0xE9500D321E10C3EDull] >= 1 && dist() < 7.f, "over: he comes along again");
            W.asked.clear(), W.foeOnMe = W.ownFight = W.armed = true, live(3);
            CHECK(!W.asked[0xF8453B7B0E991B7Bull] && logged("fights back by themselves (guns)") == 1, "when the game has him fight back by itself, nothing is asked");
            W.foeOnMe = W.ownFight = W.armed = W.busy = false, live(4);
            W.health = 40, live(24);
            CHECK(W.health == 100, "in peace his health comes back");

            // ---- the ped you play is another one
            g_peds[0x7100] = kWoman, g_where[0x7100] = Vector3{402, 0, 0, 0};
            {
                const auto swWas = g_onSwitch;
                g_onSwitch = nullptr, g_playerNow = 0x7100, live(3);
                CHECK(W.joinedTo == 0x7100 && W.buddy, "a character switch, or your ped built again: he's with who you are now");
                g_playerNow = kMe, g_where[kMe] = Vector3{404, 0, 0, 0}, live(3), g_onSwitch = swWas;
                CHECK(W.joinedTo == kMe && W.buddy, "and back");
            }
            g_peds.erase(0x7100);

            // ---- stepping away
            W.asked.clear(), g_fadedOut = true, g_where[kMe] = Vector3{900, 0, 0, 0}, live(4);
            CHECK(pal::peek().out && !W.asked[0x53E25C7ADC65CCAEull], "a black screen (a load, a sleep): he's left alone till it's over");
            g_fadedOut = false, live(5);
            CHECK(dist() < 6.f, "and then he's with you");
            const uint64_t before1 = pal_();
            bodiesFor(kMan2), g_logged.clear(), weatherfix::simMission = 1, live(1);
            CHECK(!pal::peek().out && !g_peds.count(before1) && pal::says().find("the mission") != std::string::npos, "a mission: he's gone from the world (%s)", pal::says().c_str());
            { const int m = g_pedsMade; live(10); CHECK(g_pedsMade == m, "and stays away as long as it lasts"); }
            weatherfix::simMission = 0, W.meIn = true, live(8);
            CHECK(!pal::peek().out, "over, but you're in a car: not yet");
            W.meIn = false, live(3);
            CHECK(pal::peek().out && his(shades) && W.joinedTo == kMe && logged("came in") == 1, "on foot in peace: he's back, as he was saved");
            bodiesFor(kMan2), W.cutscene = true, live(1);
            CHECK(!pal::peek().out && pal::says().find("the scene") != std::string::npos, "a cutscene: the same");
            W.cutscene = false, live(8);
            CHECK(pal::peek().out, "and back after it");

            // ---- the game takes him, or somebody does
            bodiesFor(kMan2), g_peds.erase(pal_()), live(8);
            CHECK(pal::peek().out && logged("the game took") == 1, "the game clears him away: he comes back");
            g_deadPed = pal_(), live(1);
            CHECK(!pal::peek().out && pal::peek().stage == 4 && pal::says().find("is down") != std::string::npos && !W.blip, "killed: he's down, and stays down");
            g_deadPed = 0, bodiesFor(kMan2), live(10);
            CHECK(!pal::peek().out, "not back by himself");
            CHECK(pickRow("Bring " + title + " Back"), "Bring Back is there"); jobs::runPosted(), live(1);
            CHECK(pal::peek().out, "and brings him back");

            // ---- called off while he's on the way; sent home
            const uint64_t out1 = pal_();
            auto ofHim = [&] { return std::count_if(g_peds.begin(), g_peds.end(), [&](const auto& x) { return x.second == kMan2; }); };
            const auto men = ofHim();  // (him, and whoever is left from the tests above)
            bodiesFor(kMan2), pickRow(title), pickRow("Send Them Home"), jobs::runPosted(), live(1);
            CHECK(!pal::peek().out && !g_peds.count(out1) && pal::who().empty() && ofHim() == men - 1, "sent home while he was on the way: nobody of him is left standing (%d %d \"%s\" %zu)", pal::peek().out ? 1 : 0, int(g_peds.count(out1)), pal::who().c_str(), g_peds.size());
            live(10);
            CHECK(!pal::peek().out && pal::who().empty(), "and he doesn't come back by himself");

            // ---- the game started again
            pal::testReset(), friendPage();
            CHECK(rowOf("Bring " + title + " Back") > 0 && drawn("Nobody yet"), "the game started again: nobody comes by themselves, one press brings the last one");
            {   // not on a mission
                weatherfix::simMission = 1;
                const int m = g_pedsMade;
                pickRow(title), jobs::runPosted(), live(1);
                CHECK(g_pedsMade == m && pal::who().empty(), "picked on a mission: told to wait for the end of it");
                weatherfix::simMission = 0;
            }
            bodiesFor(kMan2), pickRow(title), jobs::runPosted(), live(1);
            CHECK(pal::peek().out, "with you once more");
            const uint64_t last = pal_();
            pal::shutdown();
            CHECK(!g_peds.count(last) && !W.buddy, "the menu is unloaded: he goes with it, out of the game's group first");
            pal::testReset();
            CHECK(!W.onHer && game::lead() == 0 && sorted(now()) == sorted(herWas) && bodyshape::bodyText("lucia") == bodyWas && library::undoSteps() == stepsWas && files3() == filesWas, "and through all of it Lucia, her files and her Undo weren't touched (%d, %d, %d, %d)", W.onHer, sorted(now()) == sorted(herWas) ? 1 : 0, int(library::undoSteps() == stepsWas), int(files3() == filesWas));

            CHECK(file(state + "two_looks.json").find(util::fmt("%08X", cHead)) == std::string::npos, "what's kept of Lucia's own look has nothing of his in it");
            // ---- a woman with Lucia, saved the usual way: as Lucia's ped, with a hat on and a slider moved
            {
                const auto had = files("both");
                faces::testWhole(kWoman), jobs::runPosted(), run(6);
                faces::stopHairWatch(), wardrobe::wearHairColour(hat, "Cap"), jobs::runPosted(), run(6);
                while (ui::isOpen() && ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
                if (!ui::isOpen()) key(VK_F3);
                ui::refresh(), frames(3), press("SP Characters", "Save My Character"), jobs::runPosted(), run(3);
                std::string hersFile;
                for (const std::string& f : files("both")) if (std::find(had.begin(), had.end(), f) == had.end()) hersFile = f;
                const std::string text = file(both + hersFile);
                const size_t t0 = text.find("\"name\": \"") + 9;
                const std::string her = hersFile.empty() ? "" : text.substr(t0, text.find('"', t0) - t0);
                CHECK(!her.empty() && text.find("\"ped\"") == std::string::npos, "saved while she's Lucia's ped (\"%s\")", her.c_str());
                faces::forgetSwaps(0), wearlook::testReset(), g_onRespawn(), dressLucia(hers), run(3);
                const std::vector<uint32_t> herNow = now();
                bodiesFor(kWoman), W = World{}, g_logged.clear();
                CHECK(pickRow(her), "she's in the list too"); jobs::runPosted(), live(2);
                CHECK(pal::peek().out && g_peds[pal_()] == kWoman && his(aHead) && his(aUp) && his(cutoffs) && his(hat) && !his(lHead) && W.buddy, "two women: she comes as herself, in what she was saved in, the hat too");
                CHECK(sorted(now()) == sorted(herNow) && !W.onHer, "and Lucia is as she was");
                CHECK(logged("friend: ") >= 3 && logged("0 not on") == 1, "every piece went on");
                pickRow("Send Them Home"), pal::testReset();
                remove((both + hersFile).c_str());
            }
            g_answer = nullptr, pal::simNear = nullptr, metaped::simLookOf = lookWas2, metaped::simBodies.clear(), g_peds.erase(kFoe), g_peds.erase(kPartner);
            remove((state + "friend.ini").c_str());
            while (ui::isOpen() && ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            ui::refresh(), frames(3);
        }
