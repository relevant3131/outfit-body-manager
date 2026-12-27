// Outfit & Body Manager 1.4.3 - see gameimage.h.
#include "gameimage.h"

#include "obm_engine.h"

#include <cstring>

namespace gameimage {
namespace {
// What 1.0.2.1 has at the places the menu goes by (the same bytes each part checks for itself). start: a routine's first bytes, where
// a runner's or another mod's jump may sit; the others are inside a routine and have to be exact. Several name data by its distance
// (the outfit pool, the ped pool, the hair colours, the models), so they also say that the data is where it was.
// Not here: the routines the menu writes its own hooks over (bodyshape.cpp's pose and copy), which differ after a reload.
struct Place { uint32_t rva; size_t n; bool start; uint8_t b[17]; };
const Place kPlaces[] = {
    {0x00004B40, 16, true, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x69, 0x1C, 0x48}},  // the lock taken
    {0x000746E0, 16, true, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x38}},  // a body slider's or the skeleton's
    {0x000BF810, 12, true, {0x56, 0x57, 0x55, 0x53, 0x48, 0x85, 0xC9, 0x74, 0x4B, 0x44, 0x8B, 0x15}},  // a model by its key
    {0x00129270, 12, true, {0x48, 0x89, 0xD0, 0x48, 0x85, 0xD2, 0x74, 0x0A, 0x89, 0xCA, 0x48, 0x89}},  // a booked purchase's
    {0x0053DCFB, 17, false, {0x8B, 0x03, 0x89, 0x86, 0xF0, 0x01, 0x00, 0x00, 0x8B, 0x43, 0x04, 0x89, 0x86, 0xF4, 0x01, 0x00, 0x00}},  // hair: its writer
    {0x007A0E80, 16, true, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x4C, 0x89, 0xC8, 0x4C, 0x8B, 0x8C, 0x24, 0xB8, 0x00, 0x00}},  // a piece asked for
    {0x00874610, 16, true, {0x85, 0xC9, 0x74, 0x35, 0x44, 0x8B, 0x05, 0xDD, 0xB8, 0x36, 0x07, 0x45, 0x85, 0xC0, 0x74, 0x29}},  // hair: the set look-up
    {0x008F8C70, 12, true, {0x41, 0x57, 0x41, 0x56, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81}},  // a booked purchase's
    {0x00BFE920, 12, true, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48}},  // a booked purchase's
    {0x00DAABA0, 12, true, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xD6, 0x49, 0x8B}},  // a booked purchase's
    {0x00FE83B0, 12, true, {0x89, 0xC8, 0x25, 0x00, 0x00, 0x3E, 0x00, 0x3D, 0x00, 0x00, 0x06, 0x00}},  // a ped's pieces
    {0x015A4F20, 12, true, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x18, 0x02, 0x00, 0x00}},  // a booked purchase's
    {0x019E4E60, 16, true, {0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x90, 0x00, 0x00, 0x00, 0x48, 0x8B, 0xB4, 0x24, 0xD8, 0x00}},  // a whole look on
    {0x019E50C0, 16, true, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC3, 0x89, 0xD6, 0x89, 0xCD, 0xE8}},  // one piece off
    {0x01A67930, 16, true, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x44, 0x89, 0xC0, 0x44, 0x89, 0xC5, 0x89, 0x11}},  // a piece by its key
    {0x01AD8D40, 10, true, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x89, 0xCE}},  // a look made
    {0x02772490, 16, true, {0x0F, 0xB7, 0xC1, 0x3B, 0x05, 0x3B, 0x10, 0x13, 0x05, 0x73, 0x21, 0xC1, 0xE0, 0x07, 0x48, 0x8D}},  // an outfit by its number (names the outfit pool)
    {0x02772770, 16, true, {0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0xA8}},  // a look filled
    {0x02778940, 15, true, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x8D, 0x74, 0x24, 0x28, 0x48, 0x89, 0xCA}},  // a look's record
    {0x027993D0, 14, true, {0x41, 0x56, 0x56, 0x57, 0x53, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0x89, 0xCE}},  // a look built
    {0x027AB720, 16, true, {0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x30, 0x48, 0x85, 0xC9, 0x74, 0x48, 0x83}},  // a piece off
    {0x02BD4FE3, 12, false, {0x41, 0x8B, 0x8E, 0xF0, 0x01, 0x00, 0x00, 0xE8, 0x71, 0x01, 0x00, 0x00}},  // hair: the draw reads hair +0x1F0
    {0x02EBA520, 12, true, {0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x55, 0x53, 0x48, 0x81, 0xEC, 0x48}},  // a booked purchase's
    {0x02EC2410, 12, true, {0x48, 0x83, 0xEC, 0x28, 0x89, 0xD0, 0x48, 0x8D, 0x54, 0x24, 0x27, 0x44}},  // a booked purchase's
    {0x035E1EE5, 16, false, {0x48, 0x89, 0xD9, 0x48, 0xC1, 0xE9, 0x05, 0x8B, 0x8C, 0x8F, 0x84, 0x03, 0x00, 0x00, 0x0F, 0xA3}},  // hair: pieces in use
    {0x0384FD20, 16, true, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x78, 0x44, 0x8B, 0x01, 0x49, 0x81, 0xF8, 0xFF, 0xFF, 0x01, 0x00}},  // a look put on (names the ped pool)
    {0x0384FD36, 7, false, {0x48, 0x8B, 0x15, 0xDB, 0x6B, 0x36, 0x07}},  // in it: where the ped pool is (data, at the game's far end)
    {0x04D9C130, 12, true, {0xE9, 0x1B, 0x00, 0x00, 0x00, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC, 0xCC}},  // a booked purchase's
    {0x04D9DAB0, 16, true, {0x48, 0x8B, 0x01, 0xFF, 0x49, 0x10, 0x75, 0x2A, 0x49, 0xB8, 0x00, 0x00, 0x00, 0x00, 0xFF, 0xFF}},  // the lock let go
    {0x04D9FA40, 16, true, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0, 0x74, 0x09, 0x48, 0x8B}},  // a body slider's or the skeleton's
    {0x04DA4DB0, 16, true, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x28, 0x8B, 0x81, 0xD4, 0x01, 0x00, 0x00, 0x85, 0xC0, 0x7E, 0x4A}},  // a body slider's or the skeleton's
    {0x04E4F7C0, 16, true, {0x83, 0xF9, 0xFF, 0x74, 0x23, 0x48, 0x8B, 0x15, 0xAC, 0x7F, 0xDC, 0x02, 0x0F, 0xB7, 0xC1, 0x8B}},  // hair: handle -> object
    {0x04F95310, 16, true, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x58}},  // a body slider's or the skeleton's
    {0x04FB4F10, 16, true, {0x56, 0x57, 0x48, 0x83, 0xEC, 0x68, 0xC5, 0xF8, 0x29, 0x74, 0x24, 0x50, 0x41, 0x83, 0xF8, 0xFF}},  // a body slider's or the skeleton's
    {0x050AB0D0, 12, true, {0x48, 0x83, 0xEC, 0x28, 0xE8, 0x17, 0x00, 0x00, 0x00, 0x48, 0x85, 0xC0}},  // a booked purchase's
    {0x05129280, 16, true, {0x56, 0x57, 0x48, 0x81, 0xEC, 0x98, 0x00, 0x00, 0x00, 0xC5, 0x78, 0x29, 0x8C, 0x24, 0x80, 0x00}},  // a body slider's or the skeleton's
    {0x05177610, 8, true, {0x48, 0x8B, 0x81, 0x50, 0x01, 0x00, 0x00, 0xC3}},  // hair: handler +0x150: the appearance
    {0x05B56080, 16, true, {0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xCE, 0xC7, 0x41, 0x08, 0x00, 0x00}},  // a look by its number
};

