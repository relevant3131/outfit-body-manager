// Outfit & Body Manager 1.3.3 - menu themes (Nate: "add theme share codes aswell where people can make themes out of code").
// Settings > Appearance > Theme: the panel's background, text, accent, see-through and corners, from a few ready colours;
// Save This Theme puts it in the library (library\themes), where the desktop app shares it as a THEME1- code (and makes
// themes in any colour). My Themes puts one on. The standard look stays one press away.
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
                          {"Ocean", 0x062026},    {"Sunset", 0x2A0F1E}};
const Swatch kTexts[] = {{"White", 0xEEF1F7}, {"Warm White", 0xFFF1DC}, {"Ice", 0xDDEBFF}, {"Mint", 0xDDFFF0}, {"Pink", 0xFFE0EE}};
const Swatch kAccents[] = {{"Aero Blue", 0x3D8BFF}, {"Aqua", 0x22C7D6}, {"Mint", 0x2FD08C}, {"Violet", 0x8B6CFF},
                           {"Rose", 0xFF4F7B},      {"Amber", 0xFFA928}, {"Pearl", 0xE6E9F0}, {"Lime", 0x9BE22D},
                           {"Coral", 0xFF7A59},     {"Hot Pink", 0xFF3EA5}, {"Gold", 0xE8C04A}, {"Red", 0xFF3B3B}};
template <size_t N>
std::vector<std::string> names(const Swatch (&s)[N]) {
    std::vector<std::string> v;
    for (const Swatch& x : s) v.emplace_back(x.name);
    v.emplace_back("From a Code");
    return v;
}
template <size_t N>
int indexOf(const Swatch (&s)[N], uint32_t rgba) {
    for (size_t i = 0; i < N; ++i)
        if (s[i].rgb == (rgba >> 8)) return int(i);
    return int(N);  // a colour from a code
}
int g_panel = 0, g_text = 0, g_accent = 0, g_page = -1, g_mine = -1;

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
    g_panel = indexOf(kPanels, t.panel), g_text = indexOf(kTexts, t.text), g_accent = indexOf(kAccents, t.accent);
}
void changed() {
    omui::Theme& t = omui::theme();
    if (!t.custom) {  // the first change starts from the standard look
        t = omui::Theme{};
        t.accent = omui::accentColour();
        t.custom = true;
    }
    if (g_panel < int(std::size(kPanels))) t.panel = (kPanels[g_panel].rgb << 8) | 0xFF;
    if (g_text < int(std::size(kTexts))) t.text = (kTexts[g_text].rgb << 8) | 0xFF;
    if (g_accent < int(std::size(kAccents))) t.accent = (kAccents[g_accent].rgb << 8) | 0xFF;
    t.name.clear();
    omui::applyTheme();
    omui::saveTheme();
}
json::Value themeData() {
    const omui::Theme& t = omui::theme();
    json::Value d = json::Value::object();
    d.set("v", json::Value::number(1));
    d.set("accent", json::Value::string(util::fmt("#%06X", t.accent >> 8)));
    d.set("panel", json::Value::string(util::fmt("#%06X", t.panel >> 8)));
    if (t.header) d.set("header", json::Value::string(util::fmt("#%06X", t.header >> 8)));
    d.set("text", json::Value::string(util::fmt("#%06X", t.text >> 8)));
    d.set("opacity", json::Value::number(t.opacity));
    d.set("round", json::Value::number(t.round));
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
void put(const Saved& s) {
    omui::Theme t;
    t.custom = true;
    t.name = s.name;
    t.accent = hex(s.data, "accent", t.accent), t.panel = hex(s.data, "panel", t.panel), t.text = hex(s.data, "text", t.text);
    t.header = hex(s.data, "header", 0);
    t.opacity = std::max(40, std::min(100, int(s.data.n("opacity", 91))));
    t.round = std::max(0, std::min(150, int(s.data.n("round", 100))));
    omui::theme() = t;
    omui::applyTheme();
    omui::saveTheme();
    pull();
    util::toast("Theme \"%s\" is on", s.name.c_str());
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
    v.set("data", themeData());
    v.set("created", json::Value::number(double(std::time(nullptr))));
    v.set("saved_by", json::Value::string("game"));
    if (!util::writeFile(d + file, json::write(v))) return util::notify("The theme couldn't be saved (the disk refused it).");
    omui::theme().name = name;
    omui::saveTheme();
    util::toast("Theme \"%s\" saved", name.c_str());
}

void themePage(ui::Menu& m) {
    pull();
    omui::Theme& t = omui::theme();
    m.info("Theme", t.custom ? "Your menu's own look. Save it to share it as a code from the desktop app." : "The standard look. Change "
           "anything below to make your own.", [] { const auto& x = omui::theme(); return x.custom ? (x.name.empty() ? std::string("Your own") : x.name) : std::string("Standard"); });
    m.list("Background", &g_panel, names(kPanels), "The panel's colour.", [] { changed(); }).noSave();
    m.list("Text", &g_text, names(kTexts), "The colour of the words.", [] { changed(); }).noSave();
    m.list("Accent", &g_accent, names(kAccents), "The colour of the selection, switches and sliders.", [] { changed(); }).noSave();
    static int op = 91, rd = 100;
    op = t.opacity, rd = t.round;
    m.integer("See-Through", &op, 40, 100, 5, "%d%%", "How solid the panel is (100%: not see-through).", [] {
        changed();
        omui::theme().opacity = op;
        omui::applyTheme(), omui::saveTheme();
    }).noSave();
    m.integer("Corners", &rd, 0, 150, 10, "%d%%", "How round the panel's corners are (0%: square).", [] {
        changed();
        omui::theme().round = rd;
        omui::applyTheme(), omui::saveTheme();
    }).noSave();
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
void minePage(ui::Menu& m) {
    const auto list = saved();
    if (list.empty()) return void(m.info("No saved themes", "Make one on the Theme page, or import a code with the desktop app."));
    for (const Saved& s : list) {
        m.action(s.name, "Puts this theme on (Right: delete it).", [s] { put(s); ui::refresh(); });
        m.items.back().onRight = [file = s.file, name = s.name] {
            DeleteFileW((dir() + file).c_str());
            util::toast("Theme \"%s\" deleted", name.c_str());
            ui::refresh();
        };
        m.items.back().rightHint = "Delete";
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
    return g_page;
}
}  // namespace themes
