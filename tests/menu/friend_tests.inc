        // ---- 2.0.0 beta 29 (Hanna, 30 Dec: "just needs to get in cars w us attack if we get attacked", "doesnt need to work in missions or in
        // cutscenes just freeroam"): one of the saved peds as a friend. Part of realped_tests: Lucia is ped 0x1234, `title` a saved ped (kMan2)
        {
            printf("== a friend (2.0.0 beta 29)\n");
            constexpr uint64_t kMe = 0x1234, kPartner = 0x7001, kFoe = 0x7002, kCar = 0xCA01, kGroup = 0x6601;
            struct World {
                bool raced = false, meIn = false, palIn = false, cutscene = false, partnerHere = false, fading = false, buddy = false, blip = false, groupIn = false, ownWay = true, ownRide = true, ownFight = false, seen = false, armed = false, foeOnMe = false, busy = false;
                int walkStyle = -1, walkTask = 7, styles = 0;    // hand in hand: the style asked for
                bool handsJoin = false, late = false;            // whether the hands meet, and whether he's behind and catching up
                int speedAsks = 0;                               // anything that sets or limits how fast he goes
                uint64_t followed = 0;
                float hisSpeed = 0;
                bool noWalkTask = false, swims = false, getsIn = false;
                float speed = 0;
                uint64_t joinedTo = 0;
                int seats = 3, health = 100, full = 100;
                std::set<int> taken;
                std::map<uint64_t, uint32_t> plays; // who plays which animation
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
                case 0x5ACC207E04945AEFull: if (who == kMe || his) { memcpy(r, who == kMe ? &W.speed : &W.hisSpeed, 4); return true; } break;
                case 0xED6A4B3D621CD89Cull: return r[0] = who == kMe && W.swims, true;
                case 0xA8DDB87144F9D4D4ull: return r[0] = who == kMe && W.getsIn, true;
                case 0xEDD6EAB0ADB4ABC9ull: case 0xCB50C32EB2E09E03ull: W.plays[who] = uint32_t(a[2]); return true;              // an animation set
                case 0xE9500D321E10C3EDull: W.plays.erase(who); return true;
                case 0xA837DD93CB2953EEull: return r[0] = W.plays.count(who) && W.plays[who] == uint32_t(a[2]), true;
                case 0x7F07AEBCA854B5CFull: return r[0] = W.plays.count(who), true;
                case 0x18C6D4AAB7600333ull: W.walkTask = W.noWalkTask ? 7 : 1, W.walkStyle = -1, W.followed = a[2]; return true;   // walk with somebody
                case 0xEA9D86AA43C6E811ull: W.walkStyle = int(a[2]), ++W.styles; return true;
                case 0x79CD772A880E4147ull: return r[0] = uint64_t(a[2] == 60 ? W.walkTask : 7), true;
                case 0xA44F6468DBED263Full: { const Vector3 v{0, 1, 0, 0}; return memcpy(r, &v, sizeof v), true; }                 // facing along y
                case 0xF9862919B940D57Eull: case 0x966C42A658E1B4E8ull: case 0xBD882D146BFE0D2Dull: case 0x5AF5C62EF7A407F0ull: ++W.speedAsks; return r[0] = 0, true;  // the gait for a speed, its least and most, the rate of the steps
                case 0xBF1794B1E83F8039ull: {                                                                                  // where a hand is
                    if (who != kMe && !his) break;
                    Vector3 v = g_where[who];
                    const bool holds = W.handsJoin && W.walkStyle == 4;
                    if (holds) v = g_where[kMe], v.x -= 0.3f;
                    else v.x += who == kMe ? 0.3f : -0.3f, v.z -= who == kMe ? 0.f : 0.4f;
                    return memcpy(r, &v, sizeof v), true;
                }
                case 0xD3651963B68394E5ull: { Vector3 v; memcpy(&v, &a[2], sizeof v); const Vector3& m = g_where[who]; v.x -= m.x, v.y -= m.y, v.z -= m.z; return memcpy(r, &v, sizeof v), true; }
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
            // For Your Friend: into the folder a save is in, and onto its row (beta 32)
            auto savedRow = [&](bool outfit, const std::string& l) {
                for (const char* in : {"Jason", "Lucia", "Peds"}) {
                    friendPage(), ui::push(outfit ? library::friendOutfits() : library::friendCharacters()), ui::refresh(), frames(3);
                    const int at = rowOf(in);
                    if (at < 0) continue;
                    ui::select(at), key(VK_RETURN), frames(2);
                    if (const int row = rowOf(l); row >= 0) return ui::select(row), row;
                }
                return -1;
            };
            auto pickSaved = [&](const std::string& l) { const bool there = savedRow(false, l) >= 0; if (there) key(VK_RETURN); return there; };
            auto wearSaved = [&](const std::string& l) { const bool there = savedRow(true, l) >= 0; if (there) key(VK_RETURN), jobs::runPosted(); return there; };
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
            CHECK(rowOf("Your Saved Looks") > 0 || rowOf("SP Characters") > 0, "and the way to the saved ones");
            CHECK(rowOf("Send Them Home") < 0 && rowOf("Animation") < 0 && rowOf("Pose") < 0 && rowOf("Hold Hands") < 0, "nothing to ask of nobody");
            CHECK(savedRow(false, title) >= 0 && page().title == "Peds", "the saved ped is there to pick (\"%s\"), with the Peds", title.c_str());
            friendPage();
            CHECK(page().items[0].badge == ui::Badge::Early && (drawn("Early beta") || drawn("EARLY BETA")), "and it says it's an early beta");

            // ---- he comes
            bodiesFor(kMan2), W = World{}, g_logged.clear();
            CHECK(pickSaved(title), "picked");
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
            // ---- hand in hand (beta 33): one way, and at your pace
            {
                auto walk = [&](double secs) {  // you walk along y at W.speed, and he at yours beside you; behind you he comes up faster (1 Jan 2027's log: 1.89 m/s)
                    double t = g_simTime;
                    for (const double until = g_simTime + secs; g_simTime < until;) {
                        frame();
                        const float dt = float(g_simTime - t);
                        t = g_simTime;
                        const float behind = g_where[kMe].y - g_where[pal_()].y;
                        W.late = W.late ? behind > 0.02f : behind > 0.5f;
                        W.hisSpeed = W.late ? std::max(1.89f, W.speed + 0.5f) : W.speed < 0.1f ? 0 : W.speed;
                        g_where[pal_()].y += (W.hisSpeed - W.speed) * dt, g_where[pal_()].x = g_where[kMe].x - 0.6f;
                        pal::tick(g_simTime), jobs::runPosted();
                    }
                };
                auto lag = [&] { return g_where[kMe].y - g_where[pal_()].y; };
                constexpr uint64_t kWalk = 0x18C6D4AAB7600333ull, kClear = 0xE9500D321E10C3EDull;
                auto hands = [&](bool join) { W.handsJoin = join, W.walkTask = 7, W.walkStyle = -1, W.styles = 0, W.speedAsks = 0, W.late = false, W.asked.clear(), g_logged.clear(), pal::testForgetSaid(), g_where[pal_()] = g_where[kMe]; };
                walk(2);
                CHECK(!W.styles && !W.asked[kWalk] && !W.speedAsks && !logged("hand"), "nothing of it runs before Hold Hands is picked");
                friendPage();
                CHECK(rowOf("Hold Hands") > 0 && rowOf("Let Go") < 0 && page().items[rowOf("Hold Hands")].badge == ui::Badge::Early, "the row is there, as an early beta");
                hands(false), W.speed = 1.2f;
                CHECK(pickRow("Hold Hands") && W.asked[kWalk] == 1 && W.followed == kMe && logged("m tall") == 1, "one press: he's told to follow you, at your side");
                walk(3);
                CHECK(W.walkStyle == 4 && W.styles == 1, "holding hands");
                W.handsJoin = true, walk(3);
                CHECK(logged("holds your hand (") == 1, "the hands meet while you walk: the log says so");
                friendPage();
                CHECK(rowOf("Let Go") > 0 && rowOf("Hold Hands") < 0, "the row lets go");
                walk(10);
                CHECK(logged("faster than you 0% of the time to catch up and 0% beside you; hands together 100%") >= 1, "he keeps your pace: the log says he was never faster");
                // 2.0.2 beta 4 (Hanna, 1 Jan 2027: "the friend keeps going faster still this should never happen"): you stop, turn and set off again, and he's
                // left behind. He comes up to you, and from then on it's your pace. Until now that set off a pace of ours that never went off again
                W.speed = 0, walk(2), g_where[pal_()].y -= 1.2f, W.handsJoin = false, W.speed = 0.83f, walk(3.5), W.handsJoin = true, walk(2);
                CHECK(logged("doesn't hold your hand any more") == 1 && logged("holds your hand (") == 2 && logged("degrees turned just now") == 3, "left behind: the hands come apart, and join again once he's there (%d %d)", logged("any more"), logged("holds your hand ("));
                CHECK(!W.speedAsks, "nothing of ours touches his speed for it");
                CHECK(logged("wasn't at your speed for") >= 1 && logged("m behind you when it began, hands apart, you had walked for") == 1, "and the log has both speeds of it (%d)", logged("wasn't at your speed for"));
                walk(13);
                CHECK(logged("faster than you 0% of the time to catch up") < logged("friend: pace: you"), "the log says he was faster, and that it was to catch up");
                g_logged.clear();
                for (const float v : {0.8f, 1.2f, 1.65f, 2.1f, 2.4f, 1.3f}) {
                    W.speed = v, walk(8);
                    CHECK(std::fabs(W.hisSpeed - v) < 0.01f && std::fabs(lag()) < 0.1f && !W.speedAsks && !logged("wasn't at your speed for"), "you go %.1f m/s: he goes %.2f, and ours stays out of it", v, W.hisSpeed);
                }
                CHECK(logged("friend: pace: you") >= 5 && logged("0% beside you") == logged("friend: pace: you") && !logged("any more") && W.asked[kWalk] == 1, "the log has both speeds, never faster beside you, and the hands held all along (%d %d)", logged("friend: pace: you"), logged("0% beside you"));
                W.speed = 0, walk(3);
                CHECK(W.hisSpeed == 0 && !logged("any more"), "you stand: he stops the game's own way, still holding");
                // running
                W.speed = 5, walk(1.5);
                CHECK(W.walkStyle == 1, "you run: hands free, and he runs his own way");
                g_where[pal_()] = g_where[kMe], W.speed = 1.4f, walk(4);
                CHECK(W.walkStyle == 4 && W.asked[kWalk] == 1, "you walk again: he takes your hand, at your pace");
                CHECK(!W.asked[0xCA847381CFB51BD1ull] && !W.asked[0x8705C177A43BB734ull] && !W.asked[0x53E25C7ADC65CCAEull] && !W.asked[kClear], "and nothing gets in the walk's way");
                W.asked.clear();
                CHECK(pickRow("Let Go") && W.asked[kClear] == 1 && logged("hands let go (you let go)") == 1 && !W.speedAsks, "let go: the task is taken off him, and in all that time nothing was ever asked about his speed");
                const int styles = W.styles;
                walk(4), g_where[pal_()] = g_where[kMe], walk(4);
                CHECK(W.styles == styles && !W.asked[kWalk] && !W.speedAsks && W.asked[kClear] == 1 && W.buddy, "and it's as before: the game's own way, in your group");
                // the hands don't meet, or the game gives it up by itself
                hands(false), W.speed = 1.2f, pickRow("Hold Hands"), walk(30);
                CHECK(W.asked[kWalk] == 1 && W.styles >= 5 && W.styles <= 9 && !logged("let go") && !logged("holds your") && logged("hands together 0% of the time") >= 2, "the hands don't meet: the style is asked for again now and then, nothing is given up (%d)", W.styles);
                W.walkTask = 7, walk(4);
                CHECK(W.asked[kWalk] == 2 && logged("it wasn't running") == 1, "the game drops it: asked for once more");
                pickRow("Let Go");
                CHECK(logged("walk: ") == 1 && logged("hands together 0% of it") == 1, "and the log doesn't claim more than it saw");
                hands(true), W.speed = 1.2f, pickRow("Hold Hands"), walk(6), W.handsJoin = false, walk(3);
                CHECK(logged("doesn't hold your hand any more") == 1, "the hold slips: the log says so");
                W.handsJoin = true, walk(3);
                CHECK(logged("holds your hand (") == 2, "they hold again, and the log says that (%d, %.2f m behind)", logged("holds your hand ("), lag());
                pickRow("Let Go");
                hands(true), W.noWalkTask = true, pickRow("Hold Hands"), walk(20), W.noWalkTask = false;
                CHECK(W.asked[kWalk] == 3 && !W.styles && logged("doesn't keep to it") == 1, "a game that never starts it: three times, then it says so");
                friendPage();
                CHECK(rowOf("Hold Hands") > 0, "and the row is back");
                // what ends it
                auto holding = [&] { hands(true), W.speed = 1.2f, pickRow("Hold Hands"), walk(4); return logged("holds your hand (") == 1; };
                CHECK(holding(), "hand in hand"); W.getsIn = true, walk(0.2), W.getsIn = false;
                CHECK(logged("hands let go (a car)") == 1, "a car: let go");
                CHECK(holding(), "hand in hand"); W.swims = true, walk(0.2), W.swims = false;
                CHECK(logged("hands let go (water)") == 1, "water: let go");
                CHECK(holding(), "hand in hand"); W.foeOnMe = true, walk(1.5);
                CHECK(logged("hands let go (a fight)") == 1 && W.asked[0xF8453B7B0E991B7Bull] == 0, "a fight: let go");
                walk(3);
                CHECK(W.asked[0xF8453B7B0E991B7Bull] == 1, "and he helps as always");
                g_logged.clear(), pickRow("Hold Hands"), walk(1);
                CHECK(!logged("asked for"), "not in a fight");
                W.foeOnMe = false, W.busy = false, walk(18);
                CHECK(holding(), "hand in hand"); g_where[pal_()].x += 40.f, frame(), pal::tick(g_simTime);
                CHECK(logged("hands let go (too far apart)") == 1, "too far apart: let go");
                CHECK(!W.onHer && sorted(now()) == sorted(herWas) && files3() == filesWas, "Lucia's look and every file are as they were");
                hands(false), W.speed = 0, g_where[kMe] = Vector3{25, 0, 0, 0}, live(4);
            }
            // ---- a pose or an animation on him, from the Friend page (beta 32)
            {
                constexpr uint32_t kRock = 0x6BDDE801u, kTwerk = 0xF9532E23u;  // for both, and for women only
                constexpr uint64_t kStill = 0x126CE6A66E641EC1ull, kClear = 0xE9500D321E10C3EDull;
                live(6);
                const int herWasOn = W.onHer;
                auto go = [&](const std::string& link) { friendPage(); const int l = rowOf(link); if (l < 0) return false; return ui::select(l), key(VK_RETURN), frames(2), true; };
                auto on = [&](const std::string& row) { const int at = rowOf(row); if (at >= 0) ui::select(at), key(VK_RETURN), frames(2); return at >= 0; };
                auto dance = [&](uint32_t which, bool both) {
                    int group = 0;
                    std::string name;
                    if (!director::animation(which, &group, &name) || !go("Animation")) return false;
                    if (both) ui::select(rowOf("Who")), key(VK_RIGHT), frames(2);
                    return on("Dance") && rowOf(name) >= 0 && (ui::select(rowOf(name)), key(VK_RETURN), jobs::runPosted(), true);
                };
                auto stop = [&] { return go("Animation") && on("Stop Animation"); };
                const uint64_t p = pal_();
                friendPage();
                CHECK(rowOf("Animation") > 0 && rowOf("Pose") > 0, "Animation and Pose are on his page");
                go("Animation");
                const auto whom = [&]() -> const ui::Item& { return page().items[std::max(0, rowOf("Who"))]; };
                CHECK(rowOf("Who") >= 0 && whom().opts == std::vector<std::string>({title, "Both of You"}), "on him, or on both of you (%d of %s, %zu)", rowOf("Who"), page().title.c_str(), whom().opts.size());
                W.asked.clear(), W.plays.clear(), g_logged.clear();
                CHECK(dance(kRock, false) && W.plays.count(p) && W.plays[p] == kRock && !W.plays.count(kMe), "a dance on him, not on you");
                CHECK(W.asked[kStill] == 1 && logged("stays put for the Director") == 1, "he stays where he is for it");
                W.asked.clear();
                for (double until = g_simTime + 12; g_simTime < until;) frame(), pal::tick(g_simTime), jobs::runPosted();
                CHECK(W.plays[p] == kRock && !W.asked[kClear] && !W.asked[0xCA847381CFB51BD1ull] && !W.asked[0x8705C177A43BB734ull] && !W.asked[0x53E25C7ADC65CCAEull], "and is left alone (%08X %d %d %d %d)", W.plays[p], W.asked[kClear], W.asked[0xCA847381CFB51BD1ull], W.asked[0x8705C177A43BB734ull], W.asked[0x53E25C7ADC65CCAEull]);
                g_logged.clear();
                CHECK(stop() && !W.plays.count(p) && !W.asked[kStill] && logged("is out of their pose") == 1, "Stop Animation: he comes along again (%d %d %d)", int(W.plays.count(p)), W.asked[kStill], logged("is out of their pose"));
                CHECK(W.onHer == herWasOn, "nothing of it was asked of you");
                CHECK(dance(kRock, true) && W.plays[p] == kRock && W.plays[kMe] == kRock, "one press, you both dance");
                CHECK(go("Animation") && whom().i && *whom().i == 0, "the next time it's him alone again");
                ui::select(rowOf("Who")), key(VK_RIGHT), frames(2);
                CHECK(on("Stop Animation") && W.plays.empty(), "and both stop");
                g_logged.clear();
                CHECK(dance(kTwerk, true) && !W.plays.count(p) && W.plays[kMe] == kTwerk && !logged("stays put"), "one for women only: on you, and he isn't held up by it");
                go("Animation"), ui::select(rowOf("Who")), key(VK_RIGHT), frames(2), on("Stop Animation");
                // what ends it
                g_logged.clear(), dance(kRock, false);
                g_where[kMe].x += 14.f, live(1);
                CHECK(logged("is out of their pose (you walked off)") == 1 && !W.plays.count(p), "you walk off: he comes along");
                live(6), g_logged.clear(), dance(kRock, false), W.foeOnMe = true, live(1);
                CHECK(logged("is out of their pose (a fight)") == 1 && !W.plays.count(p), "a fight: he's with you");
                live(3);
                CHECK(W.busy, "and helps");
                W.foeOnMe = false, W.busy = false, live(18), g_logged.clear();
                dance(kRock, false), W.meIn = true, live(3);
                CHECK(logged("is out of their pose (a car)") == 1 && !W.plays.count(p) && W.palIn, "a car: he gets in");
                dance(kRock, false);
                CHECK(!W.plays.count(p), "not in the car");
                W.meIn = false, live(3), W.palIn = false, live(3);
                // he's no part of the scene, and the scene's rows don't mean him
                go("Pose");
                CHECK(rowOf("My Poses") > 0 && rowOf("Copy This Pose to Everyone") < 0, "the Pose page is for him");
                g_logged.clear();
                for (const char* row : {"Remove This Person", "Remove Everyone"}) {
                    dance(kRock, false);
                    while (ui::isOpen() && ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
                    ui::push(director::page()), ui::refresh(), frames(3);
                    const auto& who = page().items[rowOf("Who")];
                    CHECK(*who.i == 0 && std::find(who.opts.begin(), who.opts.end(), title) == who.opts.end(), "the Director itself is back on you, and he isn't in its list");
                    ui::select(rowOf(row)), key(VK_RETURN), frames(2);
                    CHECK(pal_() == p && pal::peek().stage == 2, "%s leaves him alone", row);
                    stop();
                }
                CHECK(files3() == filesWas, "nothing of Lucia's changed");
                W.onHer = herWasOn;
                W.asked.clear(), W.plays.clear(), pal::testForgetSaid(), g_where[kMe] = Vector3{25, 0, 0, 0}, live(6);
            }
            // ---- handing him what you hold, and Give's own three (beta 33: "add feature to give drinks or items? vanilla way if possible")
            {
                constexpr uint64_t kMay = 0xAE3B9966F92561B0ull, kCan = 0x1D6795A831C2BBC8ull, kHand = 0x4FC294013F87E677ull, kClear = 0xE9500D321E10C3EDull, kCup = 0x7E57ull, kFollow = 0xCA847381CFB51BD1ull;
                const auto before = g_answer;
                const uint64_t p = pal_();
                uint64_t holder = kMe;              // who has the cup, 0 nobody
                bool may = true, one = true, two = false, gun = false, takes = true, begins = true, named = true;
                int works = 1, task = 7, hers = 0;
                std::vector<int> kinds;
                g_peds[kCup] = kMan;                // (a thing that's there)
                g_answer = [&](uint64_t n, const std::vector<uint64_t>& a, uint64_t* r) {
                    const uint64_t who = a.empty() ? 0 : a[0];
                    if (n == kMay) return r[0] = may && who == kMe && a[2] == p, true;
                    if (n == kCan) return r[0] = who == kMe && a[2] == p && holder == kMe && (a[4] == 1 ? one : two), true;
                    if (n == kHand) { if (who != kMe || a[2] != p) return true; kinds.push_back(int(a[4])), task = begins ? 1 : 7; if (takes && begins && int(a[4]) == works) holder = p, task = 7; return true; }
                    if (n == 0x79CD772A880E4147ull && who == kMe && a[2] == 49) return r[0] = uint64_t(task), true;
                    if (n == 0x0742F4121381B7F0ull) return r[0] = named && who && who == holder, true;
                    if (n == 0x442FF77C7FBBDA3Bull) return r[0] = named && who && who == holder ? 0xBEEFu : 0u, true;
                    if (n == 0x58EB2497FA5FEFF1ull) return r[0] = who && who == holder ? kCup : 0, true;
                    if (n == 0x6B68FAC1EAB5C3ADull) return r[0] = who == kCup && a[2] == holder, true;
                    if (n == 0x390A1492955C235Dull) return r[0] = who == holder ? 0xD1u : 0u, true;
                    if (n == 0xF5C1568E3496F097ull && who == kMe) return r[0] = gun, true;
                    if (n == kClear && who == kMe) return ++hers, true;
                    return before(n, a, r);
                };
                auto giveRow = [&](const char* row) { friendPage(); const int g = rowOf("Give"); if (g < 0) return false; ui::select(g), key(VK_RETURN), frames(2); const int at = rowOf(row); if (at < 0) return false; ui::select(at), key(VK_RETURN), jobs::runPosted(); return true; };
                auto fresh = [&] { holder = kMe, may = one = takes = begins = named = true, two = gun = false, works = 1, task = 7, kinds.clear(), g_logged.clear(), W.asked.clear(), pal::testForgetSaid(); g_where[p] = g_where[kMe], g_where[p].x -= 1.2f; };
                const char* kHeld = "What You're Holding";
                fresh(), live(3);
                CHECK(kinds.empty() && !logged("Give"), "nothing of it runs before it's picked");
                friendPage();
                CHECK(rowOf("Give") > 0 && page().items[rowOf("Give")].badge == ui::Badge::Early, "Give is on his page, as an early beta");
                const int onHer = W.onHer;
                CHECK(giveRow(kHeld) && kinds == std::vector<int>({1}) && holder == p, "what you hold goes to him with the game's own call, once");
                live(0.5);
                CHECK(logged("took it after") == 1 && logged("the very thing you held") == 1, "and the log says it's in his hand");
                W.asked.clear(), live(20);
                CHECK(!W.asked[kClear] && !W.asked[kFollow] && !W.asked[0x8705C177A43BB734ull] && !W.asked[0x53E25C7ADC65CCAEull] && kinds.size() == 1, "he's left alone with it");
                holder = 0, live(2);
                CHECK(logged("their hands are empty again") == 1, "done with it: over");
                g_where[kMe].x += 25.f, live(12);
                CHECK(dist() < 7.f, "and he comes along again (%.1f m)", dist());

                fresh(), named = false, giveRow(kHeld), live(0.5);
                CHECK(kinds.size() == 1 && !logged("took it after"), "something the game doesn't name to us: still asked for");
                live(6);
                CHECK(logged("didn't take it") >= 1, "and when it can't be seen in his hand, the log doesn't say he took it");
                fresh(), one = false, two = true, works = 2, giveRow(kHeld), live(0.5);
                CHECK(kinds == std::vector<int>({2}) && logged("took it after") == 1, "the game's other kind, when that's the one it has");
                holder = 0, live(2);
                fresh(), begins = false, two = true, giveRow(kHeld), live(5);
                CHECK(kinds == std::vector<int>({1, 2}), "the first never begins: the second is tried (%zu)", kinds.size());
                live(6);
                CHECK(kinds.size() == 2 && logged("they didn't take it") == 1 && holder == kMe && !hers, "neither does: it stops there, and you still have it");
                fresh(), takes = false, giveRow(kHeld), live(8);
                CHECK(kinds.size() == 1 && !logged("didn't take it") && !hers, "it began: it gets its time");
                live(6);
                CHECK(kinds.size() == 1 && logged("didn't take it in") == 1 && hers == 1, "it never ends: you aren't held up by it, and it isn't asked again");
                hers = 0;

                // what it isn't asked for
                fresh(), holder = 0, giveRow(kHeld), live(1);
                CHECK(kinds.empty() && !W.asked[kClear], "empty hands: nothing is asked");
                fresh(), gun = true, giveRow(kHeld), live(1);
                CHECK(kinds.empty() && !logged("Give:"), "a gun: not that");
                fresh(), may = false, giveRow(kHeld), live(1);
                CHECK(kinds.empty() && logged("you may NOT") == 1, "the game says no: it isn't asked anyway");
                fresh(), one = false, giveRow(kHeld), live(1);
                CHECK(kinds.empty(), "nor when it doesn't hand such a thing over");
                fresh(), g_where[kFoe] = g_where[kMe], W.foeOnMe = true, live(1), giveRow(kHeld);
                CHECK(kinds.empty() && !logged("Give:"), "not in a fight");
                W.foeOnMe = W.busy = false, live(18);
                // what ends it
                fresh(), giveRow(kHeld), live(1), g_where[kMe].x += 12.f, live(0.5);
                CHECK(logged("giving is over (you walked off)") == 1 && !W.asked[kClear], "you walk off: over, and what he holds stays with him");
                live(8), fresh(), giveRow(kHeld), live(1), W.meIn = true, live(3);
                CHECK(logged("giving is over (a car)") == 1 && W.palIn, "a car: he gets in");
                W.meIn = false, live(3), W.palIn = false, live(3);
                fresh(), giveRow(kHeld), live(1), g_where[kFoe] = g_where[kMe], W.foeOnMe = true, live(2);
                CHECK(logged("giving is over (a fight)") == 1 && W.asked[0xF8453B7B0E991B7Bull] >= 1, "a fight: he helps");
                W.foeOnMe = W.busy = false, holder = 0, live(18);
                CHECK(W.onHer == onHer && !hers, "and nothing else was asked of you");

                // empty hands: he gets one out himself
                for (const auto& [row, set] : std::initializer_list<std::pair<const char*, uint32_t>>{{"A Drink", 0x68AA60CBu}, {"A Sandwich", 0xA399EA23u}, {"A Cigarette", 0x53C5566Fu}}) {
                    int group = 0;
                    std::string label;
                    CHECK(director::animation(set, &group, &label) && label.find("(Female, Male)") != std::string::npos, "%s is one of the game's, for women and men (%s)", row, label.c_str());
                    fresh(), holder = 0, W.plays.clear();
                    CHECK(giveRow(row) && W.plays.count(p) && W.plays[p] == set && !W.plays.count(kMe) && kinds.empty(), "%s: on him, not on you", row);
                    live(30);
                    CHECK(W.plays.count(p) == 1, "he has a while for it");
                    live(12);
                    CHECK(!W.plays.count(p) && logged("finished what they had") == 1, "then he comes along again");
                }
                fresh(), holder = 0, giveRow("A Drink"), live(2);
                {   // an animation picked meanwhile stays
                    int group = 0;
                    std::string label;
                    director::animation(0x6BDDE801u, &group, &label);
                    friendPage(), ui::select(rowOf("Animation")), key(VK_RETURN), frames(2), ui::select(rowOf("Dance")), key(VK_RETURN), frames(2), ui::select(rowOf(label)), key(VK_RETURN), jobs::runPosted();
                    live(45);
                    CHECK(W.plays.count(p) && W.plays[p] == 0x6BDDE801u, "an animation picked after it stays on until you stop it");
                    friendPage(), ui::select(rowOf("Animation")), key(VK_RETURN), frames(2), ui::select(rowOf("Stop Animation")), key(VK_RETURN), frames(2);
                }
                CHECK(sorted(now()) == sorted(herWas) && files3() == filesWas && library::undoSteps() == stepsWas, "Lucia's look and every file are as they were");
                {
                    const bool old = !omui::newMenu();
                    if (old) omui::useNewMenu(true), frames(2);
                    friendPage(), ui::select(rowOf("Give")), frames(4), capture("f8-friend-give"), key(VK_RETURN), frames(4), capture("f9-give");
                    CHECK(drawn(kHeld) && drawn("A Drink"), "the page in the new menu");
                    if (old) omui::useNewMenu(false), frames(2);
                }
                g_peds.erase(kCup), g_answer = before;
                W.onHer = onHer, W.asked.clear(), W.plays.clear(), pal::testForgetSaid(), g_where[kMe] = Vector3{25, 0, 0, 0}, live(6);
            }
            // ---- a saved outfit on him (beta 32: "like put on x outfit on friend")
            {
                const std::string outs = g_root + "mods/SolaceVI/library/outfits/";
                auto outfit = [&](const char* f, const char* n, const char* who, const std::string& list) {
                    if (FILE* o = fopen((outs + f).c_str(), "wb")) fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"%s\",\"outfit\":\"%s\",\"created\":1766000000}\n", n, who, list.c_str()), fclose(o);
                };
                outfit("pal-his.json", "Pal Outfit", "jason", "only:clothes," + tokens({hat, mPants}));
                outfit("pal-hers.json", "Pal Dress", "lucia", "only:clothes," + tokens({tank, jeans}));
                CHECK(savedRow(true, "Pal Outfit") >= 0 && savedRow(true, "Pal Dress") >= 0 && page().items[rowOf("Pal Dress")].value() == "Made for a woman", "the outfits are there, and a woman's says so");
                g_logged.clear(), W.asked.clear();
                CHECK(wearSaved("Pal Outfit") && his(hat) && his(mPants) && !his(cTee) && !his(cPants), "one of his size: on him, in place of what he wore (%d %d %d %d)", int(his(hat)), int(his(mPants)), int(his(cTee)), int(his(cPants)));
                CHECK(his(cHead) && his(cHair) && logged("hair as it was") == 1, "his face and his hair stay");
                CHECK(pal::strip()[0].second == "Pal Outfit" && pal::wears("pal-his.json"), "and the page says what he has on");
                CHECK(wearSaved("Pal Dress") && his(hat) && !his(tank), "a woman's doesn't go on him");
                {   // in the new menu: the two side by side, as My Looks
                    const bool old = !omui::newMenu();
                    if (old) omui::useNewMenu(true), frames(2);
                    friendPage(), capture("f1-friend");
                    ui::select(rowOf("Your Saved Looks")), key(VK_RETURN), frames(4), capture("f2-outfits");
                    CHECK(page().image == "friend_outfits" && drawn("Tab") && drawn("Outfits") && drawn("Characters") && drawn("Pal Outfit"), "Your Saved Looks: Outfits and Characters behind LB and RB, and what he wears");
                    key(VK_TAB), frames(4), capture("f3-characters");
                    CHECK(page().image == "friend_both" && rowOf("Peds") >= 0, "RB, or Tab: Characters");
                    ui::select(rowOf("Peds")), key(VK_RETURN), frames(4), capture("f4-peds");
                    savedRow(true, "Pal Dress"), frames(4), capture("f5-outfits-of");
                    friendPage(), ui::select(rowOf("Animation")), key(VK_RETURN), frames(4), capture("f6-animation");
                    friendPage(), ui::select(rowOf("Pose")), key(VK_RETURN), frames(4), capture("f7-pose");
                    if (old) omui::useNewMenu(false), frames(2);
                }
                bodiesFor(kMan2), weatherfix::simMission = 1, live(1), weatherfix::simMission = 0, live(8);
                CHECK(pal::peek().out && his(hat) && his(mPants) && !his(cTee) && his(cHead), "after a mission he's back with it on");
                friendPage(), ui::push(library::friendOutfits()), ui::refresh(), frames(2);
                ui::select(rowOf("Their Own Clothes")), key(VK_RETURN), jobs::runPosted();
                CHECK(his(cTee) && his(cPants) && his(shades) && !his(hat) && pal::wears(""), "Their Own Clothes: as he was saved (%d %d %d %d)", int(his(cTee)), int(his(cPants)), int(his(shades)), int(his(hat)));
                CHECK(!W.onHer && sorted(now()) == sorted(herWas) && library::undoSteps() == stepsWas && files3() == filesWas, "Lucia, her clothes, her Undo and the saved ped are as they were (%d %d %zu %zu %d)", W.onHer, int(sorted(now()) == sorted(herWas)), library::undoSteps(), stepsWas, int(files3() == filesWas));
                remove((outs + "pal-his.json").c_str()), remove((outs + "pal-hers.json").c_str());
            }
            // ---- single clothes, and his next look (2.0.2, Jamie Cross: a friend is out of the Director's scene, so nothing there dressed them)
            {
                const uint64_t p = pal_();
                auto dressRow = [&](const std::string& l) { friendPage(); const int r = rowOf(l); if (r >= 0) ui::select(r), key(VK_RETURN), frames(2), jobs::runPosted(); return r >= 0; };
                const auto own = [&] { friendPage(), ui::push(library::friendOutfits()), ui::refresh(), frames(2), ui::select(rowOf("Their Own Clothes")), key(VK_RETURN), jobs::runPosted(); };
                CHECK(pal::strip()[0].second == "Their own clothes" && dressRow("Clothing") && ui::currentMenu() == wardrobe::pedClothesPage(), "Clothing is on his page, and opens the clothing lists");
                CHECK(wardrobe::testPedTarget() == p, "for him");
                live(3);
                CHECK(pal::strip()[0].second == "Their own clothes" && pal::wears(""), "only looked at: still his own clothes");
                wardrobe::testPedWear(Ped{p, 0}, hat), jobs::runPosted(), live(2);
                CHECK(his(hat) && his(cTee) && his(cPants) && his(cHead) && his(cHair), "a hat picked there: on him, and the rest stays (%d %d %d %d %d)", int(his(hat)), int(his(cTee)), int(his(cPants)), int(his(cHead)), int(his(cHair)));
                CHECK(pal::strip()[0].second == "Clothes you picked" && !pal::wears(""), "and his page says so (%s)", pal::strip()[0].second.c_str());
                wardrobe::testPedTakeOff(Ped{p, 0}, shades), jobs::runPosted(), live(2);
                CHECK(!his(shades) && his(hat), "his shades off");
                {
                    const bool old = !omui::newMenu();
                    if (old) omui::useNewMenu(true), frames(2);
                    friendPage(), capture("f10-friend-clothing"), dressRow("Clothing"), frames(4), capture("f11-friend-clothing-lists");
                    if (old) omui::useNewMenu(false), frames(2);
                }
                bodiesFor(kMan2), weatherfix::simMission = 1, live(1), weatherfix::simMission = 0, live(8);
                CHECK(pal::peek().out && pal_() != p && his(hat) && his(cTee) && !his(shades) && his(cHead), "after a mission he's back in them (%d %d %d %d)", int(his(hat)), int(his(cTee)), int(his(shades)), int(his(cHead)));
                own();
                CHECK(!his(hat) && his(shades) && his(cTee) && pal::wears(""), "Their Own Clothes: as he was saved");
                live(3);
                CHECK(pal::wears(""), "and that isn't taken for a pick of yours");
                // his model's other look has the hat and other pants
                const auto was = looks::simDress;
                const int made = g_pedsMade;
                looks::simDress = [&](const Ped& q, int look) {
                    const auto b = metaped::simBodies.find(q.a);
                    if (b == metaped::simBodies.end()) return was(q, look);
                    b->second.cats.clear(), b->second.defs.clear();
                    for (uint32_t i : look == 1 ? std::vector<uint32_t>{cHead, cEyes, cUp, cLow, hat, mPants} : lookOfAny(kMan2, 0)) b->second.cats.push_back(g_fakeCat[i]), b->second.defs.push_back(i);
                };
                const uint64_t q = pal_();
                bodiesFor(kMan2);
                CHECK(dressRow("Next Look"), "Next Look is there");
                live(2);
                CHECK(pal_() == q && pal::strip()[0].second == "Look 1" && his(cTee) && his(cPants) && !his(shades), "first the one he was made in, without the shades he was saved with");
                bodiesFor(kMan2), dressRow("Next Look"), live(2);
                CHECK(pal_() == q && his(hat) && his(mPants) && !his(cTee) && !his(cPants) && his(cHead) && his(cHair), "his next look's clothes on him, his own face and hair (%d %d %d %d %d %d)", int(his(hat)), int(his(mPants)), int(his(cTee)), int(his(cPants)), int(his(cHead)), int(his(cHair)));
                CHECK(pal::strip()[0].second == "Look 2" && g_pedsMade > made, "and his page says which (%s)", pal::strip()[0].second.c_str());
                bodiesFor(kMan2), weatherfix::simMission = 1, live(1), weatherfix::simMission = 0, live(8);
                CHECK(pal::peek().out && his(hat) && his(mPants) && !his(cTee), "after a mission he's back in it");
                looks::simLooks[kMan2] = 1;
                bodiesFor(kMan2), dressRow("Next Look"), live(1), dressRow("Next Look"), live(1);
                CHECK(his(cHead) && pal::peek().out, "somebody with one look: nothing goes wrong");
                looks::simLooks[kMan2] = 2, looks::simDress = was, own();
                CHECK(his(cTee) && his(shades) && pal::wears(""), "and his own clothes again");
                CHECK(!W.onHer && sorted(now()) == sorted(herWas) && library::undoSteps() == stepsWas && files3() == filesWas, "Lucia, her Undo and every save are as they were (%d %d %d %d)", W.onHer, int(sorted(now()) == sorted(herWas)), int(library::undoSteps() == stepsWas), int(files3() == filesWas));
                pickRow("Send Them Home"), live(1);
                friendPage();
                CHECK(rowOf("Clothing") < 0 && rowOf("Next Look") < 0, "nobody with you: neither row is there");
                bodiesFor(kMan2), pickSaved(title), jobs::runPosted(), live(4), W.asked.clear();
            }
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
            bodiesFor(kMan2), pickSaved(title), pickRow("Send Them Home"), jobs::runPosted(), live(1);
            CHECK(!pal::peek().out && !g_peds.count(out1) && pal::who().empty() && ofHim() == men - 1, "sent home while he was on the way: nobody of him is left standing (%d %d \"%s\" %zu)", pal::peek().out ? 1 : 0, int(g_peds.count(out1)), pal::who().c_str(), g_peds.size());
            live(10);
            CHECK(!pal::peek().out && pal::who().empty(), "and he doesn't come back by himself");

            // ---- the game started again
            pal::testReset(), friendPage();
            CHECK(rowOf("Bring " + title + " Back") > 0 && drawn("Nobody yet"), "the game started again: nobody comes by themselves, one press brings the last one");
            {   // not on a mission
                weatherfix::simMission = 1;
                const int m = g_pedsMade;
                pickSaved(title), jobs::runPosted(), live(1);
                CHECK(g_pedsMade == m && pal::who().empty(), "picked on a mission: told to wait for the end of it");
                weatherfix::simMission = 0;
            }
            bodiesFor(kMan2), pickSaved(title), jobs::runPosted(), live(1);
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
                CHECK(pickSaved("Hair Friend"), "a save with two kinds of hair in its list"); jobs::runPosted(), live(3);
                CHECK(pal::peek().out && his(pigtails) && his(pink) && !his(shop) && !his(green) && !his(cHair), "the hairstyle and color that were really on, not the ones named first (%d %d %d %d %d)", int(his(pigtails)), int(his(pink)), int(his(shop)), int(his(green)), int(his(cHair)));
                CHECK(builds == 1 && shown == pinkSet && !held && metaped::simRebuilds == mineBuilt, "built once as a whole, so it's drawn (%d); your own builds weren't used", builds);
                CHECK(logged("friend: Hair Friend's hair: ") == 1 && logged("built with it") == 1 && logged("0 not on") == 1, "the log says what hair it is and what it's drawn in");
                CHECK(his(cHead) && his(cTee) && his(shades), "and the rest is as saved");
                {   // beta 32: an outfit with hair, makeup and a tattoo of its own, and one of only clothes
                    const std::string outs = g_root + "mods/SolaceVI/library/outfits/";
                    auto outfit = [&](const char* f, const char* n, const std::string& list) {
                        if (FILE* o = fopen((outs + f).c_str(), "wb")) fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"jason\",\"outfit\":\"%s\",\"created\":1766000000}\n", n, list.c_str()), fclose(o);
                    };
                    outfit("pal-hair.json", "Pal Hair", "only:clothes,self:worn," + exact(hat) + ",hair:" + exact(shop).substr(1) + ",hair:" + exact(green).substr(1) + util::fmt(",self:%08X:%08X:44E21C90%08X:FF0F0411:1", cTat, g_fakeCat[cTat], cTat) + ",hairset:00000000:00000000");
                    outfit("pal-plain.json", "Pal Plain", "only:clothes," + exact(mPants));
                    builds = 0;
                    CHECK(wearSaved("Pal Hair") && his(hat) && his(shop) && his(green) && !his(pigtails) && !his(pink) && his(cTat) && his(cHead), "an outfit's own hair, color and tattoo go on with it (%d %d %d %d %d %d %d)", int(his(hat)), int(his(shop)), int(his(green)), int(his(pigtails)), int(his(pink)), int(his(cTat)), int(his(cHead)));
                    CHECK(builds == 1 && shown == own && metaped::simRebuilds == mineBuilt, "built once, so the hair is drawn (%d)", builds);
                    CHECK(wearSaved("Pal Plain") && his(mPants) && !his(hat) && his(shop) && his(green) && his(cTat) && builds == 1, "one with only clothes in it leaves the hair and the tattoo, and needs no build (%d)", builds);
                    friendPage(), ui::push(library::friendOutfits()), ui::refresh(), frames(2);
                    ui::select(rowOf("Their Own Clothes")), key(VK_RETURN), jobs::runPosted();
                    CHECK(his(pigtails) && his(pink) && !his(shop) && !his(green) && !his(cTat) && his(cTee) && shown == pinkSet, "Their Own Clothes: the hair, its color and no tattoo, as saved (%d %d %d %d %d %d)", int(his(pigtails)), int(his(pink)), int(his(shop)), int(his(green)), int(his(cTat)), int(his(cTee)));
                    // 2.0.3 (Hanna: "right on the d pad in my saved outfits should show more options like a check that says include hair. it should be
                    // ticked by default but an option to turn it off")
                    const auto options = [&](const std::string& l) { const bool there = savedRow(true, l) >= 0; if (there) key(VK_RIGHT), frames(2); return there; };
                    const auto tick = [&] { ui::select(rowOf("Include Hair")), key(VK_RETURN), frames(1); };
                    const auto put = [&] { ui::select(rowOf("Put It On Them")), key(VK_RETURN), jobs::runPosted(); };
                    const auto own = [&] { friendPage(), ui::push(library::friendOutfits()), ui::refresh(), frames(2), ui::select(rowOf("Their Own Clothes")), key(VK_RETURN), jobs::runPosted(); };
                    const auto mission = [&] { bodiesFor(kMan2), weatherfix::simMission = 1, live(1), weatherfix::simMission = 0, live(8); return pal::peek().out; };
                    const auto ownHair = [&] { return his(pigtails) && his(pink) && !his(shop) && !his(green); };
                    const auto itsHair = [&] { return his(shop) && his(green) && !his(pigtails) && !his(pink); };
                    builds = 0;
                    CHECK(options("Pal Hair") && page().title == "Pal Hair" && rowOf("Include Hair") == 0 && *page().items[0].b && rowOf("Put It On Them") == 1 && !his(hat), "Right on a saved outfit: its options, Include Hair ticked, and nothing goes on yet");
                    if (!omui::newMenu()) omui::useNewMenu(true), options("Pal Hair"), frames(3), capture("f9-outfit-options"), omui::useNewMenu(false), options("Pal Hair");
                    tick();
                    CHECK(!*page().items[0].b, "unticked");
                    put();
                    CHECK(his(hat) && his(cTat) && ownHair() && shown == pinkSet && !builds && pal::wears("pal-hair.json"), "without its hair: the clothes and the tattoo are on, and his hair and its color stay (%d %d %d %d)", int(his(hat)), int(his(cTat)), int(ownHair()), builds);
                    CHECK(mission() && his(hat) && ownHair() && shown == pinkSet, "back after a mission: still in it, with his own hair (%d %d)", int(his(hat)), int(ownHair()));
                    own();
                    const bool row = wearSaved("Pal Hair");
                    CHECK(row && his(hat) && his(pigtails) && his(pink) && !his(shop) && shown == pinkSet, "its row, without the options: as it was ticked");  // (two colors at once: only here, the game has one place for it)
                    pal::testReset(), pickSaved("Hair Friend"), jobs::runPosted(), live(3);
                    CHECK(options("Pal Hair") && !*page().items[0].b, "another session: still unticked");
                    CHECK(options("Pal Plain") && rowOf("Include Hair") < 0 && rowOf("No Hair in It") == 0 && rowOf("Put It On Them") == 1, "one saved without hair has no tick, and says why");
                    options("Pal Hair"), tick(), put();
                    CHECK(itsHair() && his(hat), "ticked again: its hair goes on");
                    CHECK(wearSaved("Pal Plain") && itsHair() && mission() && his(mPants) && !his(hat) && itsHair(), "one without hair over it leaves that hair, also after a mission (%d %d)", int(his(mPants)), int(itsHair()));
                    CHECK(wearSaved("Pal Hair") && itsHair(), "back in the one with hair");
                    friendPage(), ui::select(rowOf("Clothing")), key(VK_RETURN), frames(2), jobs::runPosted(), live(2);
                    wardrobe::testPedWear(Ped{pal_(), 0}, mPants), jobs::runPosted(), live(2);
                    CHECK(pal::strip()[0].second == "Clothes you picked" && itsHair() && mission() && his(mPants) && his(hat) && itsHair(), "a piece picked over it: he comes back in both, and with that hair (%d %d)", int(his(mPants)), int(itsHair()));
                    own(), wearSaved("Pal Hair"), options("Pal Hair"), tick(), put();
                    CHECK(his(hat) && ownHair() && shown == pinkSet && his(cHead), "it was on him with its hair, and goes on again without: he has his own back (%d %d %08X)", int(his(hat)), int(ownHair()), shown);
                    CHECK(mission() && his(hat) && ownHair(), "and keeps it");
                    options("Pal Hair"), tick(), own();
                    CHECK(his(pigtails) && his(pink) && !his(shop) && his(cTee) && !W.onHer, "his own clothes again");
                    remove((outs + "pal-hair.json").c_str()), remove((outs + "pal-plain.json").c_str());
                }
                pickRow("Send Them Home"), live(1);
                // the game won't build them: the colour the save was seen in is held on the hair instead
                text.insert(text.find("\"outfit\": \"") + 11, "hairdrawn:008A2A50,");
                remove(hairFile.c_str()), hairFile = both + "rp-hairfriend2.json";
                if (FILE* o = fopen(hairFile.c_str(), "wb")) fputs(text.c_str(), o), fclose(o);
                works = false, shown = own, builds = 0, bodiesFor(kMan2), W = World{}, g_logged.clear();
                pickSaved("Hair Friend"), jobs::runPosted(), live(3);
                CHECK(pal::peek().out && his(pigtails) && his(pink) && builds == 0 && held == pinkSet, "no build to be had: the color it was saved in is put on the hair (%08X)", held);
                shown = own, live(1);
                CHECK(shown == pinkSet, "and again when the game puts its own back");
                pickRow("Send Them Home"), live(1), pal::testReset();
                metaped::simRebuildOther = nullptr, haircolour::simFriendSets = nullptr;
                remove(hairFile.c_str());
                CHECK(sorted(now()) == sorted(herWas) && !W.onHer && metaped::simRebuilds == mineBuilt, "and nothing of it is Lucia's");
            }
            // ---- beta 32: a saved Lucia comes along, beside the real one
            {
                const std::string twin = both + "pal-twin.json";
                if (FILE* o = fopen(twin.c_str(), "wb")) fprintf(o, "{\"type\":\"both\",\"format\":1,\"name\":\"Pal Twin\",\"who\":\"lucia\",\"outfit\":\"%s\",\"shape\":{\"who\":\"lucia\",\"body\":{},\"face_of\":\"\",\"body_of\":\"\"},\"created\":1766000000}\n", tokens({lHair, tank, jeans, hat}).c_str()), fclose(o);
                herselfToo = true, bodiesFor(game::leadBody(0)), W = World{}, g_logged.clear();
                CHECK(savedRow(false, "Pal Twin") >= 0 && page().title == "Lucia", "a save of Lucia herself is there, with the Lucias");
                key(VK_RETURN), jobs::runPosted(), live(2);
                CHECK(pal::peek().out && pal_() != kMe && g_peds[pal_()] == game::leadBody(0) && his(lHead) && his(tank) && his(jeans) && his(hat) && !his(lTee), "she comes as a ped of her own (%d %d %d %d %d)", int(pal::peek().out), int(his(lHead)), int(his(tank)), int(his(jeans)), int(his(lTee)));
                CHECK(game::me().a == kMe && game::lead() == 0 && !W.onHer && sorted(now()) == sorted(herWas) && library::undoSteps() == stepsWas, "and you're still Lucia, with nothing of yours changed");
                pickRow("Send Them Home"), live(1), pal::testReset(), herselfToo = false;
                remove(twin.c_str());
            }
            // ---- beta 30 ("can we add make nearest person a friend?"): somebody in the street
            {
                constexpr uint64_t kBy = 0x7010, kCop = 0x7011, kActor = 0x7012, kDriver = 0x7013, kHidden = 0x7014;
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
                    if (n == 0x805BFB3500369134ull) return r[0] = who != kHidden, true;  // IS_ENTITY_VISIBLE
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
                                friendPage(), frames(40);
                CHECK(rowOf(kRow) > 0 && drawn("Nobody close"), "nobody there: the row says so");
                pickRow(kRow), live(1);
                CHECK(pal::who().empty() && logged("nobody near to ask") == 1, "and nothing happens");
                const auto dressed = [&](uint64_t k) {
                    metaped::SimBody b;
                    for (uint32_t i : lookOfAny(kWoman, 0)) b.cats.push_back(g_fakeCat[i]), b.defs.push_back(i);
                    b.cats.push_back(g_fakeCat[hat]), b.defs.push_back(hat);  // with a hat of her own on
                    metaped::simBodies[k] = b;
                };
                g_peds[kHidden] = kWoman, g_where[kHidden] = Vector3{g_where[kMe].x + 1.f, g_where[kMe].y, 0, 0}, street = {Ped{kHidden, 0}}, friendPage(), live(1), frames(40);
                CHECK(drawn("Nobody close"), "nor somebody who isn't to be seen (the lead you aren't, a helper of the menu's)");
                g_peds.erase(kHidden);
                // 2.0.1 ("all story characters all peds period should be available at any point"): the ones who can't leave where they are stay, and a copy comes
                for (const auto& k : std::map<uint64_t, const char*>{{kCop, "is on duty and stays. A copy"}, {kActor, "The game needs "}, {kDriver, "is in a car and stays in it. A copy"}}) {
                    g_logged.clear(), dressed(k.first), bodiesFor(kWoman), street = {Ped{k.first, 0}, Ped{kBy, 0}}, g_where[kBy].x += 5.f, live(1), pickRow(kRow), jobs::runPosted(), live(2);
                    CHECK(pal::peek().out && pal_() != k.first && pal_() != kBy && g_peds.count(k.first) && g_peds[pal_()] == kWoman && his(aHead) && his(hat), "%llX, closest: a copy of them as they look, never a stranger further off", (unsigned long long)k.first);
                    CHECK(logged(k.second) == 1 && !wander && !letgo, "you're told why, and the real one is left alone");
                    pickRow("Send Them Home"), live(1), pal::testReset(), wander = letgo = 0, g_where[kBy].x -= 5.f;
                }
                for (const auto& k : std::map<const char*, const char*>{{"cs_rafanavarro", " is a child"}, {"zz_nobody_knows", "doesn't know Someone"}}) {
                    const int made = g_pedsMade;
                    g_logged.clear(), g_peds[kActor] = util::modelKey(k.first), street = {Ped{kActor, 0}, Ped{kBy, 0}}, g_where[kBy].x += 5.f, live(1), pickRow(kRow), jobs::runPosted(), live(1);
                    CHECK(pal::who().empty() && logged(k.second) == 1 && g_pedsMade == made, "never a child, nor somebody who may be one: said so, and nobody else is taken instead (%s)", k.first);
                    g_peds[kActor] = kWoman, g_where[kBy].x -= 5.f;
                }
                {
                    // somebody added with the Director (Jamie Cross: Vinny), picked in Working On: the row has their name, and it's that very ped
                    street = {Ped{kBy, 0}}, live(1), bodiesFor(kMan2), ui::push(director::page()), ui::refresh(), frames(2);
                    CHECK(rowOf("Who") == rowOf("Add a Person") - 1, "Working On is above Add a Person (%d %d)", rowOf("Who"), rowOf("Add a Person"));
                    const std::string him = faces::personLabel(models::find(models::PEDS, kMan2)->name), hisRow = "Make " + him + " Your Friend";
                    ui::select(rowOf("Add a Person")), key(VK_RETURN), frames(2);
                    CHECK(page().title == "Add a Person", "(\"%s\")", page().title.c_str());
                    ui::select(rowOf("Story Characters")), key(VK_RETURN), frames(2);
                    const uint64_t next = g_nextPed;
                    ui::select(rowOf(him)), key(VK_RETURN), jobs::runPosted(), live(1);
                    CHECK(g_peds.count(next) && g_peds[next] == kMan2, "he's added to the scene");
                    kind[next] = 7, g_where[next] = Vector3{g_where[kMe].x + 30.f, g_where[kMe].y, 0, 0}, street.push_back(Ped{next, 0});
                    friendPage();
                    CHECK(rowOf(hisRow) > 0 && rowOf(kRow) < 0, "Friend asks him by name");
                    const int made = g_pedsMade;
                    pickRow(hisRow), live(1);
                    CHECK(pal::peek().out && pal_() == next && pal::who() == him && g_pedsMade == made && W.buddy, "it's him, the very one you made, from 30 m away");
                    friendPage();
                    CHECK(rowOf(kRow) > 0 && rowOf(hisRow) < 0, "he's out of the scene, so the row is the nearest person's again");
                    ui::push(director::page()), ui::refresh(), frames(2);
                    CHECK(page().items[rowOf("Who")].opts.size() == 3, "nobody is left in it (%zu)", page().items[rowOf("Who")].opts.size());
                    // the nearest one, made with the menu: himself too, not the stranger behind him
                    pickRow("Send Them Home"), live(1), pal::testReset(), wander = letgo = 0;
                    g_where[next] = Vector3{g_where[kMe].x + 2.f, g_where[kMe].y, 0, 0}, live(1), pickRow(kRow), live(1);
                    CHECK(pal::peek().out && pal_() == next, "made with the menu, and the nearest: himself");
                    pickRow("Send Them Home"), live(1), pal::testReset(), wander = letgo = 0, g_peds.erase(next), kind.erase(next);
                }
                {
                    // Anyone in the Game: the same lists, grown people only, whoever you pick comes as a new ped
                    street.clear(), g_logged.clear(), bodiesFor(kMan2);
                    const std::string him = faces::personLabel(models::find(models::PEDS, kMan2)->name);
                    const auto open = [&](const char* group) {
                        friendPage(), ui::select(rowOf("Anyone in the Game")), key(VK_RETURN), frames(2);
                        if (group) ui::select(rowOf(group)), key(VK_RETURN), frames(2);
                    };
                    open(nullptr);
                    CHECK(page().title == "Anyone in the Game" && rowOf("Search by Name...") >= 0 && rowOf("Women in the Street") > 0 && rowOf("Animals") < 0, "the groups, with a search, no animals");
                    open("Story Characters");
                    CHECK(rowOf("Rafanavarro") < 0 && rowOf("Raina Koleva") >= 0 && rowOf(him) >= 0, "story characters, the grown ones");
                    ui::select(rowOf(him)), key(VK_RETURN), jobs::runPosted(), live(2);
                    CHECK(pal::peek().out && g_peds[pal_()] == kMan2 && pal::who() == him && W.buddy, "picked: he comes along (\"%s\")", pal::who().c_str());
                    pickRow("Send Them Home"), live(1), friendPage();
                    CHECK(rowOf("Bring " + him + " Back") > 0, "and can be brought back");
                    // Lucia herself, while you're her: a copy, and nothing of yours changes
                    herselfToo = true, bodiesFor(game::leadBody(0)), open("Player & Protagonists");
                    const std::string lucia = faces::personLabel(models::find(models::PEDS, game::leadBody(0))->name);
                    CHECK(rowOf(lucia) >= 0, "Lucia is in the list (\"%s\")", lucia.c_str());
                    ui::select(rowOf(lucia)), key(VK_RETURN), jobs::runPosted(), live(2);
                    CHECK(pal::peek().out && pal_() != kMe && g_peds[pal_()] == game::leadBody(0) && game::me().a == kMe && !W.onHer && sorted(now()) == sorted(herWas), "a second Lucia comes along; you're as you were");
                    pickRow("Send Them Home"), live(1), herselfToo = false;
                    // someone else after him isn't him again
                    bodiesFor(kWoman), open("Story Characters");
                    const std::string she = faces::personLabel(models::find(models::PEDS, kWoman)->name);
                    ui::select(rowOf(she)), key(VK_RETURN), jobs::runPosted(), live(2);
                    CHECK(pal::who() == she && g_peds[pal_()] == kWoman, "someone else picked right after: her, not him again");
                    pickRow("Send Them Home"), live(1);
                    ui::push(director::page()), ui::refresh(), frames(2), ui::select(rowOf("Add a Person")), key(VK_RETURN), frames(2);
                    CHECK(page().title == "Add a Person" && rowOf("Ambient Female") > 0, "the Director's own list is as it was");
                    pal::testReset(), wander = letgo = 0;
                    remove((state + "friend_person.json").c_str()), remove((state + "friend.ini").c_str());
                }
                g_logged.clear(), street.clear();
                const int made0 = g_pedsMade;
                street.push_back(Ped{kBy, 0}), g_where[kBy].x += 40.f, live(1), pickRow(kRow), live(1);
                CHECK(pal::who().empty(), "nor somebody across the street");
                g_where[kBy].x -= 38.f;
                dressed(kBy);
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
                wander = 0, bodiesFor(kMan2), pickSaved(title), jobs::runPosted(), live(2);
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
                CHECK(pickSaved(her), "she's in the list too"); jobs::runPosted(), live(2);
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
