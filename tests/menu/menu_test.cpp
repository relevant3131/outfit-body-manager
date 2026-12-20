// Outfit & Body Manager - the in-game menu run on Linux against a stand-in ViceHook and game (no game, no Windows).
//
// What it checks: the menu builds (home, My Outfits, My Body Types, the engine's Wardrobe, Body Shape and Restore
// Character pages, Settings); every page reachable from home opens and draws without a crash or a bad coordinate,
// though the game answers nothing; the open key (F3) and pad combo (R3 + d-pad Left) open and close it; a saved outfit
// is listed; an outfit is renamed and deleted through the menu (typing, the yes / no card); a save with no
// character says why instead of crashing; a setting is saved to settings.ini.
// What it can't check: anything the real game does (outfits put on, body shapes held, what the menu looks like).
//
// Build and run: tests/menu/run.sh
#include "obm_engine.h"
#include "library.h"
#include "faces.h"
#include "omui.h"
#include "clothpics.h"
#include "clothpics_gpu.h"

#include <cmath>
#include <cstdlib>
#include <set>
#include <sys/stat.h>

void obmTestBuildMenus();  // main.cpp (OBM_TEST)

// ---- The stand-in game's clock, files and module (what the stand-in windows.h asks for) --------------------------------
double g_simTime = 100.0;
static std::string g_root;
std::string simPath(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += (*w == L'\\') ? '/' : char(*w);
    return s;
}
DWORD GetModuleFileNameW(HMODULE, wchar_t* b, DWORD) {
    const std::string p = g_root + "mods/OutfitBodyManager.asi";
    for (size_t i = 0; i <= p.size(); ++i) b[i] = wchar_t(i < p.size() ? p[i] : 0);
    return DWORD(p.size());
}
HANDLE CreateFileW(const wchar_t* path, DWORD access, DWORD, void*, DWORD, DWORD, HANDLE) {
    FILE* f = fopen(simPath(path).c_str(), (access & GENERIC_WRITE) ? "wb" : "rb");
    return f ? (HANDLE)f : INVALID_HANDLE_VALUE;
}
BOOL ReadFile(HANDLE h, void* buf, DWORD n, DWORD* got, void*) { *got = DWORD(fread(buf, 1, n, (FILE*)h)); return TRUE; }
BOOL WriteFile(HANDLE h, const void* buf, DWORD n, DWORD* put, void*) { *put = DWORD(fwrite(buf, 1, n, (FILE*)h)); return TRUE; }
BOOL CloseHandle(HANDLE h) { fclose((FILE*)h); return TRUE; }
BOOL CopyFileW(const wchar_t* a, const wchar_t* b, BOOL failIfExists) {
    struct stat st;
    if (failIfExists && stat(simPath(b).c_str(), &st) == 0) return FALSE;
    FILE* in = fopen(simPath(a).c_str(), "rb");
    if (!in) return FALSE;
    FILE* out = fopen(simPath(b).c_str(), "wb");
    if (!out) return fclose(in), FALSE;
    char buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, in)) > 0) fwrite(buf, 1, n, out);
    fclose(in);
    fclose(out);
    return TRUE;
}

