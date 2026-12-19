// Outfit & Body Manager - a Kerosene add-on (addon API 1.3).
//
// Named outfits and body types for Jason and Lucia: save what you wear, put any saved outfit or body type on, rename,
// replace and delete them, in game, with a controller, a keyboard or the mouse. Two ways in:
//   * the quick menu, a screen of its own over the game: F3, or RB + d-pad Down (both rebindable in Kerosene's
//     Settings > Hotkeys);
//   * a page in Kerosene's own menu: Main Menu > Addons > Outfit & Body Manager.
//
// Everything lives in one library the desktop app reads and writes too, so both always show the same:
//   mods\Kerosene\addons\flock.outfit-body-manager\library\outfits\<file>.json
//   mods\Kerosene\addons\flock.outfit-body-manager\library\bodies\<file>.json
// One file per item: {"type":"outfit","format":1,"name":..,"who":"jason"|"lucia","outfit":"<Kerosene's 1:1 list>",
// "created":<unix time>}, or {"type":"body",...,"shape":{<Kerosene's Body Shape as JSON>}}. A file's name never
// changes after it's made (renaming changes "name"), so the app and the game can't lose track of one.
//
// What is worn and the body shape are read and put on through Kerosene's services kerosene.wardrobe.current / .wear
// and kerosene.bodyshape.get / .set (Kerosene 0.14.1, or the build this tool ships until then).
#include "kerosene_addon.h"

#include <algorithm>
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <string>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#ifndef _CRT_SECURE_NO_WARNINGS
#define _CRT_SECURE_NO_WARNINGS
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#include <unistd.h>
#endif

#include "omversion.h"
#define OM_ID "flock.outfit-body-manager"
#define OM_NAME "Outfit & Body Manager"

namespace {
// Virtual-key codes (Windows' values; spelled out so the add-on also builds for Kerosene's Linux simulator)
enum : uint32_t {
    VK_BACK_ = 0x08, VK_TAB_ = 0x09, VK_RETURN_ = 0x0D, VK_ESCAPE_ = 0x1B, VK_LEFT_ = 0x25, VK_UP_ = 0x26, VK_RIGHT_ = 0x27,
    VK_DOWN_ = 0x28, VK_DELETE_ = 0x2E, VK_F2_ = 0x71, VK_F3_ = 0x72
};
const KeroseneApiV1* A = nullptr;
void* C = nullptr;

// ---- Small helpers -------------------------------------------------------------------------------------------------
std::string fmt(const char* f, ...) {
    char buf[1024];
    va_list ap;
    va_start(ap, f);
    vsnprintf(buf, sizeof buf, f, ap);
    va_end(ap);
    return buf;
}
void notify(const std::string& s) { A->notify(C, s.c_str()); }
void logInfo(const std::string& s) { A->log(C, KEROSENE_LOG_INFO, s.c_str()); }
std::string lower(std::string s) {
    for (char& c : s) c = char(tolower(static_cast<unsigned char>(c)));
    return s;
}
std::string quote(const std::string& s) {
    std::string out(s.size() * 6 + 3, '\0');
    const uint32_t n = A->json_quote(C, s.c_str(), &out[0], uint32_t(out.size()));
    out.resize(std::min<size_t>(n, out.size() - 1));
    return out;
}
// A JSON member as text (a string unescaped, an object as compact JSON); "" when it isn't there.
std::string jget(const std::string& json, const char* path, int* kind = nullptr) {
    static std::vector<char> buf(256 * 1024);
    buf[0] = 0;
    const int k = A->json_get(C, json.c_str(), path, buf.data(), uint32_t(buf.size()));
    if (kind) *kind = k;
    return k == KEROSENE_JSON_NONE ? std::string() : std::string(buf.data());
}
// A service of Kerosene's. *ok: it answered {"ok":true}. Returns the reply ("" when it isn't there at all).
std::string callService(const char* name, const std::string& args, bool* ok, std::string* why) {
    const char* reply = nullptr;
    const int32_t r = A->call(C, name, args.empty() ? nullptr : args.c_str(), &reply);
    const std::string text = reply ? reply : "null";
    *ok = r == KEROSENE_OK && jget(text, "ok") == "true";
    if (!*ok) *why = r == KEROSENE_NOT_FOUND ? "needs-kerosene" : jget(text, "error");
    return text;
}
std::string whoName(const std::string& who) { return who == "jason" ? "Jason" : who == "lucia" ? "Lucia" : "Anyone"; }
std::string dateText(long long t) {
    if (t <= 0) return "";
    time_t tt = time_t(t);
    char b[32];
    strftime(b, sizeof b, "%b %d, %Y", localtime(&tt));
    return b;
}
const char* kNeedsKerosene = "This needs the Kerosene build that comes with Outfit & Body Manager. Run update.bat in the tool's folder.";

// ---- Files (UTF-8 paths) -------------------------------------------------------------------------------------------
#ifdef _WIN32
std::wstring wide(const std::string& s) {
    std::wstring w(s.size() + 1, L'\0');
    const int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), int(s.size()), &w[0], int(w.size()));
    w.resize(n > 0 ? size_t(n) : 0);
    return w;
}
std::string narrow(const std::wstring& w) {
    std::string s(w.size() * 4 + 1, '\0');
    const int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), int(w.size()), &s[0], int(s.size()), nullptr, nullptr);
    s.resize(n > 0 ? size_t(n) : 0);
    return s;
}
#endif
const char kSep =
#ifdef _WIN32
    '\\';
#else
    '/';
#endif

