// Outfit & Body Manager in Kerosene's simulator (KEROSENE_SIM_OUTFITMGR=1). The add-on is loaded as it is built
// (OUTFITMANAGER_SO: the Linux build of addon/OutfitManager.cpp) into a simulated game and driven like a player:
// F3 and the pad combo, the keyboard, the pad and the mouse in the quick menu; saving, applying, renaming, replacing
// and deleting body types (through Kerosene's kerosene.bodyshape.* services); the outfit side's refusal without a
// wardrobe; files the desktop app writes showing up; and the page in Kerosene's menu.
// Built into Kerosene's tests/sim by scripts/test_addon.sh (not part of Kerosene).
#include "kerosene.h"
#include "workshop_harness.h"

#include <dlfcn.h>
#include <sys/stat.h>

#include <fstream>
#include <sstream>

FILE* simDrawFile();  // sim.cpp: the frame's drawing while h.shot records it

namespace {
// ViceHook's newer overlay calls, recorded into the frame's drawing (as Kerosene's hud_test.cpp does), so the
// panels, rounded boxes and lines are in the pictures tools/render_frames.py makes.
void omText(const char* s, float x, float y, float sz, uint32_t c, int a, int) {
    if (FILE* f = simDrawFile()) fprintf(f, "T %f %f %f %08x %d %s\n", x, y, sz, c, a, s);
}
void omPoly(const float* xy, int n, uint32_t c) {
    if (FILE* f = simDrawFile()) {
        fprintf(f, "P %08x %d", c, n);
        for (int i = 0; i < 2 * n; ++i) fprintf(f, " %f", xy[i]);
        fprintf(f, "\n");
    }
}
void omLine(float x0, float y0, float x1, float y1, float w, uint32_t c) {
    if (FILE* f = simDrawFile()) fprintf(f, "L %f %f %f %f %f %08x\n", x0, y0, x1, y1, w, c);
}
std::string slurp(const std::string& p) {
    std::ifstream f(p, std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}
bool exists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }
int countFiles(const std::string& dir) {
    int n = 0;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) n += std::string(e->d_name).find(".json") != std::string::npos && std::string(e->d_name).find(".tmp") == std::string::npos;
        closedir(d);
    }
    return n;
}
std::string onlyFile(const std::string& dir) {
    std::string f;
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) if (std::string(e->d_name).find(".json") != std::string::npos) f = e->d_name;
        closedir(d);
    }
    return f;
}
}  // namespace

