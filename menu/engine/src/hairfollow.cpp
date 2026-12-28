// Outfit & Body Manager 2.0.0 beta 10 - a colour of the Wardrobe's Hair Color list shows on every hairstyle.
//
// Nate, 28 Dec: "hair stops switching again i noticed on andys pig tails hair style. this may not be the only hair tho so see if we can
// fix that for all hair i think it could be like ones that story characters use". His log: every hairstyle picked went on, and so did
// each colour picked over those pigtails (Ash Blonde, Bright Pink three times, Bleach Blonde, Pink, Green) as a piece that's worn. But
// the game draws the list's colours only on hair made to take them, the shops' hairstyles; hair of the game's own people keeps the
// colour set it came with, and the menu said the colour was on.
//
// So a second after the hair or its colour changed, on Jason, Lucia or a ped of your own alike, the colour sets the game gave the hair
// (haircolour::gameSets) are looked at. A hairstyle that has the very same ones with another colour on doesn't take the list's colours:
// the set that goes with the colour picked is written on it, as the hair colour sliders have done since 1.3.2, and stays while that hair
// and colour are worn. Hair that takes its colour by itself is never touched, nor is a slider colour.
// Which set goes with a colour: the one the game drew when that colour went on hair that does take it, once that was seen (kept in
// hair_follow.ini); until then the one nearest to what the shops show for it.
#include "obm_engine.h"

#include <algorithm>
#include <map>
#include <set>