// ---- The stand-in ViceHook ---------------------------------------------------------------------------------------------
static int g_draws = 0, g_bad = 0;
static int g_images = 0;  // drawImage calls this frame (1.2.0: the picture card)
static void fakeDrawImage(int, float x, float y, float w, float h, float) {
    ++g_images;
    if (!(x >= 0 && y >= 0 && x + w <= 1.01f && y + h <= 1.01f && w > 0 && h > 0)) ++g_bad;
}
static FILE* g_capture = nullptr;  // OBM_TEST_FRAMES: this frame's drawing, one JSON line a call (tests/menu/render.py)
static std::string jsonText(const char* s) {
    std::string o = "\"";
    for (; s && *s; ++s) {
        if (*s == '"' || *s == '\\') o += '\\';
        o += *s;
    }
    return o + "\"";
}
static std::vector<std::string> g_texts;  // every text drawn this frame
static void checkXY(float x, float y, float w = 0, float h = 0) {
    ++g_draws;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) || x < -0.05f || y < -0.05f ||
        x + w > 1.05f || y + h > 1.05f || w < 0 || h < 0)
        ++g_bad;
}
void drawRect(float x, float y, float w, float h, uint32_t c) {
    checkXY(x, y, w, h);
    if (g_capture) fprintf(g_capture, "{\"k\":\"rect\",\"x\":%g,\"y\":%g,\"w\":%g,\"h\":%g,\"c\":%u}\n", x, y, w, h, c);
}
void drawTextFont(const char* s, float x, float y, float size, uint32_t c, int align, int font) {
    checkXY(x, y);
    if (g_capture)
        fprintf(g_capture, "{\"k\":\"text\",\"x\":%g,\"y\":%g,\"s\":%g,\"c\":%u,\"a\":%d,\"f\":%d,\"t\":%s}\n", x, y, size, c, align, font,
                jsonText(s).c_str());
    if (!(size > 0.f && size < 0.2f)) ++g_bad;
    g_texts.push_back(s ? s : "");
}
void drawText(const char* s, float x, float y, float size, uint32_t c, int a) { drawTextFont(s, x, y, size, c, a, 0); }
void drawPoly(const float* xy, int n, uint32_t c) {
    if (n < 3 || n > 64) ++g_bad;
    for (int i = 0; i < n; ++i) checkXY(xy[i * 2], xy[i * 2 + 1]);
    if (g_capture) {
        fprintf(g_capture, "{\"k\":\"poly\",\"c\":%u,\"p\":[", c);
        for (int i = 0; i < n * 2; ++i) fprintf(g_capture, "%s%g", i ? "," : "", xy[i]);
        fprintf(g_capture, "]}\n");
    }
}
void drawLine(float x1, float y1, float x2, float y2, float w, uint32_t c) {
    checkXY(x1, y1);
    checkXY(x2, y2);
    if (g_capture) fprintf(g_capture, "{\"k\":\"line\",\"p\":[%g,%g,%g,%g],\"w\":%g,\"c\":%u}\n", x1, y1, x2, y2, w, c);
}
float getTextWidthFont(const char* s, float size, int) { return float(strlen(s)) * size * 0.5f * (1080.f / 1920.f); }
float getTextWidth(const char* s, float size) { return getTextWidthFont(s, size, 0); }
static VhMouse g_mouse{};
BOOL getMouseState(VhMouse* m) { *m = g_mouse; m->size = sizeof *m; return TRUE; }
int keyToText(DWORD vk, char* out, int cap) {
    char c = 0;
    if (vk >= 'A' && vk <= 'Z') c = char(vk - 'A' + 'a');
    else if (vk >= '0' && vk <= '9') c = char(vk);
    else if (vk == VK_SPACE) c = ' ';
    if (!c || cap < 2) return 0;
    out[0] = c, out[1] = 0;
    return 1;
}
static uint32_t g_blocked = 0;
void blockGameInput(uint32_t what) { g_blocked |= what; }
void* getGameBase() { return nullptr; }
uint32_t getGameVersion() { return 1794606036u; }
uint32_t getHookVersion() { return 0x001400; }
int getPluginCount() { return 1; }
int getPluginInfo(int, char* name, int cap, uint32_t*) { snprintf(name, size_t(cap), "OutfitBodyManager.asi"); return 21; }
void keyboardHandlerRegister(KeyboardHandler) {}
void keyboardHandlerUnregister(KeyboardHandler) {}
static std::vector<std::string> g_log;
void logLine(const char* s) {
    g_log.push_back(s);
    if (getenv("OBM_TEST_LOG")) printf("    log: %s\n", s);
}
static uint64_t g_ret[16];
void nativeInit(uint64_t) { memset(g_ret, 0, sizeof g_ret); }
void nativePush64(uint64_t) {}
uint64_t* nativeCall() { return g_ret; }
BOOL nativeExists(uint64_t) { return FALSE; }
void scriptRegister(HMODULE, void (*)()) {}
void scriptUnregister(HMODULE) {}
void scriptWait(DWORD) {}
BOOL spawnObject(uint64_t, Vector3, Object*) { return FALSE; }
BOOL spawnPed(uint64_t, Vector3, float, Ped*) { return FALSE; }
BOOL spawnVehicle(uint64_t, Vector3, float, Vehicle*) { return FALSE; }
struct SimPad { WORD buttons; BYTE lt, rt; SHORT lx, ly, rx, ry; };
static SimPad g_padNow{};
static BOOL fakePadState(SimPad* out) { *out = g_padNow; return TRUE; }

