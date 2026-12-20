// Outfit & Body Manager - the in-game menu, a ViceHook plugin (OutfitBodyManager.asi). Needs ViceHook.dll beside it,
// nothing else.
//
// Opens with R3 + d-pad Left on a pad (hold R3, press Left) or F3 on the keyboard; both can be changed in Settings.
//   My Outfits / My Body Types / My Outfit + Body   named outfits, body types and both together, shared with
//                                the desktop app (library.cpp)
//   Wardrobe                     every clothing piece, hair and body item, Wearing Now, Body Layers, Character Looks,
//                                saved outfit slots, Restore Story Outfit (the engine's wardrobe pages)
//   Body Shape                   fat and muscle per body part, chest, hips, size, face, clothes fit and bounce
//   Restore Character            Jason or Lucia back to the restore point taken this session
//   Settings                     open key and pad combo, the menu's colour, side, size and blur, notifications
//
// The wardrobe, Body Shape and Restore Character are the engine in engine/ (MIT: engine/LICENSE). The menu they appear
// in is ours (omui.cpp).
#include "obm_engine.h"
#include "clothpics.h"
#include "faces.h"
#include "library.h"
#include "omui.h"
#include "omversion.h"

#include <algorithm>

extern HMODULE g_module;  // cutouts.cpp

