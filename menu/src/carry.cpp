// SolaceVI 2.0.0 beta 36 - the mod was called something else before, and so were its files: OutfitBodyManager.asi, the folder beside
// it with every save and setting, and one in %LOCALAPPDATA%. (Nate, 30 Dec: "anywhere its called outfitbodymanager it is now SolaceVI")
//
// What's in the old folders is copied into the new ones, and the old ones are left exactly as they are: they're the backup. The app
// (app/carry.py) and the installer (installer/carry_over.ps1) do the same in the same way, so any of them can be the first, or be
// stopped halfway, or run again:
//   - each file is copied under a name nothing reads, then renamed, so there's never half a save;
//   - carried_over.txt in the new folder lists what was brought. A file on it is never brought again, so a save deleted since stays
//     deleted; a save made later with the older version isn't on it, and comes over the next time;
//   - a file that's already in the new folder is never written over. Another save under the same file name gets a name of its own.
#include "svi_engine.h"
#include "carry.h"

#include <algorithm>
#include <set>
#include <vector>

namespace carry {
namespace {
constexpr const wchar_t* kOld = L"OutfitBodyManager";
constexpr const wchar_t* kList = L"carried_over.txt";
constexpr const wchar_t* kPart = L".carry.tmp";

bool dirThere(const std::wstring& p) {
    const DWORD a = GetFileAttributesW((!p.empty() && p.back() == L'\\' ? p.substr(0, p.size() - 1) : p).c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
bool fileThere(const std::wstring& p) {
    const DWORD a = GetFileAttributesW(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && !(a & FILE_ATTRIBUTE_DIRECTORY);
}
bool endsWith(const std::wstring& s, const wchar_t* e) {
    const std::wstring x = e;
    return s.size() >= x.size() && s.compare(s.size() - x.size(), x.size(), x) == 0;
}
// Every file under `dir`, by its path from there. Half-written ones, and the mark of a start that's under way, aren't anybody's.
void filesIn(const std::wstring& dir, const std::wstring& rel, std::vector<std::wstring>* out, int deep = 0) {
    WIN32_FIND_DATAW fd{};
    const HANDLE h = FindFirstFileW((dir + rel + L"*").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        const std::wstring n = fd.cFileName;
        if (n == L"." || n == L"..") continue;
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (deep < 6) filesIn(dir, rel + n + L"\\", out, deep + 1); }
        else if (!endsWith(n, L".tmp") && n != L"snow_feet.starting" && n != kList) out->push_back(rel + n);
    } while (FindNextFileW(h, &fd));
    FindClose(h);
}
bool sameText(const std::wstring& a, const std::wstring& b) {
    FILE* x = _wfopen(a.c_str(), L"rb");
    FILE* y = _wfopen(b.c_str(), L"rb");
    bool same = x && y;
    char p[4096], q[4096];
    while (same) {
        const size_t n = fread(p, 1, sizeof p, x), m = fread(q, 1, sizeof q, y);
        same = n == m && !memcmp(p, q, n);
        if (!n) break;
    }
    if (x) fclose(x);
    if (y) fclose(y);
    return same;
}
void makeDirsFor(const std::wstring& path) {
    for (size_t at = path.find(L'\\', 3); at != std::wstring::npos; at = path.find(L'\\', at + 1)) CreateDirectoryW(path.substr(0, at).c_str(), nullptr);
}
bool copyWhole(const std::wstring& from, const std::wstring& to) {
    const std::wstring part = to + kPart;
    if (CopyFileW(from.c_str(), part.c_str(), FALSE) && MoveFileW(part.c_str(), to.c_str())) return true;
    DeleteFileW(part.c_str());
    return fileThere(to) && sameText(from, to);  // the app was quicker
}
}  // namespace

std::wstring oldDir() { return util::moduleDir() + kOld + L"\\"; }
bool isOld(const std::wstring& folder) { return util::lower(util::toUtf8(folder)) == util::lower(util::toUtf8(kOld)); }
bool waiting() { return dirThere(oldDir()) && !fileThere(util::dataDir() + kList); }

Did folder(const std::wstring& from, const std::wstring& to) {
    Did did;
    if (!dirThere(from)) return did;
    std::set<std::string> had;
    bool done = false;
    for (const std::string& line : util::readLines(to + kList)) {
        if (line == "# done") done = true;
        else if (!line.empty() && line[0] != '#') had.insert(line);
    }
    did.first = !done;
    std::vector<std::wstring> files;
    filesIn(from, L"", &files);
    std::sort(files.begin(), files.end());
    const size_t before = had.size();
    for (const std::wstring& rel : files) {
        const std::string name = util::toUtf8(rel);
        const bool save = rel.rfind(L"library\\", 0) == 0;
        if (had.count(name) || (done && !save)) continue;  // brought before; later on only saves made with the older version since
        std::wstring dest = to + rel;
        makeDirsFor(dest);
        const size_t dot = dest.rfind(L'.');
        for (int n = 2; save && dot != std::wstring::npos && fileThere(dest) && !sameText(from + rel, dest); ++n)
            dest = to + rel.substr(0, dot - to.size()) + L"-" + std::to_wstring(n) + rel.substr(dot - to.size());
        if (!fileThere(dest)) {
            if (!copyWhole(from + rel, dest)) { ++did.failed; continue; }
            ++did.copied;
        }
        had.insert(name);
    }
    if (done && had.size() == before) return did;  // nothing new
    std::string text = "# SolaceVI: what was brought over from the folder the mod had under its old name. That folder is your backup.\n"
                       "# Leave this file here: without it, saves you deleted since would come back.\n";
    if (done || !did.failed) text += "# done\n";
    for (const std::string& h : had) text += h + "\n";
    makeDirsFor(to + kList);
    util::writeFile(to + kList, text);
    return did;
}

void everything() {
    const Did m = folder(oldDir(), util::dataDir());
    if (m.first && (m.copied || m.failed))
        util::log("carried over from %s: %d files, %d not (tried again at the next start). The old folder stays as it is, as a backup", util::toUtf8(oldDir()).c_str(), m.copied, m.failed);
    else if (m.copied) util::log("carried over: %d saves made with the older version since", m.copied);
    if (m.failed) util::notify("%d of your old saves and settings couldn't be copied over yet. Nothing is lost: they're still in the old folder. Restart the game to try again.", m.failed);
#ifdef _WIN32
    wchar_t base[MAX_PATH] = {};
    const DWORD n = GetEnvironmentVariableW(L"LOCALAPPDATA", base, MAX_PATH);
    if (n && n < MAX_PATH) folder(std::wstring(base) + L"\\" + kOld + L"\\", std::wstring(base) + L"\\SolaceVI\\");
#endif
}

// Asked for by name: a stand-in for ViceHook that lacks one (VISE's) must not keep the menu from loading.
template <class F> F hookFn(const char* name) {
    const HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    return vh ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(vh, name))) : nullptr;
}
bool oldMenuLoaded() {
    const std::wstring file = std::wstring(kOld) + L".asi";
    if (GetModuleHandleW(file.c_str())) return true;  // loaded where it is; ViceHook runs a copy, and lists it by its name
    const auto count = hookFn<int (*)()>("getPluginCount");
    const auto info = hookFn<int (*)(int, char*, int, uint32_t*)>("getPluginInfo");
    if (!count || !info) return false;
    const std::string name = util::lower(util::toUtf8(file));
    for (int i = 0, n = std::min(count(), 256); i < n; ++i) {
        char s[MAX_PATH] = {};
        uint32_t error = 0;
        if (info(i, s, int(sizeof s), &error) >= 0 && !error && util::lower(s) == name) return true;
    }
    return false;
}

void waitForOldMenu() {
    if (!oldMenuLoaded()) return;
    instance::release();  // the old one runs meanwhile, if it knows how to wait for another copy at all
    util::log("the menu under its old name, %s.asi, is loaded in this game too: SolaceVI does nothing until it's gone", util::toUtf8(kOld).c_str());
    const auto say = hookFn<void (*)(const char*)>("showNotification");
    for (int said = 0; oldMenuLoaded(); ++said) {
        if (say && said < 5)
            say("SolaceVI is off: your old menu is still in the game. Close the game, delete OutfitBodyManager.asi from your mods folder (or VISE's "
                "plugins folder), then start again. Your saves are safe.");
        WAIT(60000);
    }
    util::log("the old menu is gone: SolaceVI starts");
}
}  // namespace carry
