// Outfit & Body Manager - the menu: this tool's own implementation of the ui:: page API (engine/src/core.h).
//
// The engine's pages (wardrobe, Body Shape, Restore Character) add rows to pages with ui::Menu's builder calls, push and
// pop pages, ask for a typed name and post notifications. Everything else is ours: the panel's look (a dark glass card
// with one accent colour), the input (keyboard, mouse, Xbox and PlayStation pads), the open key (F3) and pad combo
// (R3 + d-pad Left), the text box, the yes / no card and the notifications. Drawn with ViceHook's overlay; no
// OutfitBodyManager.asi involved.
#include "obm_engine.h"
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
    m.items.push_back(std::move(it));
    return m.items.back();
}
Item* last(Menu& m) { return m.items.empty() ? nullptr : &m.items.back(); }
void runRebuild(Menu& m) {
    if (!m.rebuild || g_rebuilding > 4) return;
    ++g_rebuilding;
    m.items.clear();
    auto fn = m.rebuild;  // a rebuild may replace it
    fn(m);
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
Menu& Menu::keyNames() { if (Item* it = last(*this)) it->rawOpts = true; return *this; }
Menu& Menu::saveAs(std::string key) { if (Item* it = last(*this)) it->key = std::move(key); return *this; }
Menu& Menu::markNew(const char* version) { if (Item* it = last(*this)) it->newIn = version; return *this; }
Menu& Menu::rememberUnder(const char* page) { if (Item* it = last(*this)) it->rememberAs = page; return *this; }
Menu& Menu::thing(const char* kind, std::string id) {
    if (Item* it = last(*this)) it->thing = std::make_shared<Thing>(Thing{kind ? kind : "", std::move(id)});
    return *this;
}
Menu& Menu::swatch(std::function<uint32_t()> colour) { if (Item* it = last(*this)) it->swatch = std::move(colour); return *this; }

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
int g_home = 0;
std::string g_brand = "OUTFIT & BODY MANAGER";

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
void rect(float x, float y, float w, float h, uint32_t c) {
    if (w <= 0 || h <= 0 || !(c & 0xFF)) return;
    drawRect(x / g_winW, y / g_winH, w / g_winW, h / g_winH, c);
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
    drawPoly(pts, n / 2, c);
}
void circle(float x, float y, float r, uint32_t c) {
    float pts[40];
    for (int i = 0; i < 20; ++i) {
        const float a = 6.2831853f * float(i) / 20.f;
        pts[i * 2] = (x + std::cos(a) * r) / g_winW;
        pts[i * 2 + 1] = (y + std::sin(a) * r) / g_winH;
    }
    drawPoly(pts, 20, c);
}
enum Font { F_BODY = 0, F_HEAD = 3, F_LIGHT = 4 };
std::unordered_map<std::string, float> g_widths;
float g_widthsFor = 0.f;
float textW(const std::string& s, float size, int font = F_BODY) {
    if (s.empty()) return 0.f;
    if (g_widthsFor != g_winW * 10000.f + g_winH) g_widths.clear(), g_widthsFor = g_winW * 10000.f + g_winH;
    std::string key = s;
    key += '\x01';
    key += std::to_string(int(size * 10.f));
    key += char('0' + font);
    auto it = g_widths.find(key);
    if (it != g_widths.end()) return it->second;
    float w = getTextWidthFont(s.c_str(), size / g_winH, font) * g_winW;
    if (w <= 0.f) return float(util::utf8Len(s)) * size * 0.52f;  // ViceHook hasn't found the window yet: not kept
    if (g_widths.size() > 4096) g_widths.clear();
    g_widths[key] = w;
    return w;
}
// Text with its capital letters centred on cy (as the overlay's Segoe UI sits: 0.74 of the size above the centre).
void text(const std::string& s, float x, float cy, float size, uint32_t c, int align = 0, int font = F_BODY) {
    if (s.empty() || !(c & 0xFF)) return;
    drawTextFont(s.c_str(), x / g_winW, (cy - size * 0.74f) / g_winH, size / g_winH, c, align, font);
}
std::string fit(const std::string& s, float maxW, float size, int font = F_BODY) {
    if (textW(s, size, font) <= maxW) return s;
    std::string out = s;
    while (!out.empty()) {
        do out.pop_back(); while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80);
        while (!out.empty() && out.back() == ' ') out.pop_back();
        if (textW(out + "...", size, font) <= maxW) return out + "...";
    }
    return "...";
}
std::vector<std::string> wrap(const std::string& s, float maxW, float size, int maxLines) {
    std::vector<std::string> lines;
    std::string line, word;
    auto flush = [&] {
        if (word.empty()) return;
        const std::string tryLine = line.empty() ? word : line + " " + word;
        if (textW(tryLine, size) <= maxW || line.empty()) line = tryLine;
        else lines.push_back(line), line = word;
        word.clear();
    };
    for (char ch : s) {
        if (ch == ' ' || ch == '\n') {
            flush();
            if (ch == '\n' && !line.empty()) lines.push_back(line), line.clear();
        } else word += ch;
    }
    flush();
    if (!line.empty()) lines.push_back(line);
    if (int(lines.size()) > maxLines) {
        lines.resize(size_t(maxLines));
        lines.back() = fit(lines.back() + " ...........", maxW, size);
    }
    return lines;
}

