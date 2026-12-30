// 2.0.0 beta 4: the emote wheel (menu/src/wheel.inc, emotes.cpp) and Lock Controls (lock.inc). Part of menu_test.cpp.
namespace pads { extern int g_simCamKeep, g_simWalkKeep; extern bool g_simCamRight, g_simKeyFilter; extern std::vector<int> g_simBlocked; extern uint32_t g_simGuardHide, g_simGuardPass; }
namespace game { bool exists(const Entity& e); }
static void wheelTests() {
    printf("== the emote wheel (2.0.0 beta 4)\n");
    const bool gameWas = g_fakeGame, meWas = g_fakeMe, crowdWas = g_crowd, waitWas = g_waitAdvances;
    const uint64_t modelWas = g_leadModel;
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = true, g_playerNow = 0x1234, g_luciaIn = true, g_inCar = false, g_fadedOut = false;
    g_leadModel = 0x6B13B6B43F959856ull;  // Lucia
    const std::string file = g_root + "mods/OutfitBodyManager/emote_wheel.txt";
    const WORD kLeft = 0x0004, kR3 = 0x0080, kB = 0x2000, kRB = 0x0200;
    auto image = [] { return ui::currentMenu() < 0 ? std::string() : page().image; };
    auto home = [&] { if (!ui::isOpen()) key(VK_F3), frames(4); while (image() != "home_new") key(VK_BACK); };
    auto pick = [](const std::string& row) { const int r = rowOf(row); if (r >= 0) ui::select(r), key(VK_RETURN), frames(4), jobs::runPosted(), frames(2); return r >= 0; };
    auto shut = [] { if (ui::isOpen()) key(VK_F3), frames(6); };
    auto stick = [](float x, float y) { g_padNow.rx = SHORT(x * 32767), g_padNow.ry = SHORT(y * 32767); };
    auto up = [&] { g_padNow = SimPad{}, frames(1); };
    auto plays = [](const std::string& what) { return std::count_if(g_log.begin(), g_log.end(), [&](const std::string& l) { return l.find(what) != std::string::npos; }); };
    // what's asked of the game: the animation's number, and tasks cleared
    static std::vector<uint32_t> asked;
    static int cleared;
    asked.clear(), cleared = 0;
    g_onNative = [](uint64_t id, const std::vector<uint64_t>& a) {
        if (id == 0xEDD6EAB0ADB4ABC9ull || id == 0xCB50C32EB2E09E03ull) for (size_t i = 0; i < a.size() && i < 3; ++i) if (a[i] > 0xFFFF && a[i] <= 0xFFFFFFFFull) { asked.push_back(uint32_t(a[i])); break; }
        if (id == 0xE9500D321E10C3EDull) ++cleared;
    };
    auto run = [] { jobs::runPosted(), frames(1); };
    omui::useNewMenu(true);
    up(), shut();

    // ---- with nothing on it
    g_padNow.buttons = kLeft, frames(12);
    CHECK(!omui::wheelOpen() && !(pads::g_simGuardHide & kLeft), "nothing on the wheel: D-pad Left is the game's, held or not");
    up();
    ui::onKeyboard('Y', 1, 0, FALSE, FALSE, FALSE, FALSE), frames(6);
    CHECK(omui::wheelOpen() && drawn("Nothing here yet"), "the key opens it and says how to fill it");
    capture("w5-empty");
    ui::onKeyboard('Y', 1, 0, FALSE, FALSE, TRUE, TRUE), frames(4);
    CHECK(!omui::wheelOpen() && asked.empty() && !cleared, "let go: nothing");

    // ---- favorites
    home(), pick("Director"), pick("Animation");
    CHECK(rowOf("Emote Wheel") >= 0, "Director > Animation has the Emote Wheel");
    pick("Emote Wheel");
    CHECK(rowOf("Nothing on it yet") >= 0, "empty, it says how to add one");
    key(VK_BACK), pick("Dance");
    const std::string twerk = "Stand Dance Twerk (Female)", hiphop = "Stand Dance Hiphop High (Female, Male) #1", cringe = "Stand Dance Techno Cringe Max (Male)";
    CHECK(rowOf(twerk) >= 0 && rowOf(cringe) >= 0, "the dances are there");
    ui::select(rowOf(hiphop)), key(VK_RIGHT), frames(3);
    CHECK(emotes::all().size() == 1 && emotes::all()[0].name == hiphop && drawnAcross("Dance Hiphop High 1 is on your emote wheel") && drawnAcross("D-pad Left held"), "Right puts it on the wheel, and the first time it says how to open it");
    CHECK(page().items[size_t(rowOf(hiphop))].star() && drawn("Off the Wheel"), "it has its star, and Right now takes it off");
    key(VK_RIGHT), frames(2);
    CHECK(emotes::all().empty() && !page().items[size_t(rowOf(hiphop))].star(), "Right again: off");
    ui::select(rowOf(hiphop)), key(VK_RIGHT), ui::select(rowOf(cringe)), key(VK_RIGHT), ui::select(rowOf(twerk)), key(VK_RIGHT), frames(2);
    {  // a click on the star
        const int r = rowOf("Stand Dance Rock High (Female, Male)");
        ui::select(r), frames(3);
        g_mouse.inside = TRUE, g_mouse.x = (40 + 560 - 34) / 1920.f;
        bool hit = false;
        for (float y = 0.1f; y < 0.95f && !hit; y += 0.01f) {
            g_mouse.y = y, g_mouse.buttons = 0, frames(1);
            if (emotes::all().size() == 3) { g_mouse.buttons = 1, frames(1), g_mouse.buttons = 0, frames(1); hit = emotes::all().size() == 4; }
            if (emotes::all().size() < 3) break;
        }
        CHECK(hit, "a click on a row's star puts it on (%zu)", emotes::all().size());
        while (emotes::all().size() > 3) emotes::toggle(emotes::all().back().hash, 4, emotes::all().back().name);
        g_mouse = VhMouse{}, frames(2);
    }
    capture("w6-dances");
    const std::string text = fileText(file);
    CHECK(text.find(hiphop) != std::string::npos && text.find(twerk) != std::string::npos, "they're in a file of their own");
    {
        const auto was = emotes::all();
        util::writeFile(util::dataDir() + L"emote_wheel.txt", text + "something a later version wrote\r\n12345678|4|An animation this version hasn't got\n");
        emotes::testReload();
        CHECK(emotes::all().size() == 4 && emotes::all()[0].hash == was[0].hash && emotes::all()[2].hash == was[2].hash, "read again at the next start, in the same order");
        emotes::toggle(0x12345678u, 4, "x"), frames(2);
        CHECK(fileText(file).find("something a later version wrote") != std::string::npos && emotes::all().size() == 3, "a line it can't read is left in the file");
    }
    key(VK_BACK), pick("Emote Wheel");
    CHECK(rowOf(hiphop) >= 0 && rowOf(twerk) >= 0, "the Emote Wheel page lists them");
    capture("w7-wheel-page");
    shut();

    // ---- D-pad Left
    g_padNow.buttons = kLeft, frames(3);
    CHECK(!omui::wheelOpen() && (pads::g_simGuardHide & kLeft), "just pressed: kept from the game until it's known what it is");
    g_padNow.buttons = 0, frames(1);
    CHECK(!omui::wheelOpen() && pads::g_simGuardPass == kLeft, "a tap is handed to the game");
    frames(3);
    pads::g_simCamKeep = 0;
    g_padNow.buttons = kLeft, frames(10);
    CHECK(omui::wheelOpen() && (pads::g_simGuardHide & kLeft) && pads::g_simCamKeep > 0 && pads::g_simCamRight, "held: the wheel, and the game gets no button, no walking and no camera from the pad");
    CHECK(drawn("Do nothing") && drawn("Stop") && drawn("Twerk") && drawn("Hiphop"), "its emotes, Stop and the X");
    g_padNow = SimPad{}, frames(2), run();
    CHECK(!omui::wheelOpen() && asked.empty() && !cleared, "let go on the X: nothing at all");
    // pointing: up is the first, then clockwise; Lucia can't play a man's
    auto openPad = [&] { g_padNow = SimPad{}, frames(2), g_padNow.buttons = kLeft, frames(10); };
    auto letGo = [&] { g_padNow.buttons = 0, frames(1), run(); g_padNow = SimPad{}, frames(12); };
    openPad(), stick(0, 1), frames(2), letGo();
    CHECK(asked.size() && asked[0] == emotes::all()[0].hash, "pointed up and let go: the first one plays (%zu asked)", asked.size());
    asked.clear(), openPad(), stick(0.8f, 0.8f), frames(2);
    CHECK(drawn("Men only"), "a man's animation says so while you're Lucia");
    letGo();
    CHECK(asked.empty() && drawnAcross("only made for a man"), "and doesn't play, with a word why");
    asked.clear(), openPad(), stick(1, 0), frames(2), stick(0, 0), g_padNow.buttons = 0, frames(1), run();
    CHECK(!asked.empty() && asked[0] == emotes::all()[2].hash, "the stick let go in the same moment still counts");
    frames(12), asked.clear(), openPad(), stick(1, 0), frames(2), stick(0, 0), frames(12), letGo();
    CHECK(asked.empty(), "the stick back in the middle for a moment: the X again");
    asked.clear(), cleared = 0, openPad(), stick(0, -1), frames(2), letGo();
    CHECK(asked.empty() && cleared == 1, "down is Stop");
    cleared = 0, openPad(), stick(-1, 0), frames(2), letGo();
    CHECK(asked.empty() && !cleared, "an empty pane: nothing");
    openPad(), stick(0, 1), frames(2), g_padNow.buttons = kLeft | kB, frames(1);
    CHECK(!omui::wheelOpen(), "B closes it");
    g_padNow.buttons = kLeft, stick(0, 0), frames(20);
    CHECK(!omui::wheelOpen() && (pads::g_simGuardHide & kLeft), "with the button still down it stays closed, and the game doesn't get the button");
    letGo();
    CHECK(asked.empty(), "and nothing played");
    // where it has no business
    g_inCar = true, g_padNow.buttons = kLeft, pads::g_simGuardHide = 0, frames(12);
    CHECK(!omui::wheelOpen() && !(pads::g_simGuardHide & kLeft), "in a car D-pad Left is the car's menu, as ever");
    up(), g_inCar = false;
    g_padNow.buttons = kLeft, g_padNow.lt = 255, pads::g_simGuardHide = 0, frames(12);
    CHECK(!omui::wheelOpen() && !(pads::g_simGuardHide & kLeft), "aiming, it's the shoulder swap");
    up();
    g_fadedOut = true, g_padNow.buttons = kLeft, frames(12);
    CHECK(!omui::wheelOpen(), "not on a black screen");
    g_fadedOut = false, up(), frames(2);
    // with R3 it's the menu's
    g_padNow.buttons = kR3, frames(2), g_padNow.buttons = kR3 | kLeft, frames(12);
    CHECK(ui::isOpen() && !omui::wheelOpen(), "R3 + D-pad Left opens the menu, however long it's held");
    up(), frames(3);
    CHECK(ui::isOpen() && !omui::controlsLocked(), "and letting go of R3 locks nothing");
    g_padNow.buttons = kLeft, frames(20);
    CHECK(!omui::wheelOpen() && ui::isOpen(), "in the menu D-pad Left only moves");
    up(), frames(2);
    g_padNow.buttons = kR3, frames(2), g_padNow.buttons = kR3 | kLeft, frames(12);
    CHECK(!ui::isOpen() && !omui::wheelOpen(), "R3 + D-pad Left closes it, and the wheel stays shut");
    up(), frames(12);
    openPad(), key(VK_F3), frames(2);
    CHECK(!omui::wheelOpen(), "the menu's key while the wheel is open: the wheel goes");
    up(), shut(), frames(10);
    openPad(), g_simTime += 30, frames(2);
    CHECK(!omui::wheelOpen(), "the game stood still (a pause, a load): it's closed");
    up(), frames(12);

    // ---- keyboard and mouse
    auto down = [](int vk) { ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, FALSE, FALSE); };
    auto upKey = [](int vk) { ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, TRUE, TRUE); };
    g_mouse = VhMouse{}, g_mouse.inside = TRUE, g_mouse.x = g_mouse.y = 0.5f, frames(2);
    asked.clear(), g_blocked = 0, down('Y'), frames(5);
    CHECK(omui::wheelOpen() && (g_blocked & VH_BLOCK_MOUSE_POINTER) && drawn("Esc") && drawn("7") == false, "Y held: the wheel, and the mouse is the wheel's");
    g_mouse.x = 0.6f, frames(2), upKey('Y'), frames(1), run();
    CHECK(!asked.empty() && asked[0] == emotes::all()[2].hash, "the mouse to the right, let go: the one on the right plays");
    g_mouse.x = 0.9f, g_mouse.y = 0.1f, frames(10), asked.clear(), down('Y'), frames(5), upKey('Y'), frames(1), run();
    CHECK(asked.empty(), "wherever the mouse was before: opened and let go does nothing");
    frames(10), down('Y'), frames(5), g_mouse.y = 0.02f, frames(1), g_mouse.y = 0.099f, frames(2), upKey('Y'), frames(1), run();
    CHECK(asked.empty(), "the mouse back in the middle: the X");
    frames(10), down('Y'), frames(3), key('3'), upKey('Y'), frames(1), run();
    CHECK(!asked.empty() && asked[0] == emotes::all()[2].hash, "or its number");
    frames(10), asked.clear(), down('Y'), frames(3), key(VK_UP), key(VK_ESCAPE), upKey('Y'), frames(1), run();
    CHECK(asked.empty() && !omui::wheelOpen(), "Esc closes it");
    g_mouse = VhMouse{}, frames(10);
    home(), pick("Clothes"), pick("Search All Clothing"), type("yellow"), frames(3);
    CHECK(!omui::wheelOpen() && !omui::controlsLocked(), "a y or a c typed in a search is a letter");
    type("c"), frames(2);
    CHECK(!omui::controlsLocked(), "and c locks nothing while typing");
    key(VK_ESCAPE), home(), shut();

    // ---- more than seven
    {
        int n = 0;
        for (uint32_t h : {0x663E823Fu}) emotes::toggle(h, 0, "Apply Sun Lotion (Female, Male)"), ++n;
        for (int i = 0; i < ui::menuCount() && n < 10; ++i) if (ui::get(i).image == "director_anim_list") {
            home(), pick("Director"), pick("Animation"), pick("Sit");
            for (const char* r : {"Ground Yoga", "Armchair (Female, Male)", "Curb (Female, Male)", "Steps (Female, Male)", "Bench At Table (Female, Male) #1", "Chair At Table Eat Handheld Food Sandwich (Female, Male)"})
                if (rowOf(r) >= 0) ui::select(rowOf(r)), key(VK_RIGHT), ++n;
            key(VK_BACK), pick("Smoke & Drink"), ui::select(rowOf("Sit Bar Stool Withback At Bar Drink Fishbowl (Female, Male)")), key(VK_RIGHT);
            key(VK_BACK), pick("Phone & Camera"), ui::select(3), key(VK_RIGHT);
            break;
        }
        shut();
        const int all = int(emotes::all().size());
        CHECK(all > 8, "%d on it now", all);
        openPad();
        CHECK(drawn(util::fmt("Wheel 1 of %d", (all + 6) / 7)), "more than seven: another wheel");
        g_padNow.buttons = kLeft | kRB, frames(1), g_padNow.buttons = kLeft, frames(2);
        CHECK(drawn("Wheel 2 of 2"), "RB turns to it");
        asked.clear(), stick(0, 1), frames(2), letGo();
        CHECK(!asked.empty() && asked[0] == emotes::all()[7].hash, "and up is the eighth");
        openPad();
        CHECK(drawn("Wheel 2 of 2"), "it opens where you left it");
        g_padNow.buttons = kLeft | 0x0100, frames(1), letGo();
        // pictures
        openPad(), capture("w1-wheel-open");
        stick(0, 1), frames(1), capture("w2-wheel-pointed");
        stick(-1, 0), frames(1), capture("w3-wheel-left");
        up(), frames(10);
        down('Y'), frames(4), key('4'), capture("w4-wheel-keyboard"), key(VK_ESCAPE), upKey('Y'), frames(10);
        omui::useNewMenu(false), openPad(), stick(1, 0), frames(1);
        CHECK(omui::wheelOpen(), "with the old menu too");
        capture("w8-old-menu"), up(), frames(10), omui::useNewMenu(true);
    }
    // every name fits: no picture or word drawn off the screen, none cut
    {
        const auto was = emotes::all();
        int cut = 0, seen = 0;
        std::string worst;
        home(), pick("Director"), pick("Animation");
        std::vector<emotes::Fav> all;
        for (const char* g : {"Stand", "Sit", "Lean", "Lying Down", "Dance", "Smoke & Drink", "Phone & Camera", "Workout", "Work & Chores", "Jason", "Lucia", "Buddies", "Kneel & Squat"}) {
            pick(g);
            for (const ui::Item& it : page().items) all.push_back({uint32_t(0x70000000u + all.size()), 0, it.label});
            key(VK_BACK);
        }
        shut();
        for (const auto& f : was) emotes::toggle(f.hash, f.group, f.name);
        for (const auto& f : all) emotes::toggle(f.hash, f.group, f.name);
        openPad();
        for (size_t p = 0; p < (all.size() + 6) / 7; ++p) {
            for (const std::string& t : g_texts) { ++seen; if (t.find("...") != std::string::npos) { ++cut; worst = t; } }
            g_padNow.buttons = kLeft | kRB, frames(1), g_padNow.buttons = kLeft, frames(1);
        }
        up(), frames(10);
        CHECK(cut == 0 && seen > 700, "all %zu names can be read whole on the wheel (%d cut%s%s)", all.size(), cut, cut ? ", as " : "", worst.c_str());
        for (const auto& f : all) emotes::toggle(f.hash, f.group, f.name);
        for (const auto& f : was) emotes::toggle(f.hash, f.group, f.name);
        CHECK(emotes::all().size() == was.size(), "back as they were");
    }

    // ---- the buttons in Settings
    home(), pick("Settings");
    CHECK(rowOf("Emote Wheel (Controller)") >= 0 && rowOf("Emote Wheel (Keyboard)") >= 0 && rowOf("Lock Controls (Controller)") >= 0 && rowOf("Lock Controls (Keyboard)") >= 0, "Settings has the buttons of both");
    ui::select(rowOf("Emote Wheel (Controller)")), frames(2), capture("w9-settings");
    key(VK_RIGHT), frames(2);
    CHECK(omui::keys().wheelPad == 0x0008 && omui::keys().wheelPadHold == 0, "the wheel on D-pad Right");
    pick("Emote Wheel (Keyboard)"), key('B'), frames(2);
    pick("Lock Controls (Keyboard)"), key('B'), frames(2);
    CHECK(omui::keys().wheelKey == 'B' && omui::keys().lockKey == 'C', "the wheel's key is B; the lock can't have the same one");
    pick("Lock Controls (Keyboard)"), key('N'), frames(2);
    ui::select(rowOf("Lock Controls (Controller)")), key(VK_RIGHT), frames(2);
    CHECK(omui::keys().lockKey == 'N' && omui::keys().lockPad == 0x0040, "the lock on N and L3");
    shut();
    omui::keys() = omui::Keys(), omui::loadSettings();
    CHECK(omui::keys().wheelPad == 0x0008 && omui::keys().wheelKey == 'B' && omui::keys().lockKey == 'N' && omui::keys().lockPad == 0x0040, "all four are there at the next start");
    openPad();
    CHECK(!omui::wheelOpen(), "D-pad Left is only the game's then");
    up(), g_padNow.buttons = 0x0008, frames(10);
    CHECK(omui::wheelOpen(), "D-pad Right has the wheel");
    up(), frames(10);
    omui::keys().wheelPad = 0x0008, omui::keys().wheelPadHold = kR3;
    g_padNow.buttons = 0x0008, frames(10);
    CHECK(!omui::wheelOpen(), "R3 + D-pad Right: D-pad Right alone is the game's");
    up(), g_padNow.buttons = kR3, frames(3), g_padNow.buttons = kR3 | 0x0008, frames(2);
    CHECK(omui::wheelOpen(), "with R3 held it opens at once");
    g_padNow.buttons = 0x0008, frames(3);
    CHECK(omui::wheelOpen(), "and R3 can be let go, to point with that stick");
    up(), frames(10);
    omui::keys() = omui::Keys(), omui::saveSettings();

    printf("== Lock Controls (2.0.0 beta 4)\n");
    auto click = [&](WORD b) { g_padNow.buttons = b, frames(3), g_padNow.buttons = 0, frames(2); };
    home(), frames(3);
    CHECK(drawn("Lock Controls") && drawn("Off"), "the bar is on Home");
    int without = 0, pagesSeen = 0;
    for (const char* p : {"My Looks", "Swap", "Clothes", "Hair & Makeup", "Body & Face", "Director", "Weather", "Undo & Fix", "Settings"}) {
        home(), pick(p), frames(2), ++pagesSeen;
        if (!drawn("Lock Controls")) ++without;
        key(VK_END), frames(2);
        if (!drawn("Lock Controls")) ++without;
        if (g_lowest > 1.001f) ++without;
    }
    CHECK(!without, "and on every other page (%d looked at), inside the screen", pagesSeen);
    home();
    pads::g_simWalkKeep = 0;
    click(kR3);
    CHECK(omui::controlsLocked() && drawn("On") && drawn("Only walk and look"), "R3 on its own locks");
    g_blocked = 0, pads::g_simKeyFilter = true, pads::g_simBlocked.clear(), frames(1);
    auto kept = [](int vk) { return std::find(pads::g_simBlocked.begin(), pads::g_simBlocked.end(), vk) != pads::g_simBlocked.end(); };
    CHECK(pads::g_simWalkKeep > 0 && (g_blocked & VH_BLOCK_MOUSE) && !(g_blocked & VH_BLOCK_MOUSE_POINTER), "the game gets the pad's sticks and the mouse's moves, no button or click");
    CHECK(kept('F') && kept('E') && kept('R') && kept(VK_SPACE) && kept(VK_SHIFT) && kept(VK_TAB) && kept('1') && kept(VK_ESCAPE) && kept(5) && !kept('W') && !kept('A') && !kept('S') && !kept('D') && !kept(VK_F1 + 9), "and W A S D of the keyboard, not its other keys");
    capture("k1-locked");
    const int sel = ui::selected();
    key(VK_DOWN), g_padNow.buttons = 0x0002, frames(1), up(), frames(1);
    CHECK(ui::selected() != sel, "the menu's own buttons work");
    pick("Clothes"), capture("k2-locked-clothes");
    CHECK(omui::controlsLocked(), "on another page it stays");
    click(kR3), pads::g_simWalkKeep = 0, pads::g_simBlocked.clear(), g_blocked = 0, frames(2);
    CHECK(!omui::controlsLocked() && !pads::g_simWalkKeep && !(g_blocked & VH_BLOCK_MOUSE) && !kept('F') && kept('C'), "again: unlocked, as before; only the lock's own key is kept from the game");
    pads::g_simKeyFilter = false;
    // only on its own
    g_padNow.buttons = kR3, frames(2), g_padNow.buttons = kR3 | 0x1000, frames(1), g_padNow.buttons = kR3, frames(1), up(), frames(2);
    CHECK(!omui::controlsLocked(), "with another button in between: no");
    home();
    g_padNow.buttons = 0x0100, frames(1), g_padNow.buttons = 0x0100 | kR3, frames(2), g_padNow.buttons = 0x0100, frames(1), up(), frames(2);
    CHECK(!omui::controlsLocked(), "with another button down first: no");
    g_padNow.rt = 255, frames(1), g_padNow.buttons = kR3, frames(2), g_padNow.buttons = 0, frames(1), up(), frames(2);
    CHECK(!omui::controlsLocked(), "with a trigger: no");
    g_padNow.lx = 32000, g_padNow.rx = -32000, click(kR3), up();
    CHECK(omui::controlsLocked(), "while walking and looking: yes");
    g_padNow.buttons = kR3, frames(2), g_padNow.buttons = kR3 | kLeft, frames(3);
    CHECK(!ui::isOpen() && !omui::controlsLocked(), "R3 + D-pad Left closes the menu: nothing is held then");
    pads::g_simWalkKeep = 0, up(), frames(10);
    CHECK(!omui::controlsLocked() && !pads::g_simWalkKeep, "the game has its buttons back");
    click(kR3), frames(2);
    CHECK(!omui::controlsLocked() && omui::look().locked, "R3 with the menu closed: nothing of ours");
    g_padNow.buttons = kR3, frames(2), g_padNow.buttons = kR3 | 0x0002, frames(2), up(), frames(3);
    CHECK(!omui::controlsLocked() && !ui::isOpen(), "R3 + D-pad Down is still Undo");
    // the key
    // 2.0.0 beta 34 (Nate: "if someone turns it on it should remember until they want to turn it back off")
    home();
    CHECK(omui::controlsLocked(), "the menu open again: still locked");
    const auto written = [] { return fileText(g_root + "mods/OutfitBodyManager/settings.ini").find("lock_controls=1") != std::string::npos; };
    CHECK(written(), "and written down");
    omui::look().locked = false, omui::loadSettings();
    CHECK(omui::controlsLocked(), "the game started again: still locked");
    shut(), pads::g_simWalkKeep = 0, frames(10);
    CHECK(!omui::controlsLocked() && !pads::g_simWalkKeep, "with the menu closed the game has all of its controls, as ever");
    home(), key('C'), frames(1);
    CHECK(!omui::controlsLocked() && !written(), "switched off: off");
    shut(), home();
    CHECK(!omui::controlsLocked(), "and it stays off");
    key('C'), frames(1);
    CHECK(omui::controlsLocked(), "C locks");
    down('W'), frames(2), key('C'), upKey('W'), frames(1);
    CHECK(!omui::controlsLocked(), "and unlocks, walking or not");
    down(VK_CONTROL), frames(1), key('C'), upKey(VK_CONTROL), frames(1);
    CHECK(!omui::controlsLocked(), "Ctrl + C: no");
    down('C'), frames(1), key('X'), upKey('C'), frames(1);
    CHECK(!omui::controlsLocked(), "C with another key: no");
    down(VK_MENU), frames(90), key('C'), frames(1);  // Alt + Tab away: Alt's release never came
    CHECK(omui::controlsLocked(), "a key let go in another window doesn't hold it up for good");
    upKey(VK_MENU), key('C'), frames(1);
    {  // a click on the bar
        bool hit = false;
        g_mouse.inside = TRUE, g_mouse.x = 300 / 1920.f;
        for (float y = 0.99f; y > 0.6f && !hit; y -= 0.01f) {
            g_mouse.y = y, g_mouse.buttons = 0, frames(1), g_mouse.buttons = 1, frames(1), g_mouse.buttons = 0, frames(1);
            hit = omui::controlsLocked();
        }
        CHECK(hit, "a click on the bar does it too");
        g_mouse = VhMouse{}, frames(1);
    }
    shut(), home();
    CHECK(omui::controlsLocked(), "closed and opened again: locked, until it's switched off");
    click(kR3), up();
    CHECK(!omui::controlsLocked(), "which its button does");
    capture("k3-unlocked"), g_padNow.buttons = 0x0002, frames(1), up(), capture("k4-unlocked-pad"), click(kR3), capture("k5-locked-pad"), pick("Settings"), g_padNow.buttons = 0x0002, frames(1), up(), capture("k6-settings-pad");
    omui::look().locked = false, omui::saveSettings();
    CHECK(g_bad == 0, "nothing drawn off the screen or with a broken number (%d)", g_bad);
    (void)plays;
    shut();
    g_onNative = {};
    g_fakeGame = gameWas, g_fakeMe = meWas, g_crowd = crowdWas, g_waitAdvances = waitWas, g_leadModel = modelWas;
}