// ---- The test --------------------------------------------------------------------------------------------------------
static int g_pass = 0, g_fail = 0;
#define CHECK(cond, ...)                                     \
    do {                                                     \
        if (cond) ++g_pass, printf("  ok    "), printf(__VA_ARGS__), printf("\n"); \
        else ++g_fail, printf("  FAIL  "), printf(__VA_ARGS__), printf("\n");     \
    } while (0)

static void frame() {
    g_texts.clear();
    g_images = 0;
    g_simTime += 1.0 / 30.0;
    omui::tick(g_simTime, 1.f / 30.f);
    library::tick(g_simTime);
}
static void frames(int n) { for (int i = 0; i < n; ++i) frame(); }
// OBM_TEST_FRAMES=<folder>: the next frame's drawing kept as <folder>/<name>.jsonl (render.py makes a picture of it).
static void capture(const char* name) {
    const char* dir = getenv("OBM_TEST_FRAMES");
    if (!dir) return;
    frames(8);  // the opening fade done
    g_capture = fopen((std::string(dir) + "/" + name + ".jsonl").c_str(), "wb");
    frame();
    if (g_capture) fclose(g_capture);
    g_capture = nullptr;
}
static void key(int vk) {
    ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, FALSE, FALSE);
    frame();
    ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, TRUE, TRUE);
    frame();
}
static void type(const char* s) {
    for (; *s; ++s) key(*s >= 'a' && *s <= 'z' ? *s - 'a' + 'A' : *s == ' ' ? VK_SPACE : *s);
}
static bool drawn(const std::string& t) {
    for (const std::string& s : g_texts)
        if (s.find(t) != std::string::npos) return true;
    return false;
}
static const ui::Menu& page() { return ui::get(ui::currentMenu()); }
static int rowOf(const std::string& label) {
    const ui::Menu& m = page();
    for (size_t i = 0; i < m.items.size(); ++i)
        if (m.items[i].label == label) return int(i);
    return -1;
}
// Select a row of the page shown with Down presses from the top, as a player would.
static bool goTo(const std::string& label) {
    const int r = rowOf(label);
    if (r < 0) return false;
    key(VK_HOME);
    for (int i = 0; i < r; ++i) key(VK_DOWN);
    return ui::selected() == r;
}
static std::string fileText(const std::string& p) {
    FILE* f = fopen(p.c_str(), "rb");
    if (!f) return "";
    std::string s;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof b, f)) > 0) s.append(b, n);
    fclose(f);
    return s;
}
static bool fileExists(const std::string& p) { struct stat st; return stat(p.c_str(), &st) == 0; }

