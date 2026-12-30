// SolaceVI - the in-game menu, a ViceHook plugin (SolaceVI.asi). Needs ViceHook.dll beside it,
// nothing else.
//
// Opens with R3 + d-pad Left on a pad (hold R3, press Left) or F3 on the keyboard; both can be changed in Settings.
//   My Characters / My Outfits   whole looks (outfit + body; bodies on their own are a page in there) and named outfits,
//                                shared with the desktop app (library.cpp)
//   Wardrobe                     every clothing piece, hair and body item, Wearing Now, Body Layers, Character Looks,
//                                saved outfit slots, Restore Story Outfit (the engine's wardrobe pages)
//   Body Shape                   fat and muscle per body part, chest, hips, size, face, clothes fit and bounce
//   Restore Character            Jason or Lucia back to the restore point taken this session
//   Settings                     open key and pad combo, the menu's colour, side, size and blur, notifications
//
// The wardrobe, Body Shape and Restore Character are the engine in engine/ (MIT: engine/LICENSE). The menu they appear
// in is ours (omui.cpp).
#include "svi_engine.h"
#include "carry.h"
#include "cost.h"
#include "director.h"
#include "themes.h"
#include "faces.h"
#include "friend.h"
#include "gatehook.h"
#include "lang.h"
#include "library.h"
#include "newmenu.h"
#include "omui.h"
#include "skin.h"
#include "omversion.h"

#include <algorithm>

extern HMODULE g_module;  // cutouts.cpp

