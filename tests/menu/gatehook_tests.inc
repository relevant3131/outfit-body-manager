// Our own answer in front of one of the game's functions (menu/engine/src/gatehook.cpp: Snow at Your Feet beside an older VISE): put in, on, off
// and out, alone and with another mod's jump at the same place. Included by menu_test.cpp.
#include "gatehook.h"

#include <sys/mman.h>

static int g_hookSteps = 0;
static void (*g_hookBefore)(void*) = nullptr;
static void hookOurs(void* p) { g_hookSteps += 100; g_hookBefore(p); }
static void (*g_otherBefore)(void*) = nullptr;
static void hookOther(void* p) { g_hookSteps += 10; g_otherBefore(p); }
static void (*g_laterBefore)(void*) = nullptr;
static void hookLater(void* p) { g_hookSteps += 1000; g_laterBefore(p); }
static void gatehookTests() {
    using namespace gatehook;
    printf("== in front of one of the game's functions, with another mod there or not\n");
    const size_t kRoom = kSnowTest + 0x10000;
    auto* mem = static_cast<uint8_t*>(mmap(nullptr, kRoom, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0));
    CHECK(mem != MAP_FAILED, "room for the stand-ins");
    if (mem == MAP_FAILED) return;
    std::string how;
    CHECK(snowTest(mem, &how), "the snow's distances are answered for by our own gate where VISE hooks nothing, also while another thread calls it %s", how.c_str());
    // The function's own start, then: count one in [rdi] (as this system passes it), ret. It ends at once the same way when what it reads is null.
    static const uint8_t kHead[] = {0x48, 0x8B, 0x0D, 0x41, 0x2C, 0x9E, 0x03, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x49, 0x01, 0x00, 0x00}, kRest[] = {0xFF, 0x07, 0xC3};
    auto game = [&](uint32_t at) { memset(mem + at, 0xCC, 0x200), memcpy(mem + at, kHead, sizeof kHead), memcpy(mem + at + 16, kRest, 3), memcpy(mem + at + 16 + 0x149, kRest, 3); };
    auto call = [&](uint32_t at) {  // how many times the game's own ran; g_hookSteps: who was in front
        int ran = 0;
        g_hookSteps = 0;
        reinterpret_cast<void (*)(void*)>(reinterpret_cast<void*>(mem + at))(&ran);
        return ran;
    };
    const uint64_t base = reinterpret_cast<uint64_t>(mem);
    std::string why;
    game(0x1000);
    const std::vector<uint8_t> clean(mem + 0x1000, mem + 0x1200);
    auto asWas = [&] { return memcmp(mem + 0x1000, clean.data(), clean.size()) == 0; };
    auto jump = [&](uint8_t* t, uint64_t to) { const uint8_t j[6] = {0xFF, 0x25, 0, 0, 0, 0}; memcpy(t, j, 6), memcpy(t + 6, &to, 8); };
    // the other mod's way in: five bytes to a small relay, as MinHook does; its own copy of the start leads back
    auto otherIn = [&](uint32_t at, uint32_t relay, void (*fn)(void*), void (**before)(void*), std::vector<uint8_t>* saved) {
        saved->assign(mem + at, mem + at + 5);
        uint8_t* t = mem + relay + 32;
        int32_t r;
        if (mem[at] == 0xE9) {  // over ours: straight on to it
            memcpy(&r, mem + at + 1, 4);
            jump(t, base + at + 5 + uint64_t(int64_t(r)));
        } else {
            memcpy(t, mem + at, 7), memcpy(&r, t + 3, 4);
            r += int32_t(at) - int32_t(relay + 32), memcpy(t + 3, &r, 4);
            jump(t + 7, base + at + 7);
        }
        *before = reinterpret_cast<void (*)(void*)>(t);
        jump(mem + relay, reinterpret_cast<uint64_t>(fn));
        r = int32_t(relay) - int32_t(at + 5);
        mem[at] = 0xE9, memcpy(mem + at + 1, &r, 4);
    };
    auto otherOut = [&](uint32_t at, const std::vector<uint8_t>& saved) { memcpy(mem + at, saved.data(), 5); };

    Hook h{0x1000, hookOurs, &g_hookBefore, "a test function"};
    CHECK(call(0x1000) == 1 && g_hookSteps == 0, "the stand-in runs");
    CHECK(put(h, base, &why) && !asWas() && !h.over, "over the game's own start (%s)", why.c_str());
    CHECK(call(0x1000) == 1 && g_hookSteps == 0, "put in, it leads straight on: nothing changes yet");
    on(h, true);
    CHECK(call(0x1000) == 1 && g_hookSteps == 100, "switched on: ours first, then the game's (%d)", g_hookSteps);
    takeOut(h);
    CHECK(asWas() && call(0x1000) == 1 && g_hookSteps == 0, "taken out: byte for byte as it was");
    bool other = false;
    for (int i = 0; i < 16; ++i) { uint8_t b[24] = {}; memcpy(b, kHead, 16), b[i] ^= 1; other = other || look(b, 0x1000, [](uint64_t) -> uint64_t { return 0; }).start == Start::Own; }
    CHECK(!other, "one byte different: left alone");

    std::vector<uint8_t> saved, saved2;
    otherIn(0x1000, 0x2000, hookOther, &g_otherBefore, &saved);
    CHECK(call(0x1000) == 1 && g_hookSteps == 10, "another mod is there first (%d)", g_hookSteps);
    Hook k{0x1000, hookOurs, &g_hookBefore, "a test function"};
    CHECK(put(k, base, &why) && k.over, "ours goes in on top of its jump (%s)", why.c_str());
    CHECK(call(0x1000) == 1 && g_hookSteps == 10, "only theirs runs until it's switched on");
    on(k, true);
    CHECK(call(0x1000) == 1 && g_hookSteps == 110, "then both do, and the game's own once (%d)", g_hookSteps);
    takeOut(k);
    CHECK(call(0x1000) == 1 && g_hookSteps == 10, "after it, theirs is as it was");
    otherOut(0x1000, saved);
    CHECK(asWas(), "and when they go, the game's own is whole again");

    otherIn(0x1000, 0x2000, hookOther, &g_otherBefore, &saved);  // theirs goes while ours is on top
    Hook m{0x1000, hookOurs, &g_hookBefore, "a test function"};
    put(m, base, &why), on(m, true);
    otherOut(0x1000, saved);
    CHECK(!still(m) && call(0x1000) == 1 && g_hookSteps == 0, "the other one goes first: the game's own runs, and ours is seen to be gone");
    CHECK(put(m, base, &why) && (on(m, true), true) && call(0x1000) == 1 && g_hookSteps == 100, "it can be put in again (%d)", g_hookSteps);
    otherIn(0x1000, 0x3000, hookLater, &g_laterBefore, &saved2);  // a third comes on top of ours
    CHECK(call(0x1000) == 1 && g_hookSteps == 1100, "one that comes later goes on top of ours: both run (%d)", g_hookSteps);
    CHECK(put(m, base, &why) && (on(m, true), true) && call(0x1000) == 1 && g_hookSteps == 1100, "ours in front again: each still runs once, no circle (%d)", g_hookSteps);
    takeOut(m);
    CHECK(call(0x1000) == 1 && g_hookSteps == 1000, "ours out: theirs leads through what we left, to the game's own (%d)", g_hookSteps);
    otherOut(0x1000, saved2);
    CHECK(call(0x1000) == 1 && g_hookSteps == 0, "and that way still works when they've gone too");

    game(0x1000);
    const uint64_t far = base + 0x1000;  // mov rax, imm64; jmp rax: the other kind
    mem[0x1400] = 0x48, mem[0x1401] = 0xB8, memcpy(mem + 0x1402, &far, 8), mem[0x140A] = 0xFF, mem[0x140B] = 0xE0;
    Hook n{0x1400, hookOurs, &g_hookBefore, "a test function"};
    CHECK(put(n, base, &why) && n.over && (on(n, true), true) && call(0x1400) == 1 && g_hookSteps == 100, "a jump by address works too (%d)", g_hookSteps);
    takeOut(n);
    CHECK(call(0x1400) == 1 && mem[0x1400] == 0x48 && mem[0x140B] == 0xE0, "and is whole after");
    memset(mem + 0x1800, 0x90, 32);
    Hook u{0x1800, hookOurs, &g_hookBefore, "a test function"};
    CHECK(!put(u, base, &why) && mem[0x1800] == 0x90 && why.find("isn't as it should be") != std::string::npos, "something nobody knows: nothing is written, and it's said (%s)", why.c_str());
    // the gates' pages stay: gates are never freed
}
// 2.0.0 beta 19: what's black because it's only the shape of other pieces is in none of our lists; and beta 27: names for pieces in no list
static void pieceNameTests() {
    printf("== the plain shapes, and pieces that are in none of our lists\n");
    const wardrobe::ShapeCount n = wardrobe::testShapes();
    size_t sold = 0;
    for (const uint32_t it : n.items) sold += wardrobe::itemKind(it) == 1;
    CHECK(n.items.size() > 2000 && std::is_sorted(n.items.begin(), n.items.end()) && !sold, "no shop sells one of the %zu plain shapes", n.items.size());
    CHECK(n.rows > 1500 && !n.listed && !n.found, "none is in our menu's pages, groups or search: %zu rows less, %zu shown", n.rows, n.listed + n.found);
    CHECK(n.kept > 3000 && !n.nameless, "the %zu rows of them that bring colors stay, and one that's in a save has its name", n.kept);
    CHECK(wardrobe::itemKind(0x01F740AEu) == 0 && wardrobe::itemLabel(0x01F740AEu) == "Casual Cap (Style 1)" && wardrobe::displayName(0x01F740AEu) == "Casual Cap (Style 1)", "a piece in none of our lists that another mod puts on has a name (%s)",
          wardrobe::itemLabel(0x01F740AEu).c_str());
    CHECK(wardrobe::testOtherNames() == 178, "all 178 of them, sorted, each once, none of them in a list of ours");
    CHECK(wardrobe::itemLabel(0x12345678u).empty() && wardrobe::displayName(0x12345678u).find("12345678") != std::string::npos, "one nobody has a name for is called by its number (%s)", wardrobe::displayName(0x12345678u).c_str());
}
