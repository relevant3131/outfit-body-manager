// SolaceVI - the menu loaded twice in one game (1.3.9), as Nate's launcher and ViceHook did it (his log,
// 23 Dec 22:09): both copies drew the menu, took every press and put their own idea of the clothes on.
//
// The whole menu is built as a shared library and loaded twice from two files, so each copy has its own memory, as two
// loaded plugins do. This program is the ViceHook both talk to: it runs their scripts as fibers, hands both every key,
// and notes which copy drew, logged or asked the game for anything.
//
//   two_copies <menu.so> <three copies of that file>
#include <windows.h>
#include <dlfcn.h>
#include <ucontext.h>
#include <sys/stat.h>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "main.h"

double g_simTime = 100.0;
static std::string g_root = "run/";

// ---- the two (or three) copies and their scripts ---------------------------------------------------------------------
struct Fiber { ucontext_t ctx{}; std::vector<char> stack; void (*fn)() = nullptr; double wake = 0; bool over = false; };
struct Copy {
    void* lib = nullptr;
    int (*dllMain)(void*, int) = nullptr;
    std::vector<std::unique_ptr<Fiber>> scripts;
    KeyboardHandler keys = nullptr;
    bool frozen = false;
    int draws = 0, natives = 0, files = 0;
    std::vector<std::string> log;
    bool said(const char* t) const { for (const std::string& s : log) if (s.find(t) != std::string::npos) return true; return false; }
};
static Copy g_copy[3];
static int g_now = -1;  // the copy whose code runs
static Fiber* g_fiber = nullptr;
static ucontext_t g_host;
static Copy& cur() { static Copy none; return g_now < 0 ? none : g_copy[g_now]; }

static void entry() { g_fiber->fn(); g_fiber->over = true; swapcontext(&g_fiber->ctx, &g_host); }
static void frame(int n = 1) {
    for (; n > 0; --n) {
        g_simTime += 1.0 / 30.0;
        for (int i = 0; i < 3; ++i) {
            if (g_copy[i].frozen) continue;
            for (size_t k = 0; k < g_copy[i].scripts.size(); ++k) {
                Fiber& f = *g_copy[i].scripts[k];
                if (f.over || g_simTime < f.wake) continue;
                g_now = i, g_fiber = &f;
                swapcontext(&g_host, &f.ctx);
                g_now = -1, g_fiber = nullptr;
            }
        }
    }
}
static void clear() { for (Copy& c : g_copy) c.draws = c.natives = c.files = 0; }
static void load(int i, const char* file) {
    Copy& c = g_copy[i];
    c = Copy{};
    c.lib = dlopen(file, RTLD_NOW | RTLD_LOCAL);
    if (!c.lib) { printf("FAIL: %s\n", dlerror()); exit(2); }
    c.dllMain = reinterpret_cast<int (*)(void*, int)>(dlsym(c.lib, "sviTestDllMain"));
    if (!c.dllMain) { printf("FAIL: %s\n", dlerror()); exit(2); }
    g_now = i;
    c.dllMain(c.lib, 1);
    g_now = -1;
}
static void unload(int i) {  // its scripts end where they stand, as ViceHook ends them
    g_now = i;
    g_copy[i].dllMain(g_copy[i].lib, 0);
    g_now = -1;
}
static void key(int vk) {
    for (const bool up : {false, true}) {
        for (int i = 0; i < 3; ++i)
            if (g_copy[i].keys) g_now = i, g_copy[i].keys(DWORD(vk), 1, 0, FALSE, FALSE, up, up);
        g_now = -1;
        frame();
    }
}

// ---- what the stand-in windows.h and ViceHook's SDK ask for ------------------------------------------------------------
void* simNamedMemory(const wchar_t* name, size_t size) {
    static std::map<std::wstring, std::vector<char>> all;
    std::vector<char>& m = all[name];
    if (m.size() < size) m.resize(size);
    return m.data();
}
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
    ++cur().files;
    FILE* f = fopen(simPath(path).c_str(), (access & GENERIC_WRITE) ? "wb" : "rb");
    return f ? (HANDLE)f : INVALID_HANDLE_VALUE;
}
BOOL ReadFile(HANDLE h, void* buf, DWORD n, DWORD* got, void*) { *got = DWORD(fread(buf, 1, n, (FILE*)h)); return TRUE; }
BOOL WriteFile(HANDLE h, const void* buf, DWORD n, DWORD* put, void*) { *put = DWORD(fwrite(buf, 1, n, (FILE*)h)); return TRUE; }
BOOL CloseHandle(HANDLE h) { fclose((FILE*)h); return TRUE; }
BOOL CopyFileW(const wchar_t* a, const wchar_t* b, BOOL) { return std::filesystem::copy_file(simPath(a), simPath(b), std::filesystem::copy_options::overwrite_existing); }
void drawRect(float, float, float, float, uint32_t) { ++cur().draws; }
void drawTextFont(const char*, float, float, float, uint32_t, int, int) { ++cur().draws; }
void drawText(const char*, float, float, float, uint32_t, int) { ++cur().draws; }
void drawPoly(const float*, int, uint32_t) { ++cur().draws; }
void drawLine(float, float, float, float, float, uint32_t) { ++cur().draws; }
float getTextWidthFont(const char* s, float size, int) { return float(strlen(s)) * size * 0.28f; }
float getTextWidth(const char* s, float size) { return getTextWidthFont(s, size, 0); }
BOOL getMouseState(VhMouse* m) { *m = VhMouse{}; m->size = sizeof *m; return TRUE; }
int keyToText(DWORD, char*, int) { return 0; }
void blockGameInput(uint32_t) {}
void* getGameBase() { return nullptr; }
uint32_t getGameVersion() { return 1794606036u; }
uint32_t getHookVersion() { return 0x001400; }
int getPluginCount() { return 1; }
int getPluginInfo(int, char* name, int cap, uint32_t*) { snprintf(name, size_t(cap), "SolaceVI.asi"); return 21; }
void keyboardHandlerRegister(KeyboardHandler h) { cur().keys = h; }
void keyboardHandlerUnregister(KeyboardHandler) { cur().keys = nullptr; }
void logLine(const char* s) {
    cur().log.push_back(s);
    if (getenv("SVI_TEST_LOG")) printf("    log %d: %s\n", g_now, s);
}
static uint64_t g_ret[16];
void nativeInit(uint64_t) { memset(g_ret, 0, sizeof g_ret); ++cur().natives; }
void nativePush64(uint64_t) {}
uint64_t* nativeCall() { return g_ret; }
BOOL nativeExists(uint64_t) { return FALSE; }
void scriptRegister(HMODULE, void (*fn)()) {
    auto f = std::make_unique<Fiber>();
    f->stack.resize(8 << 20);
    f->fn = fn;
    getcontext(&f->ctx);
    f->ctx.uc_stack.ss_sp = f->stack.data(), f->ctx.uc_stack.ss_size = f->stack.size(), f->ctx.uc_link = nullptr;
    makecontext(&f->ctx, entry, 0);
    cur().scripts.push_back(std::move(f));
}
void scriptUnregister(HMODULE) { cur().scripts.clear(); }
void scriptWait(DWORD ms) { g_fiber->wake = g_simTime + ms / 1000.0; swapcontext(&g_fiber->ctx, &g_host); }
BOOL spawnObject(uint64_t, Vector3, Object*) { return FALSE; }
BOOL spawnPed(uint64_t, Vector3, float, Ped*) { return FALSE; }
BOOL spawnVehicle(uint64_t, Vector3, float, Vehicle*) { return FALSE; }

