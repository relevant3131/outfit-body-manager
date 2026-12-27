// Outfit & Body Manager 2.0.0 beta 4 - the emote wheel's favorites (Nate: "an emote wheel, sort of like Fortnite ... you can go to
// anyone you want and you can click to favorite and it'll add to that wheel").
//
// Kept in a file of their own, OutfitBodyManager\emote_wheel.txt, one a line: the animation's number, its group and its name. Nothing
// else is in it, and saved outfits and characters know nothing about it. A line that can't be read is left out of the wheel, and
// stays in the file (a later version may know what to do with it).
#include "emotes.h"

#include "director.h"
#include "obm_engine.h"
#include "omui.h"

#include <algorithm>
#include <cstdlib>

namespace emotes {
namespace {
std::vector<Fav> g_favs;
std::vector<std::string> g_other;  // lines this version can't read, as they were
bool g_read = false;
int g_page = -1;

std::wstring file() { return util::dataDir() + L"emote_wheel.txt"; }
void read() {
    if (g_read) return;
    g_read = true;
    g_favs.clear(), g_other.clear();
    for (std::string l : util::readLines(file())) {
        while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
        if (l.empty() || l[0] == '#') continue;
        const size_t a = l.find('|'), b = a == std::string::npos ? a : l.find('|', a + 1);
        const uint32_t hash = a == 8 ? uint32_t(std::strtoul(l.substr(0, a).c_str(), nullptr, 16)) : 0;
        if (!hash || b == std::string::npos || b + 1 >= l.size()) { g_other.push_back(l); continue; }
        Fav f{hash, std::atoi(l.substr(a + 1, b - a - 1).c_str()), l.substr(b + 1)};
        director::animation(hash, &f.group, &f.name);  // its name and group now, when this version's lists have it
        if (std::none_of(g_favs.begin(), g_favs.end(), [&f](const Fav& x) { return x.hash == f.hash; })) g_favs.push_back(f);
    }
}
void write() {
    std::string t = "# The animations on your emote wheel, in order (Director > Animation)\n";
    for (const Fav& f : g_favs) t += util::fmt("%08X|%d|%s\n", f.hash, f.group, f.name.c_str());
    for (const std::string& l : g_other) t += l + "\n";
    util::writeFileSoon(file(), t);
}
void rows(ui::Menu& m) {
    read();
    if (g_favs.empty()) {
        m.info("Nothing on it yet", "Go back, open a group of animations and press Right on one you like. It gets a star, and it's on your wheel.");
        return;
    }
    const std::string how = omui::wheelKeysText();
    int i = 0;
    const std::vector<Fav> favs = g_favs;
    for (const Fav& f : favs) {
        if (i % omui::kWheelSlots == 0) m.section(int(favs.size()) > omui::kWheelSlots ? util::fmt("Wheel %d", i / omui::kWheelSlots + 1) : std::string("On your wheel"));
        ++i;
        m.action(f.name, "Plays on you. Press Right to take it off the wheel." + (how.empty() ? std::string() : " The wheel opens with " + how + "."), [h = f.hash] { director::playOnMe(h); });
        starRow(m, f.hash, f.group, f.name);
    }
}
}  // namespace

const std::vector<Fav>& all() { return read(), g_favs; }
bool has(uint32_t hash) {
    read();
    return std::any_of(g_favs.begin(), g_favs.end(), [hash](const Fav& f) { return f.hash == hash; });
}
bool toggle(uint32_t hash, int group, std::string name) {  // (a copy: the name may be the one on the list)
    read();
    const auto it = std::find_if(g_favs.begin(), g_favs.end(), [hash](const Fav& f) { return f.hash == hash; });
    const bool on = it == g_favs.end();
    if (on) g_favs.push_back(Fav{hash, group, name});
    else g_favs.erase(it);
    write();
    const std::string how = omui::wheelKeysText();
    if (!on) util::toast("%s is off your emote wheel", shortName(name).c_str());
    else if (g_favs.size() == 1 && !how.empty()) util::toast("%s is on your emote wheel. Open it with %s, with this menu closed.", shortName(name).c_str(), how.c_str());
    else util::toast("%s is on your emote wheel", shortName(name).c_str());
    return on;
}
int page() {
    if (g_page >= 0) return g_page;
    g_page = ui::create("Emote Wheel", "director_wheel");
    ui::get(g_page).remember = false;
    ui::get(g_page).rebuild = [](ui::Menu& m) { rows(m); };
    return g_page;
}
void starRow(ui::Menu& m, uint32_t hash, int group, const std::string& name) {
    if (m.items.empty()) return;
    ui::Item& it = m.items.back();
    it.icon = "";
    it.star = [hash] { return has(hash); };
    it.value = [hash] { return std::string(!omui::newMenu() && has(hash) ? "On the wheel" : ""); };  // the old menu has no stars
    it.onRight = [hash, group, name] { toggle(hash, group, name), ui::refresh(); };
    it.rightHint = has(hash) ? "Off the Wheel" : "Add to Wheel";
}
std::string shortName(const std::string& name) {
    std::string s = name;
    auto drop = [&s](const char* what) { const size_t at = s.find(what); if (at != std::string::npos) s.erase(at, std::string(what).size()); };
    drop(" (Female, Male)"), drop(" (Female)"), drop(" (Male)"), drop("scenario "), drop("#");
    if (s.rfind("Stand Dance ", 0) == 0) s.erase(0, 6);
    return s.empty() ? name : s;
}
char madeFor(const std::string& name) {
    return name.find("(Female)") != std::string::npos ? 'f' : name.find("(Male)") != std::string::npos ? 'm' : 0;
}
#ifdef OBM_TEST
void testReload() { g_read = false; }
#endif
}  // namespace emotes
