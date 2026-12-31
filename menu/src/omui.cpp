// SolaceVI - the menu: this tool's own implementation of the ui:: page API (engine/src/core.h).
//
// The engine's pages (wardrobe, Body Shape, Restore Character) add rows to pages with ui::Menu's builder calls, push and
// pop pages, ask for a typed name and post notifications. Everything else is ours: the panel's look (a dark glass card
// with one accent colour), the input (keyboard, mouse, Xbox and PlayStation pads), the open key (F3) and pad combo
// (R3 + d-pad Left), the text box, the yes / no card and the notifications. Drawn with ViceHook's overlay; no
// SolaceVI.asi involved.
#include "svi_engine.h"
#include "lang.h"
#include "director.h"
#include "emotes.h"
#include "faces.h"
#include "library.h"
#include "newmenu.h"
#include "omui.h"
#include "omversion.h"

#include <cmath>
#include <deque>
#include <map>
#include <mutex>
#include <unordered_map>

#ifndef XINPUT_GAMEPAD_DPAD_UP
#define XINPUT_GAMEPAD_DPAD_UP 0x0001
#define XINPUT_GAMEPAD_DPAD_DOWN 0x0002
#define XINPUT_GAMEPAD_DPAD_LEFT 0x0004
#define XINPUT_GAMEPAD_DPAD_RIGHT 0x0008
#define XINPUT_GAMEPAD_START 0x0010
#define XINPUT_GAMEPAD_BACK 0x0020
#define XINPUT_GAMEPAD_LEFT_THUMB 0x0040
#define XINPUT_GAMEPAD_RIGHT_THUMB 0x0080
#define XINPUT_GAMEPAD_LEFT_SHOULDER 0x0100
#define XINPUT_GAMEPAD_RIGHT_SHOULDER 0x0200
#define XINPUT_GAMEPAD_A 0x1000
#define XINPUT_GAMEPAD_B 0x2000
#define XINPUT_GAMEPAD_X 0x4000
#define XINPUT_GAMEPAD_Y 0x8000
#endif

// ======================================================================================================================
//  The page API (ui::Menu and friends) the engine builds its pages with
// ======================================================================================================================
namespace omui { int aliasOf(int page); }
namespace ui {
Settings settings;

namespace {
std::deque<Menu> g_menus;  // a deque: a Menu& stays valid while pages are added
std::vector<std::string> g_images;  // each page's image name (its key, as the engine names pages)
Menu g_dummy;              // what get() gives for an id that isn't a page (never drawn)
struct Frame {
    int id = 0;
    int sel = 0, top = 0;
};
std::vector<Frame> g_stack;
bool g_open = false;
int g_rebuilding = 0;

Item& add(Menu& m, Type t, std::string label, std::string desc) {
    Item it;
    it.type = t;
    it.key = label;
    it.label = std::move(label);
    it.desc = std::move(desc);
    it.section = std::move(m.nextSection), it.sectionNote = std::move(m.nextNote);
    m.nextSection.clear(), m.nextNote.clear();
    m.items.push_back(std::move(it));
    return m.items.back();
}
Item* last(Menu& m) { return m.items.empty() ? nullptr : &m.items.back(); }
void runRebuild(Menu& m) {
    if (!m.rebuild) return omui::groupRows(m);  // made once (Weather)
    if (g_rebuilding > 4) return;
    ++g_rebuilding;
    m.items.clear();
    m.nextSection.clear(), m.nextNote.clear();
    auto fn = m.rebuild;  // a rebuild may replace it
    fn(m);
    omui::groupRows(m);
    --g_rebuilding;
}
}  // namespace

Menu& Menu::action(std::string label, std::string desc, std::function<void()> fn) {
    add(*this, Type::Action, std::move(label), std::move(desc)).fn = std::move(fn);
    return *this;
}
Menu& Menu::toggle(std::string label, bool* v, std::string desc, std::function<void()> onChange) {
    Item& it = add(*this, Type::Toggle, std::move(label), std::move(desc));
    it.b = v, it.fn = std::move(onChange);
    return *this;
}
Menu& Menu::integer(std::string label, int* v, int mn, int mx, int step, const char* fmt, std::string desc,
                    std::function<void()> onChange) {
    Item& it = add(*this, Type::Int, std::move(label), std::move(desc));
    it.i = v, it.imin = mn, it.imax = mx, it.istep = std::max(1, step), it.fmt = fmt, it.fn = std::move(onChange);
    return *this;
}
Menu& Menu::real(std::string label, float* v, float mn, float mx, float step, const char* fmt, std::string desc,
                 std::function<void()> onChange) {
    Item& it = add(*this, Type::Float, std::move(label), std::move(desc));
    it.f = v, it.fmin = mn, it.fmax = mx, it.fstep = step > 0 ? step : 0.1f, it.fmt = fmt, it.fn = std::move(onChange);
    return *this;
}
Menu& Menu::list(std::string label, int* idx, std::vector<std::string> opts, std::string desc, std::function<void()> onChange) {
    Item& it = add(*this, Type::List, std::move(label), std::move(desc));
    it.i = idx, it.opts = std::move(opts), it.fn = std::move(onChange);
    return *this;
}
Menu& Menu::link(std::string label, int target, std::string desc, std::function<void()> before) {
    Item& it = add(*this, Type::Link, std::move(label), std::move(desc));
    it.target = target, it.fn = std::move(before);
    return *this;
}
Menu& Menu::info(std::string label, std::string desc, std::function<std::string()> value) {
    add(*this, Type::Info, std::move(label), std::move(desc)).value = std::move(value);
    return *this;
}
Menu& Menu::exp() { if (Item* it = last(*this)) it->badge = Badge::Exp; return *this; }
Menu& Menu::testing() { if (Item* it = last(*this)) it->badge = Badge::Test; return *this; }
Menu& Menu::na() { if (Item* it = last(*this)) it->badge = Badge::NA; return *this; }
Menu& Menu::val(std::function<std::string()> v) { if (Item* it = last(*this)) it->value = std::move(v); return *this; }
Menu& Menu::right(std::function<void()> fn, std::string hint) {
    if (Item* it = last(*this)) it->onRight = std::move(fn), it->rightHint = std::move(hint);
    return *this;
}
Menu& Menu::noWrap() { if (Item* it = last(*this)) it->wrap = false; return *this; }
Menu& Menu::onEnter(std::function<void()> fn) { if (Item* it = last(*this)) it->enter = std::move(fn); return *this; }
Menu& Menu::noSave() { if (Item* it = last(*this)) it->remember = false; return *this; }
Menu& Menu::quietRestore() { if (Item* it = last(*this)) it->quiet = true; return *this; }
Menu& Menu::written() { if (Item* it = last(*this)) it->asWritten = true; return *this; }
Menu& Menu::keyNames() { if (Item* it = last(*this)) it->rawOpts = true; return *this; }
Menu& Menu::saveAs(std::string key) { if (Item* it = last(*this)) it->key = std::move(key); return *this; }
Menu& Menu::markNew(const char* version) { if (Item* it = last(*this)) it->newIn = version; return *this; }
Menu& Menu::rememberUnder(const char* page) { if (Item* it = last(*this)) it->rememberAs = page; return *this; }
Menu& Menu::thing(const char* kind, std::string id) {
    if (Item* it = last(*this)) it->thing = std::make_shared<Thing>(Thing{kind ? kind : "", std::move(id)});
    return *this;
}
Menu& Menu::swatch(std::function<uint32_t()> colour) { if (Item* it = last(*this)) it->swatch = std::move(colour); return *this; }

Menu& Menu::tile(int span, float tall, const char* icon, std::string sub) {
    if (Item* it = last(*this)) it->span = span, it->tall = tall, it->icon = icon, it->sub = std::move(sub);
    return *this;
}
Menu& Menu::section(std::string title, std::string note) {
    nextSection = std::move(title), nextNote = std::move(note);
    return *this;
}
void arrange(Menu& m, const std::vector<Group>& groups, const char* rest, size_t from) {
    if (from >= m.items.size()) return;
    std::vector<Item> in(std::make_move_iterator(m.items.begin() + long(from)), std::make_move_iterator(m.items.end())), out;
    m.items.resize(from);
    std::vector<char> used(in.size(), 0);
    int bars = 0;
    auto take = [&](size_t i, bool& first, const std::string& title, const std::string& note) {
        used[i] = 1;
        in[i].section = first ? title : std::string(), in[i].sectionNote = first ? note : std::string();
        bars += first && !title.empty();
        first = false;
        out.push_back(std::move(in[i]));
    };
    for (const Group& g : groups) {
        bool first = true;
        for (const std::string& want : g.rows)
            for (size_t i = 0; i < in.size(); ++i) {
                if (used[i]) continue;
                const std::string& k = in[i].key;
                if (!want.empty() && want.back() == '*' ? k.compare(0, want.size() - 1, want, 0, want.size() - 1) == 0 : k == want) take(i, first, g.title, g.note);
            }
    }
    bool first = true;
    for (size_t i = 0; i < in.size(); ++i)
        if (!used[i]) take(i, first, rest ? rest : "", "");
    if (bars < 2 && !from)
        for (Item& it : out) it.section.clear(), it.sectionNote.clear();
    for (Item& it : out) m.items.push_back(std::move(it));
}

int create(const char* title, const char* image) {
    g_menus.emplace_back();
    g_menus.back().title = title ? title : "";
    g_menus.back().image = image ? image : "";
    g_images.push_back(image ? image : "");
    return int(g_menus.size()) - 1;
}
Menu& get(int id) {
    if (id < 0 || id >= int(g_menus.size())) {
        g_dummy = Menu();
        return g_dummy;
    }
    return g_menus[size_t(id)];
}
int menuCount() { return int(g_menus.size()); }
int currentMenu() { return g_stack.empty() ? -1 : g_stack.back().id; }
bool isOpen() { return g_open; }
void push(int id) {
    id = omui::aliasOf(id);
    if (id < 0 || id >= int(g_menus.size())) return;
    runRebuild(g_menus[size_t(id)]);
    g_stack.push_back(Frame{id, 0, 0});
}
void pop() {
    if (g_stack.size() > 1) {
        g_stack.pop_back();
        refresh();  // what's on the page below may have changed (a piece put on, an outfit saved)
    } else {
        close();
    }
}
void refresh() {
    if (g_stack.empty()) return;
    Menu& m = get(g_stack.back().id);
    runRebuild(m);
    Frame& f = g_stack.back();
    f.sel = std::max(0, std::min(f.sel, int(m.items.size()) - 1));
}
void rebuildMenu(int id) { if (id >= 0 && id < int(g_menus.size())) runRebuild(g_menus[size_t(id)]); }
int selected() { return g_stack.empty() ? -1 : g_stack.back().sel; }
void select(int index) {
    if (g_stack.empty()) return;
    g_stack.back().sel = std::max(0, std::min(index, int(get(g_stack.back().id).items.size()) - 1));
}
std::string pageName(int id) {
    const Menu& m = get(id);
    return m.image.empty() ? m.title : m.image;
}
void open();
void close();
}  // namespace ui

// ======================================================================================================================
//  Our menu: settings, input, drawing
// ======================================================================================================================
namespace omui {
namespace {
Look g_look;
Keys g_keys;
void (*g_onAction)() = nullptr;  // 1.2.0 (setOnAction)
void (*g_undo)() = nullptr;  // 1.2.0: what Undo's key, combo and X do (setUndo)
int g_home = 0;
std::string g_brand = "SOLACEVI";

// ---- The window ------------------------------------------------------------------------------------------------------
float g_winW = 1920.f, g_winH = 1080.f;
HWND g_gameWnd = nullptr;
double g_wndAt = -10.0;
void updateWindow(double now) {
    if (now - g_wndAt < 1.0 && g_gameWnd && IsWindow(g_gameWnd)) {
        RECT rc;
        if (GetClientRect(g_gameWnd, &rc) && rc.right - rc.left > 64 && rc.bottom - rc.top > 64)
            g_winW = float(rc.right - rc.left), g_winH = float(rc.bottom - rc.top);
        return;
    }
    g_wndAt = now;
    struct Best { HWND h; long area; } best{nullptr, 0};
    EnumWindows([](HWND h, LPARAM lp) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(h, &pid);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(h)) return TRUE;
        wchar_t cls[64] = {};
        GetClassNameW(h, cls, 64);
        if (wcscmp(cls, L"ConsoleWindowClass") == 0 || wcscmp(cls, L"ViceHookOverlay") == 0) return TRUE;
        RECT r{};
        GetClientRect(h, &r);
        const long area = long(r.right - r.left) * long(r.bottom - r.top);
        Best* b = reinterpret_cast<Best*>(lp);
        if (area > b->area) *b = {h, area};
        return TRUE;
    }, reinterpret_cast<LPARAM>(&best));
    g_gameWnd = best.h;
    RECT rc;
    if (g_gameWnd && GetClientRect(g_gameWnd, &rc) && rc.right - rc.left > 64 && rc.bottom - rc.top > 64)
        g_winW = float(rc.right - rc.left), g_winH = float(rc.bottom - rc.top);
}

// ---- Drawing in pixels (the window's), turned into ViceHook's 0..1 ---------------------------------------------------
typedef void (*DrawBlurFn)(float, float, float, float, float, uint32_t);
DrawBlurFn g_drawBlur = nullptr;
bool g_blurLooked = false;
DrawBlurFn blurFn() {
    if (!g_blurLooked) {
        g_blurLooked = true;
        if (HMODULE vh = GetModuleHandleW(L"ViceHook.dll"))
            g_drawBlur = reinterpret_cast<DrawBlurFn>(reinterpret_cast<void*>(GetProcAddress(vh, "drawBlur")));
    }
    return g_drawBlur;
}
uint32_t withAlpha(uint32_t c, float a) {
    const uint32_t al = uint32_t(std::max(0.f, std::min(1.f, a)) * float(c & 0xFFu) + 0.5f);
    return (c & 0xFFFFFF00u) | al;
}
// 2.0.0 beta 35: every shape goes through ink(), so the new menu can draw a page a little to the side while it slides in, and
// draw the page it takes the place of once more, from memory, while that one slides out (solace.inc).
struct Ink {
    enum Kind { RECT, FADE, LINE, POLY, WORDS, PICTURE, BLUR } kind;
    float v[8];        // in 0..1 of the window; PICTURE: the place, then the part of the picture; FADE: radius and line after the place
    uint32_t c, c2;    // FADE: from, to
    int a, font;       // WORDS: the side they start from, the lettering. FADE: a: left to right. POLY: how many points
    size_t at;         // where its points or words are kept
};
struct Inks {
    std::vector<Ink> all;
    std::vector<float> pts;
    std::string words;
    size_t from = 0, to = 0;  // the rows, without what's over and under them
    void clear() { all.clear(), pts.clear(), words.clear(), from = to = 0; }
};
Inks* g_keep = nullptr;             // the page being drawn is kept here
float g_shift = 0.f, g_seen = 1.f;  // how far to the side (pixels) and how visible
void inkPaint(const Ink& k, const float* pts, const char* words, float shift, float seen) {
    const uint32_t c = withAlpha(k.c, seen);
    const float *v = k.v, x = v[0] + shift;
    if (!(c & 0xFF) && k.kind != Ink::FADE && k.kind != Ink::BLUR) return;
    switch (k.kind) {
    case Ink::RECT: return drawRect(x, v[1], v[2], v[3], c);
    case Ink::LINE: return drawLine(x, v[1], v[2] + shift, v[3], v[4], c);
    case Ink::WORDS: return drawTextFont(words, x, v[1], v[2], c, k.a, k.font);
    case Ink::PICTURE: return skin::drawBanner(v[4], v[5], v[6], v[7], x, v[1], v[2], v[3], float(c & 0xFF) / 255.f);
    case Ink::BLUR: return skin::blur(x, v[1], v[2], v[3], v[4]);
    case Ink::FADE: return skin::fade(x, v[1], v[2], v[3], c, withAlpha(k.c2, seen), k.a != 0, v[4], v[5]);
    case Ink::POLY: {
        float moved[128];
        for (int i = 0; i < k.a; ++i) moved[i * 2] = pts[i * 2] + shift, moved[i * 2 + 1] = pts[i * 2 + 1];
        return drawPoly(moved, k.a, c);
    }
    }
}
void ink(Ink k, const float* pts = nullptr, const char* words = nullptr) {
    if (g_keep) {
        k.at = pts ? g_keep->pts.size() : g_keep->words.size();
        if (pts) g_keep->pts.insert(g_keep->pts.end(), pts, pts + k.a * 2);
        if (words) g_keep->words.append(words, std::strlen(words) + 1);
        g_keep->all.push_back(k);
    }
    inkPaint(k, pts, words, g_shift / g_winW, g_seen);
}
void rect(float x, float y, float w, float h, uint32_t c) {
    if (w <= 0 || h <= 0 || !(c & 0xFF)) return;
    ink({Ink::RECT, {x / g_winW, y / g_winH, w / g_winW, h / g_winH}, c, 0, 0, 0, 0});
}
// A rounded rectangle (ViceHook draws polygons of up to 64 points: 4 corners of 7 points each).
void rrect(float x, float y, float w, float h, float r, uint32_t c) {
    if (w <= 0 || h <= 0 || !(c & 0xFF)) return;
    r = std::min(r, std::min(w, h) * 0.5f);
    if (r < 1.f) return rect(x, y, w, h, c);
    float pts[56];
    int n = 0;
    const float cx[4] = {x + w - r, x + w - r, x + r, x + r}, cy[4] = {y + r, y + h - r, y + h - r, y + r};
    const float start[4] = {-1.5707963f, 0.f, 1.5707963f, 3.1415927f};
    for (int c4 = 0; c4 < 4; ++c4)
        for (int i = 0; i <= 6; ++i) {
            const float a = start[c4] + 1.5707963f * float(i) / 6.f;
            pts[n++] = (cx[c4] + std::cos(a) * r) / g_winW;
            pts[n++] = (cy[c4] + std::sin(a) * r) / g_winH;
        }
    ink({Ink::POLY, {}, c, 0, n / 2, 0, 0}, pts);
}
void circle(float x, float y, float r, uint32_t c) {
    float pts[40];
    for (int i = 0; i < 20; ++i) {
        const float a = 6.2831853f * float(i) / 20.f;
        pts[i * 2] = (x + std::cos(a) * r) / g_winW;
        pts[i * 2 + 1] = (y + std::sin(a) * r) / g_winH;
    }
    ink({Ink::POLY, {}, c, 0, 20, 0, 0}, pts);
}
// 1.3.3: the rest of a theme (applyTheme): the second accent (0: worked out from the accent), the selection's colour and
// words, the panel's edge, the styles, the header's light, the top line, the size and weight of the words
uint32_t g_acc2 = 0, C_SEL = 0, C_SELTEXT = 0xFFFFFFFF, C_EDGE = 0xFFFFFF16;
int g_selStyle = 0, g_headerStyle = 0, g_iconStyle = 0, g_bodyFont = 0;
bool g_topLine = true;
float g_glowK = 1.f, g_textScale = 1.f;
enum Font { F_BODY = 0, F_HEAD = 3, F_LIGHT = 4 };
std::unordered_map<std::string, float> g_widths;
float g_widthsFor = 0.f;
// 2.0.0, languages (lang.h): words as they're shown. text, textW, fit and wrap translate what they're given; words that are translated
// already, or that stay as they were written (what the player typed, a name), are a Shown and aren't looked up again.
struct Shown {
    std::string s;
    explicit Shown(std::string t = std::string()) : s(std::move(t)) {}
    bool empty() const { return s.empty(); }
};
Shown say(const std::string& english) { return Shown(lang::shown(english)); }
Shown sayValue(const std::string& english) {  // what a row is set to: that can be a name the player gave
    std::string t = lang::shown(english);
    return Shown(t != english && lang::ownName(english) ? english : std::move(t));
}
Shown labelOf(const ui::Item& it) { return it.asWritten ? Shown(it.label) : say(it.label); }
// 1.3.3: a theme's lettering. 2.0.0: the new menu's own (skin.cpp), where this ViceHook can load it
int bodyFont(const std::string& s, int font) {
    if (g_look.newMenu && font <= F_LIGHT) {
        const int f = skin::font(font == F_HEAD, lang::otherLetters(s));
        if (f >= 0) return f;
    }
    return font == F_BODY ? g_bodyFont : font;
}
// 2.0.0 beta 35: Sora's letters are taller and wider than the standard ones, so at 0.89 of the size they look as large
// (Onest's, for Russian, are as tall)
float letterSize(float size, int font) { return size * g_textScale * (font > 5 ? 0.89f : 1.f); }
float textW(const Shown& words, float size, int font = F_BODY) {
    const std::string& s = words.s;
    if (s.empty()) return 0.f;
    font = bodyFont(s, font), size = letterSize(size, font);
    if (g_widthsFor != g_winW * 10000.f + g_winH) g_widths.clear(), g_widthsFor = g_winW * 10000.f + g_winH;
    std::string key = s;
    key += '\x01';
    key += std::to_string(int(size * 10.f));
    key += std::to_string(font);
    auto it = g_widths.find(key);
    if (it != g_widths.end()) return it->second;
    float w = getTextWidthFont(s.c_str(), size / g_winH, font) * g_winW;
    if (w <= 0.f) return float(util::utf8Len(s)) * size * 0.52f;  // ViceHook hasn't found the window yet: not kept
    if (g_widths.size() > 4096) g_widths.clear();
    g_widths[key] = w;
    return w;
}
// Text with its capital letters centred on cy (as the overlay's Segoe UI sits: 0.74 of the size above the centre).
void text(const Shown& words, float x, float cy, float size, uint32_t c, int align = 0, int font = F_BODY) {
    const std::string& s = words.s;
    if (s.empty() || !(c & 0xFF)) return;
    font = bodyFont(s, font), size = letterSize(size, font);
    const float up = size * (font > 5 ? 0.59f : 0.74f);  // Sora: its ascent less half a capital, less a little for the small letters
    ink({Ink::WORDS, {x / g_winW, (cy - up) / g_winH, size / g_winH}, c, 0, align, font, 0}, nullptr, s.c_str());
}
Shown fit(const Shown& s, float maxW, float size, int font = F_BODY) {
    if (textW(s, size, font) <= maxW) return s;
    std::string out = s.s;
    while (!out.empty()) {
        while (out.size() > 1 && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) out.pop_back();
        out.pop_back();  // a whole letter: some are more than one byte
        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (textW(Shown(out + "..."), size, font) <= maxW) return Shown(out + "...");
    }
    return Shown("...");
}
std::vector<Shown> wrap(const Shown& s, float maxW, float size, int maxLines) {
    std::vector<Shown> lines;
    std::string line, word;
    auto flush = [&] {
        if (word.empty()) return;
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (textW(Shown(tryLine), size) <= maxW || line.empty()) line = tryLine;
        else lines.emplace_back(line), line = word;
        word.clear();
    };
    for (char ch : s.s) {
        if (ch == ' ' || ch == '\n') {
            flush();
            if (ch == '\n' && !line.empty()) lines.emplace_back(line), line.clear();
        } else word += ch;
    }
    flush();
    if (!line.empty()) lines.emplace_back(line);
    if (int(lines.size()) > maxLines) {
        lines.resize(size_t(maxLines));
        lines.back() = fit(Shown(lines.back().s + " ..........."), maxW, size);
    }
    return lines;
}
float textW(const std::string& english, float size, int font = F_BODY) { return textW(say(english), size, font); }
void text(const std::string& english, float x, float cy, float size, uint32_t c, int align = 0, int font = F_BODY) { text(say(english), x, cy, size, c, align, font); }
Shown fit(const std::string& english, float maxW, float size, int font = F_BODY) { return fit(say(english), maxW, size, font); }
std::vector<Shown> wrap(const std::string& english, float maxW, float size, int maxLines) { return wrap(say(english), maxW, size, maxLines); }

