            // ---- 2.0.1 (Hanna, 31 Dec: "any changes that are exclusive to any other mod like clothing [...] it should save them even if someone
            // doesnt have them. if they dont it will say you dont have all assets for this outift"). Part of twolooks_tests
            {
                printf("== pieces of a mod this PC doesn't have: in the save, said, and back with the mod (2.0.1)\n");
                const std::vector<uint32_t> own = now();
                ownList = true, g_versions = true;
                const uint32_t jacket = 0xE9100001u, pants = 0xE9100002u, cap = 0xE9100003u, locks = 0xE9100004u, plain = 0xD9110001u, shoes2 = 0xD9110002u, kJacket = 0xB82D0DBAu, kHats = 0x9925C067u;
                const std::vector<uint32_t> theirs = {jacket, pants, cap, locks};
                g_fakeCat[jacket] = g_fakeCat[plain] = kJacket, g_fakeCat[pants] = kPants, g_fakeCat[shoes2] = kShoes, g_fakeCat[cap] = kHats, g_fakeCat[locks] = kHair;
                for (uint32_t i : theirs) metaped::simKeyless.insert(i);
                const auto hexed = [](uint32_t i) { char b[12]; snprintf(b, sizeof b, "%08X", i); return std::string(b); };
                const auto go = [&](uint32_t it) { metaped::removeItem(game::me(), it, nullptr); };
                const auto ofCat = [&](uint32_t cat) { std::vector<uint32_t> v; for (uint32_t i : now()) if (g_fakeCat[i] == cat) v.push_back(i); return v; };
                const auto come = [&](uint32_t it) {  // as another mod puts one on
                    for (uint32_t i : ofCat(g_fakeCat[it])) go(i);
                    simLook.push_back(g_fakeCat[it]), simDefs.push_back(it), kits::simWorn[it] = 0x44E21C90u, metaped::simLods[it] = 0x0F;
                };
                const auto mine = [&](uint32_t it) {  // picked in this menu
                    put(it, "Picked");
                };
                const auto inFile = [&](const std::string& title, const char* dir) { for (const std::string& f : files(dir)) if (const std::string t = file(g_root + "mods/SolaceVI/library/" + dir + "/" + f); t.find("\"name\": \"" + title + "\"") != std::string::npos) return t; return std::string(); };
                const auto holds = [&](const std::string& t, const std::vector<uint32_t>& v) {  // each as the piece it was, with its key (clothes: in their version)
                    std::string no;
                    for (uint32_t i : v) if (t.find(hexed(i) + ":" + hexed(g_fakeCat[i]) + (i == locks ? "" : ":44E21C90" + hexed(i))) == std::string::npos) no += " " + hexed(i);
                    return no;
                };
                const auto loadIt = [&](const char* list, const std::string& name) { g_logged.clear(), top(), load(list, name), run(6); };
                const auto replace = [&](const char* list, const std::string& name) {
                    top(), goTo(list), key(VK_RETURN), frames(4);
                    if (rowOf(name.c_str()) < 0) goTo("Peds"), key(VK_RETURN), frames(4);
                    goTo(name.c_str()), key(VK_RIGHT), frames(4);
                    goTo(std::string(list) == "SP Outfits" ? "Replace With What I Have On" : "Replace With My Character Now"), key(VK_RETURN), jobs::runPosted(), run(2);
                };
                const auto told = [&] { return logged("You don't have all assets for"); };
                const auto noMod = [&] { metaped::simAbsent = {jacket, pants, cap, locks}; for (uint32_t i : theirs) go(i), kits::simWorn.erase(i), metaped::simLods.erase(i); };

                faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(own), run(4);
                faces::testWhole(kWoman), jobs::runPosted(), run(50);
                // with the mod: saved as an outfit and as a character, exact
                for (uint32_t i : theirs) come(i);
                run(6);
                std::string outfit, person, bare;
                top(), saveNow(true, "", &outfit), run(4), top(), saveNow(false, "", &person), run(4);
                CHECK(holds(inFile(outfit, "outfits"), theirs).empty(), "an outfit holds them, each by its own number and version (not:%s)", holds(inFile(outfit, "outfits"), theirs).c_str());
                CHECK(holds(inFile(person, "both"), theirs).empty(), "a character too (not:%s)", holds(inFile(person, "both"), theirs).c_str());
                loadIt("SP Outfits", outfit);
                CHECK(told() == 0 && has(jacket) && has(pants) && has(cap), "put on with the mod here: all of it, nothing said");
                for (uint32_t i : {jacket, cap, pants}) go(i);
                mine(cutoffs), mine(aHair), top(), saveNow(true, "", &bare), run(4);

                // ---- without it
                noMod();
                loadIt("SP Outfits", bare);
                CHECK(told() == 0, "an outfit with none of them: nothing said");
                loadIt("SP Outfits", outfit);
                CHECK(told() == 1 && logged("Missing here: 4 (") == 1 && logged(", except ") == 0, "the outfit without the mod: said once, with how many (%d, %d)", told(), logged(", except "));
                CHECK(has(tank) || !ofCat(kTank).empty() || !ofCat(kTee).empty(), "the rest of it is on");
                for (uint32_t i : theirs) CHECK(!has(i), "(%08X isn't)", i);
                CHECK(!ofCat(kPants).empty() || !ofCat(0x917311A8u).empty(), "and no bare legs");
                run(60);
                top(), goTo("SP Outfits"), key(VK_RETURN), frames(4), goTo("Peds"), key(VK_RETURN), frames(4), goTo(outfit.c_str()), key(VK_RIGHT), frames(4);
                CHECK(rowOf("You Don't Have All Assets") == 0, "and its page says so");
                // changed somewhere else and saved over: still in it
                mine(shoes2), replace("SP Outfits", outfit);
                CHECK(holds(inFile(outfit, "outfits"), theirs).empty() && inFile(outfit, "outfits").find(hexed(shoes2)) != std::string::npos,
                      "other shoes, and saved over: they're still in it (not:%s)", holds(inFile(outfit, "outfits"), theirs).c_str());
                CHECK(logged("in it, though the mod they're from isn't on this PC") == 1, "and the log says so");
                // saved as a new one: what isn't seen on them in another piece's place
                std::string second;
                top(), saveNow(true, "", &second), run(4);
                CHECK(holds(inFile(second, "outfits"), {jacket, cap}).empty() && !holds(inFile(second, "outfits"), {pants}).empty(), "a new save has the jacket and the cap; the pants seen are the ones on");
                loadIt("SP Outfits", outfit), run(60);
                // the other look and back, and the game started again
                flip(), flip();
                replace("SP Outfits", outfit);
                CHECK(holds(inFile(outfit, "outfits"), theirs).empty(), "after a switch to My Lucia and back, saved over: still in it (not:%s)", holds(inFile(outfit, "outfits"), theirs).c_str());
                library::testTwo(false), run(60);
                replace("SP Outfits", outfit);
                CHECK(holds(inFile(outfit, "outfits"), theirs).empty(), "after a restart too (not:%s)", holds(inFile(outfit, "outfits"), theirs).c_str());
                // that part changed: then it's what you picked
                mine(plain), replace("SP Outfits", outfit);
                CHECK(!holds(inFile(outfit, "outfits"), {jacket}).empty() && holds(inFile(outfit, "outfits"), {pants, cap}).empty() && inFile(outfit, "outfits").find(hexed(plain)) != std::string::npos,
                      "another jacket picked and saved over: that one, and the rest is still in it (not:%s)", holds(inFile(outfit, "outfits"), theirs).c_str());

                // nothing but theirs in it
                outfitFile("missing-only.json", "Only Theirs", "only:clothes,=E9100001:B82D0DBA:44E21C90E9100001:FF0F0411:1"), top(), frames(40);
                loadIt("SP Outfits", "Only Theirs");
                CHECK(told() == 1 && logged("didn't go on:") == 0 && has(plain) && (!ofCat(kPants).empty() || !ofCat(0x917311A8u).empty()), "an outfit of only their jacket: said, and the one from before stays on");

                // ---- a character: the hair as well
                loadIt("SP Characters", person);
                CHECK(told() == 1 && logged(", except ") == 0, "a character: said once (%d)", told());
                CHECK(!ofCat(kHair).empty(), "and never without hair");
                run(60), mine(shoes2), replace("SP Characters", person);
                CHECK(holds(inFile(person, "both"), theirs).empty(), "saved over: all still in it (not:%s)", holds(inFile(person, "both"), theirs).c_str());
                loadIt("SP Outfits", bare), run(60);
                replace("SP Characters", person);
                CHECK(!holds(inFile(person, "both"), {jacket}).empty() && !holds(inFile(person, "both"), {pants}).empty(), "another outfit on, and saved over: that outfit, and none of theirs");

                // ---- the mod is there: whole again
                metaped::simAbsent.clear();
                loadIt("SP Outfits", outfit);
                CHECK(told() == 0 && has(pants) && has(cap) && has(plain) && ofCat(kPants).size() == 1, "with the mod back: whole again, nothing said");
                // a piece that's here and only won't go on is said as before
                metaped::simNoLoad.insert(cap);
                loadIt("SP Outfits", bare), loadIt("SP Outfits", outfit);
                CHECK(told() == 0 && logged("didn't load it") > 0, "one the game has and doesn't load: said as before");
                metaped::simNoLoad.erase(cap);

                ownList = false, g_versions = false, kits::simWorn.clear();
                for (uint32_t i : theirs) metaped::simKeyless.erase(i), g_fakeCat.erase(i);
                top(), faces::forgetSwaps(0), wearlook::testReset(), library::testTwo(true), dressLucia(own), run(6);
            }
