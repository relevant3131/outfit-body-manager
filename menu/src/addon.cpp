// SolaceVI - add-ons: other mods' pages in this menu, drawn as the menu's own.
//
// An add-on is a mod (.asi) of its own. It finds the table below through a small named piece of memory and hands over its rows; what
// the player does waits in a queue until the add-on asks for it. The menu keeps copies and never calls an add-on, so a slow,
// broken or unloaded one can't stop a page here: its rows go grey. Nothing of an add-on goes through Undo, the saves or the
// game: what it does there is its own.
#include "addon.h"

#include "svi_engine.h"
#include "lang.h"
#include "omui.h"
#include "omversion.h"
#include "solacevi_addon.h"

#include <algorithm>
#include <deque>
#include <map>
#include <memory>
#include <mutex>
#include <set>

namespace addon {
#ifdef SVI_TEST
std::function<bool(std::string*)> simClipboard;
#endif
namespace {
constexpr size_t kAddons = 24, kPages = 32, kRows = 200, kEvents = 64, kText = 262144;
constexpr int kQuiet = 300;  // frames without a word from it (about five seconds): it isn't answering

struct Value { bool b = false; int i = 0; float f = 0; };  // what a row stands at: kept where it is while its page changes, so a switch slides on
struct Row {
    uint32_t kind = 0, flags = 0;
    std::string id, label, help, value, group, right;
    const char* icon = nullptr; const char* fmt = nullptr;
    std::vector<std::string> choices;
    int least = 0, most = 0, step = 1, scale = 1;
    Value* at = nullptr;
};
struct Page { std::string id, title; std::vector<Row> rows; std::map<std::string, std::unique_ptr<Value>> values; bool fresh = false; };
struct Addon {
    int number = 0;
    std::string id, name, version, author, help, text;
    const char* icon = nullptr;
    bool on = true;
    int quiet = 0;
    std::deque<std::pair<SolaceEvent, std::string>> events;
    std::vector<std::unique_ptr<Page>> pages;
};
std::vector<std::unique_ptr<Addon>> g_all, g_gone;  // g_gone: left, but the page on screen may still show it until the next frame
std::map<std::pair<std::string, std::string>, int> g_menus;  // an add-on's page -> its page in the menu: the same one again when it comes back
std::vector<std::pair<std::string, std::string>> g_wanted;    // pages to make, outside of any drawing
std::map<std::string, std::string> g_file;                    // addons.ini: id = 1 or 0 | name | version | author | 1: running in this game, or in the last one (0: not). The desktop app shows it
int g_page = -1, g_number = 0;
std::recursive_mutex g_lock;  // held for a copy, never while anything waits: a loader may run each mod's script on a thread of its own
#define ONE_AT_A_TIME std::lock_guard<std::recursive_mutex> one(g_lock)
// for add-ons that ask between two of our frames: how things stood at the last one
std::pair<std::string, std::string> g_shown;  // the page of an add-on's on the screen ("": none)
bool g_isOpen = false;
int g_who = 0;
std::pair<std::string, std::string> g_goTo;   // a page to open at the next frame

const char* keep(const std::string& s) {  // the menu's rows hold these by address
    static std::set<std::string> all;
    return s.empty() ? nullptr : all.insert(s).first->c_str();
}
std::string words(const char* s, size_t most, bool lines = false) {  // an add-on's text: cut to length, no control characters
    std::string o;
    for (size_t i = 0; s && s[i] && i < most * 4; ++i) {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        if (c >= 0x20 && c != 0x7F) o += char(c);
        else if (lines && c == '\n') o += '\n';
    }
    return util::utf8Len(o) > most ? util::utf8Prefix(o, most) : o;
}
bool goodId(const std::string& s) {
    return !s.empty() && s.size() < 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) { return (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'; });
}
Addon* of(int number) {
    for (auto& a : g_all) if (a->number == number) return a.get();
    return nullptr;
}
Addon* named(const std::string& id) {
    for (auto& a : g_all) if (a->id == id) return a.get();
    return nullptr;
}
Page* pageOf(Addon* a, const std::string& id) {
    if (a) for (auto& p : a->pages) if (p->id == id) return p.get();
    return nullptr;
}
int menuOf(const std::string& id, const std::string& page) {
    const auto it = g_menus.find({id, page});
    return it == g_menus.end() ? -1 : it->second;
}
std::pair<std::string, std::string> shownNow() {
    if (ui::isOpen()) for (const auto& m : g_menus) if (m.second == ui::currentMenu()) return m.first;
    return {};
}

// ---- What's switched off ------------------------------------------------------------------------------------------------
std::wstring file() { return util::dataDir() + L"addons.ini"; }
void write() {
    util::Ini ini;
    for (const auto& f : g_file) ini.set(f.first, f.second);
    ini.saveSoon(file(), "# SolaceVI: the add-ons seen, 1 on or 0 off (Add-ons in the menu and in the desktop app)\n");
}
void note(const Addon& a, bool runs = true) {
    auto plain = [](std::string s) { std::replace(s.begin(), s.end(), '|', '/'); return s; };
    const std::string line = std::string(a.on ? "1" : "0") + "|" + plain(a.name) + "|" + plain(a.version) + "|" + plain(a.author) + (runs ? "|1" : "|0");
    std::string& was = g_file[a.id];
    if (was != line) was = line, write();
}

// ---- What the player did ------------------------------------------------------------------------------------------------
void send(const std::string& id, const std::string& page, const std::string& row, uint32_t what, int number = 0, const std::string& text = "") {
    ONE_AT_A_TIME;
    Addon* a = named(id);
    if (!a || a->quiet > kQuiet) return;
    if (a->events.size() >= kEvents) a->events.pop_front();
    SolaceEvent e{};
    e.size = sizeof e, e.what = what, e.number = number, e.text_bytes = uint32_t(text.size());
    snprintf(e.page, sizeof e.page, "%s", page.c_str()), snprintf(e.row, sizeof e.row, "%s", row.c_str());
    a->events.emplace_back(e, text);
}
struct Paste { std::string id, page, row; int tries; };
std::vector<Paste> g_pastes;    // what the player copied, wanted by these: another program may have it open for a moment, so it's asked for again
constexpr int kPasteTries = 60;  // frames, about a second
bool clipboard(std::string* t) {  // false: another program has it
#ifdef SVI_TEST
    return !simClipboard || simClipboard(t);
#else
    if (!OpenClipboard(nullptr)) return false;
    if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
        if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h))) *t = util::toUtf8(w), GlobalUnlock(h);
    CloseClipboard();
    return true;
#endif
}
std::string pasted(std::string t) {
    t.erase(std::remove_if(t.begin(), t.end(), [](unsigned char c) { return c < 0x20 && c != '\n' && c != '\t'; }), t.end());
    if (t.size() > kText) {
        size_t n = kText;
        while (n && (static_cast<unsigned char>(t[n]) & 0xC0) == 0x80) --n;  // not in the middle of a letter
        t.resize(n);
    }
    return t;
}

