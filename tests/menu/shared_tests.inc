            // ---- 2.0.0 beta 28: Hanna's log of beta 27 (29 Dec 20:47:26 to 20:49:54). Part of twolooks_tests.
            {
                printf("-- an outfit that shares pieces with the ped, on yourself; Default Lucia from the ped (beta 28)\n");
                const auto all = [&](const std::vector<uint32_t>& v) { return std::all_of(v.begin(), v.end(), [&](uint32_t i) { return has(i); }); };
                const auto live = [&](double secs) { for (int i = 0; i < int(secs * 30); ++i) run(1.0 / 30), wearlook::tick(g_simTime); };
                const auto times = [&](const char* what) { int n = 0; for (const std::string& l : g_log) n += l.find(what) != std::string::npos; return n; };
                const uint32_t hash = g_leadHash, dye = 0xD9500003u, theirNails = 0xD9500004u, bobHair = 0xD9500001u;
                const uint64_t model = g_leadModel;
                g_fakeCat[dye] = kHairColour, g_fakeCat[theirNails] = 0xB7F3ECA1u;
                const std::vector<uint32_t> jasons = {mHead, mEyes, mUp, mLow, mHair, mTee, mPants, mShoes};
                const auto withHair = [&](std::string t, const std::vector<uint32_t>& hair) {  // the hair as a save writes it
                    for (uint32_t i : hair) { char b[12]; snprintf(b, sizeof b, "=%08X", i); const size_t at = t.find(b); if (at != std::string::npos) t.replace(at, 1, "hair:"); }
                    return "only:clothes," + t + ",hairset:00000000:00000000";
                };
                // as the one in the log: saved on a body of another's, so it goes on with no fresh build ("may not fit", pressed twice)
                for (const auto& [f, title, whose, list] : std::vector<std::array<std::string, 4>>{{"ld-shared.json", "Shared Hair", "lucia", withHair(tokens({tank, hat, shades, cutoffs, aHair, red}), {aHair, red})},
                                                                                                    {"ld-shared-jason.json", "Shared Jason", "jason", withHair(tokens({cTee, hat, shades, cPants, cHair}), {cHair})}}) {
                    FILE* o = fopen((outfits + f).c_str(), "wb");
                    fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"%s\",\"outfit\":\"%s\",\"face_of\":\"0x1122334455667788\",\"body_of\":\"0x1122334455667788\",\"created\":1766000000}\n", title.c_str(), whose.c_str(), list.c_str());
                    fclose(o), made.push_back(outfits + f);
                }
                wardrobe::simWardrobe = [&] { return std::vector<uint32_t>{0x465039C2u}; }, wardrobe::simKeeps = true;
                const auto fresh = [&](int w) {
                    g_leadHash = w ? 0x072B3FF4u : hash, g_leadModel = w ? 0xFBF1DAE41545B75Dull : model;
                    faces::forgetSwaps(w), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(w ? jasons : hers), run(2);
                    library::testTwo(true), live(30);
                    faces::testWhole(w ? kMan2 : kWoman), jobs::runPosted(), live(30), flip(), live(20);
                };
                fresh(0);
                CHECK(library::lookSlot(0) == 0 && library::pedLookName(0).size() && has(lHair), "Lucia herself, and her ped waits");
                // the hair that goes on last takes the hat and the shades off, as in the log
                const auto timeWas = g_onTime;
                bool hairOn = false;
                const auto drops = [&] {
                    if (has(aHair) && !hairOn) metaped::removeItem(game::me(), hat, nullptr), metaped::removeItem(game::me(), shades, nullptr);
                    hairOn = has(aHair);
                    if (timeWas) timeWas();
                };
                g_onTime = drops, g_log.clear();
                load("SP Outfits", "Shared Hair");
                const std::vector<uint32_t> outfit = {tank, hat, shades, cutoffs, aHair, red};
                CHECK(all(outfit), "an outfit with the ped's own hair on Lucia: all of it, the hat and the shades that came off meanwhile too (%s)", missing(outfit).c_str());
                live(60);
                CHECK(all(outfit) && has(lHead) && !has(lHair) && times("way back: pieces of the look they wore") == 0, "and a minute on it's still on her: not taken for the ped coming back (%s)", missing(outfit).c_str());
                const std::vector<uint32_t> hersNow = now();
                g_onTime = timeWas;
                flip(), live(10);
                CHECK(library::lookSlot(0) == 1 && has(aHead) && has(aHair), "to the ped");
                flip(), live(30);
                CHECK(sorted(now()) == sorted(hersNow), "and back: the outfit, with that hair (%s)", missing(hersNow).c_str());
                // what the check is there for: the game puts the ped's own body and clothes back on her by itself
                g_log.clear();
                { std::vector<uint32_t> v = hersNow; for (uint32_t& i : v) i = i == lHead ? aHead : i == lUp ? aUp : i == lLow ? aLow : i == tank ? aTee : i; dressLucia(v); }
                live(30);
                CHECK(times("way back: pieces of the look they wore") >= 1 && !has(aHead) && !has(aUp) && !has(aTee) && has(lHead) && has(lUp), "the ped's face, body and top that the game brings back: still off again (%s)", missing(hersNow).c_str());

                // Default Lucia, pressed as the ped: hers on, then the game's own hair, kept as her own; nothing left waiting from before
                fresh(0);
                simDefs.push_back(theirNails), simLook.push_back(0xB7F3ECA1u), live(10);
                CHECK(twoText().find("D9500004") == std::string::npos, "nails from another mod: on, not saved");
                flip(), live(10), flip(), live(30);  // over the 20 s the hair is looked after once a body went on
                CHECK(has(theirNails) && has(lHair), "to the ped and back: the nails and her own hair, as left");
                for (uint32_t i : {lHair}) metaped::removeItem(game::me(), i, nullptr);
                simDefs.push_back(bobHair), simLook.push_back(kHair), simDefs.push_back(dye), simLook.push_back(kHairColour), live(15);  // another mod's hair and color
                flip(), live(10), flip(), live(10);
                CHECK(has(bobHair) && has(dye) && !has(lHair), "their hair and its color too (%s)", missing({bobHair, dye}).c_str());
                flip(), live(10);
                faces::backToDefault(), jobs::runPosted(), live(40);
                CHECK(library::lookSlot(0) == 0 && has(lHair) && !has(bobHair) && has(theirNails), "Default Lucia as the ped: herself with the game's own hair (%s)", missing({lHair}).c_str());
                CHECK(twoText().find("D0000005") != std::string::npos && twoText().find("D5000005") == std::string::npos, "and that hair is what's kept as hers: you asked for it");

                fresh(1);
                std::vector<uint32_t> himself = now();  // his head and body, whatever the stand-in gave him
                himself.erase(std::remove_if(himself.begin(), himself.end(), [&](uint32_t i) { return !metaped::bodyPart(g_fakeCat[i]); }), himself.end());
                load("SP Outfits", "Shared Jason"), live(60);
                CHECK(library::lookSlot(1) == 0 && all({cTee, hat, shades, cPants, cHair}) && all(himself), "Jason, an outfit with his ped's clothes and hair: stays on (%s)", missing({cTee, hat, shades, cPants, cHair}).c_str());
                g_leadHash = hash, g_leadModel = model, wardrobe::simWardrobe = nullptr, wardrobe::simKeeps = false, g_fakeHeld.clear();
            }
