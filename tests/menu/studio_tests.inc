#include "salon.h"
// Outfit & Body Manager 2.0.0 beta: Solace Clothing Studio, without the game (part of menu_test.cpp). What can't be seen here: the
// room, the game's screen, and whether the game lets go of a piece (the visit asks that itself before it puts anything on).
#include "studio.h"
#include "studio_hooks.h"
#include "studio_page.h"
#include "studio_store.h"

#include <sys/mman.h>

static std::string fileBytes(const char* path) {
    std::string s;
    if (FILE* f = fopen(path, "rb")) { char b[65536]; for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n); fclose(f); }
    return s;
}
static std::string studioListFile() {
    std::string at = __FILE__;
    return fileBytes((at.substr(0, at.rfind("tests/menu")) + "menu/assets/studio_pieces.bin").c_str());
}
static void studioPiecesTests() {
    printf("== Solace Clothing Studio: the clothes no shop has\n");
    const std::string file = studioListFile();
    kitread::List l;
    std::string why;
    CHECK(kitread::readList(reinterpret_cast<const uint8_t*>(file.data()), file.size(), &l, &why), "the list in the menu can be read (%zu bytes) %s", file.size(), why.c_str());
    size_t of[3] = {}, unnamed = 0, twinless = 0, notShop = 0, unwanted = 0, mine = 0;
    std::set<std::pair<uint32_t, uint32_t>> seen;
    std::set<uint32_t> texts;
    for (const auto& t : l.texts) texts.insert(t.key);
    for (const auto& p : l.pieces) {
        if (p.lead == 1 || p.lead == 2) ++of[p.lead];
        else ++of[0];
        seen.insert({p.lead, p.item});
        unnamed += !p.name && !p.colour, twinless += !p.twin;
        wardrobe::StudioItem it;
        if (p.twin && (!wardrobe::studioItem(p.twin, &it) || !wardrobe::studioBookable(p.twin))) ++notShop, printf("  no shop's piece: %08X for %08X\n", p.twin, p.item);
        mine += wardrobe::studioItem(p.item, &it);
        unwanted += !std::binary_search(l.wanted.begin(), l.wanted.end(), p.item);
    }
    CHECK(of[1] > 13000 && of[2] > 12000 && !of[0] && seen.size() == l.pieces.size(), "%zu for Jason and %zu for Lucia, each once", of[1], of[2]);
    CHECK(!notShop && !mine && !unwanted && twinless < 400, "each has a shop's piece to stand next to but for %zu, none is a shop's own, and every definition is asked for", twinless);
    CHECK(std::is_sorted(l.wanted.begin(), l.wanted.end()) && std::is_sorted(l.texts.begin(), l.texts.end(), [](const auto& a, const auto& b) { return a.key < b.key; }), "sorted, as they're looked up");
    size_t placed[3] = {};
    for (const auto& p : l.places) { wardrobe::StudioItem it; ++placed[p.lead <= 2 ? p.lead : 0]; if (!wardrobe::studioItem(p.twin, &it)) placed[0]++; }
    CHECK(!placed[0] && placed[1] >= 25 && placed[2] >= 25, "a stand-in for every place on both (%zu, %zu)", placed[1], placed[2]);
    size_t wrong = 0;
    for (const auto& t : l.texts) wrong += !*t.text || strlen(t.text) > 60 || strchr(t.text, '~') || strchr(t.text, '<');
    CHECK(!wrong && l.texts.size() > 2000, "%zu names, all plain", l.texts.size());
    std::string cut = file.substr(0, file.size() / 2);
    kitread::List none;
    CHECK(!kitread::readList(reinterpret_cast<const uint8_t*>(cut.data()), cut.size(), &none, &why) && !why.empty(), "half a list: said, nothing is read (%s)", why.c_str());

    // 2.0.0 beta 19: what's black because it's only the shape of other pieces
    {
        const wardrobe::ShapeCount n = wardrobe::testShapes();
        size_t in = 0, sold = 0;
        for (const auto& p : l.pieces) in += std::binary_search(n.items.begin(), n.items.end(), p.item);
        for (const uint32_t it : n.items) { wardrobe::StudioItem s; sold += wardrobe::studioItem(it, &s); }
        CHECK(n.items.size() > 2000 && std::is_sorted(n.items.begin(), n.items.end()) && !in && !sold, "none of the %zu plain shapes is in the studio, and no shop sells one", n.items.size());
        CHECK(n.rows > 1500 && !n.listed && !n.found, "nor in our menu's pages, groups or search: %zu rows less, %zu shown", n.rows, n.listed + n.found);
        CHECK(n.kept > 3000 && !n.nameless, "the %zu rows of them that bring colors stay, and one that's in a save has its name", n.kept);
        size_t colored = 0;
        for (const uint32_t it : {0xF23EC349u, 0x2431551Bu, 0x4E047605u, 0xF8F24DD5u, 0x34989B8Cu}) for (const auto& p : l.pieces) colored += p.item == it;
        CHECK(colored == 4, "a shape nothing colored was there of has its colored ones in now");
    }

    // the found ones of the game's own lists
    size_t found[2] = {}, all[2] = {};
    std::set<uint32_t> both;
    for (int m = 0; m < 2; ++m) for (const auto& it : wardrobe::studioItems(m == 1)) { ++all[m], found[m] += it.found; if (it.found) both.insert(it.id); }
    printf("        with the shops': %zu for Jason, %zu for Lucia; found, given or never sold: %zu and %zu, %zu in all\n", all[1] + of[1], all[0] + of[2], found[1], found[0], both.size());
    CHECK(found[0] > 100 && found[1] > 100, "found clothes are among them");

    // the game's tables
    std::vector<uint8_t> t;
    auto entry = [&t](uint32_t key, uint32_t x) { const uint32_t e[4] = {key, x, key, 7}; t.insert(t.end(), reinterpret_cast<const uint8_t*>(e), reinterpret_cast<const uint8_t*>(e) + 16); };
    entry(10, 1), entry(20, 2), entry(30, 3);
    std::vector<uint32_t> put;
    auto g = studio::grown(t.data(), 3, 16, {{25, 20}, {5, 30}, {30, 10}, {40, 99}, {25, 10}}, 100, &put);
    auto at = [&g](size_t i, size_t k) { uint32_t v; memcpy(&v, g.data() + i * 16 + k * 4, 4); return v; };
    CHECK(g.size() == 5 * 16 && at(0, 0) == 5 && at(0, 1) == 3 && at(0, 2) == 5 && at(3, 0) == 25 && at(3, 1) == 2 && at(3, 2) == 25 && at(4, 2) == 30, "a table grows by copies of the twins' entries under the new keys, in order");
    CHECK((put == std::vector<uint32_t>{5, 25, 30}), "what's in it is known: new ones, and one that was there; none without a twin");
    g = studio::grown(t.data(), 3, 16, {{25, 20}, {5, 30}, {6, 30}}, 4, &put);
    CHECK(g.size() == 4 * 16 && put.size() == 1, "never more than it can hold");
    std::swap_ranges(t.begin(), t.begin() + 16, t.begin() + 16);
    CHECK(studio::grown(t.data(), 3, 16, {{25, 20}}, 100, &put).empty(), "one that isn't sorted isn't the table this knows");
    // the tiles
    std::vector<uint8_t> tiles(16 * studio::kTileGroup);
    for (int i = 0; i < 16; ++i) memset(tiles.data() + i * studio::kTileGroup, 0x80, 16);
    uint32_t groups = 16, count = 0;
    auto tileOf = [&](const std::vector<uint8_t>& v, uint32_t n, uint32_t key) -> const uint8_t* {  // as the game looks one up
        for (uint32_t i = 0, k = (key >> 7) & (n - 1); i < n; ++i, k = (k + 1) & (n - 1)) {
            const uint8_t* p = v.data() + k * studio::kTileGroup;
            for (int e = 0; e < 16; ++e) if (p[e] == (key & 0x7F) && !memcmp(p + 16 + e * studio::kTile, &key, 4)) return p + 16 + e * studio::kTile;
            for (int e = 0; e < 16; ++e) if (p[e] == 0x80) return nullptr;
        }
        return nullptr;
    };
    int added = 0;
    std::vector<kitread::Piece> col;
    for (uint32_t i = 1; i <= 100; ++i) col.push_back({i * 0x9E3779B1u, 0, 1, 0, 0, 0xFF000000u | i, 0});
    tiles = studio::grownTiles(tiles, &groups, &count, col, &added);
    CHECK(added == 100 && count == 100 && groups == 16, "a hundred tiles in their colours");
    std::vector<kitread::Piece> more;
    for (uint32_t i = 1; i <= 5000; ++i) more.push_back({i * 0x85EBCA77u, col[i % 100].item, 1, 0, 0, i % 3 ? 0u : i, i % 5 ? 0u : col[3].item});
    more.push_back({0x1234567u, 0x7654321u, 1, 0, 0, 0, 0});  // nothing to go by
    const auto big = studio::grownTiles(tiles, &groups, &count, more, &added);
    size_t ok = 0;
    for (uint32_t i = 1; i <= 5000; ++i) {
        const uint8_t* e = tileOf(big, groups, i * 0x85EBCA77u);
        uint32_t c = 0;
        if (e) memcpy(&c, e + 8, 4);
        ok += e && c == (i % 5 == 0 ? col[3].abgr : i % 3 == 0 ? i : col[i % 100].abgr);
    }
    CHECK(added == 5000 && count == 5100 && ok == 5000 && groups >= 512 && tileOf(big, groups, col[7].item) && !tileOf(big, groups, 0x1234567u),
          "and 5,000 more, each found again: like the shop's, in its colour, or as its twin (%zu right, %u groups)", ok, groups);
    uint32_t less = count - 1;
    CHECK(studio::grownTiles(big, &groups, &less, more, &added).empty(), "a table with another count than it says is left alone");
    // the shelves
    const std::vector<std::vector<uint32_t>> shelves = {{1, 2}, {3}, {4, 5}, {3, 200, 201, 202, 203, 101, 100}, {3, 5}};
    const std::vector<bool> shops = studio::shopShelves(shelves, [](uint32_t id) { return id < 10; });
    CHECK((shops == std::vector<bool>{true, true, true, false, true}), "another mod's shelf is told from the shops' own by what it begins with");
    const auto on = studio::shelvesOf(shelves, shops, {{100, 3, 1, 0, 0, 0, 0}, {101, 4, 1, 0, 0, 0, 0}, {102, 77, 1, 0, 0, 0, 0}, {103, 78, 1, 0, 0, 0, 0}, {2, 5, 1, 0, 0, 0, 0}, {5, 3, 1, 0, 0, 0, 0}},
                                      [](uint32_t t2) { return t2 == 77 ? 0 : -1; }, 1);
    CHECK((on == std::vector<std::vector<int>>{{1, 4}, {2}, {0}, {1}, {2, 4}, {1}}),
          "a piece goes on every shelf of the shops' that has its twin, also when another mod lists it; else with its kind, else on the last resort: never nowhere, never twice");
    const auto many = studio::shelvesOf({{3}, {3}, {3}, {3}}, {true, true, true, true}, {{100, 3, 1, 0, 0, 0, 0}}, [](uint32_t) { return -1; }, 0);
    CHECK((many == std::vector<std::vector<int>>{{0, 1, 2}}), "three shelves at most");

    // a kit file: two pieces, one with a pointer to a list of typed things that point at bytes
    kitread::Bytes b(0x400);
    auto w16 = [&b](size_t o, uint16_t v) { memcpy(b.data() + o, &v, 2); };
    auto w32 = [&b](size_t o, uint32_t v) { memcpy(b.data() + o, &v, 4); };
    auto w64 = [&b](size_t o, uint64_t v) { memcpy(b.data() + o, &v, 8); };
    const uint64_t kBase = 0x50000000;
    w64(0x28, kBase + 0x60), w64(0x38, kBase + 0x100), w16(0x48, 2), w16(0x4C, 3);
    w32(0x60, 0xF795E8BAu), w64(0x70, kBase + 0xC0), w32(0x78, 88), w16(0x7E, 1);         // a definition: a list at +8
    w32(0x80, 0x2513F6BAu), w64(0x90, kBase + 0xD0), w32(0x98, 16), w16(0x9E, 1);         // a typed thing: a pointer at +8
    w32(0xC0, 1), w32(0xC4, 8), b[0xC8] = 0x5C, w32(0xD0, 2), w32(0xD4, 8), b[0xD8] = 7;
    auto block = [&](int i, uint32_t type, uint32_t size, uint32_t to) { w32(0x100 + 16 * size_t(i), type), w32(0x104 + 16 * size_t(i), size), w64(0x108 + 16 * size_t(i), kBase + to); };
    block(0, 0xF795E8BAu, 176, 0x200), block(1, 0x2513F6BAu, 32, 0x2C0), block(2, 0x11, 4, 0x2E0);
    w32(0x200, 500), w32(0x208, 2), w64(0x210, 2), w32(0x200 + 84, 0xCAFE), w32(0x258, 400);
    w64(0x2C8, 3), w64(0x2D8, 3 | (2ull << 20)), memcpy(b.data() + 0x2E0, "abcd", 4);
    kitread::Definitions d, d2;
    const std::vector<uint32_t> wanted = {400, 450, 500};
    std::vector<std::atomic<uint8_t>> taken(3);
    bool threw = false;
    try { kitread::takeFrom(b, wanted, taken, &d), kitread::takeFrom(b, wanted, taken, &d2); } catch (const std::exception&) { threw = true; }
    CHECK(!threw && d.items.size() == 2 && d2.items.empty() && d.typed.size() == 2, "a kit file's definitions are read, each once over all files");
    kitread::append(&d, std::move(d2)), kitread::sortUp(&d);
    std::vector<uint64_t> room(d.blob.size() / 8 + 2);
    uint8_t* const blob = reinterpret_cast<uint8_t*>(room.data());
    const uint64_t types[7] = {0x1111, 2, 3, 4, 5, 6, 7};
    const bool fits = studio::settle(d, blob, types);
    CHECK(fits && d.items[0] == 400 && d.items[1] == 500, "and put in memory, sorted");
    if (fits) {
        const uint8_t* def = blob + d.at[1];
        uint32_t id = 0, cat = 0;
        uint8_t* things = nullptr;
        memcpy(&id, def, 4), memcpy(&cat, def + 84, 4), memcpy(&things, def + 16, 8);
        uint64_t type = 0;
        char *a = nullptr, *c = nullptr;
        memcpy(&type, things, 8), memcpy(&a, things + 8, 8), memcpy(&c, things + 24, 8);
        CHECK(id == 500 && cat == 0xCAFE && type == 0x1111 && a && *a == 'a' && c && *c == 'c', "with every pointer leading to what it led to in the file");
    }
    w64(0x210, 9);
    for (auto& x : taken) x = 0;
    threw = false;
    try { kitread::takeFrom(b, wanted, taken, &d2); } catch (const std::exception&) { threw = true; }
    CHECK(threw, "one that points outside itself is given up, not followed");
}
static void studioLedgerTests() {
    using studio::Ledger;
    using studio::Rec;
    printf("== Solace Clothing Studio: what a visit put in the wardrobe, and what has to go again\n");
    auto rec = [](uint32_t item, uint64_t id, bool worn) { Rec r; r.item = item, r.worn = worn, r.g[0] = id, r.g[1] = 7; return r; };
    const std::vector<Rec> had = {rec(0xA1, 1, true), rec(0xA2, 2, true), rec(0xA3, 3, false), rec(0xA4, 4, false)};
    Ledger l;
    l.begin(0, had);
    std::string why;
    CHECK(l.clean(had, true, &why), "nothing done: as it was");
    l.booked(0xB1), l.booked(0xB2);
    std::vector<Rec> now = had;
    now.push_back(rec(0xB1, 11, false)), now.push_back(rec(0xC1, 12, false));
    CHECK(l.seen(now) == 1 && l.oursCount() == 1, "a booked piece is known by its record, one nobody asked for isn't ours");
    CHECK(l.plan(now).remove.size() == 1 && l.plan(now).strangers.size() == 1 && l.plan(now).flags.empty() && l.plan(now).picks.empty(), "it goes, the other one is left alone");
    now[0].worn = false, now[4].worn = true;  // the new one in place of the first
    now.push_back(rec(0xB2, 13, true));
    l.seen(now);
    auto p = l.plan(now);
    CHECK(p.picks.size() == 2 && p.remove.size() == 2 && p.flags.size() == 3 && p.flags[0].on && p.flags[0].rec.item == 0xA1, "worn ones come off, what was worn goes on first");
    for (const auto& f : p.flags) for (Rec& r : now) if (r.g[0] == f.rec.g[0]) r.worn = f.on;
    CHECK(!l.clean(now, true, &why) && why.find("still there") != std::string::npos, "not done before they're out (%s)", why.c_str());
    now.erase(std::remove_if(now.begin(), now.end(), [&](const Rec& r) { return l.ours(r.g); }), now.end());
    CHECK(l.clean(now, true, &why), "then it's as it was, with the other one still there");
    now[1].worn = false;
    CHECK(!l.clean(now, true, &why) && l.clean(now, false, &why), "a worn mark that differs is seen when it was ours to put back");
    CHECK(l.plan(now, true).flags.size() == 1 && l.plan(now, true).flags[0].on, "and put back when asked");
    now[1].worn = true;
    std::vector<Rec> renamed = now;
    renamed[2].g[0] = 99;
    CHECK(l.clean(renamed, true, &why), "a piece the game gave another record is still that piece");
    renamed.erase(renamed.begin() + 2);
    CHECK(!l.clean(renamed, false, &why) && why.find("gone") != std::string::npos, "one of theirs gone is said (%s)", why.c_str());
    // bought twice: only as many as were asked for
    Ledger t;
    t.begin(1, had);
    t.booked(0xA3);
    std::vector<Rec> twice = had;
    twice.push_back(rec(0xA3, 21, false)), twice.push_back(rec(0xA3, 22, false));
    CHECK(t.seen(twice) == 1 && t.plan(twice).remove.size() == 1, "one asked for: one of two alike is ours");
    // another save
    std::vector<Rec> other;
    for (int i = 0; i < 6; ++i) other.push_back(rec(uint32_t(0xE0 + i), uint64_t(100 + i), i < 2));
    CHECK(l.plan(other).otherSave && l.plan(other).remove.empty() && l.clean(other, true, &why), "another save's wardrobe is left alone");
    // the file
    const std::string text = l.text("s1");
    auto lines = util::split(text, '\n');
    Ledger back;
    CHECK(Ledger::parse(lines, "s1", &back) && back.text("s1") == text && back.lead() == 0 && back.oursCount() == 2, "kept in a file and read again");
    t.booked(0xB9);
    lines = util::split(t.text("s1"), '\n');
    std::vector<Rec> later = had;
    later.push_back(rec(0xB9, 50, true));
    CHECK(Ledger::parse(lines, "s1", &back) && back.seen(later) == 1, "after a reload: a piece asked for just before it is ours");
    CHECK(Ledger::parse(lines, "s2", &back) && back.seen(later) == 0, "after another start of the game: the same piece bought since isn't");
    lines.resize(lines.size() / 2);
    CHECK(!Ledger::parse(lines, "s1", &back), "half a file: nothing is done from it");

    printf("== Solace Clothing Studio: which pieces are on offer\n");
    std::vector<std::vector<uint32_t>> shelves(10);
    std::set<uint32_t> owned, may;
    for (uint32_t s = 0; s < 10; ++s)
        for (uint32_t i = 0; i < 20 + s * 10; ++i) shelves[s].push_back(s * 1000 + i), may.insert(s * 1000 + i);
    for (uint32_t s : {2u, 3u}) owned.insert(s * 1000), may.erase(s * 1000);
    auto all = studio::offer(shelves, owned, may, 0), few = studio::offer(shelves, owned, may, 200);
    CHECK(all.size() == may.size() && std::is_sorted(all.begin(), all.end()), "everything: %zu", all.size());
    CHECK(few.size() == 200 && std::is_sorted(few.begin(), few.end()), "the short list: %zu", few.size());
    CHECK(std::binary_search(few.begin(), few.end(), 2001u) && std::binary_search(few.begin(), few.end(), 3001u) && std::binary_search(few.begin(), few.end(), 9000u) &&
              !std::binary_search(few.begin(), few.end(), 0u), "shelves that show already first, then the fullest");
    const auto open10 = studio::openers(shelves, owned, all), open3 = studio::openers(shelves, owned, few);
    CHECK(open10.size() == 8 && open3.size() <= 4, "one piece for each empty shelf on offer (%zu, and %zu for the short list)", open10.size(), open3.size());
    shelves.push_back({9000u, 9500u});
    CHECK(studio::openers(shelves, owned, all).size() == 8, "a shelf that shares one isn't given another");

    printf("== Solace Clothing Studio: a spot with room for the camera\n");
    CHECK(studio::spotScore(3.0f, 2, 2, 2) < 0 && studio::spotScore(6, 0.3f, 2, 2) < 0 && studio::spotScore(6, 2, 0.2f, 2) < 0, "no room before you, a wall at your back or side: no");
    CHECK(studio::spotScore(5, 1.8f, 2, 2) > studio::spotScore(5, 5, 2, 2) && studio::spotScore(6, 1.8f, 2, 2) > studio::spotScore(3.5f, 1.8f, 2, 2), "a backdrop close behind, and air behind the camera");
}