namespace {
bool g_started = false;
bool g_booted = false;  // weather::bootWatch ran (not in a copy that waits)

int findPage(const char* image) {
    for (int i = 0; i < ui::menuCount(); ++i)
        if (ui::get(i).image == image) return i;
    return -1;
}

// ---- Settings ----------------------------------------------------------------------------------------------------------
int g_accent = 0, g_side = 1, g_scale = 100, g_length = 100, g_combo = 0, g_undoCombo = 0, g_wheelButton = 0, g_lockButton = 0;
bool g_blur = true, g_warnings = true;
void pullSettings() {
    const omui::Look& l = omui::look();
    g_accent = l.accent, g_side = l.side, g_scale = l.scale, g_length = l.length, g_blur = l.blur, g_warnings = l.warnings;
    g_combo = omui::padComboIndex();
    if (g_combo < 0) g_combo = 0;
    g_undoCombo = omui::undoComboIndex();
    if (g_undoCombo < 0) g_undoCombo = 0;
    g_wheelButton = std::max(0, omui::wheelButtonIndex());
    g_lockButton = std::max(0, omui::lockButtonIndex());
}
void pushSettings() {
    omui::Look& l = omui::look();
    l.accent = g_accent, l.side = g_side, l.scale = g_scale, l.length = g_length, l.blur = g_blur, l.warnings = g_warnings;
    const auto& combos = omui::padCombos();
    if (g_combo >= 0 && g_combo < int(combos.size()))
        omui::keys().padHold = combos[size_t(g_combo)].hold, omui::keys().padPress = combos[size_t(g_combo)].press;
    const auto& undos = omui::undoCombos();
    if (g_undoCombo >= 0 && g_undoCombo < int(undos.size()))
        omui::keys().undoPadHold = undos[size_t(g_undoCombo)].hold, omui::keys().undoPadPress = undos[size_t(g_undoCombo)].press;
    omui::saveSettings();
}
void onKeyPicked(int vk) {
    omui::keys().key = vk;
    omui::saveSettings();
    util::toast(vk ? "The menu now opens with %s" : "No keyboard key opens the menu now%s", vk ? omui::keyName(vk).c_str() : "");
    ui::refresh();
}
void onUndoKeyPicked(int vk) {
    omui::keys().undoKey = vk;
    omui::saveSettings();
    util::toast(vk ? "Undo is now Ctrl+%s" : "No keyboard key for Undo now%s", vk ? omui::keyName(vk).c_str() : "");
    ui::refresh();
}
// 2.0.0 beta 4: the emote wheel's button and key. Never the same as another of this menu's own.
void onWheelButton() {
    const omui::PadCombo& c = omui::wheelButtons()[size_t(g_wheelButton)];
    const omui::Keys& k = omui::keys();
    if (c.hold && ((c.hold == k.padHold && c.press == k.padPress) || (c.hold == k.undoPadHold && c.press == k.undoPadPress)))
        util::notify("%s already does something else in this menu. Pick another one for the wheel.", c.name);  // it stays with the other one (omui.cpp)
    omui::keys().wheelPadHold = c.hold, omui::keys().wheelPad = c.press;
    omui::saveSettings();
}
void onLockKeyPicked(int vk) {
    if (vk && (vk == omui::keys().key || vk == omui::keys().wheelKey)) return util::notify("%s already does something else in this mod. Pick another key.", omui::keyName(vk).c_str());
    omui::keys().lockKey = vk;
    omui::saveSettings();
    util::toast(vk ? "%s locks and unlocks the controls now" : "No keyboard key locks the controls now%s", vk ? omui::keyName(vk).c_str() : "");
    ui::refresh();
}
void onWheelKeyPicked(int vk) {
    if (vk && vk == omui::keys().key) return util::notify("%s already opens this menu. Pick another key for the wheel.", omui::keyName(vk).c_str());
    omui::keys().wheelKey = vk;
    omui::saveSettings();
    util::toast(vk ? "Hold %s for your emote wheel" : "No keyboard key opens the emote wheel now%s", vk ? omui::keyName(vk).c_str() : "");
    ui::refresh();
}
void undoNow() {
    // 1.4.1: Ctrl+Z is also the undo of ZexM's own character screen: there, ours only with the menu open
    if (!session::allowed() || (session::on() && !ui::isOpen())) return;
    faces::stopHairWatch();
    library::undoLast();
}
void onResetYes(void*) {
    const bool newOne = omui::look().newMenu;  // the menu in use stays
    omui::look() = omui::Look();
    omui::look().newMenu = newOne;
    omui::keys() = omui::Keys();
    *wardrobe::previewWanted() = false;
    pullSettings();
    omui::applyTheme();
    omui::saveSettings();
    util::toast("Settings back to how they came");
    ui::refresh();
}

struct SettingsPages { int page, controls, look, about; };
SettingsPages buildSettings() {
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
        std::vector<std::string> undoNames;
        for (const auto& c : omui::undoCombos()) undoNames.emplace_back(c.name);
        m.list("Undo Pad Combo", &g_undoCombo, undoNames, "Undo, anywhere, menu open or not: hold the first button and press the "
               "second. In the menu X (Square) is Undo too.", [] { pushSettings(); })
            .noWrap();
        m.action("Undo Keyboard Key", "Undo is Ctrl and this key, anywhere, menu open or not. Select, then press the key. Esc: none.",
                 [] { omui::captureKey(onUndoKeyPicked); })
            .val([] { return omui::keys().undoKey ? "Ctrl+" + omui::keyName(omui::keys().undoKey) : std::string("None"); });
        std::vector<std::string> wheelNames;
        for (const auto& c : omui::wheelButtons()) wheelNames.emplace_back(c.name);
        m.list("Emote Wheel Pad Button", &g_wheelButton, wheelNames, "Hold it, point with the right stick and let go: that animation plays. A tap still does what "
               "it does in the game. Put animations on the wheel in Director > Animation.", [] { onWheelButton(); })
            .noWrap();
        m.action("Emote Wheel Key", "Hold it, point with the mouse and let go. Select, then press the key. Esc: none.", [] { omui::captureKey(onWheelKeyPicked); })
            .val([] { return omui::keyName(omui::keys().wheelKey); });
        if (omui::newMenu()) {  // 2.0.0 beta 4 (Nate): the bar at the bottom of the new menu
            std::vector<std::string> lockNames;
            for (const auto& c : omui::lockButtons()) lockNames.emplace_back(c.name);
            m.list("Lock Controls Pad Button", &g_lockButton, lockNames, "", [] {
                omui::keys().lockPad = omui::lockButtons()[size_t(g_lockButton)].hold;
                omui::saveSettings();
            }).noWrap();
            m.action("Lock Controls Key", "", [] { omui::captureKey(onLockKeyPicked); }).val([] { return omui::keyName(omui::keys().lockKey); });
        }
        m.info("In the Menu", "Up and Down on the d-pad move (the left stick still walks), A or Enter selects, B or Backspace goes back, "
               "Left and Right change a value, X (Square) is Undo. LB and RB jump a page. The mouse works too.");
    };
    ui::get(look).rebuild = [](ui::Menu& m) {
        pullSettings();
        // 1.3.3: Theme first (colours, see-through, corners, saved and shared as codes); the accent alone stays below it
        m.link("Theme", themes::page(), "Make the menu your own: background, text and accent colours, see-through, corners. Save "
               "it and share it as a code.").markNew("1.3.3");
        if (!omui::theme().custom)
            m.list("Accent Colour", &g_accent, omui::accentNames(), "The colour of the selection, switches and sliders.", [] { pushSettings(); });
        static const std::vector<std::string> kSides = {"Left", "Right"};
        m.list("Menu Side", &g_side, kSides, "Which side of the screen the menu opens on.", [] { pushSettings(); }).noWrap();
        {  // the same choice as the desktop app's
            static int s_language = 0;
            std::vector<std::string> names;
            for (const lang::Language& l : lang::all()) names.push_back(l.name);
            s_language = lang::current();
            m.list("Language", &s_language, names, lang::all()[size_t(lang::current())].checked ? "The language of this menu and the desktop app. Names of clothes stay in English."
                   : "The language of this menu and the desktop app. This one is new and still being checked, so some words may be wrong. Names of clothes stay in English.",
                   [] { lang::choose(s_language), ui::refresh(); }).keyNames().noSave();
        }
        m.integer("Menu Size", &g_scale, 10, 150, 10, "%d%%", "How big the menu is. 10% is as small as its letters can get.", [] { pushSettings(); });
        m.integer("Menu Length", &g_length, 10, 100, 10, "%d%%", "How long the menu gets on pages with a list. Lower it to see fewer rows at once.", [] { pushSettings(); });
        m.toggle("Blur Behind the Menu", &g_blur, "Blurs the game behind the menu (needs ViceHook 0.21 or newer and its "
                 "in-frame overlay; otherwise the panel is just darker).", [] { pushSettings(); });
        m.toggle("Show Warnings", &g_warnings, "Notifications when something couldn't be done. They're always written "
                 "to ViceHook.log too.", [] { pushSettings(); });
        m.action("Reset Settings", "The menu's colour, side, size, keys and pad combo back to how they came.",
                 [] { omui::confirm("Put every setting back to how it came?", "Reset", onResetYes, nullptr); });
    };
    ui::get(about).rebuild = [](ui::Menu& m) {
        m.info("Designed By", "", [] { return std::string("HannaMalviaFX"); }), m.items.back().icon = "star";
        m.info("Founded By", "", [] { return std::string("relevant3131"); }), m.items.back().icon = "star";
        m.info("Version", "SolaceVI.", [] { return std::string(OM_VERSION); });
        m.info("ViceHook", "The script hook this menu runs on (needed: it's what loads SolaceVI.asi).",
               [] { const uint32_t v = getHookVersion(); return util::fmt("%u.%u.%u", (v >> 16) & 255, (v >> 8) & 255, v & 255); });  // 1.3.4: was hex (001C01)
        m.info("Discord", "Shared outfits, body types and creations: discord.gg/kd5SGZCt8M");
        m.info("Credits", "Wardrobe, Body Shape, Restore Character and Weather engine by ACDevkit and contributors (MIT License). "
               "Body Shape, Face Shape and Anatomy research: the Modmee Character Editor, KLVS and Z-ROX. Snow on the Ground "
               "research: Dynamic Weather & Seasons by lagman-kgierek. "
               "ViceHook by Ethan Aldrich (MIT). Lettering: Sora and Onest (SIL Open Font License). Licences in the tool's licenses folder.");
        m.info("Files", "Outfits, body types and settings: mods\\SolaceVI. The log: ViceHook.log in the mods folder.");
    };
    ui::get(page).rebuild = [=](ui::Menu& m) {
        m.toggle("Keep My Swaps on Load", faces::keepOnLoad(), "On: the face and body you swapped, and the clothes, hair, hair "
                 "colour and makeup they had on, come back on Jason and Lucia every time the game loads, until you change them. Off: they "
                 "load as the save has them.", [] { faces::saveSettings(); });
        m.link("Controls", controls, "The pad combo and the keyboard key that open the menu, and the ones for Undo.")
            .val([] { return omui::openKeysText(); });
        m.link("Appearance", look, "Theme, accent colour, side, size, blur and warnings.");
        m.link("About", about, "Version, credits and where your files are.");
        m.toggle("Record the Game's Natives (Research)", research::on(), "For a bug report or research only. On: what the game's "
                 "own scripts do is recorded (a wardrobe save, a barber's chair, a makeup pick). Do the thing, then switch this "
                 "off: the record goes into ViceHook.log. Press Insert (or restart the game) afterwards: the recorder stays "
                 "hooked in until then and can cost a little speed.");
#if SVI_CLOTHES_SCAN
        m.link("Clothing Scan (Test Builds Only)", clothesscan::page(), "For finding the clothes this menu doesn't have yet: looks through what "
               "everyone in the game wears and writes one file to send.").val([] { return std::string(clothesscan::on() ? "On" : "Off"); });
#endif
        m.action("Use the New Menu", "The new look: everything in fewer pages, with the same saves. You can come back in its Settings.", [] { omui::useNewMenu(true); });
    };
    return {page, controls, look, about};
}

