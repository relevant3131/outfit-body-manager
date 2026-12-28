// Outfit & Body Manager - each page's rows in groups, under small title bars that say what they are (Nate: "i want the menus
// options to be more readable. like seperated more in the menus with little title bars of what they are or what they do. just
// make it make more sense of where everything is in that respective page").
//
// One table for the pages whose rows are known by name: a page (its image name, else its title) and its groups, each with the
// rows in it, in the order they show. Rows no group names go last (an engine row added later is never lost). It only moves
// rows and puts bars over them (ui::arrange): what a row does isn't touched. Pages that are lists of your own things or of
// the game's (My Characters, Bodies, a clothing category, people) set their bars where they make their rows, with ui::Menu::section.
#include "obm_engine.h"
#include "omui.h"

#include "newmenu.h"

#include <map>

namespace omui {
namespace {
struct Page { std::vector<ui::Group> groups; const char* rest; };
const std::map<std::string, Page>& pages() {
    static const ui::Group kUndo = {"Undo and fix", "", {"Undo Last Change", "Reset to My Own", "Restore Character", "Restore Lucia (First*", "Restore Jason (First*"}};
    static const std::map<std::string, Page> v = {
        {"home", {{{"You're somebody else", "", {"Back to Lucia", "Back to Jason"}},  // 2.0.0 beta 5, only then
                   {"Multiplayer", "", {"ZexM: Your Own Server"}},  // 1.4.1, only in a game ZexM runs
                   {"Story mode (SP)", "save looks, put them on", {"SP Characters", "SP Outfits"}},
                   {"ZexM multiplayer (MP)", "on your own server", {"MP Characters", "MP Outfits"}},
                   {"Change your look", "clothes, hair, face, body", {"Wardrobe", "Solace Clothing Studio", "Solace Hair Salon", "Solace Tattoo Parlor", "Face & Body"}},
                   {"The world around you", "", {"Director", "Weather"}},
                   kUndo}, "This menu"}},
        // ---- Wardrobe
        {"wardrobe", {{{"Piece by piece", "pick, wear, take off", {"Clothing", "Hair & Body", "Wearing Now"}},
                       {"Whole outfits", "every piece at once", {"Ready-Made Outfits", "Copy Someone's Outfit", "Character Looks"}},
                       {"Undress and dress again", "", {"Take Off Everything", "Put Clothes Back", "Restore Story Outfit"}},
                       kUndo}, "Everything else"}},
        {"wardrobe_more", {{{"Whose wardrobe", "", {"Character"}},
                            {"What the lists show", "", {"Wardrobe Items Only", "Both Genders"}},
                            {"Bare skin", "", {"Stay Undressed", "Body Layers"}}}, "More"}},
        {"wardrobe_ped", {{{"Who you're dressing", "", {"Ped", "Character", "Select Nearest Ped"}},
                           {"Piece by piece", "pick, wear, take off", {"Clothing", "Hair & Body", "Wearing Now"}},
                           {"Whole outfits", "every piece at once", {"Character Looks", "Outfits", "Dress Like Me", "Wear Their Clothes", "Dress Me Like This Ped"}},
                           {"Undress and dress again", "", {"Take Off Everything", "Stay Undressed", "Put Clothes Back"}}}, "More"}},
        {"ready_outfits", {{{"Find an outfit", "", {"Search by Name...", "Show Everyone's Outfits"}},
                            {"What comes with it", "off: you keep yours", {"Apply *"}}}, "Whose outfit"}},
        {"game_slots", {{{"Room in the game's wardrobe", "", {"Saved Outfit Slots", "Give Back *"}}}, "The slots"}},
        // ---- Face & Body
        {"face_body", {{{"Become someone else", "anyone in the game", {"Face Swap", "Body Swap", "Full Swap"}},
                        {"Shape your own", "a slider for each part", {"Body Shape", "Body Part Sizes", "Face Shape"}},
                        {"Makeup, skin and body hair", "", {"Makeup", "Skin Details", "Body Hair", "Body Hair From Someone"}},
                        kUndo}, "More"}},
        {"face_swap", {{{"Whose face", "", {"Choose a Face", "Nearest Person"}},
                        {"Skin", "", {"Apply Their Skin Tone"}},
                        {"Put it back", "", {"Undo", "Back to My Own Face"}}}, "Good to know"}},
        {"body_swap", {{{"Whose body", "", {"Choose a Body", "Nearest Person"}},
                        {"Skin", "", {"Apply Their Skin Tone"}},
                        {"Put it back", "", {"Undo", "Back to My Own Body"}}}, "Good to know"}},
        {"swap_pick", {{{"Find someone", "", {"Search by Name..."}}}, "Everyone, by group"}},
        {"makeup_people", {{{"Find someone", "", {"Search by Name..."}}}, "Everyone, by group"}},
        {"face_makeup", {{{"From someone else", "", {"Makeup From Someone"}},
                          {"Pick your own", "", {"Makeup", "Eyebrows", "Lashes", "Brow Gel", "Facial Hair", "Facial Hair Color"}},
                          {"Take it off", "", {"Remove My Makeup"}}}, "More"}},
        {"body_shape", {{{"The whole body", "", {"Character", "Body Fat", "Body Muscle", "Body Size", "Stand Straight When Taller"}},
                         {"One part at a time", "", {"Chest", "Belly & Waist", "Hips & Butt", "Legs", "Arms & Shoulders", "Back & Neck", "Anatomy"}},
                         {"Face, clothes and movement", "", {"Face Shape", "Clothes Fit", "Bounce"}},
                         {"Surprise me", "", {"Random Body"}},
                         {"Undo and fix", "", {"Undo Last Change", "Reset Body", "Reset Everything", "Restore Lucia (First*", "Restore Jason (First*"}}}, "More"}},
        {"Face Shape", {{{"Surprise me, or start over", "", {"Random Face", "Reset Face"}}}, "The parts of the face"}},
        {"Clothes Fit", {{{"Loose or tight", "", {"Clothes at *", "Bust of the Clothes"}},
                          {"Shoulders and arms", "", {"Shoulder Width", "Arm Length"}},
                          {"Start over", "", {"Reset Clothes Fit"}}}, "More"}},
        {"director_sizes", {{{"Which part", "", {"Body Part Sizes", "Body Part", "Side"}},
                             {"How big", "", {"Length", "Thickness"}},
                             {"Start over", "", {"Reset This Part", "Reset All Sizes"}}}, "More"}},
        // ---- Restore Character
        {"restore_failsafe", {{{"Quick fixes", "start here", {"Fix Missing Body Parts", "Reset to My Own"}},
                               {"Back to this session's start", "", {"Restore Lucia", "Restore Jason", "Restore Both Characters", "Save Current As Restore Point"}},
                               {"Back to the first good look", "the oldest one kept", {"Restore Lucia (First Good Point)", "Restore Jason (First Good Point)"}},
                               {"Does it by itself", "", {"Repair Automatically", "Hold Saves While a Model"}}}, "Good to know"}},
        // ---- Director and Weather
        {"director", {{{"Who's in the scene", "", {"Scene", "Add a Person", "Who"}},
                       {"What they do", "", {"Animation", "Pose", "Place Them"}},
                       {"How they look", "", {"Dress Them", "Body Part Sizes"}},
                       {"The scene", "", {"Weather", "My Scenes"}},
                       {"Clear it", "", {"Remove This Person", "Remove Everyone"}}}, "More"}},
        {"director_people", {{{"Find someone", "", {"Search by Name..."}}}, "Everyone, by group"}},
        {"director_anims", {{{"Your favorites", "", {"Emote Wheel"}},
                             {"How it plays", "", {"Play Where They Stand", "Stop Animation"}}}, "Animations"}},
        {"director_dress", {{{"Whose clothes", "", {"Who", "Add a Person"}},
                             {"What they wear", "", {"Clothing*", "Dress in a Saved Outfit", "Next Look"}},
                             {"Face and body", "", {"Makeup From Someone", "His Anatomy (Try)"}}}, "More"}},
        {"director_pose", {{{"Pose them", "", {"Posing", "Pose Live (Pad or Keyboard)", "Pose Speed", "Step by Step"}},
                            {"Saved poses", "", {"Save This Pose...", "My Poses", "Copy This Pose to Everyone"}},
                            {"Start over", "", {"Reset Whole Pose", "Stop Animation"}}}, "More"}},
        {"director_pose_step", {{{"Which part", "", {"Body Part"}},
                                 {"Turn it", "", {"Bend (X)", "Twist (Y)", "Tilt (Z)", "Mirror to the Other Side"}},
                                 {"Start over", "", {"Reset This Part"}}}, "More"}},
        {"director_place", {{{"Walk them into place", "the easy way", {"Move Live (Pad or Keyboard)", "Move Speed"}},
                             {"Bring them to you", "", {"Bring to My Spot", "Bring In Front of Me"}},
                             {"Turn them, or hold them still", "", {"Face Me", "Face Where I Face", "Hold Still / Let Go"}},
                             {"Step by step", "", {"Step", "Move *", "Turn *"}}}, "More"}},
        {"director_scene", {{{"Load it", "clears your scene first", {"Load Here", "Go There"}},
                             {"Remove", "", {"Delete This Scene"}}}, "More"}},
        {"weather", {{{"Sky", "", {"Weather", "More Weather Types", "Keep This Weather"}},
                      {"Rain and wind", "", {"Rain", "Wind"}},
                      {"Snow", "", {"Snow", "Snow on the Ground", "Snow Settings", "Snow Day", "White Christmas"}}}, "More"}},
        // ---- Settings
        {"settings", {{{"When the game loads", "", {"Keep My Swaps on Load"}},
                       {"This menu", "", {"Use the New Menu", "Controls", "Appearance"}},
                       {"About and bug reports", "", {"About", "Record the Game's Natives (Research)", "Clothing Scan (Test Builds Only)"}}}, "More"}},
        {"settings_controls", {{{"Open the menu", "", {"Pad Combo", "Keyboard Key"}},
                                {"Undo", "", {"Undo Pad Combo", "Undo Keyboard Key"}},
                                {"Emote wheel", "", {"Emote Wheel Pad Button", "Emote Wheel Key"}}}, "Good to know"}},
        {"settings_appearance", {{{"Colours", "", {"Theme", "Accent Colour"}},
                                  {"Where and how big", "", {"Menu Side", "Menu Size", "Blur Behind the Menu"}},
                                  {"Messages", "", {"Show Warnings"}},
                                  {"Start over", "", {"Reset Settings"}}}, "More"}},
        {"settings_theme", {{{"On now", "", {"Theme"}},
                             {"Pick a look", "", {"Ready-Made Themes", "My Themes"}},
                             {"Make your own", "", {"Colours", "Style", "Save This Theme..."}},
                             {"Start over", "", {"Back to the Standard Look"}}}, "More"}},
        {"settings_theme_colours", {{{"The panel", "", {"Background", "Header", "Edge"}},
                                     {"The words", "", {"Text", "Small Text", "Selected Text"}},
                                     {"The highlights", "", {"Accent", "Second Accent", "Selection"}}}, "More"}},
        {"settings_theme_style", {{{"The panel", "", {"Header", "Header Light", "Top Line", "Edge", "Corners", "See-Through"}},
                                   {"The rows", "", {"Selection", "Icons"}},
                                   {"The words", "", {"Text Size", "Lettering"}}}, "More"}},
        {"settings_about", {{{"What you have", "", {"Version", "ViceHook", "Files"}},
                             {"Community and credits", "", {"Discord", "Credits"}}}, "More"}},
    };
    return v;
}
}  // namespace

void groupRows(ui::Menu& m) {
    if (newMenu() && newmenu::arrange(m)) return;
    const auto it = pages().find(m.image.empty() ? m.title : m.image);
    if (it != pages().end()) ui::arrange(m, it->second.groups, it->second.rest);
}
}  // namespace omui
