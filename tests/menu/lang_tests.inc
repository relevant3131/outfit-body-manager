// 2.0.0, languages: a text is translated only as it's drawn (menu/src/lang.h). Part of menu_test.cpp.
static void langTests() {
    printf("== languages (2.0.0)\n");
    const std::string tests = std::string(__FILE__).substr(0, std::string(__FILE__).rfind('/')) + "/../";
    const std::string dir = g_root + "mods/SolaceVI/";
    {   // the reader, and the app's, held to the same answers
        json::Value c;
        std::string err, file;
        CHECK(json::parse(fileText(tests + "languages/cases.json"), &c, &err), "cases.json %s", err.c_str());
        for (const json::Value& l : c.list("file")) file += l.str + "\n";
        const langtext::File f = langtext::read(file);
        langtext::Book book;
        std::vector<std::pair<int, std::string>> bad;
        book.own = [&](const std::string& s) { for (const json::Value& o : c.list("own")) if (o.str == s) return true; return false; };
        book.add(f, &bad);
        std::string wrong;
        for (const json::Value& s : c.list("shown")) if (book.find(s.arr[0].str) != s.arr[1].str) wrong += "\n        \"" + s.arr[0].str + "\" gives \"" + book.find(s.arr[0].str) + "\"";
        CHECK(wrong.empty() && f.wrong.empty() && int(bad.size()) == int(c.n("bad")), "texts, marks, plurals and sentences are looked up as they should%s", wrong.c_str());
        langtext::Plural p;
        CHECK(!p.set("nplurals=2; plural=(n%0);") && !p.set("nplurals=1; plural=n;") && !p.set("nplurals=2; plural=n(;"), "a plural line that can't be used is refused");
    }
    if (!ui::isOpen()) key(VK_F3), frames(8);
    omui::useNewMenu(true), frames(2);
    auto home = [] { while (ui::currentMenu() >= 0 && ui::get(ui::currentMenu()).image != "home_new") key(VK_BACK); frames(3); };
    auto pick = [](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(4), jobs::runPosted(), frames(2); return r >= 0; };
    const char* const kFile =
        "msgid \"\"\nmsgstr \"Language: de\\nX-Name: Deutsch\\nPlural-Forms: nplurals=2; plural=(n != 1);\\n\"\n"
        "msgid \"Settings\"\nmsgstr \"Einstellungen\"\nmsgid \"Undo & Fix\"\nmsgstr \"Zurück & Reparieren\"\nmsgid \"My Looks\"\nmsgstr \"Meine Looks\"\n"
        "msgid \"Weather\"\nmsgstr \"Wetter\"\nmsgid \"Home\"\nmsgstr \"Start\"\nmsgid \"Search All Clothing\"\nmsgstr \"Alle Kleidung durchsuchen\"\n"
        "msgid \"Clothes\"\nmsgstr \"Kleidung\"\nmsgid \"Buttons, colors, size and sounds of this menu.\"\nmsgstr \"Tasten, Farben, Größe und Töne.\"\n"
        "msgid \"Language\"\nmsgstr \"Sprache\"\nmsgid \"Select to wear %s. Your character stays.\"\nmsgstr \"%s anziehen. Deine Figur bleibt.\"\n"
        "msgid \"Off\"\nmsgstr \"Aus\"\nmsgid \"Saved\"\nmsgstr \"Gespeichert\"\n";
    home();
    const std::vector<std::string> before = g_texts;
    lang::simUse("de", kFile), frames(2);
    CHECK(drawn("Einstellungen") && drawn("Meine Looks") && !drawn("Settings") && drawn("World"), "Home in another language at once, the rest in English");
    CHECK(rowOf("Settings") >= 0 && page().items[size_t(rowOf("Settings"))].key == "Settings", "the rows themselves stay as they are");
    ui::select(rowOf("Settings")), frames(2);
    CHECK(drawn("Farben") && drawn("Größe"), "the help line too");
    pick("Settings");
    CHECK(drawn("Einstellungen") && drawn("Start") && drawn("Sprache"), "a page, where it is, and its Language row");
    // a name of the player's own that is a word of the menu
    {
        const std::string put = dir + "library/outfits/z-lang.json";
        if (FILE* f = fopen(put.c_str(), "wb")) fputs("{\"type\":\"outfit\",\"format\":1,\"name\":\"Weather\",\"who\":\"lucia\",\"outfit\":\"=12345678:1\",\"created\":1766800000}", f), fclose(f);
        home(), pick("My Looks"), frames(120);
        if (rowOf("Weather") < 0) for (const char* in : {"Lucia", "Jason", "Peds"}) { pick(in), frames(3); if (rowOf("Weather") >= 0) break; key(VK_BACK), frames(3); }
        ui::select(rowOf("Weather")), frames(2);
        CHECK(rowOf("Weather") >= 0 && drawn("Weather") && !drawn("Wetter"), "a saved outfit called Weather keeps its name");
        CHECK(drawn("Weather anziehen. Deine"), "in a sentence too");
        remove(put.c_str());
        home();
        CHECK(drawn("Wetter"), "while the menu's own word is translated");
    }
    {   // the log, and what's written, stay English
        const size_t at = g_logged.size();
        util::notify("Saved %s", "Off");
        frames(2);
        CHECK(g_logged.size() > at && g_logged.back().find("Saved Off") != std::string::npos, "the log is in English");
        CHECK(drawn("Saved Off"), "a text that isn't in the file shows in English, whole");
    }
    pick("Clothes"), pick("Search All Clothing"), type("hoodie"), frames(3);
    CHECK(std::any_of(page().items.begin(), page().items.end(), [](const ui::Item& i) { return i.label.find("Hoodie") != std::string::npos; }), "the search still finds clothes by their English names");
    CHECK(drawn("hoodie"), "and what's typed shows as typed");
    key(VK_ESCAPE), home();
    lang::simUse("", ""), frames(2);
    CHECK(g_texts == before || drawn("Settings"), "English again, at once");
    {   // the lettering
        CHECK(!lang::otherLetters("Größe") && lang::otherLetters("Русский") && lang::otherLetters("Ё"), "a Russian name in an English menu gets the Russian letters");
        lang::simUse("ru", "msgid \"\"\nmsgstr \"Language: ru\\nX-Font: Onest\\n\"\nmsgid \"Settings\"\nmsgstr \"Настройки\"\n"), frames(2);
        CHECK(lang::otherLetters("Settings") && drawn("Настройки"), "and in Russian the whole menu has that lettering");
        lang::simUse("", ""), frames(2);
    }
    {   // the choice, shared with the desktop app
        const std::string choice = dir + "language.txt";
        remove(choice.c_str());
        lang::menuOpened();
        CHECK(lang::current() == 0 && !fileExists(choice), "nothing picked and Windows in English: English, and nothing is written");
        lang::choose(0);
        CHECK(fileText(choice) == "en\n", "a pick is kept (%s)", fileText(choice).c_str());
        // the languages that come with the menu, from its Settings
        const auto& all = lang::all();
        const auto ru = std::find_if(all.begin(), all.end(), [](const lang::Language& l) { return l.code == "ru"; });
        CHECK(all.size() > 1 && all[0].name == "English" && ru != all.end() && ru->name == "Русский", "%zu languages come with the menu", all.size());
        home(), pick("Settings"), ui::select(rowOf("Language")), frames(2);
        for (size_t i = 0; i < all.size() && lang::current() != int(ru - all.begin()); ++i) key(VK_RIGHT), frames(2);
        CHECK(lang::all()[size_t(lang::current())].code == "ru" && drawn("Русский") && drawn("Настройки") && fileText(choice) == "ru\n", "Right on Language: Russian at once, under its own name, and kept");
        const std::string saved = fileText(dir + "settings.ini");
        CHECK(saved.find("ru") == std::string::npos || saved.find("anguage") == std::string::npos, "and nothing about it in the other settings");
        if (FILE* f = fopen(choice.c_str(), "wb")) fputs("de\r\n", f), fclose(f);  // the desktop app picked another one meanwhile
        home(), key(VK_F3), frames(8), key(VK_F3), frames(8);
        CHECK(drawn("Einstellungen"), "the app's pick is there when the menu opens again");
        CreateDirectoryW((util::dataDir() + L"languages\\").c_str(), nullptr);  // a line of the player's own
        if (FILE* f = fopen((dir + "languages/de.po").c_str(), "wb")) fputs("msgid \"\"\nmsgstr \"Language: de\\n\"\nmsgid \"Settings\"\nmsgstr \"Optionen\"\nmsgid \"Weather\"\nmsgstr \"%d Wetter\"\n", f), fclose(f);
        lang::choose(0), lang::init(), frames(2);
        CHECK(lang::current() == 0 && drawn("Settings"), "English again");
        lang::choose(1), frames(2);
        CHECK(lang::all()[1].code == "de" && lang::all().size() == all.size() && drawn("Optionen") && drawn("Wetter") && !drawn("%"), "a file in the menu's folder: its lines win, one that can't be used doesn't, the rest stay");
        remove((dir + "languages/de.po").c_str());
        lang::choose(0), frames(2);
        remove(choice.c_str());
    }
}