// 1.2.0: Restore <Lucia / Jason> (First Good Point), the Restore Character row Nate called a life saver, on every main
// page, for the character you play
void restoreRow(ui::Menu& m) {
    const int w = game::lead();
    if (w != 0 && w != 1) return;
    m.action(w == 1 ? "Restore Jason (First Good Point)" : "Restore Lucia (First Good Point)",
             util::fmt("%s back to the first good look ever kept for %s: body, wardrobe and outfit exactly, with their own face "
                       "and body. Works even when they're invisible.", w == 1 ? "Jason" : "Lucia", w == 1 ? "him" : "her"),
             [w] {
                 // 1.3.3 (Nate: "it fucking reset my shit for NO reason"): this row sits last on every main page, so a press
                 // that wrapped around from the top landed on it and reset everything at once. It asks first now.
                 static int s_w = 0;
                 s_w = w;
                 util::log("restore: the Restore %s row was pressed (%s): asking first", w == 1 ? "Jason" : "Lucia",
                           ui::isOpen() && ui::currentMenu() >= 0 ? ui::get(ui::currentMenu()).title.c_str() : "menu closed");
                 omui::confirm(util::fmt("Reset %s to the first good look? Your face and body swap, outfit and body shape "
                                         "changes since then are undone.", w == 1 ? "Jason" : "Lucia"),
                               "Reset", [](void* p) {
                                   const int lead = *static_cast<int*>(p);
                                   util::log("restore: confirmed: %s back to the first good point", lead == 1 ? "Jason" : "Lucia");
                                   failsafe::restore(lead, true);
                               }, &s_w);
             })
        .val([w] { return failsafe::goldenWhen(w); });
}
// The same row at the end of a page made elsewhere (the engine's, the library's)
void withRestoreRow(int page) {
    if (page < 0) return;
    auto own = ui::get(page).rebuild;
    ui::get(page).rebuild = [own](ui::Menu& m) {
        if (own) own(m);
        const bool moreLast = !m.items.empty() && m.items.back().label == "More Options";  // the Wardrobe's stays last
        const size_t before = m.items.size();
        if (std::any_of(m.items.begin(), m.items.end(), [](const ui::Item& it) { return !it.section.empty(); })) m.section("Undo and fix");
        faces::undoRow(m);
        restoreRow(m);
        if (moreLast) std::rotate(m.items.begin() + long(before) - 1, m.items.begin() + long(before), m.items.end());
    };
}