bool sane(const View& v) { return v.base >= 0x10000 && v.size && v.read && v.runs; }
// An address inside the copy, N bytes from it included. The place in it, or -1.
int64_t inside(const View& v, uint64_t at, size_t n) {
    if (at < v.base || at - v.base >= v.size || n > v.size - (at - v.base)) return -1;
    return int64_t(at - v.base);
}
std::string hex(const uint8_t* b, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) s += util::fmt("%s%02X", i ? " " : "", b[i]);
    return s;
}
// A jump of any kind that's five bytes long at a routine's start (another mod's hook, too), the rest untouched.
bool jumpedOver(const View& v, uint32_t rva, const uint8_t* sig, size_t n) {
    uint8_t now[32];
    if (n < 8 || n > sizeof now || !v.read(v.base + rva, now, n) || now[0] != 0xE9 || memcmp(now + 5, sig + 5, n - 5) != 0) return false;
    int32_t rel;
    memcpy(&rel, now + 1, 4);
    return v.runs(v.base + rva + 5 + int64_t(rel));
}
}  // namespace

uint64_t relay(const View& v, uint32_t rva) {
    if (!sane(v)) return 0;
    uint8_t jump[5], stub[16];
    if (inside(v, v.base + rva, sizeof jump) < 0 || !v.read(v.base + rva, jump, sizeof jump) || jump[0] != 0xE9) return 0;
    int32_t rel;
    memcpy(&rel, jump + 1, 4);
    const uint64_t at = v.base + rva + 5 + int64_t(rel);
    if (inside(v, at, sizeof stub) < 0 || !v.read(at, stub, sizeof stub) || stub[0] != 0xFF || stub[1] != 0x25 || !v.runs(at)) return 0;
    for (size_t i = 6; i < sizeof stub; ++i)
        if (stub[i] != 0xCC) return 0;
    memcpy(&rel, stub + 2, 4);
    const uint64_t slot = at + 6 + int64_t(rel);
    uint64_t to = 0;
    if (inside(v, slot, 8) < 0 || (slot - v.base) % 8 || !v.read(slot, &to, 8) || !to || !v.runs(to)) return 0;
    return to;
}