int main() {
    const char* r = getenv("OBM_TEST_ROOT");
    g_root = r ? r : "run/";
    if (g_root.back() != '/') g_root += '/';
    // a mods folder with one outfit already saved
    const std::string lib = g_root + "mods/OutfitBodyManager/library/outfits/";
    if (system(("mkdir -p '" + lib + "' '" + g_root + "mods/OutfitBodyManager/library/bodies'").c_str())) return 2;
    FILE* f = fopen((lib + "beach-day.json").c_str(), "wb");
    fputs("{\"type\":\"outfit\",\"format\":1,\"name\":\"Beach Day\",\"who\":\"lucia\",\"outfit\":\"12510F45,EB888E63\",\"created\":1766000000}\n", f);
    fclose(f);
    const std::string both = g_root + "mods/OutfitBodyManager/library/both/";
    if (system(("mkdir -p '" + both + "'").c_str())) return 2;
    f = fopen((both + "beach-look.json").c_str(), "wb");
    fputs("{\"type\":\"both\",\"format\":1,\"name\":\"Beach Look\",\"who\":\"lucia\",\"outfit\":\"12510F45\","
          "\"shape\":{\"body\":{\"belly\":20},\"size\":100,\"stand\":true},\"created\":1766000000}\n", f);
    fclose(f);
    // 1.1.0: the Wardrobe's old Outfits slots move into My Outfits once; one already there isn't added twice
    f = fopen((g_root + "mods/OutfitBodyManager/outfits.ini").c_str(), "wb");
    fputs("lucia_2=12510F45,EB888E63\n", f);
    fclose(f);
    simGetPadState() = reinterpret_cast<FARPROC>(&fakePadState);

    printf("== start\n");
    omui::loadSettings();
    i18n::load();
    models::load();
    library::init();
    obmTestBuildMenus();
    CHECK(library::count(true) == 1 && library::count(false) == 0, "one outfit, no body types");
    CHECK(library::countBoth() == 1, "one outfit + body set");
    CHECK(fileText(g_root + "mods/OutfitBodyManager/settings.ini").find("slots_moved=1") != std::string::npos,
          "the old Outfits slots were looked at once (the one that's already in My Outfits not added twice)");
    CHECK(omui::look().side == 0, "the menu is on the left by default");

    printf("== opening and closing\n");
    frames(2);
    CHECK(!ui::isOpen(), "closed at the start");
    key(VK_F3);
    CHECK(ui::isOpen() && page().title == "Home", "F3 opens it on the home page");
    goTo("My Outfits");
    capture("1-home");
    frames(6);
    CHECK(drawn("OUTFIT & BODY MANAGER") && drawn("My Outfits") && drawn("Wardrobe") && drawn("Settings"), "home is drawn: brand, My Outfits, Wardrobe, Settings");
    CHECK(g_blocked & VH_BLOCK_PAD_NAV, "while it's open the d-pad, A and B are kept from the game");
    {
        const int before = ui::selected();
        g_padNow.ly = -30000;  // the left stick pushed down: walking
        frames(12);
        g_padNow.ly = 0;
        frames(2);
        CHECK(ui::selected() == before && ui::isOpen(), "the left stick walks: it doesn't move through the menu");
    }
    key(VK_F3);
    frames(6);
    CHECK(!ui::isOpen(), "F3 closes it");
    g_padNow.buttons = 0x0080;  // R3 held
    frames(8);                  // past the moment R3 alone is held back
    CHECK(!ui::isOpen(), "R3 alone does nothing");
    g_padNow.buttons = 0x0080 | 0x0004;  // + d-pad Left
    frame();
    CHECK(ui::isOpen(), "R3 + d-pad Left opens it");
    g_padNow.buttons = 0;
    frames(2);
    g_padNow.buttons = 0x0004;  // d-pad Left alone: moves nothing, doesn't close
    frame();
    g_padNow.buttons = 0;
    frame();
    CHECK(ui::isOpen(), "d-pad Left alone doesn't close it");
    g_padNow.buttons = 0x0080;
    frame();
    g_padNow.buttons = 0x0080 | 0x0004;
    frame();
    g_padNow.buttons = 0;
    frame();
    CHECK(!ui::isOpen(), "R3 + d-pad Left closes it");
    g_padNow.buttons = 0x2000;  // B on a closed menu: nothing
    frame();
    g_padNow.buttons = 0;
    frame();

    printf("== My Outfits: rename and delete\n");
    key(VK_F3);
    CHECK(goTo("My Outfits"), "My Outfits selected");
    key(VK_RETURN);
    CHECK(page().title == "My Outfits" && rowOf("Beach Day") >= 0 && rowOf("Save What I'm Wearing") == 0, "My Outfits lists Beach Day under the save rows");
    frames(3);
    CHECK(drawn("Beach Day") && drawn("Lucia"), "Beach Day drawn, with whose it is");
    goTo("Beach Day");
    capture("2-my-outfits");
    key(VK_RIGHT);
    CHECK(page().title == "Beach Day" && rowOf("Wear") == 0 && rowOf("Delete") >= 0, "Right opens its page: Wear, Rename, Replace, Delete");
    goTo("Rename...");
    key(VK_RETURN);
    frames(2);
    CHECK(ui::textInputActive() && drawn("Rename"), "Rename asks for a name");
    capture("3-rename");
    for (int i = 0; i < 12; ++i) key(VK_BACK);
    type("night out");
    key(VK_RETURN);
    frames(2);
    const std::string renamed = fileText(lib + "beach-day.json");
    CHECK(!ui::textInputActive() && renamed.find("\"night out\"") != std::string::npos && renamed.find("12510F45,EB888E63") != std::string::npos,
          "renamed in its file (same file, outfit kept)");
    CHECK(page().title == "night out", "the page follows the new name");
    goTo("Delete");
    key(VK_RETURN);
    frames(2);
    CHECK(drawn("Delete \"night out\"?") && drawn("undone") && drawn("Cancel"), "Delete asks first (the question wraps on the slimmer panel)");
    capture("4-delete");
    key(VK_RETURN);  // Cancel is selected first
    CHECK(fileExists(lib + "beach-day.json"), "Enter right away cancels: still there");
    key(VK_RETURN);
    key(VK_UP);
    key(VK_RETURN);
    CHECK(!fileExists(lib + "beach-day.json") && page().title == "My Outfits" && library::count(true) == 0, "Delete deletes it and goes back to the list");
    goTo("Save What I'm Wearing");
    key(VK_RETURN);
    frames(2);
    CHECK(library::count(true) == 0 && std::any_of(g_log.begin(), g_log.end(), [](const std::string& s) {
              return s.find("Couldn't read what you're wearing") != std::string::npos;
          }), "saving with no character says why (nothing saved)");
    key(VK_BACK);
    CHECK(page().title == "Home", "Backspace goes back home");

    printf("== My Outfit + Body\n");
    CHECK(goTo("My Outfit + Body"), "My Outfit + Body is on the home page");
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "My Outfit + Body" && rowOf("Save My Outfit + Body") == 0 && rowOf("Beach Look") >= 0,
          "My Outfit + Body lists Beach Look under the save rows");
    goTo("Beach Look");
    key(VK_RIGHT);
    frames(2);
    CHECK(page().title == "Beach Look" && rowOf("Put On") == 0 && rowOf("Replace With My Outfit + Body Now") >= 0,
          "its page: Put On, Rename, Replace, Delete");
    key(VK_BACK);
    goTo("Save My Outfit + Body");
    key(VK_RETURN);
    frames(2);
    CHECK(library::countBoth() == 1 && std::any_of(g_log.begin(), g_log.end(), [](const std::string& s) {
              return s.find("Couldn't read what you're wearing") != std::string::npos;
          }), "saving outfit + body with no character says why (nothing saved)");
    goTo("Beach Look");
    key(VK_RIGHT);
    frames(2);
    goTo("Pin to Top");
    key(VK_RETURN);
    frames(2);
    CHECK(fileText(both + "beach-look.json").find("\"pinned\": true") != std::string::npos && rowOf("Unpin") >= 0,
          "Pin to Top marks it in its file (the app reads it too) and the row turns into Unpin");
    goTo("Duplicate");
    key(VK_RETURN);
    frames(2);
    CHECK(library::countBoth() == 2 && fileText(both + "beach-look-2.json").find("\"Beach Look (2)\"") != std::string::npos,
          "Duplicate makes a copy under the next free name");
    key(VK_BACK);
    frames(2);
    CHECK(rowOf("Beach Look") >= 0 && rowOf("Beach Look") < rowOf("Beach Look (2)"), "the pinned one is listed first");
    capture("4b-pinned");
    key(VK_BACK);
    goTo("Wardrobe");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Face Swap") < 0 && rowOf("Outfits") < 0 && rowOf("Body Shape") < 0, "the Wardrobe is clothes only: no Face Swap, Outfits or Body Shape");
    CHECK(rowOf("Clothing") == 0 && rowOf("Copy Someone's Outfit") == 2 && rowOf("More Options") == int(page().items.size()) - 1 &&
              rowOf("Both Genders") < 0 && rowOf("Stay Undressed") < 0,
          "the Wardrobe is short: Clothing first, Copy Someone's Outfit in it, switches under More Options");
    goTo("Copy Someone's Outfit");
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "Copy Someone's Outfit" && rowOf("Copy Nearest Person") == 0, "Copy Someone's Outfit opens on Copy Nearest Person");
    capture("4c-copy-outfit");
    key(VK_BACK);
    goTo("More Options");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Both Genders") >= 0 && rowOf("Stay Undressed") >= 0 && rowOf("Clothing") < 0, "More Options holds the Wardrobe's other rows");
    key(VK_BACK);
    key(VK_BACK);
    goTo("My Body Types");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Default Lucia") >= 0 && rowOf("Default Jason") >= 0, "My Body Types always has Default Lucia and Default Jason");
    capture("4c-default-bodies");
    key(VK_BACK);
    goTo("Body Shape");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Face Swap") == 0 && rowOf("Body Swap") == 1, "Body Shape starts with Face Swap and Body Swap");
    goTo("Face Swap");
    key(VK_RETURN);
    frames(3);
    CHECK(page().title == "Face Swap" && rowOf("Play as Jason or Lucia") >= 0, "Face Swap opens (no story character here: it says so)");
    capture("4c-face-swap");
    key(VK_BACK);
    key(VK_BACK);

    printf("== the working card and Body Swap's match\n");
    omui::working("Giving Lucia Vicki's face", "Putting on Vicki's face");
    frames(2);
    CHECK(omui::workingShown(), "a change that takes a moment shows the working card");
    capture("4d-working");
    omui::working("");
    frames(1);
    CHECK(!omui::workingShown(), "the working card goes when the change is done");
    bodyshape::simSet(true, 1);  // Lucia
    const std::string before = bodyshape::bodyText();
    bodyshape::PedBody them;
    them.size = 1.0f;
    CHECK(bodyshape::matchBody(them) >= 0 && bodyshape::bodyText().find("size=100") != std::string::npos,
          "a swapped body's shape leaves Lucia's size as it is (a larger size bent the knees)");
    bodyshape::setBodyText(before);
    CHECK(bodyshape::bodyText() == before, "the sliders from before come back");
    bodyshape::simSet(false, 1);

    printf("== every page opens and draws\n");
    std::set<int> seen;
    std::vector<int> queue = {ui::currentMenu()};
    int opened = 0;
    while (!queue.empty()) {
        const int id = queue.back();
        queue.pop_back();
        if (!seen.insert(id).second) continue;
        ui::push(id);
        ++opened;
        frames(2);
        for (const ui::Item& it : ui::get(id).items)
            if (it.type == ui::Type::Link && it.target >= 0) queue.push_back(it.target);
        ui::pop();
    }
    CHECK(opened >= 15, "%d pages opened and drawn", opened);
    CHECK(g_bad == 0, "no drawing call off the screen or not a number (%d of %d)", g_bad, g_draws);
    std::set<std::string> titles;
    for (int id : seen) titles.insert(ui::get(id).title);
    CHECK(titles.count("Wardrobe") && titles.count("Body Shape") && titles.count("Restore Character (Failsafe)") && titles.count("Clothing") &&
              titles.count("Hair & Body") && titles.count("Wearing Now") && titles.count("Character Looks"),
          "the engine's pages are in it: Wardrobe, Clothing, Hair & Body, Wearing Now, Character Looks, Body Shape, Restore Character");

    printf("== settings\n");
    goTo("Settings");
    key(VK_RETURN);
    CHECK(rowOf("Keep My Swaps on Load") == 0 && *faces::keepOnLoad(), "Settings has Keep My Swaps on Load, on by default");
    goTo("Keep My Swaps on Load");
    key(VK_RETURN);
    frames(1);
    CHECK(!*faces::keepOnLoad() && fileText(g_root + "mods/OutfitBodyManager/faces.ini").find("keep_on_load=0") != std::string::npos,
          "turning it off loads the default characters (kept in faces.ini)");
    key(VK_RETURN);
    frames(1);
    CHECK(*faces::keepOnLoad(), "and on again");
    goTo("Appearance");
    key(VK_RETURN);
    goTo("Accent Colour");
    key(VK_RIGHT);
    CHECK(omui::look().accent == 1, "Right changes the accent colour");
    goTo("Menu Side");
    key(VK_RIGHT);
    CHECK(omui::look().side == 1, "the menu moves to the right");
    goTo("Menu Size");
    capture("5-appearance");
    for (int i = 0; i < 40 && fileText(g_root + "mods/OutfitBodyManager/settings.ini").find("menu_side=1") == std::string::npos; ++i) usleep(50000);
    const std::string ini = fileText(g_root + "mods/OutfitBodyManager/settings.ini");
    CHECK(ini.find("accent=1") != std::string::npos && ini.find("menu_side=1") != std::string::npos && ini.find("open_pad_hold=128") != std::string::npos,
          "settings.ini keeps them (and the pad combo: R3 + d-pad Left)");
    frames(6);
    CHECK(g_bad == 0, "the menu on the right draws on the screen too");
    key(VK_ESCAPE);
    goTo("Controls");
    key(VK_RETURN);
    goTo("Pad Combo");
    g_padNow.buttons = 0x0080;
    frame();
    g_padNow.buttons = 0x0080 | 0x0004;
    frame();
    g_padNow.buttons = 0;
    frames(2);
    CHECK(!ui::isOpen(), "R3 + d-pad Left closes it on Controls");
    g_padNow.buttons = 0x0080;
    frame();
    g_padNow.buttons = 0x0080 | 0x0004;
    frames(3);  // d-pad Left still held while it opens
    g_padNow.buttons = 0;
    frames(2);
    CHECK(ui::isOpen() && page().title == "Controls" && omui::keys().padHold == 0x0080 && omui::keys().padPress == 0x0004,
          "reopened on Controls: the d-pad Left that opened it didn't change the Pad Combo row");
    key(VK_ESCAPE);
    key(VK_ESCAPE);
    key(VK_ESCAPE);
    CHECK(!ui::isOpen(), "Esc on the home page closes it");

    printf("== clothing pictures\n");
    {
        // a stand-in frame: a lit street behind, the character a coloured shape in the middle (a top and a face)
        const int W = 320, H = 180;
        std::vector<uint32_t> behind(size_t(W) * H), with;
        for (int y = 0; y < H; ++y)
            for (int x = 0; x < W; ++x) {
                const uint32_t v = uint32_t(60 + (x * 3 + y * 5) % 90);
                behind[size_t(y) * W + x] = 0xFF000000u | v << 16 | (v + 10) << 8 | (v / 2);
            }
        with = behind;
        for (int y = 40; y < 150; ++y)
            for (int x = 140; x < 190; ++x) with[size_t(y) * W + x] = y < 70 ? 0xFFD8A080u : 0xFF2050C0u;
        clothgpu::start();
        clothgpu::ask(clothgpu::Region{0.375f, 0.1f, 0.625f, 0.95f}, true);
        CHECK(clothgpu::stage() == clothgpu::Want, "a picture asked for: the next frame is copied");
        clothgpu::testPresent(with, W, H);
        CHECK(clothgpu::stage() == clothgpu::Holding && clothgpu::copied() == 1, "the frame with the character copied, then held");
        clothgpu::testPresent(with, W, H);  // the character not hidden yet in this one
        clothgpu::testPresent(behind, W, H);
        clothgpu::characterBack();
        clothgpu::testPresent(behind, W, H);
        clothgpu::testPresent(with, W, H);
        CHECK(clothgpu::stage() == clothgpu::Flushing, "two frames after the character is back, the hold ends");
        clothgpu::testPresent(with, W, H);
        int w = 0, h = 0;
        std::vector<std::vector<uint32_t>> got;
        CHECK(clothgpu::take(&w, &h, &got) && w == 80 && h == 153 && got.size() == 5 && clothgpu::stage() == clothgpu::Idle,
              "the copies read back: the region's size, five of them, and ready for the next");
        clothpics::Image a{w, h, got[0]}, out;
        std::vector<clothpics::Image> b;
        for (size_t i = 1; i < got.size(); ++i) b.push_back(clothpics::Image{w, h, got[i]});
        bool cut = false;
        CHECK(clothpics::makePicture(a, b, 96, &out, &cut) && cut && out.w == 96 && out.h == 96, "cut out on black, 96 square");
        CHECK(out.px[0] == 0xFF000000u && out.px[95] == 0xFF000000u && out.px[95 * 96] == 0xFF000000u, "its corners are black");
        const uint32_t mid = out.px[size_t(60) * 96 + 48], top = out.px[size_t(14) * 96 + 48];
        CHECK((mid & 0xFF) > 150 && ((mid >> 16) & 0xFF) < 60 && ((top >> 16) & 0xFF) > 180,
              "the character fills it: the top's blue in the middle, the face above (%08X, %08X)", mid, top);
        bool cut2 = true;
        clothpics::Image plain;
        CHECK(clothpics::makePicture(a, {}, 64, &plain, &cut2) && !cut2 && (plain.px[size_t(32) * 64 + 32] & 0xFFFFFF) != 0,
              "without the hidden frames: the region as it was, not black");
        const std::string png = clothpics::pngBytes(out);
        FILE* pf = fopen((g_root + "picture.png").c_str(), "wb");
        fwrite(png.data(), 1, png.size(), pf);
        fclose(pf);
        pf = fopen((g_root + "picture.rgb").c_str(), "wb");
        for (uint32_t p : out.px) fputc(int((p >> 16) & 255), pf), fputc(int((p >> 8) & 255), pf), fputc(int(p & 255), pf);
        fclose(pf);
        CHECK(png.size() > 100 && png.size() < 96 * 96 * 3 && png.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0,
              "a PNG, smaller than the raw pixels (%zu bytes; run.sh decodes it)", png.size());
        // an abort while held: thrown away, back to Idle
        clothgpu::ask(clothgpu::Region{0.375f, 0.1f, 0.625f, 0.95f}, true);
        clothgpu::testPresent(with, W, H);
        clothgpu::abort();
        clothgpu::testPresent(behind, W, H);
        clothgpu::testPresent(behind, W, H);
        CHECK(clothgpu::stage() == clothgpu::Idle, "a picture given up halfway is thrown away");
        // the card beside the menu, for a row that stands for a thing
        simVhExports()["drawImage"] = reinterpret_cast<FARPROC>(&fakeDrawImage);
        clothpics::init();
        static int tex = -1;
        ui::cardFor("testpic", [](const std::string& id, ui::Card* c) {
            c->tex = tex, c->note = "No picture yet for " + id;
            return true;
        });
        const int pg = ui::create("Picture Test");
        ui::get(pg).rebuild = [](ui::Menu& m) {
            m.action("Blue Top", "A test row.", [] {}).thing("testpic", "ABC");
            m.action("No Picture Row", "A row with no thing.", [] {});
        };
        key(VK_F3);
        ui::push(pg);
        frames(10);
        CHECK(drawn("No picture yet for ABC") && drawn("Blue Top") && g_bad == 0, "the card shows beside the menu, with why there's no picture");
        tex = 3;
        frames(2);
        CHECK(g_images == 1 && g_bad == 0, "and the picture once there is one");
        key(VK_DOWN);
        frames(2);
        CHECK(g_images == 0 && !drawn("No picture yet"), "no card for a row that isn't a thing");
        float u0 = 0, u1 = 0;
        const bool left = omui::look().side == 0;  // the settings test above put it on the right
        CHECK(omui::screenUsed(&u0, &u1) && (left ? u0 < 0.05f && u1 > 0.3f && u1 < 0.5f : u0 > 0.5f && u0 < 0.7f && u1 > 0.95f),
              "the menu and its card keep to their side (%.2f..%.2f), clear of the middle", u0, u1);
        key(VK_ESCAPE);
        key(VK_ESCAPE);
        frames(4);
        if (ui::isOpen()) key(VK_F3);
        CHECK(!ui::isOpen(), "closed again");
    }

    printf("== live edits from the app\n");
    {
        const std::string live = g_root + "mods/OutfitBodyManager/live/";
        auto put = [&](const std::string& t) {
            FILE* lf = fopen((live + "edit.json").c_str(), "wb");
            fputs(t.c_str(), lf);
            fclose(lf);
            for (int i = 0; i < 20; ++i) g_simTime += 0.05, library::tick(g_simTime);
        };
        CHECK(fileExists(live), "the live folder is there for the app");
        bodyshape::simSet(true, 1);  // Lucia
        put("{\"seq\":1,\"op\":\"set\",\"who\":\"lucia\",\"shape\":{\"body\":{\"hip_width\":40,\"butt_size\":25},\"size\":104,\"face\":{\"jaw_w\":-30}}}");
        std::string res = fileText(live + "result.json");
        CHECK(res.find("\"seq\":1") != std::string::npos && res.find("\"ok\":true") != std::string::npos, "a shape from the app is set on her (%s)", res.c_str());
        put("{\"seq\":2,\"op\":\"get\",\"who\":\"\"}");
        res = fileText(live + "result.json");
        CHECK(res.find("\"seq\":2") != std::string::npos && res.find("\"hip_width\":40") != std::string::npos && res.find("\"jaw_w\":-30") != std::string::npos &&
                  res.find("\"who\":\"lucia\"") != std::string::npos,
              "and read back: what's on now goes to the app");
        put("{\"seq\":2,\"op\":\"set\",\"who\":\"lucia\",\"shape\":{\"size\":200}}");
        CHECK(fileText(live + "result.json").find("\"seq\":2") != std::string::npos, "the same number again does nothing");
        put("{\"seq\":3,\"op\":\"set\",\"who\":\"mandy\",\"shape\":{}}");
        CHECK(fileText(live + "result.json").find("jason or lucia") != std::string::npos, "only Jason or Lucia");
        bodyshape::simSet(false, 1);
        put("{\"seq\":4,\"op\":\"set\",\"who\":\"\",\"shape\":{\"size\":110}}");
        res = fileText(live + "result.json");
        CHECK(res.find("\"ok\":false") != std::string::npos && res.find("not playing") != std::string::npos, "no story character: it says why (%s)", res.c_str());
    }

    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
