        // ---- 2.0.0 beta 29 (Hanna, 30 Dec: "just needs to get in cars w us attack if we get attacked", "doesnt need to work in missions or in
        // cutscenes just freeroam"): one of the saved peds as a friend. Part of realped_tests: Lucia is ped 0x1234, `title` a saved ped (kMan2)
        {
            printf("== a friend (2.0.0 beta 29)\n");
            constexpr uint64_t kMe = 0x1234, kPartner = 0x7001, kFoe = 0x7002, kCar = 0xCA01, kGroup = 0x6601;
            struct World {
                bool raced = false, meIn = false, palIn = false, cutscene = false, partnerHere = false, fading = false, buddy = false, blip = false, groupIn = false, ownWay = true, ownRide = true, ownFight = false, seen = false, armed = false, foeOnMe = false, busy = false, pair = false;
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
                case 0x28F0B909D4C23165ull: return r[0] = W.pair, true;                                                       // the two do something together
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
            CHECK(!logged("doing something together"), "nothing the two do together, nothing said");
            W.pair = true, W.asked.clear(), live(20);
            CHECK(logged("the game has you and") == 1 && !W.asked[0xCA847381CFB51BD1ull] && !W.asked[0x8705C177A43BB734ull] && !W.asked[0xE9500D321E10C3EDull], "the game has the two of you hold hands: it's written down once, and he's left alone");
            W.pair = false, live(2);
            CHECK(logged("the game stopped you and") == 1 && !W.asked[0xCA847381CFB51BD1ull], "and when it's over");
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
            bodiesFor(kMan2), g_peds.erase(pal_()), live(12);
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

            // ---- beta 30 (Hanna: "charlottes hair was brown idk if that was right"): a save whose list names a hairstyle and a colour of the
            // Wardrobe's first and has the ones really worn after them. The game only draws a colour once it builds the person as a whole
            {
                const uint32_t shop = wardrobe::testShopHair()[0], pigtails = 0xA226AE63u, green = 0xCAB3FBD3u, pink = 0x88F3B695u, own = 0x3A2A20u, pinkSet = 0x8A2A50u;
                g_fakeCat[shop] = g_fakeCat[pigtails] = kHair, g_fakeCat[green] = g_fakeCat[pink] = kHairColour;
                auto exact = [&](uint32_t it) {
                    metaped::PieceKey k;
                    metaped::pieceKey(game::me(), it, &k, nullptr);
                    return util::fmt("=%08X:%08X:%016llX:%08X:%d", it, g_fakeCat[it], (unsigned long long)k.lo, k.hi, k.gender);
                };
                std::string text = file(both + mine);
                const size_t n0 = text.find("\"name\": \"") + 9, o0 = text.find("\"outfit\": \"") + 11;
                text.insert(text.find('"', o0), "," + exact(pigtails) + "," + exact(pink));
                text.insert(o0, util::fmt("%08X,%08X,", green, shop));
                text.replace(n0, text.find('"', n0) - n0, "Hair Friend");
                std::string hairFile = both + "rp-hairfriend.json";
                if (FILE* o = fopen(hairFile.c_str(), "wb")) fputs(text.c_str(), o), fclose(o);
                uint32_t shown = own, held = 0;
                int builds = 0, mineBuilt = metaped::simRebuilds;
                bool works = true;
                metaped::simRebuildOther = [&](const Ped& p) { if (!works) return false; const auto& d = metaped::simBodies[p.a].defs; return ++builds, shown = std::count(d.begin(), d.end(), uint64_t(pink)) ? pinkSet : own, true; };
                haircolour::simFriendSets = [&](const Ped&, std::vector<uint32_t>* out, uint32_t write) { if (write) held = shown = write; return *out = {shown}, true; };
                bodiesFor(kMan2), W = World{}, g_logged.clear();
                CHECK(pickRow("Hair Friend"), "a save with two kinds of hair in its list"); jobs::runPosted(), live(3);
                CHECK(pal::peek().out && his(pigtails) && his(pink) && !his(shop) && !his(green) && !his(cHair), "the hairstyle and color that were really on, not the ones named first (%d %d %d %d %d)", int(his(pigtails)), int(his(pink)), int(his(shop)), int(his(green)), int(his(cHair)));
                CHECK(builds == 1 && shown == pinkSet && !held && metaped::simRebuilds == mineBuilt, "built once as a whole, so it's drawn (%d); your own builds weren't used", builds);
                CHECK(logged("friend: Hair Friend's hair: ") == 1 && logged("built with it") == 1 && logged("0 not on") == 1, "the log says what hair it is and what it's drawn in");
                CHECK(his(cHead) && his(cTee) && his(shades), "and the rest is as saved");
                pickRow("Send Them Home"), live(1);
                // the game won't build them: the colour the save was seen in is held on the hair instead
                text.insert(text.find("\"outfit\": \"") + 11, "hairdrawn:008A2A50,");
                remove(hairFile.c_str()), hairFile = both + "rp-hairfriend2.json";
                if (FILE* o = fopen(hairFile.c_str(), "wb")) fputs(text.c_str(), o), fclose(o);
                works = false, shown = own, builds = 0, bodiesFor(kMan2), W = World{}, g_logged.clear();
                pickRow("Hair Friend"), jobs::runPosted(), live(3);
                CHECK(pal::peek().out && his(pigtails) && his(pink) && builds == 0 && held == pinkSet, "no build to be had: the color it was saved in is put on the hair (%08X)", held);
                shown = own, live(1);
                CHECK(shown == pinkSet, "and again when the game puts its own back");
                pickRow("Send Them Home"), live(1), pal::testReset();
                metaped::simRebuildOther = nullptr, haircolour::simFriendSets = nullptr;
                remove(hairFile.c_str());
                CHECK(sorted(now()) == sorted(herWas) && !W.onHer && metaped::simRebuilds == mineBuilt, "and nothing of it is Lucia's");
            }
            // ---- beta 30 ("can we add make nearest person a friend?"): somebody in the street
            {
                constexpr uint64_t kBy = 0x7010, kCop = 0x7011, kActor = 0x7012, kDriver = 0x7013;
                std::map<uint64_t, uint32_t> kind = {{kBy, 4}, {kCop, 4}, {kActor, 7}, {kDriver, 4}};
                std::vector<Ped> street;
                const auto before = g_answer;
                const auto near2 = pal::simNear;
                int wander = 0, letgo = 0;
                uint32_t side = util::joaat("CIVFEMALE");
                g_answer = [&](uint64_t n, const std::vector<uint64_t>& a, uint64_t* r) {
                    const uint64_t who = a.empty() ? 0 : a[0];
                    if (n == 0x492847A4521D779Dull) return r[0] = kind.count(who) ? kind[who] : 7, true;
                    if (n == 0x566D8862467FF9E2ull) return r[0] = 1, true;
                    if (n == 0xC2AFEF69CD5E1C47ull) return r[0] = 0, true;
                    if (n == 0x9D26A0FB82422FB7ull) return r[0] = who == kCop ? util::joaat("COP") : who == kMe ? util::joaat("PLAYER") : who == kBy ? side : util::joaat("CIVMALE"), true;
                    if (n == 0x7D62226D37F58B53ull && who == kBy) side = uint32_t(a[2]);
                    if (n == 0xE2DA35F466854298ull && who == kDriver) return r[0] = 1, true;
                    if (n == 0xD8B095E444631F88ull) return ++wander, true;
                    if (n == 0xE9D4698BB68E2D07ull) return ++letgo, true;
                    return before(n, a, r);
                };
                pal::simNear = [&] { std::vector<Ped> v = near2(); v.insert(v.end(), street.begin(), street.end()); return v; };
                for (uint64_t k : {kBy, kCop, kActor, kDriver}) g_peds[k] = kWoman, g_where[k] = Vector3{g_where[kMe].x + 3.f, g_where[kMe].y, 0, 0};
                const std::string kRow = "Make Nearest Person a Friend";
                W = World{}, pal::testReset(), g_logged.clear();
                const int made0 = g_pedsMade;
                friendPage(), frames(40);
                CHECK(rowOf(kRow) > 0 && drawn("Nobody close"), "nobody there: the row says so");
                pickRow(kRow), live(1);
                CHECK(pal::who().empty() && logged("nobody near to ask") == 1, "and nothing happens");
                for (uint64_t k : {kCop, kActor, kDriver}) {
                    street = {Ped{k, 0}}, live(1), pickRow(kRow), live(1);
                    CHECK(pal::who().empty(), "not a policeman on duty, not somebody a script needs, not a driver (%llX)", (unsigned long long)k);
                }
                street.push_back(Ped{kBy, 0}), g_where[kBy].x += 40.f, live(1), pickRow(kRow), live(1);
                CHECK(pal::who().empty(), "nor somebody across the street");
                g_where[kBy].x -= 38.f;
                {
                    metaped::SimBody b;
                    for (uint32_t i : lookOfAny(kWoman, 0)) b.cats.push_back(g_fakeCat[i]), b.defs.push_back(i);
                    b.cats.push_back(g_fakeCat[hat]), b.defs.push_back(hat);  // with a hat of her own on
                    metaped::simBodies[kBy] = b;
                }
                weatherfix::simMission = 1, pickRow(kRow), live(1);
                CHECK(pal::who().empty(), "not on a mission");
                weatherfix::simMission = 0, live(1), pickRow(kRow);
                CHECK(pal::peek().out && pal_() == kBy && pal::peek().stage == 2 && g_pedsMade == made0 && W.buddy && W.joinedTo == kMe && W.groupIn && side == util::joaat("PLAYER"), "a woman next to you: she's your friend on the spot, the very same person");
                CHECK(!pal::who().empty() && !W.onHer, "with a name (\"%s\"), and you're as you were", pal::who().c_str());
                const std::string her = pal::who();
                live(4), jobs::runPosted(), live(6);
                CHECK(his(aHead) && his(hat) && !file(state + "friend_person.json").empty() && logged("read as they are") == 1, "she's read, for later, and wears what she wore");
                g_where[kMe].x += 25.f, live(12);
                CHECK(dist() < 7.f, "she walks with you");
                friendPage();
                CHECK(rowOf(kRow) > 0 && rowOf("Send Them Home") > 0, "the rows");
                // sent home: she walks off, nobody vanishes
                pickRow("Send Them Home"), live(1);
                CHECK(pal::who().empty() && g_peds.count(kBy) && wander == 1 && letgo == 1 && side == util::joaat("CIVFEMALE") && !W.buddy, "sent home: she walks off, out of the group, on her own side again");
                friendPage();
                CHECK(rowOf("Bring " + her + " Back") > 0, "Bring Back has her");
                pickRow("Bring " + her + " Back"), live(1);
                CHECK(pal_() == kBy && g_pedsMade <= made0 + 60 && std::count_if(g_peds.begin(), g_peds.end(), [&](const auto& x) { return x.second == kWoman && x.first == pal_(); }) == 1, "still near: the same person, not a second one of her");
                live(2);
                // a mission: away, and back as herself
                bodiesFor(kWoman), weatherfix::simMission = 1, live(1);
                CHECK(!pal::peek().out && pal::says().find("the mission") != std::string::npos, "a mission: she's away");
                weatherfix::simMission = 0, bodiesFor(kWoman), live(12);
                CHECK(pal::peek().out && pal_() != kBy && g_peds[pal_()] == kWoman && his(aHead) && his(hat), "after it she's back, looking the same, hat and all");
                // sent home from a car that's moving: she gets out when it stops
                wander = letgo = 0, W.meIn = true, live(3);
                CHECK(W.palIn, "she rides along");
                pickRow("Send Them Home"), live(2);
                CHECK(pal::who().empty(), "sent home in the car");
                W.meIn = W.palIn = false, live(2);
                CHECK(wander == 1 && letgo == 1, "out of it, she walks off (%d %d)", wander, letgo);
                // the game started again
                g_peds.erase(kBy), pal::testReset(), friendPage();
                CHECK(rowOf("Bring " + her + " Back") > 0, "after a restart Bring Back still has her");
                bodiesFor(kWoman), pickRow("Bring " + her + " Back"), jobs::runPosted(), live(2);
                CHECK(pal::peek().out && his(aHead) && his(hat), "and brings her, as she looked");
                // a saved ped after her: she walks off, he comes; and Bring Back is his
                wander = 0, bodiesFor(kMan2), pickRow(title), jobs::runPosted(), live(2);
                CHECK(pal::who() == title && his(cHead) && wander == 1, "a saved ped takes her place");
                pickRow("Send Them Home"), live(1), friendPage();
                CHECK(rowOf("Bring " + title + " Back") > 0 && rowOf("Bring " + her + " Back") < 0 && !g_peds.count(pal_()), "and he's the one to bring back");
                CHECK(!W.onHer && sorted(now()) == sorted(herWas) && library::undoSteps() == stepsWas, "Lucia wasn't touched");
                pal::testReset(), remove((state + "friend_person.json").c_str()), remove((state + "friend.ini").c_str());
                g_answer = before, pal::simNear = near2;
                for (uint64_t k : {kBy, kCop, kActor, kDriver}) g_peds.erase(k), metaped::simBodies.erase(k);
            }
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