// Every page and row in a language, beside the same in English: what's cut off, runs into something else or out of the menu that
// doesn't in English. SVI_LANG_FIT=<language file>: scripts/languages.py fit runs it, one language a run.
static int g_fitCount = 0;
static void langFit(const char* path) {
    const std::string file = fileText(path);
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = true, g_playerNow = 0x1234, g_luciaIn = true;
    metaped::simOn = looks::simOn = true;
    bodyshape::simSet(true, 1);
    omui::useNewMenu(true);
    frames(2), key(VK_F3), frames(8);
    struct Seen { std::map<std::string, std::set<std::string>> cut, over; };
    auto look = [&] {
        Seen out;
        std::set<std::string> done;
        auto state = [&](const std::string& where) {
            frames(1);
            for (const Drawn& d : g_drawn) {
                if (d.text.size() > 3 && d.text.compare(d.text.size() - 3, 3, "...") == 0 && d.text.find(' ') != std::string::npos) out.cut[where].insert(d.text);
                for (const Drawn& e : g_drawn) {
                    if (&d == &e || d.text.empty() || e.text.empty() || d.x > e.x) continue;
                    const float mid = std::fabs((d.y + d.size / 2) - (e.y + e.size / 2));
                    if (mid < std::min(d.size, e.size) * 0.55f && d.x + d.w > e.x + 0.0012f) out.over[where].insert(d.text + " | " + e.text);
                }
            }
        };
        std::function<void(int, const std::string&)> go = [&](int depth, const std::string& way) {
            const ui::Menu& m = page();
            const std::string name = m.image.empty() ? m.title : m.image, one = name + (name.find("wardrobe") == 0 ? "" : ":" + m.title);
            frames(14);  // the page has stopped sliding
            const std::vector<ui::Item> items = m.items;
            for (size_t i = 0; i < items.size() && i < 60; ++i) ui::select(int(i)), state(way + " > " + items[i].label);
            if (!done.insert(one).second || depth > 6) return;
            int people = 0;
            for (const ui::Item& it : items) {
                if (it.type != ui::Type::Link || it.target < 0) continue;
                const std::string& to = ui::get(it.target).image;
                if ((to.find("_list") != std::string::npos || to.find("_group") != std::string::npos || to == "swap_new_person" || to == "swap_new_people" || to == "ready_outfits_looks") && ++people > 1) continue;
                if (it.fn) it.fn();
                ui::push(it.target);
                jobs::runPosted();
                go(depth + 1, way + " > " + it.label);
                ui::pop();
            }
        };
        go(0, "Home");
        for (int p : {library::bothPage(), faces::swapMinePage()}) ui::push(p), go(1, "Home > " + ui::get(p).title), ui::pop();
        return out;
    };
    for (const bool pad : {false, true}) {
        if (pad) g_padNow.buttons = 0x0002, frames(1), g_padNow.buttons = 0, frames(2);  // the buttons' names under the menu
        else key(VK_HOME);
        lang::simUse("", "");
        const Seen en = look();
        lang::simUse("fit", file);
        const Seen other = look();
        lang::simUse("", "");
        std::set<std::string> said;
        auto tell = [&](const char* what, const std::map<std::string, std::set<std::string>>& a, const std::map<std::string, std::set<std::string>>& b) {
            for (const auto& w : b) {
                const auto was = a.find(w.first);
                if (w.second.size() <= (was == a.end() ? 0 : was->second.size())) continue;
                for (const std::string& t : w.second)
                    if (said.insert(what + t).second) ++g_fitCount, printf("  %s  %s\n          at %s%s\n", what, t.c_str(), w.first.c_str(), pad ? " (controller)" : "");
            }
        };
        tell("CUT ", en.cut, other.cut), tell("OVER", en.over, other.over);
    }
    {   // a picture of Home and of Settings (SVI_TEST_FRAMES)
        const std::string p = path, code = p.substr(p.rfind('/') + 1, p.rfind('.') - p.rfind('/') - 1);
        lang::simUse(code, file);
        capture(("lang-" + code + "-home").c_str());
        ui::select(rowOf("Settings")), key(VK_RETURN), frames(4), capture(("lang-" + code + "-settings").c_str());
        lang::simUse("", "");
    }
    printf("%d places where this language doesn't fit\n", g_fitCount);
}