// ---- Colours ---------------------------------------------------------------------------------------------------------
struct Accent { const char* name; uint32_t rgba; };
const Accent kAccents[] = {
    {"Aero Blue", 0x3D8BFFFF}, {"Aqua", 0x22C7D6FF}, {"Mint", 0x2FD08CFF}, {"Violet", 0x8B6CFFFF},
    {"Rose", 0xFF4F7BFF},      {"Amber", 0xFFA928FF}, {"Pearl", 0xE6E9F0FF},
};
constexpr uint32_t C_PANEL = 0x0A0E16E8, C_PANEL_SOLID = 0x0A0E16F6, C_HEADER = 0x0F1522F4, C_LINE = 0xFFFFFF14,
                   C_TEXT = 0xEEF1F7FF, C_DIM = 0xA4ADBFFF, C_MUTED = 0x6E7790FF, C_ROWHOVER = 0xFFFFFF0C,
                   C_WARN = 0xFFB547FF, C_BAD = 0xFF6B6BFF, C_SHADOW = 0x00000060;

// ---- Input -----------------------------------------------------------------------------------------------------------
struct KeyEvent { int vk; bool repeat; };
std::vector<KeyEvent> g_keyEvents;   // key presses since the last frame (from ViceHook's keyboard handler)
std::string g_typed;                 // text those presses typed (keyboard layout and Shift, ViceHook's keyToText)
bool g_keyDown[256] = {};
bool g_usingPad = false;
util::Pad g_pad{}, g_padPrev{};
bool g_havePad = false;
float g_navWait[4] = {};             // repeat timers: up, down, left, right
VhMouse g_mouse{}, g_mousePrev{};
bool g_haveMouse = false;

// Edge of a pad button this frame.
bool padPressed(int bits) { return g_havePad && (g_pad.buttons & bits) && !(g_padPrev.buttons & bits); }
bool padHeld(int bits) { return g_havePad && (g_pad.buttons & bits) == bits; }

// ---- Modal cards: typing a name, yes / no, picking a key --------------------------------------------------------------
enum class Modal { None, Text, Confirm, Key };
Modal g_modal = Modal::None;
std::string g_modalPrompt, g_modalText, g_modalYes;
int g_modalSel = 1;  // Confirm: 0 the action, 1 cancel (selected first: a stray press does nothing)
std::function<void(const std::string&)> g_textDone;
std::function<void()> g_confirmDone;
void (*g_keyDone)(int) = nullptr;

// ---- Notifications ---------------------------------------------------------------------------------------------------
struct Toast { std::string text; bool warn; double shown; float life; int count = 1; };
std::mutex g_toastLock;
std::vector<Toast> g_toasts;
struct Working { std::string title, step; double since = 0; bool on = false; };
Working g_work;  // under g_toastLock

// ---- The panel's layout, set each frame ------------------------------------------------------------------------------
struct Layout {
    float s, x, y, w, headH, rowH, listY, descY, descH, footY, footH, totalH;
    int rows;
};
Layout g_l{};
double g_now = 0;
float g_openAnim = 0.f;  // 0 closed .. 1 open (a short fade and slide)
bool g_drew = false;

