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
constexpr int kResText = 401, kResBold = 402, kResBanner = 403, kResOther = 404, kResOtherBold = 405, kResSounds = 500;  // OutfitBodyManager.rc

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
typedef void (*GradientFn)(float, float, float, float, uint32_t, uint32_t, int, float, float);
typedef void (*BlurFn)(float, float, float, float, float, uint32_t);
typedef BOOL (*SeenFn)();
typedef int (*AudioPlayFn)(const wchar_t*, float, BOOL);
typedef BOOL (*AudioStopFn)(int);
template <typename F> F find(const char* name) {
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
bool g_done = false;
int g_font[2] = {-1, -1}, g_banner = -1;
int g_other[2] = {-1, -1};  // the lettering with the Russian letters
bool g_otherTried = false;
float g_bannerW = 0, g_bannerH = 0;
DrawPartFn g_part = nullptr;
GradientFn g_fade = nullptr;
BlurFn g_blur = nullptr;
SeenFn g_seen = nullptr;
int g_inFrame = -1;  // ViceHook.ini's in_frame as it was when the game started (what ViceHook goes by); -1: no such file to read
AudioPlayFn g_play = nullptr;
AudioStopFn g_stop = nullptr;
std::wstring g_file[kSoundCount];
int g_lastMove = -1, g_moveId = 0, g_fails = 0;
double g_moveAt = -10;
std::wstring hookIni() {  // beside ViceHook.dll
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    wchar_t buf[MAX_PATH] = {};
    const DWORD n = vh ? GetModuleFileNameW(vh, buf, MAX_PATH) : 0;
    if (!n || n >= MAX_PATH) return L"";
    const std::wstring path(buf, n);
    const size_t at = path.find_last_of(L"\\/");
    return at == std::wstring::npos ? L"" : path.substr(0, at + 1) + L"ViceHook.ini";
}
bool readAll(const std::wstring& path, std::string* out) {  // false: it's there and can't be read. No file: empty
    out->clear();
    HANDLE h = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (h == INVALID_HANDLE_VALUE) return GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES;
    char buf[8192];
    DWORD got = 0;
    bool ok = true;
    while ((ok = ReadFile(h, buf, sizeof buf, &got, nullptr) != 0) && got > 0 && out->size() < 1024 * 1024) out->append(buf, got);
    CloseHandle(h);
    return ok && out->size() < 1024 * 1024;
}
std::string bareLine(const std::string& text, size_t from, size_t* next) {  // the line at FROM without spaces around it
    const size_t e = text.find('\n', from);
    *next = e == std::string::npos ? text.size() : e + 1;
    return util::trim(text.substr(from, (e == std::string::npos ? text.size() : e) - from));
}
std::string iniGet(const std::string& text, const char* section, const char* key) {
    bool in = false;
    for (size_t at = 0, next; at < text.size(); at = next) {
        const std::string l = bareLine(text, at, &next);
        if (l.empty() || l[0] == ';') continue;
        if (l[0] == '[') { in = util::lower(l) == "[" + util::lower(section) + "]"; continue; }
        const size_t eq = l.find('=');
        if (in && eq != std::string::npos && util::lower(util::trim(l.substr(0, eq))) == util::lower(key)) return util::trim(l.substr(eq + 1));
    }
    return "";
}
}  // namespace

