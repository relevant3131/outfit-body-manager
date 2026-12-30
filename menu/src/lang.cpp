// SolaceVI 2.0.0 - the menu's languages: which there are, the one picked, and a text's translation as it's drawn.
#include "lang.h"

#include "lang_text.h"
#include "obm_engine.h"

#include <set>

namespace lang {
namespace {
constexpr int kFirstFile = 600;  // the language files inside the .asi: 600, 601 ... (languages.rc, written by the build)

std::vector<Language> g_all = {{"en", "English", true}};
struct Source { std::string code; int res; std::wstring path; };  // one built in, or one the player has in mods\...\languages
std::vector<Source> g_from;
int g_now = 0;
bool g_other = false;  // the language's own lettering is the second one
langtext::Book g_book;
std::unordered_map<std::string, std::string> g_seen;  // what was drawn before, as shown

std::wstring choicePath() { return util::dataDir() + L"language.txt"; }
std::wstring folder() { return util::dataDir() + L"languages\\"; }

std::string builtIn(int res) {
#if defined(_WIN32) && !defined(OBM_TEST)
    HMODULE me = nullptr;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(&init), &me);
    if (HRSRC r = me ? FindResourceW(me, MAKEINTRESOURCEW(res), MAKEINTRESOURCEW(10)) : nullptr)  // 10: RT_RCDATA
        if (HGLOBAL h = LoadResource(me, r))
            if (const void* p = LockResource(h)) return std::string(static_cast<const char*>(p), SizeofResource(me, r));
#else  // the menu's test: OBM_LANGUAGES has their paths, one a line
    const char* all = getenv("OBM_LANGUAGES");
    const std::vector<std::string> paths = util::split(all ? all : "", '\n');
    if (const size_t i = size_t(res - kFirstFile); i < paths.size() && !paths[i].empty())
        if (FILE* f = fopen(paths[i].c_str(), "rb")) {
            std::string out;
            char buf[4096];
            for (size_t n; (n = fread(buf, 1, sizeof buf, f)) > 0;) out.append(buf, n);
            fclose(f);
            return out;
        }
#endif
    return "";
}
std::string whole(const std::wstring& path) {
    std::string out;
    for (const std::string& l : util::readLines(path)) out += l + "\n";
    return out;
}
void found(const std::string& text, int res, const std::wstring& path) {
    const langtext::File f = langtext::read(text, true);
    const std::string code = util::lower(f.head("Language"));
    if (code.empty() || code == "en") return;
    if (std::none_of(g_all.begin(), g_all.end(), [&](const Language& l) { return l.code == code; })) {
        const std::string name = f.head("X-Name");
        g_all.push_back({code, name.empty() ? code : name, f.head("X-Checked") == "yes"});
    }
    g_from.push_back({code, res, path});
}
int indexOf(const std::string& code) {
    for (size_t i = 0; i < g_all.size(); ++i) if (g_all[i].code == code) return int(i);
    return -1;
}
int windowsLanguage() {  // "de-AT": German, where there's no Austrian; English where there's neither
#if defined(_WIN32) && !defined(OBM_TEST)
    wchar_t b[LOCALE_NAME_MAX_LENGTH] = {};
    if (!LCIDToLocaleName(MAKELCID(GetUserDefaultUILanguage(), SORT_DEFAULT), b, LOCALE_NAME_MAX_LENGTH, 0)) return 0;
    const std::string code = util::lower(util::toUtf8(b));
#else
    const char* b = getenv("OBM_WINDOWS_LANGUAGE");
    const std::string code = util::lower(b ? b : "en-US");
#endif
    const int whole = indexOf(code), part = indexOf(code.substr(0, code.find('-')));
    return whole >= 0 ? whole : std::max(0, part);
}
int picked() {
    const std::vector<std::string> l = util::readLines(choicePath());
    const int i = l.empty() ? -1 : indexOf(util::lower(util::trim(l[0])));
    return i >= 0 ? i : windowsLanguage();
}
void add(const std::string& code, const std::string& text) {
    std::vector<std::pair<int, std::string>> bad;
    const langtext::File f = langtext::read(text);
    g_book.add(f, &bad);
    bad.insert(bad.end(), f.wrong.begin(), f.wrong.end());
    if (f.head("X-Font") == "Onest") g_other = true;
    for (size_t i = 0; i < bad.size() && i < 10; ++i) util::log("language %s, line %d: %s (it shows in English)", code.c_str(), bad[i].first, bad[i].second.c_str());
    if (bad.size() > 10) util::log("language %s: %d more lines like that", code.c_str(), int(bad.size()) - 10);
}
void use(int index) {
    g_now = index, g_other = false;
    g_book.clear(), g_seen.clear();
    const std::string code = g_all[size_t(index)].code;
    for (const Source& s : g_from) if (s.code == code) add(code, s.res ? builtIn(s.res) : whole(s.path));  // the player's own file last: its lines win
    util::log("language: %s, %d texts", code.c_str(), int(g_book.size()));
}
}  // namespace

void init() {
    g_all.resize(1), g_from.clear();
    for (int res = kFirstFile;; ++res) {
        const std::string text = builtIn(res);
        if (text.empty()) break;
        found(text, res, L"");
    }
    WIN32_FIND_DATAW fd;
    const HANDLE h = FindFirstFileW((folder() + L"*.po").c_str(), &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do found(whole(folder() + fd.cFileName), 0, folder() + fd.cFileName); while (FindNextFileW(h, &fd));
        FindClose(h);
    }
    use(picked());
}
const std::vector<Language>& all() { return g_all; }
int current() { return g_now; }
void choose(int index) {
    if (index < 0 || index >= int(g_all.size())) return;
    util::writeFileSoon(choicePath(), g_all[size_t(index)].code + "\n");
    if (index != g_now) use(index);
}
void menuOpened() {
    const int i = picked();
    if (i != g_now) use(i);
}
std::string shown(const std::string& english) {
#ifdef OBM_TEST
    simAsked().insert(english);
#endif
    if (g_book.empty() || english.empty()) return english;
    const auto it = g_seen.find(english);
    if (it != g_seen.end()) return it->second;
    if (g_seen.size() > 8192) g_seen.clear();
    return g_seen[english] = g_book.find(english);
}
bool otherLetters(const std::string& text) {
    if (g_other) return true;
    for (const char c : text) if ((c & 0xFC) == 0xD0) return true;  // U+0400 .. U+04FF, two bytes that start with D0 .. D3
    return false;
}
bool ownName(const std::string& text) { return g_book.own && g_book.own(text); }
void setOwnNames(std::function<bool(const std::string&)> isOwn) { g_book.own = std::move(isOwn); }
#ifdef OBM_TEST
std::set<std::string>& simAsked() {
    static std::set<std::string> all;
    return all;
}
void simUse(const std::string& code, const std::string& file) {
    g_book.clear(), g_seen.clear(), g_other = false;
    if (!file.empty()) add(code, file);
}
bool simKnows(const std::string& english) {
    bool known = false;
    g_book.find(english, &known);
    return known;
}
#endif
}  // namespace lang
