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
    return r == 0 ? 0 : 1;
}
