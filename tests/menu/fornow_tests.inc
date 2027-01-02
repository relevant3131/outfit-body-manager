            // ---- 2.0.0 beta 27: another mod's menu beside ours (Nate, 25 Dec: "it onyl temporary saves when you exit their menu. unless of
            // course you save it as an out fit or character in our menu"; 29 Dec: "it would apply when you leave but not save until you click
            // save in our menu"). Clothes, hair, makeup and a tattoo, on each of the four they can be. Part of twolooks_tests.
            {
                printf("-- picks made in another mod's menu: on, and not saved until you save here (beta 27)\n");
                const uint32_t theirPants = 0xE1A32480u, coat = 0xD70F19E8u, bobHair = 0xD9500001u, lips = 0xD7286217u, ink = 0x2FD7BD5Du, noList = 0xD9500002u, nails = 0x11CF6789u, brows = 0x87DC3486u, dye = 0xD9500003u;
                g_fakeCat[theirPants] = kPants, g_fakeCat[coat] = 0xB82D0DBAu, g_fakeCat[bobHair] = kHair, g_fakeCat[lips] = kLips, g_fakeCat[ink] = 0x0D1F1B4Du, g_fakeCat[noList] = 0x5438003Cu, g_fakeCat[nails] = 0xB7F3ECA1u, g_fakeCat[brows] = 0xC9469A2Bu, g_fakeCat[dye] = kHairColour;
                const std::vector<uint32_t> picks = {theirPants, coat, bobHair, dye, lips, ink, nails, brows, noList};
                const auto all = [&](const std::vector<uint32_t>& v) { return std::all_of(v.begin(), v.end(), [&](uint32_t i) { return has(i); }); };
                const auto none = [&](const std::vector<uint32_t>& v) { return std::none_of(v.begin(), v.end(), [&](uint32_t i) { return has(i); }); };
                const auto come = [&](uint32_t it) { simLook.push_back(g_fakeCat[it]), simDefs.push_back(it); };
                const auto go = [&](uint32_t it) { metaped::removeItem(game::me(), it, nullptr); };
                const auto ofCat = [&](uint32_t cat) { std::vector<uint32_t> v; for (uint32_t i : now()) if (g_fakeCat[i] == cat) v.push_back(i); return v; };
                const auto hexed = [](uint32_t i) { char b[12]; snprintf(b, sizeof b, "%08X", i); return std::string(b); };
                // the menu's own files: which of V they say goes on them again
                const auto written = [&](const std::vector<uint32_t>& v) {
                    std::string all = twoText(), t;
                    for (const char* f : {"wear_look.ini", "faces.ini"}) {
                        const std::string s = file(state + f);
                        for (size_t i = 0; i < s.size();) {
                            const size_t e = std::min(s.find('\n', i), s.size());
                            const std::string line = s.substr(i, e - i);
                            if (line.find("_add=") != std::string::npos || line.find(".dressed=") != std::string::npos) all += line + "\n";
                            i = e + 1;
                        }
                    }
                    for (uint32_t i : v) if (all.find(hexed(i)) != std::string::npos) t += " " + hexed(i);
                    return t;
                };
                std::vector<uint32_t> listed;  // what the game's own list says is worn: their store dresses you through it
                const auto theirs = [&] {  // what their menu leaves on when it closes: new things, some in place of what was on
                    for (uint32_t i : ofCat(kPants)) go(i);
                    for (uint32_t i : ofCat(kHair)) go(i);
                    for (uint32_t i : ofCat(kHairColour)) go(i);
                    for (uint32_t i : picks) come(i), listed.push_back(i);
                    run(12), g_logged.clear();
                };
                const auto mine = [&](uint32_t it) {  // picked in this menu
                    faces::stopHairWatch();
                    for (uint32_t i : ofCat(g_fakeCat[it])) go(i);
                    come(it);
                    metaped::Worn x;
                    x.item = it, x.cat = g_fakeCat[it], x.key.lo = 0x44E21C9000000000ull | it, x.key.hi = 0xFF0F0011u, x.key.gender = 1, x.keyAt = 0;
                    wearlook::pieceOn(game::me(), x), run(12);
                };
                const auto live = [&](double secs) { for (int i = 0; i < int(secs * 30); ++i) run(1.0 / 30), wearlook::tick(g_simTime); };
                const auto autosave = [&] {
                    g_fakeHeld[uint32_t(g_leadHash)] = 0x77770001u, g_simTime += 700, run(3);
                    g_saveWaits = 1, g_saveRuns = 1;
                    for (int i = 0; i < 900 && g_fakeHeld[uint32_t(g_leadHash)]; ++i) run(1.0 / 30), wearlook::tick(g_simTime), failsafe::tick(g_simTime);
                    g_saveWaits = 0, metaped::simMark = 0xBBBB, g_fakeHeld[uint32_t(g_leadHash)] = 0x77770002u, run(2), g_saveRuns = 0;
                    for (int i = 0; i < 300; ++i) run(1.0 / 30), wearlook::tick(g_simTime), failsafe::tick(g_simTime);
                };
                // the game closed and started again, them as the game has them then
                const auto restart = [&](const std::vector<uint32_t>& gameHas) {
                    faces::testAgain(), wearlook::testReset(), library::testTwo(false), failsafe::testReset();
                    g_fadedOut = true, run(1), dressLucia(gameHas), run(1), g_fadedOut = false, live(60);
                };
                const uint32_t hash = g_leadHash;
                const uint64_t model = g_leadModel;
                const std::vector<uint32_t> jasons = {mHead, mEyes, mUp, mLow, mHair, mTee, mPants, mShoes};
                for (const auto& [him, ped, byList] : std::vector<std::array<bool, 3>>{{false, false, false}, {false, true, false}, {true, false, false}, {true, true, false}, {false, false, true}, {false, true, true}, {true, true, true}}) {
                    const std::string who = std::string(him ? "Jason" : "Lucia") + (ped ? "'s ped" : "") + (byList ? ", worn by the game's own list" : "");
                    listed = {0x465039C2u}, wardrobe::simKeeps = byList;
                    if (byList) wardrobe::simWardrobe = [&] { return listed; };
                    else wardrobe::simWardrobe = nullptr;
                    const int w = him ? 1 : 0;
                    if (him) g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull;
                    else g_leadHash = hash, g_leadModel = model;
                    const auto fresh = [&] {
                        listed = {0x465039C2u};
                        faces::forgetSwaps(w), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(him ? jasons : hers), run(2);
                        library::testTwo(true), run(30);
                        if (ped) faces::testWhole(him ? kMan2 : kWoman), jobs::runPosted(), run(30);
                    };
                    fresh();
                    CHECK(game::lead() == w && library::lookSlot(w) == (ped ? 1 : 0), "%s", who.c_str());
                    const std::vector<uint32_t> before = now(), pantsWere = ofCat(kPants), hairWas = ofCat(kHair);
                    const auto asBefore = [&] { return none(picks) && all(pantsWere) && all(hairWas); };
                    theirs();
                    CHECK(all(picks) && none(pantsWere) && none(hairWas), "%s: pants, a coat, hair and its color, lipstick, nails, brows, a tattoo and a piece in none of our lists, picked there: on", who.c_str());
                    CHECK(written(picks).empty() && written(hairWas) == (written(hairWas).empty() ? "" : " " + hexed(hairWas[0])), "%s: and in none of the menu's files (%s)", who.c_str(), written(picks).c_str());
                    autosave();
                    CHECK(all(picks) && none(pantsWere) && written(picks).empty(), "%s: still on after an autosave, still in no file (%s)", who.c_str(), written(picks).c_str());
                    if (library::lookSlot(w) == 1 || library::pedLookName(w).size()) {
                        flip();
                        CHECK(library::lookSlot(w) == (ped ? 0 : 1) && none(picks), "%s: the other look has none of it", who.c_str());
                        flip();
                        CHECK(all(picks) && none(pantsWere) && none(hairWas), "%s: and back: as left (%s)", who.c_str(), missing(picks).c_str());
                        CHECK(written(picks).empty(), "%s: a flip saves none of it (%s)", who.c_str(), written(picks).c_str());
                    }
                    {   // the other lead for a while
                        const std::vector<uint32_t> left = now();
                        g_leadHash = him ? hash : 0x072B3FF4u, g_leadModel = him ? model : 0xFBF1DAE41545B75Dull;
                        dressLucia(him ? hers : jasons), run(40);
                        CHECK(none(picks), "%s: the other lead has none of it", who.c_str());
                        g_leadHash = him ? 0x072B3FF4u : hash, g_leadModel = him ? 0xFBF1DAE41545B75Dull : model;
                        dressLucia(left), run(40);
                        CHECK(all(picks) && none(pantsWere), "%s: back from the other lead: as left", who.c_str());
                        CHECK(written(picks).empty(), "%s: a switch saves none of it (%s)", who.c_str(), written(picks).c_str());
                    }
                    mine(shades);
                    CHECK(all(picks) && has(shades) && written(picks).empty() && !written({shades}).empty(), "%s: something picked here meanwhile is kept, theirs isn't (%s)", who.c_str(), written(picks).c_str());
                    std::vector<uint32_t> gameHas = him ? jasons : hers;
                    restart(gameHas);
                    CHECK(asBefore() && has(shades), "%s: the game started again: the clothes and hair from before their menu, never bare legs, and what was picked here (%s)", who.c_str(), missing(before).c_str());

                    if (!ped) {  // the game's own save has them (a store's clothes come the same way): the game's word stands, one pair of pants, and nothing written
                        theirs();
                        restart(now());
                        CHECK(has(theirPants) && has(coat) && ofCat(kPants).size() == 1 && ofCat(kHair).size() == 1 && written(picks).empty(), "%s: the game's own save has theirs: as the game has them, no second pants or hair (%s;%s)", who.c_str(), missing(picks).c_str(), written(picks).c_str());
                        fresh();
                    }
                    // saved here: theirs from then on
                    theirs();
                    std::string title;
                    const std::string saved = saveNow(false, "", &title);
                    run(5);
                    std::string gone;
                    for (uint32_t i : picks) if (saved.find(hexed(i)) == std::string::npos) gone += " " + hexed(i);
                    CHECK(gone.empty(), "%s: saved as a character: every piece is in it (%s)", who.c_str(), gone.c_str());
                    CHECK(written(picks).size() == picks.size() * 9 && written(pantsWere).empty(), "%s: and it's yours now, in the menu's files too (%s)", who.c_str(), written(picks).c_str());
                    restart(gameHas);
                    // (as themselves the game has their tattoos and makeup in its own save, and what it put on stays)
                    CHECK(ped ? all(picks) && none(pantsWere) && none(hairWas) : all({theirPants, coat, bobHair, noList}), "%s: started again after the save: on (%s)", who.c_str(), missing(picks).c_str());

                    // an outfit keeps the clothes, and what it holds of the rest
                    fresh(), theirs();
                    const std::string outfit = saveNow(true, "", &title);
                    run(5), gone.clear();
                    for (uint32_t i : {theirPants, coat, noList}) if (outfit.find(hexed(i)) == std::string::npos) gone += " " + hexed(i);
                    CHECK(gone.empty() && written({theirPants, coat, noList}).size() == 27, "%s: saved as an outfit: the clothes are in it, and yours (%s;%s)", who.c_str(), gone.c_str(), written(picks).c_str());

                    // their pants off again with this menu: nothing of them, and none that were there before
                    fresh(), theirs();
                    faces::stopHairWatch(), go(theirPants), wearlook::pieceOff(game::me(), theirPants), run(3), mine(cutoffs);
                    restart(gameHas);
                    CHECK(none(picks) && has(cutoffs) && (!ped || g_fakeCat[cutoffs] == kPants || ofCat(kPants).empty()), "%s: others picked here in place of theirs: those stay, after a restart too (%s)", who.c_str(), missing({cutoffs}).c_str());
                }
                g_leadHash = hash, g_leadModel = model, metaped::simMark = 0, g_fakeHeld.clear(), wardrobe::simWardrobe = nullptr, wardrobe::simKeeps = false;

                // ---- 2.0.2 (Hanna, 31 Dec, with another mod's "Wear anything together" on: "things i didnt have originally were on my ped"): the game
                // takes nothing off for a new piece then, as this stand-in doesn't. Her log: a ped's own trousers under the skirt and a bra
                // under the T-shirt of the character she had saved.
                printf("-- nothing comes off for a new piece by itself (2.0.2)\n");
                const uint32_t skirt = 0xD9500011u, bra = 0x5D7F39CEu, specs = 0xD9500012u, theirSpecs = 0xD0478975u;
                g_fakeCat[skirt] = 0xA0E3AB7Fu, g_fakeCat[bra] = 0x96B79275u, g_fakeCat[theirSpecs] = util::joaat("specs"), g_fakeCat[specs] = util::joaat("specs");
                const auto pedOn = [&] {
                    faces::forgetSwaps(0), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(hers), run(2);
                    library::testTwo(true), run(30), faces::testWhole(kWoman), jobs::runPosted(), run(30);
                };
                const auto pick = [&](uint32_t it) {  // as a Wardrobe pick leaves it
                    faces::stopHairWatch(), come(it);
                    metaped::Worn x;
                    x.item = it, x.cat = g_fakeCat[it], x.key.lo = 0x44E21C9000000000ull | it, x.key.hi = 0xFF0F0011u, x.key.gender = 1, x.keyAt = 0;
                    wearlook::pieceOn(game::me(), x), run(12);
                };
                pedOn();
                CHECK(has(cutoffs) && has(aTee), "a ped with trousers and a top of her own");
                go(cutoffs), pick(skirt);
                CHECK(has(skirt) && !has(cutoffs), "a skirt in place of the trousers: the game took them off");
                restart(hers);
                CHECK(has(skirt) && !has(cutoffs) && has(aTee), "started again: the skirt, and not the look's trousers under it (%s)", missing({skirt}).c_str());
                restart(hers);
                CHECK(has(skirt) && !has(cutoffs), "and the next time");
                pedOn(), pick(skirt);
                CHECK(has(skirt) && has(cutoffs), "a skirt over the trousers, both kept on by the player's choice");
                restart(hers);
                CHECK(has(skirt) && has(cutoffs), "started again: still both");

                // a saved character over the ped
                const auto asCharacter = [&](const std::vector<uint32_t>& items) {
                    std::string l;
                    for (uint32_t i : items) { char b[90]; snprintf(b, sizeof b, "%s=%08X:%08X:44E21C90%08X:FF0F0411:1", l.empty() ? "" : ",", i, g_fakeCat[i], i); l += b; }
                    return l;
                };
                const auto putOn = [&](const std::vector<uint32_t>& items) { faces::stopHairWatch(), faces::wearOutfitOver(asCharacter(items), "Saved One", true), jobs::runPosted(), run(6); };
                pedOn(), come(bra), come(theirSpecs), run(3);
                putOn({theirPants, lTee, specs});
                CHECK(has(theirPants) && has(lTee) && has(specs) && none({bra, theirSpecs, cutoffs, aTee}), "a saved character: the ped's bra, glasses, trousers and top aren't under it (%s)", missing({theirPants, lTee, specs}).c_str());
                restart(hers);
                CHECK(has(theirPants) && has(lTee) && none({bra, theirSpecs, cutoffs, aTee}), "nor after a restart");
                pedOn(), come(theirSpecs), run(3);
                putOn({theirPants, lTee, bra, theirSpecs});
                CHECK(all({theirPants, lTee, bra, theirSpecs}), "one saved with both has both (%s)", missing({theirPants, lTee, bra, theirSpecs}).c_str());
                pedOn(), go(aTee), come(bra), run(3);
                putOn({theirPants});
                CHECK(has(theirPants) && none({bra, aTee}), "one saved without a top: as it was saved");

                // and back to her own
                pedOn(), come(bra), come(theirSpecs), run(3);
                wearlook::takeOff(nullptr), jobs::runPosted(), run(6);
                CHECK(none({bra, theirSpecs, cutoffs}) && all(hers), "Lucia herself: nothing of the ped's stays on her (%s)", missing(hers).c_str());

                // ---- Hanna, 1 Jan: "make sure the outfit we have saved already only remembers what was on that outfit bc it was adding new stuff".
                // What a save puts on is what's in it, with the game's own rule on and off, over a ped and over her own look, and its file stays as it is.
                printf("-- a save puts on what's in it and nothing else (2.0.2)\n");
                const uint32_t chain = dNecklace, lace = 0x259C5079u, skirt2 = 0xD9500021u;
                g_fakeCat[lace] = 0x259C50u, g_fakeCat[skirt2] = 0xA0E3AB7Fu;
                const auto cloth = [&] {
                    std::vector<uint32_t> v;
                    for (uint32_t i : now()) if (metaped::Worn x; x.item = i, x.cat = g_fakeCat[i], wardrobe::clothing(i, x.cat) || wardrobe::loosePiece(i, x.cat)) v.push_back(i);
                    return sorted(v);
                };
                const auto differs = [&](const std::vector<uint32_t>& want) {
                    std::string t;
                    const std::vector<uint32_t> v = cloth();
                    for (uint32_t i : want) if (!std::count(v.begin(), v.end(), i)) t += " -" + hexed(i);
                    for (uint32_t i : v) if (!std::count(want.begin(), want.end(), i)) t += " +" + hexed(i);
                    return t;
                };
                for (const bool rule : {false, true}) for (const bool person : {false, true}) {
                    const std::string who = std::string(person ? "a character" : "an outfit") + (rule ? "" : ", with the game's rule off");
                    const std::vector<uint32_t> leftovers = {bra, theirSpecs, chain, coat, skirt2, hat};
                    const auto start = [&] {
                        g_gameRule = g_oneEach = false;
                        pedOn();
                        pick(skirt2), pick(hat), pick(chain);                // picked here before
                        for (uint32_t i : {bra, theirSpecs, coat}) come(i);  // the ped's own, and another mod's
                        run(150), g_gameRule = g_oneEach = rule;
                    };
                    const auto saved = [&](const char* name, const std::vector<uint32_t>& items, bool self) {
                        if (person) character((std::string(name) + ".json").c_str(), name, tokens(items), shapeOf(kWoman, 0, "", false)), made.push_back(both + name + ".json");
                        else outfitFile((std::string(name) + ".json").c_str(), name, (self ? "only:clothes,self:worn,under:worn," : "only:clothes,under:worn,") + tokens(items));
                        return (person ? both : outfits) + name + ".json";
                    };
                    const std::string tag = util::fmt("x%d%d", rule, person);
                    const std::vector<uint32_t> plain = {theirPants, lTee, specs}, mix = {skirt, theirPants, lTee, bra};
                    const std::string a = saved((tag + "a").c_str(), plain, true), b = saved((tag + "b").c_str(), mix, true), aWas = file(a), bWas = file(b);
                    const char* list = person ? "SP Characters" : "SP Outfits";
                    start(), frames(40);
                    top(), load(list, tag + "a"), run(6);
                    CHECK(differs(plain).empty(), "%s: what's in it, none of what was on before (%s)", who.c_str(), differs(plain).c_str());
                    live(60), autosave();
                    CHECK(differs(plain).empty() && written(leftovers).empty(), "%s: nor later, nor in what the menu keeps by itself (%s;%s)", who.c_str(), differs(plain).c_str(), written(leftovers).c_str());
                    restart(hers);
                    CHECK(differs(plain).empty(), "%s: nor after a restart (%s)", who.c_str(), differs(plain).c_str());
                    start(), g_brings = {{theirPants, bra}, {lTee, coat}};  // something comes on with its pieces, while it goes on
                    for (uint32_t i : {bra, coat}) go(i);
                    run(60), top(), load(list, tag + "a"), run(6), g_brings.clear();
                    CHECK(differs(plain).empty(), "%s: a piece that came on with one of its own isn't left on either (%s)", who.c_str(), differs(plain).c_str());
                    start(), go(coat), run(60), top(), press(list, tag + "a");  // and one just as the last of it is on: another mod's or the game's, so it's only for now
                    if (!jobs::runPosted() && !person) key(VK_RETURN);
                    jobs::runPosted(), come(coat), live(60);
                    CHECK(has(coat) && written({coat}).empty(), "%s: nor is one that came as it landed taken for a piece of the save (%s)", who.c_str(), written({coat}).c_str());
                    if (!rule) {
                        start(), top(), load(list, tag + "b"), run(6);
                        CHECK(differs(mix).empty(), "%s: a skirt over trousers and a bra under a top, saved together, come back together (%s)", who.c_str(), differs(mix).c_str());
                        restart(hers);
                        CHECK(differs(mix).empty(), "%s: after a restart too (%s)", who.c_str(), differs(mix).c_str());
                    }
                    CHECK(file(a) == aWas && file(b) == bWas, "%s: its file is as it was", who.c_str());
                }
                g_gameRule = g_oneEach = false;
                {   // saved as clothes only, with no word of makeup and tattoos: those stay, the rest is as saved
                    outfitFile("xonly.json", "xonly", "only:clothes,under:worn," + tokens({theirPants, lTee}));
                    pedOn();
                    for (uint32_t i : {bra, theirSpecs, ink}) come(i);
                    run(150), frames(40), top(), load("SP Outfits", "xonly"), run(6);
                    CHECK(differs({theirPants, lTee}).empty() && has(ink), "one saved as clothes only: its clothes and no others, and the tattoo stays (%s)", differs({theirPants, lTee}).c_str());
                }
                // over her own look the game's wardrobe does the dressing, which the stand-in hasn't: the last step of it, every piece as saved
                for (const bool person : {false, true}) {
                    faces::forgetSwaps(0), remove((state + "wear_look.ini").c_str()), wearlook::testReset(), dressLucia(hers), run(2), library::testTwo(true), run(30);
                    for (uint32_t i : {bra, theirSpecs, coat}) come(i);
                    std::vector<uint32_t> want = {theirPants, lTee, specs}, all = hers;
                    all.erase(std::remove_if(all.begin(), all.end(), [&](uint32_t i) { const auto c = cloth(); return std::count(c.begin(), c.end(), i) != 0; }), all.end());
                    all.insert(all.end(), want.begin(), want.end());
                    wardrobe::testAsSaved((person ? "" : "only:clothes,") + tokens(all), "Saved One"), run(6);
                    CHECK(differs(want).empty(), "%s over her own look: what's in it and nothing else (%s)", person ? "a character" : "clothes only", differs(want).c_str());
                }
#include "wheelclothes_tests.inc"
#include "afresh_tests.inc"
            }