// ---- Colours ---------------------------------------------------------------------------------------------------------
struct Accent { const char* name; uint32_t rgba; };
const Accent kAccents[] = {
    {"Aero Blue", 0x3D8BFFFF}, {"Aqua", 0x22C7D6FF}, {"Mint", 0x2FD08CFF}, {"Violet", 0x8B6CFFFF},
    {"Rose", 0xFF4F7BFF},      {"Amber", 0xFFA928FF}, {"Pearl", 0xE6E9F0FF},
};
// 1.3.3 (Nate: theme codes): the panel's colours come from the theme (the standard look unless a theme is on)
uint32_t C_PANEL = 0x0A0E16E8, C_PANEL_SOLID = 0x0A0E16F6, C_HEADER = 0x0F1522F4, C_TEXT = 0xEEF1F7FF, C_DIM = 0xA4ADBFFF,
         C_MUTED = 0x6E7790FF, C_CARD = 0x151C2BFF, C_FIELD = 0x0A0E16FF;
float g_round = 1.f;  // corner roundness, 0 .. 1.5 of the standard
constexpr uint32_t C_LINE = 0xFFFFFF14, C_ROWHOVER = 0xFFFFFF0C, C_WARN = 0xFFB547FF, C_BAD = 0xFF6B6BFF, C_SHADOW = 0x00000060;
Theme g_theme;

// ---- Input -----------------------------------------------------------------------------------------------------------
struct KeyEvent { int vk; bool repeat; };
std::vector<KeyEvent> g_keyEvents;   // key presses since the last frame (from ViceHook's keyboard handler)
std::string g_typed;                 // text those presses typed (keyboard layout and Shift, ViceHook's keyToText)
bool g_keyDown[256] = {};
double g_keyAt[256] = {};             // when each was last heard of, down
bool g_usingPad = false;
util::Pad g_pad{}, g_padPrev{};
bool g_havePad = false;
float g_dt = 0.f;
float g_navWait[5] = {};             // repeat timers: up, down, left, right, and the pad's Delete while typing
VhMouse g_mouse{}, g_mousePrev{};
bool g_haveMouse = false;

// Edge of a pad button this frame.
bool padPressed(int bits) { return g_havePad && (g_pad.buttons & bits) && !(g_padPrev.buttons & bits); }
bool padHeld(int bits) { return g_havePad && (g_pad.buttons & bits) == bits; }

// ---- Modal cards: typing a name, yes / no, picking a key --------------------------------------------------------------
// Live (1.4.1): typing in the page's own search field, the page in view and kept up with every letter.
enum class Modal { None, Text, Live, Confirm, Key };
Modal g_modal = Modal::None;
size_t g_modalMost = 60;  // letters the box takes
std::function<void(const std::string&, bool)> g_pasteWhole;  // an add-on's box: what to do with text that doesn't fit in it
bool typing() { return g_modal == Modal::Text || g_modal == Modal::Live; }
std::string g_modalPrompt, g_modalText, g_modalYes;
int g_modalSel = 1;  // Confirm: 0 the action, 1 cancel (selected first: a stray press does nothing)
std::function<void(const std::string&)> g_textDone;
std::function<void(const std::string&)> g_liveChange;
std::function<void()> g_liveEnter, g_liveEnd;
// 1.4.1: letters to pick with a controller, beside the menu, wherever something is typed (a controller could only confirm what
// a keyboard typed). Shown while the controller is what was used last.
const char* const kLetters[] = {"1234567890", "qwertyuiop", "asdfghjkl-", "zxcvbnm'&."};
constexpr int kLetterRows = 4, kLetterCols = 10;
const char* const kLetterKeys[] = {"ABC", "Space", "Delete", "Done"};  // the last row
int g_kbRow = 2, g_kbCol = 4;
bool g_kbShown = false, g_kbCaps = false;
float g_kbBottom = 0;  // where it ends on the screen: notifications go under it
void typingStarts() { g_kbRow = 2, g_kbCol = 4, g_kbShown = false, g_kbCaps = false; }
std::function<void()> g_confirmDone;
void (*g_keyDone)(int) = nullptr;

// ---- Notifications ---------------------------------------------------------------------------------------------------
struct Toast { std::string text; bool warn; double shown; float life; int count = 1; };
std::mutex g_toastLock;
std::vector<Toast> g_toasts;
struct Working { std::string title, step; double since = 0; bool on = false; };
Working g_work;  // under g_toastLock
// 1.3.2: a hint card (the Director's live posing): a title and a few lines, no spinner, until taken away
struct Hint { std::string title; std::vector<std::string> lines; bool on = false; };
Hint g_hint;  // under g_toastLock

// ---- The panel's layout, set each frame ------------------------------------------------------------------------------
struct Layout {
    float s, x, y, w, headH, rowH, listY, listH, descY, descH, footY, footH, totalH;
    int rows;  // how many rows are in view (a page up or down moves by this many)
};
Layout g_l{};
// The rows in view and the title bars over them, set each frame; y from the top of the list. The mouse goes by the same.
struct RowAt { int item; float y; };
constexpr float kFieldY = 102.f, kFieldH = 32.f;  // 1.4.1: a page's search field in its header (Menu::search)
struct BarAt { std::string title, note; float y; };
std::vector<RowAt> g_rowsAt;
std::vector<BarAt> g_barsAt;
double g_now = 0;
float g_openAnim = 0.f;  // 0 closed .. 1 open (a short fade and slide)
bool g_drew = false;

constexpr float kRowH = 40.f, kBarH = 24.f, kBarOver = 11.f, kBarUnder = 3.f;  // a title bar, the space over it (between groups) and under it
// The rows from `top` that fit in maxH, each group's title bar over its first row. A list scrolled into a group keeps that
// group's bar at the top. Returns the first row that isn't in view; rows / bars (both or neither): where each goes.
int fillList(const ui::Menu& m, int top, float maxH, float s, std::vector<RowAt>* rows, std::vector<BarAt>* bars) {
    const int n = int(m.items.size());
    int from = std::max(0, std::min(top, n - 1));
    while (from > 0 && m.items[size_t(from)].section.empty()) --from;
    float y = 0;
    int i = top;
    for (; i < n; ++i) {
        const ui::Item& t = m.items[size_t(i == top ? from : i)];
        const bool bar = !t.section.empty();
        const float over = !bar ? 0.f : i == top ? 4.f * s : kBarOver * s, need = (bar ? over + (kBarH + kBarUnder) * s : 0.f) + kRowH * s;
        if (y + need > maxH + 0.5f && i > top) break;
        if (bar && bars) bars->push_back({t.section, t.sectionNote, y + over});
        if (rows) rows->push_back({i, y + need - kRowH * s});
        y += need;
    }
    return i;
}
// Menu Size, as large as this screen draws it. From 70% up it's the number itself. Under that it goes down in even steps to the
// smallest one that still has letters: ViceHook draws none under 6 pixels, and the menu's small ones are 15 (the old one's 13) at 1080p.
float menuScale() {
    const float screen = g_winH / 1080.f, size = float(std::max(10, std::min(150, g_look.scale))) / 100.f, least = std::min(0.7f, 6.f / (g_look.newMenu ? 15.f : 13.f) / screen);
    return screen * (size >= 0.7f ? size : least + (0.7f - least) * (size - 0.1f) / 0.6f);
}
// Menu Length: a list's height, from the fewest rows (10%) to all there's room for (100%).
float menuLength(float least, float room) { return least + std::max(0.f, room - least) * float(std::max(10, std::min(100, g_look.length)) - 10) / 90.f; }
void computeLayout(const ui::Menu& m, ui::Frame& fr) {
    Layout& l = g_l;
    const int n = int(m.items.size());
    l.s = menuScale();
    // 1.1.0: slimmer (was 480 wide, 46 a row, a 118 header): more of the game shows beside it
    l.w = 440.f * l.s;    // 1.2.0: a header with the logo and the page's icon, rows with icons
    l.headH = (m.search ? 146.f : 104.f) * l.s;  // 1.4.1: a page with a search field has it under its title
    l.rowH = kRowH * l.s;
    l.descH = 74.f * l.s;
    l.footH = 42.f * l.s;
    const float margin = 36.f * l.s;
    l.x = g_look.side == 0 ? margin : g_winW - margin - l.w;
    l.y = 72.f * l.s;
    l.listY = l.y + l.headH;
    // the list: every row and bar where they fit, else 12 rows and as much again as five bars take, and never past the
    // screen's bottom (a large Menu Size: fewer rows, so the description and the buttons stay in view)
    int nb = 0;
    for (const ui::Item& it : m.items) nb += !it.section.empty();
    const float bar = (kBarOver + kBarH + kBarUnder) * l.s;
    const float all = float(std::max(1, n)) * l.rowH + float(nb) * bar - (n && !m.items[0].section.empty() ? (kBarOver - 4.f) * l.s : 0.f);
    const float room = g_winH - l.listY - 10.f * l.s - l.descH - l.footH - 30.f * l.s;
    const float most = menuLength(4.f * l.rowH, std::min(room, 12.f * l.rowH + float(std::min(nb, 5)) * bar));
    l.listH = std::min(all, most);
    // scrolled so the selected row is in view, with no empty space under the last one
    if (n) {
        fr.top = std::max(0, std::min(fr.top, n - 1));
        if (fr.sel < fr.top) fr.top = std::max(0, fr.sel);
        if (fr.sel - fr.top > 40) fr.top = fr.sel - 40;
        while (fr.top < fr.sel && fillList(m, fr.top, l.listH, l.s, nullptr, nullptr) <= fr.sel) ++fr.top;
        while (fr.top > 0 && fillList(m, fr.top - 1, l.listH, l.s, nullptr, nullptr) >= n) --fr.top;
    } else {
        fr.top = 0;
    }
    g_rowsAt.clear(), g_barsAt.clear();
    if (n) fillList(m, fr.top, l.listH, l.s, &g_rowsAt, &g_barsAt);
    l.rows = std::max(1, int(g_rowsAt.size()));
    l.descY = l.listY + l.listH + 10.f * l.s;
    l.footY = l.descY + l.descH;
    l.totalH = l.footY + l.footH - l.y;
}
void solColours();  // solace.inc: the new menu's colours
void solModal(float alpha);  // ... and its cards
void lockPad();  // lock.inc: Lock Controls' button
void lockDraw(float x, float y, float w, float h, float side, float s, float alpha);  // ... and its bar
void setLocked(bool on);
void wheelPad();  // wheel.inc: the emote wheel's button
// ---- 2.0.0 beta 2: the new menu beside the old one ----
int g_homes[2] = {-1, -1};  // the old one's, the new one's
std::map<int, int> g_alias;
std::vector<TabSet> g_tabs;
std::vector<Sides> g_sides;
skin::Sound g_sfx = skin::S_NONE;
bool g_sfxHeld = false, g_inPress = false;
}  // namespace
bool newMenu() { return g_look.newMenu; }
int aliasOf(int page) {
    if (!g_look.newMenu) return page;
    const auto it = g_alias.find(page);
    return it == g_alias.end() ? page : it->second;
}
void setHomes(int oldHome, int newHome) { g_homes[0] = oldHome, g_homes[1] = newHome, g_home = g_homes[g_look.newMenu]; }
void setAlias(int from, int to) { if (from >= 0 && to >= 0 && from != to) g_alias[from] = to; }
void addTabs(TabSet t) { g_tabs.push_back(std::move(t)); }
void addSides(Sides s) { g_sides.push_back(std::move(s)); }
void sfx(skin::Sound s, bool held) { if (s >= g_sfx) g_sfx = s, g_sfxHeld = held; }
void useNewMenu(bool on) {
    if (g_look.newMenu == on) return;
    g_look.newMenu = on;
    g_home = g_homes[on];
    applyTheme();
    g_widths.clear();
    saveSettings();
    util::log("menu: the %s menu from now on", on ? "new" : "old");
    ui::g_stack.clear();
    if (ui::g_open) ui::push(g_home);
}