// ---- the test ----------------------------------------------------------------------------------------------------------
static int g_fail = 0, g_pass = 0;
static void check(bool ok, const char* what) { ok ? ++g_pass : ++g_fail; printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); }
static bool idle(const Copy& c) { return !c.draws && !c.natives && !c.files; }

int main(int argc, char** argv) {
    if (argc < 5) return 2;
    if (const char* r = getenv("SVI_TEST_ROOT")) g_root = r;
    if (system(("mkdir -p '" + g_root + "mods'").c_str())) return 2;
    // what the mod's old name left in the mods folder (menu/src/carry.cpp): a save and a setting
    const std::string was = g_root + "mods/OutfitBodyManager/", is = g_root + "mods/SolaceVI/";
    std::filesystem::create_directories(was + "library/outfits");
    if (FILE* f = fopen((was + "library/outfits/beach.json").c_str(), "wb")) fputs("{}", f), fclose(f);
    if (FILE* f = fopen((was + "settings.ini").c_str(), "wb")) fputs("menu_side=1\n", f), fclose(f);
    Copy &a = g_copy[0], &b = g_copy[1], &c = g_copy[2];
    printf("== the mod loaded twice in one game\n");
    load(0, argv[1]);
    frame(3);
    load(1, argv[2]);  // the launcher's own copy, a moment later
    clear();
    frame(150);
    check(a.said("ready (game") && !b.said("ready (game"), "only the first copy starts");
    check(std::filesystem::exists(is + "library/outfits/beach.json") && std::filesystem::exists(is + "settings.ini") && a.said("carried over from") && std::filesystem::exists(was + "settings.ini"),
          "the saves and settings from under the old name are there, and still in the old folder");
    check(b.said("loaded twice") && b.log.size() == 1, "the second says why it waits, once");
    clear();
    key(VK_F3);
    frame(15);
    check(a.draws > 0 && b.draws == 0, "F3: one menu on the screen, not two over each other");
    key(VK_DOWN), key(VK_RETURN);
    frame(900);
    check(idle(b), "the second copy draws nothing, asks the game for nothing and touches no file");
    check(a.natives > 0 && a.draws > 0, "the first one carries on");

    printf("== a hot reload: the first unloaded, a new one loaded a moment later\n");
    unload(0);
    frame(10);
    load(2, argv[3]);
    clear();
    frame(300);
    check(c.said("ready (game") && !b.said("ready (game"), "the reloaded copy runs, the one that waited still waits");
    key(VK_F3);
    frame(15);
    check(c.draws > 0 && idle(b), "one menu again");

    printf("== the running copy unloaded for good\n");
    unload(2);
    frame(60);
    check(!b.said("ready (game"), "not at once (a reload may bring a new one)");
    frame(300);
    check(b.said("ready (game"), "then the one that waited starts");
    clear();
    key(VK_F3);
    frame(15);
    check(b.draws > 0 && idle(a) && idle(c), "and its menu opens");

    printf("== the running copy hangs\n");
    load(0, argv[4]);
    frame(90);
    check(!a.said("ready (game"), "a new copy waits while it runs");
    b.frozen = true;
    frame(450);
    check(!a.said("ready (game"), "a long loading screen isn't a hang");
    frame(600);
    check(a.said("ready (game"), "a copy that never comes back is taken over from");
    b.frozen = false;
    clear();
    frame(30);
    clear();
    key(VK_F3);
    frame(15);
    check(a.draws > 0 && b.draws == 0, "and stays out of it if it does come back");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    fflush(stdout);
    _exit(g_fail ? 1 : 0);  // the fibers stand where they are
}