void buildMenus() {
    const int home = ui::create("Home", "home");
    library::buildPages();
    const int wardrobeM = wardrobe::buildMenu();  // also makes Body Shape and Restore Character
    std::function<void(ui::Menu&)> wardrobeRows;  // 2.0.0: its own rows, for the new menu
    {  // 1.1.0: the Wardrobe is clothes only, kept simple: what you use most, in this order, and the rest under More
       // Options. Copy Someone's Outfit sits in it too.
        static const std::vector<std::string> kMain = {"Clothing", "Hair & Body", "Copy Someone's Outfit", "Ready-Made Outfits", "Wearing Now",
                                                       "Take Off Everything", "Put Clothes Back", "Character Looks", "Restore Story Outfit"};
        auto own = ui::get(wardrobeM).rebuild;
        wardrobeRows = own;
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
            m.link("Ready-Made Outfits", faces::readyPage(), "Every outfit of everyone in the game: uniforms, costumes, workwear, "
                   "the story characters' clothes. Pick a person, then one of their outfits. Your face, body and hair stay.");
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
    // 1.2.0: everything about the person in one place, Face & Body: whose face and body, the whole person near you,
    // the sliders, Undo and the way back. Body Shape is only the sliders now.
    const int faceBody = ui::create("Face & Body", "face_body");
    ui::get(faceBody).remember = false;
    ui::get(faceBody).rebuild = [shapeM](ui::Menu& m) {
        m.link("Face Swap", faces::facePage(), "Someone else's face on Jason or Lucia: anyone in the game, or the person near you. "
               "Body, hair and clothes stay.")
            .val([] { const std::string v = faces::faceSummary(); return v.empty() ? std::string("Your own") : v; })
            .testing();  // 1.3.4 (Nate: "the face stuff is just a testing phase its not promised to work")
        m.link("Body Swap", faces::bodyPage(), "Someone else's body on Jason or Lucia: anyone in the game, or the person near you. "
               "Face, hair and clothes stay.")
            .val([] { const std::string v = faces::bodySummary(); return v.empty() ? std::string("Your own") : v; });
        faces::cloneRow(m);  // 1.3.8 (Nate: "fully swap ... right next to the face and body swap")
        // 1.3.2 (Jamie Cross: body hair in body customization; Nate: it was "just chillin at the bottom" of Body Shape)
        // 1.3.8 (Nate: "hairstyle from someone can be removed its broken and it sucks"): the row is gone; a hairstyle
        // taken that way in a save or a code still loads (its pieces are kept like any other)
        wardrobe::bodyRows(m);  // 1.3.9: Body Hair, Skin Details: what the game's people wear, sorted into groups
        m.link("Body Hair From Someone", faces::bodyHairPeoplePage(), "Anyone's body hair on you (Kenton, Nate Bozer, Vinny "
               "Capsik...): pick a person. Undo takes it off again.").markNew("1.3.2");
        if (shapeM >= 0)
            m.link("Body Shape", shapeM, "Every slider: fat and muscle per body part, chest, hips, size, face shape, clothes fit and "
                   "bounce. Saved with SP Characters.")
                .exp();
        // 1.3.3 (NYZADAYZ: face sliders like an RPG creator; the sliders were three pages down in Body Shape)
        // 1.3.3 (Nate: "hows the limb sizing coming?? i want everything to be customizable down the the small details")
        m.link("Body Part Sizes", director::sizesPage(), "Longer or shorter, thicker or slimmer: head, neck, chest, belly, shoulders, "
               "arms, hands, legs and feet. Also in the Director, for anyone in your scene.", [] { director::pickMe(); }).markNew("1.3.3");
        if (bodyshape::faceMenu() >= 0)
            m.link("Face Shape", bodyshape::faceMenu(), "Sliders for the head, jaw and chin, cheeks, eyes (size, spacing, height, depth, "
                   "iris, pupil), ears and neck. Saved with SP Characters and codes.").markNew("1.3.3").testing();
        m.link("Makeup", wardrobe::makeupPage(), "Makeup From Someone, then brows, facial hair and their colours.");
        faces::undoRow(m);
        faces::resetRow(m);
        restoreRow(m);
    };
    const int failsafeM = failsafe::buildMenu();  // made once (the wardrobe made it): its id
    {  // 1.2.0: Restore Character starts with the one press that always gets you back: Reset to Original Lucia / Jason
        auto own = ui::get(failsafeM).rebuild;
        ui::get(failsafeM).rebuild = [own](ui::Menu& m) {
            if (own) own(m);
            faces::fixRow(m);  // 1.3.4: first, the press that changes nothing but the drawing
            faces::resetRow(m);
            std::rotate(m.items.begin(), m.items.end() - 2, m.items.end());
        };
    }
    const SettingsPages settings = buildSettings();
    const int settingsM = settings.page;
    ui::get(home).rebuild = [=](ui::Menu& m) {
        if (session::arriving()) {
            m.info("Waiting for ZexM to Load You", "The menu does nothing until ZexM is done. Once you're in, walk around for about 15 seconds and it's ready.");
            return;
        }
        if (!session::allowed()) {  // 1.4.1: ZexM, and not a server of your own
            m.info(session::late() ? "Off Until You Restart the Game" : "Off on This Server",
                   session::late() ? "ZexM started after the menu did. Start the game again to use the menu on a server of your own."
                                   : "In ZexM the menu only works on a server you host yourself, on this PC. Story mode works as always.");
            return;
        }
        if (session::on())
            m.info("ZexM: Your Own Server", "Pick a look again each time you join. Never press Save in ZexM's character screen (/perso) with one on: ZexM may not be able to "
                   "load it. Use Back to My ZexM Character first.");
        // 1.3.6 (HannaMalviaFX: "body + outfit should be advertized as your ped, not the outfit. then outfits being the main
        // thing you change once the ped is done"): the whole character first, then what changes on it. Same files.
        m.link("SP Characters", library::bothPage(), "Everyone you've saved: face, body, hair and clothes together. Save the character "
               "you've made here first. Bodies, in there, saves only the face and body.")
            .val([] { return util::fmt("%d", library::countBoth()); });
        m.link("SP Outfits", library::outfitsPage(), "What the Wardrobe has on you: clothes, hair, makeup, tattoos. They go on whichever character you have now, so you "
               "can change outfits once your character is done.")
            .val([] { return util::fmt("%d", library::count(true)); });
        if (session::on()) {  // 1.4.1: ZexM's, with lists of their own (2.0.0 beta 34: only there)
            m.link("MP Characters", library::mpBothPage(), "Become anyone in the game, save who you are, or be someone you saved: face, body, hair and clothes.")
                .val([] { return util::fmt("%d", library::countMp(false)); });
            m.link("MP Outfits", library::mpOutfitsPage(), "Outfits saved for ZexM. They go on whoever you are there.")
                .val([] { return util::fmt("%d", library::countMp(true)); });
        }
        m.link("Wardrobe", wardrobeM, "Clothes, hairstyles, tattoos and accessories, owned or not. Copy what someone near "
               "you is wearing, take everything off, or put the story outfit back.");
        m.link("Face & Body", faceBody, "Someone else's face or body, the whole person near you, every Body Shape slider, Undo, "
               "and back to your own.")
            .val([] { const std::string p = faces::personNow(); return p; });
        m.link("Restore Character", failsafeM, "When something went wrong: Fix Missing Body Parts (everything kept), Reset to the "
               "original Jason or Lucia, or back to the restore point taken this session.");
        m.link("Director", director::page(), "Set a scene: add anyone in the game, dress, place, pose and size them, play "
               "animations, set the weather, and save the scene to share as a code (Jason and someone drinking at the bar).").markNew("1.3.2");
        // 1.3.3 (Nate: "weather should also be a tab outside of director tab"): the same page, on Home too
        m.link("Weather", director::weatherPage(), "Every weather the game has, kept as long as you like: sun, clouds, fog, rain, "
               "storms, falling snow and lightning.").markNew("1.3.3");
        faces::undoRow(m);  // 1.2.0: Undo everywhere
        restoreRow(m);
        m.link("Settings", settingsM, "Open key and pad combo, the menu's theme, colour, side and size.");
    };
    for (int page : {library::bothPage(), library::bodiesPage(), library::outfitsPage(), wardrobeM, shapeM}) withRestoreRow(page);
    omui::setHomes(home, newmenu::build({home, wardrobeM, faceBody, failsafeM, settingsM, settings.controls, settings.look, settings.about, wardrobeRows}));
    omui::setOnAction(faces::stopHairWatch);  // 1.2.0: a hair picked in the Wardrobe isn't put back by the hair watch
    omui::setUndo(undoNow);                                 // 1.2.0: Undo's key and combo, anywhere
    // 1.2.0: no automatic repair over a swapped body (it was read as "no body" and the restore point went on over it); a
    // face swap keeps their own body, so the repair still looks after them then, as in 1.1.x
    {  // 1.3.1: Makeup From Someone first on Face & Body > Makeup (the game won't give its catalog makeup to Lucia or Jason)
        const int mk = wardrobe::makeupPage();
        auto own = ui::get(mk).rebuild;
        ui::get(mk).rebuild = [own](ui::Menu& m) {
            m.link("Makeup From Someone", faces::makeupPeoplePage(), "Anyone's makeup on you: lipstick, eyeshadow, eyeliner, blush. "
                   "Pick a person. Your face, hair and clothes stay.", [] { faces::makeupForMe(); });
            if (own) own(m);
        };
    }
    walkstyle::setPedOn([](int w) { return library::lookSlot(w) == 1; });
    bodyshape::setWornSize(faces::wornSize);
    failsafe::setHold([] { return faces::bodySwappedNow(); });
    wardrobe::setShownName([] { return faces::personNow(); });  // 1.3.9
    wardrobe::setPreviewSaved(omui::saveSettings);
    wardrobe::setLiveWhen([] { return faces::swappedNow(); });  // 1.2.0: Wardrobe picks over a swap, with no build
    wearlook::setGuardHold([] { return faces::swappedNow(); });  // 1.2.0: the way-back guard doesn't fight a swap
    failsafe::setOnRestore(faces::forgetSwaps);             // 1.2.0: a restore forgets the swap (it isn't put back over it)
}

// One frame of everything, each part timed for the log (cost.cpp).
void tickAll(double now, float dt) {
    auto part = [](const char* what, auto&& run) { cost::Part p(what); run(); };
    static bool s_may = true;  // 1.4.1 (session.cpp): off in a ZexM game that isn't on a server of your own
    bool may = true;
    part("other", [&] { may = session::tick(now); });
    if (may != s_may) {
        s_may = may;
        omui::toHome();
        if (!may) bodyshape::standAside();
    }
    part("pad", [] { pads::tick(); });                        // the pad readers; keeping the menu's buttons from the game
    part("menu", [&] { omui::tick(now, dt); });               // input, the menu, notifications
    if (!may) return;
    part("library", [&] { library::tick(now); });
    if (!session::on())  // (on a ZexM server that would be the server, dressing them as it should)
        part("swaps", [&] { outside::tick(now, faces::swappedNow() || wearlook::lookOn(game::me()), jobs::busy()); });  // another mod at work on the lead
    part("swaps", [&] { faces::tick(now); });                 // a face or skin you picked put back when the game builds the character again
    static bool saidNoLimits = false;  // 1.2.0, once a session, the first time the menu opens
    if (!saidNoLimits && ui::isOpen()) {
        saidNoLimits = true;
        util::toast("There are no limits: try anything you want. If something breaks, press Undo (%s) and report it in the Discord.",
                    omui::undoKeysText().c_str());
    }
    part("models", [] { models::validateSome(40); });
    part("other", [&] {
        game::learnRotationUnits();
        vspawn::tickLate(now);  // 1.3.9: a hidden ped the game was too late with is removed when it comes, not left in the world
    });
    part("wardrobe", [&] { wardrobe::tick(now); });
    part("looks", [&] { wearlook::tick(now); });              // a look you wore put back when the game dresses Jason or Lucia again
    if (!session::on()) part("failsafe", [&] { failsafe::tick(now); });  // each lead's restore point, once a session
    part("other", [&] { game::transformTick(now); });
    part("body shape", [&] { bodyshape::tick(now); });        // holds the body shape you set (nothing when nothing is set)
    part("other", [&] { research::tick(now); });              // Settings > Record the Game's Natives (1.3.2)
#if SVI_CLOTHES_SCAN
    part("other", [&] { clothesscan::tick(now); });           // Settings > Clothing Scan: test builds only
#endif
    static bool weatherHooked = false;
    if (!weatherHooked) weatherHooked = true, util::onPluginUnload([] { weather::shutdown(); });  // the game's own snow look back
    part("director", [&] { director::tick(now); });           // the Director's live posing and moving (1.3.2)
    part("friend", [&] { pal::tick(now); });                  // 2.0.0 beta 29: the saved ped who comes along
    part("face sliders", [&] { facemesh::tick(now); });       // 1.3.3: the nose, lips and brows sliders on the played character's own head model
    part("other", [&] { walkstyle::tick(now); });             // 2.0.0 beta 10: Characters > Walking Styles
    part("weather", [&] { weather::tick(now); });             // 1.3.3: Director > Weather kept
    part("hair colour", [&] { hairfollow::tick(now); });      // 2.0.0 beta 10: a colour of the list on hair that doesn't take it by itself
    part("hair colour", [&] { haircolour::tick(now); });      // 1.3.2: a saved look's own colour kept on the hair
}

void uiMain() {
    if (g_started) return;  // a host that starts the script twice gets one menu
    g_started = true;
    carry::waitForOldMenu();  // 2.0.0 beta 36: never beside the menu under its old file name
    instance::waitForTurn();  // 1.3.9: a second copy in the same game waits here, doing nothing
    if (!g_booted) g_booted = true, weather::bootWatch();
    srand(GetTickCount());
    carry::everything();  // 2.0.0 beta 36: saves and settings from the folder under the old name
    session::start();  // 1.4.1: before anything reads what the menu remembers of a character
    skin::init();  // 2.0.0: the new menu's lettering, banner and sounds
    omui::loadSettings();
    lang::init();
    models::load();
    library::init();
    faces::init();
    buildMenus();
    instance::heartbeat(util::now());
    WAIT(3000);  // every plugin is loaded by now
    util::log("v%s ready (game %u, ViceHook %06X%s): %s opens the menu", OM_VERSION, getGameVersion(), getHookVersion(),
              std::string(OM_BUILD).empty() ? "" : ", build " OM_BUILD, omui::openKeysText().c_str());  // 1.3.9: which test build it is
    util::log("%s", vspawn::imageText().c_str());  // 1.4.1: a runner's own copy of the game is told by this line
    util::toast("SolaceVI %s: %s opens the menu", OM_VERSION, omui::openKeysText().c_str());
#ifdef _WIN32
    {  // 1.1.1: where the game loaded this menu from, so install.bat and update.bat replace this very file next time
        wchar_t me[MAX_PATH] = {}, base[MAX_PATH] = {};
        const DWORD n = GetModuleFileNameW(g_module, me, MAX_PATH), b = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
        if (n && n < MAX_PATH && b && b < MAX_PATH) {
            const std::wstring dir = std::wstring(base) + L"\\SolaceVI";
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
                    util::notify("SolaceVI is in the right mods folder now. An installer bug had put it somewhere the game "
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
        if (!instance::heartbeat(now)) {  // 1.3.9: another copy took over while this one stood still: hands off
            util::log("another copy of SolaceVI runs now: this one stops");
            pads::shutdown();
            bodyshape::shutdown(false);
            pal::shutdown();
            weather::shutdown();
            stall::shutdown();
            for (;;) WAIT(1000);
        }
        const float dt = float(std::min(0.1, std::max(0.0, now - last)));
        last = now;
        stall::frame();  // 2.0.0 beta 25
        tickAll(now, dt);
        wine::frame(now, omui::drewThisFrame());  // under Gamescope: the overlay's last picture cleared
        cost::frame(now, ui::isOpen());           // 1.3.9: what all this takes, in the log now and then
        WAIT(0);
    }
}
void onKey(DWORD key, WORD repeats, BYTE scan, BOOL ext, BOOL alt, BOOL wasDown, BOOL isUp) {
    if (instance::owner()) ui::onKeyboard(key, repeats, scan, ext, alt, wasDown, isUp);
}
}  // namespace

#ifdef SVI_TEST
void sviTestBuildMenus() { buildMenus(); }  // tests/menu: the real menu tree, without the script loop
#endif

#if defined(_WIN32) && defined(_MSC_VER)
// 1.3.3: tests/hookchain (CI on Windows) runs the pose hook's chaining with another mod's hook for real
extern "C" __declspec(dllexport) int SVI_HookChainSelfTest(char* out, int len) {
    std::string why;
    const int r = bodyshape::hookChainSelfTest(&why);
    if (out && len > 0) snprintf(out, size_t(len), "%s", why.c_str());
    return r;
}
#endif
#if defined(_WIN32) && defined(_MSC_VER)
extern "C" __declspec(dllexport) int SVI_SnowSelfTest(char* out, int len) {  // our own way in front of the game's snow function (gatehook.h), run
    auto* const mem = static_cast<uint8_t*>(VirtualAlloc(nullptr, gatehook::kSnowTest, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE));
    std::string why = mem ? "" : "no memory";
    const bool fine = mem && gatehook::snowTest(mem, &why);
    if (mem) VirtualFree(mem, 0, MEM_RELEASE);
    if (out && len > 0) snprintf(out, size_t(len), "%s", fine ? "in front of the function that packs the snow's distances" : why.c_str());
    return fine ? 0 : 1;
}
// 1.3.9: tests/hookchain loads the built plugin twice in one process: 1, this copy runs; 0, it waits for the other
extern "C" __declspec(dllexport) int SVI_CopyRuns() { return instance::claim() ? 1 : 0; }
#endif
BOOL APIENTRY DllMain(HMODULE module, DWORD reason, LPVOID reserved) {
    switch (reason) {
    case DLL_PROCESS_ATTACH:
        g_module = module;
        DisableThreadLibraryCalls(module);
        if (instance::claim()) g_booted = true, weather::bootWatch();  // 1.3.3: the snow's distances set before the game makes its buffers
        scriptRegister(module, uiMain);
        scriptRegister(module, jobs::workerMain);
        keyboardHandlerRegister(onKey);
        break;
    case DLL_PROCESS_DETACH:
        stall::shutdown();
        pads::shutdown();                           // the game gets every pad button back (no natives)
        bodyshape::shutdown(reserved != nullptr);   // the pose callbacks off, once no game thread is inside them
        keyboardHandlerUnregister(onKey);
        scriptUnregister(module);
        instance::release();                        // a copy that waits takes over
        break;
    }
    return TRUE;
}
#ifdef SVI_TEST
extern "C" int sviTestDllMain(void* module, int reason) { return DllMain(HMODULE(module), DWORD(reason), nullptr); }  // tests/menu/two_copies.cpp
#endif