// ======================================================================================================================
//  Settings
// ======================================================================================================================
Look& look() { return g_look; }
Keys& keys() { return g_keys; }
std::vector<std::string> accentNames() {
    std::vector<std::string> v;
    for (const Accent& a : kAccents) v.emplace_back(a.name);
    return v;
}
uint32_t mixRgb(uint32_t a, uint32_t b, float t);
namespace { uint32_t solAccent(); }
uint32_t accentColour() {
    if (g_look.newMenu) return solAccent();
    if (g_theme.custom) return (g_theme.accent & 0xFFFFFF00u) | 0xFF;
    const int n = int(sizeof kAccents / sizeof kAccents[0]);
    return kAccents[std::max(0, std::min(g_look.accent, n - 1))].rgba;
}
// ---- 1.3.3: themes ----------------------------------------------------------------------------------------------------
Theme& theme() { return g_theme; }
uint32_t mixRgb(uint32_t a, uint32_t b, float t) {  // a toward b by t, colours as 0xRRGGBBAA (alpha from a)
    auto ch = [&](int sh) { return uint32_t(std::lround(float((a >> sh) & 255) * (1 - t) + float((b >> sh) & 255) * t)) & 255; };
    return (ch(24) << 24) | (ch(16) << 16) | (ch(8) << 8) | (a & 255);
}
void applyTheme() {
    if (g_look.newMenu) return solColours();
    C_CARD = 0x151C2BFF, C_FIELD = 0x0A0E16FF;
    const Theme& t = g_theme;
    if (!t.custom) {
        C_PANEL = 0x0A0E16E8, C_PANEL_SOLID = 0x0A0E16F6, C_HEADER = 0x0F1522F4, C_TEXT = 0xEEF1F7FF, C_DIM = 0xA4ADBFFF, C_MUTED = 0x6E7790FF;
        g_round = 1.f;
        g_acc2 = 0, C_SEL = 0, C_SELTEXT = 0xFFFFFFFF, C_EDGE = 0xFFFFFF16;
        g_selStyle = g_headerStyle = g_iconStyle = g_bodyFont = 0, g_topLine = true, g_glowK = 1.f, g_textScale = 1.f;
        return;
    }
    const int op = std::max(40, std::min(100, t.opacity));
    const uint32_t a = uint32_t(std::lround(op * 2.55f)), solid = std::min(255u, a + 14u);
    const uint32_t panel = t.panel & 0xFFFFFF00u;
    uint32_t text = t.text & 0xFFFFFF00u;
    // a theme (from a code too) can't make the menu unreadable: words too close to the panel's colour become white or
    // near-black, whichever reads better on it
    auto lum = [](uint32_t c) {
        auto ch = [](uint32_t v) { const float f = float(v & 255) / 255.f; return f <= 0.03928f ? f / 12.92f : std::pow((f + 0.055f) / 1.055f, 2.4f); };
        return 0.2126f * ch(c >> 24) + 0.7152f * ch(c >> 16) + 0.0722f * ch(c >> 8);
    };
    auto contrast = [&lum](uint32_t x, uint32_t y) { const float a1 = lum(x), b1 = lum(y); return (std::max(a1, b1) + 0.05f) / (std::min(a1, b1) + 0.05f); };
    if (contrast(text, panel) < 3.f) text = contrast(0xFFFFFF00u, panel) >= contrast(0x10141C00u, panel) ? 0xFFFFFF00u : 0x10141C00u;
    C_PANEL = panel | a, C_PANEL_SOLID = panel | solid;
    C_HEADER = (mixRgb(panel, (t.header & 0xFFFFFF00u) ? t.header : 0xFFFFFF00u, (t.header & 0xFFFFFF00u) ? 1.f : 0.035f) & 0xFFFFFF00u) | std::min(255u, solid + 4u);
    C_TEXT = text | 0xFF;
    C_DIM = (mixRgb(text, panel, 0.33f) & 0xFFFFFF00u) | 0xFF;
    C_MUTED = (mixRgb(text, panel, 0.55f) & 0xFFFFFF00u) | 0xFF;
    g_round = std::max(0.f, std::min(1.5f, float(t.round) / 100.f));
    // 1.3.3: the rest of the look
    if (t.subtext & 0xFFFFFF00u) {
        const uint32_t sub = t.subtext & 0xFFFFFF00u;
        C_DIM = (contrast(sub, panel) >= 2.2f ? sub : (mixRgb(text, panel, 0.33f) & 0xFFFFFF00u)) | 0xFF;
        C_MUTED = (mixRgb(C_DIM & 0xFFFFFF00u, panel, 0.3f) & 0xFFFFFF00u) | 0xFF;
    }
    g_acc2 = (t.accent2 & 0xFFFFFF00u) ? ((t.accent2 & 0xFFFFFF00u) | 0xFF) : 0;
    C_SEL = (t.select & 0xFFFFFF00u) ? ((t.select & 0xFFFFFF00u) | 0xFF) : 0;
    {   // the selected row's words: readable on what's behind them (the solid highlight, or the panel)
        const uint32_t behind = t.selStyle == 1 ? (C_SEL ? C_SEL : ((t.accent & 0xFFFFFF00u) | 0xFF)) & 0xFFFFFF00u : panel;
        uint32_t st = (t.selText & 0xFFFFFF00u) ? (t.selText & 0xFFFFFF00u) : (t.selStyle == 1 ? 0xFFFFFF00u : text);
        if (t.selStyle != 1 && !(t.selText & 0xFFFFFF00u) && contrast(0xFFFFFF00u, panel) >= 4.5f) st = 0xFFFFFF00u;  // the standard: white
        if (contrast(st, behind) < 3.f) st = contrast(0xFFFFFF00u, behind) >= contrast(0x10141C00u, behind) ? 0xFFFFFF00u : 0x10141C00u;
        C_SELTEXT = st | 0xFF;
    }
    const uint32_t edge = (t.outlineCol & 0xFFFFFF00u) ? (t.outlineCol & 0xFFFFFF00u) : 0xFFFFFF00u;
    C_EDGE = edge | uint32_t(std::lround(std::max(0, std::min(100, t.outline)) * ((t.outlineCol & 0xFFFFFF00u) ? 2.2f : 0.44f)));
    g_selStyle = std::max(0, std::min(3, t.selStyle));
    g_headerStyle = std::max(0, std::min(2, t.headerStyle));
    g_iconStyle = std::max(0, std::min(2, t.iconStyle));
    g_topLine = t.topLine != 0;
    g_glowK = float(std::max(0, std::min(100, t.glow))) / 100.f;
    g_textScale = float(std::max(90, std::min(115, t.textSize))) / 100.f;
    g_bodyFont = t.font == 1 ? F_LIGHT : t.font == 2 ? F_HEAD : F_BODY;
}
// 1.3.3: the themes that come with the menu (and with the desktop app's theme maker, the same ones)
const std::vector<std::pair<std::string, Theme>>& readyThemes() {
    static std::vector<std::pair<std::string, Theme>> v;
    if (!v.empty()) return v;
    auto make = [](uint32_t panel, uint32_t text, uint32_t accent, uint32_t accent2, int op, int rd, int sel, int head, int icons, int glow) {
        Theme t;
        t.custom = true, t.panel = (panel << 8) | 0xFF, t.text = (text << 8) | 0xFF, t.accent = (accent << 8) | 0xFF;
        t.accent2 = accent2 ? ((accent2 << 8) | 0xFF) : 0, t.opacity = op, t.round = rd, t.selStyle = sel, t.headerStyle = head;
        t.iconStyle = icons, t.glow = glow;
        return t;
    };
    v.push_back({"Vice Pink", make(0x1E0F26, 0xFFE0EE, 0xFF3EA5, 0x8B6CFF, 92, 120, 0, 0, 0, 100)});
    v.push_back({"Sunset Strip", make(0x2A0F1E, 0xFFF1DC, 0xFF7A59, 0xFF3EA5, 90, 100, 1, 2, 0, 80)});
    v.push_back({"Ocean Drive", make(0x062026, 0xDDFFF0, 0x22C7D6, 0x3D8BFF, 88, 100, 0, 0, 0, 100)});
    v.push_back({"Midnight Gold", make(0x0B0B10, 0xFFF1DC, 0xE8C04A, 0xFFA928, 96, 60, 2, 1, 1, 40)});
    v.push_back({"Clean Slate", make(0x1A2230, 0xEEF1F7, 0x9BB3D9, 0x6E87B5, 100, 40, 3, 1, 1, 0)});
    v.push_back({"Toxic", make(0x0C1A12, 0xDDFFF0, 0x9BE22D, 0x2FD08C, 90, 100, 1, 0, 0, 100)});
    v.push_back({"Blood Moon", make(0x160608, 0xFFE0E0, 0xFF3B3B, 0x8B1E3F, 94, 80, 0, 2, 0, 70)});
    v.push_back({"Paper", make(0xF2F0EA, 0x1B1F27, 0x3D63DD, 0x7A4FD8, 98, 90, 1, 1, 1, 0)});
    v.push_back({"Square Mono", make(0x111111, 0xF0F0F0, 0xE6E9F0, 0x9AA0AA, 100, 0, 2, 1, 2, 0)});
    return v;
}
void saveTheme() {
    util::Ini ini;
    const Theme& t = g_theme;
    ini.seti("custom", t.custom ? 1 : 0);
    ini.set("name", t.name);
    ini.set("accent", util::fmt("%06X", t.accent >> 8)), ini.set("panel", util::fmt("%06X", t.panel >> 8));
    ini.set("header", util::fmt("%06X", t.header >> 8)), ini.set("text", util::fmt("%06X", t.text >> 8));
    ini.seti("opacity", t.opacity), ini.seti("round", t.round);
    for (const auto& c : {std::make_pair("accent2", t.accent2), std::make_pair("subtext", t.subtext), std::make_pair("select", t.select),
                          std::make_pair("select_text", t.selText), std::make_pair("outline_color", t.outlineCol)})
        ini.set(c.first, (c.second & 0xFFFFFF00u) ? util::fmt("%06X", c.second >> 8) : std::string());
    ini.seti("outline", t.outline), ini.seti("glow", t.glow), ini.seti("select_style", t.selStyle), ini.seti("header_style", t.headerStyle);
    ini.seti("icons", t.iconStyle), ini.seti("top_line", t.topLine), ini.seti("text_size", t.textSize), ini.seti("font", t.font);
    ini.saveSoon(util::dataDir() + L"theme.ini", "; SolaceVI: the menu's theme");
}
void loadTheme() {
    util::Ini ini;
    if (!ini.load(util::dataDir() + L"theme.ini")) return applyTheme();
    auto hex = [&ini](const char* k, uint32_t def) {
        const std::string v = ini.get(k);
        return v.size() == 6 ? (uint32_t(std::strtoul(v.c_str(), nullptr, 16)) << 8) | 0xFF : def;
    };
    Theme t;
    t.custom = ini.geti("custom", 0) != 0;
    t.name = ini.get("name");
    t.accent = hex("accent", t.accent), t.panel = hex("panel", t.panel), t.header = hex("header", 0), t.text = hex("text", t.text);
    t.opacity = std::max(40, std::min(100, ini.geti("opacity", t.opacity)));
    t.round = std::max(0, std::min(150, ini.geti("round", t.round)));
    t.accent2 = hex("accent2", 0), t.subtext = hex("subtext", 0), t.select = hex("select", 0), t.selText = hex("select_text", 0);
    t.outlineCol = hex("outline_color", 0);
    auto clampI = [&ini](const char* k, int def, int lo, int hi) { return std::max(lo, std::min(hi, ini.geti(k, def))); };
    t.outline = clampI("outline", 50, 0, 100), t.glow = clampI("glow", 100, 0, 100), t.selStyle = clampI("select_style", 0, 0, 3);
    t.headerStyle = clampI("header_style", 0, 0, 2), t.iconStyle = clampI("icons", 0, 0, 2), t.topLine = clampI("top_line", 1, 0, 1);
    t.textSize = clampI("text_size", 100, 90, 115), t.font = clampI("font", 0, 0, 2);
    g_theme = t;
    applyTheme();
}
const std::vector<PadCombo>& padCombos() {
    static const std::vector<PadCombo> v = {
        {"R3 + d-pad Left", XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_LEFT},
        {"R3 + d-pad Right", XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_RIGHT},
        {"L3 + d-pad Left", XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_DPAD_LEFT},
        {"RB + d-pad Down", XINPUT_GAMEPAD_RIGHT_SHOULDER, XINPUT_GAMEPAD_DPAD_DOWN},
        {"LB + d-pad Down", XINPUT_GAMEPAD_LEFT_SHOULDER, XINPUT_GAMEPAD_DPAD_DOWN},
        {"View + d-pad Left", XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_DPAD_LEFT},
        {"None (keyboard only)", 0, 0},
    };
    return v;
}
const std::vector<PadCombo>& undoCombos() {
    static const std::vector<PadCombo> v = {
        {"R3 + d-pad Down", XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_DOWN},
        {"R3 + d-pad Up", XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_UP},
        {"L3 + d-pad Down", XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_DPAD_DOWN},
        {"View + d-pad Down", XINPUT_GAMEPAD_BACK, XINPUT_GAMEPAD_DPAD_DOWN},
        {"None (X in the menu only)", 0, 0},
    };
    return v;
}
int undoComboIndex() {
    const auto& v = undoCombos();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].hold == g_keys.undoPadHold && v[i].press == g_keys.undoPadPress) return int(i);
    return -1;
}
int padComboIndex() {
    const auto& v = padCombos();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].hold == g_keys.padHold && v[i].press == g_keys.padPress) return int(i);
    return -1;
}
const std::vector<PadCombo>& wheelButtons() {  // hold 0: that one button, held
    static const std::vector<PadCombo> v = {
        {"D-pad Left", 0, XINPUT_GAMEPAD_DPAD_LEFT},
        {"D-pad Right", 0, XINPUT_GAMEPAD_DPAD_RIGHT},
        {"D-pad Up", 0, XINPUT_GAMEPAD_DPAD_UP},
        {"D-pad Down", 0, XINPUT_GAMEPAD_DPAD_DOWN},
        {"R3 + D-pad Right", XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_RIGHT},
        {"R3 + D-pad Up", XINPUT_GAMEPAD_RIGHT_THUMB, XINPUT_GAMEPAD_DPAD_UP},
        {"L3 + D-pad Left", XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_DPAD_LEFT},
        {"L3 + D-pad Right", XINPUT_GAMEPAD_LEFT_THUMB, XINPUT_GAMEPAD_DPAD_RIGHT},
        {"None (keyboard only)", 0, 0},
    };
    return v;
}
const std::vector<PadCombo>& lockButtons() {
    static const std::vector<PadCombo> v = {{"R3", XINPUT_GAMEPAD_RIGHT_THUMB, 0}, {"L3", XINPUT_GAMEPAD_LEFT_THUMB, 0}, {"View", XINPUT_GAMEPAD_BACK, 0}, {"None", 0, 0}};
    return v;
}
int lockButtonIndex() {
    const auto& v = lockButtons();
    for (size_t i = 0; i < v.size(); ++i) if (v[i].hold == g_keys.lockPad) return int(i);
    return -1;
}
int wheelButtonIndex() {
    const auto& v = wheelButtons();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].hold == g_keys.wheelPadHold && v[i].press == g_keys.wheelPad) return int(i);
    return -1;
}
std::string wheelKeysText() {
    const int i = wheelButtonIndex();
    const std::string pad = !g_keys.wheelPad ? "" : std::string(i >= 0 ? wheelButtons()[size_t(i)].name : "your pad button") + " held";
    const std::string key = g_keys.wheelKey ? keyName(g_keys.wheelKey) + " held" : "";
    return pad.empty() ? key : key.empty() ? pad : pad + ", or " + key;
}
std::string keyName(int vk) {
    if (vk <= 0) return "None";
    if (vk >= VK_F1 && vk <= VK_F24) return util::fmt("F%d", vk - VK_F1 + 1);
    switch (vk) {
    case VK_INSERT: return "Insert";
    case VK_DELETE: return "Delete";
    case VK_HOME: return "Home";
    case VK_END: return "End";
    case VK_PRIOR: return "Page Up";
    case VK_NEXT: return "Page Down";
    case VK_PAUSE: return "Pause";
    case VK_SCROLL: return "Scroll Lock";
    case VK_MULTIPLY: return "Num *";
    case VK_DIVIDE: return "Num /";
    case VK_SUBTRACT: return "Num -";
    case VK_ADD: return "Num +";
    default: break;
    }
    if (vk >= VK_NUMPAD0 && vk <= VK_NUMPAD9) return util::fmt("Num %d", vk - VK_NUMPAD0);
    if ((vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z')) return std::string(1, char(vk));
    return util::fmt("Key 0x%02X", vk);
}
std::string openKeysText() {
    const int i = padComboIndex();
    const std::string pad = g_keys.padHold && g_keys.padPress ? (i >= 0 ? padCombos()[size_t(i)].name : "your pad combo") : "";
    const std::string key = g_keys.key ? keyName(g_keys.key) : "";
    if (!pad.empty() && !key.empty()) return pad + ", or " + key;
    return !pad.empty() ? pad : !key.empty() ? key : "Settings";
}
std::string undoKeysText() {
    const int i = undoComboIndex();
    std::string out = g_keys.undoKey ? "Ctrl+" + keyName(g_keys.undoKey) : "";
    const std::string pad = g_keys.undoPadHold && g_keys.undoPadPress ? (i >= 0 ? undoCombos()[size_t(i)].name : "your Undo combo") : "";
    if (!pad.empty()) out += (out.empty() ? "" : ", ") + pad;
    out += std::string(out.empty() ? "" : ", or ") + "X (Square) in the menu";
    return out;
}
void loadSettings() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_look.accent = ini.geti("accent", g_look.accent);
    g_look.side = ini.geti("menu_side", g_look.side) == 0 ? 0 : 1;
    if (ini.geti("layout", 1) < 2) g_look.side = 0;  // 1.1.0: the menu moved to the left by default (once; a later choice stays)
    g_look.scale = std::max(10, std::min(150, ini.geti("menu_scale", g_look.scale)));
    g_look.length = std::max(10, std::min(100, ini.geti("menu_length", g_look.length)));
    g_look.blur = ini.geti("menu_blur", g_look.blur ? 1 : 0) != 0;
    g_look.warnings = ini.geti("warnings", g_look.warnings ? 1 : 0) != 0;
    g_keys.key = ini.geti("open_key", g_keys.key);
    g_keys.padHold = ini.geti("open_pad_hold", g_keys.padHold);
    g_keys.padPress = ini.geti("open_pad_press", g_keys.padPress);
    g_keys.undoKey = ini.geti("undo_key", g_keys.undoKey);
    g_keys.undoPadHold = ini.geti("undo_pad_hold", g_keys.undoPadHold);
    g_keys.undoPadPress = ini.geti("undo_pad_press", g_keys.undoPadPress);
    g_keys.wheelKey = ini.geti("wheel_key", g_keys.wheelKey);
    g_keys.wheelPadHold = ini.geti("wheel_pad_hold", g_keys.wheelPadHold);
    g_keys.wheelPad = ini.geti("wheel_pad", g_keys.wheelPad);
    g_keys.lockKey = ini.geti("lock_key", g_keys.lockKey);
    g_keys.lockPad = ini.geti("lock_pad", g_keys.lockPad);
    g_look.newMenu = ini.geti("new_menu", g_look.newMenu ? 1 : 0) != 0;
    g_look.solAccent = std::max(0, std::min(int(sizeof kAccents / sizeof kAccents[0]), ini.geti("new_accent", g_look.solAccent)));
    g_look.clear = std::max(0, std::min(100, ini.geti("new_clear", g_look.clear)));
    g_look.solBlur = ini.geti("new_blur", g_look.solBlur ? 1 : 0) != 0;
    g_look.blurOurs = ini.geti("new_blur_ours", 0) != 0;
    g_look.myTheme = ini.geti("new_theme", g_look.myTheme ? 1 : 0) != 0;
    g_look.sounds = ini.geti("menu_sounds", g_look.sounds ? 1 : 0) != 0;
    g_look.soundVol = std::max(0, std::min(100, ini.geti("menu_sound_volume", g_look.soundVol)));
    g_look.locked = ini.geti("lock_controls", 0) != 0;
    *wardrobe::previewWanted() = ini.geti("browse_preview", 0) != 0;
    ui::settings.warnings = g_look.warnings;
    ui::settings.experimental = true;
    loadTheme();
}
void saveSettings() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");  // keeps what the engine keeps in it (its own keys)
    ini.seti("accent", g_look.accent);
    ini.seti("menu_side", g_look.side);
    ini.seti("layout", 2);
    ini.seti("menu_scale", g_look.scale);
    ini.seti("menu_length", g_look.length);
    ini.seti("menu_blur", g_look.blur ? 1 : 0);
    ini.seti("warnings", g_look.warnings ? 1 : 0);
    ini.seti("open_key", g_keys.key);
    ini.seti("open_pad_hold", g_keys.padHold);
    ini.seti("open_pad_press", g_keys.padPress);
    ini.seti("undo_key", g_keys.undoKey);
    ini.seti("undo_pad_hold", g_keys.undoPadHold);
    ini.seti("undo_pad_press", g_keys.undoPadPress);
    ini.seti("wheel_key", g_keys.wheelKey);
    ini.seti("wheel_pad_hold", g_keys.wheelPadHold);
    ini.seti("wheel_pad", g_keys.wheelPad);
    ini.seti("lock_key", g_keys.lockKey);
    ini.seti("lock_pad", g_keys.lockPad);
    ini.seti("new_menu", g_look.newMenu ? 1 : 0);
    ini.seti("new_accent", g_look.solAccent);
    ini.seti("new_clear", g_look.clear);
    ini.seti("new_blur", g_look.solBlur ? 1 : 0);
    ini.seti("new_blur_ours", g_look.blurOurs ? 1 : 0);
    ini.seti("new_theme", g_look.myTheme ? 1 : 0);
    ini.seti("menu_sounds", g_look.sounds ? 1 : 0);
    ini.seti("menu_sound_volume", g_look.soundVol);
    ini.seti("browse_preview", *wardrobe::previewWanted() ? 1 : 0);
    ini.seti("lock_controls", g_look.locked ? 1 : 0);
    ui::settings.warnings = g_look.warnings;
    ini.saveSoon(util::dataDir() + L"settings.ini", "# SolaceVI settings (the menu: Settings)\n");
}

void setHome(int menuId) { g_home = menuId; }
bool backTo(int page) {
    if (std::none_of(ui::g_stack.begin(), ui::g_stack.end(), [page](const ui::Frame& f) { return f.id == page; })) return false;
    while (ui::g_stack.back().id != page) ui::g_stack.pop_back();
    return ui::refresh(), true;
}
void toHome() {
    g_modal = Modal::None;
    ui::g_stack.clear();
    if (ui::isOpen()) ui::push(g_home);
}
void setUndo(void (*undo)()) { g_undo = undo; }
void setOnAction(void (*onAction)()) { g_onAction = onAction; }
double g_slidAt = -100;
double slidAt() { return g_slidAt; }
void setTitle(const std::string& brand) { g_brand = brand; }
bool padInUse() { return g_usingPad; }
void captureKey(void (*done)(int vk)) {
    g_modal = Modal::Key;
    g_keyDone = done;
}
void askText(const std::string& prompt, const std::string& initial, void (*done)(const std::string&, void*), void* ctx) {
    ui::textInput(prompt, initial, [done, ctx](const std::string& s) { if (done) done(s, ctx); });
}
void askLong(const std::string& prompt, const std::string& initial, int most, std::function<void(const std::string&, bool)> done) {
    ui::textInput(prompt, initial, [done](const std::string& s) { if (done) done(s, false); });
    g_modalMost = size_t(std::max(1, most)), g_pasteWhole = std::move(done);
}
void confirm(const std::string& question, const std::string& yes, void (*done)(void*), void* ctx) {
    g_modal = Modal::Confirm;
    g_modalPrompt = question;
    g_modalYes = yes;
    g_modalSel = 1;
    g_confirmDone = [done, ctx] { if (done) done(ctx); };
}
}  // namespace omui

