// SolaceVI - the in-game menu run on Linux against a stand-in ViceHook and game (no game, no Windows).
//
// What it checks: the menu builds (home, SP Characters, SP Outfits, the engine's Wardrobe, Body Shape and Restore
// Character pages, Settings); every page reachable from home opens and draws without a crash or a bad coordinate,
// though the game answers nothing; the open key (F3) and pad combo (R3 + d-pad Left) open and close it; a saved outfit
// is listed; an outfit is renamed and deleted through the menu (typing, the yes / no card); a save with no
// character says why instead of crashing; a setting is saved to settings.ini.
// What it can't check: anything the real game does (outfits put on, body shapes held, what the menu looks like).
//
// Build and run: tests/menu/run.sh
#include "svi_engine.h"
#include "fornow.h"
#include "cost.h"
#include "library.h"
#include "carry.h"
#include "lang.h"
#include "lang_text.h"
#include "faces.h"
#include "omui.h"
#include "emotes.h"
#include "newmenu.h"
#include "clothesfit.h"
#include "standing.h"
#include "friend.h"
namespace pal { extern std::function<std::vector<Ped>()> simNear; }

#include <chrono>
#include <array>
#include <cmath>
#include <filesystem>
#include <cstdlib>
#include <regex>
#include <set>
#include <dirent.h>
#include <sys/stat.h>
#include <dirent.h>

void sviTestBuildMenus();  // main.cpp (SVI_TEST)

// ---- The stand-in game's clock, files and module (what the stand-in windows.h asks for) --------------------------------
double g_simTime = 100.0;
static std::string g_root;
std::string simPath(const wchar_t* w) {
    std::string s;
    for (; *w; ++w) s += (*w == L'\\') ? '/' : char(*w);
    return s;
}
DWORD GetModuleFileNameW(HMODULE, wchar_t* b, DWORD) {
    const std::string p = g_root + "mods/SolaceVI.asi";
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

void* simNamedMemory(const wchar_t* name, size_t size) {
    static std::map<std::wstring, std::vector<char>> all;
    std::vector<char>& m = all[name];
    if (m.size() < size) m.resize(size);
    return m.data();
}

// ---- The stand-in ViceHook ---------------------------------------------------------------------------------------------
static int g_draws = 0, g_bad = 0;
static float g_lowest = 0;  // how far down the screen anything was drawn
static const float g_screenH = getenv("SVI_TEST_HEIGHT") ? float(atoi(getenv("SVI_TEST_HEIGHT"))) : 1080.f;
static float g_smallest = 1e9f;  // the smallest letters, in pixels

static bool g_oneEach = false;  // a piece put on takes the place of the one of its kind
static bool g_gameRule = false;  // and of the ones that cover the same part of the body
static std::map<uint32_t, uint32_t> g_brings;  // a piece that comes on with another one
static FILE* g_capture = nullptr;  // SVI_TEST_FRAMES: this frame's drawing, one JSON line a call (tests/menu/render.py)
static std::string jsonText(const char* s) {
    std::string o = "\"";
    for (; s && *s; ++s) {
        if (*s == '"' || *s == '\\') o += '\\';
        if (*s == '\n') o += "\\n";
        else o += *s;
    }
    return o + "\"";
}
static std::vector<std::string> g_texts;  // every text drawn this frame
static std::map<std::string, float> g_textX;  // and where each was drawn last, across
struct Drawn { std::string text; float x, y, w, size; };
static std::vector<Drawn> g_drawn;        // ... and where: x, y its top left, all of the window
static void checkXY(float x, float y, float w = 0, float h = 0) {
    ++g_draws;
    if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(w) || !std::isfinite(h) || x < -0.05f || y < -0.05f ||
        x + w > 1.05f || y + h > 1.05f || w < 0 || h < 0)
        ++g_bad;
    g_lowest = std::max(g_lowest, y + h);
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
    g_smallest = std::min(g_smallest, size * g_screenH);
    g_texts.push_back(s ? s : ""), g_textX[g_texts.back()] = x;
    const float w = getTextWidthFont(s, size, font);
    g_drawn.push_back({s ? s : "", align == 1 ? x - w / 2 : align == 2 ? x - w : x, y, w, size});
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
#include "newmenu_look.inc"
float getTextWidthFont(const char* s, float size, int font) {
    size = std::max(size, 6.f / g_screenH);  // ViceHook draws no letters under 6 pixels
    if (font >= 100) return ownWidth(font - 100, s) * size * (1080.f / 1920.f);  // 2.0.0: the new menu's own lettering
    return float(strlen(s)) * size * 0.5f * (1080.f / 1920.f);
}
float getTextWidth(const char* s, float size) { return getTextWidthFont(s, size, 0); }
static VhMouse g_mouse{};
BOOL getMouseState(VhMouse* m) { *m = g_mouse; m->size = sizeof *m; return TRUE; }
int keyToText(DWORD vk, char* out, int cap) {
    char c = 0;
    if (vk >= 'A' && vk <= 'Z') c = char(vk - 'A' + 'a');
    else if (vk >= '0' && vk <= '9') c = char(vk);
    else if (vk == VK_SPACE) c = ' ';
    else if (vk == 0xBD) c = '-';  // VK_OEM_MINUS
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
int getPluginInfo(int, char* name, int cap, uint32_t*) { snprintf(name, size_t(cap), "SolaceVI.asi"); return 21; }
void keyboardHandlerRegister(KeyboardHandler) {}
void keyboardHandlerUnregister(KeyboardHandler) {}
static std::vector<std::string> g_log;
static std::function<void(const char*)> g_onLog;  // a test's own moment in the middle of a job
static std::vector<std::string> g_logged;  // 1.4.1: every line of the log, notices included, since a test last emptied it
static int logged(const char* t) { int n = 0; for (const std::string& l : g_logged) n += l.find(t) != std::string::npos; return n; }
void logLine(const char* s) {
    g_logged.push_back(s);
    if (g_onLog) g_onLog(s);
    g_log.push_back(s);
    if (getenv("SVI_TEST_LOG")) printf("    log: %s\n", s);
}
static uint64_t g_ret[16];
// 1.3.8: a stand-in for the parts of the game the held-outfit lock needs (Nate's setup with only our mod). Off unless a test
// turns it on: then ped {0x1234, 0} is Lucia, the game keeps one held outfit for her, a piece put on her becomes that held
// outfit, and while one is held any piece outside it is refused (as his logs show).
static bool g_fakeMe = false;  // 1.3.9: ... and the player is her
static bool g_fakeGame = false, g_fakeLock = false;
static std::map<uint64_t, uint64_t> g_fakeHeld;  // character hash -> held outfit
static std::set<uint32_t> g_fakeWorn;
static int g_fakeRefused = 0;
static uint64_t g_wearer = 0;  // 1.4.1: the ped simLook stands for, when that isn't the lead's (ZexM's own player)
static int g_onOthers = 0;     // pieces put on any other ped
static uint32_t g_fakeLastHi = 0;  // the second half of the last key put on (its gender)
static bool g_fakeStuck = false;  // 1.4.1: she takes nothing at all, what's on her neither, until she's built afresh
static std::set<uint32_t> g_fakeNever;  // 1.3.9: pieces the game refuses on her body
// 1.3.9, loading a save: other peds too (the hidden ones a look is read off), and Lucia built afresh from the story record
static bool g_crowd = false;
static uint64_t g_playerNow = 0x1234, g_nextPed = 0x9000;
static bool g_luciaIn = true;
static std::function<void(uint64_t, uint64_t)> g_onSwitch;  // 2.0.0 beta 5: control goes from one ped to another
static std::set<uint64_t> g_men;  // models that are men
static uint64_t g_deadPed = 0;
static std::map<uint64_t, uint64_t> g_peds;  // ped -> model
static int g_pedsMade = 0, g_respawns = 0;
static uint64_t g_street = 0;  // 1.3.9: someone in the street, next to you
static std::function<void()> g_onRespawn;
static bool g_newEach = false;      // 2.0.3: built afresh she's another ped to the game, and the one before is gone
static uint64_t g_herTurn = 0;     // which of them she is now
static uint64_t g_otherHash = 0, g_otherModel = 0;  // 2.0.0 beta 8: the other lead, ped 0x1235 (0: the game has none, as before)
static bool g_otherIn = false;                      // in the world, not parked
static std::map<uint64_t, int> g_alpha;              // peds made see-through
static uint64_t g_going = 0;                         // a ped the game is taking away right now: nobody should ask anything of it
static int g_goingTouched = 0;
static std::set<uint64_t> g_unseen;                 // peds that aren't shown
static int g_otherSpawns = 0;
static uint64_t g_leadHash = 0xD058819Fu, g_leadModel = 0x6B13B6B43F959856ull;  // 1.3.9: ped 0x1234 is Lucia, or Jason
static std::function<void()> g_onTime;  // 1.3.9: what goes on in the game while the clock runs, also in the middle of a job
static std::map<uint64_t, Vector3> g_where;  // 1.3.9: where each ped is (0, 0, 0 until it's put somewhere)
// 1.3.9: a story character's inventory: a root, the two characters under it, each with a wardrobe of pieces
struct InvItem { uint64_t id, parent; uint32_t item; bool worn; };
static std::vector<InvItem> g_inventory;
static int g_invAsked = 0;  // records read
static bool invRecord(uint64_t id, uint8_t* out) {
    for (const InvItem& x : g_inventory) {
        if (x.id != id) continue;
        ++g_invAsked;
        memset(out, 0, 128);
        const uint32_t kids = uint32_t(std::count_if(g_inventory.begin(), g_inventory.end(), [id](const InvItem& y) { return y.parent == id; }));
        memcpy(out, &x.id, 8), memcpy(out + 0x10, &x.item, 4), memcpy(out + 0x14, &x.parent, 8), out[0x28] = x.worn, memcpy(out + 0x38, &kids, 4);
        return true;
    }
    return false;
}
static int g_put = 0;                        // times one was put somewhere
static uint32_t g_saveWaits = 0;             // a save of the game's waits to be let go (holdGameSaves' answer)
static int g_saveRuns = 0;
#include "director.h"
namespace library { void testTwo(bool files); void testForget(); }
namespace faces { void pieceTakenOff(const Ped& p, uint32_t item); void testWhole(uint64_t model);
void testAgain(); std::string lastPedName(); void bePedAgain(); void testBack(int k); void testPart(int k, uint64_t model); void testTake(uint64_t model, const std::string& what, const Ped* live); }
static bool g_inCar = false, g_inAir = false;  // 1.3.9: driving; falling
static bool g_fadedOut = false;  // the screen is black: a load, a sleep
static uint32_t fakeHoldSaves(uint32_t) { return g_saveWaits; }
static int fakeSaveRunning() { return g_saveRuns; }
static std::map<uint32_t, uint32_t> g_fakeCat;  // 1.3.9: an item's category, so a piece put on shows in the simulator's look
namespace jobs { int runPosted(); }
namespace weatherfix { extern int simMission; }
namespace pads { extern uint32_t g_simGuardHide; }
namespace director { void putLeadSizes(const std::string& text); std::string leadSizesText(); }
namespace hairfollow { void testReset(bool files); bool testKeeps(uint32_t style); uint32_t testSetOf(uint32_t colour); }
namespace walkstyle { extern std::function<uint32_t(uint64_t, uint32_t*)> simSet; extern uint32_t simWant, simUse; extern bool simAgain, simBusy; void testReset(bool files); }
namespace haircolour { extern std::function<bool(const Ped&, std::vector<uint32_t>*, uint32_t)> simFriendSets; extern std::function<bool(std::vector<uint32_t>*)> simGameSets; extern uint32_t simDrawn; void testSets(const std::vector<uint32_t>& names); }
namespace bodyshape { void testOwnSize(int who, float own); std::string testEvery(int w, float add); std::vector<uint32_t> testControls(const std::vector<std::string>& keys); float testHold(float want, double seconds, const std::function<float(double)>& theirs, int* writes, std::string* said); }
namespace kits { extern std::map<uint32_t, std::vector<std::pair<uint32_t, uint32_t>>> simKits; extern std::map<uint32_t, uint32_t> simWorn; }
namespace wearlook { void testReset(); }
static bool g_versions = false;  // 2.0.0 beta 4.1: the game remembers which version of a piece it was given
namespace looks { extern uint64_t simLastDonor; extern int simRefusals; extern bool simOn; extern std::map<uint64_t, int> simLooks; extern std::map<uint64_t, std::vector<int>> simIn; extern std::function<void(const Ped&, int)> simDress; }
namespace wardrobe { bool testWearingNow(std::vector<std::string>* rows, const std::string& select); extern std::function<std::vector<uint32_t>()> simWardrobe; extern bool simKeeps, simKitsSlow; extern std::string simCurrent; std::vector<std::pair<uint32_t, std::string>> testRows();  std::vector<uint32_t> testShopHair(); bool testCatalogColour(uint32_t item); int testFit(const Ped& p, uint32_t item); void testFitForget(); void testPicked(const Ped& p, uint32_t item, bool cloth); bool testWear(const Ped& p, uint32_t item); std::vector<std::string> testUnlisted(const Ped& p, int* bodyParts); bool testTakeOff(const Ped& p, uint32_t item, uint32_t cat); 
                     void testPeople(std::vector<std::vector<std::string>>* rows); std::vector<uint64_t> testPinsOf(uint32_t item); std::vector<uint64_t> testLikely(uint32_t item); void testPickExtra(uint32_t item, uint32_t pack); void testForget(); int testExtraCount(int kind); bool testListed(uint32_t id); void testWearExtraStory(uint32_t item, uint32_t pack); std::set<uint32_t> nobodys(); bool testPinsSorted(); int testPeopleKept(const std::function<void()>& build, uint32_t id, bool on); void testBothGenders(bool on); void testForgetKits(); bool testIsCatalog(uint32_t item); }  // 1.3.9
namespace metaped { extern std::map<uint32_t, int> simLods; extern int simBuildLods; extern std::map<uint32_t, uint32_t> simVariants; extern std::set<uint32_t> simUnregistered, simStrict; extern int simGender; extern uint64_t simMark, simObject; extern std::function<bool(uint32_t)> simRemoveLate; }
namespace wardrobe {
std::vector<std::array<uint32_t, 3>> testVersions();
std::string testSaved(const Ped& p);
std::vector<metaped::Worn> testRead(const std::string& tokens);
bool testExactly(const Ped& p, const std::vector<metaped::Worn>& want, std::vector<metaped::Worn>* left);
void testForgetWorked();
}
namespace metaped { extern std::set<uint32_t> simNoLoad; extern std::set<std::pair<uint64_t, uint32_t>> simFailed; }
namespace outside { void testReset(); size_t testLearned(int w); }
namespace looks { extern std::set<uint64_t> simPinned; extern std::function<void(uint64_t)> simPin; }
namespace metaped { extern std::function<bool(const Ped&, std::vector<Component>*)> simLookOf; extern std::set<uint32_t> simKeyless; extern std::map<uint32_t, int> simRequests; extern std::set<uint32_t> simOtherBody, simAbsent; extern int simRebuilds, simLoadRequests; extern std::set<uint32_t> simNoKey; extern std::vector<uint32_t> simLook; extern std::vector<uint64_t> simDefs; extern std::function<bool(const Ped&)> simRebuild, simRebuildOther; }
namespace metaped { struct SimBody { std::vector<uint32_t> cats; std::vector<uint64_t> defs; }; extern std::map<uint64_t, SimBody> simBodies; }
static uint64_t g_nid = 0;
static std::vector<uint64_t> g_args;
void nativeInit(uint64_t id) { memset(g_ret, 0, sizeof g_ret); g_nid = id; g_args.clear(); }
void nativePush64(uint64_t v) { g_args.push_back(v); }
static std::function<void(uint64_t, const std::vector<uint64_t>&)> g_onNative;  // 2.0.0 beta 4: every native asked for
static std::function<bool(uint64_t, const std::vector<uint64_t>&, uint64_t*)> g_answer;  // 2.0.0 beta 29: a test's own answers, before the stand-in's
uint64_t* nativeCall() {
    if (g_onNative) g_onNative(g_nid, g_args);
    if (g_answer && g_answer(g_nid, g_args, g_ret)) return g_ret;
    if (!g_inventory.empty()) {
        auto ptr = [](size_t i) { return reinterpret_cast<uint8_t*>(g_args[i]); };
        if (g_nid == 0x5C09919CEC2DCB5Dull) return g_ret[0] = 7, g_ret;                                   // GET_INVENTORY_ID_FROM_PED
        if (g_nid == 0xE7A37576779202C1ull) {                                                             // a wardrobe's id
            for (const InvItem& x : g_inventory) if (x.item == 0x350BCC77u) { memcpy(ptr(4), &x.id, 8); g_ret[0] = 1; break; }
            return g_ret;
        }
        uint64_t id = 0;
        if (g_nid == 0x7AD89F2F8CBCEE1Dull) {                                                             // a piece put on or off (its worn mark)
            memcpy(&id, ptr(1), 8);
            for (InvItem& x : g_inventory) if (x.id == id) x.worn = g_args[2] != 0;
            return g_ret;
        }
        if (g_nid == 0x3B546F7668FF1710ull) return memcpy(&id, ptr(1), 8), g_ret[0] = invRecord(id, ptr(2)), g_ret;
        if (g_nid == 0xD4C7C4BB3265B7A0ull) {
            memcpy(&id, ptr(1), 8);
            int64_t at = int64_t(int32_t(g_args[2]));
            for (const InvItem& x : g_inventory) if (x.parent == id && at-- == 0) { g_ret[0] = invRecord(x.id, ptr(3)); break; }
            return g_ret;
        }
    }
    if (!g_fakeGame) return g_ret;
    const uint64_t kLuciaHash = g_leadHash, kPed = 0x1234;
    auto arg = [](size_t i) { return i < g_args.size() ? g_args[i] : 0ull; };
    if (g_going && arg(0) == g_going && g_nid != 0xD1F0E9882BD42914ull) ++g_goingTouched;
    if (g_nid == 0x20D007B80AB8D37Full) return g_ret[0] = g_fadedOut, g_ret;  // IS_SCREEN_FADED_OUT
    if (g_deadPed && g_nid == 0x18AFB44582A4E077ull) return g_ret[0] = arg(0) == g_deadPed, g_ret;
    if (g_nid == 0xE2DA35F466854298ull) return g_ret[0] = g_inCar, g_ret;  // IS_PED_IN_ANY_VEHICLE
    if (g_nid == 0xB68DFF497791C813ull) return g_ret[0] = g_inAir, g_ret;  // IS_ENTITY_IN_AIR
    if (g_crowd && g_nid == 0x37B27ED0E86B4B03ull) return (arg(2) & 0xFF) ? void(g_unseen.erase(arg(0))) : void(g_unseen.insert(arg(0))), g_ret;  // SET_ENTITY_VISIBLE
    if (g_crowd && g_nid == 0x805BFB3500369134ull && g_otherHash) return g_ret[0] = !g_unseen.count(arg(0)), g_ret;                                  // IS_ENTITY_VISIBLE
    if (g_crowd && g_nid == 0xE2618458F20896D4ull) return g_alpha[arg(0)] = int(arg(2)), g_ret;  // SET_ENTITY_ALPHA
    if (g_crowd && g_otherHash) {
        constexpr uint64_t kOther = 0x1235;
        switch (g_nid) {
            case 0x6DEF2C9A2589560Cull: if (arg(0) == kOther) return g_ret[0] = g_otherModel, g_ret; break;
            case 0xD1F0E9882BD42914ull: if (arg(0) == kOther) return g_ret[0] = g_otherIn, g_ret; break;
            case 0xD225B15A307E896Eull: if (arg(0) == kOther) return g_ret[0] = 1, g_ret; break;
            case 0x9351E011CE38F58Eull: if (arg(0) == g_otherHash) return g_ret[0] = g_otherIn ? kOther : 0, g_ret; break;
            case 0x8B7745B99260A055ull: if (arg(0) == kOther) return g_ret[0] = g_men.count(g_otherModel), g_ret; break;
            case 0x093C2D7884DFB077ull: if (arg(0) == g_otherHash) return g_otherIn = false, g_ret; break;
            case 0x88668B8DF3523C56ull: if (arg(0) == g_otherHash) return g_otherSpawns += !g_otherIn, g_otherIn = true, g_ret; break;
            case 0x53E25C7ADC65CCAEull: memcpy(&g_where[arg(0)], &g_args[2], sizeof(Vector3)); return g_ret;  // SET_ENTITY_COORDS_NO_OFFSET
            default: break;
        }
    }
    if (g_crowd) switch (g_nid) {
        case 0x6471F11FF69D8A77ull: g_ret[0] = g_playerNow, g_ret[1] = g_playerNow == kPed ? g_herTurn : 0; return g_ret;                                            // PLAYER_PED_ID
        case 0x6DEF2C9A2589560Cull: g_ret[0] = arg(0) == kPed ? g_leadModel : g_peds.count(arg(0)) ? g_peds[arg(0)] : 0; return g_ret;
        case 0xD1F0E9882BD42914ull: g_ret[0] = (arg(0) == kPed && arg(1) == g_herTurn && g_luciaIn) || g_peds.count(arg(0)); return g_ret;  // DOES_ENTITY_EXIST
        case 0x58807E9B3CC54789ull:                                                                                   // GET_CLOSEST_PED
            if (g_street) *reinterpret_cast<uint64_t*>(g_args[g_args.size() - 5]) = g_street, g_ret[0] = 1;
            return g_ret;
        case 0xD225B15A307E896Eull: g_ret[0] = arg(0) == kPed || g_peds.count(arg(0)); return g_ret;                  // IS_ENTITY_A_PED
        case 0x273014C35F437051ull: case 0x622A2E49ED7C4747ull: g_ret[0] = 1; return g_ret;                          // ready to render; a model loaded
        case 0x066C9A3A33F10EBFull: case 0x42E65B68B32C7387ull:                                                      // DELETE_PED, DELETE_ENTITY
            if (arg(0)) g_peds.erase(*reinterpret_cast<uint64_t*>(arg(0)));
            return g_ret;
        case 0xB7CB1BED799F158Eull: return g_ret[0] = 1, g_ret;  // IS_GAMEPLAY_CAM_RENDERING
        case 0x6C660BB25792A0F9ull: memcpy(g_ret, &g_where[arg(0)], sizeof(Vector3)); return g_ret;                  // GET_ENTITY_COORDS
        case 0xF9F5FD94F97BC258ull: ++g_put; memcpy(&g_where[arg(0)], &g_args[2], sizeof(Vector3)); return g_ret;     // SET_ENTITY_COORDS
        case 0x9351E011CE38F58Eull: g_ret[0] = arg(0) == kLuciaHash && g_luciaIn ? kPed : 0, g_ret[1] = g_ret[0] ? g_herTurn : 0; return g_ret;            // _GET_PERSCHAR_PED_INDEX
        case 0x8B7745B99260A055ull: g_ret[0] = g_men.count(arg(0) == kPed ? g_leadModel : g_peds.count(arg(0)) ? g_peds[arg(0)] : 0); return g_ret;  // IS_PED_MALE
        case 0x0AB768C90340657Cull: { const uint64_t was = g_playerNow; g_playerNow = arg(1); if (g_onSwitch) g_onSwitch(was, arg(1)); g_ret[0] = 1; return g_ret; }                                 // CHANGE_PLAYER_PED
        case 0x093C2D7884DFB077ull: g_luciaIn = false; return g_ret;                                                  // _FORCE_DESPAWN_PERSCHAR
        case 0x88668B8DF3523C56ull:                                                                                   // _FORCE_SPAWN_PERSCHAR
            if (!g_luciaIn) { g_luciaIn = true, g_fakeStuck = false, ++g_respawns, g_herTurn += g_newEach; if (g_onRespawn) g_onRespawn(); }
            return g_ret;
        case 0x9A7C26AEB0891C98ull: g_ret[0] = arg(0); return g_ret;                                                  // _CREATE_PERSISTENT_CHARACTER
        case 0x6ECCAA0C7FF20C03ull: g_ret[0] = 1; return g_ret;                                                       // _IS_PERSISTENT_CHARACTER_VALID
        default: break;
    }
    switch (g_nid) {
        case 0x6471F11FF69D8A77ull: g_ret[0] = g_fakeMe ? kPed : 0; break;                  // PLAYER_PED_ID
        case 0x6DEF2C9A2589560Cull: g_ret[0] = g_fakeMe && arg(0) == kPed ? 0x6B13B6B43F959856ull : 0; break;  // GET_ENTITY_MODEL: her own body
        case 0xD1F0E9882BD42914ull: g_ret[0] = arg(0) == kPed; break;                       // DOES_ENTITY_EXIST
        case 0xCFF4391AEED220A9ull: g_ret[0] = arg(0); break;                               // VI_GET_PERSISTENT_CHARACTER: the hash itself
        case 0x9351E011CE38F58Eull: g_ret[0] = arg(0) == kLuciaHash ? kPed : 0; break;      // _GET_PERSCHAR_PED_INDEX
        case 0x8213FCAC2369AA2Bull: g_ret[0] = g_fakeHeld[arg(0)]; break;                   // _GET_PERSCHAR_OUTFIT
        case 0x12E2F421D207632Dull: g_fakeHeld[arg(0)] = arg(1); break;                      // _SET_PERSCHAR_OUTFIT
        case 0x33E80177B03DA5B6ull: {                                                       // a piece on a ped (by key)
            const uint32_t item = uint32_t(arg(2));
            if (const auto v = metaped::simVariants.find(item); v != metaped::simVariants.end() && v->second != uint32_t(arg(2) >> 32)) break;  // no such variant
            if (metaped::simNoLoad.count(item) || metaped::simAbsent.count(item)) break;  // not in memory
            g_fakeLastHi = uint32_t(arg(3));
            if (const auto own = metaped::simBodies.find(arg(0)); own != metaped::simBodies.end()) {  // a ped with a body of its own
                const auto c = g_fakeCat.find(item);
                if (c == g_fakeCat.end()) break;
                if (std::find(own->second.defs.begin(), own->second.defs.end(), uint64_t(item)) == own->second.defs.end()) own->second.cats.push_back(c->second), own->second.defs.push_back(item);
                g_ret[0] = 1;
                break;
            }
            if (arg(0) != (g_wearer ? g_wearer : kPed)) { ++g_onOthers; break; }
            uint64_t& held = g_fakeHeld[kLuciaHash];
            if ((g_fakeLock && held && held != item) || g_fakeStuck || g_fakeNever.count(item)) { ++g_fakeRefused; break; }
            if (g_fakeLock) held = item;  // the piece put on becomes the outfit the game holds for her
            g_fakeWorn.insert(item);
            if (g_versions) kits::simWorn[item] = uint32_t(arg(2) >> 32) ? uint32_t(arg(2) >> 32) : 0x44E21C90u;
            if (metaped::simOn) metaped::simLods[item] = int((g_fakeLastHi >> 16) & 0x0F);
            if (const auto c = g_fakeCat.find(item); c != g_fakeCat.end() && metaped::simOn) {
                if (c->second == 0x864B03AEu)  // hair going on takes a headband off (Nate's log, 23 Dec 03:27:20)
                    for (size_t i = metaped::simLook.size(); i-- > 0;)
                        if (metaped::simLook[i] == 0x5438003Cu) metaped::simLook.erase(metaped::simLook.begin() + i), metaped::simDefs.erase(metaped::simDefs.begin() + i);
                if (c->second == 0x83BC550Au)  // one hair colour: a new one takes the old one's place (the same log, 03:27:51: 30 -> 30)
                    for (size_t i = metaped::simLook.size(); i-- > 0;)
                        if (metaped::simLook[i] == c->second && metaped::simDefs[i] != item) metaped::simLook.erase(metaped::simLook.begin() + i), metaped::simDefs.erase(metaped::simDefs.begin() + i);
                if (g_oneEach && c->second != 0x0D1F1B4Du)  // as the game has it: one piece of a kind (preview_tests.inc)
                    for (size_t i = metaped::simLook.size(); i-- > 0;)
                        if (metaped::simLook[i] == c->second && metaped::simDefs[i] != item) metaped::simLook.erase(metaped::simLook.begin() + i), metaped::simDefs.erase(metaped::simDefs.begin() + i);
                if (g_gameRule) {  // what covers the same part of the body comes off for it, unless another mod has switched that off (fornow_tests.inc)
                    const auto part = [](uint32_t it, uint32_t cat) { metaped::Worn w; w.item = it, w.cat = cat; return wardrobe::covering(w); };
                    for (size_t i = metaped::simLook.size(); i-- > 0;)
                        if (uint32_t(metaped::simDefs[i]) != item && (part(uint32_t(metaped::simDefs[i]), metaped::simLook[i]) & part(item, c->second))) metaped::simLook.erase(metaped::simLook.begin() + i), metaped::simDefs.erase(metaped::simDefs.begin() + i);
                }
                bool there = false;
                for (uint64_t d : metaped::simDefs) there |= uint32_t(d) == item;
                if (!there) metaped::simLook.push_back(c->second), metaped::simDefs.push_back(item);
                if (const auto with = g_brings.find(item); with != g_brings.end() && !there) metaped::simLook.push_back(g_fakeCat[with->second]), metaped::simDefs.push_back(with->second);
            }
            g_ret[0] = 1;
            break;
        }
        default: break;
    }
    return g_ret;
}
// (none, but the game's calls for a companion: friend_tests.inc)
BOOL nativeExists(uint64_t id) { return id == 0xC753288C9B024633ull || id == 0xF3043095112DFF9Full || id == 0xAB7822DC01A10F2Dull || id == 0xBF113FA5B6CEF325ull || id == 0x5729033625EDA6F2ull || id == 0x11826210DD9800F0ull || id == 0xDA47D31E9BE29968ull ||
                                              id == 0xAE3B9966F92561B0ull || id == 0x1D6795A831C2BBC8ull || id == 0x4FC294013F87E677ull; }
void scriptRegister(HMODULE, void (*)()) {}
void scriptUnregister(HMODULE) {}
static bool g_waitAdvances = false;  // 1.3.9: worker code called straight from a test: its waits move the clock on
void scriptWait(DWORD ms) {
    if (!g_waitAdvances) return;
    g_simTime += (ms ? ms : 1) / 1000.0;
    if (g_onTime) g_onTime();
}
BOOL spawnObject(uint64_t, Vector3, Object*) { return FALSE; }
BOOL spawnPed(uint64_t model, Vector3, float, Ped* out) {
    if (!g_crowd) return FALSE;
    g_simTime += 0.15;  // about what one takes in Nate's log (24 Dec, 22:11:02 on)
    ++g_pedsMade;
    out->a = g_nextPed++;
    g_peds[out->a] = model;
    return TRUE;
}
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
    g_texts.clear(), g_drawn.clear();
    g_simTime += 1.0 / 30.0;
    omui::tick(g_simTime, 1.f / 30.f);
    library::tick(g_simTime);
}
static void frames(int n) { for (int i = 0; i < n; ++i) frame(); }
// As if ZexM ran the game, with its own page or row to try there (2.0.0 beta 34: its rows are only there).
static void inZexm(const std::function<void()>& fn) {
    session::Link game, server;
    game.lp = server.rp = 50123, game.rp = server.lp = 30120, game.pid = 1, server.pid = 77;
    session::testReset(), session::testEngine(true, {game, server}), session::start(), session::tick(g_simTime);
    CHECK(session::on(), "in ZexM");
    fn();
    session::testReset(), session::start();
}
// SVI_TEST_FRAMES=<folder>: the next frame's drawing kept as <folder>/<name>.jsonl (render.py makes a picture of it).
static void capture(const char* name) {
    const char* dir = getenv("SVI_TEST_FRAMES");
    if (!dir) return;
    const int scaleWas = omui::look().scale;
    if (const char* size = getenv("SVI_TEST_SCALE")) omui::look().scale = atoi(size);  // the pictures with another Menu Size
    const int lengthWas = omui::look().length;
    if (const char* length = getenv("SVI_TEST_LENGTH")) omui::look().length = atoi(length);  // ... and another Menu Length
    frames(8);  // the opening fade done
    g_capture = fopen((std::string(dir) + "/" + name + ".jsonl").c_str(), "wb");
    frame();
    if (g_capture) fclose(g_capture);
    g_capture = nullptr;
    omui::look().scale = scaleWas, omui::look().length = lengthWas;
}
static void key(int vk) {
    ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, FALSE, FALSE);
    frame();
    ui::onKeyboard(DWORD(vk), 1, 0, FALSE, FALSE, TRUE, TRUE);
    frame();
}
static void type(const char* s) {
    for (; *s; ++s) key(*s >= 'a' && *s <= 'z' ? *s - 'a' + 'A' : *s == ' ' ? VK_SPACE : *s == '-' ? 0xBD : *s);
}
static bool drawnAcross(const std::string& t) {  // also over the end of a line
    std::string all;
    for (const std::string& s : g_texts) all += (all.empty() ? "" : " ") + s;
    return all.find(t) != std::string::npos;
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
    int r = rowOf(label);
    if (r < 0 && rowOf("Peds") >= 0 && rowOf("Lucia") >= 0 && label != "Jason" && label != "Lucia" && label != "Peds")  // 2.0.0 beta 23: the characters are in folders
        for (const char* folder : {"Jason", "Lucia", "Peds"}) {
            if (!goTo(folder)) return false;
            key(VK_RETURN), frames(3);
            if ((r = rowOf(label)) >= 0) break;
            key(VK_BACK), frames(3);
        }
    if (r < 0) return false;
    key(VK_HOME);
    for (int i = 0; i < r; ++i) key(VK_DOWN);
    return ui::selected() == r;
}
// To the row of a page of saved things, from Home: Bodies is one page further in, on SP Characters.
static bool goToList(const std::string& list) {
    if (list == "Bodies") goTo("SP Characters"), key(VK_RETURN), frames(3);
    return goTo(list);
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

// 1.3.9 (Nate: "when spawning a saved ped or outfit it seems to respawn peds a few times and takes around 30 ish seconds to
// sort itself out", "it should only be focusing on the save you're selecting"): what a load makes and builds, counted, and
// what's on after it. The people, their looks and the pieces are made up after his log of 24 Dec (22:10:57 to 22:11:31).
struct LoadCount { int peds = 0, builds = 0, looks = 0, respawns = 0; double secs = 0; };
static void loadTests() {
    printf("== loading a save goes straight to it (1.3.9)\n");
    using metaped::simLook;
    using metaped::simDefs;
    const uint32_t kHead = 0x378AD10Cu, kEyes = 0xEA24B45Eu, kUpper = 0x3817131Du, kLower = 0x44925BFDu, kHair = 0x864B03AEu, kHairColour = 0x83BC550Au, kLips = 0x9F7CE58Fu,
                   kTattoo = 0x9AB1C4DEu, kPants = 0x1D4C528Au, kShorts = 0x917311A8u, kTank = 0x3F50F104u, kTee = 0xB7174333u, kShades = 0xD49A5421u, kHat = 0x9925C067u, kShoes = 0xD7C6BADDu, kSocks = 0x7B420F92u,
                   kNecklace = 0x284F1925u, kRing = 0x7939AA29u;
    const uint64_t kAnna = 0x1122334455667788ull, kBea = 0x2233445566778899ull;  // two people in the street, 17 and 24 looks
    // 1.3.9, what a save holds: Cleo's look has a tattoo, a lipstick and clothes of its own; the clothes the game files with the
    // body's layers (Nate's logs: basebottoms, basetops), and briefs
    const uint64_t kCleo = 0x33445566778899AAull;
    const uint32_t kBaseBottoms = 0x4E347DC1u, kBaseTops = util::joaat("basetops"), kUndies = 0x768BC00Au;
    const uint32_t cHead = 0xD3000001u, cEyes = 0xD3000002u, cUp = 0xD3000003u, cLow = 0xD3000004u, cHair = 0xD3000005u, cTee = 0xD3000006u, cPants = 0xD3000007u, cTat = 0x87327A77u, cLips = 0xD3000009u, cBase = 0xD300000Au, cLash = 0xD300000Bu, cMole = 0xD300000Cu;
    // 1.3.9, jewellery (Hanna: it keeps coming back on the ped): Dee wears one of each, in the lists' places and in the game's others
    const uint64_t kDee = 0x445566778899AABBull;
    const uint32_t dHead = 0xD4000001u, dEyes = 0xD4000002u, dUp = 0xD4000003u, dLow = 0xD4000004u, dHair = 0xD4000005u, dTee = 0xD4000006u, dNecklace = 0xD4000011u;
    const std::vector<std::pair<uint32_t, uint32_t>> dJewels = {{dNecklace, 0x284F1925u}, {0xD4000012u, 0x1B2AE76Cu}, {0xD4000013u, 0x7FE84E9Eu}, {0xD4000014u, 0x7939AA29u}, {0xD4000015u, 0xE42FA6F7u},
                                                                {0xD4000016u, util::joaat("braceletleft")}, {0xD4000017u, util::joaat("bodychains")}, {0xD4000018u, util::joaat("piercinginvlip")}, {0xD4000019u, util::joaat("anklets")}};
    const uint32_t kLashes = 0xDE72533Bu, kMoles = util::joaat("pigment_moles_body");
    const uint32_t bike = 0xE81453D2u, racer = 0x52BAD828u, bikini = 0x2324EEF2u;
    // pieces: 0xD1.. Anna's, 0xD2.. Bea's, 0xD0.. Lucia's; the rest are the Wardrobe's own, as in the log
    const uint32_t jeans = 0xC0A6F1ECu, tank = 0xDD11CE7Bu, shades = 0x815E5587u, hat = 0x4DAFC1C6u, cutoffs = 0xB1D0F5B1u, red = 0x027FD085u, copper = 0xEC21F1BDu;
    const uint32_t aHead = 0xD1000001u, aEyes = 0xD1000002u, aUp = 0xD1000003u, aLow = 0xD1000004u, aHair = 0xD1000005u, aShoes = 0xD1000006u, aSocks = 0xD1000007u, aChain = 0xD1000008u, aRing = 0xD1000009u,
                   aTee = 0xD100000Au, aLips = 0xD100000Bu, aTat = 0xD100000Cu, aPants23 = 0xD100000Du;
    const uint32_t bHead = 0xD2000001u, bEyes = 0xD2000002u, bUp = 0xD2000003u, bLow = 0xD2000004u, bHair = 0xD2000005u, bShoes = 0xD2000006u, bPants = 0xD2000007u, bTee = 0xD2000008u, bTat = 0xD2000009u;
    const uint32_t lHead = 0xD0000001u, lEyes = 0xD0000002u, lUp = 0xD0000003u, lLow = 0xD0000004u, lHair = 0xD0000005u, lTee = 0xD0000006u, lShorts = 0xD0000007u, lShoes = 0xD0000008u;
    g_fakeGame = g_fakeMe = g_crowd = true, g_fakeLock = false, g_waitAdvances = true;
    g_fakeHeld.clear(), g_fakeWorn.clear(), g_peds.clear(), g_playerNow = 0x1234, g_luciaIn = true;
    const bool simWas = metaped::simOn;
    metaped::simOn = looks::simOn = true;
    bodyshape::simSet(true, 1);
    const std::string wasText = bodyshape::bodyText();
    g_fakeCat = {{jeans, kPants}, {tank, kTank}, {shades, kShades}, {hat, kHat}, {cutoffs, kShorts}, {red, kHairColour}, {copper, kHairColour},
                 {aHead, kHead}, {aEyes, kEyes}, {aUp, kUpper}, {aLow, kLower}, {aHair, kHair}, {aShoes, kShoes}, {aSocks, kSocks}, {aChain, kNecklace}, {aRing, kRing}, {aTee, kTee}, {aLips, kLips}, {aTat, kTattoo}, {aPants23, kPants},
                 {bHead, kHead}, {bEyes, kEyes}, {bUp, kUpper}, {bLow, kLower}, {bHair, kHair}, {bShoes, kShoes}, {bPants, kPants}, {bTee, kTee}, {bTat, kTattoo},
                 {cHead, kHead}, {cEyes, kEyes}, {cUp, kUpper}, {cLow, kLower}, {cHair, kHair}, {cTee, kTee}, {cPants, kPants}, {cTat, kTattoo}, {cLips, kLips}, {cBase, kBaseBottoms}, {cLash, kLashes}, {cMole, kMoles},
                 {bike, kBaseBottoms}, {racer, kBaseTops}, {bikini, kUndies},
                 {dHead, kHead}, {dEyes, kEyes}, {dUp, kUpper}, {dLow, kLower}, {dHair, kHair}, {dTee, kTee},
                 {lHead, kHead}, {lEyes, kEyes}, {lUp, kUpper}, {lLow, kLower}, {lHair, kHair}, {lTee, kTee}, {lShorts, kShorts}, {lShoes, kShoes}};
    for (const auto& j : dJewels) g_fakeCat[j.first] = j.second;
    metaped::simKeyless = {aShoes, aSocks, aChain, aRing};  // the four of his log: worn with no key in any of her looks
    metaped::simNoKey = {aShoes, aSocks, aChain, aRing, aPants23, bPants};  // and the game's key builder has none for Lucia
    looks::simLooks[kAnna] = 17, looks::simLooks[kBea] = 24, looks::simLooks[kCleo] = 3, looks::simLooks[kDee] = 2;
    auto lookOfPerson = [&](uint64_t model, int look) {
        std::vector<uint32_t> v;
        if (model == kAnna) {
            v = {aHead, aEyes, aUp, aLow, aHair, red, aLips};
            if (look == 12) for (uint32_t x : {aShoes, aSocks, aChain, aRing, aTee, cutoffs}) v.push_back(x);
            else if (look == 5) for (uint32_t x : {aPants23, aTee}) v.push_back(x);
            else v.push_back(aTee);
        } else if (model == kBea) {
            v = {bHead, bEyes, bUp, bLow, bHair, copper, bTat, bShoes, bTee};
            v.push_back(look == 3 ? bPants : cutoffs);
        } else if (model == kCleo) v = {cHead, cEyes, cUp, cLow, cBase, cHair, red, cTat, cLips, cTee, cPants};
        else if (model == kDee) { v = {dHead, dEyes, dUp, dLow, dHair, red, dTee}; for (const auto& j : dJewels) v.push_back(j.first); }
        else v = {lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes};
        return v;
    };
    static std::map<uint64_t, std::vector<uint32_t>> on;  // the hidden peds' pieces
    on.clear();
    auto dressLucia = [&](const std::vector<uint32_t>& items) {
        simLook.clear(), simDefs.clear();
        for (uint32_t i : items) simLook.push_back(g_fakeCat[i]), simDefs.push_back(i);
    };
    LoadCount n;
    looks::simDress = [&](const Ped& p, int look) {
        if (p.a == 0x1234) { ++n.looks; dressLucia(lookOfPerson(looks::simLastDonor, look)); }
        else on[p.a] = lookOfPerson(g_peds[p.a], look);
    };
    metaped::simLookOf = [&](const Ped& p, std::vector<metaped::Component>* out) {
        if (p.a == 0x1234) return false;
        if (!on.count(p.a)) on[p.a] = lookOfPerson(g_peds[p.a], 0);
        for (uint32_t i : on[p.a]) out->push_back({g_fakeCat[i], i});
        return true;
    };
    g_onRespawn = [&] { dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes}); };
    const std::string both = g_root + "mods/SolaceVI/library/both/", outfits = g_root + "mods/SolaceVI/library/outfits/", bodies = g_root + "mods/SolaceVI/library/bodies/";
    auto tokens = [&](const std::vector<uint32_t>& items) {  // as Save My Character writes what's worn; no key where the game gave none
        std::string s;
        for (uint32_t i : items) {
            char b[90];
            if (metaped::simKeyless.count(i) || i == aPants23 || i == bPants) snprintf(b, sizeof b, "%s=%08X:%08X", s.empty() ? "" : ",", i, g_fakeCat[i]);
            else snprintf(b, sizeof b, "%s=%08X:%08X:44E21C90%08X:FF0F0411:1", s.empty() ? "" : ",", i, g_fakeCat[i], i);
            s += b;
        }
        return s;
    };
    auto style = [&](const std::vector<uint32_t>& items) {
        std::string s;
        for (uint32_t i : items) { char b[90]; snprintf(b, sizeof b, "%s\"%08X:%08X:44E21C90%08X:FF0F0411:1\"", s.empty() ? "" : ",", i, g_fakeCat[i], i); s += b; }
        return s;
    };
    auto shapeOf = [&](uint64_t model, int look, const std::string& styles, bool whole) {
        char part[200], b[900];
        snprintf(part, sizeof part, "{\"model\":\"0x%016llX\",\"id\":\"\",\"name\":\"%s\",\"pieces\":\"\",\"bylook\":true,\"look\":%d}", (unsigned long long)model, model == kAnna ? "Anna" : model == kCleo ? "Cleo" : model == kDee ? "Dee" : "Bea", look);
        snprintf(b, sizeof b, "{\"who\":\"lucia\",\"body\":{},\"size\":100,\"stand\":true,\"face_of\":\"0x%016llX\",\"body_of\":\"0x%016llX\",\"face_part\":%s,\"body_part\":%s,%s\"style\":[%s]}",
                 (unsigned long long)model, (unsigned long long)model, part, part, whole ? "\"whole\":true," : "", styles.c_str());
        return std::string(b);
    };
    auto character = [&](const char* file, const char* title, const std::string& list, const std::string& shape) {
        FILE* o = fopen((both + file).c_str(), "wb");
        fprintf(o, "{\"type\":\"both\",\"format\":1,\"name\":\"%s\",\"who\":\"lucia\",\"outfit\":\"%s\",\"shape\":%s,\"created\":1766000000}\n", title, list.c_str(), shape.c_str());
        fclose(o);
    };
    const std::vector<uint32_t> aBody = {aHead, aEyes, aUp, aLow}, bBody = {bHead, bEyes, bUp, bLow};
    const std::vector<uint32_t> anna1 = {jeans, tank, shades, hat, aShoes, aSocks, aChain, aRing, aHair, red};  // his "Look 2"
    character("ld-anna.json", "Load Anna", tokens(anna1), shapeOf(kAnna, 12, style({aHair, red, aLips, aTat}), true));
    character("ld-anna-old.json", "Load Anna Older", tokens({jeans, tank, aHair, red}), shapeOf(kAnna, 12, style({aHair, red}), false));
    character("ld-bea.json", "Load Bea", tokens({bPants, bTee, bShoes, shades, bHair, copper}), shapeOf(kBea, 3, style({bHair, copper, bTat}), true));
    character("ld-pants.json", "Load Far Pants", tokens({aPants23, tank, aHair, red}), shapeOf(kAnna, 9, style({aHair, red}), true));
    FILE* o = fopen((outfits + "ld-outfit.json").c_str(), "wb");
    fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"Load Outfit\",\"who\":\"lucia\",\"outfit\":\"only:clothes,%s\",\"face_of\":\"0x1122334455667788\",\"body_of\":\"0x1122334455667788\",\"created\":1766000000}\n",
            tokens({cutoffs, tank, aShoes, hat}).c_str());
    fclose(o);
    o = fopen((bodies + "ld-body.json").c_str(), "wb");
    fprintf(o, "{\"type\":\"body\",\"format\":1,\"name\":\"Load Body\",\"who\":\"lucia\",\"shape\":%s,\"created\":1766000000}\n", shapeOf(kBea, 3, style({bHair, copper, bTat}), true).c_str());
    fclose(o);
    auto settle = [&](int k) { for (int i = 0; i < k; ++i) frame(), faces::tick(g_simTime), jobs::runPosted(); };
    auto press = [&](const char* list, const std::string& name) {
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        goToList(list), key(VK_RETURN), frames(3);
        const bool there = goTo(name);
        key(VK_RETURN);
        return there;
    };
    auto load = [&](const char* list, const std::string& name) {
        metaped::simRequests.clear();  // nothing in memory from before
        metaped::simRebuilds = 0, g_pedsMade = 0, g_respawns = 0, n = LoadCount{};
        const bool there = press(list, name);
        const double t0 = g_simTime;
        if (!jobs::runPosted() && std::string(list) == "SP Outfits") key(VK_RETURN);  // "Select again to put it on"
        jobs::runPosted();
        n.secs = g_simTime - t0;
        n.peds = g_pedsMade - g_respawns, n.builds = metaped::simRebuilds, n.respawns = g_respawns;  // a respawn makes a stand-in too
        frames(2);
        jobs::runPosted();
        printf("        %s: %d hidden peds, %d whole builds, %d looks put on, %d respawns, %.1f s of the stand-in's clock\n", name.c_str(), n.peds, n.builds, n.looks, n.respawns, n.secs);
        return there;
    };
    Ped lucia{};
    lucia.a = 0x1234;
    auto knowLucia = [&] {  // her own face and body, read once ever (a hidden ped of her model)
        g_onRespawn();
        settle(400);
        load("Bodies", "Load Body");
        load("SP Characters", "Default Lucia");
        g_onRespawn();
        settle(400);
        wearlook::testReset();
    };
    auto wears = [&](std::vector<uint32_t> items, std::vector<uint32_t> more = {}) {
        items.insert(items.end(), more.begin(), more.end());
        std::set<uint32_t> want(items.begin(), items.end()), now;
        for (uint64_t d : simDefs) now.insert(uint32_t(d));
        if (want == now) return true;
        std::string s = "        on now:";
        for (uint32_t i : now) { char b[12]; snprintf(b, sizeof b, " %08X", i); s += b; }
        s += "\n        wanted:";
        for (uint32_t i : want) { char b[12]; snprintf(b, sizeof b, " %08X", i); s += b; }
        puts(s.c_str());
        return false;
    };
    const std::vector<uint32_t> annaOn = {jeans, tank, shades, hat, aShoes, aSocks, aChain, aRing, aHair, red, aLips, aTat};
    // at most: hidden peds, whole builds, looks put on Lucia, times she's built afresh
    auto most = [&](int peds, int builds, int looks, int respawns) { return n.peds <= peds && n.builds <= builds && n.looks <= looks && n.respawns <= respawns; };
    knowLucia();
    // (before: what 5a38575 did in these same cases)
    bool there = load("SP Characters", "Load Anna");
    CHECK(there && wears(aBody, annaOn), "a character over your own clothes: all of it, the pieces with no key too");
    CHECK(most(1, 1, 1, 0), "one hidden ped (her look), one build (before: 17 and 4)");
    settle(300);
    load("SP Characters", "Load Anna");
    CHECK(wears(aBody, annaOn), "the same one again, as in his log: all of it");
    CHECK(most(0, 1, 0, 0), "no hidden ped, one build (before: 16 and 3)");
    {   // a build that fails right after (or a game load) puts the look on again: her clothes are kept with it
        const int was = n.looks;
        metaped::simRebuild = [&](const Ped&) { simLook = {kUpper}, simDefs = {aUp}; return true; };
        wearlook::bake(lucia);
        metaped::simRebuild = nullptr;
        CHECK(n.looks > was && wears(aBody, annaOn), "the look on again after it: still all of it");
    }
    settle(300);
    load("SP Characters", "Load Bea");
    CHECK(wears(bBody, {bPants, bTee, bShoes, shades, bHair, copper, bTat}), "from one person to another: all of her, nothing of the first");
    CHECK(most(1, 1, 1, 0), "straight there: one hidden ped, one build, Lucia herself never in between (before: 2, 4 and once)");
    settle(300);
    load("SP Characters", "Load Anna");
    CHECK(wears(aBody, annaOn), "and back to the first");
    CHECK(most(1, 1, 1, 0), "one hidden ped (it holds her files), one build (before: 18, 4 and built afresh once)");
    settle(300);
    load("SP Outfits", "Load Outfit");
    CHECK(wears(aBody, {cutoffs, tank, aShoes, hat, aHair, red, aLips, aTat}), "an outfit over her");
    CHECK(most(0, 1, 0, 0), "no hidden ped, one build (before: 16 and 2)");
    settle(300);
    load("SP Characters", "Load Anna");
    CHECK(wears(aBody, annaOn), "the character again: the socks and jewellery with no key, taken off by the outfit, are back");
    CHECK(most(0, 1, 1, 0), "no hidden ped, one build (before: 16 and 4)");
    settle(300);
    load("SP Characters", "Load Far Pants");
    CHECK(wears(aBody, {aPants23, tank, aHair, red}), "pants with no key that she wears only in another look: on, no bare legs");
    CHECK(most(2, 1, 1, 0), "two hidden peds, one build (before: 9, 4 and built afresh once)");
    settle(300);
    load("Bodies", "Load Body");
    CHECK(wears(bBody, {aPants23, tank, bHair, copper, bTat}), "a body-only save: your clothes stay");
    CHECK(most(1, 1, 1, 0), "one hidden ped, one build (before: 1, 2 and built afresh once)");
    settle(300);
    load("SP Characters", "Load Anna Older");
    CHECK(wears(aBody, {jeans, tank, aHair, red, aLips, bTat}), "a save from before 1.3.9: what it has goes on, a tattoo it says nothing about stays");
    CHECK(most(1, 1, 1, 0), "one build (before: 4 and built afresh once)");
    settle(300);
    g_fakeNever = {bPants};
    load("SP Characters", "Load Bea");
    CHECK(wears(bBody, {bPants, bTee, bShoes, shades, bHair, copper, bTat}), "pants the game would refuse by key: they come with the look");
    settle(300);
    g_fakeNever = {jeans};
    load("SP Characters", "Load Anna");
    CHECK(std::find(simDefs.begin(), simDefs.end(), uint64_t(cutoffs)) != simDefs.end() && n.builds <= 1, "jeans the game refuses: the shorts of her look stay on, no bare legs");
    g_fakeNever.clear();
    settle(300);
    // the look call refused from another look: her last one comes off first, as before
    g_onLog = [](const char* l) { if (strstr(l, "read and kept while Lucia")) looks::simRefusals = 3, g_onLog = nullptr; };  // once her files are held
    load("SP Characters", "Load Bea");
    CHECK(wears(bBody, {bPants, bTee, bShoes, shades, bHair, copper, bTat}) && n.respawns == 1, "a look the game won't take over another one: by way of Lucia, and all of it on");
    looks::simRefusals = 0;
    settle(300);
    {   // 1.4.1 (Nate, 25 Dec: a leopard coat "loads then goes to low quality after a few seconds"): the build asks for fewer
        // LODs than the piece by its key did
        metaped::simBuildLods = 3;
        auto lods = [&](uint32_t item) { return metaped::simLods.count(item) ? metaped::simLods[item] : 0x0F; };
        std::string low;
        auto sharp = [&](std::vector<uint32_t> items) {
            low.clear();
            for (uint32_t i : items) if (lods(i) != 0x0F) { char b[12]; snprintf(b, sizeof b, " %08X", i); low += b; }
            return low.empty();
        };
        load("SP Characters", "Load Anna");
        CHECK(wears(aBody, annaOn) && sharp({jeans, tank, shades, hat}), "a character with a build that lowers the detail: clothes and accessories back to every LOD, nothing lost (low:%s)", low.c_str());
        CHECK(most(1, 1, 1, 0) && lods(aHead) == 3 && lods(aUp) == 3, "no more builds for it, and the body and head stay as the build made them");
        settle(300);
        load("SP Outfits", "Load Outfit");
        CHECK(wears(aBody, {cutoffs, tank, aShoes, hat, aHair, red, aLips, aTat}) && sharp({cutoffs, tank, hat}) && n.builds == 1, "an outfit over her: the same (low:%s)", low.c_str());
        settle(300);
        load("SP Outfits", "Load Outfit");
        CHECK(sharp({cutoffs, tank, hat}) && n.builds == 1, "the same outfit picked again, everything on already: sharp too (low:%s)", low.c_str());
        settle(300);
        wardrobe::testPicked(lucia, cutoffs, true), wearlook::bake(lucia);
        CHECK(sharp({cutoffs, tank, hat}), "a pick from a list: the same (low:%s)", low.c_str());
        g_fakeNever = {hat};  // one the game won't take again: it stays as it is, and nobody waits for long
        const double t0 = g_simTime;
        wearlook::bake(lucia);
        CHECK(wears(aBody, {cutoffs, tank, aShoes, hat, aHair, red, aLips, aTat}) && sharp({cutoffs, tank}) && g_simTime - t0 < 12.0, "one refused stays on as it was (%.1f s)", g_simTime - t0);
        g_fakeNever.clear();
        metaped::simBuildLods = 0x0F, metaped::simLods.clear();
        settle(300);
    }
    // two picked in a row: only the last one goes on
    metaped::simRebuilds = 0, n = LoadCount{};
    press("SP Characters", "Load Anna Older"), press("SP Characters", "Load Anna"), press("SP Characters", "Load Far Pants");
    jobs::runPosted(), frames(2), jobs::runPosted();
    CHECK(n.looks == 1 && metaped::simRebuilds == 1 && wears(aBody, {aPants23, tank, aHair, red}), "three picked before the first was on: only the last goes on (%d looks, %d builds)", n.looks, metaped::simRebuilds);
    settle(300);
    // nothing stays in "loading": a pick after it builds as ever
    metaped::simRebuilds = 0;
    wardrobe::testPicked(lucia, cutoffs, true);
    CHECK(metaped::simRebuilds == 1, "a pick in the Wardrobe after a load builds the look as before (%d)", metaped::simRebuilds);
    settle(300);
    {   // 1.3.9 (Nate, 24 Dec: less fps, and things around the map load slowly): what's done for a look you wear, and no more
        auto looksTick = [](int k) { for (int i = 0; i < k; ++i) frame(), wearlook::tick(g_simTime), jobs::runPosted(); };
        auto hiddenZ = [&] { for (const auto& p : g_peds) if (p.second == kAnna) return g_where[p.first].z; return 0.f; };
        looksTick(200);
        int moves0 = 0, moves = 0;
        CHECK(wearlook::hiddenKept(&moves0) == 1 && hiddenZ() < -20.f, "a look worn: one hidden ped kept, under you");
        g_put = 0;
        looksTick(30 * 60);
        CHECK(g_put == 0 && wearlook::hiddenKept(&moves) == 1 && moves == moves0, "you stand still for a minute: it isn't put there again (before: 12 times)");
        g_where[0x1234].x = 20.f;
        looksTick(30 * 10);
        CHECK(g_put == 0, "a few steps: neither");
        g_where[0x1234].x = 500.f;
        looksTick(30 * 6);
        bool along = false;
        for (const auto& p : g_peds) along = along || (p.second == kAnna && g_where[p.first].x == 500.f && g_where[p.first].z < -20.f);
        CHECK(g_put == 1 && along, "you go somewhere: it comes along, once (%d)", g_put);
        g_where[0x1234].x = 0.f;
        load("SP Characters", "Load Anna Older");
        settle(300);
        // the game started again: none kept; one is made for the files, and the look goes on with that one
        const std::vector<uint64_t> hers = simDefs;
        for (auto it = g_peds.begin(); it != g_peds.end();) it = it->second == kAnna ? g_peds.erase(it) : std::next(it);
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
        wearlook::testReset();
        g_pedsMade = 0;
        looksTick(30 * 40);
        CHECK(wears(std::vector<uint32_t>(hers.begin(), hers.end())), "after a start the look goes back on, all of it");
        CHECK(g_pedsMade == 1, "with one hidden ped, not made and then made again (%d)", g_pedsMade);
    }
    {   // 1.3.9: over a swap her wardrobe is read every 4 s, one question to the game a piece: his isn't read along with it
        auto stock = [&](uint64_t base, bool swapped) {  // swapped: another save, where the ids belong to the other one
            g_inventory = {{base, 0, 0x11111111u, false}, {base + 1, base, 0x4F31C2D3u, false}, {base + 2, base, 0x4F31C2D3u, false},
                           {base + 3, base + 1, 0x350BCC77u, false}, {base + 4, base + 2, 0x350BCC77u, false}};
            const uint64_t his = base + (swapped ? 4 : 3), hers = base + (swapped ? 3 : 4);
            g_inventory.push_back({base + 10, his, 0x28B9713Fu, true}), g_inventory.push_back({base + 11, hers, 0xF31883A7u, true});
            for (uint32_t i = 0; i < 300; ++i) g_inventory.push_back({base + 1000 + i, his, 0x10000000u + i, i < 5}), g_inventory.push_back({base + 5000 + i, hers, 0x20000000u + i, i < 7});
        };
        auto readAs = [&](int who, bool right) {  // the records asked for; -1: not that one's things
            wardrobe::Contents c;
            g_invAsked = 0;
            const bool ok = wardrobe::load(lucia, &c, nullptr, who) && c.male == who && c.items.size() == 301 &&
                            std::count_if(c.items.begin(), c.items.end(), [](const wardrobe::Owned& x) { return x.worn; }) == (who ? 6 : 8) &&
                            std::all_of(c.items.begin(), c.items.end(), [who](const wardrobe::Owned& x) { return x.item == (who ? 0x28B9713Fu : 0xF31883A7u) || x.item >> 28 == (who ? 1u : 2u); });
            return ok == right ? g_invAsked : -1;
        };
        stock(0x500000, false);
        const int first = readAs(0, true), again = readAs(0, true), his = readAs(1, true), hers = readAs(0, true);
        CHECK(first > 600 && again > 0 && again < 320, "her wardrobe read again: hers alone (%d questions to the game, then %d)", first, again);
        CHECK(his > 0 && his < 320 && hers > 0 && hers < 320, "his is read when it's his that's wanted");
        stock(0x500000, true);
        CHECK(readAs(0, true) > 0 && readAs(1, true) > 0 && readAs(0, true) < 320, "another save, where those are the other one's: still the right one");
        stock(0x900000, false);
        CHECK(readAs(1, true) > 0 && readAs(0, true) > 0, "and new ones");
        g_inventory.clear();
    }
    {   // 1.3.9 (his log, 03:02:56, 03:03:56, 03:04:56: about 2 s of building her again after each autosave that had changed nothing)
        simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(&fakeHoldSaves);
        simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
        auto safeTick = [](int k) { for (int i = 0; i < k; ++i) frame(), failsafe::tick(g_simTime), jobs::runPosted(); };
        auto autosave = [&](uint64_t before, uint64_t after) {  // the game's save, and the outfit it makes for her meanwhile
            metaped::simMark = before;
            g_fakeHeld[0xD058819Fu] = 0x77770001u;
            safeTick(30 * 30);
            metaped::simRebuilds = 0;
            g_saveWaits = 1, g_saveRuns = 1;
            for (int i = 0; i < 900 && g_fakeHeld[0xD058819Fu]; ++i) safeTick(1);
            g_saveWaits = 0;
            const bool out = !g_fakeHeld[0xD058819Fu];
            g_fakeHeld[0xD058819Fu] = 0x77770002u, metaped::simMark = after;
            safeTick(20), g_saveRuns = 0, safeTick(30 * 6);
            return out ? metaped::simRebuilds : -1;
        };
        const std::vector<uint64_t> hers = simDefs;
        const int same = autosave(0xAAAA, 0xAAAA), other = autosave(0xAAAA, 0xBBBB), unread = autosave(0, 0);
        CHECK(same == 0, "an autosave that changed nothing on her: not built again (%d)", same);
        CHECK(other == 1, "one the game built her again in: built as a whole, as before (%d)", other);
        CHECK(unread == 1, "and when it can't be told: as before (%d)", unread);
        CHECK(simDefs.size() == hers.size(), "what she wears is the same after all three");
        metaped::simMark = 0;
        g_fakeHeld.clear();
        simVhExports().clear();
    }

    printf("== a save holds what's seen on them, no more and no less (1.3.9)\n");
    auto isOn = [&](uint32_t it) { return std::find(simDefs.begin(), simDefs.end(), uint64_t(it)) != simDefs.end(); };
    auto put = [&](uint32_t it) { wardrobe::testPicked(lucia, it, true), jobs::runPosted(); };
    auto off = [&](uint32_t it) { wardrobe::testTakeOff(lucia, it, g_fakeCat[it]), jobs::runPosted(); };
    const std::vector<uint32_t> cBody = {cHead, cEyes, cUp, cLow, cBase};
    // what the game's wardrobe and record say, as storySaveList writes it: STALE are worn by the wardrobe's list alone
    bool ownList = false;  // the save's list as the menu itself builds it in the game, keys and all, not the stand-in's
    auto asGame = [&](const std::string& stale) {
        if (ownList) { wardrobe::simCurrent = wardrobe::testStoryOutfit(); return; }
        std::vector<uint32_t> items;
        for (uint64_t d : simDefs) items.push_back(uint32_t(d));
        wardrobe::simCurrent = (stale.empty() ? "" : stale + ",") + tokens(items);
    };
    auto newest = [&](const std::string& dir, const std::set<std::string>& was, std::string* file) {
        for (const auto& e : std::filesystem::directory_iterator(dir))
            if (!was.count(e.path().filename().string())) return *file = e.path().filename().string(), fileText(e.path().string());
        return std::string();
    };
    std::vector<std::string> made;
    // Save My Outfit / Save My Character: the file it wrote (its name in *name)
    auto saveNow = [&](bool outfit, const std::string& stale, std::string* name) {
        const std::string dir = outfit ? outfits : both;
        std::set<std::string> was;
        for (const auto& e : std::filesystem::directory_iterator(dir)) was.insert(e.path().filename().string());
        asGame(stale);
        press(outfit ? "SP Outfits" : "SP Characters", outfit ? "Save My Outfit" : "Save My Character");
        frames(3);
        std::string file;
        const std::string text = newest(dir, was, &file);
        wardrobe::simCurrent.clear();
        made.push_back(dir + file);
        const size_t at = text.find("\"name\": \"") == std::string::npos ? text.find("\"name\":\"") + 8 : text.find("\"name\": \"") + 9;
        *name = text.substr(at, text.find('"', at) - at);
        return text;
    };
    auto outfitFile = [&](const char* file, const char* title, const std::string& list) {
        FILE* f = fopen((outfits + file).c_str(), "wb");
        fprintf(f, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"lucia\",\"outfit\":\"%s\",\"created\":1766000000}\n", title, list.c_str());
        fclose(f);
        made.push_back(outfits + file);
    };
    character("ld-cleo.json", "Load Cleo", tokens({tank, hat, cutoffs, cHair, red}), shapeOf(kCleo, 0, style({cHair, red, cTat, cLips}), true));
    character("ld-cleo-clean.json", "Load Cleo Clean", tokens({tank, hat, cutoffs, cHair, red}), shapeOf(kCleo, 0, style({cHair, red}), true));
    made.push_back(both + "ld-cleo.json"), made.push_back(both + "ld-cleo-clean.json");
    // Nate's Sport Wear outfit: a tank top, a hat and the black bike shorts
    load("SP Characters", "Load Cleo");
    CHECK(wears(cBody, {tank, hat, cutoffs, cHair, red, cTat, cLips}), "the person he plays as, tattoo and all");
    off(cutoffs), put(bike);
    CHECK(isOn(bike) && isOn(cBase) && !isOn(cutoffs), "the bike shorts go on beside the body's own layer");
    std::string sport, name2;
    std::string text = saveNow(true, "C0A6F1EC,live:B1D0F5B1", &sport);
    CHECK(text.find("=E81453D2:4E347DC1") != std::string::npos && text.find("=DD11CE7B") != std::string::npos && text.find("under:worn") != std::string::npos, "saved as an outfit: with the bike shorts (the game files them with the body)");
    CHECK(text.find("C0A6F1EC") == std::string::npos && text.find("B1D0F5B1") == std::string::npos, "and without the jeans and cut-offs the game's lists still call worn");
    CHECK(text.find("D3000003") == std::string::npos && text.find("D3000004") == std::string::npos, "and without the person's own body");
    CHECK(text.find("under:D300000A:4E347DC1:") != std::string::npos && text.find("under:all") != std::string::npos, "the person's own tight shorts, in no Wardrobe list, are told from the body and saved");
    const std::string whole = saveNow(false, "C0A6F1EC", &name2);
    CHECK(whole.find("=E81453D2:4E347DC1") != std::string::npos && whole.find("=C0A6F1EC") == std::string::npos && whole.find(",C0A6F1EC") == std::string::npos && whole.find("\"C0A6F1EC") == std::string::npos, "the same as a character");
    {   // every piece on her is written down, or comes with her look
        std::string left;
        for (uint64_t d : simDefs) {
            char b[12];
            snprintf(b, sizeof b, "%08X", uint32_t(d));
            const bool look = std::find(cBody.begin(), cBody.end(), uint32_t(d)) != cBody.end();
            if (!look && whole.find(b) == std::string::npos) left += std::string(" ") + b;
        }
        CHECK(left.empty() && whole.find("\"bylook\"") != std::string::npos, "a character holds every piece that's on her (missing:%s)", left.c_str());
        CHECK(whole.find("\"look_pieces\"") != std::string::npos, "and which face and body of that person it was, for the menu on a VI:MP server");
        CHECK(!g_log.empty() && std::any_of(g_log.begin(), g_log.end(), [](const std::string& s) { return s.find("all in the save") != std::string::npos && s.find(" but:") == std::string::npos; }), "and the save checked itself against her");
    }
    settle(300);
    off(bike), put(bikini), put(jeans);
    load("SP Outfits", sport);
    CHECK(wears(cBody, {tank, hat, bike, cHair, red, cTat, cLips}), "changed into something else and back: the bike shorts are on, the jeans and bikini off");
    settle(300);
    load("SP Characters", "Load Anna");
    settle(300);
    load("SP Characters", name2);
    CHECK(wears(cBody, {tank, hat, bike, cHair, red, cTat, cLips}), "the character after another person: the bike shorts too");
    settle(300);
    put(racer);
    text = saveNow(true, "", &name2);
    CHECK(text.find("=52BAD828") != std::string::npos, "a racerback top, filed with the body too, is in the save");
    off(racer), off(bike);
    // an outfit saved with nothing on the legs stays that way; one from before that says nothing about them doesn't bare them
    text = saveNow(true, "E81453D2", &name2);
    CHECK(text.find("E81453D2") == std::string::npos, "saved with bare legs: the shorts that came off aren't in it, though the game's list has them");
    settle(300);
    put(jeans);
    load("SP Outfits", name2);
    CHECK(!isOn(jeans) && !isOn(bike) && isOn(tank), "put on: bare legs, as saved");
    settle(300);
    const std::string older = "only:clothes,self:worn," + tokens({tank, hat});
    outfitFile("sn-old.json", "Older Sport", "DD11CE7B,live:E81453D2," + older);
    outfitFile("sn-old2.json", "Older Quiet", older);
    outfitFile("sn-old3.json", "Older Stale", "C0A6F1EC," + older);
    put(bikini);
    load("SP Outfits", "Older Sport");
    CHECK(isOn(bike) && isOn(tank) && isOn(hat) && !isOn(bikini), "an older save that only names the bike shorts: they go on");
    settle(300);
    off(bike), put(bikini);
    load("SP Outfits", "Older Quiet");
    CHECK(isOn(bikini) && isOn(tank), "an older save that says nothing about the legs: what's on them stays (his bikini bottoms came off)");
    settle(300);
    load("SP Outfits", "Older Stale");
    CHECK(isOn(bikini) && !isOn(jeans), "and jeans the game only called worn aren't put on");
    {   // a lead in her own body goes by the list itself (the wardrobe's way): the same clothes are in it and count as clothes
        const std::string kept = wardrobe::clothesOnly("12510F45,=E81453D2:4E347DC1:44E21C90E81453D2:FF0F0401:0,=D300000A:4E347DC1:44E21C90D300000A:FF0F0411:1,under:worn", true, true);
        CHECK(kept == "only:clothes,self:worn,12510F45,=E81453D2:4E347DC1:44E21C90E81453D2:FF0F0401:0,under:worn", "Clothes Only keeps the bike shorts, not the body (%s)", kept.c_str());
        CHECK(wardrobe::clothing(bike, kBaseBottoms) && !wardrobe::clothing(cBase, kBaseBottoms) && wardrobe::covers(bike, kBaseBottoms) == 2 && wardrobe::covers(cBase, kBaseBottoms) == 0, "tight shorts cover the legs, the body's own layer doesn't");
        CHECK(wardrobe::olderList("12510F45,EB888E63", {}, "x") == "12510F45,EB888E63", "a list from before 0.11.0 is left as it is");
    }
    {   // the check itself: a piece nothing can put back is said, never left out quietly
        const uint32_t odd = 0xD9000001u;
        g_fakeCat[odd] = kTee, metaped::simKeyless.insert(odd), metaped::simNoKey.insert(odd);
        const std::vector<uint32_t> wasCats = simLook;
        const std::vector<uint64_t> wasDefs = simDefs;
        std::vector<std::string> missed;
        std::string list = wardrobe::asWorn(tokens({tank}), false, false, &missed);
        CHECK(missed.size() >= 2 && list.find("under:worn") != std::string::npos, "a list that lacks pieces they wear: each is named (%zu)", missed.size());
        missed.clear();
        asGame("");
        list = wardrobe::asWorn(faces::cleanOutfit(wardrobe::simCurrent), false, false, &missed);
        CHECK(missed.empty(), "the save's own list lacks none");
        wearlook::testReset();
        remove((g_root + "mods/SolaceVI/wear_look.ini").c_str());
        simLook = {kHead, kUpper, kTee}, simDefs = {lHead, lUp, odd};
        asGame("");
        wardrobe::asWorn(wardrobe::simCurrent, false, false, &missed);
        CHECK(missed.size() == 1, "a piece with no key and no look to bring it: named");
        simLook = wasCats, simDefs = wasDefs;
        wardrobe::simCurrent.clear();
        g_fakeCat.erase(odd), metaped::simKeyless.erase(odd), metaped::simNoKey.erase(odd);
    }

    printf("== a person's own tight clothes, and Body Layers (1.3.9: \"character is everything visible on the character\")\n");
    {
        settle(300);
        load("SP Characters", "Load Cleo");
        settle(300);
        CHECK(isOn(cBase), "a character from before says nothing about her own tight shorts: they stay as the look brings them");
        std::string with, without, withChar, withoutChar;
        text = saveNow(true, "", &with), saveNow(false, "", &withChar);
        metaped::removeItem(lucia, cBase, nullptr), wearlook::pieceOff(lucia, cBase);
        const std::string bare = saveNow(true, "", &without), bareChar = saveNow(false, "", &withoutChar);
        CHECK(text.find("under:D300000A") != std::string::npos && bare.find("D300000A") == std::string::npos && bareChar.find("under:D300000A") == std::string::npos, "saved with them and without them");
        settle(300);
        load("SP Outfits", with);
        CHECK(isOn(cBase), "the outfit with them: on");
        settle(300);
        load("SP Outfits", without);
        CHECK(!isOn(cBase) && isOn(cLow) && isOn(cUp), "the one without: off, the body itself stays");
        settle(300);
        load("SP Characters", "Load Anna");
        settle(300);
        load("SP Characters", withoutChar);
        CHECK(!isOn(cBase) && isOn(cLow), "the character without them: off, though her look brings them");
        settle(300);
        load("SP Characters", withChar);
        CHECK(isOn(cBase), "and the one with them: on");
        settle(300);
        load("SP Outfits", "Older Quiet");
        CHECK(isOn(cBase), "an older outfit leaves them alone");
        settle(300);
        // Body Layers: lashes and moles on her, the lashes switched off
        auto key = [&](uint32_t it) { metaped::Worn x; x.item = it, x.cat = g_fakeCat[it], x.key.lo = 0x44E21C9000000000ull | it, x.key.hi = 0xFF0F0411u, x.key.gender = 1, x.keyAt = 0; return x; };
        const metaped::Worn lash = key(cLash), mole = key(cMole);
        wardrobe::layersAs(lucia, {}, {lash, mole}, "test");
        CHECK(isOn(cLash) && isOn(cMole), "two layers on");
        std::string on1, off1, outfit1;
        const std::string onText = saveNow(false, "", &on1);
        wardrobe::layersAs(lucia, {lash, mole}, {}, "test");
        std::vector<metaped::Worn> offNow, onNow2;
        wardrobe::layersNow(lucia, &offNow, &onNow2);
        CHECK(!isOn(cLash) && !isOn(cMole) && offNow.size() == 2, "switched off, and kept off");
        const std::string offText = saveNow(false, "", &off1), outfitText = saveNow(true, "", &outfit1);
        auto layersIn = [](const std::string& t, const char* k) { const size_t a = t.find(std::string("\"") + k + "\""); return a == std::string::npos ? std::string("none") : t.substr(a, t.find(']', a) - a); };
        CHECK(layersIn(onText, "layers_off").find("D300000") == std::string::npos && layersIn(onText, "layers_on").find("D300000B") != std::string::npos, "a character saved with them on says so");
        CHECK(layersIn(offText, "layers_off").find("D300000B") != std::string::npos && layersIn(offText, "layers_off").find("D300000C") != std::string::npos, "one saved with them off says so");
        CHECK(outfitText.find("layers") == std::string::npos && outfitText.find("D300000B") == std::string::npos, "an outfit says nothing about them");
        settle(300);
        load("SP Characters", "Load Cleo");
        wardrobe::layersNow(lucia, &offNow, &onNow2);
        CHECK(!isOn(cLash) && offNow.size() == 2, "a character from before leaves the switches as they are");
        settle(300);
        load("SP Characters", on1);
        wardrobe::layersNow(lucia, &offNow, &onNow2);
        CHECK(isOn(cLash) && isOn(cMole) && offNow.empty(), "saved with them on, switched off since: both are back");
        settle(300);
        load("SP Characters", off1);
        wardrobe::layersNow(lucia, &offNow, &onNow2);
        CHECK(!isOn(cLash) && !isOn(cMole) && offNow.size() == 2, "saved with them off, switched on since: off, and kept off");
        settle(300);
        load("SP Outfits", outfit1);
        CHECK(!isOn(cLash) && !isOn(cMole), "an outfit doesn't change them");
        settle(300);
        load("SP Characters", on1);
        settle(300);
        library::undoLast(), jobs::runPosted(), jobs::runPosted();
        wardrobe::layersNow(lucia, &offNow, &onNow2);
        CHECK(offNow.size() == 2 && !isOn(cLash), "Undo puts the switches back too");
        wardrobe::layersAs(lucia, {}, {}, "test");
        settle(300);
        load("SP Characters", "Load Cleo Clean"), settle(300);
    }

    printf("== clothes another mod put on, and their detail (1.4.1)\n");
    {   // Nate, 25 Dec: the leopard coat, put on with another mod: in our other lists, not the shops', and worn with no key in its
        // record. And a jacket from the same log that's in no list at all, in a variant only the game knows.
        const uint32_t coat = 0xD70F19E8u, odd = 0xE1A32478u, lost = 0xE1A32479u, kJackets = 0xB82D0DBAu, kCoats = 0xE06D30CEu, kGloves = 0xEABE0032u;
        const auto keylessWas = metaped::simKeyless;
        const auto noKeyWas = metaped::simNoKey;
        g_fakeCat[coat] = kJackets, g_fakeCat[odd] = kCoats, g_fakeCat[lost] = kGloves;
        metaped::simKeyless.insert({coat, odd, lost, tank, jeans, hat, shades, cutoffs}), metaped::simNoKey.insert({odd, lost});
        metaped::simVariants = {{odd, 0x1234ABCDu}};
        kits::simWorn = {{coat, 0x44E21C90u}, {odd, 0x1234ABCDu}};
        auto otherMod = [&](uint32_t item) { simLook.push_back(g_fakeCat[item]), simDefs.push_back(item), metaped::simLods[item] = 0x0F; };
        load("SP Characters", "Load Anna"), settle(300);
        otherMod(coat), otherMod(odd), otherMod(lost);
        settle(120);
        std::string said;
        const auto logWas = g_onLog;
        std::string name3;
        ownList = true;
        const std::string t = saveNow(true, "", &name3);
        ownList = false;
        CHECK(t.find("=D70F19E8:B82D0DBA:44E21C90D70F19E8:FF0F0411:1") != std::string::npos, "the coat is saved with the key the game holds for it");
        CHECK(t.find("=E1A32478:E06D30CE:1234ABCDE1A32478:FF0F0411:1") != std::string::npos, "a jacket in no list of ours is saved too, in its own variant");
        for (const std::string& l : g_log) if (l.find("worn, but not held by the save") != std::string::npos) said = l;
        CHECK(said.find("E1A32479") != std::string::npos && said.find("E1A32478") == std::string::npos, "the one the game says nothing about is named, not guessed at: %s", said.c_str());
        settle(300);
        metaped::simLods.clear(), metaped::simBuildLods = 3, metaped::simVariants = {{odd, 0x1234ABCDu}};
        load("SP Characters", "Load Anna"), settle(300);
        CHECK(!isOn(coat) && !isOn(odd), "another character: both off");
        load("SP Outfits", name3);
        CHECK(isOn(coat) && isOn(odd) && n.builds == 1, "the outfit loaded: both on again, one build");
        CHECK(metaped::simLods[coat] == 0x0F && metaped::simLods[odd] == 0x0F && metaped::simLods[tank] == 0x0F && metaped::simLods[jeans] == 0x0F,
              "and in full detail after the build, with no key in any record (%X %X %X %X)", metaped::simLods[coat], metaped::simLods[odd], metaped::simLods[tank], metaped::simLods[jeans]);
        otherMod(lost), metaped::simLods[lost] = 3;
        wearlook::bake(lucia);
        bool named = false;
        for (const std::string& l : g_log) named = named || (l.find("left as built (no key)") != std::string::npos && l.find("E1A32479") != std::string::npos);
        CHECK(isOn(lost) && named, "a piece nobody knows the key of stays on as built, and the log names it");
        // Nate, 25 Dec: what another mod put on is temporary "unless of course you save it as an out fit or character in our menu"
        settle(300), load("SP Characters", "Load Anna"), settle(300);
        otherMod(coat), metaped::simLods[coat] = 3;
        wearlook::bake(lucia);
        metaped::PieceKey none;
        CHECK(isOn(coat) && metaped::simLods[coat] == 0x0F && !wearlook::keptKey(lucia, coat, &none), "not saved: sharp while it's on, and not kept with the look");
        const auto heldWas = g_fakeHeld;
        g_fakeHeld[0xD058819Fu] = 0x9D26590Du;
        size_t from = g_log.size();
        wardrobe::fullDetail(lucia, "test");
        bool wrote = false;
        for (size_t i = from; i < g_log.size(); ++i) wrote = wrote || g_log[i].find("look kept as the outfits") != std::string::npos;
        CHECK(g_fakeHeld[0xD058819Fu] == 0x9D26590Du && !wrote, "nor written into the outfit the game holds: that's as it was");
        g_fakeHeld = heldWas;
        load("SP Characters", "Load Anna"), settle(60);
        CHECK(!isOn(coat), "the next load: it's off");
        g_onLog = logWas;
        metaped::simKeyless = keylessWas, metaped::simNoKey = noKeyWas, metaped::simVariants.clear(), kits::simWorn.clear();
        metaped::simBuildLods = 0x0F, metaped::simLods.clear();
        settle(300), load("SP Characters", "Load Cleo Clean"), settle(300);
    }
#include "exact_tests.inc"

    printf("== the hair colour a save was seen in (1.3.9)\n");
    {
        haircolour::testSets({0x10203040u, 0xA0B0C0D0u, 0x55667788u});
        uint32_t h = 0, fh = 0;
        auto run = [&](int k) { for (int i = 0; i < k; ++i) frame(), haircolour::tick(g_simTime), jobs::runPosted(); };
        load("SP Characters", "Load Cleo");
        settle(300);
        haircolour::simDrawn = 0x10203040u;  // dark hair is what's seen, the list's colour piece is another
        text = saveNow(true, "", &name2);
        CHECK(text.find("hairdrawn:10203040") != std::string::npos && text.find("hairset:00000000") != std::string::npos, "a save holds the colour the hair is drawn in");
        haircolour::simDrawn = 0xA0B0C0D0u;  // the build draws the piece's own colour now
        load("SP Outfits", name2);
        run(90);
        haircolour::chosen(0, &h, &fh);
        CHECK(h == 0x10203040u, "put on, and the game draws another colour: the one it was seen in goes on (%08X)", h);
        haircolour::choosePair(0, 0, 0, "test");
        haircolour::simDrawn = 0x10203040u;
        load("SP Outfits", name2);
        run(90);
        haircolour::chosen(0, &h, &fh);
        CHECK(h == 0, "drawn as it was saved: nothing is changed");
        haircolour::simDrawn = 0xA0B0C0D0u;
        load("SP Outfits", name2);
        haircolour::pickerChose(0, 0);  // a colour picked right after
        run(90);
        haircolour::chosen(0, &h, &fh);
        CHECK(h == 0, "a colour picked right after the load is left alone");
        text = saveNow(false, "", &name2);
        CHECK(text.find("hairdrawn:A0B0C0D0") != std::string::npos, "characters too");
        haircolour::simDrawn = 0;
        haircolour::testSets({});
    }

    printf("== a tattoo taken off stays off (1.3.9, Nate: \"my tattoo keep reappeariong when i remove and save it\")\n");
    {
        // the game's build fills pieces in from the outfit it keeps for her: the look's own tattoo, lipstick and trousers
        auto fillIn = [&](const Ped&) {
            for (uint32_t it : {cTat, cLips, cPants})
                if (!isOn(it)) simLook.push_back(g_fakeCat[it]), simDefs.push_back(it);
            return true;
        };
        auto refuse = [&](const Ped&) { simLook = {kUpper}, simDefs = {cUp}; return true; };
        auto clean = [&] { return !isOn(cTat) && !isOn(cPants) && isOn(cHead) && isOn(tank); };
        settle(300);
        load("SP Characters", "Load Cleo");
        settle(300);
        CHECK(isOn(cTat), "on to begin with");
        off(cTat);
        std::string character1, outfit1;
        text = saveNow(false, "87327A77", &character1);
        CHECK(text.find("87327A77") == std::string::npos, "taken off and saved: it's nowhere in the character");
        text = saveNow(true, "87327A77", &outfit1);
        CHECK(text.find("87327A77") == std::string::npos, "nor in the outfit, though the game's wardrobe still lists it");
        metaped::simRebuild = fillIn;
        load("SP Characters", character1);
        CHECK(clean(), "the character put on again: still off");
        settle(300);
        load("SP Characters", "Load Anna");
        settle(300);
        load("SP Characters", character1);
        CHECK(clean(), "after somebody else, too");
        settle(300);
        load("SP Outfits", outfit1);
        CHECK(clean(), "the outfit put on: still off");
        settle(300);
        put(cutoffs);
        CHECK(clean() && isOn(cutoffs), "clothes picked: still off");
        wardrobe::testPicked(lucia, copper, false), jobs::runPosted();
        CHECK(clean() && isOn(copper), "a hair colour picked: still off");
        wardrobe::testPicked(lucia, aHair, false), jobs::runPosted();
        CHECK(clean() && isOn(aHair), "a hairstyle picked: still off");
        wardrobe::rebuildKeeping(lucia, "after the save");
        CHECK(clean(), "the build after an autosave: still off");
        const int looksWas = n.looks;
        metaped::simRebuild = refuse;
        wearlook::bake(lucia);
        CHECK(n.looks > looksWas && clean(), "a build that fails puts the whole look on again: still off");
        metaped::simRebuild = fillIn;
        settle(300);
        wearlook::testReset();  // the game starts again: she's Lucia, and the look goes back on from wear_look.ini
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
        for (int i = 0; i < 600; ++i) frame(), wearlook::tick(g_simTime), jobs::runPosted();
        CHECK(isOn(cHead) && clean(), "the look going on again at game start: still off");
        {   // 1.4.1 (session.cpp): the same start, in a game ZexM runs: her story look stays out of it, and its file as it is
            auto text = [](const std::string& p) { std::string t; if (FILE* f = fopen(p.c_str(), "rb")) { char b[4096]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) t.append(b, k); fclose(f); } return t; };
            const std::string ini = g_root + "mods/SolaceVI/wear_look.ini", was = text(ini);
            session::Link game, server;
            game.lp = server.rp = 50123, game.rp = server.lp = 30120, game.pid = 1, server.pid = 77;
            session::testEngine(true, {game, server}), session::start();
            wearlook::testReset();
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
            for (int i = 0; i < 600; ++i) frame(), session::tick(g_simTime), faces::tick(g_simTime), wearlook::tick(g_simTime), jobs::runPosted();
            CHECK(session::allowed() && isOn(lHead) && !isOn(cHead), "ZexM, your own server: the story look doesn't go on by itself");
            load("SP Characters", character1);
            CHECK(isOn(cHead) && clean(), "a saved character still goes on when it's picked");
            settle(300);
            CHECK(!was.empty() && text(ini) == was, "story mode's record of her look isn't touched");
            CHECK(text(g_root + "mods/SolaceVI/zexm/wear_look.ini").empty(), "and nothing of what's picked there is kept to put back");
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});  // the server dresses her
            for (int i = 0; i < 900; ++i) frame(), session::tick(g_simTime), faces::tick(g_simTime), wearlook::tick(g_simTime), wardrobe::tick(g_simTime), jobs::runPosted();
            CHECK(isOn(lHead) && isOn(lTee) && !isOn(cHead), "the server dressing her again is left alone");
            session::testReset();
            wearlook::testReset();
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
            for (int i = 0; i < 600; ++i) frame(), wearlook::tick(g_simTime), jobs::runPosted();
            CHECK(isOn(cHead) && clean(), "story mode again: her look is back as always");
        }
        // taken off right after a save went on, which had kept it with the look (what went wrong)
        load("SP Characters", "Load Cleo");
        settle(300);
        outfitFile("sn-tat.json", "With Tattoo", "only:clothes,self:worn,under:worn," + tokens({tank, hat, cutoffs}) + ",self:87327A77:9AB1C4DE:44E21C9087327A77:FF0F0411:1");
        load("SP Outfits", "With Tattoo");
        CHECK(isOn(cTat), "an outfit saved with it: on");
        off(cTat);
        metaped::simRebuild = refuse;
        wearlook::bake(lucia);
        CHECK(!isOn(cTat), "taken off after that outfit, and the look on again: off for good");
        metaped::simRebuild = nullptr;
        settle(300);
        load("SP Outfits", "With Tattoo");
        CHECK(isOn(cTat), "and the outfit saved with it brings it back when it's picked");
        settle(300);
    }
    printf("== jewellery taken off stays off (1.3.9, Hanna: it keeps coming back on the ped)\n");
    {
        auto jewels = [&] { int k = 0; for (const auto& j : dJewels) k += isOn(j.first); return k; };
        auto all = [&] { return jewels() == int(dJewels.size()); };
        auto none = [&] { return !jewels() && isOn(dHead) && isOn(dHair); };
        auto fillIn = [&](const Ped&) {  // the game's build fills them in from the outfit it keeps for her
            for (const auto& j : dJewels)
                if (!isOn(j.first)) simLook.push_back(j.second), simDefs.push_back(j.first);
            return true;
        };
        auto refuse = [&](const Ped&) { simLook = {kUpper}, simDefs = {dUp}; return true; };
        auto offAll = [&] { for (const auto& j : dJewels) off(j.first); };
        auto watch = [&](int k) { for (int i = 0; i < k; ++i) frame(), faces::tick(g_simTime), wearlook::tick(g_simTime), jobs::runPosted(); };
        std::vector<uint32_t> hers = {tank, hat, cutoffs, dHair, red};
        for (const auto& j : dJewels) hers.push_back(j.first);
        wardrobe::setOnPieceOff(faces::pieceTakenOff);  // as the menu does when it starts (faces::init)
        character("ld-dee.json", "Load Dee", tokens(hers), shapeOf(kDee, 0, style({dHair, red}), true));
        made.push_back(both + "ld-dee.json");
        auto dee = [&] { metaped::simRebuild = nullptr, settle(300), load("SP Characters", "Load Dee"), watch(600); };
        dee();
        CHECK(all(), "on to begin with (%d of %zu)", jewels(), dJewels.size());
        for (const auto& j : dJewels) {
            off(j.first);
            CHECK(!isOn(j.first), "%s comes off", metaped::name(j.second).c_str());
        }
        std::string character1, outfit1, stale;
        for (const auto& j : dJewels) stale += util::fmt("%s%08X", stale.empty() ? "" : ",", j.first);
        const auto clear = [&](const std::string& text) { return std::none_of(dJewels.begin(), dJewels.end(), [&](const std::pair<uint32_t, uint32_t>& j) { return text.find(util::fmt("%08X", j.first)) != std::string::npos; }); };
        CHECK(clear(saveNow(false, stale, &character1)), "none of it in the character");
        CHECK(clear(saveNow(true, stale, &outfit1)), "nor in the outfit");
        metaped::simRebuild = fillIn;
        load("SP Characters", character1);
        CHECK(none(), "the character put on again: still off (%d on)", jewels());
        settle(300);
        load("SP Characters", "Load Anna"), settle(300);
        load("SP Characters", character1);
        CHECK(none(), "after somebody else, too (%d on)", jewels());
        settle(300);
        load("SP Characters", "Load Anna"), settle(300);
        load("SP Outfits", outfit1);
        CHECK(!jewels(), "the outfit over somebody else brings none (%d on)", jewels());
        settle(300);
        load("SP Characters", character1), settle(300);
        load("SP Outfits", outfit1);
        CHECK(none(), "the outfit put on: still off (%d on)", jewels());
        settle(300);
        put(jeans);
        CHECK(none() && isOn(jeans), "clothes picked: still off (%d on)", jewels());
        wardrobe::testPicked(lucia, copper, false), jobs::runPosted();
        CHECK(none() && isOn(copper), "a hair colour picked: still off (%d on)", jewels());
        const int looksWas = n.looks;
        metaped::simRebuild = refuse;
        wearlook::bake(lucia);
        CHECK(n.looks > looksWas && none(), "a build that fails puts the whole look on again: still off (%d on)", jewels());
        // the whole outfit saved with them on, over the person who has them off, and off again
        dee();
        offAll();
        metaped::simRebuild = fillIn;
        wardrobe::rebuildKeeping(lucia, "after the save");
        CHECK(none(), "the build after an autosave: still off (%d on)", jewels());
        // an autosave while which the game dressed her in the outfit it holds for her, with all of it
        simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(&fakeHoldSaves);
        simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
        auto safeTick = [](int k) { for (int i = 0; i < k; ++i) frame(), wearlook::tick(g_simTime), failsafe::tick(g_simTime), jobs::runPosted(); };
        auto autosave = [&](bool dressed, bool holds = true) {
            metaped::simMark = 0xAAAA, g_fakeHeld[0xD058819Fu] = 0x77770001u;
            safeTick(30 * 30);
            g_saveWaits = 1, g_saveRuns = 1;
            for (int i = 0; i < 900 && g_fakeHeld[0xD058819Fu]; ++i) safeTick(1);
            g_saveWaits = 0;
            const bool out = !g_fakeHeld[0xD058819Fu];
            if (dressed) fillIn(lucia), metaped::simMark = 0xBBBB;
            if (holds) g_fakeHeld[0xD058819Fu] = 0x77770002u;
            safeTick(30 * 8), g_saveRuns = 0, safeTick(30 * 6);  // a slow one: eight seconds
            return out;
        };
        metaped::simRebuild = nullptr;
        CHECK(autosave(false) && none(), "an autosave: still off (%d on)", jewels());
        bool went = true;
        for (int i = 0; i < 6; ++i) went &= autosave(true) && none();  // more than the three builds it has in ten minutes
        CHECK(went, "autosaves in which the game dressed her with it again: off after each (%d on)", jewels());
        CHECK(autosave(true, false) && none(), "one after which the game holds no outfit for her: off too (%d on)", jewels());
        simLook.push_back(0x284F1925u), simDefs.push_back(dNecklace), safeTick(300);  // a shop puts the necklace on again
        CHECK(autosave(true) && isOn(dNecklace) && jewels() == 1, "one put on again in the game before the save stays, the rest is off (%d on)", jewels());
        off(dNecklace);
        metaped::simMark = 0, g_fakeHeld.clear(), simVhExports().clear();
        // the game dresses her itself: a look put back, twice, the second time with the jewellery in what it put on
        dee();
        offAll();
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes}), watch(600);
        CHECK(none(), "the game dressed her as herself and the look went back on: still off (%d on)", jewels());
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes, dNecklace}), watch(600);
        CHECK(none(), "with the necklace in what the game put on: not taken for a pick, still off (%d on)", jewels());
        // a load, a sleep: the screen goes black and she comes back in the look as the game had kept it, jewellery and all
        g_fadedOut = true, watch(60);
        fillIn(lucia);
        g_fadedOut = false, watch(600);
        CHECK(none(), "a load that brings her back with it: off again (%d on)", jewels());
        off(tank), off(hat);
        simLook.push_back(kTank), simDefs.push_back(tank);  // the top, which hides the body under it
        watch(600), g_fadedOut = true, watch(60), g_fadedOut = false, metaped::simRebuilds = 0, watch(600);
        CHECK(isOn(tank) && !metaped::simRebuilds, "a top the game put on in play and still there after a sleep: left alone");
        off(tank), watch(600), g_fadedOut = true, watch(60);
        simLook.push_back(kTank), simDefs.push_back(tank);
        g_fadedOut = false, metaped::simRebuilds = 0, watch(600);
        CHECK(!isOn(tank) && metaped::simRebuilds == 1 && isOn(dHead), "a top you took off that a load brings back: off again, and she's built once so the body under it shows (%d)", metaped::simRebuilds);
        simLook.push_back(0x284F1925u), simDefs.push_back(dNecklace), watch(600);
        g_fadedOut = true, watch(60), g_fadedOut = false, watch(600);
        CHECK(isOn(dNecklace) && jewels() == 1, "the necklace put on again by a shop of the game: it stays on through a sleep (%d on)", jewels());
        off(dNecklace);
        put(dNecklace);
        watch(600);
        g_fadedOut = true, watch(60), g_fadedOut = false, watch(600);
        CHECK(isOn(dNecklace) && jewels() == 1, "the necklace put on again: it stays on (%d on)", jewels());
        offAll();
        wearlook::testReset();  // the game starts again
        dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
        watch(600);
        CHECK(isOn(dHead) && none(), "the look going on again at game start: still off (%d on)", jewels());
        dee();
        CHECK(all(), "and the character saved with it brings it all back (%d on)", jewels());
        settle(300);

        printf("== a look the game takes nothing over any more (1.4.1)\n");
        {   // Nate's log, 25 Dec 03:36: 11 tops picked over a saved character's look, every one refused, what she wore as well
            metaped::simRebuild = nullptr;
            settle(300), load("SP Characters", "Load Anna"), watch(300);
            put(cutoffs);
            CHECK(isOn(cutoffs) && isOn(tank), "a pick over the look goes on");
            const std::set<uint64_t> had(simDefs.begin(), simDefs.end());
            wardrobe::simKeeps = true;
            g_respawns = 0, g_fakeNever = {cPants};
            put(cPants);
            CHECK(g_respawns == 0 && !isOn(cPants) && std::set<uint64_t>(simDefs.begin(), simDefs.end()) == had, "one piece refused by itself: nobody is built afresh, all of it stays");
            g_fakeNever.clear();
            g_fakeStuck = true;
            put(aTee);
            auto want = had;
            want.insert(aTee);
            CHECK(g_respawns == 1 && isOn(aHead), "everything refused: built afresh once, in the same look (%d)", g_respawns);
            const std::set<uint64_t> now(simDefs.begin(), simDefs.end());
            CHECK(now == want || (want.erase(tank), now == want), "with all she wore, and the piece picked");
            if (now != want) for (uint64_t d : want) if (!now.count(d)) printf("        missing %08X\n", uint32_t(d));
            if (now != want) for (uint64_t d : now) if (!want.count(d)) printf("        extra %08X\n", uint32_t(d));
            g_respawns = 0;
            put(hat), put(shades);
            CHECK(g_respawns == 0, "and picks go on as before after it");
            g_fakeStuck = true, metaped::simRebuild = nullptr;
            const auto respawn = g_onRespawn;
            g_onRespawn = [&] { respawn(), g_fakeStuck = true; };  // a build that doesn't help
            put(cPants), put(racer), put(cPants);
            CHECK(g_respawns == 1, "a build that doesn't help: not done again at every pick (%d)", g_respawns);
            g_onRespawn = respawn, g_fakeStuck = false, wardrobe::simKeeps = false;
            g_simTime += 200.0;
        }
        printf("== picked in the game while it writes a save (1.4.2)\n");
        // Nate, 26 Dec: "when i edit in their mod tattoos it shows in our menu but not on her body": buying one starts a save, and
        // it was taken for the game's own doing and taken off. For whoever is on Lucia, a woman or a man (Jason: with Hugo, below).
        for (const int body : {0, 1}) {
            const uint32_t kInk = 0x0D1F1B4Du, inkA = 0x2FD7BD5Du, inkB = 0xCF1CBBCFu;  // Cyber Glyph Butterfly, Vice City Narcos Couple
            const int genderWas = metaped::simGender;
            const char* who = body ? "a man's body on Lucia" : "a woman's body on Lucia";
            metaped::simGender = body;
            g_fakeCat[inkA] = g_fakeCat[inkB] = kInk;
            metaped::simRebuild = nullptr, settle(300), load("My Characters", "Load Dee"), watch(600);
            offAll(), watch(300);
            std::vector<uint32_t> listed = {0x465039C2u};
            wardrobe::simWardrobe = [&] { return listed; };
            wardrobe::simKeeps = true;
            simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(&fakeHoldSaves);
            simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
            auto come = [&](uint32_t it) { simLook.push_back(g_fakeCat[it]), simDefs.push_back(it); };
            auto go = [&](uint32_t it) { metaped::removeItem(lucia, it, nullptr); };
            auto list = [&](uint32_t it, bool is) { listed.erase(std::remove(listed.begin(), listed.end(), it), listed.end()); if (is) listed.push_back(it); };
            auto during = [&](const std::function<void()>& what) {
                metaped::simMark = 0xAAAA, g_fakeHeld[0xD058819Fu] = 0x77770001u;
                g_simTime += 700.0, safeTick(60);
                g_saveWaits = 1, g_saveRuns = 1;
                for (int i = 0; i < 900 && g_fakeHeld[0xD058819Fu]; ++i) safeTick(1);
                g_saveWaits = 0;
                what(), metaped::simMark = 0xBBBB, g_fakeHeld[0xD058819Fu] = 0x77770002u;
                safeTick(30 * 2), g_saveRuns = 0, safeTick(30 * 6);
            };
            during([] {});
            during([&] { come(inkA), list(inkA, true); });
            CHECK(isOn(inkA) && isOn(dHead), "%s: a tattoo bought while the save it starts is written stays on", who);
            during([] {}), watch(300);
            CHECK(isOn(inkA), "%s: and through the next one", who);
            during([&] { come(inkB), list(inkB, true); });
            CHECK(isOn(inkA) && isOn(inkB), "%s: a second one beside it: both", who);
            during([&] { go(inkA), list(inkA, false); });
            CHECK(!isOn(inkA) && isOn(inkB), "%s: one taken off there meanwhile stays off, the other stays", who);
            during([&] { go(inkB); });
            CHECK(isOn(inkB), "%s: one the game itself loses in a save goes back on, as before", who);
            std::string savedAs;
            text = saveNow(false, "2FD7BD5D", &savedAs);
            CHECK(text.find("CF1CBBCF") != std::string::npos && text.find("2FD7BD5D") == std::string::npos, "%s: a character saved now holds the one that's on, not the other", who);
            off(inkB), list(inkB, false), watch(300);
            during([] {});
            during([&] { come(inkB), list(inkB, true); });
            CHECK(isOn(inkB), "%s: taken off in this menu and bought again: on", who);
            off(inkB), list(inkB, false), watch(300);
            during([&] { come(inkB); });
            CHECK(!isOn(inkB), "%s: one taken off here that the game fills in, not listed: off again", who);
            // clothes and jewellery the same way: what's picked stays and takes the place of the old, what the game fills in doesn't
            during([&] { go(hat), come(shades), come(jeans), go(cutoffs), list(shades, true), list(jeans, true); });
            CHECK(isOn(jeans) && isOn(shades) && isOn(hat) && !isOn(cutoffs), "%s: jeans and shades picked meanwhile: on, the jeans in place of the shorts, and the hat the game lost is back", who);
            during([&] { go(jeans), come(cutoffs); });
            CHECK(isOn(jeans) && !isOn(cutoffs), "%s: old shorts the game puts on by itself: the jeans are back", who);
            during([&] { fillIn(lucia); for (const auto& j : dJewels) list(j.first, true); });
            CHECK(!jewels(), "%s: jewellery taken off that the game brings back, listed too: off again (%d on)", who, jewels());
            during([&] { come(cPants), list(cPants, false), go(jeans); });
            CHECK(isOn(jeans) && !isOn(cPants), "%s: and never without pants", who);
            // Nate, the same day: "i want the changes to apply to that current ped not just lucia and jason": nails, makeup, brows, hair
            // and its colour, each in place of what was there, in a save and out of one
            {
                const uint32_t kNailCat = 0xB7F3ECA1u, kBrowCat = 0xC9469A2Bu, nailA = 0x11CF6789u, nailB = 0x6C4B9D76u, lipA = 0xD7286217u, lipB = 0x747A2E80u, browA = 0x87DC3486u, browB = 0xC5853363u, bob = 0xFBE074E4u, blonde = 0x1F0805BFu;
                g_fakeCat[nailA] = g_fakeCat[nailB] = kNailCat, g_fakeCat[lipA] = g_fakeCat[lipB] = kLips, g_fakeCat[browA] = g_fakeCat[browB] = kBrowCat, g_fakeCat[bob] = kHair, g_fakeCat[blonde] = kHairColour;
                for (uint32_t it : {nailA, lipA, browA}) come(it), list(it, true);
                during([] {}), watch(300);
                CHECK(isOn(nailA) && isOn(lipA) && isOn(browA), "%s: nails, lipstick and brows on in play", who);
                const std::vector<std::array<uint32_t, 2>> swaps = {{nailA, nailB}, {lipA, lipB}, {browA, browB}, {dHair, bob}, {red, blonde}};
                for (const auto& x : swaps) {
                    during([&] { go(x[0]), come(x[1]), list(x[0], false), list(x[1], true); });
                    CHECK(isOn(x[1]) && !isOn(x[0]) && isOn(dHead), "%s: %s changed there while a save is written: the new one stays", who, metaped::name(g_fakeCat[x[1]]).c_str());
                }
                during([] {}), watch(900);
                CHECK(isOn(nailB) && isOn(lipB) && isOn(browB) && isOn(bob) && isOn(blonde) && isOn(dHead), "%s: all of them still on after the next save and half a minute", who);
                for (const auto& x : swaps) go(x[1]), come(x[0]), list(x[1], false), list(x[0], true);
                watch(900), during([] {});
                CHECK(isOn(nailA) && isOn(lipA) && isOn(browA) && isOn(dHair) && isOn(red) && !isOn(bob) && isOn(dHead), "%s: changed there with no save going on: they stay too, and through a save", who);
            }
            // Nate, 26 Dec 22:56, on the first 1.4.2: "tattoos are still not saving", "only one did under boob". His log, 17:53:57 to
            // 17:54:29, in its own order: the tattoo is listed as worn BEFORE the save starts, goes on her while it's written, four of
            // them seconds apart, the last two while the look is being built; her own hoodie comes on once she has no top; the
            // wardrobe's list loses the one bought before
            for (const bool bare : {false, true}) {
                auto live = [](int k) { for (int i = 0; i < k; ++i) frame(), wearlook::tick(g_simTime), failsafe::tick(g_simTime), faces::tick(g_simTime), jobs::runPosted(); };
                const uint32_t kPlace[4] = {kInk, 0x18C93ACDu, 0x2E3FF261u, 0xA87A2E0Fu};
                const uint32_t ink[4] = {inkA, 0x95BA96A9u, 0x62712D77u, 0xF6D91D40u}, hoodie = 0x1BE2FD88u, kHoodies = 0x0EEEDD01u;
                const std::string how = std::string(who) + (bare ? ", no top on" : ", dressed");
                for (int i = 0; i < 4; ++i) g_fakeCat[ink[i]] = kPlace[i];
                g_fakeCat[hoodie] = kHoodies;
                settle(300), load("My Characters", "Load Dee"), watch(600);
                offAll(), watch(300);
                put(cutoffs), put(hat), put(shades);
                if (bare) { if (isOn(tank)) off(tank); } else put(tank);
                listed = {0x465039C2u}, watch(900);
                during([] {}), watch(300);
                const auto clothes = [&] { return isOn(cutoffs) && isOn(hat) && isOn(shades) && isOn(tank) == !bare && !isOn(hoodie); };
                CHECK(clothes() && isOn(dHead), "%s: before the parlor", how.c_str());
                int last = -1;
                auto buy = [&](int i) {  // as the game does it: listed (the one before it gone from the list), then the save
                    if (last >= 0) list(ink[last], false);
                    list(ink[i], true), last = i;
                };
                auto save = [&](int i) {
                    metaped::simMark = 0xAAAA, g_fakeHeld[0xD058819Fu] = 0x77770001u;
                    g_saveWaits = 1, g_saveRuns = 1;
                    for (int k = 0; k < 900 && g_fakeHeld[0xD058819Fu]; ++k) live(1);
                    g_saveWaits = 0;
                    if (i >= 0) come(ink[i]);
                    if (i >= 0 && bare) come(hoodie), list(hoodie, true);
                    metaped::simMark = 0xBBBB, g_fakeHeld[0xD058819Fu] = 0x77770002u;
                    live(30 * 2), g_saveRuns = 0, live(30 * 4);
                };
                for (int i = 0; i < 4; ++i) {
                    if (i == 2) {  // bought while the look is built after the save before
                        int once = 0;
                        const auto was = metaped::simRebuild;
                        metaped::simRebuild = [&](const Ped&) { if (!once++) { buy(2), come(ink[2]); if (bare) come(hoodie); } return true; };
                        wearlook::bake(game::me());
                        metaped::simRebuild = was;
                        CHECK(once == 1 && isOn(ink[2]), "%s: tattoo 3, bought while the look is built: on", how.c_str());
                        save(-1);
                    } else buy(i), save(i);
                    live(30 * 5);
                    int n = 0;
                    for (int k = 0; k <= i; ++k) n += isOn(ink[k]);
                    CHECK(n == i + 1 && clothes() && isOn(dHead), "%s: tattoo %d bought: all %d on, and no clothes changed (%d on, clothes %s)", how.c_str(), i + 1, i + 1, n, clothes() ? "as before" : "CHANGED");
                }
                watch(900), save(-1), live(30 * 5), wearlook::bake(game::me()), live(30 * 5);
                int n = 0;
                for (uint32_t it : ink) n += isOn(it);
                CHECK(n == 4 && clothes(), "%s: half a minute, a save and a build later: all four (%d)", how.c_str(), n);
                std::string as;
                const std::string file = saveNow(false, "95BA96A9", &as);
                CHECK(file.find("2FD7BD5D") != std::string::npos && file.find("95BA96A9") != std::string::npos && file.find("62712D77") != std::string::npos && file.find("F6D91D40") != std::string::npos,
                      "%s: and a character saved now holds all four", how.c_str());
                CHECK(wearlook::putOnAgain() && (live(30 * 5), true) && isOn(ink[0]) && isOn(ink[1]) && isOn(ink[2]) && isOn(ink[3]), "%s: the look put on again: all four", how.c_str());
                // taken off at the parlor: off, and it stays off
                list(ink[3], false), go(ink[3]), save(-1), live(30 * 5), wearlook::bake(game::me());
                CHECK(!isOn(ink[3]) && isOn(ink[0]) && isOn(ink[1]) && isOn(ink[2]), "%s: one taken off there: only that one is off, after a build too", how.c_str());
                last = -1, buy(3), save(3), live(30 * 5);
                CHECK(isOn(ink[3]) && isOn(ink[0]), "%s: and bought again: on", how.c_str());
                off(ink[3]), list(ink[3], false), live(300);
                last = -1, buy(3), save(3), live(30 * 5);
                CHECK(isOn(ink[3]) && isOn(ink[0]), "%s: taken off in this menu and bought there, no save between: on", how.c_str());
                // hair picked there: the clothes stay
                g_fakeCat[0xFBE074E4u] = kHair;
                list(hat, true), live(30 * 8);
                list(0xFBE074E4u, true), live(30 * 8);
                CHECK(isOn(cutoffs) && isOn(shades) && isOn(ink[0]), "%s: a hairstyle picked in the game with nothing said of the clothes: the clothes and tattoos stay", how.c_str());
                listed = {0x465039C2u};
                for (uint32_t it : ink) go(it);
                go(hoodie);
            }
            // Wearing Now over a look: what's on them, not what only the game's wardrobe lists
            {
                const uint64_t base = 0xAA00000000000001ull;
                g_inventory = {{base, 0, 0x11111111u, false}, {base + 1, base, 0x4F31C2D3u, false}, {base + 2, base, 0x4F31C2D3u, false},
                               {base + 3, base + 1, 0x350BCC77u, false}, {base + 4, base + 2, 0x350BCC77u, false},
                               {base + 10, base + 3, 0x28B9713Fu, true}, {base + 11, base + 4, 0xF31883A7u, true}, {base + 20, base + 4, inkA, true}, {base + 21, base + 4, inkB, true}};
                come(inkA);
                std::vector<std::string> rows;
                wardrobe::testWearingNow(&rows, "");
                int a = 0, b = 0;
                for (const std::string& r : rows) a += r.find("Cyber Glyph Butterfly") == 0, b += r.find("Vice City Narcos Couple") == 0;
                CHECK(a == 1 && b == 0, "%s: Wearing Now lists the tattoo that's on, not the one that isn't (%d %d of %zu rows)", who, a, b, rows.size());
                go(inkA), g_inventory.clear();
            }
            wardrobe::simWardrobe = nullptr, wardrobe::simKeeps = false, metaped::simGender = genderWas;
            metaped::simMark = 0, g_fakeHeld.clear(), simVhExports().clear();
            settle(300);
        }
        printf("== what another mod put on is only on for now, until it's saved here (1.4.1)\n");
        // Nate, 25 Dec: "it onyl temporary saves when you exit their menu. unless of course you save it as an out fit or character
        // in our menu". A hair colour drawn again and the end of an autosave write all she wears as the outfit the game holds for her.
        const uint32_t coat = 0xD70F19E8u, theirs = 0xE1A32480u, kJackets = 0xB82D0DBAu;
        g_fakeCat[coat] = kJackets, g_fakeCat[theirs] = kPants;
        kits::simWorn = {{coat, 0x44E21C90u}, {theirs, 0x44E21C90u}};
        const auto keylessWas = metaped::simKeyless;
        metaped::simKeyless.insert({coat, theirs});
        auto otherOn = [&](uint32_t it) { simLook.push_back(g_fakeCat[it]), simDefs.push_back(it); };
        auto otherOff = [&](uint32_t it) { metaped::removeItem(lucia, it, nullptr); };
        const std::vector<uint32_t> herself = {lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes};
        auto redressed = [&](uint32_t with) { auto v = herself; v.push_back(with); dressLucia(v), watch(600); };  // from the outfit the game holds
        auto filled = [&](uint32_t with) { metaped::simRebuild = [&, with](const Ped&) { if (!isOn(with)) otherOn(with); return true; }; };
        auto held = [&] { wardrobe::keepInSave(lucia, 0xD058819Fu); };
        auto legs = [&] { return int(isOn(cPants)) + isOn(jeans) + isOn(cutoffs) + isOn(theirs); };
        character("ld-cleo-pants.json", "Load Cleo Pants", tokens({tank, hat, cPants, cHair, red}), shapeOf(kCleo, 0, style({cHair, red}), true));
        character("ld-cleo-jeans.json", "Load Cleo Jeans", tokens({tank, hat, jeans, cHair, red}), shapeOf(kCleo, 0, style({cHair, red}), true));
        made.push_back(both + "ld-cleo-pants.json"), made.push_back(both + "ld-cleo-jeans.json");
        auto cleo = [&](const char* name) { metaped::simRebuild = nullptr, settle(300), load("SP Characters", name), watch(600); };
        simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(&fakeHoldSaves);
        simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
        cleo("Load Cleo Pants");
        CHECK(isOn(cPants) && isOn(tank) && !isOn(coat), "a character in the look's own pants");
        otherOn(coat), watch(300), wearlook::bake(lucia), held(), watch(300);
        CHECK(isOn(coat) && isOn(tank) && legs() == 1, "a coat from another mod: on through a build and a write");
        g_respawns = 0, metaped::simRebuilds = 0;
        const int looksThen = n.looks;
        CHECK(autosave(false) && isOn(coat) && n.looks == looksThen && !g_respawns && metaped::simRebuilds == 0, "and through an autosave: nothing built, nobody respawned");
        redressed(coat);
        CHECK(isOn(cHead) && !isOn(coat) && isOn(tank) && legs() == 1, "the game dressed her from what it holds, coat and all: the look is back without it, pants on");
        otherOn(coat), held(), watch(300);
        CHECK(isOn(coat), "put on again by that mod: it stays on while you play");
        otherOff(coat), watch(300), filled(coat);
        wearlook::bake(lucia), watch(300);
        CHECK(!isOn(coat), "taken off by it: the next build doesn't bring it back");
        const bool saved1 = autosave(false);
        otherOn(coat);  // (the game, while it wrote the save)
        CHECK(saved1 && isOn(coat), "in play again");
        otherOff(coat), watch(300);
        metaped::simRebuild = nullptr;
        otherOn(coat), held(), watch(300);
        wearlook::testReset();  // the game starts again, from a save that holds the coat
        filled(coat), redressed(coat);
        CHECK(isOn(cHead) && !isOn(coat) && legs() == 1, "after a restart: the look without the coat, pants on");
        // the other mod's pants in place of the look's own, and in place of saved ones: over, and the ones from before are back
        for (const auto& [who, own] : std::vector<std::pair<const char*, uint32_t>>{{"Load Cleo Pants", cPants}, {"Load Cleo Jeans", jeans}}) {
            cleo(who);
            otherOff(own), otherOn(theirs), watch(300), wearlook::bake(lucia), held(), watch(300);
            CHECK(isOn(theirs) && legs() == 1, "pants from another mod over %08X", own);
            put(shades);
            CHECK(isOn(theirs) && isOn(shades) && legs() == 1, "something picked here meanwhile: they stay on");
            metaped::simRebuild = refuse;
            wearlook::bake(lucia);
            metaped::simRebuild = nullptr;
            CHECK(isOn(theirs) && legs() == 1, "a build that fails: still on, no bare legs (%d)", legs());
            redressed(theirs);
            CHECK(!isOn(theirs) && isOn(own) && legs() == 1 && isOn(shades), "the look on again: %08X is back, never bare legs (%d)", own, legs());
        }
        // an outfit with no jacket over it, then one saved with it
        cleo("Load Cleo Pants");
        otherOn(coat), held(), watch(300);
        load("SP Outfits", "Load Outfit"), watch(300);
        redressed(coat);
        CHECK(!isOn(coat) && isOn(tank) && legs() == 1, "an outfit without a jacket put on under it: the coat still isn't kept");
        cleo("Load Cleo Pants");
        otherOn(coat), held(), watch(300);
        std::string coatName;
        const std::string withCoat = saveNow(true, "", &coatName);
        CHECK(withCoat.find("D70F19E8") != std::string::npos, "saved as an outfit: the coat is in it");
        filled(coat), redressed(coat);
        CHECK(isOn(coat) && isOn(tank) && legs() == 1, "and from then on it's hers: on again with the look");
        metaped::simRebuild = nullptr;
        off(coat), watch(300), filled(coat), redressed(coat);
        CHECK(!isOn(coat), "taken off here: off for good");
        metaped::simRebuild = nullptr;
        load("SP Outfits", coatName), watch(300), redressed(lTee);
        CHECK(isOn(coat) && legs() == 1, "the outfit saved with it brings it, and keeps it");
        // Nate's log, 25 Dec 03:15:46: the game built her again by itself, with keys that ask for two LODs, and nothing came after it
        auto logged = [&](size_t from, const std::string& a, const std::string& b) {
            int k = 0;
            for (size_t i = from; i < g_log.size(); ++i) k += g_log[i].find(a) != std::string::npos && g_log[i].find(b) != std::string::npos;
            return k;
        };
        metaped::simMark = 0x100000001ull;
        cleo("Load Cleo Pants");
        auto gameBuilds = [&](uint64_t mark) { metaped::simMark = mark; for (uint32_t it : {tank, hat, cPants}) metaped::simLods[it] = 3; };
        gameBuilds(0x200000001ull), metaped::simRebuilds = 0;
        const int looksNow = n.looks;
        watch(600);
        CHECK(metaped::simLods[tank] == 0x0F && metaped::simLods[hat] == 0x0F && metaped::simRebuilds == 0 && n.looks == looksNow && isOn(cPants) && legs() == 1, "built again by the game: her clothes are sharp again, nothing taken off, nothing built (%X %X)", metaped::simLods[tank], metaped::simLods[hat]);
        gameBuilds(0x200000002ull), watch(600);
        CHECK(metaped::simLods[tank] == 3, "only drawn otherwise: left alone");
        size_t from = g_log.size();
        for (uint64_t i = 3; i < 13; ++i) gameBuilds((i << 32) | 1), watch(600);
        CHECK(logged(from, "built Lucia again by itself", "") + logged(from, "more than 6 times", "") <= 7 && logged(from, "more than 6 times", "") == 1, "a game that keeps at it: six times in ten minutes at most");
        // 1.4.2 (Nate's log, 26 Dec 17:07:14: a jersey worn only for now in an earlier session, put on again on another mod's page: on
        // the list of what stays off, it was left out and stayed blurry for six minutes)
        g_simTime += 700.0;
        cleo("Load Cleo Pants");
        otherOn(coat), held(), watch(300), otherOff(coat), watch(300);
        wearlook::bake(lucia), watch(300);
        otherOn(coat), metaped::simLods[coat] = 3;
        gameBuilds(0x9900000001ull), watch(600);
        CHECK(isOn(coat) && metaped::simLods[coat] == 0x0F && metaped::simLods[tank] == 0x0F, "a coat another mod puts on a second time: sharp too, as the rest (%X %X)", metaped::simLods[coat], metaped::simLods[tank]);
        redressed(coat);
        CHECK(!isOn(coat) && legs() == 1, "and still only on for now");
        metaped::simMark = 0, metaped::simLods.clear();
        // a line for each piece another mod puts on
        auto seen = [&](int k) { for (int i = 0; i < k; ++i) frame(), wardrobe::tick(g_simTime), wearlook::tick(g_simTime), jobs::runPosted(); };
        cleo("Load Cleo Pants"), seen(200), from = g_log.size();
        CHECK(!logged(from, "not put on with this menu:", ""), "nothing new on: no line");
        otherOn(coat), seen(120);
        CHECK(logged(from, "not put on with this menu: D70F19E8 (jackets), variant 44E21C90, in our other lists", "") == 1, "a coat another mod put on: its item, place, variant and list, once");
        const uint32_t strange = 0xE1A32481u;
        g_fakeCat[strange] = kTee;
        otherOn(strange), seen(120);
        CHECK(logged(from, "not put on with this menu: E1A32481 (tshirts), variant 44E21C90, in no list of ours", "") == 1, "one in no list");
        put(shades), seen(200);
        CHECK(!logged(from, "not put on with this menu: 815E5587", ""), "one picked here: no line");
        otherOff(strange), otherOff(coat);
        kits::simWorn.clear(), metaped::simKeyless = keylessWas;
        metaped::simMark = 0, g_fakeHeld.clear(), simVhExports().clear();
        settle(300);
    }
    printf("== what only the game's own people wear (1.3.9)\n");
    {
        // Nate: "theres way more hair styles in that mod than this one. can we get all of those into this menu?", "yes also do this
        // for all cosmetics ... i want all in the game not just purchasable ... again remember what we talked about with how outfits
        // save and all that". A piece: list, group, name, item, 1 men 2 women 0 both, pack.
        std::vector<std::vector<std::string>> people;
        wardrobe::testPeople(&people);
        auto itemOf = [](const std::vector<std::string>& r) { return uint32_t(strtoul(r[3].c_str(), nullptr, 16)); };
        std::map<std::string, int> count;
        std::set<uint32_t> items;
        std::set<std::string> names;
        std::map<uint64_t, std::vector<uint32_t>> brings;  // who -> what they bring in
        int twice = 0, listed = 0, nobody = 0, unworn = 0, child = 0, unnamed = 0, stranger = 0, otherPack = 0, wrongSex = 0;
        for (const auto& r : people) {
            const uint32_t it = itemOf(r);
            ++count[r[0]];
            twice += !items.insert(it).second, listed += wardrobe::testIsCatalog(it), unnamed += r[1].empty() || r[2].empty(), otherPack += r[5] != "44E21C90";
            for (const char* g : {"1", "2"})
                if (r[4] == "0" || r[4] == g) twice += !names.insert(r[0] + "/" + g + "/" + r[2]).second;
            std::vector<uint64_t> who = wardrobe::testPinsOf(it);
            if (who.empty()) {  // 1.4.1: nobody is known to wear it: here the third of the people who may is the one
                const std::vector<uint64_t> may = wardrobe::testLikely(it);
                ++unworn, nobody += may.size() < 3;
                if (may.size() < 3) continue;
                brings[may[2]].push_back(it);
                for (uint64_t m : may) child += wearlook::bodyOf(m) == 'k' || wearlook::bodyOf(m) == 'i';
                continue;
            }
            bool own = false;
            for (uint64_t m : who) {
                const char b = wearlook::bodyOf(m);
                child += b == 'k' || b == 'i', stranger += b == 0;
                own |= r[4] == "0" || ((b == 'm' || b == 'M') ? r[4] == "1" : r[4] == "2");
                brings[m].push_back(it);
            }
            wrongSex += !own;
        }
        CHECK(count["Hairstyles"] >= 400 && count["Facial Hair"] >= 90 && count["Hair Color"] >= 200 && count["Facial Hair & Brow Color"] >= 100 && count["Makeup"] >= 280 && count["Tattoos"] >= 1500 && count["Eyebrows"] >= 110 && count["Lashes"] >= 25 && count["Body Hair"] >= 170 && count["Skin Details"] >= 430 && count["Nails"] >= 230 && count["Grills"] >= 20 && count.size() == 12,
              "in the lists: %d hairstyles, %d beards, %d hair and %d beard colours, %d makeup, %d tattoos, %d brows, %d lashes, %d body hair, %d skin details", count["Hairstyles"], count["Facial Hair"], count["Hair Color"],
              count["Facial Hair & Brow Color"], count["Makeup"], count["Tattoos"], count["Eyebrows"], count["Lashes"], count["Body Hair"], count["Skin Details"]);
        CHECK(!twice && !listed && !unnamed && !otherPack && items.count(0x02B84EE7u) && items.count(0x87327A77u),
              "each once, with a name and a group of its own, none of them in the shops' lists already (from Nate's logs: Lucia's story hair and the cloned person's tattoo are there; %d %d %d %d)", twice, listed, unnamed, otherPack);
        CHECK(!nobody && !child && !stranger && !wrongSex && wardrobe::testPinsSorted(), "each is brought in by grown people of the game who wear it, or there are some who may (%d %d %d %d, %d of them)", nobody, child, stranger, wrongSex, unworn);
        // the pages: a list gets one row more, that one its groups, a group its pieces
        const std::map<std::string, uint32_t> placeOf = {{"Hairstyles", kHair}, {"Hair Color", kHairColour}, {"Makeup", kLips}, {"Tattoos", kTattoo}, {"Facial Hair", 0x44D2709Fu}, {"Facial Hair & Brow Color", 0x435C1AA9u}};
        auto placeFor = [&](const std::vector<std::string>& r) -> uint32_t {  // where the game puts one of the new kinds
            if (placeOf.count(r[0])) return placeOf.at(r[0]);
            if (r[0] == "Eyebrows") return r[1].rfind("Brow Colors", 0) == 0 ? 0xBC5D1108u : 0x7C50AD43u;
            if (r[0] == "Lashes") return r[1] == "Lash Colors" ? 0xBB5A1E47u : 0x83A664E7u;
            std::string k = r[1];  // "Leg Hair Colors" -> leghaircolor
            for (char& ch : k) ch = char(tolower(ch));
            k.erase(std::remove(k.begin(), k.end(), ' '), k.end());
            if (k.rfind("fullbodyhair", 0) == 0) k = "bodyhair";
            if (r[0] == "Body Hair") return util::joaat((k.size() > 6 && k.substr(k.size() - 6) == "colors" ? k.substr(0, k.size() - 1) : k).c_str());
            const size_t comma = r[2].find(", ");
            const std::string at = comma == std::string::npos ? "" : r[2].substr(comma + 2, 4);
            return util::joaat(((r[1] == "Freckles" ? "pigment_freckles" : r[1] == "Tan Lines" ? "environment_suntan" : "pigment_moles") + std::string(at == "Face" ? "_head" : at == "Legs" ? "_legs" : "_body")).c_str());
        };
        for (const auto& r : people) g_fakeCat[itemOf(r)] = placeFor(r);
        auto letGo = [&] { metaped::simUnregistered = items, metaped::simRequests.clear(); };  // as in the game: it knows none of them until somebody who wears one is in
        letGo();
        metaped::simStrict = items;  // and only by a key with the body's own value (0 for women and men alike, from Nate's logs)
        looks::simPin = [&](uint64_t model) { for (uint32_t it : brings[model]) metaped::simUnregistered.erase(it); };
        auto home = [&] { while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK); };
        auto openPage = [&](const std::vector<std::string>& way) {
            home();
            for (const std::string& w : way) {
                if (!goTo(w)) {
                    printf("        no row \"%s\" on %s:", w.c_str(), page().title.c_str());
                    for (const ui::Item& i : page().items) printf(" [%s]", i.label.c_str());
                    printf("\n");
                    return false;
                }
                key(VK_RETURN), frames(2);
            }
            return true;
        };
        auto rowName = [](const std::vector<std::string>& r, bool both) { return both && r[4] != "0" ? r[2] + (r[4] == "1" ? " (Men's)" : " (Women's)") : r[2]; };
        auto pickOn = [&](const std::vector<std::string>& r, bool both) {  // through the pages, as a player does
            const std::string list = r[0] == "Facial Hair & Brow Color" ? "Facial Hair Color" : r[0];
            std::vector<std::string> way = {"Wardrobe", "Hair & Body"};
            if (list != "Hair Color") way.push_back(list);
            way.push_back("More " + list + (list.size() > 5 && list.substr(list.size() - 5) == "Color" ? "s" : "")), way.push_back(r[1]);
            if (!openPage(way) || !goTo(rowName(r, both))) return false;
            key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted();
            return true;
        };
        auto two = [&](const char* list, bool men) {  // two pieces of a list from two groups
            std::vector<std::vector<std::string>> v;
            for (const auto& r : people)
                if (r[0] == list && (r[4] == "0" || r[4] == (men ? "1" : "2")) && (v.empty() || r[1] != v[0][1])) { v.push_back(r); if (v.size() == 2) break; }
            return v;
        };
        load("SP Characters", "Load Cleo Clean"), settle(400);
        openPage({"Wardrobe", "Hair & Body"});
        CHECK(rowOf("Hairstyles") >= 0 && rowOf("More Hair Colors") == rowOf("Hairstyles") + 1 && rowOf("More Hairstyles") < 0 && rowOf("More Tattoos") < 0 && rowOf("Eyebrows") > 0 && rowOf("Lashes") > 0 && rowOf("Body Hair") < 0,
              "Hair & Body itself has three new rows, the hair colours, eyebrows and lashes, which had no page (%zu rows)", page().items.size());
        capture("9a-hair-and-body");
        openPage({"Wardrobe", "Hair & Body", "Hairstyles"});
        const int moreAt = rowOf("More Hairstyles"), firstStyle = rowOf("Beachy Waves");
        CHECK(moreAt >= 0 && moreAt < 4 && firstStyle > moreAt, "Hairstyles: one new row above the list, which is as it was (%d, %d)", moreAt, firstStyle);
        capture("9b-hairstyles");
        goTo("More Hairstyles"), key(VK_RETURN), frames(2);
        CHECK(page().title == "More Hairstyles" && page().items.size() < 20 && rowOf("Ponytails & Pigtails") > 0 && rowOf("Story Characters") == int(page().items.size()) - 1, "the groups, on one short page (%zu rows)", page().items.size());
        capture("9c-more-hairstyles");
        goTo("Ponytails & Pigtails"), key(VK_RETURN), frames(2);
        CHECK(page().title == "Ponytails & Pigtails" && page().items.size() > 25 && page().items.size() < 50, "a group's hairstyles (%zu rows)", page().items.size());
        capture("9d-ponytails");
        openPage({"Wardrobe", "Clothing", "Extra Pieces"});
        CHECK(rowOf("Hairstyles") < 0 && rowOf("Tattoos") < 0, "none of them among the clothes");
        // each kind: on through the pages, saved, off, and back by the save; what was taken off stays off
        struct Kind { const char* list; bool men; };
        const Kind kinds[] = {Kind{"Hairstyles", false}, Kind{"Hair Color", false}, Kind{"Makeup", false}, Kind{"Tattoos", false}, Kind{"Hairstyles", true}, Kind{"Facial Hair", true}, Kind{"Facial Hair & Brow Color", true}};
        CHECK(!system(("mkdir -p '" + g_root + "people-saves'").c_str()), "a folder for the saves");
        for (const Kind& k : kinds) {
            const auto v = two(k.list, k.men);
            const std::string what = std::string(k.list) + (k.men ? " (men's, with Both Genders)" : "");
            CHECK(v.size() == 2, "%s: two to try", what.c_str());
            if (v.size() != 2) continue;
            wardrobe::testBothGenders(k.men);
            const uint32_t a = itemOf(v[0]), b = itemOf(v[1]);
            const bool stays = v[0][0] != "Makeup" && v[0][0] != "Tattoos" && v[0][0] != "Facial Hair";  // no row takes hair or a colour off, as on the lists' own pages
            load("SP Characters", "Load Cleo Clean"), settle(300);
            letGo();
            const size_t logAt = g_log.size();
            const bool there = pickOn(v[0], k.men);
            const std::string line = "wardrobe: " + rowName(v[0], k.men) + " on Lucia: key ", sex = " gender " + std::to_string(metaped::simGender) + ",";  // the body's own value, men's pieces too
            const bool ownKey = std::any_of(g_log.begin() + long(logAt), g_log.end(), [&](const std::string& s) { return s.find(line) != std::string::npos && s.find(sex) != std::string::npos; });
            CHECK(there && isOn(a) && ownKey, "%s: \"%s\" goes on from its page, made for %s", what.c_str(), v[0][2].c_str(), v[0][4] == "0" ? "both" : k.men ? "men" : "women");
            const int at = rowOf(rowName(v[0], k.men));
            CHECK(at >= 0 && page().items[size_t(at)].value && page().items[size_t(at)].value() == "Wearing", "%s: its row says it's on", what.c_str());
            std::string inOutfit, inCharacter, without;
            const std::string o1 = saveNow(true, "", &inOutfit), c1 = saveNow(false, "", &inCharacter);
            CHECK(o1.find(v[0][3]) != std::string::npos && c1.find(v[0][3]) != std::string::npos, "%s: it's in the outfit and in the character", what.c_str());
            for (int f = 0; f < 2; ++f) {  // for tests/menu/codes.py: each made into a share code and read back
                FILE* out = fopen((g_root + "people-saves/" + (f ? "character" : "outfit") + (k.men ? "-men-" : "-") + std::to_string(&k - kinds) + "-" + v[0][3] + ".json").c_str(), "wb");
                if (out) fputs((f ? c1 : o1).c_str(), out), fclose(out);
            }
            settle(100);
            auto swapTo = [&] {  // the other one instead
                const bool ok = pickOn(v[1], k.men);
                if (isOn(a)) off(a);  // (the stand-in keeps two in one place; the game puts the new one in the old one's)
                return ok && isOn(b) && !isOn(a);
            };
            CHECK(swapTo(), "%s: another one, \"%s\"", what.c_str(), v[1][2].c_str());
            for (const char* list : {"SP Outfits", "SP Characters"}) {
                letGo();  // the game has let go of whoever brought it in
                load(list, list[3] == 'O' ? inOutfit : inCharacter), settle(100);
                CHECK(isOn(a) && !isOn(b), "%s: %s bring it back, and not the other one", what.c_str(), list);
                swapTo();
            }
            if (stays) continue;
            pickOn(v[1], k.men);  // its row again: off
            CHECK(!isOn(b), "%s: its row takes it off", what.c_str());
            const std::string o2 = saveNow(true, "", &without);
            CHECK(!o2.empty() && o2.find(v[1][3]) == std::string::npos && o2.find(v[0][3]) == std::string::npos, "%s: what was taken off isn't in the next save", what.c_str());
            pickOn(v[0], k.men);
            CHECK(isOn(a), "%s: on again", what.c_str());
            load("SP Outfits", without), settle(100);
            CHECK(!isOn(a) && !isOn(b), "%s: and it stays off with that save", what.c_str());
        }
        wardrobe::testBothGenders(false);
        // Preview While Browsing works on these pages too: on while the cursor rests on one, off again after it
        {
            faces::forgetSwaps(0);
            remove((g_root + "mods/SolaceVI/wear_look.ini").c_str());
            wearlook::testReset();
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});  // (it isn't for a character in someone's look)
            const auto v = two("Tattoos", false)[0];
            openPage({"Wardrobe", "Hair & Body", "Tattoos", "More Tattoos", v[1]});
            goTo("Preview While Browsing"), key(VK_RETURN);
            auto rest = [&] { for (int i = 0; i < 60; ++i) frame(), wardrobe::tick(g_simTime), jobs::runPosted(); };
            const int first = rowOf(v[2]);
            goTo(v[2]), rest();
            const bool shown = first >= 0 && isOn(itemOf(v));
            key(VK_DOWN), rest();
            const bool moved = !isOn(itemOf(v));
            home(), rest();
            int left = 0;
            for (const auto& r : people) left += isOn(itemOf(r));
            CHECK(shown && moved && !left, "Preview While Browsing: a tattoo shows while the cursor rests on it, and is gone after (%d %d %d)", shown, moved, left);
            openPage({"Wardrobe", "Hair & Body", "Tattoos"}), goTo("Preview While Browsing"), key(VK_RETURN);
        }
        // on Lucia as herself: a build of the game's own (a shirt picked, a hair colour drawn) knows none of them; they stay on
        {
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
            const auto tat = two("Tattoos", false)[0], lip = two("Makeup", false)[1], hair = two("Hairstyles", false)[0], hair2 = two("Hairstyles", false)[1];
            const bool all = pickOn(tat, false) && pickOn(lip, false) && pickOn(hair, false) && isOn(itemOf(tat)) && isOn(itemOf(lip)) && isOn(itemOf(hair));
            auto fresh = [&] { dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes}); };
            metaped::simRebuild = [&](const Ped&) { fresh(); return true; };
            wardrobe::rebuildKeeping(lucia, "a build");
            const bool drawn = isOn(itemOf(tat)) && isOn(itemOf(lip)) && isOn(itemOf(hair));
            metaped::simRebuild = nullptr;
            const int back = wardrobe::testPeopleKept(fresh, lTee, true);
            CHECK(all && drawn && back == 3 && isOn(itemOf(tat)) && isOn(itemOf(lip)) && isOn(itemOf(hair)), "a tattoo, makeup and a hairstyle stay on when the game builds her again (%d %d %d)", all, drawn, back);
            const int other = wardrobe::testPeopleKept([&] { fresh(); }, itemOf(hair2), true), gone = wardrobe::testPeopleKept(fresh, itemOf(tat), false);
            CHECK(other == 2 && !isOn(itemOf(hair)) && gone == 1 && !isOn(itemOf(tat)) && isOn(itemOf(lip)), "but not the hairstyle another one took the place of, nor a tattoo taken off (%d %d)", other, gone);
        }
        // 1.4.1, Search All Clothing (Nate: "a search bar at top of clothing tab", with the extras under "extra pieces - may not work")
        {
            wardrobe::testBothGenders(false);
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
            auto lower = [](std::string s) { for (char& ch : s) ch = char(tolower(ch)); return s; };
            auto val = [&](size_t i) { const ui::Item& it = page().items[i]; return it.value ? it.value() : std::string(); };
            auto barAt = [&](const std::string& t) { for (size_t i = 0; i < page().items.size(); ++i) if (page().items[i].section == t) return int(i); return -1; };
            const std::string kExtraBar = "Extra pieces - may not work";
            auto itemIn = [](const std::string& desc) { const size_t at = desc.find("Item 0x"); return at == std::string::npos ? 0u : uint32_t(strtoul(desc.c_str() + at + 7, nullptr, 16)); };
            auto look = [&](const char* words) {  // typed on Clothing, as a player does
                if (page().title != "Clothing") openPage({"Wardrobe", "Clothing"});
                goTo("Search All Clothing"), key(VK_RETURN), type(words), key(VK_RETURN), frames(2);
                return page().title == "Search All Clothing";
            };
            auto found = [&](const std::string& bar) { const int at = barAt(bar); return at < 0 ? 0 : atoi(page().items[size_t(at)].sectionNote.c_str()); };
            auto rows = [&](bool extras) {  // the pieces' rows under a bar
                std::vector<size_t> v;
                const int from = barAt(extras ? kExtraBar : "Clothing"), next = barAt(kExtraBar);
                for (size_t i = from < 0 ? page().items.size() : size_t(from); i < page().items.size() && (extras || next < 0 || int(i) < next); ++i)
                    if (page().items[i].label != "Show More") v.push_back(i);
                return v;
            };
            openPage({"Wardrobe", "Clothing"});
            std::vector<std::string> was;
            for (const ui::Item& i : page().items) was.push_back(i.section + "/" + i.label);
            const int top = rowOf("Search All Clothing");  // (under the line that this stand-in has no wardrobe to read)
            CHECK(top == 1 && page().items[2].section == "Tops and jackets" && rowOf("Extra Pieces") > 0, "Clothing has the search at its top, over the lists as they were (%zu rows)", was.size());
            goTo("Search All Clothing"), capture("9k-clothing");
            // the lists themselves say what there is: each page gone through, against one search
            int inLists = 0, listPages = 0;
            const int extraRow = rowOf("Extra Pieces");
            for (int i = top + 1; i < int(was.size()); ++i) {
                if (i == extraRow) continue;
                key(VK_HOME);
                for (int k = 0; k < i; ++k) key(VK_DOWN);
                key(VK_RETURN), ++listPages;
                for (const ui::Item& it : page().items) inLists += lower(it.label).find("leopard") != std::string::npos;
                key(VK_BACK);
            }
            bool each = look("leopard");
            const std::vector<size_t> leopards = rows(false);
            for (size_t i : leopards) each = each && lower(page().items[i].label).find("leopard") != std::string::npos && !val(i).empty() && page().items[i].desc.find(". ") != std::string::npos;
            CHECK(each && inLists > 5 && int(leopards.size()) == inLists && found("Clothing") == inLists && barAt(kExtraBar) < 0 && ui::selected() == int(leopards[0]),
                  "\"leopard\" finds what the %d lists have with it, %d, with the cursor on the first", listPages, inLists);
            key(VK_BACK), frames(2);
            std::vector<std::string> after;
            for (const ui::Item& i : page().items) after.push_back(i.section + "/" + i.label);
            CHECK(page().title == "Clothing" && after == was, "Back is back to Clothing as it was");
            // the extras after the shops', under their own title; each says its list
            each = look("hoodie");
            const std::vector<size_t> shop = rows(false), extras = rows(true);
            for (size_t i : shop) each = each && val(i) == "Hoodies" && page().items[i].desc.rfind("Hoodies. ", 0) == 0;
            for (size_t i : extras) each = each && !val(i).empty() && page().items[i].desc.find("pack 0x") != std::string::npos;
            CHECK(each && shop.size() > 20 && extras.size() > 20 && shop.back() < extras.front() && drawn("Hoodies"), "\"hoodie\": %zu of the shops' first, then %zu under \"%s\", each with its list", shop.size(), extras.size(), kExtraBar.c_str());
            capture("9l-search-hoodie");
            for (int i = ui::selected(); i < int(extras.front()) + 2; ++i) key(VK_DOWN);
            capture("9m-search-extras");
            CHECK(drawn(kExtraBar), "the title is over them on the page");
            // the pieces kit_rows.py added are found like the rest (a long sleeve top in fishnet is one)
            each = look("tights base layer top 2");
            int netted = 0;
            for (size_t i : rows(true)) netted += itemIn(page().items[i].desc) == 0x11A1BDCFu && val(i) == "T-Shirts";
            CHECK(each && found(kExtraBar) >= 30 && netted == 1, "the pieces only the game's people wear come up too, under the same title (%d)", found(kExtraBar));
            {
                const auto t0 = std::chrono::steady_clock::now();
                each = look("s");
                const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
                CHECK(each && found(kExtraBar) > 5000, "a letter nearly everything has: %d extras, %.0f ms with the typing", found(kExtraBar), ms);
            }
            // on and off from the results, the shops' and an extra one (over a look, where a pick needs no wardrobe build: the
            // stand-in has no wardrobe to build her from)
            load("SP Characters", "Load Cleo Clean"), settle(300);
            for (const bool ex : {false, true}) {
                each = look("hoodie");
                const std::vector<size_t> v = rows(ex);
                size_t at = v[1];
                const std::string name = page().items[at].label;
                const uint32_t id = itemIn(page().items[at].desc);
                g_fakeCat[id] = kTee;
                for (int i = ui::selected(); i < int(at); ++i) key(VK_DOWN);
                key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted(), ui::refresh();
                const bool on = isOn(id), says = page().items[at].label == name && val(at) == "Wearing" && ui::selected() == int(at);
                if (!ex) capture("9n-search-wearing");
                key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted(), ui::refresh();
                CHECK(on && says && !isOn(id) && val(at) == (ex ? val(v[0]) : "Hoodies"), "%s: \"%s\" goes on from the results, says Wearing, and off again (%d %d %d)", ex ? "an extra one" : "one of the shops'", name.c_str(), on, says, isOn(id));
            }
            // whose: hers alone, his alone, or both with Both Genders on
            auto sexes = [&] {
                int m = 0, w = 0;
                for (const bool ex : {false, true}) for (size_t i : rows(ex)) {
                    const std::string& d = page().items[i].desc;
                    if (!ex) m += d.find(" Men's.") != std::string::npos, w += d.find(" Women's.") != std::string::npos;
                }
                return std::make_pair(m, w);
            };
            look("jacket");
            const auto her = sexes();
            const int herExtras = found(kExtraBar);
            wardrobe::testBothGenders(true), look("jacket");
            const int bothFound = found("Clothing"), bothExtras = found(kExtraBar);
            const bool tagged = page().items[rows(true)[0]].label.find("en's)") != std::string::npos;
            wardrobe::testBothGenders(false), look("jacket");
            const int herFound = found("Clothing");
            g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull;
            openPage({"Wardrobe", "Clothing"}), look("jacket");
            const auto his = sexes();
            const int hisFound = found("Clothing"), hisExtras = found(kExtraBar);
            g_leadHash = 0xD058819Fu, g_leadModel = 0x6B13B6B43F959856ull;
            CHECK(!her.first && her.second > 20 && his.first > 20 && !his.second && herFound + hisFound == bothFound && herExtras + hisExtras == bothExtras && tagged,
                  "Lucia's search lists women's, Jason's men's, and Both Genders all of them with whose they are (%d + %d = %d, extras %d + %d = %d)", herFound, hisFound, bothFound, herExtras, hisExtras, bothExtras);
            // words: all of them, a list's name counts, how people write them
            openPage({"Wardrobe", "Clothing"}), each = look("black jacket");
            for (size_t i : rows(false)) each = each && lower(page().items[i].label).find("black") != std::string::npos && (lower(page().items[i].label).find("jacket") != std::string::npos || page().items[i].desc.rfind("Jackets", 0) == 0);
            CHECK(each && rows(false).size() > 5, "two words: both, in the name or its list's (%d black jackets)", found("Clothing"));
            look("grey"), each = found("Clothing") > 50;
            look("gray"), each = each && found("Clothing") > 50;
            look("tshirt"), each = each && found("Clothing") > 100 && lower(page().items[rows(false)[0]].label).find("t-shirt") != std::string::npos;
            look("beanies"), each = each && found("Clothing") > 0;
            CHECK(each, "grey, tshirt and beanies find the game's Gray, T-Shirt and Beanie");
            look("shorts"), each = true;
            for (size_t i : rows(false)) each = each && page().items[i].desc.rfind("Shorts", 0) == 0;
            CHECK(each && !rows(false).empty(), "\"shorts\" are shorts, not short sleeves");
            look("police"), each = !rows(true).empty();
            CHECK(each, "\"police\" finds the extra pieces of that group (%d)", found(kExtraBar));
            look("red"), each = true;
            for (size_t i : rows(false)) each = each && std::regex_search(lower(page().items[i].label), std::regex("(^|[^a-z0-9])red"));
            CHECK(each && rows(false).size() == 60, "\"red\": the red ones before the layered ones");
            // too many: the first ones, and it says so
            look("black");
            const int all = found("Clothing"), show = rowOf("Show More");
            const std::string note = page().items[size_t(barAt("Clothing"))].sectionNote;
            const bool capped = rows(false).size() == 60 && show > 0 && val(size_t(show)) == util::fmt("%d left", all - 60) && note == util::fmt("%d found, the first 60 shown", all);
            for (int i = ui::selected(); i < show; ++i) key(VK_DOWN);
            capture("9o-search-more");
            key(VK_RETURN), frames(2);
            CHECK(all > 200 && capped && rows(false).size() == 120 && ui::selected() == show && page().items[size_t(show)].label != "Show More" && look("black") && rows(false).size() == 60,
                  "\"black\": %s; Show More goes on from there, and a new search starts afresh", note.c_str());
            {   // the page is made again after each piece put on: how long that takes with everything in it
                const timespec t0 = [] { timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t; }();
                look("e");
                for (int i = 0; i < 20; ++i) ui::refresh();
                timespec t1;
                clock_gettime(CLOCK_MONOTONIC, &t1);
                const double ms = (double(t1.tv_sec - t0.tv_sec) * 1e3 + double(t1.tv_nsec - t0.tv_nsec) / 1e6) / 21;
                CHECK(found("Clothing") + found(kExtraBar) > 5000 && ms < 100, "a search that finds %d pieces is made in %.1f ms", found("Clothing") + found(kExtraBar), ms);
            }
            // nothing, no words, called off, cleared
            look("zebrafish");
            CHECK(rows(false).empty() && rows(true).empty() && barAt("Nothing found") > 0, "nothing found says so");
            capture("9p-search-nothing");
            goTo("Clear Search"), key(VK_RETURN), frames(2);
            CHECK(page().title == "Clothing" && rowOf("Search All Clothing") == top, "Clear Search goes back to Clothing");
            goTo("Search All Clothing"), key(VK_RETURN), key(VK_RETURN), frames(2);
            const bool off1 = page().title == "Clothing";
            goTo("Search All Clothing"), key(VK_RETURN), key(VK_ESCAPE), frames(2);
            const bool off2 = page().title == "Clothing";
            goTo("Search All Clothing"), key(VK_RETURN), type("ab"), key(VK_BACK), key(VK_BACK);
            const bool stays = ui::textInputLiveActive() && page().filter.empty();
            key(VK_BACK), frames(2);
            CHECK(off1 && off2 && stays && page().title == "Clothing", "nothing typed: Enter, Esc or Backspace go back to Clothing (%d %d %d)", off1, off2, stays);
            // it finds as you type: every letter
            goTo("Search All Clothing"), key(VK_RETURN), frames(2);
            const bool asksFirst = page().title == "Search All Clothing" && ui::textInputLiveActive() && drawn("Type a name, color or kind") && rowOf("Type a Search") == 0;
            capture("9q-search-empty");
            std::vector<int> counts;
            for (const char* c : {"d", "e", "n", "i", "m"}) type(c), counts.push_back(found("Clothing"));
            bool fewer = counts.back() > 5;
            for (size_t i = 1; i < counts.size(); ++i) fewer = fewer && counts[i] <= counts[i - 1];
            const bool onFirst = ui::selected() == int(rows(false)[0]) && ui::textInputLiveActive();
            type(" ja");
            const int jackets = found("Clothing");
            capture("9r-search-typing");
            key(VK_DOWN);
            const bool moved = !ui::textInputActive() && ui::selected() == int(rows(false)[1]) && page().filter == "denim ja";
            type("x");
            CHECK(asksFirst && fewer && counts[0] > counts[4] && onFirst && jackets > 0 && jackets < counts[4] && moved && page().filter == "denim ja",
                  "it finds with every letter (d %d, de %d, den %d, deni %d, denim %d, denim ja %d), and Down goes to the results (%d %d %d %d)", counts[0], counts[1], counts[2], counts[3], counts[4], jackets, asksFirst, fewer, onFirst, moved);
            key(VK_BACK), goTo("Search All Clothing"), key(VK_RETURN), type("coat"), key(VK_ESCAPE), frames(2);
            const bool kept = page().title == "Search All Clothing" && !ui::textInputActive() && page().filter == "coat";
            key(VK_ESCAPE), frames(2);
            CHECK(kept && page().title == "Clothing", "Esc ends the typing and keeps what was found, once more goes back");
            // the field with the mouse, and a row clicked while typing
            goTo("Search All Clothing"), key(VK_RETURN), type("denim"), key(VK_RETURN), frames(8);
            auto click = [&](float x, float y) { g_mouse.inside = TRUE, g_mouse.x = x / 1920.f, g_mouse.y = y / 1080.f, g_mouse.buttons = 1, frame(), g_mouse.buttons = 0, frame(); };
            click(200, 72 + 118);
            const bool byClick = ui::textInputLiveActive();
            click(200, 72 + 146 + 200);
            const bool rowClick = !ui::textInputActive() && ui::selected() > 0 && page().filter == "denim";
            g_mouse = VhMouse{}, frames(2);
            CHECK(byClick && rowClick, "a click in the field types there, a click on a row goes to it (%d %d)", byClick, rowClick);
            // slips: the word that's meant, and it says so
            struct Slip { const char* typed; const char* meant; };
            each = true;
            for (const Slip& k : {Slip{"leapord", "leopard"}, Slip{"hoddie", "hoodie"}, Slip{"jaket", "jacket"}, Slip{"blakc jeens", "black jeans"}, Slip{"sweatshrit", "sweatshirt"}, Slip{"snikers", "sneakers"}, Slip{"bots", "boots"}}) {
                const bool there = look(k.typed) && barAt(util::fmt("Showing \"%s\"", k.meant)) == 0 && !rows(false).empty();
                if (!there) printf("        %s: %s\n", k.typed, page().items[0].section.c_str());
                each = each && there;
                if (k.typed == std::string("leapord")) capture("9s-search-slip");
            }
            CHECK(each, "a slip finds what was meant, and says so");
            each = true;
            for (const char* w : {"trousers", "purse", "flip-flops", "flipflops", "tee", "jumper", "sweater", "t-shirt", "off-shoulder"}) {
                const bool there = look(w) && page().filter == w && (!rows(false).empty() || !rows(true).empty()) && page().items[0].section == "Look through them";
                if (!there) printf("        %s: %s\n", w, page().items[0].section.c_str());
                each = each && there;
            }
            CHECK(each, "trousers, purse, tee, jumper and flip-flops find the game's words for them");
            // numbers are whole ones: Top 2 is neither Top 12 nor, first, Top 1 (style 2)
            look("tights base layer top 2"), each = !rows(true).empty();
            for (size_t i : rows(true)) each = each && std::regex_search(page().items[i].label, std::regex("(^|[^0-9])2([^0-9]|$)"));
            each = each && page().items[rows(true)[0]].label.rfind("Tights Base Layer Top 2", 0) == 0;
            CHECK(each, "a number is that number (%s)", page().items[rows(true)[0]].label.c_str());
            // the last searches, the newest first, each once
            openPage({"Wardrobe", "Clothing"}), look("velvet"), look("lace"), look("velvet"), look("zzzz");
            openPage({"Wardrobe", "Clothing"}), goTo("Search All Clothing"), key(VK_RETURN), frames(2);
            const int recent = barAt("Recent searches");
            const bool inOrder = recent == 1 && page().items.size() == 7 && page().items[1].label == "velvet" && page().items[2].label == "lace" && rowOf("zzzz") < 0;
            capture("9t-search-recent");
            key(VK_DOWN), key(VK_RETURN), frames(2);
            CHECK(inOrder && page().filter == "velvet" && !ui::textInputActive() && !rows(false).empty(), "the last searches are there to pick (%zu rows)", page().items.size());
            look("denim"), goTo("Search Again"), key(VK_RETURN);
            for (int i = 0; i < 5; ++i) key(VK_BACK);
            type("leather"), key(VK_RETURN), frames(2);
            CHECK(page().filter == "leather" && found("Clothing") > 5 && drawn("leather"), "Search Again changes the words (%s)", page().filter.c_str());
            // the pad: all of it, the typing too
            auto pad = [&](WORD b) { g_padNow.buttons = b, frame(), g_padNow.buttons = 0, frame(); };
            const int at0 = ui::selected();
            pad(0x0002);
            const int at1 = ui::selected();
            pad(0x0200);
            const int at2 = ui::selected();
            pad(0x0100);
            const uint32_t padItem = itemIn(page().items[size_t(ui::selected())].desc);
            g_fakeCat[padItem] = kTee;
            pad(0x1000), jobs::runPosted(), frames(2), jobs::runPosted();
            const bool padOn = isOn(padItem);
            pad(0x2000);
            const bool padBack = page().title == "Clothing";
            goTo("Search All Clothing"), pad(0x1000), frames(2);
            const bool asks = ui::textInputLiveActive() && drawn("Space") && drawn("Done");
            // the letters: the cursor starts on g; h is right of it, o is up and right, Done is in the last row
            auto pick = [&](const char* word) {  // with the d-pad, each letter by the shortest way across and down
                static const char* const kRows[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm'&."};
                static int r = 2, c = 4;
                r = 2, c = 4;
                for (; *word; ++word)
                    for (int y = 0; y < 4; ++y)
                        for (int x = 0; x < 10; ++x)
                            if (kRows[y][x] == *word) {
                                while (r < y) pad(0x0002), ++r;
                                while (r > y) pad(0x0001), --r;
                                while (c < x) pad(0x0008), ++c;
                                while (c > x) pad(0x0004), --c;
                                pad(0x1000);
                                y = 4;
                                break;
                            }
            };
            pick("boots");
            capture("9u-search-pad");
            pad(0x4000), pad(0x4000), pad(0x4000);  // X: Delete
            const bool erased = page().filter == "bo";
            pad(0x2000), frames(2);  // B: to the results, which stay
            const bool padEnds = !ui::textInputActive() && page().title == "Search All Clothing" && page().filter == "bo" && !drawn("Delete");
            goTo("Search Again"), pad(0x1000), frames(2);  // they start on Done with something typed
            pad(0x1000), frames(2);
            const bool padDone = !ui::textInputActive() && page().filter == "bo";
            CHECK(at1 == at0 + 1 && at2 > at1 + 4 && padOn && padBack && asks && erased && padEnds && padDone, "with a controller: d-pad, LB and RB, A puts on, B goes back, and the letters beside the menu type (%d %d %d %d %d %d %d %d)", at1 - at0, at2 - at1, padOn, padBack,
                  asks, erased, padEnds, padDone);
            faces::forgetSwaps(0);
            remove((g_root + "mods/SolaceVI/wear_look.ini").c_str());
            wearlook::testReset();
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
            // Preview While Browsing works on the results too
            look("hoodie"), goTo("Preview While Browsing"), key(VK_RETURN);
            auto rest = [&] { for (int i = 0; i < 60; ++i) frame(), wardrobe::tick(g_simTime), jobs::runPosted(); };
            const size_t pv = rows(false)[2];
            const uint32_t pvItem = itemIn(page().items[pv].desc);
            g_fakeCat[pvItem] = kTee;
            for (int i = ui::selected(); i < int(pv); ++i) key(VK_DOWN);
            rest();
            const bool shown = isOn(pvItem);
            key(VK_BACK), rest();
            CHECK(shown && !isOn(pvItem) && page().title == "Clothing", "Preview While Browsing: on while the cursor rests on a result, gone after");
            {   // the extra ones too, which are only numbered: by their own item and pack; and moved off one that isn't in yet, it isn't waited for
                look("hoodie");
                const std::vector<size_t> ex = rows(true);
                const uint32_t one = itemIn(page().items[ex[1]].desc), slow = itemIn(page().items[ex[2]].desc);
                g_fakeCat[one] = g_fakeCat[slow] = kTee;
                for (int i = ui::selected(); i < int(ex[1]); ++i) key(VK_DOWN);
                rest();
                const bool seen = isOn(one);
                key(VK_UP), rest();
                const bool gone = !isOn(one);
                key(VK_DOWN), rest(), key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted(), ui::refresh();
                const bool keeps = isOn(one) && val(ex[1]) == "Wearing";
                goTo("Clear Search"), key(VK_RETURN), rest();
                CHECK(seen && gone && keeps && isOn(one), "Preview While Browsing shows the extra pieces too: on, gone after, and kept when it's selected (%d %d %d)", seen, gone, keeps);
                off(one);
                // no preview starts while you type
                goTo("Search All Clothing"), key(VK_RETURN), type("hoodie"), rest();
                const uint32_t firstOne = itemIn(page().items[rows(false)[0]].desc);
                g_fakeCat[firstOne] = kTee;
                CHECK(ui::textInputLiveActive() && !isOn(firstOne), "and none goes on while you're typing");
                key(VK_ESCAPE), key(VK_BACK), rest();
            }
            openPage({"Wardrobe", "Clothing", "Hoodies"}), goTo("Preview While Browsing"), key(VK_RETURN);
            // the same page for somebody else (Director > Dress Them, a model you became)
            home();
            wardrobe::pedClothingFor(lucia, "");
            ui::push(wardrobe::pedClothingMenu()), goTo("Clothing"), key(VK_RETURN), frames(2);
            const bool theirs = rowOf("Search All Clothing") == 0 && page().items[1].section == "Tops and jackets";
            look("hoodie");
            const size_t lv = rows(false)[0];
            const uint32_t lvItem = itemIn(page().items[lv].desc);
            g_fakeCat[lvItem] = kTee;
            key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted(), ui::refresh();
            const bool lvOn = isOn(lvItem) && val(lv) == "Wearing";
            key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted(), ui::refresh();
            CHECK(theirs && lvOn && !isOn(lvItem) && !rows(true).empty() && rowOf("Preview While Browsing") < 0 && rowOf("Phone Cases") < 0, "the live pages' Clothing has the same search, on them (%d %d)", theirs, lvOn);
            home();
            dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
        }
        // brows, lashes, body hair and skin details: everyone has some of their own in those places (often ones that are in these lists,
        // as here), so one put on is saved, what they came with is theirs, and comes back when a picked one goes
        openPage({"Face & Body"});
        CHECK(rowOf("Body Hair") > 0 && rowOf("Skin Details") > 0 && rowOf("Body Hair From Someone") > 0 && rowOf("Eyebrows") < 0, "Face & Body has a row for body hair and one for skin details (%zu rows)", page().items.size());
        capture("9e-face-and-body");
        openPage({"Face & Body", "Skin Details"});
        CHECK(page().title == "Skin Details" && rowOf("Freckles") > 0 && rowOf("Body Paint") > 0 && page().items.size() < 18, "Skin Details: its groups on one short page (%zu rows)", page().items.size());
        capture("9f-skin-details");
        openPage({"Face & Body", "Body Hair"}), capture("9g-body-hair");
        openPage({"Wardrobe", "Hair & Body", "Eyebrows"}), capture("9h-eyebrows");
        struct Own { const char* list; const char* group; bool clothes; std::vector<std::string> way; };
        const Own owns[] = {{"Eyebrows", "Straight Brows", true, {"Wardrobe", "Hair & Body"}}, {"Eyebrows", "Brow Colors: Browns & Reds", true, {"Wardrobe", "Hair & Body"}}, {"Lashes", "Lash Styles", true, {"Wardrobe", "Hair & Body"}},
                            {"Body Hair", "Pubic Hair", false, {"Face & Body"}}, {"Skin Details", "Freckles", false, {"Face & Body"}}, {"Skin Details", "Tan Lines", false, {"Face & Body"}}};
        for (const Own& k : owns) {
            std::vector<std::vector<std::string>> v;  // three of one place: theirs, and two to pick (one of the other body where a place has only two)
            for (const auto& r : people)
                if (r[0] == k.list && r[1] == k.group && r[4] != "1" && (v.empty() || placeFor(r) == placeFor(v[0])) && v.size() < 3) v.push_back(r);
            for (const auto& r : people)
                if (r[0] == k.list && r[1] == k.group && r[4] == "1" && !v.empty() && placeFor(r) == placeFor(v[0]) && v.size() < 3) v.push_back(r);
            const std::string what = std::string(k.list) + ", " + k.group;
            CHECK(v.size() == 3, "%s: three to try", what.c_str());
            if (v.size() != 3) continue;
            wardrobe::testBothGenders(true);
            const uint32_t own = itemOf(v[0]), a = itemOf(v[1]), b = itemOf(v[2]);
            auto drop = [&](uint32_t it) {  // the stand-in keeps two in one place; the game puts the new one in the old one's
                for (size_t i = 0; i < simDefs.size();) if (uint32_t(simDefs[i]) == it) simDefs.erase(simDefs.begin() + long(i)), simLook.erase(simLook.begin() + long(i)); else ++i;
            };
            auto herself = [&] { dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes, own}); };
            auto pick = [&](const std::vector<std::string>& r) {
                std::vector<std::string> way = k.way;
                way.push_back(k.list), way.push_back(r[1]);
                if (!openPage(way) || !goTo(rowName(r, true))) return false;
                key(VK_RETURN), jobs::runPosted(), frames(2), jobs::runPosted();
                return true;
            };
            faces::forgetSwaps(0), remove((g_root + "mods/SolaceVI/wear_look.ini").c_str()), wearlook::testReset();
            herself(), letGo(), metaped::simUnregistered.erase(own);
            std::string oNone, cNone, oWith, cWith;
            const std::string o0 = saveNow(true, "", &oNone), c0 = saveNow(false, "", &cNone);
            CHECK(o0.find("picked") == std::string::npos && c0.find("\"picked\"") == std::string::npos && c0.find(v[0][3]) != std::string::npos && !wardrobe::isPicked(own), "%s: what she came with is hers, not picked", what.c_str());
            const bool went = pick(v[1]) && isOn(a);
            drop(own);
            CHECK(went && wardrobe::isPicked(a) && !wardrobe::isPicked(own), "%s: \"%s\" goes on from its page", what.c_str(), v[1][2].c_str());
            const std::string o1 = saveNow(true, "", &oWith), c1 = saveNow(false, "", &cWith);
            const bool inO = o1.find("picked:" + v[1][3]) != std::string::npos && o1.find("self:" + v[1][3]) != std::string::npos;
            CHECK(inO == k.clothes && c1.find("\"picked\"") != std::string::npos && c1.find(v[1][3]) != std::string::npos, "%s: it's in the character%s", what.c_str(), k.clothes ? " and in the outfit" : ", as part of the body, and not in an outfit");
            for (int f = k.clothes ? 0 : 1; f < 2; ++f) {
                FILE* out = fopen((g_root + "people-saves/" + (f ? "character" : "outfit") + "-own-" + std::to_string(&k - owns) + "-" + v[1][3] + ".json").c_str(), "wb");
                if (out) fputs((f ? c1 : o1).c_str(), out), fclose(out);
            }
            const bool second = pick(v[2]) && isOn(b);  // another one, then off by its row: her own again
            drop(a);
            pick(v[2]);
            CHECK(second && !isOn(b) && !isOn(a) && isOn(own) && !wardrobe::isPicked(b), "%s: another one off by its row, and her own is back", what.c_str());
            for (const char* list : {"SP Outfits", "SP Characters"}) {
                const bool outfit = list[3] == 'O';
                if (outfit && !k.clothes) {  // an outfit has nothing to do with it: it stays
                    pick(v[1]), drop(own);
                    load(list, oNone), settle(100);
                    CHECK(isOn(a) && wardrobe::isPicked(a), "%s: an outfit leaves it on", what.c_str());
                    pick(v[1]);
                    continue;
                }
                herself(), letGo(), metaped::simUnregistered.erase(own);
                if (outfit) {  // on her as herself (the wardrobe's own way isn't in the stand-in: what it does with these is), then over a look
                    auto selfOf = [&](const std::string& text) { const size_t at = text.find("\"outfit\":"), q = text.find('"', at + 9); return wardrobe::savedSelf(text.substr(q + 1, text.find('"', q + 1) - q - 1)); };
                    faces::giveSelf(lucia, selfOf(o1), "test");
                    const bool on1 = isOn(a) && wardrobe::isPicked(a);
                    drop(own);
                    faces::giveSelf(lucia, selfOf(o0), "test");
                    CHECK(on1 && !isOn(a) && isOn(own) && !wardrobe::isPicked(a), "%s: the same on her as herself (%d %d %d)", what.c_str(), on1, isOn(a), isOn(own));
                    load("SP Characters", "Load Cleo Clean"), settle(300);
                    simLook.push_back(g_fakeCat[own]), simDefs.push_back(own);
                }
                load(list, outfit ? oWith : cWith), settle(100);
                const bool back = isOn(a) && wardrobe::isPicked(a);
                drop(own);
                load(list, outfit ? oNone : cNone), settle(100);
                CHECK(back && !isOn(a) && isOn(own) && !wardrobe::isPicked(a), "%s: %s bring it back, and one saved without it brings back her own (%d %d %d)", what.c_str(), list, back, isOn(a), isOn(own));
            }
            // the game changes her clothes by itself and leaves it out: it goes back on; taken off by the menu, it doesn't
            herself(), letGo(), metaped::simUnregistered.erase(own);
            pick(v[1]), drop(own), home();
            settle(4000);
            herself(), settle(4000);
            CHECK(isOn(a), "%s: back on after the game changed her clothes", what.c_str());
            drop(own), pick(v[1]), home(), settle(4000);
            CHECK(!isOn(a) && isOn(own), "%s: and off for good once it's taken off", what.c_str());
        }
        wardrobe::testBothGenders(false);
        // Nate's log of 24 Dec, 22:02 to 22:06: Jason in a full swap, chest and body hair picked: "the NPC kit it comes from didn't
        // load" after 8 to 12 s each. The men's pieces were asked for with a key no body has; and a kit that doesn't come in by
        // itself now comes in with somebody who wears the piece, as Body Hair From Someone does it.
        {
            wardrobe::testBothGenders(true);
            const int wasGender = metaped::simGender;
            const auto wasPin = looks::simPin;
            const auto wasLookOf = metaped::simLookOf;
            for (const auto& b : brings) looks::simLooks.emplace(b.first, 2);
            const char* mens[][2] = {{"Body Hair", "Chest Hair"}, {"Body Hair", "Leg Hair"}, {"Body Hair", "Full Body Hair"}, {"Facial Hair", ""}, {"Hairstyles", ""}, {"Tattoos", ""}};
            for (const auto& m : mens) {
                std::vector<std::string> r;
                for (const auto& x : people)
                    if (r.empty() && x[0] == m[0] && x[4] == "1" && (!*m[1] || x[1].rfind(m[1], 0) == 0)) r = x;
                CHECK(!r.empty(), "a men's %s, %s", m[0], m[1]);
                if (r.empty()) continue;
                const uint32_t it = itemOf(r);
                std::vector<std::string> way = r[0] == "Body Hair" ? std::vector<std::string>{"Face & Body", "Body Hair", r[1]} : std::vector<std::string>{"Wardrobe", "Hair & Body", r[0], "More " + r[0], r[1]};
                for (int how = 0; how < 3; ++how) {  // the kit comes in by itself; only with somebody who wears it; not at all
                    faces::forgetSwaps(0), remove((g_root + "mods/SolaceVI/wear_look.ini").c_str()), wearlook::testReset(), wardrobe::testForgetKits();
                    dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
                    if (how) load("SP Characters", "Load Cleo Clean"), settle(200);  // as someone else
                    letGo();
                    looks::simPin = how ? nullptr : wasPin;
                    metaped::simLookOf = [&, how](const Ped& p, std::vector<metaped::Component>* out) {
                        const bool ok = wasLookOf(p, out);
                        if (ok && how == 1 && brings.count(g_peds[p.a]) && std::count(brings[g_peds[p.a]].begin(), brings[g_peds[p.a]].end(), it)) metaped::simUnregistered.erase(it), out->push_back({g_fakeCat[it], it});
                        return ok;
                    };
                    openPage(way), goTo(rowName(r, true));
                    const size_t logAt = g_log.size();
                    const double t0 = g_simTime;
                    key(VK_RETURN), jobs::runPosted();
                    const double took = g_simTime - t0;
                    frames(2);
                    std::string said;  // the notice
                    for (size_t i = logAt; i < g_log.size(); ++i) if (g_log[i].find("the game didn't load") != std::string::npos) said += g_log[i];
if (how < 2) CHECK(isOn(it) && took < (how && *m[1] == 0 && r[0] != "Tattoos" ? 9 : 5), "%s, %s: a men's piece goes on %s (%.1f s)", m[0], m[1], how ? "over a swap, by somebody who wears it" : "by the body's own key", took);
                    else CHECK(!isOn(it) && took < 6, "%s, %s: one the game can't load says so soon (%.1f s)", m[0], m[1], took);
                    if (how == 1) {  // saved like that, and back with the save when the game knows nothing of it any more
                        std::string with;
                        saveNow(false, "", &with);
                        load("SP Characters", "Load Cleo Clean"), settle(200);
                        const bool gone = !isOn(it);
                        letGo(), wardrobe::testForgetKits();
                        load("SP Characters", with), settle(200);
                        CHECK(gone && isOn(it), "%s, %s: and the character saved with it brings it back the same way", m[0], m[1]);
                    }
                    if (how == 2) CHECK(said.find("Cleo: ") != std::string::npos && said.find("Lucia") == std::string::npos, "and names who they look like: %s", said.c_str());
                }
            }
            // 2.0.0 beta 12 (Nate, 28 Dec: Andy's pigtails on Charlotte didn't load; his log: asked for before their kit was registered,
            // and refused from then on until a restart, with the same notice at each of eight picks)
            {
                metaped::simLookOf = wasLookOf;
                std::vector<std::string> r = two("Hairstyles", false)[0];
                const uint32_t it = itemOf(r);
                auto said = [&](size_t from) { int n = 0; for (size_t i = from; i < g_log.size(); ++i) n += g_log[i].find(": the game didn't load") != std::string::npos; return n; };
                auto spoilt = [&] { return std::count_if(metaped::simFailed.begin(), metaped::simFailed.end(), [&](const auto& k) { return uint32_t(k.first) == it; }); };
                const std::vector<std::string> way = {"Wardrobe", "Hair & Body", "Hairstyles", "More Hairstyles", r[1]};
                auto pick = [&] { openPage(way), goTo(rowName(r, true)), key(VK_RETURN), jobs::runPosted(), frames(2); };
                faces::forgetSwaps(0), remove((g_root + "mods/SolaceVI/wear_look.ini").c_str()), wearlook::testReset(), wardrobe::testForgetKits();
                dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes});
                load("SP Characters", "Load Cleo Clean"), settle(200);
                letGo(), looks::simPin = wasPin;
                pick();
                std::string with;
                CHECK(isOn(it), "a hairstyle of the game's people, picked");
                saveNow(false, "", &with);
                load("SP Characters", "Load Cleo Clean"), settle(200);
                // after a restart, its kit takes a moment
                letGo(), metaped::simFailed.clear(), wardrobe::testForgetKits();
                double due = 0;
                looks::simPin = [&](uint64_t m) { if (!brings.count(m) || !std::count(brings[m].begin(), brings[m].end(), it)) return wasPin(m); if (!due) due = g_simTime + 0.7; if (g_simTime >= due) wasPin(m); };
                load("SP Characters", with), settle(200);
                CHECK(isOn(it) && !spoilt(), "the first thing after a start is a character with it: its kit first, then the hair, and it's on (%d asked for too early)", int(spoilt()));
                // its kit never comes: not asked for, and it holds nothing up
                load("SP Characters", "Load Cleo Clean"), settle(200);
                letGo(), metaped::simFailed.clear(), wardrobe::testForgetKits(), looks::simPin = nullptr;
                double t0 = g_simTime;
                load("SP Characters", with);
                const double once = g_simTime - t0;
                CHECK(!isOn(it) && !spoilt(), "a kit that doesn't come in: the hair isn't asked for, so it isn't spoilt for later");
                settle(200), load("SP Characters", "Load Cleo Clean"), settle(200);
                t0 = g_simTime, load("SP Characters", with);
                const double twice = g_simTime - t0;
                t0 = g_simTime, settle(200), load("SP Characters", "Load Cleo Clean"), settle(200);
                looks::simPin = wasPin, wardrobe::testForgetKits();
                t0 = g_simTime, load("SP Characters", with);
                const double fine = g_simTime - t0;
                CHECK(isOn(it), "and once it comes, the same character has it");
                CHECK(once < fine + 12 && twice < fine + 6.5, "and it's waited for once, not at every step nor at the next load (%.1f s, then %.1f s; %.1f s with it)", once, twice, fine);
                // picked by hand while it doesn't come in: said once, not at each pick; and it's waited for again soon, not after a restart
                settle(200), load("SP Characters", "Load Cleo Clean"), settle(200);
                metaped::simRequests.clear(), wardrobe::testForgetKits(), wardrobe::testForgetWorked(), metaped::simNoLoad.insert(it);
                size_t from = g_log.size();
                pick();
                CHECK(!isOn(it) && said(from) == 1, "one that doesn't come in: said (%d)", said(from));
                from = g_log.size();
                for (int n = 0; n < 3; ++n) t0 = g_simTime, pick();
                CHECK(!isOn(it) && !said(from) && g_simTime - t0 < 2.6, "picked three times more: not said again (%d), and not waited for (%.1f s)", said(from), g_simTime - t0);
                metaped::simNoLoad.erase(it), settle(1500);
                pick();
                CHECK(isOn(it), "half a minute on it comes in, without a restart");
                // spoilt before the kit was in (another mod, or a build of ours before this one): the game's own key for it brings it
                load("SP Characters", "Load Cleo Clean"), settle(200);
                wardrobe::testForgetKits(), wardrobe::testForgetWorked(), metaped::simRequests.clear();
                metaped::simRequests[lTee] = 1;  // (a request made: what's spoilt stays so)
                for (uint32_t hi : {0xFF0F0401u, 0xFF0F0411u}) metaped::simFailed.insert({uint64_t(0x44E21C90u) << 32 | it, hi});
                pick();
                CHECK(isOn(it), "one asked for too early by something else: it goes on all the same");
                metaped::simFailed.clear();
                settle(200);
            }
            looks::simPin = wasPin, metaped::simLookOf = wasLookOf, metaped::simGender = wasGender;
            wardrobe::testForgetKits(), wardrobe::testBothGenders(false);
            load("SP Characters", "Load Cleo Clean"), settle(300);
        }
        // one made for the other body in a character: this body's all the same, when the save was made on it
        const auto odd = two("Hairstyles", false)[1];
        const std::string st = "\"" + odd[3] + ":864B03AE:44E21C90" + odd[3] + ":FF0F0401:0\"";
        character("ld-odd.json", "Load Odd Hair", tokens({tank, hat, cutoffs}), shapeOf(kCleo, 0, style({cLips}) + "," + st, true));
        character("ld-other.json", "Load Other Body", tokens({tank, hat, cutoffs}), shapeOf(kCleo, 0, st, true));
        made.push_back(both + "ld-odd.json"), made.push_back(both + "ld-other.json");
        load("SP Characters", "Load Odd Hair"), settle(100);
        const bool oddOn = isOn(itemOf(odd));
        load("SP Characters", "Load Cleo Clean"), settle(300);
        off(itemOf(odd));
        load("SP Characters", "Load Other Body"), settle(100);
        CHECK(oddOn && !isOn(itemOf(odd)), "a style made for the other body is kept in the save it was worn in, and left out when the whole save is for the other body");
        // one the game has nobody for any more: the hair from before stays
        load("SP Characters", "Load Cleo Clean"), settle(300);
        const auto gone = two("Hairstyles", false)[0];
        letGo(), looks::simPin = nullptr;
        pickOn(gone, false);
        CHECK(!isOn(itemOf(gone)) && isOn(cHair), "a hairstyle nobody brings in: not on, and the hair she had is still there");
        looks::simPinned.clear(), metaped::simUnregistered.clear(), metaped::simStrict.clear();
        home();
    }
    {   // 1.3.9 (Nate: "when cloning a ped it takes a little while ... see if there is anything you can do to lower the time"):
        // Someone Near You, from the street: what it makes and builds, and that it's them exactly
        auto clone = [&](uint64_t model, const std::vector<uint32_t>& wearing, const std::vector<int>& filesIn) {
            g_street = 0x7000, g_peds[g_street] = model, on[g_street] = wearing;
            looks::simIn.clear(), looks::simIn[model] = filesIn;
            metaped::simRequests.clear();
            metaped::simRebuilds = 0, g_pedsMade = 0, g_respawns = 0, n = LoadCount{};
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            goTo("Face & Body"), key(VK_RETURN), frames(2), goTo("Full Swap"), key(VK_RETURN), frames(2);
            const bool there = goTo("Someone Near You");
            key(VK_RETURN);
            const double t0 = g_simTime;
            jobs::runPosted();
            n.secs = g_simTime - t0;
            n.peds = g_pedsMade - g_respawns, n.builds = metaped::simRebuilds, n.respawns = g_respawns;
            frames(2);
            jobs::runPosted();
            printf("        cloned: %d hidden peds, %d whole builds, %d looks put on, %d respawns, %.1f s of the stand-in's clock\n", n.peds, n.builds, n.looks, n.respawns, n.secs);
            g_peds.erase(g_street), on.erase(g_street), g_street = 0;
            return there;
        };
        const std::vector<uint32_t> anna12 = lookOfPerson(kAnna, 12), bea3 = lookOfPerson(kBea, 3), mine = {lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes};
        load("SP Characters", "Default Lucia");
        g_onRespawn();
        settle(400);
        wearlook::testReset();
        faces::forgetSwaps(0);
        const bool cloned = clone(kAnna, anna12, {3, 5, 12});
        CHECK(cloned && wears({}, anna12), "someone in the street cloned over your own clothes: all of them, the shoes and jewellery with no key too, nothing of yours");
        settle(300);
        CHECK(wears({}, anna12), "and it stays so");
        CHECK(std::any_of(g_log.begin(), g_log.end(), [](const std::string& x) { return x.find("swap: clone of ") != std::string::npos && x.find("s in all: reading them") != std::string::npos; }), "and the log says how long each part of it took");
        library::undoLast(), jobs::runPosted(), frames(2), jobs::runPosted();
        CHECK(wears({}, mine), "Undo: yourself again, in your own clothes and hair");
        settle(300);
        CHECK(wears({}, mine), "and that stays so");
        std::vector<uint32_t> bald = anna12;
        bald.erase(std::remove_if(bald.begin(), bald.end(), [&](uint32_t x) { return x == aHair || x == red; }), bald.end());
        clone(kAnna, bald, {12});
        settle(300);
        auto has = [&](uint32_t it) { return std::find(metaped::simDefs.begin(), metaped::simDefs.end(), uint64_t(it)) != metaped::simDefs.end(); };
        CHECK(!has(aHair) && !has(lHair) && has(aHead), "someone with no hair: none of the look's, none of yours");
        library::undoLast(), jobs::runPosted(), frames(2), jobs::runPosted();
        CHECK(wears({}, mine), "Undo from there too");
        clone(kAnna, anna12, {3, 5, 12});
        CHECK(wears({}, anna12), "the same one again: nothing of theirs has to be read twice");
        settle(300);
        clone(kBea, bea3, {3});
        CHECK(wears({}, bea3), "from one clone to the next: all of the second, nothing of the first");
        settle(300);
        // Full Swap from the list over a clone, with a hat picked since: straight across, all of the new one and no hat
        wardrobe::testPicked(lucia, hat, true);
        settle(60);
        g_respawns = 0, metaped::simRebuilds = 0;
        faces::testWhole(kAnna), jobs::runPosted(), frames(2), jobs::runPosted();
        CHECK(has(aHead) && has(aHair) && has(aTee) && !has(hat) && !has(bTat) && !has(bTee) && !has(bPants) && !has(bShoes) && !has(bHead) && g_respawns == 0 && metaped::simRebuilds == 0,
              "Full Swap from someone else to one on the list: all of them, nothing worn over the last one, no way round by Lucia (%d respawns, %d builds)", g_respawns, metaped::simRebuilds);
        settle(300);
        CHECK(has(aHead) && !has(hat), "and it stays so");
        library::undoLast(), jobs::runPosted(), frames(2), jobs::runPosted();
        CHECK(has(bHead) && has(hat) && has(bTee) && !has(aHead), "Undo: the one before, with the hat");
        settle(300);
        clone(kBea, bea3, {3});
        CHECK(wears({}, bea3), "the same one cloned again: the hat is off");
        settle(300);
        // someone who wears what no look of theirs has: another top, pants for the shorts, a hat, a tattoo and no lipstick
        const std::vector<uint32_t> own = {aHead, aEyes, aUp, aLow, aHair, copper, jeans, tank, hat, aTat};
        clone(kAnna, own, {3});
        CHECK(wears({}, own), "clothes, hair colour, tattoo and makeup of no look of theirs: as they are");
        settle(300);
        CHECK(wears({}, own), "and it stays so");
        // undone: back to the one before, twice
        library::undoLast(), jobs::runPosted(), frames(2), jobs::runPosted();
        CHECK(wears({}, bea3), "Undo: the clone before it");
        settle(300);
        load("SP Characters", "Default Lucia");
        g_onRespawn();
        settle(400);
        wearlook::testReset();
        faces::forgetSwaps(0);
        // their look not among the files that are in: by their pieces' keys, on her own body
        clone(kAnna, own, {});
        CHECK(wears({}, own), "a look that isn't found: every piece of theirs by its key");
        settle(300);
        looks::simIn.clear();
        load("SP Characters", "Default Lucia");
        g_onRespawn();
        settle(400);
    }
    {   // 2.0.0 beta 2, the new menu's Swap: several squares ticked, one Put On, and one Undo for all of it
        auto on1 = [&](uint32_t it) { return std::find(simDefs.begin(), simDefs.end(), uint64_t(it)) != simDefs.end(); };
        auto fresh = [&] {
            load("My Characters", "Default Lucia"), g_onRespawn(), settle(300);
            wearlook::testReset(), faces::forgetSwaps(0), settle(120);
        };
        auto take = [&](const char* what, const Ped* live = nullptr) { faces::testTake(kAnna, what, live), jobs::runPosted(), frames(2), jobs::runPosted(), settle(200); };
        auto undo = [&] { library::undoLast(), jobs::runPosted(), frames(2), jobs::runPosted(), settle(200); };
        fresh();
        auto sorted = [&] { auto v = simDefs; std::sort(v.begin(), v.end()); return v; };
        auto start = sorted();
        take("makeup outfit");
        CHECK(on1(aLips) && on1(aTee) && on1(lHead) && on1(lHair) && !on1(lTee) && !on1(aHead), "their makeup and outfit in one go: both on, your face and hair stay");
        undo();
        CHECK(sorted() == start, "one Undo takes both off: exactly what was on before");
        fresh();
        start = sorted();
        take("body makeup outfit");
        CHECK(on1(aUp) && on1(aLow) && on1(aLips) && on1(aTee) && on1(lHead) && !on1(aHead) && !on1(lTee), "their body, makeup and outfit at once: your own face stays");
        undo();
        CHECK(sorted() == start, "one Undo for the three: exactly what was on before");
        CHECK(on1(lHead) && on1(lUp) && on1(lLow) && on1(lTee) && on1(lShorts) && on1(lHair) && !on1(aUp) && !on1(aLips) && !on1(aTee), "one Undo: yourself again, in your own clothes, no makeup");
        settle(200);
        CHECK(on1(lUp) && !on1(aLips), "and that stays so");
        fresh();
        take("face body skin");
        CHECK(on1(aHead) && on1(aUp) && on1(lTee) && !on1(aTee), "face and body together: your clothes stay");
        const size_t two = library::undoSteps();
        undo();
        CHECK(two == library::undoSteps() + 1 && on1(lHead) && on1(lUp), "and one Undo for both");
        fresh();
        take("outfit");
        CHECK(on1(aTee) && on1(lHead) && !on1(aLips), "one square alone does what its old page did: the outfit only");
        undo();
        take("makeup");
        CHECK(on1(aLips) && on1(lTee) && !on1(aTee), "the makeup only");
        undo();
        // someone near you, as they stand there; and one who has walked off
        g_street = 0x7000, g_peds[g_street] = kAnna, on[g_street] = {aHead, aEyes, aUp, aLow, aHair, copper, jeans, tank, aLips};
        Ped them{};
        them.a = g_street;
        fresh();
        take("body outfit", &them);
        CHECK(on1(aUp) && on1(tank) && on1(jeans) && on1(lHead) && !on1(lTee), "someone near you: their body and what they have on right now");
        undo();
        CHECK(on1(lUp) && on1(lTee) && !on1(tank), "one Undo here too");
        g_peds.erase(g_street), on.erase(g_street), g_street = 0;
        const auto before = simDefs;
        take("body outfit", &them);
        CHECK(simDefs == before, "gone meanwhile: nothing changes");
        fresh();
    }
    {   // 1.3.9 (Nate, 25 Dec: "the male full swap and full swap with someone near you is sorta broken i see different peds ...
        // less time and not spawning as older peds and respawning a bunch of times"): Jason, with another mod in the game that
        // builds him afresh, as himself, whenever it sees a piece of a look he once wore there. It's its own clock: it looks
        // once a second, and is at it for a few seconds, also while a job of ours runs (22:00:47 to 22:01:09 in his log)
        const uint32_t kLash = 0x83A664E7u, kLashCol = 0xBB5A1E47u, kBrowCol = 0xBC5D1108u;
        const uint32_t natural2 = 0x73C1EDB8u, natural3 = 0xC03AB001u, natural1 = 0x4A5DE794u, dark1 = 0x776B20B8u, dark2 = 0xA5A47D2Au, lash3 = 0x72C83830u;  // as in the log
        const uint32_t jHead = 0xD0100001u, jEyes = 0xD0100002u, jUp = 0xD0100003u, jLow = 0xD0100004u, jHair = 0xD0100005u, jTee = 0xD0100006u, jPants = 0xD0100007u, jShoes = 0xD0100008u,
                       jLash = 0x5D08BCE5u, jBrowCol = 0xBDBFEF4Du, jLashCol = 0x1AA4451Fu;
        const uint64_t kHugo = 0x5566778899AABBCCull, kIvan = 0x66778899AABBCCDDull, kMany = 0x778899AABBCCDDEEull;
        for (const auto& c : std::vector<std::pair<uint32_t, uint32_t>>{{jHead, kHead}, {jEyes, kEyes}, {jUp, kUpper}, {jLow, kLower}, {jHair, kHair}, {jTee, kTee}, {jPants, kPants}, {jShoes, kShoes}, {jLash, kLash}, {jBrowCol, kBrowCol}, {jLashCol, kLashCol},
                                                                        {natural2, kLash}, {natural3, kLash}, {natural1, kLash}, {dark1, kBrowCol}, {dark2, kBrowCol}, {lash3, kLashCol}, {0x076FA456u, kLashCol}, {0x57BF890Bu, kLashCol}, {0xB729B424u, kLashCol}})
            g_fakeCat[c.first] = c.second;
        auto person = [&](uint32_t base, uint32_t head) {  // a man in the street: his own things, and the lashes and colours half of them share
            const std::vector<uint32_t> cats = {kHead, kEyes, kUpper, kLower, kHair, kTee, kPants, kShoes};
            std::vector<uint32_t> v;
            for (size_t i = 0; i < cats.size(); ++i) v.push_back(i ? base + uint32_t(i) + 1 : head), g_fakeCat[v.back()] = cats[i];
            for (uint32_t x : {natural2, dark1, lash3}) v.push_back(x);
            return v;
        };
        const std::vector<uint32_t> hugo = person(0xD5000000u, 0xD5000001u), ivan = person(0xD6000000u, 0xD6000001u), jason = {jHead, jEyes, jUp, jLow, jHair, jTee, jPants, jShoes, jLash, jBrowCol, jLashCol};
        auto many = [&](int look) { return person(0xD7000000u + uint32_t(look) * 0x100u, 0xD7000001u + uint32_t(look) * 0x100u); };
        looks::simLooks[kHugo] = 5, looks::simLooks[kIvan] = 5, looks::simLooks[kMany] = 40;
        const auto dressWas = looks::simDress;
        const auto lookWas = metaped::simLookOf;
        const auto respawnWas = g_onRespawn;
        auto of = [&](uint64_t model, int look) { return model == kHugo ? hugo : model == kIvan ? ivan : model == kMany ? many(look) : model == g_leadModel ? jason : lookOfPerson(model, look); };
        looks::simDress = [&](const Ped& p, int look) {
            if (p.a == 0x1234) ++n.looks, dressLucia(of(looks::simLastDonor, look));
            else on[p.a] = of(g_peds[p.a], look);
        };
        metaped::simLookOf = [&](const Ped& p, std::vector<metaped::Component>* out) {
            if (p.a == 0x1234) return false;
            if (!on.count(p.a)) on[p.a] = of(g_peds[p.a], 0);
            for (uint32_t i : on[p.a]) out->push_back({g_fakeCat[i], i});
            return true;
        };
        g_onRespawn = [&] { ++metaped::simObject, dressLucia(jason); };
        g_leadHash = 0x072B3FF4u, g_leadModel = 0xFBF1DAE41545B75Dull, metaped::simObject = 1;
        struct Other { bool here = false; std::set<uint32_t> donor; double next = 0, from = -1; int bad = 0, step = 0, builds = 0, met = 0; } other;
        bool inJob = false;
        auto has = [&](uint32_t it) { return std::find(simDefs.begin(), simDefs.end(), uint64_t(it)) != simDefs.end(); };
        g_onTime = [&] {
            const double now = g_simTime;
            if (other.here && other.from < 0 && now >= other.next) {
                other.next = now + 1.0;
                const bool sees = std::any_of(simDefs.begin(), simDefs.end(), [&](uint64_t d) { return other.donor.count(uint32_t(d)); });
                other.bad = sees ? other.bad + 1 : 0;
                if (other.bad >= 2) other.bad = other.step = 0, other.from = now, ++other.builds, ++metaped::simObject, dressLucia(jason);
            } else if (other.from >= 0) {
                static const double at[] = {1.0, 1.4, 1.7, 2.1, 5.0};
                if (now - other.from >= at[other.step]) {
                    if (other.step < 4) {  // his own clothes, hair and colours back, piece by piece; a head or a body it can't
                        std::vector<uint32_t> v;
                        bool off = false;
                        for (uint64_t d : simDefs) {
                            const uint32_t c = g_fakeCat[uint32_t(d)];
                            if (c == kHead || c == kUpper || c == kLower || c == kEyes || std::count(jason.begin(), jason.end(), uint32_t(d))) v.push_back(uint32_t(d));
                            else off = true;
                        }
                        if (off) {
                            ++other.met;
                            for (uint32_t x : jason) if (g_fakeCat[x] != kHead && g_fakeCat[x] != kUpper && g_fakeCat[x] != kLower && g_fakeCat[x] != kEyes && !std::count(v.begin(), v.end(), x)) v.push_back(x);
                            dressLucia(v);
                        }
                    }
                    if (++other.step == 5) other.from = -1, other.next = now + 1.0;
                }
            }
            outside::tick(now, faces::swappedNow() || wearlook::lookOn(game::me()), inJob);
        };
        auto work = [&] { inJob = true; jobs::runPosted(); inJob = false; };
        auto live = [&](double seconds) {
            for (const double until = g_simTime + seconds; g_simTime < until;) frame(), g_onTime(), faces::tick(g_simTime), wearlook::tick(g_simTime), work();
        };
        double took = 0;
        auto street = [&](uint64_t model, const std::vector<uint32_t>& wearing, const std::vector<int>& filesIn) {
            g_street = 0x7000, g_peds[g_street] = model, on[g_street] = wearing;
            looks::simIn.clear(), looks::simIn[model] = filesIn;
            metaped::simRebuilds = 0, g_pedsMade = 0, g_respawns = 0, n = LoadCount{}, other.builds = other.met = 0;
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            goTo("Face & Body"), key(VK_RETURN), frames(2), goTo("Full Swap"), key(VK_RETURN), frames(2), goTo("Someone Near You");
            const double t0 = g_simTime;
            key(VK_RETURN), work();
            took = g_simTime - t0;
            printf("        cloned: %d hidden peds, %d whole builds, %d looks put on, %d respawns of ours, %d of the other mod's, %.1f s of the stand-in's clock\n", g_pedsMade - g_respawns, metaped::simRebuilds, n.looks, g_respawns, other.builds, took);
        };
        auto near = [&](std::vector<uint32_t> v) {  // the same person with the near pieces for the shared ones
            for (uint32_t& x : v) x = x == natural2 ? natural1 : x == dark1 ? dark2 : x == lash3 ? 0x57BF890Bu : x;
            return v;
        };
        auto start = [&] {
            other = Other{}, other.donor = {natural2, dark1, lash3, 0xD9000001u};
            faces::forgetSwaps(1), wearlook::testReset(), outside::testReset();
            dressLucia(jason), live(12);
        };
        const std::string rec = g_root + "mods/AnotherMod/";
        start();
        street(kHugo, hugo, {0, 2});
        live(20);
        CHECK(wears({}, hugo) && other.builds == 0, "a man cloned on Jason, no other mod there: exactly him, the shared pieces too");
        street(kIvan, ivan, {1, 3});
        CHECK(wears({}, ivan) && g_respawns == 0 && metaped::simRebuilds == 0, "and the next man straight after him: no stop as Jason (%d respawns, %d builds)", g_respawns, metaped::simRebuilds);
        live(20);
        // Restore Original Character after swap on swap: the real Jason
        library::undoLast(), work(), live(3), library::undoLast(), work(), live(20);
        CHECK(wears({}, jason), "Undo twice: Jason, all his own");

        // the other mod there, nothing known of it: it builds him afresh once; ours waits for it, and then he's on, whole
        start();
        other.here = true;
        street(kHugo, hugo, {0, 2});
        live(40);
        CHECK(wears({}, near(hugo)), "with the other mod there: him, with the nearest lashes and colours for the three it turns Jason back for");
        CHECK(other.builds == 1 && other.met <= 2 && outside::testLearned(1) == 3, "it built Jason once, and ours stayed out of its way till it was done (%d builds, %d times something of ours was on again, %d pieces learned)", other.builds, other.met, int(outside::testLearned(1)));
        live(60);
        CHECK(other.builds == 1 && wears({}, near(hugo)), "a minute on: still him");
        street(kIvan, ivan, {1, 3});
        live(40);
        CHECK(other.builds == 0 && g_respawns == 0 && wears({}, near(ivan)), "the next man: it leaves him alone from the start");
        faces::testWhole(kHugo), work(), live(40);
        CHECK(other.builds == 0 && wears({}, near(hugo)), "Full Swap from the list: the same");
        // by the pieces' keys, when his look isn't among the files near you
        street(kIvan, ivan, {});
        live(40);
        CHECK(other.builds == 0 && wears({}, near(ivan)), "a man whose look isn't found, by his pieces' keys: the same");

        // the other mod's own record says what it watches for: not even the first time
        start();
        other.here = true;
        CHECK(system(("mkdir -p '" + rec + "'").c_str()) == 0, "another mod's folder");
        FILE* f = fopen((rec + "wear_look.ini").c_str(), "wb");
        fprintf(f, "jason_model=5566778899AABBCC\njason_on=0\njason_guard=1\njason_donor=73C1EDB8,776B20B8,72C83830,D9000001,%08X\njason_base=%08X\nlucia_guard=0\n", jHead, jHead);
        fclose(f);
        street(kHugo, hugo, {0, 2});
        CHECK(wears({}, near(hugo)), "its record read: the near pieces are on from the start");
        live(40);
        CHECK(other.builds == 0 && wears({}, near(hugo)), "and Jason is never built afresh (%d)", other.builds);
        // Face Swap, then Body Swap, on Jason
        library::undoLast(), work(), live(10);
        faces::testPart(0, kIvan), work(), live(20);
        CHECK(has(ivan[0]) && has(jUp) && has(jTee) && !has(natural2) && !has(dark1) && !has(lash3) && other.builds == 0, "Face Swap: his face on Jason's body, in Jason's clothes, and it's left alone");
        faces::testPart(1, kHugo), work(), live(20);
        CHECK(has(ivan[0]) && has(jTee) && other.builds == 0, "Body Swap after it: left alone too");
        start();
        other.here = true;

        // a man saved and put on
        CHECK(remove((rec + "wear_look.ini").c_str()) == 0, "the record gone again");
        outside::testReset(), live(12);
        faces::testWhole(kHugo), work(), live(40);
        const int once = other.builds;
        std::string saved;
        saveNow(false, "", &saved), live(3);
        street(kIvan, ivan, {1, 3});
        live(20);
        other.builds = 0;
        const bool there = press("SP Characters", saved);
        work(), live(30);
        CHECK(once == 1 && there && wears({}, near(hugo)) && other.builds == 0, "a man saved, another cloned, the saved one put on (\"%s\"): him, and left alone (%d)", saved.c_str(), other.builds);
        // Default Jason: himself, all of him, after swap on swap
        press("SP Characters", "Default Jason"), work(), live(30);
        CHECK(has(jHead) && has(jUp) && has(jLow) && has(jEyes) && !has(hugo[0]) && !has(ivan[0]) && !has(hugo[4]), "Default Jason: himself again");
        other.here = false;

        // Nate, 25 Dec 22:22:31: "my game froze and i was out of the car and on the ground after freeze": an autosave while he
        // drove as a swapped man, a whole build after it, the look on again from scratch, and another mod's build over that
        start();
        other.here = true;
        street(kHugo, hugo, {0, 2}), live(40);
        CHECK(wears({}, near(hugo)), "a man cloned again, the other mod there");
        simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(&fakeHoldSaves);
        simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
        const uint64_t kThere = 0x100000001ull;
        auto safe = [&](double seconds) { for (const double until = g_simTime + seconds; g_simTime < until;) frame(), g_onTime(), faces::tick(g_simTime), wearlook::tick(g_simTime), failsafe::tick(g_simTime), work(); };
        std::string said;
        auto autosave = [&](const std::function<void()>& meanwhile, const std::function<void()>& just = nullptr) {  // just: right before it's asked for
            metaped::simMark = kThere, g_fakeHeld[0x072B3FF4u] = 0x77770001u;
            safe(700);  // (three builds in ten minutes at most)
            if (just) just();
            metaped::simRebuilds = 0, g_respawns = 0, n = LoadCount{}, other.builds = 0;
            g_saveWaits = 1, g_saveRuns = 1;
            for (int i = 0; i < 900 && g_fakeHeld[0x072B3FF4u]; ++i) safe(0.03);
            g_saveWaits = 0;
            const bool out = !g_fakeHeld[0x072B3FF4u];
            if (meanwhile) meanwhile();
            g_fakeHeld[0x072B3FF4u] = 0x77770002u;
            safe(1), g_saveRuns = 0, safe(15);
            return out;
        };
        auto drop = [&](uint32_t it) { for (size_t i = simDefs.size(); i-- > 0;) if (simDefs[i] == it) simDefs.erase(simDefs.begin() + long(i)), simLook.erase(simLook.begin() + long(i)); };
        auto add = [&](uint32_t it) { simLook.push_back(g_fakeCat[it]), simDefs.push_back(it); };
        auto untouched = [&] { return metaped::simRebuilds == 0 && n.looks == 0 && g_respawns == 0 && other.builds == 0; };
        g_inCar = true;
        CHECK(autosave([] { metaped::simMark = 0x200000001ull; }) && untouched() && wears({}, near(hugo)), "an autosave while he drives, the same pieces drawn otherwise: nothing built, nothing put on, he's not taken for Jason (%d builds, %d looks, %d of the other mod's)", metaped::simRebuilds, n.looks, other.builds);
        CHECK(autosave([&] { drop(0x57BF890Bu), add(jLashCol), metaped::simMark = 0x100000002ull; }) && metaped::simRebuilds == 0 && n.looks == 0 && other.builds == 0 && wears({}, near(hugo)),
              "one that cost him his lash colour, and gave him Jason's: just that put right, no build in the car");
        CHECK(autosave([&] { drop(hugo[7]), add(jShoes), metaped::simMark = 0x100000003ull; }) && metaped::simRebuilds == 0 && n.looks == 0 && other.builds == 0 && wears({}, near(hugo)),
              "one that put Jason's shoes on him: his own back, and still no build while he drives");
        g_inCar = false, g_inAir = true, safe(20);
        CHECK(metaped::simRebuilds == 0, "nor in the air");
        g_inAir = false, safe(20);
        CHECK(metaped::simRebuilds == 1 && n.looks == 0 && wears({}, near(hugo)) && other.builds == 0, "on his feet: the one build it was waiting for (%d)", metaped::simRebuilds);
        safe(60);
        CHECK(metaped::simRebuilds == 1, "and only that one");
        // the eyes of the person he was before, still on him, and lost in a build
        const uint32_t oldEyes = ivan[1];
        add(oldEyes);
        const auto buildWas = metaped::simRebuild;
        metaped::simRebuild = [&](const Ped&) { drop(oldEyes); return true; };
        n = LoadCount{};
        CHECK(wearlook::bake(game::me()) && n.looks == 0 && wears({}, near(hugo)), "eyes left over from the last person, dropped by a build: that build holds, and they don't come back");
        metaped::simRebuild = buildWas;
        add(oldEyes);
        g_inCar = true;
        CHECK(autosave([&] { drop(oldEyes), metaped::simMark = 0x100000004ull; }) && metaped::simRebuilds == 0 && n.looks == 0 && wears({}, near(hugo)), "nor after an autosave");
        g_inCar = false, safe(20);
        // 1.4.2: a tattoo bought while the save it starts is written (see Lucia's above): on Jason with a man's body, and a woman's
        for (const int body : {1, 0}) {
            const uint32_t ink = 0x2FD7BD5Du;
            const int genderWas = metaped::simGender;
            const char* who = body ? "a man's body on Jason" : "a woman's body on Jason";
            g_fakeCat[ink] = 0x0D1F1B4Du;
            if (!body) {
                const std::vector<uint32_t> her = lookOfPerson(kAnna, 5);
                other.here = false, start();
                street(kAnna, her, {5}), live(40);
                CHECK(has(aHead) && !has(jHead), "a woman cloned onto Jason");
            }
            metaped::simGender = body;
            std::vector<uint32_t> listed = {0x465039C2u};
            wardrobe::simWardrobe = [&] { return listed; };
            wardrobe::simKeeps = true;
            const uint32_t head = body ? hugo[0] : aHead;
            CHECK(autosave([&] { add(ink), listed.push_back(ink), metaped::simMark = 0x100000005ull; }) && has(ink) && has(head), "%s: the tattoo stays on", who);
            CHECK(autosave([] { metaped::simMark = 0x100000006ull; }) && has(ink), "%s: and through the next save", who);
            // as his log has it (17:53:57): listed as worn first, and the save starts after that; then a second one, and all the clothes stay
            const uint32_t ink2 = 0x95BA96A9u;
            g_fakeCat[ink2] = 0x18C93ACDu;
            autosave([] { metaped::simMark = 0x100000016ull; });
            const size_t pieces = simDefs.size();
            CHECK(autosave([&] { add(ink2), metaped::simMark = 0x100000017ull; }, [&] { listed = {0x465039C2u, ink2}; }) && has(ink2) && has(ink) && has(head) && simDefs.size() == pieces + 1,
                  "%s: a second one, listed just before the save starts and the first gone from the list: both, and nothing else changed", who);
            autosave([] { metaped::simMark = 0x100000018ull; }), live(40);
            CHECK(has(ink2) && has(ink) && simDefs.size() == pieces + 1, "%s: and a while later", who);
            CHECK(autosave([&] { drop(ink2), metaped::simMark = 0x100000019ull; }, [&] { listed = {0x465039C2u, ink}; }) && !has(ink2) && has(ink), "%s: the second taken off there: off", who);
            CHECK(autosave([&] { drop(ink), listed.pop_back(), metaped::simMark = 0x100000007ull; }) && !has(ink) && has(head), "%s: taken off there: off", who);
            CHECK(autosave([&] { add(ink), metaped::simMark = 0x100000008ull; }) && !has(ink), "%s: one nobody picked: off", who);
            autosave([] { metaped::simMark = 0x100000009ull; });
            wardrobe::simWardrobe = nullptr, wardrobe::simKeeps = false, metaped::simGender = genderWas;
        }
        other.here = false, start();
        other.here = true;
        street(kHugo, hugo, {0, 2}), live(40);
        metaped::simMark = 0;

        // Nate, 25 Dec 23:32:03 to 23:33:22: "why is he spawning constantly": an outfit put on while an autosave was written; ours
        // put the old clothes back over it, that build lost pieces, the look went on again with a lash colour the other mod builds
        // Jason again for, the outfit went on again after that, and so on, every 9 s. As in the game, what's taken off still
        // shows for two frames, and the look's own pieces come two frames after it's put on
        {
            const uint32_t oldTee = 0xD9100001u, oldPants = 0xD9100002u, newTee = 0xD9100003u, newPants = 0xD9100004u, newShades = 0xD9100005u, brown = 0xD9100006u, kGlasses = kShades;
            g_fakeCat[oldTee] = g_fakeCat[newTee] = kTee, g_fakeCat[oldPants] = g_fakeCat[newPants] = kPants, g_fakeCat[newShades] = kGlasses, g_fakeCat[brown] = 0x83BC550Au;
            struct Soon { uint32_t item; bool on; int frames; };
            std::vector<Soon> soon;
            bool late = false;
            const auto timeWas = g_onTime;
            const auto dressNow = looks::simDress;
            g_onTime = [&] {
                for (size_t i = soon.size(); i-- > 0;) {
                    if (--soon[i].frames > 0) continue;
                    const Soon x = soon[i];
                    soon.erase(soon.begin() + long(i));
                    if (!x.on) drop(x.item);
                    else if (!has(x.item)) add(x.item);
                }
                timeWas();
            };
            metaped::simRemoveLate = [&](uint32_t it) { if (!late || !has(it) || it == hugo[4]) return false; soon.push_back({it, false, 2}); return true; };
            looks::simDress = [&](const Ped& p, int look) {
                dressNow(p, look);
                if (!late || p.a != 0x1234) return;
                for (uint32_t it : {natural2, dark1, lash3}) if (has(it)) drop(it), soon.push_back({it, true, 2});
            };
            auto outfit = [&](const char* file, const char* title, const std::string& extra) {
                FILE* o = fopen((outfits + file).c_str(), "wb");
                fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"jason\",\"outfit\":\"only:clothes%s,%s\",\"created\":1766000000}\n", title, extra.c_str(), tokens({newTee, newPants, newShades, hugo[7], hugo[4]}).c_str());
                fclose(o);
                made.push_back(outfits + file);
            };
            outfit("test-male.json", "Test Male", ",hairset:00000000:00000000");
            // him, in other clothes and with a hair colour, as in the log
            auto dressed = [&] {
                start();
                other.here = true;
                street(kHugo, hugo, {0, 2}), live(40);
                for (const auto& c : std::vector<std::pair<uint32_t, uint32_t>>{{hugo[5], oldTee}, {hugo[6], oldPants}, {0u, brown}}) {
                    if (c.first) drop(c.first), wearlook::pieceOff(game::me(), c.first);
                    metaped::Worn x;
                    x.item = c.second, x.cat = g_fakeCat[x.item], x.key.lo = 0x44E21C9000000000ull | x.item, x.key.hi = 0xFF0F0411u, x.key.gender = 1, x.keyAt = 0;
                    add(x.item), wearlook::pieceOn(game::me(), x);
                }
                live(20);
                other.builds = 0;
            };
            auto pick = [&] { const bool there = press("SP Outfits", "Test Male"); if (!jobs::busy()) key(VK_RETURN); return there; };
            std::vector<uint32_t> want = near(hugo);
            want[5] = newTee, want[6] = newPants, want.push_back(newShades);
            dressed();
            bool there = false;
            late = true;
            size_t logs = g_log.size();
            CHECK(autosave([&] { there = pick(); metaped::simMark = 0x300000009ull; }) && there && wears({}, want), "an outfit put on while an autosave is written: it's on after it, not the clothes from before, and no hair colour it was saved without");
            CHECK(n.looks == 0 && other.builds == 0 && metaped::simRebuilds <= 2, "with no look put on again and Jason never built by the other mod (%d looks, %d builds of its, %d of ours)", n.looks, other.builds, metaped::simRebuilds);
            const int buildsBefore = metaped::simRebuilds;
            safe(120);
            CHECK(other.builds == 0 && metaped::simRebuilds == buildsBefore && wears({}, want), "and two minutes on nothing has moved");
            // the build refused for real: the look goes on again, and the shared pieces are off before anyone looks
            late = false, dressed(), late = true;
            const auto rebuildWas = metaped::simRebuild;
            metaped::simRebuild = [&](const Ped&) { return false; };
            CHECK(pick(), "the outfit again");
            n = LoadCount{};
            safe(60);
            CHECK(n.looks >= 1 && other.builds == 0 && wears({}, want), "a build that fails, so the look goes on again: its lash colour isn't left on, Jason isn't built again (%d looks, %d)", n.looks, other.builds);
            metaped::simRebuild = rebuildWas;
            // another mod that turns him back for something nobody can know: once more, then it stops, and says so once
            late = false, dressed(), late = true;
            other.donor.insert(newTee), other.builds = 0, logs = g_log.size();
            pick(), safe(180);
            auto count = [&](const char* what) { int c = 0; for (size_t i = logs; i < g_log.size(); ++i) c += g_log[i].find(what) != std::string::npos; return c; };
            const int stopped = other.builds;
            CHECK(stopped >= 2 && stopped <= 3 && count("Another mod keeps changing Jason back") == 1, "one that turns him back whatever goes on: put on again once, then left, and said once (%d builds in 3 minutes, said %d times)", stopped, count("Another mod keeps changing Jason back"));
            CHECK(library::lookSlot(1) == 0 && !faces::swappedNow() && has(jHead) && !has(hugo[0]), "beta 25: and he's Jason then, in his own look, not something in between");
            CHECK(count("has no version of") == 0, "and never that his clothes have no version for his body");
            safe(300);
            CHECK(other.builds == stopped, "five minutes on: still left alone");
            other.donor.erase(newTee), other.builds = 0;
            library::flipLook(), safe(60);
            CHECK(library::lookSlot(1) == 1 && other.builds == 0 && has(hugo[0]) && !has(jHead), "switched to the ped again once that's over: he's on, and stays");
            late = false, soon.clear();
            metaped::simRemoveLate = nullptr, looks::simDress = dressNow, g_onTime = timeWas;

            // 1.3.9 (Nate, 25 Dec: "he but not she, spawns in nude"): a load with many details of the skin and the body kept with the
            // look: his 20 went on one after another, the clothes last, 13 s after the look was on
            other.here = false;
            start();
            street(kHugo, hugo, {0, 2}), live(20);
            const uint32_t kSpots = 0x7DEF79EAu, hair2 = 0xD9200001u, band = 0xD9200002u, tint = 0xD9200003u, boots = 0xD9200004u, stuck = 0xD9200005u, kBand = 0x5438003Cu;
            g_fakeCat[hair2] = kHair, g_fakeCat[band] = kBand, g_fakeCat[tint] = 0x83BC550Au, g_fakeCat[boots] = kShoes, g_fakeCat[stuck] = kGlasses;
            std::vector<std::pair<uint32_t, uint32_t>> kept{{hugo[4], hair2}, {0u, band}};
            std::vector<uint32_t> skin;
            for (uint32_t i = 0; i < 14; ++i) g_fakeCat[0xD9300000u + i] = kSpots + i, skin.push_back(0xD9300000u + i), kept.push_back({0u, 0xD9300000u + i});
            kept.push_back({0u, tint}), kept.push_back({0u, stuck}), kept.push_back({hugo[5], oldTee}), kept.push_back({hugo[6], oldPants}), kept.push_back({hugo[7], boots});
            faces::stopHairWatch();  // (put on with this menu)
            for (const auto& c : kept) {
                if (c.first) drop(c.first), wearlook::pieceOff(game::me(), c.first);
                metaped::Worn x;
                x.item = c.second, x.cat = g_fakeCat[x.item], x.key.lo = 0x44E21C9000000000ull | x.item, x.key.hi = 0xFF0F0411u, x.key.gender = 1, x.keyAt = 0;
                add(x.item), wearlook::pieceOn(game::me(), x);
            }
            live(10);
            const std::set<uint64_t> before(simDefs.begin(), simDefs.end());
            // the load: himself again, and every file asked for twice (a second) before it's in; the glasses are refused every time
            metaped::simRequests.clear(), metaped::simLoadRequests = 2;
            const auto refusedWas = g_fakeNever;
            const int loadsWas = metaped::simLoadRequests;
            g_fakeNever.insert(stuck);
            double landed = 0, bare = 0, all = 0, last = g_simTime;
            std::string first;
            g_onTime = [&] {
                const bool look = has(hugo[0]);
                if (look && !landed) landed = g_simTime;
                auto any = [&](uint32_t cat) { return std::any_of(simDefs.begin(), simDefs.end(), [&](uint64_t d) { return g_fakeCat[uint32_t(d)] == cat; }); };
                if (look && (!any(kPants) || !any(kTee))) bare += g_simTime - last;
                if (landed && !all && has(oldTee) && has(oldPants) && has(boots) && has(hair2) && has(band) && has(tint) && std::all_of(skin.begin(), skin.end(), has)) all = g_simTime;
                last = g_simTime;
                timeWas();
            };
            const size_t at = g_log.size();
            ++metaped::simObject, dressLucia(jason);
            live(60);
            CHECK(landed > 0 && bare < 0.5, "a load with 19 pieces kept with the look: never without trousers or a shirt for more than a moment (%.2f s)", bare);
            CHECK(all > 0 && all - landed < 6.0, "and all of it on %.1f s after the look", all - landed);
            std::set<uint64_t> after(simDefs.begin(), simDefs.end()), beforeOn = before;
            beforeOn.erase(stuck);
            CHECK(after == beforeOn, "the very pieces from before the load, a headband on its hair and the colour with them; only the one the game refuses is missing");
            size_t tee = 0, spot = 0;
            for (size_t i = at; i < g_log.size(); ++i) {
                if (!tee && g_log[i].find("wardrobe: ") != std::string::npos && g_log[i].find("D9100001") != std::string::npos) tee = i;
                if (!spot && g_log[i].find("D9300000") != std::string::npos) spot = i;
            }
            CHECK(tee && spot && tee < spot, "the clothes before the skin");
            g_fakeNever = refusedWas, metaped::simLoadRequests = loadsWas, g_onTime = timeWas;
        }
        metaped::simMark = 0, g_fakeHeld.clear(), simVhExports().clear();
        other.here = false;

        // thirty looks of his model's near you, each with another head: his is the 28th
        start();
        std::vector<int> all;
        for (int i = 0; i < 30; ++i) all.push_back(i);
        street(kMany, many(27), all);
        CHECK(wears({}, many(27)) && took < 8.0, "one of thirty of the same model: his very look, in %.1f s (12 looks were read before, 4.5 s, and his wasn't among them)", took);
        live(20);
        g_onTime = nullptr;
        faces::forgetSwaps(1), wearlook::testReset(), outside::testReset();
        remove((g_root + "mods/SolaceVI/outside.ini").c_str());
        looks::simDress = dressWas, metaped::simLookOf = lookWas, g_onRespawn = respawnWas;
        looks::simIn.clear(), g_peds.erase(0x7000), on.erase(0x7000), g_street = 0;
        g_leadHash = 0xD058819Fu, g_leadModel = 0x6B13B6B43F959856ull, metaped::simObject = 0;
        g_onRespawn();
        settle(400);
    }
    {   // 1.4.1 (Nate in ZexM, 26 Dec: "i didnt actually see the shirt change", "but said it went on lucia"; "when i tried spawning on
        // of my characters it said i have to switch to lucia"): the server's player is a ped of its own, Lucia is out of sight
        printf("-- a ZexM server's own ped (1.4.1)\n");
        const uint64_t kMine = 0x7100;
        const auto lookWas = metaped::simLookOf;
        const std::vector<uint32_t> hers = {lHead, lEyes, lUp, lLow, lHair, lTee, lShorts, lShoes};
        g_peds[kMine] = kBea, g_playerNow = g_wearer = kMine;
        metaped::simLookOf = [&](const Ped& p, std::vector<metaped::Component>* out) {
            if (p.a == kMine) return false;  // simLook: what the player wears
            if (p.a != 0x1234) return lookWas(p, out);
            for (uint32_t i : hers) out->push_back({g_fakeCat[i], i});
            return true;
        };
        const std::vector<uint32_t> joined = {bHead, bEyes, bUp, bLow, bHair, copper, bTee, cutoffs, bShoes};
        dressLucia(joined);
        session::Link game, server;
        game.lp = server.rp = 50123, game.rp = server.lp = 30120, game.pid = 1, server.pid = 77;
        auto own = [&](double secs) { for (const double until = g_simTime + secs; g_simTime < until;) frame(), session::tick(g_simTime), wardrobe::tick(g_simTime), faces::tick(g_simTime), jobs::runPosted(); };
        auto on = [&](uint32_t i) { return std::count(simDefs.begin(), simDefs.end(), uint64_t(i)) == 1; };
        auto at = [&](const char* list) { while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK); goToList(list), key(VK_RETURN), frames(3); };
        const bool sameInStory = !session::ownPed();
        session::testEngine(true, {game, server}), session::testWalks(false), session::start(), own(60);
        CHECK(!session::allowed() && session::arriving() && simDefs == std::vector<uint64_t>(joined.begin(), joined.end()), "ZexM is still loading you: the menu is off, and nothing on you changed");
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        ui::refresh(), frames(3);
        CHECK(rowOf("Waiting for ZexM to Load You") == 0 && page().items.size() == 1, "Home says so, and has nothing to pick");
        session::testWalks(true), own(6);
        CHECK(!session::allowed(), "you walk: a few seconds more");
        dressLucia({bHead, bEyes, bUp, bLow, bHair, copper, bTee, cutoffs}), own(9);
        CHECK(!session::allowed(), "ZexM still dresses you: counted from there");
        dressLucia(joined), own(20);
        CHECK(session::allowed() && !session::arriving(), "the same things on for 12 s: ready");
        ui::refresh(), frames(3);
        CHECK(sameInStory && session::ownPed() && game::lead() < 0, "you control a ped that's neither Jason nor Lucia");
        g_onOthers = 0;

        at("Wardrobe");
        CHECK(rowOf("Clothing") >= 0 && rowOf("Hair & Body") >= 0 && rowOf("Wearing Now") >= 0 && rowOf("Restore Story Outfit") < 0, "the Wardrobe is the one for your ped");
        capture("4h-zexm-wardrobe");
        wardrobe::wearHairColour(tank, "White Tank Top");  // (setPiece: any page still open from before)
        jobs::runPosted();
        CHECK(on(tank) && !g_onOthers, "a top picked goes on you, and nothing on the Lucia nobody sees (%d)", g_onOthers);
        CHECK(on(bHead) && on(bHair), "you stay you");
        g_logged.clear();
        own(14);
        CHECK(on(tank) && !logged("didn't stay on") && logged("3 s later: 1 of 1 still on") && logged("12 s later: 1 of 1 still on"), "still on 3 and 12 seconds later: in the log, nothing said");
        wardrobe::wearHairColour(hat, "Cap");
        jobs::runPosted();
        CHECK(on(hat), "a hat too");
        dressLucia(joined), own(5);  // the server puts its own clothes back
        CHECK(logged("didn't stay on") == 1, "undone by something else a moment later: said once");

        const auto dressWas = looks::simDress;
        looks::simDress = [&](const Ped& p, int look) {
            if (p.a == kMine) dressLucia(lookOfPerson(looks::simLastDonor, look));  // the game's look call takes the place of all that's on
            else dressWas(p, look);
        };
        auto files = [&](const std::string& dir) { std::vector<std::string> v; if (DIR* d = opendir((g_root + "mods/SolaceVI/library/" + dir).c_str())) { while (dirent* e = readdir(d)) if (std::string(e->d_name).find(".json") != std::string::npos) v.push_back(e->d_name); closedir(d); } std::sort(v.begin(), v.end()); return v; };
        auto text = [](const std::string& p) { std::string t; if (FILE* f = fopen(p.c_str(), "rb")) { char b[4096]; size_t k; while ((k = fread(b, 1, sizeof b, f)) > 0) t.append(b, k); fclose(f); } return t; };
        const std::string lib = g_root + "mods/SolaceVI/library/", annaWas = text(both + "ld-anna.json");
        const size_t spWas = files("both").size(), spOutfitsWas = files("outfits").size();

        g_logged.clear();
        load("SP Characters", "Load Anna");
        CHECK(on(aHead) && on(aUp) && on(aEyes) && !on(bHead) && !on(bUp), "a saved character in ZexM: you have the face and body too");
        CHECK(on(jeans) && on(tank) && on(shades) && on(hat) && !on(cutoffs) && !on(bTee) && !on(aTee), "the clothes are the save's, not the ones from before nor the look's own");
        CHECK(on(aHair) && !on(bHair) && on(red) && !on(copper) && on(aTat), "and the hair with its colour, and the tattoo");
        CHECK(!logged("play as") && !logged("except") && !logged("only the clothes"), "nothing about playing as Lucia, and no piece named as left out");
        CHECK(!g_onOthers && game::modelOf(game::me()) == kBea, "you're still the ped ZexM made");
        load("SP Characters", "Load Bea");
        CHECK(on(bHead) && on(bUp) && !on(aHead) && on(bHair) && on(copper) && !on(aHair) && !on(aTat) && on(bTat) && on(shades), "another one after it: nothing of the last one stays");
        load("SP Outfits", "Load Outfit");
        CHECK(on(cutoffs) && on(tank) && on(hat) && !on(jeans) && on(bHair) && on(bHead), "a saved outfit goes on over them, on one press");
        load("Bodies", "Load Body");
        CHECK(on(bHead) && on(cutoffs) && on(tank), "a face and body: your clothes stay");
        load("SP Characters", "Default Lucia");
        CHECK(on(lHead) && on(lUp) && !on(bHead), "Default Lucia: her own face and body");

        at("SP Characters");
        CHECK(rowOf("Save My Character") < 0 && rowOf("Saved in Story Mode") == 0 && rowOf("Convert All to MP") > 0, "the SP list is for putting on and converting here, not for saving");
        g_logged.clear();
        goTo("Convert All to MP"), key(VK_RETURN), jobs::runPosted(), frames(2);
        const size_t mpNow = files("mp/characters").size();
        CHECK(mpNow == spWas - 2 && logged("converted to MP Characters. Need story mode first (put on, then save again): Beach Look, Beach Look (2).") >= 1, "Convert All to MP: every one but the two old saves that don't say whose face it is, which are named (%zu of %zu)", mpNow, spWas);
        goTo("Convert All to MP"), key(VK_RETURN), jobs::runPosted(), frames(2);
        CHECK(files("mp/characters").size() == mpNow && logged("0 converted to MP Characters"), "once more: no doubles");
        CHECK(text(both + "ld-anna.json") == annaWas && files("both").size() == spWas, "the SP ones are as they were, byte for byte");
        at("MP Characters");
        capture("4i-zexm-mp-characters");
        CHECK(rowOf("Choose a Ped") == 0 && rowOf("Someone Near You") == 1 && rowOf("Save My Character") > 0 && rowOf("Load Anna") > 0, "MP Characters: become someone, save, and the converted ones");
        load("MP Characters", "Load Anna");
        CHECK(on(aHead) && on(jeans) && on(tank) && on(aHair) && !on(lHead), "a converted one goes on just the same");
        at("MP Characters");
        goTo("Save My Character"), key(VK_RETURN), jobs::runPosted(), frames(2);
        const auto saved = files("mp/characters");
        CHECK(saved.size() == mpNow + 1 && files("both").size() == spWas, "saved in ZexM: in the MP list, not in the story one");
        CHECK(goTo("Anna Look 1") || goTo("them Look 1") || goTo("MP Look 1"), "named after who you are");
        const std::string mine = page().items[size_t(ui::selected())].label;
        dressLucia(joined), own(3);
        load("MP Characters", mine);
        CHECK(on(aHead) && on(aUp) && on(jeans) && on(tank) && on(shades) && on(hat) && on(aHair) && on(red) && on(aTat) && !on(bTee), "and it brings back just what was on");
        at("MP Characters");
        g_logged.clear();
        goTo("Convert All to SP"), key(VK_RETURN), jobs::runPosted(), frames(2);
        CHECK(files("both").size() == spWas + 1 && logged("1 converted to SP Characters"), "Convert All to SP: only the one made here; copies don't come back as doubles (%zu)", files("both").size() - spWas);
        at("MP Outfits");
        goTo("Save My Outfit"), key(VK_RETURN), jobs::runPosted(), frames(2);
        CHECK(files("mp/outfits").size() == 1 && files("outfits").size() == spOutfitsWas, "an outfit saved in ZexM is in MP Outfits only");
        at("MP Characters");
        goTo("Back to My ZexM Character"), key(VK_RETURN), jobs::runPosted(), frames(2);
        CHECK(on(bHead) && on(bUp) && on(bTee) && on(cutoffs) && on(bHair) && !on(aHead) && !on(jeans), "Back to My ZexM Character: the one ZexM gave you");
        std::string who, list, why;
        CHECK(wardrobe::serviceCurrent(&who, &list, &why) && who == "lucia" && list.find("B1D0F5B1") != std::string::npos && list.find("D0000006") == std::string::npos,
              "saving an outfit reads what you wear, not what she does");
        CHECK(!g_onOthers, "nothing went on anyone else in all of it (%d)", g_onOthers);
        {   // 2.0.0 beta 5 (Nate: "i have to be a ped of that gender ... it should fully swap"): the ped is ZexM's to change
            uint64_t man = 0;
            for (const models::Model& m : models::list(models::PEDS)) if (!man && game::leadOfModel(m.key) < 0 && wearlook::grownBody(m.key) == 'm') man = m.key;
            const std::string name = models::find(models::PEDS, man)->name;
            const std::vector<uint64_t> hers2 = simDefs;
            g_men = {man}, looks::simLooks[man] = 2, g_logged.clear();
            faces::testWhole(man), jobs::runPosted(), own(2);
            CHECK(simDefs == hers2 && game::modelOf(game::me()) == kBea && logged("Type /solaceped") == 1 && logged(("/solaceped " + name).c_str()) >= 1, "a man while ZexM has you as a woman: nothing half done, it says what to type (/solaceped %s)", name.c_str());
            g_peds[kMine] = man, dressLucia({lHead, lEyes, lUp, lLow, lHair, lTee, lShoes});  // ZexM's own function made you another ped
            session::testWalks(false), own(8);
            CHECK(!session::allowed() && faces::ownName().empty(), "ZexM is at work on the new one: the menu keeps its hands off");
            session::testWalks(true), own(24);
            CHECK(session::allowed() && !faces::ownName().empty() && logged("a ped of the right gender now") == 1, "you walk about a while: he goes on by himself (%s)", faces::ownName().c_str());
            g_men.clear();
        }
        looks::simDress = dressWas;

        session::testReset();
        g_wearer = 0, g_playerNow = 0x1234, g_peds.erase(kMine), metaped::simLookOf = lookWas;
        dressLucia(hers);
        settle(400);
        CHECK(game::lead() == 0 && !session::ownPed(), "story mode again: Lucia");
        g_logged.clear();
        // 2.0.0 beta 34 (Nate: "remove copy to zexm and looks from zexm features from the menu for now"): in story mode there's no way to them; the saves stay
        const std::vector<uint64_t> hersNow = simDefs;
        const size_t mpSaved = files("mp/characters").size() + files("mp/outfits").size();
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        bool any = rowOf("MP Characters") >= 0 || rowOf("MP Outfits") >= 0;
        for (const char* list : {"SP Characters", "SP Outfits"}) at(list), any = any || rowOf("Convert All to MP") >= 0;
        at("SP Characters"), goTo(mine), key(VK_RIGHT), frames(2), any = any || rowOf("Convert to MP") >= 0, key(VK_BACK);
        CHECK(!any && mpSaved > 2 && files("mp/characters").size() + files("mp/outfits").size() == mpSaved, "story mode has no rows for ZexM, and every look saved for it is kept (%zu)", mpSaved);
        ui::push(library::mpBothPage()), frames(3), goTo("Load Anna"), key(VK_RETURN), jobs::runPosted(), frames(2);
        CHECK(simDefs == hersNow && logged("MP saves go on in ZexM") == 1, "and one of those would change nothing here");
        load("SP Characters", mine);
        CHECK(on(aHead) && on(jeans) && on(tank), "one saved in ZexM and converted goes on Lucia in story mode");
        for (const char* d : {"mp/characters/", "mp/outfits/"}) for (const std::string& f : files(std::string(d))) remove((lib + d + f).c_str());
        for (const std::string& f : files("both")) if (text(both + f).find("copy_of") != std::string::npos) remove((both + f).c_str());
        faces::forgetSwaps(0), wearlook::testReset(), dressLucia(hers), settle(400);
    }
#include "saves_tests.inc"
#include "realped_tests.inc"
    for (const std::string& f : made) remove(f.c_str());
    for (const char* f : {"ld-anna.json", "ld-anna-old.json", "ld-bea.json", "ld-pants.json"}) remove((both + f).c_str());
    remove((outfits + "ld-outfit.json").c_str()), remove((bodies + "ld-body.json").c_str());
    faces::forgetSwaps(0);
    remove((g_root + "mods/SolaceVI/wear_look.ini").c_str());
    wearlook::testReset();
    bodyshape::setBodyText(wasText);
    bodyshape::simSet(false, 1);
    looks::simOn = false, looks::simLooks.clear(), looks::simDress = nullptr;
    metaped::simLookOf = nullptr, metaped::simKeyless.clear(), metaped::simNoKey.clear(), metaped::simRequests.clear();
    g_onRespawn = nullptr, g_peds.clear();
    g_fakeCat.clear(), g_fakeHeld.clear(), simLook.clear(), simDefs.clear();
    metaped::simOn = simWas;
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = false;
    while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
}

// 1.4.1: the Clothing Scan of the test builds: what grown people wear, off hidden peds, into a file; stopped, carried on, and
// left where it was by a restart; nothing of the character's own touched
namespace clothesscan { void testReset(); void testOnly(const std::set<uint64_t>& models); size_t testPeople(); size_t testNobodys(); int testKits(); int testNew(); int testRead(); }
// 1.4.1: the pieces from the game's own list of what its people wear: nobody is known to wear them, so somebody who may is looked for
static void unwornTests() {
    printf("== pieces nobody is known to wear (1.4.1)\n");
    const std::string file = g_root + "mods/SolaceVI/who_wears.txt";
    remove(file.c_str());
    wardrobe::testForget();
    std::vector<uint32_t> in(12);
    int shown = 0, few = 0, none = 0;
    const std::set<uint32_t> all = wardrobe::nobodys();
    for (uint32_t i : all) { const size_t n = wardrobe::testLikely(i).size(); few += n < 8, none += !n, ++shown; }
    CHECK(shown > 15000 && !none && few == 0, "%d of them, everyone with people who may wear it (%d with fewer than 8)", shown, few);
    const auto unregWas = metaped::simUnregistered;
    const bool simWas = metaped::simOn, looksWas = looks::simOn, advWas = g_waitAdvances, gameWas = g_fakeGame, meWas = g_fakeMe;
    metaped::simOn = looks::simOn = g_waitAdvances = g_fakeGame = g_fakeMe = true;
    uint32_t it = 0;
    for (uint32_t i : all) if (wardrobe::itemKind(i) == 2 && wardrobe::itemLabel(i).find("Sneakers") != std::string::npos && wardrobe::testLikely(i).size() > 12) { it = i; break; }
    CHECK(it != 0, "a pair of sneakers");
    const std::vector<uint64_t> may = wardrobe::testLikely(it);
    metaped::simUnregistered = all, metaped::simRequests.clear();
    looks::simPin = [&](uint64_t m) { if (m == may[9]) metaped::simUnregistered.erase(it); };
    looks::simPinned.clear();
    size_t at = g_log.size();
    auto wear = [&] { wardrobe::testWearExtraStory(it, 0x44E21C90u); for (int i = 0; i < 20; ++i) jobs::runPosted(), g_simTime += 0.05; };
    auto logged = [&](const char* what) { return std::any_of(g_log.begin() + long(at), g_log.end(), [&](const std::string& l) { return l.find(util::fmt("kit for %08X", it)) != std::string::npos && l.find(what) != std::string::npos; }); };
    double t0 = g_simTime;
    wear();
    CHECK(logged("the 10th asked") && looks::simPinned.count(may[9]) && !looks::simPinned.count(may[10]), "the people who may wear it are asked one after another, until the game knows it (%.1f s)", g_simTime - t0);
    FILE* f = fopen(file.c_str(), "rb");
    char b[64] = "";
    CHECK(f && fgets(b, sizeof b, f) && b == util::fmt("%08X\t%016llX\n", it, (unsigned long long)may[9]), "who it was is kept");
    if (f) fclose(f);
    wardrobe::testForget(), metaped::simUnregistered = all, metaped::simRequests.clear(), looks::simPinned.clear();
    at = g_log.size();
    wear();
    CHECK(logged("registered with model") && looks::simPinned.size() == 1, "after a restart only that one is asked");
    remove(file.c_str());
    wardrobe::testForget(), metaped::simUnregistered = all, metaped::simRequests.clear(), looks::simPin = nullptr;
    at = g_log.size(), t0 = g_simTime;
    wear();
    CHECK(logged("nobody who wears it") && g_simTime - t0 < 20, "nobody has it: it gives up in time (%.1f s)", g_simTime - t0);
    // what stops it: back, another change of yours, a save; and it's only a pick that gets all of its time
    const std::vector<uint32_t> wornThen = metaped::simLook;
    auto again = [&] { wardrobe::testForget(), metaped::simUnregistered = all, metaped::simRequests.clear(), looks::simPinned.clear(), at = g_log.size(), t0 = g_simTime; };
    const auto timeWas = g_onTime;
    auto pick = [&] { wardrobe::testPickExtra(it, 0x44E21C90u); for (int i = 0; i < 20; ++i) jobs::runPosted(), g_simTime += 0.05; };
    const bool openWas = ui::isOpen();
    wardrobe::simKitsSlow = true;
    if (!openWas) key(VK_F3), frames(3);
    if (goTo("Settings")) key(VK_RETURN), frames(2);
    const int page0 = ui::currentMenu();
    again();
    g_onTime = [&] { if (g_simTime > t0 + 2.0 && ui::currentMenu() == page0) ui::pop(); };
    pick();
    CHECK(ui::currentMenu() != page0 && logged("stopped by you") && g_simTime - t0 < 4.0, "going back ends it at once (%.1f s)", g_simTime - t0);
    g_onTime = nullptr, at = g_log.size(), t0 = g_simTime;
    pick();
    CHECK(logged("nobody who wears it") && g_simTime - t0 > 11.0 && g_simTime - t0 < 15.0, "and picked again it looks again, no minute to wait (%.1f s)", g_simTime - t0);
    again();
    g_onTime = [&] { if (g_simTime > t0 + 2.0) wardrobe::stopLooking(); };
    pick();
    CHECK(logged("stopped by you") && g_simTime - t0 < 4.0, "a save of yours too (%.1f s)", g_simTime - t0);
    g_onTime = nullptr;
    again();
    Ped lucia{};
    lucia.a = 0x1234;
    jobs::post("An outfit", [&] { int n = 0; for (uint32_t i : all) if (wardrobe::itemKind(i) == 2 && ++n <= 8) wardrobe::testWear(lucia, i); });
    jobs::runPosted();
    CHECK(g_simTime - t0 < 20.0, "an outfit with eight of them: a few seconds in all, not twelve for each (%.1f s)", g_simTime - t0);
    CHECK(metaped::simLook == wornThen, "and none of it changed anything on her");
    g_onTime = timeWas, wardrobe::simKitsSlow = false;
    if (!openWas && ui::isOpen()) key(VK_F3), frames(3);
    metaped::simUnregistered = unregWas, metaped::simRequests.clear(), looks::simPinned.clear();
    metaped::simOn = simWas, looks::simOn = looksWas, g_waitAdvances = advWas, g_fakeGame = gameWas, g_fakeMe = meWas;
    wardrobe::testForget();
}
static void scanTests() {
    printf("== the clothing scan (1.4.1)\n");
    const uint64_t kNight = util::modelKey("a_f_y_aa_nightlife_sexy_mixed_mid_00"), kGolf = util::modelKey("a_m_o_aa_golfer_sport_mixed_mid_00"), kPolice = util::modelKey("s_m_x_aa_securityguard_00");
    const uint32_t kHead = 0x378AD10Cu, kUpper = 0x3817131Du, kLower = 0x44925BFDu, kHair = 0x864B03AEu, kTee = 0xB7174333u, kPants = 0x1D4C528Au, kShoes = 0xD7C6BADDu, kTattoo = 0x9AB1C4DEu;
    const uint32_t head = 0xE1000001u, up = 0xE1000002u, low = 0xE1000003u, hair = 0xE1000004u, tat = 0x87327A77u, tee = 0xE1000010u, pants = 0xE1000100u, shopShoes = 0x402A97EBu;
    const auto lookOfWas = metaped::simLookOf;
    const auto dressWas = looks::simDress;
    const auto catWas = g_fakeCat;
    const auto lookWas = metaped::simLook;
    const auto defsWas = metaped::simDefs;
    const bool simWas = metaped::simOn, advWas = g_waitAdvances;
    g_fakeGame = g_fakeMe = g_crowd = true, g_fakeLock = false, g_waitAdvances = true, g_playerNow = 0x1234, g_luciaIn = true, g_peds.clear(), g_pedsMade = 0;
    metaped::simOn = looks::simOn = true;
    metaped::simLook = {kHead, kUpper, kLower, kTee}, metaped::simDefs = {head, up, low, 0xE2000001u};
    static std::map<uint64_t, std::vector<uint32_t>> on;
    on.clear();
    auto of = [&](uint64_t model, int look) -> std::vector<uint32_t> {
        std::vector<uint32_t> v = {head, up, low, hair, tat, shopShoes};
        v.push_back(model == kGolf ? tee + 8 : tee + uint32_t(look) % 3);  // three tops, over and over
        v.push_back(pants + (model == kGolf ? 0x40u : 0u) + uint32_t(look));
        return v;
    };
    g_fakeCat = {{head, kHead}, {up, kUpper}, {low, kLower}, {hair, kHair}, {tat, kTattoo}, {shopShoes, kShoes}};
    for (uint32_t i = 0; i < 16; ++i) g_fakeCat[tee + i] = kTee;
    for (uint32_t i = 0; i < 0x80; ++i) g_fakeCat[pants + i] = kPants;
    looks::simLooks[kNight] = 30, looks::simLooks[kGolf] = 4;
    int onHer = 0;
    looks::simDress = [&](const Ped& p, int look) { if (p.a == 0x1234) ++onHer; else on[p.a] = of(g_peds[p.a], look); };
    metaped::simLookOf = [&](const Ped& p, std::vector<metaped::Component>* out) {
        if (p.a == 0x1234) return false;
        if (!on.count(p.a)) on[p.a] = of(g_peds[p.a], 0);
        for (uint32_t i : on[p.a]) out->push_back({g_fakeCat[i], i});
        return true;
    };
    const std::string file = g_root + "mods/SolaceVI/clothes_scan.txt";
    remove(file.c_str());
    auto lines = [&](char kind) {
        std::vector<std::string> v;
        FILE* f = fopen(file.c_str(), "rb");
        char b[4096];
        while (f && fgets(b, sizeof b, f)) if (b[0] == kind) v.push_back(b);
        if (f) fclose(f);
        return v;
    };
    auto run = [&](int n) { for (int i = 0; i < n; ++i) g_simTime += 0.3, clothesscan::tick(g_simTime), jobs::runPosted(); };
    clothesscan::testReset();
    clothesscan::testOnly({});
    clothesscan::testReset();
    clothesscan::testOnly({kNight, kGolf, kPolice, util::modelKey("cs_rafanavarro"), util::modelKey("cs_kat_baby"), util::modelKey("crm_dog_boxer_m_00")});
    CHECK(clothesscan::testPeople() == 3, "grown people only: no child, no animal (%zu)", clothesscan::testPeople());
    CHECK(wearlook::grownBody(util::modelKey("player_story000_01")) == 'm' && !wearlook::grownBody(util::modelKey("cs_rafanavarro")), "by the game's own ped data");
    CHECK(wearlook::grownBody(util::modelKey("cs_raina_koleva")) == 'F' && wearlook::grownBody(util::modelKey("css_ufoara_m_00")) == 'm', "the two adults the data left out (2.0.1)");
    run(3);
    CHECK(lines('C').empty() && !g_pedsMade, "nothing happens before it's started");
    clothesscan::set(true);
    g_fadedOut = true, run(3);
    CHECK(lines('C').empty(), "it waits for a loading screen");
    g_fadedOut = false, g_inCar = true, run(3);
    CHECK(lines('C').empty(), "and while you drive");
    // first of all who wears what: only their kits come in
    const size_t nobodys = clothesscan::testNobodys();
    const std::set<uint32_t> unworn = wardrobe::nobodys();
    CHECK(nobodys == unworn.size() && nobodys > 15000, "the pieces nobody is known to wear (%zu)", nobodys);
    const auto unregWas = metaped::simUnregistered;
    metaped::simUnregistered = unworn;
    const uint32_t hers = *unworn.begin(), his = *std::next(unworn.begin(), 5000);
    looks::simPin = [&](uint64_t m) { if (m == kNight) metaped::simUnregistered.erase(hers); if (m == kGolf) metaped::simUnregistered.erase(his); };
    g_inCar = false, run(1);
    CHECK(clothesscan::testKits() == 3 && !clothesscan::testRead() && !g_pedsMade, "everyone's kit is looked at before anybody is made (%d)", clothesscan::testKits());
    CHECK(clothesscan::testNobodys() == nobodys - 2 && wardrobe::testPinsOf(hers) == std::vector<uint64_t>{kNight} && wardrobe::testPinsOf(his) == std::vector<uint64_t>{kGolf}, "whose they are is known now");
    const auto kl = lines('K');
    CHECK(kl.size() == 3 && std::count_if(kl.begin(), kl.end(), [&](const std::string& l) { return l.find(util::fmt("\t%08X", hers)) != std::string::npos; }) == 1, "and in the file (%zu)", kl.size());
    metaped::simUnregistered = unregWas, looks::simPin = nullptr;
    run(1);
    const int first = clothesscan::testRead();
    CHECK(first > 1 && first < 30, "a few looks at a time, so what you pick meanwhile isn't held up (%d)", first);
    CHECK(g_peds.empty(), "the hidden ped is deleted after them");
    clothesscan::set(false);
    run(5);
    CHECK(clothesscan::testRead() == first, "stopped: it stays stopped");
    clothesscan::testReset();  // the game was closed and started again
    clothesscan::testOnly({kNight, kGolf, kPolice});
    CHECK(clothesscan::testRead() == first && !clothesscan::on(), "after a restart it knows where it was, and waits for you (%d)", clothesscan::testRead());
    clothesscan::set(true);
    bool peek = false;  // something of yours in the middle of it
    g_onTime = [&] { if (!peek && clothesscan::testRead() > first + 1) peek = true, jobs::post("yours", [] {}); };
    run(1);
    g_onTime = nullptr;
    CHECK(peek && clothesscan::testRead() <= first + 4, "a pick of yours gets its turn after the look being read");
    run(60);
    CHECK(!clothesscan::on(), "it stops by itself at the end");
    const auto c = lines('C');
    CHECK(clothesscan::testRead() == 35, "every look of everyone, once: 30, 4 and the one of somebody with no looks (%d)", clothesscan::testRead());
    CHECK(c.size() == 3 + 30 + 1 + 4 + 1, "each piece once: 4 tops, 34 pants and the shoes (%zu)", c.size());
    CHECK(std::none_of(c.begin(), c.end(), [](const std::string& l) { return l.find("E1000001") != std::string::npos || l.find("E1000004") != std::string::npos || l.find("87327A77") != std::string::npos; }),
          "no head, hair or tattoo in it");
    CHECK(std::count_if(c.begin(), c.end(), [](const std::string& l) { return l.find("402A97EB\t") != std::string::npos && l.find("shoes\t2\t1\t") != std::string::npos; }) == 1, "a piece the menu has is marked so");
    CHECK(clothesscan::testNew() == 38, "and not counted as new (%d)", clothesscan::testNew());
    CHECK(lines('W').size() >= 2, "who else wears a piece is noted");
    CHECK(onHer == 0 && metaped::simDefs == std::vector<uint64_t>({head, up, low, 0xE2000001u}), "your own character isn't touched");
    // one that ends the game twice at the same look is left out
    remove(file.c_str());
    if (FILE* f = fopen(file.c_str(), "wb")) fputs("N\t1\nB\ta_m_o_aa_golfer_sport_mixed_mid_00\t0\nN\t2\nB\ta_m_o_aa_golfer_sport_mixed_mid_00\t0\n", f), fclose(f);
    clothesscan::testReset(), clothesscan::testOnly({kGolf}), clothesscan::set(true);
    run(6);
    CHECK(!clothesscan::on() && clothesscan::testRead() == 0 && lines('P').size() == 1 && lines('P')[0].find("\tX\t") != std::string::npos, "somebody who ended the game twice is left out");
    remove(file.c_str());
    clothesscan::testReset();
    looks::simLooks.erase(kNight), looks::simLooks.erase(kGolf);
    metaped::simLookOf = lookOfWas, looks::simDress = dressWas, g_fakeCat = catWas, metaped::simLook = lookWas, metaped::simDefs = defsWas;
    metaped::simOn = simWas, looks::simOn = false, g_waitAdvances = advWas, g_fakeGame = g_fakeMe = g_crowd = false, g_peds.clear(), g_pedsMade = 0;
}

#include "gatehook_tests.inc"
#include "newmenu_tests.inc"
#include "lang_tests.inc"
#include "wheel_tests.inc"
#include "sit_tests.inc"
#include "pads_tests.inc"
#include "folders_tests.inc"
#include "carry_tests.inc"
#include "addon_tests.inc"
int main() {
    const char* r = getenv("SVI_TEST_ROOT");
    g_root = r ? r : "run/";
    if (g_root.back() != '/') g_root += '/';
    wardrobe::itemLabel(1);
    // a mods folder with one outfit already saved
    const std::string lib = g_root + "mods/SolaceVI/library/outfits/";
    if (system(("mkdir -p '" + lib + "' '" + g_root + "mods/SolaceVI/library/bodies'").c_str())) return 2;
    FILE* f = fopen((lib + "beach-day.json").c_str(), "wb");
    fputs("{\"type\":\"outfit\",\"format\":1,\"name\":\"Beach Day\",\"who\":\"lucia\",\"outfit\":\"12510F45,EB888E63\",\"created\":1766000000}\n", f);
    fclose(f);
    const std::string both = g_root + "mods/SolaceVI/library/both/";
    if (system(("mkdir -p '" + both + "'").c_str())) return 2;
    f = fopen((both + "beach-look.json").c_str(), "wb");
    fputs("{\"type\":\"both\",\"format\":1,\"name\":\"Beach Look\",\"who\":\"lucia\",\"outfit\":\"12510F45\","
          "\"shape\":{\"body\":{\"belly\":20},\"size\":100,\"stand\":true},\"created\":1766000000}\n", f);
    fclose(f);
    // 1.1.0: the Wardrobe's old Outfits slots move into SP Outfits once; one already there isn't added twice
    f = fopen((g_root + "mods/SolaceVI/addons.ini").c_str(), "wb");  // an add-on that ran in the last game
    fputs("last-time=1|Last Time|2.0|Somebody|1\n", f), fclose(f);
    f = fopen((g_root + "mods/SolaceVI/outfits.ini").c_str(), "wb");
    fputs("lucia_2=12510F45,EB888E63\n", f);
    fclose(f);
    simGetPadState() = reinterpret_cast<FARPROC>(&fakePadState);

    {   // 1.3.3: snow on the ground: the renderer's coverage type, "no temperature" and the white coverage, then the
        // game's own back (an image as big as the game's, untouched pages never allocated)
        printf("== snow on the ground\n");
        const size_t imgSize = 0x09F36200;
        uint8_t* img = static_cast<uint8_t*>(calloc(1, imgSize));
        alignas(16) static uint8_t rend[0x850] = {};
        const uint64_t white = 0x77770000, black = 0xB1AC0000, rp = reinterpret_cast<uint64_t>(rend);
        memcpy(img + 0x092E32C8, &rp, 8);
        memcpy(img + 0x09F361D0, &white, 8);
        memcpy(img + 0x09165038, &black, 8);
        float spot = 5.f;
        memcpy(rend + 0x3F0, &spot, 4);
        weather::testSnowImage(img);
        weather::testCover(true, 1.0);
        int32_t type = 0; uint64_t slot = 0; float spotNow = 0.f;
        memcpy(&type, rend + 0x220, 4); memcpy(&slot, img + 0x09165038, 8); memcpy(&spotNow, rend + 0x3F0, 4);
        CHECK(type == 2 && rend[0x810] == 1 && slot == white && spotNow > 100.f, "snow on the ground: xmas cover, no temperature, white coverage, re-check");
        weather::testCover(true, 1.5);  // not built yet: no second re-check inside the second
        float spot2 = 0.f; memcpy(&spot2, rend + 0x3F0, 4);
        weather::testCover(true, 2.1);
        float spot3 = 0.f; memcpy(&spot3, rend + 0x3F0, 4);
        CHECK(spot2 == spotNow && spot3 > spot2, "re-checked once a second until the cover is built");
        rend[0x218] = 1;
        weather::testCover(true, 3.2);
        float spot4 = 0.f; memcpy(&spot4, rend + 0x3F0, 4);
        CHECK(spot4 == spot3, "no re-checks once it's built");
        weather::testCover(false, 4.0);
        memcpy(&type, rend + 0x220, 4); memcpy(&slot, img + 0x09165038, 8);
        CHECK(type == 0 && rend[0x810] == 0 && slot == black, "off: the game's own coverage type, temperature and texture back");
        weather::testSnowImage(nullptr);
        free(img);
    }
    carryTests();
    printf("== start\n");
    lookStandIns();  // 2.0.0: letterings, pictures and sounds
    omui::loadSettings();
    CHECK(omui::newMenu(), "the new menu is the one that comes on");
    omui::look().newMenu = false;  // the tests from here on are the old menu's; the new one's are newMenuTests
    CHECK(!*faces::realOn(), "you're always Jason or Lucia (beta 23)");
    lang::init();
    models::load();
    library::init();
    sviTestBuildMenus();
    CHECK(library::count(true) == 1 && library::count(false) == 0, "one outfit, no body types");
    CHECK(library::countBoth() == 1, "one character (outfit + body) set");
    CHECK(fileText(g_root + "mods/SolaceVI/settings.ini").find("slots_moved=1") != std::string::npos,
          "the old Outfits slots were looked at once (the one that's already in SP Outfits not added twice)");
    CHECK(omui::look().side == 0, "the menu is on the left by default");
    if (const char* file = getenv("SVI_LANG_FIT")) return langFit(file), 0;
    if (getenv("SVI_NEW_ONLY")) {
        newMenuTests();
        addonTests();
        langTests();
        printf("%d passed, %d failed\n", g_pass, g_fail);
        return g_fail ? 1 : 0;
    }

    printf("== opening and closing\n");
    frames(2);
    CHECK(!ui::isOpen(), "closed at the start");
    key(VK_F3);
    CHECK(ui::isOpen() && page().title == "Home", "F3 opens it on the home page");
    goTo("SP Characters");
    capture("1-home");
    frames(6);
    CHECK(drawn("SOLACEVI") && drawn("SP Outfits") && drawn("Wardrobe"), "home is drawn: brand, SP Outfits, Wardrobe");
    goTo("Settings"), frames(6);
    CHECK(drawn("Settings"), "and further down, Settings");
    goTo("SP Characters"), frames(6);
    // 1.3.6: the whole character first, then the outfits that change on it; body types are in SP Characters
    CHECK(rowOf("SP Characters") == 0 && rowOf("SP Outfits") == 1 && rowOf("My Body Types") < 0,
          "home starts with SP Characters, then SP Outfits, and has no My Body Types");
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

    printf("== SP Outfits: rename and delete\n");
    key(VK_F3);
    CHECK(goTo("SP Outfits"), "SP Outfits selected");
    key(VK_RETURN);
    CHECK(page().title == "SP Outfits" && rowOf("Save My Outfit") == 0 && rowOf("Beach Day") < 0 && rowOf("Lucia") == rowOf("Jason") + 1 && rowOf("Peds") == rowOf("Lucia") + 1,
          "SP Outfits: Jason, Lucia and Peds under the save rows (beta 28)");
    goTo("Save My Outfit");
    capture("2a-save-my-outfit");
    CHECK(goTo("Beach Day") && page().title == "Lucia", "Beach Day is in Lucia");
    frames(3);
    CHECK(drawn("Beach Day") && drawn("Lucia"), "Beach Day drawn, with whose it is");
    capture("2-my-outfits");
    key(VK_RIGHT);
    {   // the options hint: the d-pad with Right lit (Right is what opens them; Left does nothing), drawn, not a triangle
        key(VK_BACK);
        g_padNow.buttons = 0x0002;  // d-pad Down, so the hints are the pad's
        frame();
        g_padNow.buttons = 0;
        goTo("Beach Day");
        g_padNow.buttons = 0x0001, frame(), g_padNow.buttons = 0, frame();
        g_padNow.buttons = 0x0002, frame(), g_padNow.buttons = 0, frames(2);
        CHECK(omui::padInUse() && drawn("Options") && !drawn("\xE2\x96\xB6"), "on a pad the options hint is the drawn d-pad, no play or pause sign");
        capture("2d-options-hint-pad");
        g_padNow.buttons = 0x0004, frame(), g_padNow.buttons = 0, frame();
        CHECK(page().title == "Lucia", "d-pad Left opens nothing");
        g_padNow.buttons = 0x0008, frame(), g_padNow.buttons = 0, frame();
    }
    CHECK(page().title == "Beach Day" && rowOf("Wear") == 0 && rowOf("Delete") >= 0, "d-pad Right opens its page: Wear, Rename, Replace, Delete");
    {   // 1.3.8: Keep It On (Jamie Cross: mission outfits the game's wardrobe can't keep)
        CHECK(rowOf("Keep It On") >= 0, "a saved outfit's page has Keep It On");
        goTo("Keep It On");
        key(VK_RETURN);
        frames(3);
        CHECK(rowOf("Stop Keeping It On") >= 0 && fileText(g_root + "mods/SolaceVI/keep_on.ini").find("keep_on_lucia=0:beach-day.json") != std::string::npos,
              "Keep It On keeps Beach Day for Lucia (keep_on.ini), and the row says Stop Keeping It On");
        goTo("Stop Keeping It On");
        key(VK_RETURN);
        frames(3);
        CHECK(rowOf("Keep It On") >= 0 && fileText(g_root + "mods/SolaceVI/keep_on.ini").find("keep_on_lucia=0:") == std::string::npos,
              "and Stop Keeping It On ends it");
        metaped::Worn a, b, hair;
        a.item = 0x11111111u, a.cat = 0x768BC00Au;  // undies (a listable place)
        b.item = 0x22222222u, b.cat = 0x768BC00Au;
        hair.item = 0x33333333u, hair.cat = 0x864B03AEu;
        const std::string list = "=11111111:768BC00A:0:0:0,=22222222:768BC00A:0:0:0,=33333333:864B03AE:0:0:0";
        CHECK(library::keepMissing(list, {a, b, hair}) == 0 && library::keepMissing(list, {a}) == 1 && library::keepMissing(list, {}) == 2,
              "Keep It On counts the outfit's missing clothes, not its hair");
    }
    {   // 1.3.8 (Nate's logs with only our mod: the shoes went on, the game held "outfit BD93C8EA", the shoes, for Lucia,
        // and every piece after them was refused): the held-outfit lock, with the stand-in game. Pieces one after another
        // all go on, because a held outfit that's just the piece put on is let go.
        g_fakeGame = g_fakeLock = true;
        g_fakeHeld.clear(), g_fakeWorn.clear(), g_fakeRefused = 0;
        Ped lucia{};
        lucia.a = 0x1234;
        int on = 0;
        for (uint32_t item : {0xBD93C8EAu, 0x6AE9492Bu, 0xDE4419DBu, 0x569E4E2Du, 0x0BB07CA8u, 0xB94AF440u}) {  // Camila's outfit 19
            metaped::PieceKey k;
            k.lo = item | (uint64_t(0x44E21C90u) << 32), k.hi = 0xFF0F0401u, k.gender = 0;
            on += metaped::wearPiece(lucia, k);
        }
        CHECK(on == 6 && g_fakeRefused == 0 && g_fakeHeld[0xD058819Fu] == 0,
              "with the held-outfit lock (only our mod loaded), all 6 of Camila's pieces go on one after another (%d on, %d refused)", on, g_fakeRefused);
        g_fakeGame = g_fakeLock = false;
    }
    {   // 1.3.9 (Nate: "i applied some makeup and my outfit completely reset"; his logs: a build fills in pieces from the
        // outfit the game keeps for her): the stand-in game's build drops what was put on and fills in from that kept
        // outfit. Built again "keeping everything", she ends up wearing exactly what she wore before: the dropped pieces
        // back, the kept outfit's fill-ins off.
        g_fakeGame = true, g_fakeLock = false, g_waitAdvances = true;
        g_fakeHeld.clear(), g_fakeWorn.clear(), g_fakeRefused = 0, g_fakeCat.clear();
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        Ped lucia{};
        lucia.a = 0x1234;
        const uint32_t kBody = 0x3817131Du, kTops = 0x11110001u, kPants = 0x11110002u, kTat = 0x11110003u, kJacket = 0x11110004u;
        const uint32_t top = 0xA0000001u, pants = 0xA0000002u, tattoo = 0xA0000003u, keptJacket = 0xA0000004u;
        g_fakeCat = {{top, kTops}, {pants, kPants}, {tattoo, kTat}, {keptJacket, kJacket}};
        metaped::simLook = {kBody, kTops, kPants, kTat};
        metaped::simDefs = {0, top, pants, tattoo};
        metaped::simRebuild = [&](const Ped&) {  // the game's build: her top, and the kept outfit's jacket over what she wore
            metaped::simLook = {kBody, kTops, kJacket};
            metaped::simDefs = {0, top, keptJacket};
            return true;
        };
        wardrobe::rebuildKeeping(lucia, "test", false);
        std::vector<metaped::Worn> on;
        metaped::worn(lucia, &on, nullptr);
        auto wears = [&on](uint32_t it) { return std::any_of(on.begin(), on.end(), [it](const metaped::Worn& x) { return x.item == it; }); };
        CHECK(wears(top) && wears(pants) && wears(tattoo) && !wears(keptJacket),
              "a build that fills in from the outfit the game keeps leaves her as she was (pants %d, tattoo %d back; kept jacket %s)",
              wears(pants), wears(tattoo), wears(keptJacket) ? "still on" : "off");
        // the hair colour drawn again while the game holds another outfit for her (Nate's log on 1.3.8, 00:44:46: refused)
        metaped::simRebuild = nullptr;
        g_fakeLock = true;
        const uint32_t kHairColour = 0x83BC550Au, colour = 0xAFA8B4C2u, heldOther = 0xB94AF440u;
        g_fakeCat[colour] = kHairColour;
        metaped::simLook = {kBody, kHairColour};
        metaped::simDefs = {0, colour};
        g_fakeHeld[0xD058819Fu] = heldOther;
        g_fakeRefused = 0;
        const int redrawn = wardrobe::redrawHairColour(lucia);
        CHECK(redrawn == 1 && g_fakeRefused == 0 && g_fakeHeld[0xD058819Fu] == heldOther,
              "the hair colour is drawn again while the game holds another outfit for her, and that outfit is held again after (%d on, %d refused)",
              redrawn, g_fakeRefused);
        metaped::simLook.clear(), metaped::simDefs.clear(), g_fakeCat.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeLock = g_waitAdvances = false;
    }
    {   // 1.3.9 (Nate's log of 23 Dec, 03:29:47 to 03:30:18): the 11 nameless rows of a cloned person in Wearing Now, with
        // the places and items from that log. One was the tattoo; 8 were settings of the body's shape.
        g_fakeGame = true, g_fakeLock = false, g_waitAdvances = true;
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        Ped lucia{};
        lucia.a = 0x1234;
        metaped::simLook = {0x3817131Du, 0xE6DDD8D7u, 0xE52A2D00u, 0x2F4A4518u, 0x5CD3731Au, 0xA0247E2Du, 0xD45CC3CEu, 0xC3F0FF7Du, 0xAF401FA6u, 0x9AB1C4DEu, 0x767601EEu, 0x1BF7ABF8u};
        metaped::simDefs = {0, 0x1283A1AEu, 0xE8AC2E5Du, 0xC8679107u, 0x78DBDD55u, 0xA968F6C6u, 0x7851A5C3u, 0x76DC7729u, 0xC275D7B4u, 0x87327A77u, 0x0FF1D707u, 0xE0CA00F5u};
        int body = 0;
        std::vector<std::string> rows = wardrobe::testUnlisted(lucia, &body);
        std::sort(rows.begin(), rows.end());
        std::string all;
        for (const std::string& r : rows) all += " [" + r + "]";
        CHECK(rows == std::vector<std::string>({"Full Face Makeup 41", "Left Upper Arm Tattoo 43", "Unnamed piece 76DC7729"}) && body == 9,
              "Nate's cloned person: the tattoo's row says where it is, the body's shape isn't offered (%d of the body):%s", body, all.c_str());
        CHECK(std::any_of(g_log.begin(), g_log.end(), [](const std::string& s) { return s.find("9AB1C4DE(tattooarmuprlt):87327A77") != std::string::npos && s.find("C3F0FF7D(no name):76DC7729") != std::string::npos; }),
              "and the log names each place, with the one that has no name yet");
        const double t0 = g_simTime;
        const bool off = wardrobe::testTakeOff(lucia, 0x87327A77u, 0x9AB1C4DEu);
        const double t1 = g_simTime;
        const bool again = wardrobe::testTakeOff(lucia, 0x87327A77u, 0x9AB1C4DEu);
        const double t2 = g_simTime;
        CHECK(off && !again && wardrobe::testUnlisted(lucia, nullptr).size() == 2 && t2 - t1 < 0.1,
              "the tattoo comes off, and picking its row a second time is over at once (%.1f s, then %.1f s)", t1 - t0, t2 - t1);
        struct { const char* place; const char* label; } want[] = {
            {"tattoolegsleevert", "Tattoo: right leg sleeve"}, {"tattoobackfull", "Tattoo: back, all of it"}, {"tattooneckctr", "Tattoo: neck, center"},
            {"tattoofacecheeklt", "Tattoo: left cheek"}, {"tattoohandfingersrt", "Tattoo: right fingers"}, {"tattoobacklwrctr", "Tattoo: lower back, center"},
            {"tattoochestlt", "Tattoo: left chest"}, {"pigment_moles_legs", "Moles, legs"}, {"environment_suntan_body", "Tan lines, body"}, {"specs", "Glasses"}};
        int right = 0;
        for (const auto& w : want) {
            const places::Place* pl = places::find(util::joaat(w.place));
            if (pl && pl->label == w.label) ++right;
            else printf("    %s: %s\n", w.place, pl ? pl->label.c_str() : "not found");
        }
        CHECK(right == 10, "places on other people are named too (%d of 10)", right);
        int real = 0;  // places of the game's named people (their hashes) this menu knew nothing about
        for (uint32_t h : {0x2E3FF261u, 0x089B9D09u, 0x44EB5200u, 0x399FB475u, 0x12926679u, 0xB28D1F1Au, 0x1509EAFFu, 0x413DA039u, 0x509345D4u, 0x7FEA21F5u, 0x69057228u, 0xF3A56B84u,
                           0x0D1F1B4Du, 0x69DABB8Bu, 0x766EF65Au, 0x822A4D8Cu, 0xB249C93Bu, 0x9D7FC81Cu, 0xEB4099EEu, 0xF1BA7686u}) {
            const places::Place* pl = places::find(h);
            real += pl && pl->kind == places::Kind::Tattoo;
        }
        CHECK(real == 20, "the 20 tattoo places most seen on the game's people are all known (%d)", real);
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_waitAdvances = false;
    }
    {   // 1.3.8 (Nate's logs with only our mod: Camila's pieces "no key", the shoes keyed once and not 4 s later): a game
        // with no other mod loaded. A piece made for another body has no key until its content tag is on, and the game
        // refills the switched-on set from the played body's own pieces. Our own unlock switches it on before every key.
        const bool was = metaped::simOn;
        metaped::simOn = true;
        metaped::simTagged = {0x569E4E2Du, 0xBD93C8EAu};  // Camila's dress and shoes
        metaped::simTagsOn.clear();
        metaped::simTagSwitches = 0;
        metaped::PieceKey k;
        std::string why;
        const bool first = metaped::pieceKey(game::me(), 0xBD93C8EAu, &k, &why, 0x44E21C90u);
        metaped::simTagsOn.clear();  // the game refills the set (Nate's log: a few pieces taken off in between)
        const bool again = metaped::pieceKey(game::me(), 0xBD93C8EAu, &k, &why, 0x44E21C90u);
        const bool dress = metaped::pieceKey(game::me(), 0x569E4E2Du, &k, &why);
        CHECK(first && again && dress && metaped::simTagSwitches == 3,
              "a piece made for another body gets its key with only our mod loaded, also after the game refills its content tags");
        metaped::simTagged.clear(), metaped::simTagsOn.clear();
        metaped::simOn = was;
    }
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
    CHECK(!fileExists(lib + "beach-day.json") && page().title == "Lucia" && library::count(true) == 0, "Delete deletes it and goes back to the list");
    key(VK_BACK);
    goTo("Save My Outfit");
    key(VK_RETURN);
    frames(2);
    CHECK(library::count(true) == 0 && std::any_of(g_log.begin(), g_log.end(), [](const std::string& s) {
              return s.find("Couldn't read what you're wearing") != std::string::npos;
          }), "saving with no character says why (nothing saved)");
    key(VK_BACK);
    CHECK(page().title == "Home", "Backspace goes back home");

    printf("== mission outfits in the game's wardrobe (1.3.8: the game refuses their pieces)\n");
    CHECK(goTo("SP Outfits"), "back on SP Outfits");
    key(VK_RETURN);
    frames(2);
    goTo("Save My Outfit to the Game's Wardrobe");
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "Save to the Game's Wardrobe" && rowOf("Story and Mission Outfits (Try)") < 0 && rowOf("Wardrobe Slots") >= 0,
          "no Story and Mission Outfits (Try) row: the game answered no for every mission piece (1.3.7 log)");
    key(VK_BACK);
    key(VK_BACK);
    frames(2);

    printf("== SP Characters\n");
    CHECK(goTo("SP Characters"), "SP Characters is on the home page");
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "SP Characters" && rowOf("Save My Character") == 0 && rowOf("Jason") > 0 && rowOf("Lucia") == rowOf("Jason") + 1 && rowOf("Peds") == rowOf("Lucia") + 1 && rowOf("Beach Look") < 0,
          "SP Characters: the save rows, then a folder each for Jason, Lucia and Peds");
    goTo("Lucia"), key(VK_RETURN), frames(2);
    CHECK(page().title == "Lucia" && rowOf("Beach Look") >= 0, "Beach Look is in Lucia's");
    frames(3);
    capture("2b-my-characters");
    goTo("Beach Look");
    key(VK_RIGHT);
    frames(2);
    CHECK(page().title == "Beach Look" && rowOf("Put On") == 0 && rowOf("Replace With My Character Now") >= 0,
          "its page: Put On, Rename, Replace, Delete");
    key(VK_BACK), key(VK_BACK), frames(2);
    goTo("Save My Character");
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
    key(VK_BACK), key(VK_BACK);
    goTo("Wardrobe");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Face Swap") < 0 && rowOf("Outfits") < 0 && rowOf("Body Shape") < 0, "the Wardrobe is clothes only: no Face Swap, Outfits or Body Shape");
    CHECK(rowOf("Clothing") == 0 && rowOf("Copy Someone's Outfit") == 4 && rowOf("More Options") == int(page().items.size()) - 1 &&
              rowOf("Both Genders") < 0 && rowOf("Stay Undressed") < 0,
          "the Wardrobe is short: Clothing first, Copy Someone's Outfit in it, switches under More Options");
    goTo("Copy Someone's Outfit");
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "Copy Someone's Outfit" && rowOf("Copy Nearest Person") == 0, "Copy Someone's Outfit opens on Copy Nearest Person");
    capture("4c-copy-outfit");
    key(VK_BACK);
    CHECK(rowOf("Ready-Made Outfits") == 3, "1.3.0: Ready-Made Outfits sits with Copy Someone's Outfit, under Whole outfits");
    goTo("Ready-Made Outfits");
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "Ready-Made Outfits", "Ready-Made Outfits opens");
    capture("4c-ready-outfits");
    key(VK_BACK);
    goTo("More Options");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Both Genders") >= 0 && rowOf("Stay Undressed") >= 0 && rowOf("Clothing") < 0, "More Options holds the Wardrobe's other rows");
    key(VK_BACK);
    key(VK_BACK);
    goTo("SP Characters");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Default Lucia") >= 0 && rowOf("Default Jason") >= 0, "SP Characters always has Default Lucia and Default Jason");
    capture("4c-default-bodies");
    key(VK_BACK);
    // 1.2.0: Face & Body holds everything about the person, in the order you'd use it
    CHECK(rowOf("Body Shape") < 0 && rowOf("Face & Body") == rowOf("Wardrobe") + 1 && rowOf("Restore Character") == rowOf("Undo Last Change") + 1, "home: Face & Body after the Wardrobe, Restore Character with Undo");
    {
        std::string why;
        CHECK(facemesh::selfTest(&why), "the nose, lips and brows shapes%s%s", why.empty() ? "" : ": ", why.c_str());
    }
    goTo("Face & Body");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Face Swap") == 0 && rowOf("Body Swap") == 1 && rowOf("Full Swap") == 2 && rowOf("Hairstyle From Someone") < 0 &&
              rowOf("Body Shape") == 3 && rowOf("Body Part Sizes") == 4 && rowOf("Face Shape") == 5 &&
              rowOf("Makeup") == 6 && rowOf("Body Hair From Someone") == 7 && rowOf("Undo Last Change") == 8 && rowOf("Reset to My Own") == 9,
          "Face & Body: Face Swap, Body Swap, Full Swap (next to them, 1.3.9), no Hairstyle From Someone (1.3.8), Body Shape, Body Part Sizes, Face Shape, Makeup, Body Hair, Undo, Reset");
    capture("4c-face-body");
    goTo("Makeup");  // 1.3.0
    key(VK_RETURN);
    frames(2);
    CHECK(page().title == "Makeup" && !page().items.empty(), "Face & Body > Makeup opens (the Wardrobe's makeup and brow pages)");
    capture("4c-makeup");
    key(VK_BACK);
    goTo("Body Shape");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Face Swap") < 0 && rowOf("Body Swap") < 0, "Body Shape is only its sliders");
    key(VK_BACK);
    goTo("Face Swap");
    key(VK_RETURN);
    frames(3);
    CHECK(page().title == "Face Swap" && rowOf("Play as Jason or Lucia") >= 0 && rowOf("Clone Nearest Person") < 0,
          "Face Swap opens (no story character here: it says so), with no clone in it");
    capture("4c-face-swap");
    key(VK_BACK);
    key(VK_BACK);
    goTo("Restore Character");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Fix Missing Body Parts") == 0 && rowOf("Reset to My Own") == 1,
          "Restore Character starts with Fix Missing Body Parts (1.3.4), then Reset");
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
    bodyshape::testOwnSize(1, 0.942f);
    auto sizeOf = [&](float theirs, int who) { them.size = theirs; bodyshape::matchBody(them, who ? "lucia" : "jason"); const std::string t = bodyshape::bodyText(who ? "lucia" : "jason"); return strtof(t.c_str() + 5, nullptr); };
    // Nate, 25 Dec: "the body swap works but im not same hight"
    const float taller = sizeOf(1.058f, 1), alike = sizeOf(0.942f, 1);
    CHECK(std::fabs(taller * 0.942f / 100 - 1.058f) < 0.001f && alike == 100.f, "a swap to someone taller than Lucia: as tall as they are (%.1f%%), and to someone of her size: her own", taller);
    const std::string jason = bodyshape::bodyText("jason");
    bodyshape::testOwnSize(0, 1.027f);
    const float shorter = sizeOf(0.945f, 0);
    CHECK(std::fabs(shorter * 1.027f / 100 - 0.945f) < 0.001f, "the man from his log, 0.945 to Jason's 1.027: all of it, not 97%% (%.1f%%)", shorter);
    const std::string kept = bodyshape::bodyText("jason");
    bodyshape::setBodyText("size=97;belly_fat=5", "jason");
    CHECK(bodyshape::bodyText("jason") == "size=97;belly_fat=5", "an older save's 97%% stays what it was");
    bodyshape::setBodyText(kept, "jason");
    CHECK(bodyshape::bodyText("jason") == kept, "a save with their height gives it back (%s)", kept.substr(0, 9).c_str());
    bodyshape::setBodyText("size=40", "jason");
    CHECK(bodyshape::bodyText("jason") == "size=85", "a code can't make anyone smaller than a grown person");
    bodyshape::setBodyText(jason, "jason"), bodyshape::testOwnSize(0, 0);
    bodyshape::setBodyText(before);
    CHECK(bodyshape::bodyText() == before, "the sliders from before come back");
    bodyshape::testOwnSize(1, 0);
    printf("== Clothes Fit: the bones of a garment, however the body is built again (2.0.1)\n");
    {
        // a stand-in for the skeleton: six bones, the places they have now and what's at each place. A piece of clothing going on gives the bones
        // other places in the same skeleton, and puts their own resting places there
        const float rest[6][3] = {{0.02f, 0.f, 0.10f}, {0.02f, 0.09f, 0.f}, {0.30f, 0.f, 0.f}, {0.05f, 0.f, -0.12f}, {0.05f, -0.11f, 0.f}, {0.f, 0.04f, 0.04f}};
        short tab[6];
        float at[6][3];
        std::vector<int> order;
        const auto build = [&](const std::vector<int>& bones) { for (short& t : tab) t = -1; order = bones; for (size_t i = 0; i < bones.size(); ++i) tab[bones[i]] = short(i), memcpy(at[i], rest[bones[i]], 12); };
        clothesfit::Bone hips[2];  // bones 0 and 3, moved 2 cm out
        const auto bind = [&] { clothesfit::Bone was[2] = {hips[0], hips[1]}; for (int k = 0; k < 2; ++k) hips[k] = clothesfit::Bone{}, hips[k].id = k, hips[k].bone = k * 3, hips[k].slot = tab[k * 3], was[k].id == k ? clothesfit::carry(hips[k], was[k]) : void(); };
        const auto pose = [&](bool fromAnim) {
            for (clothesfit::Bone& b : hips) {
                const int slot = clothesfit::place(b, tab, 6, int(order.size()));
                if (slot < 0) continue;
                if (fromAnim) memcpy(at[slot], rest[order[size_t(slot)]], 12);
                const float push[3] = {0, 0, 0};
                float to[3];
                clothesfit::base(b, at[slot]);
                if (clothesfit::outward(b, 0.02f, push, to)) clothesfit::wrote(b, at[slot], to);
            }
        };
        const auto right = [&](bool others = true) {  // both 2 cm further out, nothing else touched
            bool ok = true;
            for (size_t i = 0; i < order.size(); ++i) {
                const float* r = rest[order[i]];
                const bool ours = order[i] == 0 || order[i] == 3;
                const float far_ = std::hypot(at[i][1], at[i][2]) - std::hypot(r[1], r[2]);
                ok = ok && std::fabs(at[i][0] - r[0]) < 1e-4f && (ours ? std::fabs(far_ - 0.02f) < 1e-4f : !others || std::fabs(far_) < 1e-4f);
            }
            return ok;
        };
        build({0, 1, 3, 4}), bind(), pose(false);
        CHECK(right(), "clothes on: 2 cm further out");
        for (int i = 0; i < 200; ++i) pose(i % 3 == 0);
        CHECK(right(), "and no more than that, frame after frame, whether the game writes them again or leaves ours");
        build({1, 5, 4, 0, 2, 3}), pose(false);
        CHECK(right(), "another piece goes on, the bones are at other places: the right ones move at once, and no other");
        bind(), pose(false), pose(true), pose(false);
        CHECK(right(), "bound again: the same");
        for (const auto& b : std::vector<std::vector<int>>{{3, 0}, {4, 3, 1, 0}, {2, 1, 0, 5, 3, 4}, {0, 3, 1, 2, 4, 5}}) build(b), pose(false), pose(false), bind(), pose(false), pose(false);
        CHECK(right(), "piece by piece, as a saved character goes on: right at the end");
        {   // built again and the pose copied along: ours is known, not taken for the garment's own
            float mine[2][3];
            for (int k = 0; k < 2; ++k) memcpy(mine[k], at[hips[k].slot], 12);
            build({5, 3, 0}), memcpy(at[tab[0]], mine[0], 12), memcpy(at[tab[3]], mine[1], 12), pose(false);
            CHECK(right(), "a build that carries ours along: not twice of it");
        }
        build({1, 0}), pose(false), bind(), pose(false);
        CHECK(right(), "a piece off: the bone that's left is right");
    }
    bodyshape::simSet(false, 1);
    {   // 1.3.9: standing at another size than one's own, feet on the ground and knees straight. The stand-in keeps the hips at the
        // rig's height, as the game does, and its legs reach for the ground: bent when it's near, stretched all the way when it isn't
        const float thigh = 0.44f, calf = 0.43f, whole = thigh + calf, ground = 0.90f, hipZ = -ground + standing::kNatural * whole;
        struct Got { float sole, legs; };
        // step: how far apart the feet are along the way; up: the back foot's height in a step; pelvis: the game lowers the hips itself
        auto stand = [&](float r, float step, float up, bool pelvis, float seat, float* prev, bool settle) {
            const float floor = -(ground + standing::kAnkle) / r;  // the sole of a foot on the ground
            standing::Legs l{};
            float hz = hipZ - seat;
            if (pelvis && r < 1) hz = std::min(hz, floor + standing::kAnkle + standing::kNatural * whole);
            standing::Move m;
            for (int pass = 0; pass < (settle ? 200 : 1); ++pass) {
                for (int k = 0; k < 2; ++k) {
                    const float want[3] = {k ? step / 2 : -step / 2, 0, floor + standing::kAnkle + (k ? up : 0)};
                    l.hip[k][0] = l.hip[k][1] = 0, l.hip[k][2] = hz;
                    float d[3] = {want[0], 0, want[2] - hz}, n = std::sqrt(d[0] * d[0] + d[2] * d[2]);
                    const float reach = std::min(n, whole * 0.9995f);
                    for (int a = 0; a < 3; ++a) l.foot[k][a] = l.hip[k][a] + d[a] / n * reach;
                    const float x = (thigh * thigh - calf * calf + reach * reach) / (2 * reach), y = std::sqrt(std::max(0.f, thigh * thigh - x * x));
                    l.knee[k][0] = d[0] / n * x - d[2] / n * y, l.knee[k][1] = 0, l.knee[k][2] = hz + d[2] / n * x + d[0] / n * y;
                }
                const float was = *prev;
                m = standing::move(l, r - 1, ground, *prev);
                if (std::fabs(m.hips - was) > 0.0051f) return Got{99, 99};  // a jump
                *prev = m.hips;
            }
            const float z = std::min(l.foot[0][2], l.foot[1][2]) - m.feet, h = l.hip[0][2] + m.hips;
            return Got{(z - standing::kAnkle - floor) * r, (h - z) / whole};  // metres off the ground; how straight the legs are
        };
        bool on = true, straight = true, walks = true, sits = true, once = true;
        std::string said;
        for (const float r : {0.90f, 0.92f, 0.945f, 0.97f, 1.03f, 1.06f, 1.123f}) {
            float prev = 0;
            const Got g = stand(r, 0.12f, 0, false, 0, &prev, true);
            on &= std::fabs(g.sole) < 0.004f, straight &= g.legs > 0.96f && g.legs < 0.999f;
            said += util::fmt(" %.0f%%: %.1f cm, %.0f%%;", r * 100, g.sole * 100, g.legs * 100);
            for (float t = 0; t < 3; t += 0.03f) {
                const Got w = stand(r, 0.35f * std::fabs(std::sin(t * 4)), 0.10f * std::max(0.f, std::sin(t * 8)), false, 0, &prev, false);
                walks &= w.sole < 0.03f && w.sole > -0.012f;
            }
            float none = 0;
            stand(r, 0.3f, 0, false, 0.45f, &none, true);
            sits &= none == 0;
            prev = 0;
            const Got p = stand(r, 0.12f, 0, true, 0, &prev, true);
            once &= std::fabs(p.sole) < 0.004f && p.legs > 0.96f;
        }
        CHECK(on && straight, "standing at another size: soles on the ground, legs as straight as anyone's:%s", said.c_str());
        CHECK(walks, "walking: never into the ground, never off it, and no jump from one moment to the next");
        CHECK(sits, "sitting, in a car: the hips are left alone");
        CHECK(once, "and if the game lowers the hips itself, they don't go down twice");
        {   // a taller body's knees (Nate, 25 Dec: "do her legs look normal to you"): as straight as at her own size, however tall. Hers
            // at 3%, 10% and the slider's top (size 1.25 to Lucia's 0.942), on straighter and softer knees, feet apart or not
            bool same = true, fallback = true, told = true;
            std::string knees;
            for (const float natural : {0.980f, 0.985f, 0.990f, 0.994f})
                for (const float apart : {0.f, 0.12f})
                    for (const float r : {0.971f / 0.942f, 1.10f, 1.25f / 0.942f}) {
                        const float hz = -ground + natural * whole;
                        auto legsAt = [&](float hip, float foot) {
                            standing::Legs g{};
                            for (int k = 0; k < 2; ++k) {
                                const float dx = k ? apart : -apart, dz = hip - foot, d = std::min(std::sqrt(dx * dx + dz * dz), whole * 0.9999f);
                                const float x = (thigh * thigh - calf * calf + d * d) / (2 * d), y = std::sqrt(std::max(0.f, thigh * thigh - x * x));
                                g.hip[k][2] = hip, g.foot[k][0] = dx, g.foot[k][2] = foot;
                                g.knee[k][0] = dx * x / d, g.knee[k][1] = y, g.knee[k][2] = hip - dz * x / d;
                            }
                            return g;
                        };
                        const float floor = -(ground + standing::kAnkle) / r + standing::kAnkle;
                        const standing::Legs own = legsAt(hz, -ground), bent = legsAt(hz, floor);
                        for (const float seen : {ground, 0.f}) {  // the ground known, and not yet
                            float hips = 0;
                            standing::Move m;
                            for (int i = 0; i < 200; ++i) m = standing::move(bent, r - 1, seen, hips), hips = m.hips;
                            const float is = standing::knee(legsAt(hz + hips, floor), 0), was = standing::knee(own, 0);
                            // (legs stop at 99.5% of their length, 169 degrees: a leg straighter than that would snap)
                            (seen > 0 ? same : fallback) &= std::fabs(is - std::min(was, 168.5f)) < (seen > 0 ? 1.f : 2.5f);
                            if (seen > 0) told &= std::fabs(std::min(m.own, 175.f) - std::min(was, 175.f)) < 1.f;
                            if (seen > 0 && natural == 0.985f && apart == 0)
                                knees += util::fmt(" +%.0f%%: %.0f to her own %.0f (%.0f if nothing is done);", (r - 1) * 100, is, was, standing::knee(bent, 0));
                        }
                    }
            CHECK(same, "taller: the knees as straight as at her own size,%s", knees.c_str());
            CHECK(fallback, "and near enough before the ground under her is known");
            CHECK(told, "ViceHook.log says what her own knees would be");
        }
        float p1 = 0, p2 = 0;
        standing::Legs l{};
        for (int k = 0; k < 2; ++k) l.hip[k][2] = hipZ, l.knee[k][2] = hipZ - thigh, l.foot[k][2] = hipZ - whole;
        for (int i = 0; i < 100; ++i) p1 = standing::move(l, -0.08f, 0, p1).hips, p2 = standing::move(l, 0, ground, p2).hips;
        CHECK(p1 == 0 && p2 == 0, "their own size, or a ground not seen yet: nothing moves");
        {   // the feet (Nate, 25 Dec: "like hes standing on a ledge"): 8.3 cm over the ground the game tips them, toes down, to reach it
            const float under = -(ground + standing::kAnkle) / 0.92f + standing::kAnkle, sole = 0.15f, natural = 0.055f, flat[2] = {0, 0};
            auto lie = [&](float tip, float lift, float turn, const float* slope, float down, float* to) {  // to: the toe from the foot, after
                const float foot[3] = {0.1f, 0.05f, under + lift}, a = tip / 57.29578f, r = turn / 57.29578f;
                const float toe[3] = {foot[0] + std::cos(a) * sole * std::cos(r), foot[1] + std::cos(a) * sole * std::sin(r), foot[2] - std::sin(a) * sole};
                for (int i = 0; i < 3; ++i) to[i] = toe[i] - foot[i];
                return standing::level(foot, toe, under, natural, slope, down, to);
            };
            float to[3];
            const bool turned = lie(60, 0, 90, flat, 0.083f, to);
            CHECK(turned && std::fabs(to[2] + natural) < 0.002f && std::fabs(to[0]) < 0.001f && to[1] > 0.13f && std::fabs(std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]) - sole) < 0.001f,
                  "a foot tipped 60 degrees and brought down: it lies on the ground, pointing where it did (toe %.1f cm under the ankle)", -to[2] * 100);
            CHECK(!lie(20, 0, 90, flat, 0.083f, to) && !lie(60, 0, 90, flat, 0, to), "one that lies flat already, or that ours didn't move, isn't touched");
            const float hill[2] = {0, 0.2f};
            CHECK(lie(60, 0, 90, hill, 0.083f, to) && std::fabs(to[2] - (0.2f * (0.05f + to[1]) - natural)) < 0.002f, "uphill the toes lie on the slope");
            CHECK(!lie(35, 0.09f, 90, flat, 0.083f, to), "a foot in the air in a step keeps its pose");
            CHECK(lie(70, 0.05f, 45, flat, 0.083f, to) && to[2] < -natural - 0.03f && 0.05f + to[2] > -natural - 0.002f, "and one pushing off stays up on its toes, which are on the ground and not in it");
            float was = 0;
            bool smooth = true;
            for (float t = 10; t < 80; t += 0.25f) {
                const float z = (lie(t, 0, 90, flat, 0.083f, to), to[2]);
                if (t > 10 && std::fabs(z - was) > 0.004f) smooth = false;
                was = z;
            }
            CHECK(smooth, "nothing jumps as a foot tips");
        }
        {   // the whole sole (Nate, 25 Dec, on the first try at it: "it is def off in game", "slanted too"): a foot is a slab with a heel, a ball
            // and two sides, on a bone turned any way in it; the game tips it about the body's side to side axis
            using std::array;
            typedef array<float, 4> Q;
            typedef array<float, 3> V;
            auto mul = [](const Q& a, const Q& b) {
                return Q{a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                         a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
            };
            auto about = [](float x, float y, float z, float deg) { const float h = deg / 57.29578f / 2, c = std::sin(h); return Q{x * c, y * c, z * c, std::cos(h)}; };
            auto by = [](const Q& q, const V& v) { V o; standing::turned(q.data(), v.data(), o.data()); return o; };
            const Q bone = mul(about(0.6f, 0.8f, 0, 71), about(0, 0, 1, 33)), inBone{-bone[0], -bone[1], -bone[2], bone[3]};
            const float under = -(ground + standing::kAnkle) / 0.92f + standing::kAnkle, drop = 0.061f, flat[2] = {0, 0};
            const V corners[4] = {{-0.045f, -0.07f, -standing::kAnkle}, {0.045f, -0.07f, -standing::kAnkle}, {-0.05f, 0.15f, -standing::kAnkle}, {0.05f, 0.15f, -standing::kAnkle}}, ball{0.01f, 0.15f, -drop};
            struct Got { float sole = 0, points = 0, line = 0, toe = 0; };  // the worst corner off the ground, how far it points elsewhere, the worst by the toe's line alone
            auto stand = [&](float out, float tip, float lift, const float* slope) {
                Got g;
                const V n{-slope[0], -slope[1], 1};
                const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + 1), lean = std::atan2(std::sqrt(n[0] * n[0] + n[1] * n[1]), 1.f) * 57.29578f, sl = std::sqrt(n[0] * n[0] + n[1] * n[1]);
                const Q level = mul(about(0, 0, 1, out), bone), onHill = sl > 0 ? mul(about(-n[1] / sl, n[0] / sl, 0, lean), level) : level;
                float up[3];
                standing::soleUp(level.data(), flat, up);  // seen on somebody on level ground, pointing any way
                const Q was = mul(about(1, 0, 0, -tip), onHill);
                V foot{out < 0 ? 0.12f : -0.12f, 0.02f, 0};
                foot[2] = under + slope[0] * foot[0] + slope[1] * foot[1] + (sl > 0 ? standing::kAnkle * (len - 1) : 0) + lift;
                auto at = [&](const Q& q, const V& p) { const V o = by(mul(q, inBone), p); return V{foot[0] + o[0], foot[1] + o[1], foot[2] + o[2]}; };
                auto over = [&](const V& p) { return p[2] - (under - standing::kAnkle + slope[0] * p[0] + slope[1] * p[1]); };
                const V toe = at(was, ball);
                Q r;
                standing::lay(was.data(), foot.data(), toe.data(), up, under, drop, slope, 1, r.data());
                const Q now = mul(r, was);
                for (const V& c : corners) g.sole = std::max(g.sole, std::fabs(over(at(now, c))));
                const V a = at(now, ball), b = at(onHill, ball);
                g.points = std::fabs(std::atan2(a[0] - foot[0], a[1] - foot[1]) - std::atan2(b[0] - foot[0], b[1] - foot[1])) * 57.29578f, g.toe = over(a);
                float to[3];
                if (standing::level(foot.data(), toe.data(), under, drop, slope, 0.083f, to)) {
                    const V v{toe[0] - foot[0], toe[1] - foot[1], toe[2] - foot[2]};
                    const float l1 = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), l2 = std::sqrt(to[0] * to[0] + to[1] * to[1] + to[2] * to[2]);
                    V x{(v[1] * to[2] - v[2] * to[1]) / l1 / l2, (v[2] * to[0] - v[0] * to[2]) / l1 / l2, (v[0] * to[1] - v[1] * to[0]) / l1 / l2};
                    const float sn = std::sqrt(x[0] * x[0] + x[1] * x[1] + x[2] * x[2]);
                    if (sn > 1e-4f) for (const V& c : corners) g.line = std::max(g.line, std::fabs(over(at(mul(about(x[0] / sn, x[1] / sn, x[2] / sn, std::asin(std::min(1.f, sn)) * 57.29578f), was), c))));
                }
                return g;
            };
            float worst = 0, points = 0, line = 0;
            for (const float out : {-40.f, -25.f, -8.f, 8.f, 25.f, 40.f}) for (const float tip : {15.f, 27.f, 40.f}) {
                const Got g = stand(out, tip, 0, flat);
                worst = std::max(worst, g.sole), points = std::max(points, g.points), line = std::max(line, g.line);
            }
            CHECK(worst < 0.002f && points < 2, "feet pointing 8 to 40 degrees out, tipped 15 to 40: heel, ball and both sides on the ground (%.1f mm off at most), pointing where they did (%.1f degrees)", worst * 1000, points);
            CHECK(line > 0.02f, "(by the line to the toes alone, as in the build before, a corner was %.0f mm off)", line * 1000);
            const float hill[2] = {0.05f, 0.15f};
            worst = 0;
            for (const float out : {-30.f, 30.f}) worst = std::max(worst, stand(out, 27, 0, hill).sole);
            CHECK(worst < 0.006f, "on a slope they lie on the slope (%.1f mm)", worst * 1000);
            const Got push = stand(-10, 50, 0.055f, flat), air = stand(-10, 10, 0.10f, flat);
            CHECK(push.sole > 0.03f && push.toe > standing::kAnkle - drop - 0.003f && air.sole > 0.05f, "a foot rolling off its toes in a step stays rolled, its toes not in the ground, and one in the air isn't touched");
            // off which of the people near: the one like the others
            standing::Sole p[4];
            for (int i = 0; i < 4; ++i) for (int k = 0; k < 2; ++k) {
                const float t = (i == 2 ? 25.f : float(i)) / 57.29578f;
                p[i].up[k][0] = std::sin(t), p[i].up[k][2] = std::cos(t), p[i].toe[k][3] = 1, p[i].drop = 0.06f;
            }
            float spread = 0;
            const size_t mid = standing::middle(p, 4, &spread);
            CHECK(p[0].known() && !standing::Sole{}.known() && (mid == 1 || mid == 3) && spread > 20, "how a foot lies is taken off the person most like the others, not the one in high heels");
        }
        {   // the body built again in the same skeleton, its bones in other places (Nate's log, 25 Dec: bound at 00:18:26 before Jason had
            // a body, built at 00:18:42, and at :45 "legs 3%", hips and feet not moved, the feet tipped 49 degrees)
            standing::Bones b;
            b.root = 0;
            for (int k = 0; k < 2; ++k) for (int j = 0; j < 3; ++j) b.leg[k][j] = 1 + k * 4 + j;
            b.toe[0] = 4, b.toe[1] = 8;
            const int n = 40;
            struct Pose { short tab[12]; float z[40]; } bare{}, built{};
            auto lay = [&](Pose& p, int from, bool toes) {
                const float z[9] = {0, hipZ, hipZ - thigh, hipZ - whole, hipZ - whole - 0.1f, hipZ, hipZ - thigh, hipZ - whole, hipZ - whole - 0.1f};
                for (float& v : p.z) v = 0.01f;  // a finger, an ear
                for (int i = 0; i < 12; ++i) p.tab[i] = i > 8 || (!toes && (i == 4 || i == 8)) ? short(-1) : i ? short(from + i * 2) : short(0);
                for (int i = 0; i < 9; ++i) if (p.tab[i] >= 0) p.z[p.tab[i]] = z[i];
            };
            lay(bare, 0, false), lay(built, 15, true);
            auto stretched = [&](const Pose& p, const standing::Bones& at) {
                standing::Legs g{};
                for (int k = 0; k < 2; ++k) g.hip[k][2] = p.z[at.leg[k][0]], g.knee[k][2] = p.z[at.leg[k][1]], g.foot[k][2] = p.z[at.leg[k][2]];
                return standing::move(g, 0, 0, 0).legs;
            };
            standing::Bones first, then;
            CHECK(standing::places(b, bare.tab, 12, n, &first) && first.toe[0] < 0 && stretched(bare, first) > 0.95f, "before the body is there: the legs are found, the toes have no place yet");
            CHECK(standing::places(b, built.tab, 12, n, &then) && then.toe[0] >= 0 && then.toe[1] >= 0 && stretched(built, then) > 0.95f && stretched(built, first) < 0.5f,
                  "built, with every bone in another place: legs and toes are found where they are now (%.0f%%; by the old places %.0f%%)", stretched(built, then) * 100, stretched(built, first) * 100);
            built.tab[3] = short(n);
            CHECK(!standing::places(b, built.tab, 12, n, &then) && !standing::places(b, built.tab, 3, n, &then), "a table that isn't whole: nothing is touched in that pass");
        }
        {   // a swap whose height an older version stopped at 97%, back with every load (Nate's log, 25 Dec 23:55:42)
            CHECK(bodyshape::testOldSize(97.f, 0.945f) == 92.f && bodyshape::testOldSize(100.f, 1.05f) == 102.2f, "97%% or 100%% kept from before heights were matched: the height of the body they have on");
            CHECK(bodyshape::testOldSize(97.f, 0.f) == 97.f && bodyshape::testOldSize(94.f, 0.945f) == 94.f, "with no swap on, or a height picked by hand: as it was");
        }
        // 1.3.9: with somebody's look on, the game itself has the lead at their size and their height (Nate's log, 25 Dec 23:33:56)
        using standing::gameSize;
        CHECK(gameSize(1.027f, 0, 0, 1.87f, false) == 1.027f && gameSize(1.027f, 1.027f, 0, 1.87f, false) == 1.027f, "Jason as himself: his own size");
        CHECK(gameSize(1.027f, 0.945f, 0.996f, 1.72f, false) == 0.945f && gameSize(1.027f, 0.945f, 0, 0, false) == 0.945f && gameSize(1.027f, 1.f, 0.945f, 1.72f, false) == 0.945f, "in the look of a man of 0.945: that man's");
        CHECK(gameSize(1.027f, 0.945f, 0, 1.87f, false) == 1.027f && gameSize(0, 0, 0, 1.8f, false) == 0 && gameSize(0.942f, 0, 0, 0, false) == 0.942f, "another mod's size over his own isn't the game's; and with one of them unknown, the other");
        // Lucia's 0.971, ours, still on her after a switch to Jason and back (Nate, 25 Dec 00:50:34): it isn't what the game made
        const float left = standing::theirs(0.971f, 0.971f) ? 0.971f : 0;
        CHECK(left == 0 && gameSize(0.942f, left, 0.971f, 1.62f, true) == 0.942f && gameSize(0.942f, left, 0.971f, 0, true) == 0.942f, "back to Lucia, made 3%% taller: the game's size for her is still her own");
        CHECK(gameSize(0.942f, 0.971f, 0, 1.62f, true) == 0.942f, "and her height alone tells it too");
        CHECK(standing::theirs(0.942f, 0.971f) && !standing::theirs(0, 0) && standing::theirs(1.058f, 0) && gameSize(0.942f, 1.058f, 0.971f, 1.82f, true) == 1.058f, "a size the game does write, such as a taller look's, counts");
        // as in the log: his knees at the man's own size, at 97% of Jason with the hips lowered (both of them ours), and with neither
        auto kneeAt = [&](float size, float made, float moved) {  // the game keeps the place at the height for `made`
            standing::Legs a{};
            const float floor = -(ground + standing::kAnkle) * made / size, hz = hipZ + moved;
            for (int k = 0; k < 2; ++k) {
                const float d = std::min(hz - (floor + standing::kAnkle), whole * 0.9995f), x = (thigh * thigh - calf * calf + d * d) / (2 * d);
                a.hip[k][2] = hz, a.foot[k][2] = hz - d, a.knee[k][2] = hz - x, a.knee[k][0] = std::sqrt(std::max(0.f, thigh * thigh - x * x));
            }
            return standing::knee(a, 0);
        };
        const float right = kneeAt(0.945f, 0.945f, 0), wrong = kneeAt(0.996f, 0.945f, -0.03f);
        CHECK(right > 158 && wrong < right - 20, "the knee of the man in his log: %.0f degrees standing as himself, %.0f as it was", right, wrong);
    }
    // 1.3.9: another writer over the same body control
    {
        const float none = std::nanf("");
        int n = 0;
        std::string said;
        float v = bodyshape::testHold(0.4f, 20, [&](double) { return none; }, &n, &said);
        CHECK(v == 0.4f && n == 1 && said.empty(), "a body control nothing else sets is written once and stays");
        n = 0, said.clear();
        v = bodyshape::testHold(0.4f, 20, [&](double t) { return t < 1.8 ? 0.1f : none; }, &n, &said);
        CHECK(v == 0.4f && said == "other;back;" , "another mod that stops just after we gave up: the slider holds again (%s)", said.c_str());
        n = 0, said.clear();
        v = bodyshape::testHold(0.4f, 60, [&](double t) { return t < 25 ? 0.1f : none; }, &n, &said);
        CHECK(v == 0.4f && said == "other;back;", "one that stops 25 s later too (%s)", said.c_str());
        n = 0, said.clear();
        v = bodyshape::testHold(0.4f, 600, [&](double) { return 0.1f; }, &n, &said);
        CHECK(v == 0.1f && n == 45 + 8 && said == "other;left;", "one that never stops: 8 single tries, then left alone (%d writes, %s)", n, said.c_str());
        n = 0, said.clear();
        v = bodyshape::testHold(0.4f, 600, [&](double t) { return 0.2f + 0.1f * float(std::sin(t * 3)); }, &n, &said);
        CHECK(n == 45 && said == "moving;", "one the game's animation moves is never tried again (%d writes, %s)", n, said.c_str());
    }

    printf("== a runner's own copy of the game (1.4.1)\n");
    CHECK(vspawn::knownImage(1794606036u, 0x0B06D000u), "1.0.2.1 as the menu knows it");
    CHECK(!vspawn::knownImage(1794606036u, 0x0B06E000u), "the same number, another size, and nothing of it can be looked at: its addresses aren't used");
    CHECK(!vspawn::knownImage(1794606037u, 0x0B06D000u), "another number: not either");
    {
        Ped p;
        std::string why;
        CHECK(!vspawn::ped(1, Vector3{}, 0.f, &p, &why) && !why.empty(), "an image that can't be read: ViceHook's own call instead (%s)", why.c_str());
    }
    printf("== a runner's larger copy of the game with everything in its place (1.4.3, larp 0.9)\n");
    {
        static std::vector<uint8_t> mem;           // the copy: the game's part, then the runner's own
        static std::set<uint64_t> cannotRun;
        constexpr uint32_t kMore = 0x00200000u, kWhole = gameimage::kSize + kMore;
        mem.assign(kWhole, 0);
        gameimage::View v;
        v.base = 0x7FF600000000ull, v.size = kWhole;
        v.read = [](uint64_t at, void* out, size_t n) {
            if (at < 0x7FF600000000ull || at - 0x7FF600000000ull + n > mem.size()) return false;
            memcpy(out, mem.data() + (at - 0x7FF600000000ull), n);
            return true;
        };
        v.runs = [](uint64_t at) { return at >= 0x10000 && !cannotRun.count(at); };
        const gameimage::TestPlace* places = nullptr;
        const size_t count = gameimage::testPlaces(&places);
        auto stock = [&] { for (size_t i = 0; i < count; ++i) memcpy(&mem[places[i].rva], places[i].b, places[i].n); };
        auto put32 = [&](uint32_t at, int64_t x) { const int32_t d = int32_t(x); memcpy(&mem[at], &d, 4); };
        // the runner's jump over a routine: E9 to a stub in its own part, FF 25 and ten INT3s, a slot with the address
        uint32_t nextStub = gameimage::kSize + 0x1000, nextSlot = gameimage::kSize + 0x100000;
        auto jump = [&](uint32_t rva, uint64_t to) {
            const uint32_t stub = nextStub, slot = nextSlot;
            nextStub += 16, nextSlot += 8;
            mem[rva] = 0xE9, put32(rva + 1, int64_t(stub) - (rva + 5));
            memset(&mem[stub], 0xCC, 16), mem[stub] = 0xFF, mem[stub + 1] = 0x25, put32(stub + 2, int64_t(slot) - (stub + 6));
            memcpy(&mem[slot], &to, 8);
            return stub;
        };
        std::string why;
        stock();
        CHECK(count >= 35 && gameimage::known(v, 1794606036u, kWhole, &why), "larger, everything in its place: the menu's addresses hold (%zu places; %s)", count, why.c_str());
        CHECK(!gameimage::known(v, 1794606037u, kWhole, &why) && !gameimage::known(v, 1794606036u, gameimage::kSize - 0x1000, &why), "another number or a smaller one: no");
        int starts = 0;
        for (size_t i = 0; i < count; ++i)
            if (places[i].start) ++starts, jump(places[i].rva, 0x7FF700001000ull + i * 16);
        CHECK(starts > 20 && gameimage::known(v, 1794606036u, kWhole, &why), "and with the runner's jump over every routine's start (%s)", why.c_str());
        CHECK(gameimage::same(v, places[0].rva, places[0].b, places[0].n) && gameimage::relay(v, places[0].rva) == 0x7FF700001000ull, "a routine behind that jump is still that routine, and where it leads is known");
        int slipped = 0;
        for (size_t i = 0; i < count; ++i) {  // every place counts: one changed byte anywhere is enough for a no
            uint8_t& b = mem[places[i].rva + places[i].n - 1];
            b ^= 1, slipped += gameimage::known(v, 1794606036u, kWhole, &why), b ^= 1;
        }
        CHECK(slipped == 0, "one byte that's different in any of the places: refused, as before (%s)", why.c_str());
        {   // jumps that aren't the runner's: never called through
            const uint32_t r = places[0].rva;
            auto kept = std::vector<uint8_t>(&mem[r], &mem[r] + 16);
            auto ok = [&] { return gameimage::same(v, r, places[0].b, places[0].n); };
            uint32_t stub = jump(r, 0x7FF700002000ull);
            mem[stub + 9] = 0x90;
            CHECK(!ok(), "a stub without its INT3s isn't one");
            mem[stub + 9] = 0xCC;
            CHECK(ok(), "with them it is");
            cannotRun.insert(0x7FF700002000ull);
            CHECK(!ok(), "one that leads to something that can't be run isn't");
            cannotRun.clear();
            jump(r, 0);
            CHECK(!ok(), "one that leads nowhere isn't");
            put32(r + 1, 0x7FFFFFF0);
            CHECK(!ok(), "a jump out of the copy isn't");
            memcpy(&mem[r], kept.data(), 16);
        }
        gameimage::View small = v;
        small.size = 0x1000;
        CHECK(!gameimage::known(small, 1794606036u, kWhole, &why), "places outside the copy: no (%s)", why.c_str());
        CHECK(!gameimage::known(gameimage::View{}, 1794606036u, kWhole, &why) && gameimage::known(gameimage::View{}, 1794606036u, gameimage::kSize, &why), "one that can't be read: no; the plain one needs no look");
        mem.clear(), mem.shrink_to_fit();
    }
    CHECK(gameimage::text(1794606036u, gameimage::kSize).find("as the menu knows it") != std::string::npos && gameimage::text(1794606036u, gameimage::kSize + 0x1000).find("NOT the 1.0.2.1") != std::string::npos,
          "the log says which: %s", gameimage::text(1794606036u, gameimage::kSize + 0x1000).c_str());
    printf("== a body slider back at 0 gives their own back (1.4.1)\n");
    {   // Jamie Cross, 25 Dec: "Setting the sliders to 0 doesn't bring back Jason's own size"
        const std::string key = "belly_fat";
        const uint32_t id = bodyshape::testControls({key})[0];
        auto is = [](const bodyshape::BodyStand& b, uint32_t i, float v) { return std::fabs(b.values.at(i) - v) < 1e-3f; };
        bodyshape::testBody([&](bodyshape::BodyStand& b) {
            b.values = {{id, 0.2f}};
            b.slider(key, 50), b.frames(5);
            CHECK(is(b, id, 0.7f), "a slider counts from their own (%.2f)", b.values[id]);
            b.slider(key, 0), b.frames(5);
            CHECK(is(b, id, 0.2f), "at 0: their own again (%.2f)", b.values[id]);
            b.slider(key, 50), b.frames(5), b.newPed(), b.frames(5);
            b.slider(key, 0), b.frames(5);
            CHECK(is(b, id, 0.2f), "after the game built them again with our value still on (%.2f)", b.values[id]);
            b.slider(key, 50), b.frames(5), b.away = {id}, b.slider(key, 0), b.frames(60), b.away.clear(), b.frames(60);
            CHECK(is(b, id, 0.2f), "set to 0 while that part wasn't on the body: their own once it's back (%.2f)", b.values[id]);
            b.slider(key, 50), b.frames(5), b.slider(key, 0), b.newPed(), b.values[id] = 0.3f, b.frames(60);
            CHECK(is(b, id, 0.3f), "a new build with a value of the game's own: left as it is (%.2f)", b.values[id]);
            b.slider(key, 50), b.frames(5);
            CHECK(is(b, id, 0.8f), "and the next move counts from that (%.2f)", b.values[id]);
            b.slider(key, 0), b.frames(5);
            CHECK(is(b, id, 0.3f), "and goes back to it (%.2f)", b.values[id]);
        });
        bodyshape::testBody([&](bodyshape::BodyStand& b) {
            b.values = {{id, -0.8f}};
            b.slider(key, 20), b.frames(5);
            const float set = b.values[id];
            b.slider(key, 0), b.frames(5);
            CHECK(std::fabs(set + 0.6f) < 1e-3f && is(b, id, -0.8f), "their own further out than the sliders go: kept as it is (%.2f, %.2f)", set, b.values[id]);
        });
        bodyshape::testBody([&](bodyshape::BodyStand& b) {  // first moved in somebody else's look, whose value is 0.6
            b.values = {{id, 0.6f}}, b.inLook = true;
            b.slider(key, 20), b.frames(5);
            CHECK(is(b, id, 0.8f), "in somebody's look a slider counts from theirs (%.2f)", b.values[id]);
            b.slider(key, 0), b.frames(5);
            CHECK(is(b, id, 0.6f), "and gives theirs back (%.2f)", b.values[id]);
            b.slider(key, 20), b.frames(5);
            b.restart(), b.values[id] = 0.6f, b.frames(5);
            CHECK(is(b, id, 0.8f), "the same after a restart (%.2f)", b.values[id]);
            b.inLook = false, b.newPed(), b.values[id] = 0.1f, b.frames(5);
            b.slider(key, 0), b.frames(5);
            CHECK(is(b, id, 0.1f), "the look off, then 0: Jason's own, not that person's (%.2f)", b.values[id]);
            b.slider(key, 50), b.frames(5);
            CHECK(is(b, id, 0.6f), "and from then on it counts from Jason's own (%.2f)", b.values[id]);
        });
    }

    printf("== body edits in a save with a swapped body (1.3.9)\n");
    {
        // Nate: "body edits not saving on some peds", "breasts and butt are changing and i didn't change them". A person's
        // body on Lucia (matched: their shape on the sliders), as a 1.3.8 save has it: "body" is Lucia's from before the swap.
        const std::string bodies = g_root + "mods/SolaceVI/library/bodies/";
        const uint32_t kBodyCat = 0x3817131Du;
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        g_fakeHeld.clear(), g_fakeWorn.clear(), g_fakeCat.clear();
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        metaped::simLook = {kBodyCat}, metaped::simDefs = {0};
        bodyshape::simSet(true, 1);
        const std::string wasText = bodyshape::bodyText();
        const std::string part = "{\"model\":\"0x1122334455667788\",\"id\":\"\",\"name\":\"Someone\",\"pieces\":\"\",\"matched\":true,\"shape\":\"%s\"}";
        // their shape: the first control of "breast_size" and "thigh..." at +0.3, read back from the sliders it gives
        bodyshape::PedBody them;
        for (uint32_t id : bodyshape::testControls({"breast_size", "hip_width"})) them.controls[id] = 0.3f;
        bodyshape::setBodyText("size=100;belly_fat=20");
        const std::string lucia = bodyshape::bodyText();
        bodyshape::matchBody(them);
        const std::string theirs = bodyshape::bodyText();
        bodyshape::setBodyText("size=100");
        std::string shape = "size=0";
        for (const auto& c : them.controls) { char b[40]; snprintf(b, sizeof b, ";%08X=%g", c.first, double(c.second)); shape += b; }
        FILE* o = fopen((bodies + "old-save.json").c_str(), "wb");
        fprintf(o, "{\"type\":\"body\",\"format\":1,\"name\":\"Old Save\",\"who\":\"lucia\",\"shape\":{\"who\":\"lucia\",\"body\":{\"belly_fat\":20},\"size\":100,\"stand\":true,"
                   "\"face_of\":\"\",\"body_of\":\"0x1122334455667788\",\"body_part\":");
        fprintf(o, part.c_str(), shape.c_str());
        fputs("},\"created\":1766000000}\n", o);
        fclose(o);
        auto toBodies = [] {
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            goToList("Bodies");
            key(VK_RETURN);
            frames(3);
        };
        auto putOn = [&](const std::string& name) {
            toBodies();
            const bool there = goTo(name);
            key(VK_RETURN);
            jobs::runPosted();
            frames(2);
            return there;
        };
        const bool there = putOn("Old Save");
        CHECK(there && theirs != lucia && bodyshape::bodyText() == theirs && faces::bodySwappedNow(),
              "an older save of a swapped body has that person's shape, not Lucia's sliders over it (%s; theirs %s)", bodyshape::bodyText().c_str(), theirs.c_str());
        // edits on it, saved
        bodyshape::setBodyText(theirs + ";belly_fat=35;thigh_muscle=12");
        const std::string edited = bodyshape::bodyText();
        toBodies();
        goTo("Save My Body"), key(VK_RETURN);
        frames(2);
        std::string file, name;
        for (const char* n : {"someone-body-1.json", "lucia-body-1.json"})
            if (fileExists(bodies + n)) file = fileText(bodies + n), name = n[0] == 's' ? "Someone Body 1" : "Lucia Body 1";
        CHECK(!file.empty() && file.find("own_body") != std::string::npos && file.find("belly_fat\"") != std::string::npos && edited != theirs,
              "a save holds the edits made on a swapped body, and your own sliders apart from them (%s)", name.c_str());
        bodyshape::setBodyText("size=100;belly_fat=-40");
        putOn(name);
        CHECK(bodyshape::bodyText() == edited, "put on again, the edits are there (%s; saved %s)", bodyshape::bodyText().c_str(), edited.c_str());
        {   // Nate, 25 Dec: "my legs are bent too": a character saved when a match stopped at 97% (or 100%), put on again
            bodyshape::testOwnSize(1, 1.08f);  // the stand-in's people are 1.0: 92.6% of her
            int made = 0;
            auto with = [&](const char* size, bool worn) {
                const std::string title = "Sized " + std::to_string(++made), was = bodies + "sized-" + std::to_string(made) + ".json";
                std::string t = std::regex_replace(file, std::regex("\"size\": ?[0-9.]+"), std::string("\"size\":") + size);
                if (!worn) t = std::regex_replace(t, std::regex(", ?\"size_worn\": ?true|\"size_worn\": ?true, ?"), "");
                t = std::regex_replace(std::regex_replace(t, std::regex("size=0;"), "size=1;"), std::regex(name), title);
                if ((t.find("size_worn") != std::string::npos) != worn) return -1.f;
                FILE* o = fopen(was.c_str(), "wb");
                fputs(t.c_str(), o), fclose(o);
                bodyshape::setBodyText("size=100");
                const bool there = putOn(title);
                remove(was.c_str());
                return there ? strtof(bodyshape::bodyText().c_str() + 5, nullptr) : -2.f;
            };
            const float old97 = with("97", false), old100 = with("100", false), byHand = with("95", false), now97 = with("97", true);
            CHECK(std::fabs(old97 - 92.6f) < 0.05f && std::fabs(old100 - 92.6f) < 0.05f, "a save from when a swap stopped at 97%% of your size: the size of the person whose body it is (%.1f%%, %.1f%%)", old97, old100);
            CHECK(byHand == 95.f && now97 == 97.f, "another size in it, or a save from now on: just that (%.1f%%, %.1f%%)", byHand, now97);
            bodyshape::testOwnSize(1, 0);
            bodyshape::setBodyText("size=100;belly_fat=-40"), putOn(name);
        }
        // the same body put on again by itself (the game built them again) keeps edits made since
        bodyshape::setBodyText(edited + ";belly_fat=50");
        const std::string more = bodyshape::bodyText();
        faces::keepAfterOutfit();
        jobs::runPosted();
        for (int i = 0; i < 300; ++i) frame(), faces::tick(g_simTime), jobs::runPosted();
        CHECK(bodyshape::bodyText() == more, "edits stay when the swap is put back on by itself (%s)", bodyshape::bodyText().c_str());
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        goTo("SP Characters"), key(VK_RETURN), frames(3), goTo("Default Lucia"), key(VK_RETURN);
        jobs::runPosted();
        frames(2);
        CHECK(!faces::bodySwappedNow(), "Default Lucia: her own body");
        for (const char* n : {"old-save.json", "someone-body-1.json", "lucia-body-1.json"}) remove((bodies + n).c_str());
        faces::forgetSwaps(0);
        bodyshape::setBodyText(wasText);
        bodyshape::simSet(false, 1);
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        frames(200);
    }

    printf("== pants on saved peds (1.3.9)\n");
    {
        // Nate: "no pants on some (most) saved peds". Lucia in a top and shorts; a saved ped's shirt and pants go on her.
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        const uint32_t kBodyCat = 0x3817131Du, kTee = 0xB7174333u, kShirt = 0x1B3E549Cu, kPants = 0x1D4C528Au, kShorts = 0x917311A8u;
        const uint32_t tee = 0xB0000001u, shorts = 0xB0000002u, shirt = 0xB0000003u, pants = 0xB0000004u, belt = 0xB0000005u;
        g_fakeCat = {{tee, kTee}, {shorts, kShorts}, {shirt, kShirt}, {pants, kPants}, {belt, 0x2BBA24D3u}};
        auto piece = [](uint32_t item, uint32_t cat) {
            metaped::Worn x;
            x.item = item, x.cat = cat;
            x.key.lo = item | (0x12345678ull << 32), x.key.hi = 0xFF0F0411u, x.key.gender = 1, x.keyAt = 0;
            return x;
        };
        Ped lucia{};
        lucia.a = 0x1234;
        auto dressed = [&](std::set<uint32_t> never, std::set<uint32_t> noKey, const char* what) {
            metaped::simLook = {kBodyCat, 0x44925BFDu, kTee, kShorts};
            metaped::simDefs = {0, 0, tee, shorts};
            g_fakeNever = never, metaped::simNoKey = noKey;
            wardrobe::copyOnto(lucia, {piece(shirt, kShirt), piece(belt, 0x2BBA24D3u), piece(pants, kPants)}, what);
            std::vector<metaped::Worn> on;
            metaped::worn(lucia, &on, nullptr);
            std::set<uint32_t> s;
            for (const metaped::Worn& x : on) s.insert(x.item);
            return s;
        };
        std::set<uint32_t> s = dressed({}, {}, "a saved ped");
        CHECK(s.count(shirt) && s.count(pants) && !s.count(shorts), "their shirt and pants go on in place of hers");
        s = dressed({}, {pants}, "a saved ped");
        CHECK(s.count(shirt) && s.count(pants) && !s.count(shorts), "pants the game's key builder has no key for go on by the key they were saved with");
        s = dressed({pants}, {}, "a saved ped");
        CHECK(s.count(shirt) && !s.count(pants) && s.count(shorts), "pants the game refuses on her body: her shorts stay (%d), not bare legs", int(s.count(shorts)));
        s = dressed({pants, shirt, belt}, {}, "a saved ped");
        CHECK(s.count(tee) && s.count(shorts), "all of it refused: she keeps what she wore");
        CHECK(metaped::coverage(kPants) == 2 && metaped::coverage(0xDAB87ACEu) == 2 && metaped::coverage(0x98647411u) == 3 && metaped::coverage(0x768BC00Au) == 0,
              "pants, skirts and a dress cover the legs, underwear doesn't");
        g_fakeNever.clear(), metaped::simNoKey.clear(), g_fakeCat.clear();
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
    }

    printf("== hairstyles with a headband (1.3.9)\n");
    {
        // Nate: "straight lob & wide headband hairstyles (black, cedar, taupe) don't have the actual headbands with them"
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        const uint32_t kBodyCat = 0x3817131Du, kHair = 0x864B03AEu, kPin = 0x5438003Cu, kHairColour = 0x83BC550Au;
        const uint32_t lob = 0xA67523E5u, lobHair = 0xC0000001u, band = 0xC0000002u, colour = 0xC0000003u, old = 0xC0000004u;
        g_fakeCat = {{lob, kHair}, {lobHair, kHair}, {band, kPin}, {colour, kHairColour}, {old, kHair}};
        Ped lucia{};
        lucia.a = 0x1234;
        auto wears = [&](uint32_t it) { return std::find(metaped::simDefs.begin(), metaped::simDefs.end(), uint64_t(it)) != metaped::simDefs.end(); };
        for (const bool named : {false, true}) {  // the style with no key of its own, and one the game has a key for
            metaped::simLook = {kBodyCat, kHair}, metaped::simDefs = {0, old};
            kits::simKits[lob] = {{band, 0x44E21C90u}, {lobHair, 0x44E21C90u}, {lob, 0x44E21C90u}};  // the headband listed first
            if (!named) metaped::simNoKey = {lob};
            else metaped::simNoKey.clear(), kits::simKits[lob] = {{band, 0x44E21C90u}, {lob, 0x44E21C90u}};
            const bool ok = wardrobe::testWear(lucia, lob);
            CHECK(ok && wears(named ? lob : lobHair) && wears(band) && !wears(old), "%s: the hair and its headband are both on", named ? "a style with its own key" : "a style made only of parts");
        }
        // a save's hair: the headband listed before the hair, the colour first
        metaped::simNoKey.clear();
        metaped::simLook = {kBodyCat, kHair}, metaped::simDefs = {0, old};
        std::vector<metaped::Worn> saved;
        for (uint32_t it : {colour, band, lobHair}) {
            metaped::Worn x;
            x.item = it, x.cat = g_fakeCat[it], x.key.lo = it | (0x44E21C90ull << 32), x.key.hi = 0xFF0F0411u, x.key.gender = 1, x.keyAt = 0;
            saved.push_back(x);
        }
        wardrobe::copyOnto(lucia, saved, "a saved ped");
        CHECK(wears(band) && wears(lobHair) && wears(colour), "a saved ped's headband and hair colour stay on over its hair");
        kits::simKits.clear(), g_fakeCat.clear();
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
    }

    printf("== hair colour shows at once, and torsos in hoodies (1.3.9)\n");
    {
        // Nate: "hair will only change color/refresh when you remove all clothing option", "some torsos do not show in hoodies"
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        const uint32_t kBodyCat = 0x3817131Du, kHead = 0x378AD10Cu, kHair = 0x864B03AEu, kHairColour = 0x83BC550Au, kHoodie = 0x70D4BE6Au, kTank = 0x3F50F104u;
        const uint32_t colour = 0xEC21F1BDu, oldColour = 0x027FD085u, hair = 0xC0000001u, hoodie = 0xC0000005u, tank = 0xC0000006u;
        g_fakeCat = {{colour, kHairColour}, {oldColour, kHairColour}, {hair, kHair}, {hoodie, kHoodie}, {tank, kTank}};
        Ped lucia{};
        lucia.a = 0x1234;
        auto wears = [&](uint32_t it) { return std::find(metaped::simDefs.begin(), metaped::simDefs.end(), uint64_t(it)) != metaped::simDefs.end(); };
        auto start = [&] {
            metaped::simLook = {kHead, kBodyCat, kHair, kHairColour}, metaped::simDefs = {0, 0, hair, oldColour};
            metaped::simRebuilds = 0;
        };
        const std::string lookIni = g_root + "mods/SolaceVI/wear_look.ini";
        for (const bool look : {true, false}) {
            FILE* o = fopen(lookIni.c_str(), "wb");
            if (look) fputs("lucia_model=1122334455667788\nlucia_look=12\nlucia_on=1\n", o);
            fclose(o);
            wearlook::testReset();
            start();
            wardrobe::testPicked(lucia, colour, false);
            CHECK(metaped::simRebuilds == 1 && wears(colour) && !wears(oldColour) && wears(hair), "a hair colour picked %s: built again so it shows (%d build)",
                  look ? "over someone's look" : "without a look", metaped::simRebuilds);
        }
        // over the look, a build that leaves the hair colour and the tank top out (and fills in its own colour) still counts
        FILE* o = fopen(lookIni.c_str(), "wb");
        fputs("lucia_model=1122334455667788\nlucia_look=12\nlucia_on=1\n", o);
        fclose(o);
        wearlook::testReset();
        start();
        wardrobe::testPicked(lucia, tank, true);
        const uint32_t filled = 0xC0000007u;
        metaped::simRebuild = [&](const Ped&) {
            metaped::simLook = {kHead, kBodyCat, kHair, kHoodie, kHairColour}, metaped::simDefs = {0, 0, hair, hoodie, filled};
            return true;
        };
        const size_t logAt = g_log.size();
        wardrobe::testPicked(lucia, hoodie, true);
        const bool threw = std::any_of(g_log.begin() + long(logAt), g_log.end(), [](const std::string& s) { return s.find("wouldn't build with that change") != std::string::npos; });
        CHECK(!threw && wears(hoodie) && wears(tank) && wears(oldColour) && !wears(filled),
              "a hoodie over a tank top: the build's body is kept, and the hair colour and top it left out go back on");
        // a build that loses a part of the body is still thrown away
        metaped::simRebuild = [&](const Ped&) { metaped::simLook = {kBodyCat, kHair, kHoodie}, metaped::simDefs = {0, hair, hoodie}; return true; };
        start();
        const size_t logAt2 = g_log.size();
        wardrobe::testPicked(lucia, hoodie, true);
        CHECK(std::any_of(g_log.begin() + long(logAt2), g_log.end(), [](const std::string& s) { return s.find("wouldn't build with that change") != std::string::npos; }),
              "a build without a head isn't kept");
        {   // Nate's log, 24 Dec 03:41 UTC (22:41:32 to 22:41:45 in it): over a cloned person's look, with their hat and shoes off
            // and his own top on, he picked hair; the build didn't hold, the look went on again and their hat and shoes with it
            const uint32_t kHat = util::joaat("hats"), kShoes = util::joaat("shoes");
            const uint32_t theirHair = 0xC0000011u, theirHat = 0xC0000012u, theirShoes = 0xC0000013u, theirTop = 0xC0000014u;
            wearlook::testReset();
            looks::simOn = true, looks::simLooks[0x1122334455667788ull] = 16;
            int dressed = 0;
            looks::simDress = [&](const Ped&, int) {  // the whole look, as the person came
                ++dressed;
                metaped::simLook = {kHead, kBodyCat, kHair, kHairColour, kHat, kShoes, kHoodie};
                metaped::simDefs = {0, 0, theirHair, oldColour, theirHat, theirShoes, theirTop};
            };
            g_fakeCat[theirHat] = kHat;
            metaped::simLook = {kHead, kBodyCat, kHair, kHairColour}, metaped::simDefs = {0, 0, theirHair, oldColour};
            metaped::simRebuild = nullptr;
            wardrobe::testPicked(lucia, tank, true);
            metaped::simRebuild = [&](const Ped&) { metaped::simLook = {kBodyCat, kHairColour}, metaped::simDefs = {0, oldColour}; return true; };
            wardrobe::testPicked(lucia, hair, false);
            if (!dressed) wearlook::bake(lucia);
            CHECK(dressed > 0 && wears(hair) && wears(tank), "hair picked over a cloned person: a build that fails keeps the hair and your top on");
            CHECK(!wears(theirHat) && !wears(theirShoes) && !wears(theirTop), "and nothing they were cloned in comes back (hat, shoes, top)");
            metaped::simRebuild = nullptr;
            const int was = dressed;
            wardrobe::testPicked(lucia, theirHat, true);
            metaped::simRebuild = [&](const Ped&) { metaped::simLook = {kBodyCat}, metaped::simDefs = {0}; return true; };
            wearlook::bake(lucia);
            CHECK(dressed > was && wears(theirHat) && !wears(theirShoes), "their hat picked again on purpose stays on");
            looks::simOn = false, looks::simLooks.clear(), looks::simDress = nullptr;
        }
        CHECK(wardrobe::putOnLately(hoodie, 60.0) && !wardrobe::putOnLately(0x12121212u, 60.0), "a pick is known for a while, so the game's wardrobe catching up late doesn't undo a newer one");
        metaped::simRebuild = nullptr;
        remove(lookIni.c_str());
        wearlook::testReset();
        g_fakeCat.clear();
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
    }

    printf("== outfits keep their hairstyle and colour (1.3.9)\n");
    {
        // Nate: "the hair color is not saving to outfits tho it is changing in real time", "hair color and style should be tied
        // to outfit saves. i noticed it isnt changing when switching to other saved outfits"
        const uint32_t kHairColour = 0x83BC550Au, kHair = 0x864B03AEu, kBodyCat = 0x3817131Du, kShirt = 0x1B3E549Cu, kTee = 0xB7174333u;
        const uint32_t copper = 0xEC21F1BDu, bleach = 0xF9EB6D74u, hair = 0xC0000001u, shirt = 0xB0000003u, tee = 0xB0000001u;
        const uint32_t hair2 = 0xC0000002u, band = 0xC0000003u, hair0 = 0xC0000004u, kPin = 0x5438003Cu, skirt = 0xB0000009u;
        const uint32_t setA = 0xEA420001u, setB = 0xF345C68Cu, setF = 0xCB3BD4AFu;
        const std::string copperPiece = "EC21F1BD:83BC550A:44E21C90EC21F1BD:FF0F0411:1", shirtPiece = "=B0000003:1B3E549C:12345678B0000003:FF0F0411:1";
        const std::string full = shirtPiece + ",=C0000001:864B03AE:44E21C90C0000001:FF0F0411:1,=" + copperPiece + ",hairset:EA420001:00000000";
        // the list
        const std::string with = wardrobe::clothesOnly(full, true), without = wardrobe::clothesOnly(full, false);
        CHECK(with == "only:clothes," + shirtPiece + ",hair:C0000001:864B03AE:44E21C90C0000001:FF0F0411:1,hair:" + copperPiece + ",hairset:EA420001:00000000", "clothes only, with its hairstyle and colour (%s)", with.c_str());
        CHECK(without == "only:clothes," + shirtPiece && !wardrobe::outfitHasHair(without), "Save Hair off: as before (%s)", without.c_str());
        CHECK(wardrobe::clothesOnly(with, true) == with && wardrobe::testCatalogColour(copper), "twice is the same");
        std::vector<metaped::Worn> cs = wardrobe::savedHair(with), cf = wardrobe::savedHair(full);
        CHECK(cs.size() == 2 && cs[0].item == hair && cs[0].cat == kHair && cs[1].item == copper && cs[1].cat == kHairColour && cs[1].keyAt >= 0 &&
                  cs[1].key.lo == 0x44E21C90EC21F1BDull && cf.size() == 2 && cf[1].item == copper, "the style and colour come back out with their keys");
        CHECK(wardrobe::savedHair("only:clothes," + shirtPiece).empty() && wardrobe::savedHair(shirtPiece + ",=" + copperPiece).empty(), "an outfit from before 1.3.9 leaves the hair as it is");
        uint32_t a = 0, b = 0;
        CHECK(wardrobe::savedSets(with, &a, &b) && a == setA && b == 0, "the sliders' colour comes back out");
        // on your own character: the beard, makeup and so on she has now stay, the outfit's hair takes the place of hers
        metaped::Worn onHair, onBleach, onBand;
        onHair.item = hair2, onHair.cat = kHair, onBleach.item = bleach, onBleach.cat = kHairColour, onBand.item = band, onBand.cat = kPin;
        const std::vector<metaped::Worn> onNow = {onHair, onBleach, onBand};
        const std::string now = ",F9EB6D74,=C0000002:864B03AE,=C0000003:5438003C,=F9EB6D74:83BC550A,=11112222:9F7CE58F";
        std::string person = wardrobe::personWithHair(now, onNow, with);
        CHECK(person == ",=11112222:9F7CE58F,=C0000001:864B03AE:44E21C90C0000001:FF0F0411:1,=" + copperPiece, "her hair, headband and colour make way for the outfit's (%s)", person.c_str());
        person = wardrobe::personWithHair(now, onNow, "only:clothes,hair:EC21F1BD,hair:" + copperPiece + ",hairset:00000000:00000000");
        CHECK(person == ",=C0000002:864B03AE,=C0000003:5438003C,=11112222:9F7CE58F,EC21F1BD,=" + copperPiece, "one with only a colour leaves the style (%s)", person.c_str());
        CHECK(wardrobe::personWithHair(now, onNow, without) == now, "one from before leaves it all");
        // over a swapped body, through SP Outfits
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        g_fakeHeld.clear(), g_fakeWorn.clear();
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        g_fakeCat = {{copper, kHairColour}, {bleach, kHairColour}, {hair, kHair}, {hair2, kHair}, {hair0, kHair}, {band, kPin}, {shirt, kShirt}, {tee, kTee}, {skirt, kShirt}};
        haircolour::testSets({setA, setB, setF});
        auto wears = [&](uint32_t it) { return std::any_of(metaped::simDefs.begin(), metaped::simDefs.end(), [it](uint64_t d) { return uint32_t(d) == it; }); };
        const std::string outfits = g_root + "mods/SolaceVI/library/outfits/", bodies = g_root + "mods/SolaceVI/library/bodies/";
        auto file = [&](const char* name, const char* title, const std::string& list) {
            FILE* o = fopen((outfits + name).c_str(), "wb");
            fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"lucia\",\"outfit\":\"%s\",\"body_of\":\"0x1122334455667788\",\"created\":1766000000}\n", title, list.c_str());
            fclose(o);
        };
        file("hc-new.json", "Copper Outfit", with);
        file("hc-old.json", "Older Outfit", "only:clothes," + shirtPiece);
        const std::string second = "only:clothes,=B0000009:1B3E549C:12345678B0000009:FF0F0411:1,hair:C0000002:864B03AE:44E21C90C0000002:FF0F0411:1,"
                                   "hair:C0000003:5438003C:44E21C90C0000003:FF0F0411:1,hair:F9EB6D74:83BC550A:44E21C90F9EB6D74:FF0F0411:1,hairset:00000000:00000000";
        file("hc-second.json", "Second Outfit", second);
        file("hc-natural.json", "Natural Outfit", "only:clothes," + shirtPiece + ",hair:C0000004:864B03AE:44E21C90C0000004:FF0F0411:1,hairset:00000000:00000000");
        file("hc-off.json", "Plain Copper", "only:clothes," + shirtPiece + ",hair:" + copperPiece + ",hairset:00000000:00000000");
        auto putOn = [&](const char* list, const std::string& name) {
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            goToList(list);
            key(VK_RETURN);
            frames(3);
            const bool there = goTo(name);
            key(VK_RETURN);
            frames(1);
            if (!jobs::runPosted() && std::string(list) == "SP Outfits") key(VK_RETURN);  // "Select again to put it on"
            jobs::runPosted();
            frames(2);
            jobs::runPosted();
            return there;
        };
        auto start = [&] { metaped::simLook = {kBodyCat, kHair, kHairColour, kTee}, metaped::simDefs = {0, hair0, bleach, tee}; };
        start();
        haircolour::choosePair(0, setB, setF, "test");
        bool there = putOn("SP Outfits", "Older Outfit");
        haircolour::chosen(0, &a, &b);
        CHECK(there && wears(shirt) && wears(bleach) && !wears(copper) && wears(hair0) && a == setB && b == setF, "an older outfit: the clothes on, the hair as it was (%08X %08X)", a, b);
        start();
        there = putOn("SP Outfits", "Copper Outfit");
        haircolour::chosen(0, &a, &b);
        CHECK(there && wears(shirt) && wears(copper) && !wears(bleach) && wears(hair) && !wears(hair0) && a == setA && b == 0, "an outfit brings its hairstyle and colour (sliders %08X %08X)", a, b);
        for (int i = 0; i < 300; ++i) frame(), faces::tick(g_simTime), jobs::runPosted();
        CHECK(wears(copper) && !wears(bleach) && wears(hair) && !wears(hair0), "and they stay");
        for (int turn = 0; turn < 3; ++turn) {  // back and forth, with the menu's own watches running between
            putOn("SP Outfits", "Second Outfit");
            for (int i = 0; i < 100; ++i) frame(), faces::tick(g_simTime), jobs::runPosted();
            haircolour::chosen(0, &a, &b);
            CHECK(wears(skirt) && wears(hair2) && wears(band) && wears(bleach) && !wears(hair) && !wears(copper) && a == 0 && b == 0, "switched to the second: its hair, headband and colour (%d)", turn + 1);
            putOn("SP Outfits", turn == 2 ? "Natural Outfit" : "Copper Outfit");
            for (int i = 0; i < 100; ++i) frame(), faces::tick(g_simTime), jobs::runPosted();
            haircolour::chosen(0, &a, &b);
            if (turn == 2) CHECK(wears(hair0) && !wears(hair2) && !wears(band) && !wears(bleach) && !wears(copper), "one saved with no colour piece: its style, and the last outfit's colour off");
            else CHECK(wears(shirt) && wears(hair) && wears(copper) && !wears(hair2) && !wears(band) && !wears(bleach) && a == setA, "and back to the first: its own (%d)", turn + 1);
        }
        start();
        there = putOn("SP Outfits", "Plain Copper");
        haircolour::chosen(0, &a, &b);
        CHECK(there && wears(copper) && wears(hair0) && a == 0 && b == 0, "one saved with a colour from the list lets the sliders' colour go");
        g_fakeNever = {copper};
        start();
        putOn("SP Outfits", "Copper Outfit");
        CHECK(wears(shirt) && wears(bleach) && wears(hair), "a colour the game refuses: the hair keeps the one it had");
        g_fakeNever = {hair};
        start();
        putOn("SP Outfits", "Copper Outfit");
        CHECK(wears(shirt) && wears(hair0) && !wears(hair), "a hairstyle the game refuses: the one from before stays on, never bald");
        g_fakeNever.clear();
        // a character, with its own hair: its own colour, the sliders' too
        bodyshape::simSet(true, 1);
        const std::string wasText = bodyshape::bodyText(), both = g_root + "mods/SolaceVI/library/both/";
        // Undo after an outfit: the hair from before it too
        auto settle = [&](int n) { for (int i = 0; i < n; ++i) frame(), faces::tick(g_simTime), jobs::runPosted(); };
        settle(2000);  // past the time the hair is held after a change
        start();
        haircolour::choosePair(0, setB, setF, "test");
        settle(400);
        const size_t steps = library::undoSteps();
        putOn("SP Outfits", "Copper Outfit");
        settle(400);
        const bool changed = wears(hair) && wears(copper), step = library::undoSteps() == steps + 1;
        library::undoLast();
        settle(400);
        haircolour::chosen(0, &a, &b);
        CHECK(changed && step && wears(hair0) && wears(bleach) && wears(tee) && !wears(hair) && !wears(copper) && a == setB && b == setF,
              "Undo puts the hair, its colour and the clothes back (%d step, sliders %08X %08X)", int(library::undoSteps() - steps), a, b);
        for (const bool marked : {true, false}) {
            const std::string f = both + (marked ? "hc-look.json" : "hc-old-look.json"), title = marked ? "Copper Look" : "Older Copper Look";
            FILE* o = fopen(f.c_str(), "wb");
            CHECK(o != nullptr, "the characters' folder");
            if (!o) break;
            fprintf(o, "{\"type\":\"both\",\"format\":1,\"name\":\"%s\",\"who\":\"lucia\",\"outfit\":\"%s\",\"shape\":{\"who\":\"lucia\",\"body\":{},\"size\":100,"
                       "\"stand\":true,\"face_of\":\"\",\"body_of\":\"0x1122334455667788\"},\"created\":1766000000}\n", title.c_str(), (marked ? full : full.substr(0, full.find(",hairset"))).c_str());
            fclose(o);
            start();
            haircolour::choosePair(0, setB, setF, "test");
            there = putOn("SP Characters", title);
            haircolour::chosen(0, &a, &b);
            CHECK(there && wears(copper) && !wears(bleach) && a == (marked ? setA : 0u) && b == 0, "a character %s goes on in its own colour (%08X %08X)",
                  marked ? "saved with a slider colour" : "from before 1.3.9", a, b);
            remove(f.c_str());
        }
        // what is saved: a body type, through its page
        haircolour::choosePair(0, setB, setF, "test");
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        goToList("Bodies");
        key(VK_RETURN);
        frames(3);
        goTo("Save My Body"), key(VK_RETURN);
        frames(2);
        std::string saved;
        for (const char* n : {"someone-body-1.json", "lucia-body-1.json"})
            if (fileExists(bodies + n)) saved = n;
        CHECK(!saved.empty() && fileText(bodies + saved).find("F345C68C:CB3BD4AF") != std::string::npos, "a body type is saved with the sliders' colour (%s)", saved.c_str());
        haircolour::choosePair(0, 0, 0, "test");
        putOn("Bodies", saved[0] == 's' ? "Someone Body 1" : "Lucia Body 1");
        haircolour::chosen(0, &a, &b);
        CHECK(a == setB && b == setF, "and gives it back (%08X %08X)", a, b);
        haircolour::choosePair(0, 0x11111111u, 0, "test");
        haircolour::chosen(0, &a, &b);
        CHECK(a == setB && b == 0, "a colour set this game doesn't have leaves the hair as it is");
        for (const char* n : {"hc-new.json", "hc-old.json", "hc-off.json", "hc-second.json", "hc-natural.json"}) remove((outfits + n).c_str());
        for (const char* n : {"someone-body-1.json", "lucia-body-1.json"}) remove((bodies + n).c_str());
        haircolour::testSets({});
        faces::forgetSwaps(0);
        bodyshape::setBodyText(wasText);
        bodyshape::simSet(false, 1);
        g_fakeCat.clear(), g_fakeHeld.clear();
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
    }
    printf("== a save holds what's on (1.3.9)\n");
    {
        // Nate: "when saving to my body types, any changes in face & body category including whatever ped you have spawned as
        // should save exactly as what is on ... the same goes for my outfits. anything in wardrobe category should save what is
        // currently being worn when the save button is clicked."
        const uint32_t kHairColour = 0x83BC550Au, kHair = 0x864B03AEu, kBodyCat = 0x3817131Du, kShirt = 0x1B3E549Cu, kPants = 0x1D4C528Au, kBeard = 0x44D2709Fu,
                       kLips = 0x9F7CE58Fu, kTattoo = 0x9AB1C4DEu, kGrill = 0xB1B19590u, kAnklet = 0xC612EE21u, kBodyHair = 0xA228CC57u, kLash = 0xDE72533Bu;
        // every row of the Wardrobe: a piece of it is in the save, by its own token or its 1:1 one, and says it's worn
        {
            int rows = 0;
            std::string missed;
            for (const auto& r : wardrobe::testRows()) {
                char it[16];
                snprintf(it, sizeof it, "%08X", r.first);
                const std::string one = wardrobe::clothesOnly(it, true, true), many = wardrobe::clothesOnly(std::string("=") + it + ":11111111:44E21C90" + it + ":FF0F0411:1", true, true);
                ++rows;
                if (one.find(it) == std::string::npos || many.find(std::string(it) + ":11111111:44E21C90") == std::string::npos) missed += " " + r.second;
            }
            CHECK(rows >= 40 && missed.empty(), "every row of Clothing and Hair & Body is in an outfit (%d rows; missed:%s)", rows, missed.c_str());
        }
        CHECK(wardrobe::selfPiece(0xAA000001u, kTattoo) && wardrobe::selfPiece(0xAA000002u, kBeard) && wardrobe::selfPiece(0xAA000003u, kLips) &&
                  wardrobe::loosePiece(0xAA000004u, kGrill) && wardrobe::loosePiece(0xAA000005u, kAnklet) && !wardrobe::selfPiece(0xAA000006u, kLash) &&
                  !wardrobe::selfPiece(0xAA000006u, kBodyCat) && !wardrobe::loosePiece(0xAA000006u, kBodyCat) && !wardrobe::selfPiece(0xAA000007u, kShirt) &&
                  !wardrobe::loosePiece(0xAA000007u, kShirt),
              "a person's own tattoo, beard and lipstick, and grillz and anklets, count; lashes, the body and shirts don't");
        // on your own character: what she has on now of that kind makes way for the outfit's; her own brows stay hers
        {
            uint32_t gel = 0, nails = 0;
            for (const auto& r : wardrobe::testRows()) gel = r.second == "body:Eyebrows" ? r.first : gel, nails = r.second == "body:Nails" ? r.first : nails;
            auto worn = [](uint32_t item, uint32_t cat) { metaped::Worn x; x.item = item, x.cat = cat; return x; };
            const uint32_t kBrows = 0x7C50AD43u, kNails = 0xB7F3ECA1u;
            const std::vector<metaped::Worn> on = {worn(0xAA000001u, kTattoo), worn(0xAA000003u, kLips), worn(0xAA000008u, kBrows), worn(nails, kNails), worn(0xAA000009u, kLash)};
            char now[300], list[400], want[300];
            snprintf(now, sizeof now, ",%08X,=AA000001:9AB1C4DE,=AA000003:9F7CE58F,=AA000008:7C50AD43,=%08X:B7F3ECA1,=AA000009:DE72533B", nails, nails);
            snprintf(list, sizeof list, "only:clothes,self:worn,=B0000003:1B3E549C,self:AA00000A:44D2709F,self:AA00000B:7C50AD43,self:AA00000C:B7F3ECA1,hairset:00000000:00000000");
            snprintf(want, sizeof want, ",=AA000009:DE72533B,=AA00000A:44D2709F,=AA000008:7C50AD43,=AA00000C:B7F3ECA1");
            const std::string got = wardrobe::personWithHair(now, on, list);
            CHECK(gel && nails && got == want, "her tattoo, lipstick and nail job make way for the outfit's beard and plain nails, her own brows and lashes stay (%s)", got.c_str());
            CHECK(wardrobe::personWithHair(now, on, "only:clothes,=B0000003:1B3E549C") == now, "an older outfit leaves all of it");
        }
        // Outfits, over a swapped body, through the page: what each was saved with is on after it, and nothing of the other's
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        g_fakeHeld.clear(), g_fakeWorn.clear();
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        bodyshape::simSet(true, 1);
        const std::string wasText = bodyshape::bodyText();
        const uint32_t shirt = 0xB1000001u, shirt2 = 0xB1000002u, pants = 0xB1000003u, hair = 0xB1000004u, hair2 = 0xB1000005u, copper = 0xEC21F1BDu, bleach = 0xF9EB6D74u,
                       beard = 0xB1000006u, lips = 0xB1000007u, lips2 = 0xB1000008u, tat = 0xB1000009u, grill = 0xB100000Au, anklet = 0xB100000Bu, fur = 0xB100000Cu, lash = 0xB100000Du;
        g_fakeCat = {{shirt, kShirt}, {shirt2, kShirt}, {pants, kPants}, {hair, kHair}, {hair2, kHair}, {copper, kHairColour}, {bleach, kHairColour}, {beard, kBeard}, {lips, kLips},
                     {lips2, kLips}, {tat, kTattoo}, {grill, kGrill}, {anklet, kAnklet}, {fur, kBodyHair}, {lash, kLash}};
        haircolour::testSets({});
        auto wears = [&](uint32_t it) { return std::any_of(metaped::simDefs.begin(), metaped::simDefs.end(), [it](uint64_t d) { return uint32_t(d) == it; }); };
        auto dress = [&](const std::vector<uint32_t>& items) {
            faces::stopHairWatch();  // as any press in the menu does
            metaped::simLook = {kBodyCat}, metaped::simDefs = {0};
            for (uint32_t i : items) metaped::simLook.push_back(g_fakeCat[i]), metaped::simDefs.push_back(i);
        };
        auto exactly = [&](const std::vector<uint32_t>& items) {
            std::set<uint32_t> want(items.begin(), items.end()), on;
            for (uint64_t d : metaped::simDefs) if (uint32_t(d)) on.insert(uint32_t(d));
            return on == want;
        };
        auto onNow = [&] { std::string s; for (uint64_t d : metaped::simDefs) { char b[12]; snprintf(b, sizeof b, " %08X", uint32_t(d)); s += b; } return s; };
        auto raw = [&](const std::vector<uint32_t>& items) {  // as the wardrobe reads what's worn, 1:1
            std::string s;
            for (uint32_t i : items) { char b[90]; snprintf(b, sizeof b, "%s=%08X:%08X:44E21C90%08X:FF0F0411:1", s.empty() ? "" : ",", i, g_fakeCat[i], i); s += b; }
            return s + ",hairset:00000000:00000000";
        };
        const std::string lib = g_root + "mods/SolaceVI/library/", outfits = lib + "outfits/", bodies = lib + "bodies/";
        auto file = [&](const char* name, const char* title, const std::string& list) {
            FILE* o = fopen((outfits + name).c_str(), "wb");
            fprintf(o, "{\"type\":\"outfit\",\"format\":1,\"name\":\"%s\",\"who\":\"lucia\",\"outfit\":\"%s\",\"body_of\":\"0x1122334455667788\",\"created\":1766000000}\n", title, list.c_str());
            fclose(o);
        };
        const std::vector<uint32_t> one = {shirt, pants, hair, copper, beard, lips, tat, grill, anklet}, two = {shirt2, hair2, bleach, lips2};
        file("ex-one.json", "First Exact", wardrobe::clothesOnly(raw(one), true, true));
        file("ex-two.json", "Second Exact", wardrobe::clothesOnly(raw(two), true, true));
        file("ex-hair.json", "Hair Only One", wardrobe::clothesOnly(raw({shirt, pants, hair, copper}), true, false));
        auto settle = [&](int n) { for (int i = 0; i < n; ++i) frame(), faces::tick(g_simTime), jobs::runPosted(); };
        auto open = [&](const char* list) {
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            goToList(list);
            key(VK_RETURN);
            frames(3);
        };
        auto putOn = [&](const char* list, const std::string& name) {
            open(list);
            const bool there = goTo(name);
            key(VK_RETURN);
            frames(1);
            if (!jobs::runPosted() && std::string(list) == "SP Outfits") key(VK_RETURN);  // "Select again to put it on"
            jobs::runPosted();
            frames(2);
            jobs::runPosted();
            return there;
        };
        dress({shirt2, pants, hair2, bleach, lash});
        settle(1200);
        for (int turn = 0; turn < 2; ++turn) {
            putOn("SP Outfits", "First Exact");
            settle(60);
            std::vector<uint32_t> want = one;
            want.push_back(lash);
            CHECK(exactly(want), "the first outfit: clothes, hair, beard, lipstick, tattoo, grillz and anklet, and nothing else changed (%d:%s)", turn + 1, onNow().c_str());
            putOn("SP Outfits", "Second Exact");
            settle(60);
            CHECK(wears(shirt2) && wears(hair2) && wears(bleach) && wears(lips2) && !wears(beard) && !wears(lips) && !wears(tat) && !wears(grill) && !wears(anklet) && !wears(copper) && wears(lash),
                  "the second: its own, and the first's beard, tattoo, lipstick, grillz and anklet off (%d:%s)", turn + 1, onNow().c_str());
        }
        library::undoLast();
        settle(400);
        CHECK(wears(beard) && wears(tat) && wears(lips) && wears(hair) && wears(copper) && wears(grill) && !wears(lips2), "Undo puts the first's back (%s)", onNow().c_str());
        putOn("SP Outfits", "Hair Only One");
        settle(60);
        CHECK(wears(beard) && wears(tat) && wears(lips) && wears(hair), "an outfit from the build before (hair only) leaves the beard, tattoos and makeup as they are (%s)", onNow().c_str());
        g_fakeNever = {lips2};
        putOn("SP Outfits", "Second Exact");
        settle(60);
        CHECK(wears(shirt2) && wears(lips) && !wears(beard), "lipstick the game refuses: the one that was there stays (%s)", onNow().c_str());
        g_fakeNever.clear();
        // Body types: saved and put on through the page
        dress({shirt, pants, hair, copper, beard, lips, tat, fur, lash});
        settle(1200);
        const std::string mine = bodyshape::testEvery(1, 11.f);
        director::putLeadSizes("");
        auto save = [&](const char* as) {
            open("Bodies");
            goTo("Save My Body"), key(VK_RETURN);
            frames(2);
            const bool there = fileExists(bodies + as);
            return there ? fileText(bodies + as) : std::string();
        };
        const std::string f1 = save("lucia-body-1.json");
        CHECK(f1.find("\"whole\": true") != std::string::npos && f1.find("\"sizes\": \"\"") != std::string::npos && f1.find("B1000009:9AB1C4DE") != std::string::npos,
              "a body type says it holds everything of that kind, and that there are no Body Part Sizes");
        dress({shirt, pants, hair2, bleach, lips2, lash});
        settle(1200);
        const std::string other = bodyshape::testEvery(1, -23.f);
        const std::string f2 = save("lucia-body-2.json");
        CHECK(mine != other && !f2.empty(), "two different bodies");
        for (int turn = 0; turn < 2; ++turn) {
            putOn("Bodies", "Lucia Body 1");
            settle(60);
            CHECK(exactly({shirt, pants, hair, copper, beard, lips, tat, fur, lash}) && bodyshape::testEvery(1, 0) == mine, "the first body: every slider and piece as saved (%d:%s)", turn + 1, onNow().c_str());
            putOn("Bodies", "Lucia Body 2");
            settle(60);
            CHECK(exactly({shirt, pants, hair2, bleach, lips2, lash}) && bodyshape::testEvery(1, 0) == other, "the second: every slider and piece as saved, the first's beard, tattoo and body hair off (%d:%s)",
                  turn + 1, onNow().c_str());
        }
        // Body Part Sizes: a save with none puts them back
        director::putLeadSizes("SKEL_L_Thigh:1.100,1.200;SKEL_R_Thigh:1.100,1.200");
        const std::string sized = director::leadSizesText();
        const std::string f3 = save("lucia-body-3.json");
        putOn("Bodies", "Lucia Body 1");
        settle(60);
        const std::string none = director::leadSizesText();
        putOn("Bodies", "Lucia Body 3");
        settle(60);
        CHECK(!sized.empty() && f3.find(sized) != std::string::npos && none.empty() && director::leadSizesText() == sized, "Body Part Sizes: saved, off with a body that has none, and back (%s)", sized.c_str());
        // one from before 1.3.9 has no "whole": it adds what it has and takes nothing off
        std::string old = fileText(bodies + "lucia-body-2.json");
        const size_t at = old.find("\"whole\": true");
        old.replace(at, strlen("\"whole\": true"), "\"was\": true");
        const size_t nm = old.find("Lucia Body 2");
        old.replace(nm, 12, "Older Body 2");
        FILE* o = fopen((bodies + "older-body.json").c_str(), "wb");
        fputs(old.c_str(), o), fclose(o);
        dress({shirt, pants, hair, copper, beard, tat, lash});
        settle(1200);
        putOn("Bodies", "Older Body 2");
        settle(60);
        CHECK(wears(beard) && wears(tat) && wears(hair2) && wears(lips2), "an older body type leaves the beard and tattoo that are on, as before (%s)", onNow().c_str());
        // a save pressed while something is still changing waits for it
        remove((bodies + "lucia-body-1.json").c_str());
        open("Bodies");
        dress({shirt, hair, copper, lash});
        jobs::post("A change going on", [&] { dress({shirt, hair2, bleach, lash}); });
        goTo("Save My Body"), key(VK_RETURN);
        const bool waited = !fileExists(bodies + "lucia-body-1.json");
        jobs::runPosted();
        frames(4);
        const std::string late = fileExists(bodies + "lucia-body-1.json") ? fileText(bodies + "lucia-body-1.json") : "";
        CHECK(waited && late.find("B1000005:864B03AE") != std::string::npos && late.find("B1000004:864B03AE") == std::string::npos, "a save pressed during a change holds the finished look");
        for (const char* n : {"ex-one.json", "ex-two.json", "ex-hair.json"}) remove((outfits + n).c_str());
        for (const char* n : {"lucia-body-1.json", "lucia-body-2.json", "lucia-body-3.json", "older-body.json"}) remove((bodies + n).c_str());
        faces::forgetSwaps(0);
        bodyshape::testEvery(1, 0.0001f);
        bodyshape::setBodyText(wasText);
        bodyshape::simSet(false, 1);
        g_fakeCat.clear(), g_fakeHeld.clear();
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
    }
    loadTests();
    printf("== hair and makeup the game has no key for (1.3.9)\n");
    {
        // Nate: "certain hairstyles (and other things) say the game has no such piece for this body, not sure if we can just
        // make it work anyway otherwise greying out those options instead of saying that"
        g_fakeGame = g_fakeMe = true, g_fakeLock = false, g_waitAdvances = true;
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        const uint32_t kBodyCat = 0x3817131Du, kHair = 0x864B03AEu;
        const uint32_t lob = 0xA67523E5u, cedar = 0x3BFACEDAu, taupe = 0x29BD2A5Fu, part = 0xC0000011u, partB = 0xC0000012u;
        g_fakeCat = {{lob, kHair}, {part, kHair}};
        metaped::simNoKey = {lob, cedar, taupe, part, partB};
        metaped::simOtherBody = {part};
        kits::simKits[lob] = {{part, 0x44E21C90u}, {lob, 0x44E21C90u}};      // its part only has the other body's key
        kits::simKits[cedar] = {{partB, 0x44E21C90u}, {cedar, 0x44E21C90u}};  // its part has none at all
        Ped lucia{};
        lucia.a = 0x1234;
        metaped::simLook = {kBodyCat}, metaped::simDefs = {0};
        wardrobe::testFitForget();
        const int a = wardrobe::testFit(lucia, lob), b = wardrobe::testFit(lucia, cedar), c = wardrobe::testFit(lucia, taupe);
        CHECK(a == 1 && b == 0 && c == 1, "looked at ahead: one with a way on stays, one with none is greyed out, one the game says nothing about stays (%d %d %d)", a, b, c);
        const size_t logAt = g_log.size();
        const bool on = wardrobe::testWear(lucia, lob);
        CHECK(on && std::find(metaped::simDefs.begin(), metaped::simDefs.end(), uint64_t(part)) != metaped::simDefs.end() && ((g_fakeLastHi >> 4) & 15) == 0,
              "a style made for the other body goes on by that body's key");
        const bool taupeOn = wardrobe::testWear(lucia, taupe);
        CHECK(!taupeOn && wardrobe::testFit(lucia, taupe) == 0 &&
                  std::none_of(g_log.begin() + long(logAt), g_log.end(), [](const std::string& s) { return s.find("can't go on") != std::string::npos; }),
              "one that turns out to have no way on is greyed out after the try, with nothing said");
        wardrobe::testFitForget();
        kits::simKits.clear(), g_fakeCat.clear(), metaped::simNoKey.clear(), metaped::simOtherBody.clear();
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
    }

    printf("== bodies on their own page in SP Characters\n");
    {
        // Nate's account: "add back the body feature that only saves the body. but put it in the mycharacter category just in its
        // own sub category ... i dont think it should be on the main page". Files as 1.3.8 left them: one with a character's name,
        // one pinned, one in a folder; and one the test builds in between had taken off their list ("in_character").
        const std::string lib = g_root + "mods/SolaceVI/library/", bodies = lib + "bodies/", chars = lib + "both/";
        auto put = [](const std::string& path, const std::string& text) { FILE* o = fopen(path.c_str(), "wb"); fputs(text.c_str(), o), fclose(o); };
        const std::string shape = "\"shape\":{\"who\":\"lucia\",\"body\":{\"belly_fat\":20},\"size\":100,\"stand\":true},\"created\":1766000000";
        const std::string same = "{\"type\":\"body\",\"format\":1,\"name\":\"Beach Look\",\"who\":\"lucia\"," + shape + "}\n",
                          curvy = "{\"type\":\"body\",\"format\":1,\"name\":\"Curvy\",\"who\":\"\"," + shape + ",\"pinned\":true}\n",
                          filed = "{\"type\":\"body\",\"format\":1,\"name\":\"Gym\",\"who\":\"jason\"," + shape + ",\"folder\":\"Shapes\"}\n",
                          within = "{\"type\":\"body\",\"format\":1,\"name\":\"Was Hidden\",\"who\":\"lucia\"," + shape + ",\"in_character\":\"beach-look.json\"}\n";
        if (system(("rm -f '" + bodies + "'*.json '" + chars + "'*.json").c_str())) return 2;  // the tests' before
        put(chars + "beach-look.json", "{\"type\":\"both\",\"format\":1,\"name\":\"Beach Look\",\"who\":\"lucia\",\"outfit\":\"12510F45\"," + shape + "}\n");
        put(bodies + "beach-look.json", same), put(bodies + "curvy.json", curvy), put(bodies + "gym.json", filed), put(bodies + "was-hidden.json", within);
        const std::string character = fileText(chars + "beach-look.json");
        auto openList = [](const char* list) {
            while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
            goToList(list);
            key(VK_RETURN);
            frames(3);
        };
        auto rows = [](const std::string& label) { int n = 0; for (const ui::Item& it : page().items) n += it.label == label; return n; };
        for (int time = 0; time < 2; ++time) {  // twice: nothing is listed or made twice
            openList("SP Characters");
            goTo("Lucia"), key(VK_RETURN), frames(3);
            const int bl = rows("Beach Look");
            key(VK_BACK), frames(3);
            CHECK(bl == 1 && !rows("Beach Look (body)") && !rows("Curvy") && !rows("Shapes") && !rows("Gym") && !rows("Was Hidden") && rows("Bodies") == 1 && library::countBoth() == 1,
                  "SP Characters lists whole characters only, and one row to Bodies (%d)", time + 1);
            bool clean = true;
            for (const ui::Item& it : page().items) clean = clean && !(it.value && it.value().find("Body only") != std::string::npos);
            CHECK(clean && page().items[size_t(rowOf("Bodies"))].value() == "4", "nothing there is marked Body only; Bodies says how many are in it");
            if (!time) capture("2c-my-characters-bodies-row");
            openList("Bodies");
            CHECK(page().title == "Bodies" && rowOf("Save My Body") == 0 && rowOf("Save As...") == 1 && rows("Beach Look") == 1 && rows("Curvy") == 1 && rows("Was Hidden") == 1 && rows("Shapes") == 1 &&
                      !rows("Gym") && !rows("Bodies") && !rows("Default Lucia") && library::count(false) == 4,
                  "Bodies saves one and lists every one there is, under its own name, once each, the folder's in the folder (%d)", time + 1);
        }
        CHECK(rowOf("Curvy") < rowOf("Beach Look") && page().items[size_t(rowOf("Curvy"))].value() == "Pinned", "the pinned one comes first (%s)", page().items[size_t(rowOf("Curvy"))].value().c_str());
        CHECK(fileText(bodies + "beach-look.json") == same && fileText(bodies + "curvy.json") == curvy && fileText(bodies + "gym.json") == filed && fileText(bodies + "was-hidden.json") == within &&
                  fileText(chars + "beach-look.json") == character && !fileExists(chars + "curvy.json") && !fileExists(chars + "gym.json"),
              "every file is exactly as it was, where 1.3.8 looks for it: nothing moved, nothing copied");
        CHECK(fileText(g_root + "mods/SolaceVI/moved.ini").find("bodies_page_told=1") != std::string::npos, "where they are was said once");
        capture("2c-bodies");
        goTo("Shapes");
        key(VK_RETURN);
        frames(2);
        CHECK(page().title == "Shapes" && rowOf("Gym") == 0, "its folder opens, with the body in it");
        key(VK_BACK);
        key(VK_BACK);
        CHECK(page().title == "SP Characters", "back from Bodies is SP Characters");
        CHECK(rowOf("Default Lucia") > rowOf("Beach Look") && rowOf("Default Jason") > 0, "Default Lucia and Default Jason come after what you've saved");
        // a character's options still have its new outfit
        goTo("Beach Look");
        key(VK_RIGHT);
        frames(2);
        CHECK(rowOf("Put On and Change Clothes") == 1 && rowOf("Replace With My Character Now") > 0, "a character's options: Put On and Change Clothes, Replace With My Character Now");
        // a body's options
        openList("Bodies");
        goTo("Beach Look");
        key(VK_RIGHT);
        frames(2);
        CHECK(page().title == "Beach Look" && rowOf("Put On") == 0 && rowOf("Put On and Change Clothes") < 0 && rowOf("Replace With My Body Now") > 0 && rowOf("Rename...") > 0 && rowOf("Move to Folder...") > 0 &&
                  rowOf("Duplicate") > 0 && rowOf("Delete") > 0 && rowOf("Keep It On") < 0 && rowOf("Save as an Outfit in the Game's Wardrobe") < 0,
              "a body's options: put on, replace, rename, folder, copy, delete, nothing about clothes");
        auto rename = [](const char* to) {
            goTo("Rename...");
            key(VK_RETURN);
            for (int i = 0; i < 24; ++i) key(VK_BACK);
            type(to);
            key(VK_RETURN);
            frames(2);
        };
        rename("curvy");
        CHECK(fileText(bodies + "beach-look.json") == same, "a name another body has is refused");
        rename("slim");
        CHECK(page().title == "slim" && fileText(bodies + "beach-look.json").find("\"slim\"") != std::string::npos && fileText(chars + "beach-look.json") == character, "renamed, in its own file; the character with the old name is untouched");
        rename("beach look");
        CHECK(page().title == "beach look", "a character's name is free for a body");
        goTo("Move to Folder...");
        key(VK_RETURN);
        type("shapes");
        key(VK_RETURN);
        frames(2);
        CHECK(fileText(bodies + "beach-look.json").find("\"folder\": \"shapes\"") != std::string::npos, "into a folder");
        goTo("Duplicate");
        key(VK_RETURN);
        frames(2);
        CHECK(library::count(false) == 5 && fileText(bodies + "beach-look-2.json").find("belly_fat") != std::string::npos, "a copy is a body too");
        // saved: the face and body as they are now, no clothes; the same over an old one
        g_fakeGame = g_fakeMe = g_waitAdvances = true;
        g_fakeHeld.clear(), g_fakeWorn.clear();
        const bool simWas = metaped::simOn;
        metaped::simOn = true;
        metaped::simLook = {0x3817131Du}, metaped::simDefs = {0};
        bodyshape::simSet(true, 1);
        wardrobe::simCurrent = "12510F45,EB888E63";
        const std::string wasText = bodyshape::bodyText();
        bodyshape::setBodyText("size=100;belly_fat=33");
        openList("SP Characters");
        goTo("Beach Look");
        key(VK_RIGHT);
        goTo("Put On and Change Clothes");
        key(VK_RETURN);
        frames(2);
        CHECK(page().title == "Wardrobe", "Put On and Change Clothes opens the Wardrobe");
        jobs::runPosted();
        bodyshape::setBodyText("size=100;belly_fat=33");
        openList("Bodies");
        goTo("Save As...");
        key(VK_RETURN);
        type("mine");
        key(VK_RETURN);
        frames(2);
        const std::string mine = fileText(bodies + "mine.json");
        CHECK(mine.find("\"body\"") != std::string::npos && mine.find("\"belly_fat\": 33") != std::string::npos && mine.find("12510F45") == std::string::npos && mine.find("\"outfit\"") == std::string::npos &&
                  rows("mine") == 1 && library::countBoth() == 1, "Save As... keeps the body as it is now under that name, without the clothes, on Bodies only");
        bodyshape::setBodyText("size=100;belly_fat=44");
        goTo("mine");
        key(VK_RIGHT);
        goTo("Replace With My Body Now");
        key(VK_RETURN);
        frames(2);
        CHECK(page().title == "mine" && fileText(bodies + "mine.json").find("\"belly_fat\": 44") != std::string::npos && !fileExists(chars + "mine.json"), "Replace With My Body Now: the same body save holds the body you have now");
        goTo("Delete");
        key(VK_RETURN);
        key(VK_UP);
        key(VK_RETURN);
        frames(2);
        CHECK(!fileExists(bodies + "mine.json") && page().title == "Bodies" && !rows("mine"), "deleted, back on Bodies");
        openList("SP Characters");
        goTo("Save My Character");
        key(VK_RETURN);
        frames(2);
        CHECK(library::countBoth() == 2 && library::count(false) == 5, "Save My Character keeps a whole character, and no body");
        bodyshape::setBodyText(wasText);
        wardrobe::simCurrent.clear();
        bodyshape::simSet(false, 1);
        metaped::simLook.clear(), metaped::simDefs.clear();
        metaped::simOn = simWas;
        g_fakeGame = g_fakeMe = g_waitAdvances = false;
        if (system(("rm -f '" + bodies + "'*.json '" + chars + "'*look-1.json").c_str())) return 2;
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        frames(40);
    }

    printf("== title bars over groups of rows\n");
    {
        const int before = ui::currentMenu();
        // the page they're made with: every row kept once, in the groups' order, the rest last
        ui::Menu g;
        for (const char* n : {"Zeta", "Alpha One", "Beta", "Alpha Two", "Stray", "Beta"}) g.action(n, "", [] {});
        ui::arrange(g, {{"First", "a note", {"Beta", "Alpha *"}}, {"None of these", "", {"Nothing"}}, {"Second", "", {"Zeta"}}}, "The rest");
        std::string got;
        for (const ui::Item& it : g.items) got += (it.section.empty() ? "" : "[" + it.section + "]") + it.label + ",";
        CHECK(got == "[First]Beta,Beta,Alpha One,Alpha Two,[Second]Zeta,[The rest]Stray,", "rows are put in their groups, none lost, none twice, no bar over an empty group (%s)", got.c_str());
        ui::arrange(g, {{"First", "a note", {"Beta", "Alpha *"}}, {"Second", "", {"Zeta"}}}, "The rest");
        CHECK(g.items.size() == 6 && g.items[0].section == "First" && g.items[5].section == "The rest", "grouping them again changes nothing");
        ui::arrange(g, {{"All", "", {"Zeta", "Beta", "Alpha *", "Stray"}}}, "The rest");
        CHECK(g.items.size() == 6 && g.items[0].section.empty(), "a page with one group has no bar");
        // Home: the bars are drawn, and moving, the mouse and coming back go past them
        CHECK(page().title == "Home" && page().items[0].section == "Story mode (SP)" && page().items[2].section == "Change your look" && rowOf("MP Characters") < 0 && rowOf("MP Outfits") < 0, "home has its bars");
        frames(2);
        goTo("SP Characters"), frames(8);
        const bool upper = drawn("Story mode (SP)") && !drawn("ZexM multiplayer (MP)") && drawn("Change your look");
        goTo("Settings"), frames(8);
        CHECK(upper && drawn("Undo and fix") && drawn("This menu"), "and draws them");
        goTo("SP Characters"), frames(2);
        const int n = int(page().items.size());
        key(VK_HOME);
        bool each = true;
        for (int i = 0; i < n; ++i) each = each && ui::selected() == i, key(VK_DOWN);
        CHECK(each && ui::selected() == 0, "Down goes row by row past the bars and round to the top (%d rows)", n);
        key(VK_UP);
        CHECK(ui::selected() == n - 1 && page().items.back().label == "Settings", "Up from the top is the last row, Settings");
        // a long page: a row under the mouse is the one that's drawn there, a bar under it is nothing
        static std::vector<int> hits;
        const int longId = ui::create("Long", "test_long");
        ui::get(longId).rebuild = [](ui::Menu& m) {
            hits.clear();
            for (int i = 0; i < 60; ++i) {
                if (i % 7 == 0) m.section(util::fmt("Group %d", i / 7), "note");
                m.action(util::fmt("Row %d", i), "", [i] { hits.push_back(i); });
            }
        };
        ui::push(longId);
        frames(2);
        bool seen = true, titled = true;
        auto look = [&](int row) {  // the selected row and its group's bar are both in view
            frames(1);
            bool r = false, t = false;
            for (const std::string& s : g_texts) r = r || s == util::fmt("Row %d", row), t = t || s == util::fmt("Group %d", row / 7);
            seen = seen && r && ui::selected() == row, titled = titled && t;
        };
        for (int i = 0; i < 60; ++i) look(i), key(VK_DOWN);
        for (int i = 59; i >= 0; --i) key(VK_UP), look(i);
        key(VK_END), look(59);
        key(VK_HOME), look(0);
        key(VK_NEXT);
        const int paged = ui::selected();
        look(paged);
        key(VK_PRIOR), look(0);
        CHECK(seen && titled && paged >= 8 && paged <= 14, "a page of 60 rows in 9 groups: the selected row and its group's title are always in view (a page down: %d rows)", paged);
        // the mouse all the way down the list: each y clicked twice selects then runs the row drawn there
        std::set<int> byMouse;
        int nothing = 0;
        bool right = true;
        for (float y = 178.f; y < 800.f; y += 4.f) {
            key(VK_HOME);
            hits.clear();
            const int was = ui::selected();
            for (int k = 0; k < 2; ++k) {
                g_mouse.inside = 1, g_mouse.x = 200.f / 1920.f, g_mouse.y = y / 1080.f, g_mouse.buttons = 1;
                frame();
                g_mouse.buttons = 0;
                frame();
            }
            if (hits.empty() && ui::selected() == was) ++nothing;
            else right = right && !hits.empty() && hits.back() == ui::selected(), byMouse.insert(ui::selected());
        }
        CHECK(right && int(byMouse.size()) == paged && nothing >= 10, "the mouse runs the row under it and a title bar does nothing (%zu rows, %d spots with none)", byMouse.size(), nothing);
        g_mouse = VhMouse{};
        for (int i = 0; i < 20; ++i) key(VK_DOWN);
        const int kept = ui::selected();
        ui::push(before), frames(1);
        key(VK_BACK);
        look(kept);
        CHECK(seen && ui::selected() == kept, "back from a page inside it: still on the same row");
        capture("2e-title-bars-scrolled");
        // every size of the menu, every height of screen it fits: nothing past the bottom of the screen
        g_lowest = 0;
        const int scaleWas = omui::look().scale;
        for (int sc = 10; sc <= 150; sc += 10) {
            omui::look().scale = sc, omui::look().length = sc % 20 ? 100 : 40;
            for (int i = 0; i < 60; i += 7) key(VK_NEXT);
            key(VK_HOME);
            ui::pop(), frames(2), ui::push(longId), frames(2);
        }
        omui::look().scale = scaleWas, omui::look().length = 100;
        CHECK(g_lowest <= 1.f && seen, "at every Menu Size the whole menu is on the screen (lowest %.3f)", g_lowest);
        ui::pop();
        frames(2);
        CHECK(ui::currentMenu() == before, "home again");
    }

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
    CHECK(!*faces::keepOnLoad() && fileText(g_root + "mods/SolaceVI/faces.ini").find("keep_on_load=0") != std::string::npos,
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
    for (int i = 0; i < 40 && fileText(g_root + "mods/SolaceVI/settings.ini").find("menu_side=1") == std::string::npos; ++i) usleep(50000);
    const std::string ini = fileText(g_root + "mods/SolaceVI/settings.ini");
    CHECK(ini.find("menu_scale=100") != std::string::npos && ini.find("menu_length=100") != std::string::npos, "Menu Size and Menu Length as they came");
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

    printf("== Undo, anywhere (1.2.0)\n");
    auto undoSaid = [] { return drawn("Undo works as Jason or Lucia") || drawn("Nothing to undo yet"); };
    g_padNow.buttons = 0x0080;
    frame();
    g_padNow.buttons = 0x0080 | 0x0002;
    frame();
    g_padNow.buttons = 0;
    frames(3);
    CHECK(!ui::isOpen() && undoSaid(), "R3 + d-pad Down is Undo with the menu closed");
    frames(700);  // the notification gone (1.3.3: notices stay longer)
    ui::onKeyboard(DWORD(VK_CONTROL), 1, 0, FALSE, FALSE, FALSE, FALSE);
    key('Z');
    ui::onKeyboard(DWORD(VK_CONTROL), 1, 0, FALSE, FALSE, TRUE, TRUE);
    frames(3);
    CHECK(!ui::isOpen() && undoSaid(), "Ctrl+Z is Undo");
    frames(700);
    key('Z');
    frames(3);
    CHECK(!undoSaid(), "Z alone isn't");
    key(VK_F3);
    frames(3);
    CHECK(ui::isOpen() && drawn("Undo") && rowOf("Undo Last Change") >= 0 && rowOf("Undo Last Change") < rowOf("Settings"),
          "the footer shows Undo on every page, and home has Undo Last Change before Settings");
    g_padNow.buttons = 0x4000;
    frame();
    g_padNow.buttons = 0;
    frames(3);
    CHECK(ui::isOpen() && undoSaid(), "X in the menu is Undo");
    goTo("Settings");
    key(VK_RETURN);
    goTo("Controls");
    key(VK_RETURN);
    frames(2);
    CHECK(rowOf("Undo Pad Combo") >= 0 && rowOf("Undo Keyboard Key") >= 0, "Controls has Undo's pad combo and key");
    capture("4d-controls");
    key(VK_ESCAPE);
    key(VK_ESCAPE);
    key(VK_ESCAPE);

    // 1.3.2: clothes-only outfits (Jamie): hair colour (Bleach Blonde), a hairstyle's 1:1 piece, a look of Wear Their Look
    // and a makeup piece left out; clothes, their 1:1 pieces and a Character Look kept; the mark first
    {
        const std::string l = "5A25A67E,F9EB6D74,live:F9EB6D74,=F9EB6D74:83BC550A:44E21C90F9EB6D74:FF0F0401:0,"
                              "=5A25A67E:12345678:44E21C905A25A67E:FF0F0401:0,=0729C39E:378AD10C,=11112222:9F7CE58F,look:2,wear:0123456789ABCDEF:0";
        const std::string c = wardrobe::clothesOnly(l);
        CHECK(c == "only:clothes,5A25A67E,=5A25A67E:12345678:44E21C905A25A67E:FF0F0401:0,look:2", "clothes only: %s", c.c_str());
        CHECK(wardrobe::isClothesOnly(c) && !wardrobe::isClothesOnly(l), "clothes only is marked");
        CHECK(wardrobe::clothesOnly(c) == c, "clothes only twice is the same");
    }

    unwornTests();
    scanTests();
    gatehookTests(), pieceNameTests();
    if (!ui::isOpen()) key(VK_F3), frames(3);
    while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
    goTo("Settings"), key(VK_RETURN), frames(2);
    CHECK(goTo("Clothing Scan (Test Builds Only)"), "the scan is in Settings, in a test build");
    key(VK_RETURN), frames(3);
    CHECK(page().title == "Clothing Scan" && rowOf("The File") >= 0, "its page");
    capture("4e-clothes-scan");
    key(VK_BACK), key(VK_BACK);

    printf("== a game that ZexM runs (1.4.1)\n");
    {
        auto home = [] { if (!ui::isOpen()) key(VK_F3); omui::toHome(); frames(2); };
        auto pass = [](double secs) { for (const double until = g_simTime + secs; g_simTime < until;) frame(), session::tick(g_simTime); };
        session::testReset();
        session::start();
        home();
        CHECK(!session::on() && session::tick(g_simTime) && session::allowed() && rowOf("SP Outfits") >= 0, "without its engine: story mode, all as before");
        session::Link game, server, away, v6;
        game.la[15] = game.ra[15] = 1, game.lp = 50123, game.rp = 30120, game.pid = 1;
        server = game, server.lp = game.rp, server.rp = game.lp, server.pid = 77;
        away = game, away.ra[15] = 9;
        CHECK(session::localEnds({game, server}, 1) == std::vector<uint32_t>{77}, "a connection within this PC: who has its other end");
        CHECK(session::localEnds({away, server}, 1).empty() && session::localEnds({game}, 1).empty(), "one to another PC has none");
        v6 = server, v6.rp = 50124;
        CHECK(session::localEnds({game, v6}, 1).empty(), "nor somebody else's connection to the same server");

        session::testEngine(true, {away}), session::start(), pass(3), home();
        CHECK(session::on() && !session::allowed(), "ZexM on somebody else's server: off");
        CHECK(page().items.size() == 1 && rowOf("Off on This Server") == 0, "Home says so, and has nothing else");
        capture("4f-zexm-off");
        server.pid = 78;
        session::testEngine(true, {game, server}), pass(3);
        CHECK(!session::allowed(), "a connection through ZexM's launcher says nothing of whose server it is: off");
        server.pid = 77;
        const auto playerWas = g_playerNow;
        const bool gameWas = g_fakeGame, meWas = g_fakeMe;
        g_fakeGame = g_fakeMe = true, g_peds[0x7100] = 0x6B13B6B43F959856ull, g_playerNow = 0x7100;
        session::testEngine(true, {game, server}), pass(45), home();
        CHECK(session::allowed() && rowOf("ZexM: Your Own Server") == 0 && rowOf("SP Outfits") > 0, "your own server: the menu is there");
        capture("4g-zexm-own");
        session::testEngine(true, {}), pass(2.5);
        CHECK(session::allowed(), "a moment without it isn't leaving");
        session::testEngine(true, {away}), pass(5), home();
        CHECK(!session::allowed() && rowOf("SP Outfits") < 0, "another server joined after it: off again");
        session::testReset(), session::start();
        session::testEngine(true, {game, server}), pass(3), home();
        CHECK(session::late() && !session::allowed() && rowOf("Off Until You Restart the Game") == 0, "its engine after the menu had started: off till the next start");
        session::testReset(), g_fakeGame = gameWas, g_fakeMe = meWas, g_playerNow = playerWas, g_peds.erase(0x7100), home();
        CHECK(rowOf("SP Outfits") >= 0, "and story mode as it was");
    }

    printf("== what it costs, for the log (1.3.9)\n");
    {
        CHECK(facemesh::testSearchGap(1) == 20.0 && facemesh::testSearchGap(4) == 20.0 && facemesh::testSearchGap(5) == 40.0 && facemesh::testSearchGap(50) == 300.0,
              "the search for her own head: every 20 s at first, then further and further apart, 5 minutes at most");
        auto speedLines = [] { return int(std::count_if(g_log.begin(), g_log.end(), [](const std::string& l) { return l.find("speed: ") != std::string::npos; })); };
        cost::testReset();
        const int was = speedLines();
        const double t0 = g_simTime;
        auto run = [&](double secs, bool open) {
            for (const double until = g_simTime + secs; g_simTime < until;) {
                { cost::Part p("menu"); g_simTime += 0.001; }
                { cost::Part p("wardrobe"); g_simTime += 0.002; }
                g_simTime += 0.022;
                cost::frame(g_simTime, open);
            }
        };
        run(40, false), run(10, true);
        g_simTime += 0.2, cost::frame(g_simTime, false);  // a slow frame
        g_simTime += 40, cost::frame(g_simTime, false);   // a loading screen
        const std::vector<std::string> l = {g_log[g_log.size() - 2], g_log.back()};
        CHECK(speedLines() == was + 2 && g_simTime - t0 > 60, "nothing in the log for the first minute, then its lines once");
        CHECK(l[0].find("40.0") != std::string::npos && l[0].find("open 40.0 for 10 s") != std::string::npos && l[0].find("slowest frame 200 ms, 1 over 100 ms") != std::string::npos &&
                  l[0].find("left out: 1") != std::string::npos, "the frames: %s", l[0].c_str());
        CHECK(l[1].find("frame: 2.99") != std::string::npos && l[1].find("most of it: wardrobe ") != std::string::npos && l[1].find(", menu ") != std::string::npos, "this mod's part: %s", l[1].c_str());
        run(290, false);
        CHECK(speedLines() == was + 2, "then quiet");
        run(20, false);
        CHECK(speedLines() == was + 4, "and again after 5 minutes");
    }

    newMenuTests();
    wheelTests();
    sitTests();
    padsTests();
    foldersTests();
    addonTests();
    langTests();

    if (const char* out = getenv("SVI_TEST_TEXTS"))  // every English text the menu drew (scripts/languages.py)
        if (FILE* f = fopen(out, "wb")) {
            for (const std::string& t : lang::simAsked()) fprintf(f, "%s\n", jsonText(t.c_str()).c_str());
            fclose(f);
        }
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
