// Outfit & Body Manager 2.0.0 beta 2 - the new menu's own lettering, picture and sounds.
//
// They are inside the .asi (OutfitBodyManager.rc) and written once to <mods>\OutfitBodyManager\look, because ViceHook reads
// fonts, pictures and sounds from files. Every ViceHook call here is looked up by name: a ViceHook or a runner that hasn't
// got one leaves the menu with the standard lettering, a plain banner, or silent, and says so in the log once.
#include "obm_engine.h"
#include "skin.h"

#include <cmath>

namespace skin {
namespace {
const char* const kSounds[] = {"move1", "move2", "move3", "move4", "click", "select", "back", "saved", "nope", "open"};
constexpr int kSoundCount = int(sizeof kSounds / sizeof kSounds[0]);
constexpr int kResText = 401, kResBold = 402, kResBanner = 403, kResSounds = 500;  // OutfitBodyManager.rc

std::string asset(int res, const char* file) {
    std::string out;
#if defined(_WIN32) && !defined(OBM_TEST)
    (void)file;
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&init), &me);
    if (HRSRC r = me ? FindResourceW(me, MAKEINTRESOURCEW(res), MAKEINTRESOURCEW(10)) : nullptr)  // 10: RT_RCDATA
        if (HGLOBAL h = LoadResource(me, r))
            if (const void* p = LockResource(h)) out.assign(static_cast<const char*>(p), SizeofResource(me, r));
#else  // the menu's test: from menu/assets
    (void)res;
    if (const char* dir = getenv("OBM_ASSETS"))
        if (FILE* f = fopen((std::string(dir) + "/" + file).c_str(), "rb")) {
            char buf[4096];
            for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) out.append(buf, n);
            fclose(f);
        }
#endif
    return out;
}
bool same(const std::wstring& path, const std::string& want) {
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return false;
    std::string have(want.size() + 1, '\0');
    DWORD got = 0;
    const bool ok = ReadFile(h, &have[0], DWORD(have.size()), &got, nullptr) && got == want.size() && have.compare(0, got, want) == 0;
    CloseHandle(h);
    return ok;
}
// The file's path, once it's there as it should be ("": it isn't).
std::wstring put(int res, const char* file, const std::wstring& name) {
    const std::string data = asset(res, file);
    if (data.empty()) return L"";
    const std::wstring dir = util::dataDir() + L"look\\", path = dir + name;
    if (same(path, data)) return path;
    CreateDirectoryW(dir.c_str(), nullptr);
    HANDLE h = CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return L"";
    DWORD wrote = 0;
    const bool ok = WriteFile(h, data.data(), DWORD(data.size()), &wrote, nullptr) && wrote == data.size();
    CloseHandle(h);
    return ok ? path : L"";
}

typedef int (*CreateFontFn)(const char*, int, BOOL);
typedef int (*CreateTextureFn)(const char*);
typedef BOOL (*ImageInfoFn)(int, int*, int*, int*, int*);
typedef void (*DrawPartFn)(int, float, float, float, float, float, float, float, float, float);
typedef int (*AudioPlayFn)(const wchar_t*, float, BOOL);
typedef BOOL (*AudioStopFn)(int);
template <typename F> F find(const char* name) {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
bool g_done = false;
int g_font[2] = {-1, -1}, g_banner = -1;
float g_bannerW = 0, g_bannerH = 0;
DrawPartFn g_part = nullptr;
AudioPlayFn g_play = nullptr;
AudioStopFn g_stop = nullptr;
std::wstring g_file[kSoundCount];
int g_lastMove = -1, g_moveId = 0, g_fails = 0;
double g_moveAt = -10;
}  // namespace

void init() {
    if (g_done) return;
    g_done = true;
    if (const auto make = find<CreateFontFn>("createFont")) {
        const std::wstring a = put(kResText, "FamiljenGrotesk-Medium.ttf", L"FamiljenGrotesk-Medium.ttf"), b = put(kResBold, "FamiljenGrotesk-Bold.ttf", L"FamiljenGrotesk-Bold.ttf");
        if (!a.empty()) g_font[0] = make(util::toUtf8(a).c_str(), 0, FALSE);
        if (!b.empty()) g_font[1] = make(util::toUtf8(b).c_str(), 0, FALSE);
        if (g_font[0] < 0 || g_font[1] < 0) g_font[0] = g_font[1] = -1;  // both or neither
    }
    g_part = find<DrawPartFn>("drawImagePart");
    const auto tex = find<CreateTextureFn>("createTexture");
    const auto info = find<ImageInfoFn>("getImageInfo");
    if (g_part && tex && info) {
        const std::wstring p = put(kResBanner, "banner.jpg", L"banner.jpg");
        int w = 0, h = 0;
        if (!p.empty()) g_banner = tex(util::toUtf8(p).c_str());
        if (g_banner >= 0 && info(g_banner, &w, &h, nullptr, nullptr) && w > 0 && h > 0) g_bannerW = float(w), g_bannerH = float(h);
        else g_banner = -1;
    }
    g_play = find<AudioPlayFn>("audioPlay"), g_stop = find<AudioStopFn>("audioStop");
    int sounds = 0;
    for (int i = 0; i < kSoundCount && g_play; ++i) {
        const std::string name = std::string(kSounds[i]) + ".wav";
        g_file[i] = put(kResSounds + i, ("sounds/" + name).c_str(), util::toWide(name));
        sounds += !g_file[i].empty();
    }
    util::log("skin: lettering %s, banner %s, %d sounds%s", g_font[0] >= 0 ? "ok" : "standard", g_banner >= 0 ? "ok" : "none", sounds,
              g_play ? "" : " (this ViceHook can't play any)");
}
int font(bool bold) { return g_font[bold ? 1 : 0]; }
bool bannerSize(float* w, float* h) {
    if (g_banner < 0) return false;
    *w = g_bannerW, *h = g_bannerH;
    return true;
}
void drawBanner(float sx, float sy, float sw, float sh, float x, float y, float w, float h, float alpha) {
    if (g_banner >= 0 && g_part) g_part(g_banner, sx, sy, sw, sh, x, y, w, h, alpha);
}

void play(Sound s, int volume, bool held) {
    if (s == S_NONE || volume <= 0 || !g_play || g_fails >= 3) return;
    int i = -1;
    // The files are 4.32 times as loud as they were made (menu/assets/source/README.md): at 50 they sound as made, 100 is all there is
    float vol = std::pow(float(std::min(100, volume)) / 100.f, 2.111f);
    if (s == S_MOVE) {
        const double now = util::now();
        if (now - g_moveAt < (held ? 0.115 : 0.03)) return;  // held down: every other row, never a pile of them
        g_moveAt = now;
        i = rand() % 4;
        if (i == g_lastMove) i = (i + 1 + rand() % 3) % 4;  // never the same one twice
        g_lastMove = i;
        if (held) vol *= 0.7f;
        if (g_moveId > 0 && g_stop) g_stop(g_moveId);
    } else {
        const char* name = s == S_BACK ? "back" : s == S_CLICK ? "click" : s == S_SELECT ? "select" : s == S_OPEN ? "open" : s == S_NOPE ? "nope" : "saved";
        for (int k = 0; k < kSoundCount; ++k) if (std::string(kSounds[k]) == name) i = k;
    }
    const std::wstring& file = g_file[i];
    if (file.empty()) return;
    const int id = g_play(file.c_str(), vol, FALSE);
    if (id > 0) g_fails = 0;
    else if (++g_fails == 3) util::log("skin: the sounds don't start here: none are tried again this time");
    if (s == S_MOVE) g_moveId = id;
}
}  // namespace skin