// ======================================================================================================================
//  The rest of ui:: the engine calls: open / close, typing, notifications, keyboard, sizes
// ======================================================================================================================
namespace ui {
void open() {
    if (g_open) return;
    g_open = true;
    lang::menuOpened();
    if (g_stack.empty()) push(omui::g_home);
    else refresh();
}
void close() {
    if (!g_open) return;
    g_open = false;
    omui::g_modal = omui::Modal::None;
}
void textInput(const std::string& prompt, const std::string& initial, std::function<void(const std::string&)> done) {
    omui::g_modal = omui::Modal::Text;
    omui::g_modalMost = 60, omui::g_pasteWhole = nullptr;
    omui::g_modalPrompt = prompt;
    omui::g_modalText = initial;
    omui::g_typed.clear();
    omui::g_textDone = std::move(done);
    omui::typingStarts();
    if (!g_open) open();
}
void textInputLive(const std::string& initial, std::function<void(const std::string&)> onChange, std::function<void()> onEnter, std::function<void()> onEnd) {
    omui::g_modal = omui::Modal::Live;
    omui::g_modalMost = 60, omui::g_pasteWhole = nullptr;
    omui::g_modalText = initial;
    omui::g_typed.clear();
    omui::g_liveChange = std::move(onChange), omui::g_liveEnter = std::move(onEnter), omui::g_liveEnd = std::move(onEnd);
    omui::typingStarts();
    if (!g_open) open();
}
bool textInputActive() { return omui::typing(); }
bool textInputLiveActive() { return omui::g_modal == omui::Modal::Live; }
void textInputStop() { if (omui::typing()) omui::g_modal = omui::Modal::None; }
void notice(const std::string& said, bool warn) {
    const std::string text = omui::newMenu() ? newmenu::said(said) : said;
    if (g_open && text.rfind("Saved", 0) == 0) omui::sfx(skin::S_SAVED);  // 2.0.0: heard as it's said
    else if (warn && omui::g_inPress) omui::sfx(skin::S_NOPE);
    if (text.empty() || (warn && !settings.warnings)) return;
    std::lock_guard<std::mutex> lock(omui::g_toastLock);
    for (omui::Toast& t : omui::g_toasts)
        if (t.text == text) {
            ++t.count;
            t.shown = omui::g_now;
            return;
        }
    // 1.3.3 (Nate: a message about a version was gone before he could read it): long enough to read at an easy pace,
    // and a warning a little longer (up to 20 s)
    const float life = std::min(20.f, 5.f + float(text.size()) / 14.f + (warn ? 3.f : 0.f));
    omui::g_toasts.push_back(omui::Toast{text, warn, omui::g_now, life});
    if (omui::g_toasts.size() > 4) omui::g_toasts.erase(omui::g_toasts.begin());
}
// 1.2.0: a picture card beside the menu for a row that stands for a thing of a kind with a card (the Wardrobe's
// clothing pictures).
std::map<std::string, std::function<bool(const std::string&, Card*)>>& cards() {
    static std::map<std::string, std::function<bool(const std::string&, Card*)>> m;
    return m;
}
void cardFor(const char* kind, std::function<bool(const std::string& id, Card* out)> fill) {
    if (kind) cards()[kind] = std::move(fill);
}
float PX(float px) { return px / omui::g_winW; }
float PY(float py) { return py / omui::g_winH; }
float winAspect() { return omui::g_winW / omui::g_winH; }

// ViceHook's keyboard handler (registered in main.cpp): key presses, and the text they type.
void onKeyboard(DWORD key, WORD, BYTE, BOOL, BOOL, BOOL wasDown, BOOL isUp) {
    if (key >= 0xC3 && key <= 0xDF) return;  // pad buttons also come here (VK_GAMEPAD_*): the pad is read on its own
    if (key < 256) omui::g_keyDown[key] = !isUp;
    if (isUp) return;
    if (key < 256) omui::g_keyAt[key] = omui::g_now;
    omui::g_keyEvents.push_back(omui::KeyEvent{int(key), wasDown != FALSE});
    omui::g_usingPad = false;  // the prompts follow what was used last
    if (omui::typing()) {
        char buf[16] = {};
        if (keyToText(key, buf, sizeof buf) > 0) omui::g_typed += buf;
    }
}
bool keyDown(int vk) { return vk > 0 && vk < 256 && omui::g_keyDown[vk]; }
// pads.cpp keeps the menu's own key from the game while it's open, and names keys in its log.
int hotkey(Hotkey h) { return h == Hotkey::Menu ? omui::keys().key : 0; }
std::string keyName(int vk) { return vk > 0 ? omui::keyName(vk) : std::string(); }
}  // namespace ui