// Real code in real memory: a stand-in for the game's commands, laid out as they are, and other mods' jumps over them.
static int g_hookSteps = 0;
static void (*g_hookBefore)(void*) = nullptr;
static void hookOurs(void* p) { g_hookSteps += 100; g_hookBefore(p); }
static void (*g_otherBefore)(void*) = nullptr;
static void hookOther(void* p) { g_hookSteps += 10; g_otherBefore(p); }
static void (*g_laterBefore)(void*) = nullptr;
static void hookLater(void* p) { g_hookSteps += 1000; g_laterBefore(p); }
static void studioHookTests() {
    using namespace gatehook;
    printf("== Solace Clothing Studio: in front of the game's commands, with another mod there or not\n");
    auto* mem = static_cast<uint8_t*>(mmap(nullptr, 0x10000, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    // push rsi; push rdi; sub rsp, 28h; cmp dword [rcx+10h], 0; mov rsi, rcx; js +5; ... here: count one in [rdi], as this system passes it
    auto game = [&](uint32_t at) {
        // (rdi holds the argument here, not rcx: the compare reads rcx, so it's given a place that can be read)
        const uint8_t code[] = {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x78, 0x02, 0xFF, 0x07, 0x48, 0x83, 0xC4, 0x28, 0x5F, 0x5E, 0xC3};
        memset(mem + at, 0xCC, 64);
        memcpy(mem + at, code, sizeof code);
    };
    alignas(16) static uint8_t readable[64] = {};
    auto call = [&](uint32_t at) {  // the command as a script calls it. How many times the game's own ran; g_hookSteps: who was in front
        int ran = 0;
        g_hookSteps = 0;
        int* arg = &ran;
        void* fn = mem + at;
        __asm__ volatile("sub $128, %%rsp\n call *%[fn]\n add $128, %%rsp" : "+D"(arg) : [fn] "r"(fn), "c"(readable) : "rax", "rdx", "rsi", "r8", "r9", "r10", "r11", "memory", "cc");
        return ran;
    };
    (void)hookOurs, (void)call;
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::string why;
    const std::vector<uint8_t> clean = [&] { game(0x100); return std::vector<uint8_t>(mem + 0x100, mem + 0x120); }();
    auto asWas = [&](uint32_t at) { return memcmp(mem + at, clean.data(), clean.size()) == 0; };
    // the other mod's way in: five bytes to a small relay, as MinHook does; its own copy of the start leads back
    auto otherIn = [&](uint32_t at, uint32_t relay, void (*fn)(void*), void (**before)(void*), std::vector<uint8_t>* saved) {
        saved->assign(mem + at, mem + at + 5);
        uint8_t* t = mem + relay + 32;
        if (mem[at] == 0xE9) {  // over ours: straight on to it
            int32_t r;
            memcpy(&r, mem + at + 1, 4);
            const uint64_t to = base + at + 5 + int64_t(r);
            const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
            memcpy(t, j, 6), memcpy(t + 6, &to, 8);
        } else {
            memcpy(t, mem + at, 6);  // push, push, sub
            const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
            const uint64_t back = base + at + 6;
            memcpy(t + 6, j, 6), memcpy(t + 12, &back, 8);
        }
        *before = reinterpret_cast<void (*)(void*)>(t);
        const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0};
        const uint64_t to = reinterpret_cast<uint64_t>(fn);
        memcpy(mem + relay, j, 6), memcpy(mem + relay + 6, &to, 8);
        const int32_t r = int32_t(relay) - int32_t(at + 5);
        mem[at] = 0xE9, memcpy(mem + at + 1, &r, 4);
    };
    auto otherOut = [&](uint32_t at, const std::vector<uint8_t>& saved) { memcpy(mem + at, saved.data(), 5); };

    Hook h{0x100, hookOurs, &g_hookBefore, "a test command"};
    CHECK(call(0x100) == 1 && g_hookSteps == 0, "the stand-in runs");
    CHECK(put(h, base, &why) && !asWas(0x100) && !h.over, "over the game's own start (%s)", why.c_str());
    CHECK(call(0x100) == 1 && g_hookSteps == 0, "put in, it leads straight on: nothing changes yet");
    on(h, true);
    CHECK(call(0x100) == 1 && g_hookSteps == 100, "switched on: ours first, then the game's (%d)", g_hookSteps);
    takeOut(h);
    CHECK(asWas(0x100) && call(0x100) == 1 && g_hookSteps == 0, "taken out: byte for byte as it was");
    for (int pushes = 1; pushes <= 4; ++pushes) {  // the shapes the game has
        uint8_t b[32] = {};
        int i = 0;
        for (; i < pushes; ++i) b[i] = uint8_t("\x56\x57\x53\x55"[i]);
        const uint8_t rest[] = {0x48, 0x83, 0xEC, 0x20, 0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE, 0x0F, 0x88};
        memcpy(b + i, rest, sizeof rest);
        const Look l = look(b, 0x1000, [](uint64_t) -> uint64_t { return 0; });
        CHECK(l.start == Start::Own && l.moved == pushes + 4, "%d pushes: %d bytes move", pushes, l.moved);
        b[i + 4] = 0x90;
        CHECK(look(b, 0x1000, [](uint64_t) -> uint64_t { return 0; }).start == Start::Unknown, "one byte different: left alone");
    }

    {   // Hanna's PC, 28 Dec, VISE 0.9.10: its ViceHook hooks nothing for anybody, and ours knew only how script commands start
        std::string how;
        CHECK(plainTest(mem + 0x8000, &how), "the game's look-up of a piece and its unlock list are answered for by our own gate too %s", how.c_str());
        {   // Snow at Your Feet's, whose first instruction reads something of the game from where it stands
            void* const big = mmap(nullptr, kSnowTest, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
            how.clear();
            CHECK(big != MAP_FAILED && snowTest(static_cast<uint8_t*>(big), &how), "the snow's distances are answered for by our own gate where VISE hooks nothing %s", how.c_str());
            if (big != MAP_FAILED) munmap(big, kSnowTest);
        }
        const auto none = [](uint64_t) -> uint64_t { return 0; };
        const char* const his[4] = {"0F B6 C1 48 8D 0C 40 C1 E1 04 48 03 0D FF 06 AF 0A E9 9A E4 DB 03 CC CC", "56 53 85 D2 74 78 83 79 04 00 74 76 44 8B 09 45 85 C9 74 63 41 FF C9 48",
                                    "56 57 53 48 83 EC 20 48 8D 71 28 48 89 CB 89 D7 48 89 F1 E8 D8 61 6C FF",
                                    "41 57 41 56 41 55 41 54 56 57 55 53 48 83 EC 78 C5 F9 7F 74 24 60 4C 89"};  // from the log; the last as the game has it
        for (const char* t : his) {
            uint8_t b[24] = {};
            for (int i = 0; i < 24; ++i) b[i] = uint8_t(strtoul(t + 3 * i, nullptr, 16));
            const Look l = look(b, 0x1000, none);
            bool other = false;
            for (int i = 0; i < 13; ++i) { b[i] ^= 1; other = other || look(b, 0x1000, none).start == Start::Own; b[i] ^= 1; }
            CHECK(l.start == Start::Own && l.plain && l.moved >= 5 && l.moved <= 7 && !other, "as the log has it: known, %d bytes move; one byte different: left alone", l.moved);
        }
    }
    std::vector<uint8_t> saved, saved2;
    otherIn(0x100, 0x2000, hookOther, &g_otherBefore, &saved);
    CHECK(call(0x100) == 1 && g_hookSteps == 10, "another mod is there first (%d)", g_hookSteps);
    Hook k{0x100, hookOurs, &g_hookBefore, "a test command"};
    CHECK(put(k, base, &why) && k.over, "ours goes in on top of its jump (%s)", why.c_str());
    CHECK(call(0x100) == 1 && g_hookSteps == 10, "only theirs runs before a visit");
    on(k, true);
    CHECK(call(0x100) == 1 && g_hookSteps == 110, "in a visit both do, and the game's own once (%d)", g_hookSteps);
    takeOut(k);
    CHECK(call(0x100) == 1 && g_hookSteps == 10, "after it, theirs is as it was");
    otherOut(0x100, saved);
    CHECK(asWas(0x100), "and when they go, the game's own is whole again");

    otherIn(0x100, 0x2000, hookOther, &g_otherBefore, &saved);  // theirs goes while ours is on top
    Hook m{0x100, hookOurs, &g_hookBefore, "a test command"};
    put(m, base, &why), on(m, true);
    otherOut(0x100, saved);
    CHECK(!still(m) && call(0x100) == 1 && g_hookSteps == 0, "the other one goes first: the game's own runs, and ours is seen to be gone");
    CHECK(put(m, base, &why) && (on(m, true), true) && call(0x100) == 1 && g_hookSteps == 100, "it can be put in again (%d)", g_hookSteps);
    otherIn(0x100, 0x3000, hookLater, &g_laterBefore, &saved2);  // a third comes on top of ours
    CHECK(call(0x100) == 1 && g_hookSteps == 1100, "one that comes later goes on top of ours: both run (%d)", g_hookSteps);
    CHECK(put(m, base, &why) && (on(m, true), true) && call(0x100) == 1 && g_hookSteps == 1100, "ours in front again: each still runs once, no circle (%d)", g_hookSteps);
    takeOut(m);
    CHECK(call(0x100) == 1 && g_hookSteps == 1000, "ours out: theirs leads through what we left, to the game's own (%d)", g_hookSteps);
    otherOut(0x100, saved2);
    CHECK(call(0x100) == 1 && g_hookSteps == 0, "and that way still works when they've gone too");

    game(0x200);  // mov rax, imm64; jmp rax: the other kind
    const uint64_t far = base + 0x100;
    mem[0x200] = 0x48, mem[0x201] = 0xB8, memcpy(mem + 0x202, &far, 8), mem[0x20A] = 0xFF, mem[0x20B] = 0xE0;
    game(0x100);
    Hook n{0x200, hookOurs, &g_hookBefore, "a test command"};
    CHECK(put(n, base, &why) && n.over && (on(n, true), true) && call(0x200) == 1 && g_hookSteps == 100, "a jump by address works too (%d)", g_hookSteps);
    takeOut(n);
    CHECK(call(0x200) == 1 && mem[0x200] == 0x48 && mem[0x20B] == 0xE0, "and is whole after");
    memset(mem + 0x300, 0x90, 32);
    Hook u{0x300, hookOurs, &g_hookBefore, "a test command"};
    CHECK(!put(u, base, &why) && mem[0x300] == 0x90 && why.find("isn't as it should be") != std::string::npos, "something nobody knows: nothing is written, and it's said (%s)", why.c_str());
    // the pages stay: gates are never freed
}

// 2.0.0 beta 13: our store for the game's store page: its sections, how it lies in memory, what it costs, and the page's order of steps
static std::string sectionsFile() {
    const std::string at = __FILE__;
    return fileBytes((at.substr(0, at.rfind("tests/menu")) + "menu/assets/studio_sections.bin").c_str());
}
static bool keysHave(const studio::store::Lists& l, uint32_t key) { return std::any_of(l.sections.begin(), l.sections.end(), [key](const studio::store::Section& s) { return s.key == key; }); }
static void studioStoreTests() {
    using namespace studio::store;
    printf("== Solace Clothing Studio: our store\n");
    const std::string file = sectionsFile();
    Lists l;
    std::string why;
    CHECK(read(reinterpret_cast<const uint8_t*>(file.data()), file.size(), &l, &why) && l.sections.size() > 400 && l.lent.size() > 20000, "the sections are read (%zu, %zu lent; %s)", l.sections.size(), l.lent.size(), why.c_str());
    Lists none;
    CHECK(!read(reinterpret_cast<const uint8_t*>(file.data()), file.size() / 2, &none, &why) && none.sections.empty() && !why.empty(), "half a file isn't, and it's said");
    // every garment of our lists is in it, for both: the shops' and the ones no shop has
    kitread::List people;
    const std::string list = studioListFile();
    CHECK(kitread::readList(reinterpret_cast<const uint8_t*>(list.data()), list.size(), &people, &why), "the list of pieces");
    std::set<uint32_t> want;
    for (const kitread::Piece& p : people.pieces) want.insert(p.item);
    for (const bool male : {false, true}) for (const wardrobe::StudioItem& i : wardrobe::studioItems(male)) want.insert(i.id);
    for (const uint32_t lead : {1u, 2u}) {
        const Tree t = tree(l, lead, [](uint32_t) { return true; });
        std::multiset<uint32_t> got;
        std::set<uint32_t> keys;
        size_t longest = 0, deepest = 0;
        for (const Node& n : t.nodes) {
            keys.insert(n.key);
            if (n.all) continue;  // (what's in there is in the lists next to it)
            got.insert(n.items.begin(), n.items.end()), longest = std::max(longest, n.items.size());
        }
        // 2.0.0 beta 15: All is the first above the colors, with just what these have, and nowhere else
        size_t alls = 0, again = 0, badAll = 0, split = 0, biggest = 0;
        for (const Node& n : t.nodes) {
            std::vector<uint32_t> in;
            bool colors = !n.kids.empty();
            for (const int k : n.kids) {
                const Node& c = t.nodes[size_t(k)];
                if (c.all) continue;
                const auto s = std::find_if(l.sections.begin(), l.sections.end(), [&](const Section& x) { return x.key == c.key; });
                colors = colors && c.kids.empty() && s != l.sections.end() && colour(s->name);
                in.insert(in.end(), c.items.begin(), c.items.end());
            }
            const size_t here = size_t(std::count_if(n.kids.begin(), n.kids.end(), [&](int k) { return t.nodes[size_t(k)].all; }));
            colors = colors && n.kids.size() - here > 1;
            split += colors, alls += here, badAll += here != (colors ? 1u : 0u);
            if (!here) continue;
            const Node& a = t.nodes[size_t(n.kids[0])];
            again += a.items.size(), biggest = std::max(biggest, a.items.size());
            badAll += !a.all || a.key != allKey(n.key) || !a.kids.empty() || std::multiset<uint32_t>(a.items.begin(), a.items.end()) != std::multiset<uint32_t>(in.begin(), in.end());
        }
        CHECK(alls > 30 && alls == split && !badAll && again == t.again, "%s: %zu lists are split by color, each with All as its first row and in it just what its colors have; no other list has one (%zu wrong, the longest %zu)", lead == 1 ? "Jason" : "Lucia", split, badAll, biggest);
        std::function<void(int, size_t)> down = [&](int i, size_t d) { deepest = std::max(deepest, d); for (const int k : t.nodes[size_t(i)].kids) down(k, d + 1); };
        for (const int i : t.top) down(i, 1);
        size_t missing = 0, twice = 0, mixed = 0;
        for (const uint32_t i : want) missing += !got.count(i), twice += got.count(i) > 1;
        for (const Node& n : t.nodes) mixed += !n.kids.empty() && !n.items.empty();
        CHECK(!missing && !twice && got.size() == t.pieces && t.pieces >= want.size(), "%s: every piece we know is there, once (%zu of %zu; %zu missing, %zu twice)", lead == 1 ? "Jason" : "Lucia", t.pieces, want.size(), missing, twice);
        CHECK(keys.size() == t.nodes.size() && !keys.count(0) && !mixed && longest <= 240 && deepest <= 4 && t.top.size() <= 16, "%zu sections, each with a key of its own; no list over %zu, %zu deep, %zu to begin with", t.nodes.size(), longest,
              deepest, t.top.size());
    }
    // 2.0.0 beta 15 (Nate, 28 Dec: "you're sure all of [it is] here"): the pieces that were in no list of ours. In the store as any other, with
    // a name wherever a piece is named, and in none of the menu's own lists
    size_t extraOnes = 0, unnamed = 0;
    const Tree hers = tree(l, 2, [](uint32_t) { return true; });
    std::set<uint32_t> inStore;
    for (const Node& n : hers.nodes) inStore.insert(n.items.begin(), n.items.end());
    for (const kitread::Piece& p : people.pieces) {
        if (wardrobe::testListed(p.item) || wardrobe::itemLabel(p.item).empty()) continue;  // (355 seen on people in the game: only the game says what they are)
        ++extraOnes, unnamed += !p.twin || !wardrobe::studioBookable(p.twin) || !inStore.count(p.item);
    }
    CHECK(extraOnes == 178 && !unnamed && !wardrobe::testListed(0x2D5B1A0Eu) && wardrobe::itemLabel(0x2D5B1A0Eu).rfind("Beanie Hat (", 0) == 0, "%zu pieces no list of the menu has: each in the store, with a name and a shop's piece whose place it takes (%zu without; %s)", extraOnes, unnamed,
          wardrobe::itemLabel(0x2D5B1A0Eu).c_str());
    // who stands in: a shop's piece the lead can have
    std::set<uint32_t> shop[2];
    for (const bool male : {false, true}) for (const wardrobe::StudioItem& i : wardrobe::studioItems(male)) shop[male].insert(i.id);
    CHECK(std::all_of(l.lent.begin(), l.lent.end(), [&](const Lent& x) { return shop[x.lead == 1].count(x.twin); }), "a piece of the other's list takes the place of one this lead's shops have");
    // only what's there, and no empty section
    const uint32_t one = l.stock[5].second;
    const Tree few = tree(l, 1, [&](uint32_t i) { return i == one; });
    CHECK(few.pieces == 1 && few.top.size() == 1 && std::all_of(few.nodes.begin(), few.nodes.end(), [](const Node& n) { return n.items.size() + n.kids.size() == 1; }), "with one piece there's one way to it, and no empty section");
    // in memory
    const Tree t = tree(l, 2, [&](uint32_t i) { return i % 3 == 0; });
    const uint64_t at = 0x7000000000ull;
    const Laid m = lay(t, at);
    auto u16 = [&](size_t o) { uint16_t v; memcpy(&v, m.bytes.data() + o, 2); return v; };
    auto u32 = [&](size_t o) { uint32_t v; memcpy(&v, m.bytes.data() + o, 4); return v; };
    auto u64 = [&](size_t o) { uint64_t v; memcpy(&v, m.bytes.data() + o, 8); return v; };
    size_t seen = 0, wrong = 0;
    std::map<uint32_t, uint32_t> where;
    std::function<void(uint64_t, int)> walk = [&](uint64_t p, int want) {
        const size_t o = size_t(p - at);
        const Node& n = t.nodes[size_t(want)];
        if (o + 56 > m.bytes.size() || u32(o) != n.key || u16(o + 0x20) != n.kids.size() || u16(o + 0x30) != n.items.size() || u32(o + 4) != (n.kids.empty() ? 0x89BA4F9Au : 0xB9FDE434u)) return void(++wrong);
        for (size_t i = 0; i < n.items.size(); ++i) {
            const size_t e = size_t(u64(o + 0x28) - at) + i * 24;
            wrong += u32(e) != n.items[i] || u32(e + 4) != 0xD3B360C4u || u64(e + 8) || u64(e + 16), ++seen;
            if (!n.all) where[n.items[i]] = n.key;  // the stock names a piece's own list
        }
        for (size_t i = 0; i < n.kids.size(); ++i) walk(u64(size_t(u64(o + 0x18) - at) + i * 8), n.kids[i]);
    };
    // One section at the top, with the name the page begins at; ours are in it. (Beta 13 had them at the top themselves: the page came up empty.)
    const size_t first = size_t(u64(m.roots) - at);
    CHECK(m.rootCount == 1 && u32(first) == 0x8B4AFEEFu && u32(first + 4) == 0xB9FDE434u && u16(first + 0x20) == t.top.size() && !u16(first + 0x30), "the sections are in the one a store page begins at");
    for (size_t i = 0; i < t.top.size(); ++i) walk(u64(size_t(u64(first + 0x18) - at) + i * 8), t.top[i]);
    for (size_t i = 0; i < m.stockCount; ++i) wrong += (i && u32(m.stock + i * 8) <= u32(m.stock + i * 8 - 8)) || where[u32(m.stock + i * 8)] != u32(m.stock + i * 8 + 4);
    CHECK(!wrong && t.again && seen == t.pieces + t.again && m.stockCount == t.pieces, "laid out as the game keeps a store: %zu pieces found by going through it, %zu wrong", seen, wrong);
    // gone through as the page does it: from the table of kinds to the section it begins at, and on to every piece
    const Reader mem = [&](uint64_t p, void* to, size_t n) { return p >= at && p - at + n <= m.bytes.size() && (memcpy(to, m.bytes.data() + (p - at), n), true); };
    auto kindRow = [&](uint32_t key, uint64_t roots, uint16_t n) { std::vector<uint8_t> v(40); memcpy(v.data(), &key, 4), memcpy(v.data() + 8, &roots, 8), memcpy(v.data() + 16, &n, 2); return v; };
    std::vector<uint8_t> all = kindRow(7, 0, 0);
    all = with(with(all, 40, kindRow(kKindLucia, at + m.roots, m.rootCount)), 40, kindRow(0xF0000000u, 0, 0));
    const Found page = look(all, kKindLucia, kFirstSection, mem);
    CHECK(page.kind && page.first && page.roots == 1 && page.sections == int(t.top.size()) && page.pieces == int(t.pieces + t.again) && page.lists > 100 && !page.empty,
          "a page asked for it finds all of it: %d sections to begin with, %d lists, %d pieces, %d empty", page.sections, page.lists, page.pieces, page.empty);
    const size_t inside = size_t(u64(first + 0x18) - at);   // as beta 13 had it
    const Found dead = look(with(all, 40, kindRow(kKindLucia, at + inside, uint16_t(t.top.size()))), kKindLucia, kFirstSection, mem);
    CHECK(dead.kind && !dead.first && !dead.pieces && dead.roots == int(t.top.size()), "and an empty page is noticed: that section isn't there");
    CHECK(!look(all, 8, kFirstSection, mem).kind && look(all, 7, kFirstSection, mem).kind && !look(all, 7, kFirstSection, mem).first, "a store that isn't there, and one with nothing in it");
    CHECK(kStoreJason != kStoreLucia && !keysHave(l, kFirstSection), "no section of ours is called like the first one");
    // the tables
    auto row = [](size_t size, uint32_t key, uint8_t fill) { std::vector<uint8_t> v(size, fill); memcpy(v.data(), &key, 4); return v; };
    auto table = [&](size_t size, std::vector<uint32_t> keys, uint8_t fill) { std::vector<uint8_t> v; for (uint32_t k : keys) { auto x = row(size, k, fill); v.insert(v.end(), x.begin(), x.end()); } return v; };
    auto keysOf = [](const std::vector<uint8_t>& v, size_t size) { std::vector<uint32_t> k; for (size_t i = 0; i < v.size(); i += size) { uint32_t x; memcpy(&x, v.data() + i, 4); k.push_back(x); } return k; };
    const auto kinds = table(40, {10, 20, 40}, 1);
    const auto more = with(kinds, 40, row(40, 30, 2)), same = with(more, 40, row(40, 30, 3));
    CHECK(keysOf(more, 40) == (std::vector<uint32_t>{10, 20, 30, 40}) && more[2 * 40 + 8] == 2 && more[3 * 40 + 8] == 1 && same.size() == more.size() && same[2 * 40 + 8] == 3, "a kind of store goes where its number belongs, and only once");
    const auto bundles = table(64, {10, 20, 30}, 7), costs = table(40, {10, 30}, 9);
    const Prices p = prices(bundles, costs, {30, 15, 10, 15}, [](uint32_t i) { return i == 30; }, 0x5000);
    CHECK(keysOf(p.bundles, 64) == (std::vector<uint32_t>{10, 15, 20, 30}) && keysOf(p.costs, 40) == (std::vector<uint32_t>{10, 15, 30}) && p.free == 3 && p.made == 2 && !p.left, "every piece of the store has its row in both tables");
    auto in = [](const std::vector<uint8_t>& v, size_t o) { uint64_t x; memcpy(&x, v.data() + o, 8); return x; };
    auto of = [&](uint64_t a) { uint32_t x; memcpy(&x, p.more.data() + size_t(a - 0x5000), 4); return x; };
    bool free = true;
    for (size_t i = 0; i < 3; ++i) free = free && of(in(p.costs, i * 40 + 0x18)) == 0x3B79583B && uint32_t(in(p.costs, i * 40 + 0x20)) == 0x10001u && uint32_t(in(p.costs, i * 40 + 0x10)) == keysOf(p.costs, 40)[i];
    CHECK(free, "and costs nothing");
    CHECK(p.bundles[8] == 7 && p.bundles[2 * 64 + 8] == 7 && of(in(p.bundles, 64 + 0x20)) == 15 && of(in(p.bundles, 3 * 64 + 0x20)) == 30, "you get the piece itself; the game's own pieces keep their row");
    const Prices full = prices(bundles, costs, {1, 2, 10}, [](uint32_t) { return false; }, 0x5000, 3);
    CHECK(full.left == 2 && full.free == 1 && keysOf(full.bundles, 64).size() == 3, "when the game's tables are full the rest is left out, and counted");

    printf("== Solace Clothing Studio: the store page's steps\n");
    using studio::page::At;
    struct Fake final : studio::page::Game {
        int laterFor = 2, loadFor = 3, comesAfter = 4, upFor = 20, turns = 0, finds = 0, loads = 0, opens = 0, away = 0, breakAt = -1;
        bool there = true, rests = true, comes = true;
        bool find(bool* yes, bool* later, std::string* why) override { *later = ++finds <= laterFor, *yes = !*later && there; if (!there) *why = "gone"; return true; }
        bool resting(bool* yes) override { return *yes = rests, true; }
        bool load() override { return ++loads, true; }
        bool loaded(bool* yes) override { return *yes = --loadFor < 0, true; }
        bool open() override { return ++opens, true; }
        bool turn(studio::page::Turn* t) override {
            if (++turns == breakAt) return false;
            const bool up = comes && turns > comesAfter && turns <= comesAfter + upFor;
            return *t = up ? studio::page::Turn{-2, 3, true} : studio::page::Turn{-1, 0, false}, true;
        }
        void putAway() override { ++away; }
    };
    auto run = [](Fake& g, studio::page::Run& r, int frames, int leaveAt = -1) { r.ask(); std::string s; for (int i = 0; i < frames; ++i) { if (i == leaveAt) r.leave(); r.step(g); const char c = "-cUOF"[int(r.at())]; if (s.empty() || s.back() != c) s += c; } return s; };
    { Fake g; studio::page::Run r; const std::string s = run(g, r, 200); CHECK(s == "cUO" && g.finds == 3 && g.loads == 1 && g.opens == 1 && g.away == 1 && g.turns == 4 + 20 + 30, "made, loaded, opened, up until it's closed, and put away once (%s, %d turns)", s.c_str(), g.turns); }
    { Fake g; g.comes = false; studio::page::Run r; const std::string s = run(g, r, 200); CHECK(s == "cF" && g.away == 1 && !r.why().empty(), "it stays shut: said, and put away (%s)", r.why().c_str()); }
    { Fake g; g.loadFor = 5000; studio::page::Run r; const std::string s = run(g, r, 1200); CHECK(s == "cF" && !g.opens && g.away == 1, "it never loads: not opened, put away"); }
    { Fake g; g.rests = false; studio::page::Run r; const std::string s = run(g, r, 50); CHECK(s == "cF" && !g.loads && !g.away, "the page is at something already: left alone"); }
    { Fake g; g.there = false; studio::page::Run r; const std::string s = run(g, r, 50); CHECK(s == "cF" && r.why() == "gone" && !g.loads, "it can't be made: why"); }
    { Fake g; g.breakAt = 8; studio::page::Run r; const std::string s = run(g, r, 50); CHECK(s == "cUO" && g.turns == 8 && r.broke() && !g.away, "the script breaks off in the middle: no turn more, and nothing else is asked of it"); }
    { Fake g; g.breakAt = 2; studio::page::Run r; const std::string s = run(g, r, 50); CHECK(s == "cF" && g.turns == 2 && r.broke() && !g.away && r.why() == "the game's store menu broke off", "before it's up: the same, and it never came (%s)", r.why().c_str()); }
    { Fake g; g.loadFor = 50; studio::page::Run r; const std::string s = run(g, r, 100, 20); CHECK(s == "cF" && !g.opens && g.away == 1, "left before it's there: never opened"); }

    {
        using namespace studio::store;
        Lists l;
        l.sections = {{1, ~0u, 10, "Tops"}, {1, 0, 11, "Blue"}, {1, 0, 12, "Green"}, {1, ~0u, 13, "Shoes"}, {2, ~0u, 10, "Tops"}};
        l.stock = {{1, 101}, {1, 102}, {2, 103}, {2, 104}, {3, 105}, {4, 104}, {4, 103}, {4, 101}};
        CHECK((beside(l, 1, 102, 3) == std::vector<uint32_t>{103, 101, 104}) && (beside(l, 1, 104, 3) == std::vector<uint32_t>{103}) && (beside(l, 2, 103, 3) == std::vector<uint32_t>{101, 104}) && beside(l, 2, 105, 3).empty(),
              "the rows next to a piece: in its list, on into the next color of it as in All, never another section's or the other lead's");
    }
    printf("== Solace Clothing Studio: whose turn it is\n");
    {   // Nate's PC, 28 Dec, beta 16: our scripts ran inside the page's turn and asked after it: 0xE06D7363, twice, and both were stopped
        using namespace studio::page;
        struct Strict {  // as Windows' own: a second time on the same thread throws
            bool held = false;
            void lock() { if (held) throw std::system_error(std::make_error_code(std::errc::resource_deadlock_would_occur)); held = true; }
            bool try_lock() { return held ? false : held = true; }
            void unlock() { held = false; }
        };
        struct World : Game {
            Desk<Strict> desk;
            bool on = true, inside = false, behind = false, countsInTurn = false, second = false;
            int calls = 1, frame = 0, ticked = -1, faults = 0, midway = 0, ran = 0, turns = 0, most = 0, wrong = 0, answer = 0, closeAt = 1000, seen = 0;
            At at = At::Off;
            // ViceHook: its scripts in the first of a frame, whether it sits on the first bytes or on the call inside: the same to whoever is in front
            void theirs() {
                if (ticked != frame) {
                    ticked = frame;
                    if (desk.inside(frame / 30.0)) ++midway;  // (WAIT goes on waiting)
                    else for (int script = 0; script < 2; ++script) try {
                        std::string first;
                        if (script == 0) desk.frame(), desk.look(frame / 30.0, &first), desk.closing();
                        else at = desk.at(), desk.closing(), desk.why(), ++ran;
                    } catch (const std::system_error&) { ++faults; }
                }
                answer = 7;
            }
            void ours() {
                if (!on) return theirs();
                turnFirstAfterTheirs(&inside, [&] { theirs(); }, [&] { return desk.due(); }, [&] { return desk.step(*this, frame / 30.0, [] { return std::string("x"); }); }, [&] { theirs(); });
            }
            void other() {  // the second command: no scripts of ViceHook's in it
                if (!on || inside || !desk.due()) return;
                turnFirstAfterTheirs(&inside, [&] { ask(); }, [&] { return desk.due(); }, [&] { return desk.step(*this, frame / 30.0, [] { return std::string("x"); }); }, [] {});
            }
            void ask() { if (behind) { theirs(); if (ticked == frame) ours(); } else ours(); }  // the story's script, and the page's
            bool in() { answer = 0; if (countsInTurn) ++frame; ask(); wrong += answer != 7, answer = 99; ask(); return true; }
            bool find(bool* t, bool*, std::string*) override { return *t = true, in(); }
            bool resting(bool* y) override { return *y = true, in(); }
            bool load() override { return in(); }
            bool loaded(bool* y) override { return *y = true, in(); }
            bool open() override { return in(); }
            bool turn(Turn* t) override { ++turns, ++seen; const bool rest = turns > closeAt; t->answer = rest ? -1 : -2, t->stage = rest ? 0 : 3, t->drawn = !rest; return in(); }
            void putAway() override { in(); }
            void play(int frames) {
                for (int i = 0; i < frames; ++i) {
                    ++frame, seen = 0;
                    for (int c = 0; c < calls; ++c) {
                        answer = 0;
                        if (second) other(); else { ask(); wrong += answer != 7; }
                    }
                    if (second) ask();
                    most = std::max(most, seen);
                }
            }
        };
        for (const int calls : {1, 2, 40}) for (const bool behind : {false, true}) for (const bool second : {false, true}) {
            World w;
            w.calls = calls, w.behind = behind, w.second = second, w.closeAt = 60;
            w.desk.ask(0);
            w.play(30);
            const bool up = w.desk.at() == At::Up;
            w.play(200);
            CHECK(up && w.desk.at() == At::Over && !w.faults && !w.midway && w.most == 1 && !w.wrong && w.ran >= 229, "%d calls a frame, %s ViceHook's tick, by the %s command: the page comes up, one turn a frame, and closes; our scripts never ran inside its turn (%d faults, %d, %d wrong)",
                  calls, behind ? "behind" : "in front of", second ? "second" : "first", w.faults, w.midway, w.wrong);
        }
        World w;  // the game counts a frame on in the middle of the page's turn: ViceHook runs the scripts there after all
        w.countsInTurn = true, w.desk.ask(0), w.play(60);
        CHECK(w.desk.at() == At::Up && !w.faults && w.midway > 10 && !w.wrong, "a new frame begins inside a turn: our scripts wait for the next one, and nothing breaks (%d times)", w.midway);
        World l;
        l.desk.ask(0), l.play(3), l.desk.leave(), l.play(3);
        CHECK(l.desk.at() == At::Failed && !l.turns, "left while it's still coming: it never opens");
        World a;
        a.desk.ask(0), a.play(30), a.desk.ask(1), a.play(1);
        CHECK(a.desk.at() == At::Coming, "asked for anew: from the start");
    }
    printf("== Solace Clothing Studio: whose stack the store page's turn is taken on\n");  // Nate, 28 Dec, beta 15: stuck on "One more try"
    using namespace studio::page;
    const Starts from{0x7FF900001000ull, 0x7FF900002000ull};
    auto stack = [&](int startAt, bool fiber) {  // its top page: noise, and where it was begun STARTAT bytes under the base
        std::vector<uint64_t> w(kStackWords);
        for (size_t i = 0; i < w.size(); ++i) w[i] = i % 3 ? 0x7FF8D0000000ull + i * 0x137 : 0;
        if (startAt > 0) w[kStackWords - size_t(startAt) / 8] = (fiber ? from.fiber : from.thread) + 0x28;
        return w;
    };
    int off = 0;
    for (int d = 0x20; d <= 0x900; d += 0x10) off += ownStack(stack(d, false).data(), kStackWords, from) != d;
    CHECK(!off, "a thread's own stack is known wherever in its first page Windows began it (%d of them not)", off);
    CHECK(ownStack(stack(0, false).data(), kStackWords, from) < 0 && ownStack(stack(0x30, true).data(), kStackWords, from) < 0, "a stack nothing is known of isn't, and a mod's fiber isn't");
    { auto w = stack(0x30, true); w[20] = from.thread + 0x28; CHECK(ownStack(w.data(), kStackWords, from) < 0, "a fiber with a thread's start further down on it isn't one either"); }
    CHECK(ownStack(stack(0x40, false).data(), kStackWords, Starts{}) < 0, "and nothing is when Windows' own places can't be found");
    // Frames of calls from several threads, as in his log: who asks, on what kind of stack
    struct Call { bool story; std::vector<uint64_t> words; };
    auto play = [&](const std::vector<Call>& first, const std::vector<Call>& second, Doors& d, double seconds) {
        double turned = -1, gave = -1, other = -1;
        d.ask(100);
        for (int f = 0; f < int(seconds * 35); ++f) {
            const double now = 100 + f / 35.0;
            const Doors::Now is = d.look(now);
            if (is == Doors::Now::Second) other = now - 100;
            if (is == Doors::Now::GiveUp) { gave = now - 100; break; }
            for (const auto* calls : {&first, d.both() ? &second : nullptr})
                for (const Call& c : calls ? *calls : std::vector<Call>{})
                    if (c.story && ownStack(c.words.data(), kStackWords, from) >= 0 && !d.hasTurned()) d.turned(), turned = now - 100;
        }
        return std::array<double, 3>{turned, gave, other};
    };
    const Call elsewhere{false, stack(0x50, false)}, fiber{true, stack(0x30, true)}, unknown{true, stack(0, false)}, deep{true, stack(0x6F0, false)}, near{true, stack(0x90, false)};
    { Doors d; const auto r = play({elsewhere, fiber, fiber, deep, elsewhere}, {}, d, 20); CHECK(r[0] == 0 && r[1] < 0 && r[2] < 0, "calls of other scripts and on mods' fibers, and the story's own from a thread begun 1,776 bytes down: its turn comes in the first frame"); }
    { Doors d; const auto r = play({fiber, elsewhere, near}, {}, d, 20); CHECK(r[0] == 0 && r[2] < 0, "the visits that worked go as before: one command is answered for"); }
    { Doors d; const auto r = play({fiber, fiber, elsewhere}, {elsewhere, deep}, d, 20); CHECK(r[0] >= 0.7 && r[0] < 0.8 && r[2] >= 0.7, "nothing in the first command: after 0.7 s the second one is answered for too, and it comes (%.2f s)", r[0]);
      const auto again = play({fiber, fiber, elsewhere}, {elsewhere, deep}, d, 20); CHECK(again[0] == 0, "and at the next visit both are from the start"); }
    { Doors d; const auto r = play({fiber, unknown, elsewhere}, {fiber, unknown}, d, 60); CHECK(r[0] < 0 && r[1] >= 3 && r[1] < 3.1, "calls from other stacks only, on both: never taken there, and given up after 3 s (%.2f)", r[1]); }
    { Doors d; d.ask(100); bool early = false; int n = 0; for (; n < 100 && d.look(105 + n / 35.0) != Doors::Now::GiveUp; ++n) early = early || n > 60; CHECK(n >= Doors::kLooks - 1 && !early, "a game that stands still for 5 s isn't given up before it has had its frames (%d)", n); }
    // Hanna, 29 Dec, beta 24: "the studios down load", "dont": on her PC the story's own calls came on stacks of the game's jobs
    {
        const uint64_t top = 0xD2ECB00000ull, other = 0xD2F9300000ull, much = 900 * 1024;
        CHECK(standsOn({top, top, -1, false, 0}) == On::Kept && standsOn({top, top, -1, true, much}) == On::Kept, "the base the game keeps is this stack's (Nathan's PC, and hers under VISE): as before");
        CHECK(standsOn({0, top, 0x70, true, much}) == On::Own && standsOn({other, top, 0x70, true, much}) == On::Lent, "a thread's own stack: as before, and the right base is lent where the game keeps another");
        CHECK(standsOn({0, top, -1, true, much}) == On::Job && standsOn({other, top, -1, true, much}) == On::Job, "a job of the game's own, asked from the game's own code: the turn is taken there now, and nothing is lent");
        CHECK(standsOn({0, top, -1, false, much}) == On::Not && standsOn({other, top, -1, false, much}) == On::Not, "a mod's fiber, asked from the mod's code: never");
        CHECK(standsOn({0, top, -1, true, 20 * 1024}) == On::Not, "and not where there's hardly any room left on it");
    }
}

// 2.0.0 beta 19: where it opens. Walls and floors of our own, looked through with the same rays as the game's.
static void studioRoomTests() {
    printf("== Solace Clothing Studio: where you stand\n");
    struct Box { float x0, y0, x1, y1, z0, z1; };
    std::vector<Box> walls;
    std::function<float(float, float)> ground;
    studio::RoomWorld w;
    w.hit = [&](Vector3 a, Vector3 b, Vector3* at) {
        const float len = game::dist(a, b);
        const int n = std::max(1, int(len / 0.02f));
        for (int i = 0; i <= n; ++i) {
            const float f = float(i) / float(n), x = a.x + (b.x - a.x) * f, y = a.y + (b.y - a.y) * f, z = a.z + (b.z - a.z) * f;
            bool in = z <= ground(x, y);
            for (const Box& k : walls) in = in || (x >= k.x0 && x <= k.x1 && y >= k.y0 && y <= k.y1 && z >= k.z0 && z <= k.z1);
            if (in) return *at = game::vec(x, y, z), true;
        }
        return false;
    };
    const auto flat = [](float, float) { return 0.f; };
    const Vector3 me = game::vec(0, 0, 1.027f);
    const auto turned = [](float a, float b) { return std::fabs(std::remainder(a - b, 6.2831853f)); };
    const auto off = [&](const studio::Place& p) { return game::dist(p.pos, me); };
    studio::Place p;
    ground = flat;
    CHECK(studio::roomTestNear(w, me, 1.3f, &p) && off(p) < 0.01f && turned(p.heading, 1.3f) < 0.001f, "out in the open: right where you stand, facing the way you do");
    walls = {{-20, 2, 20, 3, -1, 4}};
    CHECK(studio::roomTestNear(w, me, 0.f, &p) && off(p) < 0.01f && turned(p.heading, 0.f) > 1.f, "a wall 2 m before you: the same spot, turned away from it (%.2f)", p.heading);
    walls = {{-1.2f, -9, -1, 9, -1, 4}, {1, -9, 1.2f, 9, -1, 4}};
    CHECK(studio::roomTestNear(w, me, 1.57f, &p) && off(p) < 0.01f && std::fabs(std::cos(p.heading)) > 0.99f, "in a corridor: along it");
    walls = {{-1.5f, -1.5f, -1.4f, 1.5f, -1, 4}, {1.4f, -1.5f, 1.5f, 1.5f, -1, 4}, {-1.5f, -1.5f, 1.5f, -1.4f, -1, 4}, {-1.5f, 1.4f, 1.5f, 1.5f, -1, 4}};
    CHECK(!studio::roomTestNear(w, me, 0.f, &p), "in a closet: nowhere here, and never through its walls to the outside: a room of the game");
    walls.clear();
    w.road = [](Vector3 at) { return std::fabs(at.x) < 3.5f; };
    CHECK(studio::roomTestNear(w, me, 0.f, &p) && std::fabs(p.pos.x) >= 3.5f && off(p) < 9.f, "on a road: beside it, %.1f m away", off(p));
    w.road = [](Vector3) { return true; };
    CHECK(!studio::roomTestNear(w, me, 0.f, &p), "nothing but road around: a room of the game");
    w.road = nullptr;
    ground = [](float, float y) { return y * 0.35f; };
    CHECK(studio::roomTestNear(w, me, 0.f, &p) && turned(p.heading, 0.f) > 1.f, "facing up a slope: turned, so the camera isn't in the hill");
    ground = [](float x, float y) { return std::fabs(x) < 0.7f && std::fabs(y) < 0.7f ? 0.f : -30.f; };
    CHECK(!studio::roomTestNear(w, game::vec(0, 0, 3.f), 0.f, &p), "no floor under you: not here");
    // a room of the game: only what's inside it
    ground = flat;
    walls = {{5, -8, 5.2f, 8, -1, 4}, {20, -8, 20.2f, 8, -1, 4}, {5, -8, 20, -7.8f, -1, 4}, {5, 7.8f, 20, 8, -1, 4}};
    w.inside = [](Vector3 at) { return at.x > 5.2f && at.x < 20.f && std::fabs(at.y) < 7.8f; };
    CHECK(studio::roomTestInside(w, game::vec(0, 0, 0), &p) && w.inside(p.pos), "a room of the game: inside it (%.1f, %.1f), not in the open yard before its door, where beta 18 was", p.pos.x, p.pos.y);
    // the white photo studio, as in Nate's picture: a backdrop with a curved foot, a softbox and a lamp before it, a tripod
    for (const float turn : {0.f, 0.9f, 2.6f}) {
        const float c = std::cos(turn), q = std::sin(turn);
        const auto world = [&](float x, float y) { return game::vec(30 + x * c - y * q, 40 + x * q + y * c, 0); };
        const auto local = [&](Vector3 at) { const float x = at.x - 30, y = at.y - 40; return game::vec(x * c + y * q, -x * q + y * c, at.z); };
        const Vector3 box = world(-1.9f, 0), lamp = world(1.9f, 0.3f);
        studio::RoomWorld r;
        r.inside = [&](Vector3 at) { const Vector3 l = local(at); return std::fabs(l.x) < 3 && l.y > -6 && l.y < 4; };  // the backdrop is at y 4, the door side at y -6
        r.hit = [&](Vector3 a, Vector3 b, Vector3* at) {
            const int n = std::max(1, int(game::dist(a, b) / 0.02f));
            for (int i = 0; i <= n; ++i) {
                const float f = float(i) / float(n);
                const Vector3 p = game::vec(a.x + (b.x - a.x) * f, a.y + (b.y - a.y) * f, a.z + (b.z - a.z) * f), l = local(p);
                const float foot = l.y > 3.4f ? (l.y - 3.4f) * (l.y - 3.4f) : 0.f;
                if (l.z <= foot || l.z > 3.5f || std::fabs(l.x) > 3 || l.y > 4 || l.y < -6) return *at = p, true;
            }
            return false;
        };
        r.object = [&](Vector3 near, float reach, uint64_t model, Vector3* at) { *at = model == 0xA717D14357068406ull ? box : lamp; return game::dist(*at, near) <= reach; };
        const bool there = studio::roomTestWhite(r, game::vec(0, 0, 1), &p);
        const Vector3 l = local(p.pos);
        const float looks = -std::sin(p.heading - turn), ahead = std::cos(p.heading - turn);
        CHECK(there && std::fabs(l.x) < 0.5f && l.y > 1.5f && l.y < 3.2f && ahead < -0.95f && std::fabs(looks) < 0.3f, "the white studio: in the middle of the backdrop (%.1f, %.1f), %.1f m before it, facing the camera", l.x, l.y, 4 - l.y);
        r.object = nullptr;
        CHECK(!studio::roomTestWhite(r, game::vec(0, 0, 1), &p), "without its lamps it isn't taken for that room");
    }
    w.inside = [](Vector3) { return false; };
    CHECK(!studio::roomTestInside(w, game::vec(0, 0, 0), &p), "one that isn't there: it doesn't count, however much room the yard has");
}

// 2.0.0 beta 19: the store raises the arm of its copy; your own ped takes that over
#include "posecopy.h"
static void studioArmTests() {
    printf("== Solace Clothing Studio: the arm for a watch\n");
    using namespace posecopy;
    // root 0, hip 1 (legs 2, 3), spine 4, 5, neck 6, head 7 (jaw 8, eye 9), arm 10, hand 11, finger 12
    const std::vector<int16_t> rig = {-1, 0, 1, 2, 0, 4, 5, 6, 7, 8, 5, 10, 11};
    CHECK((upperBody(rig, 4, 7) == std::vector<int>{4, 5, 6, 7, 10, 11, 12}), "from the waist up: spine, neck, head and arms, not the face and not the legs");
    CHECK(upperBody(rig, -1, 7).empty() && upperBody({0, 0}, 1, -1).size() == 1, "a rig without a spine, or one that goes round: nothing hangs");
    CHECK(!armUp(1.f, 0.98f, 1.02f, false) && armUp(1.f, 0.95f, 1.3f, false) && armUp(1.f, 1.1f, 0.9f, true) && !armUp(1.f, 1.1f, 0.9f, false) && !armUp(1.f, 1.0f, 1.03f, true), "hanging hands aren't up; one that's up stays so until it's down");
    float q[4] = {0, 0, 0, 1};
    const float to[4] = {0, 0, -0.70710678f, -0.70710678f}, bad[4] = {9, 0, 0, 1};
    CHECK(turnTo(q, to, 0.5f) && std::fabs(q[2] - 0.3826834f) < 0.001f && std::fabs(q[3] - 0.9238795f) < 0.001f, "half of a quarter turn, the short way");
    CHECK(turnTo(q, to, 1.f) && std::fabs(q[2] - 0.70710678f) < 1e-5f, "all of it: the same as theirs");
    CHECK(!turnTo(q, bad, 1.f) && std::fabs(q[2] - 0.70710678f) < 1e-5f, "what isn't a turn (somebody being built anew) changes nothing");
}

// 2.0.0 beta 20: the hair salon and the tattoo parlor
static void studioSalonTests() {
    printf("== Solace Hair Salon and Tattoo Parlor: the chair, the views, the shelves\n");
    using namespace studio::salon;
    auto grid = [](const std::function<float(float, float)>& high) {
        std::vector<Cell> g;
        for (int i = 0; i < kSide * kSide; ++i) {
            Cell c;
            c.x = float(i % kSide - kHalf) * kStep, c.y = float(i / kSide - kHalf) * kStep, c.z = high(c.x, c.y), c.hit = c.z > 0;
            g.push_back(c);
        }
        return g;
    };
    const float kPi = 3.14159265f;
    auto chair = [](float x, float y) { return std::fabs(x) < 0.26f && y > -0.2f && y < 0.3f ? 0.52f : std::fabs(x) < 0.26f && y > -0.36f && y <= -0.2f ? 1.05f : std::fabs(x) < 0.36f && std::fabs(y) < 0.3f ? 0.72f : y > 0.4f && y < 0.6f && std::fabs(x) < 0.2f ? 0.2f : 0.f; };
    const Seat s = seatOf(grid(chair));
    CHECK(s.ok && std::fabs(s.z - 0.52f) < 0.001f && std::fabs(s.x) < 0.01f && s.y > 0 && std::fabs(s.facing) < 0.01f, "a chair with arms, a back and a footrest: its seat, facing away from the back (%.2f high, %.2f, %.2f)", s.z, s.y, s.facing);
    const Seat side = seatOf(grid([&](float x, float y) { return chair(y, -x); }));
    CHECK(side.ok && std::fabs(std::fabs(side.facing) - kPi / 2) < 0.02f && side.x < 0, "turned to the side: so is what it faces (%.2f)", side.facing);
    CHECK(!seatOf(grid([](float, float) { return 0.f; })).ok && !seatOf(grid([](float x, float) { return std::fabs(x) < 0.05f ? 0.5f : 0.f; })).ok && !seatOf({}).ok, "nothing there, or only a rail: no seat");
    const Stand at = standFor(s, 10, 20, 1.2f);
    const float c = std::cos(at.heading), k = std::sin(at.heading);
    CHECK(std::fabs(at.x + s.x * c - s.y * k - 10) < 1e-3f && std::fabs(at.y + s.x * k + s.y * c - 20) < 1e-3f && std::fabs(at.heading + s.facing - 1.2f) < 1e-4f, "the chair is put so that its seat is where you stand and faces your way");
    const Seat bed = tableOf(grid([](float x, float y) { return std::fabs(y) < 0.35f && std::fabs(x) < 9 ? 0.8f : 0.f; }));
    CHECK(bed.ok && std::fabs(bed.z - 0.8f) < 0.001f && std::fabs(bed.facing - kPi / 2) < 0.01f, "a table along x: that way it goes");
    const Frame up = frameOf({0, 0, 1}, {0, 0, 1.5f}, {-0.1f, 0, 1}, {0.1f, 0, 1});  // facing +y, their left at -x
    CHECK(up.ok && up.front.y > 0.99f && up.left.x < -0.99f && up.up.z > 0.99f, "a body standing: its front, left and up (%.1f %.1f)", up.front.y, up.left.x);
    CHECK(!frameOf({}, {}, {}, {}).ok, "no bones: none");
    CHECK(placeOf(util::joaat("tattooarmlwrltinn")) == "armlwrltinn" && placeOf(1).empty(), "a slot by its number");
    const View back = viewOf("backfull"), arm = viewOf("armlwrrtout"), chest = viewOf("chestctr");
    CHECK(std::fabs(back.side - 180) < 1 && arm.side < 0 && arm.from == 54187 && chest.side == 0, "the back from behind, the right forearm from the right, the chest from the front");
    const Shot shot = shotOf(back, {5, 5, 1}, {5, 5, 1.5f}, up, 0, 1.5f), front = shotOf(chest, {5, 5, 1}, {5, 5, 1.5f}, up, 0, 1.f);
    CHECK(shot.ok && shot.pos.y < 3.8f && front.ok && front.pos.y > 5.8f && !shotOf(back, {}, {}, up, 0, 1).ok, "and the camera is there");
    const Frame down = frameOf({0, 0, 1}, {0, 0.5f, 1}, {-0.1f, 0, 1}, {0.1f, 0, 1});  // on the front, head along +y
    const Shot over = shotOf(back, {5, 5, 1}, {5, 5.5f, 1}, down, 0, 1.5f);
    CHECK(down.ok && down.front.z < -0.9f && over.ok && over.pos.z > 2.0f, "lying on the front the back is seen from above (%.2f)", over.pos.z);
    CHECK(lying("backupr", "") && lying("leguprltbck", "") && !lying("armlwrltinn", "") && lying("", "Back") && !lying("", "Chest"), "for the back and the back of the legs you lie down");
    CHECK(colourOf("Platinum Blonde") && colourOf("Dark Brown") != colourOf("Jet Black") && !colourOf("Shaved"), "a tile by a color's name");

    std::map<uint32_t, uint32_t> keys;
    std::set<uint32_t> clothes;
    for (const bool male : {false, true}) for (const wardrobe::StudioItem& x : wardrobe::studioItems(male)) clothes.insert(x.id);
    bool one = true, all = true, named = true, apart = true;
    std::string counts;
    for (const bool ink : {false, true}) for (const bool male : {false, true}) {
        const auto pieces = wardrobe::salonPieces(ink, male);
        const Shelves v = shelvesOf(pieces, male, ink);
        std::set<uint32_t> ids, shown;
        for (const auto& p : pieces) ids.insert(p.id), named = named && !p.label.empty() && !p.list.empty();
        for (const Good& g : v.goods) {
            shown.insert(g.id);
            one = one && keys.emplace(g.key, g.id).first->second == g.id, apart = apart && !clothes.count(g.key) && g.key && g.abgr;
        }
        all = all && ids == shown && v.goods.size() == ids.size() && v.lists.stock.size() == ids.size();
        for (size_t i = 0; i < v.lists.sections.size(); ++i) { const auto& x = v.lists.sections[i]; named = named && x.name && *x.name && (x.parent == ~0u || x.parent < i) && x.tree == (male ? 1u : 2u); }
        std::set<uint32_t> sectionKeys;
        for (const auto& x : v.lists.sections) one = one && sectionKeys.insert(x.key).second;
        std::string tops;
        for (const auto& x : v.lists.sections) if (x.parent == ~0u) tops += std::string(tops.empty() ? "" : ", ") + x.name;
        counts += util::fmt("%s%s %s %zu in %zu", counts.empty() ? "" : "; ", male ? "Jason" : "Lucia", ink ? "tattoos" : "hair", ids.size(), v.lists.sections.size());
        printf("      %s %s: %s\n", male ? "Jason" : "Lucia", ink ? "tattoos" : "hair", tops.c_str());
        std::string why;
        studio::store::Tree t = studio::store::tree(v.lists, male ? 1 : 2, [](uint32_t) { return true; });
        all = all && t.pieces == ids.size() && !studio::store::lay(t, 0x10000).bytes.empty();
    }
    CHECK(all, "every piece of our Hair and Tattoos pages is on a shelf, once (%s)", counts.c_str());
    CHECK(one && apart, "each has a stand-in of its own, that's no piece of clothing's number");
    CHECK(named, "and every piece and section has a name");
}

static void studioTests() {
    studioSalonTests();
    studioArmTests();
    studioRoomTests();
    studioLedgerTests();
    studioPiecesTests();
    studioHookTests();
    studioStoreTests();
    printf("== Solace Clothing Studio: the row\n");
    if (!ui::isOpen()) key(VK_F3), frames(3);
    while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
    ui::refresh(), frames(2);
    CHECK(rowOf("Solace Clothing Studio") == rowOf("Wardrobe") + 1 && rowOf("Wardrobe") > 0, "it's on Home, under Wardrobe (%d, %d)", rowOf("Solace Clothing Studio"), rowOf("Wardrobe"));
    CHECK(goTo("Solace Clothing Studio"), "and can be chosen");
    capture("1b-home-studio");
    frames(4);
    CHECK(drawn("Solace Clothing Studio") && drawn("All "), "its whole name fits, with what it opens");
    g_toastsSeen = g_log.size();
    key(VK_RETURN), frames(3);
    CHECK(!studio::active() && !studio::holdsSaves() && ui::isOpen(), "a game it doesn't know: nothing starts, the menu stays");

    printf("== Solace Clothing Studio: a whole visit\n");
    using metaped::simLook;
    using metaped::simDefs;
    const uint32_t tank = 0xDD11CE7Bu, cutoffs = 0xB1D0F5B1u, jeans = 0xC0A6F1ECu, shades = 0x815E5587u, hat = 0x4DAFC1C6u, body = 0xF31883A7u;
    const uint32_t kTank = 0x3F50F104u, kShorts = 0x917311A8u, kPants = 0x1D4C528Au, kShades = 0xD49A5421u, kHat = 0x9925C067u, kHead = 0x378AD10Cu, kUpper = 0x3817131Du;
    const auto catWas = g_fakeCat;
    for (const auto& x : std::vector<std::pair<uint32_t, uint32_t>>{{tank, kTank}, {cutoffs, kShorts}, {jeans, kPants}, {shades, kShades}, {hat, kHat}, {0xD0000001u, kHead}, {0xD0000003u, kUpper}}) g_fakeCat[x.first] = x.second;
    g_fakeGame = g_fakeMe = g_crowd = true, g_fakeLock = false, g_waitAdvances = true;
    g_playerNow = 0x1234, g_luciaIn = true, g_leadHash = 0xD058819Fu, g_leadModel = 0x6B13B6B43F959856ull;
    metaped::simOn = true;
    const auto onTimeWas = g_onTime;
    simVhExports()["holdGameSaves"] = reinterpret_cast<FARPROC>(+[](uint32_t ms) -> uint32_t { g_heldUntil = g_simTime + ms / 1000.0; return g_saveWaits; });
    simVhExports()["autosaveRunning"] = reinterpret_cast<FARPROC>(&fakeSaveRunning);
    failsafe::testReset();
    studio::Sim& sim = studio::sim;

    const uint64_t root = 0xBB00000000000001ull, hers = root + 4;
    uint64_t nextId = 0;
    int refuseTake = 0, asks = 0, takes = 0, mostExtra = 0;
    double backAt = 0;    // when you're back, and what was still in the wardrobe then
    int extraAtBack = 0;
    double saveGap = 0;   // the longest the saves weren't held while something of a visit was in the wardrobe
    std::vector<InvItem> atStart;
    int way = 1;          // the wardrobe screen; 0: our store on the store page
    auto bodyOn = [&](const std::vector<uint32_t>& v) { simLook.clear(), simDefs.clear(); for (uint32_t i : v) simLook.push_back(g_fakeCat[i]), simDefs.push_back(i); };
    auto isOn = [&](uint32_t it) { return std::find(simDefs.begin(), simDefs.end(), uint64_t(it)) != simDefs.end(); };
    auto wornMark = [&](uint32_t it) { for (const InvItem& x : g_inventory) if (x.item == it && x.parent == hers && x.worn) return true; return false; };
    auto extra = [&] { return int(g_inventory.size()) - int(atStart.size()); };
    auto start = [&] {
        g_inventory = {{root, 0, 0x11111111u, false}, {root + 1, root, 0x4F31C2D3u, false}, {root + 2, root, 0x4F31C2D3u, false}, {root + 3, root + 1, 0x350BCC77u, false}, {hers, root + 2, 0x350BCC77u, false},
                       {root + 10, root + 3, 0x28B9713Fu, true}, {root + 11, hers, body, true}, {root + 20, hers, tank, true}, {root + 21, hers, cutoffs, true}};
        atStart = g_inventory, nextId = root + 1000, refuseTake = asks = takes = mostExtra = 0, saveGap = 0;
        bodyOn({0xD0000001u, 0xD0000003u, tank, cutoffs});
        g_fakeHeld.clear();
        sim = studio::Sim{};
        sim.on = true;
        sim.sections = sectionsFile();
        studio::testWay(way);
        sim.shelves = {{tank, 0x12510F45u}, {jeans}, {shades, hat}, {cutoffs}};
        sim.add = [&](uint32_t item) { ++asks; g_inventory.push_back({nextId++, hers, item, false}); return 0; };
        sim.take = [&](uint32_t, uint64_t g) {
            ++takes;
            if (refuseTake) return 1;
            g_inventory.erase(std::remove_if(g_inventory.begin(), g_inventory.end(), [g](const InvItem& x) { return x.id == g; }), g_inventory.end());
            return 0;
        };
        studio::testReset();
        DeleteFileW((util::dataDir() + L"studio_taken_out.txt").c_str());  // a copy of the game nothing was tried in yet
    };
    std::vector<std::pair<double, std::function<void()>>> plan;  // seconds after the screen opened: what the player does there
    bool menuStopped = false;  // the menu's script is gone
    g_onTime = [&] {
        static bool in = false;
        if (in) return;
        struct In { bool& i; In(bool& x) : i(x) { i = true; } ~In() { i = false; } } inNow(in);  // (what the player does there may break off)
        if (!menuStopped) studio::tick(g_simTime);
        failsafe::tick(g_simTime);
        mostExtra = std::max(mostExtra, extra());
        if (extra() > 0 && g_simTime > g_heldUntil) saveGap = std::max(saveGap, g_simTime - g_heldUntil);
        for (auto& p : plan)
            if (p.second && studio::screenShown() && g_simTime > sim.openedAt + p.first) { const auto f = p.second; p.second = nullptr; f(); }
    };
    // in the game's screen: PIECE on in place of OFF. One that isn't owned is booked by our answer to the game, as studio_shelves.cpp does
    auto putOn = [&](uint32_t piece, uint32_t off) {
        bool has = false;
        for (InvItem& x : g_inventory) if (x.parent == hers && x.item == piece) has = true;
        if (!has) sim.booked.push_back(piece), sim.add(piece);
        for (InvItem& x : g_inventory) if (x.parent == hers) x.worn = x.item == piece ? true : x.item == off ? false : x.worn;
        for (size_t i = simDefs.size(); i-- > 0;) if (simDefs[i] == off) simDefs.erase(simDefs.begin() + i), simLook.erase(simLook.begin() + i);
        if (!isOn(piece)) simDefs.push_back(piece), simLook.push_back(g_fakeCat[piece]);
    };
    const char* rowName = "Solace Clothing Studio";
    bool pickAll = false;  // the row turned to All before Enter
    auto visit = [&](std::vector<std::pair<double, std::function<void()>>> what) {
        plan = std::move(what);
        for (int i = 0; i < 90; ++i) g_simTime += 1 / 30.0, g_onTime();
        if (!ui::isOpen()) key(VK_F3), frames(3);
        while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
        ui::refresh(), frames(2);
        goTo(rowName);
        for (int i = 0; i < 15; ++i) g_simTime += 1 / 30.0, g_onTime();
        if (std::exchange(pickAll, false)) studio::testWay(0);
        key(VK_RETURN), frames(1);
        const bool closed = !ui::isOpen();
        jobs::runPosted();
        backAt = g_simTime, extraAtBack = extra();
        for (int i = 0; i < 900; ++i) g_simTime += 1 / 30.0, g_onTime();
        return closed;
    };
    // on the store page: the game books what's picked itself, and nobody tells us
    auto buy = [&](uint32_t piece, uint32_t off) {
        if (std::none_of(g_inventory.begin(), g_inventory.end(), [&](const InvItem& x) { return x.parent == hers && x.item == piece; })) g_inventory.push_back({nextId++, hers, piece, false});
        for (InvItem& x : g_inventory) if (x.parent == hers) x.worn = x.item == piece ? true : x.item == off ? false : x.worn;
        for (size_t i = simDefs.size(); i-- > 0;) if (simDefs[i] == off) simDefs.erase(simDefs.begin() + long(i)), simLook.erase(simLook.begin() + long(i));
        if (!isOn(piece)) simDefs.push_back(piece), simLook.push_back(g_fakeCat[piece]);
    };
    const std::wstring file = util::dataDir() + L"studio_visit.txt";
    auto asBefore = [&] {
        if (g_inventory.size() != atStart.size()) return false;
        for (size_t i = 0; i < atStart.size(); ++i)
            if (g_inventory[i].id != atStart[i].id || g_inventory[i].worn != atStart[i].worn) return false;
        return true;
    };
    auto logged = [&](const char* what, size_t from) { return std::any_of(g_log.begin() + long(from), g_log.end(), [&](const std::string& l) { return l.find(what) != std::string::npos; }); };

    way = 0, start();
    bool stockedThen = false;
    size_t at = g_log.size();
    CHECK(visit({{1.0, [&] { stockedThen = sim.stocked; }}, {1.5, [&] { buy(jeans, cutoffs); }}, {2.5, [&] { buy(shades, 0); }}, {3.0, [&] { buy(hat, shades); }}}) && sim.opens == 1 && stockedThen && !sim.stocked && !sim.hooks,
          "our store: the page opens once with it in the game's catalogue, and it's out again after");
    CHECK(asBefore() && !studio::holdsSaves() && !studio::active() && saveGap == 0 && !sim.away, "what was bought there for nothing is out of the wardrobe again, the saves were held all the while (%.2f s not)", saveGap);
    CHECK(isOn(jeans) && isOn(hat) && isOn(tank) && !isOn(cutoffs) && !isOn(shades), "what was picked last is still on her");
    CHECK(logged("picked: C0A6F1EC", at) && logged("the test piece is out again", at) && logged("the wardrobe is as it was", at), "and it's all in the log");
    start(), sim.drops = 2;
    g_toastsSeen = g_log.size(), at = g_log.size();
    CHECK(visit({}) && sim.opens == 3 && !sim.stocked && !sim.hooks && asBefore() && !studio::holdsSaves() && logged("it opens the old way now", at) && !ui::isOpen(), "the page doesn't come: tried twice, nothing left behind, and the old way opens by itself (%d)", sim.opens);
    // Nate, 28 Dec, beta 15: "stuck on solace clothing studio one more try screen": it never had a turn
    start(), sim.turnless = true, at = g_log.size();
    // and Hanna, 29 Dec, beta 24: "the studios down load", "dont": something always opens
    double asked = g_simTime, oldAt = 0;
    visit({{0.0, [&] { if (!oldAt) oldAt = g_simTime; }}, {1.5, [&] { putOn(jeans, cutoffs); }}});
    CHECK(sim.opens == 2 && oldAt > 0 && oldAt - asked < 17 && isOn(jeans) && isOn(tank) && !sim.stocked && !sim.hooks && asBefore() && !studio::holdsSaves() && !studio::active() && logged("never got to its store menu", at) && !logged("One more try", at) && !ui::isOpen(),
          "it never gets a turn: given up once, and the old way opens by itself and dresses her (%d opened, up %.1f s after the menu)", sim.opens, oldAt - asked);
    CHECK(backAt > 0 && logged("our store", at) && logged("the old way opens in its place", at), "it's all in the log");
    start(), at = g_log.size();
    CHECK(visit({{1.5, [&] { buy(jeans, cutoffs); }}}) && logged("opened from the menu, our store", at) && sim.opens == 1, "the row still opens the store the next time");
    start(), sim.turnless = true, sim.drops = 99, at = g_log.size();
    visit({});
    CHECK(sim.opens >= 2 && ui::isOpen() && asBefore() && !studio::holdsSaves() && !studio::active() && !sim.stocked && !sim.hooks && logged("this menu's own page opens in its place", at), "that doesn't come either: this menu is open again, and nothing of a visit is left (%d)", sim.opens);
    start(), at = g_log.size();
    CHECK(visit({{1.5, [&] { buy(jeans, cutoffs); }}}) && sim.opens == 1 && isOn(jeans) && asBefore(), "and it opens the next time");
    // Nathan, 28 Dec, beta 17: "whats causing nate to crash": the page broke off in the game's script. Never asked again, and the old way opens instead
    {
        const std::wstring asked = util::dataDir() + L"studio_opening.txt";
        const auto clean = [&] { return !sim.stocked && !sim.hooks && !sim.away && asBefore() && !studio::holdsSaves() && !studio::active() && isOn(tank) && isOn(cutoffs); };
        CHECK(!util::fileExists(asked), "a visit that went well leaves no note that the store was asked for");
        start(), sim.breaks = true, at = g_log.size();
        visit({});
        CHECK(sim.opens == 1 && clean() && logged("the picture is given back", at) && logged("it opens The old way now", at) && !logged("One more try", at) && util::fileExists(asked),
              "the store menu breaks off: asked for once, everything as before, the saves let go, and it says what the row does now");
        at = g_log.size();
        CHECK(visit({{1.5, [&] { putOn(jeans, cutoffs); }}}) && sim.opens == 2 && isOn(jeans) && asBefore() && logged("opened from the menu, the wardrobe screen", at), "the same row pressed again: the old way, and it dresses her");
        pickAll = true, at = g_log.size();
        visit({});
        CHECK(sim.opens == 2 && !logged("the visit is over", at) && logged("broke off earlier", at), "All picked in the same game: not opened, and why");
        start(), at = g_log.size();  // the game was started again
        CHECK(visit({{1.5, [&] { putOn(jeans, cutoffs); }}}) && logged("The old way is chosen on the row", at) && logged("opened from the menu, the wardrobe screen", at) && util::fileExists(asked), "after a start of the game the row still opens the old way");
        start(), pickAll = true, at = g_log.size();
        CHECK(visit({{1.5, [&] { buy(jeans, cutoffs); }}}) && sim.opens == 1 && logged("opened from the menu, our store", at) && isOn(jeans) && !util::fileExists(asked), "All picked on it again: the store, and when that comes up all is forgotten");
        start(), at = g_log.size();
        CHECK(visit({}) && logged("our store", at), "so the next time it's the store from the start");
    }
    // Nate, 28 Dec, beta 16: both our scripts were stopped in the middle of a visit. Whatever breaks off, the visit is ended
    {
        const auto oops = [] { throw std::runtime_error("made up by the test"); };
        const auto fine = [&] { return !sim.stocked && !sim.hooks && !sim.away && asBefore() && !studio::holdsSaves() && !studio::active() && saveGap == 0 && !util::fileExists(file) && isOn(tank); };
        start(), at = g_log.size();
        visit({{1.0, [&] { buy(jeans, cutoffs); }}, {2.0, oops}});
        CHECK(fine() && sim.opens == 1 && backAt >= sim.openedAt + sim.openFor && logged("the visit broke off: a C++ error: made up by the test", at) && logged("waiting until it's closed", at) && logged("the visit is over", at),
              "the visit itself breaks off while the store is open: it waits until it's closed, then all is put back and the saves are let go");
        start(), at = g_log.size();
        visit({{2.0, [&] { sim.tickBreaks = [&] { sim.tickBreaks = nullptr; oops(); }; }}});
        CHECK(fine() && logged("the menu's part broke off", at) && logged("the visit is over", at), "the menu's part of it breaks off once: the same");
        start(), at = g_log.size();
        const auto openFirst = g_onTime;
        g_onTime = [&, openFirst] { if (sim.movedAt > 0 && g_simTime > sim.movedAt + 1.0 && !sim.opens) g_onTime = openFirst, oops(); openFirst(); };
        visit({});
        g_onTime = openFirst;
        CHECK(fine() && sim.opens == 0 && isOn(cutoffs) && logged("the visit broke off", at), "before the store opens: the same");
        start(), at = g_log.size();
        double from = 0;
        visit({{1.0, [&] { buy(jeans, cutoffs); }}, {1.5, [&] { from = g_simTime; }}, {2.0, [&] {
            g_onTime = [&, openFirst] { if (g_simTime > sim.openedAt + sim.openFor + 0.2) g_onTime = openFirst, oops(); openFirst(); };
        }}});
        g_onTime = openFirst;
        CHECK(from > 0 && fine() && logged("putting everything back broke off", at) && logged("the visit is over", at), "while everything is put back: the rest is put back all the same");
        start(), at = g_log.size();  // and when it does each time: at least everybody's place, the marks and the saves
        int broken = 0;
        visit({{1.0, [&] { buy(jeans, cutoffs); }}, {2.0, [&] {
            g_onTime = [&, openFirst] { if (g_simTime > sim.openedAt + sim.openFor + 0.2 + broken * 0.2 && broken < 2) ++broken, oops(); openFirst(); };
        }}});
        g_onTime = openFirst;
        CHECK(broken == 2 && !sim.stocked && !sim.away && asBefore() && !studio::holdsSaves() && !studio::active() && logged("the visit is over", at), "and when that breaks off twice: your place, the marks and the saves are");
        start(), sim.openFor = 20, at = g_log.size();
        visit({{2.0, [&] { menuStopped = true; }}});
        const bool over = !sim.stocked && !sim.away && asBefore() && !studio::active() && !studio::holdsSaves();
        menuStopped = false, sim.openFor = 5;
        CHECK(over && logged("the menu itself has stopped", at) && logged("the visit is over", at), "the menu's script is gone: the visit ends itself, and the wardrobe is put right without it");
        start(), at = g_log.size();
        CHECK(visit({{1.5, [&] { buy(jeans, cutoffs); }}}) && sim.opens == 1 && isOn(jeans) && fine() && !logged("broke off", at), "and the next visit goes as ever");
    }
    // 2.0.0 beta 24 (Nate, 29 Dec: "need to be the same as the other mod"): right where you stand nothing is hidden and nothing waited for, and the test
    // piece is asked for once for a copy of the game
    {
        const std::wstring proof = util::dataDir() + L"studio_taken_out.txt";
        const auto steady = g_onTime;
        float darkest = 0;
        double pressed = 0, openAfter = -1, backAfter = -1;
        g_onTime = [&, steady] {
            steady();
            darkest = std::max(darkest, g_fullRect);
            if (pressed == 0 && studio::active()) pressed = g_simTime;
            if (openAfter < 0 && studio::screenShown()) openAfter = g_simTime - pressed;
            if (sim.openedAt > 0 && g_simTime > sim.openedAt + sim.openFor && backAfter < 0 && !studio::active()) backAfter = g_simTime - sim.openedAt - sim.openFor;
        };
        const auto go = [&](bool here) { start(), g_fullRect = 0, sim.still = here, darkest = 0, openAfter = backAfter = -1, at = g_log.size(), pressed = 0; };
        go(true);
        CHECK(visit({{1.5, [&] { buy(jeans, cutoffs); }}}) && isOn(jeans) && asBefore() && saveGap == 0 && darkest == 0 && logged("the test piece is out again", at) && util::fileExists(proof),
              "where you stand: it never goes dark, the pick is on, and the test piece is written down (%.2f)", darkest);
        const double first = openAfter;
        studio::testReset(), sim.still = true, sim.openedAt = -1, sim.opens = 0, asks = 0, darkest = 0, openAfter = backAfter = -1, at = g_log.size(), pressed = 0;  // the game was started again
        CHECK(visit({{1.5, [&] { buy(hat, 0); }}}) && isOn(hat) && isOn(jeans) && asBefore() && saveGap == 0 && darkest == 0 && asks == 0 && !logged("a test piece", at), "after a new start of the game: no test piece any more (%d booked)", asks);
        CHECK(openAfter > 0 && openAfter < first && openAfter < 1.3, "so the store is up as soon as the game has it: %.2f s, %.2f with the test piece (1.0 of it is the game's)", openAfter, first);
        CHECK(backAfter >= 0 && backAfter < 1.2 && !sim.away, "and you're yourself again at once after it (%.2f s)", backAfter);
        start(), util::writeFile(proof, util::fmt("%llu 3\n", (unsigned long long)getGameVersion())), sim.still = true, refuseTake = 1, at = g_log.size();
        visit({{1.5, [&] { buy(jeans, cutoffs); }}});
        CHECK(asks == 0 && logged("NOT as it was", at) && studio::holdsSaves() && !util::fileExists(proof), "one time it can't be taken out: the saves stay held, and the next visit begins with a test piece again");
        go(false);
        CHECK(visit({{1.5, [&] { buy(jeans, cutoffs); }}}) && isOn(jeans) && darkest > 0.9f, "a few steps aside or off to a room: dark meanwhile, as before");
        g_onTime = steady;
    }
    double pressAt = 0;  // Back at that time after the room was moved to
    const auto tickOnly = g_onTime;
    g_onTime = [&, tickOnly] { sim.back = pressAt > 0 && sim.movedAt > 0 && g_simTime > sim.movedAt + pressAt && g_simTime < sim.movedAt + pressAt + 0.2; tickOnly(); };
    start(), sim.turnless = true, pressAt = 2, at = g_log.size();
    visit({});
    CHECK(sim.opens == 1 && backAt - sim.movedAt < 8 && asBefore() && !studio::holdsSaves() && !studio::active() && isOn(cutoffs) && logged("you left before it opened", at), "Back in the dark leaves at once, everything as before (%.1f s after the move)", backAt - sim.movedAt);
    start(), sim.loadsFor = 12, pressAt = 2, at = g_log.size();
    visit({});
    CHECK(sim.opens == 0 && backAt - sim.movedAt < 5 && asBefore() && !studio::holdsSaves() && logged("you left before it opened", at), "and while the room still loads (%.1f s)", backAt - sim.movedAt);
    start(), pressAt = 3.5, at = g_log.size();
    CHECK(visit({{1.0, [&] { pressAt = 0; }}, {2.0, [&] { buy(jeans, cutoffs); }}}) && isOn(jeans) && !logged("you left before", at), "in the store itself Back is the game's own");
    g_onTime = tickOnly;
    way = 1, start();
    at = g_log.size();
    CHECK(visit({{1.5, [&] { putOn(jeans, cutoffs); }}, {2.5, [&] { putOn(hat, 0); }}}) && sim.opens == 1, "Enter: the menu closes and the game's screen opens once");
    CHECK(asks >= 3 && mostExtra >= 2, "pieces were booked for it (%d, %d at once)", asks, mostExtra);
    CHECK(asBefore(), "after it the wardrobe is what it was, record by record, with the same marks");
    CHECK(isOn(jeans) && isOn(hat) && isOn(tank) && !isOn(cutoffs), "what was picked is still on her");
    CHECK(saveGap == 0, "the game's saves were held all the while (%.2f s not)", saveGap);
    CHECK(!studio::holdsSaves() && !studio::active() && !util::fileExists(file) && !sim.hooks && !sim.away, "and are let go once it's checked; the game's answers and place are back");
    CHECK(logged("the test piece is out again", at) && logged("the wardrobe is as it was", at), "each step is in the log");
    CHECK(!sim.filling && std::is_sorted(sim.offered.begin(), sim.offered.end()) && std::binary_search(sim.offered.begin(), sim.offered.end(), hat) &&
              !std::binary_search(sim.offered.begin(), sim.offered.end(), tank), "on offer: what isn't hers");

    start();  // Nate, 27 Dec: looking at a piece is no pick, and leaving takes no longer for all that was booked
    const uint32_t onesie = 0xAD37E894u, own = 0xE1E1E1E1u;
    g_fakeCat[onesie] = 0x98647411u, g_fakeCat[own] = util::joaat("watches");
    bodyOn({0xD0000001u, 0xD0000003u, tank, cutoffs, own});
    sim.shelves = {{tank}, {onesie}, {hat}, {0x465039C2u}, {jeans}, {shades}};
    at = g_log.size();
    auto recOf = [&](uint32_t it) { for (const InvItem& x : g_inventory) if (x.parent == hers && x.item == it) return x.id; return uint64_t(0); };
    visit({{1.5, [&] { putOn(onesie, tank), putOn(onesie, cutoffs), sim.puts.push_back({{recOf(onesie), 0}, true, false, false}); }},
           {3.0, [&] { putOn(hat, 0), sim.puts.push_back({{recOf(hat), 0}, true, true, false}); }}});
    CHECK(isOn(hat) && isOn(tank) && isOn(cutoffs) && isOn(own) && !isOn(onesie) && asBefore(), "a onesie looked at, a hat picked: everything else she came in with is on, the onesie isn't");
    CHECK(logged("was only looked at", at) && extraAtBack >= 4 && !studio::holdsSaves(), "she's back before the %d pieces are put away, and then the game may save", extraAtBack);

    start();
    bodyOn({0xD0000001u, 0xD0000003u, tank, cutoffs});
    visit({});
    CHECK(asBefore() && isOn(tank) && isOn(cutoffs), "nothing picked: nothing changes");

    start();
    g_inventory.push_back({root + 22, hers, jeans, false}), atStart = g_inventory;
    visit({{1.5, [&] { putOn(jeans, cutoffs); }}});
    CHECK(g_inventory.size() == atStart.size() && wornMark(jeans) && !wornMark(cutoffs) && isOn(jeans), "only their own clothes changed: that stays, as at home");

    start();
    g_leadHash = 0xD058819Fu;
    g_fakeHeld[g_leadHash] = 0x777;
    visit({{1.5, [&] { putOn(hat, 0); g_fakeHeld[g_leadHash] = 0x888; }}});
    CHECK(g_fakeHeld[g_leadHash] == 0x777 && asBefore(), "an outfit the game made for them with it is let go, theirs is back");

    start();
    sim.drops = 1;
    visit({});
    CHECK(sim.opens == 2 && asBefore(), "the game drops the first try: one more, then open");
    start();
    sim.drops = 9;
    at = g_log.size();
    visit({});
    CHECK(sim.opens == 2 && asBefore() && !studio::holdsSaves() && logged("the game didn't open its wardrobe", at), "it never opens: everything is put back and it says so");
    start();
    sim.room = false;
    visit({});
    CHECK(sim.opens == 0 && !studio::holdsSaves() && asBefore(), "no room anywhere: it doesn't open, and what was booked meanwhile is out again (%d)", asks);
    start();
    sim.takesOver = false;
    at = g_log.size();
    visit({});
    CHECK(sim.opens == 0 && asks == 0 && sim.movedAt == 0 && !studio::holdsSaves() && asBefore() && logged("SomeMod.asi is in the way", at),
          "another mod in the way: found before you're moved and before anything is booked, and it's named");
    start();
    sim.loadsFor = 4.0;
    visit({});
    CHECK(sim.opens == 1 && sim.openedAt - sim.movedAt < 4.3 && asBefore(), "the shelves are filled while the room loads: open %.1f s after the move, %.1f of them the room's", sim.openedAt - sim.movedAt, sim.loadsFor);
    CHECK(sim.warmed > 0, "and the room is asked for while the row is chosen");
    start();
    visit({{1.5, [&] { g_inventory.push_back({nextId++, hers, 0x77777777u, true}); }}});
    CHECK(asBefore(), "a piece another mod's shelf put on: out again with the rest");
    start();
    sim.holdsFloor = false;
    visit({});
    CHECK(sim.opens == 0 && asBefore() && !sim.away, "no floor there: back, and nothing left");

    start();  // no place for some of them
    {
        const auto add = sim.add;
        int n = 0;
        sim.add = [&, add](uint32_t item) { return ++n <= 2 ? 1 : add(item); };
        visit({{1.5, [&] { putOn(hat, 0); }}});
        CHECK(sim.opens == 1 && asBefore() && isOn(hat), "the first pieces have no place in the wardrobe: the next one is tried, and it opens");
        start();
        sim.add = [](uint32_t) { return 1; };
        at = g_log.size();
        visit({});
        CHECK(sim.opens == 0 && asBefore() && !studio::holdsSaves() && logged("the game doesn't take the pieces", at), "none has: it doesn't open, and says so");
    }
    start();  // the game doesn't let go of a piece
    refuseTake = 1;
    at = g_log.size();
    visit({});
    CHECK(sim.opens == 0 && asks == 1 && extra() == 1, "a piece that can't be taken out again: found with the first one, before anything opens (%d booked)", asks);
    CHECK(studio::holdsSaves() && !studio::active() && saveGap == 0 && util::fileExists(file) && logged("NOT as it was", at), "the saves stay held");
    key(VK_F3), frames(2);
    visit({});
    CHECK(sim.opens == 0 && asks == 1, "and it doesn't open again");
    g_inventory = atStart;  // the last save loaded
    for (int i = 0; i < 600; ++i) g_simTime += 1 / 30.0, g_onTime();
    CHECK(!studio::holdsSaves() && !util::fileExists(file), "a save from before it is loaded: held no longer");

    start();  // another save loaded in the middle of a visit
    visit({{2.0, [&] {
        for (InvItem& x : g_inventory) x.id += 0x100000, x.parent += x.parent ? 0x100000 : 0;
        for (InvItem& x : g_inventory) if (x.item == tank || x.item == cutoffs) x.item ^= 0x1111;
    }}});
    CHECK(takes <= 1 + 3 && !studio::holdsSaves(), "another save's wardrobe isn't touched");

    start();  // the plugin reloaded in the middle of a visit: what it wrote down is taken out by the next one
    visit({});
    {
        studio::Ledger l;
        std::vector<studio::Rec> had;
        for (const InvItem& x : g_inventory) if (x.parent == hers) { studio::Rec r; r.item = x.item, r.worn = x.worn, r.g[0] = x.id; had.push_back(r); }
        l.begin(0, had);
        l.booked(hat);
        g_inventory.push_back({nextId++, hers, hat, true});
        studio::Rec r;
        r.item = hat, r.worn = true, r.g[0] = nextId - 1;
        had.push_back(r);
        l.seen(had);
        util::writeFile(file, l.text(util::gameSessionId().empty() ? "-" : util::gameSessionId()));
        studio::testReset();
        for (int i = 0; i < 900; ++i) { g_simTime += 1 / 30.0, g_onTime(); jobs::runPosted(); }
        CHECK(asBefore() && !util::fileExists(file), "a visit cut short: the next start of the menu takes the rest out");
    }

    start();  // 27 Dec, Nate: "we need all clothing in the game including npcs", "found clothing as well"
    {
        const uint32_t npc = 0x0FFFFFF1u, npc2 = 0x0FFFFFF2u, his = 0x0FFFFFF3u;
        g_fakeCat[npc] = g_fakeCat[jeans], g_fakeCat[npc2] = g_fakeCat[hat];
        sim.pieces = {{npc, jeans, 2, 0, 0, 0, 0}, {npc2, hat, 2, 0, 0, 0, 0}, {his, hat, 1, 0, 0, 0, 0}};
        sim.piecesReadIn = 3.0;
        sim.shelves.push_back({npc, npc2, 0x0FFFFFF9u});  // 28 Dec: another mod lists them on a shelf of its own
        const auto shelvesWere = sim.shelves;
        std::vector<std::vector<uint32_t>> during;
        at = g_log.size();
        visit({{1.0, [&] { during = sim.shelves; }}, {1.5, [&] { putOn(npc, cutoffs); }}});
        auto offered = [&](uint32_t it) { return std::binary_search(sim.offered.begin(), sim.offered.end(), it); };
        size_t missing = 0, foundOnes = 0;
        for (const auto& it : wardrobe::studioItems(false)) {
            bool there = false;
            for (const auto& s2 : during) there = there || std::find(s2.begin(), s2.end(), it.id) != s2.end();
            missing += !there || (!offered(it.id) && it.id != tank && it.id != cutoffs), foundOnes += it.found;
        }
        CHECK(sim.piecesAsked && offered(npc) && offered(npc2) && !offered(his), "all: what no shop has is on offer, for her only what's hers");
        CHECK(!missing && foundOnes > 100, "and every piece of the game's own lists, the %zu found and never sold ones too (%zu missing)", foundOnes, missing);
        CHECK(during.size() == 5 && std::count(during[1].begin(), during[1].end(), npc) == 1 && std::count(during[2].begin(), during[2].end(), npc2) == 1 && during[4] == shelvesWere[4],
              "next to the shop piece it's most like, also when another mod has it on a shelf of its own, and that one is left alone");
        CHECK(isOn(npc) && !isOn(cutoffs) && isOn(tank) && asBefore() && sim.shelves == shelvesWere && !studio::holdsSaves(), "one put on stays on her, and the wardrobe and the shelves are as they were");
        CHECK(!logged("only the shops' clothes", at), "they were waited for while they were being read");
        for (int i = 0; i < 5; ++i) g_simTime += 1 / 30.0, g_onTime();
        ui::refresh(), frames(2);
        start();
        sim.pieces.clear();
        at = g_log.size();
        visit({{1.5, [&] { putOn(hat, 0); }}});
        CHECK(sim.opens == 1 && isOn(hat) && asBefore() && logged("only the shops' clothes", at), "they can't be read: it opens with the shops' clothes, and says so");
        studio::sim.pieces = {};
        std::string none;
        studio::piecesIn(false, &none);
        g_fakeCat.erase(npc), g_fakeCat.erase(npc2);
    }

    start();
    CHECK(wardrobe::studioBookable(jeans) && !wardrobe::studioBookable(0x4E50A4A8u) && !wardrobe::studioBookable(body), "what the wardrobe has no place for isn't on offer");
    {
        const auto men = wardrobe::studioItems(true), women = wardrobe::studioItems(false);
        printf("        the shops' clothes: %zu for Jason, %zu for Lucia\n", men.size(), women.size());
        CHECK(men.size() > 1500 && women.size() > 1500, "both leads have the shops' clothes");
    }

    // 27 Dec, Nate: "find a way i can open the studio as our 3rd option player", "the ped customization to be separate to the story characters
    // customization", "i just want to be able to switch to jason or lucia and not have to respwn them. they show the last edits made when i was them"
    printf("== Solace Clothing Studio: as a ped of your own\n");
    {
        using metaped::simBodies;
        const uint64_t kL = 0x1234, kJ = 0x1235, kJasonModel = 0xFBF1DAE41545B75Dull;
        uint64_t kHim = 0, kHer = 0;
        for (const models::Model& m : models::list(models::PEDS)) {
            const char b = game::leadOfModel(m.key) >= 0 ? 0 : wearlook::grownBody(m.key);
            if (b == 'm' && !kHim) kHim = m.key;
            if (b == 'f' && !kHer) kHer = m.key;
        }
        const auto menWas = g_men;
        g_men = {kHim, kJasonModel};
        const uint32_t lEdit = 0xE1E1E1E2u, pHead = 0xD7000001u, pTop = 0xD7000002u, pShoes = 0xD7000003u, pWatch = 0xD7000004u, jHead = 0xD7000005u, jTop = 0xD7000006u, kTops = 0x3F50F104u;
        for (const auto& x : std::vector<std::pair<uint32_t, uint32_t>>{{lEdit, util::joaat("watches")}, {pHead, kHead}, {pTop, kUpper}, {pShoes, util::joaat("shoes")}, {pWatch, util::joaat("watches")}, {jHead, kHead}, {jTop, kTops}}) g_fakeCat[x.first] = x.second;
        auto dress = [&](uint64_t p, const std::vector<uint32_t>& v) { metaped::SimBody b; for (uint32_t i : v) b.cats.push_back(g_fakeCat[i]), b.defs.push_back(i); simBodies[p] = b; };
        auto on = [&](uint64_t p, uint32_t it) { const auto& d = simBodies[p].defs; return std::find(d.begin(), d.end(), uint64_t(it)) != d.end(); };
        auto items = [&](uint64_t p) { std::vector<uint64_t> d = simBodies[p].defs; std::sort(d.begin(), d.end()); return d; };
        const uint64_t his = root + 3;
        auto who = [&] { return game::modelOf(game::me()); };
        // both leads in the world with an edit or two each; the wardrobes know only part of what they have on
        auto world = [&](bool jasonIn) {
            start();
            game::testLentReset();
            g_otherHash = 0x072B3FF4u, g_otherModel = kJasonModel, g_otherIn = jasonIn, g_otherSpawns = 0, g_unseen.clear(), g_peds.clear(), g_playerNow = kL, g_luciaIn = true;
            g_inventory.push_back({root + 30, his, hat, true}), g_inventory.push_back({root + 31, his, shades, false});
            atStart = g_inventory;
            dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, lEdit}), dress(kJ, {jHead, jTop, hat});
            g_where[kL] = {100, 200, 30, 0}, g_where[kJ] = {900, 50, 10, 0};
            sim.shelves = {{tank, 0x12510F45u}, {jeans}, {shades, hat}, {cutoffs}};
            sim.add = [&](uint32_t item) { ++asks; g_inventory.push_back({nextId++, g_playerNow == kJ ? his : hers, item, false}); return 0; };
            // the copies of people the game's script keeps: an old one that's gone, and the screen's own (0x7777) while there is one
            sim.copies = [] {
                std::vector<Ped> v(2);
                v[0].a = 0x6666, v[1].a = 0x7777;
                return v;
            };
        };
        auto become = [&](uint64_t model, const std::vector<uint32_t>& has) {  // the game hands you a ped of theirs
            const bool ok = game::setPlayerModel(model);
            dress(g_playerNow, has);
            for (int i = 0; i < 30; ++i) g_simTime += 1 / 30.0, game::transformTick(g_simTime);
            return ok ? g_playerNow : 0;
        };
        // What the stand-in got wrong until beta 10: it dressed the lead. The game's screen hides whoever opened it, sets down a copy of them
        // and dresses that; whoever opened it is dressed by the marks only after it's closed, and shown again by the game.
        const uint64_t kCopy = 0x7777;
        bool copyIn = false, reshow = false, farCopy = false;
        int copySeen = 0, leadSeenFor = 0, copiesMade = 0;
        std::vector<uint32_t> toDress;
        auto screenIs = [&] {
            const bool open = sim.openedAt >= 0 && g_simTime >= sim.openedAt && g_simTime < sim.openedAt + sim.openFor;
            if (open && !copyIn) {
                copyIn = true, ++copiesMade, toDress.clear();
                g_peds[kCopy] = g_playerNow == kL ? g_leadModel : g_otherModel, simBodies[kCopy] = simBodies[g_playerNow], g_where[kCopy] = g_where[g_playerNow];
                if (farCopy) g_where[kCopy].x += 5000.f;
                g_unseen.erase(kCopy), g_unseen.insert(g_playerNow);
            } else if (!open && copyIn) {
                copyIn = false, g_peds.erase(kCopy), simBodies.erase(kCopy), g_unseen.erase(g_playerNow);
                for (uint32_t it : toDress) if (!on(g_playerNow, it)) simBodies[g_playerNow].defs.push_back(it), simBodies[g_playerNow].cats.push_back(g_fakeCat[it]);
            }
            if (copyIn && reshow) g_unseen.erase(kCopy);
            g_going = !way && copyIn && sim.restFor && g_simTime > sim.openedAt + sim.openFor - sim.restFor + 0.1 ? kCopy : 0;
        };
        simVhExports()["worldGetAll"] = reinterpret_cast<FARPROC>(&fakeWorldPeds);
        // a piece in focus: on the copy, in place of what it covers. None: as it was
        auto look = [&](uint32_t piece, uint32_t off) {
            auto& b = simBodies[kCopy];
            for (size_t i = b.defs.size(); i-- > 0;) if (b.defs[i] == off) b.defs.erase(b.defs.begin() + long(i)), b.cats.erase(b.cats.begin() + long(i));
            if (piece && !on(kCopy, piece)) b.defs.push_back(piece), b.cats.push_back(g_fakeCat[piece]);
        };
        // what's marked is what's picked; the copy wears it at once
        auto pick = [&](uint32_t piece, uint32_t off, uint64_t lead, uint64_t wardrobe, bool pressed) {
            bool has = false;
            for (InvItem& x : g_inventory) if (x.parent == wardrobe && x.item == piece) has = true;
            if (!has) { if (way) sim.booked.push_back(piece); g_inventory.push_back({nextId++, wardrobe, piece, false}); }  // (the store page books it itself)
            uint64_t rec = 0;
            for (InvItem& x : g_inventory) if (x.parent == wardrobe) { x.worn = x.item == piece ? true : x.item == off ? false : x.worn; if (x.item == piece) rec = x.id; }
            (void)lead;
            look(piece, off), toDress.push_back(piece);
            if (!pressed) sim.puts.push_back({{rec, 0}, true, pressed, false});  // (28 Dec: for a pick nothing is reported there)
        };
        const auto tickWas = g_onTime;
        g_onTime = [&, tickWas] {
            tickWas(), screenIs(), game::transformTick(g_simTime);
            if (game::lent()) copySeen += copyIn && !g_unseen.count(kCopy), leadSeenFor += !g_unseen.count(g_playerNow);
        };
        auto seen = [&](uint64_t p) { return !g_unseen.count(p); };

        // ---- a woman, while Lucia is the one behind her
        world(true);
        bodyshape::setBodyText("size=100;hip_width=20", "lucia"), bodyshape::setBodyText("size=100;belly_fat=15", "jason");
        const std::string herShape = bodyshape::bodyText("lucia"), hisShape = bodyshape::bodyText("jason");
        const auto luciaWas = items(kL), jasonWas = items(kJ);
        const uint64_t ped = become(kHer, {pHead, pTop, cutoffs, pShoes, pWatch});
        CHECK(ped && ped != kL && who() == kHer && game::lead() < 0 && session::story(), "you're a ped of your own");
        bodyshape::setBodyText("size=100;hip_width=-10");
        const std::string pedShape = bodyshape::bodyText();
        bool pedSeen = false, leadSeen = false, live = false, looked = false, spot = false, shape = false, marked = false;
        at = g_log.size();
        const int madeWas = g_pedsMade, builtWas = g_respawns;
        visit({{1.0, [&] { pedSeen = seen(ped), leadSeen = seen(g_playerNow), spot = g_playerNow == kL && g_where[ped].x == g_where[kL].x, shape = bodyshape::bodyText() == pedShape, marked = wornMark(cutoffs) && !wornMark(tank); }},
               {1.5, [&] { pick(jeans, cutoffs, kL, hers, true); }},
               {2.8, [&] { live = on(ped, jeans) && !on(ped, cutoffs) && on(ped, pWatch) && on(ped, pHead); }},
               {3.0, [&] { pick(hat, 0, kL, hers, false); }},
               {4.2, [&] { looked = on(ped, hat); }}});
        CHECK(sim.looks > 0 && copiesMade == 1 && copySeen <= 1 && leadSeenFor <= 1, "the copy the game's screen makes of Lucia is never seen, nor Lucia herself: a frame behind the curtain at most (%d, %d)", copySeen, leadSeenFor);
        CHECK(sim.opens == 1 && pedSeen && !leadSeen && spot, "the studio opens as her: she's the one you see, on that very spot, and Lucia never is");
        CHECK(marked, "the screen shows what she wears as worn, not what Lucia wears");
        CHECK(live, "a piece picked goes on her at once, in place of what it covers, and the rest of her stays");
        CHECK(looked && !on(ped, hat), "one only looked at shows on her too, and is gone after it");
        CHECK(shape && bodyshape::bodyText() == pedShape, "her sliders are hers all the while (%s)", pedShape.c_str());
        CHECK(g_playerNow == ped && who() == kHer && session::story() && seen(ped) && !game::lent(), "after it you're her again, the same ped");
        CHECK(on(ped, jeans) && !on(ped, cutoffs) && on(ped, pHead) && on(ped, pTop) && on(ped, pShoes) && on(ped, pWatch) && items(ped).size() == 5, "with the pick on her and everything else she came in with");
        CHECK(items(kL) == luciaWas && items(kJ) == jasonWas, "Lucia and Jason have on exactly what they had, piece by piece");
        CHECK(asBefore() && !studio::holdsSaves(), "their wardrobes too, record by record, with the same marks; then the game may save");
        CHECK(sim.loud == 0 && logged("pieces taken out in", at) && logged("there before are still there", at), "every piece of the visit goes out the quiet way, and the log says what was there before still is");
        CHECK(bodyshape::bodyText("lucia") == herShape && bodyshape::bodyText("jason") == hisShape, "their sliders too");
        CHECK(logged("Lucia is as before the visit: 5 pieces, 0 differ", at) && !util::fileExists(util::dataDir() + L"studio_lent.txt"), "and the log says so");
        std::string why;
        CHECK(game::restoreOriginal(&why) && g_playerNow == kL && items(kL) == luciaWas && seen(kL) && on(kL, lEdit) && g_pedsMade == madeWas && g_respawns == builtWas && !g_otherSpawns,
              "then a switch to Lucia: the same Lucia with her last edits, nobody made or built again");
        CHECK(items(kJ) == jasonWas && g_where[kJ].x == 900.f && seen(kJ), "and Jason is where he was, as he was");
        CHECK(game::switchLead(true, &why) && g_playerNow == kJ && items(kJ) == jasonWas && items(kL) == luciaWas && !g_otherSpawns && g_respawns == builtWas, "and a switch to Jason: the same Jason, nobody made or built again %s", why.c_str());

        // ---- the screen shows a piece on the lead's body without marking it: seen on her while it's looked at, over a pick too, then gone
        world(true);
        const uint64_t w1 = become(kHer, {pHead, pTop, cutoffs});
        bool onHer = false, offAgain = false, over = false, pickBack = false;
        sim.openFor = 11;
        visit({{2.6, [&] { look(hat, 0); }}, {3.4, [&] { onHer = on(w1, hat); }},
               {3.6, [&] { look(0, hat); }}, {4.2, [&] { offAgain = !on(w1, hat); }},
               {4.4, [&] { pick(jeans, cutoffs, kL, hers, true); }},
               {6.0, [&] { look(shades, jeans); }}, {7.4, [&] { over = !on(w1, jeans) && on(w1, shades); }},
               {7.6, [&] { look(jeans, shades); }}, {8.6, [&] { pickBack = on(w1, jeans) && !on(w1, shades); }}});
        CHECK(onHer && offAgain, "a piece only looked at, never marked by the game, shows on her and goes again");
        CHECK(over && pickBack && on(w1, jeans) && !on(w1, hat) && items(kL) == luciaWas, "another looked at over a pick, then the pick again: the pick stays, Lucia as before (%d %d %d %d %d)", over, pickBack, on(w1, jeans), on(w1, hat), items(kL) == luciaWas);

        // ---- the game shows the copy again every frame; and one it set down kilometres away
        world(true);
        const uint64_t again = become(kHer, {pHead, pTop, cutoffs});
        reshow = true, at = g_log.size();
        visit({{1.5, [&] { pick(jeans, cutoffs, kL, hers, true); }}});
        reshow = false;
        CHECK(on(again, jeans) && g_alpha[kCopy] == 0 && g_alpha.count(kCopy) && !g_alpha.count(kL) && items(kL) == luciaWas && logged("your ped takes its place", at), "a copy shown again each frame is made see-through as well, Lucia isn't");
        world(true);
        const uint64_t farOff = become(kHer, {pHead, pTop, cutoffs});
        farCopy = true;
        bool stays = false;
        visit({{1.0, [&] { stays = g_where[farOff].x == g_where[kL].x && seen(farOff); }}, {1.5, [&] { pick(jeans, cutoffs, kL, hers, true); }}});
        farCopy = false;
        CHECK(stays && on(farOff, jeans) && items(kL) == luciaWas, "a copy set down kilometres away: your ped stays where the camera is, and wears what's picked");

        // ---- the game dresses her by her wardrobe a while after it, when nobody sees her
        world(true);
        const uint64_t late = become(kHer, {pHead, pTop, cutoffs});
        visit({{1.5, [&] { pick(jeans, cutoffs, kL, hers, true); }}});
        dress(kL, {0xD0000001u, 0xD0000003u, tank, cutoffs, jeans});
        for (int i = 0; i < 300; ++i) { g_simTime += 1 / 30.0, g_onTime(); jobs::runPosted(); }
        CHECK(items(kL) == luciaWas && g_playerNow == late && on(late, jeans), "the game dresses Lucia again later, out of sight: put right too, before you switch to her");

        // ---- 2.0.0 beta 15 (Nate, 28 Dec: "lucia is invisible after switching to her from jason"): the game has the lead nobody plays unseen, far
        // away or close by. Lent once or twice, and then played by the game's own switch: seen, and where he had been, not by the studio
        for (const bool close : {false, true}) for (const int visits : {1, 2}) {
            world(true);
            const Vector3 home = close ? Vector3{120, 210, 30, 0} : Vector3{900, 50, 10, 0};
            g_where[kJ] = home, g_unseen.insert(kJ);
            const uint64_t he = become(kHim, {pHead, pTop, jeans, pShoes});
            at = g_log.size();
            bool kept = true;
            for (int i = 0; i < visits; ++i) {
                visit({{1.0, [&] { g_where[kJ] = {2000, 3000, 5, 0}; }}, {4.5, [&] { g_where[kJ] = {100, 200, 30, 0}; }}});  // the room, far from both, and the way back
                kept = kept && g_playerNow == he && g_where[kJ].x == home.x && seen(kJ) == !close && seen(he);
            }
            std::string none2;
            const bool back = game::restoreOriginal(&none2) && g_playerNow == kL && seen(kL);
            g_playerNow = kJ, g_where[kJ] = {2004, 3003, 5, 0};  // the switch, and where the game has him by then
            for (int i = 0; i < 3; ++i) g_simTime += 1 / 30.0, g_onTime();
            const bool now = seen(kJ);
            for (int i = 0; i < 450; ++i) g_simTime += 1 / 30.0, g_onTime();
            CHECK(kept && back && now && seen(kJ) && g_where[kJ].x == home.x && items(kJ) == jasonWas && logged("back where they had been", at), "Jason, unseen %s and lent %d times: put back there, and when you switch to him he's seen at once and stands where he had been (%d%d%d, %.0f)",
                  close ? "close by" : "far away", visits, kept, back, now, g_where[kJ].x);
            g_where[kJ] = {2004, 3003, 5, 0};  // and that's that: later you go where you like, the studio's street as well
            for (int i = 0; i < 450; ++i) g_simTime += 1 / 30.0, g_onTime();
            CHECK(g_where[kJ].x == 2004.f, "later he can walk there and stays");
        }
        {   // somebody unseen for another reason: shown after some seconds of plain play, not when Invisible is on
            world(true);
            g_unseen.insert(kL);
            for (int i = 0; i < 60; ++i) g_simTime += 1 / 30.0, g_onTime();
            const bool notYet = !seen(kL);
            for (int i = 0; i < 120; ++i) g_simTime += 1 / 30.0, g_onTime();
            const bool then = seen(kL);
            player::state().invisible = true, g_unseen.insert(kL);
            for (int i = 0; i < 300; ++i) g_simTime += 1 / 30.0, g_onTime();
            CHECK(notYet && then && !seen(kL), "Lucia unseen in plain play is shown after a few seconds; with Invisible on she's left alone (%d %d %d)", notYet, then, !seen(kL));
            player::state().invisible = false, g_unseen.clear();
        }

        // ---- a man, while Lucia is the one behind him: Jason opens it, from where he is
        world(true);
        const uint64_t man = become(kHim, {pHead, pTop, jeans, pShoes});
        at = g_log.size();
        bool byJason = false;
        visit({{1.0, [&] { byJason = g_playerNow == kJ && !seen(kJ) && seen(man) && !seen(kL); }}, {1.5, [&] { pick(shades, 0, kJ, his, true); }}});
        CHECK(sim.opens == 1 && byJason, "a man, last played Lucia: it's Jason's wardrobe that opens, and you see only him");
        CHECK(g_playerNow == man && on(man, shades) && on(man, jeans) && on(man, pTop) && items(man).size() == 5, "his pick is on him");
        CHECK(items(kJ) == jasonWas && items(kL) == luciaWas && asBefore(), "Jason and Lucia as they were, wardrobes and all");
        CHECK(g_where[kJ].x == 900.f && g_where[kJ].y == 50.f && seen(kJ) && !g_otherSpawns, "Jason stands where he stood");
        CHECK(game::restoreOriginal(&why) && g_playerNow == kL && items(kL) == luciaWas && seen(kL), "and it's still Lucia you go back to");

        // ---- Jason parked by the game
        world(false);
        const uint64_t man2 = become(kHim, {pHead, pTop, jeans, pShoes});
        visit({{1.5, [&] { pick(hat, 0, kJ, his, true); }}});
        CHECK(sim.opens == 1 && g_playerNow == man2 && on(man2, hat) && g_otherSpawns == 1 && !g_otherIn && asBefore(), "Jason isn't in the world: brought in for it and parked again; a hat Jason wears too counts as a pick");

        // ---- the same in our store, as a woman and as a man of their own. The page dresses the copy only while that one is seen (28 Dec, his
        // log of beta 14: dozens of pieces highlighted, none on anybody; as Lucia herself it worked). It's never seen here, so it wears nothing new.
        const uint32_t npc = 0x0FFFFFF1u, npc2 = 0x0FFFFFF2u;  // no shop has these: jeans and a hat of somebody in the street
        g_fakeCat[npc] = g_fakeCat[jeans], g_fakeCat[npc2] = g_fakeCat[hat];
        for (const bool aMan : {false, true}) {
            const char* const who2 = aMan ? "man" : "woman";
            const uint64_t opener = aMan ? kJ : kL;
            uint32_t foundOne = 0;  // one of the game's own that no shop sells
            for (const auto& i : wardrobe::studioItems(aMan)) if (i.found && !g_fakeCat.count(i.id)) { foundOne = i.id; break; }
            CHECK(foundOne && wardrobe::studioBookable(foundOne), "a found piece for a %s (%08X)", who2, foundOne);
            g_fakeCat[foundOne] = kShades;
            for (int round = 0; round < 2; ++round) {
                way = 0, world(true);
                sim.pieces = {{npc, jeans, 1, 0, 0, 0, 0}, {npc, jeans, 2, 0, 0, 0, 0}, {npc2, hat, 1, 0, 0, 0, 0}, {npc2, hat, 2, 0, 0, 0, 0}};
                const uint64_t own = become(aMan ? kHim : kHer, {pHead, pTop, jeans, pShoes});
                const auto cameAs = items(own);
                copySeen = 0, g_goingTouched = 0, sim.restFor = 0.5, sim.openFor = 40;  // the page is at rest a moment before it's over, and the copy on its way out
                at = g_log.size();
                auto wears = [&](std::vector<uint32_t> yes, std::vector<uint32_t> no) {
                    bool ok = on(own, pHead) && on(own, pTop) && on(own, pShoes) && seen(own) && !seen(kL) && g_playerNow == opener;
                    for (const uint32_t it : yes) ok = ok && on(own, it);
                    for (const uint32_t it : no) ok = ok && !on(own, it);
                    for (const uint32_t it : {npc, npc2, foundOne}) ok = ok && !on(opener, it);
                    return ok;
                };
                std::vector<int> ok;
                auto look = [&](uint32_t it) { sim.highlighted = it; };
                auto see = [&](std::vector<uint32_t> yes, std::vector<uint32_t> no) { ok.push_back(wears(yes, no)); };
                auto down = [&] { sim.button = true; };
                auto up = [&] { sim.button = false; };
                if (round == 0) {
                    visit({{1.0, [&] { look(0x12345678u); }},           // a section
                           {3.0, [&] { see({jeans}, {}), look(cutoffs); }},  // a shop's piece, only looked at
                           {6.0, [&] { see({cutoffs}, {jeans}), look(npc); }},   // one no shop has
                           {9.0, [&] { see({npc}, {jeans, cutoffs}), look(foundOne); }},  // a found one: the trousers they came in are back
                           {12.0, [&] { see({foundOne, jeans}, {npc, cutoffs}), look(0); }},
                           {15.0, [&] { see({jeans}, {foundOne, npc, cutoffs}), look(npc2); }},
                           {18.0, [&] { see({npc2}, {}); }}});
                    sim.highlighted = 0;
                    const bool all = ok.size() == 6 && std::all_of(ok.begin(), ok.end(), [](int x) { return x; });
                    CHECK(sim.opens == 1 && all && copySeen <= 2, "our store as a %s of your own: a shop's piece, one no shop has and a found one each show on them while highlighted, and only then (%d%d%d%d%d%d, %d)", who2,
                          ok.size() > 0 && ok[0], ok.size() > 1 && ok[1], ok.size() > 2 && ok[2], ok.size() > 3 && ok[3], ok.size() > 4 && ok[4], ok.size() > 5 && ok[5], copySeen);
                    CHECK(g_playerNow == own && seen(own) && items(own) == cameAs, "nothing was picked: they leave in what they came in with");
                    CHECK(logged("asked for, on your ped", at) && logged("no shop has it", at), "every piece looked at is in the log, and whether it went on");
                } else {
                    visit({{1.0, [&] { look(cutoffs); }}, {2.0, down}, {2.1, up},                                  // picked
                           {4.0, [&] { look(npc); }}, {5.0, down}, {5.1, up}, {5.6, down}, {5.7, up},              // the NPC's instead; pressed twice by mistake: still on
                           {8.0, [&] { see({npc}, {jeans, cutoffs}), look(npc2); }}, {9.0, down}, {9.1, up},       // a hat with it
                           {12.0, [&] { look(foundOne); }}, {13.0, down}, {13.1, up},
                           {16.0, [&] { look(npc2); }}, {17.0, down}, {17.1, up},                                  // the hat again: off
                           {20.0, [&] { see({npc, foundOne}, {npc2, jeans, cutoffs}), look(cutoffs); }},           // only looked at, over a pick
                           {23.0, [&] { see({cutoffs, foundOne}, {npc, jeans}), look(0x12345678u); }}, {23.5, down}, {23.6, up},  // the button on a section
                           {26.0, [&] { see({npc, foundOne}, {cutoffs, jeans, npc2}), look(cutoffs); }}});
                    sim.highlighted = 0;
                    const bool all = ok.size() == 4 && std::all_of(ok.begin(), ok.end(), [](int x) { return x; });
                    CHECK(all, "as a %s: what's picked stays while others are looked at, the next one of its kind takes its place, and picked again it's off (%d%d%d%d)", who2, ok.size() > 0 && ok[0], ok.size() > 1 && ok[1],
                          ok.size() > 2 && ok[2], ok.size() > 3 && ok[3]);
                    CHECK(g_playerNow == own && seen(own) && on(own, npc) && on(own, foundOne) && !on(own, npc2) && !on(own, cutoffs) && !on(own, jeans) && on(own, pHead) && on(own, pTop) && on(own, pShoes) && items(own).size() == cameAs.size() + 1,
                          "after it they have the two picks on and the rest they came in with");
                }
                CHECK(items(kL) == luciaWas && items(kJ) == jasonWas && asBefore() && !studio::holdsSaves() && !sim.stocked, "Lucia and Jason as they were, wardrobes and all, and our store is out of the game again");
                CHECK(!g_goingTouched && logged("studio: closing: it's off the screen", at) && logged("studio: closing: giving control back", at), "nothing is asked of the screen's copy while the game takes it away (%d), and the log has every step of closing", g_goingTouched);
                sim.restFor = 0, sim.openFor = 5, sim.pieces = {};
            }
            {   // Nate, 28 Dec, beta 15: "they dont load instantly like they do on jason and lucia"; his log: 103 of 103 went on the first time, 0 of
                // 36 when it had been on before. The game's record of such a piece has no key in it
                way = 0, world(true);
                sim.pieces = {{npc, jeans, 1, 0, 0, 0, 0}, {npc, jeans, 2, 0, 0, 0, 0}, {npc2, hat, 1, 0, 0, 0, 0}, {npc2, hat, 2, 0, 0, 0, 0}};
                const auto keylessWas = metaped::simKeyless;
                metaped::simKeyless.insert({cutoffs, npc, npc2, foundOne, jeans});
                const uint64_t own = become(aMan ? kHim : kHer, {pHead, pTop, jeans, pShoes});
                const auto cameAs = items(own);
                sim.restFor = 0.5, sim.openFor = 60;
                at = g_log.size();
                std::string saw;
                auto look = [&](uint32_t it) { return [&, it] { sim.highlighted = it; }; };
                auto see = [&](std::vector<uint32_t> yes, std::vector<uint32_t> no) { return [&, yes, no] {
                    bool ok = on(own, pHead) && on(own, pTop) && on(own, pShoes);
                    for (const uint32_t it : yes) ok = ok && on(own, it);
                    for (const uint32_t it : no) ok = ok && !on(own, it);
                    saw += ok ? '1' : '0';
                }; };
                std::vector<std::pair<double, std::function<void()>>> todo{{1.0, look(cutoffs)}, {1.5, see({cutoffs}, {jeans})}, {2.0, look(npc)}, {2.5, see({npc}, {cutoffs})},
                    {3.0, look(cutoffs)}, {3.4, see({cutoffs}, {npc, jeans})}, {4.0, look(npc)}, {4.4, see({npc}, {cutoffs})}, {5.0, look(0)}, {5.5, see({jeans}, {npc, cutoffs})}};
                auto press = [&](double t) { todo.push_back({t, [&] { sim.button = true; }}), todo.push_back({t + 0.1, [&] { sim.button = false; }}); };
                todo.push_back({6.0, look(npc)}), press(7), todo.push_back({7.5, see({npc}, {jeans})});          // picked
                press(11), todo.push_back({11.5, see({jeans}, {npc})});                                         // put back
                press(15), todo.push_back({15.5, see({npc}, {jeans})});                                         // and picked again
                for (int i = 0; i < 20; ++i) todo.push_back({16.0 + i * 0.1, look(i % 2 ? npc2 : foundOne)});  // twenty rows in two seconds
                todo.push_back({18.4, see({npc, npc2}, {jeans, foundOne})}), todo.push_back({19.0, look(cutoffs)}), todo.push_back({19.4, see({cutoffs}, {npc, npc2, jeans})});
                todo.push_back({20.0, look(npc)}), todo.push_back({20.4, see({npc}, {cutoffs, npc2, jeans})});
                visit(todo);
                sim.highlighted = 0, metaped::simKeyless = keylessWas;
                CHECK(saw == "11111" "111" "111", "as a %s, pieces the game keeps no key of: looked at, left and looked at again; picked, put back and picked again; and after twenty others: on them within half a second each time (%s)", who2, saw.c_str());
                CHECK(g_playerNow == own && on(own, npc) && !on(own, jeans) && !on(own, npc2) && !on(own, foundOne) && !on(own, cutoffs) && items(own).size() == cameAs.size(), "and they leave in the one that was picked");
                CHECK(!logged("not on your ped now", at) && !logged("so not picked", at), "with nothing said to be missing");
                CHECK(items(kL) == luciaWas && items(kJ) == jasonWas && asBefore() && !studio::holdsSaves(), "Lucia and Jason as they were");
                sim.restFor = 0, sim.openFor = 5, sim.pieces = {};
            }
            {   // 2.0.0 beta 19: the arm for a watch
                way = 0, world(true);
                const uint64_t own = become(aMan ? kHim : kHer, {pHead, pTop, jeans, pShoes});
                sim.restFor = 0.5, sim.openFor = 30;
                at = g_log.size();
                float weight = -1, most = 0;
                bool hookedEarly = false, right = true, raises = true;
                bodyshape::simBorrow = [&](const Ped& from, const Ped& to, float w, bodyshape::Borrowed* b) {
                    const bool watch = sim.highlighted == 0xDDAA75D6u;
                    right = right && !(from == to) && to == game::lentPed() && !(from == Ped{});
                    weight = w, most = std::max(most, w), hookedEarly = hookedEarly || (!watch && w > 0.99f && most < 0.99f);
                    b->theirs.hip = b->yours.hip = 1.f;
                    b->theirs.left = game::vec(0.3f, 0.4f, watch && raises ? 1.3f : 0.97f), b->theirs.right = game::vec(-0.3f, 0, 0.97f);
                    b->yours.left = game::vec(0.3f, 0.4f, 0.97f + (watch && raises ? 0.23f * w : 0)), b->yours.right = game::vec(-0.3f, 0, 0.97f);
                    return true;
                };
                std::vector<float> w;
                auto note = [&] { w.push_back(weight); };
                visit({{1.0, [&] { sim.highlighted = jeans; }}, {2.0, note}, {2.1, [&] { sim.highlighted = 0xDDAA75D6u; }}, {4.0, note}, {5.5, note}, {6.0, [&] { sim.highlighted = jeans; }}, {8.0, note}});
                CHECK(w.size() == 4 && w[0] == 0 && w[1] == 1 && w[2] == 1 && w[3] == 0 && right && !hookedEarly, "as a %s: your ped takes the copy's pose while its arm is up for a watch, and only then", aMan ? "man" : "woman");
                CHECK(logged("studio: the arm: Watches: up", at) && !logged("see-through", at), "and the log says how it went");
                raises = false, at = g_log.size(), way = 0, world(true);
                become(aMan ? kHim : kHer, {pHead, pTop, jeans, pShoes});
                visit({{1.0, [&] { sim.highlighted = 0xDDAA75D6u; }}, {6.0, [&] { sim.highlighted = 0; }}});
                CHECK(logged("see-through now instead of hidden", at) && logged("NOT up", at), "a copy that isn't posed while it's hidden: see-through then, and the log says so");
                bodyshape::simBorrow = nullptr, sim.highlighted = 0;
                CHECK(!studio::holdsSaves() && !sim.stocked && !game::lent(), "and everything ends as always");
                (void)own;
            }
            g_fakeCat.erase(foundOne);
        }
        { std::string none; studio::piecesIn(false, &none); }
        g_fakeCat.erase(npc), g_fakeCat.erase(npc2);
        way = 1;

        // ---- it doesn't open
        world(true);
        const uint64_t w2 = become(kHer, {pHead, pTop, cutoffs});
        const auto wWas = items(w2);
        sim.drops = 9;
        visit({});
        CHECK(g_playerNow == w2 && items(w2) == wWas && items(kL) == luciaWas && asBefore() && seen(w2) && !studio::holdsSaves(), "the game doesn't open it: you're her, nothing changed on anybody");
        way = 0;
        for (const bool copyLeft : {false, true}) {  // Nathan's PC, beta 17: the store menu breaks off. With the copy of the lead it had made still standing there, or not
            world(true);
            const uint64_t w5 = become(kHer, {pHead, pTop, cutoffs});
            const auto w5Was = items(w5);
            const auto placeWas = g_where[w5];
            sim.breaks = true, at = g_log.size();
            const auto copiesWas = sim.copies;
            const uint64_t left = 0xC0D1E5ull + copyLeft;
            if (copyLeft) sim.copies = [&] { std::vector<Ped> v; if (sim.broke) { Ped q; q.a = left; g_where[left] = g_where[g_playerNow]; v.push_back(q); } return v; };
            visit({});
            sim.copies = copiesWas;
            CHECK(sim.opens == 1 && g_playerNow == w5 && !game::lent() && items(w5) == w5Was && items(kL) == luciaWas && asBefore() && seen(w5) && g_where[w5].x == placeWas.x && !studio::holdsSaves() && !studio::active() && logged("opens The old way now", at),
                  "it breaks off as a ped of your own%s: you're her where you stood, dressed, and nothing changed on anybody", copyLeft ? ", with a copy left standing" : "");
            DeleteFileW((util::dataDir() + L"studio_opening.txt").c_str());
        }
        for (const bool back : {false, true}) {  // beta 15: stuck in the dark. Given up, or left with Back
            world(true);
            const uint64_t w6 = become(kHer, {pHead, pTop, cutoffs});
            const auto w6Was = items(w6);
            const auto placeWas = g_where[w6];
            sim.turnless = true;
            const auto tickNow = g_onTime;
            if (back) g_onTime = [&, tickNow] { sim.back = sim.movedAt > 0 && g_simTime > sim.movedAt + 2 && g_simTime < sim.movedAt + 2.2; tickNow(); };
            visit({});
            g_onTime = tickNow;
            CHECK(sim.opens == (back ? 1 : 2) && g_playerNow == w6 && !game::lent() && items(w6) == w6Was && items(kL) == luciaWas && asBefore() && seen(w6) && g_where[w6].x == placeWas.x && !studio::holdsSaves() && !studio::active(),
                  "a store page that never gets a turn, %s: you're her again where you were, she and Lucia as they were", back ? "left with Back" : "given up, and the old way after it");
        }
        for (const int when : {0, 1, 2}) {  // beta 16: something breaks off in it: before the store opens, in it, on the way out
            world(true);
            const uint64_t w7 = become(kHer, {pHead, pTop, cutoffs});
            const auto w7Was = items(w7);
            const auto placeWas = g_where[w7];
            const auto tickNow = g_onTime;
            bool done = false;
            at = g_log.size();
            g_onTime = [&, tickNow] {
                const double t = when == 0 ? sim.movedAt + 1.0 : when == 1 ? sim.openedAt + 2.0 : sim.openedAt + sim.openFor + 0.3;
                if (!done && sim.movedAt > 0 && (when == 0 || sim.opens) && g_simTime > t) { done = true; throw std::runtime_error("made up by the test"); }
                tickNow();
            };
            visit({});
            g_onTime = tickNow;
            CHECK(done && g_playerNow == w7 && !game::lent() && items(w7) == w7Was && items(kL) == luciaWas && items(kJ) == jasonWas && asBefore() && seen(w7) && g_where[w7].x == placeWas.x && !studio::holdsSaves() && !studio::active() &&
                      logged("broke off", at) && !logged("didn't give you your own ped back", at), "as a ped of your own something breaks off %s: you're her again where you were, she, Lucia and Jason as they were, and the game may save",
                  when == 0 ? "before the store opens" : when == 1 ? "in the store" : "on the way out");
        }
#include "salon_visits.inc"
        way = 1;
        world(true);
        const uint64_t w3 = become(kHer, {pHead, pTop, cutoffs});
        sim.takesOver = false;
        visit({});
        CHECK(g_playerNow == w3 && items(kL) == luciaWas && asBefore() && seen(w3), "another mod in the way: the same");

        // ---- whoever has control dies in it, and the plugin reloaded in the middle
        world(true);
        const uint64_t w4 = become(kHer, {pHead, pTop, cutoffs});
        visit({{1.5, [&] { pick(jeans, cutoffs, kL, hers, true); }}, {2.0, [&] { g_deadPed = kL; }}});
        g_deadPed = 0;
        CHECK(g_playerNow == kL && !game::lent() && seen(kL) && !g_peds.count(w4) && asBefore() && !studio::holdsSaves(), "a death in the middle: you're Lucia, seen again, her wardrobe as it was, and nobody is left standing there");
        world(true);
        const uint64_t w5 = become(kHer, {pHead, pTop, cutoffs});
        CHECK(game::lend(0, &why) && g_playerNow == kL && !seen(kL), "control lent");
        util::writeFile(util::dataDir() + L"studio_lent.txt", util::fmt("%016llX %016llX %016llX %s\n", (unsigned long long)w5, 0ull, (unsigned long long)kHer, util::gameSessionId().empty() ? "-" : util::gameSessionId().c_str()));
        game::testLentReset();
        studio::testReset();
        for (int i = 0; i < 900; ++i) { g_simTime += 1 / 30.0, g_onTime(); jobs::runPosted(); }
        CHECK(g_playerNow == kL && seen(kL) && !g_peds.count(w5) && items(kL) == luciaWas, "cut short by a reload: the next start shows Lucia again and clears up");

        CHECK(g_worldAsked == 0, "and in all of this nobody asked for every ped in the world (%d times): that ends the game on Vodka", g_worldAsked);
        simVhExports().erase("worldGetAll"), g_alpha.clear();
        simBodies.clear(), g_otherHash = 0, g_unseen.clear(), g_peds.clear(), g_playerNow = kL, g_men = menWas, g_onTime = tickWas;
        g_inventory.clear();
        game::testLentReset();
        bodyshape::setBodyText("size=100", "lucia"), bodyshape::setBodyText("size=100", "jason");
    }
    sim = studio::Sim{};
    studio::testWay(0), studio::testReset();
    g_inventory.clear(), g_onTime = onTimeWas, g_fakeCat = catWas;
    simVhExports().clear();
    failsafe::testReset();
    g_fakeGame = g_fakeMe = g_crowd = g_waitAdvances = false;
    metaped::simOn = false;
    if (!ui::isOpen()) key(VK_F3), frames(3);
    while (ui::currentMenu() >= 0 && page().title != "Home") key(VK_BACK);
}
