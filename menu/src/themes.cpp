// Outfit & Body Manager 1.3.3 - menu themes (Nate: "add theme share codes aswell where people can make themes out of code";
// "make sure the theme and ui sharing are phenomenal so players can redo the entire look of the menu").
// Settings > Appearance > Theme: ready-made themes, every colour of the menu, and its styles (the selection, the header,
// the icons, the edge, the corners, see-through, the size and weight of the words). Save This Theme puts it in the
// library (library\themes), where the desktop app shares it as a THEME1- code and has a theme maker with a live preview.
// My Themes puts one on. The standard look stays one press away. A theme can't make the menu unreadable (omui.cpp).
#include "themes.h"

#include "omui.h"
#include "../engine/src/obm_engine.h"

#include <algorithm>
#include <cstdlib>
#include <ctime>
#include <iterator>

namespace themes {
namespace {
struct Swatch { const char* name; uint32_t rgb; };
const Swatch kPanels[] = {{"Midnight", 0x0A0E16}, {"Charcoal", 0x141414}, {"Slate", 0x1A2230}, {"Navy", 0x0B1530},
                          {"Plum", 0x1E0F26},     {"Forest", 0x0C1A12},   {"Wine", 0x260C14},  {"Espresso", 0x1E1510},
                          {"Ocean", 0x062026},    {"Sunset", 0x2A0F1E},   {"Black", 0x050505}, {"Paper", 0xF2F0EA},
                          {"Snow", 0xFAFBFD},     {"Sand", 0xEDE3D0}};
const Swatch kTexts[] = {{"White", 0xEEF1F7}, {"Warm White", 0xFFF1DC}, {"Ice", 0xDDEBFF}, {"Mint", 0xDDFFF0},
                         {"Pink", 0xFFE0EE},  {"Gold", 0xF5DFA0},       {"Grey", 0xB8BEC9}, {"Ink", 0x1B1F27}, {"Brown", 0x3A2A1C}};
const Swatch kAccents[] = {{"Aero Blue", 0x3D8BFF}, {"Aqua", 0x22C7D6},     {"Mint", 0x2FD08C},  {"Violet", 0x8B6CFF},
                           {"Rose", 0xFF4F7B},      {"Amber", 0xFFA928},    {"Pearl", 0xE6E9F0}, {"Lime", 0x9BE22D},
                           {"Coral", 0xFF7A59},     {"Hot Pink", 0xFF3EA5}, {"Gold", 0xE8C04A},  {"Red", 0xFF3B3B},
                           {"Steel", 0x9BB3D9},     {"Purple", 0xA06BFF},   {"Teal", 0x14B8A6},  {"White", 0xFFFFFF},
                           {"Black", 0x101010}};

// One colour row: which colour of the theme, its swatches, whether it can be "Standard" (0: worked out from the rest)
struct ColourRow { const char* label; const char* desc; uint32_t omui::Theme::*field; const Swatch* sw; int count; bool canStandard; };
const ColourRow kColours[] = {
    {"Background", "The panel's colour.", &omui::Theme::panel, kPanels, int(std::size(kPanels)), false},
    {"Header", "The top of the panel, where the title is (Standard: a shade of the background).", &omui::Theme::header, kPanels,
     int(std::size(kPanels)), true},
    {"Text", "The colour of the rows' words.", &omui::Theme::text, kTexts, int(std::size(kTexts)), false},
    {"Small Text", "Descriptions, values and where you are (Standard: a softer shade of the text).", &omui::Theme::subtext, kTexts,
     int(std::size(kTexts)), true},
    {"Accent", "Switches, sliders, the logo and the selection.", &omui::Theme::accent, kAccents, int(std::size(kAccents)), false},
    {"Second Accent", "The other end of the gradients: the top line, the header's light and the sliders (Standard: the accent turned "
     "toward violet).", &omui::Theme::accent2, kAccents, int(std::size(kAccents)), true},
    {"Selection", "The selected row's highlight (Standard: the accent).", &omui::Theme::select, kAccents, int(std::size(kAccents)), true},
    {"Selected Text", "The selected row's words (Standard: white, or what reads best on it).", &omui::Theme::selText, kTexts,
     int(std::size(kTexts)), true},
    {"Edge", "The thin line around the panel (Standard: a faint white).", &omui::Theme::outlineCol, kAccents, int(std::size(kAccents)), true},
};
constexpr int kColourCount = int(std::size(kColours));
int g_pick[kColourCount] = {};
int g_page = -1, g_mine = -1, g_ready = -1, g_colours = -1, g_style = -1;

// The list for a row: Standard (when it can be), the swatches, From a Code
std::vector<std::string> names(const ColourRow& r) {
    std::vector<std::string> v;
    if (r.canStandard) v.emplace_back("Standard");
    for (int i = 0; i < r.count; ++i) v.emplace_back(r.sw[i].name);
    v.emplace_back("From a Code");
    return v;
}
int indexOf(const ColourRow& r, uint32_t rgba) {
    const int off = r.canStandard ? 1 : 0;
    if (r.canStandard && !(rgba & 0xFFFFFF00u)) return 0;
    for (int i = 0; i < r.count; ++i)
        if (r.sw[i].rgb == (rgba >> 8)) return i + off;
    return r.count + off;  // a colour from a code
}
const char* const kSelStyles[] = {"Soft", "Solid", "Outline", "Bar Only"};
const char* const kHeaderStyles[] = {"Glow", "Flat", "Band"};
const char* const kIconStyles[] = {"Tiles", "Plain", "None"};
const char* const kFonts[] = {"Standard", "Light", "Bold"};

std::wstring dir() {
    std::wstring d = util::dataDir() + L"library\\";
    CreateDirectoryW(d.c_str(), nullptr);
    d += L"themes\\";
    CreateDirectoryW(d.c_str(), nullptr);
    return d;
}
uint32_t hex(const json::Value& v, const char* k, uint32_t def) {
    std::string s = v.s(k);
    if (!s.empty() && s[0] == '#') s.erase(0, 1);
    if (s.size() != 6 || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return def;
    return (uint32_t(std::strtoul(s.c_str(), nullptr, 16)) << 8) | 0xFF;
}
void pull() {
    const omui::Theme& t = omui::theme();
    for (int i = 0; i < kColourCount; ++i) g_pick[i] = indexOf(kColours[i], t.*kColours[i].field);
}
// the first change starts from the standard look, as a theme of its own
omui::Theme& editable() {
    omui::Theme& t = omui::theme();
    if (!t.custom) {
        t = omui::Theme{};
        t.accent = omui::accentColour();
        t.custom = true;
    }
    return t;
}
void store() {
    omui::theme().name.clear();
    omui::applyTheme();
    omui::saveTheme();
}
void colourChanged(int row) {
    omui::Theme& t = editable();
    const ColourRow& r = kColours[row];
    const int off = r.canStandard ? 1 : 0;
    const int k = g_pick[row];
    if (r.canStandard && k == 0) t.*r.field = 0;
    else if (k - off >= 0 && k - off < r.count) t.*r.field = (r.sw[k - off].rgb << 8) | 0xFF;
    store();
}
json::Value themeData(const omui::Theme& t) {
    json::Value d = json::Value::object();
    d.set("v", json::Value::number(1));
    auto col = [&d](const char* k, uint32_t c, bool optional) {
        if (!optional || (c & 0xFFFFFF00u)) d.set(k, json::Value::string(util::fmt("#%06X", c >> 8)));
    };
    col("accent", t.accent, false), col("panel", t.panel, false), col("text", t.text, false);
    col("header", t.header, true), col("subtext", t.subtext, true), col("accent2", t.accent2, true), col("select", t.select, true);
    col("select_text", t.selText, true), col("outline_color", t.outlineCol, true);
    d.set("opacity", json::Value::number(t.opacity));
    d.set("round", json::Value::number(t.round));
    d.set("outline", json::Value::number(t.outline));
    d.set("glow", json::Value::number(t.glow));
    d.set("select_style", json::Value::number(t.selStyle));
    d.set("header_style", json::Value::number(t.headerStyle));
    d.set("icons", json::Value::number(t.iconStyle));
    d.set("top_line", json::Value::number(t.topLine));
    d.set("text_size", json::Value::number(t.textSize));
    d.set("font", json::Value::number(t.font));
    return d;
}
bool readJson(const std::wstring& path, json::Value* out) {
    std::string text;
    for (const std::string& l : util::readLines(path)) text += l + "\n";
    return !text.empty() && json::parse(text, out) && out->type == json::Value::Object;
}
struct Saved { std::string name; std::wstring file; json::Value data; };
std::vector<Saved> saved() {
    std::vector<Saved> out;
    const std::wstring d = dir();
    WIN32_FIND_DATAW fd;
    HANDLE h = FindFirstFileW((d + L"*.json").c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        json::Value v;
        if (!readJson(d + fd.cFileName, &v) || v.s("type") != "theme") continue;
        const json::Value* data = v.get("data");
        if (data && data->type == json::Value::Object) out.push_back(Saved{v.s("name"), fd.cFileName, *data});
    } while (FindNextFileW(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end(), [](const Saved& a, const Saved& b) { return util::lower(a.name) < util::lower(b.name); });
    return out;
}
// A theme from its data (a code's or a file's): every key optional but the three colours; numbers kept in range. A key
// a later version adds is left alone, so a newer code still puts on what this version knows.
omui::Theme fromData(const json::Value& d, const std::string& name) {
    omui::Theme t;
    t.custom = true;
    t.name = name;
    t.accent = hex(d, "accent", t.accent), t.panel = hex(d, "panel", t.panel), t.text = hex(d, "text", t.text);
    t.header = hex(d, "header", 0), t.subtext = hex(d, "subtext", 0), t.accent2 = hex(d, "accent2", 0), t.select = hex(d, "select", 0);
    t.selText = hex(d, "select_text", 0), t.outlineCol = hex(d, "outline_color", 0);
    auto num = [&d](const char* k, int def, int lo, int hi) { return std::max(lo, std::min(hi, int(d.n(k, def)))); };
    t.opacity = num("opacity", 91, 40, 100), t.round = num("round", 100, 0, 150), t.outline = num("outline", 50, 0, 100);
    t.glow = num("glow", 100, 0, 100), t.selStyle = num("select_style", 0, 0, 3), t.headerStyle = num("header_style", 0, 0, 2);
    t.iconStyle = num("icons", 0, 0, 2), t.topLine = num("top_line", 1, 0, 1), t.textSize = num("text_size", 100, 90, 115);
    t.font = num("font", 0, 0, 2);
    return t;
}
void putOn(const omui::Theme& t) {
    omui::theme() = t;
    omui::applyTheme();
    omui::saveTheme();
    pull();
    util::toast("Theme \"%s\" is on", t.name.c_str());
}
void save(const std::string& name) {
    const std::wstring d = dir();
    std::string slug;
    for (char c : util::lower(name)) slug += (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ? c : '-';
    if (slug.empty()) slug = "theme";
    std::wstring file = util::toWide(slug) + L".json";
    for (int n = 2; util::fileExists(d + file); ++n) file = util::toWide(slug + "-" + std::to_string(n)) + L".json";
    json::Value v = json::Value::object();
    v.set("type", json::Value::string("theme"));
    v.set("format", json::Value::number(1));
    v.set("name", json::Value::string(name));
    v.set("data", themeData(omui::theme()));
    v.set("created", json::Value::number(double(std::time(nullptr))));
    v.set("saved_by", json::Value::string("game"));
    if (!util::writeFile(d + file, json::write(v))) return util::notify("The theme couldn't be saved (the disk refused it).");
    omui::theme().name = name;
    omui::saveTheme();
    util::toast("Theme \"%s\" saved", name.c_str());
}
std::string nowName() {
    const omui::Theme& x = omui::theme();
    return x.custom ? (x.name.empty() ? std::string("Your own") : x.name) : std::string("Standard");
}

void themePage(ui::Menu& m) {
    pull();
    m.info("Theme", omui::theme().custom ? "Your menu's own look. Save it to share it as a code from the desktop app (which has a theme "
           "maker with a live preview)." : "The standard look. Pick a ready-made theme, or change anything on Colours and Style.",
           [] { return nowName(); });
    m.link("Ready-Made Themes", g_ready, "Themes that come with the menu: put one on, then change anything you like.");
    m.link("Colours", g_colours, "Every colour of the menu: background, header, text, small text, accent, second accent, selection, "
           "selected text and edge.");
    m.link("Style", g_style, "How it's drawn: the selection, the header, the icons, the edge, corners, see-through, and the size and "
           "weight of the words.");
    m.action("Save This Theme...", "Keeps this look under a name (My Themes). The desktop app shares it as a code.", [] {
        if (!omui::theme().custom) return util::notify("Change something first: this is the standard look.");
        ui::textInput("Name this theme:", omui::theme().name, [](const std::string& s) {
            const std::string name = util::trim(s);
            if (name.empty()) return util::notify("Give it a name.");
            save(name);
            ui::refresh();
        });
    });
    m.link("My Themes", g_mine, "Your saved themes and the ones imported from codes: pick one to put it on.");
    m.action("Back to the Standard Look", "The menu as it comes.", [] {
        omui::theme() = omui::Theme{};
        omui::applyTheme();
        omui::saveTheme();
        ui::refresh();
    });
}
void readyPage(ui::Menu& m) {
    for (const auto& r : omui::readyThemes()) {
        m.action(r.first, "Puts this theme on. Change anything after, and save it as your own.", [name = r.first, t = r.second] {
            omui::Theme x = t;
            x.name = name;
            putOn(x);
            ui::refresh();
        });
        m.swatch([c = r.second.accent] { return c; });
    }
}
void coloursPage(ui::Menu& m) {
    pull();
    for (int i = 0; i < kColourCount; ++i) {
        const ColourRow& r = kColours[i];
        m.list(r.label, &g_pick[i], names(r), r.desc, [i] { colourChanged(i); ui::refresh(); }).noSave();
        m.swatch([i] {
            const omui::Theme& t = omui::theme();
            const uint32_t c = t.*kColours[i].field;
            return (c & 0xFFFFFF00u) ? c : 0x80808000u;
        });
    }
}
int g_sel = 0, g_head = 0, g_icons = 0, g_glow = 100, g_edge = 50, g_op = 91, g_rd = 100, g_size = 100, g_font = 0;
bool g_top = true;
void stylePage(ui::Menu& m) {
    const omui::Theme& t = omui::theme();
    g_sel = t.selStyle, g_head = t.headerStyle, g_icons = t.iconStyle, g_glow = t.glow, g_edge = t.outline, g_op = t.opacity;
    g_rd = t.round, g_size = t.textSize, g_font = t.font, g_top = t.topLine != 0;
    auto vec = [](const char* const* a, int n) { return std::vector<std::string>(a, a + n); };
    m.list("Selection", &g_sel, vec(kSelStyles, 4), "How the selected row is marked: a soft glow, a solid fill, an outline, or the bar alone.",
           [] { editable().selStyle = g_sel; store(); }).noSave();
    m.list("Header", &g_head, vec(kHeaderStyles, 3), "The top of the panel: a light in the accent's colours, flat, or a band of the two accents.",
           [] { editable().headerStyle = g_head; store(); }).noSave();
    m.integer("Header Light", &g_glow, 0, 100, 10, "%d%%", "How bright the header's light is (with the Glow header).",
              [] { editable().glow = g_glow; store(); }).noSave();
    m.toggle("Top Line", &g_top, "The thin gradient line along the top of the panel.", [] { editable().topLine = g_top ? 1 : 0; store(); });
    m.list("Icons", &g_icons, vec(kIconStyles, 3), "The rows' icons: on tiles, plain, or none at all.",
           [] { editable().iconStyle = g_icons; store(); }).noSave();
    m.integer("Edge", &g_edge, 0, 100, 10, "%d%%", "How strong the line around the panel is (0%: none).",
              [] { editable().outline = g_edge; store(); }).noSave();
    m.integer("See-Through", &g_op, 40, 100, 5, "%d%%", "How solid the panel is (100%: not see-through).",
              [] { editable().opacity = g_op; store(); }).noSave();
    m.integer("Corners", &g_rd, 0, 150, 10, "%d%%", "How round the panel's corners are (0%: square).", [] { editable().round = g_rd; store(); }).noSave();
    m.integer("Text Size", &g_size, 90, 115, 5, "%d%%", "The size of the words.", [] { editable().textSize = g_size; store(); }).noSave();
    m.list("Lettering", &g_font, vec(kFonts, 3), "The rows' lettering: standard, light or bold.", [] { editable().font = g_font; store(); }).noSave();
}
void minePage(ui::Menu& m) {
    const auto list = saved();
    if (list.empty()) return void(m.info("No saved themes", "Make one on the Theme page, or import a code with the desktop app."));
    for (const Saved& s : list) {
        m.action(s.name, "Puts this theme on (Right: delete it).", [s] { putOn(fromData(s.data, s.name)); ui::refresh(); });
        m.swatch([c = hex(s.data, "accent", 0x3D8BFFFF)] { return c; });
        m.items.back().onRight = [file = s.file, name = s.name] {
            DeleteFileW((dir() + file).c_str());
            util::toast("Theme \"%s\" deleted", name.c_str());
            ui::refresh();
        };
        m.items.back().rightHint = "Delete", m.written();
    }
}
}  // namespace

int page() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Theme", "settings_theme");
    ui::get(g_page).remember = false;
    ui::get(g_page).rebuild = [](ui::Menu& m) { themePage(m); };
    g_mine = ui::create("My Themes", "settings_themes");
    ui::get(g_mine).remember = false;
    ui::get(g_mine).rebuild = [](ui::Menu& m) { minePage(m); };
    g_ready = ui::create("Ready-Made Themes", "settings_themes_ready");
    ui::get(g_ready).remember = false;
    ui::get(g_ready).rebuild = [](ui::Menu& m) { readyPage(m); };
    g_colours = ui::create("Colours", "settings_theme_colours");
    ui::get(g_colours).remember = false;
    ui::get(g_colours).rebuild = [](ui::Menu& m) { coloursPage(m); };
    g_style = ui::create("Style", "settings_theme_style");
    ui::get(g_style).remember = false;
    ui::get(g_style).rebuild = [](ui::Menu& m) { stylePage(m); };
    return g_page;
}
}  // namespace themes