// ======================================================================================================================
//  Each frame
// ======================================================================================================================
namespace omui {
namespace {
using ui::Item;
using ui::Type;

std::string itemValue(const Item& it) {
    char buf[96];
    switch (it.type) {
    case Type::Int:
        if (!it.i) return "";
        snprintf(buf, sizeof buf, it.fmt ? it.fmt : "%d", *it.i);
        return buf;
    case Type::Float:
        if (!it.f) return "";
        snprintf(buf, sizeof buf, it.fmt ? it.fmt : "%.2f", double(*it.f));
        return buf;
    case Type::List:
        if (!it.i || it.opts.empty()) return "";
        return it.opts[size_t(std::max(0, std::min(*it.i, int(it.opts.size()) - 1)))];
    default:
        return it.value ? it.value() : std::string();
    }
}

Shown valueOf(const Item& it) { return it.type == Type::List && it.rawOpts ? Shown(itemValue(it)) : sayValue(itemValue(it)); }
Shown titleOf(const ui::Menu& m) { return m.asWritten ? Shown(m.title) : say(m.title); }

// Left / Right on an adjustable row (dir -1 / +1). True if the value changed.
bool adjust(Item& it, int dir) {
    if (it.badge == ui::Badge::NA) return false;
    switch (it.type) {
    case Type::Toggle:
        if (!it.b) return false;
        *it.b = !*it.b;
        return true;
    case Type::Int: {
        if (!it.i) return false;
        const int v = std::max(it.imin, std::min(it.imax, *it.i + dir * it.istep));
        if (v == *it.i) return false;
        *it.i = v;
        return true;
    }
    case Type::Float: {
        if (!it.f) return false;
        float v = *it.f + float(dir) * it.fstep;
        v = std::max(it.fmin, std::min(it.fmax, v));
        v = std::round(v / it.fstep) * it.fstep;  // no drift from adding 0.1 many times
        v = std::max(it.fmin, std::min(it.fmax, v));
        if (std::fabs(v - *it.f) < 1e-6f) return false;
        *it.f = v;
        g_slidAt = util::now();
        return true;
    }
    case Type::List: {
        if (!it.i || it.opts.empty()) return false;
        const int n = int(it.opts.size());
        int v = *it.i + dir;
        if (v < 0) v = it.wrap ? n - 1 : 0;
        if (v >= n) v = it.wrap ? 0 : n - 1;
        if (v == *it.i) return false;
        *it.i = v;
        return true;
    }
    default:
        return false;
    }
}


// Enter / A / a click on row `index` of the page on top. Whatever runs may rebuild the page, push or pop: the row is
// copied first, and nothing of it is touched afterwards.
void activate(int index) {
    if (g_onAction) g_onAction();
    if (ui::g_stack.empty()) return;
    ui::Menu& m = ui::get(ui::g_stack.back().id);
    if (index < 0 || index >= int(m.items.size())) return;
    Item& it = m.items[size_t(index)];
    if (it.badge == ui::Badge::NA) return;
    switch (it.type) {
    case Type::Action:
    case Type::Info: {
        auto fn = it.fn;
        if (fn) fn();
        break;
    }
    case Type::Toggle:
    case Type::Int:
    case Type::Float:
    case Type::List: {
        if (it.enter) {
            auto fn = it.enter;
            fn();
        } else if (it.type == Type::Toggle || it.type == Type::List) {
            if (adjust(it, +1)) {
                auto fn = it.fn;
                if (fn) fn();
            }
        }
        break;
    }
    case Type::Link: {
        const int target = it.target;
        auto fn = it.fn;
        if (fn) fn();
        ui::push(target);
        break;
    }
    }
}
void sideways(int index, int dir) {
    if (ui::g_stack.empty()) return;
    ui::Menu& m = ui::get(ui::g_stack.back().id);
    if (index < 0 || index >= int(m.items.size())) return;
    Item& it = m.items[size_t(index)];
    if (it.adjustable()) {
        if (adjust(it, dir)) {
            auto fn = it.fn;
            if (fn) fn();
        }
    } else if (dir > 0 && it.onRight) {
        auto fn = it.onRight;
        fn();
    } else if (dir > 0 && it.type == Type::Link) {
        activate(index);
    }
}

// A navigation key held: once, then again after 0.32 s and every 0.06 s.
bool repeatNav(int slot, bool held, bool pressedNow, float dt) {
    if (pressedNow) {
        g_navWait[slot] = 0.32f;
        return true;
    }
    if (!held) {
        g_navWait[slot] = 0.f;
        return false;
    }
    g_navWait[slot] -= dt;
    if (g_navWait[slot] <= 0.f) {
        g_navWait[slot] = 0.06f;
        return true;
    }
    return false;
}

void readPad() {
    g_padPrev = g_pad;
    util::Pad p{};
    g_havePad = util::padState(&p);
    if (!g_havePad) p = util::Pad{};
    // The left stick stays the game's: you walk with it while the menu is open, and only the d-pad moves through the
    // menu (1.1.0; before, walking also scrolled the menu).
    g_pad = p;
    if (g_havePad && (g_pad.buttons & ~g_padPrev.buttons)) g_usingPad = true;
}
void readMouse() {
    g_mousePrev = g_mouse;
    VhMouse m{};
    m.size = sizeof m;
    g_haveMouse = getMouseState(&m) != FALSE;
    if (!g_haveMouse) m = VhMouse{}, m.size = sizeof m;
    g_mouse = m;
    if (g_haveMouse && ((m.buttons & ~g_mousePrev.buttons) || m.wheel != g_mousePrev.wheel)) g_usingPad = false;
}
bool keyEvent(int vk, bool allowRepeat = false) {
    for (const KeyEvent& e : g_keyEvents)
        if (e.vk == vk && (allowRepeat || !e.repeat)) return true;
    return false;
}

// ---- The open key and pad combo ---------------------------------------------------------------------------------------
#include "padguard.inc"
bool g_undoHit = false;  // the Undo combo or key this frame
bool openPressed() {
    bool hit = false;
    if (g_keys.key > 0 && !typing() && g_modal != Modal::Key && keyEvent(g_keys.key)) hit = true;
    padBegin();
    if (comboCheck(g_openCombo, g_keys.padHold, g_keys.padPress)) hit = true;
    // 1.2.0: Undo's combo (not while the menu is open: there d-pad Down moves, and X is Undo)
    g_undoHit = false;
    if (ui::g_open) g_undoCombo = Combo{};
    else if (comboCheck(g_undoCombo, g_keys.undoPadHold, g_keys.undoPadPress)) g_undoHit = true;
    if (g_keys.undoPadHold == g_keys.padHold && (g_openCombo.used || g_undoCombo.used)) g_openCombo.used = g_undoCombo.used = true;  // the same hold button: used is used
    if (g_kbShown && typing()) G.hide |= XINPUT_GAMEPAD_X | XINPUT_GAMEPAD_Y;  // 1.4.1: Delete and Space there
    wheelPad();
    lockPad();
    padEnd();
    if (g_keys.undoKey > 0 && !typing() && g_modal != Modal::Key && keyEvent(g_keys.undoKey) && ui::keyDown(VK_CONTROL)) g_undoHit = true;
    return hit;
}

// ---- Drawing ---------------------------------------------------------------------------------------------------------
void drawChevron(float x, float cy, float s, uint32_t c, bool left = false) {
    const float d = 5.f * s;
    if (left) {
        drawLine((x + d) / g_winW, (cy - d) / g_winH, x / g_winW, cy / g_winH, 2.f * s / g_winH, c);
        drawLine(x / g_winW, cy / g_winH, (x + d) / g_winW, (cy + d) / g_winH, 2.f * s / g_winH, c);
    } else {
        drawLine((x - d) / g_winW, (cy - d) / g_winH, x / g_winW, cy / g_winH, 2.f * s / g_winH, c);
        drawLine(x / g_winW, cy / g_winH, (x - d) / g_winW, (cy + d) / g_winH, 2.f * s / g_winH, c);
    }
}
// ---- 1.2.0's look: vector icons, gradients and soft shadows, all drawn with ViceHook's shapes (no pictures needed) -----
void lineP(float x1, float y1, float x2, float y2, float w, uint32_t c) {
    if (!(c & 0xFF)) return;
    ink({Ink::LINE, {x1 / g_winW, y1 / g_winH, x2 / g_winW, y2 / g_winH, w / g_winH}, c, 0, 0, 0, 0});
}
void polyP(const std::vector<float>& xy, uint32_t c) {  // pixel points, up to 64
    if (!(c & 0xFF) || xy.size() < 6) return;
    float pts[128];
    const int n = int(std::min<size_t>(64, xy.size() / 2));
    for (int i = 0; i < n; ++i) pts[i * 2] = xy[size_t(i) * 2] / g_winW, pts[i * 2 + 1] = xy[size_t(i) * 2 + 1] / g_winH;
    ink({Ink::POLY, {}, c, 0, n, 0, 0}, pts);
}
void ring(float cx, float cy, float r, float w, uint32_t c, float a0 = 0.f, float a1 = 6.2831853f, int seg = 20) {
    float px = cx + std::cos(a0) * r, py = cy + std::sin(a0) * r;
    for (int i = 1; i <= seg; ++i) {
        const float a = a0 + (a1 - a0) * float(i) / float(seg);
        const float nx = cx + std::cos(a) * r, ny = cy + std::sin(a) * r;
        lineP(px, py, nx, ny, w, c);
        px = nx, py = ny;
    }
}
uint32_t mix(uint32_t a, uint32_t b, float t) {
    t = std::max(0.f, std::min(1.f, t));
    uint32_t o = 0;
    for (int sh = 0; sh < 32; sh += 8) {
        const float va = float((a >> sh) & 255), vb = float((b >> sh) & 255);
        o |= uint32_t(va + (vb - va) * t + 0.5f) << sh;
    }
    return o;
}
// A left-to-right gradient as thin strips (a few, so it costs little).
void hgrad(float x, float y, float w, float h, uint32_t c0, uint32_t c1, int steps = 16) {
    const float sw = w / float(steps);
    for (int i = 0; i < steps; ++i) rect(x + sw * float(i), y, sw + 0.6f, h, mix(c0, c1, (float(i) + 0.5f) / float(steps)));
}
// 1.3.3: the same for see-through colours: strips that meet on whole pixels and never overlap (an overlap shows as a line)
// A soft shadow: rounded rectangles growing outward, each fainter.
void softShadow(float x, float y, float w, float h, float r, float s, float alpha) {
    for (int i = 5; i >= 1; --i) {
        const float g = float(i) * 4.f * s;
        rrect(x - g, y - g + 8 * s, w + 2 * g, h + 2 * g, r + g, withAlpha(0x00000016, alpha));
    }
}
uint32_t violetOf(uint32_t accent) {  // the second colour of the gradients: the accent turned toward violet (a theme's own)
    return g_acc2 ? g_acc2 : mix(accent, 0xA06BFFFF, 0.55f);
}

void drawSwitch(float x, float cy, float on, float s, uint32_t accent, float alpha) {
    const float w = 40.f * s, h = 23.f * s;
    rrect(x - w, cy - h / 2, w, h, h / 2, withAlpha(mix(0xFFFFFF22, accent, on), alpha));
    const float kx = x - w + h / 2 + (w - h) * on;
    circle(kx, cy + 1.f * s, h / 2 - 2.f * s, withAlpha(0x00000040, alpha));
    circle(kx, cy, h / 2 - 3.f * s, withAlpha(mix(0xC9CFDAFF, 0xFFFFFFFF, on), alpha));
}
void drawSlider(float x, float cy, float w, float frac, float s, uint32_t accent, float alpha, bool sel) {
    frac = std::max(0.f, std::min(1.f, frac));
    const float h = 5.f * s;
    rrect(x, cy - h / 2, w, h, h / 2, withAlpha(0xFFFFFF1C, alpha));
    if (frac > 0.f) hgrad(x, cy - h / 2, w * frac, h, withAlpha(violetOf(accent), alpha), withAlpha(accent, alpha), 10);
    if (sel) circle(x + w * frac, cy, 10.f * s, withAlpha((accent & 0xFFFFFF00u) | 0x30, alpha));
    circle(x + w * frac, cy, 7.f * s, withAlpha(0xFFFFFFFF, alpha));
}
enum Icon { I_NONE, I_HANGER, I_PERSON, I_SPARKLE, I_SHIRT, I_SLIDERS, I_RESTORE, I_GEAR, I_PAD, I_PALETTE, I_INFO,
            I_PICTURE, I_FACE, I_COPY, I_GRID, I_HOME, I_SWAP, I_CLAP,
            // 1.3.3 (Nate: "give everything an icon except for clothes and bulk stuff. only options")
            I_PLAY, I_STOP, I_MOVE, I_TURN, I_TRASH, I_SAVE, I_PLUS, I_SEARCH, I_LOCK, I_SWITCH, I_LIST, I_GO, I_DICE, I_BONE, I_POSE, I_SUN,
            I_PEOPLE };  // 1.4.1 (Nate: one person for SP, "the 3 people multiplayer logo" for MP)
Icon iconOfPage(const std::string& image) {
    static const std::pair<const char*, Icon> kMap[] = {
        {"home", I_HOME}, {"folder", I_LIST}, {"my_outfits", I_PERSON}, {"my_bodies", I_PERSON}, {"my_both", I_PERSON}, {"mp_outfits", I_PEOPLE}, {"mp_both", I_PEOPLE}, {"wardrobe", I_SHIRT},
        {"body_shape", I_SLIDERS}, {"restore_failsafe", I_RESTORE}, {"settings", I_GEAR}, {"settings_controls", I_PAD},
        {"settings_appearance", I_PALETTE}, {"settings_about", I_INFO}, {"settings_pictures", I_PICTURE},
        {"face_body", I_FACE}, {"face_swap", I_FACE}, {"body_swap", I_SWAP}, {"copy_outfit", I_COPY}, {"wardrobe_clothing", I_SHIRT}, {"wardrobe_clothing_search", I_SEARCH},
        {"wardrobe_live_clothing", I_SHIRT}, {"wardrobe_body", I_FACE}, {"wardrobe_live_body", I_FACE},
        {"wardrobe_wearing", I_HANGER}, {"wardrobe_live_wearing", I_HANGER}, {"wardrobe_live_looks", I_SPARKLE},
        {"wardrobe_more", I_GRID}, {"wardrobe_outfits", I_HANGER}, {"wardrobe_live_outfits", I_HANGER},
        {"wardrobe_layers", I_GRID}, {"weather_fix", I_RESTORE}, {"director", I_CLAP}, {"director_people", I_PERSON},
        {"director_anims", I_SPARKLE}, {"director_outfits", I_HANGER}, {"director_pose", I_POSE}, {"director_pose_step", I_SLIDERS}, {"game_slots", I_HANGER},
        {"director_place", I_MOVE}, {"director_dress", I_SHIRT}, {"settings_theme", I_PALETTE}, {"settings_themes", I_SAVE}, {"settings_themes_ready", I_SPARKLE}, {"settings_theme_colours", I_PALETTE}, {"settings_theme_style", I_SLIDERS}, {"weather", I_SUN}, {"weather_snow", I_SLIDERS}, {"director_scenes", I_CLAP}, {"director_sizes", I_BONE}, {"director_poses", I_SAVE}};
    for (const auto& k : kMap)
        if (image == k.first) return k.second;
    return I_NONE;
}
// 1.3.3: pages that are long lists of things (clothes, people, animations, saved entries, colours): their entries have no
// icon, only the option rows on them (Search..., Save..., Take Off..., Delete...).
bool bulkPage(const ui::Menu& m) {
    static const char* const kBulk[] = {"director_anim_list", "director_people_list", "director_outfits", "ready_outfits_list",
        "ready_outfits_looks", "swap_list", "swap_pick", "makeup_people", "wardrobe_category", "wardrobe_live_category",
        "wardrobe_extra_group", "wardrobe_clothing_search", "wardrobe_wearing", "wardrobe_live_wearing", "wardrobe_outfits", "wardrobe_live_outfits",
        "wardrobe_live_looks", "director_poses", "director_scenes", "settings_themes", "wardrobe_outfit_delete", "wardrobe_outfits_delete", "wardrobe_ped", "my_outfits", "my_bodies",
        "my_both", "mp_outfits", "mp_both"};
    for (const char* b : kBulk)
        if (m.image == b) return true;
    if (!m.image.empty()) return false;
    int actions = 0;
    for (const ui::Item& it : m.items) actions += it.type == Type::Action;
    return actions >= 15;
}
// An option's icon by its words (1.3.3): what it does, then what it's about.
Icon iconOfWords(const std::string& label, bool commandsOnly) {
    const std::string l = util::lower(label);
    auto starts = [&l](std::initializer_list<const char*> w) { for (const char* x : w) if (l.rfind(x, 0) == 0) return true; return false; };
    auto has = [&l](std::initializer_list<const char*> w) { for (const char* x : w) if (l.find(x) != std::string::npos) return true; return false; };
    if (starts({"search", "find", "type "})) return I_SEARCH;
    if (starts({"undo", "reset", "restore", "put back", "put clothes back", "back to", "go back", "fix "})) return I_RESTORE;
    if (starts({"remove", "delete", "clear", "take off", "forget"})) return I_TRASH;
    if (starts({"save", "replace the saved"})) return I_SAVE;
    if (starts({"add", "new ", "make "})) return I_PLUS;
    if (starts({"copy", "clone", "share", "paste", "load a code", "import"})) return I_COPY;
    if (starts({"stop"})) return I_STOP;
    if (starts({"play", "pose live", "start"})) return I_PLAY;
    if (starts({"random", "shuffle", "surprise"})) return I_DICE;
    if (starts({"hold", "freeze", "lock", "keep"})) return I_LOCK;
    if (commandsOnly) return starts({"wear", "dress", "put on"}) ? I_SHIRT : I_NONE;
    if (starts({"move", "bring", "step", "walk"})) return I_MOVE;
    if (starts({"turn", "face ", "rotate", "mirror", "twist", "spin"})) return I_TURN;
    if (starts({"wear", "dress", "put on", "next look", "clothing"})) return I_SHIRT;
    if (has({"part size", "body part", "bone", "limb"})) return I_BONE;
    if (has({"makeup", "colour", "color", "tint", "theme"})) return I_PALETTE;
    if (has({"hair", "face", "beard", "eye", "brow"})) return I_FACE;
    if (has({"outfit", "wardrobe"})) return I_HANGER;
    if (has({"anim"})) return I_SPARKLE;
    if (has({"who", "person", "people", "someone", "everyone", "swap"})) return I_PERSON;
    if (has({"picture", "photo", "preview"})) return I_PICTURE;
    if (has({"key", "button", "bind", "controller", "pad"})) return I_PAD;
    return I_NONE;
}
// A row's icon: a link's page's; any other option's by its words, then by its kind (1.3.3: every option has one).
Icon iconOfRow(const ui::Item& it, bool bulk) {
    if (it.type == Type::Link) {
        if (it.target < 0 || it.target >= ui::menuCount()) return I_NONE;
        const ui::Menu& pg = ui::get(it.target);
        if (const Icon ic = iconOfPage(pg.image)) return ic;
        if (bulk) return iconOfWords(it.label, true);  // an entry of a list (a saved outfit, a group of people)
        // 1.3.2 (Nate: "make sure every catergory has an icon next to it"): a page with no icon of its own gets one by what
        // it's about (its picture's name, then its title), and any other page the grid.
        const std::string key = util::lower(pg.image + " " + pg.title + " " + it.label);
        auto has = [&key](std::initializer_list<const char*> w) { for (const char* x : w) if (key.find(x) != std::string::npos) return true; return false; };
        if (has({"makeup"})) return I_PALETTE;
        if (has({"hair", "face", "swap_pick"})) return I_FACE;
        if (has({"outfit", "wearing", "wardrobe", "save current"})) return I_HANGER;
        if (has({"cloth", "wear by", "piece"})) return I_SHIRT;
        if (has({"anim", "look"})) return I_SPARKLE;
        if (has({"part size", "bone", "limb"})) return I_BONE;
        if (has({"pose"})) return I_POSE;
        if (has({"people", "person", "someone", "swap"})) return I_PERSON;
        if (has({"bounce", "fit", "shape", "body", "slider"})) return I_SLIDERS;
        if (has({"setting", "option", "advanced"})) return I_GEAR;
        if (has({"restore", "fix", "undo"})) return I_RESTORE;
        if (has({"about", "credit", "help"})) return I_INFO;
        if (has({"colour", "color", "theme"})) return I_PALETTE;
        return I_GRID;
    }
    if (bulk) return it.type == Type::Action ? iconOfWords(it.label, true) : I_NONE;
    if (it.label.rfind("Clone ", 0) == 0) return I_COPY;
    if (it.label.rfind("Reset to ", 0) == 0) return I_HOME;
    if (const Icon ic = iconOfWords(it.label, false)) return ic;
    switch (it.type) {
    case Type::Toggle: return I_SWITCH;
    case Type::Int:
    case Type::Float: return I_SLIDERS;
    case Type::List: return I_LIST;
    case Type::Info: return I_INFO;
    default: return I_GO;
    }
}
// The icons: drawn in a box of size S around cx, cy, in colour c (bg: the colour behind, for holes).
void drawIcon(Icon ic, float cx, float cy, float S, uint32_t c, uint32_t bg) {
    const float t = std::max(1.2f, S * 0.095f);
    auto P = [&](std::initializer_list<float> v) {
        std::vector<float> o;
        size_t i = 0;
        for (float f : v) o.push_back((i++ % 2 == 0 ? cx : cy) + f * S);
        return o;
    };
    switch (ic) {
    case I_HANGER:
        lineP(cx, cy - 0.18f * S, cx, cy - 0.3f * S, t, c);
        ring(cx, cy - 0.38f * S, 0.09f * S, t, c, 1.6f, 1.6f + 4.4f, 8);
        lineP(cx, cy - 0.18f * S, cx + 0.48f * S, cy + 0.2f * S, t, c);
        lineP(cx, cy - 0.18f * S, cx - 0.48f * S, cy + 0.2f * S, t, c);
        lineP(cx - 0.5f * S, cy + 0.2f * S, cx + 0.5f * S, cy + 0.2f * S, t, c);
        break;
    case I_PERSON: {
        circle(cx, cy - 0.24f * S, 0.17f * S, c);
        std::vector<float> b;
        for (int i = 0; i <= 12; ++i) {
            const float a = 3.1415927f + 3.1415927f * float(i) / 12.f;
            b.push_back(cx + std::cos(a) * 0.36f * S), b.push_back(cy + 0.44f * S + std::sin(a) * 0.4f * S);
        }
        polyP(b, c);
        break;
    }
    case I_PEOPLE: {  // one in front, one at each shoulder
        auto person = [&](float x, float head, float r, float w, float h) {
            circle(x, cy + head * S, r * S, c);
            std::vector<float> b;
            for (int i = 0; i <= 12; ++i) {
                const float a = 3.1415927f + 3.1415927f * float(i) / 12.f;
                b.push_back(x + std::cos(a) * w * S), b.push_back(cy + 0.42f * S + std::sin(a) * h * S);
            }
            polyP(b, c);
        };
        person(cx, -0.24f, 0.15f, 0.23f, 0.42f);
        person(cx - 0.4f * S, -0.08f, 0.105f, 0.14f, 0.32f);
        person(cx + 0.4f * S, -0.08f, 0.105f, 0.14f, 0.32f);
        break;
    }
    case I_SPARKLE: {
        auto star = [&](float x, float y, float r) {
            polyP({x, y - r, x + r * 0.22f, y - r * 0.22f, x + r, y, x + r * 0.22f, y + r * 0.22f, x, y + r, x - r * 0.22f,
                   y + r * 0.22f, x - r, y, x - r * 0.22f, y - r * 0.22f}, c);
        };
        star(cx - 0.08f * S, cy + 0.06f * S, 0.42f * S);
        star(cx + 0.32f * S, cy - 0.3f * S, 0.18f * S);
        break;
    }
    case I_SHIRT:
        polyP(P({-0.14f, -0.42f, -0.34f, -0.36f, -0.52f, -0.1f, -0.36f, 0.0f, -0.28f, -0.1f, -0.28f, 0.44f, 0.28f, 0.44f, 0.28f,
                 -0.1f, 0.36f, 0.0f, 0.52f, -0.1f, 0.34f, -0.36f, 0.14f, -0.42f, 0.0f, -0.3f}), c);
        break;
    case I_SLIDERS:
        for (int i = 0; i < 3; ++i) {
            const float y = cy + (float(i) - 1.f) * 0.32f * S, k = cx + (i == 0 ? -0.18f : i == 1 ? 0.2f : -0.04f) * S;
            lineP(cx - 0.46f * S, y, cx + 0.46f * S, y, t, c);
            circle(k, y, 0.11f * S, c);
        }
        break;
    case I_RESTORE:
        ring(cx, cy, 0.36f * S, t, c, 0.7f, 0.7f + 5.0f, 16);
        polyP({cx + std::cos(0.7f) * 0.36f * S - 0.16f * S, cy + std::sin(0.7f) * 0.36f * S - 0.04f * S,
               cx + std::cos(0.7f) * 0.36f * S + 0.12f * S, cy + std::sin(0.7f) * 0.36f * S - 0.08f * S,
               cx + std::cos(0.7f) * 0.36f * S + 0.0f, cy + std::sin(0.7f) * 0.36f * S + 0.2f * S}, c);
        break;
    case I_GEAR:
        for (int i = 0; i < 8; ++i) {
            const float a = 0.3927f * 2.f * float(i), ca = std::cos(a), sa = std::sin(a);
            const float w = 0.09f * S, r0 = 0.25f * S, r1 = 0.47f * S;
            polyP({cx + ca * r0 - sa * w, cy + sa * r0 + ca * w, cx + ca * r1 - sa * w, cy + sa * r1 + ca * w, cx + ca * r1 + sa * w,
                   cy + sa * r1 - ca * w, cx + ca * r0 + sa * w, cy + sa * r0 - ca * w}, c);
        }
        circle(cx, cy, 0.33f * S, c);
        circle(cx, cy, 0.13f * S, bg);
        break;
    case I_PAD:
        rrect(cx - 0.48f * S, cy - 0.26f * S, 0.96f * S, 0.52f * S, 0.22f * S, c);
        lineP(cx - 0.3f * S, cy, cx - 0.1f * S, cy, t, bg);
        lineP(cx - 0.2f * S, cy - 0.1f * S, cx - 0.2f * S, cy + 0.1f * S, t, bg);
        circle(cx + 0.16f * S, cy + 0.04f * S, 0.05f * S, bg);
        circle(cx + 0.28f * S, cy - 0.06f * S, 0.05f * S, bg);
        break;
    case I_PALETTE:
        circle(cx, cy, 0.44f * S, c);
        circle(cx - 0.16f * S, cy - 0.16f * S, 0.07f * S, bg);
        circle(cx + 0.12f * S, cy - 0.2f * S, 0.07f * S, bg);
        circle(cx + 0.22f * S, cy + 0.06f * S, 0.07f * S, bg);
        circle(cx - 0.08f * S, cy + 0.2f * S, 0.1f * S, bg);
        break;
    case I_INFO:
        ring(cx, cy, 0.42f * S, t, c);
        circle(cx, cy - 0.18f * S, 0.06f * S, c);
        lineP(cx, cy - 0.04f * S, cx, cy + 0.24f * S, t * 1.1f, c);
        break;
    case I_PICTURE:
        lineP(cx - 0.46f * S, cy - 0.34f * S, cx + 0.46f * S, cy - 0.34f * S, t, c);
        lineP(cx + 0.46f * S, cy - 0.34f * S, cx + 0.46f * S, cy + 0.34f * S, t, c);
        lineP(cx + 0.46f * S, cy + 0.34f * S, cx - 0.46f * S, cy + 0.34f * S, t, c);
        lineP(cx - 0.46f * S, cy + 0.34f * S, cx - 0.46f * S, cy - 0.34f * S, t, c);
        polyP(P({-0.36f, 0.26f, -0.1f, -0.06f, 0.06f, 0.12f, 0.18f, 0.02f, 0.38f, 0.26f}), c);
        circle(cx + 0.2f * S, cy - 0.14f * S, 0.07f * S, c);
        break;
    case I_FACE:
        ring(cx, cy, 0.42f * S, t, c);
        circle(cx - 0.14f * S, cy - 0.08f * S, 0.055f * S, c);
        circle(cx + 0.14f * S, cy - 0.08f * S, 0.055f * S, c);
        ring(cx, cy + 0.02f * S, 0.2f * S, t, c, 0.5f, 2.64f, 6);
        break;
    case I_COPY:
        rrect(cx - 0.3f * S, cy - 0.4f * S, 0.56f * S, 0.62f * S, 0.08f * S, c);
        rrect(cx - 0.22f * S, cy - 0.32f * S, 0.4f * S, 0.46f * S, 0.05f * S, bg);
        rrect(cx - 0.12f * S, cy - 0.18f * S, 0.56f * S, 0.62f * S, 0.08f * S, c);
        break;
    case I_GRID:
        for (int i = 0; i < 4; ++i)
            rrect(cx + (i % 2 ? 0.06f : -0.42f) * S, cy + (i / 2 ? 0.06f : -0.42f) * S, 0.36f * S, 0.36f * S, 0.08f * S, c);
        break;
    case I_SWAP:  // two arrows, one each way
        lineP(cx - 0.42f * S, cy - 0.16f * S, cx + 0.38f * S, cy - 0.16f * S, t, c);
        lineP(cx + 0.2f * S, cy - 0.32f * S, cx + 0.4f * S, cy - 0.16f * S, t, c);
        lineP(cx + 0.42f * S, cy + 0.16f * S, cx - 0.38f * S, cy + 0.16f * S, t, c);
        lineP(cx - 0.2f * S, cy + 0.32f * S, cx - 0.4f * S, cy + 0.16f * S, t, c);
        break;
    case I_CLAP:  // a clapperboard (1.3.2, the Director)
        rrect(cx - 0.44f * S, cy - 0.08f * S, 0.88f * S, 0.5f * S, 0.06f * S, c);
        polyP(P({-0.46f, -0.16f, 0.4f, -0.42f, 0.44f, -0.28f, -0.42f, -0.02f}), c);
        lineP(cx - 0.2f * S, cy - 0.2f * S, cx - 0.12f * S, cy - 0.06f * S, t, bg);
        lineP(cx + 0.08f * S, cy - 0.28f * S, cx + 0.16f * S, cy - 0.14f * S, t, bg);
        break;
    case I_HOME:
        polyP(P({0.f, -0.46f, 0.48f, -0.04f, 0.34f, -0.04f, 0.34f, 0.42f, -0.34f, 0.42f, -0.34f, -0.04f, -0.48f, -0.04f}), c);
        rrect(cx - 0.09f * S, cy + 0.12f * S, 0.18f * S, 0.3f * S, 0.03f * S, bg);
        break;
    case I_PLAY:
        polyP(P({-0.26f, -0.4f, 0.42f, 0.f, -0.26f, 0.4f}), c);
        break;
    case I_STOP:
        rrect(cx - 0.32f * S, cy - 0.32f * S, 0.64f * S, 0.64f * S, 0.1f * S, c);
        break;
    case I_MOVE:  // four arrows
        lineP(cx - 0.44f * S, cy, cx + 0.44f * S, cy, t, c);
        lineP(cx, cy - 0.44f * S, cx, cy + 0.44f * S, t, c);
        polyP(P({0.48f, 0.f, 0.3f, -0.14f, 0.3f, 0.14f}), c);
        polyP(P({-0.48f, 0.f, -0.3f, 0.14f, -0.3f, -0.14f}), c);
        polyP(P({0.f, -0.48f, 0.14f, -0.3f, -0.14f, -0.3f}), c);
        polyP(P({0.f, 0.48f, -0.14f, 0.3f, 0.14f, 0.3f}), c);
        break;
    case I_TURN:  // a curved arrow, the other way round from the restore one
        ring(cx, cy + 0.04f * S, 0.34f * S, t, c, 3.6f, 3.6f + 4.6f, 16);
        polyP(P({-0.42f, -0.36f, -0.12f, -0.3f, -0.36f, -0.08f}), c);
        break;
    case I_TRASH:
        rrect(cx - 0.3f * S, cy - 0.2f * S, 0.6f * S, 0.62f * S, 0.08f * S, c);
        lineP(cx - 0.42f * S, cy - 0.3f * S, cx + 0.42f * S, cy - 0.3f * S, t, c);
        lineP(cx - 0.1f * S, cy - 0.42f * S, cx + 0.1f * S, cy - 0.42f * S, t, c);
        lineP(cx - 0.1f * S, cy - 0.08f * S, cx - 0.1f * S, cy + 0.3f * S, t, bg);
        lineP(cx + 0.1f * S, cy - 0.08f * S, cx + 0.1f * S, cy + 0.3f * S, t, bg);
        break;
    case I_SAVE:  // a disk
        rrect(cx - 0.4f * S, cy - 0.4f * S, 0.8f * S, 0.8f * S, 0.1f * S, c);
        rrect(cx - 0.22f * S, cy - 0.4f * S, 0.4f * S, 0.26f * S, 0.03f * S, bg);
        rrect(cx - 0.24f * S, cy + 0.06f * S, 0.48f * S, 0.26f * S, 0.04f * S, bg);
        break;
    case I_PLUS:
        lineP(cx - 0.38f * S, cy, cx + 0.38f * S, cy, t * 1.3f, c);
        lineP(cx, cy - 0.38f * S, cx, cy + 0.38f * S, t * 1.3f, c);
        break;
    case I_SEARCH:
        ring(cx - 0.08f * S, cy - 0.08f * S, 0.26f * S, t, c);
        lineP(cx + 0.12f * S, cy + 0.12f * S, cx + 0.42f * S, cy + 0.42f * S, t * 1.3f, c);
        break;
    case I_LOCK:
        ring(cx, cy - 0.12f * S, 0.2f * S, t, c, 3.1415927f, 6.2831853f, 10);
        lineP(cx - 0.2f * S, cy - 0.12f * S, cx - 0.2f * S, cy, t, c);
        lineP(cx + 0.2f * S, cy - 0.12f * S, cx + 0.2f * S, cy, t, c);
        rrect(cx - 0.34f * S, cy - 0.02f * S, 0.68f * S, 0.46f * S, 0.08f * S, c);
        break;
    case I_SWITCH:  // a little on/off switch
        rrect(cx - 0.46f * S, cy - 0.24f * S, 0.92f * S, 0.48f * S, 0.24f * S, c);
        circle(cx + 0.2f * S, cy, 0.16f * S, bg);
        break;
    case I_LIST:  // three lines with dots
        for (int i = 0; i < 3; ++i) {
            const float y = cy + (float(i) - 1.f) * 0.3f * S;
            circle(cx - 0.36f * S, y, 0.07f * S, c);
            lineP(cx - 0.18f * S, y, cx + 0.44f * S, y, t, c);
        }
        break;
    case I_GO:  // a chevron in a ring: do it
        ring(cx, cy, 0.42f * S, t, c);
        lineP(cx - 0.08f * S, cy - 0.18f * S, cx + 0.12f * S, cy, t, c);
        lineP(cx + 0.12f * S, cy, cx - 0.08f * S, cy + 0.18f * S, t, c);
        break;
    case I_DICE:
        rrect(cx - 0.38f * S, cy - 0.38f * S, 0.76f * S, 0.76f * S, 0.14f * S, c);
        circle(cx - 0.18f * S, cy - 0.18f * S, 0.07f * S, bg);
        circle(cx, cy, 0.07f * S, bg);
        circle(cx + 0.18f * S, cy + 0.18f * S, 0.07f * S, bg);
        break;
    case I_SUN:  // a sun behind a cloud
        circle(cx - 0.12f * S, cy - 0.12f * S, 0.24f * S, c);
        for (int i = 0; i < 6; ++i) {
            const float a = 3.6f + 0.42f * float(i);
            lineP(cx - 0.12f * S + std::cos(a) * 0.32f * S, cy - 0.12f * S + std::sin(a) * 0.32f * S,
                  cx - 0.12f * S + std::cos(a) * 0.44f * S, cy - 0.12f * S + std::sin(a) * 0.44f * S, t, c);
        }
        circle(cx + 0.06f * S, cy + 0.2f * S, 0.2f * S, bg);
        circle(cx + 0.06f * S, cy + 0.2f * S, 0.16f * S, c);
        circle(cx + 0.28f * S, cy + 0.24f * S, 0.14f * S, c);
        rrect(cx - 0.12f * S, cy + 0.22f * S, 0.54f * S, 0.16f * S, 0.08f * S, c);
        break;
    case I_POSE:  // a figure with an arm up and a knee bent
        circle(cx + 0.02f * S, cy - 0.36f * S, 0.11f * S, c);
        lineP(cx, cy - 0.22f * S, cx - 0.04f * S, cy + 0.1f * S, t * 1.2f, c);
        lineP(cx, cy - 0.16f * S, cx + 0.3f * S, cy - 0.44f * S, t, c);
        lineP(cx, cy - 0.16f * S, cx - 0.32f * S, cy - 0.02f * S, t, c);
        lineP(cx - 0.04f * S, cy + 0.1f * S, cx - 0.26f * S, cy + 0.44f * S, t, c);
        lineP(cx - 0.04f * S, cy + 0.1f * S, cx + 0.24f * S, cy + 0.16f * S, t, c);
        lineP(cx + 0.24f * S, cy + 0.16f * S, cx + 0.22f * S, cy + 0.46f * S, t, c);
        break;
    case I_BONE:  // a bone
        lineP(cx - 0.26f * S, cy + 0.26f * S, cx + 0.26f * S, cy - 0.26f * S, t * 1.6f, c);
        circle(cx - 0.36f * S, cy + 0.2f * S, 0.1f * S, c), circle(cx - 0.2f * S, cy + 0.36f * S, 0.1f * S, c);
        circle(cx + 0.36f * S, cy - 0.2f * S, 0.1f * S, c), circle(cx + 0.2f * S, cy - 0.36f * S, 0.1f * S, c);
        break;
    default:
        break;
    }
}
// The d-pad with the direction to press lit (Nate, on the triangle that was here: make it look like "left on the d pad" "instead
// of a pause looking button"). lit: XINPUT_GAMEPAD_DPAD_* bits. Returns its width.
float drawDpad(float x, float cy, int lit, float s, float alpha) {
    const float r = 10.5f * s, a = 3.6f * s, cx = x + r;  // half its size, half an arm's width
    const uint32_t off = withAlpha((C_TEXT & 0xFFFFFF00u) | 0x4C, alpha), on = withAlpha(mix(accentColour(), 0xFFFFFFFF, 0.25f), alpha);
    rect(cx - a, cy - a, 2 * a, 2 * a, off);
    auto arm = [&](int bit, float dx, float dy) {
        const uint32_t c = (lit & bit) ? on : off;
        const float g = 0.8f * s, len = r - a - g;  // a hair's gap to the middle, so the lit arm stands out
        if (dx != 0) rrect(dx > 0 ? cx + a + g : cx - r, cy - a, len, 2 * a, 1.6f * s, c);
        else rrect(cx - a, dy > 0 ? cy + a + g : cy - r, 2 * a, len, 1.6f * s, c);
    };
    arm(XINPUT_GAMEPAD_DPAD_UP, 0, -1), arm(XINPUT_GAMEPAD_DPAD_DOWN, 0, 1);
    arm(XINPUT_GAMEPAD_DPAD_LEFT, -1, 0), arm(XINPUT_GAMEPAD_DPAD_RIGHT, 1, 0);
    return 2 * r;
}
// A key or a button as it looks on the pad or keyboard, then what it does; returns the x after it. dpad: the d-pad with these
// directions lit in place of a button (on the keyboard: the key).
float drawControl(float x, float cy, const std::string& key, const std::string& what, float s, float alpha, bool pad, int family, int dpad = 0) {
    const float fs = 11.5f * s;
    if (pad && dpad) {
        x += drawDpad(x, cy, dpad, s, alpha);
    } else if (pad) {
        uint32_t c = 0x6E7790FF;
        if (family == 1) c = key == "Cross" ? 0x5B8CFFFF : key == "Circle" ? 0xFF6B6BFF : key == "Square" ? 0xE58AD8FF : key == "Triangle" ? 0x4FD1A5FF : 0x9AA3B5FF;
        else c = key == "A" ? 0x3ECF8EFF : key == "B" ? 0xFF6B6BFF : key == "X" ? 0x5B8CFFFF : key == "Y" ? 0xF5B02EFF : 0x9AA3B5FF;
        const bool round = key.size() <= 1 || key == "Cross" || key == "Circle" || key == "Square" || key == "Triangle";
        if (round) {
            circle(x + 9 * s, cy, 9 * s, withAlpha((c & 0xFFFFFF00u) | 0x30, alpha));
            ring(x + 9 * s, cy, 9 * s, 1.2f * s, withAlpha(c, alpha), 0.f, 6.2831853f, 16);
            if (key == "Cross") {
                lineP(x + 5.5f * s, cy - 3.5f * s, x + 12.5f * s, cy + 3.5f * s, 1.6f * s, withAlpha(c, alpha));
                lineP(x + 12.5f * s, cy - 3.5f * s, x + 5.5f * s, cy + 3.5f * s, 1.6f * s, withAlpha(c, alpha));
            } else if (key == "Circle") {
                ring(x + 9 * s, cy, 4 * s, 1.6f * s, withAlpha(c, alpha), 0.f, 6.2831853f, 12);
            } else if (key == "Triangle") {
                const float cx = x + 9 * s, up = cy - 4.2f * s, down = cy + 2.8f * s, h = 4.2f * s;
                lineP(cx, up, cx + h, down, 1.5f * s, withAlpha(c, alpha));
                lineP(cx + h, down, cx - h, down, 1.5f * s, withAlpha(c, alpha));
                lineP(cx - h, down, cx, up, 1.5f * s, withAlpha(c, alpha));
            } else if (key == "Square") {
                const float h = 3.6f * s, cx = x + 9 * s;
                lineP(cx - h, cy - h, cx + h, cy - h, 1.5f * s, withAlpha(c, alpha));
                lineP(cx + h, cy - h, cx + h, cy + h, 1.5f * s, withAlpha(c, alpha));
                lineP(cx + h, cy + h, cx - h, cy + h, 1.5f * s, withAlpha(c, alpha));
                lineP(cx - h, cy + h, cx - h, cy - h, 1.5f * s, withAlpha(c, alpha));
            } else {
                text(key, x + 9 * s, cy, 10.5f * s, withAlpha(c, alpha), 1, F_HEAD);
            }
            x += 18 * s;
        } else {
            const float kw = textW(key, 10.5f * s, F_HEAD) + 12 * s;
            rrect(x, cy - 9 * s, kw, 18 * s, 9 * s, withAlpha(0xFFFFFF14, alpha));
            text(key, x + kw / 2, cy, 10.5f * s, withAlpha(C_DIM, alpha), 1, F_HEAD);
            x += kw;
        }
    } else {
        const float kw = std::max(20 * s, textW(key, 10.5f * s, F_HEAD) + 12 * s);
        rrect(x, cy - 9.5f * s, kw, 20 * s, 5 * s, withAlpha(0xFFFFFF0E, alpha));
        rrect(x, cy + 8 * s, kw, 2 * s, 1 * s, withAlpha(0x00000050, alpha));
        text(key, x + kw / 2, cy, 10.5f * s, withAlpha(C_DIM, alpha), 1, F_HEAD);
        x += kw;
    }
    text(what, x + 6 * s, cy, fs, withAlpha(C_MUTED, alpha));
    return x + 6 * s + textW(what, fs) + 14 * s;
}

std::string g_hoverHint;
int g_hoverRow = -1;
float g_selY = -1.f;            // where the selection's highlight is drawn (it slides to the selected row)
int g_selFor = -1;              // the page it's on (a new page: it starts on the row, no slide)
double g_lastDraw = 0;
std::unordered_map<const void*, float> g_switchAnim;  // each switch's knob, 0 off .. 1 on, as it moves
void drawPanel(float alpha) {
    if (ui::g_stack.empty()) return;
    ui::Frame& fr = ui::g_stack.back();
    ui::Menu& m = ui::get(fr.id);
    computeLayout(m, fr);
    const Layout& l = g_l;
    const float s = l.s;
    const uint32_t accent = accentColour(), accent2 = violetOf(accent);
    const float slide = (1.f - alpha) * 22.f * s * (g_look.side == 0 ? -1.f : 1.f);
    const float x = l.x + slide, y = l.y;
    const float dt = float(std::min(0.1, std::max(0.0, g_now - g_lastDraw)));
    g_lastDraw = g_now;

    // the card: a soft shadow, the game blurred behind it where ViceHook can, the glass, a hairline
    softShadow(x, y, l.w, l.totalH, 20.f * s, s, alpha);
    if (g_look.blur)
        if (DrawBlurFn blur = blurFn()) blur(x / g_winW, y / g_winH, l.w / g_winW, l.totalH / g_winH, 0.012f, 0);
    if (C_EDGE & 0xFF) rrect(x - 1, y - 1, l.w + 2, l.totalH + 2, 18.f * s * g_round + 1.f, withAlpha(C_EDGE, alpha));
    rrect(x, y, l.w, l.totalH, 18.f * s * g_round, withAlpha(g_look.blur && blurFn() ? C_PANEL : C_PANEL_SOLID, alpha));

    // header: an accent light, the logo, the brand, the page's icon and title, where you are, and the count
    rrect(x, y, l.w, l.headH, 18.f * s * g_round, withAlpha(C_HEADER, alpha));
    rect(x, y + l.headH - 18.f * s * g_round, l.w, 18.f * s * g_round, withAlpha(C_HEADER, alpha));
    // 1.3.3: the header's style (a theme's): the glow, flat, or a band of the two accents across it
    if (g_headerStyle == 2) {  // a band from the accent to the second accent, inside the rounded corners: one wash, then
        // layers of the second accent from further and further right (no strips side by side, so no seams between them)
        const float r = 18.f * s * g_round * 0.7f;
        auto band = [&](float bx, float by, float bw, float bh) {
            rect(bx, by, bw, bh, withAlpha((accent & 0xFFFFFF00u) | 0x26, alpha));
            for (int i = 1; i <= 12; ++i) {
                const float x0 = bx + bw * float(i) / 13.f;
                rect(x0, by, bx + bw - x0, bh, withAlpha((accent2 & 0xFFFFFF00u) | 0x07, alpha));
            }
        };
        if (r > 0) band(x + r, y + 1, l.w - 2 * r, r);
        band(x + 1, y + 1 + r, l.w - 2, l.headH - 2 - r);
    }
    // 1.3.3: the two soft glow blobs at the header's right are gone (they looked blurry in game); the theme's header
    // light is a faint even tint toward the right instead, as the app's preview draws it
    if (g_headerStyle == 0 && g_glowK > 0.f) {
        const uint32_t a = uint32_t(0x16 * g_glowK), c0 = withAlpha(accent & 0xFFFFFF00u, alpha), c1 = withAlpha((accent & 0xFFFFFF00u) | a, alpha);
        const float r = 18.f * s * g_round, mid = x + l.w * 0.72f;  // rises, then fades before the rounded corner
        hgrad(x + l.w * 0.4f, y + 1, mid - (x + l.w * 0.4f), l.headH - 2, c0, c1, 16);
        hgrad(mid, y + 1, (x + l.w - r) - mid, l.headH - 2, c1, c0, 16);
    }
    if (g_topLine) hgrad(x + 18 * s, y, l.w - 36 * s, 2.5f * s, withAlpha(accent, alpha), withAlpha(accent2, alpha), 24);
    // the logo: a rounded square in the accent's gradient with a hanger in it
    const float lg = 22 * s, lx0 = x + 20 * s, ly0 = y + 16 * s;
    rrect(lx0, ly0, lg, lg, 6.5f * s, withAlpha(accent, alpha));
    rrect(lx0 + lg * 0.45f, ly0, lg * 0.55f, lg, 6.5f * s, withAlpha((accent2 & 0xFFFFFF00u) | 0x90, alpha));
    drawIcon(I_HANGER, lx0 + lg / 2, ly0 + lg / 2 + 1 * s, lg * 0.62f, withAlpha(0xFFFFFFFF, alpha), withAlpha(accent, alpha));
    text(g_brand, lx0 + lg + 9 * s, ly0 + lg / 2, 11.f * s, withAlpha(mix(accent, 0xFFFFFFFF, 0.35f), alpha), 0, F_HEAD);
    const std::string title = m.title.empty() ? std::string("Menu") : m.title;
    const Icon pageIcon = iconOfPage(m.image);
    float tx = x + 20 * s;
    if (pageIcon != I_NONE) {
        drawIcon(pageIcon, tx + 11 * s, y + 66 * s, 20 * s, withAlpha(C_TEXT, alpha), withAlpha(C_HEADER, alpha));
        tx += 32 * s;
    }
    const int n = int(m.items.size());
    const std::string count = n ? util::fmt("%d / %d", fr.sel + 1, n) : std::string();
    const float cw = count.empty() ? 0.f : textW(count, 11.5f * s, F_HEAD) + 18 * s;
    text(fit(m.asWritten ? Shown(title) : say(title), x + l.w - 30 * s - cw - tx, 25.f * s, F_HEAD), tx, y + 66 * s, 25.f * s, withAlpha(C_TEXT, alpha), 0, F_HEAD);
    if (!count.empty()) {
        rrect(x + l.w - 20 * s - cw, y + 56 * s, cw, 20 * s, 10 * s, withAlpha(0xFFFFFF10, alpha));
        text(count, x + l.w - 20 * s - cw / 2, y + 66 * s, 11.5f * s, withAlpha(C_DIM, alpha), 1, F_HEAD);
    }
    std::string crumb;
    for (size_t i = 0; i + 1 < ui::g_stack.size(); ++i) {
        if (!crumb.empty()) crumb += "  \xE2\x80\xBA  ";
        crumb += titleOf(ui::get(ui::g_stack[i].id)).s;
    }
    if (!m.filter.empty() && !m.search) crumb = say("Search").s + ": \"" + m.filter + "\"";
    if (!crumb.empty())
        text(fit(Shown(crumb), l.w - 40 * s, 12.f * s), x + 20 * s, y + 89 * s, 12.f * s, withAlpha(C_MUTED, alpha));
    if (m.search) {  // 1.4.1: the search field
        const bool live = g_modal == Modal::Live;
        const float fx = x + 16 * s, fy = y + kFieldY * s, fw = l.w - 32 * s, fh = kFieldH * s, r = 9 * s * std::max(0.25f, g_round);
        if (live) rrect(fx - 1.5f * s, fy - 1.5f * s, fw + 3 * s, fh + 3 * s, r + 1.5f * s, withAlpha(accent, alpha));
        rrect(fx, fy, fw, fh, r, withAlpha(live ? C_PANEL_SOLID | 0xFF : (C_TEXT & 0xFFFFFF00u) | 0x14, alpha));
        drawIcon(I_SEARCH, fx + 16 * s, fy + fh / 2, 13 * s, withAlpha(live ? accent | 0xFF : C_DIM, alpha), withAlpha(C_PANEL_SOLID | 0xFF, alpha));
        const std::string t = live ? g_modalText : *m.search;
        // typed past the field's end: its end is what's in view
        std::string shown = t;
        while (!shown.empty() && textW(Shown(shown), 14.5f * s) > fw - 50 * s) shown.erase(0, 1);
        while (!shown.empty() && (static_cast<unsigned char>(shown[0]) & 0xC0) == 0x80) shown.erase(0, 1);
        const float tx0 = fx + 32 * s;
        if (t.empty()) text(fit(m.searchHint, fw - 50 * s, 14.f * s), tx0 + (live ? 5 * s : 0.f), fy + fh / 2, 14.f * s, withAlpha(C_MUTED, alpha));
        else text(Shown(shown), tx0, fy + fh / 2, 14.5f * s, withAlpha(C_TEXT, alpha));
        if (live && std::fmod(g_now, 1.0) < 0.55) rect(tx0 + (t.empty() ? 0.f : textW(Shown(shown), 14.5f * s) + 2 * s), fy + 8 * s, 1.5f * s, fh - 16 * s, withAlpha(C_TEXT, alpha));
    }
    rect(x, y + l.headH - 1, l.w, 1, withAlpha(C_LINE, alpha));

    // rows
    if (n == 0) text("Nothing here yet", x + l.w / 2, l.listY + l.rowH / 2, 16.f * s, withAlpha(C_MUTED, alpha), 1);
    // the selection's highlight slides to the selected row
    float targetY = l.listY;
    for (const RowAt& r : g_rowsAt) if (r.item == fr.sel) targetY = l.listY + r.y;
    if (g_selFor != fr.id || g_selY < 0) g_selY = targetY, g_selFor = fr.id;
    g_selY += (targetY - g_selY) * std::min(1.f, dt * 22.f);
    if (std::fabs(targetY - g_selY) < 0.5f) g_selY = targetY;
    if (n > 0 && fr.sel >= 0 && fr.sel < n) {
        const float hy = std::max(l.listY, std::min(l.listY + l.listH - l.rowH, g_selY));
        const float hx = x + 10 * s, hw = l.w - 20 * s, hh = l.rowH - 4 * s, hr = 11.f * s * std::max(0.25f, g_round);
        const uint32_t selC = C_SEL ? C_SEL : accent;
        // 1.3.3: the selection's style (a theme's): soft (the standard), solid, outline, or the bar alone
        if (g_selStyle == 0) {
            rrect(hx, hy + 2 * s, hw, hh, hr, withAlpha((selC & 0xFFFFFF00u) | 0x22, alpha));
            hgrad(hx + 6 * s, hy + 2 * s + hh - 1.5f * s, hw * 0.55f, 1.5f * s, withAlpha((selC & 0xFFFFFF00u) | 0x90, alpha),
                  withAlpha(selC & 0xFFFFFF00u, alpha), 12);
        } else if (g_selStyle == 1) {
            rrect(hx, hy + 2 * s, hw, hh, hr, withAlpha((selC & 0xFFFFFF00u) | 0xE6, alpha));
        } else if (g_selStyle == 2) {
            rrect(hx, hy + 2 * s, hw, hh, hr, withAlpha((selC & 0xFFFFFF00u) | 0xD0, alpha));
            rrect(hx + 1.6f * s, hy + 3.6f * s, hw - 3.2f * s, hh - 3.2f * s, std::max(0.f, hr - 1.6f * s), withAlpha(C_PANEL_SOLID | 0xFF, alpha));
        }
        if (g_selStyle != 1) rrect(hx, hy + 10 * s, 3.5f * s, hh - 16 * s, 1.75f * s, withAlpha(selC, alpha));
    }
    bool pageIcons = false;
    const bool bulk = bulkPage(m);
    for (const Item& it : m.items) pageIcons = pageIcons || iconOfRow(it, bulk) != I_NONE;
    // the title bars: what the rows under each are or do (Nate: "seperated more in the menus with little title bars")
    for (const BarAt& b : g_barsAt) {
        const float by = l.listY + b.y, bh = kBarH * s, bx = x + 12 * s, bw = l.w - 24 * s;
        rrect(bx, by, bw, bh, 7.f * s * g_round, withAlpha((C_TEXT & 0xFFFFFF00u) | 0x12, alpha));
        text(b.title, bx + 12 * s, by + bh / 2, 12.f * s, withAlpha(mix(accent, C_TEXT, 0.35f), alpha), 0, F_HEAD);
        const float left = bx + 12 * s + textW(b.title, 12.f * s, F_HEAD) + 14 * s, room = bx + bw - 12 * s - left;
        if (!b.note.empty() && room > 60 * s) text(fit(b.note, room, 11.f * s), bx + bw - 12 * s, by + bh / 2, 11.f * s, withAlpha(C_MUTED, alpha), 2);
    }
    for (const RowAt& at : g_rowsAt) {
        const int i = at.item;
        Item& it = m.items[size_t(i)];
        const float ry = l.listY + at.y, cy = ry + l.rowH / 2;
        const bool sel = i == fr.sel;
        const bool na = it.badge == ui::Badge::NA;
        if (!sel && i == g_hoverRow) rrect(x + 10 * s, ry + 2 * s, l.w - 20 * s, l.rowH - 4 * s, 11.f * s, withAlpha(C_ROWHOVER, alpha));
        const uint32_t tc = na ? C_MUTED : it.type == Type::Info ? C_DIM : sel ? C_SELTEXT : C_TEXT;
        // right side first: what it leaves for the label
        float right = x + l.w - 26 * s;
        const Shown v = valueOf(it);
        auto pill = [&](const Shown& t, bool bright) {
            const Shown vv = fit(t, 130 * s, 12.5f * s);
            const float pw = textW(vv, 12.5f * s) + 16 * s;
            rrect(right - pw, cy - 10.5f * s, pw, 21 * s, 10.5f * s, withAlpha(bright ? ((accent & 0xFFFFFF00u) | 0x30) : 0xFFFFFF0D, alpha));
            text(vv, right - pw / 2, cy, 12.5f * s, withAlpha(bright ? C_SELTEXT : C_DIM, alpha), 1);
            right -= pw + 10 * s;
        };
        if (it.type == Type::Toggle) {
            float& k = g_switchAnim[it.b];
            const float want = it.b && *it.b ? 1.f : 0.f;
            k += (want - k) * std::min(1.f, dt * 16.f);
            if (std::fabs(want - k) < 0.01f) k = want;
            drawSwitch(right, cy, k, s, accent, alpha);
            right -= 52 * s;
        } else if (it.type == Type::Link) {
            drawChevron(right, cy, s, withAlpha(sel ? C_SELTEXT : C_MUTED, alpha));
            right -= 18 * s;
            if (!v.empty()) pill(v, false);
        } else if (it.type == Type::Int || it.type == Type::Float) {
            float frac = 0.f;
            if (it.type == Type::Int && it.i && it.imax > it.imin) frac = float(*it.i - it.imin) / float(it.imax - it.imin);
            if (it.type == Type::Float && it.f && it.fmax > it.fmin) frac = (*it.f - it.fmin) / (it.fmax - it.fmin);
            text(v, right, cy, 13.f * s, withAlpha(sel ? C_SELTEXT : C_DIM, alpha), 2);
            right -= 58 * s;
            drawSlider(right - 96 * s, cy, 96 * s, frac, s, accent, alpha, sel);
            right -= 108 * s;
        } else if (it.type == Type::List) {
            const Shown vv = fit(v, 150 * s, 13.f * s);
            const float vw = textW(vv, 13.f * s);
            if (sel) drawChevron(right, cy, s, withAlpha(accent, alpha));
            text(vv, right - 14 * s, cy, 13.f * s, withAlpha(sel ? C_SELTEXT : C_DIM, alpha), 2);
            if (sel) drawChevron(right - 26 * s - vw, cy, s, withAlpha(accent, alpha), true);
            right -= vw + 40 * s;
        } else if (!v.empty()) {
            pill(v, sel && it.type != Type::Info);
        }
        if (it.swatch) {
            const uint32_t sw = it.swatch();
            circle(right - 8 * s, cy, 7 * s, withAlpha(sw | 0xFF, alpha));
            right -= 22 * s;
        }
        if (it.badge != ui::Badge::None) {
            const char* b = it.badge == ui::Badge::Exp ? "BETA" : it.badge == ui::Badge::Early ? "EARLY BETA" : it.badge == ui::Badge::Test ? "TESTING" : "N/A";
            const float bw = textW(b, 10.f * s, F_HEAD) + 12 * s;
            const bool warm = it.badge != ui::Badge::NA;
            rrect(right - bw, cy - 9 * s, bw, 18 * s, 9 * s, withAlpha(warm ? 0xFFB54726 : 0xFFFFFF1A, alpha));
            text(b, right - bw / 2, cy, 10.f * s, withAlpha(warm ? C_WARN : C_MUTED, alpha), 1, F_HEAD);
            right -= bw + 10 * s;
        }
        // an icon for a page that has one (and for a few actions); on a page with icons, a row without one lines up with them
        float lx = x + 24 * s;
        const Icon ic = g_iconStyle == 2 ? I_NONE : iconOfRow(it, bulk);  // 1.3.3: a theme can leave the icons out
        if (ic == I_NONE && pageIcons && g_iconStyle != 2) lx += 26 * s + 12 * s;
        if (ic != I_NONE && g_iconStyle == 1) {  // plain icons, no tiles
            const float ts = 26 * s;
            drawIcon(ic, lx + ts / 2, cy, 17 * s, withAlpha(sel ? (C_SEL ? C_SEL : accent) | 0xFF : C_DIM, alpha), withAlpha(C_PANEL_SOLID | 0xFF, alpha));
            lx += ts + 12 * s;
        } else if (ic != I_NONE) {
            const float ts = 26 * s;
            const uint32_t tile = sel ? accent : 0xFFFFFF0F;
            rrect(lx, cy - ts / 2, ts, ts, 8 * s * std::max(0.25f, g_round), withAlpha(tile, alpha));
            drawIcon(ic, lx + ts / 2, cy, 15 * s, withAlpha(sel ? C_SELTEXT : C_DIM, alpha), withAlpha(sel ? accent : 0x1A1F2BFF, alpha));
            lx += ts + 12 * s;
        }
        text(fit(labelOf(it), std::max(40 * s, right - lx), 15.f * s), lx, cy, 15.f * s, withAlpha(tc, alpha), 0, sel ? F_HEAD : F_BODY);
        if (it.newIn && !sel) circle(lx - 7 * s, cy - 6 * s, 2.5f * s, withAlpha(accent, alpha));
    }
    // scroll bar
    if (n > l.rows) {
        const float trackH = l.listH - 8 * s, barH = std::max(28 * s, trackH * float(l.rows) / float(n));
        const float barY = l.listY + 4 * s + (trackH - barH) * float(fr.top) / float(std::max(1, n - l.rows));
        rrect(x + l.w - 6 * s, l.listY + 4 * s, 3 * s, trackH, 1.5f * s, withAlpha(0xFFFFFF0C, alpha));
        rrect(x + l.w - 6 * s, barY, 3 * s, barH, 1.5f * s, withAlpha((accent & 0xFFFFFF00u) | 0xB0, alpha));
    }
    // description of the selected row, in its own inset
    if (fr.sel >= 0 && fr.sel < n) {
        const Item& it = m.items[size_t(fr.sel)];
        std::string d = it.desc;
        if (it.badge == ui::Badge::Exp) d += d.empty() ? "Still being improved." : " (Still being improved.)";
        if (it.badge == ui::Badge::Test) d = "In testing: not promised to work yet. " + d;  // 1.3.4 (Nate: "its not promised to work")
        if (!d.empty()) {
            rrect(x + 12 * s, l.descY - 2 * s, l.w - 24 * s, l.descH - 6 * s, 12 * s, withAlpha(0xFFFFFF07, alpha));
            drawIcon(I_INFO, x + 28 * s, l.descY + 14 * s, 14 * s, withAlpha((accent & 0xFFFFFF00u) | 0xD0, alpha), withAlpha(C_PANEL_SOLID, alpha));
            const std::vector<Shown> lines = wrap(d, l.w - 82 * s, 12.5f * s, 3);
            for (size_t i = 0; i < lines.size(); ++i)
                text(lines[i], x + 44 * s, l.descY + 14 * s + float(i) * 17 * s, 12.5f * s, withAlpha(C_DIM, alpha));
        }
    }
    // footer: the controls, drawn as the keys or buttons you used last
    rect(x, l.footY, l.w, 1, withAlpha(C_LINE, alpha));
    const Item* cur = fr.sel >= 0 && fr.sel < n ? &m.items[size_t(fr.sel)] : nullptr;
    const bool canAdjust = cur && cur->adjustable();
    const int fam = pads::connectedFamily();
    const bool ps = fam == 1;
    const float fy = l.footY + l.footH / 2;
    float fx = x + 20 * s;
    if (g_modal == Modal::Live) {  // (the pad's are under its letters)
        if (!g_usingPad) {
            fx = drawControl(fx, fy, "Enter", "Done", s, alpha, false, fam);
            fx = drawControl(fx, fy, "\xE2\x86\x91 \xE2\x86\x93", "Results", s, alpha, false, fam);
            drawControl(fx, fy, "Esc", g_modalText.empty() ? "Back" : "Stop Typing", s, alpha, false, fam);
        }
    } else if (g_usingPad) {
        fx = drawControl(fx, fy, ps ? "Cross" : "A", "Select", s, alpha, true, fam);
        fx = drawControl(fx, fy, ps ? "Circle" : "B", "Back", s, alpha, true, fam);
        fx = drawControl(fx, fy, ps ? "Square" : "X", "Undo", s, alpha, true, fam);
        if (canAdjust) drawControl(fx, fy, "", "Change", s, alpha, true, fam, XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT);
        else if (cur && cur->onRight) drawControl(fx, fy, "", cur->rightHint, s, alpha, true, fam, XINPUT_GAMEPAD_DPAD_RIGHT);
    } else {
        fx = drawControl(fx, fy, "Enter", "Select", s, alpha, false, fam);
        fx = drawControl(fx, fy, "Backspace", "Back", s, alpha, false, fam);
        if (g_keys.undoKey) fx = drawControl(fx, fy, "Ctrl+" + keyName(g_keys.undoKey), "Undo", s, alpha, false, fam);
        if (canAdjust) drawControl(fx, fy, "\xE2\x86\x90 \xE2\x86\x92", "Change", s, alpha, false, fam);
        else if (cur && cur->onRight) drawControl(fx, fy, "\xE2\x86\x92", cur->rightHint, s, alpha, false, fam);
    }
}

// 1.2.0: the card beside the panel (ui::cardFor): the selected row's picture on black, its name under it, or a line
// saying why there's none. Where it goes, whether drawn or not, is kept for screenUsed.
float g_cardX = 0, g_cardW = 0;
void cardBox(float* x, float* y, float* w, float* h) {
    const Layout& l = g_l;
    const float s = l.s;
    *w = 250 * s, *h = 250 * s + 46 * s;
    *x = g_look.side == 0 ? l.x + l.w + 14 * s : l.x - 14 * s - *w;
    *y = l.y + l.totalH - *h;
}
void solGlass(float x, float y, float w, float h, float alpha, float s = 0.f, float solid = 0.f);
void cardBack(float x, float y, float w, float h, float r, float s, float alpha) {  // under a card beside the menu: glass in the new menu
    g_look.newMenu ? solGlass(x, y, w, h, alpha, s, 0.9f) : rrect(x, y, w, h, r, withAlpha(C_PANEL_SOLID, alpha));
}
void drawCard(float alpha) {
    float x, y, w, h;
    cardBox(&x, &y, &w, &h);
    g_cardX = x, g_cardW = w;
    if (ui::g_stack.empty() || g_modal != Modal::None) return;
    const ui::Frame& fr = ui::g_stack.back();
    const ui::Menu& m = ui::get(fr.id);
    if (fr.sel < 0 || fr.sel >= int(m.items.size())) return;
    const ui::Item& it = m.items[size_t(fr.sel)];
    if (!it.thing) return;
    const auto f = ui::cards().find(it.thing->kind);
    if (f == ui::cards().end()) return;
    ui::Card c;
    if (!f->second(it.thing->id, &c)) return;
    const float s = g_l.s;
    rrect(x - 2 * s, y + 6 * s, w + 4 * s, h, 18.f * s, withAlpha(C_SHADOW, alpha));
    rrect(x, y, w, h, 16.f * s, withAlpha(0x000000F4, alpha));
    const float pad = 10 * s, side = w - 2 * pad;
    typedef void (*DrawImageFn)(int, float, float, float, float, float);
    static DrawImageFn drawImg = [] {
        HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
        return vh ? reinterpret_cast<DrawImageFn>(reinterpret_cast<void*>(GetProcAddress(vh, "drawImage"))) : nullptr;
    }();
    if (c.tex >= 0 && drawImg) {
        drawImg(c.tex, (x + pad) / g_winW, (y + pad) / g_winH, side / g_winW, side / g_winH, alpha);
    } else {
        const std::vector<Shown> lines = wrap(c.note, side - 24 * s, 13.f * s, 5);
        const float top = y + pad + side / 2 - float(lines.size()) * 9 * s;
        for (size_t i = 0; i < lines.size(); ++i)
            text(lines[i], x + w / 2, top + float(i) * 18 * s, 13.f * s, withAlpha(C_MUTED, alpha), 1);
    }
    const Shown title = c.title.empty() ? labelOf(it) : say(c.title);
    text(fit(title, w - 28 * s, 14.f * s, F_HEAD), x + 14 * s, y + h - 23 * s, 14.f * s, withAlpha(C_TEXT, alpha), 0, F_HEAD);
}

void drawModal(float alpha) {
    if (g_modal == Modal::None || g_modal == Modal::Live || ui::g_stack.empty()) return;
    if (g_look.newMenu) return solModal(alpha);
    const Layout& l = g_l;
    const float s = l.s;
    const uint32_t accent = accentColour();
    rrect(l.x, l.y, l.w, l.totalH, 16.f * s, withAlpha(0x000000A0, alpha));
    const float cx = l.x + 20 * s, cw = l.w - 40 * s;
    const float cy = l.y + l.headH + 30 * s;
    if (g_modal == Modal::Text) {
        const float ch = 176 * s;
        rrect(cx, cy, cw, ch, 14 * s, withAlpha(C_CARD, alpha));
        text(fit(g_modalPrompt, cw - 40 * s, 18.f * s), cx + 20 * s, cy + 30 * s, 18.f * s, withAlpha(C_TEXT, alpha));
        rrect(cx + 20 * s, cy + 54 * s, cw - 40 * s, 50 * s, 10 * s, withAlpha(C_FIELD, alpha));
        rrect(cx + 20 * s, cy + 102 * s, cw - 40 * s, 2 * s, 1 * s, withAlpha(accent, alpha));
        const bool caret = std::fmod(g_now, 1.0) < 0.55;
        const std::string shown = fit(Shown(g_modalText), cw - 80 * s, 19.f * s).s;
        text(Shown(shown + (caret ? "|" : " ")), cx + 34 * s, cy + 79 * s, 19.f * s, withAlpha(C_TEXT, alpha));
        text(g_usingPad ? std::string("Pick the letters beside the menu, or use a keyboard.") : std::string("Enter Done    Esc Cancel"),
             cx + 20 * s, cy + 140 * s, 13.5f * s, withAlpha(C_MUTED, alpha));
    } else if (g_modal == Modal::Confirm) {
        const std::vector<Shown> wrapped = wrap(g_modalPrompt, cw - 40 * s, 17.f * s, 3);
        const float ch = 70 * s + float(wrapped.size()) * 22 * s + 2 * 50 * s;
        rrect(cx, cy, cw, ch, 14 * s, withAlpha(C_CARD, alpha));
        for (size_t i = 0; i < wrapped.size(); ++i)
            text(wrapped[i], cx + 20 * s, cy + 30 * s + float(i) * 22 * s, 17.f * s, withAlpha(C_TEXT, alpha));
        const float by = cy + 44 * s + float(wrapped.size()) * 22 * s;
        const std::string opts[2] = {g_modalYes, "Cancel"};
        for (int i = 0; i < 2; ++i) {
            const float y = by + float(i) * 50 * s;
            const bool sel = i == g_modalSel;
            rrect(cx + 14 * s, y, cw - 28 * s, 42 * s, 10 * s, withAlpha(sel ? ((i == 0 ? C_BAD : accent) & 0xFFFFFF00u) | 0x40 : 0xFFFFFF08, alpha));
            text(opts[i], cx + 32 * s, y + 21 * s, 17.f * s, withAlpha(i == 0 ? C_BAD : C_TEXT, alpha));
        }
    } else if (g_modal == Modal::Key) {
        const float ch = 120 * s;
        rrect(cx, cy, cw, ch, 14 * s, withAlpha(C_CARD, alpha));
        text("Press the key that should open the menu", cx + 20 * s, cy + 36 * s, 17.f * s, withAlpha(C_TEXT, alpha));
        text("Esc: no keyboard key    Backspace: keep it as it is", cx + 20 * s, cy + 80 * s, 13.5f * s, withAlpha(C_MUTED, alpha));
    }
}

// 1.4.1: the letters for a controller, in the column beside the menu.
void drawLetters(float alpha) {
    g_kbBottom = 0;
    if (!g_kbShown || !typing() || ui::g_stack.empty()) return;
    const Layout& l = g_l;
    const float s = l.s, key = 36 * s, gap = 4 * s, pad = 14 * s;
    const float w = pad * 2 + float(kLetterCols) * key + float(kLetterCols - 1) * gap, h = pad * 2 + 5 * key + 4 * gap + 34 * s;
    const uint32_t accent = accentColour();
    const float x = std::max(0.f, std::min(g_winW - w, g_look.side == 0 ? l.x + l.w + 14 * s : l.x - 14 * s - w)), y = l.y;
    softShadow(x, y, w, h, 16.f * s, s, alpha);
    cardBack(x, y, w, h, 16.f * s * g_round, s, alpha);
    auto cell = [&](float kx, float ky, float kw, const std::string& t, bool sel, bool lit, float size) {
        rrect(kx, ky, kw, key, 8 * s * std::max(0.25f, g_round), withAlpha(sel ? accent : lit ? (accent & 0xFFFFFF00u) | 0x40 : (C_TEXT & 0xFFFFFF00u) | 0x12, alpha));
        text(t, kx + kw / 2, ky + key / 2, size * s, withAlpha(sel ? C_SELTEXT : C_TEXT, alpha), 1);
    };
    float ky = y + pad;
    for (int r = 0; r < kLetterRows; ++r, ky += key + gap)
        for (int c = 0; c < kLetterCols; ++c) {
            const char ch = kLetters[r][c];
            cell(x + pad + float(c) * (key + gap), ky, key, std::string(1, g_kbCaps && ch >= 'a' && ch <= 'z' ? char(ch - 'a' + 'A') : ch), r == g_kbRow && c == g_kbCol, false, 15.f);
        }
    const float kw = (w - pad * 2 - 3 * gap) / 4;
    for (int c = 0; c < 4; ++c)
        cell(x + pad + float(c) * (kw + gap), ky, kw, kLetterKeys[c], g_kbRow == kLetterRows && g_kbCol == c, c == 0 && g_kbCaps, 12.5f);
    const int fam = pads::connectedFamily();
    const bool ps = fam == 1;
    const float fy = y + h - 20 * s;
    float fx = x + pad;
    fx = drawControl(fx, fy, ps ? "Cross" : "A", "Pick", s, alpha, true, fam);
    fx = drawControl(fx, fy, ps ? "Square" : "X", "Delete", s, alpha, true, fam);
    fx = drawControl(fx, fy, ps ? "Triangle" : "Y", "Space", s, alpha, true, fam);
    drawControl(fx, fy, ps ? "Circle" : "B", g_modal == Modal::Text ? "Cancel" : g_modalText.empty() ? "Back" : "Results", s, alpha, true, fam);
    g_kbBottom = y + h;
}

void drawToasts() {
    std::lock_guard<std::mutex> lock(g_toastLock);
    if (g_toasts.empty() && !g_work.on && !g_hint.on) return;
    const float s = g_winH / 1080.f;
    const float w = (g_look.newMenu ? 460 : 420) * s;
    // beside the open menu, else in the same column it opens in
    const bool rightSide = g_look.side == 1;
    float x = rightSide ? g_winW - 46 * s - w : 46 * s;
    if (ui::g_open) x = rightSide ? g_l.x - w - 16 * s : g_l.x + g_l.w + 16 * s;
    float y = std::max(84 * s, g_kbBottom > 0 ? g_kbBottom + 12 * s : 0.f);
    const uint32_t accent = accentColour();
    if (g_work.on) {  // the working card: a spinner, what's going on, the step, and that it isn't stuck
        const double age = g_now - g_work.since;
        const float a = float(std::min(1.0, age / 0.15));
        const float h = 92 * s;
        cardBack(x, y, w, h, 12 * s, s, a);
        const float cx = x + 34 * s, cy = y + h / 2;
        for (int i = 0; i < 8; ++i) {  // eight dots, the bright one going round
            const float ang = float(i) * 0.785398f;
            const float lead = float(std::fmod(age * 1.6, 1.0)) * 8.f;
            float d = lead - float(i);
            if (d < 0) d += 8.f;
            const float bright = std::max(0.2f, 1.f - d / 5.f);
            circle(cx + std::cos(ang) * 12 * s, cy + std::sin(ang) * 12 * s, 3.2f * s, withAlpha(accent, a * bright));
        }
        const float tx = x + 62 * s, tw = w - 76 * s;
        const float big = g_look.newMenu ? 1.18f : 1.f;
        text(fit(g_work.title, tw, 16.f * big * s, F_HEAD), tx, y + 24 * s, 16.f * big * s, withAlpha(C_TEXT, a), 0, F_HEAD);
        if (!g_work.step.empty()) text(fit(g_work.step, tw, 13.5f * big * s), tx, y + 47 * s, 13.5f * big * s, withAlpha(C_DIM, a));
        const std::string hint = age > 8 ? util::fmt("Still working (%.0f s). It isn't stuck.", age) : std::string("This takes a few seconds. It isn't stuck.");
        text(fit(hint, tw, 12.5f * big * s), tx, y + 69 * s, 12.5f * big * s, withAlpha(C_MUTED, a));
        y += h + 10 * s;
    }
    if (g_hint.on) {
        const float h = (34.f + 20.f * float(g_hint.lines.size())) * s;
        cardBack(x, y, w, h, 12 * s, s, 1.f);
        if (!g_look.newMenu) rrect(x, y, 5 * s, h, 2.5f * s, accent);
        text(fit(g_hint.title, w - 36 * s, 16.f * s, F_HEAD), x + 20 * s, y + 24 * s, 16.f * s, C_TEXT, 0, F_HEAD);
        float ly = y + 46 * s;
        for (const std::string& l : g_hint.lines) {
            text(fit(l, w - 36 * s, 13.5f * s), x + 20 * s, ly, 13.5f * s, C_DIM);
            ly += 20 * s;
        }
        y += h + 10 * s;
    }
    for (auto it = g_toasts.begin(); it != g_toasts.end();) {
        const double age = g_now - it->shown;
        if (age > it->life) { it = g_toasts.erase(it); continue; }
        const float a = float(std::min(1.0, std::min(age / 0.18, (it->life - age) / 0.4)));
        const Shown t(lang::shown(it->text) + (it->count > 1 ? util::fmt("  (x%d)", it->count) : std::string()));
        const float size = g_look.newMenu ? 18.f : 15.f, step = size + 5.f;  // 2.0.0: easier to read from the couch
        const std::vector<Shown> lines = wrap(t, w - 62 * s, size * s, 5);
        const float h = 26 * s + float(lines.size()) * step * s;
        // 1.2.0: a card with an icon: a tick in the accent, or ! in amber for a warning
        const uint32_t ic = it->warn ? C_WARN : accent;
        if (!g_look.newMenu) rrect(x, y + 4 * s, w, h, 14 * s, withAlpha(0x00000040, a)), rrect(x - 1, y - 1, w + 2, h + 2, 15 * s, withAlpha(0xFFFFFF14, a));
        cardBack(x, y, w, h, 14 * s, s, a);
        const float icx = x + 24 * s, icy = y + 23 * s;
        circle(icx, icy, 11 * s, withAlpha((ic & 0xFFFFFF00u) | 0x30, a));
        if (it->warn) {
            lineP(icx, icy - 5 * s, icx, icy + 1.5f * s, 2.2f * s, withAlpha(ic, a));
            circle(icx, icy + 5 * s, 1.4f * s, withAlpha(ic, a));
        } else {
            lineP(icx - 5 * s, icy, icx - 1.5f * s, icy + 3.5f * s, 2.2f * s, withAlpha(ic, a));
            lineP(icx - 1.5f * s, icy + 3.5f * s, icx + 5 * s, icy - 3.5f * s, 2.2f * s, withAlpha(ic, a));
        }
        for (size_t i = 0; i < lines.size(); ++i)
            text(lines[i], x + 46 * s, y + (13.f + step / 2) * s + float(i) * step * s, size * s, withAlpha(C_TEXT, a));
        y += h + 10 * s;
        ++it;
    }
}

#include "solace_icons.inc"
bool overPanel();
void handleMenu(float dt);
#include "solace.inc"
#include "lock.inc"
#include "wheel.inc"
uint32_t solAccent() { return K.acc ? K.acc : kSolAccent; }

// ---- What the keys and buttons do --------------------------------------------------------------------------------------

void eraseLast(std::string* t) {
    size_t n = t->size();
    while (n > 0 && (static_cast<unsigned char>((*t)[n - 1]) & 0xC0) == 0x80) --n;
    t->resize(n > 0 ? n - 1 : 0);
}
// 1.4.1: the letters beside the menu, with the d-pad. True when Done was picked.
bool lettersPicked(float dt) {
    if (!g_usingPad || !g_havePad) return g_kbShown = false;
    if (!g_kbShown) {  // the press that brings them up does nothing else; with something typed already they start on Done
        g_kbShown = true;
        if (!g_modalText.empty()) g_kbRow = kLetterRows, g_kbCol = 3;
        g_padPrev = g_pad;
        for (float& w : g_navWait) w = 0.32f;
        return false;
    }
    const int bits[4] = {XINPUT_GAMEPAD_DPAD_UP, XINPUT_GAMEPAD_DPAD_DOWN, XINPUT_GAMEPAD_DPAD_LEFT, XINPUT_GAMEPAD_DPAD_RIGHT};
    bool go[4];
    for (int i = 0; i < 4; ++i) go[i] = repeatNav(i, padHeld(bits[i]), padPressed(bits[i]), dt);
    if (go[0] || go[1]) {  // the last row's four keys are 2.5 letters wide each
        const float at = g_kbRow == kLetterRows ? (float(g_kbCol) + 0.5f) * 2.5f : float(g_kbCol) + 0.5f;
        g_kbRow = (g_kbRow + (go[0] ? kLetterRows : 1)) % (kLetterRows + 1);
        g_kbCol = g_kbRow == kLetterRows ? std::min(3, int(at / 2.5f)) : std::min(kLetterCols - 1, int(at));
    }
    const int cols = g_kbRow == kLetterRows ? 4 : kLetterCols;
    if (go[2]) g_kbCol = (g_kbCol + cols - 1) % cols;
    if (go[3]) g_kbCol = (g_kbCol + 1) % cols;
    if (repeatNav(4, padHeld(XINPUT_GAMEPAD_X), padPressed(XINPUT_GAMEPAD_X), dt)) eraseLast(&g_modalText);
    if (padPressed(XINPUT_GAMEPAD_Y) && g_modalText.size() < g_modalMost) g_modalText += ' ';
    if (!padPressed(XINPUT_GAMEPAD_A)) return false;
    if (g_kbRow < kLetterRows) {
        char ch = kLetters[g_kbRow][g_kbCol];
        if (g_kbCaps && ch >= 'a' && ch <= 'z') ch = char(ch - 'a' + 'A');
        if (g_modalText.size() < g_modalMost) g_modalText += ch;
        return false;
    }
    if (g_kbCol == 0) g_kbCaps = !g_kbCaps;
    if (g_kbCol == 1 && g_modalText.size() < g_modalMost) g_modalText += ' ';
    if (g_kbCol == 2) eraseLast(&g_modalText);
    return g_kbCol == 3;
}
bool overPanel() {
    const float mx = g_mouse.x * g_winW, my = g_mouse.y * g_winH;
    return g_haveMouse && g_mouse.inside && mx >= g_l.x && mx < g_l.x + g_l.w && my >= g_l.y && my < g_l.y + g_l.totalH;
}
void handleModal(float dt) {
    bool enter = keyEvent(VK_RETURN) || (!typing() && padPressed(XINPUT_GAMEPAD_A));
    const bool esc = keyEvent(VK_ESCAPE) || padPressed(XINPUT_GAMEPAD_B);
    if (typing()) {
        const std::string was = g_modalText;
        enter = lettersPicked(dt) || enter;
        if (!g_typed.empty()) {
            for (char ch : g_typed)
                if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7F && g_modalText.size() < g_modalMost) g_modalText += ch;
            g_typed.clear();
        }
        for (const KeyEvent& e : g_keyEvents)
            if (e.vk == VK_BACK) eraseLast(&g_modalText);
        if (keyEvent('V') && (ui::keyDown(VK_CONTROL))) {
            if (OpenClipboard(nullptr)) {
                if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
                    if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h))) {
                        std::string add = util::toUtf8(w);
                        GlobalUnlock(h);
                        if (g_pasteWhole && (add.find('\n') != std::string::npos || g_modalText.size() + add.size() > g_modalMost)) {
                            CloseClipboard();
                            g_modal = Modal::None, g_textDone = nullptr;
                            auto done = std::move(g_pasteWhole);
                            g_pasteWhole = nullptr;
                            return done(add, true);
                        }
                        for (char ch : add)
                            if (static_cast<unsigned char>(ch) >= 0x20 && g_modalText.size() < g_modalMost) g_modalText += ch;
                    }
                CloseClipboard();
            }
        }
        if (g_modal == Modal::Live) {
            if (g_modalText != was && g_liveChange) {
                auto change = g_liveChange;
                change(g_modalText);
            }
            // to the rows: an arrow, a page key, a click or the wheel over the menu does there what it does
            const bool toRows = keyEvent(VK_UP) || keyEvent(VK_DOWN) || keyEvent(VK_PRIOR) || keyEvent(VK_NEXT) ||
                                (overPanel() && ((g_mouse.buttons & ~g_mousePrev.buttons) || g_mouse.wheel != g_mousePrev.wheel));
            const bool back = esc || (was.empty() && keyEvent(VK_BACK));  // Backspace with nothing left
            if (!enter && !back && !toRows) return;
            g_modal = Modal::None;
            auto fn = enter ? g_liveEnter : g_liveEnd;
            if (!enter && !back) return handleMenu(dt);
            if (fn) fn();
            return;
        }
        if (enter) {
            g_modal = Modal::None;
            auto done = std::move(g_textDone);
            g_textDone = nullptr;
            if (done) done(util::trim(g_modalText));
        } else if (esc) {
            g_modal = Modal::None;
            g_textDone = nullptr;
        }
        return;
    }
    if (g_modal == Modal::Confirm) {
        const bool up = repeatNav(0, padHeld(XINPUT_GAMEPAD_DPAD_UP), keyEvent(VK_UP, true) || padPressed(XINPUT_GAMEPAD_DPAD_UP), dt);
        const bool down = repeatNav(1, padHeld(XINPUT_GAMEPAD_DPAD_DOWN), keyEvent(VK_DOWN, true) || padPressed(XINPUT_GAMEPAD_DPAD_DOWN), dt);
        if (up || down) g_modalSel = 1 - g_modalSel;
        if (enter) {
            g_modal = Modal::None;
            if (g_modalSel == 0) {
                auto done = std::move(g_confirmDone);
                g_confirmDone = nullptr;
                if (done) done();
            }
        } else if (esc || keyEvent(VK_BACK)) {
            g_modal = Modal::None;
        }
        return;
    }
    if (g_modal == Modal::Key) {
        for (const KeyEvent& e : g_keyEvents) {
            if (e.repeat) continue;
            if (e.vk == VK_BACK) { g_modal = Modal::None; return; }
            if (e.vk == VK_RETURN || e.vk == VK_UP || e.vk == VK_DOWN || e.vk == VK_LEFT || e.vk == VK_RIGHT ||
                e.vk == VK_SHIFT || e.vk == VK_CONTROL || e.vk == VK_MENU || e.vk == VK_LWIN || e.vk == VK_RWIN)
                continue;  // the menu's own keys and modifiers can't open it
            g_modal = Modal::None;
            if (g_keyDone) g_keyDone(e.vk == VK_ESCAPE ? 0 : e.vk);
            return;
        }
        if (padPressed(XINPUT_GAMEPAD_B)) g_modal = Modal::None;
    }
}