bool same(const View& v, uint32_t rva, const uint8_t* sig, size_t n) {
    uint8_t now[32];
    if (!sane(v) || !n || n > sizeof now || inside(v, v.base + rva, n) < 0 || !v.read(v.base + rva, now, n)) return false;
    if (memcmp(now, sig, n) == 0) return true;
    return n >= 8 && memcmp(now + 5, sig + 5, n - 5) == 0 && relay(v, rva) != 0;  // three bytes of the routine left, at least
}

bool known(const View& v, uint32_t build, uint32_t size, std::string* why) {
    std::string w;
    if (!why) why = &w;
    if (build != kBuild) { *why = "another number"; return false; }
    if (size == kSize) return true;
    if (size < kSize) { *why = "smaller than 1.0.2.1"; return false; }
    if (!sane(v)) { *why = "it can't be read"; return false; }
    int jumps = 0, other = 0;
    std::string off;
    for (const Place& p : kPlaces) {
        uint8_t now[17] = {};
        const bool got = inside(v, v.base + p.rva, p.n) >= 0 && v.read(v.base + p.rva, now, p.n);
        if (got && memcmp(now, p.b, p.n) == 0) continue;
        if (got && p.start && same(v, p.rva, p.b, p.n)) { ++jumps; continue; }
        if (got && p.start && jumpedOver(v, p.rva, p.b, p.n)) { ++jumps; continue; }
        if (++other <= 3) off += util::fmt("%sgame+%X is %s, not %s", off.empty() ? "" : "; ", p.rva, got ? hex(now, p.n).c_str() : "unreadable", hex(p.b, p.n).c_str());
    }
    const int all = int(sizeof kPlaces / sizeof kPlaces[0]);
    if (other) { *why = util::fmt("%d of %d places aren't 1.0.2.1's: %s", other, all, off.c_str()); return false; }
    *why = util::fmt("all %d places are 1.0.2.1's, %d of them behind a jump", all, jumps);
    return true;
}

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
bool readGame(uint64_t at, void* out, size_t n) {
    __try {
        memcpy(out, reinterpret_cast<const void*>(at), n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}
bool runsGame(uint64_t at) {
    MEMORY_BASIC_INFORMATION mi;
    return at >= 0x10000 && VirtualQuery(reinterpret_cast<const void*>(at), &mi, sizeof mi) && mi.State == MEM_COMMIT && !(mi.Protect & PAGE_GUARD) &&
           (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
}
}  // namespace
View game() {
    static View v;
    if (v.size) return v;
    View n;
    n.base = reinterpret_cast<uint64_t>(getGameBase());
    n.read = readGame, n.runs = runsGame;
    uint32_t pe = 0;
    if (n.base < 0x10000 || !readGame(n.base + 0x3C, &pe, 4) || pe < 0x40 || pe > 0x1000 || !readGame(n.base + pe + 0x18 + 0x38, &n.size, 4)) return View{};
    return v = n;
}
#else
View game() { return View{}; }  // the simulator: no game in memory
#endif

bool same(uint64_t rva, const uint8_t* sig, size_t n) { return same(game(), uint32_t(rva), sig, n); }

namespace {
struct Answer { uint32_t build = 0, size = 0; bool asked = false, known = false; std::string why; } g_answer;
const Answer& answer(uint32_t build, uint32_t size) {
    if (!g_answer.asked || g_answer.build != build || g_answer.size != size) {
        g_answer = Answer{build, size, true, false, ""};
        g_answer.known = known(game(), build, size, &g_answer.why);
    }
    return g_answer;
}
}  // namespace
bool known(uint32_t build, uint32_t size) {
    if (build == kBuild && size == kSize) return true;
    return answer(build, size).known;
}
std::string text(uint32_t build, uint32_t size) {
    const std::string head = util::fmt("game image: number %u, %u bytes: ", build, size);
    if (build == kBuild && size == kSize) return head + "1.0.2.1 as the menu knows it";
    const Answer& a = answer(build, size);
    if (a.known) return head + util::fmt("a runner's own copy of 1.0.2.1, %u bytes larger, with everything where the menu knows it (%s)", size - kSize, a.why.c_str());
    return head + util::fmt("NOT the 1.0.2.1 the menu knows (%s): body sliders and clothes are off, the rest goes by the game's own commands", a.why.c_str());
}
#ifdef OBM_TEST
size_t testPlaces(const TestPlace** out) {
    static std::vector<TestPlace> all;
    if (all.empty())
        for (const Place& p : kPlaces) all.push_back({p.rva, p.n, p.b, p.start});
    *out = all.data();
    return all.size();
}
#endif
}  // namespace gameimage