namespace hairfollow {
namespace {
struct Shown { uint32_t item, rgb; };
const Shown kShown[] = {
#include "hair_swatches.inc"
};
constexpr double kSteady = 1.0;   // how long hair and colour have to be the same before they're looked at: the game's build is over
constexpr double kSame = 12.0;    // two colours this near each other count as the same one
bool g_read = false;
std::map<uint32_t, uint32_t> g_setOf;  // a colour of the list: the set the game draws it in
std::set<uint32_t> g_keeps;            // hairstyles that keep their own colour
Ped g_ped;
uint32_t g_style = 0, g_colour = 0;
std::vector<uint32_t> g_sets;
double g_since = 0, g_next = 0;
bool g_done = false;
std::map<uint32_t, std::map<uint32_t, std::vector<uint32_t>>> g_seen;  // on this ped: hairstyle, colour worn, the sets it had

std::wstring path() { return util::stateDir() + L"hair_follow.ini"; }
void read() {
    if (g_read) return;
    g_read = true;
    util::Ini f;
    if (!f.load(path())) return;
    for (const auto& kv : f.kv) {
        const uint32_t id = kv.first.size() > 4 ? uint32_t(strtoul(kv.first.c_str() + kv.first.find('_') + 1, nullptr, 16)) : 0;
        if (id && kv.first.rfind("set_", 0) == 0) g_setOf[id] = uint32_t(strtoul(kv.second.c_str(), nullptr, 16));
        if (id && kv.first.rfind("keeps_", 0) == 0 && kv.second == "1") g_keeps.insert(id);
    }
}
void write() {
    util::Ini f;
    for (const auto& x : g_setOf) f.set(util::fmt("set_%08X", x.first), util::fmt("%08X", x.second));
    for (uint32_t x : g_keeps) f.set(util::fmt("keeps_%08X", x), "1");
    f.saveSoon(path(), "# Outfit & Body Manager: which of the game's hair colour sets a colour is drawn in, and hairstyles that keep their own colour");
}
std::string text(const std::vector<uint32_t>& v) {
    std::string t;
    for (uint32_t x : v) t += util::fmt("%s%08X", t.empty() ? "" : " ", x);
    return t.empty() ? "none" : t;
}
// The set for a colour of the list (0: nothing says).
uint32_t setFor(uint32_t colour, bool* learned) {
    const auto it = g_setOf.find(colour);
    if ((*learned = it != g_setOf.end())) return it->second;
    for (const Shown& s : kShown) if (s.item == colour) return haircolour::nearestSet(s.rgb);
    return 0;
}
void judge(const Ped& me) {
    auto& seen = g_seen[g_style];
    const auto other = std::find_if(seen.rbegin(), seen.rend(), [](const auto& x) { return x.first != g_colour; });
    const bool any = other != seen.rend();
    const bool changed = std::any_of(seen.begin(), seen.end(), [](const auto& x) { return x.first != g_colour && x.second != g_sets; });
    seen[g_colour] = g_sets;
    bool learned = false;
    if (changed && g_colour && g_sets.size() == 1 && g_setOf[g_colour] != g_sets[0]) g_setOf[g_colour] = g_sets[0], write();  // it takes its colour, so this is the one
    if (changed && g_keeps.erase(g_style)) write();
    const std::string style = wardrobe::displayName(g_style), colour = g_colour ? wardrobe::displayName(g_colour) : "no colour";
    // the shops' hairstyles all take the list's colours: two of those that look alike are no sign that one doesn't
    if (!g_colour || changed || wardrobe::isCatalog(g_style) || (!any && !g_keeps.count(g_style))) {
        haircolour::follow(me, 0);
        return util::log("hair colour: %s (%08X) with %s (%08X): the game draws it in %s%s", style.c_str(), g_style, colour.c_str(), g_colour, text(g_sets).c_str(),
                         changed && g_colour ? ", its own for that colour" : "");
    }
    const uint32_t want = setFor(g_colour, &learned);
    const bool same = want && std::all_of(g_sets.begin(), g_sets.end(), [want](uint32_t x) { return haircolour::setsApart(x, want) < kSame; });
    haircolour::follow(me, same ? 0 : want);
    if (!same && g_keeps.insert(g_style).second) write();
    util::log("hair colour: %s (%08X) keeps its own colour (%s) with %s (%08X) on: %s", style.c_str(), g_style, text(g_sets).c_str(), colour.c_str(), g_colour,
              same ? "near enough" : want ? util::fmt("%08X drawn on it, %s", want, learned ? "as the game draws that colour" : "the nearest to what the shops show").c_str() : "no set is known for that colour");
    if (!want && wardrobe::putOnLately(g_colour, 15.0)) util::notify("%s keeps its own color with that one. Pick another color for this hairstyle.", style.c_str());
}
}  // namespace

void tick(double now) {
    if (now < g_next) return;
    g_next = now + 0.5;
    const Ped me = game::me();
    if (!game::exists(me) || !session::allowed()) return;
    if (jobs::busy() || wearlook::applying() || CAM::IS_SCREEN_FADED_OUT()) { g_since = now; return; }  // (what's drawn on it stays meanwhile)
    std::vector<metaped::Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return;
    read();
    uint32_t style = 0, colour = 0;
    for (const metaped::Worn& x : on) {
        if (!x.item) continue;
        if (metaped::name(x.cat) == "hair") style = x.item;
        else if (wardrobe::hairColourPiece(x) && wardrobe::headHair(x.item, x.cat)) colour = x.item;
    }
    if (!(me == g_ped)) g_seen.clear(), g_ped = me, g_style = g_colour = 0, g_done = false, g_since = now;
    if (style != g_style || colour != g_colour) {
        g_style = style, g_colour = colour, g_since = now, g_done = false;
        // hair that's known: at once, not a second later
        bool learned = false;
        haircolour::follow(me, style && colour && g_keeps.count(style) && !wardrobe::isCatalog(style) ? setFor(colour, &learned) : 0);
        return;
    }
    std::vector<uint32_t> sets;
    if (!style || !haircolour::gameSets(me, &sets)) return;
    if (sets != g_sets) { g_sets = sets, g_since = now, g_done = false; return; }
    if (g_done || now - g_since < kSteady) return;
    g_done = true;
    judge(me);
}
#ifdef OBM_TEST
void testReset(bool files) { g_seen.clear(), g_style = g_colour = 0, g_sets.clear(), g_done = false, g_ped = Ped{}, g_next = g_since = 0; g_setOf.clear(), g_keeps.clear(), g_read = files; }
#endif
}  // namespace hairfollow