std::string iniWith(const std::string& text, const char* section, const char* key, const char* value, bool* ok) {
    // Text as Windows keeps it with two bytes a letter, or with a mark in front that hides its first section: left alone
    *ok = text.find('\0') == std::string::npos && text.compare(0, 2, "\xFF\xFE") != 0 && text.compare(0, 3, "\xEF\xBB\xBF") != 0;
    if (!*ok) return text;
    const std::string nl = text.find("\r\n") != std::string::npos || text.find('\n') == std::string::npos ? "\r\n" : "\n";
    const std::string line = std::string(key) + "=" + value;
    bool in = false;
    size_t after = std::string::npos;  // where the section's title line ends
    for (size_t at = 0, next; at < text.size(); at = next) {
        const std::string l = bareLine(text, at, &next);
        if (l.empty() || l[0] == ';') continue;
        if (l[0] == '[') {
            if (after != std::string::npos) in = false;  // Windows goes by the first section of a name
            else if ((in = util::lower(l) == "[" + util::lower(section) + "]")) after = next;
            continue;
        }
        const size_t eq = l.find('=');
        if (!in || eq == std::string::npos || util::lower(util::trim(l.substr(0, eq))) != util::lower(key)) continue;
        size_t end = next;
        while (end > at && (text[end - 1] == '\n' || text[end - 1] == '\r')) --end;
        return text.substr(0, at) + line + text.substr(end);
    }
    if (after != std::string::npos) return text.substr(0, after) + (text[after - 1] == '\n' ? "" : nl) + line + nl + text.substr(after);
    return text + (text.empty() || text.back() == '\n' ? "" : nl) + "[" + section + "]" + nl + line + nl;
}
Blur blurState() {
    if (!g_blur || g_inFrame < 0) return BLUR_NONE;
    if (g_inFrame > 0 && (!g_seen || g_seen())) return BLUR_ON;
    std::string text;  // (asked when Settings is made and the row pressed, not every frame)
    return readAll(hookIni(), &text) && atoi(iniGet(text, "overlay", "in_frame").c_str()) != 0 ? BLUR_RESTART : BLUR_OFF;
}
bool setInFrame(bool on, std::string* why) {
    const std::wstring path = hookIni();
    std::string text;
    if (path.empty() || !readAll(path, &text)) return *why = "ViceHook.ini couldn't be read", false;
    bool ok = false;
    const std::string now = iniWith(text, "overlay", "in_frame", on ? "1" : "0", &ok);
    if (!ok) return *why = "ViceHook.ini is saved in a way the menu won't touch", false;
    if (now == text) return true;
    // written beside it and put in its place in one go, so a half-written file is never there
    const std::wstring tmp = path + L".obm.tmp";
    HANDLE h = CreateFileW(tmp.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    DWORD wrote = 0;
    ok = h != INVALID_HANDLE_VALUE && WriteFile(h, now.data(), DWORD(now.size()), &wrote, nullptr) && wrote == now.size();
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok || !MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        DeleteFileW(tmp.c_str());
        return *why = "ViceHook.ini couldn't be written", false;
    }
    util::log("skin: ViceHook.ini [overlay] in_frame=%d, as the player asked in Settings (Blur the Game): from the next start", on ? 1 : 0);
    return true;
}
void blur(float x, float y, float w, float h, float strength) {
    if (g_blur && g_inFrame > 0) g_blur(x, y, w, h, strength, 0);
}
bool fade(float x, float y, float w, float h, uint32_t from, uint32_t to, bool across) {
    if (!g_fade) return false;
    g_fade(x, y, w, h, from, to, across ? 1 : 0, 0.f, 0.f);
    return true;
}

// A lettering's two weights, both or neither.
static void loadFonts(int* out, int res, int resBold, const char* file, const char* bold) {
    const auto make = find<CreateFontFn>("createFont");
    if (!make) return;
    const std::wstring a = put(res, file, util::toWide(file)), b = put(resBold, bold, util::toWide(bold));
    if (!a.empty()) out[0] = make(util::toUtf8(a).c_str(), 0, FALSE);
    if (!b.empty()) out[1] = make(util::toUtf8(b).c_str(), 0, FALSE);
    if (out[0] < 0 || out[1] < 0) out[0] = out[1] = -1;
}
void init() {
    if (g_done) return;
    g_done = true;
    loadFonts(g_font, kResText, kResBold, "FamiljenGrotesk-Medium.ttf", "FamiljenGrotesk-Bold.ttf");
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
    g_fade = find<GradientFn>("drawGradient"), g_blur = find<BlurFn>("drawBlur"), g_seen = find<SeenFn>("presentSeen");
    {
        std::string text;
        const std::wstring ini = hookIni();
        g_inFrame = ini.empty() || !readAll(ini, &text) ? -1 : atoi(iniGet(text, "overlay", "in_frame").c_str()) != 0;
        util::log("skin: fades %s, blur %s", g_fade ? "ok" : "as strips", !g_blur ? "not in this ViceHook" : g_inFrame > 0 ? "ready (in_frame=1)" : g_inFrame == 0 ? "off (in_frame=0)" : "off (no ViceHook.ini to read)");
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
int font(bool bold, bool other) {
    if (!other || g_font[0] < 0) return g_font[bold];
    if (!g_otherTried) {
        g_otherTried = true;
        loadFonts(g_other, kResOther, kResOtherBold, "Onest-Medium.ttf", "Onest-Bold.ttf");
        util::log("skin: the Russian letters %s", g_other[0] >= 0 ? "ok" : "as the standard lettering has them");
    }
    return g_other[bold];  // -1: Windows' own, which has them
}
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
#ifdef OBM_TEST
void simStart(int inFrame, bool fades) {
    static const GradientFn own = g_fade;
    g_inFrame = inFrame, g_fade = fades ? own : nullptr;
}
#endif
}  // namespace skin
