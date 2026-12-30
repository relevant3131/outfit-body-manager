// Outfit & Body Manager - tests/hookchain: loads the built OutfitBodyManager.asi beside a stand-in ViceHook.dll (every
// export a stub that does nothing) and runs its pose hook's chaining with another mod's MinHook-style hook for real, in
// both orders (1.3.3, after Nate's crash: the nose edited after ViceHook's bone poses went in). Windows, x64.
#include <windows.h>
#include <cstdio>

int main(int argc, char** argv) {
    const char* asi = argc > 1 ? argv[1] : "OutfitBodyManager.asi";
    HMODULE m = LoadLibraryA(asi);
    if (!m) { printf("FAIL: couldn't load %s (error %lu)\n", asi, GetLastError()); return 2; }
    using Fn = int (*)(char*, int);
    auto fn = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, "OBM_HookChainSelfTest")));
    if (!fn) { printf("FAIL: no OBM_HookChainSelfTest export\n"); return 2; }
    char why[512] = {};
    const int r = fn(why, sizeof why);
    printf("%s: %s (%d)\n", r == 0 ? "ok" : "FAIL", why, r);
    if (r) return 1;
    // 2.0.0 beta 22: Snow at Your Feet's own way in front of the game's function, while another thread calls it
    auto snow = reinterpret_cast<Fn>(reinterpret_cast<void*>(GetProcAddress(m, "OBM_SnowSelfTest")));
    if (!snow) { printf("FAIL: no OBM_SnowSelfTest export\n"); return 2; }
    char text[512] = {};
    const int s = snow(text, sizeof text);
    printf("%s: %s (%d)\n", s == 0 ? "ok" : "FAIL", text, s);
    if (s) return 1;
    // 1.3.9: the plugin loaded a second time in the same game (Nate's log: by the launcher and by ViceHook): one copy runs
    if (argc < 3) return 0;
    using Runs = int (*)();
    HMODULE two = LoadLibraryA(argv[2]);
    if (!two || two == m) { printf("FAIL: couldn't load a second copy, %s (error %lu)\n", argv[2], GetLastError()); return 2; }
    auto runs1 = reinterpret_cast<Runs>(reinterpret_cast<void*>(GetProcAddress(m, "OBM_CopyRuns")));
    auto runs2 = reinterpret_cast<Runs>(reinterpret_cast<void*>(GetProcAddress(two, "OBM_CopyRuns")));
    if (!runs1 || !runs2) { printf("FAIL: no OBM_CopyRuns export\n"); return 2; }
    const bool one = runs1() == 1 && runs2() == 0;
    printf("%s: loaded twice: the first copy runs, the second waits\n", one ? "ok" : "FAIL");
    Sleep(500);  // its start-up thread is done (run.ps1 switches off what would wait for the game)
    FreeLibrary(m);
    const bool next = runs2() == 1;
    printf("%s: the first unloaded: the second may run\n", next ? "ok" : "FAIL");
    return one && next ? 0 : 1;
}