bool outfitManagerTest(WsHarness& h) {
    printf("== Outfit & Body Manager (add-on)\n");
    simVhExports()["drawTextFont"] = reinterpret_cast<FARPROC>(&omText);
    simVhExports()["drawPoly"] = reinterpret_cast<FARPROC>(&omPoly);
    simVhExports()["drawLine"] = reinterpret_cast<FARPROC>(&omLine);
    h.pad(0, 0, 0, 0, 0);  // a pad plugged in before the game starts, as Kerosene's own input run does
    h.attach();
    const char* so = getenv("OUTFITMANAGER_SO");
    void* lib = so ? dlopen(so, RTLD_NOW | RTLD_LOCAL) : nullptr;
    h.check(lib != nullptr, std::string("the add-on's library opens (") + (so ? so : "OUTFITMANAGER_SO isn't set") + ")");
    if (!lib) return false;
    addons::Module m{};
    m.info = reinterpret_cast<KeroseneAddonInfoFn>(dlsym(lib, "kerosene_addon_info"));
    m.init = reinterpret_cast<KeroseneAddonInitFn>(dlsym(lib, "kerosene_addon_init"));
    m.shutdown = reinterpret_cast<KeroseneAddonShutdownFn>(dlsym(lib, "kerosene_addon_shutdown"));
    m.manifest = static_cast<const KeroseneAddonManifestV1*>(dlsym(lib, "kerosene_addon_manifest"));
    m.base = 0xC100, m.file = "OutfitManager.asi";
    h.check(m.info && m.init && m.shutdown && m.manifest, "it exports info, init, shutdown and its manifest");
    const size_t l0 = h.logs->size();
    addons::scanBegin();
    h.check(addons::load(m), "Kerosene loads it");
    addons::scanEnd();
    h.frames(10);
    bool ready = false, noServices = false;
    for (size_t i = l0; i < h.logs->size(); ++i) {
        ready |= (*h.logs)[i].find("Outfit & Body Manager 1.0.1 ready") != std::string::npos;
        noServices |= (*h.logs)[i].find("no kerosene.wardrobe.* services") != std::string::npos;
    }
    h.check(ready && !noServices, "it starts, and finds Kerosene's outfit and body services (this Kerosene has them)");
    const std::string base = h.root + "mods/Kerosene/addons/flock.outfit-body-manager/library/";
    const std::string bodies = base + "bodies/", outfits = base + "outfits/";
    h.check(exists(outfits) && exists(bodies), "its library folders are made: library/outfits and library/bodies");

    auto drawn = [&](const std::string& name) {
        h.shot(name);
        return slurp(h.root + name + ".txt");
    };
    auto has = [&](const std::string& shot, const std::string& s) { return shot.find(s) != std::string::npos; };

    // ---- Opening and closing ----
    bodyshape::simSet(true, 1);  // Lucia, with Body Shape available
    std::string d = drawn("om_closed");
    h.check(!has(d, "Save what I'm wearing") && !has(d, "Body Types  "), "closed: nothing of it on screen");
    h.tap(0x72);  // F3
    h.frames(3);
    d = drawn("om_open");
    h.check(has(d, "Outfit & Body Manager") && has(d, "Outfits  0") && has(d, "Body Types  0") && has(d, "Save what I'm wearing"),
            "F3 opens the quick menu: its title, both tabs with their counts, and the save row first");
    h.check(has(d, "Enter Wear") && has(d, "Esc Close"), "keyboard prompts while the keyboard was used last");
    h.frames(2);
    h.check(h.blocked() != 0, "it keeps input from the game while open");
    h.tap(0x1B);  // Esc
    h.frames(3);
    h.check(!has(drawn("om_esc"), "Save what I'm wearing"), "Esc closes it");
    h.pad(KEROSENE_PAD_RB, 0, 0, 0, 0); h.frames(3);
    h.pad(KEROSENE_PAD_RB | KEROSENE_PAD_DOWN, 0, 0, 0, 0); h.frames(3);
    h.pad(0, 0, 0, 0, 0); h.frames(3);
    d = drawn("om_pad");
    h.check(has(d, "Save what I'm wearing"), "RB + d-pad Down opens it too");
    h.check(has(d, "A Wear") && has(d, "B Close") && has(d, "LB/RB Switch"), "and the prompts are a pad's now");

    // ---- Outfits without a wardrobe: refused, said why ----
    const size_t n0 = h.notes->size();
    h.pad(KEROSENE_PAD_A, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(3);
    bool toasted = false;
    for (size_t i = n0; i < h.notes->size(); ++i) toasted |= (*h.notes)[i].find("Couldn't read what you're wearing") != std::string::npos;
    h.check(countFiles(outfits) == 0 && has(drawn("om_refused"), "Couldn't read what you're wearing"),
            "A on \"Save what I'm wearing\" with no wardrobe here: nothing saved, and the menu says why");
    h.check(!toasted, "while the quick menu is open it says so in its own line, not in a corner message as well");

    // ---- Body types ----
    json::Value shape;
    json::parse("{\"body\":{\"chest_fat\":40,\"hip_width\":-20},\"size\":110}", &shape);
    std::string why;
    bodyshape::serviceSet("lucia", shape, &why);
    h.pad(KEROSENE_PAD_RB, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2);  // RB: the Body Types tab
    d = drawn("om_bodies");
    h.check(has(d, "Save my body shape") && has(d, "No saved body types yet"), "RB switches to Body Types");
    h.pad(KEROSENE_PAD_X, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(3);  // X: save new
    h.check(countFiles(bodies) == 1, "X saves the body shape now as a new body type");
    const std::string file = onlyFile(bodies);
    const std::string saved = slurp(bodies + file);
    h.check(has(saved, "\"type\": \"body\"") && has(saved, "\"name\": \"Lucia Body 1\"") && has(saved, "\"who\": \"lucia\"") &&
                has(saved, "\"chest_fat\":40") && has(saved, "\"size\":110") && file == "lucia-body-1.json",
            "its file: type, an automatic name (Lucia Body 1), whose, and the shape Kerosene gave (" + file + ")");
    d = drawn("om_saved");
    h.check(has(d, "Body Types  1") && has(d, "Lucia Body 1") && has(d, "Saved body type \"Lucia Body 1\""),
            "the list and the tab's count show it, and the menu says it saved");

    json::Value empty = json::Value::object();
    bodyshape::serviceSet("lucia", empty, &why);
    h.pad(KEROSENE_PAD_A, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(3);
    json::Value now;
    bodyshape::serviceGet("lucia", &now, &why);
    h.check(now.get("body") && now.get("body")->n("chest_fat") == 40 && now.get("body")->n("hip_width") == -20 && now.n("size") == 110 &&
                countFiles(bodies) == 1,
            "the one just saved is selected: A puts it back on, exactly (and saves nothing new)");

    // keyboard: F2 renames (typed), the file keeps its name
    h.tap(0x71); h.frames(2);  // F2
    for (int i = 0; i < 14; ++i) { h.tap(0x08); }  // Backspace the old name away
    h.frames(2);
    h.tap('G'); h.tap('Y'); h.tap('M'); h.frames(2);
    h.tap(0x0D); h.frames(3);
    const std::string renamed = slurp(bodies + file);
    h.check(has(renamed, "\"name\": \"gym\"") && countFiles(bodies) == 1, "F2, typing, Enter: renamed (gym), in the same file");

    // the options card (Y): Replace With My Body Now
    bodyshape::serviceSet("lucia", empty, &why);
    h.pad(KEROSENE_PAD_Y, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2);
    d = drawn("om_options");
    h.check(has(d, "Apply") && has(d, "Rename") && has(d, "Replace With My Body Now") && has(d, "Delete") && has(d, "Cancel"),
            "Y opens its options");
    for (int i = 0; i < 2; ++i) { h.pad(KEROSENE_PAD_DOWN, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2); }
    h.pad(KEROSENE_PAD_A, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(3);
    h.check(!has(slurp(bodies + file), "chest_fat"), "Replace With My Body Now: the file holds the body as it is now (nothing set)");

    // a file the desktop app writes shows up within a second or two
    {
        std::ofstream f(bodies + "athletic.json");
        f << "{\"type\":\"body\",\"format\":1,\"name\":\"Athletic\",\"who\":\"lucia\",\"shape\":{\"body\":{\"belly_fat\":-30}},\"created\":1766140000,\"saved_by\":\"app\"}";
    }
    h.frames(100);
    d = drawn("om_app_file");
    h.check(has(d, "Athletic") && has(d, "Body Types  2"), "a body type the desktop app saved shows up while the menu is open");
    h.tap(0x0D); h.frames(3);
    bodyshape::serviceGet("lucia", &now, &why);
    h.check(!(now.get("body") && now.get("body")->n("belly_fat") == -30) && countFiles(bodies) == 2,
            "the list re-sorted around it, and the selection stayed on gym (Enter didn't apply Athletic or save a new one)");

    // the keyboard's arrows: Up to Athletic (sorted: Athletic, gym), Enter applies it
    h.tap(0x26); h.frames(2);
    h.tap(0x0D); h.frames(3);
    bodyshape::serviceGet("lucia", &now, &why);
    h.check(now.get("body") && now.get("body")->n("belly_fat") == -30, "Enter on Athletic applies the app's body type");

    // Delete asks first, and "Keep it" is chosen first
    h.tap(0x2E); h.frames(2);  // Del
    d = drawn("om_confirm");
    h.check(has(d, "Delete \"Athletic\"?") && has(d, "Keep it"), "Del asks first");
    h.tap(0x0D); h.frames(3);
    h.check(countFiles(bodies) == 2, "Enter right away keeps it (\"Keep it\" is selected first)");
    h.tap(0x2E); h.frames(2); h.tap(0x26); h.frames(2); h.tap(0x0D); h.frames(3);
    h.check(countFiles(bodies) == 1 && !exists(bodies + "athletic.json"), "Del, Up, Enter: deleted, file and all");

    // a broken file is skipped, not shown and not fatal
    { std::ofstream f(bodies + "broken.json"); f << "{nope"; }
    h.frames(100);
    d = drawn("om_broken");
    h.check(has(d, "Body Types  1"), "a file that isn't a body type is left out");

    // ---- Pictures for the README (tools/render_frames.py): a library as the app fills it ----
    const char* looks[][2] = {{"Beach Day", "lucia"}, {"Night Out", "lucia"}, {"Vice Beach Runner", "lucia"}, {"Leonida Keys Fishing", "jason"},
                              {"Clubbing", "lucia"}, {"Work Clothes", "jason"}, {"Wedding Suit", "jason"}};
    for (auto& l : looks) {
        std::ofstream f(outfits + std::string(l[0]) + ".json");
        f << "{\"type\":\"outfit\",\"format\":1,\"name\":\"" << l[0] << "\",\"who\":\"" << l[1]
          << "\",\"outfit\":\"12510F45,EB888E63\",\"created\":1766140000,\"saved_by\":\"app\"}";
    }
    h.frames(100);
    h.pad(KEROSENE_PAD_LB, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2);  // LB: back to Outfits
    for (int i = 0; i < 2; ++i) { h.pad(KEROSENE_PAD_DOWN, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2); }
    h.check(has(drawn("om_preview_outfits"), "Beach Day") && countFiles(outfits) == 7, "the Outfits tab lists what the app saved");
    h.pad(KEROSENE_PAD_Y, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2);
    h.check(has(drawn("om_preview_options"), "Replace With What I Have On"), "Y on an outfit: its options");
    h.pad(KEROSENE_PAD_B, 0, 0, 0, 0); h.frames(2); h.pad(0, 0, 0, 0, 0); h.frames(2);

    // ---- The page in Kerosene's menu ----
    h.tap(0x1B); h.frames(3);
    h.check(!has(drawn("om_closed2"), "Save my body shape"), "Esc closes it again");

    printf("-- unloading\n");
    return true;
}
