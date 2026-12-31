// 2.0.0 beta 2: the new menu (menu/src/newmenu.cpp, solace.inc, swap_new.inc). Part of menu_test.cpp.
// Every page and row from this Home on, with a page's image (else its title) as its name. Long lists of pieces and people: the
// first few entries only. deep: how many presses from Home each page is, the first way it was found.
struct Tree { std::map<std::string, std::set<std::string>> rows; std::map<std::string, int> deep; std::map<std::string, std::string> way; };
static void walk(Tree* t) {
    std::vector<std::pair<int, int>> todo;
    std::set<std::string> seen;
    std::function<void(int, const std::string&)> go = [&](int d, const std::string& way) {
        const int id = ui::currentMenu();
        const ui::Menu& m = ui::get(id);
        const std::string name = m.image.empty() ? m.title : m.image, one = name == "wardrobe_category" || name == "wardrobe_more" ? name + ":" + m.title : name;
        if (!t->deep.count(name) || t->deep[name] > d) t->deep[name] = d, t->way[name] = way;
        for (size_t i = 0; i < m.items.size(); ++i) t->rows[name].insert(m.items[i].key);
        if (!seen.insert(one).second || d > 8) return;
        const std::vector<ui::Item> items = m.items;
        int people = 0;
        for (const ui::Item& it : items) {
            if (it.type != ui::Type::Link || it.target < 0) continue;
            const std::string& to = ui::get(it.target).image;
            if ((to == "swap_new_person" || to == "ready_outfits_looks" || to.find("_list") != std::string::npos || to.find("_group") != std::string::npos || to == "swap_new_people") && ++people > 2) continue;
            if (it.fn) it.fn();
            ui::push(it.target);
            jobs::runPosted();
            go(d + 1, way + " > " + it.label);
            ui::pop();
        }
    };
    go(0, "Home");
}
static void newMenuTests() {
    printf("== the new menu (2.0.0 beta 2)\n");
    const bool gameWas = g_fakeGame, meWas = g_fakeMe, crowdWas = g_crowd, waitWas = g_waitAdvances, simWas = metaped::simOn, looksWas = looks::simOn;
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = true, g_playerNow = 0x1234, g_luciaIn = true;
    metaped::simOn = looks::simOn = true;
    bodyshape::simSet(true, 1);
    if (ui::isOpen()) key(VK_F3), frames(8);
    omui::useNewMenu(true);
    frames(2), key(VK_F3), frames(8);
    if (getenv("SVI_DUMP")) {
        std::set<int> seen;
        std::function<void(int, int)> go = [&](int id, int d) {
            const ui::Menu& m = ui::get(id);
            printf("%*s## [%s] %s (%zu)%s\n", d * 3, "", m.image.c_str(), m.title.c_str(), m.items.size(), seen.count(id) ? " seen" : "");
            if (!seen.insert(id).second) return;
            const std::vector<ui::Item> items = m.items;
            int k = 0;
            for (const ui::Item& it : items) {
                if (!it.section.empty()) printf("%*s   == %s | %s\n", d * 3, "", it.section.c_str(), it.sectionNote.c_str());
                if (++k > 60) { printf("%*s   ...\n", d * 3, ""); break; }
                static const char* const t[] = {"action", "toggle", "int", "float", "list", "link", "info"};
                printf("%*s   - %s {%s}%s%s [%s] :: %.110s\n", d * 3, "", it.label.c_str(), t[int(it.type)], it.onRight ? " >" : "", it.badge != ui::Badge::None ? " BADGE" : "", it.key == it.label ? "" : it.key.c_str(), it.desc.c_str());
                if (it.type == ui::Type::Link && it.target >= 0 && d < 7) { if (it.fn) it.fn(); ui::push(it.target); jobs::runPosted(); go(ui::currentMenu(), d + 1); ui::pop(); }
            }
        };
        go(ui::currentMenu(), 0);
        go(library::bothPage(), 1), go(faces::swapMinePage(), 1);
        return;
    }
    auto home = [] { while (ui::currentMenu() >= 0 && ui::get(ui::currentMenu()).image != "home_new") key(VK_BACK); };
    auto pick = [](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(4), jobs::runPosted(), frames(2); return r >= 0; };
    auto pad = [](WORD b) { g_padNow.buttons = b, frames(1), g_padNow.buttons = 0, frames(2); };
    auto image = [] { return ui::currentMenu() < 0 ? std::string() : page().image; };
    CHECK(image() == "home_new" && drawn("EST 2026") && drawn("Designed by HannaMalviaFX") && drawn("My Looks") && drawn("Undo & Fix"), "F3 opens the new Home: since when, who designed it, its tiles");
    CHECK(g_pictures > 0 && !drawn("SolaceVI"), "with the banner picture, which has the name in it");

    // ---- nothing lost
    {
        Tree now, was;
        walk(&now);
        for (int p : {library::bothPage(), faces::swapMinePage(), library::friendOutfits(), library::friendCharacters()}) {  // the pages behind a tab: one press from Home, as the first one is
            ui::push(p);
            Tree tab;
            walk(&tab);
            for (auto& r : tab.rows) now.rows[r.first].insert(r.second.begin(), r.second.end());
            for (auto& r : tab.deep) if (!now.deep.count(r.first)) now.deep[r.first] = r.second + 1, now.way[r.first] = "Home > (tab)" + tab.way[r.first].substr(4);
            ui::pop();
        }
        omui::useNewMenu(false), frames(2);
        CHECK(image() == "home" && drawn("SOLACEVI"), "the old menu is one switch away, as it was");
        walk(&was);
        omui::useNewMenu(true), frames(2);
        // rows that are one with another now, or a page's name that went: where what they did is
        static const std::map<std::string, std::string> kMoved = {
            {"home: SP Characters", "my_both"}, {"home: SP Outfits", "my_outfits"}, {"home: Wardrobe", "clothes_new"}, {"home: Face & Body", "body_shape"}, {"home: Restore Character", "restore_failsafe"},
            {"friend: SP Characters", "friend_both"}, {"friend: SP Outfits", "friend_outfits"},
            {"my_outfits: Save My Outfit to the Game's Wardrobe", "saving_new"},
            {"wardrobe: Clothing", "clothes_new"}, {"wardrobe: Hair & Body", "hair_new"}, {"wardrobe: More Options", "clothes_options"},
            {"wardrobe: Copy Someone's Outfit", "swap_new: Nearest Person"}, {"copy_outfit: Copy Nearest Person", "swap_new: Nearest Person"}, {"wardrobe: Ready-Made Outfits", "swap_new_person: Outfit"},
            {"face_body: Face Swap", "swap_new_person: Face"}, {"face_body: Body Swap", "swap_new_person: Body"}, {"face_body: Full Swap", "swap_new_person: Everything"}, {"face_body: Body Shape", "body_shape"},
            {"face_body: Body Hair From Someone", "swap_new_person: Body Hair"}, {"face_makeup: Makeup From Someone", "swap_new_person: Makeup"},
            {"face_swap: Choose a Face", "swap_new_person: Face"}, {"face_swap: Apply Their Skin Tone", "swap_new_mine: Apply Their Skin Tone (face)"}, {"face_swap: Undo", "swap_new_mine: Undo Last Change"},
            {"body_swap: Choose a Body", "swap_new_person: Body"}, {"body_swap: Apply Their Skin Tone", "swap_new_mine: Apply Their Skin Tone (body)"}, {"body_swap: Undo", "swap_new_mine: Undo Last Change"},
            {"full_swap: Choose Someone", "swap_new_person: Everything"}, {"full_swap: Someone Near You", "swap_new: Nearest Person"},
            {"settings: Controls", "settings_new: Pad Combo"}, {"settings: Appearance", "settings_new: See-Through"}, {"settings: Use the New Menu", "settings_new: Use the Old Menu"},
            {"settings_appearance: Accent Colour", "settings_new: Color"}, {"settings_appearance: Blur Behind the Menu", "settings_new: Blur the Game"}, {"weather: More Weather Types", "weather_new: Winter"}};
        std::set<std::string> any;
        for (const auto& r : now.rows) any.insert(r.second.begin(), r.second.end());
        int rows = 0, lost = 0;
        for (const auto& r : was.rows)
            for (const std::string& k : r.second) {
                ++rows;
                if ((now.rows.count(r.first) && now.rows[r.first].count(k)) || any.count(k)) continue;
                const auto m = kMoved.find(r.first + ": " + k);
                const size_t at = m == kMoved.end() ? 0 : m->second.find(": ");
                if (m != kMoved.end() && (at == std::string::npos ? now.rows.count(m->second) : now.rows.count(m->second.substr(0, at)) && now.rows[m->second.substr(0, at)].count(m->second.substr(at + 2)))) continue;
                ++lost;
                printf("        gone: %s: %s\n", r.first.c_str(), k.c_str());
            }
        CHECK(rows > 900 && !lost, "every row of the old menu is in the new one (%d rows, %d missing)", rows, lost);
        int most = 0, wasMost = 0;
        std::string deepest;
        for (const auto& d : now.deep) if (d.second > most) most = d.second, deepest = now.way[d.first];
        for (const auto& d : was.deep) wasMost = std::max(wasMost, d.second);
        CHECK(most <= 4, "at most four presses deep (it was %d): %s", wasMost, deepest.c_str());
        printf("        pages: %zu, it was %zu\n", now.deep.size(), was.deep.size());
        // every page here draws with nothing outside the screen, at every size, on both sides
        g_bad = 0, g_lowest = 0;
        for (int side : {0, 1})
            for (int scale : {70, 100, 120, 150}) {
                omui::look().side = side, omui::look().scale = scale;
                for (const char* t : {"My Looks", "Swap", "Clothes", "Hair & Makeup", "Body & Face", "Director", "Weather", "Undo & Fix", "Settings"}) {
                    const float was = g_lowest;
                    pick(t), key(VK_END), key(VK_HOME);
                    if (g_lowest > 1.001f && was <= 1.001f) printf("        %s at %d%%: %.3f\n", t, scale, g_lowest);
                    const float in = g_lowest; home(); if (g_lowest > 1.001f && in <= 1.001f) { printf("        home after %s at %d%%: %.3f\n", t, scale, g_lowest); for (const auto& x : g_texts) printf("[%s]", x.c_str()); }
                }
            }
        omui::look().side = 0, omui::look().scale = 100, frames(2);
        CHECK(!g_bad && g_lowest <= 1.001f, "every page fits on the screen, small and large, left and right (%d bad, lowest %.3f)", g_bad, g_lowest);
    }

    // ---- 2.0.0 beta 34, Hair & Makeup (Nate: "remove your own color for hair and beard remove category beard and brows. and put eyebrows and
    // brow gel with hair category")
    for (const bool him : {false, true}) {
        const auto hashWas = g_leadHash;
        const auto modelWas2 = g_leadModel;
        if (him) g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull;
        home(), pick("Hair & Makeup");
        std::string rows, under;
        for (const ui::Item& it : page().items) under = it.section.empty() ? under : it.section, rows += (it.section.empty() ? "" : "[" + it.section + "]") + it.label + ",";
        printf("        %s\n", rows.c_str());
        const auto in = [&](const char* row) { std::string t, at = "-"; for (const ui::Item& it : page().items) { t = it.section.empty() ? t : it.section; if (it.label == row) at = t; } return at; };
        CHECK(in("Eyebrows") == "Hair" && in("Hairstyles") == "Hair" && in("Hair Color") == "Hair" && in("Lashes") == "Makeup and nails", "%s: brows are with the hair", him ? "Jason" : "Lucia");
        CHECK(in("Facial Hair") == (him ? "Hair" : "-") && in("Facial Hair Color") == (him ? "Hair" : "-"), "%s: %s", him ? "Jason" : "Lucia", him ? "beards and their color, one row each" : "no beards");
        CHECK(rows.find("Your Own") == std::string::npos && rows.find("Red,") == std::string::npos && rows.find("Beard") == std::string::npos && rows.find("Picker") == std::string::npos && rows.find("[More]") == std::string::npos, "%s: no colors of your own, and nothing left over", him ? "Jason" : "Lucia");
        capture(him ? "n16-hair-jason" : "n16-hair-lucia"), home();
        g_leadHash = hashWas, g_leadModel = modelWas2;
    }
    pick("Body & Face");
    { const int r = rowOf("Stand Straight"); CHECK(r >= 0 && !(page().items[size_t(r)].badge == ui::Badge::Exp), "Stand Straight has no beta mark"); }
    home();

    // ---- getting around
    home(), key(VK_HOME);
    CHECK(ui::selected() == 0 && page().items[0].label == "My Looks", "My Looks first");
    key(VK_DOWN);
    CHECK(page().items[size_t(ui::selected())].label == "Swap", "Down: Swap");
    key(VK_RIGHT), key(VK_RIGHT);
    CHECK(page().items[size_t(ui::selected())].label == "Hair & Makeup", "Right twice: Hair & Makeup");
    key(VK_DOWN);
    CHECK(page().items[size_t(ui::selected())].label == "Undo & Fix", "Down: the tile under it");
    key(VK_DOWN);
    CHECK(page().items[size_t(ui::selected())].label == "My Looks", "Down again: round to the top");
    pick("My Looks");
    CHECK(image() == "my_outfits" && drawn("Outfits") && drawn("Characters"), "My Looks: Outfits first, both names in view");
    pad(0x0200);
    CHECK(image() == "my_both" && drawn("LB") && drawn("RB"), "RB: Characters");
    pad(0x0200);
    CHECK(image() == "my_both", "RB again: still Characters");
    pad(0x0100);
    CHECK(image() == "my_outfits", "LB: Outfits");
    key(VK_TAB);
    CHECK(image() == "my_both", "Tab on a keyboard");
    pad(0x2000);
    CHECK(image() == "home_new", "B: Home, whichever tab it was");
    pick("Swap"), key(VK_TAB);
    CHECK(image() == "swap_new_mine" && rowOf("Reset to Original Lucia") >= 0, "Swap has two tabs too: what's on you, and the way back");
    key(VK_TAB), pick("Story Characters");
    const std::string first = page().items[0].label, second = page().items[1].label;
    pick(first);
    CHECK(image() == "swap_new_person" && page().title == first && rowOf("Everything") == 0 && rowOf("Tick What You Want") > 0, "a person: %s, with squares to tick", first.c_str());
    pick("Body"), pick("Outfit");
    CHECK(rowOf("Put On Body, Skin Tone and Outfit") > 0, "the button says what it will put on");
    pad(0x0200);
    CHECK(page().title == second && rowOf("Put On Body, Skin Tone and Outfit") > 0, "RB: the next person, %s, with the same squares ticked", second.c_str());
    pad(0x0100);
    CHECK(page().title == first, "LB: back to the one before");
    pick("Everything");
    CHECK(rowOf("Put On Everything") > 0, "Everything takes the others off");
    pick("Face");
    CHECK(rowOf("Put On Face and Skin Tone") > 0, "and a single one takes Everything off");
    pick("Face"), pick("Skin Tone");
    CHECK(rowOf("Tick What You Want") > 0, "skin tone alone can't be taken: it says so and stays off");
    home();
    // a page opened by something of the old menu is the new one
    ui::push(wardrobe::menuId());
    CHECK(image() == "clothes_new", "whatever opens the Wardrobe opens Clothes");
    home();
    ui::push(library::outfitsPage());
    {   // something of the player's named like a row that has its own place
        ui::Menu m;
        m.image = "my_outfits";
        m.action("Clothes Only", "", [] {}).right([] {}, "Options");
        m.toggle("Clothes Only", nullptr, "");
        newmenu::arrange(m);
        CHECK(m.items.size() == 1 && m.items[0].onRight, "an outfit someone called \"Clothes Only\" stays in the list");
    }
    home();

    // ---- the sounds: one a press, each kind its own
    auto heard = [&](const std::function<void()>& what) { g_played.clear(), what(); std::string s; for (const Played& p : g_played) s += (s.empty() ? "" : " ") + p.file; return s; };
    frames(30), key(VK_HOME), frames(30);
    std::string s = heard([] { key(VK_DOWN); });
    CHECK(s.rfind("move", 0) == 0 && g_played.size() == 1, "moving: a soft one (%s)", s.c_str());
    CHECK(std::fabs(g_played[0].volume * 4.3204f - 1.f) < 0.02f, "as loud as it was made (%.3f of the file)", g_played[0].volume);
    std::string last;
    bool twice = false;
    std::set<std::string> kinds;
    for (int i = 0; i < 40; ++i) { frames(4); const std::string x = heard([] { key(VK_DOWN); }); twice = twice || x == last, last = x, kinds.insert(x); }
    CHECK(!twice && kinds.size() == 4, "never the same one twice in a row, four of them");
    CHECK(heard([&] { ui::select(0), key(VK_RETURN); }) == "click", "opening a page");
    CHECK(heard([&] { key(VK_BACK); }) == "back", "going back");
    CHECK(heard([&] { pick("Clothes"), pick("Clothing Options"); }) == "click click", "two pages, two clicks");
    CHECK(heard([&] { pick("Men's and Women's"); }) == "select", "switching something on");
    pick("Men's and Women's"), home();
    const auto lookWas = metaped::simLook;
    const auto defsWas = metaped::simDefs;
    const auto catWas = g_fakeCat;
    metaped::simLook = {0x378AD10Cu, 0x3817131Du, 0x44925BFDu, 0xB7174333u, 0x917311A8u}, metaped::simDefs = {0xE1000001u, 0xE1000002u, 0xE1000003u, 0xE1000010u, 0xE1000011u};
    for (size_t i = 0; i < 5; ++i) g_fakeCat[uint32_t(metaped::simDefs[i])] = metaped::simLook[i];
    const uint64_t base = 0xC00000;  // a wardrobe in the game with two pieces on
    const auto stockWas = g_inventory;
    g_inventory = {{base, 0, 0x11111111u, false}, {base + 1, base, 0x4F31C2D3u, false}, {base + 2, base, 0x4F31C2D3u, false}, {base + 3, base + 1, 0x350BCC77u, false}, {base + 4, base + 2, 0x350BCC77u, false},
                   {base + 10, base + 3, 0x28B9713Fu, true}, {base + 11, base + 4, 0xF31883A7u, true}, {base + 12, base + 4, 0x12510F45u, true}, {base + 13, base + 4, 0xEB888E63u, true}};
    frames(300);
    s = heard([&] { pick("My Looks"), pick("Save My Outfit"), frames(60), jobs::runPosted(), frames(10); });
    CHECK(s == "click saved", "a save: its own sound, and only that one (%s)", s.c_str());
    CHECK(heard([&] { pick("Save With a Name..."); }) == "click", "typing a name opens");
    key(VK_ESCAPE), home();
    pick("Swap"), pick("Story Characters"), pick(first), pick("Everything"), pick("Everything");
    CHECK(heard([&] { pick("Tick What You Want"); }) == "nope", "nothing ticked: it can't");
    home();
    CHECK(heard([] { key(VK_F3), frames(20); }).empty(), "closing it: quiet");
    CHECK(heard([] { key(VK_DOWN), key(VK_RETURN), frames(20); }).empty(), "closed: nothing at all");
    CHECK(heard([] { key(VK_F3), frames(20); }) == "open", "opening it");
    {   // a direction held down: not a pile of them
        pick("Clothes"), pick("Footwear"), g_played.clear();
        const double t0 = g_simTime;
        g_padNow.buttons = 0x0002, frames(200), g_padNow.buttons = 0, frames(2);
        double gap = 9;
        for (size_t i = 1; i < g_played.size(); ++i) gap = std::min(gap, g_played[i].at - g_played[i - 1].at);
        CHECK(g_played.size() > 5 && gap > 0.11 && ui::selected() > 40, "held down in a long list: it speeds up, and the sounds keep apart (%zu in %.1f s, row %d)", g_played.size(), g_simTime - t0, ui::selected());
        home();
    }
    omui::look().soundVol = 100;
    heard([] { key(VK_DOWN); });
    CHECK(!g_played.empty() && g_played[0].volume > 0.99f, "turned all the way up there's room above that");
    omui::look().sounds = false;
    CHECK(heard([&] { key(VK_DOWN), pick("Settings"), home(); }).empty(), "switched off: nothing");
    omui::look() = omui::Look(), frames(2);

    // ---- saves are the same whichever menu made them
    {
        const std::string dir = g_root + "mods/SolaceVI/library/outfits/";
        auto names = [&] { std::set<std::string> v; if (DIR* d = opendir(dir.c_str())) { while (dirent* e = readdir(d)) v.insert(e->d_name); closedir(d); } return v; };
        auto bare = [](std::string t) {  // without its name and when it was made
            for (const char* k : {"\"name\":", "\"created\":"}) { const size_t a = t.find(k); if (a == std::string::npos) continue; const size_t e = t.find_first_of(",}", a); t.erase(a, e - a); }
            return t;
        };
        auto made = [&](bool newOne) {
            omui::useNewMenu(newOne), frames(2);
            while (ui::currentMenu() >= 0 && image() != (newOne ? "home_new" : "home")) key(VK_BACK);
            const auto was = names();
            pick(newOne ? "My Looks" : "SP Outfits"), pick("Save My Outfit"), frames(60), jobs::runPosted(), frames(10);
            for (const std::string& n : names()) if (!was.count(n)) { const std::string t = bare(fileText(dir + n)); remove((dir + n).c_str()); return t; }
            return std::string();
        };
        const std::string a = made(false), b = made(true);
        CHECK(!a.empty() && a == b, "an outfit saved in the new menu is the file the old one writes (%zu and %zu bytes)", a.size(), b.size());
        home();
    }

    // ---- My Looks: what's on you, counted and ticked, and only when it's so
    {
        auto strip = [] { const auto v = library::onYou(); return v.size() == 2 ? v[0].second + " / " + v[1].second : std::string("?"); };
        auto ticked = [&](const std::string& row) { const int r = rowOf(row); return r >= 0 && page().items[size_t(r)].worn && page().items[size_t(r)].worn(); };
        auto says = [](const char* t) { return std::find(g_texts.begin(), g_texts.end(), t) != g_texts.end(); };
        const auto look = metaped::simLook;
        const auto defs = metaped::simDefs;
        pick("My Looks"), frames(200);
        const bool strips = says("On you");
        pick("Lucia"), frames(200);  // beta 28: it's in Lucia's
        CHECK(strip() == "Lucia Outfit 1 / Lucia" && ticked("Lucia Outfit 1") && strips && says("On"), "the outfit just saved has the tick (%s)", strip().c_str());
        metaped::simLook.pop_back(), metaped::simDefs.pop_back(), frames(200);
        CHECK(strip() == "Not saved / Lucia" && !ticked("Lucia Outfit 1") && !says("On"), "a piece less: it isn't that outfit any more (%s)", strip().c_str());
        metaped::simLook = look, metaped::simDefs = defs, frames(200);
        CHECK(ticked("Lucia Outfit 1"), "the piece back on: it is again");
        key(VK_BACK), frames(3), key(VK_TAB), pick("Save My Character"), frames(400), jobs::runPosted(), frames(300);
        const std::string who = strip().substr(strip().find(" / ") + 3);
        const bool inFolder = rowOf(who) < 0 && goTo("Lucia");
        if (inFolder) key(VK_RETURN), frames(200);
        CHECK(who.find("Look") != std::string::npos && inFolder && ticked(who), "a character just saved has it too (%s)", strip().c_str());
        const auto shape = bodyshape::bodyText();
        bodyshape::simSet(true, 2), frames(300);
        if (bodyshape::bodyText() != shape) CHECK(!ticked(who) && strip().find("/ Lucia") != std::string::npos && strip().find("Look") == std::string::npos, "another body: no tick (%s)", strip().c_str());
        bodyshape::simSet(true, 1), frames(300);
        const std::string file = fileText(g_root + "mods/SolaceVI/on_you.ini");
        CHECK(file.find("0:") != std::string::npos && file.find("2:") != std::string::npos, "both are remembered for the next start, beside the saves and not in them");
        home();
        CHECK(says(library::count(true) == 1 ? "outfit" : "outfits") && says(library::countBoth() == 1 ? "character" : "characters"), "Home counts them");
    }

    // ---- the blur: ViceHook's line changed only when asked, only that line, and back again
    {
        bool ok = false;
        auto with = [&](const char* t, const char* v) { return skin::iniWith(t, "overlay", "in_frame", v, &ok); };
        CHECK(with("", "1") == "[overlay]\r\nin_frame=1\r\n" && ok, "no file: a new one with just that");
        CHECK(with("[keys]\r\nconsole_key=F12\r\n", "1") == "[keys]\r\nconsole_key=F12\r\n[overlay]\r\nin_frame=1\r\n" && ok, "no such part yet: added at the end");
        CHECK(with("; mine \xE9\n[Overlay]\n; note\n In_Frame = 0 \nother=2\n[ui]\nin_frame=0\n", "1") == "; mine \xE9\n[Overlay]\n; note\nin_frame=1\nother=2\n[ui]\nin_frame=0\n" && ok, "changed where it is, the rest as it was");
        CHECK(with("[overlay]\nx=1", "0") == "[overlay]\nin_frame=0\nx=1" && ok, "added under its part");
        CHECK(with("[overlay]", "1") == "[overlay]\r\nin_frame=1\r\n" && ok, "a last line with no end");
        with("\xEF\xBB\xBF[overlay]\n", "1");
        CHECK(!ok, "a file saved in a way Windows reads differently is left alone");
        auto shown = [&](const std::string& row) { const int r = rowOf(row); return r >= 0 && page().items[size_t(r)].b && *page().items[size_t(r)].b; };
        const std::string ini = g_root + "mods/ViceHook.ini", was = "; my own\r\n[keys]\r\nreload_key=Insert\r\n";
        if (FILE* f = fopen(ini.c_str(), "wb")) fwrite(was.data(), 1, was.size(), f), fclose(f);
        skin::simStart(0, true);
        home(), pick("Settings"), g_blurs = 0;
        pick("Blur the Game");
        CHECK(omui::confirmShown() && fileText(ini) == was, "Blur the Game asks first, and nothing has changed");
        key(VK_ESCAPE), frames(4);
        CHECK(fileText(ini) == was && !omui::look().solBlur && !shown("Blur the Game"), "no: nothing changes");
        pick("Blur the Game"), key(VK_UP), key(VK_RETURN), frames(4);
        CHECK(fileText(ini) == was + "[overlay]\r\nin_frame=1\r\n" && omui::look().solBlur && shown("Blur the Game"), "yes: that one line, the rest as it was");
        CHECK(!g_blurs, "no blur until the game is started again");
        skin::simStart(1, true), g_frames = true, frames(4);
        CHECK(g_blurs > 0, "started again: the panes blur the game (%d)", g_blurs);
        home(), key(VK_HOME), capture("n28-home-blur"), pick("Settings");
        pick("Blur the Game"), g_blurs = 0, frames(4);
        CHECK(fileText(ini) == was + "[overlay]\r\nin_frame=0\r\n" && !omui::look().solBlur && !g_blurs, "off again, and ViceHook's line with it");
        pick("Blur the Game");
        CHECK(!omui::confirmShown() || fileText(ini).find("in_frame=0") != std::string::npos, "on again");
        if (omui::confirmShown()) key(VK_ESCAPE);
        skin::simStart(-1, true), g_frames = false, omui::look() = omui::Look(), home(), pick("Settings");
        pick("Blur the Game");
        CHECK(!omui::confirmShown() && !omui::look().solBlur, "a ViceHook that can't: the row says so and does nothing");
        remove(ini.c_str()), skin::simStart(0, true), home();
    }

    // ---- the switch, both ways, kept
    pick("Settings");
    CHECK(rowOf("Menu Sounds") >= 0 && rowOf("Open (Controller)") >= 0 && rowOf("Color") >= 0 && rowOf("Themes") >= 0, "Settings is one page");
    pick("Use the Old Menu");
    CHECK(image() == "home" && drawn("SP Characters") && fileText(g_root + "mods/SolaceVI/settings.ini").find("new_menu=0") != std::string::npos, "Use the Old Menu: there it is, and it stays that way");
    pick("Settings"), pick("Use the New Menu");
    CHECK(image() == "home_new" && fileText(g_root + "mods/SolaceVI/settings.ini").find("new_menu=1") != std::string::npos, "Use the New Menu: back again");
    {   // 2.0.0 beta 39: Menu Size down to 10%, and Menu Length
        pick("Settings");
        const int size = rowOf("Menu Size"), length = rowOf("Menu Length");
        CHECK(size >= 0 && length == size + 1, "Menu Length is right under Menu Size");
        auto wide = [] { float a = 0, b = 0; omui::screenUsed(&a, &b); return b - a; };
        auto tall = [&] {  // how far down its lowest words are
            g_smallest = 1e9f, frames(2);
            float low = 0;
            for (const auto& d : g_drawn) if (d.text == "Lock Controls") low = std::max(low, d.y + d.size);
            return low;
        };
        omui::look().scale = 70, frames(2);
        const float at70 = wide();
        omui::look().scale = 100, frames(2);
        const float at100 = wide();
        CHECK(std::fabs(at70 / at100 - 0.7f) < 0.001f, "70%% and up are as they were (%.3f)", at70 / at100);
        ui::select(size);
        bool smaller = true;
        for (int i = 0; i < 12; ++i) {
            const float was = wide();
            const int n = omui::look().scale;
            key(VK_LEFT), frames(2);
            smaller = smaller && (n > 10 ? wide() < was - 0.0001f && omui::look().scale == n - 10 : omui::look().scale == 10);
        }
        tall();
        CHECK(smaller && omui::look().scale == 10 && g_smallest > 4.5f, "Left makes it smaller each time, down to 10%% (%.0f%% of the size of 100%%, letters from %.1f pixels)", wide() / at100 * 100, g_smallest);
        for (int s : {10, 40, 70, 100, 150}) {
            omui::look().scale = s, ui::refresh(), ui::select(length);
            bool shorter = true;
            float was = tall();
            const float longest = was;
            for (int n = 90; n >= 10; n -= 10) {
                key(VK_LEFT);
                const float now = tall();
                shorter = shorter && now < was + (now > longest - 0.001f ? 0.001f : -0.001f) && omui::look().scale == s && omui::look().length == n && drawn("Menu Length"), was = now;
            }
            CHECK(shorter && longest <= 1.f && was < longest - 0.1f, "Menu Size %d%%: each step of Menu Length is shorter once the page reaches it, with the row you're on in view (%.2f to %.2f of the screen)", s, longest, was);
            for (int i = 0; i < 9; ++i) key(VK_RIGHT);
            CHECK(omui::look().length == 100, "and back to all of it");
        }
        omui::look().scale = 10, omui::look().length = 100, home(), pick("Clothes"), pick("Hoodies");
        bool seen = true;
        for (int i = 0; i < 90; ++i) key(VK_DOWN), seen = seen && drawn(page().items[size_t(ui::selected())].label.substr(0, 5));
        CHECK(seen, "at 10%% a long list still scrolls with the row you're on in view");
        for (int i = 0; i < 90; ++i) key(VK_UP);
        home(), omui::look().scale = 100, frames(4);
        pick("Settings"), pick("About");
        CHECK(rowOf("Designed By") == 0 && rowOf("Founded By") == 1 && drawn("HannaMalviaFX") && drawn("relevant3131") && rowOf("Credits") > 1, "About: who made it on top, everybody else's credits still under it");
        home();
    }
    for (const auto& names : {std::string("Kerosene"), std::string("kerosene")}) {
        bool found = false;
        for (int i = 0; i < ui::menuCount(); ++i) for (const ui::Item& it : ui::get(i).items) found = found || (it.label + it.desc).find(names) != std::string::npos;
        CHECK(!found, "no other mod's name on any page (%s)", names.c_str());
    }

    {   // what opening a page costs: it runs the old pages' own code and puts the rows in place
        for (const char* t : {"Clothes", "Hair & Makeup", "Body & Face", "Settings"}) {
            pick(t);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 20; ++i) ui::refresh();
            printf("        %s: %.2f ms to make\n", t, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20);
            home();
        }
        omui::useNewMenu(false), frames(2), pick("Wardrobe"), pick("Clothing");
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 20; ++i) ui::refresh();
        printf("        the old Clothing: %.2f ms\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 20);
        omui::useNewMenu(true), frames(2);
    }
    {   // 2.0.0 beta 35: pages slide in and out, quickly, and nothing waits for it
        const char* dir = getenv("SVI_TEST_FRAMES");
        std::string film;
        int shot = 0;
        auto step = [&](float dt = 1.f / 60.f) {
            if (dir && !film.empty()) g_capture = fopen(util::fmt("%s/%s-%02d.jsonl", dir, film.c_str(), shot++).c_str(), "wb");
            g_texts.clear(), g_textX.clear(), g_simTime += dt, omui::tick(g_simTime, dt);
            if (g_capture) fclose(g_capture), g_capture = nullptr;
        };
        auto down = [&](int vk) { ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, FALSE, FALSE), step(), ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, TRUE, TRUE); };
        auto at = [](const char* what) { const auto f = g_textX.find(what); return f == g_textX.end() ? -1.f : f->second; };
        home(), ui::select(rowOf("Settings")), frames(8);
        const float homeAt = at("Weather");
        film = "slide-in", down(VK_RETURN);
        const float first = at("Settings");
        const bool both = drawn("Weather") && drawn("Open (Controller)"), there = image() != "home_new";
        int took = 1;
        float was = first;
        bool onward = true;
        while (took < 60 && drawn("Weather")) step(), ++took, onward = onward && at("Settings") <= was, was = at("Settings");
        for (int i = took; i < 12; ++i) step(), was = at("Settings");
        const float rest = (film.clear(), frames(10), at("Settings"));
        CHECK(there && both && first > rest && onward && was == rest, "the page is there from the press on; it slides in from the right over the one that leaves (%.0f pixels)", (first - rest) * 1920);
        CHECK(took <= 9, "in %d frames of 60 a second", took);
        film = "slide-back", shot = 0, down(VK_BACK), step(), step();
        const float back = at("Weather");
        for (int i = 0; i < 9; ++i) step();
        film.clear(), frames(10);
        CHECK(back >= 0 && back < homeAt && at("Weather") == homeAt, "going back it comes from the left (%.4f, then %.4f)", back, homeAt);
        ui::select(rowOf("Settings")), down(VK_RETURN), step(), down(VK_BACK);
        CHECK(image() == "home_new", "a press while it slides counts at once");
        ui::select(rowOf("Clothes")), step(), down(VK_RETURN);
        CHECK(image() == "clothes_new" || image() != "home_new", "and so does the next");
        home(), pick("My Looks"), key(VK_TAB), frames(8);
        const float tab = at("Outfits"), row = at("Jason");
        key(VK_TAB), frames(8);
        film = "slide-tab", shot = 0, down(VK_TAB), step(), step();
        CHECK(at("Outfits") == tab && at("Jason") > row, "behind LB and RB only the rows slide, the tabs stay (%.4f %.4f, %.4f %.4f)", tab, at("Outfits"), row, at("Jason"));
        for (int i = 0; i < 9; ++i) step();
        film.clear(), home(), pick("Settings"), ui::select(rowOf("Show Warnings")), frames(8);
        const bool* told = page().items[size_t(rowOf("Show Warnings"))].b;
        const bool was2 = *told;
        film = "switch", shot = 0, down(VK_RETURN);
        CHECK(*told != was2, "a switch is over from the press on, while its knob slides over");
        for (int i = 0; i < 11; ++i) step();
        film.clear(), down(VK_RETURN), frames(8), home();
        film = "close", shot = 0, down(VK_F3);
        CHECK(!ui::isOpen() && drawn("Weather"), "closed from the press on, while it slides away");
        for (int i = 0; i < 9; ++i) step();
        CHECK(!omui::drewThisFrame() || !drawn("Weather"), "and gone");
        film = "open", shot = 0, down(VK_F3);
        CHECK(ui::isOpen() && at("Weather") < homeAt, "it opens from its own side");
        for (int i = 0; i < 12; ++i) step();
        film.clear(), frames(8);
        CHECK(at("Weather") == homeAt, "and stands where it belongs");
        for (const char* t : {"", "Settings", "My Looks"}) {
            if (*t) pick(t), frames(8);
            const auto t0 = std::chrono::steady_clock::now();
            for (int i = 0; i < 300; ++i) step();
            printf("        %s: %.3f ms a frame\n", *t ? t : "Home", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 300);
            home();
        }
    }
    // pictures of every page (SVI_TEST_FRAMES)
    home(), key(VK_HOME), capture("n01-home");
    pick("Director"), capture("n29-director"), pick("Friend"), capture("n29-friend"), pick("Anyone in the Game"), capture("n30-anyone"), home();
    {
        const auto was = pal::simNear;
        const auto answers = g_answer;
        const uint64_t by = 0x7777;
        g_peds[by] = util::modelKey("a_f_y_aa_nightlife_sexy_mixed_mid_00"), g_where[by] = Vector3{g_where[game::me().a].x + 2.f, g_where[game::me().a].y, 0, 0};
        g_answer = [&](uint64_t n, const std::vector<uint64_t>& a, uint64_t* r) {
            if (!a.empty() && a[0] == by && (n == 0x566D8862467FF9E2ull || n == 0x805BFB3500369134ull)) return r[0] = 1, true;
            if (!a.empty() && a[0] == by && n == 0x492847A4521D779Dull) return r[0] = 4, true;
            return answers ? answers(n, a, r) : false;
        };
        pal::simNear = [&] { return std::vector<Ped>{Ped{by, 0}}; };
        pick("Director"), pick("Friend"), frames(60), ui::select(rowOf("Make Nearest Person a Friend")), capture("n31-near"), home();
        pal::simNear = was, g_answer = answers, g_peds.erase(by);
    }
    pick("My Looks"), capture("n02-outfits"), key(VK_TAB), capture("n03-characters"), key(VK_TAB);
    pick("Save With a Name..."), capture("n04-name"), key(VK_ESCAPE);
    pick("Saving Options"), capture("n05-saving"), pick("Save as a New Outfit"), capture("n06-question"), key(VK_ESCAPE), home();
    pick("Swap"), capture("n07-swap"), key(VK_TAB), capture("n08-onyou"), key(VK_TAB);
    pick("Story Characters"), capture("n09-people");
    pick("Alicia"), pick("Body"), pick("Outfit"), ui::select(rowOf("Makeup")), capture("n10-person");
    pick("Everything"), pick("Everything"), pick("Tick What You Want"), capture("n11-message"), omui::working("Putting on Alicia's body and outfit", "Their outfit"), frames(20), capture("n27-working"), omui::working(""), home();
    pick("Clothes"), capture("n12-clothes"), key(VK_END), capture("n13-clothes-end"), pick("Hoodies"), key(VK_DOWN), key(VK_DOWN), key(VK_DOWN), capture("n14-hoodies"), key(VK_BACK);
    pick("Clothing Options"), capture("n15-options"), home();
    pick("Hair & Makeup"), capture("n16-hair"), home();
    pick("Body & Face"), capture("n17-body"), key(VK_END), capture("n18-body-end"), pick("Chest"), capture("n19-chest"), home();
    pick("Director"), capture("n20-director"), home();
    pick("Weather"), capture("n21-weather"), home();
    pick("Undo & Fix"), capture("n22-undo"), home();
    pick("Settings"), pick("About"), capture("n23-about"), home();
    pick("Settings"), ui::select(rowOf("Menu Length")), capture("n23-length"), key(VK_HOME), capture("n23-settings"), key(VK_END), capture("n24-settings-end"), home();
    pick("Clothes"), pick("Search All Clothing"), type("hoodie"), capture("n25-search"), key(VK_ESCAPE), home();
    pad(0x0002), capture("n26-home-pad"), pad(0x0001);
    {   // people's own themes in this look
        const omui::Theme was = omui::theme();
        int i = 0;
        for (const auto& r : omui::readyThemes()) {
            omui::theme() = r.second, omui::theme().custom = true, omui::look().myTheme = true, omui::applyTheme();
            capture(util::fmt("t-%02d", i++).c_str());
        }
        omui::theme() = was, omui::look().myTheme = false, omui::applyTheme();
    }
    {   // the same pages as the drawings (menu-trial/squared), with the same things on them
        const std::string dir = g_root + "mods/SolaceVI/library/";
        auto put = [&](const char* kind, const std::string& name, const std::string& body) {
            if (FILE* f = fopen((dir + kind + "/m-" + name + ".json").c_str(), "wb")) fprintf(f, "{\"type\":\"%s\",\"format\":1,\"name\":\"%s\",\"who\":\"lucia\",%s\"created\":1766800000}", strcmp(kind, "both") ? "outfit" : "both", name.c_str(), body.c_str()), fclose(f);
        };
        for (const char* n : {"Vice City Nights", "Beach Day", "Club Look", "Gym Fit", "Heist Black", "Sunday Drive", "Valentina Long Weekend Downtown"}) put("outfits", n, "\"outfit\":\"=12345678:1\"," + std::string(strcmp(n, "Vice City Nights") ? "" : "\"pinned\":true,"));
        for (const char* n : {"Beach Babe", "Neon Look", "Night Out", "Rainy Walk", "Valentina Look 1", "Valentina Downtown at Midnight"}) put("both", n, "\"outfit\":\"=12345678:1\",\"shape\":{\"size\":100},");
        auto sel = [&](const std::string& row) { ui::select(rowOf(row)), frames(2); };
        home(), pad(0x0002), sel("Clothes"), capture("m-home");
        pick("My Looks"), frames(120), pad(0x0100), sel("Club Look"), capture("m-outfits"), pad(0x0200), sel("Neon Look"), capture("m-characters"), home();
        pad(0x0002), pick("Clothes"), pad(0x0002), sel("Jackets, Blazers & Shrugs"), capture("m-clothes"), home();
        pick("Swap"), pad(0x0002), pad(0x0100), sel("Nearest Person"), capture("m-swap"), pad(0x0200), capture("m-onyou"), pad(0x0100);
        pick("Story Characters"), pick("Alicia"), pick("Face"), pick("Makeup"), pad(0x0002), sel("Makeup"), capture("m-person"), home();
        pick("Body & Face"), pad(0x0002), sel("Body Muscle"), capture("m-body"), home();
        pick("Settings"), pad(0x0002), sel("Menu Side"), capture("m-settings"), home();
        skin::simStart(0, false), sel("Clothes"), pad(0x0002), sel("Clothes"), capture("m-home-strips"), skin::simStart(0, true);
    }
    key(VK_HOME);
    g_inventory = stockWas, metaped::simLook = lookWas, metaped::simDefs = defsWas, g_fakeCat = catWas;
    g_fakeGame = gameWas, g_fakeMe = meWas, g_crowd = crowdWas, g_waitAdvances = waitWas, metaped::simOn = simWas, looks::simOn = looksWas;
}
