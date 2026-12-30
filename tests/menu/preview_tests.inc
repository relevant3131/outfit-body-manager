            // ---- 2.0.0 beta 34 (Nate: "preview while scrolling is not working"): it was off with anybody's look on. Now on each of the four
            // they can be: a piece shows while the cursor rests on it, and nothing of it is left or kept after. Part of twolooks_tests.
            {
                printf("-- Preview While Browsing, whoever they look like (beta 34)\n");
                const uint32_t hash = g_leadHash, kInk = 0x0D1F1B4Du, kNails = 0xB7F3ECA1u;
                const uint64_t model = g_leadModel;
                const auto live = [&](double secs) { for (int i = 0; i < int(secs * 30); ++i) run(1.0 / 30), wearlook::tick(g_simTime), failsafe::tick(g_simTime); };
                const std::vector<uint32_t> jasons = {mHead, mEyes, mUp, mLow, mHair, mTee, mPants, mShoes};
                const auto files = [&] { return twoText() + file(state + "wear_look.ini") + file(state + "faces.ini"); };
                const auto open = [&](std::vector<std::string> way) {
                    top();
                    for (const std::string& w : way) if (!goTo(w)) { for (const ui::Item& i : page().items) printf(" [%s]", i.label.c_str()); return printf("        no row \"%s\" on %s\n", w.c_str(), page().title.c_str()), false; } else key(VK_RETURN), frames(2);
                    return true;
                };
                const auto itemAt = [&](int r) { const std::string& d = page().items[size_t(r)].desc; const size_t i = d.find("Item 0x"); return i == std::string::npos ? 0u : uint32_t(strtoul(d.c_str() + i + 7, nullptr, 16)); };
                const auto two = [&](uint32_t cat) {  // two rows of the page that can be shown
                    std::vector<int> v;
                    for (int r = 0; r < int(page().items.size()) && v.size() < 2; ++r) if (const uint32_t i = itemAt(r); i && !has(i)) g_fakeCat[i] = cat, v.push_back(r);
                    return v;
                };
                const auto ofKind = [&](uint32_t cat) { return int(std::count_if(simDefs.begin(), simDefs.end(), [&](uint64_t i) { return g_fakeCat[uint32_t(i)] == cat; })); };
                const bool wantedWas = *wardrobe::previewWanted(), oneWas = g_oneEach;
                g_oneEach = true;
                simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(&fakeHoldSaves), simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
                failsafe::testReset();
                for (const auto& [him, ped] : std::vector<std::array<bool, 2>>{{false, false}, {false, true}, {true, false}, {true, true}}) {
                    const std::string who = std::string(him ? "Jason" : "Lucia") + (ped ? "'s ped" : "");
                    const int w = him ? 1 : 0;
                    g_leadHash = him ? 0x072B3FF4u : hash, g_leadModel = him ? 0xFBF1DAE41545B75Dull : model;
                    *wardrobe::previewWanted() = false;
                    faces::forgetSwaps(w), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(him ? jasons : hers), run(2);
                    library::testTwo(true), live(30);
                    if (ped) faces::testWhole(him ? kMan2 : kWoman), jobs::runPosted(), live(30);
                    CHECK(game::lead() == w && library::lookSlot(w) == (ped ? 1 : 0) && wearlook::active() == ped, "%s", who.c_str());
                    CHECK(open({"Wardrobe", "Clothing", "Hoodies"}) && goTo("Preview While Browsing"), "%s: the switch is on top of the list", who.c_str());
                    key(VK_RETURN), live(1);
                    CHECK(*wardrobe::previewWanted() && file(state + "settings.ini").find("browse_preview=1") != std::string::npos, "%s: on, and remembered", who.c_str());
                    const std::vector<uint32_t> before = now();
                    const std::string kept0 = files();
                    const auto asBefore = [&] { return sorted(now()) == sorted(before) && !wardrobe::previewing() && !jobs::busy(); };
                    struct List { std::vector<std::string> way; uint32_t cat; };
                    std::vector<List> lists = {{{"Wardrobe", "Clothing", "Hoodies"}, kTee}, {{"Wardrobe", "Clothing", "Pants"}, kPants}, {{"Wardrobe", "Hair & Body", "Hairstyles"}, kHair},
                                               {{"Wardrobe", "Hair & Body", "Nails"}, kNails}, {{"Wardrobe", "Hair & Body", "Makeup"}, kLips}, {{"Wardrobe", "Hair & Body", "Tattoos"}, kInk},
                                               {{"Wardrobe", "Clothing", "Extra Pieces", "Hoodies"}, kTee}};
                    if (him) lists[3] = {{"Wardrobe", "Hair & Body", "Facial Hair"}, 0xD9500077u}, lists[4] = {{"Wardrobe", "Hair & Body", "Facial Hair Color"}, kHairColour};
                    for (const List& l : lists) {
                        const std::string at = who + ", " + l.way.back();
                        if (!open(l.way)) { CHECK(false, "%s: the page opens", at.c_str()); continue; }
                        const std::vector<int> r = two(l.cat);
                        if (r.size() < 2) { CHECK(false, "%s: two pieces to look at", at.c_str()); continue; }
                        const uint32_t a = itemAt(r[0]), b = itemAt(r[1]);
                        const auto worn = [&] { std::string t; for (uint32_t i : before) if (g_fakeCat[i] == l.cat && i != a && i != b && has(i) && l.cat != kInk) t += util::fmt(" %08X", i); return t; };
                        ui::select(r[0]), live(0.4);
                        CHECK(!has(a), "%s: passing over one puts nothing on", at.c_str());
                        live(1);
                        CHECK(has(a) && worn().empty() && wardrobe::previewing(), "%s: rested on, it's on, in place of theirs (%s)", at.c_str(), worn().c_str());
                        ui::select(r[1]), live(1.4);
                        CHECK(has(b) && !has(a), "%s: the next one, and the first is gone", at.c_str());
                        const int builds = metaped::simRebuilds;
                        live(3);
                        const int built = metaped::simRebuilds - builds;
                        CHECK(has(b) && !has(a) && built <= 1, "%s: stayed on it: still on, one build at most (%d)", at.c_str(), built);
                        CHECK(files() == kept0, "%s: nothing of it in the menu's files", at.c_str());
                        key(VK_BACK), live(3);
                        CHECK(asBefore() && files() == kept0, "%s: the list left: as they were (%s)", at.c_str(), missing(before).c_str());
                        CHECK(metaped::simRebuilds - builds == 2 * built, "%s: and drawn as they were, once (%d)", at.c_str(), metaped::simRebuilds - builds);
                    }
                    {   // over a hair color of their own (older builds had sliders for one, and saves still hold it): kept, whatever is looked at
                        haircolour::testSets({0x51515151u, 0x52525252u}), haircolour::choosePair(w, 0x51515151u, 0, "test"), live(3);
                        uint32_t h = 0, f = 0;
                        CHECK(open({"Wardrobe", "Hair & Body", "More Hair Colors"}), "%s: the hair colors", who.c_str());
                        for (int r = 0; r < int(page().items.size()); ++r) if (page().items[size_t(r)].desc.find(" to choose from") != std::string::npos) { ui::select(r), key(VK_RETURN), frames(2); break; }
                        const std::vector<int> r = two(kHairColour);
                        if (!r.empty()) ui::select(r[0]), live(1.4);
                        CHECK(!r.empty() && has(itemAt(r[0])), "%s: a color looked at over their own", who.c_str());
                        live(2), haircolour::chosen(w, &h, &f);
                        CHECK(h == 0x51515151u, "%s: theirs is still what's theirs (%08X)", who.c_str(), h);
                        top(), live(3), haircolour::chosen(w, &h, &f);
                        CHECK(h == 0x51515151u && asBefore(), "%s: and after it (%08X;%s)", who.c_str(), h, missing(before).c_str());
                        haircolour::choosePair(w, 0, 0, "test"), haircolour::testSets({}), live(10);
                    }
                    const std::string kept = files();
                    // every other way out of it
                    const auto show = [&](double secs, std::vector<std::string> way = {"Wardrobe", "Clothing", "Hoodies"}) { open(way); const std::vector<int> r = two(kTee); ui::select(r[0]), live(secs); return itemAt(r[0]); };
                    uint32_t a = show(1.4);
                    CHECK(has(a) && !asBefore(), "%s: one on", who.c_str());
                    key(VK_F3), live(2);
                    CHECK(!ui::isOpen() && asBefore() && files() == kept, "%s: the menu closed: as they were (%s)", who.c_str(), missing(before).c_str());
                    key(VK_F3), frames(4);
                    a = show(3);
                    {   // an autosave: it's off before the game writes anything
                        g_fakeHeld[uint32_t(g_leadHash)] = 0x77770001u, g_simTime += 700;
                        bool held = failsafe::savesHeld(), during = false;
                        g_saveWaits = 1;
                        for (int i = 0; i < 90 && (has(a) || wardrobe::previewing()); ++i) live(1.0 / 30), held = held && (!has(a) || failsafe::savesHeld());
                        const bool off = !has(a);
                        g_saveWaits = 0, g_saveRuns = 1;
                        for (int i = 0; i < 90; ++i) live(1.0 / 30), during = during || has(a);
                        g_saveRuns = 0;
                        CHECK(held && off && !during, "%s: a save of the game's waits for it to be off, and none goes on while it's written (%d %d %d)", who.c_str(), held, off, during);
                        g_fakeHeld.clear(), live(20);
                        top(), live(3);
                        CHECK(asBefore() && files() == kept, "%s: and as they were after it (%s)", who.c_str(), missing(before).c_str());
                    }
                    // the other lead, mid-preview
                    a = show(1.4);
                    const std::vector<uint32_t> other = him ? hers : jasons;
                    const auto objectWas = metaped::simObject;
                    g_leadHash = him ? hash : 0x072B3FF4u, g_leadModel = him ? model : 0xFBF1DAE41545B75Dull, metaped::simObject = objectWas + 0x5000;
                    dressLucia(other), top(), live(20);
                    CHECK(!has(a) && !wardrobe::previewing(), "%s: the other lead meanwhile has none of it", who.c_str());
                    g_leadHash = him ? 0x072B3FF4u : hash, g_leadModel = him ? 0xFBF1DAE41545B75Dull : model, metaped::simObject = objectWas;
                    dressLucia(before), live(20);
                    CHECK(asBefore(), "%s: and they're as they were when you're back (%s)", who.c_str(), missing(before).c_str());
                    // saved with one on: what they wear, not what's looked at
                    a = show(1.4);
                    CHECK(has(a), "%s: one on again", who.c_str());
                    std::set<std::string> had;
                    for (const auto& e : std::filesystem::directory_iterator(both)) had.insert(e.path().filename().string());
                    press("SP Characters", "Save My Character"), live(5);
                    std::string name;
                    const std::string saved = newest(both, had, &name);
                    if (!name.empty()) made.push_back(both + name);
                    char hexed[12];
                    snprintf(hexed, sizeof hexed, "%08X", a);
                    CHECK(!saved.empty() && saved.find(hexed) == std::string::npos && asBefore(), "%s: a character saved right after has what they wear, without it", who.c_str());
                    // picked: kept, as any pick is
                    // (as themselves a shop's piece goes on through the game's wardrobe, which the stand-in doesn't have: an extra one then)
                    a = show(3, ped ? std::vector<std::string>{"Wardrobe", "Clothing", "Hoodies"} : std::vector<std::string>{"Wardrobe", "Clothing", "Extra Pieces", "Hoodies"});
                    key(VK_RETURN), live(4);
                    CHECK(has(a) && !wardrobe::previewing() && ofKind(kTee) == 1, "%s: selected: it's theirs now, and their old top isn't on (%d)", who.c_str(), ofKind(kTee));
                    const std::vector<uint32_t> after = now();
                    top(), live(20);
                    CHECK(sorted(now()) == sorted(after), "%s: and stays (%s)", who.c_str(), missing(after).c_str());
                    if (ped) {
                        flip(), live(10);
                        CHECK(!has(a), "%s: the other look has none of it", who.c_str());
                        flip(), live(10);
                        CHECK(has(a) && ofKind(kTee) == 1, "%s: and back: on", who.c_str());
                    }
                }
                for (int w : {0, 1}) g_leadHash = w ? 0x072B3FF4u : hash, g_leadModel = w ? 0xFBF1DAE41545B75Dull : model, faces::forgetSwaps(w), dressLucia(w ? jasons : hers), run(2);
                wearlook::testReset(), library::testTwo(true);
                *wardrobe::previewWanted() = wantedWas, g_oneEach = oneWas, omui::saveSettings();
                simVhExports().erase("holdGameSaves"), simVhExports().erase("autosaveRunning"), failsafe::testReset();
                g_leadHash = hash, g_leadModel = model, g_fakeHeld.clear();
            }
