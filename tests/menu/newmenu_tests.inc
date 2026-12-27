// 2.0.0 beta 2: the new menu (menu/src/newmenu.cpp, solace.inc, swap_new.inc). Part of menu_test.cpp.
static void newMenuTests() {
    printf("== the new menu (2.0.0 beta 2)\n");
    const bool gameWas = g_fakeGame, meWas = g_fakeMe, crowdWas = g_crowd, waitWas = g_waitAdvances, simWas = metaped::simOn, looksWas = looks::simOn;
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = true, g_playerNow = 0x1234, g_luciaIn = true;
    metaped::simOn = looks::simOn = true;
    bodyshape::simSet(true, 1);
    if (ui::isOpen()) key(VK_F3), frames(8);
    omui::useNewMenu(true);
    frames(2), key(VK_F3), frames(8);
    if (getenv("OBM_DUMP")) {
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
    capture("n1-home");
    auto open = [](const char* row) { goTo(row), key(VK_RETURN), frames(4), jobs::runPosted(), frames(2); };
    auto home = [] { while (ui::currentMenu() >= 0 && ui::get(ui::currentMenu()).image != "home_new") key(VK_BACK); };
    auto pick = [](const char* row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(4), jobs::runPosted(), frames(2); return r >= 0; };
    (void)open;
    pick("My Looks"), capture("n2-outfits");
    key(VK_TAB), capture("n3-characters"), key(VK_TAB);
    pick("Saving Options"), capture("n4-saving"), home();
    pick("Swap"), capture("n5-swap");
    key(VK_TAB), capture("n6-onyou"), key(VK_TAB);
    pick("Story Characters"), capture("n7-people");
    pick("Alicia"), capture("n8-person"), home();
    pick("Clothes"), capture("n9-clothes"), pick("Hoodies"), capture("n10-hoodies"), key(VK_BACK), pick("Clothing Options"), capture("n11-options"), home();
    pick("Hair & Makeup"), capture("n12-hair"), home();
    pick("Body & Face"), capture("n13-body"), pick("Chest"), capture("n14-chest"), home();
    pick("Director"), capture("n15-director"), home();
    pick("Weather"), capture("n16-weather"), home();
    pick("Undo & Fix"), capture("n17-undo"), home();
    pick("Settings"), capture("n18-settings"), home();
    g_fakeGame = gameWas, g_fakeMe = meWas, g_crowd = crowdWas, g_waitAdvances = waitWas, metaped::simOn = simWas, looks::simOn = looksWas;
}
