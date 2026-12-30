// Engine - Any Hair Colour (1.3.2): every hair colour the game has, on any hairstyle, the characters' own story hair
// included, and the nearest one to a colour mixed with Red, Green and Blue sliders. Wardrobe > Hair & Body.
//
// How the game colours hair (game build 1.0.2.1), from the research published with the Modmee Character Editor (GPL-3.0;
// this file is written here from those facts, none of its code is used): each strand-hair object of a person names its
// colour set at +0x1F0. The game writes that name once, when it builds the person's appearance, and its draw set-up
// reads it every frame, looks the set up in its table of colour sets and draws the hair with the set's colours. So
// writing another set's name there recolours the hair from the next frame, whatever the hairstyle; nothing of the
// game's code is changed. The game writes its own name back whenever it builds the appearance again (a change of
// clothes, a load), so the name is written again a quarter of a second later; switching it off puts the game's back.
//   The set table: base + 0x07BDFEF0 holds the buckets' address, +8 their count; a node is 0x28 bytes: +0 its key, +4
//   the set (its name, the names of its four colour ramps, +0x14 its average colour), +0x20 the next node.
//   A person's hair: entity +0x28 the draw handler, +0x150 its appearance; appearance +0x1C the number of pieces, +0x20
//   the pieces (0x110 each, +0x1C the place a piece fills), +0x384 a bit per piece in use, +0xE0 a list per piece
//   (16 bytes: the address of its hair handles, u16 count at +8). A handle's object: the pool at base + 0x07C17778
//   (a u32 per place, generation in bits 16 to 23, must match the handle's) and base + 0x07C177A8 (the objects).
// Safety: the build stamp, the image size and the bytes of the game's own routines that use these places are checked
// first; every read is under SEH and checked for range; a fault switches this off for the session. Only a 4-byte name is
// ever written, and only into hair objects found the game's way.
#include "obm_engine.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <unordered_map>

