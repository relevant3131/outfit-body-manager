    // Part of loadTests (menu_test.cpp).
    printf("== a saved piece comes back as exactly that piece, or it's said that it didn't (2.0.0 beta 4.1)\n");
    {   // Nate, 27 Dec, and his log, 16:41:36 to 16:42:59: a camo hat put on with another mod (F7374860, "Hat 78" in our other lists), saved
        // in an outfit, came back as the cap 78F5BF12, which the kit tables name for 30 different hats; on the next load the cap came off
        // and she had none; and so on by turns, each time with "the game has no version of it for this body".
        const uint32_t camo = 0xF7374860u, cap = 0x78F5BF12u, kBase = 0x44E21C90u, kGlasses = 0xD49A5421u, theirPants = 0xF77ADD2Fu, theirShades = 0xF5C570D7u;
        const auto keylessWas = metaped::simKeyless;
        const auto noKeyWas = metaped::simNoKey;
        const auto noLoadWas = metaped::simNoLoad;
        g_fakeCat[camo] = g_fakeCat[cap] = kHat, g_fakeCat[theirPants] = kPants, g_fakeCat[theirShades] = kGlasses;
        for (uint32_t it : {camo, cap, theirPants, theirShades, tank, hat, cutoffs}) metaped::simKeyless.insert(it);
        kits::simWorn.clear(), g_versions = true;
        wardrobe::testForgetWorked();
        auto otherMod = [&](uint32_t item, uint32_t version) { simLook.push_back(g_fakeCat[item]), simDefs.push_back(item), kits::simWorn[item] = version, metaped::simLods[item] = 0x0F; };
        auto gone = [&](uint32_t item) {
            for (size_t i = simDefs.size(); i-- > 0;) if (simDefs[i] == item) simDefs.erase(simDefs.begin() + i), simLook.erase(simLook.begin() + i);
        };
        auto said = [&](size_t from, const char* what) {
            for (size_t i = from; i < g_log.size(); ++i) if (g_log[i].find(what) != std::string::npos) return true;
            return false;
        };
        load("My Characters", "Load Anna"), settle(300);
        for (uint32_t it : {hat, shades, jeans, cutoffs}) gone(it);
        otherMod(camo, kBase), otherMod(theirPants, kBase), otherMod(theirShades, kBase);
        settle(120);
        std::string redneck;
        ownList = true;
        std::string t = saveNow(true, "", &redneck);
        ownList = false;
        CHECK(t.find("=F7374860:9925C067:44E21C90F7374860:FF0F0411:1") != std::string::npos, "the hat is saved as itself, with its key");
        settle(300), load("My Characters", "Load Anna"), settle(300);
        CHECK(!isOn(camo), "another character: it's off");
        for (int turn = 1; turn <= 4; ++turn) {
            const size_t from = g_log.size();
            load("My Outfits", redneck);
            CHECK(isOn(camo) && !isOn(cap) && isOn(theirPants) && isOn(theirShades), "load %d in a row: the camo hat, never the cap", turn);
            CHECK(!said(from, ", except ") && !said(from, "isn't on as it was saved"), "and nothing is said to be missing");
            settle(300);
        }
        // the save as beta 4 left it in the look: the hat's item with the cap's key
        load("My Characters", "Load Anna"), settle(300);
        outfitFile("exact-old.json", "Old Record", "=DD11CE7B:3F50F104,=F7374860:9925C067:44E21C9078F5BF12:FF0F0411:1");
        frames(40);
        load("My Outfits", "Old Record");
        CHECK(isOn(camo) && !isOn(cap), "a save that holds the hat with the cap's key: the hat");
        settle(300), load("My Characters", "Load Anna"), settle(300);
        // a save with the item and no key at all
        outfitFile("exact-keyless.json", "Keyless", "=DD11CE7B:3F50F104,=F7374860:9925C067");
        frames(40);
        size_t from = g_log.size();
        load("My Outfits", "Keyless");
        CHECK(isOn(camo) && !isOn(cap) && !said(from, ", except "), "a save with no key for it: its own item all the same");
        settle(300), load("My Characters", "Load Anna"), settle(300);
        // it doesn't load: no cap in its place, and the true reason, each time
        metaped::simNoLoad.insert(camo);
        for (int turn = 1; turn <= 2; ++turn) {
            from = g_log.size();
            load("My Outfits", redneck);
            CHECK(!isOn(camo) && !isOn(cap) && isOn(theirPants), "the game doesn't load it (%d): no other cap goes on for it", turn);
            CHECK(said(from, "except Hat 78 (the game didn't load it)"), "and that's what is said");
            settle(300);
        }
        metaped::simNoLoad = noLoadWas;
        wardrobe::testForgetWorked();
        g_fakeNever.insert(camo);
        from = g_log.size();
        load("My Outfits", redneck);
        CHECK(!isOn(camo) && !isOn(cap) && said(from, "except Hat 78 (the game refused it on this body)"), "the game refuses it: said so too");
        g_fakeNever.erase(camo);
        settle(300), load("My Outfits", redneck);
        CHECK(isOn(camo), "and once it takes it again, it's on");
        settle(300);
        // picked in our own menu: the hat itself, also while the cap is on for another; a stand-in only when it won't come, and said
        gone(camo), gone(cap), wardrobe::testForgetWorked();
        int right = 0, all = 0, told = 0;
        std::vector<uint32_t> hats;
        for (const auto& v : wardrobe::testVersions()) if (v[2] == cap) hats.push_back(v[0]);
        for (uint32_t it : hats) {
            g_fakeCat[it] = kHat, metaped::simKeyless.insert(it);
            wardrobe::testWear(lucia, it), jobs::runPosted();
            ++all, right += isOn(it) && !isOn(cap);
        }
        CHECK(all >= 30 && right == all, "the %d hats that share that cap, picked in our menu: each is itself (%d)", all, right);
        for (uint32_t it : hats) metaped::simNoLoad.insert(it);
        for (uint32_t it : hats) {
            from = g_log.size();
            wardrobe::testWear(lucia, it), jobs::runPosted();
            told += isOn(cap) && !isOn(it) && said(from, "so a similar one is on instead");
        }
        CHECK(told == all, "none of them loads: the cap, and it's said that it's only a similar one (%d of %d)", told, all);
        ownList = true;
        std::string capName;
        t = saveNow(true, "", &capName);
        ownList = false;
        CHECK(t.find("=78F5BF12:9925C067") != std::string::npos && t.find("=F7374860") == std::string::npos, "saved then: what's seen, the cap");
        metaped::simNoLoad = noLoadWas;
        wardrobe::testWear(lucia, camo), jobs::runPosted();
        CHECK(isOn(camo) && !isOn(cap), "and with the cap on, a hat that does load takes its place");
        // the same item in another version is another piece
        {
            uint32_t item = 0, one = 0, two = 0;
            std::map<uint32_t, uint32_t> firstOf;
            for (const auto& v : wardrobe::testVersions()) {
                const auto f = firstOf.insert({v[0], v[1]});
                if (!f.second) { item = v[0], one = f.first->second, two = v[1]; break; }
            }
            g_fakeCat[item] = kGlasses, metaped::simKeyless.insert(item);
            load("My Characters", "Load Anna"), settle(300);
            gone(shades), gone(theirShades), otherMod(item, two), settle(120);
            ownList = true;
            std::string second;
            t = saveNow(true, "", &second);
            ownList = false;
            char want[64];
            snprintf(want, sizeof want, "=%08X:D49A5421:%08X%08X", item, two, item);
            CHECK(t.find(want) != std::string::npos, "a piece in the second of its versions is saved in that one (%s)", want);
            gone(item), otherMod(item, one), settle(60);
            load("My Outfits", second);
            CHECK(isOn(item) && kits::simWorn[item] == two, "with the first one on, the load puts the second one on (%08X)", kits::simWorn[item]);
            settle(300);
            load("My Outfits", second);
            CHECK(isOn(item) && kits::simWorn[item] == two, "and again");
            wardrobe::testPickExtra(item, one), jobs::runPosted();
            CHECK(isOn(item) && kits::simWorn[item] == one, "the first one picked in our menu goes on over the second: not \"already wearing\"");
            char keyless[96];
            snprintf(keyless, sizeof keyless, "=DD11CE7B:3F50F104,=%08X:D49A5421", item);
            settle(300), load("My Characters", "Load Anna"), settle(300);
            outfitFile("exact-unsure.json", "Unsure", keyless);
            frames(40);
            from = g_log.size();
            load("My Outfits", "Unsure");
            CHECK(isOn(item) && said(from, "was saved without its exact version"), "an old save that doesn't say which version: on, and said that it may be another");
        }
        // a shop's piece in a version the shop doesn't have
        settle(300), load("My Characters", "Load Anna"), settle(300);
        gone(shades), otherMod(shades, 0x0BADCAFEu), metaped::simKeyless.insert(shades), settle(120);
        ownList = true;
        std::string shopName;
        t = saveNow(true, "", &shopName);
        ownList = false;
        CHECK(t.find("=815E5587:D49A5421:0BADCAFE815E5587") != std::string::npos, "a shop's glasses in another version, put on by another mod: saved in that version");
        gone(shades), settle(60), load("My Outfits", shopName);
        CHECK(isOn(shades) && kits::simWorn[shades] == 0x0BADCAFEu, "and back in it (%08X)", kits::simWorn[shades]);
        CHECK(wardrobe::displayName(0xE1A32478u, 0x1D79B81Cu) == "Hat (not in our lists)", "a hat no list has gets a plain name");

        // Nate: "i want it to always save that exact piece not just fix it for this specific hat": every version of every piece of our
        // other lists, and as many in no list at all, put on by another mod, saved, taken off, and put back both ways.
        settle(300), load("My Characters", "Load Anna"), settle(300);
        struct P { uint32_t item, version, alt; };
        std::vector<P> every;
        size_t standIns = 0;
        for (const auto& v : wardrobe::testVersions()) every.push_back({v[0], v[1], v[2]}), standIns += v[2] != 0;
        const size_t listed = every.size();
        for (uint32_t i = 0; i < 3000; ++i) every.push_back({0xE7000000u + i * 7919u, i % 3 ? 0xA0000000u + i * 104729u : kBase, 0});
        const uint32_t places[] = {kHat, kGlasses, kPants, kShoes, kTank, 0xB82D0DBAu, 0xEABE0032u, 0x7FE84E9Eu, 0x7939AA29u, 0x284F1925u, 0xE42FA6F7u, 0xA0D27180u, 0x8D150D40u, 0x7505EF42u, 0x2BBA24D3u, 0x7B420F92u};
        const size_t kAtOnce = sizeof places / sizeof *places;
        const std::vector<uint64_t> defsWas = simDefs;
        const auto lookWas = simLook;
        const auto catWas = g_fakeCat;
        size_t badToken = 0, badBack = 0, extraOn = 0, badOther = 0, badSecond = 0, notSaid = 0, wrongInstead = 0, failing = 0, done = 0;
        const double swapped = wearlook::lookOn(lucia);
        for (size_t at = 0, end = 0, round = 0; at < every.size(); at = end, ++round) {
            end = std::min(at + kAtOnce, every.size());
            simLook.clear(), simDefs.clear(), kits::simWorn.clear(), metaped::simLods.clear(), metaped::simRequests.clear();
            std::vector<P> set;
            std::set<uint32_t> items;
            for (size_t i = at; i < end; ++i) {
                if (!items.insert(every[i].item).second) { every.push_back(every[i]); continue; }  // another version of one in this set: later
                set.push_back(every[i]);
                g_fakeCat[every[i].item] = places[i - at], metaped::simKeyless.insert(every[i].item);
                if (every[i].alt && !g_fakeCat.count(every[i].alt)) g_fakeCat[every[i].alt] = places[i - at], metaped::simKeyless.insert(every[i].alt);
                otherMod(every[i].item, every[i].version);
            }
            const std::string saved = wardrobe::testSaved(lucia);
            for (const P& x : set) {
                char b[64];
                snprintf(b, sizeof b, "=%08X:%08X:%08X%08X:", x.item, g_fakeCat[x.item], x.version, x.item);
                badToken += saved.find(b) == std::string::npos;
            }
            const std::vector<metaped::Worn> want = wardrobe::testRead(saved);
            auto check = [&](size_t* bad, const std::set<uint32_t>& cant) {
                for (const P& x : set) *bad += cant.count(x.item) ? isOn(x.item) : !isOn(x.item) || kits::simWorn[x.item] != x.version;
                for (uint64_t d : simDefs) if (!items.count(uint32_t(d)) && uint32_t(d) >> 24 != 0xD1 && uint32_t(d) != red && ++extraOn <= 5)  // (Anna, whose look is built again when a piece is refused)
                    printf("   also on: %08X\n", uint32_t(d));
            };
            simLook.clear(), simDefs.clear(), kits::simWorn.clear(), metaped::simLods.clear(), metaped::simRequests.clear();
            wardrobe::copyOnto(lucia, want, "every piece");  // over a swap
            check(&badBack, {});
            wardrobe::copyOnto(lucia, want, "every piece");
            check(&badSecond, {});
            simLook.clear(), simDefs.clear(), kits::simWorn.clear(), metaped::simLods.clear(), metaped::simRequests.clear();
            simLook.push_back(kHead), simDefs.push_back(aHead);
            items.insert(aHead);
            std::vector<metaped::Worn> left;
            wardrobe::testExactly(lucia, want, &left);  // and without one
            check(&badOther, {});
            // one of them doesn't load any more: it's off, its reason is known, and nothing is on in its place
            if (round % 8 == 0) {
                simLook.clear(), simDefs.clear(), kits::simWorn.clear(), metaped::simLods.clear(), metaped::simRequests.clear();
                const P& x = set[(round / 8) % set.size()];
                metaped::simNoLoad.insert(x.item);
                wardrobe::copyOnto(lucia, want, "every piece");
                metaped::Worn w;
                w.item = x.item, w.cat = g_fakeCat[x.item];
                notSaid += wardrobe::whyNot(lucia, w) != wardrobe::NotOn::NotLoaded;
                check(&wrongInstead, {x.item});
                metaped::simNoLoad.erase(x.item);
                wardrobe::testForgetWorked(), ++failing;
            }
            done += set.size();
        }
        printf("   %zu pieces: %zu versions in our lists (%zu with a stand-in), 3000 in none; %zu tries at one that doesn't load; %s\n", done, listed, standIns, failing, swapped ? "over a look" : "no look");
        CHECK(standIns > 3000 && done >= listed + 3000, "all of them were tried (%zu of %zu)", done, listed + 3000);
        CHECK(!badToken, "each is saved as its item in its version (%zu not)", badToken);
        CHECK(!badBack && !badSecond, "each comes back as that very piece over a swap, twice in a row (%zu and %zu not)", badBack, badSecond);
        CHECK(!badOther, "and without a swap (%zu not)", badOther);
        CHECK(!wrongInstead && !notSaid, "one that doesn't load is off and known to be, not swapped for another (%zu, %zu)", wrongInstead, notSaid);
        CHECK(!extraOn, "and nothing else is ever on (%zu)", extraOn);
        simDefs = defsWas, simLook = lookWas, g_fakeCat = catWas;
        g_versions = false, kits::simWorn.clear();
        metaped::simKeyless = keylessWas, metaped::simNoKey = noKeyWas, metaped::simNoLoad = noLoadWas, metaped::simLods.clear(), metaped::simRequests.clear();
        wardrobe::testForgetWorked();
        settle(300), load("My Characters", "Load Cleo Clean"), settle(300);
    }
