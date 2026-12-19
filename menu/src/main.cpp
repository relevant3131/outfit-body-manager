// Outfit & Body Manager - the in-game menu, a ViceHook plugin (OutfitBodyManager.asi). Needs ViceHook.dll beside it,
// nothing else: no Kerosene.
//
// Opens with R3 + d-pad Left on a pad (hold R3, press Left) or F3 on the keyboard; both can be changed in Settings.
//   My Outfits / My Body Types   named outfits and body types, shared with the desktop app (library.cpp)
//   Wardrobe                     every clothing piece, hair and body item, Wearing Now, Body Layers, Character Looks,
//                                saved outfit slots, Restore Story Outfit (the engine's wardrobe pages)
//   Body Shape                   fat and muscle per body part, chest, hips, size, face, clothes fit and bounce
//   Restore Character            Jason or Lucia back to the restore point taken this session
//   Settings                     open key and pad combo, the menu's colour, side, size and blur, notifications
//
// The wardrobe, Body Shape and Restore Character are Kerosene's own code (MIT), built into this tool in engine/: see
// engine/README.md for exactly which files, the commit they're from, and what was changed. The menu they appear in is
// ours (omui.cpp).
#include "kerosene.h"
#include "library.h"
#include "omui.h"
#include "omversion.h"

extern HMODULE g_module;  // cutouts.cpp

namespace {
bool g_keroseneToo = false;  // Kerosene.asi runs in this game too: the engine's per-frame work is left to it
bool g_started = false;

// Kerosene loaded beside us (an older install): both would hold the body shape and keep looks on every frame.
bool keroseneLoaded() {
    if (GetModuleHandleW(L"Kerosene.asi")) return true;
    const int n = getPluginCount();
    for (int i = 0; i < n; ++i) {
        char name[260] = {};
        if (getPluginInfo(i, name, sizeof name, nullptr) > 0 && util::lower(name).find("kerosene") != std::string::npos) return true;
    }
    return false;
}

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
        m.info("In the Menu", "Up and Down (d-pad or left stick) move, A or Enter selects, B or Backspace goes back, "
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
    ui::get(about).rebuild = [](ui::Menu& m) {
        m.info("Version", "Outfit & Body Manager.", [] { return std::string(OM_VERSION); });
        m.info("ViceHook", "The script hook this menu runs on (needed: it's what loads OutfitBodyManager.asi).",
               [] { return util::fmt("%06X", getHookVersion()); });
        m.info("Discord", "Shared outfits, body types and creations: discord.gg/kd5SGZCt8M");
        m.info("Credits", "The wardrobe, Body Shape and Restore Character engine is Kerosene's (MIT License, by ACDevkit "
               "and the Kerosene contributors). ViceHook by Ethan Aldrich (MIT). Licences in the tool's licenses folder.");
        m.info("Files", "Outfits, body types and settings: mods\\OutfitBodyManager. The log: ViceHook.log in the mods folder.");
    };
    ui::get(page).rebuild = [=](ui::Menu& m) {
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
    const int shapeM = findPage("body_shape");
    const int failsafeM = failsafe::buildMenu();  // made once (the wardrobe made it): its id
    const int settingsM = buildSettings();
    ui::get(home).rebuild = [=](ui::Menu& m) {
        if (g_keroseneToo)
            m.info("Kerosene is running too", "Outfit & Body Manager doesn't need Kerosene any more, and the two change your "
                   "character at the same time. Run install.bat again: it moves Kerosene out of the mods folder (kept in a backup).");
        m.link("My Outfits", library::outfitsPage(), "Your named outfits: save what you're wearing, put any of them on, "
               "rename, replace or delete. The desktop app shares them as codes.")
            .val([] { return util::fmt("%d", library::count(true)); });
        m.link("My Body Types", library::bodiesPage(), "Your named body shapes: save the one you have, apply any of them, "
               "rename, replace or delete.")
            .val([] { return util::fmt("%d", library::count(false)); });
        m.link("Wardrobe", wardrobeM, "Every clothing piece, hairstyle, tattoo and accessory, owned or not. What you're "
               "wearing now, body layers, character looks, saved outfit slots and the story outfit.");
        if (shapeM >= 0)
            m.link("Body Shape", shapeM, "Reshape the character you play: fat and muscle per body part, chest, hips, size, "
                   "face, clothes fit and bounce. Save it in My Body Types.")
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
    buildMenus();
    WAIT(3000);  // every plugin is loaded by now
    g_keroseneToo = keroseneLoaded();
    util::log("v%s ready (game %u, ViceHook %06X): %s opens the menu%s", OM_VERSION, getGameVersion(), getHookVersion(),
              omui::openKeysText().c_str(), g_keroseneToo ? "; Kerosene is loaded too, so the engine's per-frame work is left to it" : "");
    util::toast("Outfit & Body Manager %s: %s opens the menu", OM_VERSION, omui::openKeysText().c_str());
    if (g_keroseneToo)
        util::notify("Kerosene is running too. Outfit & Body Manager doesn't need it, and the two change your character at "
                     "the same time: run install.bat again to move Kerosene out.");
    wine::startup();

    double last = util::now();
    for (;;) {
        const double now = util::now();
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        pads::tick();          // the pad readers; keeping the menu's buttons from the game
        omui::tick(now, dt);   // input, the menu, notifications
        library::tick(now);
        models::validateSome(40);
        if (!g_keroseneToo) {
            game::learnRotationUnits();
            wardrobe::tick(now);
            wearlook::tick(now);       // a look you wore put back when the game dresses Jason or Lucia again
            failsafe::tick(now);       // each lead's restore point, once a session
            game::transformTick(now);
            bodyshape::tick(now);      // holds the body shape you set (nothing when nothing is set)
        }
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
