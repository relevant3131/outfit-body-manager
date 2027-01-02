                // ---- 2.0.3 (Hanna, 2 Jan: "when headphone are removed pants disappear", "shoes removed too", "in the hat and glasses and earbuds menu
                // those are the only things taken off it shouldnt affect any other piece of clothing"). Her log, 23:08:35 to 23:08:54: a saved outfit of
                // Extra Pieces, Clef Earbuds put on in the game's wheel, and the pants, gloves, boots, socks and piercing came off. The game lists a piece
                // as worn first and it's on them about 0.35 s later. Part of fornow_tests: `listed` is the game's own list, `putOn` a save going on.
                {
                    printf("-- hats, glasses and earbuds from the game's own wheel leave the clothes alone (2.0.3)\n");
                    const uint32_t hCargo = 0x317D5E48u, hGloves = 0xAB968FE3u, hBoots = 0xC5FBA1B7u, hSocks = 0xCE8DB3D7u, hHoop = 0xA7C7BE7Au, hBra = 0x37326C3Eu, buds = 0xF9FDC1D7u, wrap = 0x23A01228u;
                    g_fakeCat[hCargo] = kPants, g_fakeCat[hGloves] = util::joaat("gloves"), g_fakeCat[hBoots] = util::joaat("boots"), g_fakeCat[hSocks] = kSocks, g_fakeCat[hHoop] = 0x1B2AE76Cu, g_fakeCat[hBra] = 0x96B79275u;
                    g_fakeCat[buds] = 0xBCC9A791u, g_fakeCat[wrap] = 0xBF718B3Au;
                    struct Case { const char* name; std::vector<uint32_t> items, lists; };
                    const std::vector<Case> cases = {
                        {"with Leonida Outfitters' pieces", {hCargo, hBra, hGloves, hBoots, hSocks, hHoop}, {hCargo, hBra, hGloves, hBoots, hSocks, hHoop}},
                        {"with Leonida Outfitters' pieces, some not in the game's list", {hCargo, hBra, hGloves, hBoots, hSocks, hHoop, noList}, {hBra, hSocks}},
                        {"of the game's own clothes", {jeans, tank, lShoes}, {jeans, tank}},
                        {"of the game's own clothes, none in the game's list", {cutoffs, tank, lShoes}, {}},
                    };
                    const auto list = [&](uint32_t it, bool is) { listed.erase(std::remove(listed.begin(), listed.end(), it), listed.end()); if (is) listed.push_back(it); };
                    const auto clothesNow = [&](std::vector<uint32_t> without) {
                        std::vector<uint32_t> v;
                        for (uint32_t i : now()) if (metaped::Worn x; x.item = i, x.cat = g_fakeCat[i], (wardrobe::clothing(i, x.cat) || wardrobe::loosePiece(i, x.cat)) && !std::count(without.begin(), without.end(), i)) v.push_back(i);
                        return sorted(v);
                    };
                    const auto diff = [&](const std::vector<uint32_t>& was, const std::vector<uint32_t>& is) {
                        std::string t;
                        for (uint32_t i : was) if (!std::count(is.begin(), is.end(), i)) t += " -" + hexed(i);
                        for (uint32_t i : is) if (!std::count(was.begin(), was.end(), i)) t += " +" + hexed(i);
                        return t;
                    };
                    wardrobe::simKeeps = true, wardrobe::simWardrobe = [&] { return listed; };
                    for (const bool him : {false, true}) {
                        if (him) g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull;
                        else g_leadHash = hash, g_leadModel = model;
                        const auto dressed = [&](const Case& c) {  // the ped on, the save over it, and the game's list as it is then
                            listed = {0x465039C2u};
                            faces::forgetSwaps(him), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(him ? jasons : hers), run(2);
                            library::testTwo(true), run(30), faces::testWhole(him ? kMan2 : kWoman), jobs::runPosted(), run(30);
                            putOn(c.items);
                            for (uint32_t i : c.lists) listed.push_back(i);
                            run(70);  // (a pick made here is known as ours for a minute)
                        };
                        for (const Case& c : cases) {
                            const std::string who = std::string(him ? "Jason's ped" : "Lucia's ped") + ", an outfit " + c.name;
                            dressed(c);
                            CHECK(all(c.items), "%s: on (%s)", who.c_str(), missing(c.items).c_str());
                            int onBad = 0, offBad = 0, laterBad = 0, tried = 0, rebuilt = 0;
                            std::string said;
                            for (const uint32_t it : {hat, shades, buds, wrap}) for (int at = 0; at < 8; ++at) {
                                if (has(it)) go(it), list(it, false), run(8);
                                const std::vector<uint32_t> was = clothesNow({});
                                const int builds = metaped::simRebuilds;
                                run(0.05 + 0.26 * at);               // anywhere between two looks at the list
                                list(it, true), run(0.35), come(it);  // as the game does it
                                run(12), ++tried;
                                if (!has(it) || clothesNow({it}) != was) ++onBad, said += " on " + hexed(it) + ":" + diff(was, clothesNow({it}));
                                run(0.26 * at);
                                list(it, false), run(at % 2 ? 0.35 : 0.0), go(it);
                                run(12);
                                if (has(it) || clothesNow({}) != was) ++offBad, said += " off " + hexed(it) + ":" + diff(was, clothesNow({}));
                                rebuilt += metaped::simRebuilds - builds;
                                if (at == 7) {  // and it stays that way through a save of the game's and a build
                                    autosave(), wearlook::bake(game::me()), run(12);
                                    if (has(it) || clothesNow({}) != was) ++laterBad, said += " later " + hexed(it) + ":" + diff(was, clothesNow({}));
                                }
                            }
                            CHECK(!onBad, "%s: a hat, glasses, earbuds, a bandana put on: nothing else changes (%d of %d;%s)", who.c_str(), onBad, tried, said.c_str());
                            CHECK(!offBad && !laterBad, "%s: and taken off: only that, a save and a build later too (%d and %d of %d;%s)", who.c_str(), offBad, laterBad, tried, said.c_str());
                            CHECK(!rebuilt, "%s: and nobody is built again for it (%d)", who.c_str(), rebuilt);

                            // her own sequence: a bandana, then the glasses off, the earbuds on, and off again
                            dressed(c), come(shades), run(3);
                            const std::vector<uint32_t> was = clothesNow({shades});
                            list(wrap, true), run(0.35), come(wrap), run(4.7), go(shades), run(1.9);
                            for (int i = 0; i < 2; ++i) {
                                list(buds, true), run(0.35), come(buds), run(4);
                                CHECK(has(buds) && has(wrap) && !has(shades) && clothesNow({buds, wrap}) == was, "%s: a bandana on, the glasses off, earbuds on: the clothes stay (%s)", who.c_str(), diff(was, clothesNow({buds, wrap})).c_str());
                                list(buds, false), go(buds), run(4);
                                CHECK(!has(buds) && has(wrap) && clothesNow({wrap}) == was, "%s: the earbuds off: they're all that goes (%s)", who.c_str(), diff(was, clothesNow({wrap})).c_str());
                            }

                            // one the game lists and never puts on by itself over the ped: it goes on, and the clothes stay
                            dressed(c);
                            const std::vector<uint32_t> bare = clothesNow({});
                            for (const uint32_t it : {hat, shades, buds}) {
                                list(it, true), run(8);
                                CHECK(has(it) && clothesNow({hat, shades, buds}) == bare, "%s: %s only listed by the game: put on, nothing else changed (%s)", who.c_str(), metaped::name(g_fakeCat[it]).c_str(), diff(bare, clothesNow({hat, shades, buds})).c_str());
                            }
                            list(hat, false), list(shades, false), list(buds, true), run(8);
                            CHECK(has(buds) && clothesNow({hat, shades, buds}) == bare, "%s: still dressed (%s)", who.c_str(), diff(bare, clothesNow({hat, shades, buds})).c_str());
                        }

                        // ---- what the player really changes in the game is still followed
                        const std::string who = him ? "Jason's ped" : "Lucia's ped";
                        const Case& theirs = cases[0];
                        const auto gone = [&](const std::vector<uint32_t>& v) { return none(v); };
                        // a whole outfit in the wardrobe, which the game doesn't dress them in by itself
                        dressed(theirs);
                        for (uint32_t i : theirs.lists) list(i, false);
                        for (uint32_t i : {jeans, tank, hat}) list(i, true);
                        run(10);
                        CHECK(all({jeans, tank, hat}) && gone(theirs.items), "%s: another outfit picked in the game's wardrobe: on, and the old one off (%s)", who.c_str(), missing({jeans, tank, hat}).c_str());
                        autosave(), wearlook::bake(game::me()), run(10);
                        CHECK(all({jeans, tank, hat}) && gone(theirs.items), "%s: and it stays", who.c_str());
                        // the same, and the game does it itself
                        dressed(theirs);
                        for (uint32_t i : theirs.items) go(i), list(i, false);
                        for (uint32_t i : {jeans, tank, hat}) list(i, true), come(i);
                        run(10);
                        CHECK(all({jeans, tank, hat}) && gone(theirs.items), "%s: an outfit the game puts on itself: on, and the old one off", who.c_str());
                        // one pair of pants from a store, put on by the game or only listed
                        for (const bool itself : {true, false}) {
                            dressed(theirs);
                            list(hCargo, false), list(jeans, true);
                            if (itself) run(0.35), go(hCargo), come(jeans);
                            run(10);
                            CHECK(all({jeans, hBra, hGloves, hBoots, hSocks, hHoop}) && !has(hCargo), "%s: jeans bought (%s): in place of the pants, the gloves, boots, socks and the rest stay (%s)", who.c_str(), itself ? "the game puts them on" : "only listed", missing({jeans, hBra, hGloves, hBoots, hSocks, hHoop}).c_str());
                            autosave(), run(10);
                            CHECK(has(jeans) && !has(hCargo) && has(hBoots), "%s: and after a save", who.c_str());
                        }
                        // undressing there: each piece stays off, the rest stays on
                        dressed(theirs);
                        std::vector<uint32_t> rest = theirs.items;
                        for (const uint32_t it : {hGloves, hCargo, hBoots}) {
                            list(it, false), go(it), run(7);
                            rest.erase(std::remove(rest.begin(), rest.end(), it), rest.end());
                            CHECK(all(rest) && !has(it), "%s: %s taken off in the game: only that (%s)", who.c_str(), metaped::name(g_fakeCat[it]).c_str(), missing(rest).c_str());
                        }
                        autosave(), wearlook::bake(game::me()), run(10);
                        CHECK(all(rest) && gone({hGloves, hCargo, hBoots}), "%s: and they stay off after a save and a build", who.c_str());
                        // a hat and the pants in one go: both followed
                        dressed(theirs);
                        list(hCargo, false), list(jeans, true), list(hat, true), run(10);
                        CHECK(all({jeans, hat, hBra, hGloves, hBoots, hSocks, hHoop}) && !has(hCargo), "%s: a hat and other pants at once: both, and the rest stays (%s)", who.c_str(), missing({jeans, hat, hBra, hGloves, hBoots, hSocks, hHoop}).c_str());

                        // as themselves, with no ped on: the game does all of it, and nothing of ours answers
                        for (const Case& c : cases) {
                            listed = {0x465039C2u};
                            faces::forgetSwaps(him), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(him ? jasons : hers), run(2), library::testTwo(true), run(30);
                            for (uint32_t i : clothesNow({})) go(i);
                            for (uint32_t i : c.items) come(i);
                            for (uint32_t i : c.lists) listed.push_back(i);
                            run(70);
                            const std::vector<uint32_t> was = clothesNow({});
                            std::string said;
                            for (const uint32_t it : {hat, shades, buds, wrap}) for (int at = 0; at < 4; ++at) {
                                run(0.05 + 0.5 * at), list(it, true), run(0.35), come(it), run(8);
                                if (!has(it) || clothesNow({it}) != was) said += " on " + hexed(it) + ":" + diff(was, clothesNow({it}));
                                list(it, false), go(it), run(8);
                                if (has(it) || clothesNow({}) != was) said += " off " + hexed(it) + ":" + diff(was, clothesNow({}));
                            }
                            CHECK(all(c.items) && said.empty(), "%s, an outfit %s: a hat, glasses, earbuds, a bandana on and off: nothing else changes (%s)", him ? "Jason himself" : "Lucia herself", c.name, said.c_str());
                        }
                    }
                    g_leadHash = hash, g_leadModel = model, metaped::simMark = 0, g_fakeHeld.clear(), wardrobe::simWardrobe = nullptr, wardrobe::simKeeps = false;
                }
