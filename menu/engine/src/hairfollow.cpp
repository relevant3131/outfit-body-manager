// Outfit & Body Manager 2.0.0 - a colour of the Wardrobe's Hair Color list shows on every hairstyle.
//
// Beta 10 (Nate, 28 Dec: "hair stops switching again i noticed on andys pig tails"): a colour was worn and not drawn. Beta 10 took that for
// hair that doesn't take the list's colours and wrote the nearest colour set on it.
// Beta 11 (Nate: "it showed when i did a different style then put this style after i changed the color and when i did remove all it also
// changed then"; his log): that was wrong. Every hairstyle takes them, but the game only chooses the set when it builds the person as a
// whole. The colours the game's people wear had that build after them and were right 12 times out of 12; the shops' colours hadn't on a
// ped of your own, and none of the 6 showed. So the pick itself builds now (wardrobe.cpp, livePut), and this looks after it, whichever way
// hair or a colour went on (a pick, an outfit, Undo): once things are still, a hairstyle or colour that has had no build gets one.
// Only when the hair is the same after that build too is it hair that keeps its own: then the set the game draws that colour in on other
// hair is written on it, if it was seen (kept in hair_follow.ini), and never a guess. A slider colour is never touched.
#include "obm_engine.h"

#include <algorithm>
#include <map>
#include <set>