namespace {
bool g_started = false;

int findPage(const char* image) {
    for (int i = 0; i < ui::menuCount(); ++i)
        if (ui::get(i).image == image) return i;
    return -1;
}

// ---- Settings ----------------------------------------------------------------------------------------------------------
int g_accent = 0, g_side = 1, g_scale = 100, g_combo = 0;
bool g_blur = true, g_warnings = true;
void pullSettings() {
    const omui::Look& l = omui::look();
    g_accent = l.accent, g_side = l.side, g_scale = l.scale, g_blur = l.blur, g_warnings = l.warnings;
    g_combo = omui::padComboIndex();
    if (g_combo < 0) g_combo = 0;
}
void pushSettings() {
    omui::Look& l = omui::look();
    l.accent = g_accent, l.side = g_side, l.scale = g_scale, l.blur = g_blur, l.warnings = g_warnings;
    const auto& combos = omui::padCombos();
    if (g_combo >= 0 && g_combo < int(combos.size()))
        omui::keys().padHold = combos[size_t(g_combo)].hold, omui::keys().padPress = combos[size_t(g_combo)].press;
    omui::saveSettings();
}
void onKeyPicked(int vk) {
    omui::keys().key = vk;
    omui::saveSettings();
    util::toast(vk ? "The menu now opens with %s" : "No keyboard key opens the menu now%s", vk ? omui::keyName(vk).c_str() : "");
    ui::refresh();
}
void onResetYes(void*) {
    omui::look() = omui::Look();
    omui::keys() = omui::Keys();
    pullSettings();
    omui::saveSettings();
    util::toast("Settings back to how they came");
    ui::refresh();
}

int buildSettings() {
    const int controls = ui::create("Controls", "settings_controls");
    const int look = ui::create("Appearance", "settings_appearance");
    const int about = ui::create("About", "settings_about");
    const int pics = ui::create("Clothing Pictures", "settings_pictures");
    const int page = ui::create("Settings", "settings");
    ui::get(controls).rebuild = [](ui::Menu& m) {
        pullSettings();
        std::vector<std::string> names;
        for (const auto& c : omui::padCombos()) names.emplace_back(c.name);
        m.list("Pad Combo", &g_combo, names, "Hold the first button and press the second to open or close the menu. "
               "R3 is pressing the right stick in.", [] { pushSettings(); })
            .noWrap();
        m.action("Keyboard Key", "Select, then press the key that should open the menu. Esc: none.", [] { omui::captureKey(onKeyPicked); })
            .val([] { return omui::keyName(omui::keys().key); });
        m.info("In the Menu", "Up and Down on the d-pad move (the left stick still walks), A or Enter selects, B or Backspace goes back, "
               "Left and Right change a value. LB and RB jump a page. The mouse works too.");
    };
    ui::get(look).rebuild = [](ui::Menu& m) {
        pullSettings();
        m.list("Accent Colour", &g_accent, omui::accentNames(), "The colour of the selection, switches and sliders.", [] { pushSettings(); });
        static const std::vector<std::string> kSides = {"Left", "Right"};
        m.list("Menu Side", &g_side, kSides, "Which side of the screen the menu opens on.", [] { pushSettings(); }).noWrap();
        m.integer("Menu Size", &g_scale, 70, 150, 10, "%d%%", "How big the menu is drawn (100% at 1080p).", [] { pushSettings(); });
        m.toggle("Blur Behind the Menu", &g_blur, "Blurs the game behind the menu (needs ViceHook 0.21 or newer and its "
                 "in-frame overlay; otherwise the panel is just darker).", [] { pushSettings(); });
        m.toggle("Show Warnings", &g_warnings, "Notifications when something couldn't be done. They're always written "
                 "to ViceHook.log too.", [] { pushSettings(); });
        m.action("Reset Settings", "The menu's colour, side, size, keys and pad combo back to how they came.",
                 [] { omui::confirm("Put every setting back to how it came?", "Reset", onResetYes, nullptr); });
    };
    ui::get(pics).rebuild = [](ui::Menu& m) {
        m.toggle("Clothing Pictures", clothpics::enabled(), "A picture of the highlighted piece beside the menu in the Wardrobe "
                 "lists. The game has none, so each is made on your PC the first time you rest on a piece with Preview "
                 "While Browsing on, then shows at once every time after.", [] { clothpics::saveSettings(); });
        m.toggle("Black Background", clothpics::black(), "On: just your character in the piece, cut out on black (the "
                 "picture on screen holds still for a split second while it's taken). Off: what's behind them stays in it, "
                 "and nothing on screen changes.", [] { clothpics::saveSettings(); });
        m.action("Delete All Pictures", "Deletes every picture made so far. They're made again as you browse.",
                 [] { clothpics::clearAll(); util::toast("Clothing pictures deleted"); ui::refresh(); })
            .val([] { return util::fmt("%d", clothpics::count()); });
    };
    ui::get(about).rebuild = [](ui::Menu& m) {
        m.info("Version", "Outfit & Body Manager.", [] { return std::string(OM_VERSION); });
        m.info("ViceHook", "The script hook this menu runs on (needed: it's what loads OutfitBodyManager.asi).",
               [] { return util::fmt("%06X", getHookVersion()); });
        m.info("Discord", "Shared outfits, body types and creations: discord.gg/kd5SGZCt8M");
        m.info("Credits", "Wardrobe, Body Shape and Restore Character engine by ACDevkit and contributors (MIT License). "
               "ViceHook by Ethan Aldrich (MIT). Licences in the tool's licenses folder.");
        m.info("Files", "Outfits, body types and settings: mods\\OutfitBodyManager. The log: ViceHook.log in the mods folder.");
    };
    ui::get(page).rebuild = [=](ui::Menu& m) {
        m.toggle("Keep My Swaps on Load", faces::keepOnLoad(), "On: the face and body you swapped come back on Jason and Lucia "
                 "every time the game loads, until you change them. Off: they load as themselves.", [] { faces::saveSettings(); });
        m.toggle("Live Edits From the App", library::liveEdits(), "On: the desktop app's Character Editor changes your body "
                 "and face here as you move its sliders (Jason or Lucia, whoever it's set to). Off: the app can still save "
                 "body types for My Body Types.", [] { library::saveLiveSetting(); });
        m.link("Clothing Pictures", pics, "A picture of each piece beside the Wardrobe lists, made on your PC as you browse.")
            .val([] { return std::string(*clothpics::enabled() ? "On" : "Off"); });
        m.link("Controls", controls, "The pad combo and the keyboard key that open the menu.")
            .val([] { return omui::openKeysText(); });
        m.link("Appearance", look, "Accent colour, side, size, blur and warnings.");
        m.link("About", about, "Version, credits and where your files are.");
    };
    return page;
}

void buildMenus() {
    const int home = ui::create("Home", "home");
    library::buildPages();
    const int wardrobeM = wardrobe::buildMenu();  // also makes Body Shape and Restore Character
    {  // 1.1.0: the Wardrobe is clothes only, kept simple: what you use most, in this order, and the rest under More
       // Options. Copy Someone's Outfit sits in it too.
        static const std::vector<std::string> kMain = {"Clothing", "Hair & Body", "Copy Someone's Outfit", "Wearing Now",
                                                       "Take Off Everything", "Put Clothes Back", "Character Looks", "Restore Story Outfit"};
        auto own = ui::get(wardrobeM).rebuild;
        const int more = ui::create("More Options", "wardrobe_more");
        ui::get(more).rebuild = [own](ui::Menu& m) {  // the Wardrobe's other rows (switches, layers, what it is)
            if (own) own(m);
            m.title = "More Options";
            m.items.erase(std::remove_if(m.items.begin(), m.items.end(),
                                         [](const ui::Item& it) { return std::find(kMain.begin(), kMain.end(), it.label) != kMain.end(); }),
                          m.items.end());
            if (m.items.empty()) m.info("Nothing else here", "Everything the Wardrobe has is on its first page.");
        };
        ui::get(wardrobeM).rebuild = [own, more](ui::Menu& m) {
            if (own) own(m);
            m.link("Copy Someone's Outfit", faces::outfitPage(), "Walk up to anyone in the world and wear what they're wearing. "
                   "Your face, body and hair stay.");
            std::vector<ui::Item> kept;
            for (const std::string& label : kMain)
                for (const ui::Item& it : m.items)
                    if (it.label == label) { kept.push_back(it); break; }
            const bool other = std::any_of(m.items.begin(), m.items.end(),
                                           [](const ui::Item& it) { return std::find(kMain.begin(), kMain.end(), it.label) == kMain.end(); });
            m.items = std::move(kept);
            if (other) m.link("More Options", more, "Stay Undressed, Body Layers, which items are listed, and what the Wardrobe can read now.");
        };
    }
    const int shapeM = findPage("body_shape");
    if (shapeM >= 0) {  // 1.1.0: Face Swap and Body Swap at the top of Body Shape (everything about the body in one place)
        auto own = ui::get(shapeM).rebuild;
        ui::get(shapeM).rebuild = [own](ui::Menu& m) {
            if (own) own(m);
            m.link("Face Swap", faces::facePage(), "Someone else's face on Jason or Lucia: anyone in the game, or the person "
                   "nearest you. Body, hair and clothes stay.")
                .val([] { return faces::faceSummary(); });
            m.link("Body Swap", faces::bodyPage(), "Someone else's body on Jason or Lucia: anyone in the game, or the person "
                   "nearest you. Face, hair and clothes stay.")
                .val([] { return faces::bodySummary(); });
            std::rotate(m.items.begin(), m.items.end() - 2, m.items.end());
        };
    }
    const int failsafeM = failsafe::buildMenu();  // made once (the wardrobe made it): its id
    const int settingsM = buildSettings();
    ui::get(home).rebuild = [=](ui::Menu& m) {
        m.link("My Outfits", library::outfitsPage(), "Your named outfits: save what you're wearing, put any of them on, "
               "rename, replace or delete. The desktop app shares them as codes.")
            .val([] { return util::fmt("%d", library::count(true)); });
        m.link("My Body Types", library::bodiesPage(), "Your named body shapes: save the one you have, apply any of them, "
               "rename, replace or delete.")
            .val([] { return util::fmt("%d", library::count(false)); });
        m.link("My Outfit + Body", library::bothPage(), "An outfit and a body shape saved together and put on together: "
               "save what you're wearing with your body, wear any of them, rename, replace or delete.")
            .val([] { return util::fmt("%d", library::countBoth()); });
        m.link("Wardrobe", wardrobeM, "Clothes, hairstyles, tattoos and accessories, owned or not. Copy what someone near "
               "you is wearing, take everything off, or put the story outfit back.");
        if (shapeM >= 0)
            m.link("Body Shape", shapeM, "Someone else's face or body (Face Swap, Body Swap), and every slider: fat and muscle "
                   "per body part, chest, hips, size, face shape, clothes fit and bounce. Save it in My Body Types.")
                .exp();
        m.link("Restore Character", failsafeM, "Jason or Lucia back to the restore point taken this session: head, body "
               "and every piece. For when they lose their head or body (a save made in another look).");
        m.link("Settings", settingsM, "Open key and pad combo, the menu's colour, side and size.");
    };
    omui::setHome(home);
}

void uiMain() {
    if (g_started) return;  // a host that starts the script twice gets one menu
    g_started = true;
    srand(GetTickCount());
    omui::loadSettings();
    i18n::load();
    models::load();
    library::init();
    faces::init();
    buildMenus();
    clothpics::init();
    WAIT(3000);  // every plugin is loaded by now
    util::log("v%s ready (game %u, ViceHook %06X): %s opens the menu", OM_VERSION, getGameVersion(), getHookVersion(),
              omui::openKeysText().c_str());
    util::toast("Outfit & Body Manager %s: %s opens the menu", OM_VERSION, omui::openKeysText().c_str());
#ifdef _WIN32
    {  // 1.1.1: where the game loaded this menu from, so install.bat and update.bat replace this very file next time
        wchar_t me[MAX_PATH] = {}, base[MAX_PATH] = {};
        const DWORD n = GetModuleFileNameW(g_module, me, MAX_PATH), b = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (n && n < MAX_PATH && b && b < MAX_PATH) {
            const std::wstring dir = std::wstring(base) + L"\\OutfitBodyManager";
            CreateDirectoryW(dir.c_str(), nullptr);
            const std::string line = util::toUtf8(std::wstring(me, n)) + "|" + OM_VERSION + "\r\n";
            const HANDLE h = CreateFileW((dir + L"\\loaded.txt").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h != INVALID_HANDLE_VALUE) {
                DWORD wrote = 0;
                WriteFile(h, line.data(), DWORD(line.size()), &wrote, nullptr);
                CloseHandle(h);
            }
            util::log("loaded from %s", util::toUtf8(std::wstring(me, n)).c_str());
            // 1.1.3: a player whose earlier install put the menu in the wrong folder (tidy_installs.ps1 wrote this) is
            // told once, here where it finally loads, that it was a bug and it's fixed. Only in 1.1.x.
            const std::wstring fixed = dir + L"\\install_fixed.txt";
            if (GetFileAttributesW(fixed.c_str()) != INVALID_FILE_ATTRIBUTES) {
                if ((std::string(OM_VERSION).rfind("1.1.", 0) == 0 || std::string(OM_VERSION).rfind("1.2.", 0) == 0))
                    util::notify("Outfit & Body Manager is in the right mods folder now. An installer bug had put it somewhere the game "
                                 "didn't load it from: that's fixed. Sorry about that!");
                DeleteFileW(fixed.c_str());
            }
        }
    }
#endif
    wine::startup();

    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        pads::tick();          // the pad readers; keeping the menu's buttons from the game
        clothpics::tick(now);  // 1.2.0: a clothing picture being made (before the menu is drawn: its card stays off meanwhile)
        omui::tick(now, dt);   // input, the menu, notifications
        library::tick(now);
        faces::tick(now);          // a face or skin you picked put back when the game builds the character again
        models::validateSome(40);
        game::learnRotationUnits();
        wardrobe::tick(now);
        wearlook::tick(now);       // a look you wore put back when the game dresses Jason or Lucia again
        failsafe::tick(now);       // each lead's restore point, once a session
        game::transformTick(now);
        bodyshape::tick(now);      // holds the body shape you set (nothing when nothing is set)
        wine::frame(now, omui::drewThisFrame());  // under Gamescope: the overlay's last picture cleared
        WAIT(0);
    }
}
}  // namespace

#ifdef OBM_TEST
void obmTestBuildMenus() { buildMenus(); }  // tests/menu: the real menu tree, without the script loop
#endif

BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(ui::onKeyboard);
        break;
    case DLL_PROCESS_DETACH:
        pads::shutdown();                           // the game gets every pad button back (no natives)
        bodyshape::shutdown(reserved != nullptr);   // the pose callbacks off, once no game thread is inside them
        keyboardHandlerUnregister(ui::onKeyboard);
        scriptUnregister(module);
        break;
    }
    return TRUE;
}