void handleMenu(float dt) {
    if (g_look.newMenu) return solHandle(dt);
    if (ui::g_stack.empty()) return;
    ui::Frame& fr = ui::g_stack.back();
    ui::Menu& m = ui::get(fr.id);
    const int n = int(m.items.size());
    const bool up = repeatNav(0, padHeld(XINPUT_GAMEPAD_DPAD_UP) || ui::keyDown(VK_UP),
                              keyEvent(VK_UP) || padPressed(XINPUT_GAMEPAD_DPAD_UP), dt);
    const bool down = repeatNav(1, padHeld(XINPUT_GAMEPAD_DPAD_DOWN) || ui::keyDown(VK_DOWN),
                                keyEvent(VK_DOWN) || padPressed(XINPUT_GAMEPAD_DPAD_DOWN), dt);
    const bool left = repeatNav(2, padHeld(XINPUT_GAMEPAD_DPAD_LEFT) || ui::keyDown(VK_LEFT),
                                keyEvent(VK_LEFT) || padPressed(XINPUT_GAMEPAD_DPAD_LEFT), dt);
    const bool right = repeatNav(3, padHeld(XINPUT_GAMEPAD_DPAD_RIGHT) || ui::keyDown(VK_RIGHT),
                                 keyEvent(VK_RIGHT) || padPressed(XINPUT_GAMEPAD_DPAD_RIGHT), dt);
    if (n > 0) {
        if (up) fr.sel = (fr.sel + n - 1) % n;
        if (down) fr.sel = (fr.sel + 1) % n;
        if (keyEvent(VK_PRIOR, true)) fr.sel = std::max(0, fr.sel - g_l.rows);
        if (keyEvent(VK_NEXT, true)) fr.sel = std::min(n - 1, fr.sel + g_l.rows);
        if (keyEvent(VK_HOME)) fr.sel = 0;
        if (keyEvent(VK_END)) fr.sel = n - 1;
        if (padPressed(XINPUT_GAMEPAD_LEFT_SHOULDER)) fr.sel = std::max(0, fr.sel - g_l.rows);
        if (padPressed(XINPUT_GAMEPAD_RIGHT_SHOULDER)) fr.sel = std::min(n - 1, fr.sel + g_l.rows);
    }
    // the mouse: the row under it, a click, the wheel, a right click for Back
    g_hoverRow = -1;
    if (g_haveMouse && g_mouse.inside) {
        const float mx = g_mouse.x * g_winW, my = g_mouse.y * g_winH;
        const bool overPanel = mx >= g_l.x && mx < g_l.x + g_l.w && my >= g_l.y && my < g_l.y + g_l.totalH;
        if (overPanel) {
            blockGameInput(VH_BLOCK_MOUSE);
            int r = -1;  // the row under it; a title bar is none
            for (const RowAt& at : g_rowsAt)
                if (my >= g_l.listY + at.y && my < g_l.listY + at.y + g_l.rowH) r = at.item;
            {
                if (r >= 0 && r < n) {
                    g_hoverRow = r;
                    if ((g_mouse.buttons & 1) && !(g_mousePrev.buttons & 1)) {
                        if (fr.sel == r) return activate(r);
                        fr.sel = r;
                    }
                }
            }
            if (m.search && m.searchOpen && (g_mouse.buttons & 1) && !(g_mousePrev.buttons & 1) && my >= g_l.y + kFieldY * g_l.s && my < g_l.y + (kFieldY + kFieldH) * g_l.s) {
                auto fn = m.searchOpen;  // 1.4.1: a click in the search field
                return fn();
            }
            const int wheel = (g_mouse.wheel - g_mousePrev.wheel) / 120;
            if (wheel != 0 && n > 0) fr.sel = std::max(0, std::min(n - 1, fr.sel - wheel));
            if ((g_mouse.buttons & 2) && !(g_mousePrev.buttons & 2)) return ui::pop();
        }
    }
    if (left && n > 0) return sideways(fr.sel, -1);
    if (right && n > 0) return sideways(fr.sel, +1);
    if ((keyEvent(VK_RETURN) || padPressed(XINPUT_GAMEPAD_A)) && n > 0) return activate(fr.sel);
    if (keyEvent(VK_BACK) || keyEvent(VK_ESCAPE) || padPressed(XINPUT_GAMEPAD_B)) return ui::pop();
    if (padPressed(XINPUT_GAMEPAD_X) && g_undo) return g_undo();  // 1.2.0: Undo on every page
}
}  // namespace