// ---- The pages ----------------------------------------------------------------------------------------------------------
void addRow(ui::Menu& m, const std::string& id, const std::string& page, const Row& r, bool dead) {
    if (!r.group.empty()) m.section(r.group);
    auto say = [id, page, row = r.id](uint32_t what, int number = 0, const std::string& text = "") { send(id, page, row, what, number, text); };
    Value* const v = r.at;
    switch (r.kind) {
    case SOLACE_BUTTON: m.action(r.label, r.help, [say] { say(SOLACE_PRESSED); }).val([t = r.value] { return t; }); break;
    case SOLACE_SWITCH: m.toggle(r.label, &v->b, r.help, [say, v] { say(SOLACE_CHANGED, v->b); }); break;
    case SOLACE_SLIDER: {
        const float k = 1.f / float(r.scale);
        m.real(r.label, &v->f, float(r.least) * k, float(r.most) * k, float(r.step) * k, r.fmt, r.help, [say, v, s = r.scale] { say(SOLACE_CHANGED, int(std::lround(v->f * float(s)))); });
        break;
    }
    case SOLACE_CHOICE: m.list(r.label, &v->i, r.choices, r.help, [say, v] { say(SOLACE_CHANGED, v->i); }).keyNames(); break;
    case SOLACE_TEXT:
        m.action(r.label, r.help, [say, label = r.label, now = r.value, most = r.most] {
            omui::askLong(label, now, most, [say](const std::string& t, bool whole) { say(whole ? SOLACE_PASTED : SOLACE_TYPED, 0, whole ? pasted(t) : t); });
        }).val([t = r.value] { return t; });
        break;
    case SOLACE_PASTE: m.action(r.label, r.help, [id, page, row = r.id] { ONE_AT_A_TIME; g_pastes.push_back({id, page, row, kPasteTries}); }).val([t = r.value] { return t; }); break;
    case SOLACE_PAGE: m.link(r.label, menuOf(id, r.id), r.help).val([t = r.value] { return t; }); break;
    default: m.info(r.label, r.help, [t = r.value] { return t; }); break;
    }
    ui::Item& it = m.items.back();
    it.key = r.id, it.asWritten = true, it.remember = false;
    it.icon = r.icon ? r.icon : r.kind == SOLACE_PAGE ? "list" : r.kind == SOLACE_INFO ? "info" : "";
    if (!r.right.empty()) m.right([say] { say(SOLACE_RIGHT); }, r.right);
    if (dead || (r.flags & SOLACE_GREY) || (r.kind == SOLACE_PAGE && it.target < 0)) m.na();
}
void onSwitch(const std::string& id) {
    ONE_AT_A_TIME;
    Addon* a = named(id);
    if (!a) return;
    note(*a), send(id, "", "", a->on ? SOLACE_ON : SOLACE_OFF);
    ui::refresh();
}
void build(ui::Menu& m, const std::string& id, const std::string& page) {
    ONE_AT_A_TIME;
    Addon* a = named(id);
    Page* p = pageOf(a, page);
    if (!p) return void(m.info("Not Running", "This add-on isn't there any more. Start the game again to bring it back."));
    p->fresh = false;
    for (auto v = p->values.begin(); v != p->values.end();)  // of rows that went: nothing on the screen shows them any more
        std::any_of(p->rows.begin(), p->rows.end(), [&v](const Row& r) { return r.at == v->second.get(); }) ? ++v : v = p->values.erase(v);
    m.title = p->title, m.asWritten = true;
    const bool main = a->pages.front().get() == p, dead = a->quiet > kQuiet;
    if (dead) m.info("Not Answering", "This add-on stopped. The menu is fine. Start the game again, and tell whoever made the add-on."), m.items.back().icon = "warn";
    else if (!a->on) m.info("Switched Off", "Switch it on below to use it.");
    if (a->on || dead) for (const Row& r : p->rows) addRow(m, id, page, r, dead);
    if (!main) return;
    m.section("This add-on");
    m.toggle("Use This Add-on", &a->on, "Off: it stays in your mods folder and does nothing.", [id] { onSwitch(id); }).noSave();
    m.items.back().icon = "check";
    if (dead) m.na();
    m.info("Version", a->help, [v = a->version] { return v; });
    if (!a->author.empty()) m.info("Made By", "SolaceVI didn't make this one unless it says so. Get add-ons only from people you trust.", [w = a->author] { return w; }), m.items.back().icon = "star";
}
void list(ui::Menu& m) {
    ONE_AT_A_TIME;
    if (g_all.empty()) {
        m.info("No Add-ons Yet", "Add-ons are mods that show up here. Get one in the SolaceVI app, or put one in your mods folder, and start the game again.");
        m.items.back().icon = "puzzle";
    }
    for (const auto& a : g_all) {
        const int to = a->pages.empty() ? -1 : menuOf(a->id, a->pages.front()->id);
        m.link(a->name, to, a->help);
        ui::Item& it = m.items.back();
        it.key = a->id, it.asWritten = true, it.icon = a->icon ? a->icon : "puzzle";
        it.sub = a->version + (a->author.empty() ? "" : "  -  " + a->author);
        m.val([on = a->on, dead = a->quiet > kQuiet] { return std::string(dead ? "Not answering" : on ? "" : "Off"); });
        if (to < 0) m.na();
    }
    m.section("Get more");
    m.info("In the SolaceVI App", "On your PC: open it and press Add-ons. It puts them in your game, updates them and takes them out again.");
    m.items.back().icon = "plus";
    m.info("On Our Discord", "discord.gg/kd5SGZCt8M. Get add-ons only from people you trust: each one is a mod that runs in your game.");
    m.items.back().icon = "group";
}
void refreshKeeping() {  // the page anew, still on the row you were on
    const int sel = ui::selected();
    const ui::Menu& m = ui::get(ui::currentMenu());
    const std::string key = sel >= 0 && sel < int(m.items.size()) ? m.items[size_t(sel)].key : "";
    ui::refresh();
    for (size_t i = 0; i < m.items.size(); ++i) if (!key.empty() && m.items[i].key == key) return ui::select(int(i));
}

