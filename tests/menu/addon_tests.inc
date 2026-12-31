// Add-ons (2.0.1): a small one made with the same file mods get (solacevi_addon.h), run in turn with the menu as the game does.
#include "addon.h"
#include "solacevi_addon.h"
#include <atomic>
#include <thread>
struct TestMod {  // a page with one of every row, and a second page
    SolaceAddon me; solace::Link link{me};
    bool stopped = false, on = true, loud = false; int size = 35, kind = 0, presses = 0, rights = 0, joins = 0; std::string typed = "hello", got; bool pasted = false;
    explicit TestMod(const char* id = "test-mod", const char* name = "Test Mod") : me{0, id, name, "1.0.0", "Somebody", "For the tests.", "dice"} {}
    void show() {
        using solace::Row;
        const std::string n = std::to_string(presses);
        link.page("main", me.name, {Row(SOLACE_BUTTON, "go", "Press Me", "Counts.").in("Things").with("play").says(n.c_str()).alsoRight("Lock"), Row(SOLACE_SWITCH, "loud", "Loud").at(loud),
                                    Row(SOLACE_SLIDER, "size", "Shorter By").range(0, 100, 5, 1, " cm").at(size), Row(SOLACE_CHOICE, "kind", "Kind").of("Short\nLong").at(kind),
                                    Row(SOLACE_TEXT, "name", "A Name").says(typed.c_str()).letters(100), Row(SOLACE_PASTE, "paste", "Paste Here"), Row(SOLACE_PAGE, "more", "More of It"),
                                    Row(SOLACE_BUTTON, "no", "Not Now", "Because.").grey(), Row(SOLACE_INFO, "say", "Good to know").says("Yes")});
        link.page("more", "More of It", {Row(SOLACE_BUTTON, "back", "Go Back")});
    }
    void turn() {
        if (stopped || !link.tick()) return;
        if (link.joined()) ++joins, show();
        SolaceEvent e; std::string t;
        while (link.event(&e, &t)) {
            const std::string row = e.row;
            if (e.what == SOLACE_ON || e.what == SOLACE_OFF) on = e.what == SOLACE_ON;
            else if (e.what == SOLACE_RIGHT) ++rights;
            else if (row == "go") ++presses, link.message("pressed");
            else if (row == "loud") loud = e.number != 0;
            else if (row == "size") size = e.number;
            else if (row == "kind") kind = e.number;
            else if (row == "back") link.open("main");
            else if (e.what == SOLACE_TYPED) typed = t;
            else if (e.what == SOLACE_PASTED) got = t, pasted = true;
            show();
        }
    }
};
static std::vector<TestMod*> g_mods;
static void addonFrames(int n) { while (n-- > 0) { for (TestMod* m : g_mods) m->turn(); addon::tick(g_simTime), frame(); } }
static void addonTests() {
    printf("== add-ons (2.0.1)\n");
    omui::useNewMenu(true), frames(2);
    auto press = [](int vk) { key(vk), addonFrames(4); };
    auto home = [&] { while (ui::currentMenu() >= 0 && page().image != "home_new" && page().image != "home") press(VK_BACK); };
    auto pick = [&](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), press(VK_RETURN); return r >= 0; };
    auto item = [](const std::string& row) { const int r = rowOf(row); return r < 0 ? ui::Item() : page().items[size_t(r)]; };
    const std::string ini = g_root + "mods/SolaceVI/addons.ini";
    if (!ui::isOpen()) press(VK_F3);
    addonFrames(8), home();
    CHECK(fileText(ini).find("last-time=1|Last Time|2.0|Somebody|0\n") != std::string::npos, "one that ran in the last game: not running in this one, for the desktop app");
    CHECK(page().items.size() == 9 && rowOf("Add-ons") < 0, "no add-on: the front page is as it was, 9 tiles");
    capture("addons-0-none");
    pick("Settings"); CHECK(rowOf("Add-ons") < 0, "and nothing of it in Settings"); home();

    TestMod a, b("other-mod", "Another Mod");
    g_mods = {&a, &b}, addonFrames(3);
    CHECK(addon::count() == 2 && page().items.size() == 10 && rowOf("Add-ons") == 9, "two add-ons, with the front page open: one more tile, the last");
    CHECK(item("Add-ons").span == item("My Looks").span && item("Add-ons").tall == item("My Looks").tall && item("Add-ons").span == 12, "as wide and as tall as My Looks");
    capture("addons-1-home");
    const int bad = g_bad;
    for (int side : {0, 1}) for (int scale : {10, 70, 100, 120, 150}) omui::look().side = side, omui::look().scale = scale, g_lowest = 0, addonFrames(3), g_bad += g_lowest > 1.001f;
    omui::look().side = 0, omui::look().scale = 100, addonFrames(2);
    CHECK(g_bad == bad, "the front page with it fits at every size, left and right");
    pick("Add-ons"); CHECK(rowOf("Another Mod") == 0 && rowOf("Test Mod") == 1, "both are on its page"); capture("addons-2-list");
    g_mods = {&a}, b.link.leave(), addonFrames(2); CHECK(addon::count() == 1 && rowOf("Another Mod") < 0, "one that is unloaded goes from it");
    usleep(200000); CHECK(fileText(ini).find("other-mod=1|Another Mod|1.0.0|Somebody|0\n") != std::string::npos, "and isn't running for the desktop app");
    pick("Test Mod"), addonFrames(2); CHECK(page().title == "Test Mod" && item("Shorter By").type == ui::Type::Float && item("Not Now").badge == ui::Badge::NA, "its page opens"); capture("addons-3-page");
    ui::select(rowOf("Shorter By")), press(VK_RIGHT), press(VK_RIGHT); CHECK(a.size == 45 && drawn("4.5 cm"), "a slider: 3.5 cm to 4.5 cm, and the mod knows");
    pick("Press Me"); CHECK(a.presses == 1 && item("Press Me").value() == "1" && ui::selected() == rowOf("Press Me"), "a button: the mod changes its page, still on the same row");
    press(VK_RIGHT); CHECK(a.rights == 1 && a.presses == 1, "Right on it is another thing");
    pick("Loud"); CHECK(a.loud && *item("Loud").b, "a switch");
    ui::select(rowOf("Kind")), press(VK_RIGHT); CHECK(a.kind == 1, "a choice");
    pick("A Name"); CHECK(ui::textInputActive(), "a box to type in");
    type(std::string(70, 'x').c_str()), press(VK_RETURN); CHECK(a.typed == "hello" + std::string(70, 'x'), "more letters than a save's name takes");
    pick("Not Now"); CHECK(a.presses == 1, "a grey row does nothing");
    pick("More of It"); CHECK(page().title == "More of It", "its second page"); pick("Go Back"), addonFrames(2); CHECK(page().title == "Test Mod", "and back to the first, by the mod");
    int held = 20;
    addon::simClipboard = [&held](std::string* t) { return --held < 0 ? (*t = "one\ntwo", true) : false; };
    pick("Paste Here"); CHECK(!a.pasted, "another program has the clipboard: it waits"); addonFrames(30); CHECK(a.pasted && a.got == "one\ntwo", "and then the text comes, line breaks and all");
    addon::simClipboard = [](std::string* t) { return *t = std::string(262143, 'a') + "\xC3\xA9" + std::string(50000, 'b'), true; };
    pick("Paste Here"), addonFrames(2); CHECK(a.got == std::string(262143, 'a'), "a very long one is cut at 256 KB, and not in the middle of a letter");
    a.pasted = false, addon::simClipboard = [](std::string*) { return false; };
    pick("Paste Here"), addonFrames(70); CHECK(a.pasted && a.got.empty(), "never to be had: no text, after a second");
    addon::simClipboard = nullptr;

    // switched off, here and in the desktop app
    pick("Use This Add-on"); CHECK(!a.on && rowOf("Press Me") < 0 && rowOf("Switched Off") == 0, "switched off: the mod is told, and its rows are gone");
    usleep(200000); CHECK(fileText(ini).find("test-mod=0|Test Mod|1.0.0|Somebody|1") != std::string::npos, "kept in addons.ini");
    pick("Use This Add-on"); CHECK(a.on && rowOf("Press Me") >= 0, "and on again");
    home(), usleep(200000);
    if (FILE* f = fopen(ini.c_str(), "wb")) fputs("test-mod=0|Test Mod|1.0.0|Somebody|1\n", f), fclose(f);
    pick("Add-ons"), addonFrames(3); CHECK(!a.on && drawn("Off"), "switched off in the desktop app while the game runs: off here too");
    pick("Test Mod"), pick("Use This Add-on"); CHECK(a.on, "and on again");

    // it stops, is only slow, or is there twice
    const size_t undo = library::undoSteps();
    a.stopped = true, addonFrames(320);
    CHECK(rowOf("Not Answering") == 0 && item("Press Me").badge == ui::Badge::NA, "a mod that hangs: its rows are grey and the page says so");
    usleep(200000); CHECK(fileText(ini).find("test-mod=1|Test Mod|1.0.0|Somebody|0\n") != std::string::npos, "and the desktop app hears that it isn't running"); capture("addons-4-stopped");
    a.stopped = false, addonFrames(3); CHECK(rowOf("Not Answering") < 0 && item("Press Me").badge != ui::Badge::NA && a.joins == 1, "it was only slow: as before");
    usleep(200000); CHECK(fileText(ini).find("test-mod=1|Test Mod|1.0.0|Somebody|1\n") != std::string::npos, "running again there too");
    TestMod twin;
    g_logged.clear(), g_mods = {&a, &twin}, addonFrames(300);
    CHECK(addon::count() == 1 && twin.link.refused() == SOLACE_SAME_ID && logged("another one with this id") == 1, "a second one with the same ID is turned away, with one line in the log");
    a.stopped = true, addonFrames(500); CHECK(twin.joins == 1 && twin.link.here() && addon::count() == 1, "the first one died: the second asks again by itself and takes its place");
    g_mods = {&twin}, home();
    omui::useNewMenu(false), addonFrames(2), press(VK_F3), press(VK_F3), home();
    CHECK(rowOf("Add-ons") >= 0 && pick("Add-ons") && pick("Test Mod") && rowOf("Press Me") >= 0, "in the old menu too: a row on its Home");
    home(), omui::useNewMenu(true), addonFrames(2), press(VK_F3), press(VK_F3), home();
    addon::shutdown(), twin.turn(); CHECK(!twin.link.here() && !twin.link.event(nullptr), "no menu: nothing for it to call, and it carries on");
    addon::testUp(), addonFrames(450); CHECK(twin.link.here(), "the menu is back: so is it");
    twin.link.leave(), g_mods.clear(), addonFrames(3);
    CHECK(page().items.size() == 9 && library::undoSteps() == undo, "all gone: the front page is as it was, and Undo knows nothing of any of it");

    // nonsense
    const SolaceApi* api = solace_board()->api;
    SolaceAddon me = {sizeof(SolaceAddon), "bad-one", "Bad \x01One\x7f", "9", "x", nullptr, "no-such-icon"};
    const int n = api->join(&me);
    CHECK(n > 0, "a badly written one joins");
    SolaceRow r[3] = {};
    for (auto& x : r) x.size = sizeof x, x.kind = SOLACE_BUTTON, x.id = "a", x.label = "Same";
    CHECK(api->page(n, "main", "Bad", r, 3) == SOLACE_BAD && api->page(n, "main", "Bad", nullptr, 3) == SOLACE_BAD && api->page(n, "../x", "Bad", r, 1) == SOLACE_BAD && api->page(n, "main", "Bad", r, 100000) == SOLACE_FULL &&
          api->page(999, "main", "Bad", r, 1) == SOLACE_NOT_YOURS && api->join(nullptr) == SOLACE_BAD, "rows with one id, none, too many, a bad page, somebody else's number: all refused");
    r[0].kind = SOLACE_SLIDER, r[0].least = 5, r[0].most = 5;
    CHECK(api->page(n, "main", "Bad", r, 1) == SOLACE_BAD, "a slider with no way to go: refused");
    r[0].most = 50, r[0].step = 1, r[0].unit = "%s%n%d";
    const std::string lots(100000, 'W');
    r[0].label = lots.c_str(), r[0].help = lots.c_str();
    CHECK(api->page(n, "main", lots.c_str(), r, 1) == 0, "very long words and format marks: taken, and cut");
    addonFrames(2), home(), pick("Add-ons"), addonFrames(2), pick("Bad One"), addonFrames(4);
    CHECK(page().items.size() >= 3 && !g_bad && drawn("%s%n%d"), "and drawn with nothing outside the screen");
    CHECK(api->open(n, "nowhere") == SOLACE_BAD, "it can't open a page it hasn't got");
    home();
    CHECK(api->open(n, "main") == SOLACE_BAD && page().image == "home_new", "or come up over a page of the menu's");
    api->leave(n), addonFrames(3);

    // speed: the most an add-on may do, every frame
    {
        const int m = api->join(&me);
        std::vector<SolaceRow> many(200, SolaceRow{});
        std::vector<std::string> ids(200);
        for (int i = 0; i < 200; ++i) ids[size_t(i)] = "r" + std::to_string(i), many[size_t(i)].size = sizeof(SolaceRow), many[size_t(i)].kind = SOLACE_SWITCH, many[size_t(i)].id = ids[size_t(i)].c_str(), many[size_t(i)].label = "A switch";
        api->page(m, "main", "Many", many.data(), 200), addonFrames(2), home(), pick("Add-ons"), pick("Bad One");
        const auto t0 = std::chrono::steady_clock::now();
        for (int i = 0; i < 300; ++i) api->page(m, "main", "Many", many.data(), 200), addon::tick(g_simTime);
        const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count() / 300;
        CHECK(ms < 2, "a page of 200 rows given anew every single frame costs %.2f ms a frame", ms);
        const auto t1 = std::chrono::steady_clock::now();
        for (int i = 0; i < 3000; ++i) { SolaceEvent e; e.size = sizeof e; api->event(m, &e); addon::tick(g_simTime); }
        printf("        with nothing going on: %.4f ms a frame\n", std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t1).count() / 3000);
        api->leave(m), addonFrames(2);
    }
    // a loader that runs each mod on a thread of its own: it gives pages, joins and leaves while the menu draws them
    {
        std::atomic<bool> go{true};
        std::atomic<int> rounds{0};
        std::thread other([&] {
            while (go) {
                const int m = api->join(&me);
                for (int k = 0; k < 20 && go; ++k) {
                    std::vector<SolaceRow> some(size_t(1 + k * 3), SolaceRow{});
                    std::vector<std::string> ids(some.size());
                    for (size_t i = 0; i < some.size(); ++i) ids[i] = "r" + std::to_string(i), some[i].size = sizeof(SolaceRow), some[i].kind = i % 2 ? SOLACE_SWITCH : SOLACE_BUTTON, some[i].id = ids[i].c_str(), some[i].label = "One";
                    api->page(m, "main", "Threads", some.data(), int32_t(some.size()));
                    SolaceEvent e; e.size = sizeof e; api->event(m, &e);
                    SolaceState st; st.size = sizeof st; api->state(m, &st), api->open(m, "main");
                }
                api->leave(m), ++rounds;
                std::this_thread::sleep_for(std::chrono::microseconds(300));
            }
        });
        home(), pick("Add-ons");
        for (int i = 0; i < 400; ++i) { if (i % 40 == 0) home(), pick("Add-ons"), pick("Bad One"); addon::tick(g_simTime), frame(); if (i % 7 == 0) key(VK_DOWN), key(VK_RETURN); }
        go = false, other.join(), addonFrames(3);
        CHECK(rounds > 20 && !g_bad, "joining, changing and leaving from another thread while the menu draws: %d rounds, nothing wrong", rounds.load());
    }
    home();
}