namespace haircolour {
namespace {
constexpr uint32_t kSetsRva = 0x07BDFEF0, kPoolGenRva = 0x07C17778, kPoolPtrRva = 0x07C177A8;
struct Sig { uint32_t rva; uint8_t n; uint8_t b[17]; };
const Sig kSigs[] = {
    {0x00874610, 16, {0x85, 0xc9, 0x74, 0x35, 0x44, 0x8b, 0x05, 0xdd, 0xb8, 0x36, 0x07, 0x45, 0x85, 0xc0, 0x74, 0x29}},  // the set look-up
    {0x02BD4FE3, 12, {0x41, 0x8b, 0x8e, 0xf0, 0x01, 0x00, 0x00, 0xe8, 0x71, 0x01, 0x00, 0x00}},  // the draw reads hair +0x1F0
    {0x0053DCFB, 17, {0x8b, 0x03, 0x89, 0x86, 0xf0, 0x01, 0x00, 0x00, 0x8b, 0x43, 0x04, 0x89, 0x86, 0xf4, 0x01, 0x00, 0x00}},  // its writer
    {0x04E4F7C0, 16, {0x83, 0xf9, 0xff, 0x74, 0x23, 0x48, 0x8b, 0x15, 0xac, 0x7f, 0xdc, 0x02, 0x0f, 0xb7, 0xc1, 0x8b}},  // handle -> object
    {0x05177610, 8, {0x48, 0x8b, 0x81, 0x50, 0x01, 0x00, 0x00, 0xc3}},  // handler +0x150: the appearance
    {0x035E1EE5, 16, {0x48, 0x89, 0xd9, 0x48, 0xc1, 0xe9, 0x05, 0x8b, 0x8c, 0x8f, 0x84, 0x03, 0x00, 0x00, 0x0f, 0xa3}},  // pieces in use
};
// The places a piece of hair fills: 0 the head's hair (and its colour), 1 beard, brows, chest hair (and their colour).
int targetOf(uint32_t place) {
    switch (place) {
    case 0x864B03AEu: case 0x5438003Cu: case 0x83BC550Au: return 0;
    case 0x44D2709Fu: case 0x129C4311u: case 0x1A19EE85u: case 0x5A0F0F72u: case 0xF693CF81u: case 0x670E0AE9u:
    case 0x435C1AA9u: case 0x9B1A6338u: case 0x01FE84EEu: case 0xBD42380Eu: return 1;
    // 1.3.2 (Nate: facial hair colour "doesnt work"): the eyebrows' and the chest hair's places were missing (Modmee's
    // research lists them with the beard's). Nothing else: fur on clothes and eyelashes keep the game's colours.
    case 0xC9469A2Bu: case 0x775184B7u: return 1;
    default: return -1;
    }
}

struct Colour { uint32_t name; uint8_t r, g, b; };
uint64_t g_base = 0;
int g_state = 0;  // 0 not checked, 1 ready, -1 off
std::vector<Colour> g_sets;   // every set, in colour order
int g_pick[2][2] = {{-1, -1}, {-1, -1}};  // [lead: 0 Lucia, 1 Jason][target]: index into g_sets, -1 the game's own
float g_rgb[2][2][3] = {};
std::unordered_map<uint32_t, uint32_t> g_orig;  // a hair handle: the set the game gave it
uint32_t g_wrote = 0;  // the set written on the head's hair last
bool g_loaded = false;
double g_next = 0;
// 1.3.2 (Nate: it "applys more then it should"): Left/Right and the sliders only choose; the colour goes on when you
// select the row, or once you've stayed on it for a second and a half. g_want: the choice waiting (-2 none).
int g_want[2][2] = {{-2, -2}, {-2, -2}};
double g_wantAt = 0;

#if defined(_WIN32) && defined(_MSC_VER)
bool readable(uint64_t p, size_t n) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof(mi)) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) || !(mi.Protect & 0xEE))
            return false;
    return true;
}
bool check() {
    if (g_state) return g_state > 0;
    g_state = -1;
    g_base = reinterpret_cast<uint64_t>(getGameBase());
    uint32_t pe = 0, stamp = 0, size = 0;
    if (!g_base || !readable(g_base + 0x3C, 4)) return false;
    memcpy(&pe, reinterpret_cast<const void*>(g_base + 0x3C), 4);
    if (pe < 0x40 || pe > 0x1000 || !readable(g_base + pe, 0x60)) return false;
    memcpy(&stamp, reinterpret_cast<const void*>(g_base + pe + 8), 4);
    memcpy(&size, reinterpret_cast<const void*>(g_base + pe + 0x18 + 0x38), 4);
    if (!gameimage::known(stamp, size)) return util::log("hair colour: off: not game build 1.0.2.1"), false;
    for (const Sig& s : kSigs)
        if (!gameimage::same(s.rva, s.b, s.n)) {
            util::log("hair colour: off: the game's code at %08X isn't the expected one (another mod may have changed it)", s.rva);
            return false;
        }
    g_state = 1;
    return true;
}
// The set table, walked (no C++ objects with destructors in here: SEH). How many written into out (up to max).
int guardedSets(uint64_t table, Colour* out, int max) {
    int n = 0;
    __try {
        const uint64_t buckets = *reinterpret_cast<const uint64_t*>(table);
        const uint32_t count = *reinterpret_cast<const uint32_t*>(table + 8);
        if (buckets < 0x10000 || count == 0 || count > 65536) return 0;
        for (uint32_t b = 0; b < count && n < max; ++b) {
            uint64_t node = *reinterpret_cast<const uint64_t*>(buckets + uint64_t(b) * 8);
            for (int guard = 0; node >= 0x10000 && guard < 4096 && n < max; ++guard) {
                const uint8_t* rec = reinterpret_cast<const uint8_t*>(node + 4);
                uint32_t name = 0;
                memcpy(&name, rec, 4);
                if (name) out[n++] = Colour{name, rec[0x14], rec[0x15], rec[0x16]};
                node = *reinterpret_cast<const uint64_t*>(node + 0x20);
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}
struct Hair { uint32_t handle; uint64_t obj; int target; };
// A person's strand hair, the game's way. -1 a fault, else how many written.
int guardedHair(uint64_t ped, Hair* out, int max) {
    int n = 0;
    __try {
        const uint64_t handler = *reinterpret_cast<const uint64_t*>(ped + 0x28);
        if (handler < 0x10000) return 0;
        const uint64_t app = *reinterpret_cast<const uint64_t*>(handler + 0x150);
        if (app < 0x10000) return 0;
        const uint32_t pieces = *reinterpret_cast<const uint32_t*>(app + 0x1C);
        const uint64_t arr = *reinterpret_cast<const uint64_t*>(app + 0x20);
        const uint64_t lists = *reinterpret_cast<const uint64_t*>(app + 0xE0);
        if (pieces == 0 || pieces > 224 || arr < 0x10000 || lists < 0x10000) return 0;
        const uint32_t* bits = reinterpret_cast<const uint32_t*>(app + 0x384);
        const uint64_t gen = *reinterpret_cast<const uint64_t*>(g_base + kPoolGenRva);
        const uint64_t ptrs = *reinterpret_cast<const uint64_t*>(g_base + kPoolPtrRva);
        if (gen < 0x10000 || ptrs < 0x10000) return 0;
        for (uint32_t i = 0; i < pieces && n < max; ++i) {
            if (!((bits[i >> 5] >> (i & 31)) & 1)) continue;
            const int t = targetOf(*reinterpret_cast<const uint32_t*>(arr + uint64_t(i) * 0x110 + 0x1C));
            if (t < 0) continue;
            const uint64_t hp = *reinterpret_cast<const uint64_t*>(lists + uint64_t(i) * 16);
            const uint16_t cnt = *reinterpret_cast<const uint16_t*>(lists + uint64_t(i) * 16 + 8);
            if (hp < 0x10000 || cnt == 0 || cnt > 64) continue;
            for (uint16_t k = 0; k < cnt && n < max; ++k) {
                const uint32_t h = reinterpret_cast<const uint32_t*>(hp)[k];
                if (h == 0xFFFFFFFFu) continue;
                const uint32_t idx = h & 0xFFFF;
                const uint32_t g = *reinterpret_cast<const uint32_t*>(gen + uint64_t(idx) * 4);
                if ((g ^ h) & 0xFF0000) continue;
                const uint64_t obj = *reinterpret_cast<const uint64_t*>(ptrs + uint64_t(idx) * 8);
                if (obj < 0x10000 || (obj & 7)) continue;
                out[n++] = Hair{h, obj, t};
            }
        }
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return -1;
    }
    return n;
}
bool guardedName(uint64_t obj, uint32_t* name, uint32_t write) {  // reads the set's name, writes `write` when not 0
    __try {
        *name = *reinterpret_cast<volatile const uint32_t*>(obj + 0x1F0);
        if (write) *reinterpret_cast<volatile uint32_t*>(obj + 0x1F0) = write;
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
#else
bool check() { return false; }
#endif

void fault(const char* what) {
    g_state = -1;
    util::log("hair colour: %s faulted: off for this session", what);
}
// Every set the game has, in colour order: dark to light, then by hue.
void loadSets() {
#if defined(_WIN32) && defined(_MSC_VER)
    if (!g_sets.empty() || !check()) return;
    std::vector<Colour> v(4096);
    const int n = guardedSets(g_base + kSetsRva, v.data(), int(v.size()));
    if (n < 0) return fault("reading the colour sets");
    v.resize(size_t(n));
    auto light = [](const Colour& c) { return 0.299 * c.r + 0.587 * c.g + 0.114 * c.b; };
    auto sat = [](const Colour& c) { return std::max({c.r, c.g, c.b}) - std::min({c.r, c.g, c.b}); };
    std::stable_sort(v.begin(), v.end(), [&](const Colour& a, const Colour& b) {
        const bool ga = sat(a) < 60, gb = sat(b) < 60 || (b.r >= b.g && b.g >= b.b);  // natural tones first
        (void)ga;
        return light(a) < light(b) || (light(a) == light(b) && a.name < b.name);
    });
    // natural hair colours (red over green over blue) first, the bright ones after
    std::stable_partition(v.begin(), v.end(), [](const Colour& c) { return c.r >= c.g && c.g + 8 >= c.b; });
    g_sets = v;
    util::log("hair colour: %zu colour sets in the game", g_sets.size());
#endif
}
std::wstring iniPath() { return util::stateDir() + L"haircolour.ini"; }
void load() {
    if (g_loaded) return;
    g_loaded = true;
    loadSets();
    util::Ini ini;
    ini.load(iniPath());
    for (int w = 0; w < 2; ++w)
        for (int t = 0; t < 2; ++t) {
            const uint32_t name = uint32_t(strtoul(ini.get(util::fmt("%s_%s", w ? "jason" : "lucia", t ? "facial" : "hair")).c_str(), nullptr, 16));
            for (size_t i = 0; name && i < g_sets.size(); ++i)
                if (g_sets[i].name == name) g_pick[w][t] = int(i);
        }
}
void save() {
    util::Ini ini;
    ini.load(iniPath());
    for (int w = 0; w < 2; ++w)
        for (int t = 0; t < 2; ++t) {
            const int i = g_pick[w][t];
            ini.set(util::fmt("%s_%s", w ? "jason" : "lucia", t ? "facial" : "hair"), i >= 0 && i < int(g_sets.size()) ? util::fmt("%08X", g_sets[size_t(i)].name) : "");
        }
    ini.saveSoon(iniPath(), "# Outfit & Body Manager: Any Hair Colour (the game's colour set on Jason's and Lucia's hair)");
}
// 1.3.2 (Nate: "blue doesnt work at all"): the match weighed blue at a ninth of red and green, so the Blue slider barely
// moved it. Now the nearest colour as the eye sees it (CIE Lab), where blue counts as much as the others.
void toLab(double r, double g, double b, double lab[3]) {
    auto lin = [](double c) { c /= 255.0; return c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4); };
    r = lin(r), g = lin(g), b = lin(b);
    double x = (0.4124 * r + 0.3576 * g + 0.1805 * b) / 0.95047, y = 0.2126 * r + 0.7152 * g + 0.0722 * b,
           z = (0.0193 * r + 0.1192 * g + 0.9505 * b) / 1.08883;
    auto f = [](double t) { return t > 0.008856 ? std::cbrt(t) : 7.787 * t + 16.0 / 116.0; };
    x = f(x), y = f(y), z = f(z);
    lab[0] = 116 * y - 16, lab[1] = 500 * (x - y), lab[2] = 200 * (y - z);
}
int nearest(const float rgb[3]) {
    int best = -1;
    double bd = 1e18, want[3];
    toLab(rgb[0], rgb[1], rgb[2], want);
    for (size_t i = 0; i < g_sets.size(); ++i) {
        double c[3];
        toLab(g_sets[i].r, g_sets[i].g, g_sets[i].b, c);
        const double d = (c[0] - want[0]) * (c[0] - want[0]) + (c[1] - want[1]) * (c[1] - want[1]) + (c[2] - want[2]) * (c[2] - want[2]);
        if (d < bd) bd = d, best = int(i);
    }
    return best;
}
// The choice waiting goes on (from select, or after the pause).
void commit() {
    for (int w = 0; w < 2; ++w)
        for (int t = 0; t < 2; ++t)
            if (g_want[w][t] != -2) {
                g_pick[w][t] = g_want[w][t], g_want[w][t] = -2;
                if (g_pick[w][t] >= 0) util::log("hair colour: %s's %s: colour set %08X", w ? "Jason" : "Lucia", t ? "facial hair" : "hair", g_sets[size_t(g_pick[w][t])].name);
            }
    g_next = 0;
    save();
}
}  // namespace
void seenAs(int lead, uint32_t set, const char* why);  // below
namespace {
void choose(int w, int t, int i, bool now) {
    g_want[w][t] = i;
    g_wantAt = util::now();
    if (t == 0) seenAs(-1, 0, "");
    if (now) commit();
}
// 1.3.9 (Nate: "the hair color sliders still suck"; his log on 1.3.8: Red 45 to 190 all gave EA420001, 195 to 255 all
// F345C68C, Green 90 to 255 all CB3BD4AF): the game draws hair only in its own colour sets, so the nearest set to a mixed
// colour stayed the same over most of a slider. A slider now steps from the colour on to the next set with more (or
// less) of that colour and the closest of the other two, and shows that set's own red, green and blue. Every step
// changes the colour until there's no set further that way.
float g_last[2][2][3] = {};
bool g_lastSet[2][2] = {};
int stepTo(int w, int t, int c) {
    const float* now = g_rgb[w][t];
    float before[3] = {g_last[w][t][0], g_last[w][t][1], g_last[w][t][2]};
    const int dir = now[c] > before[c] ? 1 : now[c] < before[c] ? -1 : 0;
    int cur = g_want[w][t] != -2 ? g_want[w][t] : g_pick[w][t];
    if (cur < 0 || cur >= int(g_sets.size())) cur = nearest(before);
    if (cur < 0) return -1;
    const Colour& from = g_sets[size_t(cur)];
    const int fc[3] = {from.r, from.g, from.b};
    int best = -1;
    double bd = 1e18;
    if (dir)
        for (size_t i = 0; i < g_sets.size(); ++i) {
            const Colour& x = g_sets[i];
            const int xc[3] = {x.r, x.g, x.b};
            const int d = xc[c] - fc[c];
            if (d * dir <= 0) continue;
            double other = 0;
            for (int k = 0; k < 3; ++k)
                if (k != c) other += double(xc[k] - fc[k]) * (xc[k] - fc[k]);
            const double score = double(d) * d + 4.0 * other;
            if (score < bd) bd = score, best = int(i);
        }
    const int to = best >= 0 ? best : cur;
    const Colour& x = g_sets[size_t(to)];
    g_rgb[w][t][0] = x.r, g_rgb[w][t][1] = x.g, g_rgb[w][t][2] = x.b;
    std::memcpy(g_last[w][t], g_rgb[w][t], sizeof g_last[w][t]);
    g_lastSet[w][t] = true;
    static const char* const kName[3] = {"red", "green", "blue"};
    util::log("hair colour: %s slider %s: colour set %08X -> %08X (#%02X%02X%02X)%s", kName[c], dir > 0 ? "up" : dir < 0 ? "down" : "still",
              from.name, x.name, x.r, x.g, x.b, best < 0 && dir ? ": no set further that way" : "");
    return to;
}
}  // namespace

bool supported() { return check(); }

// 1.3.8 (Nate: "revert it to when it was fixed ... which was 1.3.2"): this file is 1.3.2's again, the colour written on the
// hair and nothing built after a pick (the 1.3.4 build after each pick put the list's colour back over the sliders). The
// three calls below stay for the rest of the menu: gameOwn (1.3.3), placeKind (1.3.6) and pickerChose (1.3.8: a colour
// from the Wardrobe's list lets go of the sliders' colour, so the last choice is the one written).
bool gameOwn(int lead) {
    if (lead != 0 && lead != 1) return false;
    load();
    bool any = false;
    for (int t = 0; t < 2; ++t) {
        const int cur = g_want[lead][t] != -2 ? g_want[lead][t] : g_pick[lead][t];
        if (cur >= 0) any = true, choose(lead, t, -1, true);
    }
    if (any) util::log("hair colour: %s's Any Hair Colour back to the game's own (an outfit + body with its own hair went on)", lead ? "Jason" : "Lucia");
    return any;
}
void seenAs(int lead, uint32_t set, const char* why);
bool pickerChose(int lead, int t) {
    if ((lead != 0 && lead != 1) || (t != 0 && t != 1)) return false;
    if (t == 0) seenAs(-1, 0, "");  // 1.3.9: a colour picked now is the one
    load();
    const int cur = g_want[lead][t] != -2 ? g_want[lead][t] : g_pick[lead][t];
    if (cur < 0) return false;
    choose(lead, t, -1, true);
    util::log("hair colour: %s's %s slider colour let go: the Wardrobe list's colour is the one now", lead ? "Jason" : "Lucia", t ? "facial hair" : "hair");
    return true;
}
int placeKind(uint32_t place) { return targetOf(place); }
#ifdef OBM_TEST
uint32_t simDrawn = 0;  // the menu test: the colour set the game draws on the head's hair
std::function<bool(std::vector<uint32_t>*)> simGameSets;  // and the ones it gave the hair itself
#endif
// 2.0.0 beta 10 (hairfollow.cpp): a colour set drawn on the hair of the one you play, whoever that is, while no slider colour is on it.
namespace {
Ped g_followPed;
uint32_t g_follow = 0;
}  // namespace
void follow(const Ped& p, uint32_t set) {
    if (set != g_follow || !(p == g_followPed)) g_next = 0;
    g_followPed = p, g_follow = set;
}
uint32_t following(const Ped& p) { return p == g_followPed ? g_follow : 0; }
// The colour sets the game itself gave the head's hair of p (never one written here), each once. false: they can't be read now.
bool gameSets(const Ped& p, std::vector<uint32_t>* out) {
    out->clear();
#ifdef OBM_TEST
    (void)p;
    return simGameSets && simGameSets(out);
#elif defined(_WIN32) && defined(_MSC_VER)
    if (g_state < 0) return false;
    load();
    if (g_sets.empty() || !check()) return false;
    const uint64_t ped = metaped::pedObject(p);
    if (!ped) return false;
    Hair hair[128];
    const int n = guardedHair(ped, hair, 128);
    if (n < 0) return fault("reading the hair"), false;
    for (int i = 0; i < n; ++i) {
        if (hair[i].target != 0) continue;
        uint32_t cur = 0;
        if (!guardedName(hair[i].obj, &cur, 0)) return fault("reading a hair's colour"), false;
        const auto it = g_orig.find(hair[i].handle);
        if (it != g_orig.end() && cur == g_wrote) cur = it->second;
        if (cur && std::find(out->begin(), out->end(), cur) == out->end()) out->push_back(cur);
    }
    std::sort(out->begin(), out->end());
    return !out->empty();
#else
    (void)p;
    return false;
#endif
}
#ifdef OBM_TEST
std::function<bool(const Ped&, std::vector<uint32_t>*, uint32_t)> simFriendSets;
#endif
bool friendSets(const Ped& p, std::vector<uint32_t>* out, uint32_t write) {
    out->clear();
#ifdef OBM_TEST
    return simFriendSets && simFriendSets(p, out, write);
#elif defined(_WIN32) && defined(_MSC_VER)
    static bool off = false;
    if (off || g_state < 0 || p == game::me()) return false;
    load();
    if (g_sets.empty() || !check()) return false;
    if (write && std::none_of(g_sets.begin(), g_sets.end(), [write](const Colour& c) { return c.name == write; })) write = 0;  // not a set of this game
    const uint64_t ped = metaped::pedObject(p);
    if (!ped) return false;
    Hair hair[128];
    const int n = guardedHair(ped, hair, 128);
    bool bad = n < 0;
    for (int i = 0; i < n && !bad; ++i) {
        if (hair[i].target != 0) continue;
        uint32_t cur = 0;
        bad = !guardedName(hair[i].obj, &cur, 0) || (write && cur != write && !guardedName(hair[i].obj, &cur, write));
        if (!bad && cur && std::find(out->begin(), out->end(), cur) == out->end()) out->push_back(cur);
    }
    if (bad) return off = true, util::log("hair colour: a friend's hair faulted: left alone for this session"), false;
    std::sort(out->begin(), out->end());
    return !out->empty();
#else
    (void)p, (void)write;
    return false;
#endif
}
double setsApart(uint32_t a, uint32_t b) {
    load();
    const Colour *x = nullptr, *y = nullptr;
    for (const Colour& c : g_sets) {
        if (c.name == a) x = &c;
        if (c.name == b) y = &c;
    }
    if (!x || !y) return 1e9;
    double p[3], q[3];
    toLab(x->r, x->g, x->b, p), toLab(y->r, y->g, y->b, q);
    return std::sqrt((p[0] - q[0]) * (p[0] - q[0]) + (p[1] - q[1]) * (p[1] - q[1]) + (p[2] - q[2]) * (p[2] - q[2]));
}
// 1.3.9 (Nate: "it should have ... dark brown or black hair ... i have ... blonde hair"; the save held the colour piece Golden
// Blonde): a colour from the Wardrobe's list can be worn and not drawn (the game draws it when it builds the hair), so the
// name of the set on the hair itself is what's seen. 0: it can't be read, or the strands differ.
uint32_t drawn(int lead) {
#ifdef OBM_TEST
    (void)lead;
    return simDrawn;
#elif defined(_WIN32) && defined(_MSC_VER)
    if ((lead != 0 && lead != 1) || g_state < 0 || game::lead() != lead) return 0;
    load();
    if (g_sets.empty() || !check()) return 0;
    const uint64_t ped = metaped::pedObject(game::me());
    if (!ped) return 0;
    Hair hair[128];
    const int n = guardedHair(ped, hair, 128);
    if (n < 0) return fault("reading the hair"), 0u;
    uint32_t one = 0;
    for (int i = 0; i < n; ++i) {
        if (hair[i].target != 0) continue;
        uint32_t cur = 0;
        if (!guardedName(hair[i].obj, &cur, 0)) return fault("reading a hair's colour"), 0u;
        if (!cur || (one && cur != one)) return 0;
        one = cur;
    }
    return one;
#else
    (void)lead;
    return 0;
#endif
}
namespace {
struct Seen { int lead = -1; uint32_t set = 0; double at = 0, until = 0; std::string why; } g_seen;  // the colour a save was seen in
// Once the hair of a save has had time to be drawn: when it isn't in the colour it was saved in, that colour goes on it.
void seenTick(double now) {
    if (g_seen.lead < 0 || now < g_seen.at) return;
    if (game::lead() != g_seen.lead || now > g_seen.until) { g_seen = Seen{}; return; }
    const uint32_t is = drawn(g_seen.lead);
    if (!is) return;  // not there yet
    const Seen s = g_seen;
    g_seen = Seen{};
    if (is == s.set) return;
    for (size_t i = 0; i < g_sets.size(); ++i)
        if (g_sets[i].name == s.set) {
            util::log("hair colour: %s was saved with its hair drawn in %08X, the game draws it in %08X now: %08X put on it", s.why.c_str(), s.set, is, s.set);
            g_want[s.lead][0] = int(i), g_wantAt = now, g_lastSet[s.lead][0] = false;
            return commit();
        }
}
}  // namespace
void seenAs(int lead, uint32_t set, const char* why) {
    g_seen = Seen{};
    if ((lead != 0 && lead != 1) || !set) return;
    g_seen = Seen{lead, set, util::now() + 2.0, util::now() + 12.0, why};
}
// 1.3.9 (Nate: "the hair color is not saving to outfits"): the sliders' colour is only written on the hair, it's no piece
// they wear, so no save held it. A save keeps the names of the game's colour sets (the same in every game).
void chosen(int lead, uint32_t* hair, uint32_t* facial) {
    *hair = *facial = 0;
    if (lead != 0 && lead != 1) return;
    load();
    for (int t = 0; t < 2; ++t) {
        const int i = g_want[lead][t] != -2 ? g_want[lead][t] : g_pick[lead][t];
        if (i >= 0 && i < int(g_sets.size())) *(t ? facial : hair) = g_sets[size_t(i)].name;
    }
}
void choosePair(int lead, uint32_t hair, uint32_t facial, const char* why) {
    if (lead != 0 && lead != 1) return;
    load();
    for (int t = 0; t < 2; ++t) {
        const uint32_t name = t ? facial : hair;
        int to = -1;
        for (size_t i = 0; name && i < g_sets.size(); ++i)
            if (g_sets[i].name == name) to = int(i);
        if (name && to < 0) util::log("hair colour: %s: colour set %08X isn't in this game (%zu sets): %s left as it is", why, name, g_sets.size(), t ? "facial hair" : "hair");
        if (name && to < 0) continue;
        const int cur = g_want[lead][t] != -2 ? g_want[lead][t] : g_pick[lead][t];
        if (cur == to) continue;
        g_want[lead][t] = to;
        g_lastSet[lead][t] = false;  // the sliders show it
        util::log("hair colour: %s: %s's %s: %s", why, lead ? "Jason" : "Lucia", t ? "facial hair" : "hair",
                  to < 0 ? "no slider colour, as saved" : util::fmt("the slider colour it was saved with, %08X", name).c_str());
    }
    g_wantAt = util::now();
    commit();
}
#ifdef OBM_TEST
void testSets(const std::vector<uint32_t>& names) {  // the menu test: a game with these colour sets
    g_sets.clear();
    for (uint32_t n : names) g_sets.push_back(Colour{n, uint8_t(n >> 16), uint8_t(n >> 8), uint8_t(n)});
    for (int w = 0; w < 2; ++w)
        for (int t = 0; t < 2; ++t) g_pick[w][t] = -1, g_want[w][t] = -2;
}
#endif

// UI fiber, every frame: the colour picked written on the played lead's hair (again when the game puts its own back).
void tick(double now) {
    bool waiting = false;
    for (int w = 0; w < 2; ++w) waiting |= g_want[w][0] != -2 || g_want[w][1] != -2;
    if (waiting && now - g_wantAt >= 1.5) commit();
    seenTick(now);
    static bool s_report = false;  // after a colour is chosen: what hair it found, once (Nate: facial hair colour "doesnt look like it does")
    if (waiting) s_report = true;
#if defined(_WIN32) && defined(_MSC_VER)
    if (now < g_next) return;
    g_next = now + 0.25;
    if (g_state < 0) return;
    const int w = game::lead();
    const bool lead = w == 0 || w == 1;
    const Ped me = game::me();
    const uint32_t list = following(me);  // beta 10: a colour of the Wardrobe's list on hair that wouldn't take it by itself
    if (!lead && !list && g_orig.empty()) return;
    load();
    const bool any = (lead && (g_pick[w][0] >= 0 || g_pick[w][1] >= 0)) || list;
    if (!any && g_orig.empty()) return;
    if (!check()) return;
    const uint64_t ped = metaped::pedObject(me);
    if (!ped) return;
    Hair hair[128];
    const int n = guardedHair(ped, hair, 128);
    if (n < 0) return fault("reading the hair");
    if (lead && s_report && !waiting) {
        s_report = false;
        int on[2] = {0, 0};
        for (int i = 0; i < n; ++i) ++on[hair[i].target];
        util::log("hair colour: %s has %d head hair and %d facial hair, brow or chest hair pieces it can colour", w ? "Jason" : "Lucia", on[0], on[1]);
    }
    uint32_t wrote = g_wrote;
    for (int i = 0; i < n; ++i) {
        const int p = lead ? g_pick[w][hair[i].target] : -1;
        const bool head = hair[i].target == 0;
        const uint32_t set = p >= 0 && p < int(g_sets.size()) ? g_sets[size_t(p)].name : head ? list : 0;
        uint32_t cur = 0;
        if (!guardedName(hair[i].obj, &cur, 0)) return fault("reading a hair's colour");
        if (set) {
            const bool ours = head && cur == g_wrote && g_orig.count(hair[i].handle);  // one written here before
            if (cur != set) {
                if (!ours) g_orig[hair[i].handle] = cur;  // the game's own (it put it back, or it's new hair)
                if (!guardedName(hair[i].obj, &cur, set)) return fault("writing a hair's colour");
            }
            wrote = head ? set : wrote;
        } else {
            const auto it = g_orig.find(hair[i].handle);
            if (it == g_orig.end()) continue;
            if (it->second && cur != it->second && !guardedName(hair[i].obj, &cur, it->second)) return fault("putting a hair's colour back");
            g_orig.erase(it);
        }
    }
    g_wrote = wrote;
    if (!any) g_orig.clear();
#else
    (void)now;
#endif
}

// Wardrobe > Hair & Body: the rows.
void rows(ui::Menu& m) {
    load();
    if (g_sets.empty()) return;
    const int w = game::lead() == 1 ? 1 : 0;
    for (int t = 0; t < 2; ++t) {
        if (!g_lastSet[w][t]) {  // the sliders start from the colour on (or where they are)
            const int cur = g_want[w][t] != -2 ? g_want[w][t] : g_pick[w][t];
            if (cur >= 0 && cur < int(g_sets.size()))
                g_rgb[w][t][0] = g_sets[size_t(cur)].r, g_rgb[w][t][1] = g_sets[size_t(cur)].g, g_rgb[w][t][2] = g_sets[size_t(cur)].b;
            std::memcpy(g_last[w][t], g_rgb[w][t], sizeof g_last[w][t]);
            g_lastSet[w][t] = true;
        }
        static std::vector<std::string> opts;
        opts.clear();
        opts.push_back("The Game's Own");
        for (size_t i = 0; i < g_sets.size(); ++i)
            opts.push_back(util::fmt("Colour %zu (#%02X%02X%02X)", i + 1, g_sets[i].r, g_sets[i].g, g_sets[i].b));
        static int idx[2];
        idx[t] = (g_want[w][t] != -2 ? g_want[w][t] : g_pick[w][t]) + 1;
        m.list(t ? "Any Facial Hair & Brow Colour" : "Any Hair Colour", &idx[t], opts,
               t ? "Every hair colour the game has, on the beard, brows and chest hair, whatever they are. Left and Right choose; select to "
                   "put it on (or stay on it for a second and a half). The Game's Own puts theirs back."
                 : "Every hair colour the game has, on any hairstyle, Lucia's and Jason's own hair included. Left and Right choose; select to "
                   "put it on (or stay on it for a second and a half). The Game's Own puts its colour back. Stays on through clothes changes and loads.",
               [w, t] {
                   const int i = idx[t] - 1;
                   if (i >= 0 && i < int(g_sets.size())) {
                       const Colour& c = g_sets[size_t(i)];
                       g_rgb[w][t][0] = c.r, g_rgb[w][t][1] = c.g, g_rgb[w][t][2] = c.b;
                       std::memcpy(g_last[w][t], g_rgb[w][t], sizeof g_last[w][t]);
                       g_lastSet[w][t] = true;
                   }
                   choose(w, t, i, false);
               })
            .onEnter([w, t] { choose(w, t, idx[t] - 1, true); })
            .noSave()
            .markNew("1.3.2");
        m.items.back().rawOpts = true;
        static const char* const kName[3] = {"Red", "Green", "Blue"};
        for (int c = 0; c < 3; ++c)
            m.real(util::fmt("%s %s", t ? "Facial Hair" : "Hair", kName[c]).c_str(), &g_rgb[w][t][c], 0.f, 255.f, 5.f, "%.0f",
                   "Steps to the game's next hair colour with more or less of this colour, so every step changes it. It goes on when "
                   "you select the row, or a second and a half after you stop (the game draws hair only in its own colours).",
                   [w, t, c] {
                       const int i = stepTo(w, t, c);
                       if (i >= 0) choose(w, t, i, false);
                   })
                .onEnter([w, t] {
                    const int cur = g_want[w][t] != -2 ? g_want[w][t] : g_pick[w][t];
                    choose(w, t, cur >= 0 ? cur : nearest(g_rgb[w][t]), true);
                })
                .noSave();
    }
}

}  // namespace haircolour
