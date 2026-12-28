// Outfit & Body Manager 2.0.0 beta 2 - the new menu's pages (Hanna: "keep everything in a neat fashion and everywhere that makes
// sense and not too many sub menus", "dummy proof").
//
// CHANGE NAMES, ORDER AND GROUPS HERE: kHome is Home, kPages is every other page. A row is found by the name it has in the old
// menu (first column); then its name here, its help line and its icon (nullptr: as it was). "@more" stands for every row the page
// has that isn't named: nothing gets lost when a row is added somewhere, it shows up there. The rows themselves are the old
// menu's own, so what they do and save is the same code. The old menu stays (Settings > Use the Old Menu; groups.cpp).
#include "newmenu.h"

#include "obm_engine.h"
#include "director.h"
#include "faces.h"
#include "library.h"
#include "omui.h"
#include "studio.h"
#include "themes.h"

#include <algorithm>
#include <cstring>
#include <map>
#include <string>
#include <vector>

namespace newmenu {
namespace {
// ---- Names ---------------------------------------------------------------------------------------------------------------
constexpr const char* kName = "SolaceVI";
constexpr const char* kUnder = "Outfit & Body Manager";
constexpr const char* kCredit = "Designed by malviafx";
constexpr const char* kMyLooks = "My Looks";  // the saved outfits and characters together ("Personas" was the other idea)
constexpr const char* kOutfits = "Outfits";
constexpr const char* kCharacters = "Characters";

// ---- Home ------------------------------------------------------------------------------------------------------------------
enum Where { LOOKS, SWAP, CLOTHES, HAIR, BODY, DIRECTOR, WEATHER, UNDO, SETTINGS };
struct Tile { const char* group; const char* name; Where to; const char* icon; int width; float tall; const char* help; };
const Tile kHome[] = {  // width: in twelfths of the menu
    {"Saved", kMyLooks, LOOKS, "hanger", 12, 96, "Your saved outfits and characters."},
    {"Your look", "Swap", SWAP, "swap", 3, 0, "Take someone else's face, body, outfit, or all of them."},
    {"", "Clothes", CLOTHES, "shirt", 3, 0, "Every piece of clothing in the game, for free."},
    {"", "Hair & Makeup", HAIR, "hair", 3, 0, "Hairstyles, hair color, beard, brows, makeup and nails."},
    {"", "Body & Face", BODY, "body", 3, 0, "Sliders for your body and face, tattoos, body hair and skin."},
    {"World", "Director", DIRECTOR, "clap", 3, 0, "Add people, pose them and play animations. Save the scene."},
    {"", "Weather", WEATHER, "sun", 3, 0, "Sun, rain, storms or snow, for as long as you like."},
    {"Help", "Undo & Fix", UNDO, "undo", 3, 0, "Go back a step, or fix a character that looks wrong."},
    {"", "Settings", SETTINGS, "gear", 3, 0, "Buttons, colors, size and sounds of this menu."},
};

// ---- Every other page --------------------------------------------------------------------------------------------------------
struct Row { const char* was; const char* name = nullptr; const char* help = nullptr; const char* icon = nullptr; };
struct Group { const char* title; std::vector<Row> rows; };
struct Page { std::vector<Group> groups; std::vector<const char*> off; };  // off: not here, because it has its own place

const std::map<std::string, Page>& pages() {
    static const std::map<std::string, Page> v = {
        // ---- My Looks: the two pages behind LB and RB
        // (a group whose title starts with "-" has only a line over it)
        {"my_outfits", {{{"-save", {{"Save My Outfit", nullptr, "Saves everything you have on. It gets a name by itself."},
                                                     {"Save As...", "Save With a Name...", "The same, but you type the name."},
                                                     {"Saving Options"}}},
                         {"-yours", {{"@more"}}}},
                        {"Save My Outfit to the Game's Wardrobe", "Clothes Only", "Save Hair", "Convert All to MP"}}},
        {"my_both", {{{"-back", {{"Back to*", nullptr, nullptr, "undo"}}},  // beta 10 (Nate: off Home, "into characters"): only there while you're a ped of your own
                      {"-save", {{"Save My Character", nullptr, "Saves all of you: face, body, hair and clothes."},
                                                 {"Save As...", "Save With a Name...", "The same, but you type the name."}}},
                      {"-yours", {{"@more"}}},
                      {"-bodies", {{"Bodies", nullptr, "Save or put on just a face and body. Your clothes stay on."}, {"Walking Styles"}}}}, {"Convert All to MP"}}},
        // the same two for ZexM, the multiplayer: from Saving Options, and in ZexM behind the My Looks tile
        {"mp_outfits", {{{"-save", {{"They Go On in ZexM"}, {"Save My Outfit", nullptr, "Saves everything you have on. It gets a name by itself."},
                                    {"Save As...", "Save With a Name...", "The same, but you type the name."}}},
                         {"-yours", {{"@more"}}},
                         {"What an outfit keeps", {{"Clothes Only", nullptr, "Off: hair, makeup and tattoos are saved with the outfit too. On: only the clothes."}, {"Save Hair", nullptr, "On: your hair is saved with the clothes."}}},
                         {"Story mode", {{"Convert All to SP", "Copy All to Story Mode", "A copy of each one in your story mode lists. These stay."}, {"Story Mode Outfits"}}}}, {}}},
        {"mp_both", {{{"-save", {{"They Go On in ZexM"}, {"Save My Character", nullptr, "Saves all of you: face, body, hair and clothes."},
                                 {"Save As...", "Save With a Name...", "The same, but you type the name."}}},
                      {"-yours", {{"@more"}}},
                      {"Story mode", {{"Convert All to SP", "Copy All to Story Mode", "A copy of each one in your story mode lists. These stay."}, {"Story Mode Characters"}}}}, {}}},
        {"my_bodies", {{{"Save only your body", {{"Save My Body", nullptr, "Saves your face, body, hair and makeup. Your clothes aren't in it."},
                                                  {"Save As...", "Save With a Name...", "The same, but you type the name."}}},
                        {"Your bodies", {{"@more"}}}}, {}}},
        {"saving_new", {{{"What an outfit keeps", {{"Clothes Only", nullptr, "Off: hair, makeup and tattoos are saved with the outfit too. On: only the clothes."},
                                                    {"Save Hair", nullptr, "On: your hair is saved with the clothes."}}},
                         {"Save it in the game's own wardrobe", {{"Save as a New Outfit", nullptr, "Adds what you have on to the game's wardrobe, at every safehouse.", "hanger"},
                                                                  {"Replace the Saved Outfit I'm Wearing", "Replace the One I'm Wearing", "Saves over the game's saved outfit you have on. Its name stays.", "save"},
                                                                  {"Wardrobe Slots", nullptr, "Which of the game's ten outfit slots are full."},
                                                                  {"Good to Know"}}},
                         {"ZexM multiplayer", {{"Copy All Outfits to ZexM"}, {"Copy All Characters to ZexM"}, {"Looks for ZexM"}}}}, {}}},
        // ---- Your look
        {"clothes_new", {{{"-start", {{"Wardrobe"},  // only there when it can't be read, and says why
                                          {"Search All Clothing", nullptr, "Type a name, a color or a kind of clothing."},
                                          {"Wearing Now", nullptr, "Everything you have on. Select a piece to take it off."},
                                          {"Solace Clothing Studio", nullptr, "The game's own wardrobe screen in a photo studio. Every piece of clothing in the game, for free.", "studio"},
                                          {"Someone Else's Outfit"}}},
                          {"Undress", {{"Take Off Everything", nullptr, "Takes off all your clothes, underwear too."},
                                       {"Put Clothes Back", nullptr, "Puts back what you had on before."}}},
                          {"Tops", {{"T-Shirts*"}, {"Shirts*"}, {"Sweatshirts*"}, {"Hoodies"}, {"Jackets*"}, {"Gilets"}}},
                          {"Dresses and one-pieces", {{"Dresses*"}, {"Bodysuits*"}, {"Swimsuits*"}, {"Coveralls*"}, {"Unitards*"}}},
                          {"Pants, shorts and skirts", {{"Pants"}, {"Shorts*"}, {"Skirts*"}, {"Leggings*"}, {"Base Layer Leggings"}}},
                          {"Underwear and swimwear", {{"Bras*"}, {"Base Layer Tops"}, {"Bikini Bottoms*"}, {"Swim Briefs"}}},
                          {"Shoes and socks", {{"Footwear"}, {"Socks"}}},
                          {"Head", {{"Headwear"}, {"Helmets"}, {"Masks*"}, {"Eyewear"}, {"Headphones*"}}},
                          {"Jewelry and watches", {{"Chains*"}, {"Necklaces*"}, {"Earrings*"}, {"Piercings*"}, {"Watches*"}, {"Bracelets"}, {"Rings"}, {"Grillz"}}},
                          {"Gloves, bags and armor", {{"Gloves"}, {"Bags"}, {"Body Armor"}}},
                          {"Everything else", {{"Outfits"}, {"Other"}, {"@more"},
                                               {"Extra Pieces", nullptr, "Uniforms, costumes and other pieces from people in the game. Some may not fit."},
                                               {"Clothing Options"}}}}, {}}},
        {"clothes_options", {{{"What the lists show", {{"Both Genders", "Men's and Women's", "Shows both, whoever you play. Some may not fit.", "group"},
                                                        {"Wardrobe Items Only", "Only What I Own", "Lists only what your character owns in the game.", "hanger"},
                                                        {"Character", nullptr, nullptr, "person"}}},
                              {"Bare skin", {{"Stay Undressed", nullptr, "Clothes the game puts back come off again."}}},
                              {"From the story", {{"Character Looks", "Story Looks", "Every look your character has in the story."},
                                                  {"Restore Story Outfit", nullptr, "Puts back the mission outfit you had on before you changed."}}}},
                             // these have their own places
                             {"Clothing", "Hair & Body", "Wearing Now", "Take Off Everything", "Put Clothes Back", "Body Layers"}}},
        {"hair_new", {{{"Hair", {{"Wardrobe"}, {"Solace Hair Salon", nullptr, "Sit in a salon chair and pick hair, makeup and nails in the game's own store menu.", "studio"}, {"Hairstyles"}, {"Hair Color"},  // (a ped's list of them: beta 10, it was at the bottom)
                                 {"Hair Color Picker", "Hair Color", "Every hair color in the game, one after the other."},
                                 {"More Hair Colors"}, {"Any Hair Colour", "Your Own Hair Color", nullptr}, {"Hair Red"}, {"Hair Green"}, {"Hair Blue"}}},
                       {"Beard and brows", {{"Facial Hair"}, {"Facial Hair Color"}, {"Facial Hair & Brow Color Picker", "Beard & Brow Color"},
                                            {"Any Facial Hair & Brow Colour", "Your Own Beard & Brow Color"}, {"Facial Hair Red", "Beard Red"}, {"Facial Hair Green", "Beard Green"}, {"Facial Hair Blue", "Beard Blue"},
                                            {"Eyebrows"}, {"Brow Gel"}}},
                       {"Makeup and nails", {{"Makeup"}, {"Someone Else's Makeup"}, {"Lashes"}, {"Nails"}, {"Remove My Makeup", nullptr, "Takes all your makeup off."}, {"@more"}}}},
                      {"Tattoos", "Earrings*", "Piercings*", "Grillz", "Chest Hair", "Body Hair", "Skin Details", "Makeup From Someone"}}},
        {"body_shape", {{{"Body", {{"Not Available"}, {"Body Fat", nullptr, "Fat on every part at once."}, {"Body Muscle", nullptr, "Muscle on every part at once."},
                                   {"Body Size", nullptr, "How big your whole body is."},
                                   {"Stand Straight When Taller", "Stand Straight", "Straight knees when your body is bigger or smaller than usual."}}},
                         {"One part at a time", {{"Chest"}, {"Belly & Waist"}, {"Hips & Butt"}, {"Legs"}, {"Arms & Shoulders"}, {"Back & Neck"}, {"Anatomy"},
                                                 {"Body Part Sizes", "Longer or Shorter Parts", "Make arms, legs, head or hands longer, shorter, thicker or slimmer."}}},
                         {"Face", {{"Face Shape", nullptr, "Head, jaw, cheeks, eyes, nose, lips and ears."}}},
                         {"Skin", {{"Solace Tattoo Parlor", nullptr, "Sit in a tattoo chair and pick tattoos in the game's own store menu.", "studio"}, {"Tattoos"}, {"Skin Details"}, {"Body Hair"}, {"Chest Hair"}, {"Someone Else's Body Hair"},
                                   {"Body Layers", nullptr, "Take off single layers of skin, brows, lashes or body hair.", "layers"}}},
                         {"Clothes and movement", {{"Clothes Fit", nullptr, "Looser or tighter clothes, wider shoulders, longer arms."}, {"Bounce", nullptr, "How much your body bounces when you move."}}},
                         {"Start over", {{"Random Body", nullptr, "A surprise body. Again for another one."}, {"Reset Body", nullptr, "Every body slider back to your own."},
                                         {"Reset Everything", nullptr, "Body, face, clothes fit and bounce back to your own."}, {"@more"}, {"Character"}}}}, {}}},
        // ---- World
        {"director", {{{"Who's in the scene", {{"Add a Person", nullptr, "Anyone in the game. They show up in front of you."}, {"Who", "Working On", "Who the rows below change.", "person"}, {"Scene", "People in It", "They stay until you remove them or leave the area."}}},
                       {"What they do", {{"Animation", nullptr, "Sit, lean, drink, smoke, dance, work and many more."}, {"Pose", nullptr, "Turn their head, back, arms, hands and legs."},
                                         {"Place Them", nullptr, "Walk them into place, turn them, or hold them still."}}},
                       {"How they look", {{"Dress Them", nullptr, "Any clothes, or one of your saved outfits."}, {"Body Part Sizes", "Longer or Shorter Parts", "Make their arms, legs, head or hands longer, shorter, thicker or slimmer."}}},
                       {"The scene", {{"My Scenes", nullptr, "Save this scene, or load one."}, {"@more"}}},
                       {"Clear it", {{"Remove This Person"}, {"Remove Everyone"}}}}, {"Weather"}}},
        {"weather_new", {{{"Sky", {{"Weather", nullptr, "Changes the weather right away, and it stays."}, {"Keep This Weather", nullptr, "The game can't change it back by itself."}}},
                          {"Rain and wind", {{"Rain"}, {"Wind"}, {"Lightning Strike"}}},
                          {"Snow", {{"Snow Day", nullptr, "Heavy snow everywhere, right away."}, {"White Christmas"}, {"Snow"}, {"Snow on the Ground"}, {"Snow Settings"}}},
                          {"More kinds of weather", {{"Classic"}, {"Winter"}, {"Spring"}, {"Summer"}, {"Autumn"}, {"Mission Weather"}, {"@more"}}},
                          {"Back to normal", {{"Back to Normal Weather", nullptr, "The game picks the weather again."}, {"Current Weather"}}}}, {"More Weather Types"}}},
        // ---- Help
        {"restore_failsafe", {{{"Something looks wrong?", {{"Undo Last Change", nullptr, "Goes back one step, up to 30 times."},
                                                           {"Fix Missing Body Parts", nullptr, "For missing arms or legs, or hair in the wrong color. You keep everything."},
                                                           {"Reset to My Own", nullptr, "Your own face, body, skin and hair again. Your clothes stay."}}},
                               {"Back to how you started today", {{"Restore Lucia"}, {"Restore Jason"}, {"Restore Both Characters"}, {"Save Current As Restore Point", "Make This My Way Back", "Restore brings you back to how you look right now."}}},
                               {"Back to the first good look", {{"Restore Lucia (First Good Point)", "Lucia's First Good Look", nullptr, "undo"}, {"Restore Jason (First Good Point)", "Jason's First Good Look", nullptr, "undo"}}},
                               {"By itself", {{"Repair Automatically"}, {"Hold Saves While a Model", "Wait With Autosaves", nullptr}}},
                               {"Good to know", {{"@more"}}}}, {}}},
        {"settings_new", {{{"Buttons", {{"Pad Combo", "Open (Controller)", "Hold the first button, then press the second. R3 is the right stick, pushed in."},
                                        {"Keyboard Key", "Open (Keyboard)", "Select this, then press the key you want."},
                                        {"Undo Pad Combo", "Undo (Controller)", "Works with the menu closed too. In the menu it's X."},
                                        {"Undo Keyboard Key", "Undo (Keyboard)", "Ctrl and this key. Select this, then press the key you want."},
                                        {"Emote Wheel Pad Button", "Emote Wheel (Controller)", "Hold it, point with the right stick, let go. Add emotes in Director > Animation.", "star"},
                                        {"Emote Wheel Key", "Emote Wheel (Keyboard)", "Hold it, point with the mouse, let go. Select this, then press the key you want.", "star"},
                                        {"Third Pick in the Character Switch", "Third Switch Slot", "Hold D-pad Right to switch, and the last person you became is there too, on LB. RB brings you back.", "group"},
                                        {"Hide Mission Icons as a Ped", "Hide Missions as a Ped", "While you're somebody else, the story's missions aren't on the map. They're back when you're Jason or Lucia.", "person"},
                                        {"Lock Controls Pad Button", "Lock Controls (Controller)", "Press it on its own, in this menu: the game only gets walking and looking.", "lock"},
                                        {"Lock Controls Key", "Lock Controls (Keyboard)", "The same on the keyboard. Select this, then press the key you want.", "lock"},
                                        {"In the Menu", "All the Buttons", "Up and Down move, A selects, B goes back and X is undo. LB and RB flip between two pages. The mouse works too."}}},
                           {"How it looks", {{"Color"}, {"See-Through"}, {"Menu Side", nullptr, "Which side of the screen the menu is on."}, {"Menu Size", nullptr, "How big the menu is."},
                                             {"Blur the Game"}, {"Use My Theme"}, {"Themes"}}},
                           {"Sounds and messages", {{"Menu Sounds"}, {"Show Warnings", nullptr, "Tells you when something didn't work."}}},
                           {"When the game loads", {{"Keep My Swaps on Load", "Keep My Look", "Your swapped face and body, and the clothes with them, come back when the game loads."}}},
                           {"Help and more", {{"About"}, {"For Bug Reports"}, {"Use the Old Menu"}, {"Reset Settings", nullptr, "Every setting back to how it came."}, {"@more"}}}},
                          {"Theme", "Accent Colour", "Blur Behind the Menu", "Controls", "Appearance", "Use the New Menu", "Record the Game's Natives (Research)", "Clothing Scan (Test Builds Only)"}}},
        {"settings_bugs", {{{"", {{"Record the Game's Natives (Research)", "Record What the Game Does", "Only when we ask you to. Switch it on, do the thing, then switch it off.", "play"},
                                  {"Clothing Scan (Test Builds Only)", "Clothing Scan", "Looks for clothes this menu doesn't have yet and writes one file to send."}, {"Files"}, {"@more"}}}},
                           {"Keep My Swaps on Load", "Controls", "Appearance", "About", "Use the New Menu", "Version", "ViceHook", "Discord", "Credits"}}},
    };
    return v;
}
// Shorter help for rows that are on many pages (the lists of pieces, someone's outfits).
const Row kHelp[] = {
    {"Preview While Browsing", nullptr, "On: rest on a piece and your character wears it until you move on."},
    {"Apply Hairstyle & Hair Color", "Hair", "On: their hair comes with the outfit."},
    {"Apply Jewellery", "Jewelry", "On: their necklaces, earrings, rings and watches come with it."},
    {"Apply Hats, Glasses & Masks", "Hats, Glasses & Masks", "On: what they wear on their head comes with it."},
    {"Apply Shoes", "Shoes", "On: their shoes come with it."},
    {"Apply Bags & Gear", "Bags & Gear", "On: their bags, belts and holsters come with it."},
};
// Messages and help lines written for the old menu: its page names, and what those are here.
const std::pair<const char*, const char*> kSaid[] = {
    {"Restore Character (Failsafe)", "Undo & Fix"}, {"Restore Character", "Undo & Fix"}, {"My Outfits or My Characters", "My Looks"}, {"in My Characters, on the Bodies page", "in My Looks > Characters > Bodies"},
    {"My Outfits > ", "My Looks > "}, {"My Outfits", "My Looks"}, {"My Characters", "My Looks"}, {"SP Characters, on the Bodies page", "My Looks > Characters > Bodies"},
    {"SP Outfits > ", "My Looks > "}, {"SP Outfits", "My Looks"}, {"SP Characters", "My Looks"}, {"MP Characters and MP Outfits", "My Looks"}, {"a hairstyle in the Wardrobe", "a hairstyle in Hair & Makeup"}, {"in the Wardrobe", "in Clothes"},
    {"Face and Body Swap work", "Swaps work"}, {"Clothing and Hair & Body", "Clothes and Hair & Makeup"}, {"Body Shape slider", "body slider"}, {"Body Shape works on the story character you play.", "These work on the character you play."},
};
// On every page here: these have their own place (Undo & Fix; X undoes anywhere).
const char* const kOffEverywhere[] = {"Undo Last Change", "Reset to My Own", "Restore Lucia (First Good Point)", "Restore Jason (First Good Point)"};

bool isRow(const ui::Item& it, const char* was) {
    if (it.onRight) return false;  // something the player saved, whatever they called it
    const std::string w = was;
    return !w.empty() && w.back() == '*' ? it.key.compare(0, w.size() - 1, w, 0, w.size() - 1) == 0 : it.key == w;
}
// The rows of another page, as it makes them, each with the title of the group it's in.
std::vector<ui::Item> withTitles(std::vector<ui::Item> v) {
    std::string title;
    for (ui::Item& it : v) it.section.empty() ? it.section = title : title = it.section;
    return v;
}
std::vector<ui::Item> rowsOf(const std::function<void(ui::Menu&)>& make) {
    ui::Menu m;
    make(m);
    return withTitles(std::move(m.items));
}
std::vector<ui::Item> rowsOf(int page) {
    if (page < 0) return {};
    const ui::Menu& p = ui::get(page);
    return p.rebuild ? rowsOf(p.rebuild) : withTitles(p.items);
}
int linkTo(const std::vector<ui::Item>& rows, const char* key) {
    for (const ui::Item& it : rows) if (it.key == key && it.type == ui::Type::Link) return it.target;
    return -1;
}
void addRows(ui::Menu& m, std::vector<ui::Item> v) {  // (a page's own rows may stand under titles: kept for "@more")
    m.items = withTitles(std::move(m.items));
    for (ui::Item& it : v) m.items.push_back(std::move(it));
}
void addNamed(ui::Menu& m, const std::vector<ui::Item>& from, std::initializer_list<const char*> names) {
    for (const char* n : names)
        for (const ui::Item& it : from)
            if (isRow(it, n) && std::none_of(m.items.begin(), m.items.end(), [&it](const ui::Item& x) { return x.key == it.key && !x.onRight; })) m.items.push_back(it);
}

Old g_old;
int g_home = -1;
int g_at[SETTINGS + 1], g_clothesMore = -1, g_bugs = -1, g_saving = -1;

void homePage(ui::Menu& m) {
    m.title = kName, m.subtitle = kUnder, m.credit = kCredit;
    if (session::arriving()) return void(m.info("Waiting for ZexM to Load You", "The menu does nothing until ZexM is done. Once you're in, walk around for about 15 seconds and it's ready."));
    if (!session::allowed())
        return void(m.info(session::late() ? "Off Until You Restart the Game" : "Off on This Server",
                           session::late() ? "ZexM started after the menu did. Start the game again to use the menu on a server of your own."
                                           : "In ZexM the menu only works on a server you host yourself, on this PC. Story mode works as always."));
    m.grid = m.hero = true;
    const bool mp = session::on();  // ZexM keeps lists of its own
    for (const Tile& t : kHome) {
        if (*t.group) m.section(t.group);
        m.link(t.name, mp && t.to == LOOKS ? library::mpOutfitsPage() : g_at[t.to], t.help, [to = t.to] { if (to == SWAP) faces::swapFor(""); }).tile(t.width, t.tall, t.icon);
        if (t.to == LOOKS) {
            const int o = mp ? library::countMp(true) : library::count(true), c = mp ? library::countMp(false) : library::countBoth();
            m.items.back().icon2 = "person";
            m.items.back().counts = {{util::fmt("%d", o), o == 1 ? "outfit" : "outfits"}, {util::fmt("%d", c), c == 1 ? "character" : "characters"}};
        }
        if (t.to == UNDO) m.val([] { const size_t n = library::undoSteps(); return n ? util::fmt("%zu step%s", n, n == 1 ? "" : "s") : std::string(); });
    }
}
void clothesPage(ui::Menu& m) {
    const std::vector<ui::Item> root = rowsOf(g_old.wardrobeRows);  // first: it says whose clothes the lists are for
    m.items = rowsOf(linkTo(root, "Clothing"));
    addNamed(m, root, {"Wearing Now", "Take Off Everything", "Put Clothes Back"});
    addNamed(m, rowsOf(linkTo(root, "Hair & Body")), {"Earrings*", "Piercings*", "Grillz"});
    if (!session::on()) studio::row(m), m.items.back().sub = "In testing";
    m.link("Someone Else's Outfit", faces::swapPage(), "Pick anyone in the game, or someone near you, and wear their outfit.", [] { faces::swapFor("outfit"); });
    m.items.back().icon = "hanger";
    m.link("Clothing Options", g_clothesMore, "What the lists show, staying undressed and story looks.");
    m.items.back().icon = "gear";
}
void clothesOptions(ui::Menu& m) { m.items = rowsOf(g_old.wardrobeRows); }
void hairPage(ui::Menu& m) {
    const std::vector<ui::Item> root = rowsOf(g_old.wardrobeRows);
    m.items = rowsOf(linkTo(root, "Hair & Body"));
    if (!session::on()) studio::salonRow(m, false), m.items.back().sub = "In testing";
    std::vector<ui::Item> face = rowsOf(wardrobe::makeupPage());
    for (const ui::Item& it : face) addNamed(m, {it}, {it.key.c_str()});
    m.link("Someone Else's Makeup", faces::swapPage(), "Pick anyone in the game and wear their makeup.", [] { faces::swapFor("makeup"); });
    m.items.back().icon = "person";
}
void bodyExtras(ui::Menu& m) {
    const std::vector<ui::Item> root = rowsOf(g_old.wardrobeRows);
    addNamed(m, root, {"Body Layers"});
    if (!session::on()) studio::salonRow(m, true), m.items.back().sub = "In testing";
    addNamed(m, rowsOf([](ui::Menu& x) { wardrobe::bodyRows(x); }), {"Skin Details", "Body Hair"});
    addNamed(m, rowsOf(linkTo(root, "Hair & Body")), {"Tattoos", "Chest Hair", "Skin Details", "Body Hair"});
    m.link("Someone Else's Body Hair", faces::swapPage(), "Pick anyone in the game and take their body hair.", [] { faces::swapFor("bodyhair"); });
    m.items.back().icon = "person";
    m.link("Body Part Sizes", director::sizesPage(), "", [] { director::pickMe(); });
}
void weatherPage(ui::Menu& m) {
    m.items = rowsOf(director::weatherPage());
    addRows(m, rowsOf(linkTo(m.items, "More Weather Types")));
}

int g_color = 0, g_sound = 5;
void look() { omui::applyTheme(); omui::saveSettings(); }
// Blur the Game: ViceHook blurs only while it draws in the game's own picture, which is a line in its settings file. Switched on
// here, and only after the question; switched off, the line goes back if it was this menu that changed it.
bool g_blurOn = false;
void blurYes(void*) {
    std::string why;
    if (!skin::setInFrame(true, &why)) return util::notify("Couldn't switch the blur on: %s. You can do it yourself: in ViceHook.ini, under [overlay], write in_frame=1.", why.c_str()), ui::refresh();
    omui::look().solBlur = omui::look().blurOurs = true, look();
    util::toast("Blur is on. Start the game again to see it.");
    ui::refresh();
}
void blurPressed() {
    omui::Look& l = omui::look();
    const bool on = g_blurOn;
    g_blurOn = l.solBlur;  // until it's really so
    if (on) {
        const skin::Blur now = skin::blurState();
        if (now == skin::BLUR_NONE) return ui::refresh();
        if (now == skin::BLUR_OFF)
            return omui::confirm("Switch the blur on? This changes one line in ViceHook's settings, so every mod's menu is drawn inside the game's picture. "
                                 "You'll see it after you start the game again. With HDR on, menus can look darker. You can switch it off here again.", "Switch It On", blurYes, nullptr);
        l.solBlur = true;
    } else {
        l.solBlur = false;
        std::string why;
        if (l.blurOurs && skin::setInFrame(false, &why)) l.blurOurs = false;
        else if (l.blurOurs) util::notify("The blur is off, but ViceHook's setting stayed on: %s.", why.c_str());
    }
    look(), ui::refresh();
}
void settingsPage(ui::Menu& m) {
    m.items = rowsOf(g_old.controls);
    addRows(m, rowsOf(g_old.look));
    addRows(m, rowsOf(g_old.settings));
    omui::Look& l = omui::look();
    std::vector<std::string> colors = {"SolaceVI Purple"};
    for (const std::string& n : omui::accentNames()) colors.push_back(n);
    g_color = l.solAccent, g_sound = l.sounds ? std::max(1, std::min(10, (l.soundVol + 5) / 10)) : 0;
    if (!(l.myTheme && omui::theme().custom)) {
        m.list("Color", &g_color, colors, "The color of what's selected or switched on.", [] { omui::look().solAccent = g_color, look(); });
        m.integer("See-Through", &l.clear, 0, 100, 10, "%d%%", "How much of the game you see through the menu.", [] { look(); });
        m.items.back().icon = "layers";
    }
    const skin::Blur blur = skin::blurState();
    g_blurOn = l.solBlur && (blur == skin::BLUR_ON || blur == skin::BLUR_RESTART);
    m.toggle("Blur the Game", &g_blurOn, blur == skin::BLUR_NONE ? "Can't be switched on here: the ViceHook this game runs with has no blur." : !g_blurOn ? "Makes the menu frosted glass: the game behind it goes soft."
             : blur == skin::BLUR_RESTART ? "It's on. Start the game again to see it." : "The menu is frosted glass: the game behind it goes soft.", blurPressed);
    m.items.back().icon = "layers";
    if (blur == skin::BLUR_NONE) m.items.back().badge = ui::Badge::NA;
    if (omui::theme().custom) m.toggle("Use My Theme", &l.myTheme, "Your own theme's colors on this menu.", [] { look(), ui::refresh(); });
    m.link("Themes", themes::page(), "Ready-made colors, your own, and saved themes.");
    m.list("Menu Sounds", &g_sound, {"Off", "10%", "20%", "30%", "40%", "50%", "60%", "70%", "80%", "90%", "100%"}, "The soft clicks of this menu: how loud, or off.", [] {
        omui::look().sounds = g_sound > 0;
        if (g_sound) omui::look().soundVol = g_sound * 10;
        omui::saveSettings();
    }).noWrap();
    m.items.back().icon = "sound";
    m.link("For Bug Reports", g_bugs, "Only needed when we ask you for it.");
    m.items.back().icon = "warn";
    m.action("Use the Old Menu", "Goes back to the menu from before, with the same saves. Its Settings bring this one back.", [] { omui::useNewMenu(false); });
    m.items.back().icon = "undo";
}
void bugsPage(ui::Menu& m) {
    m.items = rowsOf(g_old.settings);
    addRows(m, rowsOf(g_old.about));
}

// Adds rows to an old page while the new menu is the one in use, and gives it its new name.
void grow(int page, const char* title, void (*more)(ui::Menu&)) {
    if (page < 0) return;
    auto own = ui::get(page).rebuild;
    const std::string was = ui::get(page).title, now = title ? title : was;
    ui::get(page).rebuild = [own, was, now, more](ui::Menu& m) {
        if (own) own(m);
        m.title = omui::newMenu() ? now : was;
        if (omui::newMenu() && more) more(m);
    };
}
}  // namespace

bool arrange(ui::Menu& m) {
    for (ui::Item& x : m.items)
        for (const Row& r : kHelp)
            if (isRow(x, r.was)) x.label = r.name ? r.name : x.label, x.desc = r.help;
    const auto it = pages().find(m.image);
    if (m.image.empty() || it == pages().end()) return false;
    const Page& p = it->second;
    std::vector<ui::Item> in = withTitles(std::move(m.items));
    m.items.clear();
    std::vector<char> used(in.size(), 0);
    // what's named takes its row; the rest is left for "@more"
    auto claim = [&](const char* was, bool all) {
        std::vector<size_t> out;
        for (size_t i = 0; i < in.size(); ++i)
            if (!used[i] && isRow(in[i], was)) {
                used[i] = 1;
                if (out.empty() || all) out.push_back(i);  // the same row from two old pages: once
            }
        return out;
    };
    std::vector<std::vector<std::vector<size_t>>> rows;
    for (const Group& g : p.groups) {
        rows.emplace_back();
        for (const Row& r : g.rows) rows.back().push_back(r.was[0] == '@' ? std::vector<size_t>() : claim(r.was, r.was[strlen(r.was) - 1] == '*'));
    }
    for (const char* off : p.off) claim(off, true);
    for (const char* off : kOffEverywhere) claim(off, true);
    std::string title;
    auto put = [&](size_t i, const std::string& under, const Row* r) {
        ui::Item x = std::move(in[i]);
        if (r && r->name) x.label = r->name;
        if (r && r->help) x.desc = r->help;
        if (r && r->icon) x.icon = r->icon;
        x.section = under == title ? std::string() : under;
        if (!x.section.empty()) title = under;
        x.sectionNote.clear();
        m.items.push_back(std::move(x));
    };
    bool more = false;
    for (size_t g = 0; g < p.groups.size(); ++g)
        for (size_t k = 0; k < p.groups[g].rows.size(); ++k) {
            const Row& r = p.groups[g].rows[k];
            if (r.was[0] != '@') {
                for (size_t i : rows[g][k]) put(i, p.groups[g].title, &r);
                continue;
            }
            more = true;
            const bool saves = m.image == "my_bodies";  // folders keep their own title there; in My Looks they stand at the top of the list
            for (size_t i = 0; i < in.size(); ++i)
                if (!used[i]) used[i] = 1, put(i, saves && !in[i].section.empty() ? in[i].section : p.groups[g].title, nullptr);
        }
    if (!more)
        for (size_t i = 0; i < in.size(); ++i)
            if (!used[i]) put(i, "More", nullptr);
    return true;
}

std::string said(std::string t) {
    for (const auto& w : kSaid)
        for (size_t at = 0; (at = t.find(w.first, at)) != std::string::npos; at += strlen(w.second)) t.replace(at, strlen(w.first), w.second);
    return t;
}

int build(const Old& old) {
    if (g_home >= 0) return g_home;
    g_old = old;
    std::fill(std::begin(g_at), std::end(g_at), -1);
    g_home = ui::create(kName, "home_new");
    g_at[CLOTHES] = ui::create("Clothes", "clothes_new");
    g_clothesMore = ui::create("Clothing Options", "clothes_options");
    g_at[SETTINGS] = ui::create("Settings", "settings_new");
    g_bugs = ui::create("For Bug Reports", "settings_bugs");
    g_at[HAIR] = ui::create("Hair & Makeup", "hair_new");
    g_at[WEATHER] = ui::create("Weather", "weather_new");
    g_saving = ui::create("Saving Options", "saving_new");
    g_at[LOOKS] = library::outfitsPage(), g_at[SWAP] = faces::swapPage(), g_at[DIRECTOR] = director::page(), g_at[UNDO] = old.failsafe;
    for (int i = 0; i < ui::menuCount(); ++i) if (ui::get(i).image == "body_shape") g_at[BODY] = i;
    ui::get(g_home).rebuild = [](ui::Menu& m) { homePage(m); };
    ui::get(g_at[CLOTHES]).rebuild = [](ui::Menu& m) { clothesPage(m); };
    ui::get(g_clothesMore).rebuild = [](ui::Menu& m) { clothesOptions(m); };
    ui::get(g_at[SETTINGS]).rebuild = [](ui::Menu& m) { settingsPage(m); };
    ui::get(g_bugs).rebuild = [](ui::Menu& m) { bugsPage(m); };
    ui::get(g_at[HAIR]).rebuild = [](ui::Menu& m) { hairPage(m); };
    ui::get(g_at[WEATHER]).rebuild = [](ui::Menu& m) { weatherPage(m); };
    ui::get(g_saving).rebuild = [](ui::Menu& m) {
        m.items = rowsOf(library::outfitsPage());
        const std::vector<ui::Item> slots = rowsOf(linkTo(m.items, "Save My Outfit to the Game's Wardrobe"));
        ui::Menu only;
        addNamed(only, m.items, {"Clothes Only", "Save Hair"});
        for (ui::Item x : m.items) if (x.key == "Convert All to MP") x.label = x.key = "Copy All Outfits to ZexM", x.desc = "A copy of each saved outfit for ZexM, the multiplayer. These stay.", only.items.push_back(x);
        for (ui::Item x : rowsOf(library::bothPage())) if (x.key == "Convert All to MP") x.label = x.key = "Copy All Characters to ZexM", x.desc = "A copy of each saved character for ZexM, the multiplayer. These stay.", only.items.push_back(x);
        m.items = std::move(only.items);
        m.link("Looks for ZexM", library::mpOutfitsPage(), "Your outfits and characters for ZexM, the multiplayer.");
        m.items.back().icon = "group";
        addRows(m, slots);
    };
    grow(library::outfitsPage(), nullptr, [](ui::Menu& m) {
        m.link("Saving Options", g_saving, "What an outfit keeps, and saving to the game's own wardrobe.");
        m.items.back().icon = "gear";
    });
    grow(library::mpOutfitsPage(), nullptr, [](ui::Menu& m) {
        if (session::on()) m.link("Story Mode Outfits", library::outfitsPage(), "The ones you saved in story mode. They go on here too.");
    });
    grow(library::mpBothPage(), nullptr, [](ui::Menu& m) {
        if (session::on()) m.link("Story Mode Characters", library::bothPage(), "The ones you saved in story mode. You can be them here too.");
    });
    grow(g_at[BODY], "Body & Face", bodyExtras);
    grow(g_at[UNDO], "Undo & Fix", [](ui::Menu& m) { faces::undoRow(m); });

    omui::addTabs({kMyLooks, {{library::outfitsPage(), kOutfits}, {library::bothPage(), kCharacters}}, [] { return library::onYou(); },
                   [](int tab) { return tab ? library::countBoth() : library::count(true); }});
    omui::addTabs({"ZexM Looks", {{library::mpOutfitsPage(), kOutfits}, {library::mpBothPage(), kCharacters}}, [] { return library::onYou(); },
                   [](int tab) { return library::countMp(!tab); }});
    omui::addTabs({"Swap", {{faces::swapPage(), "Pick Someone"}, {faces::swapMinePage(), "On You"}}, [] { return faces::swapStrip(); }, {}});
    omui::addSides({faces::personPage(), [](int dir) { return faces::personNext(dir); }, "Next person"});
    // whatever opens the old page (a row of another page, "Put On and Change Clothes") opens the new one
    omui::setAlias(old.home, g_home);
    omui::setAlias(old.wardrobe, g_at[CLOTHES]);
    omui::setAlias(old.settings, g_at[SETTINGS]);
    omui::setAlias(director::weatherPage(), g_at[WEATHER]);
    return g_home;
}
}  // namespace newmenu