bool makeDir(const std::string& d) {
#ifdef _WIN32
    return CreateDirectoryW(wide(d).c_str(), nullptr) || GetLastError() == ERROR_ALREADY_EXISTS;
#else
    return mkdir(d.c_str(), 0755) == 0 || access(d.c_str(), F_OK) == 0;
#endif
}
bool readFile(const std::string& path, std::string* out) {
#ifdef _WIN32
    FILE* f = _wfopen(wide(path).c_str(), L"rb");
#else
    FILE* f = fopen(path.c_str(), "rb");
#endif
    if (!f) return false;
    out->clear();
    char buf[16384];
    size_t n;
    while ((n = fread(buf, 1, sizeof buf, f)) > 0 && out->size() < 1024 * 1024) out->append(buf, n);
    fclose(f);
    return true;
}
// Written to a temporary file and moved over the old one, so the app never reads half a file.
bool writeFile(const std::string& path, const std::string& text) {
    const std::string tmp = path + ".tmp";
#ifdef _WIN32
    FILE* f = _wfopen(wide(tmp).c_str(), L"wb");
#else
    FILE* f = fopen(tmp.c_str(), "wb");
#endif
    if (!f) return false;
    const bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    if (fclose(f) != 0 || !ok) return false;
#ifdef _WIN32
    return MoveFileExW(wide(tmp).c_str(), wide(path).c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
#else
    return rename(tmp.c_str(), path.c_str()) == 0;
#endif
}
bool removeFile(const std::string& path) {
#ifdef _WIN32
    return DeleteFileW(wide(path).c_str()) != 0;
#else
    return unlink(path.c_str()) == 0;
#endif
}
struct FileStamp { std::string name; long long mtime; };
std::vector<FileStamp> listJson(const std::string& dir) {
    std::vector<FileStamp> out;
#ifdef _WIN32
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW(wide(dir + "*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        const long long t = (long long)(((unsigned long long)fd.ftLastWriteTime.dwHighDateTime << 32) | fd.ftLastWriteTime.dwLowDateTime);
        out.push_back({narrow(fd.cFileName), t ^ (long long)fd.nFileSizeLow});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
#else
    if (DIR* d = opendir(dir.c_str())) {
        while (dirent* e = readdir(d)) {
            const std::string n = e->d_name;
            if (n.size() < 6 || n.compare(n.size() - 5, 5, ".json") != 0) continue;
            struct stat st;
            if (stat((dir + n).c_str(), &st) == 0) out.push_back({n, (long long)st.st_mtime * 1000003LL ^ (long long)st.st_size});
        }
        closedir(d);
    }
#endif
    std::sort(out.begin(), out.end(), [](const FileStamp& a, const FileStamp& b) { return a.name < b.name; });
    return out;
}

// ---- The library -----------------------------------------------------------------------------------------------------
enum Kind { OUTFITS = 0, BODIES = 1 };
struct Entry {
    std::string file;   // its file name, never changed
    std::string name;   // what it's called
    std::string who;    // "jason", "lucia" ("" for a body type made for anyone)
    std::string data;   // the outfit list, or the shape's JSON
    long long created = 0;
};
std::string g_dir[2];              // the two folders, with a closing separator
std::vector<Entry> g_lib[2];
std::vector<FileStamp> g_seen[2];  // the folder as last read
int g_version = 0;                 // goes up every time the library changes (pages and the screen redraw)

const char* typeOf(int k) { return k == OUTFITS ? "outfit" : "body"; }
const char* thing(int k) { return k == OUTFITS ? "outfit" : "body type"; }

bool readEntry(int k, const std::string& file, Entry* e) {
    std::string text;
    if (!readFile(g_dir[k] + file, &text)) return false;
    if (jget(text, "type") != typeOf(k)) return false;
    e->file = file;
    e->name = jget(text, "name");
    e->who = jget(text, "who");
    e->created = atoll(jget(text, "created").c_str());
    int kind = 0;
    e->data = jget(text, k == OUTFITS ? "outfit" : "shape", &kind);
    if (e->name.empty() || e->data.empty()) return false;
    if (k == BODIES && kind != KEROSENE_JSON_OBJECT) return false;
    if (e->name.size() > 64) e->name.resize(64);
    return true;
}
// Read again when the folder changed (a new file, one changed or gone): from the app, or from this add-on.
bool rescan(int k, bool force = false) {
    std::vector<FileStamp> now = listJson(g_dir[k]);
    if (!force && now.size() == g_seen[k].size()) {
        bool same = true;
        for (size_t i = 0; i < now.size() && same; ++i) same = now[i].name == g_seen[k][i].name && now[i].mtime == g_seen[k][i].mtime;
        if (same) return false;
    }
    g_seen[k] = now;
    std::vector<Entry> lib;
    for (const FileStamp& f : now) {
        Entry e;
        if (readEntry(k, f.name, &e)) lib.push_back(e);
    }
    std::sort(lib.begin(), lib.end(), [](const Entry& a, const Entry& b) {
        const std::string x = lower(a.name), y = lower(b.name);
        return x != y ? x < y : a.file < b.file;
    });
    g_lib[k] = lib;
    ++g_version;
    return true;
}
bool rescanAll(bool force = false) {
    const bool a = rescan(OUTFITS, force), b = rescan(BODIES, force);
    return a || b;
}
std::string slugOf(const std::string& name) {
    std::string s;
    for (unsigned char c : name) {
        if (isalnum(c)) s += char(tolower(c));
        else if (!s.empty() && s.back() != '-') s += '-';
        if (s.size() >= 40) break;
    }
    while (!s.empty() && s.back() == '-') s.pop_back();
    return s.empty() ? "item" : s;
}
std::string newFile(int k, const std::string& name) {
    const std::string base = slugOf(name);
    for (int n = 1; n < 10000; ++n) {
        const std::string f = n == 1 ? base + ".json" : fmt("%s-%d.json", base.c_str(), n);
        std::string dummy;
        if (!readFile(g_dir[k] + f, &dummy)) return f;
    }
    return fmt("%s-%lld.json", base.c_str(), (long long)time(nullptr));
}
bool nameTaken(int k, const std::string& name, const std::string& exceptFile = "") {
    for (const Entry& e : g_lib[k])
        if (e.file != exceptFile && lower(e.name) == lower(name)) return true;
    return false;
}
std::string nextName(int k, const std::string& who) {
    const std::string base = k == OUTFITS ? whoName(who) + " Outfit" : whoName(who) + " Body";
    for (int n = 1;; ++n) {
        const std::string s = fmt("%s %d", base.c_str(), n);
        if (!nameTaken(k, s)) return s;
    }
}
std::string cleanName(std::string s) {
    std::string out;
    for (unsigned char c : s) if (c >= 0x20 && c != 0x7F) out += char(c);
    while (!out.empty() && out.back() == ' ') out.pop_back();
    while (!out.empty() && out.front() == ' ') out.erase(out.begin());
    if (out.size() > 48) out.resize(48);
    return out;
}
bool writeEntry(int k, const Entry& e) {
    std::string j = "{\n";
    j += "  \"type\": " + quote(typeOf(k)) + ",\n";
    j += "  \"format\": 1,\n";
    j += "  \"name\": " + quote(e.name) + ",\n";
    j += "  \"who\": " + quote(e.who) + ",\n";
    j += k == OUTFITS ? "  \"outfit\": " + quote(e.data) + ",\n" : "  \"shape\": " + e.data + ",\n";
    j += fmt("  \"created\": %lld,\n", e.created);
    j += "  \"saved_by\": \"game\"\n}\n";
    if (!writeFile(g_dir[k] + e.file, j)) return false;
    rescan(k, true);
    return true;
}

// ---- What the add-on does -------------------------------------------------------------------------------------------
std::string g_status;  // the quick menu's last line
std::string g_justSaved[2];  // the file of the item saved last (the quick menu selects it)
bool g_quickOpen = false;  // the quick menu shows the line itself: no corner message as well
void say(const std::string& s, bool toast = true) {
    g_status = s;
    if (toast && !g_quickOpen) notify(s);
}
void refused(const std::string& why, const char* what) {
    if (why == "needs-kerosene") say(kNeedsKerosene);
    else say(fmt("Couldn't %s: %s", what, why.empty() ? "Kerosene didn't say why" : why.c_str()));
}
// What the character wears (or their body) now, as an item. false: said why.
bool capture(int k, std::string* who, std::string* data) {
    bool ok;
    std::string why;
    const std::string r = callService(k == OUTFITS ? "kerosene.wardrobe.current" : "kerosene.bodyshape.get", "{}", &ok, &why);
    if (!ok) {
        refused(why, k == OUTFITS ? "read what you're wearing" : "read your body shape");
        return false;
    }
    if (k == OUTFITS) {
        *who = jget(r, "who");
        *data = jget(r, "outfit");
    } else {
        *data = jget(r, "shape");
        *who = jget(*data, "who");
    }
    return !data->empty();
}
bool saveNew(int k, std::string name) {
    std::string who, data;
    if (!capture(k, &who, &data)) return false;
    name = cleanName(name);
    if (name.empty()) name = nextName(k, who);
    if (nameTaken(k, name)) {
        say(fmt("There's already a %s called \"%s\". Pick another name.", thing(k), name.c_str()));
        return false;
    }
    Entry e;
    e.name = name, e.who = who, e.data = data, e.created = (long long)time(nullptr);
    e.file = newFile(k, name);
    if (!writeEntry(k, e)) {
        say("Couldn't write to the library folder (see ViceHook.log)");
        logInfo("couldn't write " + g_dir[k] + e.file);
        return false;
    }
    g_justSaved[k] = e.file;
    say(fmt("Saved %s \"%s\"", thing(k), name.c_str()));
    return true;
}
bool replaceWithCurrent(int k, const Entry& old) {
    std::string who, data;
    if (!capture(k, &who, &data)) return false;
    Entry e = old;
    e.who = who, e.data = data;
    if (!writeEntry(k, e)) return say("Couldn't write to the library folder"), false;
    say(fmt("\"%s\" now holds what you have on", e.name.c_str()));
    return true;
}
bool putOn(int k, const Entry& e) {
    bool ok;
    std::string why;
    if (k == OUTFITS) {
        callService("kerosene.wardrobe.wear", "{\"outfit\":" + quote(e.data) + ",\"name\":" + quote(e.name) + ",\"who\":" + quote(e.who) + "}", &ok, &why);
        if (!ok) return refused(why, "put it on"), false;
        g_status = fmt("Changing into \"%s\"...", e.name.c_str());  // Kerosene shows its own message
    } else {
        callService("kerosene.bodyshape.set", "{\"shape\":" + e.data + "}", &ok, &why);
        if (!ok) return refused(why, "apply it"), false;
        say(fmt("Body type \"%s\" applied", e.name.c_str()));
    }
    return true;
}
bool renameEntry(int k, const Entry& old, std::string name) {
    name = cleanName(name);
    if (name.empty() || name == old.name) return false;
    if (nameTaken(k, name, old.file)) return say(fmt("There's already a %s called \"%s\"", thing(k), name.c_str())), false;
    Entry e = old;
    e.name = name;
    if (!writeEntry(k, e)) return say("Couldn't write to the library folder"), false;
    say(fmt("Renamed to \"%s\"", name.c_str()));
    return true;
}
bool deleteEntry(int k, const Entry& e) {
    if (!removeFile(g_dir[k] + e.file)) return say("Couldn't delete the file"), false;
    rescan(k, true);
    say(fmt("Deleted \"%s\"", e.name.c_str()));
    return true;
}
const Entry* byFile(int k, const std::string& file) {
    for (const Entry& e : g_lib[k]) if (e.file == file) return &e;
    return nullptr;
}

// ---- The page in Kerosene's menu --------------------------------------------------------------------------------------
KeroMenu g_page = 0, g_manage[2] = {0, 0};
int g_pageVersion = -1;
KeroHotkey g_hk = 0;
std::string g_pendingDelete[2];  // a Delete row pressed once: pressed again (within the page) deletes
struct RowRef { int kind; std::string file; };
std::vector<RowRef*> g_refs;      // what the rows' callbacks point at (freed when the pages are built again)
RowRef* ref(int k, const std::string& file) {
    g_refs.push_back(new RowRef{k, file});
    return g_refs.back();
}
void onWear(void* u) {
    const RowRef* r = static_cast<RowRef*>(u);
    if (const Entry* e = byFile(r->kind, r->file)) putOn(r->kind, *e);
}
void onSaveNamed(void* u, const char* text) { saveNew(int(reinterpret_cast<intptr_t>(u)), text ? text : ""); }
void onRename(void* u, const char* text) {
    const RowRef* r = static_cast<RowRef*>(u);
    if (const Entry* e = byFile(r->kind, r->file)) renameEntry(r->kind, *e, text ? text : "");
}
void onReplace(void* u) {
    const RowRef* r = static_cast<RowRef*>(u);
    if (const Entry* e = byFile(r->kind, r->file)) replaceWithCurrent(r->kind, *e);
}
void onDelete(void* u) {
    const RowRef* r = static_cast<RowRef*>(u);
    const Entry* e = byFile(r->kind, r->file);
    if (!e) return;
    if (g_pendingDelete[r->kind] != r->file) {
        g_pendingDelete[r->kind] = r->file;
        notify(fmt("Press Delete again to delete \"%s\"", e->name.c_str()));
        return;
    }
    g_pendingDelete[r->kind].clear();
    deleteEntry(r->kind, *e);
}
void openQuick(void*);
void buildPages() {
    if (g_pageVersion == g_version) return;
    g_pageVersion = g_version;
    for (RowRef* r : g_refs) delete r;
    g_refs.clear();
    A->menu_clear(C, g_page);
    A->add_action(C, g_page, "Open Quick Menu", "The add-on's own screen over the game (F3, or RB + d-pad Down; change them in "
                  "Settings > Hotkeys).", openQuick, nullptr);
    if (g_hk) A->add_hotkey_row(C, g_page, g_hk);
    for (int k = 0; k < 2; ++k) {
        A->add_header(C, g_page, k == OUTFITS ? "Outfits" : "Body Types");
        A->add_text_input(C, g_page, k == OUTFITS ? "Save Current Outfit As..." : "Save Current Body As...",
                          k == OUTFITS ? "Save everything the character wears now, every piece exact, under a name."
                                       : "Save the character's whole body shape (Wardrobe > Body Shape) under a name.",
                          k == OUTFITS ? "Name this outfit:" : "Name this body type:", "", onSaveNamed,
                          reinterpret_cast<void*>(intptr_t(k)));
        for (const Entry& e : g_lib[k]) {
            const std::string desc = fmt("%s. %s%s", k == OUTFITS ? "Put this outfit on" : "Apply this body type",
                                         e.who.empty() ? "" : (whoName(e.who) + "'s").c_str(),
                                         e.created ? (", saved " + dateText(e.created)).c_str() : "");
            A->add_action(C, g_page, e.name.c_str(), desc.c_str(), onWear, ref(k, e.file));
        }
        if (g_lib[k].empty())
            A->add_info(C, g_page, k == OUTFITS ? "No saved outfits yet" : "No saved body types yet",
                        "Save one with the row above, the quick menu or the desktop app.", nullptr, nullptr);
        A->add_link(C, g_page, k == OUTFITS ? "Manage Outfits..." : "Manage Body Types...", "Rename, replace or delete.", g_manage[k]);

        A->menu_clear(C, g_manage[k]);
        for (const Entry& e : g_lib[k]) {
            A->add_header(C, g_manage[k], e.name.c_str());
            A->add_text_input(C, g_manage[k], "Rename", "A new name for it.", "New name:", e.name.c_str(), onRename, ref(k, e.file));
            A->add_action(C, g_manage[k], "Replace With What I Have On", k == OUTFITS ? "Save what the character wears now under this name."
                                                                                     : "Save the body shape now under this name.",
                          onReplace, ref(k, e.file));
            A->add_action(C, g_manage[k], "Delete", "Press twice. Deleted from the desktop app's library too.", onDelete, ref(k, e.file));
        }
        if (g_lib[k].empty()) A->add_info(C, g_manage[k], "Nothing saved yet", "", nullptr, nullptr);
    }
}

// ---- The quick menu: a screen of its own, for pad, keyboard and mouse -------------------------------------------------
KeroHud g_hud = 0;
bool g_open = false;
int g_tab = OUTFITS;
int g_sel = 0, g_top = 0;          // the selected row (0 is "Save current ...") and the first one shown
enum Mode { LIST, OPTIONS, CONFIRM, TYPING };
Mode g_mode = LIST;
int g_opt = 0;                     // the selected option in OPTIONS / CONFIRM
std::string g_typed;               // TYPING: the name so far
int g_typingFor = 0;               // 0: a new item's name, 1: a rename
double g_scanIn = 0;
int g_drawnVersion = -1;
float g_mouseX = -1, g_mouseY = -1;
bool g_mouseOver = false;

constexpr float W = 600, H = 820;  // the panel, units (1080 tall)
constexpr float ROW = 58, LIST_Y = 182, LIST_H = 480;
constexpr int VISIBLE = int(LIST_H / ROW);
const uint32_t C_PANEL = 0x0E1118F2, C_PANEL2 = 0x161B24F5, C_LINE = 0xFFFFFF1A, C_TEXT = 0xE8EBF2FF, C_DIM = 0x9AA3B5FF,
               C_MUTED = 0x6F788CFF, C_ACCENT = 0x5B8CFFFF, C_SEL = 0x2A3550FF, C_OK = 0x3ECF8EFF, C_DANGER = 0xEF5B5BFF,
               C_WARN = 0xF5A524FF;

int rowCount() { return int(g_lib[g_tab].size()) + 1; }
const Entry* selected() {
    const int i = g_sel - 1;
    return i >= 0 && i < int(g_lib[g_tab].size()) ? &g_lib[g_tab][size_t(i)] : nullptr;
}
std::vector<std::string> options() {
    if (g_tab == OUTFITS) return {"Wear", "Rename", "Replace With What I Have On", "Delete", "Cancel"};
    return {"Apply", "Rename", "Replace With My Body Now", "Delete", "Cancel"};
}
void redraw() { if (g_hud) A->hud_redraw(C, g_hud); }
void clampSel() {
    g_sel = std::max(0, std::min(g_sel, rowCount() - 1));
    if (g_sel < g_top) g_top = g_sel;
    if (g_sel >= g_top + VISIBLE) g_top = g_sel - VISIBLE + 1;
    g_top = std::max(0, std::min(g_top, std::max(0, rowCount() - VISIBLE)));
}
void setOpen(bool on) {
    if (on == g_open) return;
    g_open = g_quickOpen = on;
    g_mode = LIST;
    if (on) {
        rescanAll(true);
        clampSel();
        g_status.clear();
    }
    A->hud_set_visible(C, g_hud, on ? 1 : 0);
    redraw();
}
void openQuick(void*) { setOpen(true); }
// Select the item in that file on the tab shown (nothing when it's "" or gone).
void selectFile(const std::string& file) {
    if (file.empty()) return;
    for (size_t i = 0; i < g_lib[g_tab].size(); ++i)
        if (g_lib[g_tab][i].file == file) g_sel = int(i) + 1;
}
void startTyping(int forWhat, const std::string& initial) {
    g_mode = TYPING;
    g_typingFor = forWhat;
    g_typed = initial;
}
void activate() {  // A / Enter / click on the selected row
    if (g_sel == 0) return (void)saveNew(g_tab, "");
    if (const Entry* e = selected()) putOn(g_tab, *e);
}
void chooseOption() {
    const Entry* e = selected();
    if (!e) return (void)(g_mode = LIST);
    const Entry copy = *e;
    switch (g_opt) {
    case 0: g_mode = LIST; putOn(g_tab, copy); break;
    case 1: startTyping(1, copy.name); break;
    case 2: g_mode = LIST; replaceWithCurrent(g_tab, copy); break;
    case 3: g_mode = CONFIRM; g_opt = 1; break;  // "No" first: a stray press deletes nothing
    default: g_mode = LIST;
    }
}
void finishTyping(bool keep) {
    g_mode = LIST;
    if (!keep) return;
    if (g_typingFor == 0) {
        if (saveNew(g_tab, g_typed)) {
            selectFile(g_justSaved[g_tab]);
            g_justSaved[g_tab].clear();
        }
    } else if (const Entry* e = selected()) {
        const std::string file = e->file;
        renameEntry(g_tab, *e, g_typed);
        selectFile(file);
    }
    clampSel();
}

// Rows and buttons on the screen, in units, for the mouse.
struct Hit { float x, y, w, h; int what, index; };
enum { HIT_TAB, HIT_ROW, HIT_OPT, HIT_CLOSE };
std::vector<Hit> g_hits;
void hit(float x, float y, float w, float h, int what, int index) { g_hits.push_back({x, y, w, h, what, index}); }

void tickQuick(double dt) {
    if (!g_open) return;
    const uint32_t st = A->get_state(C);
    if (st & KEROSENE_STATE_MENU_OPEN) return setOpen(false);  // Kerosene's own menu took over
    A->input_capture(C, KEROSENE_CAPTURE_KEYBOARD | KEROSENE_CAPTURE_PAD | KEROSENE_CAPTURE_MOUSE);
    g_scanIn -= dt;
    if (g_scanIn <= 0) {
        g_scanIn = 1.0;
        const Entry* was = selected();
        const std::string file = was ? was->file : std::string();
        if (rescanAll()) {
            selectFile(file);  // the same item stays selected when the list changes around it
            clampSel();
        }
    }
    auto key = [](uint32_t vk) { return (A->key_state(C, vk) & (KEROSENE_INPUT_PRESSED | KEROSENE_INPUT_REPEATED)) != 0; };
    KeroPadStateV1 pad = {sizeof pad};
    if (A->pad_state(C, &pad) != KEROSENE_OK) pad.pressed = 0;
    static float stickWait = 0;
    int stick = 0;
    stickWait -= float(dt);
    if (pad.left_y > 0.6f || pad.left_y < -0.6f) {
        if (stickWait <= 0) stick = pad.left_y > 0 ? -1 : 1, stickWait = 0.16f;
    } else stickWait = 0;
    const auto pressed = [&](uint32_t b) { return (pad.pressed & b) != 0; };
    const bool up = key(VK_UP_) || pressed(KEROSENE_PAD_UP) || stick < 0, down = key(VK_DOWN_) || pressed(KEROSENE_PAD_DOWN) || stick > 0;
    const bool left = key(VK_LEFT_) || pressed(KEROSENE_PAD_LB) || pressed(KEROSENE_PAD_LEFT);
    const bool right = key(VK_RIGHT_) || key(VK_TAB_) || pressed(KEROSENE_PAD_RB) || pressed(KEROSENE_PAD_RIGHT);
    const bool ok = key(VK_RETURN_) || pressed(KEROSENE_PAD_A);
    const bool back = (A->key_state(C, VK_ESCAPE_) & KEROSENE_INPUT_PRESSED) || pressed(KEROSENE_PAD_B);
    KeroMouseStateV1 m = {sizeof m};
    bool click = false;
    float wheel = 0;
    g_mouseOver = false;
    float mxy[2];
    if (A->mouse_state(C, &m) == KEROSENE_OK && A->mouse_in_hud(C, g_hud, mxy) == 1) {
        g_mouseOver = true;
        if (mxy[0] != g_mouseX || mxy[1] != g_mouseY) redraw();
        g_mouseX = mxy[0], g_mouseY = mxy[1];
        click = (m.pressed & KEROSENE_MOUSE_LEFT) != 0;
        wheel = m.wheel;
    }
    const int before = g_sel;
    const Mode mode = g_mode;
    if (g_mode == TYPING) {
        char more[64];
        if (A->text_typed(C, more, sizeof more) && g_typed.size() + strlen(more) < 48) g_typed += more;
        if (key(VK_BACK_) && !g_typed.empty()) {
            size_t n = g_typed.size();
            while (n > 0 && (static_cast<unsigned char>(g_typed[n - 1]) & 0xC0) == 0x80) --n;
            g_typed.resize(n > 0 ? n - 1 : 0);
        }
        if (A->key_state(C, VK_RETURN_) & KEROSENE_INPUT_PRESSED || pressed(KEROSENE_PAD_A)) finishTyping(true);
        else if (back) finishTyping(false);
        redraw();
        return;
    }
    if (g_mode == OPTIONS || g_mode == CONFIRM) {
        const int n = g_mode == OPTIONS ? int(options().size()) : 2;
        if (up) g_opt = (g_opt + n - 1) % n;
        if (down) g_opt = (g_opt + 1) % n;
        bool chose = ok;
        for (const Hit& h : g_hits)
            if (h.what == HIT_OPT && g_mouseX >= h.x && g_mouseX < h.x + h.w && g_mouseY >= h.y && g_mouseY < h.y + h.h) {
                g_opt = h.index;  // the pointer picks the option; a click chooses it
                if (click) chose = true;
            }
        if (chose) {
            if (g_mode == OPTIONS) chooseOption();
            else {
                const Entry* e = selected();
                if (g_opt == 0 && e) { const Entry copy = *e; deleteEntry(g_tab, copy); }
                g_mode = LIST;
                clampSel();
            }
        } else if (back || pressed(KEROSENE_PAD_Y)) {
            g_mode = LIST;
        }
        redraw();
        return;
    }
    // the list
    if (up) g_sel = (g_sel + rowCount() - 1) % rowCount();
    if (down) g_sel = (g_sel + 1) % rowCount();
    if (left || right) {
        g_tab = 1 - g_tab;
        g_sel = 0, g_top = 0;
    }
    if (wheel != 0) g_top = std::max(0, std::min(g_top - int(wheel), std::max(0, rowCount() - VISIBLE)));
    if (back) return setOpen(false);
    if (ok) activate();
    if ((pressed(KEROSENE_PAD_X) || key('N')) && !(A->key_modifiers(C))) saveNew(g_tab, "");
    if (key(VK_F2_)) {
        if (g_sel == 0) startTyping(0, "");
        else if (const Entry* e = selected()) startTyping(1, e->name);
    }
    if (key(VK_DELETE_) && selected()) g_mode = CONFIRM, g_opt = 1;
    if (pressed(KEROSENE_PAD_Y) || (m.pressed & KEROSENE_MOUSE_RIGHT && g_mouseOver)) {
        if (g_sel == 0) startTyping(0, "");
        else if (selected()) g_mode = OPTIONS, g_opt = 0;
    }
    if (click) {
        for (const Hit& h : g_hits) {
            if (g_mouseX < h.x || g_mouseX >= h.x + h.w || g_mouseY < h.y || g_mouseY >= h.y + h.h) continue;
            if (h.what == HIT_TAB && h.index != g_tab) g_tab = h.index, g_sel = 0, g_top = 0;
            else if (h.what == HIT_ROW) {
                if (g_sel == h.index) activate();
                g_sel = h.index;
            } else if (h.what == HIT_CLOSE) return setOpen(false);
            break;
        }
    }
    if (!g_justSaved[g_tab].empty()) {
        selectFile(g_justSaved[g_tab]);
        g_justSaved[g_tab].clear();
    }
    clampSel();
    if (g_sel != before || g_mode != mode || g_drawnVersion != g_version || ok || left || right || wheel != 0 || click) redraw();
}

void text(float x, float y, const std::string& s, float size, uint32_t color, uint32_t flags = 0, float maxw = 0, KeroFont font = KEROSENE_FONT_DEFAULT) {
    KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(size, color);
    st.font = font;
    st.flags = flags | (maxw > 0 ? KEROSENE_TEXT_ELLIPSIS : 0);
    st.max_width = maxw;
    A->draw_text_ex(C, x, y, s.c_str(), &st);
}
void box(float x, float y, float w, float h, uint32_t fill, float radius, uint32_t border = 0) {
    KeroBoxStyleV1 b = {sizeof b};
    b.fill = fill, b.radius = radius, b.border = border, b.border_width = border ? 1.f : 0.f;
    A->draw_box(C, x, y, w, h, &b);
}
// The prompts at the bottom, in the labels of what the player last used (an Xbox or PlayStation pad, or the keyboard).
std::string prompts() {
    KeroPadStateV1 pad = {sizeof pad};
    const bool onPad = A->pad_state(C, &pad) == KEROSENE_OK && pad.in_use;
    const bool ps = pad.kind == KEROSENE_PAD_KIND_PLAYSTATION;
    const char *a = ps ? "Cross" : "A", *b = ps ? "Circle" : "B", *x = ps ? "Square" : "X", *y = ps ? "Triangle" : "Y";
    const char *lb = ps ? "L1" : "LB", *rb = ps ? "R1" : "RB";
    const char* verb = g_tab == OUTFITS ? "Wear" : "Apply";
    if (g_mode == TYPING) return onPad ? fmt("Type on the keyboard    %s Save    %s Cancel", a, b) : "Enter  Save      Esc  Cancel";
    if (g_mode == OPTIONS || g_mode == CONFIRM) return onPad ? fmt("%s Choose    %s Back", a, b) : "Enter  Choose      Esc  Back";
    if (onPad) return fmt("%s %s    %s Save new    %s Options    %s/%s Switch    %s Close", a, verb, x, y, lb, rb, b);
    return fmt("Enter %s    N Save new    F2 Rename    Del Delete    Tab Switch    Esc Close", verb);
}
void drawQuick(void*, const KeroHudFrameV1* f) {
    g_drawnVersion = g_version;
    g_hits.clear();
    const float w = f->width, h = f->height;
    KeroBoxStyleV1 panel = {sizeof panel};
    panel.fill = C_PANEL, panel.radius = 18, panel.border = C_LINE, panel.border_width = 1.f, panel.shadow = 0x00000090,
    panel.shadow_size = 24, panel.shadow_y = 6;
    A->draw_box(C, 0, 0, w, h, &panel);
    A->draw_rect(C, 0, 22, 4, 52, C_ACCENT);
    text(28, 26, "Outfit & Body Manager", 30, C_TEXT, 0, w - 120);
    text(28, 64, g_tab == OUTFITS ? "Save, wear and manage your outfits" : "Save, apply and manage body types", 17, C_DIM);
    // close button
    box(w - 64, 24, 40, 40, g_mouseOver && g_mouseX >= w - 64 && g_mouseY < 64 && g_mouseY >= 24 ? 0xFFFFFF22 : 0xFFFFFF0D, 10);
    text(w - 44, 44, "x", 22, C_DIM, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
    hit(w - 64, 24, 40, 40, HIT_CLOSE, 0);
    // tabs
    const char* tabs[2] = {"Outfits", "Body Types"};
    float tx = 28;
    for (int t = 0; t < 2; ++t) {
        const std::string label = fmt("%s  %d", tabs[t], int(g_lib[t].size()));
        KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(20, t == g_tab ? C_TEXT : C_MUTED);
        const float tw = A->measure_text(C, label.c_str(), &st, nullptr) + 32;
        box(tx, 112, tw, 44, t == g_tab ? C_SEL : 0xFFFFFF08, 12, t == g_tab ? 0x5B8CFF66 : 0);
        text(tx + tw / 2, 134, label, 20, t == g_tab ? C_TEXT : C_MUTED, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
        hit(tx, 112, tw, 44, HIT_TAB, t);
        tx += tw + 10;
    }
    // rows
    const std::vector<Entry>& lib = g_lib[g_tab];
    for (int i = g_top; i < std::min(rowCount(), g_top + VISIBLE); ++i) {
        const float y = LIST_Y + (i - g_top) * ROW;
        const bool sel = i == g_sel;
        const bool hover = g_mouseOver && g_mouseX >= 20 && g_mouseX < w - 20 && g_mouseY >= y && g_mouseY < y + ROW - 6;
        box(20, y, w - 40, ROW - 6, sel ? C_SEL : hover ? 0xFFFFFF0F : 0xFFFFFF05, 12, sel ? 0x5B8CFF80 : 0);
        hit(20, y, w - 40, ROW - 6, HIT_ROW, i);
        if (i == 0) {
            A->draw_circle(C, 50, y + (ROW - 6) / 2, 13, 0, C_ACCENT);
            text(50, y + (ROW - 6) / 2, "+", 22, 0xFFFFFFFF, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
            text(76, y + (ROW - 6) / 2, g_tab == OUTFITS ? "Save what I'm wearing" : "Save my body shape", 21, C_TEXT, KEROSENE_TEXT_MIDDLE);
            continue;
        }
        const Entry& e = lib[size_t(i - 1)];
        text(36, y + 9, e.name, 21, C_TEXT, 0, w - 220);
        text(36, y + 33, e.created ? dateText(e.created) : std::string(""), 14, C_MUTED);
        if (!e.who.empty()) {
            const std::string who = whoName(e.who);
            KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(14, C_DIM);
            const float bw = A->measure_text(C, who.c_str(), &st, nullptr) + 20;
            box(w - 40 - bw - 12, y + (ROW - 6) / 2 - 13, bw, 26, 0xFFFFFF10, 13);
            text(w - 40 - bw / 2 - 12, y + (ROW - 6) / 2, who, 14, C_DIM, KEROSENE_TEXT_CENTER | KEROSENE_TEXT_MIDDLE);
        }
    }
    if (lib.empty())
        text(w / 2, LIST_Y + ROW * 1.6f, g_tab == OUTFITS ? "No saved outfits yet" : "No saved body types yet", 18, C_MUTED, KEROSENE_TEXT_CENTER);
    if (rowCount() > VISIBLE) {  // scroll bar
        const float trackH = VISIBLE * ROW - 6, barH = std::max(40.f, trackH * VISIBLE / rowCount());
        const float barY = LIST_Y + (trackH - barH) * g_top / std::max(1, rowCount() - VISIBLE);
        box(w - 14, LIST_Y, 4, trackH, 0xFFFFFF0D, 2);
        box(w - 14, barY, 4, barH, 0xFFFFFF40, 2);
    }
    // status and prompts
    A->draw_rect(C, 20, h - 128, w - 40, 1, C_LINE);
    if (!g_status.empty()) {
        const bool bad = g_status.rfind("Couldn't", 0) == 0 || g_status.rfind("This needs", 0) == 0 || g_status.rfind("There's already", 0) == 0;
        KeroTextStyleV1 st = KEROSENE_TEXT_STYLE(16, bad ? C_WARN : C_OK);
        st.flags = KEROSENE_TEXT_WRAP, st.max_width = w - 56, st.max_lines = 2;
        A->draw_text_ex(C, 28, h - 114, g_status.c_str(), &st);
    }
    text(28, h - 46, prompts(), 15, C_DIM, 0, w - 56);

    // options, confirm, typing: a card over the list
    if (g_mode != LIST) {
        A->draw_rect(C, 0, 0, w, h, 0x00000080);
        const Entry* e = selected();
        const float cw = w - 80, cx = 40;
        if (g_mode == TYPING) {
            const float cy = 260, ch = 200;
            box(cx, cy, cw, ch, C_PANEL2, 16, C_LINE);
            text(cx + 24, cy + 22, g_typingFor == 0 ? (g_tab == OUTFITS ? "Name this outfit" : "Name this body type") : "Rename", 22, C_TEXT);
            box(cx + 24, cy + 70, cw - 48, 56, 0x0A0D12FF, 10, 0x5B8CFFAA);
            text(cx + 40, cy + 98, g_typed + "_", 22, C_TEXT, KEROSENE_TEXT_MIDDLE, cw - 80);
            text(cx + 24, cy + 150, g_typingFor == 0 && g_typed.empty() ? "Leave it empty for an automatic name" : "Up to 48 characters", 14, C_MUTED);
        } else {
            const std::vector<std::string> opts = g_mode == OPTIONS ? options() : std::vector<std::string>{"Delete", "Keep it"};
            const float cy = 200, ch = 96 + opts.size() * 54.f;
            box(cx, cy, cw, ch, C_PANEL2, 16, C_LINE);
            text(cx + 24, cy + 22, g_mode == CONFIRM ? fmt("Delete \"%s\"?", e ? e->name.c_str() : "") : (e ? e->name : std::string()), 22,
                 g_mode == CONFIRM ? C_DANGER : C_TEXT, 0, cw - 48);
            for (size_t i = 0; i < opts.size(); ++i) {
                const float y = cy + 72 + i * 54.f;
                const bool sel = int(i) == g_opt;
                box(cx + 16, y, cw - 32, 46, sel ? C_SEL : 0xFFFFFF06, 10, sel ? 0x5B8CFF80 : 0);
                const bool danger = opts[i] == "Delete";
                text(cx + 36, y + 23, opts[i], 19, danger ? C_DANGER : C_TEXT, KEROSENE_TEXT_MIDDLE);
                hit(cx + 16, y, cw - 32, 46, HIT_OPT, int(i));
            }
        }
    }
}

void onHotkey(void*, KeroHotkey, uint32_t event) {
    if (event == KEROSENE_HOTKEY_DOWN && g_mode != TYPING) setOpen(!g_open);
}
void onTick(void*, double dt) {
    tickQuick(dt);
    if (A->get_state(C) & KEROSENE_STATE_MENU_OPEN) {  // Kerosene's menu is open: keep our page up to date
        static double scan = 0;
        scan -= dt;
        if (scan <= 0) {
            scan = 1.5;
            rescanAll();
        }
        buildPages();
    }
}
void onMenuOpened(void*, const KeroEventV1*) {
    rescanAll();
    buildPages();
}
// The desktop app (or another plugin) can ask us to put something on: a named event with {"kind","file"}.
void onRequest(void*, const KeroEventV1* e) {
    const KeroNamedEventV1* n = static_cast<const KeroNamedEventV1*>(e->data);
    if (!n || strcmp(n->name, "outfitmanager.apply") != 0) return;
    rescanAll();
    const int k = jget(n->json, "kind") == "body" ? BODIES : OUTFITS;
    if (const Entry* x = byFile(k, jget(n->json, "file"))) putOn(k, *x);
}
}  // namespace

KEROSENE_ADDON_MANIFEST(OM_ID, OM_NAME, OM_VERSION, 3);

extern "C" {
KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_info(KeroseneAddonInfoV1* out) {
    out->abi_major = KEROSENE_ADDON_ABI_MAJOR;
    out->abi_minor = 3;
    snprintf(out->id, sizeof out->id, "%s", OM_ID);
    snprintf(out->name, sizeof out->name, "%s", OM_NAME);
    snprintf(out->version, sizeof out->version, "%s", OM_VERSION);
    return KEROSENE_OK;
}

KEROSENE_EXPORT int32_t KEROSENE_CALL kerosene_addon_init(const KeroseneApiV1* api) {
    if (api->abi_major != KEROSENE_ADDON_ABI_MAJOR || !KEROSENE_API_HAS(api, call)) return KEROSENE_UNSUPPORTED_ABI;
    A = api, C = api->context;
    char dir[1024];
    if (api->get_data_dir(C, dir, sizeof dir) != KEROSENE_OK) return KEROSENE_ERROR;
    std::string root = dir;
#ifndef _WIN32
    for (char& ch : root) if (ch == '\\') ch = '/';  // Kerosene's simulator gives Windows separators
#endif
    const std::string base = root + "library" + kSep;
    makeDir(base);
    g_dir[OUTFITS] = base + "outfits" + kSep;
    g_dir[BODIES] = base + "bodies" + kSep;
    makeDir(g_dir[OUTFITS]);
    makeDir(g_dir[BODIES]);
    rescanAll(true);

    g_page = api->menu_create(C, OM_NAME);
    g_manage[OUTFITS] = api->menu_create(C, "Manage Outfits");
    g_manage[BODIES] = api->menu_create(C, "Manage Body Types");

    KeroHotkeyDescV1 hk = {sizeof hk};
    hk.id = "quick-menu";
    hk.name = "Outfit & Body Manager";
    hk.description = "Opens and closes the quick menu: save, wear and manage outfits and body types.";
    hk.key = VK_F3_;
    hk.pad = KEROSENE_PAD_RB | KEROSENE_PAD_DOWN;
    hk.flags = KEROSENE_HOTKEY_KEEP_FROM_GAME;
    hk.callback = onHotkey;
    g_hk = api->register_hotkey(C, &hk);

    KeroHudDescV1 d = {sizeof d};
    d.id = "quick-menu";
    d.name = "Outfit & Body Manager";
    d.description = "The quick menu (F3). Move or resize it here.";
    d.width = W, d.height = H;
    d.anchor = KEROSENE_ANCHOR_RIGHT;  // clear of Kerosene's menu and its notifications (both on the left)
    d.x = -60, d.y = 0;
    d.redraw_hz = 30;
    d.flags = KEROSENE_HUD_HIDE_IN_MENU;
    d.draw = drawQuick;
    g_hud = api->hud_create(C, &d);
    api->hud_set_visible(C, g_hud, 0);

    api->register_tick(C, onTick, nullptr);
    api->subscribe(C, KEROSENE_EVENT_MENU_OPENED, onMenuOpened, nullptr);
    api->subscribe_named(C, "outfitmanager.apply", onRequest, nullptr);
    buildPages();

    KeroServiceInfoV1 si = {sizeof si};
    if (api->service_info(C, "kerosene.wardrobe.wear", &si) != KEROSENE_OK) {
        logInfo("Kerosene has no kerosene.wardrobe.* services: run update.bat to get the build that has them");
        g_status = kNeedsKerosene;
    }
    logInfo(fmt("%s %s ready: library in %s", OM_NAME, OM_VERSION, base.c_str()));
    return KEROSENE_OK;
}

KEROSENE_EXPORT void KEROSENE_CALL kerosene_addon_shutdown(void) {
    for (RowRef* r : g_refs) delete r;
    g_refs.clear();
    A = nullptr;
}
}