// ---- What an add-on calls -----------------------------------------------------------------------------------------------
template <class T> bool take(const T* from, T* to, size_t least) {  // a struct of an older or newer version: what both know of it
    if (!from || from->size < least || from->size > 4096) return false;
    memset(to, 0, sizeof *to), memcpy(to, from, std::min<size_t>(from->size, sizeof *to));
    return true;
}
void SOLACE_CALL leave(int32_t me) {
    ONE_AT_A_TIME;
    for (size_t i = 0; i < g_all.size(); ++i)
        if (g_all[i]->number == me) return note(*g_all[i], false), g_gone.push_back(std::move(g_all[i])), void(g_all.erase(g_all.begin() + long(i)));
}
int32_t SOLACE_CALL join(const SolaceAddon* given) {
    ONE_AT_A_TIME;
    SolaceAddon g;
    if (!take(given, &g, sizeof(SolaceAddon))) return SOLACE_BAD;
    auto a = std::make_unique<Addon>();
    a->id = words(g.id, 64), a->name = words(g.name, 40), a->version = words(g.version, 24), a->author = words(g.author, 40), a->help = words(g.help, 200), a->icon = keep(words(g.icon, 24));
    if (!goodId(a->id) || a->name.empty()) return SOLACE_BAD;
    if (Addon* other = named(a->id)) {
        if (other->quiet <= kQuiet) {
            static std::set<std::string> told;  // it asks again every few seconds, in case the other one stopped
            if (told.insert(a->id).second) util::log("add-on %s: another one with this id is running already", a->id.c_str());
            return SOLACE_SAME_ID;
        }
        leave(other->number);  // that one stopped: this is it again
    }
    if (g_all.size() >= kAddons) return SOLACE_FULL;
    const auto f = g_file.find(a->id);
    a->on = f == g_file.end() || f->second.compare(0, 1, "0") != 0;
    a->number = ++g_number;
    util::log("add-on %s: %s %s by %s%s", a->id.c_str(), a->name.c_str(), a->version.c_str(), a->author.c_str(), a->on ? "" : ", switched off");
    note(*a);
    const int n = a->number;
    g_all.push_back(std::move(a));
    std::sort(g_all.begin(), g_all.end(), [](const auto& x, const auto& y) { return util::lower(x->name) < util::lower(y->name); });
    return n;
}
int32_t SOLACE_CALL page(int32_t me, const char* id, const char* title, const SolaceRow* rows, int32_t count) {
    ONE_AT_A_TIME;
    Addon* a = of(me);
    if (!a) return SOLACE_NOT_YOURS;
    const std::string pid = words(id, 64);
    if (!goodId(pid) || count < 0 || (count && (!rows || rows->size < sizeof(SolaceRow)))) return SOLACE_BAD;
    if (size_t(count) > kRows || (!pageOf(a, pid) && a->pages.size() >= kPages)) return SOLACE_FULL;
    std::vector<Row> made;
    std::vector<int> numbers;
    std::set<std::string> ids;
    const char* at = reinterpret_cast<const char*>(rows);
    for (int i = 0; i < count; ++i, at += rows->size) {
        SolaceRow g;
        if (!take(reinterpret_cast<const SolaceRow*>(at), &g, sizeof(SolaceRow))) return SOLACE_BAD;
        Row r;
        r.kind = g.kind, r.flags = g.flags, r.id = words(g.id, 63), r.label = words(g.label, 80), r.help = words(g.help, 300), r.value = words(g.value, 200);
        r.group = words(g.group, 40), r.right = words(g.right, 24), r.icon = keep(words(g.icon, 24));
        if (r.kind < SOLACE_BUTTON || r.kind > SOLACE_INFO || r.label.empty()) return SOLACE_BAD;
        if (r.id.empty() && r.kind != SOLACE_INFO) return SOLACE_BAD;
        if (!r.id.empty() && !ids.insert(r.id).second) return util::log("add-on %s: two rows are called %s on %s", a->id.c_str(), r.id.c_str(), pid.c_str()), SOLACE_BAD;
        if (r.kind == SOLACE_CHOICE) {
            r.choices = util::split(words(g.choices, 4000, true), '\n');
            if (r.choices.empty() || r.choices.size() > 200) return SOLACE_BAD;
        }
        if (r.kind == SOLACE_SLIDER) {
            if (g.most <= g.least || g.step <= 0 || g.decimals < 0 || g.decimals > 3) return SOLACE_BAD;
            for (int d = 0; d < g.decimals; ++d) r.scale *= 10;
            std::string unit;
            for (char c : words(g.unit, 12)) unit += c == '%' ? "%%" : std::string(1, c);
            r.fmt = keep(util::fmt("%%.%df", g.decimals) + unit);
        }
        r.least = g.least, r.most = r.kind == SOLACE_TEXT ? std::max(1, std::min(1000, g.most > 0 ? int(g.most) : 200)) : g.most, r.step = std::max(1, int(g.step));
        made.push_back(std::move(r)), numbers.push_back(g.number);
    }
    // all of it is fine: only now does anything change
    Page* p = pageOf(a, pid);
    if (!p) a->pages.push_back(std::make_unique<Page>()), p = a->pages.back().get(), p->id = pid;
    for (size_t i = 0; i < made.size(); ++i) {
        Row& r = made[i];
        std::unique_ptr<Value>& v = p->values[r.id];
        if (!v) v = std::make_unique<Value>();
        const int n = numbers[i];
        v->b = n != 0, v->i = std::max(0, std::min(n, int(r.choices.size()) - 1)), v->f = float(std::max(r.least, std::min(r.most, n))) / float(r.scale);
        r.at = v.get();
    }
    p->rows = std::move(made), p->title = words(title, 40), p->fresh = true;
    if (p->title.empty()) p->title = a->name;
    if (menuOf(a->id, pid) < 0) g_wanted.emplace_back(a->id, pid);
    return 0;
}
int32_t SOLACE_CALL event(int32_t me, SolaceEvent* out) {
    ONE_AT_A_TIME;
    Addon* a = of(me);
    if (!a) return SOLACE_NOT_YOURS;
    if (a->quiet > kQuiet) {  // it was only slow: its rows can be used again
        for (auto& p : a->pages) p->fresh = true;
        note(*a);
    }
    a->quiet = 0;
    if (!out || out->size < sizeof(SolaceEvent)) return SOLACE_BAD;
    if (a->events.empty()) return 0;
    *out = a->events.front().first, a->text = std::move(a->events.front().second);
    a->events.pop_front();
    return 1;
}
int32_t SOLACE_CALL text(int32_t me, char* out, int32_t cap) {
    ONE_AT_A_TIME;
    Addon* a = of(me);
    if (!a) return SOLACE_NOT_YOURS;
    if (out && cap > 0) {
        const size_t n = std::min(a->text.size(), size_t(cap) - 1);
        memcpy(out, a->text.data(), n), out[n] = 0;
    }
    return int32_t(a->text.size());
}
int32_t SOLACE_CALL message(int32_t me, const char* t) {
    ONE_AT_A_TIME;
    Addon* a = of(me);
    if (!a) return SOLACE_NOT_YOURS;
    const std::string w = words(t, 200);
    if (w.empty()) return SOLACE_BAD;
    util::notify("%s: %s", a->name.c_str(), w.c_str());
    return 0;
}
int32_t SOLACE_CALL open(int32_t me, const char* id) {
    ONE_AT_A_TIME;
    Addon* a = of(me);
    if (!a) return SOLACE_NOT_YOURS;
    const std::string to = words(id, 64);
    if (g_shown.first != a->id || !pageOf(a, to)) return SOLACE_BAD;  // never over a page of the menu's, or somebody else's
    g_goTo = {a->id, to};
    return 0;
}
int32_t SOLACE_CALL state(int32_t me, SolaceState* out) {
    ONE_AT_A_TIME;
    Addon* a = of(me);
    if (!a) return SOLACE_NOT_YOURS;
    if (!out || out->size < sizeof(SolaceState)) return SOLACE_BAD;
    out->on = a->on, out->menu_open = g_isOpen, out->shown = g_shown.first == a->id, out->who = g_who;
    snprintf(out->language, sizeof out->language, "%s", lang::all()[size_t(lang::current())].code.c_str());
    snprintf(out->menu_version, sizeof out->menu_version, "%s", OM_VERSION);
    return 0;
}
const SolaceApi kApi = {sizeof(SolaceApi), SOLACE_ADDON_VERSION, join, leave, page, event, text, message, open, state};
}  // namespace

