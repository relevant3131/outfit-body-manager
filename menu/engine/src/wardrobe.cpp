// Engine - wardrobe: the story characters' clothing, hair and cosmetics through the game's own inventory.
//
// GTA VI keeps Jason's and Lucia's clothes as inventory items (the same item database the shops sell from):
//   root ─ character (item 0x4F31C2D3, one per story character) ─ wardrobe (0x350BCC77 in slot 0x3DABBFA7)
//        ─ every clothing / cosmetic item the character owns, in its category slot, flag byte +0x28 = worn.
// Reading that tree tells exactly what the character has on; _INVENTORY_EQUIP_ITEM_WITH_GUID puts an owned item
// on, and VI_GIVE_ITEM_TO_PED_ASYNC adds one the character doesn't own yet.
//
// Clothing for any ped (0.10.0, NPC Inspector > Clothing): the CMetaPed load-and-equip path by nvianin
// (github.com/nvianin, GitHub issue #1); see metaped.cpp.
//
// Character Looks (0.10.0, on the same page for any ped): the model's own looks, each a whole outfit, put on by the
// game's own dressing; by dschmidt10 (github.com/dschmidt10, pull request #26); see looks.cpp.
//
// Translations (0.10.0): item, category and notification text in the selected language, by xuanwoa
// (github.com/xuanwoa, pull request #15).
#include <functional>
#include "obm_engine.h"
#include "studio_pieces.h"

#include <algorithm>
#include <iterator>
#include <array>
#include <map>
#include <set>

namespace wardrobe {
namespace {
// name: the key the code uses (kPlaces, kParts); group 0 clothing, 1 hair & body; male / female: what the menu calls it on
// a man's or a woman's pages (0.11.0: the game files men's swim and dive tops under the same item type as bikini tops).
struct CatCategory { const char* name; int group; const char* male; const char* female; };
// gender 0 any, 1 male, 2 female; flags: 1 locked behind progress, 2 an award, 4 never sold, 8 story only (0.11.0)
// parts: the category whose body places and MetaPed parts the piece has (its game type). The 0.11.0 audit lists some
// pieces under a better category (leggings the game files as pants); they still take off and replace what their type does.
struct CatItem { uint32_t id; uint16_t cat; uint16_t name, variant; uint8_t gender, flags; uint16_t parts; };
// Customization outside the catalog (0.11.0): MetaPed pieces from the game's kit table and Jason's and Lucia's story
// outfit sets, put on the live look by key (item, pack), and the phone cases (inventory items in the phone's slot).
struct ExtraItem { uint32_t item, pack; int16_t cat; uint16_t name, variant; uint8_t gender, kind; };
// kExtraPerson (1.3.9, Nate: "i want all in the game not just purchasable"): hair, beards, colours, makeup and tattoos only the
// game's own people wear. Its cat is the Hair & Body list it belongs to, its variant the group it's shown under there.
enum : uint8_t { kExtraStory = 1, kExtraKit = 2, kExtraPhone = 3, kExtraNpcKit = 4, kExtraPerson = 5 };
// Extra Pieces groups across categories (Novelty Masks, Tactical & Military Gear...): catalog pieces (extra 0) and extra
// pieces (extra 1, by item and pack), each still listed in its own category too.
struct ThemeItem { uint32_t item, pack; uint8_t theme, extra; };
// NPC kit pieces (0.12.0): other items for the same look and pack, best first, tried when a piece's key loads or shows nothing.
struct KitAlt { uint32_t item, pack, alt; };
// Kit pins (0.12.0): a ped model whose kit defines an item outside the catalog (its key: kit files are named by it).
struct KitPin { uint32_t item; uint64_t model; };
// 1.4.1: ped models that wear a piece of this name (kStr) and gender: some of its colors are theirs. Sorted by name and gender.
struct KitMaybe { uint16_t name; uint8_t gender; uint64_t model; };
// A piece the game's outfits always put on with another: an animal costume and its head (a novelty mask), 0.12.0.
struct KitWith { uint32_t item, pack, with, withPack; };
enum : uint8_t { kFlagLocked = 1, kFlagAward = 2, kFlagUnsold = 4, kFlagStory = 8, kFlagNever = 16 };
#include "wardrobe_catalog.inc"
#include "plain_shapes.inc"
}  // namespace
}  // namespace wardrobe

namespace wardrobe {
namespace {
constexpr uint64_t kGetInventoryId = 0x5C09919CEC2DCB5Dull;  // (Ped) -> int
constexpr uint64_t kGuidFromItem = 0xE7A37576779202C1ull;    // (inv, parent*, item, slot, out*) -> BOOL
constexpr uint64_t kGetItem = 0x3B546F7668FF1710ull;         // (inv, guid*, out*) -> BOOL
constexpr uint64_t kGetChild = 0xD4C7C4BB3265B7A0ull;        // (inv, guid*, index, out*) -> BOOL
constexpr uint64_t kEquip = 0x7AD89F2F8CBCEE1Dull;           // (inv, guid*, BOOL on, Hash reason) -> int
constexpr uint32_t kCharacterItem = 0x4F31C2D3u, kWardrobeItem = 0x350BCC77u, kWardrobeSlot = 0x3DABBFA7u;
constexpr uint32_t kMale = 0x28B9713Fu, kFemale = 0xF31883A7u;  // the body item every wardrobe holds
constexpr uint32_t kCostumeCat = 0x596DBAB8u;                   // MetaPed "costume": the animal suits, the onesie, the bondage suit
// The body item is in the catalog too (category "Other", named Male / Female): it's never taken off, listed as worn
// clothing or counted as a piece (issue #13: Take Off Everything sent it for removal).
bool isBody(uint32_t item) { return item == kMale || item == kFemale; }

// INVENTORY_GET_INVENTORY_ITEM's record: +0x00 GUID, +0x10 item, +0x14 parent GUID, +0x24 slot, +0x28 worn,
// +0x30 quantity, +0x38 child count.
struct Rec {
    alignas(16) uint8_t b[128] = {};
    const uint64_t* guid() const { return reinterpret_cast<const uint64_t*>(b); }
    uint32_t u32(int o) const { uint32_t v; memcpy(&v, b + o, 4); return v; }
    uint32_t item() const { return u32(0x10); }
    uint32_t slot() const { return u32(0x24); }
    bool worn() const { return b[0x28] != 0; }
    uint32_t kids() const { return u32(0x38); }
    bool hasParent() const { return u32(0x14) | u32(0x18) | u32(0x1C) | u32(0x20); }
};

bool get(int inv, const uint64_t* guid, Rec* r) {
    *r = Rec{};
    return vh::invoke<BOOL>(kGetItem, inv, guid, r->b, FALSE) != FALSE;
}
bool child(int inv, const uint64_t* guid, int i, Rec* r) {
    *r = Rec{};
    return vh::invoke<BOOL>(kGetChild, inv, guid, i, r->b) != FALSE;
}
}  // namespace

int inventoryOf(const Ped& p) { return game::exists(p) ? vh::invoke<int>(kGetInventoryId, p) : -1; }

bool load(const Ped& p, Contents* out, std::string* why, int want) {
    *out = Contents{};
    const int inv = inventoryOf(p);
    out->inv = inv;
    if (inv == -1) {
        if (why) *why = "this ped has no wardrobe (only the story characters do)";
        return false;
    }
    // Any wardrobe, then up to the root.
    alignas(16) uint64_t zero[4] = {}, g[4] = {};
    if (!vh::invoke<BOOL>(kGuidFromItem, inv, zero, kWardrobeItem, kWardrobeSlot, g)) {
        if (why) *why = "no wardrobe in this character's inventory";
        return false;
    }
    Rec r;
    for (int up = 0; up < 8 && get(inv, g, &r) && r.hasParent(); ++up) memcpy(g, r.b + 0x14, 16);
    // Which story character: asked for (1 Jason, 0 Lucia), else the ped's own persistent character.
    int male = want;
    if (male < 0) {
        const uint32_t ch = uint32_t(vh::invoke<int>(0xE14D40F7F7B2B95Dull, p));
        male = ch == 0xD058819Fu ? 0 : 1;  // Lucia, else Jason
    }
    // Each character under the root: pick the one whose body item matches the ped.
    Rec root;
    if (!get(inv, g, &root)) {
        if (why) *why = "inventory root unreadable";
        return false;
    }
    // 1.3.9: over a swap this ran every 4 s, one call into the game for each piece in both wardrobes. Whose each wardrobe is
    // stays known by its own id once it was walked, and the other lead's isn't walked again. When the one asked for isn't
    // among the rest (another save's wardrobes), all of them are, as before.
    static std::map<std::pair<uint64_t, uint64_t>, int> s_whose;  // 1 Jason, 0 Lucia
    std::vector<Contents> found;
    auto walk = [&](bool all) {
        bool skipped = false;
        found.clear();
        for (uint32_t i = 0; i < root.kids() && i < 64; ++i) {
            Rec c;
            if (!child(inv, g, int(i), &c) || c.item() != kCharacterItem) continue;
            for (uint32_t j = 0; j < c.kids() && j < 256; ++j) {
                Rec w;
                if (!child(inv, c.guid(), int(j), &w) || w.item() != kWardrobeItem) continue;
                Contents k;
                k.inv = inv;
                k.characterSlot = c.slot();
                memcpy(k.wardrobe, w.b, 16);
                const auto known = s_whose.find({k.wardrobe[0], k.wardrobe[1]});
                if (!all && known != s_whose.end() && known->second != male) { skipped = true; continue; }
                for (uint32_t n = 0; n < w.kids() && n < 8192; ++n) {
                    Rec e;
                    if (!child(inv, w.guid(), int(n), &e)) continue;
                    if (e.item() == kMale) k.male = 1;
                    if (e.item() == kFemale) k.male = 0;
                    Owned o;
                    o.item = e.item();
                    o.slot = e.slot();
                    o.worn = e.worn();
                    memcpy(o.guid, e.b, 16);
                    k.items.push_back(o);
                }
                if (k.male >= 0) s_whose[{k.wardrobe[0], k.wardrobe[1]}] = k.male;
                found.push_back(std::move(k));
            }
        }
        return skipped;
    };
    if (walk(false) && std::none_of(found.begin(), found.end(), [male](const Contents& c) { return c.male == male; })) walk(true);
    if (found.empty()) {
        if (why) *why = "no character wardrobe found";
        return false;
    }
    size_t best = 0;
    for (size_t i = 0; i < found.size(); ++i)
        if (found[i].male == male) { best = i; break; }
    *out = std::move(found[best]);
    return true;
}

std::vector<Owned> salonRecords(const Ped& p, int lead) {
    std::vector<Owned> v;
    Contents c;
    std::string why;
    if (!load(p, &c, &why, lead)) return v;
    Rec w;
    if (!get(c.inv, c.wardrobe, &w) || !w.hasParent()) return v;
    std::function<void(const uint64_t*, int)> walk = [&](const uint64_t* of, int deep) {
        Rec r;
        if (!get(c.inv, of, &r)) return;
        for (uint32_t i = 0; i < r.kids() && i < 512 && v.size() < 4096; ++i) {
            Rec k;
            if (!child(c.inv, of, int(i), &k) || k.item() == kWardrobeItem) continue;
            Owned o;
            o.item = k.item(), o.slot = k.slot(), o.worn = k.worn();
            memcpy(o.guid, k.b, 16);
            v.push_back(o);
            if (deep < 3 && k.kids()) walk(o.guid, deep + 1);
        }
    };
    alignas(16) uint64_t who[4] = {};
    memcpy(who, w.b + 0x14, 16);
    walk(who, 0);
    return v;
}

int equip(int inv, const uint64_t guid[2], bool on, uint32_t reason) {
    alignas(16) uint64_t g[4] = {guid[0], guid[1], 0, 0};
    return vh::invoke<int>(kEquip, inv, g, on ? TRUE : FALSE, reason);
}

// ============================================================================================
//  Menu
// ============================================================================================
namespace {
constexpr uint32_t kJason = 0x072B3FF4u, kLucia = 0xD058819Fu;
int g_who = 0;                 // 0 automatic (the character you are), 1 Jason, 2 Lucia
bool g_ownedOnly = false, g_allGenders = false;  // 0.10.0: the whole catalog by default (people only saw what they owned)
int g_catMenu = -1, g_cat = 0, g_wearingMenu = -1, g_outfitsMenu = -1, g_storySave = -1, g_storyDelete = -1;
Contents g_c;                  // the last wardrobe read
bool g_cOk = false;
// Stay Undressed (0.9.2): the game dresses the character again when it rebuilds the look (walking into a safe house or
// another interior, a cutscene, a respawn), so Take Off Everything alone doesn't last. While this is on, wardrobe::tick
// looks at the controlled character twice a second and takes off whatever has come back. Session only, never saved.
bool g_keep = false;
double g_keepNext = 0, g_keepWin = 0;   // next look; start of the current minute
int g_keepCount = 0;                    // removals in this minute (a game that keeps fighting back switches it off)
Ped g_keepPed;                          // whose body-known flag is cached
bool g_keepStory = false;
constexpr double kKeepEvery = 0.4;
constexpr int kKeepMaxPerMinute = 100;
void keepOff(const char* why) {
    if (!g_keep) return;
    g_keep = false;
    util::log("wardrobe: stay undressed off: %s", why);
    util::notify(i18n::tr("Stay Undressed off: %s").c_str(), i18n::tr(why).c_str());
    ui::refresh();
}
int g_storyKey = -1;  // the story character's body as the game's key builder takes it (reload(); -1 unknown)
int g_male = 1;                // whoMale() as of the last reload()
std::string g_cWhy;
const int kCatCount = int(sizeof(kCats) / sizeof(kCats[0]));
const int kItemCount = int(sizeof(kItems) / sizeof(kItems[0]));

const CatItem* catalog(uint32_t id) {
    // kItems is sorted by category then name; a linear scan of 6k entries is fast enough for menu building,
    // but lookups happen per owned item, so keep an index.
    static std::vector<std::pair<uint32_t, int>> idx;
    if (idx.empty()) {
        idx.reserve(size_t(kItemCount));
        for (int i = 0; i < kItemCount; ++i) idx.emplace_back(kItems[i].id, i);
        std::sort(idx.begin(), idx.end());
    }
    auto it = std::lower_bound(idx.begin(), idx.end(), std::make_pair(id, -1));
    return it != idx.end() && it->first == id ? &kItems[it->second] : nullptr;
}

// A category's name on a man's (Jason's) or a woman's (Lucia's) pages.
std::string catTitle(int c, bool male) {
    const char* d = male ? kCats[c].male : kCats[c].female;
    return i18n::name("category", d, d);
}
const int kExtraCount = int(sizeof(kExtras) / sizeof(kExtras[0]));
const int kThemeCount = int(sizeof(kThemes) / sizeof(kThemes[0]));
const int kThemeItemCount = int(sizeof(kThemeItems) / sizeof(kThemeItems[0]));
const int kKitAltCount = int(sizeof(kKitAlts) / sizeof(kKitAlts[0]));
// The other items an NPC kit piece (item, pack) can be put on by, best first (kKitAlts is sorted by item and pack).
std::vector<uint32_t> kitAlts(uint32_t item, uint32_t pack) {
    std::vector<uint32_t> v;
    const KitAlt* end = kKitAlts + kKitAltCount;
    const KitAlt* it = std::lower_bound(kKitAlts, end, KitAlt{item, pack, 0}, [](const KitAlt& a, const KitAlt& b) {
        return a.item != b.item ? a.item < b.item : a.pack < b.pack;
    });
    for (; it != end && it->item == item && it->pack == pack; ++it) if (it->alt) v.push_back(it->alt);
    return v;
}
// In game (0.12.0): the item an NPC kit piece actually went on by, when it wasn't its own (row item, pack -> item).
std::map<std::pair<uint32_t, uint32_t>, uint32_t> g_kitWorked;
const int kKitPinCount = int(sizeof(kKitPins) / sizeof(kKitPins[0]));
// 1.4.1 (Nate: "i want every piece of clothing in this game in the menu ... theyre not guranteed to work"): the pieces added from
// the game's own list of what its people wear come without anybody who wears them, and the game knows most of them only while
// such a person's kit is in. Who that is, once found (searchKit, the Clothing Scan), is kept in who_wears.txt: item, model.
const wchar_t* const kWhoFile = L"who_wears.txt";
std::map<uint32_t, uint64_t> g_wearerOf;
bool g_wearerRead = false;
void whoLoad() {
    if (g_wearerRead) return;
    g_wearerRead = true;
    for (const std::string& l : util::readLines(util::dataDir() + kWhoFile)) {
        const uint32_t item = uint32_t(strtoul(l.c_str(), nullptr, 16));
        const size_t tab = l.find('\t');
        const uint64_t model = tab == std::string::npos ? 0 : strtoull(l.c_str() + tab + 1, nullptr, 16);
        if (item && model) g_wearerOf[item] = model;
    }
}
// Worker. What was found: known from now on, and written at the end of the file.
void whoFound(const std::vector<std::pair<uint32_t, uint64_t>>& found) {
    whoLoad();
    std::string add;
    for (const auto& [item, model] : found) {
        uint64_t& m = g_wearerOf[item];
        if (m != model) add += util::fmt("%08X\t%016llX\n", item, (unsigned long long)model);
        m = model;
    }
    if (add.empty()) return;
    if (FILE* f = _wfopen((util::dataDir() + kWhoFile).c_str(), L"ab")) fwrite(add.data(), 1, add.size(), f), fclose(f);
}
// The ped models whose kit defines `item`, best first (kKitPins is sorted by item).
std::vector<uint64_t> kitPins(uint32_t item) {
    std::vector<uint64_t> v;
    whoLoad();
    if (const auto w = g_wearerOf.find(item); w != g_wearerOf.end()) v.push_back(w->second);
    const KitPin* end = kKitPins + kKitPinCount;
    const KitPin* it = std::lower_bound(kKitPins, end, item, [](const KitPin& a, uint32_t b) { return a.item < b; });
    for (; it != end && it->item == item; ++it) if (it->model) v.push_back(it->model);
    return v;
}
// 2.0.0 beta 19 (Nate, 28 Dec: "theres a bunch of clothing that has no textures ... all black with no texturing or detail"): a piece that is
// only the shape its colored ones are made on, in the plain version that brings no color. In no list and no search, since the colored ones
// are there; its row stays, so what's saved with one keeps its name and goes on as before.
bool plainShape(const ExtraItem& x) {
    return x.kind == kExtraNpcKit && (!x.pack || x.pack == 0x44E21C90u) && std::binary_search(std::begin(kPlainShapes), std::end(kPlainShapes), x.item);
}
std::string xlabel(const ExtraItem& x) {
    std::string n = kStr[x.name];
    if (x.kind != kExtraPerson && x.variant && kStr[x.variant][0]) n += " (" + std::string(kStr[x.variant]) + ")";
    return n;
}
// An extra piece by item (and pack: a kit item can come in several; 0 the first one listed). 0.12.0: indexed, the NPC
// kit pieces made the list five times longer and the group pages look each of their pieces up.
const ExtraItem* extra(uint32_t item, uint32_t pack = 0) {
    static std::vector<std::pair<uint32_t, int>> idx;  // (item, row) of every piece but the phone cases, in list order per item
    if (idx.empty()) {
        for (int i = 0; i < kExtraCount; ++i)
            if (kExtras[i].kind != kExtraPhone) idx.emplace_back(kExtras[i].item, i);
        // an extra piece's other items (kKitAlts) find its row too (0.12.0: an outfit saves the item it went on by)
        std::map<std::pair<uint32_t, uint32_t>, int> rowOf;
        for (int i = 0; i < kExtraCount; ++i) if (kExtras[i].kind != kExtraPhone) rowOf.emplace(std::make_pair(kExtras[i].item, kExtras[i].pack), i);
        for (int i = 0; i < kKitAltCount; ++i) {
            auto r = rowOf.find({kKitAlts[i].item, kKitAlts[i].pack});
            if (r != rowOf.end() && kKitAlts[i].alt) idx.emplace_back(kKitAlts[i].alt, r->second + kExtraCount);  // + count: an alt
        }
        std::sort(idx.begin(), idx.end());
        idx.erase(std::unique(idx.begin(), idx.end(), [](const auto& a, const auto& b) { return a.first == b.first && a.second % kExtraCount == b.second % kExtraCount; }), idx.end());
    }
    const ExtraItem* first = nullptr;
    for (auto it = std::lower_bound(idx.begin(), idx.end(), std::make_pair(item, -1)); it != idx.end() && it->first == item; ++it) {
        const ExtraItem& x = kExtras[it->second % kExtraCount];
        if (!pack || x.pack == pack) return &x;
        if (!first) first = &x;
    }
    return pack ? nullptr : first;
}
// 1.3.9: the Wardrobe list a piece belongs to (kCats): a catalog piece's own, or the one a person's piece is shown under
// (kExtraPerson). -1: neither.
int listOf(uint32_t id) {
    if (const CatItem* c = catalog(id)) return c->cat;
    const ExtraItem* x = extra(id);
    return x && x->kind == kExtraPerson ? x->cat : -1;
}
std::string listName(uint32_t id) { const int c = listOf(id); return c < 0 ? std::string() : kCats[c].name; }
bool personPiece(uint32_t id) { return !catalog(id) && listOf(id) >= 0; }
// 1.3.9: of those, the kinds everyone has some of already (brows, lashes; body hair and skin): picks are remembered (g_skinPicks)
bool bodyList(uint32_t id) { const std::string n = personPiece(id) ? listName(id) : ""; return n == "Body Hair" || n == "Skin Details"; }
bool pickList(uint32_t id) { const std::string n = personPiece(id) ? listName(id) : ""; return n == "Body Hair" || n == "Skin Details" || n == "Eyebrows" || n == "Lashes"; }
void notePick(const Ped& p, uint32_t id, const std::vector<metaped::Worn>& before);
void unpick(const Ped& p, uint32_t id, bool back);
double g_peoplesAt = 0;  // when a piece of the game's people last went on or came off
std::vector<metaped::Worn> g_pickBefore;  // what was on before the preview of the piece being picked (previewCommit)
// How the game hands a piece out, for its description (catalog_shop / awards / unlocks, decoded for 0.11.0).
std::string flagNote(const CatItem& c) {
    std::string s;
    if (c.flags & kFlagNever) s += i18n::tr(" The game never unlocks it (probably cut).");
    else if (c.flags & kFlagLocked) s += i18n::tr(" Locked in the game until an award unlocks it.");
    if (c.flags & kFlagAward) s += i18n::tr(" Given by an award.");
    if (c.flags & kFlagUnsold) s += i18n::tr(" Not sold in any shop.");
    if (c.flags & kFlagStory) s += i18n::tr(" Part of a story outfit.");
    return s;
}
std::string label(const CatItem& c) {
    std::string n = kStr[c.name];
    if (n.empty()) n = util::fmt(std::string(kCats[c.cat].name) == "Outfits & Uniforms" ? "Outfit %08X" : "Item %08X", c.id);
    if (c.variant && kStr[c.variant][0]) n += " (" + std::string(kStr[c.variant]) + ")";
    return i18n::nameHash("wardrobe_item", c.id, n);
}

// 1 Jason, 0 Lucia, for the character the menu works on.
int whoMale() {
    if (g_who == 1) return 1;
    if (g_who == 2) return 0;
    if (session::story()) return PED::IS_PED_MALE(game::me()) != 0;  // 2.0.0 beta 5: whose clothes fit the person you became
    // The story character whose ped you are (or were before a model change).
    const Ped base = game::basePed();
    {  // Outfit & Body Manager (1.1.0): the record and the ped's model together, so Jason is never taken for Lucia when
       // the game gives both the same ped (game::leadOfPed)
        const int l = game::leadOfPed(base);
        if (l >= 0) return l;
    }
    for (uint32_t h : {kLucia, kJason}) {
        Ped sp = PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h));
        if (game::exists(sp) && sp == base) return h == kJason ? 1 : 0;
    }
    // Neither story ped is the one you are (a switch in progress, a ped the game swapped in): ask the ped which story
    // character it is, as the wardrobe read does, before falling back to the character the session started as. Lucia
    // played after a switch used to get Jason's wardrobe here (#76).
    if (game::exists(base)) {
        const uint32_t ch = uint32_t(vh::invoke<int>(0xE14D40F7F7B2B95Dull, base));  // VI_GET_PERSCHAR_CHARACTER_HASH
        if (ch == kLucia) return 0;
        if (ch == kJason) return 1;
        // That native mostly answers 0 for a live ped (bodyshape.cpp): the body you play then. Jason and Lucia are
        // the only story characters with a wardrobe, so a woman's body is Lucia's.
        return PED::IS_PED_MALE(base) ? 1 : 0;
    }
    return game::originalCharacter() == kLucia ? 0 : 1;
}
const char* whoName() { return whoMale() ? "Jason" : "Lucia"; }
std::string whoLabel() { return i18n::name("category", whoName(), whoName()); }
Ped persPed();
// 1.3.9 (Nate: "it was not on jason but it said faield loading on jason it was a full swap ped"): what's said on screen names who
// Jason or Lucia looks like now. The log keeps their own names.
std::string (*g_shownName)() = nullptr;
std::string shownAs(const Ped& p, const std::string& who) {
    const std::string n = g_shownName && p == game::me() ? g_shownName() : "";
    return n.empty() ? who : n;
}
std::string shownLabel() { return shownAs(persPed(), whoLabel()); }

Ped storyPed() {
    if (session::ownPed()) return game::me();  // 1.4.1: a ZexM server's character, not the Lucia or Jason hidden behind them
    Entity pc = PERSCHAR::VI_GET_PERSISTENT_CHARACTER(whoMale() ? kJason : kLucia);
    Ped p = PERSCHAR::_GET_PERSCHAR_PED_INDEX(pc);
    return game::exists(p) ? p : game::basePed();
}

std::vector<std::pair<uint32_t, uint32_t>> g_ownedIdx;  // item id -> index in g_c.items, sorted (rebuilt by reload)

bool reload() {
    g_cWhy.clear();
    g_male = whoMale();
    g_cOk = load(storyPed(), &g_c, &g_cWhy, g_male);
    g_storyKey = game::exists(storyPed()) ? metaped::bodyGender(storyPed()) : -1;
    g_ownedIdx.clear();
    g_ownedIdx.reserve(g_c.items.size());
    for (size_t i = 0; i < g_c.items.size(); ++i) g_ownedIdx.emplace_back(g_c.items[i].item, uint32_t(i));
    std::sort(g_ownedIdx.begin(), g_ownedIdx.end());
    return g_cOk;
}

// The menus look up every catalog item here (6,311 of them): a binary search, not a scan of the wardrobe.
// Two copies of one piece (a wardrobe can hold them): the one being worn counts.
const Owned* owned(uint32_t id) {
    const Owned* first = nullptr;
    for (auto it = std::lower_bound(g_ownedIdx.begin(), g_ownedIdx.end(), std::make_pair(id, 0u)); it != g_ownedIdx.end() && it->first == id; ++it) {
        if (it->second >= g_c.items.size()) continue;
        const Owned* o = &g_c.items[it->second];
        if (o->worn) return o;
        if (!first) first = o;
    }
    return first;
}

const std::vector<char>* versions(int key);
// Whether a catalog piece is listed for the character (Both Genders off). #76 / #89: the catalog's own gender tag decides
// for every tagged piece (all clothing and most accessories carry one: men's 0xBA83522E, women's 0x207EC4AF; checked by
// name: every dress, skirt and bikini is women's, every beard and moustache men's). 0.10.0 asked the game's key builder
// instead for every piece, and it builds a key for the other body's pieces too, so Jason's lists showed Lucia's clothes
// and the other way round (picking one dressed him in hers). The key builder now only decides for untagged pieces
// (hair and brow colours, makeup, tattoos), which is what it was brought in for.
bool genderFits(const CatItem& c, bool male, int key) {
    if (c.gender) return (c.gender == 1) == male;
    if (const std::vector<char>* v = versions(key)) return (*v)[size_t(&c - kItems)] != 0;
    return true;
}
bool fits(const CatItem& c) { return g_allGenders || genderFits(c, g_male == 1, g_storyKey); }
// " (Men's)" / " (Women's)" after a piece's name while both genders are listed, so nobody has to guess whose it is (#76).
std::string genderTag(const CatItem& c, bool both) {
    if (!both || !c.gender) return "";
    return " " + i18n::tr(c.gender == 1 ? "(Men's)" : "(Women's)");
}

std::string wornIn(int cat) {
    std::string out;
    for (const Owned& o : g_c.items) {
        if (!o.worn || isBody(o.item)) continue;
        const CatItem* c = catalog(o.item);
        if (c && c->cat == cat) out += (out.empty() ? "" : ", ") + label(*c);
    }
    return out;
}

// Outfits: lists of worn item ids per character, in the engine\outfits.ini.
std::wstring outfitsPath() { return util::stateDir() + L"outfits.ini"; }
void saveOutfits(const util::Ini& ini) {
    util::Ini clean;  // only jason_* / lucia_* / model.* keys (an early 0.4.0 build wrote its header without a newline)
    for (const auto& kv : ini.kv) {
        const std::string& k = kv.first;
        if ((k.rfind("jason_", 0) == 0 || k.rfind("lucia_", 0) == 0 || k.rfind("model.", 0) == 0 || k.rfind("slot.", 0) == 0 ||
             k.rfind("count.", 0) == 0) &&
            k.find(' ') == std::string::npos && !kv.second.empty())
            clean.set(k, kv.second);
    }
    clean.save(outfitsPath(), "# Outfit & Body Manager saved outfits: jason_N / lucia_N: the item ids each story character wears (Wardrobe > Outfits);\n"
                              "# slot.N = model|outfit: an outfit of any ped, with its model (0.10.0; see docs/DEVELOPING.md);\n"
                              "# =item:category[:key] every piece worn when it was saved (0.11.0, put back 1:1); count.* how many slots\n");
}
void clearStoryOutfit();
uint32_t charHash();
enum class Look { Failed, Live, Respawned, Saved, NotHere };
Look finishLook(bool keepStory, const std::vector<uint32_t>& wentOn, const std::vector<uint32_t>& cameOff);
std::string g_lookWhy;  // why the last change couldn't be shown
double g_dressAt = 0;   // when finishLook last asked the game to build the look (#75: it lands later)
// A story outfit: the wardrobe items worn, as hex ids, and (0.10.0) "live:ID" for each piece the engine put on the live
// look because the game wouldn't add it to the wardrobe. Without those a saved outfit lost every such piece.
std::vector<std::pair<uint32_t, uint32_t>> storyLivePieces();       // {item, category} the engine put on the live look
void storyLiveWear(uint32_t id, std::string name);                  // worker fiber
// 0.11.0: Jason or Lucia dressed in a whole list of pieces in one build of the game's own (see composeStory below).
struct Piece { uint32_t item, cat; metaped::PieceKey key; bool keyed; };
std::vector<Piece> piecesOn(const Ped& p, std::string* why = nullptr);
std::vector<uint32_t>& addedOn(const Ped& p);  // The engine's live pieces on p
// 0.13.1 Wearing Now: what a ped has on that the list can't take off (a category the engine has no name for), and how many
// body parts it has (the person: never listed). Both pages show these, so nothing the ped wears is missing from them.
std::vector<Piece> piecesUnlisted(const Ped& p, int* bodyParts);
struct WearRow { uint32_t item, cat; int kind; };  // kind: 0 in the wardrobe, 1 put on by the engine, 2 on them (their own, a look's), 3 not removable
std::vector<WearRow> storyWearing(const Ped& sp, int* bodyParts);
struct Composed { bool built = false; double seconds = 0; std::vector<uint32_t> taken, byHand, missing, skipped; };
Composed composeStory(const Ped& sp, const std::vector<uint32_t>& items, const std::vector<uint32_t>& live, bool outfit = false);
bool takeOffPed(const Ped p, const std::string who, const uint32_t item, const uint32_t cat, const std::string name, bool quiet = false);
bool wearOnPed(const Ped p, const std::string who, const uint32_t id, const std::string name, bool quiet = false, uint32_t pack = 0, const metaped::Worn* saved = nullptr);  // saved: the piece as it was worn: that one, or none
// Costume sets (0.12.1, defined with the outfits of any ped below).
bool dressCostume(const Ped& p, const std::string& who, uint32_t id, const ExtraItem* xi);
void costumeOff(const Ped& p, const std::string& who, uint32_t item);
void forgetCostume(const Ped& p);
std::set<uint32_t> g_giveRefused;  // asked once per session: the give wait is 2 s
// 0.12.1: every item the engine asked the game to give this session. A give the wardrobe refuses can leave that item as the
// character's outfit override (in game, ViceHook.log 2026-12-14: "override 1DB87671 cleared" after the Buzz Cut was given,
// "override 8C8642BF" after the gloves), and the first override cleared was kept as "the story outfit": Restore Story
// Outfit then dressed the character in the gloves.
std::set<uint32_t> g_given;
void fitsAfterAll(const Ped& p, uint32_t id);  // 1.3.9: not greyed out after all
bool showsOn(const std::vector<uint32_t>& on, uint32_t id);  // 1.3.9: on itself, or by the parts it's made of
void drawnAnew(const Ped& p, uint32_t id, const std::string& name, bool cloth);  // 1.3.9, worker: see there
bool g_bakeHold = false;  // 0.13.1: a batch of changes to a look from Wear Their Look: one build of the look at the end, not one per piece
// Outfit & Body Manager 1.1.4: Preview While Browsing. Rest on a piece in a Wardrobe list for a moment and it goes on the
// character for a look; move on and it comes off again, leave the list and what they wore is back. Select it to keep it.
bool g_preview = false;  // OBM 1.2.0: off until turned on (it took picked pieces back off in a test build)
std::vector<uint32_t> g_fitTodo;               // 1.3.9: the open list's hair and makeup rows, still to be looked at (fitTick)
std::vector<uint32_t> g_rowItem;               // the item each row of the category page stands for (0: none, or worn)
std::vector<uint32_t> g_rowPack;               // 1.4.1, Search All Clothing: and its pack, for an extra piece
int g_prevFor = -1;                            // 1.4.1: the row being put on for a look (-1 none): moved off it, it isn't waited for
bool previewLeft();
std::vector<metaped::Worn> g_prevBefore;        // what they wore before the first preview on this page
uint32_t g_prevItem = 0, g_prevCat = 0;         // the piece on for a look now
uint32_t g_prevAs = 0;                          // 1.4.1: the item it went on as (an NPC's piece can go on by another of its items)
bool g_prevActive = false, g_prevBusy = false;
int g_prevRow = -1;
int g_moreMenu = -1, g_moreList = -1;           // 1.3.9: the pages of what the game's people wear (peopleRows)
double g_prevSince = 0;
void previewCommit(uint32_t id);
int g_prevCam = -1;                             // the camera that faces the character while a preview is on
int g_prevPart = 0;                             // where it looks: 0 the whole body, 1 head, 2 top, 3 legs, 4 feet, 5 hands
double g_prevOnAt = 0;                          // 1.2.0: when the piece on for a look went on (the clothing pictures)
Ped g_prevWho;
bool g_prevPaused = false;                      // 1.2.0: a clothing picture is being made: no piece changes meanwhile
// #75: the outfit's live-look pieces on the story character, checked after the wardrobe's build has landed (dressStoryLive).
struct LiveResult { int put = 0, off = 0, rounds = 0; std::vector<uint32_t> missing; };
LiveResult dressStoryLive(const Ped& p, const std::vector<uint32_t>& live, const std::string& who, double builtAt);
int keepWorn(const Ped& p, const std::vector<metaped::Worn>& was, const std::function<bool(const metaped::Worn&)>& changed, double builtAt, bool alsoMine = false);
bool wardrobeShows(const Ped& p, std::string* detail);
bool alive(const Ped& p);
uint32_t storyOutfit();
bool lookOnPed(const Ped p, const std::string who, const int index, const bool quiet);
int lastLook(const Ped& p);
void lookReplaced(const Ped& p);  // the wardrobe's build took the place of a Character Look the engine put on (#40)
bool lookShowing(const Ped& p, int index);  // that look is the one the engine put on, and its pieces are on p now (#40)
std::vector<uint32_t> shownLookItems(const Ped& p);  // the pieces of the Character Look the engine put on p, while it shows (#40)
Ped persPed();                     // the story character's own ped (no fallback to you)
void phoneCase(uint32_t id, std::string name);  // Extra Pieces > Phone Cases (0.11.0)
bool wearingLook();  // Wear Their Look is on for the character you are: says so (a wardrobe change would be undone)
bool ensureOwned(uint32_t id);  // worker fiber
// The 1:1 list (0.11.0, defined with the outfits of any ped below).
bool exactToken(const std::string& e, std::vector<metaped::Worn>* out);
std::vector<metaped::Worn> everyPiece(const Ped& p);
std::string exactTokens(const std::vector<metaped::Worn>& v);
void keyFromGame(const Ped& p, std::vector<metaped::Worn>* on, bool all = false);  // all: for a save, also a version the game doesn't confirm
bool isOnAs(const Ped& p, const std::vector<metaped::Worn>& on, const metaped::Worn& x);  // on, and in the version it was saved in
bool wornNow(const Ped& p, const std::vector<metaped::Worn>& on, const metaped::Worn& x);  // that, or on by the item of its own key (never a stand-in's)
bool exactly(const Ped& p, const std::vector<metaped::Worn>& want, const std::string& who, std::vector<metaped::Worn>* left);
bool wearsPiece(const std::vector<metaped::Worn>& on, uint32_t item);
// 1.3.2 (defined below, with clothesOnly)
int personGroup(uint32_t item, uint32_t cat);
std::string personTokens(const Ped& sp);
int keepThroughLook(const Ped& p, const std::vector<metaped::Worn>& before);
extern bool g_lookKeep[4];
bool layerKeptOff(const Ped& p, uint32_t item);  // Body Layers (0.12.1): a layer taken off and kept off on p's body
bool storyHasExact(const std::string& list) { return list.rfind("=", 0) == 0 || list.find(",=") != std::string::npos; }
std::string wornList() {
    std::string s;
    for (const Owned& o : g_c.items)
        if (o.worn) s += util::fmt("%s%08X", s.empty() ? "" : ",", o.item);
    for (const auto& [item, cat] : storyLivePieces()) s += util::fmt("%slive:%08X", s.empty() ? "" : ",", item);
    // #40: a Character Look the engine put on (and no wardrobe change since) is part of what the character wears.
    const Ped sp = persPed();
    if (game::exists(sp) && lookShowing(sp, lastLook(sp))) s += util::fmt("%slook:%d", s.empty() ? "" : ",", lastLook(sp));
    return s;
}
// A story character's outfit as saved (0.11.0): the wardrobe items and live pieces (wornList, so the game's own dressing
// keeps it), the character's look from Wear Their Look when one is on (wear:<model>:<look>), and every piece on them now,
// body, hair, makeup and tattoos included (=item:category:key): what the outfit is put back to, 1:1.
std::string storySaveList() {
    std::string s = wornList();
    if (wearlook::active() && wearlook::model())
        s += util::fmt("%swear:%016llX:%d", s.empty() ? "" : ",", (unsigned long long)wearlook::model(), wearlook::look());
    const Ped sp = persPed();
    if (game::exists(sp)) {
        std::vector<metaped::Worn> on = everyPiece(sp);
        keyFromGame(sp, &on, true);  // 1.4.1
        s += exactTokens(on);
    }
    if (!s.empty() && s[0] == ',') s.erase(0, 1);
    return s;
}
std::string itemName(uint32_t id) {
    const CatItem* c = catalog(id);
    if (!c)
        if (const ExtraItem* x = extra(id)) return xlabel(*x);
    if (!c)
        if (const std::string s = studio::pieceLabel(id); !s.empty()) return s;
    return c ? label(*c) : util::fmt("Item %08X", id);
}
// Worker fiber: dress the story character in a saved list, 1:1: what the outfit doesn't have off (in the wardrobe and on
// the live look), what it has on. A piece the wardrobe no longer holds is added again; one the game won't add goes on the
// live look, as when it's picked in a category.
// Outfit presses (0.11.0): only the newest one is put on. A press while another outfit is still going on used to queue
// behind it, so several presses put on each outfit in turn, seconds apart ("it applies something else, or takes a while").
int g_outfitPress = 0;
void wearOutfit(const std::string& list, const std::string& what, int press);
void forgetDressing(const std::string& who);
void applyList(const std::string& list, std::string what) {
    if (session::ownPed()) return void(jobs::post("Your clothes", [list, what] { dressMe(list, what, nullptr); ui::refresh(); }));  // 1.4.1
    failsafe::beforeChange("an outfit");  // 0.12.0: the restore point, before the first change of the session
    keepOff("you changed into an outfit");
    forgetDressing(whoName());  // 0.14.0 (#83): dressed again, so nothing is kept from Take Off Everything or Wearing Now
    const int press = ++g_outfitPress;
    util::toast(i18n::tr("Changing into %s...").c_str(), what.c_str());
    jobs::post(util::fmt("Changing into %s", what.c_str()).c_str(), [list, what, press] { wearOutfit(list, what, press); });
}
// Worker fiber: the outfit job (applyList's, and Put Clothes Back's after Take Off Everything, 0.14.0). press: skipped
// when another outfit was picked after it.
void wearOutfit(const std::string& list0, const std::string& what, int press) {
    if (press != g_outfitPress) return util::log("wardrobe: %s skipped: another outfit was picked after it", what.c_str());
    // 1.3.2: an outfit saved as clothes only puts the clothes on and leaves the hair, colours, makeup and tattoos as they
    // are: those of the character now go with it
    std::string list = list0;
    if (isClothesOnly(list0) && reload()) {
        std::string person = personTokens(persPed());
        // 1.3.9 (Nate: "hair color and style should be tied to outfit saves"): the hair it was saved with goes on in place of
        // the hair on now; an outfit from before has none, and the hair stays
        if (outfitHasSelf(list0)) layersWanted(persPed(), savedSelf(list0));
        if (outfitHasHair(list0) || outfitHasSelf(list0)) person = personWithHair(person, everyPiece(persPed()), list0);
        list += person;
        if (outfitHasSelf(list0)) util::log("wardrobe: %s has all the Wardrobe had on when it was saved: %zu pieces besides clothes and hair", what.c_str(), savedSelf(list0).size());
        else util::log("wardrobe: %s is clothes only: the%s makeup and tattoos on %s now stay", what.c_str(), outfitHasHair(list0) ? "" : " hair,", whoName());
        if (outfitHasHair(list0)) {
            std::string its;
            for (const metaped::Worn& x : savedHair(list0)) its += util::fmt(" %08X", x.item);
            util::log("wardrobe: %s has its own hair:%s", what.c_str(), its.empty() ? " none read when it was saved" : its.c_str());
        }
    }
    const std::vector<metaped::Worn> wasOn = everyPiece(persPed());  // 1.3.9: for the picks (picksAs)
    const double jobStart = util::now();
    // 0.11.0: a look from Wear Their Look comes off first, unless the outfit was saved in a look (wear:): then the
    // outfit's own look replaces it, with no fresh build.
    const bool hasLook = list.rfind("wear:", 0) == 0 || list.find(",wear:") != std::string::npos;
    if (wearlook::active() && !hasLook) wearlook::takeOff(nullptr, true);
    if (!reload()) return util::notify("Wardrobe unavailable: %s", i18n::tr(g_cWhy).c_str());
    int n = 0, lookIdx = -1;  // lookIdx (#40): the Character Look the outfit was saved in
    std::vector<uint32_t> want, live, wentOn, cameOff;
    std::vector<metaped::Worn> exact;  // 0.11.0: every piece it had, put back 1:1 at the end
    uint64_t wearModel = 0;
    int wearIdx = 0;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string h = util::trim(raw);
        if (exactToken(h, &exact)) continue;
        if (h.rfind("wear:", 0) == 0) {
            const std::vector<std::string> f = util::split(h.substr(5), ':');
            if (!f.empty()) wearModel = strtoull(f[0].c_str(), nullptr, 16);
            if (f.size() > 1) wearIdx = atoi(f[1].c_str());
            continue;
        }
        if (h.rfind("live:", 0) == 0) {
            if (uint32_t id = uint32_t(strtoul(h.c_str() + 5, nullptr, 16))) live.push_back(id);
        } else if (h.rfind("look:", 0) == 0) {
            lookIdx = atoi(h.c_str() + 5);
        } else if (uint32_t id = uint32_t(strtoul(h.c_str(), nullptr, 16))) {
            want.push_back(id);
        }
    }
    // A piece the wardrobe doesn't hold yet: asked for once (2 s) only when the outfit can't go on in one build; with
    // one build (0.11.0) it goes on as a live piece straight away, the way it went on when it was first worn.
    const bool oneBuild = lookIdx < 0 && !wearModel && metaped::canDress(nullptr);
    for (uint32_t id : want) {
        if (isBody(id) || owned(id) || !catalog(id)) continue;
        if (oneBuild || g_giveRefused.count(id) || !ensureOwned(id)) {
            if (!oneBuild) g_giveRefused.insert(id);
            live.push_back(id);
        }
    }
    reload();
    auto in = [](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    // Take off what the outfit doesn't have (a hat, glasses...), then put on what it does.
    const std::vector<Owned> before = g_c.items;
    for (const Owned& o : before) {
        if (!o.worn || isBody(o.item) || in(want, o.item) || !catalog(o.item)) continue;
        const uint64_t g[2] = {o.guid[0], o.guid[1]};
        equip(g_c.inv, g, false);
        cameOff.push_back(o.item);
        ++n;
        WAIT(0);
    }
    for (uint32_t id : want) {
        const Owned* o = owned(id);
        if (!o || o->worn || isBody(id)) continue;
        const uint64_t g[2] = {o->guid[0], o->guid[1]};
        equip(g_c.inv, g, true);
        wentOn.push_back(id);
        ++n;
        WAIT(0);
    }
    // #75: the wardrobe's build gives the game the wardrobe's pieces only, so every build drops the live-look pieces.
    // When the wardrobe already matches the outfit and the character shows it, there's nothing to build: no build,
    // nothing dropped, and pressing the same outfit again is a no-op instead of a gamble.
    const Ped sp = persPed();
    // 0.12.1: a body layer kept off in Body Layers isn't part of the outfit: not built, not put back 1:1, and not a
    // difference that makes "already in it" build again
    exact.erase(std::remove_if(exact.begin(), exact.end(), [&sp](const metaped::Worn& x) { return layerKeptOff(sp, x.item); }), exact.end());
    // 0.11.0: the whole outfit in one build of the game's (composeStory): the wardrobe's pieces, the ones it won't
    // hold, and every catalog piece of the 1:1 list (hair, colours, makeup). Already wearing it exactly: nothing to do.
    if (lookIdx < 0 && !wearModel && alive(sp) && metaped::canDress(nullptr)) {
        if (!exact.empty() && wentOn.empty() && cameOff.empty()) {
            std::vector<metaped::Worn> now = everyPiece(sp), diff;
            for (const metaped::Worn& x : exact)
                if (!isOnAs(sp, now, x)) diff.push_back(x);
            for (const metaped::Worn& x : now)
                if (std::none_of(exact.begin(), exact.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) diff.push_back(x);
            if (diff.empty()) {
                util::notify(i18n::tr("%s is already in %s").c_str(), shownLabel().c_str(), what.c_str());
                return ui::refresh();
            }
        }
        // With its 1:1 list the build is that list (what was on them when it was saved); a wardrobe flag left on for a
        // piece that wasn't showing then would put it on, only for the 1:1 pass to take it off again.
        std::vector<uint32_t> items;
        if (!exact.empty()) {
            for (const metaped::Worn& x : exact)
                if (!bodyPiece(x.item, x.cat)) {
                    items.push_back(x.item);
                    if (catalog(x.item) && !owned(x.item) && std::find(live.begin(), live.end(), x.item) == live.end()) live.push_back(x.item);
                }
        } else {
            items = want;
            for (uint32_t id : live) items.push_back(id);
        }
        // 0.12.1: a live piece outside the catalog goes on by hand after the build (composeStory), unless the 1:1 list
        // holds its key: then exactly() puts it on by that key below, as before (an Extra Pieces kit piece, whose
        // pack only the saved key knows).
        std::vector<uint32_t> byBuild;
        for (uint32_t id : live)
            if (catalog(id) || std::none_of(exact.begin(), exact.end(), [id](const metaped::Worn& x) { return x.item == id && x.keyAt >= 0; }))
                byBuild.push_back(id);
        const Composed c = composeStory(sp, items, byBuild, true);
        if (c.built) {
            std::vector<metaped::Worn> differ;
            const bool same = exact.empty() || exactly(sp, exact, whoLabel(), &differ);
            if (outfitHasSelf(list0)) selfOff(sp, savedSelf(list0), what), picksAs(sp, wasOn, savedSelf(list0), false, what);
            if (outfitHasHair(list0)) hairChangedNow();
            redrawHairColour(sp);  // 1.3.9: on after the hair, as after a Wardrobe pick (1.3.2): else it's worn but not drawn
            // 0.12.1: the engine's live pieces are the outfit's live ones that are on now (after the 1:1 pass too), so a
            // later change keeps them and Save Current As saves them as live: again
            if (alive(sp)) {
                std::vector<uint32_t> nowOn;
                for (const Piece& q : piecesOn(sp)) nowOn.push_back(q.item);
                std::vector<uint32_t>& mine = addedOn(sp);
                for (uint32_t id : live)
                    if (std::find(nowOn.begin(), nowOn.end(), id) != nowOn.end() && std::find(mine.begin(), mine.end(), id) == mine.end()) mine.push_back(id);
            }
            if (sp == game::me()) wearlook::chose(sp);  // the guard never takes these off as a look's
            // With a 1:1 list, what still differs after it is the answer (a piece the build left out may have gone on
            // in the 1:1 pass); without one, the pieces the build and the hands didn't get on.
            const size_t left = exact.empty() ? c.missing.size() : differ.size();
            util::log("wardrobe: %s into %s: %zu off, %zu on in the wardrobe; one build, %.1f s in all%s", whoName(), what.c_str(), cameOff.size(),
                      wentOn.size(), util::now() - jobStart, left ? util::fmt(", %zu piece%s not as saved", left, left == 1 ? "" : "s").c_str() : "");
            if (same && !left) util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), shownLabel().c_str(), what.c_str());
            else if (left)
                util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), shownLabel().c_str(), what.c_str(),
                             int(left), i18n::plural(left));
            else util::notify("%s: %s", shownLabel().c_str(), what.c_str());
            return ui::refresh();
        }
    }
    std::string shownWhy;
    const bool skipBuild = lookIdx < 0 && wentOn.empty() && cameOff.empty() && !g_keep && alive(sp) && lastLook(sp) < 0 &&
                           wardrobeShows(sp, &shownWhy);
    g_dressAt = 0;
    Look look = Look::Live;
    double builtAt = 0;  // when the game was last asked to dress the character (0: it wasn't)
    if (lookIdx >= 0) {
        // #40: an outfit saved in a Character Look: the look is the clothes (the wardrobe flags above are kept for
        // the next wardrobe change), then the live pieces go on over it. Already in it: nothing to put on again.
        // Not in the world: the wardrobe keeps its flags, but a look only exists on a ped, so it can't wait.
        if (!alive(sp)) look = Look::Failed, g_lookWhy = util::fmt(i18n::tr("%s isn't here to put the look on").c_str(), whoLabel().c_str());
        else if (!lookShowing(sp, lookIdx) || !wentOn.empty() || !cameOff.empty()) {
            clearStoryOutfit();
            if (lookOnPed(sp, whoLabel(), lookIdx, true)) builtAt = util::now(), ++n;
            else look = Look::Failed, g_lookWhy = util::fmt(i18n::tr("look %d didn't go on").c_str(), lookIdx);
        }
    } else if (!skipBuild) {
        look = finishLook(false, wentOn, cameOff);
        builtAt = look == Look::Respawned ? util::now() : g_dressAt;
    }
    const Ped spNow = look == Look::Respawned ? persPed() : sp;  // a respawn makes a new ped
    // The live look: the engine's pieces the outfit doesn't have off, the outfit's own on, and checked (#75): the
    // build lands asynchronously, so a piece read as "on" before it landed was dropped by it afterwards, and the old
    // count ("0 on the live look") read like success when nothing had been put back.
    LiveResult lr;
    const bool liveStep = (look == Look::Live || look == Look::Respawned) && alive(spNow);
    if (liveStep) {
        lr = dressStoryLive(spNow, live, whoLabel(), builtAt);
        n += lr.put + lr.off;
    }
    std::string missingList;
    for (uint32_t id : lr.missing) missingList += (missingList.empty() ? "" : ", ") + itemName(id);
    if (liveStep)
        util::log("wardrobe: %s into %s: %zu off, %zu on in the wardrobe%s; live look: %zu of %zu on (%d put on, %d taken off, %d round%s)%s%s",
                  whoName(), what.c_str(), cameOff.size(), wentOn.size(), skipBuild ? " (already showing: no build)" : "",
                  live.size() - lr.missing.size(), live.size(), lr.put, lr.off, lr.rounds, lr.rounds == 1 ? "" : "s",
                  lr.missing.empty() ? "" : ", MISSING: ", missingList.c_str());
    else
        util::log("wardrobe: %s into %s: %zu off, %zu on in the wardrobe; live look not checked (%zu piece%s): the character wasn't dressed",
                  whoName(), what.c_str(), cameOff.size(), wentOn.size(), live.size(), live.size() == 1 ? "" : "s");
    // 0.11.0: the look it was saved in (Wear Their Look), then every piece it had, 1:1.
    const Ped tp = persPed();
    if ((wearModel || !exact.empty()) && (look == Look::Live || look == Look::Respawned) && alive(tp)) {
        if (wearModel && !(wearlook::active() && wearlook::model() == wearModel && wearlook::look() == wearIdx)) {
            std::string why;
            if (wearlook::start(wearModel, wearIdx, &why) == 0) util::log("wardrobe: %s's look from the outfit didn't go on: %s", whoName(), why.c_str());
        }
        std::vector<metaped::Worn> differ;
        const bool same = exact.empty() || exactly(persPed(), exact, whoLabel(), &differ);
        if (outfitHasSelf(list0)) selfOff(persPed(), savedSelf(list0), what), picksAs(persPed(), wasOn, savedSelf(list0), false, what);
        if (!exact.empty()) redrawHairColour(persPed());  // 1.3.9
        if (outfitHasHair(list0)) hairChangedNow();
        if (persPed() == game::me()) wearlook::chose(game::me());  // the guard never takes these off as a look's
        if (same && !n && builtAt <= 0 && !wearModel) util::notify(i18n::tr("%s is already in %s").c_str(), shownLabel().c_str(), what.c_str());
        else if (same && n) util::notify(i18n::tr("%s: %s (%d item%s changed), exactly as saved").c_str(), shownLabel().c_str(), what.c_str(), n, i18n::plural(n));
        else if (same) util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), shownLabel().c_str(), what.c_str());
        else util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), shownLabel().c_str(),
                          what.c_str(), int(differ.size()), i18n::plural(differ.size()));
        ui::refresh();
        return;
    }
    if ((look == Look::Live || look == Look::Respawned) && persPed() == game::me())
        wearlook::chose(game::me());  // the guard never takes these off as a look's
    if (look == Look::NotHere) util::notify(i18n::tr("%s: %s saved in the wardrobe (%d item%s), worn the next time %s appears").c_str(), shownLabel().c_str(), what.c_str(), n,
                                            i18n::plural(n), shownLabel().c_str());
    else if (look == Look::Failed) util::notify(i18n::tr("%s: %s saved in the wardrobe (%d), but it couldn't be shown: %s").c_str(), shownLabel().c_str(), what.c_str(), n, i18n::tr(g_lookWhy).c_str());
    else if (!lr.missing.empty())
        util::notify(i18n::tr("%s: %s is on except %s (the game wouldn't keep it on). Select the outfit again to retry").c_str(), shownLabel().c_str(),
                     what.c_str(), missingList.c_str());
    else if (!n && builtAt <= 0) util::notify(i18n::tr("%s is already in %s").c_str(), shownLabel().c_str(), what.c_str());
    else if (!n) util::notify("%s: %s", shownLabel().c_str(), what.c_str());  // dressed again in it (after Take Off Everything, say)
    else util::notify("%s: %s (%d item%s changed)", shownLabel().c_str(), what.c_str(), n, i18n::plural(n));
    ui::refresh();
}
// ---- Wearing Now's Off rows and the clothes from before Take Off Everything (0.14.0, from MaximiliumM's pull request #83) ----
// #83 found two holes, both still there in 0.13.5:
//  - Wearing Now dropped a piece from its list once it was taken off, so putting it back meant finding it again under
//    Clothing. A piece switched off there now stays on its row as Off (the rows are in name order, so nothing moves and the
//    cursor stays on it), and selecting it puts that same piece back on.
//  - Put Clothes Back dressed Jason or Lucia from the wardrobe's worn flags, which don't hold everything the game has on
//    them (a story outfit's clothes, pieces with no catalog entry: on #83's save Lucia had 9 pieces on and got 2 back).
//    0.12.0 brought back the game's own accessories and hair, but no clothing the wardrobe doesn't list, and only until the
//    game was restarted or a piece changed in between. Take Off Everything now keeps every piece the way Save Current As
//    does (storySaveList: the wardrobe's, the engine's, and every piece 1:1 with its key), and Put Clothes Back wears that
//    with the outfit job (wearOutfit), so what came off comes back, after a restart too. After Take Off Everything,
//    Wearing Now lists those pieces Off as well, to put back one at a time.
// Kept per character in outfits.ini (jason_wearing_off / lucia_wearing_off: =item:category[:key] tokens; jason_undressed /
// lucia_undressed: an outfit list) and cached here, so Wearing Now, rebuilt within a second of any change, reads no file.
// Forgotten once the character is dressed again (an outfit, Put Clothes Back, Restore Story Outfit) or every piece is back
// on. Changes from #83: the saved-outfit list and its 1:1 pass instead of a dressing of its own (keyless pieces included);
// a piece is listed Off only once it is off (a job after the take-off checks; #83 listed it when the job ended, even when
// the game kept it on); Take Off Everything after putting some pieces back keeps the first set; the Off rows wait while a
// Wear Their Look look is on (it keeps its own pieces); Take Off Everything and Put Clothes Back stay two rows (Put Clothes
// Back also resets a look and dresses from the wardrobe, which one row would hide while dressed).
struct Dressing {
    bool loaded = false;
    std::vector<metaped::Worn> off;  // switched off in Wearing Now
    std::string undressed;           // the outfit list from just before Take Off Everything ("": none kept)
    std::vector<metaped::Worn> set;  // its pieces, 1:1
};
Dressing g_dressing[3];  // 1 Jason, 2 Lucia
int leadIndex(const std::string& who) { return who == "Jason" ? 1 : who == "Lucia" ? 2 : 0; }
std::string dressingKey(int i, const char* what) { return std::string(i == 1 ? "jason_" : "lucia_") + what; }
std::vector<metaped::Worn> exactPieces(const std::string& list) {
    std::vector<metaped::Worn> v;
    for (const std::string& t : util::split(list, ',')) exactToken(util::trim(t), &v);
    return v;
}
Dressing& dressing(int i) {
    Dressing& d = g_dressing[i];
    if (!d.loaded && i) {
        util::Ini ini;
        ini.load(outfitsPath());
        d.off = exactPieces(ini.get(dressingKey(i, "wearing_off")));
        d.undressed = ini.get(dressingKey(i, "undressed"));
        d.set = exactPieces(d.undressed);
        d.loaded = true;
    }
    return d;
}
void saveDressing(int i) {
    const Dressing& d = dressing(i);
    util::Ini ini;
    ini.load(outfitsPath());
    std::string off = exactTokens(d.off);
    if (!off.empty() && off[0] == ',') off.erase(0, 1);
    ini.set(dressingKey(i, "wearing_off"), off);  // empty: saveOutfits leaves the key out
    ini.set(dressingKey(i, "undressed"), d.undressed);
    saveOutfits(ini);
}
void forgetDressing(const std::string& who) {
    const int i = leadIndex(who);
    if (!i) return;
    Dressing& d = dressing(i);
    if (d.off.empty() && d.undressed.empty()) return;
    d.off.clear();
    d.undressed.clear();
    d.set.clear();
    saveDressing(i);
}
// What Take Off Everything takes off: clothing and accessories (never hair, the body, or a layer kept off in Body Layers).
bool strippedPiece(const Ped& p, const metaped::Worn& x) {
    return clothing(x.item, x.cat) && !layerKeptOff(p, x.item);
}
// The kept set's pieces that aren't on p (onNow: the items on p now).
std::vector<metaped::Worn> setMissing(const Ped& p, const Dressing& d, const std::vector<uint32_t>& onNow) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : d.set)
        if (strippedPiece(p, x) && std::find(onNow.begin(), onNow.end(), x.item) == onNow.end()) out.push_back(x);
    return out;
}
std::string pieceList(const std::vector<metaped::Worn>& v);
// The items on p now. False: they couldn't be read, and nothing is decided from what's on them.
bool itemsOnNow(const Ped& p, std::vector<uint32_t>* out) {
    std::vector<metaped::Worn> w;
    if (!alive(p) || !metaped::worn(p, &w, nullptr)) return false;
    for (const metaped::Worn& x : w)
        if (x.item) out->push_back(x.item);
    return true;
}
std::vector<uint32_t> itemsOf(const std::vector<metaped::Worn>& v) {
    std::vector<uint32_t> out;
    for (const metaped::Worn& x : v) out.push_back(x.item);
    return out;
}
void rememberOriginal() {
    // 0.12.0 (#149): never a look from Wear Their Look, a model, or a lead with no head or body as "Original Outfit"
    if (wearlook::active() || game::transformed() || failsafe::health(storyPed(), whoMale()) == 0) return;
    util::Ini ini;
    ini.load(outfitsPath());
    const std::string k = util::fmt("%s_original", whoMale() ? "jason" : "lucia");
    if (ini.get(k).empty() && g_cOk) {
        ini.set(k, storySaveList());  // 0.12.0: every piece, 1:1, as Save Current As (the wardrobe's list alone lost the game's own pieces)
        saveOutfits(ini);
    }
}

// The equip native only flips the worn flag. A story outfit (prison jumpsuit and the like) keeps the
// old mesh until the character is spawned again, so every change clears that override and rebuilds.
constexpr uint64_t kGetOutfit = 0x8213FCAC2369AA2Bull;
constexpr uint64_t kSetOutfit = 0x12E2F421D207632Dull;
uint32_t charHash() { return whoMale() ? kJason : kLucia; }
uint32_t storyOutfit() { return uint32_t(vh::invoke<int>(kGetOutfit, charHash())); }
std::string storyKey() { return util::fmt("%s_story", whoMale() ? "jason" : "lucia"); }
int g_noRecord = 0;  // taking a look off: what the game holds then is the outfit it made for the look, not a story outfit
void clearStoryOutfit() {
    const uint32_t cur = storyOutfit();
    if (!cur) return;
    util::Ini ini;
    ini.load(outfitsPath());
    // Kept for Restore Story Outfit only when it can be a story outfit: never while a look from Wear Their Look is on or
    // coming off (in game, 2026-12-11: 51181400, the outfit the game made for the look, came back after every build;
    // kept as "the story outfit", Restore Story Outfit would have put the look back on).
    // 0.12.1: and never an item the engine gave (the give left it there: it's a piece, not a story outfit)
    if (ini.get(storyKey()).empty() && !g_noRecord && !wearlook::anyOn() && !g_given.count(cur)) {
        ini.set(storyKey(), util::fmt("%08X", cur));
        saveOutfits(ini);
    }
    vh::invoke<void>(kSetOutfit, charHash(), 0u);
    util::log("wardrobe: %s's outfit override %08X cleared (Restore Story Outfit puts it back)", whoName(), cur);
}
bool ensureOwned(uint32_t id) {
    if (owned(id)) return true;
    std::string why;
    g_given.insert(id);
    const bool ok = vspawn::giveItem(storyPed(), id, 1, &why);
    for (int i = 0; i < 20; ++i) {
        WAIT(i ? 50 : 0);
        reload();
        if (owned(id)) return true;
    }
    util::log("wardrobe: give %08X -> %d %s", id, ok ? 1 : 0, why.c_str());
    // 1.3.2: the give answers "status 5" and drops a piece the game sells in no shop (Nate's Add to Wardrobe: 3 of 5
    // kept) and every makeup piece; booked as a shop books a purchase (purchase.cpp), the game keeps it. After the give,
    // not before: a shop piece booked this way first was refused by the give after it (the engine's notes, 20 Dec).
    int kept = 0, refused = 0;
    const int r = wallet::addItems(storyPed(), &id, 1, &kept, &refused);
    if (r == 0 && kept > 0)
        for (int i = 0; i < 20; ++i) {
            WAIT(i ? 50 : 0);
            reload();
            if (owned(id)) {
                util::log("wardrobe: %08X booked as a purchase", id);
                return true;
            }
        }
    util::log("wardrobe: %08X: purchase answered %d (%d booked, %d no slot): not in the wardrobe", id, r, kept, refused);
    return false;
}
bool waitWorn(uint32_t id, bool on) {
    for (int i = 0; i < 30; ++i) {
        WAIT(50);
        reload();
        const Owned* n = owned(id);
        if (on ? (n && n->worn) : (!n || !n->worn)) return true;
    }
    const Owned* n = owned(id);
    return on ? (n && n->worn) : (!n || !n->worn);
}
// Where a piece sits on the body. A new piece replaces every worn piece that shares a place with it (a dress the top
// and the pants, a hoodie the T-shirt, pants the shorts or the skirt), not only the one from its own menu category:
// in game a dress went on under the tank top and pants that stayed worn, 2026-12-07. Layers keep their own place
// (a jacket or vest over a top, socks in shoes); a bra or bikini top replaces the top so it shows, a top goes over a
// bra. Hair and body pieces replace their own category.
enum : uint32_t { kTop = 1, kLegs = 2, kOuter = 4, kVest = 8, kBra = 16, kFeet = 32, kSocks = 64, kHead = 128 };
struct Places { uint32_t places, replaces; };  // where it sits; what it takes the place of (a bra top shows: the top goes)
Places placesOfKind(const std::string& kind) {
    static const struct { const char* cat; uint32_t places, replaces; } kPlaces[] = {
        {"T-Shirts & Tops", kTop, kTop}, {"Shirts", kTop, kTop}, {"Sweatshirts", kTop, kTop}, {"Hoodies", kTop, kTop},
        {"Jackets & Coats", kOuter, kOuter}, {"Vests & Gilets", kVest, kVest}, {"Bras & Bikini Tops", kBra, kBra | kTop},
        {"Bodysuits & Swimsuits", kTop | kLegs | kBra, kTop | kLegs | kBra}, {"Dresses & Jumpsuits", kTop | kLegs, kTop | kLegs},
        {"Coveralls & Unitards", kTop | kLegs, kTop | kLegs}, {"Outfits & Uniforms", kTop | kLegs | kOuter | kVest, kTop | kLegs | kOuter | kVest},
        {"Pants", kLegs, kLegs}, {"Shorts", kLegs, kLegs}, {"Skirts", kLegs, kLegs}, {"Bikini Bottoms & Leggings", kLegs, kLegs},
        {"Leggings", kLegs, kLegs}, {"Shoes", kFeet, kFeet}, {"Socks", kSocks, kSocks}, {"Hats & Caps", kHead, kHead},
        {"Helmets", kHead, kHead},
    };
    for (const auto& k : kPlaces)
        if (kind == k.cat) return {k.places, k.replaces};
    return {0, 0};
}
Places placesOf(uint32_t item) {
    const CatItem* c = catalog(item);
    return c ? placesOfKind(kCats[c->parts].name) : Places{0, 0};
}
// Worker fiber: take off (in the wardrobe) every worn piece the new one replaces. What came off.
std::vector<uint32_t> unequipReplaced(uint32_t item) {
    std::vector<uint32_t> off;
    const CatItem* ci = catalog(item);
    if (!ci) return off;
    const uint32_t replaces = placesOf(item).replaces;
    const std::vector<Owned> before = g_c.items;
    for (const Owned& o : before) {
        if (!o.worn || o.item == item || isBody(o.item)) continue;  // a new "Other" piece never takes the body off
        const CatItem* c = catalog(o.item);
        if (!c || (c->parts != ci->parts && !(replaces & placesOf(o.item).places))) continue;
        const uint64_t g[2] = {o.guid[0], o.guid[1]};
        equip(g_c.inv, g, false);
        off.push_back(o.item);
        WAIT(0);
    }
    return off;
}
// ---- Changing a piece (0.9.2). Every change used to respawn the story character (game::rebuildStoryCharacter): the
// game puts a respawned story character where it keeps them (from chapter 2 on, the safe house), control and the camera
// went there, and the respawned character could come back in a default outfit. Nothing is respawned now:
// - The wardrobe's worn flags change as before (the game dresses the character from them later too).
// - What came off is taken off the live character through the game's MetaPed removal (as Take Off Everything), by the
//   categories its wardrobe category uses (kParts).
// - What went on is put on by the game's own dressing: metaped::dress builds the character's look from its inventory
//   and wardrobe in place, the way the game dresses peds (0x0384FA70), with the game's completion code.
// Tried in game first and dropped (2026-12-07): the script call _0x445E49C55E96BD9E (only fills a look inventory), the
// revive re-dress 0x01CF4740 (only puts headphones back), and the respawn with control after the move (the game kept
// the character in the safe house).
// What each wardrobe category takes off: the game's MetaPed categories (each with its alt / proxy version).
struct CatParts { const char* cat; const char* parts; };
const CatParts kParts[] = {
    {"T-Shirts & Tops", "tshirts tanktops"}, {"Shirts", "shirts"}, {"Sweatshirts", "sweatshirts"}, {"Hoodies", "hoodies sweatshirts"},
    {"Jackets & Coats", "jackets coats"}, {"Vests & Gilets", "vests gilets"}, {"Bras & Bikini Tops", "bras"},
    {"Bodysuits & Swimsuits", "swimsuit lingerie"}, {"Dresses & Jumpsuits", "dress"}, {"Coveralls & Unitards", "costume cycling"},
    {"Pants", "pants"}, {"Shorts", "shorts cycling"}, {"Skirts", "skirts"}, {"Bikini Bottoms & Leggings", "undies"}, {"Leggings", "pants cycling"},
    {"Shoes", "shoes boots"}, {"Socks", "socks"}, {"Hats & Caps", "hats"}, {"Helmets", "helmets"}, {"Masks", "masks bandanas"},
    {"Glasses", "shades goggles"}, {"Headphones & Earbuds", "headphones"}, {"Necklaces & Chains", "necklaces neckwear"},
    {"Watches", "watches"}, {"Bracelets", "bracelets"}, {"Rings", "rings"}, {"Gloves", "gloves"},
    {"Bags", "backpacks handbags dufflebags bagstraps slings"}, {"Body Armor", "armortorso armorarm armorleg"},
    {"Piercings & Earrings", "piercings"},
};
std::vector<uint32_t> partsOf(uint32_t item) {
    std::vector<uint32_t> v;
    const CatItem* ci = catalog(item);
    if (!ci) return v;
    for (const CatParts& c : kParts) {
        if (strcmp(c.cat, kCats[ci->parts].name) != 0) continue;
        for (const std::string& n : util::split(c.parts, ' '))
            for (const char* pre : {"", "alt", "proxy"}) v.push_back(util::joaat((pre + n).c_str()));
    }
    return v;
}
bool isClothing(uint32_t item) {
    const CatItem* c = catalog(item);
    return c && kCats[c->parts].group == 0 && std::string(kCats[c->parts].name) != "Other";
}
// Worker fiber: take these pieces off the live character (their categories that are on it). The categories taken off;
// *missed: a piece none of whose categories was on the character.
std::vector<uint32_t> takeOffLive(const Ped& p, const std::vector<uint32_t>& items, bool* missed) {
    std::vector<uint32_t> on, present;
    std::string why;
    *missed = false;
    if (items.empty()) return present;
    if (!metaped::read(p, &on, &why)) {
        *missed = true;
        return present;
    }
    for (uint32_t it : items) {
        bool found = false;
        for (uint32_t x : partsOf(it)) {
            if (std::find(on.begin(), on.end(), x) == on.end()) continue;
            found = true;
            if (std::find(present.begin(), present.end(), x) == present.end()) present.push_back(x);
        }
        *missed |= !found;
    }
    if (present.empty() || !metaped::remove(p, present, &why)) return {};
    for (int i = 0; i < 6; ++i) {  // gone within a few frames; told again if the game puts it back
        WAIT(i ? 150 : 0);
        if (!metaped::read(p, &on, &why)) break;
        std::vector<uint32_t> back;
        for (uint32_t x : present) if (std::find(on.begin(), on.end(), x) != on.end()) back.push_back(x);
        if (back.empty()) break;
        if (i == 3) metaped::remove(p, back, nullptr);
    }
    util::log("wardrobe: took off in place [%s]", metaped::list(present).c_str());
    return present;
}
// 1.3.9 (Nate: "takes around 30 ish seconds to sort itself out"; his log, 22:11:16 to 22:11:20: four pieces, a second
// each: its files asked for only when its turn came, then 0.6 s of watching the look hold still). While a save goes on
// (loadingSave): every piece is asked for at the start, a piece counts as on (or off) as soon as the game lists it so, and
// the look is built once, at the end, by the save's own job.
bool g_savingOn = false;
bool listed(const Ped& p, uint32_t item, bool on) {
    for (int i = 0; i < 12; ++i) {
        std::vector<metaped::Worn> now;
        if (metaped::worn(p, &now, nullptr) && !now.empty() &&
            std::any_of(now.begin(), now.end(), [item](const metaped::Worn& x) { return x.item == item; }) == on)
            return true;
        WAIT(i < 4 ? 0 : 50);
        if (!game::exists(p)) return false;
    }
    return false;
}
// Worker fiber: wait for an asynchronous look change to land, then hold still for 0.4 s. At most ~3 s.
// 2.0.0 beta 16: Solace Clothing Studio's live view on a ped of your own (studioTry). Nate, 28 Dec, on beta 15: "they dont load instantly like
// they do on jason and lucia". Most of a piece's 0.7 s was this very wait for the look to hold still, 0.6 s of it, after the piece was on
// already. There the first change is enough, and what's loading is looked at every frame instead of ten times a second.
bool g_viewLive = false;
std::function<bool()> g_viewLeft;  // the row is left again: what was still loading isn't wanted any more
struct LiveView {
    const bool was = g_viewLive;
    explicit LiveView(std::function<bool()> left) { g_viewLive = true, g_viewLeft = std::move(left); }
    ~LiveView() { g_viewLive = was, g_viewLeft = nullptr; }
};
bool settle(const Ped& p, const std::vector<metaped::Component>& from, std::vector<metaped::Component>* now) {
    bool changed = false;
    if (g_viewLive) {
        *now = from;
        for (const double t0 = util::now(); !changed && util::now() - t0 < 1.0;) {
            WAIT(0);
            if (!game::exists(p) || !metaped::look(p, now, nullptr)) return changed;
            changed = metaped::differs(from, *now);
        }
        return changed;
    }
    int still = 0;
    std::vector<metaped::Component> last = from;
    *now = from;
    for (int i = 0; i < 15 && still < 2; ++i) {
        WAIT(200);
        if (!game::exists(p) || !metaped::look(p, now, nullptr)) return changed;
        if (metaped::differs(from, *now)) changed = true;
        still = changed && !metaped::differs(last, *now) ? still + 1 : 0;
        last = *now;
    }
    return changed;
}
// Worker fiber: make the character match the wardrobe. wentOn / cameOff: the pieces whose worn flag just changed
// (both empty: dress from the wardrobe as it is, for Put Clothes Back). keepStory: a mission outfit they have on stays.
Look finishLook(bool keepStory, const std::vector<uint32_t>& wentOn, const std::vector<uint32_t>& cameOff) {
    const uint32_t mission = keepStory ? storyOutfit() : 0;
    if (!mission) clearStoryOutfit();  // a mission outfit would win over the wardrobe the next time the game dresses them
    if (!reload()) return Look::Failed;
    if (g_keep) return Look::Saved;  // Stay Undressed is on: the wardrobe changes, the character stays undressed
    // The story character's own ped: storyPed() falls back to you for reading a wardrobe, but Lucia's clothes must
    // never be put on Jason. Not in the world: the game dresses them from the wardrobe when they next appear.
    const Ped p = persPed();
    if (!game::exists(p)) return Look::NotHere;
    std::string why;
    if (!metaped::supported(&why)) {
        // Another game build: the old respawn is all there is.
        util::log("wardrobe: no live dressing (%s): respawning", why.c_str());
        const bool built = game::rebuildStoryCharacter(charHash());
        reload();
        return built ? Look::Respawned : Look::Failed;
    }
    bool missed = false;
    takeOffLive(p, cameOff, &missed);
    bool clothesOn = false;
    for (uint32_t it : wentOn) clothesOn |= isClothing(it);
    if (wentOn.empty() && !cameOff.empty() && !missed) return Look::Live;  // taken off in place: done
    // Otherwise the game dresses the character in the wardrobe as it is now. A piece that came off but wasn't found by
    // its wardrobe category (bike shorts can be in another one) is gone from that list, and the clothes come off first
    // so it can't stay, whether the game adds the new look or replaces the old.
    bool stripFirst = false;
    if (missed) {
        for (uint32_t it : cameOff) stripFirst |= isClothing(it);
        util::log("wardrobe: a piece that came off wasn't found on the character by category: dressing from the wardrobe%s",
                  stripFirst ? ", clothes off first" : "");
    }
    // The game is given the pieces to put on, all in one look: everything the wardrobe says is worn (the new piece
    // too, even if its worn flag didn't take), so the result is the wardrobe whether the game adds the look to the
    // character or replaces it. Given no pieces, it dresses the character in its own record of the look, not the
    // wardrobe (in game the old top came straight back, 2026-12-07).
    std::vector<uint32_t> pieces = wentOn;
    for (const Owned& o : g_c.items)
        if (o.worn && !isBody(o.item) && std::find(pieces.begin(), pieces.end(), o.item) == pieces.end() &&
            std::find(cameOff.begin(), cameOff.end(), o.item) == cameOff.end())
            pieces.push_back(o.item);
    std::vector<metaped::Component> before, after;
    g_lookWhy.clear();
    if (!metaped::look(p, &before, &why)) {
        g_lookWhy = why;
        return Look::Failed;
    }
    if (stripFirst) {
        const metaped::StripResult strip = metaped::plan(metaped::cats(before), true);
        if (!strip.requested.empty() && !metaped::remove(p, strip.requested, &why)) {
            g_lookWhy = why;
            return Look::Failed;
        }
        WAIT(0);
    }
    if (pieces.empty()) {  // nothing else is worn: the clothes are off, and that's the wardrobe
        if (stripFirst) return Look::Live;
        g_lookWhy = "nothing is worn in the wardrobe";
        return Look::Failed;
    }
    if (!metaped::dress(p, pieces, &why)) {
        util::log("wardrobe: dress %s: %s", whoName(), why.c_str());
        g_lookWhy = why;
        return Look::Failed;
    }
    g_dressAt = util::now();
    lookReplaced(p);  // a Character Look the engine put on is gone under the wardrobe's look (#40: not saved with an outfit)
    const bool changed = settle(p, before, &after);
    const int clothes = metaped::clothing(metaped::cats(after));
    // New clothing has to show, and a piece that came off has to go; Put Clothes Back has to leave clothing on. A hair
    // or body piece going on can't be checked from the look.
    const bool putBack = wentOn.empty() && cameOff.empty();
    const bool ok = clothesOn || (wentOn.empty() && stripFirst) ? changed : putBack ? (changed || clothes > 0) : true;
    util::log("wardrobe: dress %s in place: %zu piece%s, %zu on, %zu off, clothing %d -> %d, %s, %s", whoName(), pieces.size(),
              pieces.size() == 1 ? "" : "s", wentOn.size(), cameOff.size(), metaped::clothing(metaped::cats(before)), clothes,
              changed ? "changed" : "unchanged", ok ? "ok" : "FAILED");
    if (!ok) {
        g_lookWhy = "the game's dressing changed nothing";
        return Look::Failed;
    }
    return Look::Live;
}
// on: put it on, adding it to the wardrobe first when it isn't owned yet. Worker fiber.
// 0.10.0: a piece the game won't add to Jason's or Lucia's wardrobe (VI_GIVE_ITEM_TO_PED_ASYNC reports done, and the
// piece never arrives: seen in game for most unowned pieces) goes on their live look instead, the way it goes on any
// ped (below). It isn't in the wardrobe, so a wardrobe change, a safe house or a respawn dresses them without it.
void storyLiveOff(uint32_t item, uint32_t cat, std::string name, bool orOn = false);   // posts a job

// 0.13.1 (in game, 16 Dec: hoodies over Sexyy Red's look left parts of her body invisible): a look's body pieces are built for
// the look's own clothes; the game hides the body under clothes when it builds a look, not when a piece is added to it or
// taken off. So a change to a look's clothes (a piece that covers the body) has the look built again as a whole afterwards
// (wearlook::bake); accessories and hair need no build.
bool anyCovers(const std::vector<uint32_t>& cats) {
    return std::any_of(cats.begin(), cats.end(), [](uint32_t c) { return metaped::covers(c); });
}
bool (*g_liveWhen)() = nullptr;
std::vector<metaped::Worn> g_lookStripped;  // OBM 1.2.0: what Take Off Everything took off a look (Put Clothes Back)
Ped g_lookStrippedPed;
// The Wardrobe's own way: the piece in Jason's or Lucia's wardrobe, and the look built from it (worker fiber).
uint32_t g_lastHairstyle[2] = {0, 0};  // 1.3.8: the last hairstyle that went on the wardrobe's way (0 Lucia, 1 Jason)
void setPieceByWardrobeInner(uint32_t id, std::string name, bool on);
bool wearsPiece(const std::vector<metaped::Worn>& on, uint32_t item);
int wearKeys(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing);
// 1.3.8 (Nate: "i applied some makeup and my outfit completely reset"; his log: makeup given, then "dress Lucia in place:
// clothing 0 -> 2", the clothes Take Off Everything had taken off back on): the wardrobe's way dresses the character again
// from the outfit the game keeps. For anything that isn't clothing (makeup, a hairstyle, a colour), what was on before is
// kept exactly: pieces it brought back come off, pieces it dropped go back on by their keys. Only the new piece's own
// places change.
extern std::map<uint32_t, std::vector<uint32_t>> g_kitOf;  // below
// 1.3.9: the brows, lashes, body hair and skin details put on from the lists, per lead, with their own piece each took the place
// of. picks.ini: `<model key>.<item> = <category> <own item> <own category> <key lo> <key hi> <key gender> <keyed>`.
bool storyPedNow(const Ped& p);  // below
struct SkinPick { uint64_t model; uint32_t item, cat; metaped::Worn was; };
std::vector<SkinPick> g_skinPicks;
std::wstring picksPath() { return util::stateDir() + L"picks.ini"; }
void savePicks() {
    util::Ini ini;
    for (const SkinPick& k : g_skinPicks)
        ini.set(util::fmt("%016llX.%08X", (unsigned long long)k.model, k.item),
                util::fmt("%08X %08X %08X %016llX %08X %d %d", k.cat, k.was.item, k.was.cat, (unsigned long long)k.was.key.lo, k.was.key.hi, k.was.key.gender, k.was.keyAt >= 0 ? 1 : 0));
    if (!ini.save(picksPath(), "# Outfit & Body Manager: brows, lashes, body hair and skin details picked for Lucia and Jason, and their own in that place\n"))
        util::log("wardrobe: couldn't write picks.ini");
}
void loadPicks() {
    static bool read = false;
    if (read) return;
    read = true;
    util::Ini ini;
    if (!ini.load(picksPath())) return;
    for (const auto& [k, v] : ini.kv) {
        unsigned long long model = 0, lo = 0;
        unsigned item = 0, cat = 0, was = 0, wasCat = 0, hi = 0;
        int gender = -1, keyed = 0;
        if (sscanf(k.c_str(), "%16llx.%8x", &model, &item) != 2 || !model || !item) continue;
        if (sscanf(v.c_str(), "%x %x %x %llx %x %d %d", &cat, &was, &wasCat, &lo, &hi, &gender, &keyed) != 7) continue;
        SkinPick p{model, item, cat, {}};
        p.was.item = was, p.was.cat = wasCat, p.was.key.lo = lo, p.was.key.hi = hi, p.was.key.gender = gender, p.was.keyAt = keyed ? 0 : -1;
        g_skinPicks.push_back(p);
    }
}
std::string bareCategory(uint32_t cat);
void forgetLayer(uint64_t model, uint32_t item);
void saveLayers();
SkinPick* pickOf(uint64_t model, uint32_t item) {
    loadPicks();
    for (SkinPick& k : g_skinPicks) if (k.model == model && k.item == item) return &k;
    return nullptr;
}
// Worker: id went on p: remembered, with their own piece it took the place of (`before`: what was on).
void notePick(const Ped& p, uint32_t id, const std::vector<metaped::Worn>& before) {
    if (!pickList(id) || !alive(p) || p != game::me() || !storyPedNow(p)) return;
    const std::vector<metaped::Worn> now = everyPiece(p);
    const auto it = std::find_if(now.begin(), now.end(), [id](const metaped::Worn& x) { return x.item == id; });
    if (it == now.end()) return;
    const uint64_t m = game::modelOf(p);
    const std::string place = bareCategory(it->cat);
    SkinPick k{m, id, it->cat, {}};
    if (const SkinPick* again = pickOf(m, id)) k.was = again->was;  // the same one again
    else
        for (const metaped::Worn& y : before) {
            if (!y.item || y.item == id || bareCategory(y.cat) != place) continue;
            const SkinPick* old = pickOf(m, y.item);
            k.was = old ? old->was : y;
            if (!old && (y.keyAt < 0 || !y.key.lo)) k.was.keyAt = metaped::pieceKey(p, y.item, &k.was.key, nullptr) ? 0 : -1;
            break;
        }
    g_skinPicks.erase(std::remove_if(g_skinPicks.begin(), g_skinPicks.end(), [&](const SkinPick& o) { return o.model == m && (o.item == id || bareCategory(o.cat) == place); }), g_skinPicks.end());
    g_skinPicks.push_back(k);
    savePicks();
    if (layerKeptOff(p, id)) forgetLayer(m, id), saveLayers();
    util::log("wardrobe: %s (%08X, %s) picked; their own there: %08X", itemName(id).c_str(), id, metaped::name(it->cat).c_str(), k.was.item);
}
// Worker: id came off p: forgotten, and with back their own piece goes on again if its place is empty.
void unpick(const Ped& p, uint32_t id, bool back) {
    if (!alive(p)) return;
    SkinPick* k = pickOf(game::modelOf(p), id);
    if (!k) return;
    const SkinPick was = *k;
    g_skinPicks.erase(g_skinPicks.begin() + (k - g_skinPicks.data()));
    savePicks();
    if (!back || !was.was.item || was.was.keyAt < 0 || !was.was.key.lo || layerKeptOff(p, was.was.item)) return;
    const std::string place = bareCategory(was.cat);
    for (const metaped::Worn& x : everyPiece(p)) if (x.item && x.item != id && bareCategory(x.cat) == place) return;
    const bool on = wearKeys(p, {was.was.key}, nullptr) > 0;
    if (on && wearlook::lookOn(p)) wearlook::pieceOn(p, was.was);
    util::log("wardrobe: their own %08X (%s) %s", was.was.item, metaped::name(was.was.cat).c_str(), on ? "back on" : "didn't go back on");
}
// 1.3.9: hair, colours, makeup and tattoos of the game's people (kExtraPerson) put on here. The game's wardrobe doesn't know them,
// so a look it builds leaves them out: a shirt picked after a tattoo would have taken the tattoo off.
std::vector<metaped::Worn> peoplesOn(const Ped& p) {
    std::vector<metaped::Worn> v;
    if (!alive(p)) return v;
    const std::vector<uint32_t> mine = addedOn(p);
    for (const metaped::Worn& x : everyPiece(p))
        if (personPiece(x.item) && std::find(mine.begin(), mine.end(), x.item) != mine.end()) v.push_back(x);
    return v;
}
// Worker: the ones from before (`were`) that went, back on by their keys, but not in the place of the piece just picked (id).
int peoplesBack(const std::vector<metaped::Worn>& were, uint32_t id, bool on, const std::string& name) {
    const Ped p = game::me();
    if (were.empty() || !alive(p)) return 0;
    while (g_dressAt > 0 && util::now() - g_dressAt < 2.5 && alive(p)) WAIT(100);  // the build has landed (kBuildLands)
    const std::vector<metaped::Worn> now = everyPiece(p);
    const std::string list = on ? listName(id) : "";
    const auto kit = g_kitOf.find(id);
    std::vector<metaped::PieceKey> keys;
    std::vector<uint32_t> items;
    for (const metaped::Worn& x : were) {
        if (wearsPiece(now, x.item) || x.keyAt < 0 || !x.key.lo || (!on && x.item == id)) continue;
        if (!list.empty() && list == listName(x.item) && list != "Makeup" && list != "Tattoos") continue;  // another hairstyle, beard or colour
        if (on && std::any_of(now.begin(), now.end(), [&](const metaped::Worn& y) {
                return y.cat == x.cat && (y.item == id || (kit != g_kitOf.end() && std::find(kit->second.begin(), kit->second.end(), y.item) != kit->second.end())); }))
            continue;
        keys.push_back(x.key), items.push_back(x.item);
    }
    if (keys.empty()) return 0;
    const int back = wearKeys(p, keys, nullptr);
    std::vector<uint32_t>& mine = addedOn(p);
    for (uint32_t it : items) if (std::find(mine.begin(), mine.end(), it) == mine.end()) mine.push_back(it);
    if (std::any_of(items.begin(), items.end(), [](uint32_t it) { const std::string n = listName(it); return n != "Makeup" && n != "Tattoos"; })) redrawHairColour(p);
    util::log("wardrobe: %s: %d of %zu pieces of the game's people that the wardrobe's build left out put back", name.c_str(), back, keys.size());
    return back;
}
void setPieceByWardrobeKept(uint32_t id, const std::string& name, bool on);
void setPieceByWardrobe(uint32_t id, std::string name, bool on) {
    const std::vector<metaped::Worn> were = peoplesOn(game::me());
    if (!were.empty()) g_dressAt = 0;
    setPieceByWardrobeKept(id, name, on);
    peoplesBack(were, id, on, name);
}
void setPieceByWardrobeKept(uint32_t id, const std::string& name, bool on) {
    const Ped me0 = game::me();
    const bool keep = on && catalog(id) && !isClothing(id) && game::exists(me0);
    const std::vector<metaped::Worn> before = keep ? everyPiece(me0) : std::vector<metaped::Worn>{};
    setPieceByWardrobeInner(id, name, on);
    if (!keep) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    const std::vector<metaped::Worn> after = everyPiece(me);
    std::vector<uint32_t> newCats;  // the places the new piece (or its kit's parts) took
    for (const metaped::Worn& x : after)
        if (x.item && !wearsPiece(before, x.item) && (x.item == id || std::find(newCats.begin(), newCats.end(), x.cat) == newCats.end()) &&
            !(metaped::listable(x.cat) && !metaped::hair(x.cat)))
            newCats.push_back(x.cat);
    int off = 0, back = 0;
    for (const metaped::Worn& x : after)  // brought back by the dressing: clothes and accessories that weren't on
        if (x.item && !wearsPiece(before, x.item) && clothing(x.item, x.cat)) {
            metaped::removeItem(me, x.item, nullptr);
            ++off;
        }
    std::vector<metaped::PieceKey> keys;
    for (const metaped::Worn& x : before)  // dropped by the dressing, outside the new piece's places
        if (x.item && !bodyPiece(x.item, x.cat) && !wearsPiece(after, x.item) &&
            std::find(newCats.begin(), newCats.end(), x.cat) == newCats.end() && x.keyAt >= 0 && x.key.lo)
            keys.push_back(x.key);
    if (!keys.empty()) back = wearKeys(me, keys, nullptr);
    if (off || !keys.empty())
        util::log("wardrobe: %s by the wardrobe's way: what was on kept (%d it brought back taken off, %d of %zu it dropped put back)",
                  name.c_str(), off, back, keys.size());
}
void setPieceByWardrobeInner(uint32_t id, std::string name, bool on) {
    if (!reload()) return util::notify("Wardrobe unavailable: %s", i18n::tr(g_cWhy).c_str());
    if (on && catalog(id) && std::string(kCats[catalog(id)->parts].name) == "Hairstyles" && (game::lead() == 0 || game::lead() == 1))
        g_lastHairstyle[game::lead()] = id;
    std::vector<uint32_t> wentOn, cameOff;
    // #75: the live-look pieces on now. A wardrobe change that builds the look drops them all (the build only knows
    // the wardrobe), so the ones the new piece doesn't take the place of go back on afterwards.
    std::vector<uint32_t> liveKeep;
    const CatItem* nc = on ? catalog(id) : nullptr;
    for (const auto& [it, ct] : storyLivePieces()) {
        const CatItem* lc = catalog(it);
        if (nc && lc && (lc->parts == nc->parts || (placesOf(id).replaces & placesOf(it).places))) continue;  // replaced by the new piece
        liveKeep.push_back(it);
    }
    // 0.12.0: and the accessories on them now that aren't the wardrobe's or the engine's (the game's own: a mask from its
    // shop or a mission, a kit piece), kept over a change that builds the look unless the new piece takes their place
    // (keepWorn, after the build below).
    const Ped wasOn = persPed();
    const std::vector<metaped::Worn> was = alive(wasOn) ? everyPiece(wasOn) : std::vector<metaped::Worn>{};
    const std::vector<uint32_t> wasLook = alive(wasOn) ? shownLookItems(wasOn) : std::vector<uint32_t>{};  // replaced whole (#40)
    if (on) {
        // 1.3.2 (Nate's log: every hair colour picked went into a build and came out "didn't go on"): the game never
        // takes a colour into the wardrobe (each give is refused), so a colour goes straight on the character, drawn
        // after the hair, and is kept as one of the pieces put on by hand (every build keeps those)
        if (nc && (std::string(kCats[nc->cat].name) == "Hair Color" || std::string(kCats[nc->cat].name) == "Facial Hair & Brow Color")) {
            g_giveRefused.insert(id);
            return storyLiveWear(id, name);
        }
        // 0.11.0: the piece goes on in one build of the whole look with it (composeStory): what they wear now, less
        // what it takes the place of, plus it. Pants glued onto a body built without any could show the body
        // through them; a build hides the body under the clothes the game's way.
        const Ped sp = persPed();
        // Not over something a build can't make again: a Character Look (a mission or cutscene outfit), or any piece
        // of clothing that isn't in the catalog (it would be lost): there the piece goes on over it, as before.
        bool rebuildable = alive(sp) && metaped::canDress(nullptr) && !g_keep && !lookShowing(sp, lastLook(sp));
        // 1.3.2: makeup and nails have no key the engine can build with on Lucia's or Jason's body (Nate's log: every one
        // "no such piece for this body"), so they go into the wardrobe as a purchase and on through the game's own
        // dressing from the wardrobe (finishLook), the way the safehouse wardrobe puts them on.
        if (nc && (std::string(kCats[nc->cat].name) == "Makeup" || std::string(kCats[nc->cat].name) == "Nails")) rebuildable = false;
        const std::vector<uint32_t> itsParts = partsOf(id);
        if (rebuildable)
            for (const Piece& q : piecesOn(sp))
                if ((metaped::listable(q.cat) || metaped::hair(q.cat)) && !catalog(q.item) && !metaped::bodyPart(q.cat)) {
                    const bool replaced = std::find(itsParts.begin(), itsParts.end(), q.cat) != itsParts.end();
                    if (!replaced) { rebuildable = false; break; }
                }
        if (rebuildable) {
            const bool isLive = g_giveRefused.count(id) || !ensureOwned(id);
            if (isLive) {
                g_giveRefused.insert(id);
                util::log("wardrobe: the game wouldn't add %08X to %s's wardrobe: it goes on as a live piece", id, whoName());
            }
            const std::vector<uint32_t> off = unequipReplaced(id);  // the wardrobe pieces it replaces, off in the wardrobe too
            reload();
            if (!isLive) {
                const Owned* o = owned(id);
                if (o && !o->worn) {
                    const uint64_t g[2] = {o->guid[0], o->guid[1]};
                    equip(g_c.inv, g, true);
                    waitWorn(id, true);
                }
            }
            // What's on them now, not everything the wardrobe says is worn: undressed (Take Off Everything), one piece
            // put on is that piece, not the whole wardrobe back.
            std::vector<uint32_t> items, live;
            for (const Piece& q : piecesOn(sp)) {
                const CatItem* lc = catalog(q.item);
                if (!lc || isBody(q.item) || q.item == id || std::find(off.begin(), off.end(), q.item) != off.end()) continue;
                if (nc && (lc->parts == nc->parts || (placesOf(id).replaces & placesOf(q.item).places))) continue;  // it takes their place
                items.push_back(q.item);
                if (!owned(q.item)) live.push_back(q.item);
            }
            items.push_back(id);
            if (isLive) live.push_back(id);
            const Composed c = composeStory(sp, items, live);
            if (c.built) redrawHairColour(sp);  // 1.3.2: the build draws the hair after its colour
            if (c.built) {
                bool gone = std::find(c.missing.begin(), c.missing.end(), id) != c.missing.end();
                if (std::find(c.skipped.begin(), c.skipped.end(), id) != c.skipped.end())  // the piece you picked: by hand
                    gone = !wearOnPed(sp, whoLabel(), id, name, true);
                if (sp == game::me()) wearlook::chose(sp);
                if (gone)
                    util::notify(i18n::tr("%s: %s didn't go on. Try again").c_str(), shownLabel().c_str(), name.c_str());
                else util::notify("%s: %s", shownLabel().c_str(), name.c_str());
                return ui::refresh();
            }
            if (isLive) return storyLiveWear(id, name);
        } else if (g_giveRefused.count(id) || !ensureOwned(id)) {
            g_giveRefused.insert(id);
            return storyLiveWear(id, name);
        }
        cameOff = unequipReplaced(id);  // the pieces it replaces
        reload();
        const Owned* o = owned(id);
        if (!o) return util::notify("%s: %s left the wardrobe", shownLabel().c_str(), name.c_str());
        if (!o->worn) {
            const uint64_t g[2] = {o->guid[0], o->guid[1]};
            equip(g_c.inv, g, true);
            waitWorn(id, true);
        }
        wentOn.push_back(id);
    } else {
        const Owned* o = owned(id);
        if (!o || !o->worn) return util::notify("%s isn't wearing %s", shownLabel().c_str(), name.c_str());
        const uint64_t g[2] = {o->guid[0], o->guid[1]};
        equip(g_c.inv, g, false);
        waitWorn(id, false);
        cameOff.push_back(id);
    }
    g_dressAt = 0;
    const Look look = finishLook(false, wentOn, cameOff);
    const double builtAt = look == Look::Respawned ? util::now() : g_dressAt;
    LiveResult lr;
    if (builtAt > 0 && (look == Look::Live || look == Look::Respawned) && alive(persPed()) && (!liveKeep.empty() || !storyLivePieces().empty())) {
        lr = dressStoryLive(persPed(), liveKeep, whoLabel(), builtAt);
        if (!liveKeep.empty())
            util::log("wardrobe: %s kept on the live look over the change: %zu of %zu (%d put back)", whoName(), liveKeep.size() - lr.missing.size(),
                      liveKeep.size(), lr.put);
    }
    if (builtAt > 0 && (look == Look::Live || look == Look::Respawned) && alive(persPed())) {
        const std::vector<uint32_t> itsParts = on ? partsOf(id) : std::vector<uint32_t>{};
        keepWorn(persPed(), was, [&](const metaped::Worn& x) {
            if (x.item == id || std::find(cameOff.begin(), cameOff.end(), x.item) != cameOff.end()) return true;
            if (std::find(wasLook.begin(), wasLook.end(), x.item) != wasLook.end()) return true;
            if (!nc) return false;  // a piece taken off: only that piece comes off
            if (std::find(itsParts.begin(), itsParts.end(), x.cat) != itsParts.end()) return true;  // in the new piece's place
            const CatItem* xc = catalog(x.item);
            if (xc && (xc->parts == nc->parts || (placesOf(id).replaces & placesOf(x.item).places))) return true;
            if (placesOf(id).replaces & kHead)  // a hat or helmet: one outside the catalog goes too
                for (const char* n : {"hats", "helmets"})
                    for (const char* pre : {"", "alt", "proxy"})
                        if (x.cat == util::joaat((std::string(pre) + n).c_str())) return true;
            const std::string kind = kCats[nc->parts].name;
            return (kind == "Hairstyles" || kind == "Facial Hair") && metaped::hair(x.cat);  // a new hairstyle or beard: the old one goes
        }, builtAt);
    }
    const Owned* n = owned(id);
    const bool now = n && n->worn;
    if (look == Look::Failed) util::notify(i18n::tr("%s: %s %s the wardrobe, but it couldn't be shown: %s").c_str(), shownLabel().c_str(), name.c_str(), i18n::tr(now ? "is on in" : "is off in").c_str(), i18n::tr(g_lookWhy).c_str());
    else if (look == Look::Saved) util::notify(i18n::tr(now ? "%s: %s is on in the wardrobe (Stay Undressed is on)" : "%s: %s is off in the wardrobe (Stay Undressed is on)").c_str(), shownLabel().c_str(), name.c_str());
    else if (look == Look::NotHere) util::notify(i18n::tr(now ? "%s: %s is on in the wardrobe; worn the next time %s appears" : "%s: %s is off in the wardrobe; worn the next time %s appears").c_str(), shownLabel().c_str(), name.c_str(), shownLabel().c_str());
    else if (on) {
        util::notify("%s: %s", shownLabel().c_str(), name.c_str());
        if (!now) util::log("wardrobe: %s shows, but the game didn't mark it worn in the wardrobe", name.c_str());
    } else if (!now) util::notify("%s took off %s", shownLabel().c_str(), name.c_str());
    else util::notify("%s can't go without %s (that slot stays filled)", shownLabel().c_str(), name.c_str());
    ui::refresh();
}
void ownPiece(uint32_t item, uint32_t cat, const std::string& name, bool on);
void setPiece(uint32_t id, std::string name, bool on) {
    if (isBody(id)) return util::notify(i18n::tr("That's the body: it stays").c_str());
    if (session::ownPed()) return ownPiece(id, 0, name, on);  // 1.4.1
    failsafe::beforeChange("a Wardrobe change");  // 0.12.0: the restore point, before the first change of the session
    if (!on) {
        // Hair, hair colour, makeup, tattoos, nails: the game keeps them on the character (only piercings come off).
        const CatItem* c = catalog(id);
        if (c && kCats[c->cat].group == 1 && partsOf(id).empty())
            return util::notify(i18n::tr("%s stays on: the game keeps %s. Put another one on instead").c_str(), name.c_str(), util::lower(catTitle(c->cat, g_male == 1)).c_str());
    }
    // 0.13.1: Jason or Lucia in a look from Wear Their Look: the piece goes on (or off) the look itself, as on any ped,
    // and stays with the look (wearlook.cpp keeps it and puts it back whenever the look goes on). Their wardrobe isn't
    // changed: a wardrobe change builds them from it, and the build would take the look off.
    // Outfit & Body Manager 1.2.0: the same over a face or body swap (setLiveWhen): a wardrobe build gave Lucia her own head
    // back over the swapped face, and the swap went back on over the build, piece by piece (Nate: Valentina's face, then
    // nothing went on and the character broke). Over the swap, like an outfit from My Outfits (faces::wearOutfitOver).
    if (wearlook::active() || (g_liveWhen && g_liveWhen())) {
        const Ped p = game::me();
        const std::string who = whoLabel();
        if (on) {
            keepOff("you put something on");
            // Outfit & Body Manager 1.3.0: makeup, brow gel, nails and tattoos over a face or body swap (not a look): when the
            // game has no key for one on this body (Nate: "80s Pop Shimmer ... no such piece for this body"), it goes on the
            // Wardrobe's own way, and the swap is put back over the build (faces.cpp's watch).
            const CatItem* c = catalog(id);
            const std::string cn = c ? kCats[c->cat].name : "";
            const bool cosmetic = c && kCats[c->cat].group == 1 && cn != "Hairstyles" && cn != "Facial Hair" && cn != "Hair Color" &&
                                  cn != "Facial Hair & Brow Color" && cn != "Piercings & Earrings";
            const bool fallback = cosmetic && !wearlook::active();
            return void(jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, name, fallback] {
                if (wearOnPed(p, who, id, name, fallback)) {
                    bool cloth = false;  // a garment that covers the body (not a hat or a ring)
                    for (const metaped::Worn& x : everyPiece(p)) cloth |= x.item == id && metaped::covers(x.cat);
                    return drawnAnew(p, id, name, cloth);
                }
                if (!fallback) return;
                util::log("wardrobe: %s has no key on %s over the swap: the Wardrobe's own way", name.c_str(), who.c_str());
                setPieceByWardrobe(id, name, true);
                if (alive(game::me()) && wearsPiece(everyPiece(game::me()), id)) fitsAfterAll(game::me(), id);
            }));
        }
        return void(jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, id, name] {
            uint32_t cat = 0;
            for (const metaped::Worn& x : everyPiece(p)) if (x.item == id) cat = x.cat;
            if (!cat) return util::notify(i18n::tr("%s isn't wearing %s").c_str(), who.c_str(), name.c_str());
            if (!takeOffPed(p, who, id, cat, name)) return;
            costumeOff(p, who, id);
            drawnAnew(p, id, name, metaped::covers(cat));  // 1.3.9: what it hid shows again
        }));
    }
    if (on) keepOff("you put something on");
    jobs::post(util::fmt(on ? "Wearing %s" : "Taking off %s", name.c_str()).c_str(), [id, name, on] { setPieceByWardrobe(id, name, on); });
}
// Take Off Everything (issue #13). The inventory way (clear the worn flags, respawn the character) can't work: the
// respawn dresses the character from its outfit again, and the clothes were back a second later. So the clothes come
// off the live ped through the game's MetaPed code (metaped.cpp), on whoever you control: Jason, Lucia or a model you
// became in Model Changer. The wardrobe isn't touched, so Put Clothes Back (a respawn) or any change of clothes dresses them.
std::string controlledName(const Ped& p) {
    for (uint32_t h : {kJason, kLucia})
        if (PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(h)) == p) return h == kJason ? "Jason" : "Lucia";
    return peds::nameOf(game::modelOf(p));
}
// The game's own accessories (a mask from its shop or a mission, a kit piece) Jason (1) or Lucia (2) wore when Take Off
// Everything took them off: Put Clothes Back puts them on again with the wardrobe (keepWorn), as they were (0.12.0), but
// only while they're still as Take Off Everything left them (`after`): dressed since, those pieces are long gone.
struct Stripped { std::vector<metaped::Worn> was; std::vector<uint32_t> after; };
static std::map<int, Stripped> g_ownStripped;
static std::vector<uint32_t> wornItems(const Ped& p) {
    std::vector<uint32_t> v;
    for (const metaped::Worn& x : everyPiece(p)) if (x.item) v.push_back(x.item);
    std::sort(v.begin(), v.end());
    return v;
}
// 0.13.1 (a report: "Can't remove Lucia's clothes", ViceHook.log of 0.13.0 and 0.11.1): on some saves the game puts
// Lucia's top, trousers and necklace straight back after Take Off Everything ("3 put back by the game"), every time, and
// Stay Undressed fought it twice a second until it gave up. Those pieces are the outfit the game keeps for her (her
// story record builds her in exactly them, and the way back couldn't take them off either): when its dressing finds
// their places empty, it fills them from that outfit. So when pieces come back on a lead, the outfit the game holds for
// them is cleared (kept for Restore Story Outfit), the pieces come off again, and in the same frame what they wear now is
// written as the outfits the game keeps (keepInSave): there's nothing left to fill them from. Put Clothes Back writes
// the dressed look back the same way (g_keptBare), so the next save has them dressed again.
bool g_keptBare[3] = {false, false, false};  // 1 Jason, 2 Lucia: their kept outfit was written undressed this session
uint32_t leadHash(const std::string& who) { return who == "Jason" ? kJason : kLucia; }
// Worker fiber: `back` (categories) came back on lead `who` (ped p) after they were taken off. True when they stay off.
bool keepOffForGood(const Ped& p, const std::string& who, const std::vector<uint32_t>& back, std::string* how) {
    const uint32_t ch = leadHash(who);
    const uint32_t held = heldOutfitOf(ch);
    clearHeldOutfit();
    std::string why;
    metaped::remove(p, back, &why);
    const bool kept = keepInSave(p, ch, &why);  // same frame: what they wear now, without those pieces
    if (kept) g_keptBare[who == "Jason" ? 1 : 2] = true;
    std::vector<uint32_t> now;
    int still = 0;
    for (int i = 0; i < 2; ++i) {
        WAIT(i == 0 ? 500 : 1500);
        if (!game::exists(p) || !metaped::read(p, &now, nullptr)) break;
        still = 0;
        for (uint32_t c : back) still += std::find(now.begin(), now.end(), c) != now.end();
        if (still && i == 0) metaped::remove(p, back, nullptr);
    }
    *how = util::fmt("held outfit %08X cleared, kept outfit %s, %d of %zu still back", held, kept ? "written without them" : ("not written: " + why).c_str(),
                     still, back.size());
    util::log("wardrobe: %s: %zu categories the game put back [%s]: %s", who.c_str(), back.size(), metaped::list(back).c_str(), how->c_str());
    return still == 0;
}
void takeAll() {
    failsafe::beforeChange("Take Off Everything");  // 0.12.0: the restore point, before the first change of the session
    const Ped target = game::me();
    std::string why;
    if (!game::exists(target)) return util::notify(i18n::tr("No character to undress").c_str());
    if (!metaped::supported(&why)) return util::notify(i18n::tr("Take Off Everything: %s").c_str(), i18n::tr(why).c_str());
    const uint64_t model = game::modelOf(target);
    const std::string who = controlledName(target);
    jobs::post(i18n::tr("Taking clothes off").c_str(), [target, model, who] {
        if (game::me() != target || game::modelOf(target) != model) return util::notify(i18n::tr("You changed character before the clothes came off").c_str());
        if (wearlook::lookOn(target)) {
            // On a look (Wear Their Look, or a face or body from someone's whole look): Outfit & Body Manager 1.2.0, no
            // limits: the clothes come off too, not only the accessories (Nate: Take Off Everything did nothing as Vicki,
            // Mandy or Valentina). Kept off the look, and the look built again once with them off, as an outfit over a
            // look is (copyClothes), so no part of the body goes missing. Undo puts them back.
            std::vector<uint32_t> cats, acc;
            if (!metaped::read(target, &cats, nullptr)) return util::notify(i18n::tr("Couldn't take %s's clothes off: %s").c_str(), i18n::tr(who).c_str(), "");
            for (uint32_t c : cats)
                if (metaped::listable(c) && !metaped::hair(c) && !metaped::bodyPart(c) && std::find(acc.begin(), acc.end(), c) == acc.end()) acc.push_back(c);
            const std::vector<metaped::Worn> was = everyPiece(target);
            if (!acc.empty()) metaped::remove(target, acc, nullptr);
            for (const metaped::Worn& x : was)  // 1.3.9: tight shorts and tops the game files with the body, by their item
                if (baseClothes(x.item, x.cat)) metaped::removeItem(target, x.item, nullptr);
            WAIT(300);
            const std::vector<metaped::Worn> now = everyPiece(target);
            int off = 0;
            // OBM 1.2.0: what came off, kept for Put Clothes Back (it put the look's own clothes on, Nate: "completely
            // reset the outfit back to the original character and their default clothes")
            if (!(g_lookStrippedPed == target)) g_lookStripped.clear();
            g_lookStrippedPed = target;
            for (const metaped::Worn& x : was)
                if (x.item && std::none_of(now.begin(), now.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) {
                    ++off;
                    wearlook::pieceOff(target, x.item);
                    if (std::none_of(g_lookStripped.begin(), g_lookStripped.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }))
                        g_lookStripped.push_back(x);
                }
            if (off && alive(target) && !wearlook::applying()) wearlook::bake(target);
            util::log("wardrobe: take off everything on %s in a look: [%s], %d off", who.c_str(), metaped::list(acc).c_str(), off);
            util::notify(i18n::tr("%s: %d piece%s off").c_str(), i18n::tr(who).c_str(), off, i18n::plural(off));
            return ui::refresh();
        }
        const bool story = who == "Jason" || who == "Lucia";  // their body comes from the wardrobe
        const std::vector<metaped::Worn> before = story ? everyPiece(target) : std::vector<metaped::Worn>{};
        // 0.14.0 (#83): what they wear now, kept as an outfit for Put Clothes Back, unless a set is kept already and nothing
        // on them is new to it (a second press, or some of its pieces put back from Wearing Now): that set stays.
        const int lead = story && !wearlook::active() ? leadIndex(who) : 0;
        std::string keepList;
        if (lead) {
            const Dressing& d = dressing(lead);
            const std::vector<uint32_t> kept = itemsOf(d.set);
            const bool fresh = d.undressed.empty() || std::any_of(before.begin(), before.end(), [&](const metaped::Worn& x) {
                return strippedPiece(target, x) && std::find(kept.begin(), kept.end(), x.item) == kept.end();
            });
            if (fresh) {
                const int keepWho = g_who;
                g_who = lead;  // the wardrobe of the character you are, whatever the Character row says
                if (reload()) keepList = storySaveList();
                g_who = keepWho;
                reload();
            }
        }
        for (const metaped::Worn& x : before)  // 1.3.9: tight shorts and tops the game files with the body, by their item
            if (baseClothes(x.item, x.cat)) metaped::removeItem(target, x.item, nullptr);
        metaped::StripResult r = metaped::strip(target, story);
        if (lead && r.ok && !r.requested.empty() && !keepList.empty()) {
            Dressing& d = dressing(lead);
            d.undressed = keepList;
            d.set = exactPieces(keepList);
            saveDressing(lead);
            util::log("wardrobe: %s's clothes kept for Put Clothes Back: %zu pieces", who.c_str(), d.set.size());
        }
        if (story && r.ok && !r.returned.empty()) {  // 0.13.1: the game fills them from the outfit it keeps for them
            std::string how;
            const std::vector<uint32_t> back = r.returned;
            keepOffForGood(target, who, back, &how);
            std::vector<uint32_t> now;
            if (metaped::read(target, &now, nullptr)) {
                r.returned.clear();
                for (uint32_t c : back)
                    (std::find(now.begin(), now.end(), c) != now.end() ? r.returned : r.removed).push_back(c);
            }
            // 1.3.8 (Nate's log, larp folder: necklaces and tshirts "2 of 2 still back" three times, while the same two came off
            // one at a time by the wardrobe's way at 23:06:38): what the game still puts back comes off the wardrobe's way,
            // piece by piece (the game no longer counts it as worn, so it has nothing to fill the place from). Once, no retries.
            if (!r.returned.empty()) {
                int tried = 0;
                for (const metaped::Worn& x : before)
                    if (x.item && catalog(x.item) && std::find(r.returned.begin(), r.returned.end(), x.cat) != r.returned.end()) {
                        ++tried;
                        setPieceByWardrobe(x.item, itemName(x.item), false);
                    }
                if (tried && metaped::read(target, &now, nullptr)) {
                    const std::vector<uint32_t> still = r.returned;
                    r.returned.clear();
                    for (uint32_t c : still)
                        (std::find(now.begin(), now.end(), c) != now.end() ? r.returned : r.removed).push_back(c);
                }
                util::log("wardrobe: %s: %d pieces the game put back taken off the wardrobe's way: %zu still on [%s]", who.c_str(), tried,
                          r.returned.size(), metaped::list(r.returned).c_str());
            }
        }
        if (story && r.ok) {  // keepWorn picks the game's own from these when they go back
            Stripped& st = g_ownStripped[who == "Jason" ? 1 : 2];
            if (st.after != wornItems(target)) st.was.clear();  // a second Take Off Everything in a row keeps the first one's
            for (const metaped::Worn& x : before)
                if (x.item && std::none_of(st.was.begin(), st.was.end(), [&](const metaped::Worn& y) { return y.item == x.item; })) st.was.push_back(x);
            st.after = wornItems(target);
        }
        if (r.ok && !r.requested.empty()) lookReplaced(target);  // a Character Look on them is gone with the clothes (#40)
        if (r.ok && story && wearlook::active()) {  // 0.13.1: in a look from Wear Their Look, kept off the look
            const std::vector<metaped::Worn> after = everyPiece(target);
            for (const metaped::Worn& x : before)
                if (x.item && std::none_of(after.begin(), after.end(), [&x](const metaped::Worn& y) { return y.item == x.item; }))
                    wearlook::pieceOff(target, x.item);
        }
        util::log("wardrobe: take off everything on %s had [%s]", who.c_str(), metaped::list(r.seen).c_str());
        util::log("wardrobe: take off everything on %s: %s; body layers %s%s; asked %zu [%s], off %zu, back %zu [%s], left on %zu [%s]%s%s",
                  who.c_str(), r.ok ? "ran" : "failed", r.base ? "there" : r.bodyAssumed ? "not listed (story character)" : "missing", r.base && !r.baseKept ? " (GONE afterwards)" : "",
                  r.requested.size(), metaped::list(r.requested).c_str(), r.removed.size(), r.returned.size(), metaped::list(r.returned).c_str(),
                  r.leftOn.size(), metaped::list(r.leftOn).c_str(), r.why.empty() ? "" : ": ", r.why.c_str());
        if (!r.ok) return util::notify(i18n::tr("Couldn't take %s's clothes off: %s").c_str(), i18n::tr(who).c_str(), i18n::tr(r.why).c_str());
        const int off = int(r.removed.size()), back = int(r.returned.size());
        if (r.requested.empty())
            util::notify(i18n::tr(r.leftOn.empty() ? "%s isn't wearing anything that comes off" : "%s has no body under its clothes: only accessories come off, and it wears none").c_str(),
                         i18n::tr(who).c_str());
        else if (!back)
            util::notify(i18n::tr("%s: %d piece%s off%s").c_str(), i18n::tr(who).c_str(), off, i18n::plural(off), (r.base || r.bodyAssumed ? std::string() : " " + i18n::tr("(accessories only: this model has no body under its clothes)")).c_str());
        else
            util::notify(i18n::tr("%s: %d piece%s off, %d put back by the game (%s)").c_str(), i18n::tr(who).c_str(), off, i18n::plural(off), back, metaped::list(r.returned).c_str());
        ui::refresh();
    });
}
// The Stay Undressed toggle: on strips now (the same job as Take Off Everything) and keeps checking from then on.
void keepToggled() {
    std::string why;
    if (g_keep && !metaped::supported(&why)) {
        g_keep = false;
        util::notify(i18n::tr("Stay Undressed: %s").c_str(), i18n::tr(why).c_str());
        return;
    }
    if (g_keep) {
        g_keepNext = 0, g_keepWin = 0, g_keepCount = 0, g_keepPed = Ped();
        util::notify(i18n::tr("Stay Undressed on: clothes that come back are taken off again").c_str());
        takeAll();
    } else {
        util::notify(i18n::tr("Stay Undressed off: Put Clothes Back dresses you").c_str());
    }
}
// Put Clothes Back: Jason or Lucia dressed in place in what the wardrobe says they wear (a respawn only when that fails).
// A wardrobe change would be undone by Wear Their Look's watcher (it puts the character's look back): say so instead.
bool wearingLook() {
    if (!wearlook::active()) return false;
    util::notify(i18n::tr("%s is wearing %s's look (Wear Their Look): Revert it first in Model Changer > Wear Their Look, or pick another of their looks there").c_str(),
                 shownLabel().c_str(), models::prettyName(peds::nameOf(wearlook::model())).c_str());
    return true;
}
void ownBack();
void putBack() {
    if (session::ownPed()) return ownBack();  // 1.4.1
    // OBM 1.2.0: on a look (a swap's, or Wear Their Look's) after Take Off Everything: exactly what came off goes back on
    const Ped me0 = game::me();
    if (wearlook::lookOn(me0) && !g_lookStripped.empty() && g_lookStrippedPed == me0) {
        const std::vector<metaped::Worn> back = g_lookStripped;
        g_lookStripped.clear();
        keepOff("you asked for the clothes back");
        return void(jobs::post(i18n::tr("Putting clothes back").c_str(), [me0, back] {
            if (!alive(me0)) return;
            std::vector<metaped::Worn> all = everyPiece(me0);  // what's on stays: only what came off goes back on
            all.insert(all.end(), back.begin(), back.end());
            const int failed = clothesBack(me0, all);
            util::log("wardrobe: put clothes back on a look: %zu pieces, %d didn't go back", back.size(), failed);
            util::notify(i18n::tr("%s: the clothes from before Take Off Everything").c_str(), shownLabel().c_str());
        }));
    }
    // OBM 1.2.0: over a face or body swap, nothing to put back: never the look's own clothes (that reset the outfit)
    if (g_liveWhen && g_liveWhen() && wearlook::lookOn(me0))
        return util::notify(i18n::tr("Nothing was taken off to put back. Undo steps back through your changes").c_str());
    // 0.13.1: in a look from Wear Their Look, the clothes to put back are the look's own: your changes to it dropped
    if (wearlook::active()) return wearlook::resetLook();
    failsafe::beforeChange("Put Clothes Back");  // 0.12.0
    keepOff("you asked for the clothes back");  // even for a model that can't be dressed from here: the intent is clear
    const Ped target = game::me();
    const std::string who = controlledName(target);
    if (who != "Jason" && who != "Lucia")
        return util::notify(i18n::tr("%s isn't a story character: pick the model again in Model Changer to dress it").c_str(), i18n::tr(who).c_str());
    const int forWho = who == "Jason" ? 1 : 2;  // the wardrobe of the character you are, whatever the Character row says
    jobs::post(i18n::tr("Putting clothes back").c_str(), [forWho, who] {
        const int keepWho = g_who;
        g_who = forWho;
        // 0.14.0 (#83): after Take Off Everything, exactly what they wore then (the outfit kept, worn 1:1). A piece the game
        // wouldn't put back keeps the set for another press.
        Dressing& d = dressing(forWho);
        if (!d.undressed.empty() && alive(persPed()) && g_liveWhen && g_liveWhen()) {
            // OBM 1.2.0: over a face or body swap, piece by piece, with no build (a build put their own head back)
            const Ped sp = persPed();
            std::vector<metaped::Worn> all = everyPiece(sp);
            all.insert(all.end(), d.set.begin(), d.set.end());
            const int failed = clothesBack(sp, all);
            util::log("wardrobe: %s: put clothes back over the swap: %zu pieces, %d didn't go back", who.c_str(), d.set.size(), failed);
            if (!failed) d.undressed.clear(), d.set.clear();
            d.off.clear();
            saveDressing(forWho);
            g_who = keepWho;
            util::notify(i18n::tr("%s: %s").c_str(), i18n::tr(who).c_str(), i18n::tr("the clothes from before Take Off Everything").c_str());
            return ui::refresh();
        }
        if (!d.undressed.empty() && alive(persPed())) {
            const std::string list = d.undressed;
            wearOutfit(list, i18n::tr("the clothes from before Take Off Everything"), ++g_outfitPress);
            const Ped sp = persPed();
            std::vector<metaped::Worn> left = alive(sp) ? setMissing(sp, d, itemsOf(everyPiece(sp))) : d.set;
            if (!left.empty() && alive(sp)) {
                // A piece no key could be built for: the game's own dressing, given everything on them and those (#83, in game:
                // Lucia's top, outside the catalog, went back on this way)
                std::vector<uint32_t> items;
                for (const Piece& q : piecesOn(sp)) items.push_back(q.item);
                for (const metaped::Worn& x : left) items.push_back(x.item);
                std::vector<metaped::Component> before, after;
                std::string why;
                if (metaped::look(sp, &before, &why) && metaped::dress(sp, items, &why)) {
                    settle(sp, before, &after);
                    const size_t was = left.size();
                    left = setMissing(sp, d, itemsOf(everyPiece(sp)));
                    util::log("wardrobe: %s: %zu kept piece%s put on by the game's dressing, %zu still off", who.c_str(), was, was == 1 ? "" : "s", left.size());
                    if (left.empty())
                        util::notify(i18n::tr("%s: %s, exactly as saved").c_str(), i18n::tr(who).c_str(), i18n::tr("the clothes from before Take Off Everything").c_str());
                } else {
                    util::log("wardrobe: %s: the game's dressing for the kept pieces: %s", who.c_str(), why.c_str());
                }
            }
            d.off.clear();
            if (left.empty()) d.undressed.clear(), d.set.clear();
            else util::log("wardrobe: %s: %zu kept piece%s not back on [%s]: kept for another Put Clothes Back", who.c_str(), left.size(),
                           left.size() == 1 ? "" : "s", pieceList(left).c_str());
            saveDressing(forWho);
            g_ownStripped.erase(forWho);  // the kept outfit had the game's own pieces too
            if (g_keptBare[forWho] && alive(sp) && failsafe::health(sp, forWho == 1) != 0 && keepInSave(sp, forWho == 1 ? kJason : kLucia))
                g_keptBare[forWho] = false;  // 0.13.1: dressed again in the outfit the game keeps, for the next save
            g_who = keepWho;
            return ui::refresh();
        }
        // 0.12.0 (TheAngryPenguin's report): the game's own accessories stay on, and the ones Take Off Everything took off
        // come back; the build only knows the wardrobe's. A Character Look the engine put on is still replaced whole (#40).
        const Ped wasOn = persPed();
        std::vector<metaped::Worn> was = alive(wasOn) ? everyPiece(wasOn) : std::vector<metaped::Worn>{};
        const std::vector<uint32_t> wasLook = alive(wasOn) ? shownLookItems(wasOn) : std::vector<uint32_t>{};
        if (auto st = g_ownStripped.find(forWho); st != g_ownStripped.end() && alive(wasOn) && st->second.after == wornItems(wasOn))
            for (const metaped::Worn& x : st->second.was)
                if (std::none_of(was.begin(), was.end(), [&](const metaped::Worn& y) { return y.item == x.item; })) was.push_back(x);
        std::vector<uint32_t> liveKeep;  // and the pieces put on with the engine outside the wardrobe (#75), as a change keeps them
        for (const auto& [it, ct] : storyLivePieces())
            if (std::find(wasLook.begin(), wasLook.end(), it) == wasLook.end()) liveKeep.push_back(it);
        g_dressAt = 0;
        const Look look = finishLook(true, {}, {});
        const double builtAt = look == Look::Respawned ? util::now() : g_dressAt;
        if (builtAt > 0 && (look == Look::Live || look == Look::Respawned) && alive(persPed())) {
            if (!liveKeep.empty()) dressStoryLive(persPed(), liveKeep, whoLabel(), builtAt);
            keepWorn(persPed(), was, [&](const metaped::Worn& x) { return std::find(wasLook.begin(), wasLook.end(), x.item) != wasLook.end(); }, builtAt, true);
            g_ownStripped.erase(forWho);
        }
        if (g_keptBare[forWho] && look != Look::Failed && alive(persPed()) && failsafe::health(persPed(), forWho == 1) != 0) {
            // 0.13.1: their kept outfit was written undressed (Take Off Everything): dressed again in it, for the next save
            if (keepInSave(persPed(), forWho == 1 ? kJason : kLucia)) g_keptBare[forWho] = false;
        }
        if (look != Look::Failed) forgetDressing(who);  // dressed again: Wearing Now's Off rows are cleared (#83)
        g_who = keepWho;
        if (look == Look::Failed) util::notify(i18n::tr("%s: couldn't dress the character: %s").c_str(), i18n::tr(who).c_str(), i18n::tr(g_lookWhy).c_str());
        else util::notify(i18n::tr("%s is dressed again").c_str(), i18n::tr(who).c_str());
        ui::refresh();
    });
}
// 0.12.1: whether a hash kept as the story outfit (<lead>_story) can be one. A piece the engine gave this session, a catalog
// piece outside Outfits & Uniforms, or a piece in one of the character's saved outfits can't (a give left it as the
// outfit override, see g_given); those were kept by mistake before 0.12.1.
bool storyOutfitHash(uint32_t h, const util::Ini& ini) {
    if (!h || g_given.count(h)) return false;
    if (const CatItem* c = catalog(h)) return std::string(kCats[c->cat].name) == "Outfits & Uniforms";
    const std::string me = whoMale() ? "jason_" : "lucia_";
    const std::string id = util::fmt("%08X", h);
    for (int n = 0; n <= 200; ++n) {
        const std::string v = ini.get(n ? me + std::to_string(n) : me + "original");
        if (v.empty()) continue;
        for (const std::string& t : util::split(v, ','))
            if (t == id || t == "live:" + id || t.rfind("=" + id + ":", 0) == 0) return false;
    }
    return true;
}
void restoreStoryOutfit() {
    if (session::ownPed()) return util::notify("Story outfits are Jason's and Lucia's, and right now you're neither.");  // 1.4.1
    failsafe::beforeChange("Restore Story Outfit");  // 0.12.0
    keepOff("you restored the story outfit");
    forgetDressing(whoName());  // 0.14.0 (#83): dressed again
    jobs::post("Restoring the story outfit", [] {
        // 0.11.0: a look from Wear Their Look comes off first, and stays off. Left on, Keep It On put it straight back a
        // second after the story outfit went on (in game, 2026-12-11: three presses, the look back each time).
        util::Ini ini;
        ini.load(outfitsPath());
        const std::string saved = ini.get(storyKey());  // read before the look comes off (nothing it holds is kept as this)
        bool lookOff = false;
        if (wearlook::active()) lookOff = wearlook::takeOff(nullptr, true) == 1;
        if (saved.empty() && lookOff) {
            util::notify(i18n::tr("Wear Their Look is off: %s is back in their own look").c_str(), whoLabel().c_str());
            return ui::refresh();
        }
        if (saved.empty()) {
            // The usual reason someone presses this: they look like another character. That's a worn look or a model,
            // not a story outfit, and Restore Original Character takes either off.
            if (wearlook::anyOn() || game::transformed())
                return util::notify("That's a character's look, not a story outfit: Model Changer > Restore Original Character takes it off");
            return util::notify("No story outfit was replaced yet");
        }
        const uint32_t outfit = uint32_t(strtoul(saved.c_str(), nullptr, 16));
        if (!storyOutfitHash(outfit, ini)) {  // 0.12.1: a piece kept as the story outfit by mistake (see g_given)
            util::log("wardrobe: %s's story outfit %08X is a piece (a give left it as the override): forgotten", whoName(), outfit);
            ini.set(storyKey(), "");
            saveOutfits(ini);
            return util::notify("No story outfit was replaced yet");
        }
        vh::invoke<void>(kSetOutfit, charHash(), outfit);
        // Dressed in place: the clothes off, then the game dresses the character in the outfit (an item bundle). If that
        // shows nothing, the respawn (the game dresses a respawned story character in its story outfit).
        bool built = false;
        const Ped p = persPed();
        std::vector<metaped::Component> before, after;
        if (reload() && game::exists(p) && metaped::canDress(nullptr) && metaped::look(p, &before, nullptr)) {
            const metaped::StripResult strip = metaped::plan(metaped::cats(before), true);
            if (strip.requested.empty() || metaped::remove(p, strip.requested, nullptr)) {
                WAIT(100);
                metaped::look(p, &before, nullptr);
                if (metaped::dress(p, {outfit}, nullptr)) built = settle(p, before, &after) && metaped::clothing(metaped::cats(after)) > 0;
                if (!built && metaped::dress(p, {}, nullptr)) settle(p, before, &after);  // never leave them undressed
            }
        }
        if (game::exists(p)) lookReplaced(p);  // the story outfit took the place of a Character Look (#40)
        util::log("wardrobe: story outfit %08X in place: %s", outfit, built ? "ok" : "didn't show, respawning");
        if (!built) built = game::rebuildStoryCharacter(charHash());
        reload();
        util::notify(i18n::tr(built ? "%s is back in the story outfit" : "%s: the story outfit was set, but the character couldn't be dressed").c_str(), whoLabel().c_str());
        ui::refresh();
    });
}

void search(int menuId) {
    ui::textInput("Search (part of a name or colour):", ui::get(menuId).filter, [menuId](const std::string& s) {
        ui::get(menuId).filter = s;
        ui::refresh();
    });
}

void header(ui::Menu& m) {
    if (!g_cOk) {
        m.info("Wardrobe", g_cWhy.empty() ? "Not read yet." : g_cWhy, [] { return i18n::tr("unavailable"); });
    }
}

// Outfit & Body Manager: the categories' rows under title bars, by where on the body they go (men's and women's names both).
void groupCategories(ui::Menu& m, int group, size_t from) {
    static const std::vector<ui::Group> kClothes = {
        {"Tops and jackets", "", {"T-Shirts*", "Shirts*", "Sweatshirts*", "Hoodies", "Jackets*", "Gilets"}},
        {"Dresses and one-pieces", "", {"Dresses*", "Bodysuits*", "Swimsuits*", "Coveralls*", "Unitards*"}},
        {"Pants, shorts and skirts", "", {"Pants", "Shorts*", "Skirts*", "Leggings*", "Base Layer Leggings"}},
        {"Underwear and swimwear", "", {"Bras*", "Base Layer Tops", "Bikini Bottoms", "Swim Briefs"}},
        {"Shoes and socks", "", {"Footwear", "Socks"}},
        {"Head and face", "", {"Headwear", "Helmets", "Masks*", "Eyewear", "Headphones*"}},
        {"Jewellery and watches", "", {"Chains*", "Necklaces*", "Watches*", "Bracelets", "Rings"}},
        {"Gloves, bags and armor", "", {"Gloves", "Bags", "Body Armor"}}};
    static const std::vector<ui::Group> kBody = {
        {"Hair", "", {"Hairstyles", "More Hair Colors", "Hair Color Picker", "Any Hair Colour", "Hair Red", "Hair Green", "Hair Blue"}},
        {"Beard, brows and chest hair", "", {"Facial Hair", "Facial Hair Color", "Eyebrows", "Brow Gel", "Chest Hair", "Facial Hair & Brow Color Picker", "Any Facial Hair & Brow Colour",
                                             "Facial Hair Red", "Facial Hair Green", "Facial Hair Blue"}},
        {"Makeup and nails", "", {"Makeup", "Lashes", "Nails"}},
        {"Body hair and skin", "", {"Body Hair", "Skin Details"}},
        {"Tattoos, piercings and grillz", "", {"Tattoos", "Piercings*", "Earrings*", "Grillz"}}};
    ui::arrange(m, group ? kBody : kClothes, group ? "More" : "Whole outfits and the rest", from);
}
void addCategories(ui::Menu& m, int group) {
    std::vector<int> count(size_t(kCatCount), 0), have(size_t(kCatCount), 0);  // one pass over the catalog
    std::vector<uint32_t> live;  // on the live look: listed whatever their gender, as the category page lists them
    for (const auto& [item, cat] : storyLivePieces()) live.push_back(item);
    for (int i = 0; i < kItemCount; ++i) {
        const CatItem& it = kItems[i];
        if (it.cat >= kCatCount || kCats[it.cat].group != group || isBody(it.id)) continue;
        if (!fits(it)) {  // the other gender's piece: only when it's on (a dress Jason got from the #76 bug must be findable)
            const Owned* o = owned(it.id);
            if (!(o && o->worn) && std::find(live.begin(), live.end(), it.id) == live.end()) continue;
        }
        ++count[it.cat];
        have[it.cat] += owned(it.id) ? 1 : 0;
    }
    for (int c = 0; c < kCatCount; ++c) {
        if (kCats[c].group != group) continue;
        // 1.3.2 (Nate: "remove the original hair color menu because it doesnt even work"): the Hair Color Picker and Any
        // Hair Colour below take its place.
        if (group == 1 && std::string(kCats[c].name) == "Hair Color") continue;
        const int n = count[size_t(c)], own = have[size_t(c)];
        if (!n || (g_ownedOnly && !own)) continue;
        // Merge categories with the same name (two "Other" types).
        bool dup = false;
        for (int d = 0; d < c; ++d) dup |= kCats[d].group == group && std::string(kCats[d].name) == kCats[c].name;
        if (dup) continue;
        const int ci = c;
        std::string worn = wornIn(c);
        m.link(catTitle(c, g_male == 1), g_catMenu,
               util::fmt("%d items, %d in the wardrobe. Wearing: %s", n, own, worn.empty() ? i18n::tr("nothing").c_str() : worn.c_str()),
               [ci] { g_cat = ci; ui::get(g_catMenu).filter.clear(); })
            .val([n, own] { return g_ownedOnly ? util::fmt("%d", own) : util::fmt("%d", n); });
    }
}

// 1.3.2 (Jamie: "Hair Color changer (rgb sliders/color wheel)"): the game has no free colour for hair, only its own
// colours (each a piece). The Hair Color Picker steps through all of them in colour order (blacks, browns, reds, blondes,
// greys, then the bright ones) with Left and Right. Nate (it applied more than it should: two in 40 ms in his log): a
// colour goes on when you select it, or after you've stopped on it for a second and a half, never while one is going on.
int g_hcIdx[2] = {0, 0};
std::vector<std::pair<uint32_t, std::string>> g_hcList[2];
uint32_t g_hcPending = 0;
std::string g_hcName;
double g_hcAt = 0;
void hairPickerRows(ui::Menu& m) {
    for (int k = 0; k < 2; ++k) {
        g_hcList[k] = hairColours(k == 1);
        if (g_hcList[k].empty()) continue;
        std::vector<std::string> opts;
        for (const auto& x : g_hcList[k]) opts.push_back(x.second);
        if (g_hcIdx[k] >= int(opts.size())) g_hcIdx[k] = 0;
        m.list(k ? "Facial Hair & Brow Color Picker" : "Hair Color Picker", &g_hcIdx[k], opts,
               k ? "Every facial hair and brow colour of the game's, in colour order. Left and Right step through them; select one to put it on "
                   "(or stay on it for a second and a half)."
                 : "Every hair colour of the game's, in colour order (blacks, browns, reds, blondes, greys, then the bright ones). Left and Right step "
                   "through them; select one to put it on (or stay on it for a second and a half).",
               [k] {
                   const int i = g_hcIdx[k];
                   if (i < 0 || i >= int(g_hcList[k].size())) return;
                   g_hcPending = g_hcList[k][size_t(i)].first, g_hcName = g_hcList[k][size_t(i)].second, g_hcAt = util::now();
               })
            .onEnter([k] {
                const int i = g_hcIdx[k];
                if (i < 0 || i >= int(g_hcList[k].size())) return;
                g_hcPending = g_hcList[k][size_t(i)].first, g_hcName = g_hcList[k][size_t(i)].second, g_hcAt = -1e9;
            })
            .noSave()
            .markNew("1.3.2");
        m.items.back().rawOpts = true;  // the game's own colour names
    }
}
void hairPickerTick(double now) {
    if (!g_hcPending || now - g_hcAt < 1.5 || jobs::busy()) return;
    const uint32_t item = g_hcPending;
    g_hcPending = 0;
    wearHairColour(item, g_hcName);
}

// Outfit & Body Manager 1.3.0: Face & Body > Makeup: the Wardrobe's face pages (makeup, brows, facial hair and its
// colour) in one place, each the Wardrobe's own category page.
void peopleLinks(ui::Menu& m, std::initializer_list<const char*> names, bool story);  // below
int makeupPageOf() {
    static int id = -1;
    if (id >= 0) return id;
    id = ui::create("Makeup", "face_makeup");
    ui::get(id).rebuild = [](ui::Menu& m) {
        reload();
        static const char* const kFace[] = {"Makeup", "Eyebrows", "Facial Hair", "Facial Hair & Brow Color"};
        for (const char* name : kFace) {
            if (g_male != 1 && std::string(name) == "Facial Hair") continue;
            for (int c = 0; c < kCatCount; ++c) {
                if (kCats[c].group != 1 || std::string(kCats[c].name) != name) continue;
                int n = 0;
                for (int i = 0; i < kItemCount; ++i)
                    if (kItems[i].cat == c && fits(kItems[i])) ++n;
                if (!n) break;
                const int ci = c;
                const std::string worn = wornIn(c);
                m.link(catTitle(c, g_male == 1), g_catMenu,
                       util::fmt("%d to choose from. Wearing: %s", n, worn.empty() ? i18n::tr("nothing").c_str() : worn.c_str()),
                       [ci] { g_cat = ci; ui::get(g_catMenu).filter.clear(); })
                    .val([n] { return util::fmt("%d", n); });
                break;
            }
        }
        if (!m.items.empty()) peopleLinks(m, {"Eyebrows", "Lashes"}, true);  // 1.3.9
        if (m.items.empty()) m.info("Play as Jason or Lucia", "Makeup is listed for the character you play.");
        else
            // 1.3.2 (Nate: "add a remove makeup option"): every makeup piece off (lipstick, blush, eyeshadow, liner, nails
            // stay as they are). Undo puts it back.
            m.action("Remove My Makeup", "Takes off every piece of makeup the character wears now. Undo puts it back.", [] {
                jobs::post("Removing makeup", [] {
                    const Ped p = game::me();
                    if (!alive(p)) return;
                    std::vector<metaped::Worn> on;
                    metaped::worn(p, &on, nullptr);
                    int n = 0;
                    for (const metaped::Worn& x : on) {
                        // The Wardrobe's makeup pieces, and any piece in a makeup place (lipstick, eye shadow, liner,
                        // blush). A failsafe rebuild in Nate's log 18 s after one use was looked into: the same removal a
                        // moment later passed the game's next save check (head and body there), so it wasn't the cause.
                        const CatItem* c = catalog(x.item);
                        const std::string mn = util::lower(metaped::name(x.cat));
                        const bool makeup = (c && std::string(kCats[c->cat].name) == "Makeup") || mn.rfind("makeup", 0) == 0 ||
                                            mn.find("blush") != std::string::npos || mn.find("lipstick") != std::string::npos ||
                                            mn.find("eyeshadow") != std::string::npos || mn.find("eyeliner") != std::string::npos;
                        if (makeup && metaped::removeItem(p, x.item, nullptr)) {
                            ++n;
                            util::log("wardrobe: Remove My Makeup: %s (%08X, %s) off", itemName(x.item).c_str(), x.item, mn.c_str());
                        }
                    }
                    util::log("wardrobe: Remove My Makeup: %d pieces off", n);
                    if (n) util::toast("Makeup off (%d pieces)", n);
                    else util::notify("No makeup the game lists as makeup is on right now.");
                    ui::refresh();
                });
            }).markNew("1.3.2");
    };
    return id;
}

// ---- One wardrobe for any ped (0.10.0, GitHub issue #1) -------------------------------------------------------------
// Jason and Lucia dress from their wardrobe (above). Every other ped (an NPC, a ped you spawned, a model you became in
// Peds) has no wardrobe: its look is a list of MetaPed pieces, so this side works on that list directly, through the
// game's own code (metaped.cpp, nvianin's path from issue #1):
//   - Wearing Now reads every piece (item, category, and its key from the game's record of it) and takes one off by
//     its item (RemoveMetaPedItem);
//   - a piece goes on after the game loaded it (key, request, poll), with what it covers taken off first;
//   - before the engine's first change to a ped its look is saved (keys), so Put Clothes Back can put it back exactly;
//   - outfits are lists of keys per model name; Dress Like Me copies keys from one ped to another.
// Whose look: the ped you control (Wardrobe, followed through model changes) or the NPC Inspector's ped. Per-ped state
// is keyed by the ped's handle and checked against its model, and dropped when the ped is gone.
enum class Live { Self, Npc, Story };  // Story (#40): Jason's or Lucia's own ped, from their Wardrobe page
Live g_liveMode = Live::Self;
Ped g_npc;                     // the NPC Inspector's ped, for Live::Npc
int g_liveMenu = -1, g_liveWearing = -1, g_liveClothing = -1, g_liveBody = -1, g_liveCat = -1, g_liveOutfits = -1, g_liveLooks = -1;
int g_outfitSave = -1, g_outfitDelete = -1;  // the outfit slots' Save Current As... and Delete pages
// Extra Pieces (0.11.0): the pieces outside the catalog, grouped (a category, -2 story outfit pieces, -3 phone cases,
// -1 the kit pieces the game's tables don't place), for Jason / Lucia (g_extraStory) or the live pages' ped.
int g_extraMenu = -1, g_extraCat = -1, g_extraGroup = -1;
int g_findMenu = -1;  // 1.4.1: Search All Clothing's results
void findRow(ui::Menu& m, bool story);
void findRows(ui::Menu& m);
void findType();
bool g_extraStory = false;
int g_liveCatIdx = 0;
bool g_liveAllGenders = false;
bool g_liveKeep = false;       // the NPC Stay Undressed row (a copy of the ped's state: entries can be dropped)
Ped g_lastMe;                  // the ped you control, last time the menus looked (a model change refreshes them)
constexpr double kLoadWait = 6.0;        // seconds for one piece to load
constexpr double kLoadWaitMany = 10.0;   // for an outfit
// An extra piece (0.12.0): all the items it can go on by are asked for together, and this is the wait for all of them.
// In game (Vodka, 2026-12-13) every key that loaded did in under a second and the ones that didn't never did in 6 s, so
// 6 s per key (and 3 s per other item, one after another) only kept the job queue blocked. Since the kit pins, a key
// whose item the game doesn't know is never asked for, so only known pieces wait: 6 s for all of a pick's items together,
// as a piece from a kit just registered can be the first read of its files from disk.
constexpr double kLoadWaitExtra = 6.0;
constexpr double kLoadGrace = 1.5;       // once one of its items is in, how much longer the better ones get (they are asked again each second)
constexpr int kOutfitSlots = 15;  // saved outfits of any model (slot.N) and each story character's (jason_N): at first
constexpr int kMoreSlots = 5, kMostSlots = 200;  // Add More Slots adds 5, up to 200 (0.11.0)

struct Saved { uint32_t item = 0, cat = 0; metaped::PieceKey key; bool keyed = false; };
struct PedState {
    Ped ped;
    uint64_t model = 0;
    bool snapped = false;
    std::vector<Saved> original;    // the look before the engine's first change
    std::vector<uint32_t> added;    // pieces the engine put on (shown as such in Wearing Now)
    bool keep = false;              // Stay Undressed for this NPC (you: g_keep)
    int look = -1;                  // the character look the engine last put on it (looks.cpp; -1 none since)
    int originalLook = -1;          // the character look it wore before the engine's first change, when known (-1 not known)
    double keepNext = 0, keepWin = 0;
    int keepCount = 0;
    // 0.12.1: the costume set the engine put on (dressCostume): its suit, the head that went on with it, and what the head
    // took the place of (a mask, a balaclava, a hat), put back when the set comes off
    uint32_t costume = 0, costumeHead = 0;
    std::vector<metaped::Worn> underCostume;
};
// By the whole ped handle (std::map: a toggle keeps a pointer to an entry's keep). Not by its first half alone: in this
// build that half is the same for every ped of a session (2026-12-09), so all peds shared one state and each ped
// touched (a Saved NPCs helper too) wiped the last one's: the look the engine put on, the clothes to put back.
using PedKey = std::pair<uint64_t, uint64_t>;
inline PedKey pedKey(const Ped& p) { return {p.a, p.b}; }
std::map<PedKey, PedState> g_peds;
double g_pedsClean = 0;

Ped liveTarget() { return g_liveMode == Live::Self || (g_liveMode == Live::Story && session::ownPed()) ? game::me() : g_liveMode == Live::Story ? persPed() : g_npc; }
bool alive(const Ped& p) { return game::exists(p) && !PED::IS_PED_DEAD_OR_DYING(p, TRUE); }
bool storyPedNow(const Ped& p) {
    const std::string n = controlledName(p);
    return n == "Jason" || n == "Lucia";
}
std::string pedLabel(const Ped& p) {
    if (!game::exists(p)) return i18n::tr("none");
    const std::string n = controlledName(p);
    return n == "Jason" || n == "Lucia" ? i18n::name("category", n.c_str(), n) : models::prettyName(n);
}
PedState& stateOf(const Ped& p) {
    PedState& st = g_peds[pedKey(p)];
    const uint64_t m = game::modelOf(p);
    if (st.model != m || st.ped != p) {  // a new ped in a reused handle, or a model change: start again
        st = PedState{};
        st.ped = p;
        st.model = m;
    }
    return st;
}
std::vector<uint32_t>& addedOn(const Ped& p) { return stateOf(p).added; }
// The character look the engine last put on p, -1 none (read without making a state for the ped).
int lastLook(const Ped& p) {
    const auto it = g_peds.find(pedKey(p));
    return it != g_peds.end() && it->second.ped == p && it->second.model == game::modelOf(p) ? it->second.look : -1;
}

// The body of the ped the pages work on, read once per ped (not once per catalog item): its gender as the game's key
// builder takes it (0 / 1; -1 unknown), and IS_PED_MALE for the catalog's gender tags when that's unknown.
Ped g_gPed;
uint64_t g_gModel = 0;
bool g_gMale = true;
int g_gKey = -1;
int g_countsFor = -1;
std::vector<int> g_counts;
struct Body { bool male; int key; };
Body liveBody() {
    const Ped p = liveTarget();
    if (!game::exists(p)) return {true, -1};
    const uint64_t m = game::modelOf(p);
    if (p != g_gPed || m != g_gModel) {
        g_gPed = p;
        g_gModel = m;
        g_gMale = PED::IS_PED_MALE(p) != FALSE;
        g_gKey = metaped::bodyGender(p);
    }
    return {g_gMale, g_gKey};
}
// Which catalog pieces have a version for a body (by key gender): the game's key builder, once per gender per session.
// The catalog's own gender tags miss most cosmetics (hair and brow colours have none), so this is what the lists use.
const std::vector<char>* versions(int key) {
    static std::vector<char> v[2];
    static bool done[2] = {false, false};
    if (key < 0 || key > 1) return nullptr;
    if (!done[key]) {
        if (!metaped::canWear(nullptr)) return nullptr;
        v[key].assign(size_t(kItemCount), 0);
        int n = 0;
        for (int i = 0; i < kItemCount; ++i) n += v[key][size_t(i)] = metaped::itemFits(kItems[i].id, key) == 1;
        done[key] = true;
        util::log("wardrobe: %d of %d catalog pieces have a version for body %d", n, kItemCount, key);
    }
    return &v[key];
}
bool fitsBody(int i, const Body& b) { return g_liveAllGenders || genderFits(kItems[i], b.male, b.key); }  // as fits() (#76)
const std::vector<int>& liveCounts(const Body& b) {
    const int key = (b.male ? 1 : 0) | (g_liveAllGenders ? 2 : 0) | ((b.key + 1) << 2);
    if (key != g_countsFor) {
        g_countsFor = key;
        g_counts.assign(size_t(kCatCount), 0);
        for (int i = 0; i < kItemCount; ++i)
            if (kItems[i].cat < kCatCount && fitsBody(i, b) && !isBody(kItems[i].id)) ++g_counts[kItems[i].cat];
    }
    return g_counts;
}

// A piece's name: the catalog's, else its category ("jackets piece 0x12345678").
// 1.3.9 (Hanna: "is removing tattoos from existing peds a thing", and she saw only "Not removable" rows named by a code):
// what a piece outside the Wardrobe's lists is, from the game's own catalogue pieces seen in the same place on anyone
// (a catalogue tattoo shows which places hold tattoos). 0 not known, 1 tattoo, 2 makeup, 3 brows or facial hair, 4 nails.
std::map<uint32_t, int> g_catKind;
int catKind(uint32_t cat) {
    if (const places::Place* pl = places::find(cat)) return int(pl->kind) <= 4 ? int(pl->kind) : 0;
    const auto it = g_catKind.find(cat);
    return it == g_catKind.end() ? 0 : it->second;
}
void learnKinds(const std::vector<metaped::Worn>& w) {
    for (const metaped::Worn& x : w) {
        const CatItem* c = x.item && x.cat ? catalog(x.item) : nullptr;
        if (!c) continue;
        const std::string n = kCats[c->cat].name;
        const int k = n == "Tattoos" ? 1 : n == "Makeup" ? 2 : (n == "Eyebrows" || n == "Facial Hair") ? 3 : n == "Nails" ? 4 : 0;
        if (k && !g_catKind.count(x.cat) && !places::find(x.cat)) {
            g_catKind[x.cat] = k;
            util::log("wardrobe: the place %s holds %s (seen with %08X)", metaped::name(x.cat).c_str(), k == 1 ? "tattoos" : k == 2 ? "makeup" : k == 3 ? "brows or facial hair" : "nails", x.item);
        }
    }
}
const char* kindWord(int k) { return k == 1 ? "Tattoo" : k == 2 ? "Makeup" : k == 3 ? "Brows / Facial Hair" : k == 4 ? "Nails" : nullptr; }
std::string pieceName(uint32_t item, uint32_t cat) {
    if (const CatItem* c = catalog(item)) return label(*c);
    if (const ExtraItem* x = extra(item)) return xlabel(*x);
    if (const places::Place* pl = places::find(cat)) return i18n::tr(pl->label.c_str());  // "Tattoo: upper left arm"
    if (const char* k = kindWord(catKind(cat))) return util::fmt("%s %08X", i18n::tr(k).c_str(), item);
    if (util::lower(metaped::name(cat)).find("tattoo") != std::string::npos) return util::fmt("%s %08X", i18n::tr("Tattoo").c_str(), item);
    std::string n = metaped::name(cat);
    for (const char* pre : {"proxy", "alt"})
        if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
    // 2.0.0 beta 4.1 (Nate, 27 Dec): a plain name for a piece no list of ours has, whoever put it on
    static const std::map<std::string, const char*> kPlain = {
        {"undies", "Underwear"}, {"bras", "Bra"}, {"lingerie", "Lingerie"}, {"shirts", "Shirt"}, {"tshirts", "T-Shirt"}, {"tanktops", "Tank Top"}, {"sweatshirts", "Sweatshirt"},
        {"hoodies", "Hoodie"}, {"jackets", "Jacket"}, {"coats", "Coat"}, {"vests", "Vest"}, {"gilets", "Vest"}, {"dress", "Dress"}, {"costume", "Costume"},
        {"cycling", "Cycling Suit"}, {"pants", "Pants"}, {"shorts", "Shorts"}, {"skirts", "Skirt"}, {"shoes", "Shoes"}, {"boots", "Boots"}, {"socks", "Socks"},
        {"gloves", "Gloves"}, {"hats", "Hat"}, {"helmets", "Helmet"}, {"masks", "Mask"}, {"shades", "Glasses"}, {"goggles", "Goggles"}, {"headphones", "Headphones"},
        {"haircaps", "Hair Cap"}, {"hairaccessories", "Hair Accessory"}, {"bandanas", "Bandana"}, {"neckwear", "Neckwear"}, {"necklaces", "Necklace"},
        {"rings", "Ring"}, {"bracelets", "Bracelet"}, {"watches", "Watch"}, {"piercings", "Piercing"}, {"badges", "Badge"}, {"pins", "Pin"}, {"patches", "Patch"},
        {"beltbuckles", "Belt Buckle"}, {"suspenders", "Suspenders"}, {"aprons", "Apron"}, {"backpacks", "Backpack"}, {"handbags", "Handbag"},
        {"dufflebags", "Duffle Bag"}, {"slings", "Sling"}, {"bagstraps", "Bag Strap"}, {"wings", "Wings"}, {"wraps", "Head Wrap"}};
    if (const auto plain = kPlain.find(n); plain != kPlain.end()) return util::fmt(i18n::tr("%s (not in our lists)").c_str(), i18n::tr(plain->second).c_str());
    if (n == util::fmt("%08X", cat)) return util::fmt(i18n::tr("Unnamed piece %08X").c_str(), item);  // its place has no known name
    return util::fmt(i18n::tr("%s piece %08X").c_str(), n.c_str(), item);
}

// What a ped wears, one row per piece (the game's alt / proxy copies of a piece share its item), body and face left out.
// Only clothing, accessories, hair and beards (metaped::listable), catalog pieces, and pieces the engine put on: a piece in
// a category the engine doesn't know may be part of the body (0.10.0: in game, 2026-12-08, cs_mandy's skin parts were
// listed here, and taking one off left a hole in her), so it's never offered, taken off, saved or copied.
std::vector<Piece> piecesOn(const Ped& p, std::string* why) {
    std::vector<Piece> out;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, why)) return out;
    const auto st = g_peds.find(pedKey(p));
    const std::vector<uint32_t>* added = st != g_peds.end() && st->second.ped == p ? &st->second.added : nullptr;
    for (const metaped::Worn& x : w) {
        if (!x.item || bodyPiece(x.item, x.cat)) continue;
        if (!metaped::listable(x.cat) && !catalog(x.item) && !(added && std::find(added->begin(), added->end(), x.item) != added->end())) continue;
        bool dup = false;
        for (Piece& q : out)
            if (q.item == x.item) {
                dup = true;
                if (!q.keyed && x.keyAt >= 0) q.key = x.key, q.keyed = true;
            }
        if (!dup) out.push_back({x.item, x.cat, x.key, x.keyAt >= 0});
    }
    return out;
}
// 1.3.9: the pieces Wearing Now lists outside the Wardrobe's lists, in the log once per change: place, item and what the row
// says, so a place that still has no name can be looked up from a player's log.
void logUnlisted(const Ped& p, const std::vector<Piece>& v) {
    std::string l;
    for (const Piece& q : v) {
        const places::Place* pl = places::find(q.cat);
        l += util::fmt(" %08X(%s):%08X", q.cat, pl ? pl->key.c_str() : "no name", q.item);
    }
    static std::string last;
    if (l == last) return;
    last = l;
    if (!l.empty()) util::log("wardrobe: on %s outside the Wardrobe's lists:%s", pedLabel(p).c_str(), l.c_str());
}
std::vector<Piece> piecesUnlisted(const Ped& p, int* bodyParts) {
    std::vector<Piece> out;
    if (bodyParts) *bodyParts = 0;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, nullptr)) return out;
    learnKinds(w);
    const auto st = g_peds.find(pedKey(p));
    const std::vector<uint32_t>* added = st != g_peds.end() && st->second.ped == p ? &st->second.added : nullptr;
    for (const metaped::Worn& x : w) {
        // 1.3.9 (Nate's log: 8 of the 11 rows he took off were settings of the body's shape, like the weight of the thighs)
        if (metaped::bodyPart(x.cat) || (places::ofTheBody(x.cat) && !catalog(x.item))) { if (bodyParts) ++*bodyParts; continue; }
        if (!x.item || metaped::listable(x.cat) || catalog(x.item) || (added && std::find(added->begin(), added->end(), x.item) != added->end())) continue;
        bool dup = false;
        for (const Piece& q : out) dup = dup || q.item == x.item;
        if (!dup) out.push_back({x.item, x.cat, x.key, x.keyAt >= 0});
    }
    logUnlisted(p, out);
    return out;
}

// The pieces each character look of a model was seen to put on (items, sorted), learned whenever the engine puts a look
// on. A story model's own pieces have no key the game keeps (in game, 2026-12-08: cs_mandy's 34 pieces, none keyed), so
// they can't be put back one by one; Put Clothes Back puts such a ped back into the look it wore instead (0.10.0).
std::map<uint64_t, std::map<int, std::vector<uint32_t>>> g_lookItems;  // model key -> look -> its items
std::vector<uint32_t> itemSet(std::vector<uint32_t> v) {
    std::sort(v.begin(), v.end());
    v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}
int knownLook(uint64_t model, const std::vector<uint32_t>& items) {
    const auto m = g_lookItems.find(model);
    if (m == g_lookItems.end() || items.empty()) return -1;
    const std::vector<uint32_t> want = itemSet(items);
    for (const auto& [look, have] : m->second)
        if (have == want) return look;
    return -1;
}
std::vector<uint32_t> originalItems(const PedState& st) {
    std::vector<uint32_t> v;
    for (const Saved& s : st.original) v.push_back(s.item);
    return v;
}

// Before the engine's first change to a ped: remember its look (Put Clothes Back).
void snapshot(const Ped& p) {
    PedState& st = stateOf(p);
    if (st.snapped) return;
    std::string why;
    const std::vector<Piece> on = piecesOn(p, &why);
    if (on.empty() && !why.empty()) return;  // unreadable now: try again at the next change
    st.original.clear();
    int keyed = 0;
    for (const Piece& q : on) {
        st.original.push_back({q.item, q.cat, q.key, q.keyed});
        keyed += q.keyed;
    }
    st.snapped = true;
    st.originalLook = knownLook(st.model, originalItems(st));
    util::log("wardrobe: saved the look of %s: %zu pieces, %d with their own key%s", pedLabel(p).c_str(), on.size(), keyed,
              st.originalLook >= 0 ? util::fmt(", its look %d", st.originalLook).c_str() : "");
}

// Every LOD, as the game's own StreamAndEquipItem asks for it (key byte 10).
metaped::PieceKey allLods(metaped::PieceKey k) {
    k.hi = (k.hi & ~0x00FF0000u) | 0x000F0000u;
    return k;
}
// Extra Pieces picks (0.12.0): the newest pick, and the one the running job is for (0: not a pick, never cancelled). A
// pick made while another still waits for the game to load supersedes it: the older one stops waiting and says nothing.
unsigned g_pickGen = 0, g_jobPick = 0;
struct Pick { PedKey ped; uint32_t id = 0, pack = 0; unsigned gen = 0; bool active = false; };
Pick g_pick;  // the newest pick, while its job is queued or running
bool superseded() { return (g_jobPick && g_jobPick != g_pickGen) || previewLeft() || (g_viewLive && g_viewLeft && g_viewLeft()); }
// Keys of extra pieces the game didn't load within the wait this session (0.12.0): picked again, such a piece is only
// checked and asked for once, not waited for (in game, the same costume picked again waited 6 s each time).
// 2.0.0 beta 12 (Nate, 28 Dec; his log, 23:44:36 to 23:52:57: a hairstyle that didn't come in once was given up on until a restart, and
// said so at each of eight picks): held for kNotAgain seconds after it was waited for, then it's waited for again; said once.
std::map<std::pair<uint64_t, uint32_t>, double> g_neverLoaded;
constexpr double kNotAgain = 20.0, kNotAgainMany = 120.0;  // (many: an outfit or a character, which isn't to be held up by it)
std::map<uint32_t, double> g_notLoadedSaid;
inline std::pair<uint64_t, uint32_t> keyId(const metaped::PieceKey& k) { return {k.lo, k.hi}; }

// Worker fiber: ask the game for every key, then wait (polling every 100 ms) until all are loaded or `limit` passes.
// Kit pins (0.12.0, in game on Vodka and in the 1.0.2.1 executable, research/wardrobe/NOTES.md): the game knows a piece
// outside the catalog only while a kit that defines it is registered: its global kit (character_kits_streamed.zmt, always
// in: the catalog and about a third of the NPC kit pieces) or the kit of a ped model in use. Asking for a piece's key
// doesn't bring its kit in; the request is taken and its entry fails for good ("not loaded after 6 s"). So before a key is
// asked for, its item is checked with the game's key builder and, when the game doesn't know it, a kit that defines it is
// registered by asking for look 0 of that kit's ped model, the way a ped of that model does. The kit stays registered
// while it's asked for again every few seconds (pinTick), so what was put on can be put on again.
constexpr double kPinWait = 8.0;    // seconds for one model's kit to come in (the first read is from disk)
constexpr double kPinTotal = 12.0;  // for all of an item's models
constexpr double kPinWaitPeople = 1.0, kPinTotalPeople = 1.5;  // 1.3.9: a piece of the game's people has another way (offAWearer)
constexpr double kWearerTotal = 2.5, kLoadWaitPeople = 3.0;  // that way's time, and then for its files
constexpr double kPinKeep = 3.0;    // a pinned kit is asked for again this often
constexpr size_t kPinMax = 24;      // pins kept (the least recently used goes)
constexpr double kPinIdle = 120.0;  // a pin none of whose pieces is on a ped the engine dressed for this long is let go
constexpr double kPinCheck = 10.0;  // how often that is looked at (one read of the pieces of each such ped)
constexpr size_t kPinItems = 64;    // pieces remembered per pin (the newest)
// items: the pieces it was pinned for (a kit defines many; only these are looked for on the peds). used: when one of them
// was last seen on a ped the engine dressed (or the pin was asked for).
struct Pin { uint64_t model; double used, nextAsk; std::vector<uint32_t> items; };
std::vector<Pin> g_pins;
double g_pinCheckAt = 0;
std::string g_kitNote;  // why the last piece's kit didn't come in, for wearOnPed's message (worker fiber)
void keepPin(uint64_t model, uint32_t item) {
    const double now = util::now();
    for (Pin& x : g_pins)
        if (x.model == model) {
            x.used = now;
            if (std::find(x.items.begin(), x.items.end(), item) == x.items.end()) x.items.push_back(item);
            if (x.items.size() > kPinItems) x.items.erase(x.items.begin());
            return;
        }
    if (g_pins.size() >= kPinMax)
        g_pins.erase(std::min_element(g_pins.begin(), g_pins.end(), [](const Pin& a, const Pin& b) { return a.used < b.used; }));
    g_pins.push_back({model, now, now + kPinKeep, {item}});
}
// UI fiber, every frame: the pinned kits asked for again, so the game keeps them registered. A model the game no longer
// has (0) is let go; the loader switched off (-1) lets every pin go (nothing more can be asked for this session).
void pinTick(double now) {
    for (size_t i = 0; i < g_pins.size();) {
        Pin& x = g_pins[i];
        if (now < x.nextAsk) { ++i; continue; }
        x.nextAsk = now + kPinKeep;
        std::string why;
        const int r = looks::pinKit(x.model, &why);
        if (r > 0) { ++i; continue; }
        util::log("wardrobe: kit pin for model %016llX let go: %s", (unsigned long long)x.model, why.c_str());
        if (r < 0) { g_pins.clear(); break; }
        g_pins.erase(g_pins.begin() + std::ptrdiff_t(i));
    }
}
// UI fiber, every kPinCheck seconds while a kit is pinned: a pin is kept while one of its pieces is on you or on a ped
// The engine dressed (read off the ped; the engine's own record of what it put on when the ped can't be read). One that
// hasn't been needed for kPinIdle is let go, so the game can drop that kit again: before, up to 24 kits stayed in memory
// and were asked for every 3 s for the rest of the session. Picked again, a piece pins its kit again.
void pinsInUse(double now) {
    if (g_pins.empty() || now < g_pinCheckAt) return;
    g_pinCheckAt = now + kPinCheck;
    std::vector<uint32_t> on;
    std::vector<metaped::Worn> w;
    auto read = [&](const Ped& p, const std::vector<uint32_t>* added) {
        if (metaped::worn(p, &w, nullptr)) {
            for (const metaped::Worn& x : w) if (x.item) on.push_back(x.item);
        } else if (added) {
            on.insert(on.end(), added->begin(), added->end());
        }
    };
    const Ped me = game::me();
    if (game::exists(me)) read(me, nullptr);
    for (const auto& [h, st] : g_peds)
        if (st.ped != me && game::exists(st.ped)) read(st.ped, &st.added);
    std::sort(on.begin(), on.end());
    for (size_t i = 0; i < g_pins.size();) {
        Pin& x = g_pins[i];
        if (std::any_of(x.items.begin(), x.items.end(), [&on](uint32_t it) { return std::binary_search(on.begin(), on.end(), it); })) x.used = now;
        if (now - x.used < kPinIdle) { ++i; continue; }
        util::log("wardrobe: kit pin for model %016llX let go: none of its %zu piece%s worn for %.0f s", (unsigned long long)x.model, x.items.size(),
                  x.items.size() == 1 ? "" : "s", now - x.used);
        g_pins.erase(g_pins.begin() + std::ptrdiff_t(i));
    }
}
// A piece the game already knows because a pinned kit defines it: that pin is kept for it too.
void notePinned(uint32_t item) {
    if (g_pins.empty()) return;
    for (uint64_t m : kitPins(item))
        for (const Pin& x : g_pins)
            if (x.model == m) return keepPin(m, item);
}
void sameSexFirst(const Ped& p, std::vector<uint64_t>* models) {
    auto man = [](uint64_t m) { const char b = wearlook::bodyOf(m); return b == 'm' || b == 'M'; };
    const uint64_t of = game::modelOf(p);
    const int lead = game::leadOfModel(of);
    const bool him = lead >= 0 ? lead == 1 : man(of);
    std::stable_partition(models->begin(), models->end(), [&](uint64_t m) { return man(m) == him; });
}
// 1.3.9: the other way for a piece of the game's people whose kit didn't come in by itself: the way Body Hair From Someone works
// (Nate's log of 24 Dec: every one of those went on). Somebody who wears it is made, hidden: the game then has their kit and
// files in, and the piece's own key can be read off them. True when the game can put it on now.
std::map<uint32_t, metaped::PieceKey> g_theirKey;  // a piece's key as read off somebody who wears it
bool g_pinsNoUse = false;  // this session a kit came in only this way: the first one isn't waited for any more
bool offAWearer(uint32_t item, int g, const Ped& p, const std::vector<uint64_t>& models) {
    const double t0 = util::now();
    int asked = 0;
    bool ok = false;
    for (int look = 0; look < 4; ++look)  // everyone's first look, then the next ones
        for (uint64_t m : models) {
            if (ok || superseded() || !game::exists(p) || util::now() - t0 >= kWearerTotal) break;
            const int has = looks::countOf(p, m);
            if (look && look >= has) continue;
            ++asked;
            std::vector<metaped::Worn> v;
            wearlook::piecesOfModel(m, has > 0 ? look : -1, &v, [&](const Ped& h) {  // while they're there
                metaped::worn(h, &v, nullptr);
                for (const metaped::Worn& x : v)
                    if (x.item == item && x.keyAt >= 0 && x.key.lo) g_theirKey[item] = x.key, ok = true;
                ok = ok || metaped::itemFits(item, g) == 1;
                const auto k = g_theirKey.find(item);
                if (k == g_theirKey.end()) return;
                metaped::requestPiece(k->second, nullptr);  // held for whoever it goes on before they go
                for (int i = 0; i < 10 && metaped::pieceLoaded(k->second) != 1; ++i) WAIT(50);
            });
            if (ok) keepPin(m, item);
        }
    util::log("wardrobe: kit for %08X: %s off a hidden ped of somebody who wears it (%d made, %.1f s)", item,
              !ok ? "not found" : g_theirKey.count(item) ? "its key read" : "registered", asked, util::now() - t0);
    return ok;
}
// Worker fiber: true when the game knows `item` for body gender g, registering a kit that defines it first if it doesn't.
// 1.4.1: who may wear a piece nobody is known to wear: the people who wear its other colors (the rows of its name, or of its group
// under Hair & Body), the ones who wear most of them first, then the ones who wear its model (kKitMaybe). On the pieces whose
// wearer is known, one of the first eight has it for 6 in 10, one of the first 24 for 7 in 10.
// of: name << 8 | gender; sure: a model -> pieces its kit has; any: whoever wears the most different pieces, when that's not enough
struct Likely { std::map<uint32_t, std::vector<uint64_t>> of; std::map<uint64_t, std::vector<uint32_t>> sure; std::vector<uint64_t> any; };
uint32_t likelyKey(const ExtraItem& x) { return x.kind == kExtraPerson ? uint32_t(x.variant) << 8 | 0x80u : uint32_t(x.name) << 8 | x.gender; }
const Likely& likely() {
    static Likely l;
    if (!l.of.empty()) return l;
    std::map<uint32_t, std::map<uint64_t, int>> n;
    std::map<uint64_t, int> all;
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& x = kExtras[i];
        if (x.kind != kExtraNpcKit && x.kind != kExtraPerson) continue;
        for (const KitPin* it = std::lower_bound(kKitPins, kKitPins + kKitPinCount, x.item, [](const KitPin& a, uint32_t b) { return a.item < b; });
             it != kKitPins + kKitPinCount && it->item == x.item; ++it) {
            if (!it->model) continue;
            ++n[likelyKey(x)][it->model], ++all[it->model];
            auto& s = l.sure[it->model];
            if (s.size() < 3) s.push_back(x.item);
        }
    }
    auto most = [](const std::map<uint64_t, int>& who, std::vector<uint64_t>* out) {
        std::vector<std::pair<uint64_t, int>> v(who.begin(), who.end());
        std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        for (const auto& w : v) out->push_back(w.first);
    };
    for (const auto& [k, who] : n) most(who, &l.of[k]);
    most(all, &l.any);
    for (const KitMaybe& m : kKitMaybe) {
        if (!m.model) continue;
        auto& v = l.of[uint32_t(m.name) << 8 | m.gender];
        if (std::find(v.begin(), v.end(), m.model) == v.end()) v.push_back(m.model);
    }
    return l;
}
// Whether model's kit is in: every piece it's known to have can be asked for (1), not yet (0), nothing known of it (-1).
bool knownNow(uint32_t item) { return metaped::itemFits(item, 0) != 0 || metaped::itemFits(item, 1) != 0; }  // for either body
#ifdef OBM_TEST
}  // namespace
bool simKitsSlow = false;  // the simulator: no kit is in before its time is up
namespace {
#endif
int kitIn(uint64_t model) {
#ifdef OBM_TEST
    if (simKitsSlow) return 0;
#endif
    const auto s = likely().sure.find(model);
    if (s == likely().sure.end()) return -1;
    return std::all_of(s->second.begin(), s->second.end(), knownNow) ? 1 : 0;
}
constexpr double kSearchOne = 1.5, kSearchBlind = 0.6, kSearchAll = 12.0;  // seconds: one model's kit, one nothing is known of, all of them
constexpr size_t kSearchMost = 40;
std::vector<uint64_t> likelyWearers(uint32_t item, const Ped& p) {
    std::vector<uint64_t> v;
    const ExtraItem* x = extra(item);
    if (!x) return v;
    if (const auto l = likely().of.find(likelyKey(*x)); l != likely().of.end()) v = l->second;
    if (x->kind == kExtraPerson) sameSexFirst(p, &v);
    for (uint64_t m : likely().any) {  // then the ones with the most different things on, of the body it's made for
        if (v.size() >= kSearchMost) break;
        const char b = wearlook::bodyOf(m);
        if ((!x->gender || (x->gender == 1) == (b == 'm' || b == 'M')) && std::find(v.begin(), v.end(), m) == v.end()) v.push_back(m);
    }
    if (v.size() > kSearchMost) v.resize(kSearchMost);
    return v;
}
std::map<uint32_t, size_t> g_searched;  // how many of its likely people were asked this session: the next pick carries on after them
// The search costs up to kSearchAll seconds, and nothing of theirs is touched before it's over. So only a pick of yours gets all of
// that, and it ends at once when you go back, close the menu, pick something else or save. An outfit, a character or a share code
// has a few seconds for all of its pieces together; a preview doesn't search. One that was cut short may be tried again right away.
constexpr double kSearchJob = 5.0, kSearchSay = 1.0;
bool g_searchCut = false, g_stopLooking = false;
unsigned g_searchJob = 0;    // the job that's searching (jobs::ran)
double g_searchSpent = 0;    // and for how long it did, all its pieces together
// Worker: brings in one likely wearer's kit after another until the game knows the piece. True when it does.
bool searchKit(uint32_t item, int g, const Ped& p) {
    g_searchCut = g_stopLooking = false;
    if (g_prevBusy) {
        g_searchCut = true, g_kitNote = "select it to look for somebody who wears it";
        return false;
    }
    if (g_searchJob != jobs::ran()) g_searchJob = jobs::ran(), g_searchSpent = 0;
    const bool pick = g_jobPick != 0;
    const double most = pick ? kSearchAll : kSearchJob - g_searchSpent;
    const int page = ui::isOpen() ? ui::currentMenu() : -1;
    auto left = [&] { return g_stopLooking || superseded() || (pick && page >= 0 && (!ui::isOpen() || ui::currentMenu() != page)); };
    const std::vector<uint64_t> who = likelyWearers(item, p);
    const double t0 = util::now();
    auto over = [&] { return util::now() - t0 >= most || !game::exists(p) || left(); };
    size_t& at = g_searched[item];
    if (at >= who.size()) at = 0;
    const size_t from = at;
    bool found = false, said = !pick;
    for (; at < who.size() && !over(); ++at) {
        const uint64_t model = who[at];
        const double tm = util::now();
        if (looks::pinKit(model, nullptr) <= 0) continue;
        for (;;) {
            const int in = kitIn(model);  // looked at first: the piece can only be missing for good once the kit is in
            if (metaped::itemFits(item, g) == 1) { found = true; break; }
            if (in == 1 || util::now() - tm >= (in < 0 ? kSearchBlind : kSearchOne) || over()) break;
            if (!said && util::now() - t0 >= kSearchSay) {
                said = true;
                util::notify(i18n::tr("%s: looking for somebody who wears it. Go back to stop.").c_str(), itemName(item).c_str());
            }
            WAIT(50);
        }
        if (found) break;
    }
    const double took = util::now() - t0;
    if (!pick) g_searchSpent += took;
    if (found) {
        const uint64_t model = who[at];
        whoFound({{item, model}});
        keepPin(model, item);
        util::log("wardrobe: kit for %08X: found with model %016llX, the %zu%s asked (%.1f s)", item, (unsigned long long)model, at - from + 1,
                  at == from ? "st" : at == from + 1 ? "nd" : at == from + 2 ? "rd" : "th", took);
        return true;
    }
    const bool stopped = left();
    g_searchCut = stopped || (!pick && at < who.size());
    g_kitNote = stopped ? "stopped looking for somebody who wears it" : "nobody who wears it was found yet; try again in a minute to look further";
    util::log("wardrobe: kit for %08X: nobody who wears it among %zu of %zu likely people (%.1f s)%s", item, at - from, who.size(), took,
              stopped ? ": stopped by you" : g_searchCut ? ": no more time in this job" : "");
    return false;
}
bool ensureKit(uint32_t item, int g, const Ped& p) {
    const int fits = metaped::itemFits(item, g);
    if (fits == 1) notePinned(item);
    if (fits != 0) return true;  // known (1), or the key builder can't be asked (-1): the load decides
    std::vector<uint64_t> models = kitPins(item);
    const bool people = personPiece(item);
    if (people) sameSexFirst(p, &models);  // 1.3.9: worn by both: the people of this body's sex first (a kit only has its own)
    g_searchCut = false;
    if (models.empty() && extra(item)) return searchKit(item, g, p);  // 1.4.1
    if (models.empty()) {
        g_kitNote = "no NPC kit the game has defines it for this body";
        util::log("wardrobe: kit for %08X: the game doesn't know it for gender %d and no kit to register is listed", item, g);
        return false;
    }
    const double t0 = util::now();
    if (people && g_theirKey.count(item)) {  // read already: the key is all it takes (as with Body Hair From Someone)
        looks::pinKit(models[0], nullptr);
        return true;
    }
    if (!people || !g_pinsNoUse) for (uint64_t model : models) {
        const double tm = util::now();
        double next = 0;
        int asks = 0;
        std::string why;
        while (util::now() - tm < (people ? kPinWaitPeople : kPinWait) && util::now() - t0 < (people ? kPinTotalPeople : kPinTotal) && game::exists(p) && !superseded()) {
            if (util::now() >= next) {
                const int r = looks::pinKit(model, &why);
                if (r <= 0) break;
                ++asks;
                next = util::now() + 1.0;
            }
            if (metaped::itemFits(item, g) == 1) {
                keepPin(model, item);
                util::log("wardrobe: kit for %08X: registered with model %016llX's kit in %.1f s (%d asks)", item, (unsigned long long)model,
                          util::now() - tm, asks);
                return true;
            }
            WAIT(100);
        }
        util::log("wardrobe: kit for %08X: model %016llX's kit didn't register it (%d asks, %.1f s)%s%s", item, (unsigned long long)model, asks,
                  util::now() - tm, why.empty() ? "" : ": ", why.c_str());
    }
    if (people && offAWearer(item, g, p, models)) return g_pinsNoUse = true;
    g_kitNote = "the NPC kit it comes from didn't load";
    return false;
}
// 2.0.0 beta 12 (Nate, 28 Dec: Andy's pigtails on a saved character wouldn't load; his log: asked for at 23:44:00 with the rest of her,
// their kit registered at 23:44:05, and never in after that). A piece the game doesn't know yet, whose kit is known here: false, and
// it's not to be asked for by its key, since that entry fails for good. Anything else is asked for as always.
bool mayAsk(const metaped::PieceKey& k) {
    const uint32_t item = uint32_t(k.lo);
    return catalog(item) || knownNow(item) || g_theirKey.count(item) || kitPins(item).empty();  // (known for the other body: its kit is in)
}
}  // namespace
bool mayAskPiece(const metaped::PieceKey& k) { return mayAsk(k); }
bool askPiece(const metaped::PieceKey& k) { return mayAsk(k) && metaped::requestPiece(k, nullptr); }
// Worker: for pieces about to be put on together: the kits they come from brought in first, all at once, for LIMIT seconds at most.
// Which of them may be asked for by their key now.
constexpr double kKitRetry = 60.0;
static std::map<std::pair<uint32_t, int>, std::pair<double, std::string>> g_kitFailed;  // (item, gender) -> when, why
std::vector<char> kitsFirst(const Ped& p, const std::vector<metaped::PieceKey>& keys, double limit) {
    std::vector<char> ok(keys.size(), 1);
    struct Out { size_t at; std::vector<uint64_t> models; size_t model = 0; double since = 0, next = 0; };
    std::vector<Out> out;
    for (size_t i = 0; i < keys.size(); ++i) {
        const uint32_t item = uint32_t(keys[i].lo);
        if (mayAsk(keys[i])) { if (!catalog(item)) notePinned(item); continue; }
        ok[i] = 0;
        if (const auto f = g_kitFailed.find({item, int((keys[i].hi & 0xFFu) >> 4)}); f != g_kitFailed.end() && util::now() - f->second.first < kKitRetry) {  // a moment ago it didn't come
            for (uint64_t m : kitPins(item)) { looks::pinKit(m, nullptr); break; }
            continue;
        }
        Out o{i, kitPins(item)};
        if (personPiece(item)) sameSexFirst(p, &o.models);
        out.push_back(std::move(o));
    }
    const double t0 = util::now();
    std::string in, not_;
    while (!out.empty() && game::exists(p)) {
        const double now = util::now();
        for (size_t n = out.size(); n-- > 0;) {
            Out& o = out[n];
            const uint32_t item = uint32_t(keys[o.at].lo);
            if (o.since > 0 && now - o.since > 1.0 && o.model + 1 < o.models.size()) ++o.model, o.since = 0, o.next = 0;
            if (o.since <= 0) o.since = now;
            if (now >= o.next) o.next = now + 1.0, looks::pinKit(o.models[o.model], nullptr);
            if (!mayAsk(keys[o.at])) continue;
            keepPin(o.models[o.model], item);
            ok[o.at] = 1, in += util::fmt(" %08X", item);
            out.erase(out.begin() + std::ptrdiff_t(n));
        }
        if (out.empty() || util::now() - t0 >= limit) break;
        WAIT(50);
    }
    for (const Out& o : out) {  // one of the game's people that wears it has it with them (1.3.9), for a few seconds in all
        const uint32_t item = uint32_t(keys[o.at].lo);
        if (personPiece(item) && util::now() - t0 < limit + 2.0 && game::exists(p) && offAWearer(item, int((keys[o.at].hi & 0xFFu) >> 4), p, o.models)) { ok[o.at] = 1, in += util::fmt(" %08X", item); continue; }
        not_ += util::fmt(" %08X", item), g_kitFailed[{item, int((keys[o.at].hi & 0xFFu) >> 4)}] = {util::now(), "the NPC kit it comes from didn't load"};
    }
    if (!in.empty() || !not_.empty())
        util::log("wardrobe: kits brought in before their pieces are asked for, %.1f s:%s%s%s", util::now() - t0, in.empty() ? " none" : in.c_str(), not_.empty() ? "" : "; not in yet, so not asked for:", not_.c_str());
    return ok;
}
namespace {
std::vector<char> loadAll(const std::vector<metaped::PieceKey>& keys, double limit, const Ped& p, int* asks) {
    std::vector<char> ok(keys.size(), 0), refused(keys.size(), 0);
    // pieces outside the catalog: their kit registered first, and a key the game can't know isn't asked for at all
    for (size_t i = 0; i < keys.size(); ++i) {
        const uint32_t item = uint32_t(keys[i].lo);
        if (catalog(item) || metaped::pieceLoaded(keys[i]) == 1) continue;
        if (!ensureKit(item, int((keys[i].hi & 0xFFu) >> 4), p)) refused[i] = 1;
    }
    const double t0 = util::now();
    double nextAsk = 0;
    for (;;) {
        bool all = true;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (ok[i] || refused[i]) continue;
            if (metaped::pieceLoaded(keys[i]) == 1) ok[i] = 1;
            else all = false;
        }
        if (all || util::now() - t0 >= limit || !game::exists(p) || superseded()) break;
        if (util::now() >= nextAsk) {
            for (size_t i = 0; i < keys.size(); ++i)
                if (!ok[i] && !refused[i] && !metaped::requestPiece(keys[i], nullptr)) refused[i] = 1;
            if (asks) ++*asks;
            nextAsk = util::now() + 1.0;
        }
        WAIT(g_viewLive ? 0 : 100);
    }
    return ok;
}
// Worker fiber (0.12.0): an extra piece's keys, best first, asked for together. mode per key: 2 waited for up to `limit`
// seconds, 1 checked and asked for once (a key that didn't load earlier this session), 0 left out (tried already). It
// stops as soon as the best key that can still come is in, kLoadGrace after any key is in, or when the game refuses
// them all. *timedOut: the wait ran its whole length (the keys still out never came in time).
// Before any key is asked for, its NPC kit is registered (ensureKit, as loadAll does); a key whose kit didn't come in is
// never asked for (*kitless). A kit that didn't come in isn't waited for again for kKitRetry seconds. *kitSeconds: the
// time that took (not counted in `limit`: a kit's first read is from disk).
std::vector<char> loadBest(const std::vector<metaped::PieceKey>& keys, const std::vector<char>& mode, double limit, const Ped& p, int* asks, bool* timedOut,
                           std::vector<char>* kitless, double* kitSeconds) {
    std::vector<char> ok(keys.size(), 0), refused(keys.size(), 0);
    const double tk = util::now();
    kitless->assign(keys.size(), 0);
    for (size_t i = 0; i < keys.size(); ++i) {
        const uint32_t item = uint32_t(keys[i].lo);
        if (!mode[i] || catalog(item) || metaped::pieceLoaded(keys[i]) == 1) continue;
        const std::pair<uint32_t, int> kid{item, int((keys[i].hi & 0xFFu) >> 4)};
        auto failed = g_kitFailed.find(kid);
        if (failed != g_kitFailed.end() && util::now() - failed->second.first < kKitRetry && metaped::itemFits(item, kid.second) == 0) {
            g_kitNote = failed->second.second;
            refused[i] = (*kitless)[i] = 1;
            continue;
        }
        const std::string noteWas = g_kitNote;
        g_kitNote.clear();
        if (ensureKit(item, kid.second, p)) {
            g_kitFailed.erase(kid);
            g_kitNote = noteWas;
            continue;
        }
        refused[i] = (*kitless)[i] = 1;
        if (!superseded() && !g_searchCut) {
            for (auto f = g_kitFailed.begin(); f != g_kitFailed.end();)  // the ones past their minute say nothing any more
                f = util::now() - f->second.first >= kKitRetry ? g_kitFailed.erase(f) : std::next(f);
            g_kitFailed[kid] = {util::now(), g_kitNote};
        }
        if (g_kitNote.empty()) g_kitNote = noteWas;
    }
    *kitSeconds = util::now() - tk;
    const double t0 = util::now();
    double nextAsk = 0, firstIn = -1;
    *timedOut = false;
    for (bool first = true;; first = false) {
        for (size_t i = 0; i < keys.size(); ++i)
            if (mode[i] && !ok[i] && !refused[i] && metaped::pieceLoaded(keys[i]) == 1) ok[i] = 1;
        size_t best = keys.size();  // the best key still in the running
        bool any = false, waiting = false;
        for (size_t i = 0; i < keys.size(); ++i) {
            if (!mode[i] || refused[i] || (!ok[i] && mode[i] == 1 && !first)) continue;
            any = any || ok[i];
            if (best == keys.size()) best = i;
            waiting = waiting || (!ok[i] && mode[i] == 2);
        }
        if (any && firstIn < 0) firstIn = util::now();
        if (best < keys.size() && ok[best]) break;
        if (!first && !waiting) break;
        if (any && util::now() - firstIn >= kLoadGrace) break;
        if (util::now() - t0 >= limit) { *timedOut = true; break; }
        if (!game::exists(p) || superseded()) break;
        if (util::now() >= nextAsk) {
            for (size_t i = 0; i < keys.size(); ++i)
                if (mode[i] && !ok[i] && !refused[i] && (mode[i] == 2 || first) && !metaped::requestPiece(keys[i], nullptr)) refused[i] = 1;
            if (asks) ++*asks;
            nextAsk = util::now() + 1.0;
        }
        WAIT(g_viewLive ? 0 : 100);
    }
    return ok;
}
bool versioned(uint32_t item, uint32_t cat);  // below
void noteVersion(const Ped& p, const metaped::PieceKey& k);
// Worker fiber: load these keys together and put them on p. Pieces that went on; *missing: the ones that didn't.
int wearKeys(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing) {
    std::vector<metaped::PieceKey> k;
    for (const metaped::PieceKey& x : keys) k.push_back(allLods(x));
    const std::vector<char> ok = loadAll(k, keys.size() > 1 ? kLoadWaitMany : kLoadWait, p, nullptr);
    int on = 0;
    for (size_t i = 0; i < k.size(); ++i) {
        if (!game::exists(p)) break;
        if (ok[i] && metaped::wearPiece(p, k[i])) {
            ++on;
            WAIT(0);
            if (alive(p) && versioned(uint32_t(k[i].lo), 0)) noteVersion(p, k[i]);
        } else if (missing) {
            missing->push_back(uint32_t(k[i].lo));
        }
    }
    return on;
}
// The categories a new piece takes the place of on this ped: clothing only over a body (or on Jason / Lucia),
// accessories always, and hair or a beard when the piece is one.
std::vector<uint32_t> coveredBy(const Ped& p, uint32_t id, bool story) {
    std::vector<uint32_t> off;
    std::vector<uint32_t> cats;
    if (!metaped::read(p, &cats, nullptr)) return off;
    const std::vector<uint32_t> removable = metaped::plan(cats, story).requested;
    const CatItem* c = catalog(id);
    const std::string catName = c ? kCats[c->parts].name : listName(id);
    const bool hairPiece = catName == "Hairstyles" || catName == "Facial Hair";
    std::vector<uint32_t> parts = partsOf(id);
    if (hairPiece)
        for (const std::string& n : util::split(catName == "Hairstyles" ? "hair hairstrands" : "beard", ' '))
            for (const char* pre : {"", "alt", "proxy"}) parts.push_back(util::joaat((pre + n).c_str()));
    for (uint32_t cat : parts) {
        if (std::find(cats.begin(), cats.end(), cat) == cats.end() || std::find(off.begin(), off.end(), cat) != off.end()) continue;
        if (hairPiece || std::find(removable.begin(), removable.end(), cat) != removable.end()) off.push_back(cat);
    }
    return off;
}

// Worker fiber: one catalog piece onto p. quiet (#75: an outfit puts several on and reports once): no notifications.
// True when the game took the piece (whether or not it shows yet).
// The key of a piece outside the catalog (kExtras): the game's key builder only knows catalog items, so it's made the way
// the builder makes one (metaped.cpp: item, pack, (gender << 4) | 1, 0x04, every LOD, 0xFF) for p's body.
bool extraKey(const Ped& p, uint32_t id, uint32_t pack, metaped::PieceKey* k) {
    const ExtraItem* x = extra(id, pack);
    if (!x) return false;
    int g = metaped::bodyGender(p);
    if (g < 0) g = x->gender == 1 ? 1 : 0;
    // (1.3.9, Nate's log of 24 Dec, 22:02 to 22:06: chest and body hair on Jason, "the NPC kit it comes from didn't load": this
    // value isn't man or woman. The game has 0 for Lucia, Jason and every person read so far, men too. A row's own men / women
    // only says whose list it's in, so the key is always made for the body it goes on.)
    if (x->kind == kExtraPerson)  // the key it has on somebody who wears it, when that was read (offAWearer)
        if (const auto t = g_theirKey.find(id); t != g_theirKey.end()) return *k = t->second, true;
    // the item asked for: the row's own, or one of an NPC kit piece's other items (kKitAlts) that finds the same row
    k->lo = uint64_t(id) | (uint64_t(x->pack ? x->pack : 0x44E21C90u) << 32);
    // byte 9: 0x04, as in every key the game builds and keeps in its records (0x007A0E70 sets it; Vodka log 2026-12-13:
    // the catalog's keys FF0F0401), so a saved key and the one the game keeps for the piece match
    k->hi = uint32_t((g << 4) | 1) | (0x04u << 8) | (0x0Fu << 16) | (0xFFu << 24);
    k->gender = g;
    return true;
}
// Outfit & Body Manager 1.3.1 (Nate's and Twizz's logs): over some characters' looks (Mandy on Lucia, Dwnply on Jason)
// the game refused every piece, Lucia's and Jason's own clothes too, while over others (Valentina, Raymond) all went on.
// A key carries a body's gender (byte 8: (gender << 4) | 1, from the lead's own model); the look on them may be one built
// for the other value. When the game refuses a piece, the same piece is tried with the other value (wearOnPed, below).
double g_afreshAt = -100;  // when that last built them afresh
bool g_unjamFailed = false;  // 1.3.1: unjamLook tried in this batch and it didn't help: not again (each try is 2 s)
bool g_lastRefused = false;  // the last wearOnPedOnce: the game refused a loaded piece
int g_refusals = 0;          // every refusal this session (copyOnto: did the game refuse any of them)
int g_forceGender = -1;      // >= 0: wearOnPedOnce builds its key for this gender
double g_hairChangedAt = 0;  // 1.3.2: see hairChangedAt()
std::map<uint32_t, double> g_putOnAt;  // 1.3.9: when each piece last went on from here (putOnLately)
// 1.3.3 (Hanna: pieces that say "the game has no such piece for this body", "it would be nice if those options are
// greyed out"): a piece the game had no version of for a body, remembered for that body (its model) this session, and
// marked in the lists so it isn't tried again by mistake.
std::set<std::pair<uint64_t, uint32_t>> g_noFit;
// 1.3.9: kept apart for a lead over a look or a swap, where pieces go on by their key: without one the game's own wardrobe
// can put on what has no key, so a mark from the one says nothing about the other.
uint64_t fitBody(const Ped& p) { return game::modelOf(p) ^ (p == game::me() && (wearlook::active() || (g_liveWhen && g_liveWhen())) ? 1ull << 63 : 0); }
void noFit(const Ped& p, uint32_t id) { g_noFit.insert({fitBody(p), id}); }
bool fitsNot(const Ped& p, uint32_t id) { return !g_noFit.empty() && g_noFit.count({fitBody(p), id}); }
void fitsAfterAll(const Ped& p, uint32_t id) { g_noFit.erase({fitBody(p), id}); }
// 1.3.9 (Nate: "certain hairstyles (and other things) say the game has no such piece for this body, not sure if we can just
// make it work anyway"; "makeup tab says they're not for the body selected for any npc not lucia"): hair, beards, makeup, brows
// and nails sit on a head, and the game only lists them for the man's or the woman's one. A piece with no key for this body
// but one for the other is tried by that. Not tattoos: those are painted for one body.
bool onTheHead(uint32_t id) {
    const std::string n = listName(id);
    return n == "Hairstyles" || n == "Hair Color" || n == "Facial Hair" || n == "Facial Hair & Brow Color" || n == "Makeup" || n == "Eyebrows" || n == "Nails";
}
bool g_partOnHead = false;  // a part of such a piece is going on (the part itself is in no list of ours)
bool otherBodysKey(const Ped& p, uint32_t id, uint32_t pack, metaped::PieceKey* k) {
    const int g = metaped::bodyGender(p);
    if (g < 0 || g > 1 || (pack && pack != 0x44E21C90u) || metaped::itemFits(id, 1 - g) != 1) return false;
    k->lo = uint64_t(id) | (0x44E21C90ull << 32);
    k->hi = uint32_t(((1 - g) << 4) | 1) | (0x04u << 8) | (0x0Fu << 16) | (0xFFu << 24);  // as extraKey makes them
    k->gender = 1 - g;
    return true;
}
// 1.3.9 (Nate: "greying out those options instead of saying that"): looked at ahead for the hair, makeup and brow lists, one
// row a frame while its page is open: a piece the game has a key for, made of parts it has keys for, or with a key for the
// other body can be tried; one with none of those is greyed out before anyone picks it. A piece the game says nothing
// about at all isn't greyed: it's tried when it's picked.
std::set<std::pair<uint64_t, uint32_t>> g_fitSeen;
struct FitCount { int own = 0, parts = 0, other = 0, none = 0, unknown = 0; std::string names; } g_fitNow;
void fitLook(const Ped& p, uint32_t id) {
    if (!alive(p) || !g_fitSeen.insert({fitBody(p), id}).second) return;
    const int g = metaped::bodyGender(p);
    metaped::PieceKey k;
    if (g < 0) return;
    if (metaped::itemFits(id, g) == 1 || metaped::pieceKey(p, id, &k, nullptr)) return void(++g_fitNow.own);
    const auto parts = kits::expand(id, 0, false);
    bool any = false, others = metaped::itemFits(id, 1 - g) == 1;
    for (const auto& x : parts) {
        if (x.first == id) continue;
        any |= metaped::itemFits(x.first, g) == 1 || metaped::pieceKey(p, x.first, &k, nullptr, x.second);
        others |= metaped::itemFits(x.first, 1 - g) == 1;
    }
    if (any) return void(++g_fitNow.parts);
    if (others) return void(++g_fitNow.other);
    if (parts.empty()) return void(++g_fitNow.unknown);
    ++g_fitNow.none;
    if (g_fitNow.none <= 12) g_fitNow.names += util::fmt(" %08X(%s)", id, itemName(id).c_str());
    noFit(p, id);
}
// 1.3.9 (Nate: "straight lob & wide headband hairstyles don't have the actual headbands with them"; his log, 03:27:18 to
// 03:27:20: a headband in its own place, 5438003C, gone as soon as a hairstyle went on): the game takes a headband, a pin or
// a clip off when hair goes on, so hair first, those after it, colours last (a hair put on takes its colour away too).
std::map<uint32_t, std::vector<uint32_t>> g_kitOf;  // a catalog piece made of parts: the parts it went on as (this session)
bool showsOn(const std::vector<uint32_t>& on, uint32_t id) {
    auto has = [&on](uint32_t it) { return std::find(on.begin(), on.end(), it) != on.end(); };
    if (has(id)) return true;
    const auto k = g_kitOf.find(id);
    return k != g_kitOf.end() && !k->second.empty() && std::all_of(k->second.begin(), k->second.end(), has);
}
bool hairPin(uint32_t cat) { return cat == 0x5438003Cu || cat == 0x01ED8E42u || cat == 0xFEC4EFEAu; }  // hairaccs (alt, proxy)
bool isHairstyle(uint32_t id) { const CatItem* c = catalog(id); return c && std::string(kCats[c->cat].name) == "Hairstyles"; }
// ---- 2.0.0 beta 4.1: a saved piece goes on as exactly the piece it was ------------------------------------------------
// Nate, 27 Dec: a camo hat put on with another mod and saved here came back as another cap ("i want it to always save that exact
// piece not just fix it for this specific hat"). His log, 16:41:37 to 16:42:57: the save had the hat, F7374860, and 78F5BF12 went
// on: the other item the kit tables name for it (kKitAlts), which 30 different hats share. 3,136 pieces have such a stand-in.
// So a saved piece (saved != nullptr below) is its own item in its own version, or it isn't on and is said so. A stand-in is only
// ever for a piece picked from a list whose own item doesn't come, and it's said then.
constexpr uint32_t kBaseVariant = 0x44E21C90u;
uint32_t versionOf(const metaped::PieceKey& k) { return uint32_t(k.lo >> 32) ? uint32_t(k.lo >> 32) : kBaseVariant; }
bool standsInFor(uint32_t alt, uint32_t item) {
    for (const KitAlt* it = std::lower_bound(kKitAlts, kKitAlts + kKitAltCount, item, [](const KitAlt& a, uint32_t b) { return a.item < b; });
         it != kKitAlts + kKitAltCount && it->item == item; ++it)
        if (it->alt == alt) return true;
    return false;
}
// Clothes and accessories: the pieces that come in versions of one item. Not the body, hair, colours, makeup, tattoos and the like.
bool versioned(uint32_t item, uint32_t cat) {
    return item && !(cat && bodyPiece(item, cat)) && !metaped::hair(cat) && !(cat && haircolour::placeKind(cat) >= 0) && personGroup(item, cat) < 0 && !personPiece(item);
}
// The key a saved piece goes on by. False: it holds none, or it's a piece that goes on the usual way.
bool exactKeyOf(const Ped& p, const metaped::Worn& x, metaped::PieceKey* k) {
    if (x.keyAt < 0 || !x.key.lo || !versioned(x.item, x.cat)) return false;
    metaped::PieceKey e = x.key;
    if (uint32_t(e.lo) != x.item) {  // kept by an older version with the key of its stand-in: the item is what was worn
        if (!standsInFor(uint32_t(e.lo), x.item)) return false;
        e.lo = (e.lo & 0xFFFFFFFF00000000ull) | x.item;
    }
    if (catalog(x.item)) {  // the shops' own version: as ever
        metaped::PieceKey b;
        if (metaped::pieceKey(p, x.item, &b, nullptr) && versionOf(b) == versionOf(e)) return false;
    }
    if (const int g = metaped::bodyGender(p); g >= 0 && g != e.gender) e.hi = (e.hi & ~0xFFu) | uint32_t((g << 4) | 1), e.gender = g;
    *k = e;
    return true;
}
// What the game calls a version we put on by its key, when it isn't what we asked for: (item, asked) -> its word for it. So a piece
// that's on as asked is never taken for another version.
std::map<std::pair<uint32_t, uint32_t>, uint32_t> g_versionSaid;
std::vector<uint32_t> versionsOn(const Ped& p, uint32_t item) {
    std::vector<uint32_t> v;
    for (const auto& h : kits::wornBy(p)) if (h.first == item) v.push_back(h.second ? h.second : kBaseVariant);
    return v;
}
void noteVersion(const Ped& p, const metaped::PieceKey& k) {
    const uint32_t item = uint32_t(k.lo), want = versionOf(k);
    const std::vector<uint32_t> v = versionsOn(p, item);
    if (v.empty() || std::find(v.begin(), v.end(), want) != v.end()) { g_versionSaid.erase({item, want}); return; }
    if (g_versionSaid.insert({{item, want}, v[0]}).second)
        util::log("wardrobe: %08X went on by the key of version %08X, and the game calls it %08X", item, want, v[0]);
}
// p has this item on, in another version than `want` (which: the one that's on). False too when the game doesn't say.
bool otherVersionOn(const Ped& p, uint32_t item, uint32_t want, uint32_t* which = nullptr) {
    const std::vector<uint32_t> v = versionsOn(p, item);
    if (v.empty() || std::find(v.begin(), v.end(), want) != v.end()) return false;
    const auto said = g_versionSaid.find({item, want});
    if (said != g_versionSaid.end() && std::find(v.begin(), v.end(), said->second) != v.end()) return false;
    if (which) *which = v[0];
    return true;
}
bool isOnAs(const Ped& p, const std::vector<metaped::Worn>& on, const metaped::Worn& x) {
    if (!wearsPiece(on, x.item)) return false;
    metaped::PieceKey k;
    return !exactKeyOf(p, x, &k) || !otherVersionOn(p, x.item, versionOf(k));
}
bool wornNow(const Ped& p, const std::vector<metaped::Worn>& on, const metaped::Worn& x) {
    if (isOnAs(p, on, x)) return true;
    const uint32_t by = uint32_t(x.key.lo);
    return x.keyAt >= 0 && by && by != x.item && !standsInFor(by, x.item) && wearsPiece(on, by);
}
// Why a piece didn't go on, as it's said on screen (NotOn in obm_engine.h).
std::map<uint32_t, int> g_whyNot;
bool notOn(uint32_t item, NotOn why) { g_whyNot[item] = int(why); return false; }
std::set<uint32_t> g_standInSaid;    // previews: said once a session each
std::set<uint32_t> g_ownShowsNothing;  // pieces whose own item the game took and showed nothing of: their stand-in first after that
bool wearOnPedOnce(const Ped p, const std::string who, const uint32_t id, const std::string name, const bool quiet, const uint32_t pack, const metaped::Worn* saved) {
    const std::string shown = shownAs(p, who);  // on screen
    g_lastRefused = false;
    // Every way out but success says why (unless quiet) and is false.
    auto say = [quiet](const std::string& text) { if (!quiet) util::notify("%s", text.c_str()); return false; };
    std::string why;
    if (!alive(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), shown.c_str()));
    metaped::PieceKey k;
    const bool byExact = saved && saved->item == id && exactKeyOf(p, *saved, &k);
    const bool standIns = !saved && (!quiet || g_prevBusy);  // only for a piece picked from a list
    // OBM 1.2.0: a piece in no table of ours (a copied person's jewellery) by the game's key builder with its own pack
    bool keyed = byExact ? true : pack ? extraKey(p, id, pack, &k) || metaped::pieceKey(p, id, &k, &why, pack)
                      : metaped::pieceKey(p, id, &k, &why) || (catalog(id) == nullptr && extraKey(p, id, 0, &k));
    // 1.3.0 (Nate: makeup "can't go on: the game has no such piece for this body"): a catalog piece the game has no key for
    // in the default pack may be in another one (a story pack's makeup): every pack the extra pieces come in is tried.
    // 1.3.2 (a player: "makeup list is making my game go to like 2 fps"; Hannah's log: "90s Neutral ... no key" once a
    // second for a minute): that search ran the game's key builder for all 629 packs in one frame (about a second), and the
    // preview asked again as soon as it ended. Now each piece's answer is kept for the session (per body gender), and the
    // search lets a frame through every 16 packs.
    if (!keyed && !pack && catalog(id)) {
        static std::vector<uint32_t> packs;
        static std::map<uint64_t, uint32_t> found;  // (item, body gender) -> the pack with its key, 0 none
        if (packs.empty())
            for (int i = 0; i < kExtraCount; ++i)
                if (kExtras[i].pack && kExtras[i].pack != 0x44E21C90u && std::find(packs.begin(), packs.end(), kExtras[i].pack) == packs.end())
                    packs.push_back(kExtras[i].pack);
        const uint64_t fk = (uint64_t(id) << 8) | uint64_t(metaped::bodyGender(p) & 0xFF);
        std::string ignored;
        const auto f = found.find(fk);
        if (f != found.end()) {
            if (f->second && metaped::pieceKey(p, id, &k, &ignored, f->second)) keyed = true;
        } else {
            uint32_t hit = 0;
            int n = 0;
            for (uint32_t pk : packs) {
                if (++n % 16 == 0) WAIT(0);
                if (!alive(p)) break;
                if (metaped::pieceKey(p, id, &k, &ignored, pk)) { hit = pk; break; }
            }
            if (alive(p)) found[fk] = hit;
            if (hit) {
                keyed = true;
                util::log("wardrobe: %s on %s: no key in the default pack, found in pack %08X", name.c_str(), who.c_str(), hit);
            }
        }
    }
    // 1.3.2 (Nate as Jason: every beard "can't go on: the game has no such piece for this body", "its literally meant for
    // jason"; makeup on Lucia the same): a catalog piece is a kit, and a beard's kit is the beard and its stubble parts,
    // other pieces than the catalog's own hash, which is why the key builder had none for it. The kit is expanded the
    // game's way (kits.cpp) and its parts go on one by one by their own keys (Modmee's research: a piece goes on alone
    // only when its kit is that one piece).
    // 1.3.9: a hairstyle with a key of its own can be a kit too (a hair and its headband): its other parts went missing
    if ((!keyed || isHairstyle(id)) && !pack && !byExact && catalog(id)) {
        auto parts = kits::expand(id, 0);
        std::stable_partition(parts.begin(), parts.end(), [](const auto& x) { return isHairstyle(x.first); });
        bool self = false;
        for (const auto& x : parts) self |= x.first == id;
        // 1.3.8 (Nate's log: Soft E-Girl "is made of 5 piece(s)", itself among them, and "no key"): a kit holding the piece
        // itself and more parts goes on by its parts too, each by its own key
        if (!parts.empty() && (!self || parts.size() > 1) && (!keyed || parts.size() > 1)) {
            int on = 0, tried = 0;
            const bool held = g_bakeHold, headWas = g_partOnHead;
            g_partOnHead = headWas || onTheHead(id);
            g_bakeHold = true;  // 1.3.9: one build at the end, not one a part
            std::vector<std::pair<uint32_t, uint32_t>> went;
            for (const auto& x : parts) {
                // 1.3.9 (Nate's log on 1.3.8: Soft E-Girl, 4 of 5 parts on, 5C00FA12 "no key"): with other parts there, the
                // piece's own hash in its kit goes on only when the game has a key for it (else it's just the kit's name)
                if (x.first == id && parts.size() > 1) {
                    metaped::PieceKey sk;
                    std::string ig;
                    if (!metaped::pieceKey(p, id, &sk, &ig, x.second)) {
                        util::log("wardrobe: %s on %s: %08X is the kit's own name here (no key): not a part", name.c_str(), who.c_str(), id);
                        continue;
                    }
                }
                ++tried;
                if (alive(p) && wearOnPedOnce(p, who, x.first, name, true, x.second, nullptr)) ++on, went.push_back(x);
            }
            // 1.3.9: a part another one took off as it went on goes back on after it
            for (int round = 0; round < 2 && went.size() > 1 && alive(p); ++round) {
                WAIT(100);
                const std::vector<metaped::Worn> now = everyPiece(p);
                std::string lost;
                for (const auto& x : went)
                    if (!wearsPiece(now, x.first)) {
                        lost += util::fmt(" %08X", x.first);
                        if (alive(p)) wearOnPedOnce(p, who, x.first, name, true, x.second, nullptr);
                    }
                if (lost.empty()) break;
                util::log("wardrobe: %s on %s: parts another part took off, put on again:%s", name.c_str(), who.c_str(), lost.c_str());
            }
            g_bakeHold = held;
            g_partOnHead = headWas;
            bool covers = false;
            std::string isOn;
            if (!went.empty()) {  // this is what "on" means for it: its own name never shows on the character
                std::vector<uint32_t>& of = g_kitOf[id];
                of.clear();
                for (const auto& x : went) of.push_back(x.first);
            }
            for (const metaped::Worn& x : everyPiece(p))
                if (std::any_of(went.begin(), went.end(), [&x](const auto& y) { return y.first == x.item; }))
                    covers |= metaped::covers(x.cat), isOn += util::fmt(" %08X(%s)", x.item, hairPin(x.cat) ? "hairaccs" : metaped::name(x.cat).c_str());
            util::log("wardrobe: %s on %s: its kit's %d parts, %d went on; on now:%s", name.c_str(), who.c_str(), tried, on, isOn.c_str());
            if (on && covers && !g_bakeHold && !g_savingOn && wearlook::lookOn(p) && !wearlook::applying()) wearlook::bake(p);
            if (on && !quiet) util::notify("%s: %s", shown.c_str(), name.c_str()), ui::refresh();
            if (on) return true;
        }
        if (!keyed && !parts.empty() && (!self || parts.size() > 1)) {
            noFit(p, id);
            if (!quiet) ui::refresh();  // 1.3.9: greyed out in its list
            return false;
        }
    }
    bool byOther = false;  // 1.3.9: by the other body's key (otherBodysKey)
    if (!keyed && (onTheHead(id) || g_partOnHead) && otherBodysKey(p, id, pack, &k)) {
        keyed = byOther = true;
        util::log("wardrobe: %s on %s: %08X has no key for this body, only for the other one: tried by that", name.c_str(), who.c_str(), id);
    }
    if (!keyed) {
        util::log("wardrobe: %s on %s: no key: %s", name.c_str(), who.c_str(), why.c_str());
        notOn(id, NotOn::NoVersion);
        // 1.3.3 (Hanna: makeup is "not for the body" of anyone but Lucia): the catalog's makeup is made for Jason's and
        // Lucia's faces; say where makeup for someone else is
        if (why.find("no such piece") != std::string::npos) noFit(p, id);
        static bool pointed = false;  // 1.3.9: said once a session; the rows are greyed out after that
        if (!pointed && !quiet && p != game::me() && util::lower(itemGroup(id)).find("makeup") != std::string::npos) {
            pointed = true;
            ui::refresh();
            return say(util::fmt(i18n::tr("%s: %s is made for Lucia's and Jason's faces. Director > Dress Them > Makeup From Someone "
                                          "puts another person's makeup on them.").c_str(), shown.c_str(), name.c_str()));
        }
        if (fitsNot(p, id)) {  // 1.3.9 (Nate): greyed out in its list instead of a notice
            if (!quiet) ui::refresh();
            return false;
        }
        return say(util::fmt(i18n::tr("%s: %s can't go on: %s").c_str(), shown.c_str(), name.c_str(), i18n::tr(why).c_str()));
    }
    if (g_forceGender >= 0) {  // 1.3.1: the other gender's key (see wearOnPed)
        k.hi = (k.hi & ~0xFFu) | uint32_t((g_forceGender << 4) | 1);
        k.gender = g_forceGender;
    }
    // 0.12.0 (Vodka log, 2026-12-13): an NPC kit piece can be put on by more than one item (the look's record holders,
    // kKitAlts). When one loads nothing (a tag variant with no record of its own) or the game takes it and shows nothing
    // (a family's top item no NPC wears), the next one is tried; the one that shows is remembered for the session.
    // 2.0.0 beta 4.1: its own item first, always: the kit tables call 577 of them empty, and the camo hat (one of those) went on by
    // its own in his game. Another item only when that one doesn't come, or shows nothing, and never for a saved piece.
    const ExtraItem* xi = catalog(id) ? nullptr : extra(id, pack);
    const uint32_t keyPack = uint32_t(k.lo >> 32);
    std::vector<metaped::PieceKey> tries{k};
    const bool row = xi && xi->item == id;  // (an item of ours that only stands in for others finds the first of those)
    if (row && standIns && (xi->kind == kExtraNpcKit || xi->kind == kExtraKit || xi->kind == kExtraStory)) {
        std::vector<uint32_t> items{xi->item};
        for (uint32_t a : kitAlts(xi->item, xi->pack)) if (a != xi->item) items.push_back(a);
        auto worked = g_kitWorked.find({xi->item, xi->pack});
        if (worked != g_kitWorked.end()) {  // the one that showed last time first
            const size_t at = g_ownShowsNothing.count(xi->item) ? 0 : 1;
            items.erase(std::remove(items.begin(), items.end(), worked->second), items.end());
            items.insert(items.begin() + std::min(at, items.size()), worked->second);
        }
        tries.clear();
        for (uint32_t a : items) {
            metaped::PieceKey t = k;
            t.lo = uint64_t(a) | (uint64_t(keyPack) << 32);
            tries.push_back(t);
        }
    } else if (row && saved && !byExact && !pack) {
        // an older save that holds no version: the item in the versions our lists have, the first one listed first
        for (int i = 0; i < kExtraCount && tries.size() < 6; ++i)
            if (kExtras[i].item == id && kExtras[i].kind != kExtraPhone && kExtras[i].pack && kExtras[i].pack != keyPack) {
                metaped::PieceKey t = k;
                t.lo = uint64_t(id) | (uint64_t(kExtras[i].pack) << 32);
                tries.push_back(t);
            }
    }
    for (metaped::PieceKey& t : tries) t = allLods(t);
    uint32_t oldVersion = 0;  // another version of this very item that's on now
    bool offDone = false;
    // Already on (0.12.0, Vodka log: Animal Costume 6 picked while it was on): wearing it again changes nothing, which
    // read as "nothing changed" and took it off. It stays, and that's what the notification says.
    std::vector<metaped::Worn> was;
    if (metaped::worn(p, &was, nullptr))
        for (const metaped::Worn& x : was)
            for (const metaped::PieceKey& t : tries) {
                if (!x.item || (x.item != uint32_t(t.lo) && x.item != id)) continue;
                if (x.item != id) {  // a stand-in: the piece itself is tried again first (a costume's set is one with its stand-in)
                    if (x.cat != kCostumeCat) continue;
                    const auto w = xi ? g_kitWorked.find({xi->item, xi->pack}) : g_kitWorked.end();
                    if (w == g_kitWorked.end() || w->second != x.item) continue;
                } else if (versioned(id, x.cat) && (byExact || !saved) && otherVersionOn(p, id, versionOf(k), &oldVersion)) {
                    continue;  // the same item in another version
                }
                {
                    util::log("wardrobe: %s on %s: already on (item %08X)", name.c_str(), who.c_str(), x.item);
                    // 0.12.1: a costume picked again while its head is missing (it didn't load, or something took its
                    // place): the head goes on now
                    if (xi && x.cat == kCostumeCat && dressCostume(p, who, id, xi)) {
                        if (!quiet) util::notify(i18n::tr("%s: %s, with its head").c_str(), shown.c_str(), name.c_str());
                        return true;
                    }
                    if (!quiet && x.item != id) util::notify(i18n::tr("%s: the game couldn't put %s on, so a similar one is on instead").c_str(), shown.c_str(), name.c_str());
                    else if (!quiet) util::notify(i18n::tr("%s is already wearing %s").c_str(), shown.c_str(), name.c_str());
                    g_whyNot.erase(id);
                    return true;
                }
            }
    // the version that's on comes off before the one that's wanted goes on, and goes back when that one doesn't
    metaped::PieceKey oldKey = k;
    oldKey.lo = uint64_t(id) | (uint64_t(oldVersion) << 32);
    auto oldBack = [&] {
        if (!oldVersion || !offDone || !alive(p) || wearsPiece(everyPiece(p), id)) return;
        util::log("wardrobe: %s on %s: version %08X put back: %s", name.c_str(), who.c_str(), oldVersion, metaped::wearPiece(p, oldKey) ? "on" : "refused");
    };
    if (oldVersion) util::log("wardrobe: %s on %s: %08X is on in version %08X, wanted in %08X", name.c_str(), who.c_str(), id, oldVersion, versionOf(k));
    snapshot(p);
    g_kitNote.clear();
    double loadWait = personPiece(id) ? kLoadWaitPeople : kLoadWaitExtra;  // 1.3.9: said sooner when it can't
    const double t0 = util::now();
    int asks = 0;
    // Loading: a catalog piece by its key, as before (they load in under a second). An extra piece by all its items at
    // once, best first, loadWait in all; keys that didn't load earlier this session are only checked again. The
    // loaded ones are tried best first; when none of them shows, the wait goes on for the rest while time is left.
    std::vector<char> mode(tries.size(), 2), everIn(tries.size(), 0), noKit(tries.size(), 0);
    double kitSecs = 0;  // spent registering NPC kits (kit pins), not part of the load wait
    auto loadingFor = [&] { return util::now() - t0 - kitSecs; };
    int remembered = 0;
    if (xi)
        for (size_t i = 0; i < tries.size(); ++i)
            if (const auto n = g_neverLoaded.find(keyId(tries[i])); n != g_neverLoaded.end() && util::now() - n->second < (quiet ? kNotAgainMany : kNotAgain)) mode[i] = 1, ++remembered;
    const std::vector<char> knownOut = [&mode] { std::vector<char> v; for (char m : mode) v.push_back(m == 1); return v; }();
    metaped::PieceKey key = tries[0];
    std::vector<uint32_t> off;
    std::vector<metaped::Worn> offWorn;
    std::vector<metaped::Component> before, after;
    bool shows = false, anyLoaded = false, anyTaken = false, worn = false, timedOut = false, lessAsked = false;
    size_t tried = 0;
    for (;;) {
        std::vector<char> loadedKey;
        if (!xi) {
            loadedKey = loadAll({tries[0]}, kLoadWait, p, &asks);
            timedOut = !loadedKey[0];
        } else {
            std::vector<char> kitless;
            double kitTime = 0;
            loadedKey = loadBest(tries, mode, std::max(0.1, loadWait - loadingFor()), p, &asks, &timedOut, &kitless, &kitTime);
            kitSecs += kitTime;
            for (size_t i = 0; i < tries.size(); ++i)
                if (kitless[i]) mode[i] = 0, noKit[i] = 1;  // never asked for: not one the game failed to load
        }
        if (!game::exists(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), shown.c_str()));
        if (superseded()) {  // another pick came while this one waited: that one is what's wanted now
            util::log("wardrobe: %s on %s: given up after %.1f s for a newer pick", name.c_str(), who.c_str(), util::now() - t0);
            return false;
        }
        for (size_t at = 0; at < tries.size(); ++at) {
            if (!loadedKey[at] || !mode[at]) continue;
            mode[at] = 0;  // tried
            everIn[at] = 1;
            key = tries[at];
            anyLoaded = true;
            ++tried;
            if (uint32_t(key.lo) != id && wearsPiece(everyPiece(p), uint32_t(key.lo))) {  // a stand-in that's on already
                metaped::look(p, &before, nullptr);
                after = before;
                anyTaken = worn = shows = true;
                break;
            }
            if (!offDone) {
                off = coveredBy(p, id, storyPedNow(p));
                if (!off.empty()) metaped::worn(p, &offWorn, nullptr);  // OBM 1.2.0: to put them back if nothing goes on
                if (oldVersion) metaped::removeItem(p, id, nullptr);
                if ((!off.empty() && metaped::remove(p, off, &why)) || oldVersion)
                    for (int i = 0; i < 3; ++i) WAIT(0);
                offDone = true;
            }
            before.clear();
            metaped::look(p, &before, nullptr);
            if (!metaped::wearPiece(p, key) && !unjamLook(p, &key, name)) {
                g_lastRefused = true;
                ++g_refusals;
                util::log("wardrobe: %s on %s: the game refused it (key %016llX %08X, gender %d; the body's %d)", name.c_str(), who.c_str(),
                          (unsigned long long)key.lo, key.hi, key.gender, metaped::bodyGender(p));
                continue;
            }
            anyTaken = worn = true;
            if (g_savingOn && tries.size() == 1 && listed(p, uint32_t(key.lo), true)) shows = metaped::look(p, &after, nullptr);
            else shows = settle(p, before, &after);
            bool more = false;  // another item to try: loaded, or still coming
            for (size_t b = 0; b < tries.size(); ++b) more = more || (mode[b] && (loadedKey[b] || (mode[b] == 2 && !timedOut)));
            if (shows || !more) break;
            if (uint32_t(key.lo) == id) g_ownShowsNothing.insert(id);
            // taken, but nothing to see: off again (it wasn't on before: see above), and the next item
            util::log("wardrobe: %s on %s: key %016llX %08X taken but nothing changed: trying its next item", name.c_str(), who.c_str(),
                      (unsigned long long)key.lo, key.hi);
            // It added nothing to the look, so taking it off changes nothing either: no 3 s wait for a change (0.12.0)
            metaped::removeItem(p, uint32_t(key.lo), nullptr);
            for (int i = 0; i < 3; ++i) WAIT(0);
            worn = false;
        }
        // 2.0.0 beta 12: a key that was asked for before the game knew the piece never comes in, however long it's waited for. The game's
        // own key for it (fewer of its levels of detail) is another one: asked for once, by a pick by hand (an outfit isn't held up by it).
        if (timedOut && !anyLoaded && !lessAsked && xi && !quiet && !catalog(id) && metaped::itemFits(id, tries[0].gender) == 1) {
            lessAsked = true;
            metaped::PieceKey less = tries[0];
            less.hi = (less.hi & ~0x00FF0000u) | 0x00030000u;
            util::log("wardrobe: %s on %s: not in after %.1f s: asked for by the game's own key for it", name.c_str(), who.c_str(), loadingFor());
            for (char& m : mode) if (m == 2) m = 1;
            tries.push_back(less), mode.push_back(2), everIn.push_back(0), noKit.push_back(0);
            loadWait = loadingFor() + 1.5, timedOut = false;
            continue;
        }
        if (worn || !xi || timedOut) break;
        bool waitMore = false;  // keys still worth waiting for
        for (size_t i = 0; i < tries.size(); ++i) waitMore = waitMore || mode[i] == 2;
        if (!waitMore || loadingFor() >= loadWait) break;
    }
    std::string outKeys;  // the keys that never came in
    for (size_t i = 0; i < tries.size(); ++i) {
        if (!xi) break;
        if (everIn[i]) { g_neverLoaded.erase(keyId(tries[i])); continue; }
        if (!noKit[i] && (mode[i] == 1 || timedOut || loadingFor() >= loadWait)) {
            const bool held = i < size_t(knownOut.size()) && knownOut[i];  // only looked at this time: its time stays
            if (!held) g_neverLoaded[keyId(tries[i])] = util::now();
        }
        outKeys += util::fmt("%s%016llX", outKeys.empty() ? "" : " ", (unsigned long long)tries[i].lo);
    }
    const double loadTime = util::now() - t0;
    if (!anyLoaded) {
        notOn(id, NotOn::NotLoaded);
        const bool before0 = xi && remembered == int(tries.size());  // every key failed earlier: not waited for now
        util::log("wardrobe: %s on %s: not loaded after %.1f s (%d requests; %zu key%s%s%s)%s%s", name.c_str(), who.c_str(), loadTime, asks, tries.size(),
                  tries.size() == 1 ? "" : "s", outKeys.empty() ? "" : ": ", outKeys.c_str(), g_kitNote.empty() ? "" : ": ", g_kitNote.c_str());
        if (!g_kitNote.empty())  // its NPC kit didn't come in (kit pins)
            return say(util::fmt(i18n::tr("%s: the game didn't load %s (%s)").c_str(), shown.c_str(), name.c_str(), i18n::tr(g_kitNote).c_str()));
        if (before0) {  // picked again within seconds: said a moment ago
            if (const auto s = g_notLoadedSaid.find(id); s != g_notLoadedSaid.end() && util::now() - s->second < 60.0) return false;
        }
        if (!quiet) g_notLoadedSaid[id] = util::now();
        return say(util::fmt(i18n::tr("%s: the game didn't load %s").c_str(), shown.c_str(), name.c_str()));
    }
    if (!anyTaken) {
        // Outfit & Body Manager 1.2.0: the game said no, but on a swapped body it can say no and put it on anyway (Nate: "the
        // clothing piece fit on the body and it said it didnt"). Looked for a moment: on is on.
        std::vector<metaped::Worn> nowOn;
        for (int i = 0; i < (g_unjamFailed ? 2 : 10) && !anyTaken; ++i) {
            WAIT(100);
            if (!metaped::worn(p, &nowOn, nullptr)) continue;
            for (const metaped::PieceKey& t : tries)
                for (const metaped::Worn& x : nowOn)
                    if (x.item && x.item == uint32_t(t.lo)) anyTaken = worn = shows = true, key = t;
        }
        if (anyTaken) {
            util::log("wardrobe: %s on %s: the game said no, but it's on", name.c_str(), who.c_str());
        } else {
            // really not on: what came off for it goes back on, and nothing is said (no limits: try anything, Undo is there)
            int back = 0;
            for (const metaped::Worn& x : offWorn)
                // 1.3.9 (Nate: "no pants on some saved peds"): `off` holds categories, and was looked through for the item, so
                // nothing ever went back: pants the game refused left the legs bare
                if (x.item && std::find(off.begin(), off.end(), x.cat) != off.end() && x.keyAt >= 0 && x.key.lo && !wearsPiece(nowOn, x.item))
                    back += metaped::wearPiece(p, x.key) ? 1 : 0;
            util::log("wardrobe: %s on %s: the game wouldn't put it on this body (%d piece%s it took off put back)", name.c_str(), who.c_str(),
                      back, back == 1 ? "" : "s");
            oldBack();
            notOn(id, NotOn::Refused);
            if (byOther) {
                noFit(p, id);
                if (!quiet) ui::refresh();
            }
            return false;
        }
    }
    if (!worn) {  // every item taken and taken off again, nothing shown by any
        util::log("wardrobe: %s on %s: none of its %zu loaded items changed anything on screen", name.c_str(), who.c_str(), tried);
        oldBack();
        notOn(id, NotOn::Nothing);
        return false;  // Outfit & Body Manager 1.2.0: nothing said (no limits: try anything)
    }
    const uint32_t wornId = uint32_t(key.lo);  // the item it went on by (an NPC kit piece's other item, maybe)
    g_whyNot.erase(id);
    if (versioned(wornId, 0)) noteVersion(p, key);
    const bool standIn = row && wornId != id;
    if (standIn) util::log("wardrobe: %s on %s: its own item %08X didn't come, so another one is on: %08X", name.c_str(), who.c_str(), id, wornId);
    if (shows && wornId == id) g_ownShowsNothing.erase(id);
    if (row && xi->kind != kExtraPhone && shows) {
        if (wornId != xi->item) g_kitWorked[{xi->item, xi->pack}] = wornId;
        else g_kitWorked.erase({xi->item, xi->pack});
    }
    // What it replaces, now that it's on: the other pieces in the categories it went into (a new hair colour replaces
    // the old one, a hat the hat, a bag the bag). The game adds a piece next to what's there; without this, colours and
    // accessories piled up and the first one kept showing. Clothing that covers the body only comes off a ped with a
    // body under it.
    std::vector<uint32_t> into, replaced;
    std::vector<metaped::Worn> w;
    if (metaped::worn(p, &w, nullptr)) {
        std::vector<uint32_t> cats;
        for (const metaped::Worn& x : w) {
            cats.push_back(x.cat);
            if (x.item == wornId && std::find(into.begin(), into.end(), x.cat) == into.end()) into.push_back(x.cat);
        }
        const bool body = storyPedNow(p) || metaped::hasBody(cats);
        for (const metaped::Worn& x : w) {
            if (!x.item || x.item == wornId || bodyPiece(x.item, x.cat) || std::find(into.begin(), into.end(), x.cat) == into.end()) continue;
            if (metaped::covers(x.cat) && !body) continue;
            if (std::find(replaced.begin(), replaced.end(), x.item) == replaced.end()) replaced.push_back(x.item);
        }
        for (uint32_t it : replaced) metaped::removeItem(p, it, nullptr);
        if (!replaced.empty()) {
            std::vector<metaped::Component> mid = after;
            if (g_savingOn && listed(p, replaced.back(), false)) metaped::look(p, &after, nullptr);
            else shows = settle(p, mid, &after) || shows;
            std::vector<uint32_t>& mine0 = addedOn(p);
            for (uint32_t it : replaced) mine0.erase(std::remove(mine0.begin(), mine0.end(), it), mine0.end());
        }
    }
    std::vector<uint32_t>& mine = addedOn(p);
    if (std::find(mine.begin(), mine.end(), wornId) == mine.end()) mine.push_back(wornId);
    std::string intoList, replacedList;
    for (uint32_t c : into) intoList += (intoList.empty() ? "" : " ") + metaped::name(c);
    for (uint32_t it : replaced) replacedList += util::fmt("%s%08X", replacedList.empty() ? "" : " ", it);
    util::log("wardrobe: %s on %s: key %016llX %08X gender %d, loaded in %.2f s (%d requests), took off [%s], went into [%s], replaced [%s], look %zu -> %zu components, %s",
              name.c_str(), who.c_str(), (unsigned long long)key.lo, key.hi, key.gender, loadTime, asks, metaped::list(off).c_str(), intoList.c_str(),
              replacedList.c_str(), before.size(), after.size(), shows ? "changed" : "UNCHANGED");
    g_putOnAt[id] = g_putOnAt[wornId] = util::now();
    for (uint32_t c : into)  // 1.3.2: a hair change of the player's (faces.cpp's hair watch takes it as the hair now)
        if (metaped::hair(c) || metaped::name(c).find("hair") != std::string::npos) g_hairChangedAt = util::now();
    // A hair or brow colour colours the catalog's hairstyles; most peds' own hair isn't one of them.
    const CatItem* ci = catalog(id);
    const std::string catName = ci ? kCats[ci->parts].name : listName(id);
    if (catName == "Hairstyles" && p == game::me()) haircolour::seenAs(-1, 0, "");  // 1.3.9: another hairstyle has its own colour
    // 1.3.8 (Nate: Jet Black and Intense Red "didn't work"): a slider colour kept from before is written on the hair
    // every moment and drew over the list's colour. The last choice wins: the sliders' colour is let go.
    if ((catName == "Hair Color" || catName == "Facial Hair & Brow Color") && p == game::me())
        haircolour::pickerChose(game::lead(), catName == "Hair Color" ? 0 : 1);
    bool ownHair = false;
    if (catName == "Hair Color" || catName == "Facial Hair & Brow Color")
        for (const metaped::Worn& x : w) {
            const std::string n = metaped::name(x.cat);
            if (x.item && (n.find("hair") != std::string::npos || n.find("beard") != std::string::npos) && n.find("hairaccessor") == std::string::npos &&
                n.find("haircap") == std::string::npos && listOf(x.item) < 0)
                ownHair = true;
        }
    // 1.3.2 (Hannah: "hair color also does not change", then "changing my makeup makes the hair change to the color i
    // have selected"; Abu: the hair colour preview didn't work): a colour that takes the place of another went on
    // (her log: "went into [haircolor] ... changed") but the hair kept its old colour until the next head change redrew
    // it. A colour that goes on where there's none is drawn at once (a code's colour, 1.3.1): so it comes off and goes
    // on again, a few frames apart.
    if (!ownHair && (catName == "Hair Color" || catName == "Facial Hair & Brow Color") && alive(p)) {
        metaped::removeItem(p, wornId, nullptr);
        for (int i = 0; i < 3; ++i) WAIT(0);
        metaped::requestPiece(key, nullptr);
        bool again = false;
        for (int i = 0; i < 20 && alive(p) && !(again = metaped::wearPiece(p, key)); ++i) WAIT(100);
        util::log("wardrobe: %s on %s: put on again so the hair is drawn with it: %s", name.c_str(), who.c_str(), again ? "on" : "refused");
        if (!again) {  // the game kept it off the second time: the first one stands
            again = metaped::wearPiece(p, key);
            if (!again) return say(util::fmt(i18n::tr("%s: %s didn't go on. Try again").c_str(), shown.c_str(), name.c_str()));
        }
    }
    // 0.12.0: an animal costume has no head of its own; the game's outfits put a novelty mask on with it (kKitWith).
    // 0.12.1: a costume is a set (dressCostume): its head goes on with it in place of whatever is on the head, and the
    // set it replaces comes off whole (the old head too).
    bool withHead = false;
    if (shows && std::find(into.begin(), into.end(), kCostumeCat) != into.end()) withHead = dressCostume(p, who, id, xi);
    {   // 0.13.1: on a lead in a look from Wear Their Look, a change to the look: kept with it (wearlook.cpp)
        metaped::Worn rec;
        rec.item = wornId;  // 2.0.0 beta 4.1: what's on, never the name of the row it was picked from
        rec.cat = into.empty() ? 0 : into[0];
        rec.key = key;
        rec.keyAt = 0;
        wearlook::pieceOn(p, rec);
    }
    // 0.13.1: clothes that cover the body on a look: the look built again as a whole (the body hidden under what's worn now)
    if (!g_bakeHold && !g_savingOn && anyCovers(into) && wearlook::lookOn(p) && !wearlook::applying() && !wearlook::bake(p)) return false;
    const bool sayStandIn = standIn && shows && (!quiet || g_standInSaid.insert(id).second);
    if (quiet && !sayStandIn) return true;
    if (sayStandIn) util::notify(i18n::tr("%s: the game couldn't put %s on, so a similar one is on instead").c_str(), shown.c_str(), name.c_str());
    if (quiet) return true;
    if (sayStandIn) {
    } else if (ownHair && !(p == game::me() && catName == "Hair Color"))  // (on the one you play it's drawn on that hair too: hairfollow.cpp, which says so when it can't)
        util::notify(i18n::tr("%s: %s is on, but colours only show on the catalog's hairstyles. Put one on from Hair & Body > Hairstyles first").c_str(),
                     shown.c_str(), name.c_str());
    else if (shows && withHead) util::notify(i18n::tr("%s: %s, with its head").c_str(), shown.c_str(), name.c_str());
    else if (shows) util::notify("%s: %s", shown.c_str(), name.c_str());
    else util::notify(i18n::tr("%s: %s was put on, but nothing changed on screen (it may not fit this body)").c_str(), shown.c_str(), name.c_str());
    // Extra Pieces' pages don't change with what's worn: not rebuilt (Footwear has 2,048 rows) after each piece (0.12.0)
    if (ui::currentMenu() != g_extraCat && ui::currentMenu() != g_extraMenu) ui::refresh();
    return true;
}
// 1.3.9, worker: a pick from a list just went on the character you play: built again as a whole so it's drawn right.
// Hair and colours (Nate: "hair will only change color/refresh when you remove all clothing option"; his log: 03:27:51 a
// colour put on over a look with nothing built, 03:27:59 Take Off Everything, which builds, and it showed): over a look the
// look is built, as after a clothes pick; without one the character is, everything kept. The colour sliders aren't part of
// this: nothing is built after those, as since 1.3.8, and a list colour has let go of them before this runs.
// CLOTH: a garment over a face or body swapped by its pieces (Nate: "some torsos do not show in hoodies"): the game only
// decides which parts of the body a garment hides when it builds. Over a look that build is made as the piece goes on.
void drawnAnew(const Ped& p0, uint32_t id, const std::string& name, bool cloth) {
    const Ped p = !alive(p0) && util::now() - g_afreshAt < 10.0 ? game::me() : p0;  // 1.4.1: built afresh for this very pick
    if (!alive(p) || p != game::me() || g_bakeHold) return;
    const std::string cn = listName(id);
    const bool hair = cn == "Hairstyles" || cn == "Facial Hair" || cn == "Hair Color" || cn == "Facial Hair & Brow Color";
    if (!hair && !cloth) return;
    if (wearlook::lookOn(p) && !hair) return;
    ::wardrobe::builtWhole(p, name);
}
}  // namespace
// 2.0.0 beta 11, worker: the one you play built as a whole with what they wear, so hair and its colour are drawn as they are (hairfollow.cpp).
void builtWhole(const Ped& p, const std::string& name) {
    if (!alive(p)) return;
    if (wearlook::lookOn(p)) {
        if (!wearlook::applying() && wearlook::bake(p) && alive(p)) hairfollow::built(p, everyPiece(p));
        return;
    }
    static bool dropsBody = false;  // the build took the swapped body off: left alone from then on, this session
    if (dropsBody) return;
    std::vector<metaped::PieceKey> body;
    for (const metaped::Worn& x : everyPiece(p))
        if (metaped::bodyPart(x.cat) && haircolour::placeKind(x.cat) < 0 && x.keyAt >= 0 && x.key.lo) body.push_back(x.key);
    if (rebuildKeeping(p, name.c_str()) < 0 || !alive(p)) return;
    std::vector<metaped::PieceKey> lost;
    const std::vector<metaped::Worn> now = everyPiece(p);
    for (const metaped::PieceKey& k : body)
        if (!wearsPiece(now, uint32_t(k.lo))) lost.push_back(k);
    if (lost.empty()) return;
    dropsBody = true;
    const int back = wearKeys(p, lost, nullptr);
    util::log("wardrobe: %s: the build took %zu face or body pieces of the swap off: %d put back, and picks aren't built again this session", name.c_str(), lost.size(), back);
}
// 2.0.0 beta 11: the hair, beard and colours p has on, to see whether an outfit changed them.
std::vector<uint32_t> hairWorn(const Ped& p) {
    std::vector<uint32_t> v;
    for (const metaped::Worn& x : everyPiece(p)) if (x.item && (metaped::hair(x.cat) || haircolour::placeKind(x.cat) >= 0 || headHair(x.item, x.cat))) v.push_back(x.item);
    std::sort(v.begin(), v.end());
    return v;
}
namespace {
bool wearOnPed(const Ped p, const std::string who, const uint32_t id, const std::string name, const bool quiet, const uint32_t pack, const metaped::Worn* saved) {
    // 1.3.1: no second try with the other gender's key (Nate's log, 21:05: refused both ways on a body of gender 0; it
    // only made each refusal take twice as long)
    if (!personPiece(id) || g_prevBusy)
        return wearOnPedOnce(p, who, id, name, quiet, pack, saved) || (g_lastRefused && !g_prevBusy && takesAgain(p, name) && wearOnPedOnce(game::me(), who, id, name, quiet, pack, saved));
    const std::vector<metaped::Worn> before = pickList(id) && !g_pickBefore.empty() ? g_pickBefore : everyPiece(p);  // 1.3.9
    g_pickBefore.clear();
    Ped now = p;
    bool on = wearOnPedOnce(p, who, id, name, quiet, pack, saved);
    if (!on && g_lastRefused && takesAgain(p, name)) on = wearOnPedOnce(now = game::me(), who, id, name, quiet, pack, saved);
    if (on) notePick(now, id, before), g_peoplesAt = util::now();
    return on;
}

// Worker fiber: one piece off p, by its item; if the game kept it, by its category when nothing else is in it.
// quiet: no notifications (an outfit change reports once). True when it came off.
void (*g_onPieceOff)(const Ped&, uint32_t) = nullptr;
bool takeOffPedOnce(const Ped p, const std::string who, const uint32_t item, const uint32_t cat, const std::string name, const bool quiet);
bool takeOffPed(const Ped p, const std::string who, const uint32_t item, const uint32_t cat, const std::string name, const bool quiet) {
    const bool off = takeOffPedOnce(p, who, item, cat, name, quiet);
    if (off && !g_prevBusy && personPiece(item)) unpick(p, item, true), g_peoplesAt = util::now();  // 1.3.9: their own back in its place
    return off;
}
bool takeOffPedOnce(const Ped p, const std::string who, const uint32_t item, const uint32_t cat, const std::string name, const bool quiet) {
    const std::string shown = shownAs(p, who);  // on screen
    auto say = [quiet](const std::string& text) { if (!quiet) util::notify("%s", text.c_str()); return false; };
    if (!alive(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), shown.c_str()));
    // 1.3.9 (Nate's log, 03:25:31, 03:26:09, 03:29:55): a row picked while another piece was still going on (or a second time
    // while it was coming off) ran when its piece was already gone: 3 to 7 seconds of trying, then "the game keeps it on"
    std::vector<metaped::Worn> onNow;
    if (metaped::worn(p, &onNow, nullptr) && !onNow.empty() &&
        std::none_of(onNow.begin(), onNow.end(), [item](const metaped::Worn& x) { return x.item == item || (x.keyAt >= 0 && uint32_t(x.key.lo) == item); })) {
        util::log("wardrobe: %s (%08X) isn't on %s any more: nothing to take off", name.c_str(), item, who.c_str());
        std::vector<uint32_t>& was = addedOn(p);
        was.erase(std::remove(was.begin(), was.end(), item), was.end());
        if (!quiet) util::notify(i18n::tr("%s isn't wearing %s").c_str(), shown.c_str(), name.c_str());
        if (!quiet) ui::refresh();
        return false;
    }
    snapshot(p);
    std::string why;
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    // 1.3.9 (Hanna: a cloned person's tattoo on her character showed "Not removable"): a piece outside the Wardrobe's lists
    // can be tried off. If any part of the body (head, body layers, skin) goes with it, it was part of the body: it's put
    // straight back by its key and said so, never left as a hole.
    const bool unlisted = cat && !metaped::listable(cat) && !catalog(item);
    std::vector<metaped::Worn> wornBefore;
    metaped::PieceKey backKey{};
    int bodyBefore = 0;
    if (unlisted) {
        metaped::worn(p, &wornBefore, nullptr);
        for (const metaped::Worn& x : wornBefore) {
            bodyBefore += metaped::bodyPart(x.cat) && x.item != item;  // (lipstick, eyeliner and eye shadow sit in places of the face)
            if (x.item == item && x.keyAt >= 0 && x.key.lo) backKey = x.key;
        }
        if (!backKey.lo) metaped::pieceKey(p, item, &backKey, nullptr);
    }
    if (!metaped::removeItem(p, item, &why)) return say(util::fmt(i18n::tr("%s: couldn't take %s off: %s").c_str(), shown.c_str(), name.c_str(), i18n::tr(why).c_str()));
    if (unlisted) {
        for (int i = 0; i < 6 && alive(p); ++i) WAIT(50);
        std::vector<metaped::Worn> w;
        metaped::worn(p, &w, nullptr);
        int bodyAfter = 0;
        for (const metaped::Worn& x : w) bodyAfter += metaped::bodyPart(x.cat);
        if (bodyAfter < bodyBefore) {
            const bool back = backKey.lo && wearKeys(p, {backKey}, nullptr) > 0;
            util::log("wardrobe: %s (%08X, place %s) off %s took %d body parts with it: part of the body, put back: %s", name.c_str(), item,
                      metaped::name(cat).c_str(), who.c_str(), bodyBefore - bodyAfter, back ? "ok" : "FAILED (Restore Character)");
            return say(back ? util::fmt(i18n::tr("%s: %s is part of the body (the skin it was built with), so it can't come off on its own.").c_str(), shown.c_str(), name.c_str())
                            : util::fmt(i18n::tr("%s: %s is part of the body and didn't go back on. Use Restore Character.").c_str(), shown.c_str(), name.c_str()));
        }
    }
    bool gone = g_savingOn && listed(p, item, false) ? metaped::look(p, &after, nullptr) : settle(p, before, &after);
    const char* how = "by its item";
    if (!gone && cat) {
        int others = 0;  // other pieces in that category stay: only a category holding this piece alone comes off whole
        std::vector<metaped::Worn> w;
        metaped::worn(p, &w, nullptr);
        for (const metaped::Worn& x : w) others += x.cat == cat && x.item != item;
        if (!others && metaped::remove(p, {cat}, nullptr)) {
            gone = settle(p, before, &after);
            how = "by its category";
        }
    }
    std::vector<uint32_t>& mine = addedOn(p);
    mine.erase(std::remove(mine.begin(), mine.end(), item), mine.end());
    if (gone) wearlook::pieceOff(p, item);  // 0.13.1: off a look from Wear Their Look: kept off it
    if (gone && g_onPieceOff) g_onPieceOff(p, item);  // 1.3.9: off a swap's or clone's pieces too (they'd go back on with it)
    if (!g_bakeHold && !g_savingOn && gone && cat && metaped::covers(cat) && wearlook::lookOn(p) && !wearlook::applying() && !wearlook::bake(p)) return false;  // 0.13.1: built again as a whole
    util::log("wardrobe: took %s (%08X) off %s %s: look %zu -> %zu components, %s", name.c_str(), item, who.c_str(), how, before.size(), after.size(),
              gone ? "changed" : "unchanged");
    if (quiet) return gone;
    if (gone) util::notify(i18n::tr("%s took off %s").c_str(), shown.c_str(), name.c_str());
    else util::notify(i18n::tr("%s: the game keeps %s on").c_str(), shown.c_str(), name.c_str());
    ui::refresh();
    return gone;
}

// Worker fiber: Take Off Everything on any ped (the body rule of metaped::strip).
void stripPed(const Ped p, const std::string who) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    snapshot(p);
    const metaped::StripResult r = metaped::strip(p, storyPedNow(p));
    util::log("wardrobe: take off everything on %s: %s; body layers %s; asked %zu [%s], off %zu, back %zu, left on %zu [%s]", who.c_str(),
              r.ok ? "ran" : "failed", r.base ? "there" : r.bodyAssumed ? "assumed" : "missing", r.requested.size(),
              metaped::list(r.requested).c_str(), r.removed.size(), r.returned.size(), r.leftOn.size(), metaped::list(r.leftOn).c_str());
    if (!r.ok) return util::notify(i18n::tr("Couldn't take %s's clothes off: %s").c_str(), who.c_str(), i18n::tr(r.why).c_str());
    addedOn(p).clear();
    forgetCostume(p);  // 0.12.1: nothing of the set is left to put back
    stateOf(p).look = -1;
    const int off = int(r.removed.size());
    if (r.requested.empty())
        util::notify(i18n::tr(r.leftOn.empty() ? "%s isn't wearing anything that comes off" : "%s has no body under its clothes: only accessories come off, and it wears none").c_str(), who.c_str());
    else
        util::notify(i18n::tr("%s: %d piece%s off%s").c_str(), who.c_str(), off, i18n::plural(off), (r.base || r.bodyAssumed ? std::string() : " " + i18n::tr("(accessories only: this model has no body under its clothes)")).c_str());
    ui::refresh();
}

bool builtKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t pack);
// Worker fiber: Put Clothes Back on any ped: what wasn't there before comes off, what was there and is gone goes on again.
void restorePed(const Ped p, const std::string who) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    PedState& st = stateOf(p);
    if (!st.snapped) return util::notify(i18n::tr("%s is in its own clothes: Outfit & Body Manager hasn't changed them").c_str(), who.c_str());
    std::vector<Saved> original = st.original;
    const uint64_t model = st.model;
    // 2.0.0 beta 10 (Nate's log, 28 Dec 20:17:21: Put Clothes Back on a ped of his own, and the pigtails he had just picked were the
    // hair from before again): on the one you play it's about clothes. Hair, colours, makeup, beards, nails and tattoos stay as they are now.
    const bool own = p == game::me();
    auto theirs = [own](uint32_t item, uint32_t cat) { return own && (metaped::hair(cat) || headHair(item, cat) || selfPiece(item, cat) || personGroup(item, cat) >= 0); };
    std::vector<metaped::Worn> stay;
    if (own) {
        for (const metaped::Worn& x : everyPiece(p)) if (theirs(x.item, x.cat)) stay.push_back(x);
        original.erase(std::remove_if(original.begin(), original.end(), [&](const Saved& s) { return theirs(s.item, s.cat); }), original.end());
    }
    int originalLook = st.originalLook >= 0 ? st.originalLook : knownLook(model, originalItems(st));
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    // What has to go back on, and whether it can: a piece needs its key (from the game's record, else one built for it:
    // a catalog piece's by the game's key builder, an Extra Pieces kit or story piece the way Extra Pieces builds one, as
    // a saved outfit's 1:1 list does; such a piece the game put on with no key in its record used to stay off).
    std::vector<uint32_t> onNow;
    for (const Piece& q : piecesOn(p)) onNow.push_back(q.item);
    std::vector<metaped::PieceKey> keys;
    int noKey = 0;
    for (const Saved& s : original) {
        if (std::find(onNow.begin(), onNow.end(), s.item) != onNow.end()) continue;
        metaped::PieceKey k = s.key;
        if (!s.keyed && !builtKey(p, s.item, &k, 0)) { ++noKey; continue; }
        keys.push_back(k);
    }
    // Pieces without a key on a model with character looks (a story model's own clothes): back into its own look whole.
    // Nothing is taken off first, so a look that can't be found leaves the ped dressed.
    if (noKey && looks::count(p) > 0) {
        if (originalLook < 0) {
            util::log("wardrobe: put clothes back on %s: %d of its own pieces have no key and its look isn't known", who.c_str(), noKey);
            return util::notify(i18n::tr("%s's own clothes can't be put back piece by piece: put on the look it wore in Character Looks").c_str(), who.c_str());
        }
        std::string why;
        const looks::Result r = looks::wear(p, originalLook, &why);
        if (r != looks::Result::Done) {
            util::log("wardrobe: put clothes back on %s: its look %d: %s (%s)", who.c_str(), originalLook, looks::text(r), why.c_str());
            if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
            return util::notify(i18n::tr("%s: look %d didn't go on: %s").c_str(), who.c_str(), originalLook, i18n::tr(why).c_str());
        }
        settle(p, before, &after);
        if (own && alive(p)) {  // the look brings its own hair and makeup: what was on goes back
            std::vector<metaped::PieceKey> again;
            const std::vector<metaped::Worn> now = everyPiece(p);
            for (const metaped::Worn& x : stay)
                if (metaped::PieceKey k = x.key; !wearsPiece(now, x.item) && ((x.keyAt >= 0 && k.lo) || builtKey(p, x.item, &k, 0))) again.push_back(k);
            if (!again.empty()) wearKeys(p, again, nullptr);
            const std::vector<metaped::Worn> with = everyPiece(p);
            const bool hairOn = std::any_of(stay.begin(), stay.end(), [&with](const metaped::Worn& x) { return metaped::hair(x.cat) && wearsPiece(with, x.item); });
            for (const metaped::Worn& x : with)
                if (theirs(x.item, x.cat) && !wearsPiece(stay, x.item) && !naturalPiece(x.item, x.cat) && (!metaped::hair(x.cat) || hairOn)) metaped::removeItem(p, x.item, nullptr);
        }
        if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
        PedState& back = stateOf(p);  // looked up again: the wait can drop a gone ped's state
        back.added.clear();
        back.look = originalLook;
        util::log("wardrobe: put clothes back on %s: its own look %d; look %zu -> %zu", who.c_str(), originalLook, before.size(), after.size());
        util::notify(i18n::tr("%s is back in its own clothes (look %d)").c_str(), who.c_str(), originalLook);
        return ui::refresh();
    }
    int off = 0;
    for (const Piece& q : piecesOn(p)) {
        bool was = false;
        for (const Saved& s : original) was |= s.item == q.item;
        if (!was && !wearsPiece(stay, q.item) && metaped::removeItem(p, q.item, nullptr)) ++off;
    }
    if (off) WAIT(200);
    std::vector<uint32_t> missing;
    const int on = keys.empty() ? 0 : wearKeys(p, keys, &missing);
    settle(p, before, &after);
    if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    PedState& back = stateOf(p);
    back.added.clear();
    back.look = -1;
    util::log("wardrobe: put clothes back on %s: %d off, %d of %zu back on, %zu didn't load, %d without a key; look %zu -> %zu", who.c_str(), off, on,
              keys.size(), missing.size(), noKey, before.size(), after.size());
    if (missing.empty() && !noKey) util::notify(i18n::tr("%s is back in its own clothes").c_str(), who.c_str());
    else util::notify(i18n::tr("%s is back in its own clothes, except %d piece%s the game wouldn't load").c_str(), who.c_str(),
                      int(missing.size()) + noKey, i18n::plural(int(missing.size()) + noKey));
    ui::refresh();
}

void learnLook(const Ped& p, int index);
// ---- Outfits for any ped: the engine\outfits.ini, "slot.N = <model name>|<outfit>" (0.10.0) -----------------------------
// Ten slots for any model, shown on every Outfits page (the Wardrobe as a model, NPC Inspector > Clothing, Spawner >
// Clothing) and on Jason's and Lucia's: wearing one of another model makes the ped that model first (you become it; an
// NPC is swapped for one of that model where it stands), then dresses it, so a slot is a whole character.
// An outfit is what the ped wears, saved so it comes back exactly (1:1):
//   look:N        the character look it starts from (looks.cpp), when the ped's own pieces have no key: a story model's
//                 clothes (cs_mandy's: none of 34 keyed) can only come back as its look
//   LO:HI         every other piece by its 12-byte key (LO:0 for a catalog piece the record held no key for: its key is
//                 built for the body when it goes on; 0.12.0: also an Extra Pieces kit or story piece, LO its pack and item)
//   -ITEM         a piece of that look that wasn't worn (taken off after the look goes on)
//   ?ITEM         a piece that can't be saved (no key, not in the catalog or Extra Pieces): kept if the ped still wears it, so loading
//                 never takes off what couldn't have been put back
// Wearing one is a difference, not a strip and a redress: pieces not in the outfit come off, the ones it has and the ped
// lacks go on, the rest stays.
// The model is its own name (cs_mandy), not the name the menu shows. Before this an outfit was filed per model under the
// shown name in lower case ("model.cs mandy_1"), which has a space, and saveOutfits drops keys with a space, so no
// outfit of a ped in the lists was ever kept; outfits filed per model without a space (model.<name>_N) are moved into
// free slots the first time an Outfits page opens.
struct Outfit {
    int look = -1;
    std::vector<metaped::PieceKey> keys;
    std::vector<uint32_t> minus, kept;
    // 0.11.0: every piece the ped wore when it was saved (=item:category[:key lo:key hi:gender]), body, hair, makeup and
    // tattoos included: what the outfit is put back to, 1:1, after the look and keys above (exactly()). Only in saved
    // outfits (a slot, a saved NPC), always worn by a ped of the model it was saved on.
    std::vector<metaped::Worn> exact;
    bool empty() const { return look < 0 && keys.empty() && exact.empty(); }
    int pieces() const { return exact.empty() ? int(keys.size()) + (look >= 0 ? 1 : 0) : int(exact.size()); }
};
// The 1:1 list's tokens (also in a story character's outfit, jason_N, after its wardrobe items).
std::string exactTokens(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v)
        out += util::fmt(",=%08X:%08X", x.item, x.cat) +
               (x.keyAt >= 0 ? util::fmt(":%016llX:%08X:%d", (unsigned long long)x.key.lo, x.key.hi, x.key.gender) : std::string());
    return out;
}
// One "=item:category[:key]" token into *out (false: not one).
bool exactToken(const std::string& e, std::vector<metaped::Worn>* out) {
    if (e.empty() || e[0] != '=') return false;
    const std::vector<std::string> f = util::split(e.substr(1), ':');
    if (f.size() < 2) return true;
    metaped::Worn w;
    w.item = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
    w.cat = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
    if (f.size() >= 5) {
        w.key.lo = strtoull(f[2].c_str(), nullptr, 16);
        w.key.hi = uint32_t(strtoul(f[3].c_str(), nullptr, 16));
        w.key.gender = atoi(f[4].c_str());
        w.keyAt = w.key.lo ? 0 : -1;
    }
    if (w.item) out->push_back(w);
    return true;
}
// Every piece on p now (with its key where the game's record holds one): what a saved outfit puts back 1:1.
std::vector<metaped::Worn> everyPiece(const Ped& p) {
    std::vector<metaped::Worn> w, out;
    if (!metaped::worn(p, &w, nullptr)) return out;
    for (const metaped::Worn& x : w)
        if (x.item && std::none_of(out.begin(), out.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) out.push_back(x);
    return out;
}
std::string pieceList(const std::vector<metaped::Worn>& v) {
    std::string out;
    for (const metaped::Worn& x : v) out += (out.empty() ? "" : " ") + metaped::name(x.cat) + util::fmt(":%08X", x.item);
    return out.empty() ? "none" : out;
}
// 1.4.1 (Nate, 25 Dec: "make sure the menu picks up new clothing even if its from another mod if thats possible and stable"): the
// clothes and accessories on p with no key in the record and outside the shops' lists, keyed by the variant the game holds of
// them, whoever put them on. Read off the character in the game, nothing of another mod's. A key is only taken when the game
// says that its piece is loaded, which a worn one is.
// 2.0.0 beta 4.1 (Nate: "i want it to always save that exact piece"): in whatever version, also one our lists don't have, and a shop's
// piece worn in another version than the shop's. all (a save): also when the game doesn't confirm the key as a loaded piece, since its
// word for the item and the version is all that's needed to ask for the same one again. Otherwise that version is only noted (key.lo with
// keyAt -1), so that nothing here puts another version on over it.
void keyFromGame(const Ped& p, std::vector<metaped::Worn>* on, bool all) {
    auto wants = [](const metaped::Worn& x) { return x.item && x.cat && (x.keyAt < 0 || !x.key.lo) && versioned(x.item, x.cat); };
    if (!alive(p) || std::none_of(on->begin(), on->end(), wants)) return;
    const int g = metaped::bodyGender(p);
    const std::vector<std::pair<uint32_t, uint32_t>> held = g < 0 ? std::vector<std::pair<uint32_t, uint32_t>>{} : kits::wornBy(p);
    for (metaped::Worn& x : *on) {
        if (!wants(x)) continue;
        const bool shop = catalog(x.item) != nullptr;
        const char* how = "the game doesn't say its variant";
        uint32_t variant = 0;
        for (const auto& h : held) {
            if (h.first != x.item) continue;
            variant = h.second ? h.second : kBaseVariant;
            metaped::PieceKey k;
            if (shop && (!metaped::pieceKey(p, x.item, &k, nullptr) || versionOf(k) == variant)) { how = nullptr; break; }  // the shop's own
            k.lo = uint64_t(x.item) | (uint64_t(variant) << 32);
            k.hi = uint32_t((g << 4) | 1) | (0x04u << 8) | (0x0Fu << 16) | (0xFFu << 24);  // as extraKey makes them
            k.gender = g;
            bool in = false;
            for (uint32_t lods : {0x0Fu, 0x03u, 0x01u, 0x08u}) {
                metaped::PieceKey one = k;
                one.hi = (one.hi & ~0x00FF0000u) | (lods << 16);
                in = in || metaped::pieceLoaded(one) == 1;
            }
            x.key = k;
            if (in || (all && !shop)) x.keyAt = 0;
            how = in ? "its key found" : "the game doesn't know its key as a loaded piece";
            if (in) break;
        }
        static std::set<std::pair<uint32_t, uint32_t>> said;
        if (how && !(shop && !variant) && said.insert({x.item, variant}).second)
            util::log("wardrobe: %08X (%s) on %s, whoever put it on: %s, variant %08X: %s", x.item, metaped::name(x.cat).c_str(), pedLabel(p).c_str(),
                      shop ? "a shop's piece in another version" : !extra(x.item) ? "in no list of ours" : !variant || extra(x.item, variant) ? "in a list of ours"
                      : "in a list of ours, but not this version", variant, how);
    }
}
int wearKeys(const Ped& p, const std::vector<metaped::PieceKey>& keys, std::vector<uint32_t>* missing);
// A key for a piece whose record holds none, built for p's body: a catalog piece's by the game's key builder, a piece
// outside the catalog the way Extra Pieces builds one (kit and story outfit pieces). The game's own pieces can come with
// no key in their record (a mask bought in its shop or put on in a mission, TheAngryPenguin's report, 0.12.0), and a
// saved outfit used to leave every such piece off when it was worn. 0.12.1: anything else by the game's key builder, as
// wearOnPed puts it on (Wear by Hash: gloves 8C8642BF and a balaclava C0DE3D00 are in neither list, the game builds their
// key, and a saved outfit left them off and said "except 2 pieces the game wouldn't change"). False: nothing knows the piece.
bool builtKey(const Ped& p, uint32_t item, metaped::PieceKey* k, uint32_t pack = 0) {
    if (catalog(item)) return metaped::pieceKey(p, item, k, nullptr);
    if (extraKey(p, item, pack, k) || (pack && extraKey(p, item, 0, k))) return true;
    return (pack && metaped::pieceKey(p, item, k, nullptr, pack)) || metaped::pieceKey(p, item, k, nullptr);
}

// ---- Costume sets (0.12.1) ----------------------------------------------------------------------------------------
// An animal costume has no head of its own: the game's NPC outfits put a novelty mask on with it (kKitWith, from the ped
// kit files), or a balaclava wrap in its place. In game (0.12.0) the head went on "in the mask's place" only: a balaclava
// or a hat kept the black suit's head (Animal Costume 1 style 2) from showing, and switching to another costume left the
// old head on (the suits share a category, the heads don't come off with them). Now a costume and its head are one set:
// - on: the head's place is cleared first (masks, wraps, hats, helmets) and what was there is kept; then the head goes on,
//   with a real wait for it (it comes from the suit's own kit, just registered, so a memo of an earlier failed load
//   isn't trusted);
// - another costume: the old head comes off, or is swapped for the new one; with no head, what the old head took the
//   place of goes back;
// - the suit taken off: its head comes off too and what the set took the place of goes back (only where nothing else
//   has taken that place since);
// - picked again while its head is missing: the head goes on.
// The state is per ped (PedState), read and written around the waits (a ped's state can be dropped while a job waits).
constexpr uint32_t kHeadPlace[] = {
    0x7505EF42u, 0xAD29236Eu, 0xD06BD5B2u,  // masks, altmasks, proxymasks
    0xBF718B3Au, 0xD2F55047u, 0x398A31B5u,  // wraps (balaclavas), altwraps, proxywraps
    0x9925C067u, 0x1D79B81Cu, 0xF9C3EB12u,  // hats
    0x119F1244u, 0xFC12C26Eu, 0x6AA98185u,  // helmets
};
bool inHeadPlace(uint32_t cat) { return std::find(std::begin(kHeadPlace), std::end(kHeadPlace), cat) != std::end(kHeadPlace); }
const KitWith* headOf(const ExtraItem* xi) {
    if (!xi) return nullptr;
    for (const KitWith& kw : kKitWith)
        if (kw.item == xi->item && kw.pack == xi->pack && kw.with) return &kw;
    return nullptr;
}
bool wearsPiece(const std::vector<metaped::Worn>& on, uint32_t item) {
    return std::any_of(on.begin(), on.end(), [item](const metaped::Worn& x) { return x.item == item; });
}
// Worker fiber: the pieces of `was` back on p where their place is free (nothing else in their category now). How many.
int putBackFree(const Ped& p, const std::vector<metaped::Worn>& was) {
    if (was.empty() || !alive(p)) return 0;
    const std::vector<metaped::Worn> on = everyPiece(p);
    std::vector<metaped::PieceKey> keys;
    for (metaped::Worn x : was) {
        if (std::any_of(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.item == x.item || y.cat == x.cat; })) continue;
        if (x.keyAt >= 0 || builtKey(p, x.item, &x.key)) keys.push_back(x.key);
    }
    return keys.empty() ? 0 : wearKeys(p, keys, nullptr);
}
void forgetCostume(const Ped& p) {
    const auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end()) return;
    it->second.costume = it->second.costumeHead = 0;
    it->second.underCostume.clear();
}
// Worker fiber: costume `id` (extra xi) is on p; its head goes on in place of what's on the head, and the set it
// replaced comes off whole. True when its head is on.
bool dressCostume(const Ped& p, const std::string& who, uint32_t id, const ExtraItem* xi) {
    if (!alive(p)) return false;
    const KitWith* kw = headOf(xi);
    const uint32_t head = kw ? kw->with : 0;
    uint32_t oldHead = 0;
    std::vector<metaped::Worn> under;
    {
        const PedState& st = stateOf(p);
        oldHead = st.costumeHead;
        under = st.underCostume;
    }
    std::vector<metaped::Worn> on = everyPiece(p);
    // the old set's head (and any other costume head: one an outfit put on, say) comes off unless it's this set's own
    std::vector<uint32_t> heads;
    for (const KitWith& k : kKitWith) heads.push_back(k.with);
    int off = 0;
    for (const metaped::Worn& x : on)
        if (x.item != head && (x.item == oldHead || std::find(heads.begin(), heads.end(), x.item) != heads.end()) && metaped::removeItem(p, x.item, nullptr)) ++off;
    if (!head) {  // a costume with no head: what the old head took the place of goes back
        if (off) for (int i = 0; i < 3; ++i) WAIT(0);
        const int back = putBackFree(p, under);
        PedState& st = stateOf(p);
        st.costume = id;
        st.costumeHead = 0;
        st.underCostume.clear();
        util::log("wardrobe: costume %08X on %s: no head of its own; %d old head(s) off, %d piece(s) it had replaced back", id, who.c_str(), off, back);
        return false;
    }
    if (wearsPiece(on, head) && !off) {  // already in place
        PedState& st = stateOf(p);
        st.costume = id;
        st.costumeHead = head;
        return true;
    }
    // the head's place cleared: what's there is kept, to go back when the set comes off
    for (const metaped::Worn& x : on) {
        if (!inHeadPlace(x.cat) || x.item == head || x.item == oldHead || std::find(heads.begin(), heads.end(), x.item) != heads.end()) continue;
        if (!wearsPiece(under, x.item)) under.push_back(x);
        if (metaped::removeItem(p, x.item, nullptr)) ++off;
    }
    if (off) for (int i = 0; i < 3; ++i) WAIT(0);
    // its keys may be remembered as never loading (its kit wasn't registered then): the suit just registered it
    std::vector<uint32_t> items{head};
    for (uint32_t a : kitAlts(head, kw->withPack)) items.push_back(a);
    for (auto k = g_neverLoaded.begin(); k != g_neverLoaded.end();)
        k = std::find(items.begin(), items.end(), uint32_t(k->first.first)) != items.end() ? g_neverLoaded.erase(k) : std::next(k);
    const ExtraItem* hx = extra(head, kw->withPack);
    const std::string label = hx ? xlabel(*hx) : std::string("head");
    bool ok = wearOnPed(p, who, head, label, true, kw->withPack);
    if (!ok && alive(p) && !superseded()) {  // once more: a build or the kit may still have been landing
        WAIT(500);
        ok = wearOnPed(p, who, head, label, true, kw->withPack);
    }
    if (!game::exists(p)) return false;
    PedState& st = stateOf(p);
    st.costume = id;
    st.costumeHead = ok ? head : 0;
    st.underCostume = under;
    util::log("wardrobe: costume %08X on %s: its head %08X %s; %d piece(s) off its place, %zu kept to put back", id, who.c_str(), head,
              ok ? "went on too" : "didn't go on", off, under.size());
    return ok;
}
// Worker fiber: `item` came off p by hand. The costume set's suit: its head comes off too, and what the set took the
// place of goes back. Its head alone: the set has no head now (the suit coming off still puts things back).
void costumeOff(const Ped& p, const std::string& who, uint32_t item) {
    const auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end() || !item) return;
    if (item == it->second.costumeHead) { it->second.costumeHead = 0; return; }
    if (item != it->second.costume) return;
    const uint32_t head = it->second.costumeHead;
    const std::vector<metaped::Worn> under = it->second.underCostume;
    forgetCostume(p);
    if (!alive(p)) return;
    bool headOff = false;
    if (head && wearsPiece(everyPiece(p), head) && metaped::removeItem(p, head, nullptr)) {
        headOff = true;
        for (int i = 0; i < 3; ++i) WAIT(0);
    }
    const int back = putBackFree(p, under);
    util::log("wardrobe: costume %08X off %s: its head %s, %d of %zu piece(s) it had replaced back", item, who.c_str(),
              headOff ? "off too" : "wasn't on", back, under.size());
}
// Worker fiber: p made to wear exactly `want` (a saved outfit's 1:1 list), piece by piece. Pieces it doesn't have come
// off by item (only clothing, accessories, hair and catalog pieces: a piece of an unknown category can be part of the
// body); pieces it has that p lacks go on by their own key, or one built for them (builtKey). Hair only comes off once
// the saved hair is on in its place (a ped's own hair may have no key). Three passes; *left gets what still differs.
// True when p wears exactly that.
bool exactly(const Ped& p, const std::vector<metaped::Worn>& wantIn, const std::string& who, std::vector<metaped::Worn>* left = nullptr) {
    // 0.12.1: a body layer taken off in Body Layers stays off: an outfit saved with it on doesn't put it back (Body Layers
    // would take it off again, and the outfit would say it "wouldn't change")
    std::vector<metaped::Worn> want;
    for (const metaped::Worn& x : wantIn)
        if (!layerKeptOff(p, x.item)) want.push_back(x);
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& x) { return x.item == item; }); };
    std::vector<metaped::Worn> extra, missing, fixedNot;
    std::vector<uint32_t> tried;  // a piece that didn't go on isn't tried again (each try waits for its files)
    for (metaped::Worn& x : want) {  // 2.0.0 beta 4.1: in its own version, never by the key of a stand-in
        metaped::PieceKey k;
        if (exactKeyOf(p, x, &k)) x.key = k;
    }
    for (int pass = 1; pass <= 3; ++pass) {
        std::vector<metaped::Worn> on = everyPiece(p);
        if (on.empty()) break;
        extra.clear();
        missing.clear();
        fixedNot.clear();
        for (const metaped::Worn& x : want) {
            if (isOnAs(p, on, x)) continue;
            metaped::Worn y = x;
            const bool fresh = std::find(tried.begin(), tried.end(), x.item) == tried.end();
            // the head and the body only come with a build (metaped::buildPart): never by a key built here
            if (fresh && (y.keyAt >= 0 || (!metaped::buildPart(y.cat) && builtKey(p, y.item, &y.key)))) missing.push_back(y);
            else fixedNot.push_back(x);
        }
        for (const metaped::Worn& x : on) {
            if (in(want, x.item)) continue;
            if (bodyPiece(x.item, x.cat) || !(metaped::listable(x.cat) || catalog(x.item))) { fixedNot.push_back(x); continue; }
            // hair: only when no saved hair of the same kind is still missing (it would leave them bald)
            if (metaped::hair(x.cat) && std::any_of(fixedNot.begin(), fixedNot.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat; })) {
                fixedNot.push_back(x);
                continue;
            }
            extra.push_back(x);
        }
        if (extra.empty() && missing.empty()) break;
        util::log("wardrobe: %s, 1:1 (pass %d): off %s; on %s", who.c_str(), pass, pieceList(extra).c_str(), pieceList(missing).c_str());
        // the missing first, so hair is never left off
        std::vector<metaped::PieceKey> keys;
        for (const metaped::Worn& x : missing) keys.push_back(x.key), tried.push_back(x.item);
        std::vector<uint32_t> didnt;
        std::vector<metaped::PieceKey> others;  // the same items in another version: off first, and back when the right one won't
        for (const metaped::PieceKey& k : keys) {
            uint32_t which = 0;
            if (!in(on, uint32_t(k.lo)) || !otherVersionOn(p, uint32_t(k.lo), versionOf(k), &which)) continue;
            metaped::PieceKey o = k;
            o.lo = (k.lo & 0xFFFFFFFFull) | (uint64_t(which) << 32);
            util::log("wardrobe: %s: %08X is on in version %08X, saved in %08X", who.c_str(), uint32_t(k.lo), which, versionOf(k));
            if (metaped::removeItem(p, uint32_t(k.lo), nullptr)) others.push_back(o);
        }
        if (!others.empty()) for (int i = 0; i < 3; ++i) WAIT(0);
        if (!keys.empty()) wearKeys(p, keys, &didnt);
        for (const metaped::PieceKey& o : others)
            if (std::find(didnt.begin(), didnt.end(), uint32_t(o.lo)) != didnt.end() && alive(p)) metaped::wearPiece(p, o);
        for (const metaped::Worn& x : extra) {
            // hair stays while the saved hair of its kind didn't go on (a built key can be refused): never bald
            if (metaped::hair(x.cat) && std::any_of(missing.begin(), missing.end(), [&](const metaped::Worn& y) {
                    return y.cat == x.cat && std::find(didnt.begin(), didnt.end(), uint32_t(y.key.lo)) != didnt.end(); }))
                continue;
            metaped::removeItem(p, x.item, nullptr);
        }
        WAIT(250);
    }
    // What still differs, read once more.
    std::vector<metaped::Worn> on = everyPiece(p), diff;
    for (const metaped::Worn& x : want)
        if (!isOnAs(p, on, x)) diff.push_back(x);
    // 1.3.6 (Jamie Cross): a piece on them that the outfit never takes off (part of the body, or neither clothing nor in
    // the catalog) isn't one "the game wouldn't change": it was never asked to
    for (const metaped::Worn& x : on)
        if (!in(want, x.item) && !bodyPiece(x.item, x.cat) && (metaped::listable(x.cat) || catalog(x.item))) diff.push_back(x);
    if (left) *left = diff;
    if (diff.empty()) util::log("wardrobe: %s wears exactly the saved %zu pieces", who.c_str(), want.size());
    else util::log("wardrobe: %s differs from the saved outfit in %zu piece%s: %s", who.c_str(), diff.size(), diff.size() == 1 ? "" : "s",
                   pieceList(diff).c_str());
    return diff.empty();
}
std::string modelId(const Ped& p) {
    const uint64_t key = game::modelOf(p);
    const models::Model* m = models::find(models::PEDS, key);
    return m ? util::lower(m->name) : util::fmt("0x%016llX", (unsigned long long)key);
}
std::string slotKey(int slot) { return util::fmt("slot.%d", slot); }
uint64_t modelOfId(const std::string& id) {
    const bool hex = id.size() > 2 && id[0] == '0' && (id[1] == 'x' || id[1] == 'X');
    return hex ? strtoull(id.c_str() + 2, nullptr, 16) : util::modelKey(id);
}
std::string encode(const Outfit& o) {
    std::string out;
    auto add = [&](const std::string& t) { out += (out.empty() ? "" : ",") + t; };
    if (o.look >= 0) add(util::fmt("look:%d", o.look));
    for (const metaped::PieceKey& k : o.keys) add(util::fmt("%016llX:%08X", (unsigned long long)k.lo, k.hi));
    for (uint32_t it : o.minus) add(util::fmt("-%08X", it));
    for (uint32_t it : o.kept) add(util::fmt("?%08X", it));
    const std::string ex = exactTokens(o.exact);
    if (!ex.empty()) out += out.empty() ? ex.substr(1) : ex;
    return out;
}
Outfit decode(const std::string& s) {
    Outfit o;
    for (std::string e : util::split(s, ',')) {
        e = util::trim(e);
        if (e.empty()) continue;
        if (exactToken(e, &o.exact)) continue;
        if (e.rfind("look:", 0) == 0) { o.look = atoi(e.c_str() + 5); continue; }
        if (e[0] == '-' || e[0] == '?') {
            if (const uint32_t it = uint32_t(strtoul(e.c_str() + 1, nullptr, 16))) (e[0] == '-' ? o.minus : o.kept).push_back(it);
            continue;
        }
        const size_t c = e.find(':');
        if (c == std::string::npos) continue;
        metaped::PieceKey k;
        k.lo = strtoull(e.substr(0, c).c_str(), nullptr, 16);
        k.hi = uint32_t(strtoul(e.substr(c + 1).c_str(), nullptr, 16));
        if (uint32_t(k.lo)) o.keys.push_back(k);
    }
    return o;
}
struct Slot {
    uint64_t model = 0;
    std::string id;  // the model's own name, or 0x key
    Outfit o;
    bool empty() const { return !model || o.empty(); }
};
Slot readSlot(const util::Ini& ini, int slot) {
    Slot s;
    const std::string v = ini.get(slotKey(slot));
    const size_t bar = v.find('|');
    if (bar == std::string::npos) return s;
    s.id = util::trim(v.substr(0, bar));
    s.model = s.id.empty() ? 0 : modelOfId(s.id);
    s.o = decode(v.substr(bar + 1));
    return s;
}
std::string slotWho(const Slot& s) { return peds::nameOf(s.model); }
std::string slotSummary(const Slot& s) {
    if (s.empty()) return i18n::tr("Empty: save one first.");
    if (!s.o.exact.empty()) return util::fmt(i18n::tr("%s: %d pieces, saved 1:1").c_str(), slotWho(s).c_str(), int(s.o.exact.size()));
    return s.o.look >= 0 ? util::fmt(i18n::tr("%s: look %d and %d more").c_str(), slotWho(s).c_str(), s.o.look, int(s.o.keys.size()))
                         : util::fmt(i18n::tr("%s: %d pieces").c_str(), slotWho(s).c_str(), int(s.o.keys.size()));
}
// How many outfit slots a list has (count.slots: any model's; count.jason / count.lucia: a story character's): 15 at
// first, 5 more each time Add More Slots is pressed.
int slotCount(const util::Ini& ini, const std::string& which) {
    return std::max(kOutfitSlots, std::min(kMostSlots, ini.geti("count." + which, kOutfitSlots)));
}
int slotCount(const std::string& which) {
    util::Ini ini;
    ini.load(outfitsPath());
    return slotCount(ini, which);
}
// 5 more slots in a list (count.<which> in outfits.ini).
void addSlots(const std::string& which) {
    util::Ini ini;
    ini.load(outfitsPath());
    const int n = std::min(kMostSlots, slotCount(ini, which) + kMoreSlots);
    ini.seti("count." + which, n);
    saveOutfits(ini);
    util::notify(i18n::tr("%d outfit slots").c_str(), n);
}
// The Add More Slots row at the bottom of a list of outfit slots.
void addSlotsRow(ui::Menu& m, const std::string& which) {
    const int now = slotCount(which);
    if (now >= kMostSlots) return;
    m.action(i18n::tr("Add More Slots"), util::fmt(i18n::tr("%d more outfit slots here (%d now, up to %d).").c_str(), kMoreSlots, now, kMostSlots),
             [which] { addSlots(which); ui::refresh(); })
        .val([now] { return util::fmt("%d", now); });
}
// Outfits filed per model by earlier 0.10.0 builds (model.<model>_N): into free slots, once. True when any moved.
bool migrateOutfits(util::Ini& ini) {
    std::vector<std::pair<std::string, std::string>> old;
    for (const auto& kv : ini.kv)
        if (kv.first.rfind("model.", 0) == 0 && !kv.second.empty() && kv.first.find(' ') == std::string::npos) old.push_back(kv);
    bool moved = false;
    for (const auto& [k, v] : old) {
        const size_t us = k.rfind('_');
        if (us == std::string::npos || us <= 6) continue;
        int free = 0;
        for (int i = 1; i <= slotCount(ini, "slots") && !free; ++i)
            if (ini.get(slotKey(i)).empty()) free = i;
        if (!free) { util::log("wardrobe: no free outfit slot for %s (kept as it is)", k.c_str()); break; }
        ini.set(slotKey(free), k.substr(6, us - 6) + "|" + v);
        ini.set(k, "");
        util::log("wardrobe: outfit %s moved to slot %d", k.c_str(), free);
        moved = true;
    }
    return moved;
}

// What p wears now, as an outfit. sameModelLook: the look may be used (false when it's going on a ped of another model).
Outfit capture(const Ped& p, bool sameModelLook = true) {
    Outfit o;
    const std::vector<Piece> on = piecesOn(p);
    std::vector<uint32_t> items, loose;  // loose: no key and not in the catalog
    for (const Piece& q : on) {
        items.push_back(q.item);
        if (!q.keyed && !catalog(q.item)) loose.push_back(q.item);
    }
    const uint64_t model = game::modelOf(p);
    const auto sigs = g_lookItems.find(model);
    const std::vector<uint32_t>* sig = nullptr;
    if (sameModelLook && !loose.empty() && sigs != g_lookItems.end()) {
        // the look it wears: the one the engine put on last, else the one holding all its keyless pieces (most in common)
        const int last = lastLook(p);
        const auto it = sigs->second.find(last);
        if (it != sigs->second.end()) o.look = last, sig = &it->second;
        size_t best = 0;
        for (const auto& [look, have] : sigs->second) {
            if (sig) break;
            const bool holds = std::all_of(loose.begin(), loose.end(), [&](uint32_t x) { return std::binary_search(have.begin(), have.end(), x); });
            size_t common = 0;
            for (uint32_t x : items) common += std::binary_search(have.begin(), have.end(), x) ? 1 : 0;
            if (holds && common > best) best = common, o.look = look;
        }
        if (!sig && o.look >= 0) sig = &sigs->second.at(o.look);
    }
    for (const Piece& q : on) {
        if (sig && std::binary_search(sig->begin(), sig->end(), q.item)) continue;  // comes with the look
        if (q.keyed) o.keys.push_back(q.key);
        else if (catalog(q.item)) o.keys.push_back(metaped::PieceKey{q.item, 0, -1});
        else if (const ExtraItem* x = extra(q.item))  // a kit or story piece with no key in its record: built for the body (keyFor)
            o.keys.push_back(metaped::PieceKey{q.item | (uint64_t(x->pack) << 32), 0, -1});
        else o.kept.push_back(q.item);
    }
    if (sig)
        for (uint32_t x : *sig)
            if (std::find(items.begin(), items.end(), x) == items.end()) o.minus.push_back(x);
    return o;
}
// The key of `k`'s piece for p's body: the same key when it was made for the same body, else built again for p (the
// same item and pack); a piece outside the catalog as Extra Pieces builds its key (0.12.0). False: the piece has no
// version for that body.
bool keyFor(const Ped& p, const metaped::PieceKey& k, metaped::PieceKey* out) {
    if (k.hi && int((k.hi & 0xFF) >> 4) == metaped::bodyGender(p)) { *out = k; return true; }  // key byte 8: gender << 4 | 1
    if (k.hi && metaped::pieceKey(p, uint32_t(k.lo), out, nullptr, uint32_t(k.lo >> 32))) return true;  // its pack, this body
    if (!catalog(uint32_t(k.lo)) && builtKey(p, uint32_t(k.lo), out, uint32_t(k.lo >> 32))) return true;  // an extra piece
    return metaped::pieceKey(p, uint32_t(k.lo), out, nullptr);                                        // the default pack
}
// Worker fiber: dress p in an outfit (a saved one, or another ped's look), 1:1: its look first when it has one, then
// every listed piece the outfit doesn't have off, and the pieces it has that p lacks on. Covering clothes on a ped with
// no body under them, and hair, only come off where a piece of the outfit took their place.
void dressPedIn(Ped p, const std::string who, const Outfit o, const std::string what) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    if (o.empty()) return util::notify(i18n::tr("%s: %s has nothing in it").c_str(), who.c_str(), what.c_str());
    if (p == game::me() && wearlook::active()) {  // the look you wear off first (it would come back)
        wearlook::takeOff(nullptr, true);
        p = game::me();  // built afresh: the ped you play now is a new one
        if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    }
    snapshot(p);
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    if (o.look >= 0) {
        std::string why;
        const looks::Result r = looks::wear(p, o.look, &why);
        if (r != looks::Result::Done) {
            util::log("wardrobe: dressing %s in %s: its look %d: %s (%s)", who.c_str(), what.c_str(), o.look, looks::text(r), why.c_str());
            if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
            return util::notify(i18n::tr("%s: look %d didn't go on: %s").c_str(), who.c_str(), o.look, i18n::tr(why).c_str());
        }
        std::vector<metaped::Component> mid;
        settle(p, before, &mid);
        if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
        learnLook(p, o.look);
    }
    // What it should wear: the look's pieces (now on) but the ones taken off, the saved pieces for this body, and what
    // couldn't be saved if it's still on.
    std::vector<metaped::PieceKey> mine;
    int noFit = 0;
    for (const metaped::PieceKey& k : o.keys) {
        metaped::PieceKey own;
        if (keyFor(p, k, &own)) mine.push_back(own);
        else ++noFit;
    }
    std::vector<uint32_t> target(o.kept);
    const std::vector<Piece> now = piecesOn(p);
    // after its look: what the look put on, but the pieces it lists as off; a catalog piece left from before (never part of
    // a model's own look) stays only if the outfit has it
    if (o.look >= 0)
        for (const Piece& q : now)
            if (std::find(o.minus.begin(), o.minus.end(), q.item) == o.minus.end() && !catalog(q.item)) target.push_back(q.item);
    for (const metaped::PieceKey& k : mine) target.push_back(uint32_t(k.lo));
    auto wanted = [&](uint32_t item) { return std::find(target.begin(), target.end(), item) != target.end(); };
    std::vector<uint32_t> cats;
    metaped::read(p, &cats, nullptr);
    const bool body = storyPedNow(p) || metaped::hasBody(cats);
    int off = 0;
    // Held back, off only once a piece of the outfit takes their place: covering clothes on a ped with no body under them,
    // and hair (its own hair may have no key, so taking a hairstyle off could leave it bald).
    std::vector<Piece> held;
    for (const Piece& q : now) {
        if (wanted(q.item)) continue;
        if ((metaped::covers(q.cat) && !body) || metaped::hair(q.cat)) { held.push_back(q); continue; }
        if (metaped::removeItem(p, q.item, nullptr)) ++off;
    }
    if (off) WAIT(200);
    std::vector<metaped::PieceKey> toWear;
    for (const metaped::PieceKey& k : mine)
        if (std::find_if(now.begin(), now.end(), [&](const Piece& q) { return q.item == uint32_t(k.lo); }) == now.end()) toWear.push_back(k);
    std::vector<uint32_t> missing;
    const int on = toWear.empty() ? 0 : wearKeys(p, toWear, &missing);
    if (!held.empty()) {
        std::vector<metaped::Worn> w;
        metaped::worn(p, &w, nullptr);
        for (const Piece& q : held) {
            const bool replaced = std::any_of(w.begin(), w.end(), [&](const metaped::Worn& x) { return x.cat == q.cat && x.item != q.item && wanted(x.item); });
            if (replaced && metaped::removeItem(p, q.item, nullptr)) ++off;
        }
    }
    settle(p, before, &after);
    if (!game::exists(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    // 0.11.0: a saved outfit's 1:1 list: anything still different, piece by piece (hair, makeup, tattoos, accessories...)
    std::vector<metaped::Worn> differ;
    const bool oneToOne = o.exact.empty() || exactly(p, o.exact, who, &differ);
    if (p == game::me()) wearlook::chose(p);  // the guard never takes these off as a look's
    PedState& st = stateOf(p);
    st.look = o.look;
    st.added.clear();
    for (const metaped::PieceKey& k : mine)
        if (std::find(missing.begin(), missing.end(), uint32_t(k.lo)) == missing.end()) st.added.push_back(uint32_t(k.lo));
    util::log("wardrobe: dressed %s in %s: look %d, %d off, %d of %zu pieces on (%zu already on), %zu didn't load, %d don't fit this body, "
              "%zu kept as they couldn't be saved; look %zu -> %zu", who.c_str(), what.c_str(), o.look, off, on, toWear.size(), mine.size() - toWear.size(),
              missing.size(), noFit, o.kept.size(), before.size(), after.size());
    for (const metaped::Worn& x : o.exact)
        if (std::none_of(st.added.begin(), st.added.end(), [&x](uint32_t i) { return i == x.item; }) && metaped::listable(x.cat)) st.added.push_back(x.item);
    if (!o.exact.empty() && oneToOne) util::notify(i18n::tr("%s is wearing %s, exactly as saved").c_str(), who.c_str(), what.c_str());
    else if (!o.exact.empty())
        util::notify(i18n::tr("%s is wearing %s, except %d piece%s the game wouldn't change (ViceHook.log)").c_str(), who.c_str(), what.c_str(),
                     int(differ.size()), i18n::plural(differ.size()));
    else if (!noFit && missing.empty()) util::notify(i18n::tr("%s is wearing %s").c_str(), who.c_str(), what.c_str());
    else util::notify(i18n::tr("%s is wearing %s: %d piece%s on, %d don't fit this body, %d didn't load").c_str(), who.c_str(), what.c_str(), on,
                      i18n::plural(on), noFit, int(missing.size()));
    ui::refresh();
}
// Save what p wears, with its model, as outfit `slot` (any slot, whatever was there). False (and why) when there's
// nothing that could be put back.
bool saveOutfit(const Ped& p, int slot, std::string* why) {
    Outfit o = capture(p);
    o.exact = everyPiece(p);
    if (std::none_of(o.exact.begin(), o.exact.end(), [](const metaped::Worn& x) { return x.keyAt >= 0; }) && o.look < 0 && o.keys.empty()) o.exact.clear();
    if (o.empty()) {
        if (why) *why = o.kept.empty() ? util::fmt(i18n::tr("%s isn't wearing anything to save").c_str(), pedLabel(p).c_str())
                                       : util::fmt(i18n::tr("%s's own clothes can't be saved piece by piece: put on "
                                                            "its look in Character Looks first, then save").c_str(),
                                                   pedLabel(p).c_str());
        return false;
    }
    util::Ini ini;
    ini.load(outfitsPath());
    ini.set(slotKey(slot), modelId(p) + "|" + encode(o));
    saveOutfits(ini);
    util::log("wardrobe: saved outfit %d: %s (%s): look %d, %zu pieces, %zu look pieces off, %zu that can't be saved; 1:1: %s", slot, pedLabel(p).c_str(),
              modelId(p).c_str(), o.look, o.keys.size(), o.minus.size(), o.kept.size(), pieceList(o.exact).c_str());
    return true;
}
// Worker fiber: you become `model`, then you're dressed in `o` (an outfit slot of another model, or of Jason's / Lucia's
// page).
void becomeIn(uint64_t model, const Outfit o, const std::string what) {
    const std::string label = peds::nameOf(model);
    if (!game::modelIsPed(model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    if (!game::setPlayerModel(model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
    for (int i = 0; i < 20 && !alive(game::me()); ++i) WAIT(100);
    const Ped me = game::me();
    if (animals::controlling()) animals::becameAnimal(me);
    util::log("wardrobe: became %s for %s", label.c_str(), what.c_str());
    dressPedIn(me, pedLabel(me), o, what);
}
// Worker fiber: the NPC swapped for a ped of `model` where it stands (the inspector selects the new one), dressed in `o`.
void replaceIn(const Ped old, uint64_t model, const Outfit o, const std::string what) {
    const std::string label = peds::nameOf(model);
    if (!alive(old)) return util::notify(i18n::tr("%s is gone").c_str(), pedLabel(old).c_str());
    const Vector3 pos = game::coords(old);
    const float heading = game::heading(old);
    const bool loaded = game::loadModel(model, 6000);
    if (!game::modelIsPed(model)) { game::releaseModel(model); return util::notify("%s is not a ped model in this game build", label.c_str()); }
    Ped np;
    const bool ok = game::createPed(model, pos, heading, &np);
    game::releaseModel(model);
    if (!ok || !game::exists(np)) {
        util::log("wardrobe: swapping %s for %s: no ped made (loaded %d)", pedLabel(old).c_str(), label.c_str(), loaded);
        return util::notify("Couldn't spawn %s (ViceHook.log)", label.c_str());
    }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(np, TRUE, TRUE);
    ENTITY::SET_ENTITY_HEADING(np, heading);
    Ped gone = old;
    game::deleteEntity(gone);
    npc::select(np);
    pedClothingFor(np, "");
    util::log("wardrobe: swapped %s for %s for %s", pedLabel(old).c_str(), label.c_str(), what.c_str());
    dressPedIn(np, pedLabel(np), o, what);
}

// What look `index` of p's model put on (read just after it went on): kept for Put Clothes Back, and any ped of that
// model whose look before the engine's first change turns out to be this one is marked as wearing it then.
void learnLook(const Ped& p, int index) {
    std::vector<uint32_t> items;
    for (const Piece& q : piecesOn(p)) items.push_back(q.item);
    if (items.empty()) return;
    const uint64_t model = game::modelOf(p);
    std::vector<uint32_t>& known = g_lookItems[model][index];
    known = itemSet(items);
    for (auto& [h, st] : g_peds)
        if (st.model == model && st.snapped && st.originalLook < 0 && itemSet(originalItems(st)) == known) {
            st.originalLook = index;
            util::log("wardrobe: %s's own look was look %d", pedLabel(st.ped).c_str(), index);
        }
}

// Worker fiber: p in look `index` of its own model (Character Looks, looks.cpp: pull request #26), through the game's
// own dressing. The look before the engine's first change is saved first, so Put Clothes Back undoes it.
bool lookOnPed(const Ped p, const std::string who, const int index, const bool quiet) {
    auto say = [quiet](const std::string& text) { if (!quiet) util::notify("%s", text.c_str()); return false; };
    if (!alive(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
    if (p == game::me() && wearingLook()) return false;  // Wear Their Look would put its look straight back
    snapshot(p);
    std::vector<metaped::Component> before, after;
    const bool seen = metaped::look(p, &before, nullptr);  // the look can be read: the change can be checked
    std::string why;
    const double t0 = util::now();
    const looks::Result r = looks::wear(p, index, &why);
    if (r != looks::Result::Done) {
        util::log("wardrobe: look %d on %s: %s (%s) after %.1f s", index, who.c_str(), looks::text(r), why.c_str(), util::now() - t0);
        if (!game::exists(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
        return say(util::fmt(i18n::tr("%s: look %d didn't go on: %s").c_str(), who.c_str(), index, i18n::tr(why).c_str()));
    }
    const bool shows = !seen || settle(p, before, &after);
    if (!game::exists(p)) return say(util::fmt(i18n::tr("%s is gone").c_str(), who.c_str()));
    PedState& st = stateOf(p);
    st.added.clear();  // the whole look took the place of the pieces the engine had put on
    st.look = index;
    learnLook(p, index);
    util::log("wardrobe: %s in look %d after %.1f s: look %zu -> %zu components, %s", who.c_str(), index, util::now() - t0, before.size(), after.size(),
              !seen ? "not checked" : shows ? "changed" : "UNCHANGED");
    if (quiet) return true;
    if (shows) util::notify(i18n::tr("%s is in look %d").c_str(), who.c_str(), index);
    else util::notify(i18n::tr("%s: look %d was put on, but nothing changed on screen (it may be the look it wears)").c_str(), who.c_str(), index);
    ui::refresh();
    return true;
}

// The menu side: the ped is looked up when a row is used (it can have gone or changed since the page was drawn).
bool liveReady(Ped* p, std::string* who) {
    *p = liveTarget();
    if (!alive(*p)) {
        util::notify(i18n::tr(g_liveMode == Live::Npc ? "No ped to dress: select one first" : "No character to dress").c_str());
        return false;
    }
    std::string why;
    if (!metaped::canWear(&why)) {
        util::notify(i18n::tr("Clothing for peds: %s").c_str(), i18n::tr(why).c_str());
        return false;
    }
    *who = pedLabel(*p);
    return true;
}
void ownWatch(const Ped& p, const std::string& what, const std::vector<uint32_t>& want);
void livePut(uint32_t id, std::string name) {
    if (isBody(id)) return util::notify(i18n::tr("That's the body: it stays").c_str());
    Ped p;
    std::string who;
    if (!liveReady(&p, &who)) return;
    if (g_liveMode != Live::Npc) failsafe::beforeChange("a Wardrobe change");  // 0.12.0
    if (g_liveMode != Live::Npc) keepOff("you put something on");
    else stateOf(p).keep = g_liveKeep = false;
    jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, name] {
        if (!wearOnPed(p, who, id, name)) return;
        ownWatch(p, name, {id});
        // 2.0.0 beta 11 (Nate, 28 Dec: "hair color is still being weird"; his log: Blonde Balayage, Green, Lilac Blue and two Ash Blondes
        // worn and not drawn on a ped of his own): hair and its colour are built in here as from every other list. Another pick waiting:
        // its own build does for both (or hairfollow.cpp's, once things are still)
        if (!jobs::queued()) drawnAnew(p, id, name, false);
    });
}
// 0.13.1, NPC Inspector > Clothing > Wear Their Clothes: what the selected ped has on, put on the character you control.
// Nobody is replaced and the body, face and model stay yours: the pieces (clothes, accessories, hair and beards; never
// the person's own head, skin or make-up) go on through the same path as a saved outfit, so Jason and Lucia get one
// build of the game's (no invisible parts under the new clothes) and a piece made for the other body is said, not
// guessed at. Keys are built for YOUR body (a key from theirs would be the wrong gender's), so each piece the game has
// no version of for you is named in ViceHook.log and counted in the notification. Put Clothes Back undoes it, like any change.
std::vector<metaped::Worn> theirClothes(const Ped& from) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : everyPiece(from)) {
        if (!x.item || bodyPiece(x.item, x.cat)) continue;
        // Outfit & Body Manager 1.2.0: every piece of jewellery and anything else they wear on top, also in a category the
        // tables don't name (Nate: the jewellery didn't come with a copied outfit), as long as it carries its own key
        if (!(metaped::listable(x.cat) || catalog(x.item) || (x.keyAt >= 0 && x.key.lo && !metaped::hair(x.cat)))) continue;
        out.push_back(x);
    }
    return out;
}
// Worker fiber: their pieces on the character you control, whoever that is: Jason or Lucia in their own body or in a look
// from Wear Their Look (Sexyy Red on Lucia, say), or a model you became. The ped and the look stay; nobody is put back in
// their own clothes first and nothing is rebuilt from the wardrobe. Their pieces go on one by one the way a piece picked
// in the Wardrobe does (each built for YOUR body by the game's key builder, a kit piece outside the catalog by its pack,
// and each takes the place of what it covers), then what they don't have comes off (never the person, hair or beards:
// those are only replaced, so nobody is left bare). In a look each is recorded as a change to the look (kept with it,
// put back with it after a load or a restart) and the look is built again once at the end, so no part of the body goes
// invisible. How many pieces the game wouldn't put on; -1 when the look wouldn't build with them (it said so).
// 1.3.9: a piece by the very key it was worn with (Undo has done this since 1.3.3): the game's key builder only knows some
// packs, and a ped's own pants are often in one it doesn't. In place of what it covers; the old goes back if it won't go on.
bool wearByOwnKey(const Ped& p, const metaped::Worn& saved, const std::string& what) {
    if (saved.keyAt < 0 || !saved.key.lo || !alive(p)) return false;
    metaped::Worn x = saved;
    if (metaped::PieceKey k; exactKeyOf(p, saved, &k)) x.key = k;
    const int g = metaped::bodyGender(p);
    if (g >= 0 && x.key.gender >= 0 && x.key.gender != g) return false;  // made for the other body
    kitsFirst(p, {x.key}, 1.5);  // 2.0.0 beta 12
    if (!askPiece(x.key)) return false;
    for (int i = 0; i < 20 && alive(p) && metaped::pieceLoaded(x.key) == 0; ++i) WAIT(100);
    std::vector<metaped::Worn> old;
    const bool leg = covers(x.item, x.cat) & 2, top = covers(x.item, x.cat) & 1;
    for (const metaped::Worn& y : everyPiece(p)) {
        const unsigned c = covers(y.item, y.cat);
        if (y.item && !bodyPiece(y.item, y.cat) && (y.cat == x.cat || (leg && (c & 2)) || (top && (c & 1)))) old.push_back(y);
    }
    for (const metaped::Worn& y : old) metaped::removeItem(p, y.item, nullptr);
    if (!old.empty()) for (int i = 0; i < 3; ++i) WAIT(0);
    bool on = false;
    for (int i = 0; i < 10 && alive(p) && !(on = metaped::wearPiece(p, x.key)); ++i) WAIT(100);
    if (!on && alive(p)) on = isOnAs(p, everyPiece(p), x);
    int back = 0;
    if (!on)
        for (const metaped::Worn& y : old)
            if (y.keyAt >= 0 && y.key.lo) back += metaped::wearPiece(p, y.key) ? 1 : 0;
    if (on && versioned(x.item, x.cat)) noteVersion(p, x.key), g_whyNot.erase(x.item);
    if (on && wearlook::lookOn(p)) wearlook::pieceOn(p, x);
    util::log("wardrobe: %s: %08X (%s) by the key it was worn with: %s%s", what.c_str(), x.item, metaped::name(x.cat).c_str(), on ? "on" : "refused",
              on || old.empty() ? "" : util::fmt(" (%d of %zu pieces it took off put back)", back, old.size()).c_str());
    return on;
}
bool g_stopAtRefusal = false;  // 1.3.1: copyClothes stops at the first piece the game refuses (copyOnto tries another way)
bool g_noBake = false;         // 1.3.1: copyClothes doesn't build the look again (underLook puts the look back on itself)
bool g_stoppedAtRefusal = false;
bool g_copyRolledBack = false;  // 1.3.8
int copyClothes(const Ped& me, const std::vector<metaped::Worn>& theirs, const std::string& what) {
    const std::string who = pedLabel(me);
    const bool inLook = wearlook::lookOn(me);
    int failed = 0, on = 0, off = 0;
    g_stoppedAtRefusal = false;
    g_bakeHold = true;
    std::vector<uint32_t> had;  // 1.3.1: what was on before; a piece that went on as another item (Glasses 3 as Aviators
    const std::vector<metaped::Worn> hadOn = everyPiece(me);
    for (const metaped::Worn& x : hadOn) had.push_back(x.item);  // Shades 1) isn't taken off again below
    std::vector<metaped::Worn> notOn;  // 1.3.9
    if (g_savingOn)  // their files, all together (one outside the Wardrobe's lists waits for its kit first, in its turn)
        for (const metaped::Worn& x : theirs) {
            metaped::PieceKey k;
            if (catalog(x.item) && !wearsPiece(hadOn, x.item) && metaped::pieceKey(me, x.item, &k, nullptr)) metaped::requestPiece(allLods(k), nullptr);
        }
    for (const metaped::Worn& x : theirs) {  // what they have, on
        if (!alive(me)) break;
        if (isOnAs(me, everyPiece(me), x)) continue;
        const uint32_t pack = catalog(x.item) || x.keyAt < 0 ? 0 : uint32_t(x.key.lo >> 32);
        const int refusedBefore = g_refusals;
        if (wearOnPed(me, who, x.item, pieceName(x.item, x.cat), true, pack, &x)) ++on;
        else if (g_refusals == refusedBefore && wearByOwnKey(me, x, what)) ++on;  // 1.3.9: no key by the game's builder
        else {
            ++failed, notOn.push_back(x);
            util::log("wardrobe: %s's %08X (%s) didn't go on %s", what.c_str(), x.item, metaped::name(x.cat).c_str(), who.c_str());
        }
        if (g_stopAtRefusal && g_refusals != refusedBefore) {
            g_stoppedAtRefusal = true;
            g_bakeHold = false;
            util::log("wardrobe: %s on %s: the game refuses pieces over this look: stopped after %d on (the rest would be refused too)", what.c_str(), who.c_str(), on);
            return int(theirs.size()) - on;
        }
    }
    if (failed > 0 && on > 0 && failed > on && !g_stopAtRefusal) {
        // 1.3.8 (Nate's log: Camila's outfit 19, 1 on and 5 refused, then 4 of Lucia's pieces off and a green tick, half
        // dressed): when most of it won't go on, what went on comes off again and what it replaced goes back by its key
        std::vector<metaped::Worn> before = everyPiece(me);  // what's on now (theirs that went on, and what stayed)
        int undone = 0, back = 0;
        for (const metaped::Worn& x : before)
            if (std::find(had.begin(), had.end(), x.item) == had.end() && !bodyPiece(x.item, x.cat) &&
                takeOffPed(me, who, x.item, x.cat, pieceName(x.item, x.cat), true))
                ++undone;
        // 1.3.9: what they took the place of goes back on by its key (it was only counted, so the legs could stay bare)
        for (const metaped::Worn& x : hadOn)
            if (x.item && clothing(x.item, x.cat) && x.keyAt >= 0 && x.key.lo && alive(me) && !wearsPiece(everyPiece(me), x.item) &&
                metaped::wearPiece(me, x.key)) {
                ++back;
                if (inLook) wearlook::pieceOn(me, x);
            }
        g_bakeHold = false;
        util::log("wardrobe: %s %s %s: only %d of %d pieces went on: put back as it was (%d taken off again, %d back on)", what.c_str(),
                  inLook ? "over the look of" : "on", who.c_str(), on, on + failed, undone, back);
        g_copyRolledBack = true;
        return failed + on;
    }
    if (g_stoppedAtRefusal || (failed > 0 && on == 0)) {  // 1.3.1 (Nate: left naked): nothing of theirs went on, so nothing of yours comes off
        g_bakeHold = false;
        util::log("wardrobe: %s %s %s: %d on, %d the game wouldn't put on: what's on now stays on", what.c_str(), inLook ? "over the look of" : "on", who.c_str(), on, failed);
        return failed;
    }
    // 1.3.9 (Nate: "no pants on some (most) saved peds"): a garment of theirs that didn't go on leaves yours in its place: the
    // same category, or whatever covers the same part of the body (their pants refused: your shorts stay)
    unsigned bare = 0;
    for (const metaped::Worn& x : notOn) bare |= covers(x.item, x.cat);
    for (const metaped::Worn& x : everyPiece(me))
        if (x.item && std::find(had.begin(), had.end(), x.item) == had.end()) bare &= ~covers(x.item, x.cat);
    for (const metaped::Worn& x : everyPiece(me))
        if (x.item && wearsPiece(theirs, x.item)) bare &= ~covers(x.item, x.cat);
    for (const metaped::Worn& x : everyPiece(me)) {  // what they don't have, off
        if (!alive(me)) break;
        if (x.item && ((covers(x.item, x.cat) & bare) ||
                       std::any_of(notOn.begin(), notOn.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat; }))) {
            if (!wearsPiece(theirs, x.item))
                util::log("wardrobe: %s: %08X (%s) stays: their own piece for that place didn't go on", what.c_str(), x.item, metaped::name(x.cat).c_str());
            continue;
        }
        if (bodyPiece(x.item, x.cat) || !(metaped::listable(x.cat) || catalog(x.item)) || metaped::hair(x.cat) || wearsPiece(theirs, x.item)) continue;
        if (personGroup(x.item, x.cat) >= 0) continue;  // 1.3.9: tattoos, nails and the like aren't clothes: an outfit doesn't take them off
        if (std::find(had.begin(), had.end(), x.item) == had.end()) continue;  // put on just now, for one of theirs
        if (takeOffPed(me, who, x.item, x.cat, pieceName(x.item, x.cat), true)) ++off;
    }
    g_bakeHold = false;
    util::log("wardrobe: %s %s %s: %d on, %d off, %d the game wouldn't put on", what.c_str(), inLook ? "over the look of" : "on", who.c_str(), on, off, failed);
    if (g_savingOn && !inLook && (on || off)) {  // no look: the caller's build doesn't wait for the last piece to land by itself
        std::vector<metaped::Component> a, b;
        metaped::look(me, &a, nullptr);
        for (int i = 0, still = 0; i < 20 && still < 3 && alive(me); ++i) {
            WAIT(100);
            if (!metaped::look(me, &b, nullptr)) break;
            still = metaped::differs(a, b) ? 0 : still + 1;
            a = b;
        }
    }
    if (inLook && !g_noBake && !g_savingOn && (on || off) && alive(me) && !wearlook::bake(me)) {
        // 1.3.9 (Nate's log, 22:11:24: "9 clothing pieces, -1 didn't go on", and what a character does last left out): the
        // clothes stay on when the look won't build with them, so what's missing is counted like any other time
        const std::vector<metaped::Worn> now = everyPiece(me);
        failed = 0;
        for (const metaped::Worn& x : theirs)
            if (!wornNow(me, now, x) && metaped::name(x.cat) != "haircolor") ++failed;
    }
    return failed;
}
void liveWearTheirs() {
    const Ped from = liveTarget(), me = game::me();
    std::string why;
    if (g_liveMode != Live::Npc) return util::notify(i18n::tr("Select a ped in the NPC Inspector first").c_str());
    if (!alive(from)) return util::notify(i18n::tr("No ped to copy: select one first").c_str());
    if (!game::exists(me) || from == me) return util::notify(i18n::tr("That's you: pick another ped").c_str());
    if (!metaped::canWear(&why)) return util::notify(i18n::tr("Clothing for peds: %s").c_str(), i18n::tr(why).c_str());
    const std::vector<metaped::Worn> pieces = theirClothes(from);
    const std::string who = pedLabel(from);
    if (pieces.empty()) return util::notify(i18n::tr("%s has no clothes to copy").c_str(), who.c_str());
    const std::string what = util::fmt(i18n::tr("%s's clothes").c_str(), who.c_str());
    util::log("wardrobe: wear %s's clothes: %zu pieces [%s]", who.c_str(), pieces.size(), pieceList(pieces).c_str());
    failsafe::beforeChange("Wear Their Clothes");
    keepOff("you put another ped's clothes on");
    jobs::post(util::fmt(i18n::tr("Dressing in %s").c_str(), what.c_str()).c_str(), [me, pieces, what] {
        if (!alive(me)) return;
        const int left = copyClothes(me, pieces, what);
        const std::string name = pedLabel(me);
        if (left == 0) util::notify(i18n::tr("%s: %s").c_str(), name.c_str(), what.c_str());
        else if (left > 0) util::notify(i18n::tr("%s: %s, except %d piece%s the game wouldn't put on (ViceHook.log)").c_str(), name.c_str(), what.c_str(), left, i18n::plural(left));
        ui::refresh();
    });
}
void liveOff(uint32_t item, uint32_t cat, std::string name) {
    Ped p;
    std::string who;
    if (!liveReady(&p, &who)) return;
    if (g_liveMode != Live::Npc) failsafe::beforeChange("a Wardrobe change");  // 0.12.0
    jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, item, cat, name] {
        if (!takeOffPed(p, who, item, cat, name)) return;
        costumeOff(p, who, item);  // 0.12.1: a costume comes off with its head
        ownWatch(p, name + " off", {});
    });
}

// Character Looks: one of the ped's own model's looks (the menu side; the job is lookOnPed).
void liveLook(int index) {
    // Outfit & Body Manager 1.3.1 (Twizz, as Jason with Dwnply's face: "Revert it first"): no limits. Over a face or look,
    // the character look's clothes go on over it, the face and body staying.
    if (g_liveMode == Live::Story && wearlook::active()) {
        const Ped me = game::me();
        const uint64_t model = game::modelOf(me);
        const std::string who = whoLabel();
        failsafe::beforeChange("Character Looks");
        jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [me, model, index, who] {
            std::vector<metaped::Worn> v, pieces;
            if (!wearlook::piecesOfModel(model, index, &v)) return util::notify(i18n::tr("%s: look %d couldn't be read just now. Try again in a moment").c_str(), who.c_str(), index);
            for (const metaped::Worn& x : v)
                if (clothing(x.item, x.cat)) pieces.push_back(x);
            const int left = copyOnto(me, pieces, util::fmt("look %d", index));
            if (left >= 0) util::notify("%s: look %d", who.c_str(), index);
            ui::refresh();
        });
        return;
    }
    const Ped p = liveTarget();
    if (!alive(p)) return util::notify(i18n::tr(g_liveMode == Live::Npc ? "No ped to dress: select one first" : "No character to dress").c_str());
    std::string why;
    if (!looks::supported(&why)) return util::notify(i18n::tr("Character Looks: %s").c_str(), i18n::tr(why).c_str());
    if (g_liveMode != Live::Npc) failsafe::beforeChange("Character Looks");  // 0.12.0
    if (g_liveMode != Live::Npc) keepOff("you put a look on");
    else stateOf(p).keep = g_liveKeep = false;
    const std::string who = pedLabel(p);
    // 1.3.2 (Jamie: "Jason has a few [looks] but when we switch to them, it changes the haircut"): Keep My Hair and the
    // others on the page keep those of the lead's own through the look
    const bool keep = g_liveMode != Live::Npc && (g_lookKeep[0] || g_lookKeep[1] || g_lookKeep[2] || g_lookKeep[3]);
    const std::vector<metaped::Worn> before = keep ? everyPiece(p) : std::vector<metaped::Worn>{};
    jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, index, keep, before] {
        if (lookOnPed(p, who, index, false) && keep) keepThroughLook(p, before);
    });
}
void liveNextLook() {
    const Ped p = liveTarget();
    if (!alive(p)) return liveLook(0);  // says there's no ped
    std::string why;
    const int n = looks::count(p, &why);
    if (n < 0) return util::notify(i18n::tr("Character Looks: %s").c_str(), i18n::tr(why).c_str());
    if (n == 0) return util::notify(i18n::tr("%s has no looks of its own").c_str(), pedLabel(p).c_str());
    liveLook((lastLook(p) + 1) % n);
}
// Wear outfit `slot` on the page's ped: its own model is dressed; another model is made first (you become it, an NPC is
// swapped for one of it where it stands).
void wearSlot(int slot) {
    util::Ini ini;
    ini.load(outfitsPath());
    const Slot s = readSlot(ini, slot);
    if (s.empty()) return util::notify(i18n::tr("Outfit %d is empty").c_str(), slot);
    const std::string what = util::fmt(i18n::tr("outfit %d").c_str(), slot);
    Ped q;
    std::string who;
    if (!liveReady(&q, &who)) return;
    if (g_liveMode == Live::Self) keepOff("you changed into an outfit");
    else stateOf(q).keep = g_liveKeep = false;
    const Outfit o = s.o;
    const int press = ++g_outfitPress;  // only the newest outfit press is put on (applyList)
    util::toast(i18n::tr("Changing into %s...").c_str(), what.c_str());
    if (game::modelOf(q) == s.model) {
        jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [q, who, o, what, press] { if (press == g_outfitPress) dressPedIn(q, who, o, what); });
        return;
    }
    const uint64_t model = s.model;
    if (g_liveMode == Live::Self) {
        jobs::post((i18n::tr("Changing model to") + " " + slotWho(s)).c_str(), [model, o, what, press] { if (press == g_outfitPress) becomeIn(model, o, what); });
        return;
    }
    if (storyPedNow(q) || bodyguards::isBodyguard(q))
        return util::notify(i18n::tr("%s can't be swapped for another model: pick an outfit of its own model").c_str(), who.c_str());
    jobs::post((i18n::tr("Changing model to") + " " + slotWho(s)).c_str(), [q, model, o, what, press] { if (press == g_outfitPress) replaceIn(q, model, o, what); });
}

// The look the engine last put on the page's ped, for the rows' values: read at most four times a second, not per row.
int liveLastLook() {
    static double at = 0;
    static Ped who;
    static int last = -1;
    const Ped q = liveTarget();
    if (util::now() - at > 0.25 || q != who) at = util::now(), who = q, last = game::exists(q) ? lastLook(q) : -1;
    return last;
}
// How many looks the page's ped has, read at most once a second (for the row's value; the looks are kept per model).
int liveLookCount() {
    static double at = 0;
    static Ped who;
    static int n = -1;
    const Ped q = liveTarget();
    if (util::now() - at > 1.0 || q != who) at = util::now(), who = q, n = alive(q) ? looks::count(q) : -1;
    return n;
}
// The model's own name (cs_mandy), for the look rows' descriptions.
std::string modelName(const Ped& p) {
    const uint64_t key = game::modelOf(p);
    const models::Model* m = models::find(models::PEDS, key);
    return m ? m->name : util::fmt("0x%016llX", (unsigned long long)key);
}

// 1.4.1 (Nate in ZexM, 26 Dec: "i didnt actually see the shirt change", "but said it went on lucia"): a ZexM server's player is a ped
// of its own, and the game's own Lucia is still there, out of sight: the Wardrobe dressed her and saw it work. As such a ped the
// whole Wardrobe is the live one, on the ped you control. What they wear is read again 3 and 12 seconds later, since the server
// may dress them again (it looks for about 9 seconds after a join): in the log, and said once when a pick didn't stay.
const char* ownLog() { return session::on() ? "zexm" : "own ped"; }
struct OwnWatch { Ped p; std::string what; std::vector<uint32_t> want, all; double at[2] = {0, 0}; int step = 2; };
OwnWatch g_ownWatch;
void ownWatch(const Ped& p, const std::string& what, const std::vector<uint32_t>& want) {
    if (!session::ownPed()) return;
    OwnWatch w;
    w.p = p, w.what = what;
    const std::vector<metaped::Worn> on = everyPiece(p);
    for (const metaped::Worn& x : on) if (x.item && !bodyPiece(x.item, x.cat)) w.all.push_back(x.item);
    for (uint32_t id : want) if (wearsPiece(on, id)) w.want.push_back(id);
    w.at[0] = util::now() + 3.0, w.at[1] = util::now() + 12.0, w.step = 0;
    util::log("%s: %s: on ped %s, %s; %zu of %zu asked for are on, %zu pieces on them [%s]", ownLog(), what.c_str(), pedLabel(p).c_str(),
              p == game::me() ? "the one you control" : "NOT the one you control", w.want.size(), want.size(), w.all.size(), pieceList(on).c_str());
    g_ownWatch = std::move(w);
    if (!session::on()) return;
    static bool told = false;  // 1.4.1 (Nate: "i cant load in now"): ZexM's own Save keeps what you have on, and it loads you with that next time
    if (!told) told = true, util::notify("Don't press Save in ZexM's character screen (/perso) with a look from this menu on: ZexM may not be able to load it. MP Characters > Back to My ZexM Character takes it off.");
}
void ownWatchTick(double now) {
    OwnWatch& w = g_ownWatch;
    if (w.step > 1 || now < w.at[w.step] || jobs::busy()) return;
    const int secs = w.step++ ? 12 : 3;
    if (!alive(w.p) || w.p != game::me()) {
        util::log("%s: %s: %d s later you control another ped: that one %s", ownLog(), w.what.c_str(), secs, alive(w.p) ? "is still there" : "is gone");
        w.step = 2;
        return;
    }
    const std::vector<metaped::Worn> on = everyPiece(w.p);
    if (on.empty()) return util::log("%s: %s: %d s later what they wear can't be read", ownLog(), w.what.c_str(), secs);
    std::string gone, came;
    size_t lost = 0;
    for (uint32_t id : w.all) if (!wearsPiece(on, id)) gone += util::fmt(" %08X", id);
    for (const metaped::Worn& x : on) if (x.item && !bodyPiece(x.item, x.cat) && std::find(w.all.begin(), w.all.end(), x.item) == w.all.end()) came += util::fmt(" %08X", x.item);
    for (uint32_t id : w.want) lost += !wearsPiece(on, id);
    util::log("%s: %s: %d s later: %zu of %zu still on%s%s%s%s", ownLog(), w.what.c_str(), secs, w.want.size() - lost, w.want.size(), gone.empty() ? "" : "; gone:", gone.c_str(),
              came.empty() ? "" : "; new:", came.c_str());
    if (!lost) return;
    w.step = 2;
    util::notify("%s didn't stay on: %s changed you back after it. Try it once more.", w.what.c_str(), session::on() ? "something in ZexM" : "the game or another mod");
}
// A piece picked on a page made for Jason's or Lucia's wardrobe (one still open when the server gave you its own ped).
void ownPiece(uint32_t item, uint32_t cat, const std::string& name, bool on) {
    g_liveMode = Live::Self;
    if (on) livePut(item, name);
    else liveOff(item, cat, name);
}
void ownBack() {
    g_liveMode = Live::Self;
    Ped q;
    std::string who;
    if (!liveReady(&q, &who)) return;
    keepOff("you asked for the clothes back");
    jobs::post(i18n::tr("Putting clothes back").c_str(), [q, who] { restorePed(q, who); ownWatch(q, "Put Clothes Back", {}); });
}

void addLiveCategories(ui::Menu& m, int group, const Body& body) {
    const std::vector<int>& count = liveCounts(body);
    for (int c = 0; c < kCatCount; ++c) {
        if (kCats[c].group != group || !count[size_t(c)]) continue;
        bool dup = false;
        int n = count[size_t(c)];
        for (int d = 0; d < kCatCount; ++d)
            if (d != c && kCats[d].group == group && std::string(kCats[d].name) == kCats[c].name) {
                if (d < c) dup = true;
                else n += count[size_t(d)];
            }
        if (dup) continue;
        const int ci = c;
        m.link(catTitle(c, body.male), g_liveCat, util::fmt(i18n::tr("%d items. Select one to put it on.").c_str(), n),
               [ci] { g_liveCatIdx = ci; ui::get(g_liveCat).filter.clear(); })
            .val([n] { return util::fmt("%d", n); });
    }
}

// The rows of the live wardrobe page (the Wardrobe for a model you became, or NPC Inspector > Clothing).
void liveRows(ui::Menu& m) {
    const Ped p = liveTarget();
    const bool ok = alive(p);
    std::string why;
    const bool can = metaped::canWear(&why);
    m.info(g_liveMode == Live::Self ? "Character" : "Ped",
           g_liveMode == Live::Self ? "The model you control now. Jason and Lucia use their own wardrobe here."
                                    : "The ped selected in the NPC Inspector (or the one you spawned last with the Ped Spawner).",
           [] { return pedLabel(liveTarget()); });
    if (g_liveMode == Live::Npc)  // from woxa99's pull request #20
        m.action(i18n::tr("Select Nearest Ped"), i18n::tr("Dress someone else here: the person you face within 10 m, "
                 "else the nearest within 40 m. They also become the NPC Inspector's ped."), [] {
            const Ped q = peds::clothingCandidate();
            if (!alive(q)) return util::notify("%s", i18n::tr("Nobody within 40 m").c_str());
            npc::select(q);
            pedClothingFor(q, "");
            util::notify(i18n::tr("Clothing: now %s").c_str(), pedLabel(q).c_str());
            ui::refresh();
        });
    if (!can) m.info("Clothing", why, [] { return i18n::tr("unavailable"); }).na();
    if (g_liveMode == Live::Npc && ok)  // 0.13.1: their clothes on you, nobody replaced
        m.action(i18n::tr("Wear Their Clothes"), i18n::tr("Puts everything this ped has on (clothes, accessories, hair) on the "
                 "character you control. You stay you: no model change. Pieces made for the other body may not fit. Put Clothes Back undoes it."),
                 [] { liveWearTheirs(); }).exp().markNew("0.13.1");
    m.link("Wearing Now", g_liveWearing, i18n::tr("Every piece on this ped, its own clothes included. Select one to take it off."))
        .val([] {
            static double at = 0;
            static Ped who;
            static size_t n = 0;
            const Ped q = liveTarget();
            if (util::now() - at > 0.5 || q != who) at = util::now(), who = q, n = alive(q) ? piecesOn(q).size() + piecesUnlisted(q, nullptr).size() : 0;  // read at most twice a second
            return util::fmt("%zu", n);
        });
    m.action(i18n::tr("Take Off Everything"), i18n::tr("Takes off every clothing piece and accessory, underwear "
             "included. Hair, face and body stay."),
             [] {
                 Ped q;
                 std::string who;
                 if (!liveReady(&q, &who)) return;
                 jobs::post(i18n::tr("Taking clothes off").c_str(), [q, who] { stripPed(q, who); });
             });
    if (session::on()) {  // 1.4.1: nothing keeps at the clothes by itself on a server that dresses you too
    } else if (g_liveMode == Live::Self) {
        m.toggle(i18n::tr("Stay Undressed"), &g_keep, i18n::tr("Keeps you undressed: clothes the game puts back come "
                 "off again within half a second. Turns off when you put something on."),
                 [] { if (g_keep && game::exists(game::me())) snapshot(game::me()); keepToggled(); }).exp()
            .noSave();  // never undresses anyone by itself at a game start (Remember Options)
    } else if (ok) {
        g_liveKeep = stateOf(p).keep;
        m.toggle(i18n::tr("Stay Undressed"), &g_liveKeep, i18n::tr("Keeps this ped undressed while they're around. "
                 "Turning it on also takes everything off now."),
                 [p] {
                     PedState& s = stateOf(p);
                     s.keep = g_liveKeep;
                     if (!s.keep) return util::notify(i18n::tr("Stay Undressed off for %s").c_str(), pedLabel(p).c_str());
                     s.keepNext = 0, s.keepWin = 0, s.keepCount = 0;
                     const std::string who = pedLabel(p);
                     jobs::post(i18n::tr("Taking clothes off").c_str(), [p, who] { stripPed(p, who); });
                 }).exp()
            .noSave();  // this ped's own state, not a choice to keep
    }
    m.action(i18n::tr("Put Clothes Back"), i18n::tr("Puts this ped back in the clothes they wore before Outfit & Body Manager "
             "changed them."),
             [] {
                 Ped q;
                 std::string who;
                 if (!liveReady(&q, &who)) return;
                 if (g_liveMode == Live::Self) keepOff("you asked for the clothes back");
                 else stateOf(q).keep = g_liveKeep = false;
                 jobs::post(i18n::tr("Putting clothes back").c_str(), [q, who] { restorePed(q, who); });
             });
    m.link("Character Looks", g_liveLooks, i18n::tr("The game's looks for this ped's model, each a whole outfit, "
           "including ones it never picks at random. Select one to put it on."))
        .val([] { const int n = liveLookCount(); return n < 0 ? std::string("-") : util::fmt("%d", n); })
        ;
    m.link("Clothing", g_liveClothing, "Every top, jacket, pair of pants, shoes, hat, glasses, jewellery... Select any piece to put it on.");
    m.link("Hair & Body", g_liveBody, "Hairstyles, hair colour, facial hair, makeup, nails, tattoos, piercings, grills. Select any one to put it on.");
    if (!session::on())  // 1.4.1: (they can make you another model, which is for the server to do)
        m.link("Outfits", g_liveOutfits, i18n::tr("Saved outfits of any model, every piece exact. Wear one and a ped of "
                                              "another model becomes that model in it. 15 slots, more at the bottom."));
    if (g_liveMode == Live::Npc) {
        m.action(i18n::tr("Dress Like Me"), i18n::tr("Puts what you're wearing on this ped. Pieces with no version "
                 "for their body are left out."),
                 [] {
                     Ped q;
                     std::string who;
                     if (!liveReady(&q, &who)) return;
                     const Ped me = game::me();
                     const Outfit o = capture(me, game::modelOf(me) == game::modelOf(q));  // your look too when it's the same model
                     if (o.empty()) return util::notify(i18n::tr("You aren't wearing anything to copy").c_str());
                     jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [q, who, o] { dressPedIn(q, who, o, i18n::tr("your clothes")); });
                 }).exp();
        m.action(i18n::tr("Dress Me Like This Ped"), i18n::tr("Puts this ped's clothes on you when you're a model "
                 "from Peds (Jason and Lucia dress from their wardrobe)."),
                 [] {
                     Ped q;
                     std::string who;
                     if (!liveReady(&q, &who)) return;
                     const Ped me = game::me();
                     if (storyPedNow(me)) return util::notify(i18n::tr("Jason and Lucia dress from their wardrobe: become a model in Model Changer first").c_str());
                     const Outfit o = capture(q, game::modelOf(me) == game::modelOf(q));
                     if (o.empty()) return util::notify(i18n::tr("%s isn't wearing anything to copy").c_str(), who.c_str());
                     keepOff("you put something on");
                     const std::string meName = pedLabel(me), what = util::fmt(i18n::tr("%s's clothes").c_str(), who.c_str());
                     jobs::post((i18n::tr("Dressing") + " " + meName).c_str(), [me, meName, o, what] { dressPedIn(me, meName, o, what); });
                 }).exp();
    }
    m.toggle("Both Genders", &g_liveAllGenders, "Also list pieces made for the other gender (they may not fit). Each "
             "tagged piece then shows (Men's) or (Women's).", [] { ui::refresh(); });
    m.info("Note", i18n::tr("Put any catalog piece on any ped. A piece made for another body may not show. The game "
           "may redress ambient peds; peds you spawned keep their clothes."));
}

// Extra Pieces: an extra piece onto Jason / Lucia (g_extraStory) or the live pages' ped, by its own key (item, pack).
void wearExtra(uint32_t id, uint32_t pack, std::string l) {
    Ped p;
    std::string who;
    if (g_extraStory && session::ownPed()) g_liveMode = Live::Self;  // 1.4.1
    if (g_extraStory && !session::ownPed()) {
        p = persPed();
        who = whoLabel();
        if (!alive(p)) return util::notify(i18n::tr("%s isn't here").c_str(), shownAs(p, who).c_str());
        failsafe::beforeChange("Extra Pieces");  // 0.12.0
        keepOff("you put something on");
    } else if (!liveReady(&p, &who)) {
        return;
    }
    // 0.12.0: the same piece picked again while it's still being put on is one pick (in game each click queued another
    // wait); any other pick supersedes it (it stops waiting for the game, or never starts).
    if (g_pick.active && g_pick.ped == pedKey(p) && g_pick.id == id && g_pick.pack == pack)
        return util::notify(i18n::tr("%s: still putting %s on").c_str(), shownAs(p, who).c_str(), l.c_str());
    const unsigned gen = ++g_pickGen;
    g_pick = Pick{pedKey(p), id, pack, gen, true};
    if (!jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, l, pack, gen] {
            if (gen == g_pickGen) {
                g_jobPick = gen;
                const bool on = wearOnPed(p, who, id, l, false, pack);
                g_jobPick = 0;
                if (on) ownWatch(p, l, {id});  // 1.4.1
                if (on && personPiece(id)) drawnAnew(p, id, l, false);  // 1.3.9: hair and colours, as after a pick from their own list
            } else {
                util::log("wardrobe: %s on %s: skipped for a newer pick", l.c_str(), who.c_str());
            }
            if (g_pick.gen == gen) g_pick.active = false;
        }))
        g_pick.active = false;
}
// Whether a group piece (kThemeItems) is listed for this body: an extra piece by its gender, a catalog piece as its
// category pages list it (key: the body's key gender, for untagged pieces).
// Outfit & Body Manager 1.3.0: a few more groups across categories, found by name (crop tops, towels, belts and
// holsters, badges and patches), listed with the groups above. Clothing only: tattoos and facial hair named "patch" stay out.
const char* const kNamed[] = {"Crop Tops", "Towels", "Belts & Holsters", "Badges & Patches"};
const int kNamedCount = int(sizeof(kNamed) / sizeof(kNamed[0]));
const std::vector<ThemeItem>& namedItems() {
    static std::vector<ThemeItem> v;
    static bool made = false;
    if (made) return v;
    made = true;
    auto group = [](const std::string& n, int cat) -> int {
        if (cat >= 0 && kCats[cat].group != 0) return -1;
        const std::string c = cat >= 0 ? kCats[cat].name : "";
        const bool bottoms = c == "Pants" || c == "Shorts" || c == "Skirts" || c == "Leggings" || c == "Bikini Bottoms & Leggings";
        if (!bottoms && (n.find("crop top") != std::string::npos || n.find("cropped") != std::string::npos)) return 0;
        if (n.find("towel") != std::string::npos) return 1;
        if (n.find("belt") != std::string::npos || n.find("holster") != std::string::npos || n.find("harness") != std::string::npos) return 2;
        if (n.find("badge") != std::string::npos || n.find("patches") != std::string::npos || n.find("patch detail") != std::string::npos) return 3;
        return -1;
    };
    for (int i = 0; i < kItemCount; ++i) {
        const int g = group(util::lower(label(kItems[i])), kItems[i].cat);
        if (g >= 0 && !isBody(kItems[i].id)) v.push_back(ThemeItem{kItems[i].id, 0, uint8_t(kThemeCount + g), 0});
    }
    for (int i = 0; i < kExtraCount; ++i) {
        if (kExtras[i].kind == kExtraPhone || kExtras[i].kind == kExtraPerson || plainShape(kExtras[i])) continue;
        const int g = group(util::lower(xlabel(kExtras[i])), kExtras[i].cat);
        if (g >= 0) v.push_back(ThemeItem{kExtras[i].item, kExtras[i].pack, uint8_t(kThemeCount + g), 1});
    }
    return v;
}
// A group's piece by its row: kThemeItems first, then the named groups' (1.3.0).
const ThemeItem& themeItemAt(int i) { return i < kThemeItemCount ? kThemeItems[i] : namedItems()[size_t(i - kThemeItemCount)]; }
const char* themeTitle(int t) { return t < kThemeCount ? kThemes[t] : kNamed[t - kThemeCount]; }
bool themeFits(const ThemeItem& t, bool male, bool both, int key) {
    if (t.extra) {
        const ExtraItem* x = extra(t.item, t.pack);
        return x && x->kind != kExtraPhone && !plainShape(*x) && (both || x->gender == (male ? 1 : 2));
    }
    const CatItem* c = catalog(t.item);
    return c && !isBody(c->id) && (both || genderFits(*c, male, key));
}
// Extra Pieces' lists (0.12.0): which pieces each of its pages lists, worked out in one pass over all the extra pieces
// and the groups' pieces per body (Jason's / Lucia's or the live ped's, gender, key gender) and Both Genders, then kept
// for the session. Every open of the page (and every back to it, and every refresh after a piece went on) went through
// all of them again, and the top page once more for each group.
struct ExtraLists {
    std::map<int, std::vector<int>> rows;       // page (-3 phone cases, -2 story pieces, -1 unsorted, else category) -> kExtras rows
    std::vector<std::vector<int>> themes;       // group -> its kThemeItems rows that fit
};
int g_extraScans = 0;  // full passes over the lists (the simulator checks a page opened again makes none)
const ExtraLists& extraLists(bool story, bool male, bool both, int key) {
    static std::map<int, ExtraLists> cache;
    const int id = (story ? 1 : 0) | (male ? 2 : 0) | (both ? 4 : 0) | ((key + 1) << 3);
    auto found = cache.find(id);
    if (found != cache.end()) return found->second;
    ++g_extraScans;
    ExtraLists& l = cache[id];
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& x = kExtras[i];
        if (x.kind == kExtraPerson || plainShape(x)) continue;  // (the first: under Hair & Body, peopleRows)
        if (x.kind == kExtraPhone && !story) continue;  // a phone case goes on Jason's or Lucia's phone
        if (!both && x.gender != (male ? 1 : 2)) continue;
        l.rows[x.kind == kExtraPhone ? -3 : x.kind == kExtraStory ? -2 : x.cat].push_back(i);
    }
    l.themes.assign(size_t(kThemeCount + kNamedCount), {});
    for (int i = 0; i < kThemeItemCount; ++i)
        if (kThemeItems[i].theme < kThemeCount && themeFits(kThemeItems[i], male, both, key)) l.themes[kThemeItems[i].theme].push_back(i);
    for (size_t i = 0; i < namedItems().size(); ++i)  // 1.3.0
        if (themeFits(namedItems()[i], male, both, key)) l.themes[namedItems()[i].theme].push_back(kThemeItemCount + int(i));
    return l;
}
// An extra piece's row name (kept: the long pages ask for thousands), and in lower case for the search.
const std::string& xname(int i, bool lower = false) {
    static std::vector<std::string> names, lowers;
    if (names.empty()) {
        names.resize(size_t(kExtraCount));
        lowers.resize(size_t(kExtraCount));
        for (int k = 0; k < kExtraCount; ++k) lowers[size_t(k)] = util::lower(names[size_t(k)] = xlabel(kExtras[k]));
    }
    return (lower ? lowers : names)[size_t(i)];
}
// A catalog piece's name in lower case for the search, kept until the language changes (0.12.0: a search went through 17,690 names)
const std::string& cname(int i) {
    static std::vector<std::string> lowers;
    static std::string lang;
    if (lowers.empty() || lang != i18n::language()) {
        lang = i18n::language();
        lowers.resize(size_t(kItemCount));
        for (int k = 0; k < kItemCount; ++k) lowers[size_t(k)] = util::lower(label(kItems[k]));
    }
    return lowers[size_t(i)];
}
std::string xrow(int i, bool both) {
    return both ? xname(i) + " " + i18n::tr(kExtras[i].gender == 1 ? "(Men's)" : "(Women's)") : xname(i);
}
bool g_extraBoth = false;  // Both Genders as the Extra Pieces page in view was built with (a row's action names it)
// Search on Extra Pieces' long pages (0.12.0: Footwear lists 2,048 pieces with Both Genders on).
constexpr size_t kExtraSearchFrom = 25;
void extraSearchRows(ui::Menu& m, size_t n) {
    if (n < kExtraSearchFrom && m.filter.empty()) return;
    m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name.", [] { search(ui::currentMenu()); });
    if (!m.filter.empty()) m.action("Clear Search", "Show the whole page.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
}
// A group's page: its catalog pieces go on as on their category pages (Jason's / Lucia's wardrobe, or the live look),
// its extra pieces by key.
void themeRows(ui::Menu& m, int t, bool male, bool both) {
    m.title = i18n::tr(themeTitle(t));
    const int key = g_extraStory ? g_storyKey : liveBody().key;
    const std::vector<int>& rows = extraLists(g_extraStory, male, both, key).themes[size_t(t)];
    extraSearchRows(m, rows.size());
    const std::string f = util::lower(m.filter);
    const std::string put = i18n::tr("Select to put it on. Item 0x%08X, pack 0x%08X."), putCat = i18n::tr("Select to put it on. Item 0x%08X.%s");
    const std::string men = i18n::tr(" Men's."), women = i18n::tr(" Women's.");
    m.items.reserve(m.items.size() + rows.size());
    for (int i : rows) {
        const ThemeItem& ti = themeItemAt(i);
        const uint32_t id = ti.item, pack = ti.pack;
        if (ti.extra) {
            const ExtraItem* x = extra(id, pack);
            const int row = int(x - kExtras);
            if (!f.empty() && xname(row, true).find(f) == std::string::npos) continue;
            m.action(xrow(row, both), util::fmt(put.c_str(), id, pack ? pack : 0x44E21C90u),
                     [row] { wearExtra(kExtras[row].item, kExtras[row].pack, xrow(row, g_extraBoth)); });
            continue;
        }
        const CatItem* c = catalog(id);
        const std::string l = label(*c) + genderTag(*c, both);
        if (!f.empty() && util::lower(l).find(f) == std::string::npos) continue;
        m.action(l, catTitle(c->cat, male) + ". " + util::fmt(putCat.c_str(), id, c->gender == 1 ? men.c_str() : c->gender == 2 ? women.c_str() : "") + flagNote(*c),
                 [id, l] {
                     if (g_extraStory) return setPiece(id, l, true);
                     livePut(id, l);
                 });
        if (fitsNot(g_extraStory ? game::me() : liveTarget(), id)) m.na();  // 1.3.9: greyed out
    }
}

// ---- 1.3.9: what only the game's own people wear (kExtraPerson) -----------------------------------------------------------
// Nate: "theres way more hair styles in that mod than this one. can we get all of those into this menu?", "do this for all
// cosmetics", and before: "it shouldnt look cluttered". So a list keeps its own rows as they are and gets one row more, "More
// Hairstyles", which opens the groups (Bobs, Braids & Cornrows, Left Forearm...) and each group its pieces. A piece goes on
// by its key like the Extra Pieces, on Jason, Lucia or the live pages' ped.
int g_moreCat = -1;      // the list (kCats)
int g_moreGroup = -1;    // its group (kStr), -1 all of them: a search
std::vector<int> peopleRows(int cat, bool male, bool both) {  // kExtras rows, in the table's order (by group)
    std::vector<int> v;
    if (cat < 0 || kCats[cat].group < 1) return v;
    static std::vector<int> all;  // the table's people rows, once
    if (all.empty())
        for (int i = 0; i < kExtraCount; ++i) if (kExtras[i].kind == kExtraPerson) all.push_back(i);
    for (int i : all)
        if (kExtras[i].cat == cat && (both || !kExtras[i].gender || kExtras[i].gender == (male ? 1 : 2))) v.push_back(i);
    return v;
}
std::string moreTitle(int cat, bool male) {
    const std::string t = catTitle(cat, male), n = kCats[cat].name;
    if (n == "Eyebrows") return i18n::tr("Eyebrows");  // (the Wardrobe's own list there is brow gel)
    if (n == "Lashes" || kCats[cat].group == 2) return t;  // no list of the Wardrobe's own
    return util::fmt(i18n::tr("More %s").c_str(), (t.size() > 5 && t.compare(t.size() - 5, 5, "Color") == 0 ? t + "s" : t).c_str());
}
// The one row a list gets, when the game's people wear more of its kind.
void peopleLink(ui::Menu& m, int cat, bool story) {
    const bool male = story ? g_male == 1 : liveBody().male;
    const size_t n = peopleRows(cat, male, story ? g_allGenders : g_liveAllGenders).size();
    if (!n) return;
    const std::string cn = kCats[cat].name;
    const char* what = cn == "Eyebrows" ? "%zu brows and brow colors the people in the game wear. Take one off and your own come back."
                     : cn == "Lashes" ? "%zu lashes and lash colors the people in the game wear. Take one off and your own come back."
                     : cn == "Body Hair" ? "%zu to choose from: chest, body, legs, armpits and more, and their colors. Saved with SP Characters."
                     : cn == "Skin Details" ? "%zu to choose from: freckles, moles, tan lines, scars, body paint, dirt and more. Saved with SP Characters."
                                            : "%zu more that only other people in the game wear, sorted into groups.";
    m.link(moreTitle(cat, male), g_moreMenu, util::fmt(i18n::tr(what).c_str(), n), [cat, story] {
         g_moreCat = cat;
         g_extraStory = story;
         ui::get(g_moreMenu).filter.clear();
     })
        .val([n] { return util::fmt("%zu", n); })
        .markNew("1.4.0");
}
// Selected: put on, or off again when it's on. Hair stays (another one takes its place), as on the lists' own pages.
// The lists with no page of the Wardrobe's own: under Hair & Body and Makeup (Eyebrows, Lashes) or Face & Body (group 2).
void peopleLinks(ui::Menu& m, std::initializer_list<const char*> names, bool story) {
    for (const char* n : names)
        for (int c = 0; c < kCatCount; ++c)
            if (kCats[c].group >= 1 && std::string(kCats[c].name) == n) { peopleLink(m, c, story); break; }
}
void morePicked(int row, bool worn, const std::string& l) {
    const ExtraItem& x = kExtras[row];
    const uint32_t id = x.item, pack = x.pack;
    if (g_extraStory) previewCommit(id);
    if (!worn) return wearExtra(id, pack, l);
    const std::string list = listName(id);
    if (list == "Hairstyles" || list == "Hair Color" || list == "Facial Hair & Brow Color")
        return util::notify(i18n::tr("%s stays on: put another one on instead").c_str(), l.c_str());
    Ped p;
    std::string who;
    if (g_extraStory) {
        p = persPed(), who = whoLabel();
        if (!alive(p)) return util::notify(i18n::tr("%s isn't here").c_str(), shownAs(p, who).c_str());
        failsafe::beforeChange("a Wardrobe change");
    } else if (!liveReady(&p, &who)) {
        return;
    }
    jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, id, l] {
        uint32_t cat = 0;
        for (const metaped::Worn& w : everyPiece(p)) if (w.item == id) cat = w.cat;
        if (!cat) return util::notify(i18n::tr("%s isn't wearing %s").c_str(), shownAs(p, who).c_str(), l.c_str());
        if (takeOffPed(p, who, id, cat, l)) drawnAnew(p, id, l, false);
    });
}
void moreListRows(ui::Menu& m, const std::vector<int>& rows, bool both) {
    const std::string f = util::lower(m.filter);
    const Ped p = g_extraStory ? persPed() : liveTarget();
    const std::vector<metaped::Worn> on = alive(p) ? everyPiece(p) : std::vector<metaped::Worn>{};
    const std::string put = i18n::tr("Select to put it on. Item 0x%08X."), off = i18n::tr("Wearing it now (select to take it off). Item 0x%08X.");
    m.items.reserve(m.items.size() + rows.size() + 1);
    for (int i : rows) {
        const ExtraItem& x = kExtras[i];
        const std::string l = both && x.gender ? xrow(i, true) : xname(i);
        if (!f.empty() && util::lower(l).find(f) == std::string::npos) continue;
        const bool worn = wearsPiece(on, x.item);
        m.action(l, util::fmt((worn ? off : put).c_str(), x.item), [i, worn, l] { morePicked(i, worn, l); })
            .val([worn] { return i18n::tr(worn ? "Wearing" : "Put On"); });
        g_rowItem.resize(m.items.size(), 0);
        if (!worn && fitsNot(p, x.item)) m.val(nullptr).na();  // tried, and the game has no way to put it on this body
        else if (!worn) g_rowItem.back() = x.item;
    }
}
// A shop piece's row on the live pages (its list's page and, 1.4.1, the search over all of them).
void liveRow(ui::Menu& m, const CatItem& c, const Ped& p, bool wearing) {
    const std::string l = label(c) + genderTag(c, g_liveAllGenders);
    const uint32_t idv = c.id;
    m.action(l, util::fmt(i18n::tr(wearing ? "Wearing it now: select to take it off. Item 0x%08X.%s" : "Select to put it on. Item 0x%08X.%s").c_str(), idv,
                          c.gender == 1 ? i18n::tr(" Men's.").c_str() : c.gender == 2 ? i18n::tr(" Women's.").c_str() : "") + flagNote(c),
             [idv, l, wearing] { if (wearing) liveOff(idv, 0, l); else livePut(idv, l); })
        .val([wearing] { return i18n::tr(wearing ? "Wearing" : "Put On"); });
    if (!wearing && fitsNot(p, idv)) m.val(nullptr).na();  // 1.3.9: greyed out
}
void buildPeopleMenus() {
    g_moreMenu = ui::create("More", "wardrobe_more");
    g_moreList = ui::create("More", "wardrobe_more_group");
    ui::get(g_moreMenu).rebuild = [](ui::Menu& m) {
        if (g_moreCat < 0) return;
        const bool male = g_extraStory ? g_male == 1 : liveBody().male, both = g_extraStory ? g_allGenders : g_liveAllGenders;
        m.title = moreTitle(g_moreCat, male);
        const std::vector<int> rows = peopleRows(g_moreCat, male, both);
        m.section("Look through them");
        m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name.", [] { search(ui::currentMenu()); });
        g_rowItem.clear();
        if (!m.filter.empty()) {
            m.action("Clear Search", "Show the whole page.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
            return moreListRows(m, rows, both);
        }
        m.section("By kind", "worn by the game's own people");
        for (size_t i = 0; i < rows.size();) {
            const int g = kExtras[rows[i]].variant;
            size_t n = i;
            while (n < rows.size() && kExtras[rows[n]].variant == g) ++n;
            const size_t cnt = n - i;
            m.link(i18n::tr(kStr[g]), g_moreList, util::fmt(i18n::tr("%zu to choose from.").c_str(), cnt), [g] { g_moreGroup = g; ui::get(g_moreList).filter.clear(); })
                .val([cnt] { return util::fmt("%zu", cnt); });
            i = n;
        }
    };
    ui::get(g_moreList).rebuild = [](ui::Menu& m) {
        if (g_moreCat < 0 || g_moreGroup < 0) return;
        const bool male = g_extraStory ? g_male == 1 : liveBody().male, both = g_extraStory ? g_allGenders : g_liveAllGenders;
        m.title = i18n::tr(kStr[g_moreGroup]);
        std::vector<int> rows = peopleRows(g_moreCat, male, both);
        rows.erase(std::remove_if(rows.begin(), rows.end(), [](int i) { return kExtras[i].variant != g_moreGroup; }), rows.end());
        g_rowItem.clear();
        if (g_extraStory || rows.size() >= kExtraSearchFrom || !m.filter.empty()) m.section("Look through them");
        if (g_extraStory)
            m.toggle("Preview While Browsing", &g_preview, "Rest on a piece for a moment and it goes on the character, and the camera "
                     "turns to show it from the front: move on and it comes off, leave the list and what they wore is back. "
                     "Select a piece to keep it.");
        extraSearchRows(m, rows.size());
        m.section(m.title, "select one to put it on");
        moreListRows(m, rows, both);
        g_rowItem.resize(m.items.size(), 0);
    };
}

void buildLiveMenus() {
    buildPeopleMenus();
    g_liveMenu = wardrobe::pedClothingMenu();
    g_liveWearing = ui::create("Wearing Now", "wardrobe_live_wearing");
    g_liveClothing = ui::create("Clothing", "wardrobe_live_clothing");
    g_liveBody = ui::create("Hair & Body", "wardrobe_live_body");
    g_liveCat = ui::create("Category", "wardrobe_live_category");
    g_liveOutfits = ui::create("Outfits", "wardrobe_live_outfits");
    g_liveLooks = ui::create("Character Looks", "wardrobe_live_looks");
    g_outfitSave = ui::create("Save Current As", "wardrobe_outfit_save");
    g_outfitDelete = ui::create("Delete an Outfit", "wardrobe_outfit_delete");
    ui::get(g_liveMenu).rebuild = [](ui::Menu& m) {
        g_liveMode = Live::Npc;
        liveRows(m);
    };
    ui::get(g_liveClothing).rebuild = [](ui::Menu& m) {
        findRow(m, false);  // 1.4.1
        const size_t from = m.items.size();
        addLiveCategories(m, 0, liveBody());
        m.link("Extra Pieces", g_extraMenu, i18n::tr("Pieces outside the game's clothing catalog: NPC and "
               "shop-display items, police, SWAT and military gear, uniforms, costumes, and story outfit pieces."),
               [] { g_extraStory = false; })
            .markNew("0.11.0");
        groupCategories(m, 0, from);
    };
    g_extraMenu = ui::create("Extra Pieces", "wardrobe_extra");
    g_extraCat = ui::create("Extra Pieces", "wardrobe_extra_group");
    g_findMenu = ui::create("Search All Clothing", "wardrobe_clothing_search");
    ui::get(g_findMenu).rebuild = findRows;
    ui::get(g_findMenu).search = &ui::get(g_findMenu).filter;
    ui::get(g_findMenu).searchHint = i18n::tr("Type a name, color or kind");
    ui::get(g_findMenu).searchOpen = findType;
    ui::get(g_extraMenu).rebuild = [](ui::Menu& m) {
        const bool male = g_extraStory ? g_male == 1 : liveBody().male;
        const bool both = g_extraStory ? g_allGenders : g_liveAllGenders;
        const int key = g_extraStory ? g_storyKey : liveBody().key;
        const ExtraLists& lists = extraLists(g_extraStory, male, both, key);
        m.info("Note", i18n::tr("These have no names in the game, so they're numbered or named after their files. "
               "Some may not fit or show on this body (a notification says so)."));
        // The groups across categories first (the catalog's pieces among them stay in their own categories too).
        const std::string items = i18n::tr("%d items. Select one to put it on.");
        m.section("By what they're for");
        for (int t = 0; t < kThemeCount + kNamedCount; ++t) {
            const int cnt = int(lists.themes[size_t(t)].size());
            if (!cnt) continue;
            const int gv = -100 - t;
            m.link(i18n::tr(themeTitle(t)), g_extraCat, util::fmt(items.c_str(), cnt), [gv] { g_extraGroup = gv; ui::get(g_extraCat).filter.clear(); })
                .val([cnt] { return util::fmt("%d", cnt); });
        }
        m.section("By where they go");
        m.info("NPC kit pieces", i18n::tr("Every piece the game puts on NPCs that the catalog doesn't have (vests, "
               "helmets, uniforms, animal costumes...). Pieces made for a big or old body may not fit."));
        for (const auto& [g, rows] : lists.rows) {
            const int gv = g, cnt = int(rows.size());
            const std::string title = g == -3 ? i18n::tr("Phone Cases") : g == -2 ? i18n::tr("Story Outfit Pieces")
                                    : g == -1 ? i18n::tr("Unsorted Kit Pieces") : catTitle(g, male);
            m.link(title, g_extraCat, util::fmt(items.c_str(), cnt), [gv] { g_extraGroup = gv; ui::get(g_extraCat).filter.clear(); })
                .val([cnt] { return util::fmt("%d", cnt); });
        }
    };
    ui::get(g_extraCat).rebuild = [](ui::Menu& m) {
        const bool male = g_extraStory ? g_male == 1 : liveBody().male;
        const bool both = g_extraBoth = g_extraStory ? g_allGenders : g_liveAllGenders;
        const int g = g_extraGroup;
        if (g <= -100) return themeRows(m, -100 - g, male, both);
        m.title = g == -3 ? i18n::tr("Phone Cases") : g == -2 ? i18n::tr("Story Outfit Pieces") : g == -1 ? i18n::tr("Unsorted Kit Pieces") : catTitle(g, male);
        const ExtraLists& lists = extraLists(g_extraStory, male, both, g_extraStory ? g_storyKey : liveBody().key);
        const auto found = lists.rows.find(g);
        if (found == lists.rows.end()) return;
        const std::vector<int>& rows = found->second;
        extraSearchRows(m, rows.size());
        const std::string f = util::lower(m.filter);
        const std::string put = i18n::tr("Select to put it on. Item 0x%08X, pack 0x%08X.");
        const std::string phoneDesc = i18n::tr("Puts this case on the character's phone (added to their inventory first). Item 0x%08X.");
        m.items.reserve(m.items.size() + rows.size());
        for (int i : rows) {
            if (!f.empty() && xname(i, true).find(f) == std::string::npos) continue;
            const ExtraItem& x = kExtras[i];
            const bool phone = x.kind == kExtraPhone;
            m.action(xrow(i, both), phone ? util::fmt(phoneDesc.c_str(), x.item) : util::fmt(put.c_str(), x.item, x.pack ? x.pack : 0x44E21C90u), [i] {
                const ExtraItem& y = kExtras[i];
                if (y.kind == kExtraPhone) return phoneCase(y.item, xrow(i, g_extraBoth));
                wearExtra(y.item, y.pack, xrow(i, g_extraBoth));
            });
        }
    };
    ui::get(g_liveBody).rebuild = [](ui::Menu& m) {
        addLiveCategories(m, 1, liveBody());
        peopleLinks(m, {"Eyebrows", "Lashes", "Body Hair", "Skin Details"}, false);  // 1.3.9
        groupCategories(m, 1, 0);
    };
    ui::get(g_liveCat).rebuild = [](ui::Menu& m) {
        if (g_liveCatIdx < 0 || g_liveCatIdx >= kCatCount) return;
        const Body body = liveBody();
        m.title = catTitle(g_liveCatIdx, body.male);
        m.section("Look through them");
        m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name or colour.", [] { search(ui::currentMenu()); });
        if (!m.filter.empty()) m.action("Clear Search", "Show the whole category.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
        if (std::string(kCats[g_liveCatIdx].name) != "Eyebrows") peopleLink(m, g_liveCatIdx, false);  // 1.3.9
        const std::string f = util::lower(m.filter), catName = kCats[g_liveCatIdx].name;
        const int group = kCats[g_liveCatIdx].group;
        const Ped p = liveTarget();
        g_fitTodo.clear();
        m.section(m.title, "select one to put it on");
        std::vector<uint32_t> on;  // what the ped wears now, read once for the page
        if (alive(p))
            for (const Piece& q : piecesOn(p)) on.push_back(q.item);
        for (int i = 0; i < kItemCount; ++i) {
            const CatItem& c = kItems[i];
            if (kCats[c.cat].group != group || catName != kCats[c.cat].name || !fitsBody(i, body) || isBody(c.id)) continue;
            const std::string l = label(c) + genderTag(c, g_liveAllGenders);
            if (!f.empty() && util::lower(l).find(f) == std::string::npos) continue;
            const bool wearing = std::find(on.begin(), on.end(), c.id) != on.end();
            liveRow(m, c, p, wearing);
            if (!wearing && group == 1) g_fitTodo.push_back(c.id);
        }
    };
    ui::get(g_liveWearing).rebuild = [](ui::Menu& m) {
        const Ped p = liveTarget();
        std::string why;
        if (!alive(p)) { m.info("Ped", "No ped selected.", [] { return i18n::tr("none"); }); return; }
        const std::vector<Piece> on = piecesOn(p, &why);
        int body = 0;
        const std::vector<Piece> other = piecesUnlisted(p, &body);  // 0.13.1: on them, but nothing the engine can take off
        const std::string who = pedLabel(p), count = util::fmt("%zu", on.size() + other.size());
        m.section("Who");
        m.info(g_liveMode == Live::Self ? "Character" : "Ped", "Whose clothes these are. This page keeps up with them: "
               "anything put on or taken off shows within a second.", [who] { return who; });
        m.info("Wearing", "Every piece they have on, their own clothes, accessories and hair included.", [count] { return count; });
        m.section("What they have on", "select one to take it off");
        if (on.empty() && other.empty()) m.info("Wearing Now", why.empty() ? i18n::tr("Nothing that comes off.") : why, [] { return std::string("0"); });
        const std::vector<uint32_t>& mine = addedOn(p);
        for (const Piece& q : on) {
            const std::string l = pieceName(q.item, q.cat);
            const bool byUs = std::find(mine.begin(), mine.end(), q.item) != mine.end();
            const uint32_t item = q.item, cat = q.cat;
            m.action(l, util::fmt(i18n::tr("%s. Select to take it off. Item 0x%08X.").c_str(), metaped::name(q.cat).c_str(), q.item),
                     [item, cat, l] { liveOff(item, cat, l); })
                .val([byUs] { return i18n::tr(byUs ? "Put On" : "Own"); });
        }
        // 1.3.4 (Hanna: "can't remove tattoos from peds"): a person's own tattoos (and other pieces outside the wardrobe's
        // lists) were only shown. Each can be tried: the game takes it off, or says it keeps it on.
        for (const Piece& q : other) {
            const std::string l = pieceName(q.item, q.cat);
            const uint32_t item = q.item, cat = q.cat;
            m.action(l, util::fmt(i18n::tr("%s. Their own (tattoos and the like): select to try taking it off. The game keeps some on. Item 0x%08X.").c_str(),
                                  l.c_str(), q.item),
                     [item, cat, l] { liveOff(item, cat, l); })
                .val([] { return i18n::tr("Try Off"); });
        }
        if (body > 0)
            m.info("Body", "The person itself: head, eyes, teeth, skin and body layers. They aren't pieces, so they are never listed or taken off.",
                   [body] { return util::fmt(i18n::tr("%d parts").c_str(), body); });
    };
    // Character Looks (0.10.0, pull request #26 by dschmidt10): the model's own looks, any one of them on the ped.
    ui::get(g_liveLooks).rebuild = [](ui::Menu& m) {
        const Ped p = liveTarget();
        if (!alive(p)) { m.info("Ped", "No ped selected.", [] { return i18n::tr("none"); }); return; }
        m.info(g_liveMode != Live::Npc ? "Character" : "Ped", "Whose looks these are: the ped this page dresses.", [] { return pedLabel(liveTarget()); });
        std::string why;
        std::vector<uint32_t> ids;
        if (!looks::list(p, &ids, &why)) {
            m.info("Character Looks", why, [] { return i18n::tr("unavailable"); }).na();
            return;
        }
        if (ids.empty()) {
            m.info("Character Looks", "This model has no looks of its own: dress it from Clothing and Hair & Body "
                                      "instead.",
                   [] { return std::string("0"); });
            return;
        }
        const int n = int(ids.size());
        const std::string model = modelName(p);
        m.section("What of yours stays");
        if (g_liveMode != Live::Npc) {  // 1.3.2: what of the lead's own stays when a look goes on
            m.toggle("Keep My Hair", &g_lookKeep[0], "On: a look leaves your hairstyle and hair colour as they are.").markNew("1.3.2");
            m.toggle("Keep My Facial Hair", &g_lookKeep[1], "On: a look leaves your beard, its colour, your brow colour and chest hair as they are.");
            m.toggle("Keep My Tattoos", &g_lookKeep[2], "On: a look leaves your tattoos as they are.");
            m.toggle("Keep My Makeup", &g_lookKeep[3], "On: a look leaves your makeup, brows and nails as they are.");
        }
        m.section("Looks", "select one to put it on");
        m.action("Next Look", util::fmt("Put on the next of this model's %d looks (after the last one, the first again).", n), [] { liveNextLook(); })
            .val([n] {
                const int last = liveLastLook();
                return last < 0 ? util::fmt("%d looks", n) : util::fmt("%d of %d", last, n - 1);
            });
        const uint64_t modelKey = game::modelOf(p);
        for (int i = 0; i < n; ++i) {
            m.action(util::fmt("Look %d", i),
                     util::fmt("Puts look %d of %s on (outfit:%s#look=%d, id 0x%08X) in place of what it wears. "
                               "Right: star it for Saved Character Looks.", i, pedLabel(p).c_str(),
                               model.c_str(), i, ids[size_t(i)]),
                     [i] { liveLook(i); })
                .right([modelKey, i] { peds::toggleSavedLook(modelKey, i); }, "Star")  // woxa99, pull request #20
                .val([modelKey, i] {
                    const bool starred = peds::isLookSaved(modelKey, i);
                    if (liveLastLook() == i) return i18n::tr(starred ? "Starred, Put On" : "Put On");
                    return starred ? i18n::tr("Starred") : std::string();
                })
                ;
        }
        m.info("Note", i18n::tr("Puts the whole look on. When the game redresses the ped (a cutscene, a respawn), "
               "pick it again. Put Clothes Back undoes it."));
    };
    ui::get(g_liveOutfits).rebuild = [](ui::Menu& m) {
        const Ped p = liveTarget();
        if (!alive(p)) { m.info("Ped", "No ped selected.", [] { return i18n::tr("none"); }); return; }
        util::Ini ini;
        ini.load(outfitsPath());
        if (migrateOutfits(ini)) saveOutfits(ini);
        m.action(i18n::tr("Original Look"), i18n::tr("Put Clothes Back: what this ped wore before Outfit & Body Manager's first change."), [] {
            Ped q;
            std::string who;
            if (liveReady(&q, &who)) jobs::post(i18n::tr("Putting clothes back").c_str(), [q, who] { restorePed(q, who); });
        });
        const uint64_t here = game::modelOf(p);
        const int slots = slotCount(ini, "slots");
        for (int n = 1; n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            std::string desc = slotSummary(sl);
            if (!sl.empty())
                desc += ". " + (sl.model == here ? i18n::tr("Change into this saved outfit.")
                                : g_liveMode == Live::Self ? util::fmt(i18n::tr("You become %s, in this outfit.").c_str(), slotWho(sl).c_str())
                                                           : util::fmt(i18n::tr("This ped is swapped for %s where it stands, in this outfit.").c_str(), slotWho(sl).c_str()));
            const std::string who = sl.empty() ? i18n::tr("empty") : slotWho(sl);
            m.action(util::fmt(i18n::tr("Outfit %d").c_str(), n), desc, [n] { wearSlot(n); }).val([who] { return who; });
        }
        // Your story character's own outfits, while you're a model: back to them in that outfit.
        if (g_liveMode == Live::Self && game::transformed()) {
            const bool jason = game::originalCharacter() != kLucia;  // the one you were, not the one whose body is like yours
            const std::string story = jason ? "jason" : "lucia", label = i18n::name("category", jason ? "Jason" : "Lucia", jason ? "Jason" : "Lucia");
            for (int n = 1, most = slotCount(ini, story); n <= most; ++n) {
                const std::string cur = ini.get(util::fmt("%s_%d", story.c_str(), n));
                if (cur.empty()) continue;
                m.action(util::fmt(i18n::tr("%s Outfit %d").c_str(), label.c_str(), n),
                         util::fmt(i18n::tr("Back to %s, in their saved outfit %d.").c_str(), label.c_str(), n), [cur, n] {
                             keepOff("you changed into an outfit");
                             jobs::post(i18n::tr("Restoring your character").c_str(), [cur, n] {
                                 if (!game::restoreOriginal()) return util::notify("Couldn't switch back (ViceHook.log)");
                                 applyList(cur, util::fmt(i18n::tr("outfit %d").c_str(), n));
                             });
                         });
            }
        }
        m.link("Save Current As...", g_outfitSave, i18n::tr("Save what this ped wears, with its model, in any slot: every piece, 1:1."));
        m.link("Delete an Outfit...", g_outfitDelete, i18n::tr("Empty a slot."));
        addSlotsRow(m, "slots");
    };
    ui::get(g_outfitSave).rebuild = [](ui::Menu& m) {
        util::Ini ini;
        ini.load(outfitsPath());
        const int slots = slotCount(ini, "slots");
        for (int n = 1; n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            const std::string who = sl.empty() ? i18n::tr("empty") : slotWho(sl);
            m.action(util::fmt(i18n::tr("Outfit %d").c_str(), n),
                     sl.empty() ? i18n::tr("Save what this ped wears here.") : util::fmt(i18n::tr("Holds %s: saving here replaces it.").c_str(), slotSummary(sl).c_str()), [n] {
                         const Ped q = liveTarget();
                         if (!alive(q)) return util::notify(i18n::tr("No ped to dress: select one first").c_str());
                         std::string why;
                         if (!saveOutfit(q, n, &why)) return util::notify("%s", why.c_str());
                         util::Ini in2;
                         in2.load(outfitsPath());
                         util::notify(i18n::tr("Saved outfit %d: %s").c_str(), n, slotSummary(readSlot(in2, n)).c_str());
                         ui::refresh();
                     }).val([who] { return who; });
        }
        addSlotsRow(m, "slots");
    };
    ui::get(g_outfitDelete).rebuild = [](ui::Menu& m) {
        util::Ini ini;
        ini.load(outfitsPath());
        int listed = 0;
        const int slots = slotCount(ini, "slots");
        for (int n = 1; n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            if (sl.empty()) continue;
            ++listed;
            m.action(util::fmt(i18n::tr("Delete Outfit %d").c_str(), n), slotSummary(sl), [n] {
                util::Ini in2;
                in2.load(outfitsPath());
                in2.set(slotKey(n), "");
                saveOutfits(in2);
                util::notify(i18n::tr("Outfit %d deleted").c_str(), n);
                ui::refresh();
            }).val([who = slotWho(sl)] { return who; });
        }
        if (!listed) m.info("Outfits", "No saved outfits.", [] { return std::string("0"); });
    };
}

void storyLiveWear(uint32_t id, std::string name) {
    const Ped p = storyPed();
    util::log("wardrobe: the game wouldn't add %08X to %s's wardrobe: putting it on the live look", id, whoName());
    unequipReplaced(id);  // the wardrobe pieces it replaces are off in the wardrobe too, so a later wardrobe change keeps it off them
    reload();
    if (wearOnPed(p, whoLabel(), id, name)) drawnAnew(p, id, name, false);
}
Ped persPed() { return session::ownPed() ? Ped{} : PERSCHAR::_GET_PERSCHAR_PED_INDEX(PERSCHAR::VI_GET_PERSISTENT_CHARACTER(charHash())); }
void lookReplaced(const Ped& p) {
    const auto it = g_peds.find(pedKey(p));
    if (it != g_peds.end() && it->second.ped == p) it->second.look = -1;
}
// The engine's record of the look (lastLook) can outlive it: Take Off Everything, a cutscene or a safe house dress the
// character without the engine. So a look counts as on only when the pieces it was seen to put on (learnLook) are all on
// the character now; unknown pieces count as not on, so the look is put on again rather than trusted (review of #40).
bool lookShowing(const Ped& p, int index) {
    if (index < 0 || lastLook(p) != index) return false;
    const auto m = g_lookItems.find(game::modelOf(p));
    if (m == g_lookItems.end()) return false;
    const auto l = m->second.find(index);
    if (l == m->second.end() || l->second.empty()) return false;
    std::vector<uint32_t> on;
    for (const Piece& q : piecesOn(p)) on.push_back(q.item);
    for (uint32_t it : l->second)
        if (std::find(on.begin(), on.end(), it) == on.end()) return false;
    return true;
}
std::vector<uint32_t> shownLookItems(const Ped& p) {
    if (!lookShowing(p, lastLook(p))) return {};
    const auto m = g_lookItems.find(game::modelOf(p));
    if (m == g_lookItems.end()) return {};
    const auto l = m->second.find(lastLook(p));
    return l == m->second.end() ? std::vector<uint32_t>{} : l->second;
}
std::vector<std::pair<uint32_t, uint32_t>> storyLivePieces() {
    std::vector<std::pair<uint32_t, uint32_t>> out;
    const Ped p = storyPed();
    if (!game::exists(p)) return out;
    auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end() || it->second.added.empty() || it->second.ped != p) return out;
    for (const Piece& q : piecesOn(p))
        if (std::find(it->second.added.begin(), it->second.added.end(), q.item) != it->second.added.end()) out.push_back({q.item, q.cat});
    return out;
}
// 0.13.1: everything the story character has on, for Wearing Now and its count: what the engine put on, the wardrobe's worn
// pieces, then every other piece on them now (their own, a Wear Their Look look's, one a mission put on), then the ones
// no list can take off. Read from the ped as it is, so an accessory put on any way shows.
std::vector<WearRow> storyWearing(const Ped& sp, int* bodyParts) {
    std::vector<WearRow> out;
    if (bodyParts) *bodyParts = 0;
    auto has = [&out](uint32_t it) {
        for (const WearRow& r : out) if (r.item == it) return true;
        return false;
    };
    for (const auto& [item, cat] : storyLivePieces()) out.push_back({item, cat, 1});
    for (const Owned& o : g_c.items) {
        if (!o.worn || isBody(o.item)) continue;  // the body isn't a piece you can take off
        const CatItem* c = catalog(o.item);
        if (c && !has(o.item)) out.push_back({o.item, uint32_t(c->cat), 0});
    }
    if (alive(sp)) {
        for (const Piece& q : piecesOn(sp)) if (!has(q.item)) out.push_back({q.item, q.cat, 2});
        for (const Piece& q : piecesUnlisted(sp, bodyParts)) if (!has(q.item)) out.push_back({q.item, q.cat, 3});
    }
    return out;
}
// #75: is the story character showing what its wardrobe says it wears? Every worn clothing piece of the wardrobe must be
// on its live look (by item), and no mission outfit may be set (finishLook drops it). False when it can't be told, so
// the caller builds the look as before: this only ever saves a build, it never skips a needed one.
bool wardrobeShows(const Ped& p, std::string* detail) {
    if (!metaped::supported(nullptr) || storyOutfit()) return false;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, nullptr)) return false;
    int clothes = 0, missing = 0;
    for (const Owned& o : g_c.items) {
        if (!o.worn || isBody(o.item) || !isClothing(o.item)) continue;
        ++clothes;
        if (std::none_of(w.begin(), w.end(), [&o](const metaped::Worn& x) { return x.item == o.item; })) ++missing;
    }
    if (detail) *detail = util::fmt("%d of %d wardrobe clothing pieces on the look", clothes - missing, clothes);
    return clothes > 0 && !missing;
}
// Worker fiber (#75): the outfit's live-look pieces (`live`: pieces the game wouldn't add to the wardrobe) on the story
// character p, and the engine's other live-look pieces off. The wardrobe's build (finishLook -> metaped::dress) gives the
// game the wardrobe's pieces only and lands asynchronously: whenever it lands it removes the live pieces, including
// after they were put back, and a read taken before it landed still shows them (the reporter's 2, 1 or 0 pieces for the
// same press). So nothing is trusted until the look has held still and the build has had time to land (builtAt: when it
// was asked for, 0 for no build), and the pieces are watched for a while after the last ones went on: one that
// disappears goes on again, up to kLiveRounds times. Whatever is still missing at the end is reported, not counted as done.
constexpr int kLiveRounds = 3;
constexpr double kBuildLands = 2.5;  // seconds after a build before its result is trusted (in game it lands in about 1 s)
constexpr double kLiveWatch = 1.5;   // seconds the pieces are watched after the last ones went on
bool lookQuiet(const Ped& p, int maxPolls) {  // the look unchanged for 0.6 s (4 polls 150 ms apart), at most maxPolls polls
    std::vector<metaped::Component> last, now;
    if (!metaped::look(p, &last, nullptr)) return false;
    int still = 0;
    for (int i = 0; i < maxPolls && still < 4; ++i) {
        WAIT(150);
        if (!game::exists(p) || !metaped::look(p, &now, nullptr)) return false;
        still = metaped::differs(last, now) ? 0 : still + 1;
        last = now;
    }
    return still >= 4;
}
LiveResult dressStoryLive(const Ped& p, const std::vector<uint32_t>& live, const std::string& who, double builtAt) {
    LiveResult r;
    std::vector<uint32_t> put;
    auto has = [](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    auto onNow = [&p]() {
        std::vector<uint32_t> v;
        for (const Piece& q : piecesOn(p)) v.push_back(q.item);
        return v;
    };
    // Let the build land before anything is read. With no live pieces to put on or take off, a second (it lands in about
    // one in game) and the look holding still are enough: the full 2.5 s is for pieces that a late build would drop.
    const bool nothingLive = live.empty() && storyLivePieces().empty();
    while (builtAt > 0 && util::now() - builtAt < (nothingLive ? 1.0 : kBuildLands) && alive(p)) WAIT(100);
    lookQuiet(p, 20);
    if (nothingLive) return r;
    // The engine's live pieces the outfit doesn't have come off.
    for (const auto& [item, cat] : storyLivePieces())
        if (!has(live, item) && takeOffPed(p, who, item, cat, itemName(item), true)) ++r.off;
    double watchUntil = live.empty() ? 0 : util::now() + (builtAt > 0 ? kLiveWatch : 0.0);
    for (;;) {
        if (!alive(p)) { r.missing = live; break; }
        const std::vector<uint32_t> on = onNow();
        r.missing.clear();
        for (uint32_t id : live)
            if (!has(on, id) && !has(r.missing, id)) r.missing.push_back(id);
        if (r.missing.empty()) {
            if (util::now() >= watchUntil) break;  // on, and stayed on
            WAIT(150);
            continue;
        }
        if (r.rounds == kLiveRounds) break;
        if (r.rounds) util::log("wardrobe: %zu live-look piece%s gone again after round %d: putting %s back", r.missing.size(),
                                r.missing.size() == 1 ? "" : "s", r.rounds, r.missing.size() == 1 ? "it" : "them");
        ++r.rounds;
        for (uint32_t id : r.missing)
            if (wearOnPed(p, who, id, itemName(id), true) && !has(put, id)) put.push_back(id);
        lookQuiet(p, 20);
        watchUntil = util::now() + kLiveWatch;
    }
    r.put = int(put.size());  // pieces put on, each once however many rounds it took
    return r;
}
// Worker fiber (TheAngryPenguin's report, 0.12.0): the accessories and hair the story character p wore before a change that
// had the game build the look from the wardrobe (`was`), back on where that build dropped them. The build only knows the
// wardrobe's pieces (the engine's live ones are dressStoryLive's), so a piece the game put on by itself (a mask from its
// shop or a mission, a kit piece) was gone after any change made in the Wardrobe. `changed(x)`: the change took x off or put
// something in its place, so it stays off. Each goes back by the key its record holds, else one built for it
// (builtKey), once the build has had time to land (#75: a late build drops what went on before it), and is checked once
// more after. alsoMine: the engine's live pieces too (Put Clothes Back after Take Off Everything: no list holds them any
// more). How many went back on.
int keepWorn(const Ped& p, const std::vector<metaped::Worn>& was, const std::function<bool(const metaped::Worn&)>& changed, double builtAt, bool alsoMine) {
    auto in = [](const std::vector<metaped::Worn>& v, uint32_t item) { return std::any_of(v.begin(), v.end(), [item](const metaped::Worn& y) { return y.item == item; }); };
    std::vector<metaped::Worn> keep;
    const std::vector<uint32_t> mine = addedOn(p);  // The engine's live pieces: dressStoryLive puts those back
    for (const metaped::Worn& x : was) {
        // accessories and hair only: clothes that aren't the wardrobe's (a mission outfit) give way to the wardrobe's, as before
        if (!x.item || metaped::bodyPart(x.cat) || !metaped::listable(x.cat) || metaped::covers(x.cat) || in(keep, x.item) || changed(x)) continue;
        if (!alsoMine && std::find(mine.begin(), mine.end(), x.item) != mine.end()) continue;
        const Owned* o = owned(x.item);
        if (o && o->worn) continue;  // the wardrobe's own: the build put it on (or it doesn't show on this body)
        keep.push_back(x);
    }
    if (keep.empty() || !alive(p)) return 0;
    while (builtAt > 0 && util::now() - builtAt < kBuildLands && alive(p)) WAIT(100);
    lookQuiet(p, 20);
    int put = 0;  // each try that went on (a piece the build dropped twice counts twice)
    std::vector<metaped::Worn> lost;
    for (int round = 0; round < 2 && alive(p); ++round) {
        const std::vector<metaped::Worn> on = everyPiece(p);
        std::vector<metaped::PieceKey> keys;
        lost.clear();
        for (metaped::Worn x : keep) {
            if (in(on, x.item)) continue;
            if (x.keyAt >= 0 || builtKey(p, x.item, &x.key)) keys.push_back(x.key);
            lost.push_back(x);
        }
        if (keys.empty()) break;
        put += wearKeys(p, keys, nullptr);
        lookQuiet(p, 10);
    }
    std::vector<metaped::Worn> still;
    if (alive(p)) {
        const std::vector<metaped::Worn> on = everyPiece(p);
        for (const metaped::Worn& x : lost)
            if (!in(on, x.item)) still.push_back(x);
    }
    util::log("wardrobe: %s: %zu piece%s not from the wardrobe kept over the change (%d put back by key)%s%s", whoName(), keep.size(),
              keep.size() == 1 ? "" : "s", put, still.empty() ? "" : "; still off: ", still.empty() ? "" : pieceList(still).c_str());
    return put;
}
// One build for the whole look (0.11.0). A piece the game won't add to Jason's or Lucia's wardrobe used to be glued on
// after the wardrobe's build, one by one (a second each, then a watch): an outfit took 5 to 20 s, and pants glued onto
// a body built without any could leave the body showing through them (the game hides the body under clothes when it
// builds a look, not when a piece is added to one). The game's dressing builds from a list in a look inventory of its
// own, not from the wardrobe, so every piece goes in that list: the wardrobe's, the ones it won't hold, hair, colours,
// makeup. One build, about a second, the body hidden the game's way. A piece the build didn't take goes on by hand.
// live: the pieces that aren't in the wardrobe (remembered as the engine's, so a later change keeps them).
// 0.12.1: a live piece outside the catalog (Wear by Hash, an Extra Pieces kit piece) can't be in the build's list, and was
// left out of it without a word: the build took it off, nothing put it back, and it was still remembered as on (gloves
// 8C8642BF and a balaclava C0DE3D00 lost from a saved outfit, "except 2 pieces"). It goes on by hand once the build has
// landed, as a piece the build left out does, and is reported when it won't.
// outfit (0.12.1): a whole outfit, checked 1:1 after (applyList): the pieces outside the catalog go on together by their
// keys, loaded while the build landed, instead of one by one (each waiting for its own change to show). One piece picked
// in the Wardrobe still goes on by itself, as it takes the place of what it replaces.
Composed composeStory(const Ped& sp, const std::vector<uint32_t>& items, const std::vector<uint32_t>& live, bool outfit) {
    Composed c;
    std::vector<uint32_t> list, outside;
    auto has =[](const std::vector<uint32_t>& v, uint32_t id) { return std::find(v.begin(), v.end(), id) != v.end(); };
    for (uint32_t id : items) {
        if (!id || isBody(id) || has(list, id) || has(outside, id)) continue;
        if (catalog(id)) list.push_back(id);
        else if (has(live, id)) outside.push_back(id);
    }
    for (uint32_t id : live)
        if (id && !catalog(id) && !isBody(id) && !has(outside, id)) outside.push_back(id);
    if (list.empty() || !alive(sp) || !metaped::canDress(nullptr)) return c;
    const double t0 = util::now();
    std::vector<metaped::Component> before, after;
    metaped::look(sp, &before, nullptr);
    std::vector<uint32_t> wasOn;
    for (const Piece& q : piecesOn(sp)) wasOn.push_back(q.item);
    clearStoryOutfit();  // the outfit the game holds would win over the list
    std::string why;
    if (!metaped::dress(sp, list, &why)) {
        util::log("wardrobe: one build for %s refused: %s", whoName(), why.c_str());
        return c;
    }
    c.built = true;
    g_dressAt = util::now();
    lookReplaced(sp);
    // 0.12.1: the pieces outside the catalog go on by hand once the build has landed: their files are asked for now, so
    // they load while it lands instead of one after the other afterwards (a second or so each in game)
    std::vector<metaped::PieceKey> early;
    std::map<uint32_t, metaped::PieceKey> together;  // outfit: by key, all at once (an Extra Pieces kit piece still by itself)
    for (uint32_t id : outside) {
        metaped::PieceKey k;
        if (!builtKey(sp, id, &k)) continue;
        early.push_back(allLods(k));
        if (outfit && !extra(id)) together[id] = k;
    }
    auto askEarly = [&early] {
        for (const metaped::PieceKey& k : early)
            if (metaped::pieceLoaded(k) != 1) askPiece(k);  // (2.0.0 beta 12: not before its kit is in)
    };
    askEarly();
    settle(sp, before, &after);
    std::vector<uint32_t> on;
    for (const Piece& q : piecesOn(sp)) on.push_back(q.item);
    // Not held as a reference: the waits below let the UI fiber drop the state of a ped that's gone (liveTick), and the
    // reference would then point into a freed map node.
    addedOn(sp).clear();
    std::vector<uint32_t> hand;
    for (uint32_t id : list) {
        if (showsOn(on, id)) c.taken.push_back(id);
        // By hand only what was showing before or isn't the wardrobe's: a wardrobe piece the build leaves out and that
        // wasn't on doesn't show on this body either way (trying cost 3 s of waiting for a change that never comes).
        else if (!has(live, id) && !has(wasOn, id)) c.skipped.push_back(id);
        else hand.push_back(id);
    }
    for (uint32_t id : outside) hand.push_back(id);  // 0.12.1: never in the build, so always by hand
    if (!hand.empty()) {
        // The build left pieces out: it may still be landing (#75: a late build drops what went on before it landed), so
        // it's given the time it can take before they go on, and they're checked once more after.
        for (double nextAsk = util::now() + 1.0; util::now() - g_dressAt < kBuildLands && alive(sp);) {
            if (util::now() >= nextAsk) askEarly(), nextAsk = util::now() + 1.0;
            WAIT(100);
        }
        lookQuiet(sp, 20);
        for (int round = 0; round < 2 && !hand.empty(); ++round) {
            std::vector<metaped::PieceKey> keys;
            std::vector<uint32_t> keyed;
            for (uint32_t id : hand) {
                if (has(c.byHand, id)) continue;
                const auto t = together.find(id);
                if (t != together.end()) keys.push_back(t->second), keyed.push_back(id);
                else if (wearOnPed(sp, whoLabel(), id, itemName(id), true)) c.byHand.push_back(id);
            }
            if (!keys.empty()) {
                std::vector<uint32_t> didnt;
                wearKeys(sp, keys, &didnt);
                for (uint32_t id : keyed)
                    if (!has(didnt, id)) c.byHand.push_back(id);
                util::log("wardrobe: %s: %zu piece%s outside the catalog put on together by key, %zu refused", whoName(), keys.size(),
                          keys.size() == 1 ? "" : "s", didnt.size());
            }
            WAIT(600);
            std::vector<uint32_t> now, again;
            for (const Piece& q : piecesOn(sp)) now.push_back(q.item);
            for (uint32_t id : hand)
                if (!showsOn(now, id)) again.push_back(id);
            for (uint32_t id : again) c.byHand.erase(std::remove(c.byHand.begin(), c.byHand.end(), id), c.byHand.end());
            hand = again;
        }
        c.missing = hand;
    }
    if (game::exists(sp)) {
        std::vector<uint32_t>& mine = addedOn(sp);  // looked up again after the waits
        for (uint32_t id : live)
            if (std::find(c.missing.begin(), c.missing.end(), id) == c.missing.end() && std::find(mine.begin(), mine.end(), id) == mine.end()) mine.push_back(id);
    }
    c.seconds = util::now() - t0;
    util::log("wardrobe: %s in one build: %zu pieces (+%zu outside the catalog, by hand), %zu taken by the build, %zu put on by hand after it, "
              "%zu didn't go on, %zu wardrobe piece%s left out by the game, %.1f s", whoName(), list.size(), outside.size(), c.taken.size(),
              c.byHand.size(), c.missing.size(), c.skipped.size(), c.skipped.size() == 1 ? "" : "s", c.seconds);
    watchDetail(sp);  // 1.4.1: whether the game's own build keeps clothes sharp on their own body isn't known: said in the log
    return c;
}
// A phone case (0.11.0): an inventory item that fits the phone's slot (851847C4), not the wardrobe's. It's found in the
// character's inventory the way the wardrobe is (by item and slot), added first when it isn't there, then equipped as a
// wardrobe piece is. The game shows it on the phone. Not checked in game yet: each step says what it did.
constexpr uint32_t kPhoneCaseSlot = 0x851847C4u;
bool findItem(int inv, uint32_t item, uint32_t slot, uint64_t out[2]) {
    alignas(16) uint64_t zero[4] = {}, g[4] = {};
    if (!vh::invoke<BOOL>(kGuidFromItem, inv, zero, item, slot, g)) return false;
    out[0] = g[0], out[1] = g[1];
    return g[0] || g[1];
}
void phoneCase(uint32_t id, std::string name) {
    jobs::post((i18n::tr("Changing the phone case") + "").c_str(), [id, name] {
        const Ped p = persPed();
        const std::string who = whoLabel();
        if (!alive(p)) return util::notify(i18n::tr("%s isn't here").c_str(), who.c_str());
        const int inv = inventoryOf(p);
        if (inv == -1) return util::notify("%s", i18n::tr("No inventory to put a phone case in").c_str());
        uint64_t g[2] = {};
        bool have = findItem(inv, id, kPhoneCaseSlot, g);
        if (!have) {
            std::string why;
            g_given.insert(id);
            vspawn::giveItem(p, id, 1, &why);
            for (int i = 0; i < 20 && !have; ++i) {
                WAIT(i ? 100 : 0);
                have = findItem(inv, id, kPhoneCaseSlot, g);
            }
            util::log("wardrobe: phone case %08X for %s: given, %s", id, whoName(), have ? "in the inventory" : "never arrived");
        }
        if (!have) return util::notify(i18n::tr("%s: the game wouldn't add %s").c_str(), who.c_str(), name.c_str());
        const int r = equip(inv, g, true);
        util::log("wardrobe: phone case %08X on %s's phone: equip -> %d", id, whoName(), r);
        util::notify(i18n::tr(r ? "%s's phone: %s" : "%s: the game wouldn't put %s on the phone").c_str(), who.c_str(), name.c_str());
    });
}
// orOn (1.3.9, a clothes list's row): picked while another piece was still going on in its place, it's off by the time its
// turn comes, and picking it then means wearing it (Nate picked the same bandeau again right after to get it on).
void storyLiveOff(uint32_t item, uint32_t cat, std::string name, bool orOn) {
    const Ped p = storyPed();
    const std::string who = whoLabel();
    jobs::post((i18n::tr("Undressing") + " " + who).c_str(), [p, who, item, cat, name, orOn] {
        if (orOn && alive(p) && catalog(item)) {
            const std::vector<uint32_t> on = itemsOf(everyPiece(p));
            if (!on.empty() && std::find(on.begin(), on.end(), item) == on.end()) {
                util::log("wardrobe: %s (%08X) was picked as worn, but another piece took its place meanwhile: put on", name.c_str(), item);
                return void(wearOnPed(p, who, item, name));
            }
        }
        if (takeOffPed(p, who, item, cat, name)) costumeOff(p, who, item);  // 0.12.1: a costume comes off with its head
    });
}

// Wearing Now (0.14.0, #83): a piece taken off here is listed Off once it is off (the job after the take-off looks; one
// the game keeps on, or a hair the game keeps, is never listed). Not while a look from Wear Their Look is on: it keeps the
// pieces taken off it itself.
void wearingOff(uint32_t item, uint32_t cat, const std::string& name, int kind) {
    if (session::ownPed()) return ownPiece(item, cat, name, false);  // 1.4.1
    const Ped sp = storyPed();
    const int lead = wearlook::active() ? 0 : leadIndex(whoName());
    metaped::Worn was{};
    bool found = false;
    if (lead && alive(sp))
        for (const metaped::Worn& x : everyPiece(sp))
            if (x.item == item) { was = x, found = true; break; }
    if (kind == 0) setPiece(item, name, false);
    else storyLiveOff(item, cat, name);
    if (!found) return;
    jobs::post((i18n::tr("Undressing") + " " + whoLabel()).c_str(), [sp, was, lead] {
        if (!alive(sp)) return;
        const std::vector<uint32_t> on = itemsOf(everyPiece(sp));
        Dressing& d = dressing(lead);
        if (std::find(on.begin(), on.end(), was.item) != on.end() || std::any_of(d.off.begin(), d.off.end(), [&](const metaped::Worn& x) { return x.item == was.item; }))
            return;
        d.off.push_back(was);
        if (d.off.size() > 64) d.off.erase(d.off.begin());  // a list nobody reads back to the start
        saveDressing(lead);
        ui::refresh();
    });
}
// An Off row selected: that same piece back on. The wardrobe's own goes on through the wardrobe (its build, so the body is
// hidden under it the game's way); another catalog piece as the engine's (kept over later changes, as when it was picked in
// Clothing); anything else by the key it was worn with.
void wearingOn(const metaped::Worn& w, const std::string& name) {
    if (session::ownPed()) return ownPiece(w.item, w.cat, name, true);  // 1.4.1
    const Ped sp = storyPed();
    const int lead = leadIndex(whoName());
    if (catalog(w.item) && owned(w.item)) setPiece(w.item, name, true);
    else {
        failsafe::beforeChange("a Wardrobe change");
        keepOff("you put something on");
        const std::string who = whoLabel();
        jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [sp, w, who, name] {
            if (catalog(w.item)) return void(wearOnPed(sp, who, w.item, name));
            metaped::PieceKey k = w.key;
            std::vector<uint32_t> missing;
            const bool on = alive(sp) && (w.keyAt >= 0 || builtKey(sp, w.item, &k)) && wearKeys(sp, {k}, &missing) > 0 && missing.empty();
            if (on) util::notify("%s: %s", who.c_str(), name.c_str());
            else util::notify(i18n::tr("%s: %s didn't go on. Try again").c_str(), who.c_str(), name.c_str());
        });
    }
    if (!lead) return;
    jobs::post((i18n::tr("Dressing") + " " + whoLabel()).c_str(), [sp, w, lead] {
        if (!alive(sp)) return;
        const std::vector<uint32_t> on = itemsOf(everyPiece(sp));
        if (std::find(on.begin(), on.end(), w.item) == on.end()) return ui::refresh();
        Dressing& d = dressing(lead);
        const size_t was = d.off.size();
        d.off.erase(std::remove_if(d.off.begin(), d.off.end(), [&w](const metaped::Worn& x) { return x.item == w.item; }), d.off.end());
        bool changed = d.off.size() != was;
        if (!d.set.empty() && setMissing(sp, d, on).empty()) {  // every piece Take Off Everything took off is back on
            d.undressed.clear(), d.set.clear(), changed = true;
            util::log("wardrobe: %s's clothes from before Take Off Everything are all back on: forgotten", lead == 1 ? "Jason" : "Lucia");
        }
        if (changed) saveDressing(lead);
        ui::refresh();
    });
}

// The pieces Wearing Now lists as on (its count on the Wardrobe page): a wardrobe piece of clothing that isn't on the
// character is Off there (0.14.0, #83), and was counted as worn after Take Off Everything.
size_t wearingOnCount(const Ped& sp) {
    const std::vector<WearRow> rows = storyWearing(sp, nullptr);
    std::vector<uint32_t> on;
    const bool seen = itemsOnNow(sp, &on) && !on.empty(), look = wearlook::active(), read = !look && leadIndex(whoName()) && seen;
    size_t n = 0;
    for (const WearRow& r : rows)
        n += !(r.kind == 0 && look && seen && !showsOn(on, r.item)) &&
             !(r.kind == 0 && (!catalog(r.item) || (read && isClothing(r.item) && std::find(on.begin(), on.end(), r.item) == on.end())));
    return n;
}

// ---- Body Layers (0.12.1, from Syarx's pull request #66) -----------------------------------------------------------
// Wardrobe > Body Layers: the layers of Jason's or Lucia's body that aren't clothing (pubic and body hair, brows and
// lashes, skin details, colouring, make-up...), one row each: select one to take it off, again to put it back. The idea
// of a per-layer switch for the body comes from worldsmith by worldsmithh's "Skin pieces" (GPL-3.0-or-later, used as
// research, no code taken), and so does the list of the pubic hair items; it's built on the engine's own MetaPed reads
// (metaped::worn / removeItem / wearKeys). Left out: clothing, accessories and hair (Wearing Now has them), catalog
// pieces outside the body's categories (Hair & Body has them), and the body itself (body layers, head, eyes, teeth:
// taking one off leaves a hole, 0.10.0). Jason and Lucia only: adult bodies.
// A layer taken off stays off: the game puts the body's layers back when it rebuilds the look (an interior, a respawn, a
// change of clothes), so it's taken off again within half a second, until it's put back or the game fights it (30 times
// in a minute: left on, and said). Kept in body_layers.ini, so they come off again after the game is restarted.
// Changes from #66: the check is a look read (a few pointer reads) and only reads every piece when the look has changed
// since it last found the layers off (#66 read every piece twice a second, the cost 0.11.1 took out of Wear Their Look's
// guard, #116); a saved outfit's 1:1 pass leaves kept-off layers off (exactly()); Put All Back is one job and one load;
// Reset the engine moves body_layers.ini aside with the other settings; the page is under Hair & Body.
struct LayerOff { uint64_t model; uint32_t item, cat; metaped::PieceKey key; bool keyed; };
std::vector<LayerOff> g_layersOff;
int g_layersMenu = -1;
double g_layersNext = 0, g_layersWin = 0;
int g_layersCount = 0;
constexpr int kLayersMaxPerMinute = 30;
// the look as it was when the layers were last found off (or taken off): while it's unchanged, nothing is read
Ped g_layersPed;
std::vector<metaped::Component> g_layersLook;
int g_layersReads = 0;  // every-piece reads by the check (the simulator counts them)

bool layerKeptOff(const Ped& p, uint32_t item) {
    if (g_layersOff.empty() || !game::exists(p)) return false;
    const uint64_t m = game::modelOf(p);
    return std::any_of(g_layersOff.begin(), g_layersOff.end(), [&](const LayerOff& o) { return o.model == m && o.item == item; });
}
std::string bareCategory(uint32_t cat) {
    std::string n = metaped::name(cat);
    for (const char* pre : {"proxy", "alt"})
        if (n.rfind(pre, 0) == 0 && n.size() > strlen(pre)) n = n.substr(strlen(pre));
    return n;
}
bool coreLayer(uint32_t cat) {
    const std::string n = bareCategory(cat);
    for (const char* c : {"basetops", "basebottoms", "bodyuppers", "bodylowers", "fullbody", "heads", "eyes", "eyecaps", "teeth"})
        if (n == c) return true;
    return metaped::buildPart(cat);
}
// The pubic hair items, as worldsmith by worldsmithh lists them (its Skin pieces, core/src/outfit.rs; GPL-3.0-or-later,
// credited in README and THIRD-PARTY.txt): only used to name their rows.
constexpr uint32_t kPubicHair[] = {0x1058A252u, 0x3ABED547u, 0x5A0A328Bu, 0x76978833u, 0x7E843F4Du, 0x87F58D72u, 0xAB811A72u, 0xD3D9803Du};
std::string layerName(uint32_t item, uint32_t cat) {
    for (uint32_t h : kPubicHair)
        if (h == item) return i18n::tr("Pubic hair");
    if (const CatItem* c = catalog(item)) return label(*c);
    if (personPiece(item)) return itemName(item);  // 1.3.9
    const std::string n = bareCategory(cat);
    if (n == util::fmt("%08X", cat)) return util::fmt(i18n::tr("Layer %08X").c_str(), item);  // a category no table names
    return util::fmt(i18n::tr("%s layer %08X").c_str(), n.c_str(), item);
}
bool layersPed(Ped* p) {
    *p = game::me();
    return alive(*p) && storyPedNow(*p);
}
struct Layer { uint32_t item, cat; metaped::PieceKey key; bool keyed, on; };
std::vector<Layer> bodyLayers(const Ped& p, std::string* why) {
    std::vector<Layer> out;
    std::vector<metaped::Worn> w;
    if (!metaped::worn(p, &w, why)) return out;
    for (const metaped::Worn& x : w) {
        if (!x.item || isBody(x.item) || metaped::listable(x.cat) || coreLayer(x.cat)) continue;
        if (catalog(x.item) && !bodyPiece(x.item, x.cat)) continue;  // a catalog piece: Wearing Now and Hair & Body have it
        bool dup = false;
        for (Layer& l : out)
            if (l.item == x.item) {
                dup = true;
                if (!l.keyed && x.keyAt >= 0) l.key = x.key, l.keyed = true;
            }
        if (!dup) out.push_back({x.item, x.cat, x.key, x.keyAt >= 0, true});
    }
    const uint64_t m = game::modelOf(p);
    for (const LayerOff& o : g_layersOff) {
        if (o.model != m) continue;
        bool on = false;
        for (const Layer& l : out) on |= l.item == o.item;
        if (!on) out.push_back({o.item, o.cat, o.key, o.keyed, false});
    }
    return out;
}
// body_layers.ini: `<model key, 16 hex digits>.<item, 8 hex digits> = <category> <key lo> <key hi> <key gender> <keyed>`.
std::wstring layersPath() { return util::stateDir() + L"body_layers.ini"; }
void saveLayers() {
    g_layersLook.clear();  // what's kept off changed: the next check reads every piece
    util::Ini ini;
    for (const LayerOff& o : g_layersOff)
        ini.set(util::fmt("%016llX.%08X", (unsigned long long)o.model, o.item),
                util::fmt("%08X %016llX %08X %d %d", o.cat, (unsigned long long)o.key.lo, o.key.hi, o.key.gender, o.keyed ? 1 : 0));
    if (!ini.save(layersPath(), "# Outfit & Body Manager Body Layers: the layers of Jason's and Lucia's body taken off in Wardrobe > Body Layers, kept off\n"
                                "# model.item = category key-lo key-hi key-gender keyed (hex; delete a line, or the file, to stop)\n"))
        util::log("wardrobe: couldn't write body_layers.ini");
}
void loadLayers() {
    g_layersOff.clear();
    util::Ini ini;
    if (!ini.load(layersPath())) return;
    for (const auto& [k, v] : ini.kv) {
        unsigned long long model = 0, lo = 0;
        unsigned item = 0, cat = 0, hi = 0;
        int gender = -1, keyed = 0;
        if (sscanf(k.c_str(), "%16llx.%8x", &model, &item) != 2 || !model || !item) continue;
        if (sscanf(v.c_str(), "%x %llx %x %d %d", &cat, &lo, &hi, &gender, &keyed) != 5) continue;
        metaped::PieceKey key;
        key.lo = lo, key.hi = hi, key.gender = gender;
        g_layersOff.push_back({model, item, cat, key, keyed != 0});
    }
    if (!g_layersOff.empty()) util::log("wardrobe: body layers: %zu kept off (body_layers.ini)", g_layersOff.size());
}
void forgetLayer(uint64_t model, uint32_t item) {
    g_layersOff.erase(std::remove_if(g_layersOff.begin(), g_layersOff.end(), [&](const LayerOff& o) { return o.model == model && o.item == item; }),
                      g_layersOff.end());
}

// Worker fiber: one layer off, remembered (with the key that puts it back) so it stays off.
void layerOff(const Ped p, const std::string who, const Layer l, const std::string name) {
    if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
    metaped::PieceKey key = l.key;
    const bool keyed = l.keyed || metaped::pieceKey(p, l.item, &key, nullptr);
    std::vector<metaped::Component> before, after;
    metaped::look(p, &before, nullptr);
    std::string why;
    if (!metaped::removeItem(p, l.item, &why)) return util::notify(i18n::tr("%s: couldn't take %s off: %s").c_str(), who.c_str(), name.c_str(), i18n::tr(why).c_str());
    if (!settle(p, before, &after)) return util::notify(i18n::tr("%s: the game keeps %s on").c_str(), who.c_str(), name.c_str());
    const uint64_t m = game::modelOf(p);
    forgetLayer(m, l.item);
    g_layersOff.push_back({m, l.item, l.cat, key, keyed});
    saveLayers();
    g_layersWin = util::now(), g_layersCount = 0;
    util::log("wardrobe: body layer %s (%08X, %s) off %s, %s", name.c_str(), l.item, metaped::name(l.cat).c_str(), who.c_str(),
              keyed ? "key kept" : "no key to put it back");
    if (keyed) util::notify(i18n::tr("%s: %s off").c_str(), who.c_str(), name.c_str());
    else util::notify(i18n::tr("%s: %s off. It can't be put back on its own: select it again, then Put Clothes Back or a respawn brings it back").c_str(), who.c_str(), name.c_str());
    ui::refresh();
}
// Worker fiber: layers taken off go on again, with the keys they had, loaded together. How many went back on.
int layersOn(const Ped p, const std::string who, const std::vector<Layer> ls) {
    const uint64_t m = game::modelOf(p);
    std::vector<metaped::PieceKey> keys;
    std::vector<Layer> keyed;
    for (const Layer& l : ls) {
        forgetLayer(m, l.item);  // first, so the half-second check doesn't take it off again
        if (l.keyed) keys.push_back(l.key), keyed.push_back(l);
    }
    saveLayers();
    if (!alive(p) || keys.empty()) return 0;
    std::vector<uint32_t> missing;
    const int on = wearKeys(p, keys, &missing);
    for (const Layer& l : keyed)
        if (std::find(missing.begin(), missing.end(), uint32_t(l.key.lo)) != missing.end())
            g_layersOff.push_back({m, l.item, l.cat, l.key, l.keyed});  // still off: kept, so it can be tried again
    if (!missing.empty()) saveLayers();
    util::log("wardrobe: body layers back on %s: %d of %zu (%zu can't go back on their own)", who.c_str(), on, ls.size(), ls.size() - keys.size());
    return on;
}
void layerToggle(const Layer l) {
    Ped p;
    if (!layersPed(&p)) return util::notify(i18n::tr("Body Layers: Jason and Lucia only").c_str());
    const std::string who = pedLabel(p), name = layerName(l.item, l.cat);
    // 0.13.1 (in game, 16 Dec: Lucia's face back on Sexyy Red's look after a load): a layer taken off a look from Wear
    // Their Look leaves its place empty, and the game fills the face from the lead's own record, so their own head came
    // back with it. Body Layers are for Jason's and Lucia's own body; on a look, the Wardrobe changes it.
    // Outfit & Body Manager 1.3.1: no limits (Nate): a layer comes off a look too. Undo puts it back.
    if (l.on && isPicked(l.item))  // 1.3.9: one put on from a list just comes off: there's nothing of theirs to keep off
        return void(jobs::post((i18n::tr("Taking off") + " " + name).c_str(), [p, who, l, name] { takeOffPed(p, who, l.item, l.cat, name); ui::refresh(); }));
    if (l.on) return void(jobs::post((i18n::tr("Taking off") + " " + name).c_str(), [p, who, l, name] { layerOff(p, who, l, name); }));
    jobs::post((i18n::tr("Putting back") + " " + name).c_str(), [p, who, l, name] {
        if (!alive(p)) return util::notify(i18n::tr("%s is gone").c_str(), who.c_str());
        if (!l.keyed) {
            forgetLayer(game::modelOf(p), l.item);
            saveLayers();
            util::notify(i18n::tr("%s: %s can't be put back on its own: Put Clothes Back or a respawn brings it back").c_str(), who.c_str(), name.c_str());
            return ui::refresh();
        }
        if (layersOn(p, who, {l})) util::notify(i18n::tr("%s: %s back on").c_str(), who.c_str(), name.c_str());
        else util::notify(i18n::tr("%s: the game didn't put %s back").c_str(), who.c_str(), name.c_str());
        ui::refresh();
    });
}

void buildLayersMenu() {
    loadLayers();
    g_layersMenu = ui::create("Body Layers", "wardrobe_layers");
    ui::get(g_layersMenu).remember = false;  // actions only: nothing to remember
    ui::get(g_layersMenu).rebuild = [](ui::Menu& m) {
        Ped p;
        if (!layersPed(&p)) {
            m.info("Body Layers", "Jason and Lucia only: play as one of them.", [] { return i18n::tr("unavailable"); }).na();
            return;
        }
        std::string why;
        if (!metaped::canWear(&why)) {
            m.info("Body Layers", why, [] { return i18n::tr("unavailable"); }).na();
            return;
        }
        m.info("Character", "Whose body: the character you control.", [] { return pedLabel(game::me()); });
        const std::vector<Layer> v = bodyLayers(p, &why);
        if (v.empty()) {
            m.info("Body Layers", why.empty() ? i18n::tr("No layers to list on this body.") : why, [] { return std::string("0"); });
            return;
        }
        int off = 0;
        m.section("Layers", "select one to take it off or put it back");
        for (const Layer& l : v) {
            off += !l.on;
            const std::string name = layerName(l.item, l.cat);
            const std::string desc = l.on ? util::fmt(i18n::tr("%s. Select to take it off; select again to put it back. Item 0x%08X.").c_str(),
                                                      metaped::name(l.cat).c_str(), l.item)
                                          : util::fmt(i18n::tr("Taken off by Outfit & Body Manager and kept off. Select to put it back. Item 0x%08X.").c_str(), l.item);
            m.action(name, desc, [l] { layerToggle(l); }).val([on = l.on] { return i18n::tr(on ? "On" : "Off"); });
        }
        m.section("Put back");
        if (off)
            m.action("Put All Back", "Every layer taken off here goes on again.", [] {
                Ped q;
                if (!layersPed(&q)) return util::notify(i18n::tr("Body Layers: Jason and Lucia only").c_str());
                const std::string who = pedLabel(q);
                jobs::post(i18n::tr("Putting back").c_str(), [q, who] {
                    std::string w;
                    std::vector<Layer> offNow;
                    for (const Layer& l : bodyLayers(q, &w))
                        if (!l.on) offNow.push_back(l);
                    const int on = layersOn(q, who, offNow);
                    util::notify(i18n::tr("%s: %d of %d layers back on").c_str(), who.c_str(), on, int(offNow.size()));
                    ui::refresh();
                });
            });
        m.info("Note", i18n::tr("Body layers that aren't clothing: body hair, brows, lashes, skin details. Unnamed "
               "ones show a number; try one to see. A removed layer stays off until you put it back."));
    };
}

// UI fiber: layers taken off stay off. A look read (a few pointer reads) each time; every piece is read only when the
// look has changed since the layers were last found off, and a removal only when a layer is really back.
void layersTick(double now) {
    if (g_layersOff.empty() || now < g_layersNext || jobs::busy() || session::on()) return;
    g_layersNext = now + kKeepEvery;
    const Ped me = game::me();
    if (!alive(me)) return;
    // 0.13.1: not while the lead wears a character's look (Wear Their Look). The layers are of the lead's own body, and the
    // look brings its own body, with those items in it: each put-back brought them back, taking them off made the game
    // dress the lead again and drop the look, and round it went every 3 s until Wear Their Look paused (ViceHook-1.log,
    // 0.12.1: "body layer ... back on, taken off again" after each "put back", then "paused"). They come off again once
    // the look does.
    if (wearlook::active()) { g_layersLook.clear(); return; }
    const uint64_t m = game::modelOf(me);
    if (std::none_of(g_layersOff.begin(), g_layersOff.end(), [m](const LayerOff& o) { return o.model == m; })) return;
    std::vector<metaped::Component> look;
    if (!metaped::look(me, &look, nullptr)) return;
    if (me == g_layersPed && !g_layersLook.empty() && !metaped::differs(g_layersLook, look)) return;  // nothing has changed
    std::vector<metaped::Worn> w;
    ++g_layersReads;
    if (!metaped::worn(me, &w, nullptr)) return;
    int removed = 0;
    for (const LayerOff& o : g_layersOff) {
        if (o.model != m || std::none_of(w.begin(), w.end(), [&o](const metaped::Worn& x) { return x.item == o.item; })) continue;
        if (now - g_layersWin > 60.0) g_layersWin = now, g_layersCount = 0;
        if (++g_layersCount > kLayersMaxPerMinute) {
            util::log("wardrobe: body layers: the game keeps putting them back, left on");
            util::notify(i18n::tr("Body Layers: the game keeps putting them back, so they're left on").c_str());
            g_layersOff.erase(std::remove_if(g_layersOff.begin(), g_layersOff.end(), [m](const LayerOff& x) { return x.model == m; }), g_layersOff.end());
            saveLayers();
            return ui::refresh();
        }
        std::string why;
        const bool done = metaped::removeItem(me, o.item, &why);
        removed += done;
        util::log("wardrobe: body layer %08X back on, %s", o.item, done ? "taken off again" : why.c_str());
    }
    // the look the layers are off in: a removal changes it, so the next check reads it once more and keeps that one
    g_layersPed = me;
    if (removed) g_layersLook.clear();
    else g_layersLook = look;
}

// Stay Undressed for NPCs, and dropping the state of peds that are gone: UI fiber, a few reads every half second.
// 0.13.1: Wearing Now keeps up with the ped. While one of its two pages is open, what the ped wears is read four times a
// second (a few reads of the game's component list) and the page is built again when it changed: a piece put on or taken
// off from anywhere (the Wardrobe, the game, another menu), a new ped or model, the ped dying or going.
void wearingWatch(double now) {
    static double next = 0;
    static uint64_t last = 0;
    static int lastMenu = -1;
    if (now < next || !ui::isOpen()) return;
    const int cur = ui::currentMenu();
    if (cur != g_wearingMenu && cur != g_liveWearing) { last = 0; lastMenu = -1; return; }
    next = now + 0.25;
    if (jobs::busy()) return;  // a change is on its way: read it when it has landed
    auto read = [cur]() {
        const Ped p = cur == g_wearingMenu ? storyPed() : liveTarget();
        uint64_t sig = 1469598103934665603ull;
        auto mix = [&sig](uint64_t v) { sig = (sig ^ v) * 1099511628211ull; };
        mix(p.a); mix(p.b);
        mix(game::exists(p) ? 1 : 0);
        mix(alive(p) ? 1 : 0);
        mix(game::modelOf(p));
        std::vector<metaped::Worn> w;
        if (game::exists(p) && metaped::worn(p, &w, nullptr))
            for (const metaped::Worn& x : w) { mix(x.item); mix(x.cat); mix(uint64_t(x.def)); }
        if (cur == g_wearingMenu)
            for (const Owned& o : g_c.items) if (o.worn) mix(o.item);
        return sig;
    };
    uint64_t sig = read();
    if (lastMenu == cur && last && sig != last) {
        ui::refresh();
        sig = read();  // the page's own reload() may have changed the wardrobe's list: that's the new baseline
    }
    last = sig;
    lastMenu = cur;
}

void liveTick(double now) {
    layersTick(now);
    wearingWatch(now);
    if (now >= g_pedsClean) {
        g_pedsClean = now + 2.0;
        for (auto it = g_peds.begin(); it != g_peds.end();)
            it = !game::exists(it->second.ped) || game::modelOf(it->second.ped) != it->second.model ? g_peds.erase(it) : std::next(it);
        pinsInUse(now);  // kits pinned for pieces no ped the engine dressed wears any more are let go
    }
    const Ped me = game::me();
    if (me != g_lastMe) {  // a model change while a wardrobe page is open: show the new ped
        g_lastMe = me;
        g_gPed = Ped{};
        if (ui::isOpen() && g_liveMode == Live::Self) ui::refresh();
    }
    if (jobs::busy()) return;
    for (auto& [h, st] : g_peds) {
        if (!st.keep || now < st.keepNext) continue;
        st.keepNext = now + kKeepEvery;
        if (!alive(st.ped)) { st.keep = false; if (h == pedKey(g_npc)) g_liveKeep = false; continue; }
        std::vector<uint32_t> cats;
        if (!metaped::read(st.ped, &cats, nullptr)) continue;
        const metaped::StripResult r = metaped::plan(cats, false);
        if (r.requested.empty()) continue;
        if (now - st.keepWin > 60.0) st.keepWin = now, st.keepCount = 0;
        if (++st.keepCount > kKeepMaxPerMinute) {
            st.keep = false;
            if (h == pedKey(g_npc)) g_liveKeep = false;
            util::notify(i18n::tr("Stay Undressed off for %s: the game keeps putting them back").c_str(), pedLabel(st.ped).c_str());
            continue;
        }
        std::string why;
        const bool done = metaped::remove(st.ped, r.requested, &why);
        util::log("wardrobe: stay undressed (%s): %zu back [%s], %s", pedLabel(st.ped).c_str(), r.requested.size(), metaped::list(r.requested).c_str(),
                  done ? "taken off" : why.c_str());
    }
}
// Jason's / Lucia's lists: a shop piece's row, on its own list's page and (1.4.1) in the search over all of them.
struct StoryOn {
    std::vector<std::pair<uint32_t, uint32_t>> live;  // on the live look, not in the wardrobe (0.10.0)
    // Outfit & Body Manager 1.1.4: "Wearing" is what's on the character right now, read off them once for the page.
    // Before, it was the game's wardrobe record (and the pieces the engine remembered putting on), which a swap, a
    // look or an outfit put on piece by piece leaves behind: a player saw "Wearing" on clothes and hair she didn't
    // have on. The record is the fallback only when the character can't be read.
    std::vector<metaped::Worn> now;
    Ped ped{};
    bool known = false;
};
StoryOn storyOn() {
    StoryOn s;
    s.live = storyLivePieces();
    s.ped = persPed();
    s.known = game::exists(s.ped) && metaped::worn(s.ped, &s.now, nullptr);
    return s;
}
bool storyOnLive(const CatItem& c, const StoryOn& s, uint32_t* cat = nullptr) {
    bool on = false;
    for (const auto& [it, ct] : s.live) if (it == c.id) { on = true; if (cat) *cat = ct; }
    return on && !(s.known && !wearsPiece(s.now, c.id));  // remembered, but not on them now
}
// 0: not listed, 1: listed, 2: listed and worn.
int storyListed(const CatItem& c, const StoryOn& s) {
    const Owned* o = owned(c.id);
    const bool onLive = storyOnLive(c, s);
    // A piece of the other gender is listed only with Both Genders on, unless it's on the character: what's
    // worn can always be found and taken off.
    if (!fits(c) && !onLive && !(o && o->worn)) return 0;
    if (!onLive && g_ownedOnly && !o) return 0;
    return onLive || (s.known ? wearsPiece(s.now, c.id) : (o && o->worn)) ? 2 : 1;
}
void storyRow(ui::Menu& m, const CatItem& c, const StoryOn& s) {
    const std::string l = label(c) + genderTag(c, g_allGenders || !fits(c));
    const uint32_t idv = c.id;
    uint32_t liveCat = 0;
    if (storyOnLive(c, s, &liveCat)) {
        m.action(l, util::fmt(i18n::tr("Put on by Outfit & Body Manager, not in the wardrobe (the game wouldn't add it). Select to take it off. Item 0x%08X.").c_str(), idv),
                 [idv, liveCat, l] { storyLiveOff(idv, liveCat, l, true); })
            .val([] { return i18n::tr("Wearing"); })
            .thing("clothing", util::fmt("%08X", idv));  // 1.2.0: its picture beside the menu
        return;
    }
    const bool worn = storyListed(c, s) == 2;
    const bool has = owned(c.id) != nullptr;
    m.action(l,
             util::fmt("%s. Item 0x%08X.%s", i18n::tr(worn ? "Wearing it now (select to take it off)" : has ? "Select to put it on"
                                                                                                            : "Not in the wardrobe yet: select to add it and put it on").c_str(),
                       idv, i18n::tr(c.gender == 1 ? " Men's." : c.gender == 2 ? " Women's." : "").c_str()) + flagNote(c),
             [idv, l, worn] { previewCommit(idv); setPiece(idv, l, !worn); })
        .val([worn, has] { return i18n::tr(worn ? "Wearing" : has ? "Owned" : "Add"); })
        .thing("clothing", util::fmt("%08X", idv));  // 1.2.0: its picture beside the menu
    g_rowItem.resize(m.items.size(), 0);
    if (!worn && fitsNot(s.ped, idv)) m.val(nullptr).na();  // 1.3.9 (Nate: "greying out those options instead of saying that")
    else if (!worn) g_rowItem.back() = idv;
}

// ---- 1.4.1: Search All Clothing -------------------------------------------------------------------------------------------
// Nate: "i think a search bar at top of clothing tab is a good feature we should add. also it would include the extras tab but
// it would have a like a tltle above it saying extra pieces - may not work". A row at the top of Clothing asks for the words;
// what they find is on a page of its own (so Clothing itself stays as it was, and Back is back to it): the shops' pieces
// first, the extra ones after them under that title, each with the list it's from. A row does what it does on its list.
bool g_findStory = true;           // Jason's / Lucia's Clothing, or the live pages'
constexpr size_t kFindFirst = 60;  // of each kind at first ("black" finds hundreds); Show More adds as many again
size_t g_findCap[2] = {kFindFirst, kFindFirst};
// The words looked for: each has to be in the piece's name, or start a word of its list's name ("black hoodies") or of its
// Extra Pieces group's ("police"). any: how the game may write it (gray, T-Shirt, Flip Flops, pants for trousers); one will do.
// one: a plural's singular, as a whole word (beanies: Beanie; bots: not Botanical).
struct FindWord { std::string typed; std::vector<std::string> any; std::string one; bool number = false; };
std::vector<FindWord> findWords(const std::string& text) {
    static const std::map<std::string, std::vector<const char*>> kAlso = {
        {"trousers", {"pants"}}, {"trouser", {"pants"}}, {"purse", {"bags"}}, {"handbag", {"bags"}}, {"handbags", {"bags"}}, {"jumper", {"sweater", "sweatshirt"}}, {"sweater", {"sweatshirt"}}, {"sweaters", {"sweater", "sweatshirt"}}, {"stockings", {"tights"}},
        {"tee", {"t-shirt"}}, {"tees", {"t-shirt"}}, {"tracksuit", {"track"}}, {"wellies", {"boots"}}, {"gown", {"dress"}}, {"specs", {"glasses"}}, {"panties", {"underwear"}},
        {"armour", {"armor"}}, {"pyjamas", {"pajama", "pyjama"}}, {"pajamas", {"pajama", "pyjama"}}, {"scarves", {"scarf"}}, {"puffer", {"padded"}}, {"flipflops", {"flip flop"}}};
    std::vector<FindWord> v;
    for (std::string w : util::split(util::lower(text), ' ')) {
        if (w.empty() || w.find_first_not_of("-'&.()") == std::string::npos) continue;
        FindWord f;
        f.typed = w;
        f.number = w.find_first_not_of("0123456789") == std::string::npos;
        if (w.rfind("grey", 0) == 0) w[2] = 'a';
        if (w.rfind("tshirt", 0) == 0) w.insert(1, "-");
        f.any = {w};
        if (w.find('-') != std::string::npos) std::replace(w.begin(), w.end(), '-', ' '), f.any.push_back(w);
        if (const auto also = kAlso.find(f.typed); also != kAlso.end()) f.any.insert(f.any.end(), also->second.begin(), also->second.end());
        v.push_back(std::move(f));
    }
    return v;
}
bool wordChar(char ch) { return isalnum(static_cast<unsigned char>(ch)) != 0; }
// 0: a word of `in` starts with w. 2: it's only inside one ("red" in Layered). 3: not there.
int findIn(const std::string& in, const std::string& w) {
    int best = 3;
    for (size_t at = in.find(w); at != std::string::npos; at = in.find(w, at + 1)) {
        if (!at || !wordChar(in[at - 1])) return 0;
        best = 2;
    }
    return best;
}
// The same for any way to write the word. A number is a whole one: in the name itself (0) or in the part in brackets (1), so
// "top 2" is Top 2 before Top 1 (style 2), and never Top 12.
int findIn(const std::string& in, const FindWord& w) {
    int best = 3;
    if (!w.number) {
        for (size_t k = 0; k < w.any.size() && best; ++k) best = std::min(best, findIn(in, w.any[k]));
        if (!best || w.one.empty()) return best;
    }
    const std::string& n = w.number ? w.typed : w.one;
    for (size_t at = in.find(n); at != std::string::npos && best; at = in.find(n, at + 1)) {
        if ((at && wordChar(in[at - 1])) || (at + n.size() < in.size() && wordChar(in[at + n.size()]))) continue;
        best = !w.number || in.rfind('(', at) == std::string::npos ? 0 : 1;
    }
    return best;
}
// The Extra Pieces groups a piece is in, as bits: the shops' pieces by kItems row, then the extra ones by kExtras row.
const std::vector<uint32_t>& groupBits() {
    static std::vector<uint32_t> v;
    if (!v.empty()) return v;
    v.assign(size_t(kItemCount + kExtraCount), 0);
    for (int i = 0; i < kThemeItemCount + int(namedItems().size()); ++i) {
        const ThemeItem& t = themeItemAt(i);
        const CatItem* c = t.extra ? nullptr : catalog(t.item);
        const ExtraItem* x = t.extra ? extra(t.item, t.pack) : nullptr;
        if (c || x) v[size_t(c ? c - kItems : kItemCount + (x - kExtras))] |= 1u << t.theme;
    }
    return v;
}
constexpr uint32_t kCostumeBit = 1u << 3;  // kThemes' Costumes
std::string extraList(int g, bool male) {
    return g == -3 ? i18n::tr("Phone Cases") : g == -2 ? i18n::tr("Story Outfit Pieces") : g == -1 ? i18n::tr("Unsorted Kit Pieces") : catTitle(g, male);
}
// The rows found, best first: every word starting one of the name's, then the list's, then inside one; in list order each.
struct Found { std::vector<int> shop, extras; };  // kItems rows, kExtras rows
Found findAll(std::vector<FindWord> words, bool male, const std::function<bool(int)>& listed, const ExtraLists& lists) {
    std::vector<int> groups;                    // the extra rows' lists, as Extra Pieces orders them but the unsorted ones last
    for (const auto& [g, rows] : lists.rows) if (g >= 0) groups.push_back(g);
    for (int g : {-2, -1, -3}) if (lists.rows.count(g)) groups.push_back(g);
    std::vector<std::map<int, bool>> inList(words.size());
    std::vector<uint32_t> inGroup(words.size(), 0);
    for (size_t k = 0; k < words.size(); ++k) {
        for (int g = -3; g < kCatCount; ++g)
            inList[k][g] = !words[k].number && !findIn(util::lower((g >= 0 ? std::string(kCats[g].name) + " " : std::string()) + extraList(g, male)), words[k]);
        for (int t = 0; t < kThemeCount + kNamedCount && !words[k].number; ++t)
            if (!findIn(util::lower(i18n::tr(themeTitle(t))), words[k])) inGroup[k] |= 1u << t;
        // a plural that isn't a list's or group's name finds the singular (beanies), and one that is doesn't (shorts: not Short Sleeve)
        const std::string w = words[k].any[0];
        const bool kind = inGroup[k] || std::any_of(inList[k].begin(), inList[k].end(), [](const auto& x) { return x.second; });
        if (!kind && w.size() > 3 && w.back() == 's' && w[w.size() - 2] != 's') words[k].one = w.substr(0, w.size() - 1);
    }
    auto rank = [&](const std::string& name, int list, uint32_t bits) {
        int r = 0;
        for (size_t k = 0; k < words.size() && r < 3; ++k) {
            int at = findIn(name, words[k]);
            if (at && (inList[k][list] || (bits & inGroup[k]))) at = 1;
            r = std::max(r, at);
        }
        return r;
    };
    std::vector<int> shop[3], extras[3];
    for (int i = 0; i < kItemCount; ++i) {
        if (kCats[kItems[i].cat].group != 0 || isBody(kItems[i].id)) continue;
        const int r = rank(cname(i), kItems[i].cat, groupBits()[size_t(i)]);
        if (r < 3 && listed(i)) shop[r].push_back(i);
    }
    for (int g : groups)
        for (int i : lists.rows.at(g)) {
            const int r = rank(xname(i, true), g, groupBits()[size_t(kItemCount + i)]);
            if (r < 3) extras[r].push_back(i);
        }
    Found f;
    for (int r = 0; r < 3; ++r) f.shop.insert(f.shop.end(), shop[r].begin(), shop[r].end()), f.extras.insert(f.extras.end(), extras[r].begin(), extras[r].end());
    return f;
}
// ---- A word that's in no name: the nearest one that is ("leapord"). Every word of the names, and how many names have it.
const std::map<std::string, int>& nameWords() {
    static std::map<std::string, int> v;
    if (!v.empty()) return v;
    auto add = [](const std::string& n) {
        std::string w;
        for (size_t i = 0; i <= n.size(); ++i) {
            if (i < n.size() && n[i] >= 'a' && n[i] <= 'z') { w += n[i]; continue; }
            if (w.size() > 2) ++v[w];
            w.clear();
        }
    };
    for (int i = 0; i < kItemCount; ++i) if (kCats[kItems[i].cat].group == 0) add(cname(i));
    for (int i = 0; i < kExtraCount; ++i) if (kExtras[i].kind != kExtraPerson && !plainShape(kExtras[i])) add(xname(i, true));
    for (int c = 0; c < kCatCount; ++c)
        if (kCats[c].group == 0) add(util::lower(std::string(kCats[c].name) + " " + kCats[c].male + " " + kCats[c].female));
    for (int t = 0; t < kThemeCount + kNamedCount; ++t) add(util::lower(themeTitle(t)));
    return v;
}
// Letters to change, add, drop or swap with the next one to get from a to b; more than `most`: most + 1.
int lettersOff(const std::string& a, const std::string& b, int most) {
    if (std::abs(int(a.size()) - int(b.size())) > most) return most + 1;
    std::vector<int> before, last(b.size() + 1), now(b.size() + 1);
    for (size_t j = 0; j <= b.size(); ++j) last[j] = int(j);
    for (size_t i = 1; i <= a.size(); ++i) {
        now[0] = int(i);
        for (size_t j = 1; j <= b.size(); ++j) {
            now[j] = std::min({last[j] + 1, now[j - 1] + 1, last[j - 1] + (a[i - 1] != b[j - 1])});
            if (i > 1 && j > 1 && a[i - 1] == b[j - 2] && a[i - 2] == b[j - 1]) now[j] = std::min(now[j], before[j - 2] + 1);
        }
        before = last, last = now;
    }
    return std::min(last[b.size()], most + 1);
}
// The text with each such word put right; empty when there's none, or nothing near. half: a word may still be being typed.
std::string findNearest(const std::vector<FindWord>& words, bool half) {
    std::string out;
    bool changed = false;
    for (const FindWord& w : words) {
        std::string use = w.typed;
        const auto& all = nameWords();
        bool known = w.number || w.any.size() > 1 || w.typed.find_first_not_of("abcdefghijklmnopqrstuvwxyz") != std::string::npos;
        for (auto it = all.begin(); it != all.end() && !known; ++it) known = it->first.find(w.any[0]) != std::string::npos;
        if (!known && w.typed.size() > (half ? 4u : 3u)) {
            const int most = w.typed.size() > 5 ? 2 : 1;
            int best = 2 * most + 1, many = 0;
            for (const auto& [n, count] : all) {
                const int off = 2 * lettersOff(w.typed, n, most) + (n[0] != w.typed[0]);  // the first letter is seldom the wrong one
                if (off < best || (off == best && many && count > many)) best = off, many = count, use = n;
            }
            if (!many) return "";
            changed = true;
        } else if (!known) return "";
        out += (out.empty() ? "" : " ") + use;
    }
    return changed ? out : std::string();
}

std::string g_findShown;                 // what's looked for instead of the words typed (findNearest), or empty
std::vector<std::string> g_findRecent;   // the last searches that found something, the newest first
constexpr size_t kFindRecent = 6;
size_t g_findTotal = 0;                  // pieces on the page's search, with the ones not shown
// The words typed so far: the page is made again for them, on the first piece found.
void findText(const std::string& text) {
    if (ui::currentMenu() != g_findMenu) return;
    g_findCap[0] = g_findCap[1] = kFindFirst;
    ui::get(g_findMenu).filter = text;
    ui::refresh();
    const std::vector<ui::Item>& rows = ui::get(g_findMenu).items;
    int first = 0;
    if (g_findTotal)
        while (first + 1 < int(rows.size()) && (first == 0 || rows[size_t(first)].section.empty())) ++first;
    ui::select(first);
}
// Typing is over (Enter, Esc, the pad's Done or B): the results stay, or with nothing typed it's back to Clothing.
void findOver() {
    if (ui::currentMenu() != g_findMenu) return;
    const std::string text = util::trim(ui::get(g_findMenu).filter);
    if (findWords(text).empty()) return ui::pop();
    findText(text);  // (a word typed to its end may be put right now)
    if (!g_findTotal) return;
    const std::string keep = g_findShown.empty() ? text : g_findShown;
    g_findRecent.erase(std::remove(g_findRecent.begin(), g_findRecent.end(), keep), g_findRecent.end());
    g_findRecent.insert(g_findRecent.begin(), keep);
    if (g_findRecent.size() > kFindRecent) g_findRecent.resize(kFindRecent);
}
void findType() { ui::textInputLive(ui::get(g_findMenu).filter, findText, findOver, findOver); }
void findRow(ui::Menu& m, bool story) {
    m.action("Search All Clothing", "Find a piece by its name, color or kind, in every list here and in Extra Pieces. It finds as you type.", [story] {
         g_findStory = story;
         ui::get(g_findMenu).filter.clear();
         ui::push(g_findMenu);
         findType();
     })
        .markNew("1.4.1");
}
// "T-Shirts, Tanks & Crop Tops" beside a row: "T-Shirts" (the whole name is in the row's words below).
std::string listShort(const std::string& l) { return l.substr(0, std::min(l.find(", "), l.find(" & "))); }
void fromList(ui::Menu& m, const std::string& list, bool worn) {
    ui::Item& it = m.items.back();
    it.desc = list + ". " + it.desc;
    const std::string v = worn ? i18n::tr("Wearing") : listShort(list);
    it.value = [v] { return v; };
}
void findRows(ui::Menu& m) {
    const bool story = g_extraStory = g_findStory;
    if (story) reload();
    const Body body = story ? Body{} : liveBody();
    const bool male = story ? g_male == 1 : body.male, both = story ? g_allGenders : g_liveAllGenders;
    const StoryOn now = story ? storyOn() : StoryOn{};
    const Ped p = story ? now.ped : liveTarget();
    const std::vector<metaped::Worn> on = alive(p) ? everyPiece(p) : std::vector<metaped::Worn>{};
    g_rowItem.clear(), g_rowPack.clear();
    g_findShown.clear();
    g_findTotal = 0;
    const std::vector<FindWord> words = findWords(m.filter);
    if (words.empty()) {
        m.action("Type a Search", "A name, a color or a kind of clothing, or several words: black leather jacket.", findType);
        if (!g_findRecent.empty()) m.section("Recent searches");
        for (const std::string& r : g_findRecent) m.action(r, "Search for this again.", [r] { findText(r), findOver(); });
        g_rowItem.resize(m.items.size(), 0), g_rowPack.resize(m.items.size(), 0);
        return;
    }
    const ExtraLists& lists = extraLists(story, male, both, story ? g_storyKey : body.key);
    auto listed = [&](int i) { return story ? storyListed(kItems[i], now) != 0 : fitsBody(i, body); };
    Found found = findAll(words, male, listed, lists);
    if (found.shop.empty() && found.extras.empty()) {
        g_findShown = findNearest(words, ui::textInputLiveActive());
        if (!g_findShown.empty()) found = findAll(findWords(g_findShown), male, listed, lists);
        if (found.shop.empty() && found.extras.empty()) g_findShown.clear();
    }
    g_findTotal = found.shop.size() + found.extras.size();
    if (g_findShown.empty()) m.section("Look through them");
    else m.section(util::fmt(i18n::tr("Showing \"%s\"").c_str(), g_findShown.c_str()), util::fmt(i18n::tr("nothing matches \"%s\"").c_str(), util::trim(m.filter).c_str()));
    m.action("Search Again", "Extra pieces have numbers for names (Fur Jacket 4), so look for those by kind, not by color.", findType);
    m.action("Clear Search", "Back to the Clothing page.", [] { ui::pop(); });
    if (story)
        m.toggle("Preview While Browsing", &g_preview, "Rest on a piece for a moment and it goes on the character, and the camera "
                 "turns to show it from the front: move on and it comes off, leave the list and what they wore is back. "
                 "Select a piece to keep it. Extra pieces take a moment longer, and costumes aren't previewed.");
    auto note = [](size_t n, size_t cap) { return n > cap ? util::fmt(i18n::tr("%zu found, the first %zu shown").c_str(), n, cap) : util::fmt(i18n::tr("%zu found").c_str(), n); };
    auto more = [&m](size_t n, int k) {
        if (n <= g_findCap[k]) return;
        m.action("Show More", "Or search again with one word more (black jacket) to find fewer.", [k] { g_findCap[k] += kFindFirst; ui::refresh(); })
            .val([left = n - g_findCap[k]] { return util::fmt(i18n::tr("%zu left").c_str(), left); });
    };
    if (found.shop.empty() && found.extras.empty()) {
        m.section("Nothing found");
        m.info("Try one word", story && g_ownedOnly ? "Wardrobe Items Only is on (Wardrobe page), so only what's in the wardrobe is searched, and the extra pieces."
                                                    : words.size() > 1 ? "No piece has all of those words. Hair, makeup and tattoos are under Hair & Body."
                                                    : "Such as a color or a kind of clothing: black, denim, jacket. Hair, makeup and tattoos are under Hair & Body.");
    }
    if (!found.shop.empty()) m.section("Clothing", note(found.shop.size(), g_findCap[0]));
    for (size_t k = 0; k < std::min(found.shop.size(), g_findCap[0]); ++k) {
        const CatItem& c = kItems[found.shop[k]];
        const bool worn = story ? storyListed(c, now) == 2 : wearsPiece(on, c.id);
        if (story) storyRow(m, c, now);
        else liveRow(m, c, p, worn);
        fromList(m, catTitle(c.cat, male), worn);
    }
    more(found.shop.size(), 0);
    if (!found.extras.empty()) m.section("Extra pieces - may not work", note(found.extras.size(), g_findCap[1]));
    const std::string put = i18n::tr("Select to put it on. Item 0x%08X, pack 0x%08X."), off = i18n::tr("Wearing it now (select to take it off). Item 0x%08X.");
    for (size_t k = 0; k < std::min(found.extras.size(), g_findCap[1]); ++k) {
        const int i = found.extras[k];
        const ExtraItem& x = kExtras[i];
        const std::string l = xrow(i, both);
        const uint32_t id = x.item, pack = x.pack;
        const bool phone = x.kind == kExtraPhone;
        uint32_t cat = 0;
        bool worn = false;
        for (const metaped::Worn& w : on) if (!phone && w.item == id) worn = true, cat = w.cat;
        m.action(l, worn ? util::fmt(off.c_str(), id) : util::fmt(put.c_str(), id, pack ? pack : 0x44E21C90u), [=] {
            if (phone) return phoneCase(id, l);
            if (story) previewCommit(id);
            if (worn && story) return wearingOff(id, cat, l, 1);  // as on Wearing Now
            if (worn) return liveOff(id, cat, l);
            g_extraStory = story;
            wearExtra(id, pack, l);
        });
        fromList(m, extraList(phone ? -3 : x.kind == kExtraStory ? -2 : x.cat, male), worn);
        if (!story || phone || worn || (groupBits()[size_t(kItemCount + i)] & kCostumeBit)) continue;
        // these are only numbered, so seeing one is the way to know it. A costume is a set with a head: not for a moment only
        g_rowItem.resize(m.items.size(), 0), g_rowPack.resize(m.items.size(), 0);
        g_rowItem.back() = id, g_rowPack.back() = pack;
    }
    more(found.extras.size(), 1);
    g_rowItem.resize(m.items.size(), 0), g_rowPack.resize(m.items.size(), 0);
}
}  // namespace

int g_rootMenu = -1;
int menuId() { return g_rootMenu; }
int buildMenu() {
    int id = ui::create("Wardrobe", "wardrobe");
    g_rootMenu = id;
    int clothing = ui::create("Clothing", "wardrobe_clothing");
    int body = ui::create("Hair & Body", "wardrobe_body");
    g_catMenu = ui::create("Category", "wardrobe_category");
    g_wearingMenu = ui::create("Wearing Now", "wardrobe_wearing");
    g_outfitsMenu = ui::create("Outfits", "wardrobe_outfits");
    g_storySave = ui::create("Save Current As", "wardrobe_outfits_save");
    g_storyDelete = ui::create("Delete an Outfit", "wardrobe_outfits_delete");
    buildLiveMenus();
    buildLayersMenu();  // 0.12.1, Syarx's #66
    const int shape = bodyshape::buildMenu();  // 0.10.0: Jason's and Lucia's body, face, fit and bounce

    const int failsafeM = failsafe::buildMenu();  // 0.12.0: Restore Character (Failsafe), also in Model Changer
    (void)shape, (void)failsafeM;  // made here (their pages), linked from the home page
    ui::get(id).rebuild = [clothing, body](ui::Menu& m) {
        // A model you became in Model Changer has no wardrobe: the same page, on its live look (0.10.0).
        const Ped me = game::me();
        if (game::exists(me) && (game::basePed() != me || session::ownPed())) {  // you became another ped (Model Changer), or (1.4.1) ZexM's
            g_liveMode = Live::Self;
            g_lastMe = me;
            liveRows(m);
            return;
        }
        g_liveMode = Live::Self;  // back from Character Looks (Live::Story): the live pages never keep aiming at the story ped
        reload();
        if (g_cOk) rememberOriginal();
        header(m);
        static const std::vector<std::string> kWho = {"Automatic", "Jason", "Lucia"};
        m.list("Character", &g_who, kWho, "Whose wardrobe: automatic is the story character you are (or were before a model change).",
               [] { ui::refresh(); })
            .val([] { return whoLabel(); })
            .noSave();
        m.link("Wearing Now", g_wearingMenu, i18n::tr("Everything the character has on, and what you took off there or with Take Off Everything "
                                                      "(Off). Select a piece to take it off, or an Off one to put it back on."))
            .val([] {
                static double at = 0;
                static size_t n = 0;
                if (util::now() - at > 0.5) at = util::now(), n = wearingOnCount(storyPed());  // what's on them, twice a second at most
                return util::fmt("%zu", n);
            });
        m.action(i18n::tr("Take Off Everything"), i18n::tr("Takes every clothing piece and accessory off the "
                 "character you control, underwear included. The wardrobe isn't changed: Put Clothes Back dresses "
                 "them again."), [] { takeAll(); });
        m.toggle(i18n::tr("Stay Undressed"), &g_keep, i18n::tr("Keeps whoever you control undressed: clothes the "
                 "game puts back come off within half a second. Turns off when you put something on."), [] { keepToggled(); }).exp()
            .noSave();  // never undresses anyone by itself at a game start (Remember Options)
        m.action(i18n::tr("Put Clothes Back"), i18n::tr("Jason or Lucia: after Take Off Everything, back in exactly what they wore "
                 "then, after a restart too; otherwise dressed in what their wardrobe says. Another model: pick it again in Model Changer."),
                 [] { putBack(); });
        m.link("Clothing", clothing, "Every top, jacket, pants, shoes, hat, glasses, jewellery... Select any piece "
                                     "to put it on, owned or not.");
        m.link("Hair & Body", body, "Hairstyles, hair colour, facial hair, makeup, nails, tattoos, piercings, grills. Select any one to put it on.");
        m.link("Body Layers", g_layersMenu, "Body layers that aren't clothing (body hair, brows, lashes, skin "
               "details): select one to take it off, again to put it back.")
            .markNew("0.12.1");
        // #40: the mission and cutscene outfits the game keeps as looks of Jason's and Lucia's own models (until 0.11.0
        // this page was only reachable as a model from Model Changer, which breaks the story; here it's the real one).
        m.link("Character Looks", g_liveLooks, i18n::tr("Every look for the character's own model, mission and "
               "cutscene looks included. Put Clothes Back or any wardrobe change returns to the wardrobe."),
               [] { g_liveMode = Live::Story; })
            .val([] {
                static double at = 0;
                static int n = -1;
                if (util::now() - at > 1.0) at = util::now(), n = alive(persPed()) ? looks::count(persPed()) : -1;  // once a second at most
                return n < 0 ? std::string("-") : util::fmt("%d", n);
            })
            .markNew("0.11.0");
        // Outfit & Body Manager (vendored change, 1.1.0): Body Shape and Restore Character are on the home page, and the
        // Wardrobe's own Outfits slots are gone (My Outfits is the one outfits list; the slots moved into it once).
        m.action("Restore Story Outfit", "Put back the mission outfit that was on before the first wardrobe change (the prison jumpsuit, for example).",
                 [] { restoreStoryOutfit(); });
        m.toggle("Wardrobe Items Only", &g_ownedOnly, "On: list what the character owns. Off: the whole catalog. Selecting a piece adds it if needed, then puts it on or takes it off.",
                 [] {});
        m.toggle("Both Genders", &g_allGenders, "Also list the other gender's pieces (they may not fit). Each tagged "
                 "piece then shows (Men's) or (Women's).", [] { ui::refresh(); });
    };
    ui::get(clothing).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        findRow(m, true);  // 1.4.1
        const size_t from = m.items.size();
        addCategories(m, 0);
        m.link("Extra Pieces", g_extraMenu, i18n::tr("Pieces outside the clothing catalog: NPC gear, uniforms, "
               "costumes, story outfit pieces and phone cases (those go on the phone)."), [] { g_extraStory = true; })
            .markNew("0.12.0");  // 0.12.0: the NPC gear, novelty masks, costumes and the groups are in it
        groupCategories(m, 0, from);
        // Outfit & Body Manager (vendored change): the engine's "Wear by Hash" link (its Spawn by Hash page) left out.
    };
    ui::get(body).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        const size_t from = m.items.size();
        addCategories(m, 1);
        peopleLinks(m, {"Hair Color", "Eyebrows", "Lashes"}, true);  // 1.3.9: no list of the Wardrobe's own to put these on
        hairPickerRows(m);  // 1.3.2
        haircolour::rows(m);  // 1.3.2: any colour the game has, on any hair
        groupCategories(m, 1, from);
    };

    ui::get(g_catMenu).rebuild = [](ui::Menu& m) {
        if (g_cat < 0 || g_cat >= kCatCount) return;
        reload();
        m.title = catTitle(g_cat, g_male == 1);
        m.section("Look through them");
        m.toggle("Preview While Browsing", &g_preview, "Rest on a piece for a moment and it goes on the character, and the camera "
                 "turns to show it from the front: move on and it comes off, leave the list and what they wore is back. "
                 "Select a piece to keep it.");
        m.action(util::fmt("Search in %s", i18n::tr(m.title).c_str()), "Filter by name or colour.", [] { search(ui::currentMenu()); });
        if (!m.filter.empty()) m.action("Clear Search", "Show the whole category.", [] { ui::get(ui::currentMenu()).filter.clear(); ui::refresh(); });
        if (std::string(kCats[g_cat].name) != "Eyebrows") peopleLink(m, g_cat, true);  // 1.3.9
        const std::string f = util::lower(m.filter);
        const std::string catName = kCats[g_cat].name;
        g_fitTodo.clear();
        g_rowItem.clear();
        m.section(m.title, "select one to put it on");
        const StoryOn now = storyOn();
        for (int i = 0; i < kItemCount; ++i) {
            const CatItem& c = kItems[i];
            if (std::string(kCats[c.cat].name) != catName || kCats[c.cat].group != kCats[g_cat].group || isBody(c.id)) continue;
            const int st = storyListed(c, now);
            if (!st || (!f.empty() && util::lower(label(c) + genderTag(c, g_allGenders || !fits(c))).find(f) == std::string::npos)) continue;
            storyRow(m, c, now);
            if (st == 1 && kCats[c.cat].group == 1) g_fitTodo.push_back(c.id);
        }
        g_rowItem.resize(m.items.size(), 0);
    };

    ui::get(g_wearingMenu).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        int body = 0;
        const Ped sp = storyPed();
        const std::vector<WearRow> rows = storyWearing(sp, &body);  // 0.13.1: read from the character, not only the wardrobe
        // 0.14.0 (#83): one list in name order, what's on and what was taken off here or by Take Off Everything (Off), so a
        // piece switched either way stays on its row with the cursor on it; the pieces that can't come off go last. What's
        // on is read from the character: after Take Off Everything the wardrobe still says its clothes are worn, and they
        // were listed as on (0.13.1); a wardrobe piece of clothing that isn't on them is listed Off.
        struct Line { std::string label; int row; metaped::Worn off; };  // row: index in rows, -1 for an Off row
        std::vector<Line> lines;
        const int lead = wearlook::active() ? 0 : leadIndex(whoName());
        std::vector<uint32_t> on;  // the items on the character now
        const bool seen = itemsOnNow(sp, &on) && !on.empty(), read = lead && seen;
        auto isOn = [&on](uint32_t it) { return std::find(on.begin(), on.end(), it) != on.end(); };
        std::vector<uint32_t> listed;  // the Off rows' items
        auto addOff = [&](const metaped::Worn& x) {
            if (isOn(x.item) || std::find(listed.begin(), listed.end(), x.item) != listed.end()) return;
            listed.push_back(x.item);
            lines.push_back({pieceName(x.item, x.cat), -1, x});
        };
        Dressing* d = read ? &dressing(lead) : nullptr;
        for (size_t i = 0; i < rows.size(); ++i) {
            const WearRow& r = rows[i];
            if (r.kind == 0 && !catalog(r.item)) continue;
            // 1.4.2 (Nate: a tattoo "shows in our menu but not on her body"): the game's wardrobe can list a piece that isn't on them.
            // Over somebody's look only what's on them is listed
            if (r.kind == 0 && seen && wearlook::active() && !showsOn(on, r.item)) continue;
            if (d && r.kind == 0 && isClothing(r.item) && !isOn(r.item)) {  // in the wardrobe, not on them: Off
                metaped::Worn w{};
                w.item = r.item, w.keyAt = -1;
                for (const metaped::Worn& x : d->set) if (x.item == r.item) w = x;
                addOff(w);
                continue;
            }
            lines.push_back({pieceName(r.item, r.cat), int(i), {}});
        }
        size_t onCount = 0;
        for (const Line& ln : lines) onCount += ln.row >= 0;
        const std::string count = util::fmt("%zu", onCount);
        m.section("Who");
        m.info("Character", "Whose clothes these are. This page keeps up with them: anything put on or taken off, "
               "in the Wardrobe or by the game, shows within a second.", [] { return whoLabel(); });
        m.info("Wearing", "Every piece they have on, their own clothes, accessories and hair included.", [count] { return count; });
        if (d) {
            // back on, however it went on: not Off any more; every piece Take Off Everything took off back on: forgotten
            const size_t was = d->off.size();
            d->off.erase(std::remove_if(d->off.begin(), d->off.end(), [&](const metaped::Worn& x) { return isOn(x.item); }), d->off.end());
            bool changed = d->off.size() != was;
            const std::vector<metaped::Worn> missing = setMissing(sp, *d, on);
            if (!d->set.empty() && missing.empty()) d->undressed.clear(), d->set.clear(), changed = true;
            if (changed) saveDressing(lead);
            for (const metaped::Worn& x : d->off) addOff(x);
            for (const metaped::Worn& x : missing) addOff(x);
        }
        std::stable_sort(lines.begin(), lines.end(), [&rows](const Line& a, const Line& b) {
            const bool fixedA = a.row >= 0 && rows[a.row].kind == 3, fixedB = b.row >= 0 && rows[b.row].kind == 3;
            if (fixedA != fixedB) return fixedB;
            const std::string la = util::lower(a.label), lb = util::lower(b.label);
            return la != lb ? la < lb : (a.row >= 0 ? rows[a.row].item : a.off.item) < (b.row >= 0 ? rows[b.row].item : b.off.item);
        });
        m.section("What they have on", "select one to take it off");
        if (lines.empty()) m.info("Wearing Now", "Nothing that comes off.", [] { return std::string("0"); });
        for (const Line& ln : lines) {
            if (ln.row < 0) {
                const metaped::Worn w = ln.off;
                const std::string l = ln.label;
                m.action(l, util::fmt(i18n::tr("Taken off here or by Take Off Everything. Select to put it back on. Item 0x%08X.").c_str(), w.item),
                         [w, l] { wearingOn(w, l); })
                    .val([] { return i18n::tr("Off"); });
                continue;
            }
            const WearRow& r = rows[ln.row];
            const uint32_t item = r.item, cat = r.cat;
            if (r.kind == 0) {
                const CatItem* c = catalog(item);
                const std::string l = ln.label;
                m.action(l, util::fmt("%s. Select to take it off. Item 0x%08X.", catTitle(c->cat, g_male == 1).c_str(), item), [item, l] { wearingOff(item, 0, l, 0); })
                    .val([c] { return catTitle(c->cat, g_male == 1); });
            } else if (r.kind == 3) {
                // 1.3.9 (Hanna): a piece in a place the game also puts catalogue tattoos, makeup, brows or nails can be
                // tried off, as in Director > Wearing Now; it shows as Off after, and selecting it puts it back
                const std::string l = pieceName(item, cat);
                const char* kw = kindWord(catKind(cat));
                const places::Place* pl = places::find(cat);
                m.action(l, util::fmt(i18n::tr("%s from the look or person they have. Select to try taking it off: the game keeps some on, and a piece "
                                               "that turns out to be part of the skin goes straight back on. Undo or the Off row puts it back. Item 0x%08X.").c_str(),
                                      kw ? i18n::tr(kw).c_str() : pl ? i18n::tr(pl->kind == places::Kind::Skin ? "A skin detail" : "A piece").c_str()
                                                                                        : i18n::tr("A tattoo, skin detail or the like").c_str(), item),
                         [item, cat, l] { wearingOff(item, cat, l, 1); })
                    .val([] { return i18n::tr("Try Off"); });

            } else {
                const std::string l = ln.label;  // a catalog piece or an extra piece (0.11.0)
                m.action(l, util::fmt(i18n::tr(r.kind == 1 ? "Put on by Outfit & Body Manager, not in the wardrobe (the game wouldn't add it). Select to take it off. Item 0x%08X."
                                                           : "On them now (their own, a look's, or put on by the game). Select to take it off. Item 0x%08X.").c_str(), item),
                         [item, cat, l] { wearingOff(item, cat, l, 1); })
                    .val([k = r.kind] { return i18n::tr(k == 1 ? "Put On" : "Own"); });
            }
        }
        if (body > 0)
            m.info("Body", "The person itself: head, eyes, teeth, skin and body layers. They aren't pieces, so they are never listed or taken off.",
                   [body] { return util::fmt(i18n::tr("%d parts").c_str(), body); });
    };

    // Jason's / Lucia's outfits, then the saved outfits of every other model (you become that model in it), on one short
    // page: saving is on its own page. (0.10.0: the other models' outfits were listed below ten rows, under the save rows,
    // where nobody saw them.)
    ui::get(g_outfitsMenu).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        util::Ini ini;
        ini.load(outfitsPath());
        if (migrateOutfits(ini)) saveOutfits(ini);
        const std::string who = whoMale() ? "jason" : "lucia";
        const std::string orig = ini.get(who + "_original");
        m.action("Original Outfit", "What the character wore when you first opened the Wardrobe.", [orig] {
            if (orig.empty()) return util::notify("No original outfit saved yet");
            applyList(orig, i18n::tr("the original outfit"));
        });
        // The saved ones only (15 slots and more would push everything else off the page): every slot, the empty ones
        // too, is on Save Current As....
        const int mine = slotCount(ini, who);
        int saved = 0;
        for (int s = 1; s <= mine; ++s) {
            const std::string key = util::fmt("%s_%d", who.c_str(), s), cur = ini.get(key);
            if (cur.empty()) continue;
            ++saved;
            m.action(util::fmt("Wear Outfit %d", s), "Change into this saved outfit.", [cur, s] { applyList(cur, util::fmt("outfit %d", s)); })
                .val([cur] { return i18n::tr(storyHasExact(cur) ? "saved 1:1" : "saved"); });
        }
        if (!saved)
            m.info("No Saved Outfits", "Save what the character wears with Save Current As... below: every piece, 1:1.",
                   [mine] { return util::fmt("0 / %d", mine); });
        for (int n = 1, slots = slotCount(ini, "slots"); n <= slots; ++n) {
            const Slot sl = readSlot(ini, n);
            if (sl.empty()) continue;
            const uint64_t model = sl.model;
            const Outfit o = sl.o;
            const std::string label = slotWho(sl), what = util::fmt(i18n::tr("outfit %d").c_str(), n);
            m.action(util::fmt(i18n::tr("%s: Outfit %d").c_str(), label.c_str(), n),
                     slotSummary(sl) + ". " + util::fmt(i18n::tr("You become %s, in this outfit.").c_str(), label.c_str()), [model, o, what, label] {
                         std::string why;
                         if (!metaped::canWear(&why)) return util::notify(i18n::tr("Clothing for peds: %s").c_str(), i18n::tr(why).c_str());
                         keepOff("you changed into an outfit");
                         jobs::post((i18n::tr("Changing model to") + " " + label).c_str(), [model, o, what] { becomeIn(model, o, what); });
                     })
                .exp();
        }
        m.link("Save Current As...", g_storySave, i18n::tr("Save what the character wears, every piece exact (a worn "
                                                           "look too), in one of their outfit slots."));
        m.link("Delete an Outfit...", g_storyDelete, i18n::tr("Empty one of the character's outfit slots."));
        addSlotsRow(m, who);
    };
    ui::get(g_storySave).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        util::Ini ini;
        ini.load(outfitsPath());
        const std::string who = whoMale() ? "jason" : "lucia";
        const int mine = slotCount(ini, who);
        for (int s = 1; s <= mine; ++s) {
            const std::string key = util::fmt("%s_%d", who.c_str(), s), cur = ini.get(key);
            m.action(util::fmt("Save Current As Outfit %d", s), "Remember everything the character is wearing now.", [key, s] {
                if (!reload()) return util::notify("Wardrobe unavailable");
                const std::string list = storySaveList();
                util::Ini in2;
                in2.load(outfitsPath());
                in2.set(key, list);
                saveOutfits(in2);
                util::log("wardrobe: %s saved as outfit %d: %s", whoName(), s, list.c_str());
                util::notify("Saved outfit %d", s);
                ui::refresh();
            }).val([cur] { return i18n::tr(cur.empty() ? "empty" : storyHasExact(cur) ? "saved 1:1" : "saved"); });
        }
        addSlotsRow(m, who);
    };
    ui::get(g_storyDelete).rebuild = [](ui::Menu& m) {
        reload();
        header(m);
        util::Ini ini;
        ini.load(outfitsPath());
        const std::string who = whoMale() ? "jason" : "lucia";
        int listed = 0;
        for (int s = 1, mine = slotCount(ini, who); s <= mine; ++s) {
            const std::string key = util::fmt("%s_%d", who.c_str(), s);
            if (ini.get(key).empty()) continue;
            ++listed;
            m.action(util::fmt(i18n::tr("Delete Outfit %d").c_str(), s), i18n::tr("Empty this slot."), [key, s] {
                util::Ini in2;
                in2.load(outfitsPath());
                in2.set(key, "");
                saveOutfits(in2);
                util::notify(i18n::tr("Outfit %d deleted").c_str(), s);
                ui::refresh();
            });
        }
        if (!listed) m.info("Outfits", "No saved outfits.", [] { return std::string("0"); });
    };
    return id;
}

// Stay Undressed: UI fiber, no waiting. A look is a few pointer reads under SEH; a removal is only made when clothes are
// really on the character, and never while a wardrobe job is running.
// ---- Preview While Browsing (1.1.4) ---------------------------------------------------------------------------
namespace {  // the same unnamed namespace as their declarations at the top
// Worker fiber: the piece on for a look comes off, and what it took the place of goes back on.
void previewUndo(const Ped& p) {
    if (!g_prevItem || !alive(p)) return;
    const std::string who = whoLabel();
    // OBM 1.2.0: never a piece they had on before the preview (selected and put on for real meanwhile): Nate couldn't put
    // anything on, because the preview took the piece he'd just picked off again when he moved on
    const uint32_t as = g_prevAs ? g_prevAs : g_prevItem;
    if (wearsPiece(everyPiece(p), as) && !wearsPiece(g_prevBefore, as))
        takeOffPed(p, who, as, g_prevCat, pieceName(as, g_prevCat), true);
    putBackFree(p, g_prevBefore);
    g_prevItem = g_prevCat = g_prevAs = 0;
}
// The preview camera (1.1.4): in front of the character, framed on the part the piece is for, as a clothing store
// shows it, so the piece can be seen with the menu open. It follows the character; gone when the preview ends.
int previewPart(uint32_t item) {
    std::string n = listName(item);
    if (const ExtraItem* x = n.empty() ? extra(item) : nullptr) n = x->cat >= 0 ? kCats[x->cat].name : "";  // 1.4.1
    if (n.empty()) return 0;
    auto is = [&](const char* k) { return n.find(k) != std::string::npos; };
    if (is("Hat") || is("Helmet") || is("Mask") || is("Glasses") || is("Headphones") || is("Hair") || is("Eyebrows") ||
        is("Makeup") || is("Piercings") || is("Grills"))
        return 1;
    if (is("Shoes") || is("Socks")) return 4;
    if (is("Pants") || is("Shorts") || is("Skirts") || is("Bottoms") || is("Leggings")) return 3;
    if (is("Watches") || is("Bracelets") || is("Rings") || is("Gloves") || is("Nails")) return 5;
    if (is("Outfits") || is("Coveralls") || is("Dresses") || is("Bodysuits") || is("Other")) return 0;
    return 2;
}
void previewCamPlace(const Ped& p) {
    if (g_prevCam < 0 || !alive(p)) return;
    static const float kZ[6] = {0.0f, 0.62f, 0.25f, -0.45f, -0.85f, 0.05f}, kD[6] = {2.6f, 0.95f, 1.45f, 1.6f, 1.25f, 1.3f};
    const int k = g_prevPart >= 0 && g_prevPart < 6 ? g_prevPart : 0;
    const Vector3 at = game::coords(p), f = ENTITY::GET_ENTITY_FORWARD_VECTOR(p);
    const Vector3 target{at.x, at.y, at.z + kZ[k]};
    const Vector3 cam{at.x + f.x * kD[k] - f.y * 0.25f, at.y + f.y * kD[k] + f.x * 0.25f, at.z + kZ[k] + (k == 4 ? 0.25f : 0.08f)};
    CAM::SET_CAM_COORD(g_prevCam, cam, FALSE);
    CAM::POINT_CAM_AT_COORD(g_prevCam, target);
}
void previewCamOn(const Ped& p, int part) {
    g_prevPart = part;
    if (g_prevCam < 0) {
        if (freecam::active() || !game::nativeOk(0x15B993B9A8320786ull)) return;
        util::Ini ini;
        ini.load(util::dataDir() + L"settings.ini");
        uint32_t h = uint32_t(strtoul(ini.get("freecam_cam_hash", "0").c_str(), nullptr, 0));
        if (!h) h = util::joaat("DEFAULT_SCRIPTED_CAMERA");
        g_prevCam = CAM::CREATE_CAMERA(h, FALSE);
        if (g_prevCam < 0) { util::log("wardrobe: preview camera 0x%08X wasn't made", h); return; }
        CAM::SET_CAM_FOV(g_prevCam, 40.f);
    }
    previewCamPlace(p);
    CAM::SET_CAM_ACTIVE(g_prevCam, TRUE);
    CAM::RENDER_SCRIPT_CAMS(TRUE, FALSE, 0, TRUE, FALSE, 0);
}
void previewCamOff() {
    if (g_prevCam < 0) return;
    CAM::RENDER_SCRIPT_CAMS(FALSE, FALSE, 0, TRUE, FALSE, 0);
    CAM::SET_CAM_ACTIVE(g_prevCam, FALSE);
    CAM::DESTROY_CAM(g_prevCam, FALSE);
    g_prevCam = -1;
}
void previewEnd() {
    previewCamOff();
    if (!g_prevActive || g_prevBusy) return;
    g_prevBusy = true;
    jobs::post("Putting your clothes back", [] {
        previewUndo(persPed());
        g_prevBefore.clear();
        g_prevActive = false;
        g_prevBusy = false;
        util::log("wardrobe: preview over: back as they were");
    });
}
// A row was selected: a piece on for a look that is this one stays (it's theirs now); another one comes off first.
// OBM 1.2.0: and that row isn't previewed again until the selection moves (it's being put on for real).
int g_prevHoldRow = -1;
void previewCommit(uint32_t id) {
    g_prevHoldRow = ui::selected();
    if (!g_prevActive) return;
    if (g_prevItem == id) {
        g_prevItem = g_prevCat = g_prevAs = 0;
        if (pickList(id)) g_pickBefore = g_prevBefore;
        g_prevBefore.clear();
        g_prevActive = false;
        return;
    }
    previewEnd();
}
bool previewPage() {
    if (session::ownPed()) return false;  // 1.4.1
    const int page = ui::currentMenu();
    return page == g_catMenu || (page == g_moreList && g_extraStory) || (page == g_findMenu && g_findStory);
}
bool previewLeft() { return g_prevFor >= 0 && (!ui::isOpen() || !previewPage() || ui::selected() != g_prevFor); }
void previewTick(double now) {
    const bool here = g_preview && ui::isOpen() && previewPage() && !ui::textInputActive() && !wearlook::active();
    if (!here) {
        g_prevRow = -1;
        if (g_prevActive) previewEnd();
        return;
    }
    const int row = ui::selected();
    static double camAt = 0;
    if (g_prevCam >= 0 && now - camAt > 0.2) camAt = now, previewCamPlace(persPed());  // it follows them
    // 1.3.2: a piece that didn't go on isn't tried again while the cursor stays on it (it was, as soon as the last try
    // ended: a makeup the game has no key for, once a second, each try a heavy search)
    static uint32_t failed = 0;
    if (row != g_prevRow) { g_prevRow = row, g_prevSince = now, g_prevHoldRow = -1, failed = 0; return; }
    if (now - g_prevSince < 0.7 || g_prevBusy || jobs::busy() || g_prevPaused || row == g_prevHoldRow) return;
    const uint32_t item = row >= 0 && row < int(g_rowItem.size()) ? g_rowItem[size_t(row)] : 0;
    if (item == g_prevItem || (item && item == failed)) return;
    if (!item && !g_prevActive) return;
    const uint32_t pack = ui::currentMenu() == g_findMenu && row < int(g_rowPack.size()) ? g_rowPack[size_t(row)] : 0;
    g_prevBusy = true;
    jobs::post("Previewing", [item, pack, row] {
        const Ped p = persPed();
        if (!alive(p)) { g_prevBusy = false; return; }
        if (g_prevActive) previewUndo(p);
        // OBM 1.2.0: a piece they already have on isn't previewed (taking the preview off would take theirs off)
        if (item && wearsPiece(everyPiece(p), item)) {
            g_prevBefore.clear();
            g_prevActive = false;
            previewCamOff();
            g_prevBusy = false;
            return;
        }
        if (!g_prevActive) g_prevBefore = everyPiece(p), g_prevActive = true;
        if (item) {
            uint32_t cat = 0;
            const std::string name = itemName(item);
            const bool ofPeople = !catalog(item) && !personPiece(item);
            g_prevFor = ofPeople ? row : -1;
            const bool on = wearOnPed(p, whoLabel(), item, name, true, pack ? pack : personPiece(item) ? extra(item)->pack : 0);
            g_prevFor = -1;
            if (on) {
                uint32_t as = 0;
                const std::vector<metaped::Worn> wears = everyPiece(p);
                for (const metaped::Worn& x : wears) if (x.item == item) as = item, cat = x.cat;
                if (!as && ofPeople)
                    for (const metaped::Worn& x : wears)
                        if (x.item && !wearsPiece(g_prevBefore, x.item) && !metaped::bodyPart(x.cat)) { as = x.item, cat = x.cat; break; }
                g_prevItem = item, g_prevCat = cat, g_prevAs = as;
                previewCamOn(p, previewPart(item));
                g_prevOnAt = util::now(), g_prevWho = p;
            } else failed = item;
        }
        g_prevBusy = false;
    });
}
}  // namespace

bool previewNow(uint32_t* item, Ped* who, int* part, double* since) {
    if (!g_prevActive || g_prevBusy || !g_prevItem || g_prevCam < 0 || jobs::busy() || !ui::isOpen() || !previewPage())
        return false;
    const int row = ui::selected();
    if (row < 0 || row >= int(g_rowItem.size()) || g_rowItem[size_t(row)] != g_prevItem) return false;  // they've moved on
    *item = g_prevItem, *who = g_prevWho, *part = g_prevPart, *since = g_prevOnAt;
    return alive(g_prevWho);
}
void previewPause(bool on) { g_prevPaused = on; }
// UI fiber: see fitLook.
void fitTick() {
    if (g_fitTodo.empty() || !ui::isOpen() || jobs::busy()) return;
    const int page = ui::currentMenu();
    if (page != g_catMenu && page != g_liveCat) return;
    const Ped p = page == g_catMenu ? persPed() : liveTarget();
    if (!alive(p) || !metaped::canWear(nullptr)) return;
    while (!g_fitTodo.empty()) {
        const uint32_t id = g_fitTodo.back();
        g_fitTodo.pop_back();
        if (g_fitSeen.count({fitBody(p), id})) continue;
        fitLook(p, id);
        break;
    }
    if (!g_fitTodo.empty()) return;
    const FitCount c = g_fitNow;
    g_fitNow = FitCount{};
    if (c.own + c.parts + c.other + c.none + c.unknown == 0) return;
    util::log("wardrobe: %s: looked at ahead for %s: %d by their own key, %d by their parts, %d only by the other body's key, %d the game says nothing about, "
              "%d with no way on, greyed out%s%s", ui::get(page).title.c_str(), pedLabel(p).c_str(), c.own, c.parts, c.other, c.unknown, c.none, c.none ? ":" : "", c.names.c_str());
    if (c.none) ui::refresh();
}

void tick(double now) {
    ownWatchTick(now);  // 1.4.1
    pinTick(now);
    liveTick(now);
    previewTick(now);
    hairPickerTick(now);
    fitTick();
    detailTick(now);
    landedTick(now);
    if (!g_keep || now < g_keepNext || session::on()) return;
    g_keepNext = now + kKeepEvery;
    if (jobs::busy()) return;
    const Ped me = game::me();
    if (!game::exists(me)) return;
    if (wearlook::lookOn(me)) return keepOff("a look from Wear Their Look is on (its clothes stay)");  // 0.13.1
    std::vector<uint32_t> cats;
    if (!metaped::read(me, &cats, nullptr)) {  // mid-rebuild, loading, or no look to read: try again next time
        std::string why;
        if (!metaped::supported(&why)) keepOff("the game's clothing code switched off");
        return;
    }
    if (me != g_keepPed) {  // a new body (interior, respawn, model change): is it a story character?
        g_keepPed = me;
        const std::string who = controlledName(me);
        g_keepStory = who == "Jason" || who == "Lucia";
    }
    const metaped::StripResult r = metaped::plan(cats, g_keepStory);
    if (r.requested.empty()) return;
    if (now - g_keepWin > 60.0) g_keepWin = now, g_keepCount = 0;
    if (++g_keepCount > kKeepMaxPerMinute) return keepOff("the game keeps putting them back");
    if (g_keepStory && g_keepCount == 3) {  // 0.13.1: back again and again: from the outfit the game keeps for them (takeAll)
        const std::string who = controlledName(me);
        const std::vector<uint32_t> back = r.requested;
        return void(jobs::post(i18n::tr("Taking clothes off").c_str(), [me, who, back] {
            std::string how;
            if (game::me() == me && (who == "Jason" || who == "Lucia")) keepOffForGood(me, who, back, &how);
        }));
    }
    std::string why;
    const bool ok = metaped::remove(me, r.requested, &why);
    util::log("wardrobe: stay undressed: %zu back [%s], %s%s%s", r.requested.size(), metaped::list(r.requested).c_str(), ok ? "taken off" : "failed",
              ok ? "" : ": ", ok ? "" : why.c_str());
}

// Wear Their Look's way back: what the wardrobe of the lead you are says they wear (items; none when you aren't one).
#ifdef OBM_TEST
std::function<std::vector<uint32_t>()> simWardrobe;  // the menu test: what the game's wardrobe says they wear
#endif
std::vector<uint32_t> wornItems(bool* ok) {
    std::vector<uint32_t> v;
#ifdef OBM_TEST
    if (simWardrobe) { if (ok) *ok = true; return simWardrobe(); }
#endif
    if (ok) *ok = false;
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return v;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    if (reload()) {
        if (ok) *ok = true;
        for (const Owned& o : g_c.items)
            if (o.worn && !isBody(o.item)) v.push_back(o.item);
    }
    g_who = keepWho;
    return v;
}
uint32_t heldOutfit() {
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return 0;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    const uint32_t h = storyOutfit();
    g_who = keepWho;
    return h;
}
// The outfit the game holds for the lead you are (a mission outfit, or one it composed while they wore a look) cleared,
// kept for Restore Story Outfit, so the game's next dressing is the wardrobe.
void stayUndressedOff(const char* why) { keepOff(why); }
void recordHeld(bool on) { g_noRecord += on ? -1 : 1; if (g_noRecord < 0) g_noRecord = 0; }
void clearHeldOutfit() {
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    clearStoryOutfit();
    g_who = keepWho;
}

// ---- The outfits the game keeps for a story character (0.13.1) -------------------------------------------------------
// The game dresses Jason and Lucia after a load from the outfits it keeps for the character, not from their wardrobe. So
// a lead put right in a session (Restore Character, the failsafe's own repair) loaded broken again from a save made
// before (the second report of the faceless Lucia, 0.13.0: restored, and faceless again at the next start). The
// safe-house mirror writes those outfits from the ped with plain script natives, which the engine now calls on a lead
// whose look is whole, so the next save holds it. Found by tracing the mirror with ViceHook, in pull request #159 (Keep
// In Save), and checked in game there (2026-12-13, Lucia, Vodka): what was written was on after a save and a reload, and
// after a start without the engine.
//   name = 191BF9A5317725A0(character, false)    the name of the outfit the character has on
//   look = F3C87E2F9F2FF6B1()                     a new look inventory
//   C4A66B60B1AB2291(ped, look)                   filled from the ped
//   FE3B247C095DE5E5(character, look, 3DB5F65A)   kept as the character's outfit 3DB5F65A
//   8D7FC24751107432(look)                        released
//   look = F3C87E2F9F2FF6B1(); 01905CE10F8F2159(ped, look); FE3B247C095DE5E5(character, look, name); 8D7FC24751107432(look)
// In the game's code FE3B247C (thunk of 0x1427C4BB0) finds the character's outfit by that name, empties it and adds every
// entry of the look inventory. A fault switches it off for the session.
namespace {
struct LookSave {
    uint32_t character = 0, name = 0;
    int look1 = 0, look2 = 0, fill1 = -2, fill2 = -2, keep1 = -2, keep2 = -2, step = 0;
    bool fault = false;
};
// 1.3.2 (Asgar06: "after a while sports, sleep and underwear stopped existing" in the game's wardrobe, still gone after a
// restart): the outfit the character has on can be one of the game's own special ones (sleepwear in bed, sportswear,
// underwear) or a saved outfit. Writing a look into one of those replaced it with pieces the game may reject at the next
// load, and the game then empties the record (Save Garage's research: a rejected record is written back with no
// garments), so that outfit, and its place in the wardrobe, are gone. Only the character's everyday outfit is written
// now, never a special or saved one: 9D26590D for both (every "look kept" line in Nate's logs, 78 for Lucia and 40 for
// Jason, names it; it was a guess for Jason before). Asgar06's own log never came, so that this was his cause is a guess.
uint32_t g_everyday[2] = {0x9D26590Du, 0x9D26590Du};  // Lucia, Jason
bool everydayOutfit(uint32_t character, uint32_t name) {
    static const uint32_t kSaved[] = {0x563E915Au, 0x6D89BEDCu, 0x880274E1u, 0x9C0B9D3Bu, 0x9DC7A0B3u, 0xA1205245u,
                                      0xB8A05664u, 0xCA6379EAu, 0xE251A9C6u, 0xFD375F91u, 0xFEFD631Du};
    for (uint32_t x : kSaved)
        if (x == name) return false;
    uint32_t& e = g_everyday[character == 0x072B3FF4u ? 1 : 0];
    if (!e) e = name;
    return name == e;
}
void lookSaveSteps(const Ped* ped, LookSave* s) {
    s->name = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, s->character, FALSE));
    s->step = 1;
    s->look1 = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
    s->step = 2;
    s->fill1 = vh::invoke<BOOL>(0xC4A66B60B1AB2291ull, *ped, s->look1) ? 1 : 0;
    s->step = 3;
    if (s->fill1) s->keep1 = vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, s->character, s->look1, 0x3DB5F65Au) ? 1 : 0;
    s->step = 4;
    vh::invoke<void>(0x8D7FC24751107432ull, s->look1);
    s->step = 5;
    s->look2 = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
    s->step = 6;
    s->fill2 = vh::invoke<BOOL>(0x01905CE10F8F2159ull, *ped, s->look2) ? 1 : 0;
    s->step = 7;
    if (s->fill2 && s->name && !everydayOutfit(s->character, s->name)) s->keep2 = 2;  // a special or saved outfit: left alone
    else if (s->fill2 && s->name) s->keep2 = vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, s->character, s->look2, s->name) ? 1 : 0;
    s->step = 8;
    vh::invoke<void>(0x8D7FC24751107432ull, s->look2);
    s->step = 9;
}
#if defined(_WIN32) && defined(_MSC_VER)
void guardedLookSave(const Ped* ped, LookSave* s) {
    __try {
        lookSaveSteps(ped, s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s->fault = true;
    }
}
#else
void guardedLookSave(const Ped* ped, LookSave* s) { lookSaveSteps(ped, s); }
#endif
bool g_lookSaveOff = false;  // a fault: not asked again this session
}  // namespace
#ifdef OBM_TEST
bool simKeeps = false;  // the simulator: the game takes the outfit written for them
#endif
std::vector<uint32_t> g_keptItems[2];  // 1.4.2: by lead (1 Jason, 0 Lucia): all that was on when it was last written, so what the game can fill in from it
bool g_keptKnown[2] = {false, false};
void keptNow(const Ped& p, uint32_t character) {
    const int w = character == kJason ? 1 : 0;
    std::vector<uint32_t> on;
    if ((g_keptKnown[w] = itemsOnNow(p, &on))) g_keptItems[w] = on;
}
bool keepInSave(const Ped& p, uint32_t character, std::string* why) {
    if (g_lookSaveOff) { if (why) *why = "the game's outfit calls faulted earlier"; return false; }
    if (!alive(p)) { if (why) *why = "the character isn't here"; return false; }
    wearlook::notePassing(p);  // 1.4.1: all they wear is written, also what you never saved
#ifdef OBM_TEST
    if (simKeeps) return keptNow(p, character), true;
#endif
    LookSave s;
    s.character = character;
    guardedLookSave(&p, &s);
    const bool ok = !s.fault && s.keep1 == 1 && (s.keep2 == 1 || s.keep2 == 2);
    if (s.keep2 == 2) util::log("wardrobe: %s has a special or saved outfit on (%08X): only the look record written", character == 0x072B3FF4u ? "Jason" : "Lucia", s.name);
    util::log("wardrobe: look kept as the outfits the game holds for %s: outfit %08X, filled %d / %d, kept %d / %d, last step %d%s",
              character == 0x072B3FF4u ? "Jason" : "Lucia", s.name, s.fill1, s.fill2, s.keep1, s.keep2, s.step,
              s.fault ? ", FAULT (switched off for this session)" : ok ? "" : ", NOT kept");
    if (s.fault) g_lookSaveOff = true;
    if (ok) keptNow(p, character);
    if (!ok && why) *why = s.fault ? "the game's outfit calls faulted" : "the game didn't take it";
    return ok;
}
// 1.3.2 (Nate: "a separate button to save it as an outfit in the players wardrobe"): what the character wears now saved
// as one of the game's own saved outfits. Nate's recordings of the safehouse wardrobe (21 Dec, three sessions) show its
// save as two calls at the same moment every time: the look filled from the ped (C4A66B60B1AB2291) and kept as the
// character's outfit in a saved-outfit slot (FE3B247C095DE5E5(character, look, slot), slot FD375F91). The game's eleven
// slots are from Save Garage's research on the save (the wardrobe lists ten; A1205245 is never listed).
const uint32_t kSavedSlots[10] = {0x563E915Au, 0x6D89BEDCu, 0x880274E1u, 0x9C0B9D3Bu, 0x9DC7A0B3u,
                                   0xB8A05664u, 0xCA6379EAu, 0xE251A9C6u, 0xFD375F91u, 0xFEFD631Du};
namespace {
struct SlotSave { uint32_t character = 0, slot = 0; int look = 0, fill = -2, keep = -2, step = 0; bool fault = false; };
void slotSaveSteps(const Ped* ped, SlotSave* s) {
    s->look = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
    s->step = 1;
    s->fill = vh::invoke<BOOL>(0xC4A66B60B1AB2291ull, *ped, s->look) ? 1 : 0;
    s->step = 2;
    if (s->fill) s->keep = vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, s->character, s->look, s->slot) ? 1 : 0;
    s->step = 3;
    vh::invoke<void>(0x8D7FC24751107432ull, s->look);
    s->step = 4;
}
#if defined(_WIN32) && defined(_MSC_VER)
void guardedSlotSave(const Ped* ped, SlotSave* s) {
    __try {
        slotSaveSteps(ped, s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s->fault = true;
    }
}
#else
void guardedSlotSave(const Ped* ped, SlotSave* s) { slotSaveSteps(ped, s); }
#endif
}  // namespace
uint32_t savedSlot(int n) { return n >= 1 && n <= 10 ? kSavedSlots[n - 1] : 0; }
bool isSavedSlot(uint32_t h) {
    // A1205245 is left out on purpose: Save Garage's PS5 tests found the wardrobe lists all ten only "with the sixth slot
    // left empty".
    for (uint32_t x : kSavedSlots)
        if (x == h) return true;
    return false;
}
// 1.3.2 (Nate: slot 2 stayed empty in the game's wardrobe though the game took the outfit): a slot written by the engine
// has garments but no name, and the wardrobe lists only named outfits (the name comes from the game's own save screen,
// which the recordings didn't catch). An outfit the player saved in the game has its name: wearing it there makes it
// the one the character has on (191BF9A5, Nate's recording: FD375F91, E251A9C6), and writing over that slot keeps the
// name and its place in the list. The saved outfit the character wears now: its slot, 0 none.
uint32_t wornSavedSlot(const Ped& p) {
    const int lead = game::leadOfPed(p);
    if (lead != 0 && lead != 1) return 0;
    const uint32_t ch = lead == 1 ? kJason : kLucia;
    for (BOOL f : {FALSE, TRUE}) {
        const uint32_t h = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, ch, f));
        if (isSavedSlot(h)) return h;
    }
    return 0;
}
// 1.3.2 (Nate: "theres no option to add it as a saved outfit to my wardrobe"): a new saved outfit, the way the Modmee
// Character Editor's research found the game keeps one (GPL-3.0; written here from those facts, none of its code used):
//   0E21C2761D0FB0EB (character, slot) -> the slot's outfit collection (FFFFFFFF none)
//   D8FB6FBC27A4DA76 (character, slot) -> its name (CBE62F7C, joaat("Outfit"), for the ones the wardrobe saves)
//   0ACC0AA2A49B0ABF (character, slot) -> its number (the one the game shows after "Outfit")
//   FE3B247C095DE5E5 (character, collection, slot) fills it, then 5DEA1F1A979DE4FB (character, slot, number) and
//   F33E27C8D1F03DC0 (character, slot, name) name it. A slot with no name, number or pieces is free; the one the
//   character wears and the other one 191BF9A5 names are never used. Each step is read back; nothing is retried.
// Why slot 2 stayed empty before: the outfit went in with no name, and the wardrobe lists only named outfits (Save
// Garage's PS5 tests found the same: a slot with a name and no garments isn't listed, and one with garments and no name
// neither).
namespace {
struct SlotInfo { uint32_t handle = 0xFFFFFFFFu, label = 0, number = 0; int pieces = 0; };
// 1.3.8: why, when the game's outfit pool code isn't one this menu knows (it stays so for the session)
const char kSlotsUnreadable[] = "this game setup changes the code that reads saved outfits, so they can't be read here. "
                                "Nothing was changed; SP Outfits keeps yours";
bool readSlot(uint32_t ch, uint32_t key, SlotInfo* s) {
    s->handle = uint32_t(vh::invoke<int>(0x0E21C2761D0FB0EBull, ch, key));
    s->label = uint32_t(vh::invoke<int>(0xD8FB6FBC27A4DA76ull, ch, key));
    s->number = uint32_t(vh::invoke<int>(0x0ACC0AA2A49B0ABFull, ch, key));
    s->pieces = s->handle == 0xFFFFFFFFu ? 0 : kits::itemCount(s->handle);
    return s->pieces >= 0;
}
// 1.3.8: read through another module's hook (kits::hooked), nothing is written to the saved outfits until a read is
// proven right this session: the outfit worn, or one the game named, read twice with the same collection and the same
// 1 to 255 pieces. A changed hook that read wrong would show here, before anything is written.
int g_provenRead[2] = {0, 0};  // 0 Lucia, 1 Jason: 1 proven
bool provenRead(uint32_t ch, std::string* why) {
    if (!kits::hooked()) return true;
    const int i = ch == kJason ? 1 : 0;
    if (g_provenRead[i] > 0) return true;
    static const uint32_t kAll[11] = {0x563E915Au, 0x6D89BEDCu, 0x880274E1u, 0x9C0B9D3Bu, 0x9DC7A0B3u, 0xA1205245u,
                                      0xB8A05664u, 0xCA6379EAu, 0xE251A9C6u, 0xFD375F91u, 0xFEFD631Du};
    std::vector<uint32_t> keys = {uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, ch, FALSE))};
    keys.insert(keys.end(), std::begin(kAll), std::end(kAll));
    for (uint32_t k : keys) {
        SlotInfo a, b;
        if (!readSlot(ch, k, &a) || (k != keys[0] && a.label != 0xCBE62F7Cu)) continue;
        WAIT(0);
        if (readSlot(ch, k, &b) && a.handle == b.handle && a.handle != 0xFFFFFFFFu && a.pieces == b.pieces && a.pieces >= 1 && a.pieces <= 255) {
            g_provenRead[i] = 1;
            util::log("wardrobe: saved outfits read through the hook proven: slot %08X, %d pieces, twice the same", k, a.pieces);
            return true;
        }
    }
    util::log("wardrobe: saved outfits read through the hook not proven yet (no worn or named outfit read the same twice): nothing written");
    if (why) *why = "the game's saved outfits can be read here but not yet checked, so nothing was changed. Wear one of your saved outfits from the game's wardrobe, then try again";
    return false;
}
}  // namespace
// 1.3.3 (Jamie Cross on 1.3.2: outfits "exported but don't show up in the in-game wardrobe. in fact, it tells me I'm
// out of wardrobe space now but I still have empty slots"). Save Garage's research (GPL-3.0; facts only): at a load the
// game drops every garment of a saved outfit it rejects (one of the other character's, an unknown piece) and keeps the
// record with its name and no garments; a name with no garments isn't listed in the wardrobe, yet it still takes a
// slot. A saved outfit holding someone else's pieces (a ready-made outfit, a copied outfit, a face swap's look) ends that
// way. So only an outfit the game can keep is saved: each piece of clothing must be the character's own (in their
// inventory, or one of their catalogue pieces, which is put in their inventory first, as Add Its Pieces does).
// Worker fiber. -1 not savable (why says which pieces), else how many pieces were added to the inventory.
int readyForGameSave(const Ped& p, std::string* why) {
    reload();
    // 1.3.6 (Jamie Cross on 1.3.3: Pool Boy from the Gil Reynolds mission refused, and 2 of its other pieces were booked
    // as purchases before the refusal): every piece is looked at first, and nothing is added to the inventory unless the
    // whole outfit can be saved. A piece outside the catalog (a story or mission piece, like Pool Boy's shorts, cap and
    // tank top) isn't one the character can own, and one made for the other lead isn't either.
    std::vector<uint32_t> toGive;
    int story = 0, other = 0, refused = 0, given = 0;
    std::string example;
    for (const metaped::Worn& x : everyPiece(p)) {
        if (!clothing(x.item, x.cat) || owned(x.item)) continue;
        const CatItem* c = catalog(x.item);
        if (c && genderFits(*c, g_male == 1, g_storyKey)) { toGive.push_back(x.item); continue; }
        ++(c ? other : story);
        if (example.empty()) example = c ? label(*c) : metaped::name(x.cat);
    }
    if (!story && !other)
        for (uint32_t id : toGive) {
            if (ensureOwned(id)) { ++given; continue; }
            ++refused;
            if (example.empty()) example = label(*catalog(id));
        }
    const int bad = story + other + refused;
    util::log("wardrobe: outfit checked for the game's wardrobe: %d pieces not %s's own (%d story or mission pieces, %d for the "
              "other lead, %d the game wouldn't add)%s%s, %d added to the inventory", bad, whoName(), story, other, refused,
              bad ? ", first: " : "", example.c_str(), given);
    if (bad && why) {
        const bool one = bad == 1;
        const char* what = story ? (one ? "is a story or mission piece" : "are story or mission pieces")
                           : other ? (one ? "is made for the other lead" : "are made for the other lead")
                                   : (one ? "wasn't taken by the game" : "weren't taken by the game");
        // 1.3.8: short enough to show whole (it was cut at "My ....")
        *why = util::fmt("%d %s (%s first) %s the game won't keep in its wardrobe. Save it in SP Outfits instead%s", bad,
                         one ? "piece" : "pieces", example.c_str(), what, story ? ", and use Keep It On" : "");
    }
    return bad ? -1 : given;
}
namespace {
std::wstring ourSlotsPath() { return util::stateDir() + L"game_slots.ini"; }
void rememberOurSlot(uint32_t ch, uint32_t key, bool on) {
    util::Ini ini;
    ini.load(ourSlotsPath());
    const std::string k = util::fmt("%08X_%08X", ch, key);
    if (on) ini.seti(k, 1);
    else ini.seti(k, 0);
    ini.saveSoon(ourSlotsPath(), "; Outfit & Body Manager: the game's saved-outfit slots this menu wrote");
}
bool ourSlot(uint32_t ch, uint32_t key) {
    util::Ini ini;
    return ini.load(ourSlotsPath()) && ini.geti(util::fmt("%08X_%08X", ch, key), 0) != 0;
}
}  // namespace
int saveAsNewOutfit(const Ped& p, std::string* why) {
    auto no = [why](const char* w) { if (why) *why = w; return -1; };
    if (g_lookSaveOff) return no("the game's outfit calls faulted earlier");
    if (!alive(p)) return no("the character isn't here");
    const int lead = game::leadOfPed(p);
    if (lead != 0 && lead != 1) return no("only Jason and Lucia have saved outfits");
    const uint32_t ch = lead == 1 ? kJason : kLucia;
    // 1.3.8 (Nate's log: 4 pieces added to Lucia's inventory, then "couldn't be read"): the saved outfits are read first,
    // and nothing is added to the inventory when they can't be
    if (!kits::usable()) return no(kSlotsUnreadable);
    {
        std::string w;
        if (!provenRead(ch, &w)) { if (why) *why = w; return -1; }
    }
    const uint32_t active = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, ch, FALSE));
    const uint32_t other = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, ch, TRUE));
    SlotInfo slots[10];
    bool used[12] = {};
    for (int i = 0; i < 10; ++i) {
        if (!readSlot(ch, kSavedSlots[i], &slots[i])) return no("the game's saved outfits couldn't be read just now");
        if (slots[i].label == 0xCBE62F7Cu && slots[i].number < 12) used[slots[i].number] = true;
    }
    if (readyForGameSave(p, why) < 0) return -1;  // 1.3.3: only what the game can keep (Jamie Cross); after the read (1.3.8)
    int freeAt = -1;
    for (int i = 0; i < 10 && freeAt < 0; ++i) {
        const SlotInfo& s = slots[i];
        if (kSavedSlots[i] == active || kSavedSlots[i] == other || s.label || s.number || s.pieces) continue;
        bool shared = false;  // a slot that shares its collection with another isn't free
        for (int k = 0; k < 10; ++k) shared |= k != i && s.handle != 0xFFFFFFFFu && slots[k].handle == s.handle;
        if (!shared) freeAt = i;
    }
    if (freeAt < 0) {
        for (int i = 0; i < 10; ++i)  // 1.3.3 (Jamie Cross's log: "all ten taken" while his wardrobe showed empty ones)
            util::log("wardrobe: saved-outfit slot %08X: name %08X, number %u, %d pieces%s", kSavedSlots[i], slots[i].label, slots[i].number,
                      slots[i].pieces, kSavedSlots[i] == active || kSavedSlots[i] == other ? ", worn" : "");
        return no("all ten of the game's saved outfits are taken. Wardrobe Slots (on this page) shows which the wardrobe can't "
                  "show and gives them back");
    }
    uint32_t number = 0;
    while (number < 11 && used[number]) ++number;
    const uint32_t key = kSavedSlots[freeAt];
    SlotSave sv;
    sv.character = ch;
    sv.slot = key;
    guardedSlotSave(&p, &sv);
    if (sv.fault) g_lookSaveOff = true;
    SlotInfo after;
    bool ok = !sv.fault && sv.keep == 1 && readSlot(ch, key, &after) && after.pieces > 0;
    if (ok) {
        vh::invoke<void>(0x5DEA1F1A979DE4FBull, ch, key, number);
        vh::invoke<void>(0xF33E27C8D1F03DC0ull, ch, key, 0xCBE62F7Cu);
        ok = readSlot(ch, key, &after) && after.label == 0xCBE62F7Cu && after.number == number && after.pieces > 0;
    }
    util::log("wardrobe: %s's outfit saved as a new outfit in the game's wardrobe: slot %d (%08X), number %u, %d pieces, filled %d, kept %d%s",
              lead == 1 ? "Jason" : "Lucia", freeAt + 1, key, number, after.pieces, sv.fill, sv.keep,
              sv.fault ? ", FAULT (switched off for this session)" : ok ? ", named and read back" : ", NOT verified");
    if (!ok) return no(sv.fault ? "the game's outfit calls faulted" : "the game didn't keep it (it may need a moment: check the wardrobe)");
    rememberOurSlot(ch, key, true);
    return int(number);
}
bool saveToGameSlot(const Ped& p, int n, std::string* why) { return saveIntoSlot(p, n >= 1 && n <= 10 ? kSavedSlots[n - 1] : 0, why); }
bool saveIntoSlot(const Ped& p, uint32_t slot, std::string* why) {
    if (g_lookSaveOff) { if (why) *why = "the game's outfit calls faulted earlier"; return false; }
    if (!alive(p)) { if (why) *why = "the character isn't here"; return false; }
    const int lead = game::leadOfPed(p);
    if (lead != 0 && lead != 1) { if (why) *why = "only Jason and Lucia have saved outfits"; return false; }
    if (!isSavedSlot(slot)) { if (why) *why = "no such slot"; return false; }
    const int n = int(std::find(std::begin(kSavedSlots), std::end(kSavedSlots), slot) - std::begin(kSavedSlots)) + 1;
    {   // 1.3.8: the slot read first, as for a new outfit: nothing is added to the inventory when it can't be
        SlotInfo first;
        if (!kits::usable() || !readSlot(lead == 1 ? kJason : kLucia, slot, &first)) {
            if (why) *why = kits::usable() ? "the game's saved outfits couldn't be read just now" : kSlotsUnreadable;
            return false;
        }
        if (!provenRead(lead == 1 ? kJason : kLucia, why)) return false;
    }
    if (readyForGameSave(p, why) < 0) return false;  // 1.3.3: only what the game can keep (Jamie Cross)
    SlotSave s;
    s.character = lead == 1 ? kJason : kLucia;
    s.slot = slot;
    guardedSlotSave(&p, &s);
    const bool ok = !s.fault && s.keep == 1;
    util::log("wardrobe: %s's outfit saved into the game's wardrobe slot %d (%08X): filled %d, kept %d, last step %d%s", lead == 1 ? "Jason" : "Lucia",
              n, s.slot, s.fill, s.keep, s.step, s.fault ? ", FAULT (switched off for this session)" : ok ? "" : ", NOT kept");
    if (s.fault) g_lookSaveOff = true;
    if (!ok && why) *why = s.fault ? "the game's outfit calls faulted" : "the game didn't take it";
    return ok;
}
namespace {
void clearSteps(SlotSave* s) {
    s->look = vh::invoke<int>(0xF3C87E2F9F2FF6B1ull);
    s->step = 1;
    s->keep = vh::invoke<BOOL>(0xFE3B247C095DE5E5ull, s->character, s->look, s->slot) ? 1 : 0;
    s->step = 2;
    vh::invoke<void>(0x8D7FC24751107432ull, s->look);
    s->step = 3;
    vh::invoke<void>(0x5DEA1F1A979DE4FBull, s->character, s->slot, 0u);
    vh::invoke<void>(0xF33E27C8D1F03DC0ull, s->character, s->slot, 0u);
    s->step = 4;
}
#if defined(_WIN32) && defined(_MSC_VER)
void guardedClear(SlotSave* s) {
    __try {
        clearSteps(s);
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        s->fault = true;
    }
}
#else
void guardedClear(SlotSave* s) { clearSteps(s); }
#endif
}  // namespace
// 1.3.3 (Jamie Cross: "out of wardrobe space now but I still have empty slots"): the character's saved-outfit slots as
// the game holds them, and a way to give back the ones the wardrobe can't show (a name with no clothes, clothes with no
// name, anything in the slot the wardrobe never lists). An outfit the wardrobe shows is never cleared here, nor the one
// the character wears. Worker fiber.
std::vector<GameSlot> gameSlots(const Ped& p, std::string* why) {
    std::vector<GameSlot> out;
    const int lead = game::leadOfPed(p);
    if (lead != 0 && lead != 1) { if (why) *why = "only Jason and Lucia have saved outfits"; return out; }
    if (!kits::usable()) { if (why) *why = kSlotsUnreadable; return out; }  // 1.3.8
    const uint32_t ch = lead == 1 ? kJason : kLucia;
    const uint32_t active = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, ch, FALSE));
    const uint32_t other = uint32_t(vh::invoke<int>(0x191BF9A5317725A0ull, ch, TRUE));
    static const uint32_t kAll[11] = {0x563E915Au, 0x6D89BEDCu, 0x880274E1u, 0x9C0B9D3Bu, 0x9DC7A0B3u, 0xA1205245u,
                                      0xB8A05664u, 0xCA6379EAu, 0xE251A9C6u, 0xFD375F91u, 0xFEFD631Du};
    for (int i = 0; i < 11; ++i) {
        GameSlot g;
        g.n = i + 1, g.key = kAll[i], g.hidden = kAll[i] == 0xA1205245u, g.worn = kAll[i] == active || kAll[i] == other;
        SlotInfo si;
        if (!readSlot(ch, g.key, &si)) { if (why) *why = "the game's saved outfits couldn't be read just now"; return {}; }
        g.label = si.label, g.number = si.number, g.pieces = si.pieces, g.ours = ourSlot(ch, g.key);
        g.state = !si.label && !si.number && !si.pieces ? 0 : g.hidden ? 4 : si.label && si.pieces ? 1 : si.label ? 2 : 3;
        out.push_back(g);
    }
    return out;
}
bool clearGameSlot(const Ped& p, uint32_t key, std::string* why) {
    auto no = [why](const char* w) { if (why) *why = w; return false; };
    if (g_lookSaveOff) return no("the game's outfit calls faulted earlier");
    const int lead = game::leadOfPed(p);
    if (lead != 0 && lead != 1) return no("only Jason and Lucia have saved outfits");
    const uint32_t ch = lead == 1 ? kJason : kLucia;
    if (!kits::usable()) return no(kSlotsUnreadable);  // 1.3.8
    {
        std::string pw;
        if (!provenRead(ch, &pw)) { if (why) *why = pw; return false; }
    }
    std::string w;
    GameSlot g;
    bool found = false;
    for (const GameSlot& x : gameSlots(p, &w))
        if (x.key == key) g = x, found = true;
    if (!found) return no(w.empty() ? "no such slot" : w.c_str());
    if (g.worn) return no("the character wears that one now");
    if (g.state == 1) return no("the wardrobe shows that outfit: delete it at a safehouse wardrobe instead");
    if (g.state == 0) return true;
    // an empty look written over it (the garments gone), then no number and no name: the game's own empty record
    SlotSave sv;
    sv.character = ch, sv.slot = key;
    guardedClear(&sv);
    if (sv.fault) g_lookSaveOff = true;
    SlotInfo after;
    const bool ok = !sv.fault && readSlot(ch, key, &after) && !after.label && !after.number && !after.pieces;
    util::log("wardrobe: %s's saved-outfit slot %d (%08X) cleared: was name %08X, number %u, %d pieces; now name %08X, number %u, %d pieces%s",
              lead == 1 ? "Jason" : "Lucia", g.n, key, g.label, g.number, g.pieces, after.label, after.number, after.pieces,
              sv.fault ? ", FAULT (switched off for this session)" : ok ? "" : ", NOT empty");
    if (ok) rememberOurSlot(ch, key, false);
    if (!ok) return no(sv.fault ? "the game's outfit calls faulted" : "the game didn't empty it");
    return true;
}
uint32_t heldOutfitOf(uint32_t character) { return uint32_t(vh::invoke<int>(kGetOutfit, character)); }
void setHeldOutfitOf(uint32_t character, uint32_t outfit) { vh::invoke<void>(kSetOutfit, character, outfit); }
// 0.13.1, worker fiber: your changes to a look from Wear Their Look on again, once it has gone on: the pieces taken off
// it come off (not the body layers kept off for the lead: Body Layers' own check stands aside while a look is on), and
// the pieces put on over it go on, the way you put them on (each by the item picked, its kit's other items tried, what
// it takes the place of off). How many changed.
// 1.3.9 (Nate, 25 Dec: "he but not she, spawns in nude"): his 20 pieces went on one after another after a load, each asked for only
// in its turn (0.75 to 1 s) and the clothes behind the skin, the body hair and the tattoos: 13 s without trousers. Lucia had four.
// Now all of them are asked for before the look goes on, the look's own clothes stay on until yours are in, those that cover the
// body go on first, and one the game refuses or hasn't loaded doesn't hold up the rest: it's tried again at the end.
namespace {
constexpr double kDressWait = 3.0;  // how long the files of all of them together are waited for before one is left for the end
// The key a piece goes on by, when it can be asked for without its kit being looked for first.
bool plainKey(const Ped& p, const metaped::Worn& x, metaped::PieceKey* k) {
    if (catalog(x.item)) {
        if (!exactKeyOf(p, x, k) && !metaped::pieceKey(p, x.item, k, nullptr)) return false;
    } else {
        if (x.keyAt < 0 || !x.key.lo) return false;
        if (!exactKeyOf(p, x, k)) *k = x.key;
        if (metaped::itemFits(uint32_t(k->lo), int((k->hi & 0xFFu) >> 4)) == 0) return false;
    }
    *k = allLods(*k);
    return true;
}
bool coversFirst(const metaped::Worn& x) { return metaped::covers(x.cat) && x.cat != kCostumeCat; }  // (a costume takes the hair off: in its turn)
}  // namespace
void askFor(const Ped& p, const std::vector<metaped::Worn>& pieces) {
    if (!alive(p)) return;
    const std::vector<metaped::Worn> on = everyPiece(p);
    for (const metaped::Worn& x : pieces) {
        metaped::PieceKey k;
        if (!isOnAs(p, on, x) && plainKey(p, x, &k) && metaped::pieceLoaded(k) != 1) metaped::requestPiece(k, nullptr);
    }
}
int dressOverLook(const Ped& p, const std::vector<metaped::Worn>& add, const std::vector<uint32_t>& off) {
    if (!alive(p)) return 0;
    // Body Layers kept off aren't taken off a look (0.13.1, in game: a face layer taken off the look let the game fill
    // the face from the lead's own record, and their own head came back): they're for the lead's own body.
    if (off.empty() && add.empty()) return 0;
    struct Batch {  // pieces count as on when the game lists them, no build of the look per piece, and no 2 s for each one refused
        const bool saving = g_savingOn, hold = g_bakeHold, failed = g_unjamFailed;
        Batch() { g_savingOn = g_bakeHold = true; }
        ~Batch() { g_savingOn = saving, g_bakeHold = hold, g_unjamFailed = failed; }
    } batch;
    const double t0 = util::now();
    const std::string who = pedLabel(p);
    int n = 0;
    auto isOn = [&p](const std::vector<metaped::Worn>& now, const metaped::Worn& x) { return wornNow(p, now, x); };
    auto takeOff = [&](bool clothes) {
        const std::vector<metaped::Worn> on = everyPiece(p);
        int took = 0;
        for (const metaped::Worn& x : on)
            if (x.item && std::find(off.begin(), off.end(), x.item) != off.end() && metaped::covers(x.cat) == clothes && metaped::removeItem(p, x.item, nullptr)) ++took;
        if (took) for (int i = 0; i < 3; ++i) WAIT(0);
        n += took;
    };
    takeOff(false);
    // 1.3.2 (Nate's log after a load: "Intense Dark Brown ... haircolor", then "Cecilia Chop ... hair": the hair took the
    // colour away): hair colours go on last
    std::vector<metaped::Worn> ordered = add;
    std::stable_sort(ordered.begin(), ordered.end(), [](const metaped::Worn& a, const metaped::Worn& b) { return putRank(a.cat) < putRank(b.cat); });  // 1.3.9: a headband after its hair
    std::stable_partition(ordered.begin(), ordered.end(), coversFirst);
    const bool colour = std::any_of(ordered.begin(), ordered.end(), [](const metaped::Worn& x) { return metaped::name(x.cat) == "haircolor"; });
    askFor(p, ordered);
    auto filesIn = [&](const metaped::Worn& x) {  // false: not in time, for the end
        metaped::PieceKey k;
        return !plainKey(p, x, &k) || loadAll({k}, std::max(0.0, t0 + kDressWait - util::now()), p, nullptr)[0] != 0;
    };
    for (const metaped::Worn& x : ordered)  // the clothes' files, before the look's own come off
        if (coversFirst(x) && alive(p)) filesIn(x);
    if (alive(p)) takeOff(true);
    auto putOn = [&](const metaped::Worn& x) {
        const uint32_t pack = catalog(x.item) ? 0 : uint32_t(x.key.lo >> 32);
        metaped::PieceKey k = x.key;
        exactKeyOf(p, x, &k);
        return wearOnPed(p, who, x.item, itemName(x.item), true, pack, &x) || (x.keyAt >= 0 && wearKeys(p, {k}, nullptr) > 0);  // by the key it went on with last time
    };
    std::vector<metaped::Worn> later;
    double dressedAt = 0;
    for (const metaped::Worn& x : ordered) {
        if (!alive(p)) break;
        if (!dressedAt && !coversFirst(x)) dressedAt = util::now();
        if (isOn(everyPiece(p), x)) continue;
        g_unjamFailed = true;  // a refused one isn't worked on now
        if (filesIn(x) && putOn(x)) ++n;
        else later.push_back(x);
    }
    if (!later.empty() && alive(p)) {
        const std::vector<metaped::Worn> had = everyPiece(p);
        int more = 0;
        g_unjamFailed = false;
        for (const metaped::Worn& x : later) {
            if (!alive(p)) break;
            if (isOn(everyPiece(p), x) || putOn(x)) ++n, ++more;
            else util::log("wardrobe: %08X didn't go back on over %s's look", x.item, who.c_str());
        }
        // one that went on late can have taken off what goes over it (a hairstyle and its headband)
        for (const metaped::Worn& x : ordered)
            if (more && alive(p) && isOn(had, x) && !isOn(everyPiece(p), x)) putOn(x);
    }
    if (colour) redrawHairColour(p);
    if (add.size() > 1)
        util::log("wardrobe: %s dressed over the look: covered after %.2f s, all %zu pieces after %.2f s, %zu of them left for the end", who.c_str(),
                  std::max(0.0, dressedAt - t0), add.size(), util::now() - t0, later.size());
    return n;
}
bool dressFromWardrobe(bool keepStory) {
    const std::string who = controlledName(game::me());
    if (who != "Jason" && who != "Lucia") return false;
    const int keepWho = g_who;
    g_who = who == "Jason" ? 1 : 2;
    const Look look = finishLook(keepStory, {}, {});
    g_who = keepWho;
    return look == Look::Live || look == Look::Respawned;
}
int pedClothingMenu() {
    static int id = -1;  // made on first use: Peds and the NPC Inspector link here, and Peds is built before the Wardrobe
    if (id < 0) id = ui::create("Clothing", "wardrobe_ped");
    return id;
}
void pedClothingFor(const Ped& p, const std::string&) {
    g_liveMode = Live::Npc;
    g_npc = p;
    if (g_liveCat >= 0) ui::get(g_liveCat).filter.clear();
}
// Saved Character Looks (Peds, 0.10.1): a starred look on a ped you spawned, or on you as that model.
void wearCharacterLook(const Ped& p, int index) { lookOnPed(p, pedLabel(p), index, false); }
void becomeInLook(uint64_t model, int index) {
    const std::string label = models::prettyName(peds::nameOf(model));
    if (!game::modelIsPed(model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    keepOff("you became a saved look");
    if (!game::setPlayerModel(model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
    for (int i = 0; i < 20 && !alive(game::me()); ++i) WAIT(100);
    const Ped me = game::me();
    if (animals::controlling()) animals::becameAnimal(me);
    lookOnPed(me, pedLabel(me), index, false);
}
// Simulator and lab: the pages' jobs, on the ped given (the NPC side).
void testPedWear(const Ped& p, uint32_t id) {
    pedClothingFor(p, "");
    const CatItem* c = catalog(id);
    livePut(id, c ? label(*c) : util::fmt("%08X", id));
}
void testPedTakeOff(const Ped& p, uint32_t id) {
    pedClothingFor(p, "");
    uint32_t cat = 0;
    for (const Piece& q : piecesOn(p)) if (q.item == id) cat = q.cat;
    liveOff(id, cat, pieceName(id, cat));
}
void testWearTheirs(const Ped& p) { pedClothingFor(p, ""); liveWearTheirs(); }
void testPedStrip(const Ped& p) { pedClothingFor(p, ""); const std::string who = pedLabel(p); jobs::post("Taking clothes off", [p, who] { stripPed(p, who); }); }
void testPedLook(const Ped& p, int index) {
    pedClothingFor(p, "");
    const std::string who = pedLabel(p);
    stateOf(p).keep = g_liveKeep = false;
    jobs::post("Dressing", [p, who, index] { lookOnPed(p, who, index, false); });
}
int testPedLastLook(const Ped& p) { return lastLook(p); }
std::vector<std::pair<uint32_t, std::string>> testRows() {  // one piece of every row of the Wardrobe (Clothing, Hair & Body)
    std::vector<std::pair<uint32_t, std::string>> v;
    for (int c = 0; c < kCatCount; ++c)
        for (int i = 0; i < kItemCount; ++i)
            if (kItems[i].cat == c && !isBody(kItems[i].id)) { v.push_back({kItems[i].id, std::string(kCats[c].group ? "body:" : "clothing:") + kCats[c].name}); break; }
    return v;
}
std::vector<uint32_t> testShopHair() {  // beta 10
    std::vector<uint32_t> v;
    for (int i = 0; i < kItemCount; ++i) if (std::string(kCats[kItems[i].cat].name) == "Hairstyles") v.push_back(kItems[i].id);
    return v;
}
// 1.3.9, the game's people: every row of theirs (list, group, name, item, 1 men 2 women 0 both), who brings each in, and the
// lists' own rows for a body (what the page shows).
void testPeople(std::vector<std::vector<std::string>>* rows) {
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& x = kExtras[i];
        if (x.kind == kExtraPerson) rows->push_back({kCats[x.cat].name, kStr[x.variant], kStr[x.name], util::fmt("%08X", x.item), util::fmt("%d", x.gender), util::fmt("%08X", x.pack)});
    }
}
std::vector<uint64_t> testPinsOf(uint32_t item) { return kitPins(item); }
std::vector<uint64_t> testLikely(uint32_t item) { return likelyWearers(item, game::me()); }
void testForget() { g_wearerOf.clear(), g_wearerRead = false, g_searched.clear(), g_kitFailed.clear(), g_pins.clear(), g_theirKey.clear(); }  // as after a restart
bool testPinsSorted() { return std::is_sorted(kKitPins, kKitPins + kKitPinCount, [](const KitPin& a, const KitPin& b) { return a.item < b.item; }); }
int testPeopleKept(const std::function<void()>& build, uint32_t id, bool on) {  // what a wardrobe pick does around its build
    const std::vector<metaped::Worn> were = peoplesOn(game::me());
    build();
    return peoplesBack(were, id, on, "test");
}
void testBothGenders(bool on) { g_allGenders = on; }
void testForgetKits() { g_theirKey.clear(), g_pinsNoUse = false, g_kitFailed.clear(), g_neverLoaded.clear(), g_notLoadedSaid.clear(), g_pins.clear(); }
bool testIsCatalog(uint32_t item) { return catalog(item) != nullptr; }
bool testCatalogColour(uint32_t item) { const CatItem* c = catalog(item); return c && std::string(kCats[c->cat].name) == "Hair Color"; }
std::string testStoryOutfit() { reload(); return storySaveList(); }
int testSlotCount(const std::string& which) { return slotCount(which); }
void testAddSlots(const std::string& which) { addSlots(which); }  // what Save Current As writes (0.11.0: 1:1)
void testApplyStoryList(const std::string& list) { applyList(list, "the test outfit"); }
void testRestoreStoryOutfit() { restoreStoryOutfit(); }
// Body Layers (0.12.1): its rows as built now, and one selected (by its label)
int testLayersReads() { return g_layersReads; }
// body_layers.ini read again, as at the next game start: how many layers it keeps off
int testReloadLayers() { loadLayers(); return int(g_layersOff.size()); }
bool testLayers(std::vector<std::string>* rows, const std::string& select) {
    bool found = select.empty();
    ui::push(g_layersMenu);
    for (const ui::Item& it : ui::get(g_layersMenu).items) {
        if (rows) rows->push_back(it.label);
        if (!found && it.label == select && it.fn) found = true, it.fn();
    }
    ui::pop();
    return found;
}
// Wearing Now's take-off on Jason or Lucia (0.12.1: a costume comes off with its head)
void testStoryLiveOff(uint32_t item) {
    uint32_t cat = 0;
    for (const Piece& q : piecesOn(persPed())) if (q.item == item) cat = q.cat;
    storyLiveOff(item, cat, itemName(item));
}
void testPedRestore(const Ped& p) { pedClothingFor(p, ""); const std::string who = pedLabel(p); jobs::post("Putting clothes back", [p, who] { restorePed(p, who); }); }
void testPedKeep(const Ped& p, bool on) {
    pedClothingFor(p, "");
    stateOf(p).keep = g_liveKeep = on;
    if (on) { const std::string who = pedLabel(p); jobs::post("Taking clothes off", [p, who] { stripPed(p, who); }); }
}
bool testPedSaveOutfit(const Ped& p, int slot) { return saveOutfit(p, slot, nullptr); }
void testPedWearOutfit(const Ped& p, int slot) {
    pedClothingFor(p, "");
    wearSlot(slot);  // the page's own path: dressed, or swapped for the slot's model
}
void testSelfWearOutfit(int slot) {
    g_liveMode = Live::Self;
    wearSlot(slot);  // as from the Wardrobe while you're a model
}
std::string testPedOutfitValue(const Ped& p, int slot) {
    util::Ini ini;
    ini.load(outfitsPath());
    (void)p;
    return ini.get(slotKey(slot));
}
void testDressLikeMe(const Ped& p) {
    const Ped me = game::me();
    const Outfit o = capture(me, game::modelOf(me) == game::modelOf(p));
    const std::string who = pedLabel(p);
    jobs::post("Dressing", [p, who, o] { dressPedIn(p, who, o, "your clothes"); });
}
int testPedState(const Ped& p, int what) {  // 0 saved pieces, 1 added pieces, 2 states kept
    if (what == 2) return int(g_peds.size());
    auto it = g_peds.find(pedKey(p));
    if (it == g_peds.end()) return -1;
    return what == 0 ? (it->second.snapped ? int(it->second.original.size()) : -1) : int(it->second.added.size());
}

// ---- Saved NPCs (Model Changer > Saved NPCs, 0.10.1) ----------------------------------------------------------------------
// woxa99's idea (pull request #20: twenty slots that save a nearby NPC and spawn it again in the same outfit), built on
// the outfit code above instead of the pull request's own: it kept one outfit hash per NPC (read through an unnamed
// native) and asked the game's outfit task for it again, so an NPC wearing a mix of pieces, which has no such hash,
// came back in its model's default clothes. Here the outfit is every piece by its key, as Wardrobe > Outfits saves it.
// The engine\saved_npcs.ini: "npc.N = <model name>|<outfit>" (encode()); nothing after the bar when the ped's clothes
// couldn't be saved piece by piece: it comes back in its model's own look.
namespace {
std::wstring savedNpcsPath() { return util::dataDir() + L"saved_npcs.ini"; }
struct SavedNpc {
    uint64_t model = 0;
    Outfit o;
};
// ---- which look a ped wears (models with looks: the prison's m_int_prolo_f_00 has 72) --------------------------------
// The game doesn't say which look a ped wears, and its clothes have no keys of their own, so a look can only be told by
// its pieces. Each look's pieces are learned once per model, on a hidden ped (learnLooks), and kept in
// The engine\look_items.ini ("<model key>.<look> = item,item,..."), so only the first save of a model waits; then the look
// holding all of a ped's pieces is chosen, or the closest one (bestLook). Looks are only ever tried on that hidden ped,
// never on a ped you see or on you. In game, 2026-12-09: trying looks on the spawned ped (and on you, for Become Them)
// one by one at a second each, 17 at a time, was slow and visible, and found nothing.
std::set<uint64_t> g_looksLearned;  // models whose loaded looks were learned this session (look_items.ini holds the rest)
bool g_lookFileRead = false;
std::wstring lookItemsPath() { return util::dataDir() + L"look_items.ini"; }
std::vector<uint32_t> itemsOn(const Ped& p) {
    std::vector<uint32_t> v;
    for (const Piece& q : piecesOn(p)) v.push_back(q.item);
    return itemSet(v);
}
void readLookFile() {
    if (g_lookFileRead) return;
    g_lookFileRead = true;
    util::Ini ini;
    ini.load(lookItemsPath());
    for (const auto& [k, v] : ini.kv) {
        const size_t dot = k.find('.');
        if (dot == std::string::npos) continue;
        const uint64_t model = strtoull(k.substr(0, dot).c_str(), nullptr, 16);
        const int look = atoi(k.c_str() + dot + 1);
        std::vector<uint32_t> items;
        for (const std::string& h : util::split(v, ','))
            if (const uint32_t it = uint32_t(strtoul(util::trim(h).c_str(), nullptr, 16))) items.push_back(it);
        if (model && look >= 0 && !items.empty()) g_lookItems[model][look] = itemSet(items);
    }
}
void writeLookFile(uint64_t model) {
    util::Ini ini;
    ini.load(lookItemsPath());
    for (const auto& [look, items] : g_lookItems[model]) {
        std::string v;
        for (uint32_t it : items) v += (v.empty() ? "" : ",") + util::fmt("%08X", it);
        ini.set(util::fmt("%016llX.%d", (unsigned long long)model, look), v);
    }
    ini.save(lookItemsPath(), "# Outfit & Body Manager: the pieces of each look of a model (Model Changer > Saved NPCs learns them once): <model key>.<look> = items\n");
}
// The look of `model` whose pieces hold all of `loose`; else the one sharing the most of them (*exact false), at least
// half. -1: none.
int bestLook(uint64_t model, const std::vector<uint32_t>& loose, bool* exact, int* shared) {
    *exact = false;
    *shared = 0;
    const auto m = g_lookItems.find(model);
    if (m == g_lookItems.end() || loose.empty()) return -1;
    const std::vector<uint32_t> want = itemSet(loose);
    int best = -1;
    size_t bestCommon = 0, bestExtra = SIZE_MAX;
    for (const auto& [look, have] : m->second) {
        size_t common = 0;
        for (uint32_t x : want) common += std::binary_search(have.begin(), have.end(), x) ? 1 : 0;
        const size_t extra = have.size() - common;
        if (common > bestCommon || (common == bestCommon && common && extra < bestExtra)) best = look, bestCommon = common, bestExtra = extra;
    }
    if (best < 0 || bestCommon * 2 < want.size()) return -1;
    *exact = bestCommon == want.size();
    *shared = int(bestCommon);
    return best;
}
// Worker fiber: the pieces of each look of the model whose files are in (a ped near you wears one of them), learned on
// a hidden ped of the model: invisible (the game's async create makes it so), without collision, frozen, 25 m under
// you, deleted again. Each look takes a few frames: it goes on at once when its files are in.
void learnLooks(const Ped& like) {
    const uint64_t model = game::modelOf(like);
    if (g_looksLearned.count(model)) return;
    std::vector<int> todo;
    std::string why;
    if (!looks::loaded(like, &todo, &why)) { util::log("saved npc: the looks of %s can't be read: %s", pedLabel(like).c_str(), why.c_str()); return; }
    auto& known = g_lookItems[model];
    todo.erase(std::remove_if(todo.begin(), todo.end(), [&](int i) { return known.count(i) > 0; }), todo.end());
    g_looksLearned.insert(model);
    if (todo.empty()) return;
    const Ped me = game::me();
    Vector3 pos = game::coords(me);
    pos.z -= 25.f;  // 0.13.1: made under you, as Wear Their Look's hidden ped: never a stranger beside you for a frame
    game::loadModel(model, 6000);
    Ped h;
    const bool ok = game::createHelperPed(model, pos, game::heading(me), &h);
    game::releaseModel(model);
    if (!ok || !game::exists(h)) { util::log("saved npc: no ped of %s could be made to learn its looks", pedLabel(like).c_str()); return; }
    ENTITY::SET_ENTITY_AS_MISSION_ENTITY(h, TRUE, TRUE);
    ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
    ENTITY::SET_ENTITY_COLLISION(h, FALSE, FALSE, FALSE);
    ENTITY::SET_ENTITY_INVINCIBLE(h, TRUE);
    game::teleport(h, pos);
    ENTITY::FREEZE_ENTITY_POSITION(h, TRUE);
    const double t0 = util::now();
    std::vector<uint32_t> prev = itemsOn(h);
    int learned = 0;
    for (int i : todo) {
        if (!game::exists(h) || util::now() - t0 > 30.0) break;
        std::string w;
        if (looks::wear(h, i, &w) != looks::Result::Done) continue;
        ENTITY::SET_ENTITY_VISIBLE(h, FALSE);
        // the look lands a frame or two later: wait for the pieces to change (at most 0.5 s: two looks can be alike)
        std::vector<uint32_t> now = prev;
        for (const double until = util::now() + 0.5; now == prev && util::now() < until;) { WAIT(0); now = itemsOn(h); }
        if (now == prev) continue;  // nothing changed in time: not recorded, rather than filed with the last look's pieces
        WAIT(50);
        now = itemsOn(h);
        if (!now.empty()) known[i] = now, ++learned;
        prev = now;
    }
    Ped gone = h;
    game::deleteEntity(gone);
    writeLookFile(model);
    util::log("saved npc: learned %d of %zu loaded looks of %s in %.1f s", learned, todo.size(), pedLabel(like).c_str(), util::now() - t0);
}

// saved_npcs.ini, read at most once a second (and again after the engine writes it). Each slot used to read the whole file
// again: the Peds page counted the slots in use once a second (up to 200 reads of a file of up to 200 outfits each time),
// and the Saved NPCs page read it three times per slot.
double g_npcIniAt = -1;  // when it was read (-1: read it again)
int g_npcIniReads = 0;   // reads this session (the simulator checks a page reads it once)
const util::Ini& savedNpcIni() {
    static util::Ini ini;
    const double now = util::now();
    if (g_npcIniAt < 0 || now - g_npcIniAt > 1.0 || now < g_npcIniAt) {
        ini = util::Ini{};
        ini.load(savedNpcsPath());
        g_npcIniAt = now;
        ++g_npcIniReads;
    }
    return ini;
}
SavedNpc readSavedNpc(int slot, bool outfit = true) {
    SavedNpc s;
    const std::string v = savedNpcIni().get(util::fmt("npc.%d", slot));
    const size_t bar = v.find('|');
    const std::string id = util::trim(bar == std::string::npos ? v : v.substr(0, bar));
    s.model = id.empty() ? 0 : modelOfId(id);
    if (outfit && s.model && bar != std::string::npos) s.o = decode(v.substr(bar + 1));
    return s;
}
}  // namespace

// What p wears, as an outfit that can be put on another ped of its model (Saved NPCs, Copy Nearest NPC). Clothes with no
// key of their own (a model with looks) only come back as the look they belong to: which one, from the pieces
// (learnLooks, bestLook). The first time for a model its looks are learned, once. exact/shared: how well the look fits.
static Outfit npcOutfit(const Ped& p, const char* tag, bool* exactOut, int* sharedOut) {
    Outfit o = capture(p);
    bool exact = false;
    int shared = 0;
    if (o.look < 0 && !o.kept.empty() && looks::count(p) > 0) {
        const size_t pieces = itemSet(o.kept).size();
        readLookFile();
        const uint64_t model = game::modelOf(p);
        int look = bestLook(model, o.kept, &exact, &shared);
        if (!exact && !g_looksLearned.count(model)) {
            util::notify(i18n::tr("%s: learning its model's looks (once, a few seconds)...").c_str(), pedLabel(p).c_str());
            learnLooks(p);
            look = bestLook(model, o.kept, &exact, &shared);
        }
        if (look >= 0 && alive(p)) {
            if (exact) {
                o = capture(p);  // knows the look now: what of it was taken off, and the keyed pieces on top
                if (o.look < 0) o.look = look;
            } else {
                o.look = look;   // the closest look: the pieces it doesn't have can't be put back
                o.kept.clear();
            }
            util::log("%s: %s wears %s look %d (%d of %zu pieces)", tag, pedLabel(p).c_str(), exact ? "" : "about", look, shared, pieces);
        }
    }
    if (exactOut) *exactOut = exact;
    if (sharedOut) *sharedOut = shared;
    return o;
}

bool saveNpc(const Ped& p, int slot, std::string* what) {
    std::string w;
    if (!what) what = &w;
    if (slot < 1 || slot > savedNpcSlots()) { *what = "No such slot"; return false; }
    if (!alive(p)) { *what = i18n::tr("That ped is gone"); return false; }
    bool exact = false;
    int shared = 0;
    const std::string tag = util::fmt("saved npc %d", slot);
    {
        std::string items;
        for (const Piece& q : piecesOn(p)) items += util::fmt(" %08X", q.item);
        util::log("%s: ped %llX:%llX wears%s", tag.c_str(), (unsigned long long)p.a, (unsigned long long)p.b, items.c_str());
    }
    Outfit o = npcOutfit(p, tag.c_str(), &exact, &shared);
    o.exact = everyPiece(p);  // 0.11.0: every piece, put back 1:1 after the look and keys
    util::log("%s: 1:1: %s", tag.c_str(), pieceList(o.exact).c_str());
    util::Ini ini;
    ini.load(savedNpcsPath());
    ini.set(util::fmt("npc.%d", slot), modelId(p) + "|" + encode(o));
    g_npcIniAt = -1;
    if (!ini.save(savedNpcsPath(), "# Outfit & Body Manager saved NPCs (Model Changer > Saved NPCs): npc.N = model|outfit, the outfit written as in outfits.ini\n")) {
        *what = i18n::tr("Couldn't write saved_npcs.ini");
        return false;
    }
    util::log("saved npc %d: %s (%s): look %d, %zu pieces, %zu look pieces off, %zu that can't be saved", slot, pedLabel(p).c_str(),
              modelId(p).c_str(), o.look, o.keys.size(), o.minus.size(), o.kept.size());
    if (o.empty()) *what = util::fmt(i18n::tr("%s, in its own look (its clothes can't be saved piece by piece)").c_str(), pedLabel(p).c_str());
    else if (o.look >= 0 && !exact && shared) *what = util::fmt(i18n::tr("%s in look %d, the closest of its looks").c_str(), pedLabel(p).c_str(), o.look);
    else if (o.look >= 0) *what = util::fmt(i18n::tr("%s in look %d").c_str(), pedLabel(p).c_str(), o.look);
    else *what = util::fmt(i18n::tr("%s with %d pieces").c_str(), pedLabel(p).c_str(), o.pieces());
    return true;
}
uint64_t savedNpcModel(int slot) { return readSavedNpc(slot, false).model; }
int testSavedNpcReads() { return g_npcIniReads; }  // the simulator
int g_npcSlots = 0;  // read once (the Peds page shows it every frame)
int savedNpcSlots() {
    if (!g_npcSlots) {
        util::Ini ini;
        ini.load(savedNpcsPath());
        g_npcSlots = std::max(kSavedNpcs, std::min(200, ini.geti("count", kSavedNpcs)));
    }
    return g_npcSlots;
}
void addSavedNpcSlots() {
    util::Ini ini;
    ini.load(savedNpcsPath());
    const int n = g_npcSlots = std::min(200, savedNpcSlots() + 10);
    ini.seti("count", n);
    g_npcIniAt = -1;
    ini.save(savedNpcsPath(), "# Outfit & Body Manager saved NPCs (Model Changer > Saved NPCs): npc.N = model|outfit, the outfit written as in outfits.ini\n");
    util::notify(i18n::tr("%d Saved NPC slots").c_str(), n);
}
bool clearSavedNpc(int slot) {
    if (slot < 1 || slot > savedNpcSlots()) return false;
    util::Ini ini;
    ini.load(savedNpcsPath());
    ini.set(util::fmt("npc.%d", slot), "");
    g_npcIniAt = -1;
    return ini.save(savedNpcsPath(), "# Outfit & Body Manager saved NPCs (Model Changer > Saved NPCs): npc.N = model|outfit, the outfit written as in outfits.ini\n");
}
std::string savedNpcLabel(int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!s.model) return "";
    const std::string who = models::prettyName(peds::nameOf(s.model));
    return s.o.look >= 0 ? util::fmt(i18n::tr("%s, look %d").c_str(), who.c_str(), s.o.look) : who;
}
std::string savedNpcSummary(int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!s.model) return "";
    const std::string who = models::prettyName(peds::nameOf(s.model));
    if (s.o.empty()) return util::fmt(i18n::tr("%s, in its own look").c_str(), who.c_str());
    if (!s.o.exact.empty()) return util::fmt(i18n::tr("%s: %d pieces, saved 1:1").c_str(), who.c_str(), int(s.o.exact.size()));
    return s.o.look >= 0 ? util::fmt(i18n::tr("%s: look %d and %d more").c_str(), who.c_str(), s.o.look, int(s.o.keys.size()))
                         : util::fmt(i18n::tr("%s: %d pieces").c_str(), who.c_str(), int(s.o.keys.size()));
}
// You become the saved person: their model (the Model Changer's way, so Restore Original Character brings you back),
// then their outfit, as wearing an Outfits slot of another model does (becomeIn).
void becomeSavedNpc(int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!s.model) return util::notify(i18n::tr("Saved NPC %d is empty").c_str(), slot);
    keepOff("you became a saved NPC");
    if (!s.o.empty()) return becomeIn(s.model, s.o, util::fmt(i18n::tr("saved NPC %d").c_str(), slot));
    const std::string label = models::prettyName(peds::nameOf(s.model));  // saved in its model's own look
    if (!game::modelIsPed(s.model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    if (game::modelOf(game::me()) == s.model)
        return util::notify(i18n::tr("You're already %s, and this slot has no look of its own: save it again (Right) to keep its look").c_str(), label.c_str());
    if (!game::setPlayerModel(s.model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
    if (animals::controlling()) animals::becameAnimal(game::me());
    util::notify("You are now %s", label.c_str());
}
// Copy Nearest NPC (Peds): you become a copy of p, its model in what it wears, the way Become Them does it. p itself is
// left alone, so this works on a story mission's own cast too, which can't be taken over (game::npcRefused).
void becomeCopyOf(const Ped p) {
    if (!alive(p)) return util::notify("%s", i18n::tr("That ped is gone").c_str());
    const uint64_t model = game::modelOf(p);
    const std::string label = models::prettyName(peds::nameOf(model));
    if (!game::modelIsPed(model)) return util::notify("%s is not a ped model in this game build", label.c_str());
    const Outfit o = npcOutfit(p, "copy npc", nullptr, nullptr);
    keepOff("you became a copy of an NPC");
    util::log("copy npc: %s (%s): look %d, %zu pieces", pedLabel(p).c_str(), modelId(p).c_str(), o.look, o.keys.size());
    if (!o.empty()) {
        becomeIn(model, o, util::fmt(i18n::tr("a copy of %s").c_str(), label.c_str()));
    } else {
        if (!game::setPlayerModel(model)) return util::notify("The game didn't switch to %s (ViceHook.log)", label.c_str());
        if (animals::controlling()) animals::becameAnimal(game::me());
    }
    util::notify(i18n::tr("You are now a copy of %s: Restore Original Character brings you back").c_str(), label.c_str());
}
void dressSavedNpc(const Ped& p, int slot) {
    const SavedNpc s = readSavedNpc(slot);
    if (!alive(p) || game::modelOf(p) != s.model) return;
    if (s.o.empty()) {  // only its model was saved (before 0.10.1's looks, or clothes no look holds): its own look
        if (!s.o.kept.empty()) util::notify(i18n::tr("%s: this slot has no look of its own: save it again (Right) to keep its look").c_str(), pedLabel(p).c_str());
        return;
    }
    pedClothingFor(p, "");  // NPC Inspector > Clothing shows this ped, as after any spawn
    dressPedIn(p, pedLabel(p), s.o, util::fmt(i18n::tr("saved NPC %d").c_str(), slot));
}

// 1.4.1, for the Clothing Scan of the test builds (clothes_scan.cpp)
bool ofDetail(const metaped::Worn& x);  // below
int scanKind(const metaped::Worn& x) {
    if (!x.item || !x.cat) return -1;
    if (ofDetail(x)) return 1;
    if (bodyPiece(x.item, x.cat) || metaped::hair(x.cat) || haircolour::placeKind(x.cat) >= 0 || personGroup(x.item, x.cat) >= 0) return -1;
    const places::Place* p = places::find(x.cat);
    return p && p->kind != places::Kind::Item ? -1 : 0;
}
int listed(uint32_t item, uint32_t pack) {
    if (catalog(item)) return !pack || pack == 0x44E21C90u ? 2 : 1;
    if (extra(item, pack)) return 2;
    return extra(item) ? 1 : 0;
}

#if OBM_CLOTHES_SCAN
// The pieces nobody is known to wear yet.
std::set<uint32_t> nobodys() {
    std::set<uint32_t> v;
    for (int i = 0; i < kExtraCount; ++i)
        if ((kExtras[i].kind == kExtraNpcKit || kExtras[i].kind == kExtraPerson) && kitPins(kExtras[i].item).empty()) v.insert(kExtras[i].item);
    return v;
}
// Worker: brings model's kit in and takes the pieces the game knows then out of `left`; they're kept as model's. How many.
int whoWears(uint64_t model, std::set<uint32_t>* left, std::vector<uint32_t>* found) {
    if (!wearlook::grownBody(model) || looks::pinKit(model, nullptr) <= 0) return -1;
    const double most = kitIn(model) < 0 ? kSearchBlind : kSearchOne;
    for (const double t0 = util::now(); util::now() - t0 < most && kitIn(model) != 1;) WAIT(50);
    std::vector<std::pair<uint32_t, uint64_t>> v;
    int n = 0;
    for (auto it = left->begin(); it != left->end();) {
        if (++n % 2000 == 0) WAIT(0);
        if (metaped::itemFits(*it, 0) == 1 || metaped::itemFits(*it, 1) == 1) {
            v.push_back({*it, model});
            it = left->erase(it);
        } else {
            ++it;
        }
    }
    whoFound(v);
    if (found) for (const auto& x : v) found->push_back(x.first);
    return int(v.size());
}
#endif

// ---- Spawn by Hash (0.12.0): any piece by its item hash ----------------------------------------------------------
// 1 a catalog piece, 2 a piece outside the catalog (Extra Pieces), 0 unknown to the engine (the game may still have it).
void stopLooking() { g_stopLooking = true; }
int itemKind(uint32_t id) { return catalog(id) ? 1 : extra(id) ? 2 : 0; }
std::string itemLabel(uint32_t id) {
    if (const CatItem* c = catalog(id)) return label(*c);
    if (const ExtraItem* x = extra(id)) return xlabel(*x);
    return studio::pieceLabel(id);  // 2.0.0 beta 15: one only the studio has a name for
}
std::string itemGroup(uint32_t id) {
    const CatItem* c = catalog(id);
    if (!c && !personPiece(id)) return extra(id) ? i18n::tr("Extra Pieces") : std::string();
    return catTitle(listOf(id), whoMale() != 0);
}
// Jason or Lucia you control: the Wardrobe's own path (in their wardrobe, so it stays; a piece the game won't add goes on
// their live look). Anyone else (a model you became, a spawned or selected ped): the live look, as the NPC pages do.
void wearItem(const Ped& p, uint32_t id) {
    if (!alive(p)) return util::notify("No one to dress");
    const std::string name = itemLabel(id).empty() ? util::fmt("Item %08X", id) : itemLabel(id);
    if (p == game::me() && storyPedNow(p)) {
        const ExtraItem* x = catalog(id) ? nullptr : extra(id);
        if (!x) return setPiece(id, name, true);
        const Ped sp = persPed();
        const std::string who = whoLabel();
        const uint32_t pack = x->pack;
        jobs::post("Dressing", [sp, who, id, name, pack] { if (wearOnPed(sp, who, id, name, false, pack)) drawnAnew(sp, id, name, false); });
        return;
    }
    wearOn(p, id);
}
void takeOffItem(const Ped& p, uint32_t id) {
    if (!alive(p)) return util::notify("No one to dress");
    const std::string name = itemLabel(id).empty() ? util::fmt("Item %08X", id) : itemLabel(id);
    if (p == game::me() && storyPedNow(p)) return setPiece(id, name, false);
    pedClothingFor(p, "");
    uint32_t cat = 0;
    for (const Piece& q : piecesOn(p)) if (q.item == id) cat = q.cat;
    if (!cat) return util::notify(i18n::tr("%s isn't wearing %s").c_str(), pedLabel(p).c_str(), name.c_str());
    liveOff(id, cat, pieceName(id, cat));
}
// Pieces whose name has every word of `text` (catalog first, then Extra Pieces), at most `most`.
std::vector<std::pair<uint32_t, std::string>> findItems(const std::string& text, size_t most) {
    std::vector<std::pair<uint32_t, std::string>> out;
    std::vector<std::string> words;
    for (const std::string& w : util::split(util::lower(util::trim(text)), ' ')) if (!w.empty()) words.push_back(w);
    if (words.empty()) return out;
    auto matchesLower = [&words](const std::string& l) {
        for (const std::string& w : words) if (l.find(w) == std::string::npos) return false;
        return true;
    };
    auto matches = [&](const std::string& n) { return matchesLower(util::lower(n)); };
    std::set<uint32_t> seen;
    for (int i = 0; i < kItemCount && out.size() < most; ++i)
        if (matchesLower(cname(i)) && seen.insert(kItems[i].id).second) out.emplace_back(kItems[i].id, label(kItems[i]));
    for (int i = 0; i < kExtraCount && out.size() < most; ++i) {
        if (kExtras[i].kind == kExtraPhone || plainShape(kExtras[i]) || seen.count(kExtras[i].item)) continue;
        if (matchesLower(xname(i, true)) && seen.insert(kExtras[i].item).second) out.emplace_back(kExtras[i].item, xname(i));
    }
    // then the pieces of an Extra Pieces group whose name has every word ("tactical", "novelty masks")
    for (int i = 0; i < kThemeItemCount && out.size() < most; ++i) {
        const ThemeItem& t = kThemeItems[i];
        if (!matches(kThemes[t.theme]) || seen.count(t.item)) continue;
        const CatItem* c = t.extra ? nullptr : catalog(t.item);
        const ExtraItem* x = t.extra ? extra(t.item, t.pack) : nullptr;
        if ((c || (x && !plainShape(*x))) && seen.insert(t.item).second) out.emplace_back(t.item, c ? label(*c) : xlabel(*x));
    }
    return out;
}

void testWear(uint32_t id) {
    const CatItem* c = catalog(id);
    setPiece(id, c ? label(*c) : util::fmt("%08X", id), true);
}
// Player > Armour Vest (0.11.0): whether p is Jason or Lucia (the Wardrobe's own test, by the controlled character's
// name), and one catalog piece onto any ped's live look (the NPC pages' path), without moving those pages' target.
bool isStoryCharacter(const Ped& p) { return game::exists(p) && storyPedNow(p); }
void wearOn(const Ped& p, uint32_t id) {
    if (!alive(p)) return;
    const CatItem* c = catalog(id);
    const std::string name = c ? label(*c) : util::fmt("%08X", id);
    const std::string who = pedLabel(p);
    jobs::post((i18n::tr("Dressing") + " " + who).c_str(), [p, who, id, name] { wearOnPed(p, who, id, name); });
}
void testRemove(uint32_t id) {
    const CatItem* c = catalog(id);
    setPiece(id, c ? label(*c) : util::fmt("%08X", id), false);
}
// The simulator (#76 / #89): whether the story character's lists show a piece, with Both Genders on or off, and the
// row's name; whether a ped's lists (NPC Inspector, a model) show it for a body; whose wardrobe the menu works on.
bool testListed(uint32_t id, bool both) {
    reload();
    const bool keep = g_allGenders;
    g_allGenders = both;
    const CatItem* c = catalog(id);
    const bool r = c && fits(*c);
    g_allGenders = keep;
    return r;
}
std::string testRowName(uint32_t id, bool both) { const CatItem* c = catalog(id); return c ? label(*c) + genderTag(*c, both) : std::string(); }
bool testPedListed(uint32_t id, bool male, int key) { const CatItem* c = catalog(id); return c && genderFits(*c, male, key); }
int testWhoMale() { return whoMale(); }
// The simulator (0.11.0): extra pieces by kind, one put on Jason's or Lucia's live look by key, and a phone case.
bool testListed(uint32_t id) { return catalog(id) || extra(id); }
// 2.0.0 beta 19: the plain shapes: the pieces, how many rows are left out, how many a page, a group or the search still lists, and how many
// of the pieces left out by everything have no name any more. kept: rows of the same pieces that bring their colors (another version).
ShapeCount testShapes() {
    ShapeCount n;
    n.items.assign(std::begin(kPlainShapes), std::end(kPlainShapes));
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& x = kExtras[i];
        n.rows += plainShape(x);
        n.kept += !plainShape(x) && x.kind == kExtraNpcKit && std::binary_search(n.items.begin(), n.items.end(), x.item);
        n.nameless += plainShape(x) && (itemName(x.item).empty() || !extra(x.item, x.pack));
        if (!plainShape(x)) continue;
        for (const auto& f : findItems(xname(i), 100000)) n.found += f.first == x.item && xname(i) == f.second;
    }
    for (int m = 0; m < 2; ++m) for (int b = 0; b < 2; ++b) {
        const ExtraLists& l = extraLists(true, m == 1, b == 1, m == 1 ? 1 : 0);
        for (const auto& [page, rows] : l.rows) for (int i : rows) n.listed += plainShape(kExtras[i]), ++n.all;
        for (const auto& t : l.themes) for (int i : t) if (const ThemeItem& ti = themeItemAt(i); ti.extra) if (const ExtraItem* x = extra(ti.item, ti.pack)) n.listed += plainShape(*x);
    }
    return n;
}
int testExtraCount(int kind) { int n = 0; for (int i = 0; i < kExtraCount; ++i) n += kExtras[i].kind == kind; return n; }
uint32_t testExtraPick(int kind, int gender, uint32_t* pack) {
    for (int i = 0; i < kExtraCount; ++i)
        if (kExtras[i].kind == kind && kExtras[i].gender == gender) { if (pack) *pack = kExtras[i].pack; return kExtras[i].item; }
    return 0;
}
void testPickExtra(uint32_t item, uint32_t pack) { g_extraStory = true, wearExtra(item, pack, itemName(item)); }  // 1.4.1: as picked from its page
void testWearExtraStory(uint32_t item, uint32_t pack) {
    const Ped p = persPed();
    const std::string who = whoLabel(), l = itemName(item);
    jobs::post("Dressing", [p, who, item, l, pack] { wearOnPed(p, who, item, l, false, pack); });
}
void testPhoneCase(uint32_t id) { phoneCase(id, itemName(id)); }
size_t pinCount() { return g_pins.size(); }
// Kit pins (simulator): how many kits are pinned, and whether `model` is one of them.
int testPins(uint64_t model) {
    for (const Pin& x : g_pins) if (x.model == model) return int(g_pins.size()) + 1000;
    return int(g_pins.size());
}
// The simulator (0.12.0): Jason's / Lucia's Extra Pieces (Both Genders as given): the rows of the top page (group empty)
// or of one group's page; with select, the row of that name on it is selected (its action runs). False: no such row.
int testExtraScans() { return g_extraScans; }
std::string g_testExtraFilter;  // the search the next testExtraRows group page opens with
void testExtraFilter(const std::string& f) { g_testExtraFilter = f; }
bool testExtraRows(const std::string& group, bool both, std::vector<std::string>* rows, const std::string& select) {
    const bool keep = g_allGenders;
    g_extraStory = true;
    g_allGenders = both;
    bool found = false;
    ui::push(g_extraMenu);
    int page = g_extraMenu;
    for (const ui::Item& it : ui::get(g_extraMenu).items)
        if (!group.empty() && it.label == group && it.type == ui::Type::Link) {
            if (it.fn) it.fn();
            ui::get(g_extraCat).filter = g_testExtraFilter;
            ui::push(page = g_extraCat);
            break;
        }
    if (page == g_extraCat || group.empty()) {
        for (const ui::Item& it : ui::get(page).items) {
            if (rows) rows->push_back(it.label);
            if (!select.empty() && it.label == select && it.fn && !found) found = true, it.fn();
        }
        found = found || select.empty();
    }
    if (page == g_extraCat) ui::pop();
    ui::pop();
    g_allGenders = keep;
    return found;
}
std::string testCatTitle(uint32_t id, bool male) { const CatItem* c = catalog(id); return c ? catTitle(c->cat, male) : std::string(); }
int testBehaviourCat(uint32_t id) { const CatItem* c = catalog(id); return c ? int(c->parts) - int(c->cat) : 0; }  // != 0: listed elsewhere than its type
void testTakeAll() { takeAll(); }
// 0.14.0 (#83): Wearing Now's rows ("label|value"), one selected by its label; the kept lists read again from outfits.ini
// (a game restart); one outfits.ini key.
bool testWearingNow(std::vector<std::string>* rows, const std::string& select) {
    bool found = select.empty();
    ui::push(g_wearingMenu);
    const std::vector<ui::Item> items = ui::get(g_wearingMenu).items;
    for (const ui::Item& it : items) {
        if (rows) rows->push_back(it.label + "|" + (it.value ? it.value() : std::string()));
        if (!found && it.label == select && it.fn) found = true, it.fn();
    }
    ui::pop();
    return found;
}
void testDressingReload() { for (Dressing& d : g_dressing) d = Dressing{}; }
std::string testPieceName(uint32_t id) { return pieceName(id, 0); }
// 1.3.9, tests: the rows Wearing Now shows outside the Wardrobe's lists on p, and one piece taken off (seconds it took, by the clock)
std::vector<std::string> testUnlisted(const Ped& p, int* bodyParts) {
    std::vector<std::string> v;
    for (const Piece& q : piecesUnlisted(p, bodyParts)) v.push_back(pieceName(q.item, q.cat));
    return v;
}
int testFit(const Ped& p, uint32_t item) { fitLook(p, item); return fitsNot(p, item) ? 0 : 1; }  // looked at ahead: 0 greyed out
void testFitForget() { g_noFit.clear(), g_fitSeen.clear(); }
// 2.0.0 beta 4.1: every version of every piece of our lists that isn't the shops' ({item, version, its stand-in or 0}); what a save holds
// of what p wears, and that read back; and a saved outfit put back without a swap on.
std::vector<std::array<uint32_t, 3>> testVersions() {
    std::vector<std::array<uint32_t, 3>> v;
    std::set<std::pair<uint32_t, uint32_t>> seen;
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& x = kExtras[i];
        if (x.kind == kExtraPhone || x.kind == kExtraPerson || catalog(x.item) || !seen.insert({x.item, x.pack ? x.pack : kBaseVariant}).second) continue;
        const std::vector<uint32_t> alts = kitAlts(x.item, x.pack);
        v.push_back({x.item, x.pack ? x.pack : kBaseVariant, alts.empty() ? 0 : alts[0]});
    }
    return v;
}
std::string testSaved(const Ped& p) {
    std::vector<metaped::Worn> on = everyPiece(p);
    keyFromGame(p, &on, true);
    return exactTokens(on);
}
std::vector<metaped::Worn> testRead(const std::string& tokens) {
    std::vector<metaped::Worn> v;
    for (const std::string& t : util::split(tokens, ',')) exactToken(t, &v);
    return v;
}
bool testExactly(const Ped& p, const std::vector<metaped::Worn>& want, std::vector<metaped::Worn>* left) { return exactly(p, want, "Lucia", left); }
void testForgetWorked() { g_kitWorked.clear(), g_neverLoaded.clear(), g_notLoadedSaid.clear(), g_ownShowsNothing.clear(), g_standInSaid.clear(), g_versionSaid.clear(), g_whyNot.clear(), g_kitFailed.clear(); }
bool testWear(const Ped& p, uint32_t item) { return wearOnPed(p, "Lucia", item, itemName(item), false, 0); }
void testPicked(const Ped& p, uint32_t item, bool cloth) {
    if (wearOnPed(p, "Lucia", item, itemName(item), true, 0)) drawnAnew(p, item, itemName(item), cloth);
}
bool testTakeOff(const Ped& p, uint32_t item, uint32_t cat) { return takeOffPed(p, "Lucia", item, cat, pieceName(item, cat)); }
std::string testOutfitsKey(const std::string& key) {
    util::Ini ini;
    ini.load(outfitsPath());
    return ini.get(key);
}
void testPutBack() { putBack(); }
// The simulator (#40): a Character Look on Jason's or Lucia's own ped from their Wardrobe page, and the look the engine last put on it.
void testStoryLook(int index) { g_liveMode = Live::Story; liveLook(index); }
int testStoryLastLook() { return game::exists(persPed()) ? lastLook(persPed()) : -1; }
// The simulator: page `i` of the Wardrobe opened the way its link opens it (the link's own step first; a category page on
// `catItem`'s category): Jason's or Lucia's pages, then the same pages for the ped you control as a model (and NPC
// Inspector > Clothing). False past the last page.
bool testOpenWardrobePage(int i, uint32_t catItem) {
    const CatItem* c = catalog(catItem);
    const int root = g_catMenu - 3;  // buildMenu creates Wardrobe, Clothing and Hair & Body just before Category
    const int pages[] = {root, root + 1, root + 2, g_wearingMenu, g_catMenu, g_outfitsMenu, g_storySave, g_storyDelete, g_liveLooks, g_extraMenu,
                         g_liveMenu, g_liveWearing, g_liveClothing, g_liveBody, g_liveCat, g_liveOutfits, g_outfitSave, g_outfitDelete};
    const int story = 10;  // the first live page
    if (i < 0 || i >= int(sizeof(pages) / sizeof(pages[0]))) return false;
    if (i > story) g_liveMode = Live::Self;
    if (pages[i] == g_catMenu) g_cat = c ? int(c->cat) : 0;
    if (pages[i] == g_liveCat) g_liveCatIdx = c ? int(c->cat) : 0;
    if (pages[i] == g_liveLooks) g_liveMode = Live::Story;
    if (pages[i] == g_extraMenu) g_extraStory = true;
    ui::push(pages[i]);
    return true;
}

// The restore failsafe (failsafe.cpp, 0.12.0): the Wardrobe's key builder and its 1:1 dressing.
bool buildKey(const Ped& p, uint32_t item, metaped::PieceKey* k) { return builtKey(p, item, k); }
bool wearExactly(const Ped& p, const std::vector<metaped::Worn>& want, const std::string& who, std::vector<metaped::Worn>* left) {
    return exactly(p, want, who, left);
}

// ---- Services for addons (0.14.1): obm.wardrobe.current and obm.wardrobe.wear (addons.cpp) ------------------
// The outfit is the same list Save Current As writes to outfits.ini (every piece, 1:1), so an addon can keep outfits under
// its own names and put them back exactly as Wear Outfit N does. UI fiber.
void setLiveWhen(bool (*liveOnly)()) { g_liveWhen = liveOnly; }
void setShownName(std::string (*fn)()) { g_shownName = fn; }
#ifdef OBM_TEST
std::string simCurrent;  // the simulator: what Lucia "wears", for a save made there ("": read as in the game)
#endif
bool serviceCurrent(std::string* who, std::string* outfit, std::string* why) {
#ifdef OBM_TEST
    if (!simCurrent.empty()) return *who = game::lead() == 1 ? "jason" : "lucia", *outfit = simCurrent, true;
    if (!session::ownPed() && !reload()) {  // no wardrobe data in the stand-in: what's on them
        std::vector<metaped::Worn> on = everyPiece(game::me());
        if (!on.empty()) keyFromGame(game::me(), &on);
        *who = game::lead() == 1 ? "jason" : "lucia", *outfit = on.empty() ? "" : exactTokens(on);
        if (!outfit->empty() && (*outfit)[0] == ',') outfit->erase(0, 1);
        return !outfit->empty();
    }
#endif
    if (session::ownPed()) {  // 1.4.1: what the ped you control has on, as Jason's or Lucia's by their body
        const Ped me = game::me();
        std::vector<metaped::Worn> on = everyPiece(me);
        keyFromGame(me, &on);
        outfit->clear();
        for (const metaped::Worn& x : on)
            if (x.item && catalog(x.item) && clothing(x.item, x.cat)) *outfit += util::fmt(",%08X", x.item);
        *outfit += exactTokens(on);
        if (!outfit->empty() && (*outfit)[0] == ',') outfit->erase(0, 1);
        *who = PED::IS_PED_MALE(me) ? "jason" : "lucia";
        if (on.empty()) *why = "what you're wearing can't be read now";
        return !on.empty();
    }
    if (!reload()) {
        *why = g_cWhy.empty() ? "the wardrobe can't be read now" : g_cWhy;
        return false;
    }
    *who = whoMale() ? "jason" : "lucia";
    *outfit = storySaveList();
    if (outfit->empty()) {
        *why = "nothing is worn";
        return false;
    }
    return true;
}
// Outfit & Body Manager (1.1.0, Face & Skin): these pieces on the character you control and what they don't have off
// (never the person, hair or beards), recorded over a worn look and the look built again once (copyClothes). Worker.
// Outfit & Body Manager 1.3.1 (Nate's three logs and Twizz's): over some people's looks (Mandy's face on Lucia, Dwnply's
// on Jason) the game refuses every piece put on by the engine, the lead's own clothes too, while over others (Valentina,
// Raymond) all of them go on; the other body gender's key doesn't help either (42c667f). But clothes the lead already wore
// when the look went on stay on under it (Nate's log: Lucia's own top and shorts under Mandy's look). So when the game
// refuses pieces over a look, the look comes off for a moment (only the look: no way back to their own clothes), the
// clothes go on the lead as themselves, and the same look goes back on over them.
// 1.3.1 (Nate's logs, 21:18 and 21:30): once Mandy's look has been asked for on Lucia, the game takes nothing more for
// her: no piece, no other look (even her own: "the ped may be too far away to change"), until she's built afresh; then
// her hair went on at once, and after Mandy's look was asked for again, nothing did. Over Valentina's look everything
// goes on. What a look asks the game for is dressed through the same equip as a piece (DirectEquipItem, looks.cpp),
// and that refuses while the game is busy (its equip queue): the guess is that the part of Mandy's look the game can't
// finish on Lucia keeps it busy. So at a refusal over a look its files are asked for again and its model's kit kept
// registered (what the hidden ped that read it registered), the piece tried again every quarter second for 2 s.
// True when the piece went on. Logged either way.
bool unjamLook(const Ped& p, const metaped::PieceKey* key, const std::string& name) {
    if (!alive(p) || !wearlook::lookOn(p) || g_unjamFailed) return false;
    const uint64_t model = wearlook::model();
    const int look = wearlook::look();
    if (!model) return false;
    const double t0 = util::now();
    int resident = -2, pinned = -2;
    std::string why;
    // 1.3.1 (Nate's log, 21:52: after a save of the game's, everything was refused again with her build finished): the
    // outfit the game holds for her written again from what she wears now, first
    {
        std::string kw;
        const std::string who = controlledName(p);
        if ((who == "Jason" || who == "Lucia") && weatherfix::missionNow() != 1)
            util::log("wardrobe: %s refused: what %s wears written again as the outfit the game holds: %s", name.c_str(), who.c_str(),
                      keepInSave(p, who == "Jason" ? kJason : kLucia, &kw) ? "ok" : kw.c_str());
        WAIT(100);
        if (key && metaped::wearPiece(p, *key)) {
            util::log("wardrobe: %s went on once the outfit the game holds matched what they wear", name.c_str());
            return true;
        }
    }
    for (int i = 0; util::now() - t0 < 2.0; ++i) {
        if (i % 4 == 0) {
            resident = looks::keepIn(p, model, look, &why);
            pinned = looks::pinKit(model, nullptr);
        }
        WAIT(250);
        if (!alive(p)) return false;
        if (key && metaped::wearPiece(p, *key)) {
            util::log("wardrobe: %s went on after the look's files were asked for again (%.2f s, the look's files %s, its kit %s)", name.c_str(),
                      util::now() - t0, resident == 1 ? "in" : resident == 0 ? "not in" : "unknown", pinned == 1 ? "asked for" : "not asked for");
            return true;
        }
    }
    if (key && metaped::wearPieceAs(p, *key, false)) {
        util::log("wardrobe: %s went on with the equip's last flag off", name.c_str());
        return true;
    }
    util::log("wardrobe: %s still refused after the look's files were asked for again for 2 s (the look's files %s%s%s, its kit %s, the lead's build %s)", name.c_str(),
              resident == 1 ? "in" : resident == 0 ? "not in" : "unknown", why.empty() ? "" : ": ", why.c_str(), pinned == 1 ? "asked for" : "not asked for",
              vh::invoke<BOOL>(0x273014C35F437051ull, p) ? "finished" : "NOT finished");
    if (key && g_bakeHold) g_unjamFailed = true;  // the rest of this batch (copyClothes) isn't held up 2 s apiece
    return false;
}
// Worker: the lead you play built afresh in their look (wearlook::rebuildInLook), then what that build dropped of `was` back on by
// its key, a hair colour last. False: not built (why).
bool afreshInLook(const std::string& what, const std::vector<metaped::Worn>& was, std::string* why) {
    if (!wearlook::rebuildInLook(why)) return false;
    const Ped who = game::me();
    std::vector<metaped::PieceKey> back, colours;
    const std::vector<metaped::Worn> now = everyPiece(who);
    for (const metaped::Worn& x : was) {
        if (!x.item || bodyPiece(x.item, x.cat) || wearsPiece(now, x.item) || x.keyAt < 0 || !x.key.lo) continue;
        (metaped::name(x.cat) == "haircolor" ? colours : back).push_back(x.key);
    }
    int put = back.empty() ? 0 : wearKeys(who, back, nullptr);
    for (const metaped::PieceKey& k : colours) {  // a hair colour after the hair, where it's drawn
        for (const metaped::Worn& y : everyPiece(who))
            if (metaped::name(y.cat) == "haircolor") metaped::removeItem(who, y.item, nullptr);
        put += wearKeys(who, {k}, nullptr);
    }
    util::log("wardrobe: %s: built afresh in the look, then %d of %zu pieces it dropped put back as they were", what.c_str(), put,
              back.size() + colours.size());
    return true;
}
// 1.4.1 (Nate's log, 25 Dec 03:35 to 03:37: over one saved character's look the game refused all 11 tops picked, and the clothes she
// wore when they went on once more). Is it this piece, or does the game take nothing for them any more? Asked with what they wear
// already: a garment that's on goes on again by its own key, and changes nothing, unless everything is refused.
bool takesNothing(const Ped& p) {
    std::vector<metaped::Worn> on = everyPiece(p);
    keyAll(p, &on);
    const int lead = game::leadOfPed(p);
    const uint32_t ch = lead == 1 ? 0x072B3FF4u : lead == 0 ? 0xD058819Fu : 0;
    const uint32_t held = ch ? heldOutfitOf(ch) : 0;
    if (held) setHeldOutfitOf(ch, 0);  // it can refuse whatever isn't in it: not what's asked here
    int asked = 0;
    bool taken = false;
    for (const metaped::Worn& x : on) {
        if (taken || asked >= 3) break;
        if (!garment(x) || x.keyAt < 0 || !x.key.lo) continue;
        const metaped::PieceKey k = allLods(x.key);
        if (metaped::pieceLoaded(k) != 1) continue;
        ++asked;
        taken = metaped::wearPiece(p, k);
    }
    if (held && heldOutfitOf(ch) == 0) setHeldOutfitOf(ch, held);
    return asked > 0 && !taken;
}
// 1.4.1, worker: one pick was refused over a look. When the game takes nothing for them any more, they're built afresh in the same
// look with everything they wear (as an outfit or a character does since 1.3.1), and the pick has another go. Never in a mission,
// and not again for two minutes when that build didn't help.
double g_noAfreshUntil = 0;
bool takesAgain(const Ped& p, const std::string& name) {
    if (!alive(p) || p != game::me() || g_bakeHold || g_savingOn || g_unjamFailed || util::now() < g_noAfreshUntil || !wearlook::lookOn(p) || wearlook::applying() ||
        weatherfix::missionNow() == 1 || !takesNothing(p))
        return false;
    std::vector<metaped::Worn> was = everyPiece(p);
    keyAll(p, &was);
    util::log("wardrobe: %s: the game takes nothing for %s any more, not even what's on: built afresh in the look", name.c_str(), pedLabel(p).c_str());
    util::notify(i18n::tr("The game stopped taking clothes for %s: building them again, one moment").c_str(), pedLabel(p).c_str());
    std::string why;
    g_noAfreshUntil = util::now() + 120.0;
    if (!afreshInLook(name, was, &why)) {
        util::log("wardrobe: %s: not built afresh in the look: %s", name.c_str(), why.c_str());
        return false;
    }
    if (takesNothing(game::me())) return util::log("wardrobe: %s: still nothing is taken after it", name.c_str()), false;
    g_noAfreshUntil = 0;
    g_afreshAt = util::now();
    return true;
}
// 1.3.1: over a look, the first piece the game refuses (after unjamLook) stops the batch: the rest would each be refused
// too, a second apiece (a 40-piece code took a minute and a half).
// 1.3.1 (Nate's log, 22:05: Jeans 41, a piece of another model's kit, refused right after its kit was registered, and
// the glasses after it never tried): a refused piece doesn't stop the rest; the ones that didn't go on are tried once
// more at the end, a second later (a kit just registered needs a moment). Hair colour goes on last, taken off first (the
// same colour already listed on an earlier hair is refused, and doesn't show on the new hair).
int copyOnto(const Ped& me, const std::vector<metaped::Worn>& pieces0, const std::string& what) {
    std::vector<metaped::Worn> pieces = pieces0;
    std::stable_sort(pieces.begin(), pieces.end(), [](const metaped::Worn& a, const metaped::Worn& b) { return putRank(a.cat) < putRank(b.cat); });  // 1.3.9: a headband after its hair
    g_unjamFailed = false;
    Ped who0 = me;
    const bool inLook = alive(me) && wearlook::lookOn(me);
    g_stopAtRefusal = inLook;
    g_copyRolledBack = false;
    int left = copyClothes(me, pieces, what);
    if (g_copyRolledBack) { g_stopAtRefusal = false; return left; }  // 1.3.8: put back as it was; no second try
    g_stopAtRefusal = false;
    if (inLook && g_stoppedAtRefusal) {  // 1.3.1: built afresh in the look (as a load does), then the whole list again
        std::string why;
        // 1.3.8 (Nate on 5df2d13: "it reset everything to the girl i copied and put the clothes on after"; the hair colour
        // D04280BC became the look's 213712D7): what's on now is kept, and what the fresh build drops goes back on after it
        if (afreshInLook(what, everyPiece(me), &why)) {
            who0 = game::me();
            g_unjamFailed = true;  // no 2 s waits on this pass
            left = copyClothes(who0, pieces, what);
        } else util::log("wardrobe: %s: not built afresh in the look: %s", what.c_str(), why.c_str());
    }
    const Ped& me2 = who0;
    if (left > 0 && alive(me2)) {
        std::vector<metaped::Worn> again;
        const std::vector<metaped::Worn> now = everyPiece(me2);
        for (const metaped::Worn& x : pieces)
            if (!wornNow(me2, now, x) && metaped::name(x.cat) != "haircolor") again.push_back(x);
        if (!again.empty()) {
            WAIT(1000);
            int on = 0;
            const std::string who = pedLabel(me2);
            for (const metaped::Worn& x : again) {
                if (!alive(me2)) break;
                const uint32_t pack = catalog(x.item) || x.keyAt < 0 ? 0 : uint32_t(x.key.lo >> 32);
                if (wearOnPed(me2, who, x.item, pieceName(x.item, x.cat), true, pack, &x)) ++on;
            }
            util::log("wardrobe: %s: %zu pieces that didn't go on tried once more: %d on", what.c_str(), again.size(), on);
            left = std::max(0, left - on);
        }
    }
    g_unjamFailed = false;
    for (const metaped::Worn& x : pieces) {  // hair colour, last
        if (metaped::name(x.cat) != "haircolor" || !alive(me2)) continue;
        metaped::PieceKey k = x.key;
        if (x.keyAt < 0 || !k.lo) { if (!metaped::pieceKey(me2, x.item, &k, nullptr)) continue; }
        metaped::removeItem(me2, x.item, nullptr);
        for (int i = 0; i < 3; ++i) WAIT(0);
        askPiece(k);
        bool on = false;
        for (int i = 0; i < 20 && !(on = metaped::wearPiece(me2, k)); ++i) WAIT(100);
        util::log("wardrobe: %s: hair colour %08X put on again after the hair: %s", what.c_str(), x.item, on ? "on" : "refused");
        g_hairChangedAt = util::now();
        if (on && wearlook::lookOn(me2)) wearlook::pieceOn(me2, x);
    }
    return left;
}
void loadingSave(bool on) { g_savingOn = on; }
bool wearOwnKey(const Ped& me, const metaped::Worn& x, const std::string& what) { return wearByOwnKey(me, x, what); }
void countRefusal() { ++g_refusals; }
bool lastCopyRolledBack() { return g_copyRolledBack; }
std::string displayName(uint32_t item) { return itemName(item); }
std::string displayName(uint32_t item, uint32_t cat) { return catalog(item) || extra(item) ? itemName(item) : pieceName(item, cat); }
bool isCatalog(uint32_t item) { return catalog(item) != nullptr; }
bool isPicked(uint32_t item) {
    const Ped p = game::me();
    return item && game::exists(p) && pickOf(game::modelOf(p), item) != nullptr;
}
bool keptPiece(uint32_t item) { return personPiece(item) && (!pickList(item) || isPicked(item)); }
bool heldPiece(uint32_t item) {
    const std::string n = keptPiece(item) ? listName(item) : "";
    return n == "Tattoos" || n == "Makeup" || (!n.empty() && pickList(item));
}
double peoplesChangedAt() { return g_peoplesAt; }
metaped::Worn ownUnderPick(const metaped::Worn& x) {
    const Ped p = game::me();
    const uint64_t m = game::exists(p) ? game::modelOf(p) : 0;
    loadPicks();
    for (const SkinPick& k : g_skinPicks)
        if (k.model == m && bareCategory(k.cat) == bareCategory(x.cat) && k.was.item && k.was.keyAt >= 0) return k.was;
    return x;
}
int picksAs(const Ped& p, const std::vector<metaped::Worn>& was, const std::vector<metaped::Worn>& saved, bool whole, const std::string& name) {
    if (!alive(p)) return 0;
    int n = 0;
    std::string what;
    std::vector<metaped::Worn> on = everyPiece(p);
    for (const metaped::Worn& x : saved)
        if (x.picked && wearsPiece(on, x.item)) notePick(p, x.item, was), ++n, what += util::fmt(" +%08X", x.item);
    if (whole)
        for (const metaped::Worn& x : on) {
            if (!isPicked(x.item) || wearsPiece(saved, x.item) || !metaped::removeItem(p, x.item, nullptr)) continue;
            wearlook::pieceOff(p, x.item);
            for (int i = 0; i < 3; ++i) WAIT(0);
            unpick(p, x.item, true);
            ++n, what += util::fmt(" -%08X", x.item);
        }
    const std::vector<metaped::Worn> now = everyPiece(p);  // the ones whose place the save's own piece took
    const uint64_t m = game::modelOf(p);
    const size_t had = g_skinPicks.size();
    g_skinPicks.erase(std::remove_if(g_skinPicks.begin(), g_skinPicks.end(), [&](const SkinPick& k) { return k.model == m && (whole || !bodyList(k.item)) && !wearsPiece(now, k.item); }), g_skinPicks.end());
    if (g_skinPicks.size() != had) savePicks();
    g_peoplesAt = util::now();
    if (n) util::log("wardrobe: %s: brows, lashes, body hair and skin put on from a list, as saved:%s", name.c_str(), what.c_str());
    return n;
}
bool peoplesPiece(uint32_t item) { return personPiece(item); }
void setOnPieceOff(void (*fn)(const Ped& p, uint32_t item)) { g_onPieceOff = fn; }
// 1.3.8 (Nate: "i tried getting her face and my hair disappeared"): never left with no hair. When the lead you play has
// no hair piece on, the last hairstyle that went on the wardrobe's way goes back on that way (the way that held on a
// setup with only our mod). Worker. True when hair is on afterwards.
bool hairBackIfNone(const Ped& p, const char* why) {
    if (!alive(p) || p != game::me()) return false;
    auto hasHair = [&p] {
        for (const metaped::Worn& x : everyPiece(p))
            if (x.item && metaped::name(x.cat) == "hair") return true;
        return false;
    };
    if (hasHair()) return true;
    const int w = game::lead();
    const uint32_t id = w == 0 || w == 1 ? g_lastHairstyle[w] : 0;
    if (!id) {
        util::log("wardrobe: %s: no hair on and no hairstyle known to put back", why);
        return false;
    }
    setPieceByWardrobe(id, itemName(id), true);
    const bool on = hasHair();
    util::log("wardrobe: %s: no hair on: the last hairstyle %08X put back the wardrobe's way: %s", why, id, on ? "on" : "still none");
    return on;
}
int piecesWornNow(const Ped& p, const std::vector<metaped::Worn>& pieces) {
    if (!alive(p)) return 0;
    const std::vector<metaped::Worn> now = everyPiece(p);
    int n = 0;
    for (const metaped::Worn& x : pieces)
        if (metaped::name(x.cat) != "haircolor" && wornNow(p, now, x)) ++n;
    return n;
}
double hairChangedAt() { return g_hairChangedAt; }
bool putOnLately(uint32_t item, double secs) {
    const auto it = g_putOnAt.find(item);
    return it != g_putOnAt.end() && util::now() - it->second < secs;
}
int putRank(uint32_t cat) {
    const std::string n = metaped::name(cat);
    if (n == "haircolor" || n == "browscolor" || n == "lashescolor") return 3;
    if (hairPin(cat)) return 2;
    return metaped::hair(cat) || n.find("hairstrands") != std::string::npos ? 0 : 1;
}
// 1.3.2 (Nate: "when i loaded in everything stayed but my hair color. its always the fucking hair color"): a hair colour
// is drawn only when it goes on where no colour is, after the hair. So each one on p comes off and goes on again.
int redrawHairColour(const Ped& p) {
    if (!alive(p)) return 0;
    std::vector<metaped::Worn> cols;
    for (const metaped::Worn& x : everyPiece(p))
        if (x.item && metaped::name(x.cat) == "haircolor") cols.push_back(x);
    int n = 0;
    for (const metaped::Worn& x : cols) {
        metaped::PieceKey k = x.key;
        if (x.keyAt < 0 || !k.lo) { if (!metaped::pieceKey(p, x.item, &k, nullptr)) continue; }
        // 1.3.9 (Nate's log on 8a58e04, 00:44:46: "hair colour AFA8B4C2 ... refused" while the game held AFA8B4C2 as
        // Lucia's outfit): the held outfit is let go while the colour goes on again, and written again after it
        const int lead = game::leadOfPed(p);
        const uint32_t ch = lead == 1 ? 0x072B3FF4u : lead == 0 ? 0xD058819Fu : 0;
        const uint32_t held = ch ? heldOutfitOf(ch) : 0;
        if (held) setHeldOutfitOf(ch, 0);
        metaped::removeItem(p, x.item, nullptr);
        for (int i = 0; i < 3; ++i) WAIT(0);
        askPiece(k);
        bool on = false;
        for (int i = 0; i < 20 && alive(p) && !(on = metaped::wearPiece(p, k)); ++i) WAIT(100);
        if (held && heldOutfitOf(ch) == 0) {
            std::string kw;
            if (!(wearlook::lookOn(p) && keepInSave(p, ch, &kw))) setHeldOutfitOf(ch, held);
        }
        util::log("wardrobe: hair colour %08X on %s put on again so the hair is drawn with it: %s", x.item, pedLabel(p).c_str(), on ? "on" : "refused");
        if (on) ++n;
    }
    return n;
}

// 1.4.1 (Nate, 25 Dec: "when i load this one leopard coat it loads then goes to low quality after a few seconds"; his log,
// 02:33:24 to 02:33:26: the coat on by its key, and two seconds later the whole build). A piece put on by its key asks for every
// LOD (key byte 10 = 0x0F). The whole build asks with the keys the game makes itself, which have two of the four (his next log:
// "the game's own keys ask for 3"), so what only the piece before it held can go out of memory. So the garments and accessories
// go on once more, by their every-LOD key, over the build: nothing comes off first, each takes its own place. Not the body, the
// head, hair, colours, makeup or tattoos.
// The first try (0473ec3) left the coat out: a worn piece's record holds no key in this game, and one was only made for the shops'
// clothes; the coat is one of the game's other pieces. Now the key it went on by is used, and one left out is named in the log.
// Which LODs are in memory is asked of the game (the check that says whether a piece is loaded, one LOD at a time): just before
// the build, after it, after they're on again, and 1, 3, 10 and 30 seconds later. So a log tells whether the build, the game by
// itself, or neither lets them go.
bool ofDetail(const metaped::Worn& x) {
    return x.item && x.cat && !bodyPiece(x.item, x.cat) && !metaped::hair(x.cat) && haircolour::placeKind(x.cat) < 0 && personGroup(x.item, x.cat) < 0 &&
           (clothing(x.item, x.cat) || metaped::listable(x.cat) || loosePiece(x.item, x.cat));
}
// The key it's worn by: the ped's own record, else the one it was put on with, else for a piece of our lists one made for this
// body. None: a person's own piece, which stays as it is (one made here could be another version of it).
bool detailKey(const Ped& p, const metaped::Worn& x, metaped::PieceKey* k) {
    if (x.keyAt >= 0 && x.key.lo) return *k = x.key, true;
    const uint32_t held = x.keyAt < 0 ? uint32_t(x.key.lo >> 32) : 0;  // the version the game says it is, when it has no key for it (keyFromGame)
    const metaped::PieceKey was = *k;
    if ((wearlook::keptKey(p, x.item, k) || ((catalog(x.item) || extra(x.item)) && builtKey(p, x.item, k, 0))) && (!held || versionOf(*k) == held)) return true;
    return *k = was, false;  // never another version of it
}
bool garment(const metaped::Worn& x) { return ofDetail(x); }
void keysAsHeld(const Ped& p, std::vector<metaped::Worn>* on) { keyFromGame(p, on, true); }
bool isOnAsSaved(const Ped& p, const std::vector<metaped::Worn>& on, const metaped::Worn& x) { return wornNow(p, on, x); }
bool versionUnknown(const metaped::Worn& x) {
    if (x.keyAt >= 0 || catalog(x.item) || !versioned(x.item, x.cat)) return false;
    std::set<uint32_t> packs;
    for (int i = 0; i < kExtraCount; ++i) if (kExtras[i].item == x.item && kExtras[i].kind != kExtraPhone) packs.insert(kExtras[i].pack);
    return packs.size() > 1;
}
NotOn whyNot(const Ped& p, const metaped::Worn& x) {
    if (alive(p) && wearsPiece(everyPiece(p), x.item)) return NotOn::OtherVersion;
    const auto it = g_whyNot.find(x.item);
    return it == g_whyNot.end() ? NotOn::Unknown : NotOn(it->second);
}
std::string whyNotText(NotOn why, bool many) {
    switch (why) {
        case NotOn::NotLoaded: return i18n::tr(many ? "the game didn't load them" : "the game didn't load it");
        case NotOn::Refused: return i18n::tr(many ? "the game refused them on this body" : "the game refused it on this body");
        case NotOn::NoVersion: return i18n::tr(many ? "the game has no version of them for this body" : "the game has no version of it for this body");
        case NotOn::Nothing: return i18n::tr(many ? "they went on, but nothing showed" : "it went on, but nothing showed");
        case NotOn::OtherVersion: return i18n::tr(many ? "other versions of them are on" : "another version of it is on");
        default: return i18n::tr(many ? "they came off again" : "it came off again");
    }
}
void keyAll(const Ped& p, std::vector<metaped::Worn>* on) {
    keyFromGame(p, on);
    for (metaped::Worn& x : *on) x.keyAt = detailKey(p, x, &x.key) ? 0 : -1;
}
std::string pieceTag(const metaped::Worn& x) { return util::fmt("%08X(%s)", x.item, metaped::name(x.cat).c_str()); }
// "D70F19E8(jackets) F": for each garment and the hair, the LODs of it in memory, one bit each (F: all four); ? no key.
std::string detailLine(const Ped& p, const std::vector<metaped::Worn>& on) {
    std::string s;
    for (const metaped::Worn& x : on) {
        if (!ofDetail(x) && !(x.item && metaped::hair(x.cat))) continue;
        metaped::PieceKey k;
        int in = detailKey(p, x, &k) ? 0 : -1;
        for (uint32_t bit = 1; in >= 0 && bit <= 8; bit <<= 1) {
            metaped::PieceKey one = k;
            one.hi = (one.hi & ~0x00FF0000u) | (bit << 16);
            const int r = metaped::pieceLoaded(one);
            in = r < 0 ? -1 : in | (r ? int(bit) : 0);
        }
        s += util::fmt("%s%s %s", s.empty() ? "" : ", ", pieceTag(x).c_str(), in < 0 ? "?" : util::fmt("%X", unsigned(in)).c_str());
    }
    return s;
}
// What the game holds of each garment, against the last time it was looked at: which bytes are others now.
std::vector<metaped::RawPiece> g_detailRaw;
std::string detailBytes(const Ped& p) {
    std::vector<metaped::RawPiece> now;
    if (!metaped::rawPieces(p, &now, nullptr)) return "";
    std::string s;
    for (const metaped::RawPiece& y : now) {
        metaped::Worn w;
        w.item = y.item, w.cat = y.cat;
        if (!ofDetail(w)) continue;
        for (const metaped::RawPiece& x : g_detailRaw)
            if (x.item == y.item && x.cat == y.cat)
                if (const std::string d = metaped::rawDiff(x, y); !d.empty()) s += util::fmt(" %s[%s]", pieceTag(w).c_str(), d.c_str());
    }
    g_detailRaw = std::move(now);
    return s;
}
// 1.4.1: a piece that's on and that this menu didn't put on (another mod, the game's own wardrobe): one line when it lands, with what
// it takes to find it again (item, place, variant, whether a list of ours has it). Nate wore a sheer top another mod had put on, and
// no log named it. Read off the character only. Not while a job of ours runs, nor just after: that's ours, or the game catching up.
struct Landed { Ped ped; std::set<uint32_t> on; double next = 0, quiet = 0; int said = 0; bool known = false; } g_landed;
void landedTick(double now) {
    if (jobs::busy() || wearlook::applying()) { g_landed.quiet = now + 2.5, g_landed.known = false; return; }
    if (now < g_landed.next || now < g_landed.quiet) return;
    g_landed.next = now + 1.0;
    const Ped me = game::me();
    std::vector<metaped::Worn> on;
    if (!alive(me) || game::leadOfPed(me) < 0 || !metaped::worn(me, &on, nullptr) || on.empty()) { g_landed.known = false; return; }
    std::vector<metaped::Worn> fresh;
    std::set<uint32_t> items;
    for (const metaped::Worn& x : on) {
        if (!x.item || !x.cat || !items.insert(x.item).second || !g_landed.known || g_landed.ped != me || g_landed.on.count(x.item)) continue;
        metaped::PieceKey k;
        if (!wearlook::brings(me, x.item) && !wearlook::keptKey(me, x.item, &k)) fresh.push_back(x);
    }
    g_landed.ped = me, g_landed.on = std::move(items), g_landed.known = true;
    if (fresh.empty() || g_landed.said >= 400) return;
    const std::vector<std::pair<uint32_t, uint32_t>> held = kits::wornBy(me);
    for (const metaped::Worn& x : fresh) {
        const auto h = std::find_if(held.begin(), held.end(), [&x](const std::pair<uint32_t, uint32_t>& y) { return y.first == x.item; });
        const uint32_t variant = h != held.end() && h->second ? h->second : x.keyAt >= 0 ? uint32_t(x.key.lo >> 32) : 0;
        const std::string name = displayName(x.item);
        util::log("wardrobe: on %s now, not put on with this menu: %08X (%s), variant %s, %s", pedLabel(me).c_str(), x.item, metaped::name(x.cat).c_str(),
                  variant ? util::fmt("%08X", variant).c_str() : "not known",
                  catalog(x.item) ? ("a shop piece: " + name).c_str()
                  : extra(x.item) && (!variant || extra(x.item, variant)) ? ("in our other lists: " + name).c_str()
                  : extra(x.item) ? ("in our other lists only in another variant: " + name).c_str() : "in no list of ours");
        if (++g_landed.said == 400) util::log("wardrobe: 400 of those lines: no more of them this session");
    }
}
struct DetailWatch { Ped ped; double at = -1; int step = 0; } g_detail;
constexpr double kDetailLooks[] = {1.0, 3.0, 10.0, 30.0};
void sayDetail(const Ped& p, const char* when) {
    std::vector<metaped::Worn> on;
    if (!alive(p) || !metaped::worn(p, &on, nullptr) || on.empty()) return;
    keyFromGame(p, &on);
    const std::string levels = detailLine(p, on), bytes = detailBytes(p);
    if (!levels.empty()) util::log("detail: %s: LODs in memory: %s%s%s", when, levels.c_str(), bytes.empty() ? "" : "; other bytes than last time:", bytes.c_str());
}
void watchDetail(const Ped& p) { g_detail = DetailWatch{p, util::now(), 0}; }
void detailTick(double now) {
    if (g_detail.at < 0 || now < g_detail.at + kDetailLooks[g_detail.step] || jobs::busy()) return;
    if (!alive(g_detail.ped) || g_detail.ped != game::me()) { g_detail.at = -1; return; }
    sayDetail(g_detail.ped, util::fmt("%.0f s after", now - g_detail.at).c_str());
    if (++g_detail.step >= int(std::size(kDetailLooks))) g_detail.at = -1;
}
// Nate's log, 25 Dec 03:15:46: 30 s after the coat went on in full detail every garment of hers was another copy: the game had
// built her again by itself (as she left a wardrobe page), with keys that ask for two LODs, and nothing of ours came after it.
// So the copies we put on are known, and when they're others, for good, the garments go on once more.
extern std::vector<uint32_t> g_onBefore;  // below
struct Sharp {
    Ped ped;
    std::map<uint32_t, std::array<uint8_t, 16>> is;      // the garments put on in every LOD: where the game has each one's entry
    std::map<uint32_t, std::array<uint8_t, 16>> others;  // what's there instead, as last read
    double next = 0, from = -1e9;
    int count = 0;
} g_sharp;
std::map<uint32_t, std::array<uint8_t, 16>> copiesOn(const Ped& p, const std::function<bool(uint32_t)>& which) {
    std::map<uint32_t, std::array<uint8_t, 16>> v;
    std::vector<metaped::RawPiece> now;
    if (metaped::rawPieces(p, &now, nullptr))
        for (const metaped::RawPiece& x : now)
            if (x.item && which(x.item)) memcpy(v[x.item].data(), x.entry, 16);
    return v;
}
void sharpTick(const Ped& p, double now) {
    if (g_sharp.is.empty() || now < g_sharp.next) return;
    g_sharp.next = now + 2.0;
    if (g_sharp.ped != p) { g_sharp.is.clear(), g_sharp.others.clear(); return; }
    const auto on = copiesOn(p, [](uint32_t it) { return g_sharp.is.count(it) != 0; });
    std::map<uint32_t, std::array<uint8_t, 16>> others;
    for (const auto& x : on) if (x.second != g_sharp.is[x.first]) others.insert(x);
    const bool settled = !others.empty() && others == g_sharp.others;
    g_sharp.others = others;
    if (!settled) return;  // the same twice: the game is done with it
    std::string what;
    for (const auto& x : others) what += util::fmt(" %08X", x.first);
    g_sharp.is.clear(), g_sharp.others.clear();
    if (now - g_sharp.from > 600.0) g_sharp.from = now, g_sharp.count = 0;
    if (++g_sharp.count > 6) {
        if (g_sharp.count == 7) util::log("detail: the game built %s again, more than 6 times in 10 minutes: left as it is for now", pedLabel(p).c_str());
        return;
    }
    util::log("detail: the game built %s again by itself:%s: on again in every LOD", pedLabel(p).c_str(), what.c_str());
    jobs::post(i18n::tr("Checking your character").c_str(), [p] {
        if (!alive(p) || p != game::me() || !wearlook::lookOn(p)) return;
        // 1.4.2 (Nate's log, 26 Dec 17:07:14 to 17:13:28: a jersey of another mod's page, worn only for now in an earlier session too,
        // so on the list of what stays off, wasn't done and stayed blurry until he saved it): all that's on here has been on a while
        g_onBefore.clear();
        itemsOnNow(p, &g_onBefore);
        fullDetail(p, "after a build of the game's own");
    });
}
std::vector<uint32_t> g_onBefore;  // the pieces on just before the build: what's on on purpose, taken off once or not
// Before a build: the same files asked for, so they're in by the time it's done and nobody waits for them after it.
void askFullDetail(const Ped& p) {
    std::vector<metaped::Worn> on;
    g_onBefore.clear();
    if (!alive(p) || !metaped::canWear(nullptr) || !metaped::worn(p, &on, nullptr)) return;
    for (const metaped::Worn& x : on) g_onBefore.push_back(x.item);
    g_detailRaw.clear();
    sayDetail(p, "before the build");
    keyFromGame(p, &on);
    for (const metaped::Worn& x : on) {
        metaped::PieceKey k;
        if (ofDetail(x) && detailKey(p, x, &k)) metaped::requestPiece(allLods(k), nullptr);
    }
}
int fullDetail(const Ped& p, const char* what) {
    std::vector<metaped::Worn> was, now;
    const std::vector<uint32_t> before = std::move(g_onBefore);
    g_onBefore.clear();
    for (int i = 0; i < 3; ++i) WAIT(0);  // what was just taken off still shows for a frame or two
    // never one you took off, unless it was on again before the build (another mod can put it back on)
    auto stays = [&](uint32_t it) { return !wearlook::tookOff(p, it) || std::find(before.begin(), before.end(), it) != before.end(); };
    if (!alive(p) || !metaped::canWear(nullptr) || !metaped::worn(p, &was, nullptr) || was.empty()) return 0;
    sayDetail(p, what);
    keyFromGame(p, &was);  // whoever put it on
    const double t0 = util::now();
    g_sharp.is.clear(), g_sharp.others.clear();
    struct Again { metaped::PieceKey key; std::string tag; char done = 0, tries = 0; };
    std::vector<Again> todo;
    std::string leftOut, on, refused;
    for (const metaped::Worn& x : was) {
        if (!ofDetail(x) || !stays(x.item)) continue;
        metaped::PieceKey k;
        if (detailKey(p, x, &k)) todo.push_back({allLods(k), pieceTag(x)});
        else leftOut += " " + pieceTag(x);
    }
    int n = 0;
    if (!todo.empty()) {
        // the outfit the game holds for a lead can make it refuse every other piece: let go meanwhile, as for a hair colour
        const int lead = game::leadOfPed(p);
        const uint32_t ch = lead == 1 ? 0x072B3FF4u : lead == 0 ? 0xD058819Fu : 0;
        const uint32_t held = ch ? heldOutfitOf(ch) : 0;
        if (held) setHeldOutfitOf(ch, 0);
        size_t left = todo.size();
        for (double nextAsk = 0; left && alive(p) && util::now() - t0 < 1.5;) {
            if (util::now() >= nextAsk) {
                nextAsk = util::now() + 1.0;
                for (const Again& a : todo) if (!a.done && metaped::pieceLoaded(a.key) != 1) metaped::requestPiece(a.key, nullptr);
            }
            for (Again& a : todo) {
                if (a.done || metaped::pieceLoaded(a.key) != 1) continue;
                if (metaped::wearPiece(p, a.key)) a.done = 1, --left, ++n;
                else if (++a.tries >= 5) a.done = 2, --left;  // refused: it stays as the build left it
            }
            if (left) WAIT(50);
        }
        for (const Again& a : todo) (a.done == 1 ? on : refused) += " " + a.tag + (a.done == 1 ? "" : a.done ? " refused" : " not loaded");
        for (int i = 0; i < 3; ++i) WAIT(0);
        // nothing may be lost by it: what was on is on
        if (alive(p) && metaped::worn(p, &now, nullptr)) {
            std::vector<metaped::PieceKey> lost;
            std::string names;
            for (const metaped::Worn& x : was) {
                metaped::PieceKey k;
                if (x.item && !metaped::buildPart(x.cat) && !wearsPiece(now, x.item) && stays(x.item) && detailKey(p, x, &k)) lost.push_back(k), names += " " + pieceTag(x);
            }
            if (!lost.empty()) util::log("detail: %s: went with it:%s: %d of %zu put back", what, names.c_str(), wearKeys(p, lost, nullptr), lost.size());
        }
        g_sharp.ped = p;
        g_sharp.is = copiesOn(p, [&todo](uint32_t it) { return std::any_of(todo.begin(), todo.end(), [it](const Again& a) { return a.done == 1 && uint32_t(a.key.lo) == it; }); });
        // back as it was, nothing written in it: a piece another mod put on is only kept when you save it (Nate, 25 Dec)
        if (held && heldOutfitOf(ch) == 0) setHeldOutfitOf(ch, held);
    }
    util::log("detail: %s: on again with every LOD in %.2f s:%s%s%s%s%s", what, util::now() - t0, on.empty() ? " nothing" : on.c_str(), refused.empty() ? "" : "; not:", refused.c_str(),
              leftOut.empty() ? "" : "; left as built (no key):", leftOut.c_str());
    sayDetail(p, "on again");
    watchDetail(p);
    return n;
}

// 1.3.4: p built again as a whole with what it wears now, everything kept (Nate: missing torso and arms should be easy to
// fix; Ednight: tattoos gone after an outfit + body went on). The build decides again what the clothes hide (a torso or
// arms left hidden after clothes changed piece by piece come back) and draws the hair in its colour; a piece the build
// dropped (tattoos, makeup or anything put on by key) goes back on after it. Worker. How many went back on; -1 not built.
int rebuildKeeping(const Ped& p, const char* what, bool redrawColours) {
    if (!alive(p)) return -1;
    for (int i = 0; i < 3; ++i) WAIT(0);  // 1.3.9: what was just taken off still shows for a frame or two
    if (!alive(p)) return -1;
    std::vector<metaped::Worn> before, after;
    metaped::worn(p, &before, nullptr);
    std::string why;
    bool built = false;
    if (wearlook::lookOn(p)) built = wearlook::bake(p);
    else if ((built = metaped::rebuild(p, &why)))
        for (int i = 0; i < 12 && alive(p); ++i) WAIT(100);
    if (!alive(p)) return -1;
    if (built) hairfollow::built(p, before);
    metaped::worn(p, &after, nullptr);
    int back = 0, tried = 0;
    // 1.3.9: hair first, a headband after it, colours last; and a hair colour the build dropped goes back on too
    std::stable_sort(before.begin(), before.end(), [](const metaped::Worn& a, const metaped::Worn& b) { return putRank(a.cat) < putRank(b.cat); });
    for (const metaped::Worn& x : before) {
        if (!x.item || (bodyPiece(x.item, x.cat) && haircolour::placeKind(x.cat) < 0 && !personPiece(x.item)) || wearsPiece(after, x.item) || wearlook::tookOff(p, x.item)) continue;  // (their lipstick and eyeliner too)
        metaped::PieceKey k = x.key;
        if (x.keyAt < 0 || !k.lo) {
            if (!metaped::pieceKey(p, x.item, &k, nullptr)) continue;
        }
        ++tried;
        if (wearKeys(p, {k}, nullptr) > 0) ++back;
        else util::log("wardrobe: %s: %08X (%s) the build dropped didn't go back on", what, x.item, metaped::name(x.cat).c_str());
    }
    // 1.3.9 (Nate: "i applied some makeup and my outfit completely reset"; his logs: a build filled in clothes from the outfit
    // the game keeps for her): what the build put on that wasn't on before comes off again (never the body, hair or its colour)
    int filled = 0;
    if ((built || wearlook::lookOn(p)) && alive(p)) {  // over a look that wouldn't build, too: it went on again piece by piece
        std::vector<metaped::Worn> now;
        metaped::worn(p, &now, nullptr);
        std::string list;
        for (const metaped::Worn& x : now) {
            if (!x.item || (bodyPiece(x.item, x.cat) && !overBody(now, x)) || metaped::hair(x.cat) || haircolour::placeKind(x.cat) >= 0 || wearsPiece(before, x.item)) continue;
            if (metaped::removeItem(p, x.item, nullptr)) ++filled, list += util::fmt(" %08X", x.item);
        }
        if (filled) util::log("wardrobe: %s: %d pieces the build filled in (from the outfit the game keeps) taken off again:%s", what, filled, list.c_str());
    }
    if (built && alive(p) && !wearlook::lookOn(p)) sayDetail(p, "after the build, no look on"), watchDetail(p);  // 1.4.1: only said: not known to need it
    if (redrawColours) redrawHairColour(p);  // 1.3.8: not after a slider colour (it put the list colour back over it)
    util::log("wardrobe: %s: %s built again as a whole%s, %d pieces it dropped put back (%d tried)", what, pedLabel(p).c_str(),
              built ? "" : why.empty() ? " (it didn't hold: piece by piece instead)" : (" (the game didn't build it: " + why + ")").c_str(), back, tried);
    return built ? back : -1;
}

// 1.3.9 (Nate, 25 Dec: "my game froze and i was out of the car and on the ground after freeze"): after a save of the game's,
// only what's different.
// What the wardrobe listed in the last seconds, while a look is on (listedTick).
std::vector<std::pair<double, std::vector<uint32_t>>> g_listedAt;
constexpr double kListedEvery = 5.0, kListedFor = 12.0;
void listedSeen(double now, const std::vector<uint32_t>& items) {
    g_listedAt.emplace_back(now, items);
    while (g_listedAt.size() > 1 && (now - g_listedAt.front().first > kListedFor || now < g_listedAt.front().first)) g_listedAt.erase(g_listedAt.begin());
}
void listedTick(double now) {
    if (!g_listedAt.empty() && now - g_listedAt.back().first < kListedEvery && now >= g_listedAt.back().first) return;
    bool ok = false;
    const std::vector<uint32_t> v = wornItems(&ok);
    if (ok) listedSeen(now, v);
}
Listed listedNow(int lead) {
    Listed l;
    l.items = wornItems(&l.ok);
    // 1.4.2 (Nate, 26 Dec: "tattoos are still not saving"; his log, six times out of six: the save is asked for 50 to 150 ms before
    // the other mod sees the tattoo as bought, so it's listed as worn already when the save begins): only what was listed all
    // through the last seconds is old. The rest came just now
    const double now = util::now();
    std::vector<uint32_t> old;
    for (uint32_t it : l.items) {
        const bool was = std::all_of(g_listedAt.begin(), g_listedAt.end(), [&](const auto& s) {
            return (now - s.first > kListedFor && &s != &g_listedAt.back()) || std::find(s.second.begin(), s.second.end(), it) != s.second.end();
        });
        (was ? old : l.late).push_back(it);
        if (!was && std::find(g_listedAt.back().second.begin(), g_listedAt.back().second.end(), it) == g_listedAt.back().second.end()) l.just.push_back(it);
    }
    l.items = old;
    if (lead == 0 || lead == 1) l.keptKnown = g_keptKnown[lead], l.kept = g_keptItems[lead];
    return l;
}
bool isTattoo(uint32_t item) { return personGroup(item, 0) == 2; }
// 1.4.2 (Nate, 26 Dec: "when i edit in their mod tattoos it shows in our menu but not on her body"; his log, three times out of
// three: buying a tattoo starts a save of the game's, the tattoo goes on while it's written, and the look after the save took it
// for the game's own doing: "off: 2FD7BD5D"). A pick is told from what the game fills in by itself: the wardrobe lists it as
// worn and didn't a few seconds before the save, and it isn't in the outfit that was last written for them, so it can't come from there.
Meanwhile meanwhile(const Ped& p, const std::vector<metaped::Worn>& was, const Listed& before) {
    Meanwhile m;
    std::vector<metaped::Worn> now;
    if (!before.ok || !alive(p) || was.empty() || !metaped::worn(p, &now, nullptr) || now.empty()) return m;
    bool ok = false;
    const std::vector<uint32_t> list = wornItems(&ok);
    if (!ok) return m;
    auto in = [](const std::vector<uint32_t>& v, uint32_t it) { return std::find(v.begin(), v.end(), it) != v.end(); };
    std::vector<uint32_t> news;
    for (uint32_t it : list) {
        if (in(before.items, it)) continue;
        news.push_back(it);
        if (const auto k = g_kitOf.find(it); k != g_kitOf.end()) news.insert(news.end(), k->second.begin(), k->second.end());  // the parts it's made of
    }
    std::string said;
    bool person = false;  // hair, makeup, nails or a tattoo was bought
    std::vector<uint32_t> places;  // where a new tattoo is
    for (const metaped::Worn& x : now) {
        if (!x.item || wearsPiece(was, x.item)) continue;
        const int group = personGroup(x.item, x.cat);
        const bool tattoo = group == 2;
        const bool fresh = in(news, x.item), kept = in(before.kept, x.item);
        if (tattoo) said += util::fmt(" %08X(%s%s%s)", x.item, !in(list, x.item) ? "not listed" : fresh ? in(before.late, x.item) ? "listed just before" : "listed since" : "listed for long",
                                      kept ? ", in the outfit written last" : "", before.keptKnown ? "" : ", that outfit isn't known");
        // (one in that outfit too: taken off here since it was written, and bought again: then it was listed right before the save)
        if (!fresh || (before.keptKnown ? kept && !(tattoo && in(before.just, x.item)) : !tattoo)) continue;
        if (!tattoo && wearlook::tookOff(p, x.item) && wearlook::looksOwn(p, x.item)) continue;  // the look's own jewellery and clothes you took off stay off
        m.picked.push_back(x.item);
        person = person || group >= 0;
        if (tattoo) places.push_back(x.cat);
    }
    // 1.4.2 (the same log, 17:52:42 and 17:54:25: no top on her, a tattoo bought, and the game put her own hoodie on her, listed as
    // worn too): with something bought for the person, clothes that come on are the game's doing
    if (person)
        m.picked.erase(std::remove_if(m.picked.begin(), m.picked.end(), [&](uint32_t it) {
            const auto x = std::find_if(now.begin(), now.end(), [it](const metaped::Worn& y) { return y.item == it; });
            const CatItem* c = catalog(it);
            return personGroup(it, x->cat) < 0 && (clothing(it, x->cat) || (c && kCats[c->cat].group == 0));
        }), m.picked.end());
    // a tattoo off the list and off them was taken off there. With another one bought, only where that one is: the game can lose
    // the others from its list then (17:54:26: the third gone from it once the fourth was bought)
    for (const metaped::Worn& x : was)
        if (x.item && personGroup(x.item, x.cat) == 2 && !wearsPiece(now, x.item) && !in(list, x.item)) {
            const bool known = in(before.items, x.item) || in(before.late, x.item) ||
                               std::any_of(g_listedAt.begin(), g_listedAt.end(), [&](const auto& s) { return in(s.second, x.item); });
            const bool undone = known && (places.empty() || in(places, x.cat));
            said += util::fmt(" -%08X(%s)", x.item, undone ? "taken off there" : known ? "lost from the list, another place" : "never listed");
            if (undone) m.undone.push_back(x.item);
        }
    if (!said.empty()) util::log("wardrobe: %s: tattoos that changed by themselves:%s", pedLabel(p).c_str(), said.c_str());
    return m;
}
void tattoosFollow(const Ped& me, const std::vector<uint32_t>& on, const std::vector<uint32_t>& off) {
    if (!alive(me) || !wearlook::lookOn(me)) return;
    const std::string who = pedLabel(me);
    auto in = [](const std::vector<uint32_t>& v, uint32_t it) { return std::find(v.begin(), v.end(), it) != v.end(); };
    std::vector<uint32_t> places, gone;
    std::vector<metaped::Worn> now = everyPiece(me);
    int put = 0, failed = 0;
    g_bakeHold = true;
    auto wear = [&](uint32_t it) { wearOnPed(me, who, it, pieceName(it, 0), true) ? ++put : ++failed; };
    for (uint32_t it : on) if (!wearsPiece(now, it)) wear(it);
    if (put) now = everyPiece(me);
    for (const metaped::Worn& x : now) if (in(on, x.item)) places.push_back(x.cat);
    for (uint32_t it : off) {
        if (wearsPiece(now, it)) continue;  // still on them: nobody took it off
        const std::vector<uint32_t> parts = partsOf(it);
        const bool there = on.empty() || parts.empty() || std::any_of(parts.begin(), parts.end(), [&](uint32_t c) { return in(places, c); });
        if (there || !wearlook::keptWith(me, it)) gone.push_back(it);
        else wear(it);
    }
    g_bakeHold = false;
    wearlook::tattoosKept(me, on, gone);
    if (put && alive(me) && wearlook::lookOn(me)) wearlook::bake(me);
    util::log("wardrobe: tattoos bought or taken off in the game, on %s's look: %zu listed on, %zu off: %d had to be put on, %zu taken off there, %d didn't go on; the clothes stay as they are",
              who.c_str(), on.size(), off.size(), put, gone.size(), failed);
    ui::refresh();
}
int putBackPieces(const Ped& p, const std::vector<metaped::Worn>& was, const char* what, bool* cover, const Meanwhile& m) {
    *cover = false;
    std::vector<metaped::Worn> now;
    if (!alive(p) || was.empty() || !metaped::worn(p, &now, nullptr) || now.empty()) return 0;
    auto covering = [](const metaped::Worn& x) { return metaped::buildPart(x.cat) || metaped::covers(x.cat) || clothing(x.item, x.cat); };
    std::vector<metaped::Worn> gone;
    std::string back, off, left, kept;
    auto in = [](const std::vector<uint32_t>& v, uint32_t it) { return std::find(v.begin(), v.end(), it) != v.end(); };
    auto inItsPlace = [&](const metaped::Worn& x) {  // 1.4.2: something picked is where x was (tattoos go side by side)
        return personGroup(x.item, x.cat) != 2 && std::any_of(now.begin(), now.end(), [&](const metaped::Worn& y) {
            return in(m.picked, y.item) && (y.cat == x.cat || (covers(y.item, y.cat) & covers(x.item, x.cat)));
        });
    };
    for (uint32_t it : m.picked) kept += util::fmt(" %08X", it);
    for (uint32_t it : m.undone) kept += util::fmt(" -%08X", it);
    if (!kept.empty()) util::log("wardrobe: %s: %s: picked in the game while the save was written, so it stays:%s", what, pedLabel(p).c_str(), kept.c_str());
    for (const metaped::Worn& x : was) {
        if (!x.item || wearsPiece(now, x.item) || wearlook::tookOff(p, x.item) || in(m.undone, x.item) || inItsPlace(x)) continue;
        if (wearlook::leftOver(p, x)) { left += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str()); continue; }
        gone.push_back(x);
    }
    const int w = game::leadOfPed(p);
    outside::replace(outside::instead(w, p, gone), &gone);
    std::stable_sort(gone.begin(), gone.end(), [](const metaped::Worn& a, const metaped::Worn& b) { return putRank(a.cat) < putRank(b.cat); });
    int n = 0;
    for (const metaped::Worn& x : gone) {
        *cover = *cover || covering(x);
        if (metaped::buildPart(x.cat)) continue;  // a head or a body layer: a build's
        metaped::PieceKey k = x.key;
        if ((x.keyAt < 0 || !k.lo) && !metaped::pieceKey(p, x.item, &k, nullptr)) continue;
        const bool on = wearKeys(p, {k}, nullptr) > 0;
        n += on, back += util::fmt(" %08X(%s)%s", x.item, metaped::name(x.cat).c_str(), on ? "" : " refused");
    }
    for (const metaped::Worn& x : now) {
        if (!x.item || in(m.picked, x.item) || wearsPiece(was, x.item) || metaped::buildPart(x.cat) || metaped::hair(x.cat) || haircolour::placeKind(x.cat) >= 0) continue;
        // a part of the person only where theirs went back on
        if (bodyPiece(x.item, x.cat) && std::none_of(gone.begin(), gone.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat && y.item != x.item; })) continue;
        *cover = *cover || covering(x);
        if (metaped::removeItem(p, x.item, nullptr)) ++n, off += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
    }
    if (!back.empty() || !off.empty() || !left.empty())
        util::log("wardrobe: %s: %s: back on:%s; off:%s%s%s", what, pedLabel(p).c_str(), back.empty() ? " nothing" : back.c_str(), off.empty() ? " nothing" : off.c_str(),
                  left.empty() ? "" : "; left over from someone they were before, not put back:", left.c_str());
    return n;
}

// ---- 1.3.2: the person's own pieces (hair, beards, their colours, brows, makeup, nails, tattoos, chest hair) -------------
namespace {
// 0 hair and its colour, 1 facial hair, its colour and chest hair, 2 tattoos, 3 makeup, brows and nails; -1 neither.
int personGroup(uint32_t item, uint32_t cat) {
    if (const int c = listOf(item); c >= 0 && !(cat && pickList(item))) {  // (1.3.9: brows, lashes, body hair and skin of the game's people: by their place)
        const std::string cn = kCats[c].name;
        if (kCats[c].group != 1) return -1;
        if (cn == "Hairstyles" || cn == "Hair Color") return 0;
        if (cn == "Facial Hair" || cn == "Facial Hair & Brow Color" || cn == "Chest Hair") return 1;
        if (cn == "Tattoos") return 2;
        if (cn == "Makeup" || cn == "Nails" || cn == "Eyebrows") return 3;
        return -1;
    }
    if (!cat) return -1;
    // 1.3.6 (Jamie Cross, Army Marauder Shirtless, clothes only: "1 piece not as saved", 435C1AA9:B0D52151): the hair and
    // facial hair places the hair colour code knows, some of which the game's category names don't tell
    if (const int k = haircolour::placeKind(cat); k >= 0) return k;
    // 1.3.8 (Pool Boy, clothes only, in a 1.3.7 log: Body Hair From Someone came off at 22:43:39): chest, body, arm and leg
    // hair and their colours are the person's too, so a clothes-only outfit keeps them (the faces code's list, 1.3.3)
    static const uint32_t kHairOfBody[] = {
        0x775184B7u, 0x49EE9212u, 0xFB4967A8u,  // chesthair (alt, proxy)
        0xA228CC57u, 0x2B3F474Eu, 0x487DDE35u,  // bodyhair
        0x1A6F9D53u, 0xE0CEB27Cu, 0xD766E162u,  // bodyhaircolor
        0x904BB7CEu, 0x85960AFBu, 0xB3228FA4u,  // leghair
        0x926F8865u, 0x6465BA80u, 0xD91CEEDFu,  // leghaircolor
    };
    if (std::find(std::begin(kHairOfBody), std::end(kHairOfBody), cat) != std::end(kHairOfBody)) return 1;
    const std::string n = metaped::name(cat);
    {
        const std::string l = util::lower(n);
        if (l.find("chesthair") != std::string::npos || l.find("bodyhair") != std::string::npos || l.find("armhair") != std::string::npos ||
            l.find("leghair") != std::string::npos)
            return 1;
    }
    if (n.find("beard") != std::string::npos) return 1;
    if (metaped::hair(cat) || n == "haircolor" || n.find("hairstrands") != std::string::npos) return 0;
    if (n.rfind("makeup", 0) == 0 || n == "brows" || n == "browscolor") return 3;
    return -1;
}
bool g_lookKeep[4] = {false, false, false, false};  // Character Looks: keep hair, facial hair, tattoos, makeup
// Worker: after a Character Look went on lead p, their own pieces of the kept groups (from `before`) back on, and the
// look's own pieces of those groups off. How many changed.
int keepThroughLook(const Ped& p, const std::vector<metaped::Worn>& before) {
    if (!alive(p)) return 0;
    int changed = 0;
    const std::vector<metaped::Worn> now = everyPiece(p);
    for (const metaped::Worn& y : now) {  // the look's, in a kept group: off (a hair comes off as the old one goes on)
        const int g = personGroup(y.item, y.cat);
        if (g < 0 || !g_lookKeep[g] || !y.item || wearsPiece(before, y.item) || metaped::hair(y.cat)) continue;
        if (metaped::bodyPart(y.cat) && !catalog(y.item) && metaped::name(y.cat).rfind("makeup", 0) != 0 && metaped::name(y.cat) != "haircolor" &&
            metaped::name(y.cat) != "browscolor")
            continue;  // part of the person (nails, brows of the model): left as the look made it
        metaped::removeItem(p, y.item, nullptr);
        ++changed;
    }
    if (changed) for (int i = 0; i < 3; ++i) WAIT(0);
    std::vector<metaped::Worn> back;
    for (const metaped::Worn& x : before) {
        const int g = personGroup(x.item, x.cat);
        if (g >= 0 && g_lookKeep[g] && x.item && !wearsPiece(everyPiece(p), x.item)) back.push_back(x);
    }
    // colours last (a hair put on after its colour takes the colour off)
    std::stable_partition(back.begin(), back.end(), [](const metaped::Worn& x) {
        const std::string n = metaped::name(x.cat);
        const CatItem* c = catalog(x.item);
        const bool colour = n == "haircolor" || n == "browscolor" || (c && (std::string(kCats[c->cat].name) == "Hair Color" ||
                                                                           std::string(kCats[c->cat].name) == "Facial Hair & Brow Color"));
        return !colour;
    });
    const std::string who = pedLabel(p);
    for (const metaped::Worn& x : back) {
        if (!alive(p)) break;
        const uint32_t pack = catalog(x.item) || x.keyAt < 0 ? 0 : uint32_t(x.key.lo >> 32);
        if (wearOnPed(p, who, x.item, pieceName(x.item, x.cat), true, pack, &x)) ++changed;
        else if (x.keyAt >= 0 && x.key.lo && metaped::wearPiece(p, x.key)) ++changed;  // a model's own piece, by the key it had
        else util::log("wardrobe: %s's own %08X (%s) didn't go back on over the look", who.c_str(), x.item, metaped::name(x.cat).c_str());
    }
    util::log("wardrobe: Character Looks kept %s's own%s%s%s%s: %d pieces changed", who.c_str(), g_lookKeep[0] ? " hair" : "",
              g_lookKeep[1] ? " facial hair" : "", g_lookKeep[2] ? " tattoos" : "", g_lookKeep[3] ? " makeup" : "", changed);
    return changed;
}
// The current person (hair, colours, makeup, tattoos...) as outfit tokens: wardrobe items and 1:1 pieces.
std::string personTokens(const Ped& sp) {
    std::string s;
    for (const Owned& o : g_c.items)
        if (o.worn && personGroup(o.item, 0) >= 0) s += util::fmt(",%08X", o.item);
    if (game::exists(sp)) {
        std::vector<metaped::Worn> v;
        for (const metaped::Worn& x : everyPiece(sp))
            if (personGroup(x.item, x.cat) >= 0 || bodyPiece(x.item, x.cat)) v.push_back(x);
        s += exactTokens(v);
    }
    return s;
}
}  // namespace
bool* lookKeepHair() { return &g_lookKeep[0]; }
bool* lookKeepFacialHair() { return &g_lookKeep[1]; }
bool* lookKeepTattoos() { return &g_lookKeep[2]; }
bool* lookKeepMakeup() { return &g_lookKeep[3]; }
bool isClothesOnly(const std::string& list) { return list.rfind("only:clothes", 0) == 0 || list.find(",only:clothes") != std::string::npos; }
bool headHair(uint32_t item, uint32_t cat) { return personGroup(item, cat) == 0 || (!catalog(item) && hairPin(cat)); }
void hairChangedNow() { g_hairChangedAt = util::now(); }
namespace {
bool colourPiece(uint32_t item, uint32_t cat) {  // a piece of the Wardrobe's colour lists
    const std::string cn = listName(item);
    return cn == "Hair Color" || cn == "Facial Hair & Brow Color" || (cat && metaped::name(cat) == "haircolor");
}
bool hairPiece(uint32_t item, uint32_t cat) { return headHair(item, cat) || colourPiece(item, cat); }
}  // namespace
bool savedSets(const std::string& list, uint32_t* hair, uint32_t* facial) {
    *hair = *facial = 0;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.rfind("hairset:", 0) != 0) continue;
        const std::vector<std::string> f = util::split(t.substr(8), ':');
        if (f.size() > 0) *hair = uint32_t(strtoul(f[0].c_str(), nullptr, 16));
        if (f.size() > 1) *facial = uint32_t(strtoul(f[1].c_str(), nullptr, 16));
        return true;
    }
    return false;
}
uint32_t savedDrawn(const std::string& list) {
    for (const std::string& raw : util::split(list, ','))
        if (const std::string t = util::trim(raw); t.rfind("hairdrawn:", 0) == 0) return uint32_t(strtoul(t.c_str() + 10, nullptr, 16));
    return 0;
}
bool outfitHasHair(const std::string& list) { uint32_t a, b; return savedSets(list, &a, &b); }
bool hairColourPiece(const metaped::Worn& x) { return colourPiece(x.item, x.cat); }
std::vector<metaped::Worn> savedHair(const std::string& list) {
    std::vector<metaped::Worn> v;
    if (!outfitHasHair(list)) return v;
    for (const std::string& raw : util::split(list, ',')) {
        std::string t = util::trim(raw);
        if (t.rfind("hair:", 0) == 0) t = "=" + t.substr(5);
        std::vector<metaped::Worn> one;
        if (t.find(':') == std::string::npos || !exactToken(t, &one)) continue;
        for (const metaped::Worn& x : one)
            if (hairPiece(x.item, x.cat) && !wearsPiece(v, x.item)) v.push_back(x);
    }
    return v;
}
// 1.3.9: a saved outfit's hair colours over a swapped face or body or a saved ped. Each goes on where none is (it's drawn
// then), the one that was there comes off first and goes back if the game refuses the new one: never left without one.
int wearColours(const Ped& p, const std::vector<metaped::Worn>& colours, const std::string& what) {
    int n = 0;
    for (const metaped::Worn& x : colours) {
        if (!alive(p)) break;
        const std::vector<metaped::Worn> on = everyPiece(p);
        if (wearsPiece(on, x.item)) { ++n; continue; }
        metaped::PieceKey k = x.key;
        if ((x.keyAt < 0 || !k.lo) && !metaped::pieceKey(p, x.item, &k, nullptr) && !builtKey(p, x.item, &k)) {
            util::log("wardrobe: %s: its hair colour %08X has no key: the one on now stays", what.c_str(), x.item);
            continue;
        }
        kitsFirst(p, {k}, 2.0);  // 2.0.0 beta 12
        const int lead = game::leadOfPed(p);
        const uint32_t ch = lead == 1 ? 0x072B3FF4u : lead == 0 ? 0xD058819Fu : 0;
        const uint32_t held = ch ? heldOutfitOf(ch) : 0;  // as in redrawHairColour: it refuses a colour while it's held
        if (held) setHeldOutfitOf(ch, 0);
        std::vector<metaped::PieceKey> old;
        for (const metaped::Worn& y : on)
            if (y.item && y.cat == x.cat) {
                metaped::PieceKey ok = y.key;
                if ((y.keyAt >= 0 && ok.lo) || metaped::pieceKey(p, y.item, &ok, nullptr)) old.push_back(ok);
                metaped::removeItem(p, y.item, nullptr);
            }
        for (int i = 0; i < 3; ++i) WAIT(0);
        auto put = [&p](const metaped::PieceKey& key) {
            askPiece(key);
            bool ok = false;
            for (int i = 0; i < 20 && alive(p) && !(ok = metaped::wearPiece(p, key)); ++i) WAIT(100);
            return ok;
        };
        const bool ok = put(k);
        if (!ok) for (const metaped::PieceKey& o : old) put(o);
        if (held && heldOutfitOf(ch) == 0) {
            std::string kw;
            if (!(wearlook::lookOn(p) && keepInSave(p, ch, &kw))) setHeldOutfitOf(ch, held);
        }
        if (ok) ++n, g_hairChangedAt = util::now();
        if (ok && wearlook::lookOn(p)) wearlook::pieceOn(p, x);
        util::log("wardrobe: %s: its hair colour %08X (%s): %s", what.c_str(), x.item, displayName(x.item).c_str(), ok ? "on" : "refused, the one from before put back");
    }
    return n;
}
std::string personWithHair(const std::string& person, const std::vector<metaped::Worn>& on, const std::string& list) {
    const std::vector<metaped::Worn> saved = savedHair(list);
    const bool self = outfitHasSelf(list);
    std::vector<metaped::Worn> selves;
    for (const metaped::Worn& x : selfFor(on, savedSelf(list)))
        if (x.picked || selfPiece(x.item, x.cat)) selves.push_back(x);  // (the loose ones are in the list with the clothes)
    if (saved.empty() && !self) return person;
    const bool style = std::any_of(saved.begin(), saved.end(), [](const metaped::Worn& x) { return !colourPiece(x.item, x.cat); });
    std::set<uint32_t> places, gone;
    for (const metaped::Worn& x : saved) places.insert(x.cat), gone.insert(x.item);  // the saved ones are added once, below
    for (const metaped::Worn& x : on)
        if (places.count(x.cat) || (style && headHair(x.item, x.cat)) || (self && selfPiece(x.item, x.cat))) gone.insert(x.item);
    for (const metaped::Worn& x : selves) gone.insert(x.item);  // added once, below
    if (self)  // their own brows and nails, with nothing saved in that place, stay
        for (const metaped::Worn& x : on)
            if (naturalPiece(x.item, x.cat) && std::none_of(selves.begin(), selves.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat; })) gone.erase(x.item);
    std::string out;
    for (const std::string& t : util::split(person, ',')) {
        if (t.empty()) continue;
        const uint32_t item = uint32_t(strtoul(t.c_str() + (t[0] == '='), nullptr, 16));
        if (gone.count(item) || (t[0] != '=' && ((style && headHair(item, 0)) || (self && selfPiece(item, 0))))) continue;
        out += "," + t;
    }
    for (const std::string& raw : util::split(list, ',')) {  // the wardrobe's own, worn the wardrobe's way as when saved
        const std::string t = util::trim(raw);
        if (t != "self:worn" && (t.rfind("hair:", 0) == 0 || t.rfind("self:", 0) == 0) && t.find(':', 5) == std::string::npos) out += "," + t.substr(5);
    }
    return out + exactTokens(saved) + exactTokens(selves);
}
bool pickPending() { return g_hcPending != 0; }
bool outfitHasSelf(const std::string& list) {
    for (const std::string& t : util::split(list, ','))
        if (util::trim(t) == "self:worn") return true;
    return false;
}
bool loosePiece(uint32_t item, uint32_t cat) {
    if (!item || !cat || metaped::listable(cat) || metaped::bodyPart(cat) || hairPin(cat) || personGroup(item, cat) >= 0) return false;
    const places::Place* pl = places::find(cat);
    if (pl) return pl->kind == places::Kind::Item;
    return catalog(item) || extra(item);
}
bool naturalPlace(uint32_t item, uint32_t cat) {
    return item && !catalog(item) && (cat == 0x7C50AD43u || cat == 0xC9469A2Bu || cat == 0xB7F3ECA1u || cat == 0xC97C0C01u || cat == 0x2F8556CDu);  // brows, fingernails (alt, proxy)
}
bool naturalPiece(uint32_t item, uint32_t cat) { return naturalPlace(item, cat) && !isPicked(item); }
metaped::Worn ownUnderPick(const metaped::Worn& x);
std::vector<metaped::Worn> selfFor(const std::vector<metaped::Worn>& on, const std::vector<metaped::Worn>& saved) {
    std::vector<metaped::Worn> out;
    for (const metaped::Worn& x : saved) {
        const auto own = std::find_if(on.begin(), on.end(), [&x](const metaped::Worn& y) { return y.cat == x.cat && naturalPiece(y.item, y.cat); });
        if (x.picked || !naturalPlace(x.item, x.cat)) out.push_back(x);  // 1.3.9: a picked one is what was seen
        else if (own != on.end()) out.push_back(*own);
        else out.push_back(ownUnderPick(x));  // brows picked from a list are on now: their own from before those
    }
    return out;
}
bool selfPiece(uint32_t item, uint32_t cat) {
    if (!item || headHair(item, cat) || colourPiece(item, cat)) return false;  // the hair has its own tokens
    if (pickList(item) && !bodyList(item) && isPicked(item)) return true;  // 1.3.9: brows and lashes put on from their list
    if (listOf(item) >= 0 && !(cat && pickList(item))) {
        const std::string cn = listName(item);
        return cn == "Facial Hair" || cn == "Chest Hair" || cn == "Tattoos" || cn == "Eyebrows" || cn == "Makeup" || cn == "Nails";
    }
    if (!cat) return false;
    if (naturalPiece(item, cat) || haircolour::placeKind(cat) == 1) return true;  // brows, nails; beards, stubble, chest hair
    if (metaped::hair(cat)) return true;
    if (metaped::name(cat).rfind("makeup", 0) == 0) return true;
    const places::Place* pl = places::find(cat);
    return pl && (pl->kind == places::Kind::Tattoo || pl->kind == places::Kind::Makeup || pl->kind == places::Kind::Brows);
}
std::vector<metaped::Worn> savedSelf(const std::string& list) {
    std::vector<metaped::Worn> v;
    if (!outfitHasSelf(list)) return v;
    std::set<uint32_t> picked;  // 1.3.9
    for (const std::string& raw : util::split(list, ','))
        if (const std::string t = util::trim(raw); t.rfind("picked:", 0) == 0) picked.insert(uint32_t(strtoul(t.c_str() + 7, nullptr, 16)));
    for (const std::string& raw : util::split(list, ',')) {
        std::string t = util::trim(raw);
        const bool self = t.rfind("self:", 0) == 0;
        if (self) t = "=" + t.substr(5);
        std::vector<metaped::Worn> one;
        if (t.find(':') == std::string::npos || !exactToken(t, &one)) continue;
        for (metaped::Worn& x : one) {
            x.picked = self && picked.count(x.item);
            if ((self ? x.picked || selfPiece(x.item, x.cat) : loosePiece(x.item, x.cat)) && !wearsPiece(v, x.item)) v.push_back(x);
        }
    }
    return v;
}
void layersWanted(const Ped& p, const std::vector<metaped::Worn>& saved) {
    if (g_layersOff.empty() || !alive(p)) return;
    const uint64_t m = game::modelOf(p);
    int n = 0;
    for (const metaped::Worn& x : saved)
        if (layerKeptOff(p, x.item)) forgetLayer(m, x.item), ++n;
    if (!n) return;
    saveLayers();
    util::log("wardrobe: %d body layers kept off are part of the save going on: not kept off any more", n);
}
int selfOff(const Ped& p, const std::vector<metaped::Worn>& saved0, const std::string& what) {
    int n = 0;
    std::string off, stays;
    const std::vector<metaped::Worn> on = everyPiece(p);
    const std::vector<metaped::Worn> saved = selfFor(on, saved0);
    for (const metaped::Worn& x : on) {
        if (!alive(p)) break;
        if (!(selfPiece(x.item, x.cat) || loosePiece(x.item, x.cat)) || naturalPiece(x.item, x.cat) || wearsPiece(saved, x.item)) continue;
        // the save's own piece for that place was refused: what was there stays
        if (std::any_of(saved.begin(), saved.end(), [&](const metaped::Worn& y) { return y.cat == x.cat && !wearsPiece(on, y.item) && !wearsPiece(on, uint32_t(y.key.lo)); })) continue;
        if (std::any_of(saved.begin(), saved.end(), [&x](const metaped::Worn& y) { return y.keyAt >= 0 && uint32_t(y.key.lo) == x.item; })) continue;  // it went on as this
        const bool gone = metaped::removeItem(p, x.item, nullptr);
        if (gone) ++n, wearlook::pieceOff(p, x.item), unpick(p, x.item, true);
        (gone ? off : stays) += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
    }
    if (n) for (int i = 0; i < 3; ++i) WAIT(0);
    if (n || !stays.empty()) util::log("wardrobe: %s: not in it, taken off:%s%s%s", what.c_str(), n ? off.c_str() : " none", stays.empty() ? "" : "; the game keeps on:", stays.c_str());
    return n;
}
std::string clothesOnly(const std::string& list, bool withHair, bool withSelf) {
    std::string out = "only:clothes";
    if (withSelf) out += ",self:worn";
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.empty() || t == "only:clothes" || t.rfind("wear:", 0) == 0) continue;  // a look from Wear Their Look is a person
        if (t.rfind("picked:", 0) == 0) {  // 1.3.9
            if (withSelf) out += "," + t;
            continue;
        }
        if (t.rfind("hairset:", 0) == 0 || t.rfind("hairdrawn:", 0) == 0 || t.rfind("hair:", 0) == 0) {  // 1.3.9
            if (withHair) out += "," + t;
            continue;
        }
        if (t.rfind("self:", 0) == 0) {
            if (withSelf && t != "self:worn") out += "," + t;
            continue;
        }
        if (t[0] == '=') {
            const std::vector<std::string> f = util::split(t.substr(1), ':');
            const uint32_t item = f.size() >= 1 ? uint32_t(strtoul(f[0].c_str(), nullptr, 16)) : 0;
            const uint32_t cat = f.size() >= 2 ? uint32_t(strtoul(f[1].c_str(), nullptr, 16)) : 0;
            if (withHair && hairPiece(item, cat)) out += ",hair:" + t.substr(1);
            if (withHair && hairPiece(item, cat)) continue;
            if (withSelf && selfPiece(item, cat)) { out += ",self:" + t.substr(1); continue; }
            if (personGroup(item, cat) >= 0 || bodyPiece(item, cat)) continue;
        } else if (t.rfind("live:", 0) == 0) {
            if (personGroup(uint32_t(strtoul(t.c_str() + 5, nullptr, 16)), 0) >= 0) continue;
        } else if (t.rfind("look:", 0) != 0) {
            if (withHair && hairPiece(uint32_t(strtoul(t.c_str(), nullptr, 16)), 0)) { out += ",hair:" + t; continue; }
            if (withSelf && selfPiece(uint32_t(strtoul(t.c_str(), nullptr, 16)), 0)) { out += ",self:" + t; continue; }
            if (personGroup(uint32_t(strtoul(t.c_str(), nullptr, 16)), 0) >= 0) continue;
        }
        out += "," + t;
    }
    return out;
}
int addToGameWardrobe(const std::string& list, int* notAdded) {
    int added = 0, refused = 0;
    if (!reload()) { if (notAdded) *notAdded = 0; return 0; }
    std::vector<uint32_t> items;
    auto add = [&items](uint32_t id) { if (id && catalog(id) && !isBody(id) && std::find(items.begin(), items.end(), id) == items.end()) items.push_back(id); };
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.empty() || t.rfind("wear:", 0) == 0 || t.rfind("look:", 0) == 0 || t.rfind("only:", 0) == 0) continue;
        if (t[0] == '=') add(uint32_t(strtoul(t.c_str() + 1, nullptr, 16)));
        else if (t.rfind("live:", 0) == 0) add(uint32_t(strtoul(t.c_str() + 5, nullptr, 16)));
        else add(uint32_t(strtoul(t.c_str(), nullptr, 16)));
    }
    for (uint32_t id : items) {
        const CatItem* c = catalog(id);
        if (c && !fits(*c) && !g_allGenders) { ++refused; continue; }  // the other gender's: the game's wardrobe won't list it
        // hairstyles and hair colours have no place in the game's wardrobe (the engine's research: no slot offered): not tried
        if (c) {
            const std::string cn = kCats[c->cat].name;
            if (cn == "Hairstyles" || cn == "Hair Color" || cn == "Facial Hair" || cn == "Facial Hair & Brow Color") continue;
        }
        if (ensureOwned(id)) ++added;
        else ++refused;
    }
    util::log("wardrobe: an outfit's %zu catalog pieces added to %s's own wardrobe: %d there, %d the game wouldn't take", items.size(), whoName(), added, refused);
    if (notAdded) *notAdded = refused;
    return added;
}
std::vector<std::pair<uint32_t, std::string>> hairColours(bool facial) {
    std::vector<std::pair<uint32_t, std::string>> out;
    reload();
    const std::string want = facial ? "Facial Hair & Brow Color" : "Hair Color";
    // colour order by the words in their names: black, browns, reds, blondes, greys and whites, then the bright ones
    static const char* const kOrder[] = {"black", "espresso", "chocolate", "dark brown", "brown", "chestnut", "auburn", "mahogany", "copper",
                                         "red", "ginger", "strawberry", "caramel", "honey", "golden", "blonde", "platinum", "ash",
                                         "gray", "grey", "silver", "white", "pink", "rose", "lilac", "lavender", "purple", "violet",
                                         "blue", "teal", "turquoise", "green", "mint", "orange", "yellow"};
    auto rank = [](const std::string& name) {
        const std::string n = util::lower(name);
        for (size_t i = 0; i < sizeof(kOrder) / sizeof(kOrder[0]); ++i)
            if (n.find(kOrder[i]) != std::string::npos) return int(i);
        return int(sizeof(kOrder) / sizeof(kOrder[0]));
    };
    std::vector<std::pair<int, std::pair<uint32_t, std::string>>> v;
    for (int i = 0; i < kItemCount; ++i) {
        const CatItem& c = kItems[i];
        if (want != kCats[c.cat].name || !fits(c)) continue;
        const std::string l = label(c);
        v.push_back({rank(l), {c.id, l}});
    }
    std::stable_sort(v.begin(), v.end(), [](const auto& a, const auto& b) { return a.first != b.first ? a.first < b.first : a.second.second < b.second.second; });
    for (auto& x : v) out.push_back(x.second);
    return out;
}
void wearHairColour(uint32_t item, const std::string& name) { setPiece(item, name, true); }
int makeupPage() { return makeupPageOf(); }
void bodyRows(ui::Menu& m) {
    if (game::lead() < 0) return;
    reload();  // whose lists: Lucia's or Jason's
    peopleLinks(m, {"Body Hair", "Skin Details"}, true);
}
bool isClothingCat(uint32_t cat) { return metaped::listable(cat) && !metaped::hair(cat) && !metaped::bodyPart(cat); }
bool baseClothes(uint32_t item, uint32_t cat) {
    if (!metaped::buildPart(cat) || isBody(item)) return false;
    static const uint32_t kHeads[] = {0x378AD10Cu, 0xC43CD230u, 0x61326BC9u};
    if (std::find(std::begin(kHeads), std::end(kHeads), cat) != std::end(kHeads)) return false;
    const CatItem* c = catalog(item);
    return c && kCats[c->cat].group == 0;
}
bool bodyPiece(uint32_t item, uint32_t cat) { return metaped::bodyPart(cat) && !baseClothes(item, cat); }
bool clothing(uint32_t item, uint32_t cat) { return isClothingCat(cat) || baseClothes(item, cat); }
namespace {
// What a Wardrobe piece covers by its own list there: 1 the top, 2 the legs.
unsigned coversByList(uint32_t item) {
    const CatItem* c = catalog(item);
    if (!c) return 0;
    const std::string n = kCats[c->cat].name;
    if (n == "Pants" || n == "Shorts" || n == "Skirts" || n == "Leggings" || n == "Bikini Bottoms & Leggings") return 2;
    if (n == "Dresses & Jumpsuits" || n == "Coveralls & Unitards" || n == "Bodysuits & Swimsuits") return 3;
    if (n == "T-Shirts & Tops" || n == "Shirts" || n == "Sweatshirts" || n == "Hoodies" || n == "Bras & Bikini Tops") return 1;
    return 0;
}
// Anything worn on the legs or hips, briefs and bikini bottoms too.
bool bottoms(const metaped::Worn& x) {
    return !bodyPiece(x.item, x.cat) && ((covers(x.item, x.cat) & 2) || (coversByList(x.item) & 2) || metaped::name(x.cat).find("undies") != std::string::npos || metaped::name(x.cat).find("lingerie") != std::string::npos);
}
// A Wardrobe piece of the kind the game files with the body's own layers (Nate's logs: the bike shorts, the racerback tops
// and the turtleneck bodysuit): those are what older saves left out.
bool underKind(uint32_t item) {
    const CatItem* c = catalog(item);
    if (!c || !coversByList(item)) return false;
    const std::string cn = kCats[c->cat].name, n = util::lower(label(*c));
    if (cn == "Leggings" || cn == "Bodysuits & Swimsuits") return true;
    for (const char* w : {"bike short", "legging", "tights", "racerback", "bodysuit", "unitard", "base layer"})
        if (n.find(w) != std::string::npos) return true;
    return false;
}
const char* const kUnderAll = "under:all";  // and a person's own, which the Wardrobe has no list of (savedUnder)
const char* const kUnder = "under:worn";  // this list holds the clothes the game files with the body too
bool hasToken(const std::string& list, const char* token) {
    for (const std::string& t : util::split(list, ','))
        if (util::trim(t) == token) return true;
    return false;
}
// The item a token names by the wardrobe's or the menu's own list ("12510F45", "live:12510F45", "hair:...", "self:..."), 0 none.
uint32_t namedItem(const std::string& t) {
    std::string s = t;
    for (const char* pre : {"live:", "hair:", "self:"})
        if (s.rfind(pre, 0) == 0) { s = s.substr(strlen(pre)); break; }
    if (s.size() != 8 || s.find_first_not_of("0123456789ABCDEFabcdef") != std::string::npos) return 0;
    return uint32_t(strtoul(s.c_str(), nullptr, 16));
}
}  // namespace
unsigned covers(uint32_t item, uint32_t cat) {
    if (!metaped::bodyPart(cat)) return metaped::coverage(cat);
    return baseClothes(item, cat) ? coversByList(item) : 0u;
}
bool overBody(const std::vector<metaped::Worn>& on, const metaped::Worn& x) {
    const std::string n = bareCategory(x.cat);
    if (!x.item || isBody(x.item) || (n != "basetops" && n != "basebottoms" && n != "fullbody") || baseClothes(x.item, x.cat)) return false;
    bool up = false, low = false;
    for (const metaped::Worn& y : on) {
        const std::string b = bareCategory(y.cat);
        up = up || b == "bodyuppers", low = low || b == "bodylowers";
    }
    return up && low;
}
std::vector<metaped::Worn> savedUnder(const std::string& list) {
    std::vector<metaped::Worn> v;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.rfind("under:", 0) == 0 && t != kUnder && t != kUnderAll) exactToken("=" + t.substr(6), &v);
    }
    return v;
}
int wearUnder(const Ped& p, const std::string& list, const std::string& name) {
    if (!alive(p) || !hasToken(list, kUnderAll)) return 0;  // an older save says nothing about them: left as they are
    const std::vector<metaped::Worn> saved = savedUnder(list), on = everyPiece(p);
    int n = 0;
    std::string what;
    for (const metaped::Worn& x : on) {
        if (!overBody(on, x) || wearsPiece(saved, x.item) || !metaped::removeItem(p, x.item, nullptr)) continue;
        wearlook::pieceOff(p, x.item);
        ++n, what += util::fmt(" -%08X(%s)", x.item, metaped::name(x.cat).c_str());
    }
    for (const metaped::Worn& x : saved) {
        if (wearsPiece(everyPiece(p), x.item)) continue;
        const bool ok = wearByOwnKey(p, x, name);
        n += ok, what += util::fmt(" %s%08X(%s)", ok ? "+" : "refused ", x.item, metaped::name(x.cat).c_str());
    }
    if (!what.empty()) util::log("wardrobe: %s: tight clothes of a person's own, as saved:%s", name.c_str(), what.c_str());
    return n;
}
void layersNow(const Ped& p, std::vector<metaped::Worn>* off, std::vector<metaped::Worn>* on) {
    off->clear(), on->clear();
    if (!alive(p) || !storyPedNow(p)) return;
    for (const Layer& l : bodyLayers(p, nullptr)) {
        metaped::Worn x;
        x.item = l.item, x.cat = l.cat, x.key = l.key, x.keyAt = l.keyed && l.key.lo ? 0 : -1;
        (l.on ? on : off)->push_back(x);
    }
}
int layersAs(const Ped& p, const std::vector<metaped::Worn>& off, const std::vector<metaped::Worn>& on, const std::string& name) {
    if (!alive(p) || !storyPedNow(p)) return 0;
    const uint64_t m = game::modelOf(p);
    int n = 0;
    std::string what;
    std::vector<LayerOff> keep;
    for (const LayerOff& o : g_layersOff)
        if (o.model != m || wearsPiece(off, o.item)) keep.push_back(o);
        else ++n, what += util::fmt(" %08X no longer kept off", o.item);
    g_layersOff = keep;
    for (const metaped::Worn& x : off)
        if (!layerKeptOff(p, x.item)) g_layersOff.push_back({m, x.item, x.cat, x.key, x.keyAt >= 0}), ++n;
    if (n) saveLayers();
    const std::vector<metaped::Worn> now = everyPiece(p);
    for (const metaped::Worn& x : on) {
        if (wearsPiece(now, x.item) || x.keyAt < 0 || !x.key.lo) continue;
        const bool ok = wearKeys(p, {x.key}, nullptr) > 0;
        if (ok) wearlook::pieceOn(p, x);
        n += ok, what += util::fmt(" %s%08X", ok ? "+" : "refused ", x.item);
    }
    for (const metaped::Worn& x : off) {
        if (!wearsPiece(now, x.item) || !metaped::removeItem(p, x.item, nullptr)) continue;
        if (!metaped::bodyPart(x.cat)) wearlook::pieceOff(p, x.item);  // (a face layer kept off a look lets the game fill the face: 0.13.1)
        ++n, what += util::fmt(" -%08X", x.item);
    }
    g_layersWin = util::now(), g_layersCount = 0;
    if (n) util::log("wardrobe: %s: Body Layers as saved (%zu off):%s", name.c_str(), off.size(), what.c_str()), ui::refresh();
    return n;
}
std::string asWorn(const std::string& list, bool hair, bool self, std::vector<std::string>* missed) {
    const Ped p = game::me();
    std::vector<metaped::Worn> on = game::exists(p) ? everyPiece(p) : std::vector<metaped::Worn>{};
    if (!on.empty()) keyFromGame(p, &on, true);  // 1.4.1
    if (on.empty()) return list;  // what's on them can't be read now: the list as the game gives it
    const bool exact = storyHasExact(list);
    std::string out, dropped;
    std::vector<uint32_t> in;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.empty() || t.rfind("under:", 0) == 0 || t.rfind("picked:", 0) == 0) continue;
        if (const uint32_t id = namedItem(t); id && !wearsPiece(on, id) && !isBody(id)) {
            // a kit piece can be on as another item: when one the Wardrobe doesn't know is in its place, that may be it
            const std::vector<uint32_t> parts = partsOf(id);
            const bool other = std::any_of(on.begin(), on.end(), [&](const metaped::Worn& x) {
                return !catalog(x.item) && !bodyPiece(x.item, x.cat) && std::find(parts.begin(), parts.end(), x.cat) != parts.end(); });
            const bool known = !parts.empty() || selfPiece(id, 0) || (exact && !extra(id));  // (one that isn't in any list is on under its own name)
            if (known && !other) { dropped += " " + t; continue; }
        }
        out += (out.empty() ? "" : ",") + t;
        const size_t eq = t[0] == '=' ? 1 : t.rfind("hair:", 0) == 0 || t.rfind("self:", 0) == 0 || t.rfind("live:", 0) == 0 ? 5 : 0;
        in.push_back(uint32_t(strtoul(t.c_str() + eq, nullptr, 16)));
    }
    if (!dropped.empty()) util::log("wardrobe: not in the save, the wardrobe lists them but they aren't on:%s", dropped.c_str());
    std::string left;
    for (const metaped::Worn& x : on) {
        if (std::find(in.begin(), in.end(), x.item) != in.end()) {
            metaped::PieceKey k;  // in it, but by name only: a piece no key is known for goes on again only with its look
            if (missed && clothing(x.item, x.cat) && !catalog(x.item) && !extra(x.item) && x.keyAt < 0 && !wearlook::brings(p, x.item) && !buildKey(p, x.item, &k)) {
                left += util::fmt(" %08X(%s, no key)", x.item, metaped::name(x.cat).c_str());
                missed->push_back(displayName(x.item, x.cat));
            }
            continue;
        }
        const bool cloth = clothing(x.item, x.cat) || loosePiece(x.item, x.cat);
        const bool wanted = cloth || (hair && hairPiece(x.item, x.cat)) || (self && selfPiece(x.item, x.cat));
        if (!wanted) continue;
        left += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str());
        if (missed) missed->push_back(displayName(x.item, x.cat));
    }
    std::string under;
    for (metaped::Worn x : on) {
        if (!overBody(on, x)) continue;
        if (x.keyAt < 0 || !x.key.lo) x.keyAt = buildKey(p, x.item, &x.key) ? 0 : -1;
        under += ",under:" + exactTokens({x}).substr(2);
        if (x.keyAt >= 0 || wearlook::brings(p, x.item)) continue;
        left += util::fmt(" %08X(%s, no key)", x.item, metaped::name(x.cat).c_str());
        const std::string n = bareCategory(x.cat);
        if (missed) missed->push_back(n == "basebottoms" ? "their tight shorts or tights" : n == "basetops" ? "their tight top" : "their one-piece");
    }
    if (!left.empty()) util::log("wardrobe: worn, but not held by the save:%s", left.c_str());
    if (self)  // 1.3.9: which brows and lashes were put on from a list (the others are the person's own)
        for (const metaped::Worn& x : on)
            if (isPicked(x.item) && !bodyList(x.item)) out += util::fmt(",picked:%08X", x.item);
    return out + "," + kUnder + under + "," + kUnderAll;
}
std::string olderList(const std::string& list, const std::vector<metaped::Worn>& on, const std::string& name) {
    if (hasToken(list, kUnder) || !storyHasExact(list)) return list;
    std::vector<metaped::Worn> exact;
    std::vector<uint32_t> named;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.empty() || exactToken(t, &exact)) continue;
        if (const uint32_t id = namedItem(t); id && !wearsPiece(exact, id)) named.push_back(id);
    }
    unsigned has = 0;
    bool legs = false;
    for (const metaped::Worn& x : exact) has |= covers(x.item, x.cat), legs = legs || bottoms(x);
    if (legs) has |= 2;
    std::vector<metaped::Worn> add;
    std::string what;
    for (uint32_t id : named) {
        const unsigned c = coversByList(id);
        if (!c || (c & has) || !underKind(id) || wearsPiece(add, id)) continue;
        metaped::Worn x;
        x.item = id;
        const std::vector<uint32_t> parts = partsOf(id);
        x.cat = parts.empty() ? 0 : parts[0];
        if (!x.cat) continue;
        add.push_back(x), has |= c;
        what += " " + displayName(id);
    }
    if (!what.empty()) util::log("wardrobe: %s: an older save that names these but left them out of what was on: they go on too:%s", name.c_str(), what.c_str());
    if (!(has & 2)) {
        what.clear();
        for (const metaped::Worn& x : on)
            if (x.item && bottoms(x) && !(covers(x.item, x.cat) & 1) && (catalog(x.item) || (x.keyAt >= 0 && x.key.lo))) add.push_back(x), what += " " + displayName(x.item);
        util::log("wardrobe: %s: an older save that says nothing about the legs: %s%s", name.c_str(), what.empty() ? "nothing on them now either" : "what's on them now stays:", what.c_str());
    }
    return list + exactTokens(add);
}
void lookFollowsWardrobe(const Ped& me, const std::vector<uint32_t>& on, const std::vector<uint32_t>& off, const std::vector<uint32_t>& all) {
    if (!alive(me)) return;
    const std::string who = pedLabel(me);
    int put = 0, gone = 0, failed = 0, kept = 0;
    // 1.4.2 (Nate's log, 26 Dec 17:54:18: a tattoo bought, and her shades, top, shoes and shorts came off as "the wardrobe's outfit"):
    // hair, makeup, nails or a tattoo bought there says nothing about the clothes
    const bool outfit = std::any_of(on.begin(), on.end(), [](uint32_t it) { return personGroup(it, 0) < 0; });
    g_bakeHold = true;
    for (uint32_t it : off) {
        if (!outfit && personGroup(it, 0) < 0) continue;
        if (isTattoo(it) && wearsPiece(everyPiece(me), it)) continue;  // still on them: nobody took it off (tattoosFollow)
        uint32_t cat = 0;
        for (const metaped::Worn& x : everyPiece(me))
            if (x.item == it) cat = x.cat;
        if (cat && takeOffPed(me, who, it, cat, pieceName(it, cat), true)) ++gone;
        else if (!cat) wearlook::pieceOff(me, it), ++gone;  // 1.3.0: the game took it off already: off the look too (Twizz's
                                                            // log: kept with the look, it came back over the new outfit)
    }
    for (uint32_t it : on) {
        bool already = false;
        for (const metaped::Worn& x : everyPiece(me))
            if (x.item == it) wearlook::pieceOn(me, x), already = true, ++kept;  // on already (the game put it on): kept with the look
        if (already) continue;
        if (wearOnPed(me, who, it, pieceName(it, 0), true)) ++put;
        else ++failed;
    }
    // 1.3.1 (Twizz, still on 1.3.0: "when u swap u cant change in ur warehouse"): the wardrobe's whole outfit is what they
    // wear, the look's own clothes and any earlier ones gone. `all`: every item the wardrobe says they wear now.
    if (!all.empty() && outfit) {
        std::vector<uint32_t> want;
        for (uint32_t it : all) {
            const CatItem* c = catalog(it);
            if (c && kCats[c->cat].group == 0 && !isBody(it)) want.push_back(it);
        }
        if (!want.empty()) {
            std::vector<metaped::Worn> pieces;
            for (uint32_t it : want) {
                metaped::Worn x;
                x.item = it;
                pieces.push_back(x);
            }
            g_bakeHold = false;
            const int left = copyOnto(me, pieces, "the wardrobe's outfit");  // 1.3.1: also under a look the game refuses pieces over
            failed += std::max(left, 0), put += int(pieces.size()) - std::max(left, 0);
            wearlook::keepOnly(game::me(), want);
            g_bakeHold = true;
        }
    }
    g_bakeHold = false;
    for (uint32_t it : on) g_putOnAt.erase(it);  // 1.3.9: the game's wardrobe put these on, not a pick here (putOnLately)
    for (uint32_t it : all) g_putOnAt.erase(it);
    if (const Ped now = game::me(); (put || gone || kept) && alive(now) && wearlook::lookOn(now)) wearlook::bake(now);
    util::log("wardrobe: the game's own wardrobe changed %s's clothes over their look: %d on, %d on already, %d off, %d didn't go on", who.c_str(), put, kept, gone, failed);
    ui::refresh();
}
int clothesBack(const Ped& me, const std::vector<metaped::Worn>& was) {
    const std::string who = pedLabel(me);
    int failed = 0, on = 0, off = 0;
    g_bakeHold = true;
    for (const metaped::Worn& x : was) {
        if (!alive(me) || !clothing(x.item, x.cat) || isOnAs(me, everyPiece(me), x)) continue;
        const uint32_t pack = catalog(x.item) || x.keyAt < 0 ? 0 : uint32_t(x.key.lo >> 32);
        if (wearOnPed(me, who, x.item, pieceName(x.item, x.cat), true, pack, &x)) { ++on; continue; }
        // 1.3.3 (Nate's log: piercings and bracelets of Valentina's look "no such piece for this body" at Undo): a piece
        // of a look has no key the game builds for this body by its item; the key it was worn with goes on as it was
        bool byKey = false;
        if (x.keyAt >= 0 && x.key.lo && alive(me)) {
            kitsFirst(me, {x.key}, 1.5);  // 2.0.0 beta 12
            const bool asked = askPiece(x.key);
            for (int i = 0; asked && i < 20 && alive(me) && !(byKey = metaped::wearPiece(me, x.key)); ++i) WAIT(100);
            if (byKey && wearlook::lookOn(me)) wearlook::pieceOn(me, x);
        }
        if (byKey) { ++on; util::log("undo: %08X (%s) back on %s by the key it was worn with", x.item, metaped::name(x.cat).c_str(), who.c_str()); }
        else ++failed, util::log("undo: %08X (%s) didn't go back on %s", x.item, metaped::name(x.cat).c_str(), who.c_str());
    }
    if (!failed)
        for (const metaped::Worn& x : everyPiece(me)) {
            if (!alive(me) || !clothing(x.item, x.cat) || wearsPiece(was, x.item)) continue;
            if (takeOffPed(me, who, x.item, x.cat, pieceName(x.item, x.cat), true)) ++off;
        }
    g_bakeHold = false;
    if (wearlook::lookOn(me) && (on || off) && alive(me)) wearlook::bake(me);
    util::log("undo: clothes back on %s: %d on, %d off, %d didn't go back%s", who.c_str(), on, off, failed, failed ? " (nothing taken off)" : "");
    ui::refresh();
    return failed;
}
bool serviceWear(const std::string& who, const std::string& outfit, const std::string& name, std::string* why) {
    if (session::ownPed() && !outfit.empty()) return applyList(outfit, name.empty() ? i18n::tr("an outfit") : name), true;  // 1.4.1
    if (outfit.empty() || outfit.size() > 64 * 1024 || outfit.find_first_of("\r\n") != std::string::npos) {
        *why = "that isn't an outfit";
        return false;
    }
    if (!reload()) {
        *why = g_cWhy.empty() ? "the wardrobe can't be read now" : g_cWhy;
        return false;
    }
    const std::string now = whoMale() ? "jason" : "lucia";
    if (!who.empty() && who != now) {
        *why = "it's " + std::string(who == "jason" ? "Jason" : "Lucia") + "'s outfit, and you're playing " + whoName();
        return false;
    }
    applyList(outfit, name.empty() ? i18n::tr("an outfit") : name);
    return true;
}
// Outfit & Body Manager (vendored change, 1.1.0): Copy Someone's Outfit. Their clothes and accessories (not their hair)
// on the character you control, the way Wear Their Clothes does it. Worker fiber. How many pieces the game wouldn't put
// on; -1 the look wouldn't build with them; -2 they have nothing to copy.
std::vector<uint32_t> nearPieces(uint32_t item, int gender) {
    const ExtraItem* x = extra(item);
    if (!x || x->kind != kExtraPerson) return {};
    auto stem = [](const ExtraItem& e) {  // "Dark Brown 1" -> "Dark Brown"
        std::string n = kStr[e.name];
        while (!n.empty() && (isdigit((unsigned char)n.back()) || n.back() == ' ')) n.pop_back();
        return n;
    };
    const std::string want = stem(*x);
    const int at = int(x - kExtras);
    std::vector<std::pair<int, uint32_t>> v;
    for (int i = 0; i < kExtraCount; ++i) {
        const ExtraItem& e = kExtras[i];  // (gender there: 1 men, 2 women, 0 both; a body's: 0 Lucia's keys or both, so only the piece's own counts)
        if (e.kind != kExtraPerson || e.item == item || e.cat != x->cat || e.variant != x->variant || (e.gender && x->gender && e.gender != x->gender)) continue;
        if (stem(e) == want && metaped::itemFits(e.item, gender) != 0) v.push_back({std::abs(i - at), e.item});
    }
    std::sort(v.begin(), v.end());
    std::vector<uint32_t> out;
    for (const auto& p : v)
        if (out.size() < 4) out.push_back(p.second);
    return out;
}
std::vector<metaped::Worn> clothesOf(const Ped& from) {
    std::vector<metaped::Worn> pieces = theirClothes(from);
    pieces.erase(std::remove_if(pieces.begin(), pieces.end(), [](const metaped::Worn& x) { return metaped::hair(x.cat); }), pieces.end());
    return pieces;
}
int copyOutfit(const std::vector<metaped::Worn>& pieces, const std::string& whose) {
    if (pieces.empty()) return -2;
    util::log("wardrobe: copy %s's outfit: %zu pieces [%s]", whose.c_str(), pieces.size(), pieceList(pieces).c_str());
    failsafe::beforeChange("Copy Someone's Outfit");
    keepOff("you copied someone's outfit");
    return copyClothes(game::me(), pieces, util::fmt("%s's outfit", whose.c_str()));
}
int copyOutfitOf(const Ped& from, std::string* who) {
    if (who) *who = pedLabel(from);
    return copyOutfit(clothesOf(from), pedLabel(from));
}
// 1.3.2, the Director: a saved outfit's clothes and accessories on any person (no hair, head, body or makeup: theirs stay).
// Worker fiber. How many didn't go on (-2 nothing to put on).
int dressIn(const Ped& p, const std::string& list, const std::string& what, bool own, int* asked);
int dressPed(const Ped& p, const std::string& list) { return dressIn(p, list, "the outfit", false, nullptr); }
void watchOwn(const std::string& what, const std::vector<uint32_t>& want) { ownWatch(game::me(), what, want); }
// 1.4.1: the same on yourself as a ZexM server's own ped, with the hair it was saved with. asked: how many pieces that is.
int dressMe(const std::string& list, const std::string& name, int* asked) {
    const Ped me = game::me();
    if (!alive(me)) return -2;
    keepOff("you changed into an outfit");
    return dressIn(me, list, name, true, asked);
}
// 2.0.0 beta 10 (Nate, 28 Dec: "tattoos on my outfit are gone again"; his log, 20:26:12: "Hanna - Tattoos" on a ped of their own, "0 of 6
// pieces didn't go on" and not a word of the tattoos in it): what an outfit holds besides clothes and hair (tattoos, makeup, facial hair,
// nails, grillz and the like) on a ped of your own, as faces::giveSelf does it on Jason and Lucia over a swap: the ones in it on, others of
// that kind off, a ped's own brows and nails left. An outfit that says nothing about them changes nothing. Worker. How many didn't go on;
// asked: how many there are in it.
int wearSelf(const Ped& p, const std::string& list, const std::string& what, int* asked) {
    if (!alive(p) || !outfitHasSelf(list)) return 0;
    const std::vector<metaped::Worn> saved = savedSelf(list), was = everyPiece(p);
    layersWanted(p, saved);
    const int body = metaped::bodyGender(p);
    std::vector<metaped::PieceKey> keys;
    std::vector<metaped::Worn> want;
    auto isOn = [](const std::vector<metaped::Worn>& on, const metaped::Worn& x) { return wearsPiece(on, x.item) || (x.keyAt >= 0 && wearsPiece(on, uint32_t(x.key.lo))); };
    int left = 0, had = 0;
    std::string names;
    for (const metaped::Worn& x : selfFor(was, saved)) {
        want.push_back(x);
        if (isOn(was, x)) { ++had; continue; }
        metaped::PieceKey k = x.key;
        const bool has = x.keyAt >= 0 && k.lo, fits = body < 0 || k.gender < 0 || k.gender == body;
        if (metaped::PieceKey mine; (!has || !fits) && builtKey(p, x.item, &mine, has ? uint32_t(k.lo >> 32) : 0)) k = mine;  // saved on another body: its key for this one
        else if (!has) continue;  // counted below
        keys.push_back(k);
    }
    if (!keys.empty()) wearKeys(p, keys, nullptr);
    for (int i = 0; i < 3; ++i) WAIT(0);
    const std::vector<metaped::Worn> now = everyPiece(p);
    const bool look = wearlook::lookOn(p);
    for (const metaped::Worn& x : want) {
        if (!isOn(now, x)) { ++left, names += util::fmt(" %08X(%s)", x.item, metaped::name(x.cat).c_str()); continue; }
        if (look) for (const metaped::Worn& y : now) if (y.item == x.item) wearlook::pieceOn(p, y);
    }
    const int off = selfOff(p, saved, what);
    picksAs(p, was, saved, false, what);
    util::log("wardrobe: %s: tattoos, makeup, facial hair and the like as saved: %zu in it, %d on already, %d put on, %d didn't go on%s, %d others off", what.c_str(), want.size(), had,
              int(want.size()) - had - left, left, names.c_str(), off);
    if (asked) *asked += int(want.size());
    return left;
}
int dressIn(const Ped& p, const std::string& list, const std::string& what, bool own, int* asked) {
    std::vector<metaped::Worn> all, pieces;
    for (const std::string& raw : util::split(list, ',')) {
        const std::string t = util::trim(raw);
        if (t.empty()) continue;
        if (t[0] == '=') exactToken(t, &all);
        else if (t.find(':') == std::string::npos) {
            const uint32_t id = uint32_t(strtoul(t.rfind("live:", 0) == 0 ? t.c_str() + 5 : t.c_str(), nullptr, 16));
            const CatItem* c = id ? catalog(id) : nullptr;
            if (c) {
                metaped::Worn w;
                w.item = id;
                const std::vector<uint32_t> parts = partsOf(id);
                w.cat = parts.empty() ? 0 : parts[0];
                all.push_back(w);
            }
        }
    }
    for (const metaped::Worn& x : all) {
        if (x.cat && !clothing(x.item, x.cat)) continue;
        if (std::none_of(pieces.begin(), pieces.end(), [&x](const metaped::Worn& y) { return y.item == x.item; })) pieces.push_back(x);
    }
    if (!own) return pieces.empty() ? -2 : copyClothes(p, pieces, what);
    for (metaped::Worn& x : pieces)  // named first and with its key after: the key is what goes on when the name doesn't
        for (const metaped::Worn& y : all)
            if (y.item == x.item && x.keyAt < 0 && y.keyAt >= 0) x = y;
    std::vector<metaped::Worn> colours;
    std::vector<metaped::Worn> hair = savedHair(list);
    if (hair.empty() && !isClothesOnly(list))  // a whole character: its hair is among its pieces
        for (const metaped::Worn& x : all) if (x.cat && hairPiece(x.item, x.cat) && !wearsPiece(hair, x.item)) hair.push_back(x);
    for (const metaped::Worn& x : hair) (colourPiece(x.item, x.cat) ? colours : pieces).push_back(x);
    if (asked) *asked = int(pieces.size());
    const bool self = !savedSelf(list).empty();
    if (pieces.empty() && !self) return -2;
    std::vector<uint32_t> want;
    for (const metaped::Worn& x : pieces) want.push_back(x.item);
    int left = pieces.empty() ? 0 : copyClothes(p, pieces, what);
    if (pieces.empty() || left < int(pieces.size())) {
        if (!colours.empty()) wearColours(p, colours, what);
        wearUnder(p, list, what);
        left = std::max(left, 0) + wearSelf(p, list, what, asked);
        if (self) for (const metaped::Worn& x : savedSelf(list)) want.push_back(x.item);  // watched like the clothes: a log says if one comes off
    }
    if (alive(p)) ownWatch(p, what, want);
    return left;
}
// 2.0.0, Solace Clothing Studio (studio.cpp).
bool studioItem(uint32_t id, StudioItem* out) {
    const CatItem* c = catalog(id);
    if (!c || isBody(id)) return false;
    *out = {id, c->cat, c->name, kCats[c->cat].name, (c->flags & (1 | 2 | 4 | 8 | 16)) != 0};
    return true;
}
std::vector<StudioItem> studioItems(bool male) {
    std::vector<StudioItem> v;
    for (int i = 0; i < kItemCount; ++i) {
        const CatItem& it = kItems[i];
        if (!studioBookable(it.id) || (it.gender && !genderFits(it, male, -1))) continue;
        v.push_back({it.id, it.cat, it.name, kCats[it.cat].name, (it.flags & (1 | 2 | 4 | 8 | 16)) != 0});
    }
    return v;
}
bool studioBookable(uint32_t id) {
    const CatItem* c = catalog(id);  // (not these four: parachute bags and two outfits have no place in the wardrobe)
    return c && kCats[c->cat].group == 0 && !isBody(id) && id != 0x4E50A4A8 && id != 0x84E508BA && id != 0x916416E4 && id != 0xE3C07CEB;
}
namespace {
// The list of the Wardrobe a worn piece is of. One in no list of ours (a ped's own clothes): by where the game has it on.
std::string kindWorn(const metaped::Worn& x) {
    if (const CatItem* c = catalog(x.item)) return kCats[c->parts].name;
    if (const ExtraItem* e = extra(x.item)) if (e->cat >= 0 && kCats[e->cat].group == 0) return kCats[e->cat].name;
    static const std::map<std::string, const char*> kOf = {
        {"tshirts", "T-Shirts & Tops"}, {"tanktops", "T-Shirts & Tops"}, {"shirts", "Shirts"}, {"sweatshirts", "Sweatshirts"}, {"hoodies", "Hoodies"},
        {"jackets", "Jackets & Coats"}, {"coats", "Jackets & Coats"}, {"vests", "Vests & Gilets"}, {"gilets", "Vests & Gilets"}, {"bras", "Bras & Bikini Tops"},
        {"swimsuit", "Bodysuits & Swimsuits"}, {"dress", "Dresses & Jumpsuits"}, {"costume", "Coveralls & Unitards"}, {"cycling", "Coveralls & Unitards"},
        {"fullbody", "Coveralls & Unitards"}, {"pants", "Pants"}, {"shorts", "Shorts"}, {"skirts", "Skirts"}, {"undies", "Bikini Bottoms & Leggings"},
        {"shoes", "Shoes"}, {"boots", "Shoes"}, {"socks", "Socks"}, {"hats", "Hats & Caps"}, {"helmets", "Helmets"}, {"masks", "Masks"}, {"bandanas", "Masks"},
        {"shades", "Glasses"}, {"goggles", "Glasses"}, {"specs", "Glasses"}};
    const auto it = kOf.find(bareCategory(x.cat));
    return it == kOf.end() ? "" : it->second;
}
bool makesRoom(const metaped::Worn& pick, const metaped::Worn& was) {
    if (pick.item == was.item) return false;
    if (pick.cat && bareCategory(pick.cat) == bareCategory(was.cat)) return true;
    const std::string p = kindWorn(pick), w = kindWorn(was);
    // underwear stays under trousers, and trousers go for a bikini bottom: as a pick of the Wardrobe does it
    if (bareCategory(was.cat) == "undies" && p != "Bodysuits & Swimsuits" && p != "Bikini Bottoms & Leggings") return false;
    return (!p.empty() && p == w) || (placesOfKind(p).replaces & placesOfKind(w).places);
}
}  // namespace
StudioChange studioChange(const std::vector<metaped::Worn>& wore, const std::vector<metaped::Worn>& wears, const std::vector<uint32_t>& before, const std::vector<uint32_t>& after) {
    auto has = [](const std::vector<uint32_t>& v, uint32_t it) { return std::find(v.begin(), v.end(), it) != v.end(); };
    auto worn = [](const std::vector<metaped::Worn>& v, uint32_t it) { return std::find_if(v.begin(), v.end(), [it](const metaped::Worn& x) { return x.item == it; }); };
    StudioChange c;
    for (const uint32_t it : after) {
        if (has(before, it) || isBody(it)) continue;
        const CatItem* k = catalog(it);
        if (k && kCats[k->cat].group != 0) continue;
        const auto on = worn(wears, it);
        if (on != wears.end() && !clothing(on->item, on->cat)) continue;
        if (on == wears.end() && !k && !extra(it) && studio::pieceLabel(it).empty()) continue;  // nothing says what it is
        metaped::Worn x;
        if (on != wears.end()) x = *on;  // with the key the game has it on by: that very piece, whatever our lists call it
        else x.item = it;
        c.picks.push_back(x);
    }
    for (const metaped::Worn& x : wore) {
        if (!x.item || !clothing(x.item, x.cat) || worn(c.picks, x.item) != c.picks.end()) continue;
        const bool room = std::any_of(c.picks.begin(), c.picks.end(), [&x](const metaped::Worn& p) { return makesRoom(p, x); });
        (room ? c.goes : c.stays).push_back(x);
    }
    return c;
}
// 2.0.0 beta 5 (Nate, 27 Dec: "when i came back out of the menu eevrything was remove from my ped minus the hat i changed"): what the
// game's wardrobe has marked as worn was taken for all they wear. On a ped whose clothes aren't in it (a swap, a saved outfit) that's
// next to nothing. Now everything they came in with stays on, but for the places something was picked for. In one build.
// onlyShow (2.0.0 beta 8): only while the game's screen is open, on a ped of your own that stands in it: as it is now, no more.
int studioWear(const Ped& me, const std::vector<metaped::Worn>& wore, const std::vector<metaped::Worn>& wears, const std::vector<uint32_t>& before, const std::vector<uint32_t>& after, bool onlyShow) {
    if (!alive(me)) return -1;
    const StudioChange c = studioChange(wore, wears, before, after);
    const std::vector<metaped::Worn> now = everyPiece(me);
    std::vector<metaped::Worn> off;
    for (const metaped::Worn& x : now)  // what's on that they didn't come in with and didn't pick: the game dressed them from its wardrobe
        if (x.item && clothing(x.item, x.cat) && !wearsPiece(c.stays, x.item) && !wearsPiece(c.picks, x.item)) off.push_back(x);
    const bool look = wearlook::lookOn(me);
    auto missing = [](const std::vector<metaped::Worn>& v, const std::vector<metaped::Worn>& on) {
        return int(std::count_if(v.begin(), v.end(), [&on](const metaped::Worn& x) { return !wearsPiece(on, x.item); }));
    };
    if (c.picks.empty() && off.empty() && !missing(c.stays, now)) return 0;
    if (!onlyShow) failsafe::beforeChange("Solace Clothing Studio");
    const std::string who = pedLabel(me);
    // By the key it was worn with, next to what's on: a shirt over a tank top, the way it was. Only a piece with no key of its own goes by name.
    auto put = [&](const metaped::Worn& x) {
        if (!alive(me)) return false;
        bool on = wearsPiece(everyPiece(me), x.item);
        if (!on && x.keyAt >= 0 && x.key.lo && (kitsFirst(me, {x.key}, 1.5), alive(me)) && askPiece(x.key)) {  // its kit first: asked for too early it never comes
            for (const double t0 = util::now(); util::now() - t0 < 2.0 && alive(me) && metaped::pieceLoaded(x.key) == 0;) WAIT(onlyShow ? 0 : 100);
            for (int i = 0; i < (onlyShow ? 2 : 10) && alive(me) && !(on = metaped::wearPiece(me, x.key)); ++i) WAIT(100);
        }
        if (onlyShow) return on;
        if (!on && alive(me)) return wearOnPed(me, who, x.item, pieceName(x.item, x.cat), true, catalog(x.item) || x.keyAt < 0 ? 0 : uint32_t(x.key.lo >> 32));
        if (on && look)
            for (const metaped::Worn& y : everyPiece(me)) if (y.item == x.item) { wearlook::pieceOn(me, y); break; }
        return on;
    };
    int on = 0, gone = 0, left = 0, back = 0;
    const bool held = g_bakeHold;
    g_bakeHold = true;
    if (onlyShow) {  // live, while somebody flicks through the screen: the new one first, then what it's instead of, nothing waited for or noted
        for (const metaped::Worn& x : c.picks) left += !put(x);
        for (const metaped::Worn& x : off) if (alive(me)) metaped::removeItem(me, x.item);
        const std::vector<metaped::Worn> is = everyPiece(me);
        for (const metaped::Worn& x : c.stays) if (!wearsPiece(is, x.item)) left += !put(x);
        g_bakeHold = held;
        return left;
    }
    for (const metaped::Worn& x : off) gone += alive(me) && takeOffPed(me, who, x.item, x.cat, pieceName(x.item, x.cat), true);
    if (look) for (const metaped::Worn& x : c.goes) if (alive(me) && !wearsPiece(now, x.item)) wearlook::pieceOff(me, x.item);  // the game took it off already: off the look's record too
    for (const metaped::Worn& x : c.stays) if (!wearsPiece(everyPiece(me), x.item)) (put(x) ? back : left) += 1;
    std::vector<uint32_t>& mine = addedOn(me);
    for (const metaped::Worn& x : c.picks) {  // last, so nothing goes over them
        const bool ok = put(x);
        (ok ? on : left) += 1;
        if (ok && !look && std::find(mine.begin(), mine.end(), x.item) == mine.end()) mine.push_back(x.item);  // known as put on here from now on
        if (ok && !look) g_putOnAt[x.item] = util::now();
        util::log("wardrobe: from the studio: %08X (%s): %s", x.item, itemName(x.item).c_str(), ok ? "on" : "not on");
    }
    g_bakeHold = held;
    if (look && alive(me)) wearlook::bake(me);
    util::log("wardrobe: after the studio %s keeps the %zu pieces they came in with but for %zu that made room: %d picked, %d put back on, %d taken off, %d not on",
              who.c_str(), wore.size(), c.goes.size(), on, back, gone, left);
    ui::refresh();
    return left;
}
// left (beta 16): asked while the piece loads; true: it isn't wanted any more, and nothing is changed for it.
std::vector<metaped::Worn> studioTry(const Ped& me, uint32_t item, const metaped::Worn* was, std::function<bool()> left) {
    std::vector<metaped::Worn> out;
    const LiveView live(std::move(left));
    // With no key in the game's record of it (his log: every piece that had been on once "not on your ped now" from then on): the one it went
    // on by, when the game says that very piece is in. By that it goes on again at once.
    auto keyed = [&me](metaped::Worn x) {
        metaped::PieceKey k;
        if (x.item && (x.keyAt < 0 || !x.key.lo) && builtKey(me, x.item, &k, 0) && metaped::pieceLoaded(k = allLods(k)) == 1) x.key = k, x.keyAt = 0;
        return x;
    };
    if (!alive(me) || !item) return out;
    const std::vector<metaped::Worn> before = everyPiece(me);
    if (wearsPiece(before, item)) {
        for (const metaped::Worn& x : before) if (x.item == item) out.push_back(keyed(x));
        return out;
    }
    const std::vector<uint32_t> mine = addedOn(me);
    const auto putOn = g_putOnAt;
    const bool held = g_bakeHold, busy = g_prevBusy;
    g_bakeHold = g_prevBusy = true;  // (only looked at: as the menu's own preview does it)
    const uint32_t pack = !was || catalog(item) || was->keyAt < 0 ? 0 : uint32_t(was->key.lo >> 32);
    const bool on = wearOnPed(me, pedLabel(me), item, pieceName(item, was ? was->cat : 0), true, pack);
    g_bakeHold = held, g_prevBusy = busy;
    g_putOnAt = putOn;
    if (!alive(me)) return out;
    addedOn(me) = mine;
    if (!on) return out;
    const std::vector<metaped::Worn> now = everyPiece(me);
    for (const metaped::Worn& x : now) if (x.item && clothing(x.item, x.cat) && (x.item == item || !wearsPiece(before, x.item))) out.push_back(keyed(x));
    return out;
}
// beta 16: the rows next to the one you're on, asked for while nothing else is loading. Nothing is waited for and nothing goes on.
int studioAhead(const Ped& me, const std::vector<uint32_t>& items) {
    static std::map<std::pair<uint32_t, int>, double> asked;  // (item, body) -> when: asked for again after a while, the game lets go of what's not on
    int n = 0;
    if (!alive(me)) return n;
    const int g = metaped::bodyGender(me);
    for (const uint32_t it : items) {
        double& at = asked[{it, g}];
        if (at > 0 && util::now() - at < 20.0) continue;
        metaped::PieceKey k;
        if (!builtKey(me, it, &k, 0)) { at = util::now(); continue; }
        k = allLods(k);
        if (metaped::pieceLoaded(k) == 1) { at = util::now(); continue; }
        if (!mayAsk(k)) {  // its kit first; the piece on a later look
            at = util::now() - 19.7;
            for (const uint64_t m : kitPins(it)) { looks::pinKit(m, nullptr); break; }
            continue;
        }
        at = util::now(), n += metaped::requestPiece(k, nullptr);
    }
    return n;
}
bool studioRoom(const std::vector<metaped::Worn>& pick, const metaped::Worn& was) {
    return std::any_of(pick.begin(), pick.end(), [&was](const metaped::Worn& p) { return makesRoom(p, was); });
}
// 2.0.0 beta 20, the salon and the tattoo parlor (salon.cpp). Nate, 28 Dec: "can we get the har and tattoo parts now too". Nothing of the lists' own
// pages is changed: these are the same pieces, put on by the same code.
std::vector<SalonPiece> salonPieces(bool ink, bool male) {
    static const char* const kHair[] = {"Hairstyles", "Hair Color", "Facial Hair", "Facial Hair & Brow Color", "Eyebrows", "Lashes", "Makeup", "Nails"};
    static const char* const kInk[] = {"Tattoos", "Piercings & Earrings", "Grills"};
    std::vector<SalonPiece> v;
    const auto list = [&](const char* name) {
        const std::string n = name;
        const std::string shown = n == "Facial Hair" ? "Beards & Mustaches" : n == "Facial Hair & Brow Color" ? "Beard & Brow Color" : n == "Grills" ? "Grillz" : n;
        for (int i = 0; i < kItemCount; ++i) {
            const CatItem& c = kItems[i];
            if (kCats[c.cat].group != 1 || n != kCats[c.cat].name || isBody(c.id) || (c.gender && !genderFits(c, male, -1))) continue;
            v.push_back({c.id, 0, shown, "", label(c), 0});
        }
        for (int i = 0; i < kExtraCount; ++i) {
            const ExtraItem& x = kExtras[i];
            if (x.kind != kExtraPerson || x.cat < 0 || n != kCats[x.cat].name || (x.gender && x.gender != (male ? 1 : 2))) continue;
            v.push_back({x.item, x.pack, shown, kStr[x.variant], xlabel(x), 0});
        }
    };
    if (ink) for (const char* n : kInk) list(n);
    else for (const char* n : kHair) list(n);
    return v;
}
std::vector<uint32_t> salonPacked() {
    std::vector<uint32_t> v;
    for (int i = 0; i < kExtraCount; ++i) if (kExtras[i].kind == kExtraPerson && kExtras[i].cat >= 0) v.push_back(kExtras[i].item);
    std::sort(v.begin(), v.end()), v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}
std::string salonLabel(uint32_t id) { return pieceName(id, 0); }
std::vector<metaped::Worn> salonWorn(const Ped& p) { return alive(p) ? everyPiece(p) : std::vector<metaped::Worn>{}; }
namespace {
// As the menu's own preview does it: nothing is written down as theirs, and nothing is built again
struct OnlyLook {
    const bool held = g_bakeHold, busy = g_prevBusy;
    const std::map<uint32_t, double> putOn{g_putOnAt.begin(), g_putOnAt.end()};
    const std::vector<uint32_t> mine;
    const Ped p;
    explicit OnlyLook(const Ped& who) : mine(addedOn(who)), p(who) { g_bakeHold = g_prevBusy = true; }
    ~OnlyLook() {
        g_bakeHold = held, g_prevBusy = busy;
        g_putOnAt.clear(), g_putOnAt.insert(putOn.begin(), putOn.end());
        if (game::exists(p)) addedOn(p) = mine;
    }
};
}  // namespace
std::vector<metaped::Worn> salonBare(const Ped& p, bool ink, bool male) {
    std::vector<metaped::Worn> off;
    if (!alive(p)) return off;
    const OnlyLook look(p);
    const std::string who = pedLabel(p);
    const std::vector<metaped::Worn> before = everyPiece(p);
    static const std::set<std::string> kHead_ = {"Hats & Caps", "Helmets", "Masks", "Glasses", "Headphones"};
    bool under = true;
    if (ink) {  // underwear first: when it doesn't go on, the clothes stay on
        const auto wearUnderwear = [&](std::initializer_list<uint32_t> any) {
            for (const uint32_t it : any) if (alive(p) && (wearsPiece(everyPiece(p), it) || (wearOnPed(p, who, it, pieceName(it, 0), true) && wearsPiece(everyPiece(p), it)))) return true;
            return false;
        };
        under = male ? wearUnderwear({0x8211522Fu, 0x71A6B15Au}) : wearUnderwear({0xC83CACB1u, 0xA9A944AFu}) && wearUnderwear({0xB6BA92D3u, 0x8770378Fu, 0x4651B553u});
    }
    for (const metaped::Worn& x : before) {
        if (!x.item || !clothing(x.item, x.cat)) continue;
        const std::string kind = kindWorn(x);
        if (!kHead_.count(kind) && !(ink && under && kind != "Piercings & Earrings")) continue;
        if (!alive(p)) break;
        if (wearsPiece(everyPiece(p), x.item) && !metaped::removeItem(p, x.item, nullptr)) continue;
        off.push_back(x);
    }
    for (int i = 0; i < 3; ++i) WAIT(0);
    util::log("salon: %s: %zu pieces off for it%s", who.c_str(), off.size(), ink ? under ? ", underwear on" : ": the underwear didn't go on, so the clothes stay" : "");
    return off;
}
int salonAs(const Ped& p, const std::vector<metaped::Worn>& was) {
    if (!alive(p) || was.empty()) return 0;
    const OnlyLook look(p);
    int left = 0;
    for (int round = 0; round < 2; ++round) {
        std::vector<metaped::Worn> now = everyPiece(p);
        left = 0;
        for (metaped::Worn x : was) {  // theirs first: it takes the other's place by itself
            if (!x.item || wearsPiece(now, x.item)) continue;
            ++left;
            if (x.keyAt < 0 && !builtKey(p, x.item, &x.key)) continue;
            if (!askPiece(x.key)) continue;
            for (const double t0 = util::now(); util::now() - t0 < 1.0 && alive(p) && metaped::pieceLoaded(x.key) == 0;) WAIT(0);
            if (alive(p)) metaped::wearPiece(p, x.key);
        }
        now = everyPiece(p);
        for (const metaped::Worn& x : now)
            if (x.item && !wearsPiece(was, x.item) && !metaped::buildPart(x.cat) && alive(p)) ++left, metaped::removeItem(p, x.item, nullptr);
        if (!left || !alive(p)) return 0;
        WAIT(0);
    }
    const std::vector<metaped::Worn> now = everyPiece(p);
    left = 0;
    for (const metaped::Worn& x : was) left += x.item && !wearsPiece(now, x.item);
    return left;
}
SalonOn salonTry(const Ped& p, const std::vector<metaped::Worn>& base, const SalonPiece& x, bool sameList, std::function<bool()> left) {
    SalonOn r;
    if (!alive(p)) return r;
    if (!sameList) salonAs(p, base);
    const std::vector<metaped::Worn> before = everyPiece(p);
    {
        const OnlyLook look(p);
        const LiveView live(std::move(left));
        r.on = wearsPiece(before, x.id) || wearOnPed(p, pedLabel(p), x.id, x.label, true, x.pack);
    }
    if (!alive(p)) return SalonOn{};
    if (!r.on) return salonAs(p, base), r;
    const std::vector<metaped::Worn> now = everyPiece(p);
    for (const metaped::Worn& y : now) if (y.item == x.id) r.slot = y.cat;
    for (const metaped::Worn& y : now) if (!r.slot && y.item && !wearsPiece(before, y.item)) r.slot = y.cat;
    if (!sameList) return r;
    const OnlyLook look(p);
    for (const metaped::Worn& y : before)  // the one looked at before this one
        if (y.item && y.item != x.id && !wearsPiece(base, y.item) && wearsPiece(now, y.item) && !metaped::buildPart(y.cat) && alive(p)) metaped::removeItem(p, y.item, nullptr);
    if (x.list == "Tattoos" || x.list == "Piercings & Earrings") putBackFree(p, base);  // (one of theirs it had been over)
    return r;
}
bool salonKeep(const Ped& p, const SalonPiece& x, bool last) {
    if (!alive(p)) return false;
    failsafe::beforeChange("the salon");
    keepOff("you put something on");
    const bool on = wearOnPed(p, pedLabel(p), x.id, x.label, true, x.pack);
    if (on) ownWatch(p, x.label, {x.id});
    if (last && alive(game::me())) drawnAnew(game::me(), x.id, x.label, false);
    return on;
}
}  // namespace wardrobe