void tick(double now, float dt) {
    g_now = now, g_dt = dt;
    g_sfx = skin::S_NONE;
    const bool wasOpen = ui::g_open;
    updateWindow(now);
    readPad();
    readMouse();
    bool toggled = false;
    if (openPressed() && !typing() && g_modal != Modal::Key) {
        toggled = true;
        if (ui::g_open) ui::close();
        else ui::open();
    }
    if (g_undoHit && g_undo && !typing() && g_modal != Modal::Key) g_undo();  // 1.2.0: Undo, menu open or not
    if (ui::g_open) {
        // The menu's keys and the d-pad, A and B stay out of the game while it's open (WASD still walks); every key
        // while a name is typed.
        pads::block(typing() || g_modal == Modal::Key ? VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV
                                                                    : VH_BLOCK_PAD_NAV | pads::kBlockMenuKeys);
        // our other keys too (Esc would open the game's pause menu), where the layer lets single keys be kept
        for (int vk : {VK_ESCAPE, VK_PRIOR, VK_NEXT, VK_HOME, VK_END, g_keys.key, g_look.newMenu ? VK_TAB : 0})
            if (vk > 0) pads::blockKey(vk);
        lockTick(toggled);  // 2.0.0 beta 4: Lock Controls
        if (toggled) {
            // the press that opened it (d-pad Left, F3) isn't also a press in the menu: a list row stays as it is
            g_navWait[2] = 0.32f;
        } else if (g_modal != Modal::None) {
            handleModal(dt);
        } else {
            handleMenu(dt);
        }
    }
    const bool wheelWas = W.on;
    wheelTick(dt);  // 2.0.0 beta 4: the emote wheel, with the menu closed
    if (!ui::g_open) lockTick(false);  // closed: nothing is held
    keysAfterMenu();
    g_keyEvents.clear();
    if (!typing()) g_typed.clear();
    if (!wasOpen && ui::g_open) sfx(skin::S_OPEN);
    if (g_look.newMenu && g_look.sounds && (wasOpen || ui::g_open || wheelWas || W.on)) skin::play(g_sfx, g_look.soundVol, g_sfxHeld);  // never while it's closed

    // drawn last, after anything above changed the page
    g_openAnim = std::max(0.f, std::min(1.f, g_openAnim + (ui::g_open ? dt / (g_look.newMenu ? kSolOpen : 0.12f) : -dt / 0.12f)));
    if (g_openAnim > 0.f && !ui::g_stack.empty()) {
        const float a = g_openAnim * g_openAnim * (3.f - 2.f * g_openAnim);
        g_look.newMenu ? solDraw(dt) : drawPanel(a);
        drawCard(a);
        drawModal(a);
        drawLetters(a);
    }
    wheelDraw();
    g_drew = (g_openAnim > 0.f && !ui::g_stack.empty()) || W.show > 0.f;
    {
        std::lock_guard<std::mutex> lock(g_toastLock);
        g_drew = g_drew || !g_toasts.empty() || g_work.on || g_hint.on;
    }
    drawToasts();
}
bool wheelOpen() { return W.on; }
bool controlsLocked() { return lockHere() && g_look.locked; }
bool drewThisFrame() { return g_drew; }
void windowSize(float* w, float* h) { *w = g_winW, *h = g_winH; }
bool screenUsed(float* x0, float* x1) {
    if (!ui::g_open || ui::g_stack.empty()) return false;
    float cx, cy, cw, ch;
    cardBox(&cx, &cy, &cw, &ch);
    *x0 = std::min(g_l.x, cx) / g_winW, *x1 = std::max(g_l.x + g_l.w, cx + cw) / g_winW;
    return true;
}
void working(const std::string& title, const std::string& step) {
    std::lock_guard<std::mutex> lock(g_toastLock);
    if (title.empty()) { g_work = Working{}; return; }
    if (!g_work.on || g_work.title != title) g_work.since = g_now;
    g_work.on = true, g_work.title = title, g_work.step = step;
}
void hint(const std::string& title, const std::vector<std::string>& lines) {
    std::lock_guard<std::mutex> lock(g_toastLock);
    g_hint.on = !title.empty(), g_hint.title = title, g_hint.lines = lines;
}
bool workingShown() {
    std::lock_guard<std::mutex> lock(g_toastLock);
    return g_work.on;
}
bool confirmShown() { return g_modal == Modal::Confirm; }
}  // namespace omui