int page() {
    if (g_page < 0) g_page = ui::create("Add-ons", "addons"), ui::get(g_page).rebuild = list;
    return g_page;
}
int count() { return int(g_all.size()); }
void switches() {
    ONE_AT_A_TIME;
    util::Ini ini;
    ini.load(file());
    for (const auto& kv : ini.kv) {
        Addon* a = named(kv.first);
        const bool on = kv.second.compare(0, 1, "0") != 0;
        std::string& f = g_file[kv.first];
        f.empty() ? f = kv.second : f.replace(0, 1, on ? "1" : "0");  // whether it's running, we know better than the file
        if (a && a->on != on) a->on = on, send(a->id, "", "", on ? SOLACE_ON : SOLACE_OFF);
    }
}
#ifdef SVI_TEST
void testUp() { if (SolaceBoard* b = solace_board()) b->api = &kApi; }
#endif
void tick(double) {
    ONE_AT_A_TIME;
    static bool up = false;
    if (!up) {
        up = true;
        switches();
        for (auto& f : g_file) if (f.second.size() > 2 && f.second.compare(f.second.size() - 2, 2, "|1") == 0) f.second.back() = '0', write();  // the last game's: nothing has joined this one yet
        if (SolaceBoard* b = solace_board()) b->api = &kApi;  // from here on add-ons find us, whichever was loaded first
        else util::log("add-ons: no shared memory to be had, so none can join");
    }
    for (const auto& w : g_wanted)
        if (menuOf(w.first, w.second) < 0) {
            const int id = ui::create("", "addon_page");
            g_menus[w] = id;
            ui::get(id).remember = false;
            ui::get(id).rebuild = [w](ui::Menu& m) { build(m, w.first, w.second); };
        }
    const bool made = !g_wanted.empty();
    g_wanted.clear();
    for (auto& a : g_all) {
        if (++a->quiet != kQuiet + 1) continue;
        util::log("add-on %s: no word from it for %d frames, its rows are grey now", a->id.c_str(), kQuiet);
        a->events.clear(), note(*a, false);
        if (shownNow().first == a->id) refreshKeeping();
    }
    for (size_t i = 0; i < g_pastes.size();) {
        Paste& p = g_pastes[i];
        std::string t;
        if (!clipboard(&t) && --p.tries > 0) { ++i; continue; }
        send(p.id, p.page, p.row, SOLACE_PASTED, 0, pasted(t));
        g_pastes.erase(g_pastes.begin() + long(i));
    }
    if (!g_goTo.first.empty()) {  // still on a page of its own?
        const int to = menuOf(g_goTo.first, g_goTo.second);
        if (to >= 0 && shownNow().first == g_goTo.first && !omui::backTo(to)) ui::push(to);
        g_goTo = {};
    }
    const std::pair<std::string, std::string> now = shownNow();
    if (!now.first.empty() && now != g_shown) send(now.first, now.second, "", SOLACE_OPENED);
    const int w = game::lead();
    g_shown = now, g_isOpen = ui::isOpen(), g_who = w == 1 ? 1 : w == 0 ? 2 : 0;
    static bool onList = false;
    const bool list = g_isOpen && ui::currentMenu() == g_page;
    if (list && !onList) switches();  // the desktop app may have changed one meanwhile
    onList = list;
    static size_t had = 0;
    const bool home = had != g_all.size() && g_isOpen && ui::get(ui::currentMenu()).image.compare(0, 4, "home") == 0;  // its tile comes or goes
    const Page* p = now.first.empty() ? nullptr : pageOf(named(now.first), now.second);
    if ((!now.first.empty() && (!p || p->fresh)) || (list && (made || had != g_all.size())) || home) refreshKeeping();
    had = g_all.size();
    g_gone.clear();
}
void shutdown() {
    if (SolaceBoard* b = solace_board()) if (b->api == &kApi) b->api = nullptr;
}
}  // namespace addon
