    // Saves of an older version on this one (Nate, 28 Dec: "this shouldnt break any existing clothing or characters we have right now when we
    // update"). Part of loadTests, twice: for Jason and Lucia, and with OBM_SAVES_OWN for a ped of your own. It does nothing without
    // OBM_SAVES_DIR; tests/menu/saves.sh puts this same file into the older versions, has them write their saves there (OBM_SAVES=write), and
    // then has every version load them (OBM_SAVES=read) and say what's on afterwards, piece by piece.
    if (const char* svDir = getenv("OBM_SAVES_DIR")) {
        const std::string dir = std::string(svDir) + "/", libDir = g_root + "mods/OutfitBodyManager/library/";
        const bool writes = std::string(getenv("OBM_SAVES")) == "write";
        FILE* out = fopen((dir + (writes ? "written.txt" : std::string("read-by-") + getenv("OBM_SAVES_BY") + ".txt")).c_str(), "ab");
        ui::refresh();
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        const bool sp = rowOf("SP Outfits") >= 0;
        const char* const kOutfits = sp ? "SP Outfits" : "My Outfits";
        const char* const kCharacters = sp ? "SP Characters" : "My Characters";
        auto listOf = [&](const std::string& kind) { return kind == "outfits" ? kOutfits : kind == "both" ? kCharacters : "Bodies"; };
        auto svOn = [&] { std::vector<uint32_t> v; for (uint64_t d : simDefs) v.push_back(uint32_t(d)); std::sort(v.begin(), v.end()); std::string s; for (uint32_t i : v) s += util::fmt("%s%08X", s.empty() ? "" : " ", i); return s; };
        auto svShape = [&](const std::string& who) { return who == "own" ? bodyshape::bodyText() : bodyshape::bodyText(who.c_str()); };
        auto svNames = [&](const std::string& kind) { std::set<std::string> v; for (const auto& e : std::filesystem::directory_iterator(libDir + kind)) v.insert(e.path().filename().string()); return v; };
        auto svTitle = [&](const std::string& text) { size_t at = text.find("\"name\":"); if (at == std::string::npos) return std::string(); at = text.find('"', at + 7) + 1; return text.substr(at, text.find('"', at) - at); };
        // KIND saved now, from the menu: the file goes to the shared folder with what was on
        auto svSave = [&](const std::string& who, const std::string& kind, const std::string& what) {
            const auto was = svNames(kind);
            std::vector<uint32_t> list;
            for (uint64_t d : simDefs) list.push_back(uint32_t(d));
            wardrobe::simCurrent = tokens(list);  // as the game tells it
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            ui::refresh(), frames(3);
            press(listOf(kind), kind == "outfits" ? "Save My Outfit" : kind == "both" ? "Save My Character" : "Save My Body");
            jobs::runPosted(), frames(6), jobs::runPosted(), frames(3);
            wardrobe::simCurrent.clear();
            std::string file;
            for (const std::string& f : svNames(kind)) if (!was.count(f)) file = f;
            CHECK(!file.empty(), "saved: %s, %s, %s", who.c_str(), kind.c_str(), what.c_str());
            if (file.empty()) return;
            const std::string text = fileText(libDir + kind + "/" + file), name = who + "-" + what + "-" + kind + ".json";
            if (FILE* f = fopen((dir + name).c_str(), "wb")) fwrite(text.data(), 1, text.size(), f), fclose(f);
            fprintf(out, "%s\t%s\t%s\t%s\t%s\t%s\n", name.c_str(), who.c_str(), kind.c_str(), svTitle(text).c_str(), svOn().c_str(), svShape(who).c_str());
            remove((libDir + kind + "/" + file).c_str());
        };
        auto svAll = [&](const std::string& who, const std::string& what) { for (const char* k : {"outfits", "both", "bodies"}) svSave(who, k, what); };
        // every save of WHO that lies there: the file into the library as it is, WHO in something else (ONTO), the save on
        auto svRead = [&](const std::string& who, const std::function<void()>& onto, const std::string& tag) {
            const std::string listText = fileText(dir + "written.txt");
            for (size_t at = 0; at < listText.size();) {
                const size_t end = listText.find('\n', at);
                const std::string line = listText.substr(at, end - at);
                at = end == std::string::npos ? listText.size() : end + 1;
                std::vector<std::string> f;
                for (size_t a = 0;;) { const size_t b = line.find('\t', a); f.push_back(line.substr(a, b - a)); if (b == std::string::npos) break; a = b + 1; }
                if (f.size() < 6 || (tag == "theirs" ? f[1] != "lucia" || f[2] != "outfits" : f[1] != who)) continue;
                const std::string text = fileText(dir + f[0]), put = libDir + f[2] + "/zz-old.json";
                onto();
                if (FILE* o = fopen(put.c_str(), "wb")) fwrite(text.data(), 1, text.size(), o), fclose(o);
                const bool there = load(listOf(f[2]), f[3]);
                if (f[2] == "outfits" && !sp && !jobs::busy()) key(VK_RETURN), jobs::runPosted(), frames(2);
                for (int i = 0; i < 400; ++i) frame(), faces::tick(g_simTime), jobs::runPosted();
                const bool same = fileText(put) == text;
                CHECK(there && same, "%s (%s): it's in the list, and the file is as it was, byte for byte", f[0].c_str(), f[3].c_str());
                fprintf(out, "%s\t%s\t%s\t%s\t%s\n", f[0].c_str(), tag.c_str(), svOn().c_str(), svShape(who).c_str(), there && same ? "file same" : "FILE CHANGED OR NOT LISTED");
                remove(put.c_str());
            }
        };
#ifndef OBM_SAVES_OWN
        for (const char* k : {"outfits", "both", "bodies"}) for (const std::string& f : svNames(k)) if (f.rfind("ld-", 0) != 0) remove((libDir + k + "/" + f).c_str());  // of the tests before: a save of theirs may have the same name
        // both wardrobes, as the game's inventory has them
        const uint64_t svRoot = 0xAC00000000000001ull;
        const auto svInventory = g_inventory;
        g_inventory = {{svRoot, 0, 0x11111111u, false}, {svRoot + 1, svRoot, 0x4F31C2D3u, false}, {svRoot + 2, svRoot, 0x4F31C2D3u, false}, {svRoot + 3, svRoot + 1, 0x350BCC77u, false}, {svRoot + 4, svRoot + 2, 0x350BCC77u, false},
                       {svRoot + 10, svRoot + 3, 0x28B9713Fu, true}, {svRoot + 11, svRoot + 4, 0xF31883A7u, true}};
        auto fresh = [&](const char* who) { faces::forgetSwaps(0), faces::forgetSwaps(1), wearlook::testReset(), g_onRespawn(), bodyshape::setBodyText("size=100", who), settle(300); };
        for (const bool jason : {false, true}) {
            const char* who = jason ? "jason" : "lucia";
            if (jason) g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull;
            if (writes) {
                fresh(who);
                dressLucia({lHead, lEyes, lUp, lLow, lHair, red, tank, jeans, shades, hat, lShoes, aTat, aLips});
                bodyshape::setBodyText("size=102;hip_width=20;belly_fat=-10", who), settle(300);
                svAll(who, "dressed");
                fresh(who);
                dressLucia({lHead, lEyes, lUp, lLow, lHair, copper, bike, racer, shades, lShoes}), settle(300);
                svAll(who, "tight");
                if (!jason) {
                    fresh(who), load(kCharacters, "Load Anna"), settle(300);
                    bodyshape::setBodyText("size=100;hip_width=15", who), settle(60);
                    svAll(who, "anna");
                    fresh(who), load(kCharacters, "Load Bea"), settle(300);
                    svAll(who, "bea");
                }
            } else {
                svRead(who, [&] { fresh(who); }, "alone");
                svRead(who, [&] {
                    fresh(who);
                    if (!jason) load(kCharacters, "Load Bea"), settle(300);
                    else dressLucia({lHead, lEyes, lUp, lLow, lHair, bTee, cutoffs, hat}), settle(300);
                }, "over another");
            }
        }
        g_leadHash = 0xD058819Fu, g_leadModel = 0x6B13B6B43F959856ull;
        fresh("lucia"), g_inventory = svInventory;
#else
        auto be = [&](uint64_t model) { faces::backToLead(), jobs::runPosted(), run(4), faces::testWhole(model), jobs::runPosted(), run(5); bodyshape::setBodyText("size=100"), run(2); };
        if (writes) {
            be(kMan2), wardrobe::wearHairColour(shades, "Shades"), jobs::runPosted(), run(4), bodyshape::setBodyText("size=100;belly_fat=30"), run(3);
            svAll("own", "man");
            be(kWoman), wardrobe::wearHairColour(hat, "Cap"), jobs::runPosted(), run(4), bodyshape::setBodyText("size=104;hip_width=10"), run(3);
            svAll("own", "woman");
        } else {
            svRead("own", [&] { be(kMan); }, "as another ped");
            svRead("own", [&] { faces::backToLead(), jobs::runPosted(), run(4); }, "as Lucia");
            svRead("own", [&] { be(kWoman); }, "theirs");
        }
        faces::backToLead(), jobs::runPosted(), run(4);
#endif
        fclose(out);
    }