namespace hairfollow {
namespace {
constexpr double kSteady = 1.0;   // how long hair and colour have to be the same before they're looked at: the game's build is over
constexpr double kSame = 12.0;    // two colours this near each other count as the same one
bool g_read = false;
std::map<uint32_t, uint32_t> g_setOf;  // a colour of the list: the set the game draws it in
std::set<uint32_t> g_keeps;            // hairstyles that keep their own colour, a whole build and all
struct Pair { uint32_t style = 0, colour = 0; };
bool same(const Pair& a, const Pair& b) { return a.style == b.style && a.colour == b.colour; }
Ped g_ped, g_builtPed;
Pair g_on, g_built, g_last;            // worn now; at the last whole build; when last looked at, with the sets it had then
std::vector<uint32_t> g_sets, g_lastSets;
double g_since = 0, g_next = 0;
bool g_done = false, g_tried = false, g_ours = false, g_lastBuilt = false;
unsigned g_ran = 0;                    // the jobs run when hair and colour were last read

std::wstring path() { return util::stateDir() + L"hair_follow.ini"; }
void read() {
    if (g_read) return;
    g_read = true;
    util::Ini f;
    if (!f.load(path())) return;
    // (beta 10's set_ and keeps_ lines were learned from hair that hadn't been built: left out, and gone at the next save)
    for (const auto& kv : f.kv) {
        const uint32_t id = kv.first.find('_') == std::string::npos ? 0 : uint32_t(strtoul(kv.first.c_str() + kv.first.find('_') + 1, nullptr, 16));
        if (id && kv.first.rfind("drawn_", 0) == 0) g_setOf[id] = uint32_t(strtoul(kv.second.c_str(), nullptr, 16));
        if (id && kv.first.rfind("own_", 0) == 0 && kv.second == "1") g_keeps.insert(id);
    }
}
void write() {
    util::Ini f;
    for (const auto& x : g_setOf) f.set(util::fmt("drawn_%08X", x.first), util::fmt("%08X", x.second));
    for (uint32_t x : g_keeps) f.set(util::fmt("own_%08X", x), "1");
    f.saveSoon(path(), "# Outfit & Body Manager: which of the game's hair colour sets a colour is drawn in, and hairstyles that keep their own colour");
}
std::string text(const std::vector<uint32_t>& v) {
    std::string t;
    for (uint32_t x : v) t += util::fmt("%s%08X", t.empty() ? "" : " ", x);
    return t.empty() ? "none" : t;
}
uint32_t setFor(uint32_t colour) { const auto it = g_setOf.find(colour); return it == g_setOf.end() ? 0 : it->second; }
Pair pairOf(const std::vector<metaped::Worn>& on) {
    Pair r;
    for (const metaped::Worn& x : on) {
        if (!x.item) continue;
        if (metaped::name(x.cat) == "hair") r.style = x.item;
        else if (wardrobe::hairColourPiece(x) && wardrobe::headHair(x.item, x.cat)) r.colour = x.item;
    }
    return r;
}
bool sliders() {
    uint32_t hair = 0, facial = 0;
    haircolour::chosen(game::lead(), &hair, &facial);
    return hair != 0;
}
void judge(const Ped& me) {
    const bool again = g_last.style == g_on.style;              // the hairstyle that was looked at last, too
    const bool moved = again && g_sets != g_lastSets, stuck = again && !moved && g_last.colour != g_on.colour;
    const bool built = me == g_builtPed && same(g_on, g_built);
    const uint32_t known = setFor(g_on.colour);
    const bool right = known && g_sets.size() == 1 && g_sets[0] == known;
    const std::string style = wardrobe::displayName(g_on.style), colour = g_on.colour ? wardrobe::displayName(g_on.colour) : "no colour";
    if (g_ours && !built && !g_tried && !moved && !right && g_on.colour && !session::on() && (session::ownPed() || stuck) && !sliders()) {
        g_tried = true, g_done = false;
        util::log("hair colour: %s (%08X) with %s (%08X): drawn in %s, and not built since it went on: built now", style.c_str(), g_on.style, colour.c_str(), g_on.colour, text(g_sets).c_str());
        const std::string name = colour;
        return void(jobs::post("Hair color", [me, name] { if (game::me() == me) wardrobe::builtWhole(me, name); }));
    }
    const bool alike = g_lastBuilt == built;  // (hair that wasn't built the first time and is now can change by that alone)
    g_last = g_on, g_lastSets = g_sets, g_lastBuilt = built;
    if (moved && alike && g_on.colour && g_sets.size() == 1 && known != g_sets[0]) g_setOf[g_on.colour] = g_sets[0], write();  // it changed with the colour, so this is its set
    if (moved && alike && g_keeps.erase(g_on.style)) write();
    if (stuck && built && g_on.colour && !wardrobe::isCatalog(g_on.style) && !right && g_keeps.insert(g_on.style).second) write();
    // (the shops' hairstyles all take the list's colours: two of those that look alike are no sign that one doesn't)
    const bool keeps = g_on.colour && !moved && !right && !wardrobe::isCatalog(g_on.style) && (stuck || g_keeps.count(g_on.style));
    if (!keeps) {
        haircolour::follow(me, 0);
        return util::log("hair colour: %s (%08X) with %s (%08X): the game draws it in %s%s%s", style.c_str(), g_on.style, colour.c_str(), g_on.colour, text(g_sets).c_str(),
                         moved || right ? ", its own for that colour" : "", built ? ", built with it" : "");
    }
    const bool near_ = known && std::all_of(g_sets.begin(), g_sets.end(), [known](uint32_t x) { return haircolour::setsApart(x, known) < kSame; });
    haircolour::follow(me, near_ ? 0 : known);
    util::log("hair colour: %s (%08X) keeps its own colour (%s) with %s (%08X) on%s: %s", style.c_str(), g_on.style, text(g_sets).c_str(), colour.c_str(), g_on.colour, built ? ", built with it" : "",
              near_ ? "near enough" : known ? util::fmt("%08X drawn on it, as the game draws that colour", known).c_str() : "that colour hasn't been seen on other hair: left as it is");
    if (!known && built && wardrobe::putOnLately(g_on.colour, 15.0)) util::notify("%s keeps its own color with that one. Pick another color for this hairstyle.", style.c_str());
}
}  // namespace

uint32_t knownSet(uint32_t colour) { return read(), setFor(colour); }
// Worker: p was just built again as a whole with these on.
void built(const Ped& p, const std::vector<metaped::Worn>& on) {
    if (!(p == game::me())) return;
    g_builtPed = p, g_built = pairOf(on);
}
void tick(double now) {
    if (now < g_next) return;
    g_next = now + 0.5;
    const Ped me = game::me();
    if (!game::exists(me) || !session::allowed()) return;
    if (jobs::busy() || wearlook::applying() || CAM::IS_SCREEN_FADED_OUT()) { g_since = now; return; }  // (what's drawn on it stays meanwhile)
    std::vector<metaped::Worn> on;
    if (!metaped::worn(me, &on, nullptr) || on.empty()) return;
    read();
    const Pair is = pairOf(on);
    const bool ours = jobs::ran() != g_ran;  // changed while a job of ours ran, and not by another mod or the game
    g_ran = jobs::ran();
    if (!(me == g_ped)) g_ped = me, g_on = is, g_last = Pair{}, g_lastSets.clear(), g_sets.clear(), g_done = g_ours = false, g_tried = false, g_since = now, haircolour::follow(me, 0);
    if (!same(is, g_on)) {
        g_on = is, g_since = now, g_done = g_tried = false, g_ours = ours;
        // hair that's known: at once, not a second later
        haircolour::follow(me, is.style && is.colour && g_keeps.count(is.style) && !wardrobe::isCatalog(is.style) ? setFor(is.colour) : 0);
        return;
    }
    std::vector<uint32_t> sets;
    if (!is.style || !haircolour::gameSets(me, &sets)) return;
    if (sets != g_sets) { g_sets = sets, g_since = now, g_done = false; return; }
    if (g_done || now - g_since < kSteady) return;
    g_done = true;
    judge(me);
}
#ifdef OBM_TEST
void testReset(bool files) { g_on = g_built = g_last = Pair{}, g_sets.clear(), g_lastSets.clear(), g_done = g_tried = g_ours = g_lastBuilt = false, g_ped = g_builtPed = Ped{}, g_next = g_since = 0; g_setOf.clear(), g_keeps.clear(), g_read = files; }
bool testKeeps(uint32_t style) { return g_keeps.count(style) > 0; }
uint32_t testSetOf(uint32_t colour) { return setFor(colour); }
#endif
}  // namespace hairfollow