void computeLayout(int itemCount) {
    Layout& l = g_l;
    l.s = g_winH / 1080.f * float(std::max(70, std::min(150, g_look.scale))) / 100.f;
    // 1.1.0: slimmer (was 480 wide, 46 a row, a 118 header): more of the game shows beside it
    l.w = 420.f * l.s;
    l.headH = 86.f * l.s;
    l.rowH = 38.f * l.s;
    l.rows = std::max(1, std::min(itemCount, 12));
    l.descH = 66.f * l.s;
    l.footH = 34.f * l.s;
    const float margin = 36.f * l.s;
    l.x = g_look.side == 0 ? margin : g_winW - margin - l.w;
    l.y = 72.f * l.s;
    l.listY = l.y + l.headH;
    l.descY = l.listY + l.rows * l.rowH + 10.f * l.s;
    l.footY = l.descY + l.descH;
    l.totalH = l.footY + l.footH - l.y;
}
}  // namespace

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
uint32_t accentColour() {
    const int n = int(sizeof kAccents / sizeof kAccents[0]);
    return kAccents[std::max(0, std::min(g_look.accent, n - 1))].rgba;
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
int padComboIndex() {
    const auto& v = padCombos();
    for (size_t i = 0; i < v.size(); ++i)
        if (v[i].hold == g_keys.padHold && v[i].press == g_keys.padPress) return int(i);
    return -1;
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
void loadSettings() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");
    g_look.accent = ini.geti("accent", g_look.accent);
    g_look.side = ini.geti("menu_side", g_look.side) == 0 ? 0 : 1;
    if (ini.geti("layout", 1) < 2) g_look.side = 0;  // 1.1.0: the menu moved to the left by default (once; a later choice stays)
    g_look.scale = std::max(70, std::min(150, ini.geti("menu_scale", g_look.scale)));
    g_look.blur = ini.geti("menu_blur", g_look.blur ? 1 : 0) != 0;
    g_look.warnings = ini.geti("warnings", g_look.warnings ? 1 : 0) != 0;
    g_keys.key = ini.geti("open_key", g_keys.key);
    g_keys.padHold = ini.geti("open_pad_hold", g_keys.padHold);
    g_keys.padPress = ini.geti("open_pad_press", g_keys.padPress);
    ui::settings.warnings = g_look.warnings;
    ui::settings.experimental = true;
}
void saveSettings() {
    util::Ini ini;
    ini.load(util::dataDir() + L"settings.ini");  // keeps what the engine keeps in it (its own keys)
    ini.seti("accent", g_look.accent);
    ini.seti("menu_side", g_look.side);
    ini.seti("layout", 2);
    ini.seti("menu_scale", g_look.scale);
    ini.seti("menu_blur", g_look.blur ? 1 : 0);
    ini.seti("warnings", g_look.warnings ? 1 : 0);
    ini.seti("open_key", g_keys.key);
    ini.seti("open_pad_hold", g_keys.padHold);
    ini.seti("open_pad_press", g_keys.padPress);
    ui::settings.warnings = g_look.warnings;
    ini.saveSoon(util::dataDir() + L"settings.ini", "# Outfit & Body Manager settings (the menu: Settings)\n");
}

void setHome(int menuId) { g_home = menuId; }
void setTitle(const std::string& brand) { g_brand = brand; }
bool padInUse() { return g_usingPad; }
void captureKey(void (*done)(int vk)) {
    g_modal = Modal::Key;
    g_keyDone = done;
}
void askText(const std::string& prompt, const std::string& initial, void (*done)(const std::string&, void*), void* ctx) {
    ui::textInput(prompt, initial, [done, ctx](const std::string& s) { if (done) done(s, ctx); });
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
    omui::g_modalPrompt = prompt;
    omui::g_modalText = initial;
    omui::g_typed.clear();
    omui::g_textDone = std::move(done);
    if (!g_open) open();
}
bool textInputActive() { return omui::g_modal == omui::Modal::Text; }
void textInputStop() { if (omui::g_modal == omui::Modal::Text) omui::g_modal = omui::Modal::None; }
void notice(const std::string& text, bool warn) {
    if (text.empty() || (warn && !settings.warnings)) return;
    std::lock_guard<std::mutex> lock(omui::g_toastLock);
    for (omui::Toast& t : omui::g_toasts)
        if (t.text == text) {
            ++t.count;
            t.shown = omui::g_now;
            return;
        }
    const float life = std::min(10.f, 4.5f + float(text.size()) * 0.035f);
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
    omui::g_keyEvents.push_back(omui::KeyEvent{int(key), wasDown != FALSE});
    omui::g_usingPad = false;  // the prompts follow what was used last
    if (omui::g_modal == omui::Modal::Text) {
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
double g_comboStart = -1;  // the hold button went down (its press to the game held back a moment)
bool g_comboUsed = false;
bool openPressed() {
    bool hit = false;
    if (g_keys.key > 0 && g_modal != Modal::Text && g_modal != Modal::Key && keyEvent(g_keys.key)) hit = true;
    const int hold = g_keys.padHold, press = g_keys.padPress;
    if (hold && press && g_havePad) {
        const bool holdDown = (g_pad.buttons & hold) != 0;
        if (holdDown && !(g_padPrev.buttons & hold)) g_comboStart = g_now, g_comboUsed = false;
        if (!holdDown) g_comboStart = -1;
        if (holdDown) {
            // While the hold button is down the game doesn't get the second one; for its first 0.15 s it doesn't get the
            // hold button either (a quick tap of R3 that turns out not to be the combo is handed on after it).
            const bool early = g_comboStart >= 0 && g_now - g_comboStart < 0.15 && !g_comboUsed;
            pads::guardPad(uint32_t(press) | (early ? uint32_t(hold) : 0u), early ? 0u : (g_comboUsed ? 0u : uint32_t(hold)), early ? 0u : 250u);
            if (padPressed(press)) {
                g_comboUsed = true;
                hit = true;
            }
        }
    }
    return hit;
}

// ---- Drawing ---------------------------------------------------------------------------------------------------------
void drawSwitch(float x, float cy, bool on, float s, uint32_t accent) {
    const float w = 38.f * s, h = 22.f * s;
    rrect(x - w, cy - h / 2, w, h, h / 2, on ? accent : 0xFFFFFF26);
    circle(on ? x - h / 2 : x - w + h / 2, cy, h / 2 - 3.f * s, on ? 0xFFFFFFFF : 0xC9CFDAFF);
}
void drawSlider(float x, float cy, float w, float frac, float s, uint32_t accent) {
    frac = std::max(0.f, std::min(1.f, frac));
    const float h = 4.f * s;
    rrect(x, cy - h / 2, w, h, h / 2, 0xFFFFFF22);
    if (frac > 0.f) rrect(x, cy - h / 2, w * frac, h, h / 2, accent);
    circle(x + w * frac, cy, 6.5f * s, 0xFFFFFFFF);
}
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
std::string g_hoverHint;
int g_hoverRow = -1;
void drawPanel(float alpha) {
    if (ui::g_stack.empty()) return;
    ui::Frame& fr = ui::g_stack.back();
    ui::Menu& m = ui::get(fr.id);
    computeLayout(int(m.items.size()));
    const Layout& l = g_l;
    const float s = l.s;
    const uint32_t accent = accentColour();
    const float slide = (1.f - alpha) * 18.f * s * (g_look.side == 0 ? -1.f : 1.f);
    const float x = l.x + slide, y = l.y;

    // glass card: the game blurred behind it where ViceHook can, a soft shadow, the panel, a hairline
    rrect(x - 2 * s, y + 6 * s, l.w + 4 * s, l.totalH, 18.f * s, withAlpha(C_SHADOW, alpha));
    if (g_look.blur)
        if (DrawBlurFn blur = blurFn()) blur(x / g_winW, y / g_winH, l.w / g_winW, l.totalH / g_winH, 0.012f, 0);
    rrect(x, y, l.w, l.totalH, 16.f * s, withAlpha(g_look.blur && blurFn() ? C_PANEL : C_PANEL_SOLID, alpha));
    // header: the brand in the accent, the page title, then where you are
    rrect(x, y, l.w, l.headH, 16.f * s, withAlpha(C_HEADER, alpha));
    rect(x, y + l.headH - 16.f * s, l.w, 16.f * s, withAlpha(C_HEADER, alpha));
    rect(x + 20 * s, y + 16 * s, 22 * s, 3 * s, withAlpha(accent, alpha));
    text(g_brand, x + 20 * s, y + 30 * s, 11.5f * s, withAlpha(accent, alpha), 0, F_HEAD);
    const std::string title = m.title.empty() ? std::string("Menu") : m.title;
    text(fit(title, l.w - 110 * s, 23.f * s, F_HEAD), x + 20 * s, y + 54 * s, 23.f * s, withAlpha(C_TEXT, alpha), 0, F_HEAD);
    std::string crumb;
    for (size_t i = 0; i + 1 < ui::g_stack.size(); ++i) {
        if (!crumb.empty()) crumb += "  /  ";
        crumb += ui::get(ui::g_stack[i].id).title;
    }
    if (!m.filter.empty()) crumb = "Search: \"" + m.filter + "\"";
    if (!crumb.empty())
        text(fit(crumb, l.w - 40 * s, 12.5f * s), x + 20 * s, y + 74 * s, 12.5f * s, withAlpha(C_MUTED, alpha));
    const int n = int(m.items.size());
    const std::string count = n ? util::fmt("%d / %d", fr.sel + 1, n) : std::string();
    text(count, x + l.w - 20 * s, y + 54 * s, 12.5f * s, withAlpha(C_MUTED, alpha), 2);
    rect(x, y + l.headH - 1, l.w, 1, withAlpha(C_LINE, alpha));

    // rows
    if (fr.sel < fr.top) fr.top = fr.sel;
    if (fr.sel >= fr.top + l.rows) fr.top = fr.sel - l.rows + 1;
    fr.top = std::max(0, std::min(fr.top, std::max(0, n - l.rows)));
    if (n == 0) text("Nothing here yet", x + l.w / 2, l.listY + l.rowH / 2, 17.f * s, withAlpha(C_MUTED, alpha), 1);
    for (int r = 0; r < l.rows && fr.top + r < n; ++r) {
        const int i = fr.top + r;
        Item& it = m.items[size_t(i)];
        const float ry = l.listY + r * l.rowH, cy = ry + l.rowH / 2;
        const bool sel = i == fr.sel;
        const bool na = it.badge == ui::Badge::NA;
        if (sel) {
            rrect(x + 8 * s, ry + 2 * s, l.w - 16 * s, l.rowH - 4 * s, 9.f * s, withAlpha((accent & 0xFFFFFF00u) | 0x2E, alpha));
            rrect(x + 8 * s, ry + 10 * s, 3 * s, l.rowH - 20 * s, 1.5f * s, withAlpha(accent, alpha));
        } else if (i == g_hoverRow) {
            rrect(x + 8 * s, ry + 2 * s, l.w - 16 * s, l.rowH - 4 * s, 9.f * s, withAlpha(C_ROWHOVER, alpha));
        }
        const uint32_t tc = na ? C_MUTED : it.type == Type::Info ? C_DIM : C_TEXT;
        // right side first: what it leaves for the label
        float right = x + l.w - 26 * s;
        const std::string v = itemValue(it);
        if (it.type == Type::Toggle) {
            drawSwitch(right, cy, it.b && *it.b, s, withAlpha(accent, alpha));
            right -= 50 * s;
        } else if (it.type == Type::Link) {
            drawChevron(right, cy, s, withAlpha(sel ? C_TEXT : C_MUTED, alpha));
            right -= 18 * s;
            if (!v.empty()) {
                const std::string vv = fit(v, 120 * s, 13.5f * s);
                text(vv, right, cy, 13.5f * s, withAlpha(C_DIM, alpha), 2);
                right -= textW(vv, 13.5f * s) + 12 * s;
            }
        } else if (it.type == Type::Int || it.type == Type::Float) {
            float frac = 0.f;
            if (it.type == Type::Int && it.i && it.imax > it.imin) frac = float(*it.i - it.imin) / float(it.imax - it.imin);
            if (it.type == Type::Float && it.f && it.fmax > it.fmin) frac = (*it.f - it.fmin) / (it.fmax - it.fmin);
            text(v, right, cy, 13.5f * s, withAlpha(sel ? C_TEXT : C_DIM, alpha), 2);
            right -= 58 * s;
            drawSlider(right - 92 * s, cy, 92 * s, frac, s, withAlpha(accent, alpha));
            right -= 104 * s;
        } else if (it.type == Type::List) {
            const std::string vv = fit(v, 150 * s, 13.5f * s);
            const float vw = textW(vv, 13.5f * s);
            if (sel) drawChevron(right, cy, s, withAlpha(accent, alpha));
            text(vv, right - 14 * s, cy, 13.5f * s, withAlpha(sel ? C_TEXT : C_DIM, alpha), 2);
            if (sel) drawChevron(right - 26 * s - vw, cy, s, withAlpha(accent, alpha), true);
            right -= vw + 40 * s;
        } else if (!v.empty()) {
            const std::string vv = fit(v, 150 * s, 13.5f * s);
            text(vv, right, cy, 13.5f * s, withAlpha(it.type == Type::Info ? C_TEXT : C_DIM, alpha), 2);
            right -= textW(vv, 13.5f * s) + 14 * s;
        }
        if (it.badge != ui::Badge::None) {
            const char* b = it.badge == ui::Badge::Exp ? "EXP" : "N/A";
            const float bw = textW(b, 11.f * s, F_HEAD) + 12 * s;
            rrect(right - bw, cy - 10 * s, bw, 20 * s, 10 * s, withAlpha(it.badge == ui::Badge::Exp ? 0xFFB54733 : 0xFFFFFF1A, alpha));
            text(b, right - bw / 2, cy, 11.f * s, withAlpha(it.badge == ui::Badge::Exp ? C_WARN : C_MUTED, alpha), 1, F_HEAD);
            right -= bw + 10 * s;
        }
        const float lx = x + 22 * s;
        text(fit(it.label, std::max(40 * s, right - lx), 15.5f * s), lx, cy, 15.5f * s, withAlpha(tc, alpha));
    }
    // scroll bar
    if (n > l.rows) {
        const float trackH = l.rows * l.rowH - 8 * s, barH = std::max(28 * s, trackH * float(l.rows) / float(n));
        const float barY = l.listY + 4 * s + (trackH - barH) * float(fr.top) / float(std::max(1, n - l.rows));
        rrect(x + l.w - 6 * s, l.listY + 4 * s, 3 * s, trackH, 1.5f * s, withAlpha(0xFFFFFF10, alpha));
        rrect(x + l.w - 6 * s, barY, 3 * s, barH, 1.5f * s, withAlpha(0xFFFFFF50, alpha));
    }
    // description of the selected row
    rect(x + 18 * s, l.descY - 4 * s, l.w - 36 * s, 1, withAlpha(C_LINE, alpha));
    if (fr.sel >= 0 && fr.sel < n) {
        const Item& it = m.items[size_t(fr.sel)];
        std::string d = it.desc;
        if (it.badge == ui::Badge::Exp) d += d.empty() ? "Experimental." : " (Experimental.)";
        const std::vector<std::string> lines = wrap(d, l.w - 52 * s, 13.f * s, 3);
        for (size_t i = 0; i < lines.size(); ++i)
            text(lines[i], x + 20 * s, l.descY + 12 * s + float(i) * 17 * s, 13.f * s, withAlpha(C_DIM, alpha));
    }
    // footer: the controls, in the labels of what you used last
    rect(x, l.footY, l.w, 1, withAlpha(C_LINE, alpha));
    std::string hint;
    const Item* cur = fr.sel >= 0 && fr.sel < n ? &m.items[size_t(fr.sel)] : nullptr;
    const bool canAdjust = cur && cur->adjustable();
    const bool ps = pads::connectedFamily() == 1;
    if (g_usingPad) {
        const char *a = ps ? "Cross" : "A", *b = ps ? "Circle" : "B";
        hint = util::fmt("%s Select   %s Back", a, b);
        if (canAdjust) hint += "   Left/Right Change";
        else if (cur && cur->onRight) hint += "   Right " + cur->rightHint;
    } else {
        hint = "Enter Select   Backspace Back";
        if (canAdjust) hint += "   Left/Right Change";
        else if (cur && cur->onRight) hint += "   Right " + cur->rightHint;
    }
    text(fit(hint, l.w - 40 * s, 12.f * s), x + 20 * s, l.footY + l.footH / 2, 12.f * s, withAlpha(C_MUTED, alpha));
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
        const std::vector<std::string> lines = wrap(c.note, side - 24 * s, 13.f * s, 5);
        const float top = y + pad + side / 2 - float(lines.size()) * 9 * s;
        for (size_t i = 0; i < lines.size(); ++i)
            text(lines[i], x + w / 2, top + float(i) * 18 * s, 13.f * s, withAlpha(C_MUTED, alpha), 1);
    }
    const std::string title = c.title.empty() ? it.label : c.title;
    text(fit(title, w - 28 * s, 14.f * s, F_HEAD), x + 14 * s, y + h - 23 * s, 14.f * s, withAlpha(C_TEXT, alpha), 0, F_HEAD);
}

void drawModal(float alpha) {
    if (g_modal == Modal::None || ui::g_stack.empty()) return;
    const Layout& l = g_l;
    const float s = l.s;
    const uint32_t accent = accentColour();
    rrect(l.x, l.y, l.w, l.totalH, 16.f * s, withAlpha(0x000000A0, alpha));
    const float cx = l.x + 20 * s, cw = l.w - 40 * s;
    const float cy = l.y + l.headH + 30 * s;
    if (g_modal == Modal::Text) {
        const float ch = 176 * s;
        rrect(cx, cy, cw, ch, 14 * s, withAlpha(0x151C2BFF, alpha));
        text(fit(g_modalPrompt, cw - 40 * s, 18.f * s), cx + 20 * s, cy + 30 * s, 18.f * s, withAlpha(C_TEXT, alpha));
        rrect(cx + 20 * s, cy + 54 * s, cw - 40 * s, 50 * s, 10 * s, withAlpha(0x0A0E16FF, alpha));
        rrect(cx + 20 * s, cy + 102 * s, cw - 40 * s, 2 * s, 1 * s, withAlpha(accent, alpha));
        const bool caret = std::fmod(g_now, 1.0) < 0.55;
        const std::string shown = fit(g_modalText, cw - 80 * s, 19.f * s);
        text(shown + (caret ? "|" : " "), cx + 34 * s, cy + 79 * s, 19.f * s, withAlpha(C_TEXT, alpha));
        text(g_usingPad ? std::string("Type on the keyboard.  A Done   B Cancel") : std::string("Enter Done    Esc Cancel"),
             cx + 20 * s, cy + 140 * s, 13.5f * s, withAlpha(C_MUTED, alpha));
    } else if (g_modal == Modal::Confirm) {
        const std::vector<std::string> wrapped = wrap(g_modalPrompt, cw - 40 * s, 17.f * s, 3);
        const float ch = 70 * s + float(wrapped.size()) * 22 * s + 2 * 50 * s;
        rrect(cx, cy, cw, ch, 14 * s, withAlpha(0x151C2BFF, alpha));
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
        rrect(cx, cy, cw, ch, 14 * s, withAlpha(0x151C2BFF, alpha));
        text("Press the key that should open the menu", cx + 20 * s, cy + 36 * s, 17.f * s, withAlpha(C_TEXT, alpha));
        text("Esc: no keyboard key    Backspace: keep it as it is", cx + 20 * s, cy + 80 * s, 13.5f * s, withAlpha(C_MUTED, alpha));
    }
}

void drawToasts() {
    std::lock_guard<std::mutex> lock(g_toastLock);
    if (g_toasts.empty() && !g_work.on) return;
    const float s = g_winH / 1080.f;
    const float w = 420 * s;
    // beside the open menu, else in the same column it opens in
    const bool rightSide = g_look.side == 1;
    float x = rightSide ? g_winW - 46 * s - w : 46 * s;
    if (ui::g_open) x = rightSide ? g_l.x - w - 16 * s : g_l.x + g_l.w + 16 * s;
    float y = 84 * s;
    const uint32_t accent = accentColour();
    if (g_work.on) {  // the working card: a spinner, what's going on, the step, and that it isn't stuck
        const double age = g_now - g_work.since;
        const float a = float(std::min(1.0, age / 0.15));
        const float h = 92 * s;
        rrect(x, y, w, h, 12 * s, withAlpha(C_PANEL_SOLID, a));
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
        text(fit(g_work.title, tw, 16.f * s, F_HEAD), tx, y + 24 * s, 16.f * s, withAlpha(C_TEXT, a), 0, F_HEAD);
        if (!g_work.step.empty()) text(fit(g_work.step, tw, 13.5f * s), tx, y + 47 * s, 13.5f * s, withAlpha(C_DIM, a));
        const std::string hint = age > 8 ? util::fmt("Still working (%.0f s). It isn't stuck.", age) : std::string("This takes a few seconds. It isn't stuck.");
        text(fit(hint, tw, 12.5f * s), tx, y + 69 * s, 12.5f * s, withAlpha(C_MUTED, a));
        y += h + 10 * s;
    }
    for (auto it = g_toasts.begin(); it != g_toasts.end();) {
        const double age = g_now - it->shown;
        if (age > it->life) { it = g_toasts.erase(it); continue; }
        const float a = float(std::min(1.0, std::min(age / 0.18, (it->life - age) / 0.4)));
        std::string t = it->text + (it->count > 1 ? util::fmt("  (x%d)", it->count) : std::string());
        const std::vector<std::string> lines = wrap(t, w - 40 * s, 15.f * s, 4);
        const float h = 26 * s + float(lines.size()) * 20 * s;
        rrect(x, y, w, h, 12 * s, withAlpha(C_PANEL_SOLID, a));
        rrect(x + 10 * s, y + 10 * s, 4 * s, h - 20 * s, 2 * s, withAlpha(it->warn ? C_WARN : accent, a));
        for (size_t i = 0; i < lines.size(); ++i)
            text(lines[i], x + 26 * s, y + 23 * s + float(i) * 20 * s, 15.f * s, withAlpha(C_TEXT, a));
        y += h + 10 * s;
        ++it;
    }
}

// ---- What the keys and buttons do --------------------------------------------------------------------------------------
void handleModal(float dt) {
    const bool enter = keyEvent(VK_RETURN) || padPressed(XINPUT_GAMEPAD_A);
    const bool esc = keyEvent(VK_ESCAPE) || padPressed(XINPUT_GAMEPAD_B);
    if (g_modal == Modal::Text) {
        if (!g_typed.empty()) {
            for (char ch : g_typed)
                if (static_cast<unsigned char>(ch) >= 0x20 && ch != 0x7F && g_modalText.size() < 60) g_modalText += ch;
            g_typed.clear();
        }
        for (const KeyEvent& e : g_keyEvents)
            if (e.vk == VK_BACK && !g_modalText.empty()) {
                size_t n = g_modalText.size();
                while (n > 0 && (static_cast<unsigned char>(g_modalText[n - 1]) & 0xC0) == 0x80) --n;
                g_modalText.resize(n > 0 ? n - 1 : 0);
            }
        if (keyEvent('V') && (ui::keyDown(VK_CONTROL))) {
            if (OpenClipboard(nullptr)) {
                if (HANDLE h = GetClipboardData(CF_UNICODETEXT))
                    if (const wchar_t* w = static_cast<const wchar_t*>(GlobalLock(h))) {
                        std::string add = util::toUtf8(w);
                        GlobalUnlock(h);
                        for (char ch : add)
                            if (static_cast<unsigned char>(ch) >= 0x20 && g_modalText.size() < 60) g_modalText += ch;
                    }
                CloseClipboard();
            }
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
            if (my >= g_l.listY && my < g_l.listY + g_l.rows * g_l.rowH) {
                const int r = fr.top + int((my - g_l.listY) / g_l.rowH);
                if (r >= 0 && r < n) {
                    g_hoverRow = r;
                    if ((g_mouse.buttons & 1) && !(g_mousePrev.buttons & 1)) {
                        if (fr.sel == r) return activate(r);
                        fr.sel = r;
                    }
                }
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
}
}  // namespace

void tick(double now, float dt) {
    g_now = now;
    updateWindow(now);
    readPad();
    readMouse();
    bool toggled = false;
    if (openPressed() && g_modal != Modal::Text && g_modal != Modal::Key) {
        toggled = true;
        if (ui::g_open) ui::close();
        else ui::open();
    }
    if (ui::g_open) {
        // The menu's keys and the d-pad, A and B stay out of the game while it's open (WASD still walks); every key
        // while a name is typed.
        pads::block(g_modal == Modal::Text || g_modal == Modal::Key ? VH_BLOCK_KEYBOARD | VH_BLOCK_PAD_NAV
                                                                    : VH_BLOCK_PAD_NAV | pads::kBlockMenuKeys);
        // our other keys too (Esc would open the game's pause menu), where the layer lets single keys be kept
        for (int vk : {VK_ESCAPE, VK_PRIOR, VK_NEXT, VK_HOME, VK_END, g_keys.key})
            if (vk > 0) pads::blockKey(vk);
        if (toggled) {
            // the press that opened it (d-pad Left, F3) isn't also a press in the menu: a list row stays as it is
            g_navWait[2] = 0.32f;
        } else if (g_modal != Modal::None) {
            handleModal(dt);
        } else {
            handleMenu(dt);
        }
    }
    g_keyEvents.clear();
    if (g_modal != Modal::Text) g_typed.clear();

    // drawn last, after anything above changed the page
    g_openAnim = std::max(0.f, std::min(1.f, g_openAnim + (ui::g_open ? dt : -dt) / 0.12f));
    if (g_openAnim > 0.f && !ui::g_stack.empty()) {
        const float a = g_openAnim * g_openAnim * (3.f - 2.f * g_openAnim);
        drawPanel(a);
        drawCard(a);
        drawModal(a);
    }
    g_drew = g_openAnim > 0.f && !ui::g_stack.empty();
    {
        std::lock_guard<std::mutex> lock(g_toastLock);
        g_drew = g_drew || !g_toasts.empty() || g_work.on;
    }
    drawToasts();
}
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
bool workingShown() {
    std::lock_guard<std::mutex> lock(g_toastLock);
    return g_work.on;
}
}  // namespace omui
