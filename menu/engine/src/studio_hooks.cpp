// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: our answer in front of one of the game's script commands (see studio_hooks.h).
//
// Credits: that these commands all start alike, and with what, is from the engine this menu is built on (MIT licence, see
// menu/engine/LICENSE), its pull request #446 by D-E-N-U.
#include "studio_hooks.h"

#include "obm_engine.h"

#include <atomic>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <vector>

#if defined(__linux__)
#include <sys/mman.h>
#endif

namespace gatehook {
namespace {
constexpr size_t kGate = 64;  // +0 jmp [+10h]; +10h where it leads; +18h what was there before; +20h the moved instructions and the way back
constexpr size_t kPage = 0x1000;

int32_t rel(const uint8_t* b) {
    int32_t v;
    memcpy(&v, b, 4);
    return v;
}
}  // namespace

std::string hex(const uint8_t* b, size_t n) {
    std::string s;
    for (size_t i = 0; i < n; ++i) s += util::fmt("%s%02X", i ? " " : "", b[i]);
    return s;
}
// The game's own: one to four pushes, sub rsp, cmp dword [rcx+10h], 0; mov rsi, rcx; js. The pushes and the sub are moved: five bytes at
// least, whole instructions that work from anywhere.
Look look(const uint8_t* b, uint64_t at, uint64_t (*slot)(uint64_t)) {
    Look l;
    int i = 0;
    while (i < 4 && (b[i] == 0x56 || b[i] == 0x57 || b[i] == 0x53 || b[i] == 0x55)) ++i;
    static const uint8_t kThen[] = {0x83, 0x79, 0x10, 0x00, 0x48, 0x89, 0xCE};
    if (i && b[i] == 0x48 && b[i + 1] == 0x83 && b[i + 2] == 0xEC && memcmp(b + i + 4, kThen, sizeof kThen) == 0 &&
        (b[i + 11] == 0x78 || (b[i + 11] == 0x0F && b[i + 12] == 0x88))) {
        l.start = Start::Own, l.moved = i + 4;
        return l;
    }
    // Functions of the game that aren't script commands (four of studio_pieces.cpp, one of weather.cpp). ViceHook answers for them where it can; the ViceHook that
    // comes with VISE before 1.1 says no to every hook (Hanna, 28 Dec: 4,830 clothes instead of 33,032). Known by these bytes only: what's moved of them
    // works from anywhere, a short "je" apart.
    struct Known { uint8_t size, moved, branch, b[16], rip, one; };
    static const Known kKnown[] = {
        {13, 7, 0, {0x0F, 0xB6, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0xC1, 0xE1, 0x04, 0x48, 0x03, 0x0D}},                    // a piece's definition: movzx eax, cl; lea rcx, [rax+rax*2]
        {16, 6, 4, {0x56, 0x53, 0x85, 0xD2, 0x74, 0x78, 0x83, 0x79, 0x04, 0x00, 0x74, 0x76, 0x44, 0x8B, 0x09, 0x45}},  // on the unlock list: push, push, test edx, edx; je
        {16, 7, 0, {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x71, 0x28, 0x48, 0x89, 0xCB, 0x89, 0xD7}},  // its flags there: three pushes, sub rsp
        {16, 6, 0, {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x78}},  // the game's texts: pushes (VISE 1.2 has its own change 25 bytes in)
        {16, 7, 0, {0x48, 0x8B, 0x0D, 0x41, 0x2C, 0x9E, 0x03, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x49, 0x01, 0x00, 0x00}, 3, 1},  // the snow's distances packed (weather.cpp): mov rcx, [rip+39E2C41h]
    };
    for (const Known& k : kKnown)
        if (!memcmp(b, k.b, k.size)) return l.start = Start::Own, l.moved = k.moved, l.branch = k.branch, l.plain = true, l.rip = k.rip, l.one = k.one != 0, l;
    // Jumps of five bytes or more, so ours fits in the first one: whoever put it there writes all of it back when they go
    if (b[0] == 0xE9) l.to = at + 5 + uint64_t(int64_t(rel(b + 1)));
    else if (b[0] == 0xFF && b[1] == 0x25) l.to = slot(at + 6 + uint64_t(int64_t(rel(b + 2))));
    else if (b[0] == 0x48 && b[1] == 0xFF && b[2] == 0x25) l.to = slot(at + 7 + uint64_t(int64_t(rel(b + 3))));
    else if ((b[0] == 0x48 && b[1] >= 0xB8 && b[1] <= 0xBF && b[10] == 0xFF && b[11] == 0xE0 + (b[1] - 0xB8)) ||
             (b[0] == 0x49 && b[1] >= 0xB8 && b[1] <= 0xBF && b[10] == 0x41 && b[11] == 0xFF && b[12] == 0xE0 + (b[1] - 0xB8)))
        memcpy(&l.to, b + 2, 8);
    if (l.to) l.start = Start::Jump;
    return l;
}

// ---- Memory ------------------------------------------------------------------------------------------------------------------
namespace {
#if defined(_WIN32) && defined(_MSC_VER)
bool canRead(uint64_t p, size_t n, bool runs) {
    if (p < 0x10000 || p + n < p) return false;
    MEMORY_BASIC_INFORMATION mi;
    for (uint64_t q = p & ~0xFFFull; q < p + n; q += 0x1000)
        if (!VirtualQuery(reinterpret_cast<void*>(q), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) ||
            !(mi.Protect & (runs ? 0xF0 : 0xEE)))
            return false;
    return true;
}
void* pageAt(uint64_t at) { return VirtualAlloc(reinterpret_cast<void*>(at), kPage, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE); }
void dropPage(void* p) { VirtualFree(p, 0, MEM_RELEASE); }
bool openPage(uint64_t at, DWORD* old) { return VirtualProtect(reinterpret_cast<void*>(at), 8, PAGE_EXECUTE_READWRITE, old) != 0; }
// Eight bytes while every other thread of the game is held and none is in the middle of them
bool writeHeld(uint64_t at, const uint8_t* b) {
    for (int i = 0; i < 20; ++i) {
        const int r = bodyshape::patchHeld(at, b, 8);
        if (r >= 0) return util::log("studio: put in with %d threads held", r), true;
        if (r != -2) return util::log("studio: it can't be put in (%d)", r), false;
        Sleep(1);  // one was just there
    }
    return util::log("studio: it can't be put in: the game is always there"), false;
}
void shutPage(uint64_t at, DWORD old) {
    DWORD tmp = 0;
    VirtualProtect(reinterpret_cast<void*>(at), 8, old, &tmp);
    FlushInstructionCache(GetCurrentProcess(), reinterpret_cast<void*>(at), 8);
}
// Whose memory an address is in, along up to six jumps: the first module that isn't the game itself. "": no module's.
std::string ownerOf(uint64_t at, uint64_t base) {
    std::string way;
    for (int hop = 0; hop < 6 && canRead(at, 16, true); ++hop) {
        HMODULE m = nullptr;
        if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, reinterpret_cast<LPCWSTR>(at), &m) && m &&
            reinterpret_cast<uint64_t>(m) != base) {
            wchar_t path[MAX_PATH] = {};
            if (!GetModuleFileNameW(m, path, MAX_PATH)) return way + "a module without a name";
            const std::string full = util::toUtf8(path);
            return full.substr(full.find_last_of("\\/") + 1);
        }
        uint8_t b[24] = {};
        memcpy(b, reinterpret_cast<const void*>(at), 16);
        const Look l = look(b, at, [](uint64_t s) -> uint64_t { return canRead(s, 8, false) ? *reinterpret_cast<const uint64_t*>(s) : 0; });
        if (l.start != Start::Jump) break;
        at = l.to;
    }
    return "";
}
#else
using DWORD_ = unsigned;
#if defined(OBM_TEST) && defined(__linux__)
bool canRead(uint64_t p, size_t, bool) { return p >= 0x10000; }
void* pageAt(uint64_t at) {
    void* p = mmap(reinterpret_cast<void*>(at), kPage, PROT_READ | PROT_WRITE | PROT_EXEC, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    return p == MAP_FAILED ? nullptr : p;
}
void dropPage(void* p) { munmap(p, kPage); }
#else
bool canRead(uint64_t, size_t, bool) { return false; }
void* pageAt(uint64_t) { return nullptr; }
void dropPage(void*) {}
#endif
bool openPage(uint64_t, DWORD*) { return true; }
void shutPage(uint64_t, DWORD) {}
bool writeHeld(uint64_t at, const uint8_t* b) { return memcpy(reinterpret_cast<void*>(at), b, 8), true; }
std::string ownerOf(uint64_t, uint64_t) { return ""; }
#endif
uint64_t slotRead(uint64_t s) { return canRead(s, 8, false) ? *reinterpret_cast<const uint64_t*>(s) : 0; }

struct Near { uint8_t* page; size_t used; };
std::vector<Near> g_pages;
std::mutex g_pagesMx;  // the snow's goes in from a thread of its own
bool reaches(uint64_t from, uint64_t to) { return std::llabs(int64_t(to) - int64_t(from + 5)) < 0x7FFF0000ll; }
uint8_t* newGate(uint64_t at) {
    std::lock_guard<std::mutex> lk(g_pagesMx);
    for (Near& n : g_pages)
        if (n.used + kGate <= kPage && reaches(at, uint64_t(n.page))) return n.page + (n.used += kGate) - kGate;
    const uint64_t start = at & ~0xFFFFull;
    for (uint64_t d = 0x10000; d < 0x7FF00000ull; d += 0x10000)
        for (const uint64_t a : {start - d, start + d}) {
            if (a < 0x10000 || a > 0x7FFFFFFEFFFFull) continue;
            void* p = pageAt(a);
            if (!p) continue;
            if (!reaches(at, uint64_t(p))) { dropPage(p); continue; }
            g_pages.push_back({static_cast<uint8_t*>(p), kGate});
            return static_cast<uint8_t*>(p);
        }
    return nullptr;
}
std::atomic<uint64_t>& cell(uint8_t* gate, size_t off) { return *reinterpret_cast<std::atomic<uint64_t>*>(gate + off); }
// Eight bytes in one go: a thread that comes by sees the old start or the new one, never half of each. The commands' addresses are
// multiples of 16.
bool write8(uint64_t at, const uint8_t* b) {
    uint64_t v;
    memcpy(&v, b, 8);
    DWORD old = 0;
    if ((at & 7) || !openPage(at, &old)) return false;
    reinterpret_cast<std::atomic<uint64_t>*>(at)->store(v, std::memory_order_seq_cst);
    shutPage(at, old);
    return true;
}
void say(const Hook& h, const char* f, ...) {
    char line[512];
    va_list ap;
    va_start(ap, f);
    vsnprintf(line, sizeof line, f, ap);
    va_end(ap);
    if (h.notes) *h.notes += (h.notes->empty() ? "" : "; ") + std::string(line);
    else util::log("studio: %s", line);
}
}  // namespace

bool still(const Hook& h) { return h.in && canRead(h.at, 8, true) && memcmp(reinterpret_cast<const void*>(h.at), h.now, 5) == 0; }

bool put(Hook& h, uint64_t base, std::string* why) {
    if (h.in && still(h)) return true;
    if (h.in) takeOut(h);  // something else is there now: a new gate in front of it, the old one passes through
    h.at = base + h.rva;
    uint8_t b[24] = {};
    if (!base || !canRead(h.at, sizeof b, true)) return say(h, "%s (game+0x%X) can't be read", h.what, h.rva), *why = "this copy of the game isn't one it knows", false;
    memcpy(b, reinterpret_cast<const void*>(h.at), sizeof b);
    const Look l = look(b, h.at, slotRead);
    const std::string owner = l.start == Start::Jump ? ownerOf(l.to, base) : "";
    const bool inGame = l.to >= base && l.to - base < gameimage::kSize;
    say(h, "%s (game+0x%X) starts with %s: %s", h.what, h.rva, hex(b, sizeof b).c_str(),
              l.start == Start::Own ? "the game's own"
              : l.start == Start::Unknown ? "not known"
                                          : util::fmt("a jump to %llX%s, %s", (unsigned long long)l.to, inGame ? " (in the game's own copy)" : "",
                                                      owner.empty() ? "whose isn't known" : owner.c_str()).c_str());
    if (l.start == Start::Unknown) return *why = "the game's code isn't as it should be there: another mod changed it, or this copy of the game is another one", false;
    if (l.start == Start::Jump && !canRead(l.to, 1, true)) return *why = (owner.empty() ? std::string("another mod") : owner) + " is in the way", false;
    if (!(h.gate = newGate(h.at))) return say(h, "no memory near the game for it"), *why = "there's no memory for it near the game", false;
    uint8_t* const g = h.gate;
    memset(g, 0xCC, kGate);
    const uint8_t lead[6] = {0xFF, 0x25, 0x0A, 0, 0, 0};  // jmp [rip+0Ah]: +10h
    memcpy(g, lead, 6);
    uint64_t before = l.to;
    if (l.start == Start::Own) {
        uint8_t* t = g + 0x20;
        size_t n = size_t(l.moved);
        memcpy(t, b, n);
        if (l.branch) {  // je, two bytes: the same with room for the longer way
            n = size_t(l.branch) + 6;
            const uint64_t goal = h.at + uint64_t(l.branch) + 2 + uint64_t(int64_t(int8_t(b[l.branch + 1])));
            const int64_t way = int64_t(goal) - int64_t(uint64_t(t) + n);
            if (way > 0x7FFFFFFFll || way < -0x7FFFFFFFll) return say(h, "no memory near enough for %s", h.what), *why = "there's no memory for it near the game", false;
            const int32_t rel32 = int32_t(way);
            t[l.branch] = 0x0F, t[l.branch + 1] = 0x84;
            memcpy(t + l.branch + 2, &rel32, 4);
        }
        if (l.rip) {  // the same place, seen from the new one
            const uint64_t goal = h.at + uint64_t(l.rip) + 4 + uint64_t(int64_t(rel(b + l.rip)));
            const int64_t way = int64_t(goal) - int64_t(uint64_t(t) + uint64_t(l.rip) + 4);
            if (way > 0x7FFFFFFFll || way < -0x7FFFFFFFll) return say(h, "no memory near enough for %s", h.what), *why = "there's no memory for it near the game", false;
            const int32_t rel32 = int32_t(way);
            memcpy(t + l.rip, &rel32, 4);
        }
        const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(t + n, jmp, 6);
        const uint64_t back = h.at + uint64_t(l.moved);
        memcpy(t + n + 6, &back, 8);
        before = reinterpret_cast<uint64_t>(t);
    }
    cell(g, 0x18).store(before);
    cell(g, 0x10).store(before);
#if defined(_WIN32) && defined(_MSC_VER)
    FlushInstructionCache(GetCurrentProcess(), g, kGate);
#endif
    *h.before = reinterpret_cast<void (*)(void*)>(before);
    memcpy(h.was, b, 8);
    memcpy(h.now, b, 8);
    h.now[0] = 0xE9;
    const int32_t to = int32_t(int64_t(uint64_t(g)) - int64_t(h.at + 5));
    memcpy(h.now + 1, &to, 4);
    if (l.plain && !l.one ? !writeHeld(h.at, h.now) : !write8(h.at, h.now)) return say(h, "%s can't be written to", h.what), *why = "the game's code can't be changed on this setup", false;
    h.over = l.start == Start::Jump;
    return h.in = true;
}
void on(Hook& h, bool yes) {
    if (h.gate) cell(h.gate, 0x10).store(yes && h.in ? reinterpret_cast<uint64_t>(h.ours) : cell(h.gate, 0x18).load());
}
void takeOut(Hook& h) {
    if (!h.in) return;
    on(h, false);
    if (still(h)) {
        // Only our five bytes were ours: whatever is behind them now stays
        uint8_t b[8];
        memcpy(b, reinterpret_cast<const void*>(h.at), 8);
        memcpy(b, h.was, 5);
        write8(h.at, b);
    } else {
        say(h, "%s was changed by something else meanwhile: ours only passes through now", h.what);
    }
    h.in = false;
}
#if defined(OBM_TEST) || (defined(_WIN32) && defined(_MSC_VER))
#if defined(__linux__)
#define OBM_GAMECALL __attribute__((ms_abi))
#else
#define OBM_GAMECALL
#endif
namespace {
using Three = uint64_t(OBM_GAMECALL*)(uint64_t, uint64_t, uint64_t);
Three g_three[4] = {};
template <int I> uint64_t OBM_GAMECALL threeOurs(uint64_t a, uint64_t b, uint64_t c) { return g_three[I](a, b, c) + 1000; }
}  // namespace
bool snowTest(uint8_t* mem, std::string* out) {
    // As the game has it (weather.cpp): it reads what's 39E2C41h on, here in a place of the test, and ends at once when that's null
    static const uint8_t kHead[] = {0x48, 0x8B, 0x0D, 0x41, 0x2C, 0x9E, 0x03, 0x48, 0x85, 0xC9, 0x0F, 0x84, 0x49, 0x01, 0x00, 0x00};
    static const uint8_t kSome[] = {0x48, 0x8D, 0x81, 7, 0, 0, 0, 0xC3}, kNone[] = {0xB8, 3, 0, 0, 0, 0xC3};
    memset(mem, 0xCC, 0x200);
    memcpy(mem, kHead, sizeof kHead), memcpy(mem + sizeof kHead, kSome, sizeof kSome), memcpy(mem + sizeof kHead + 0x149, kNone, sizeof kNone);
    uint8_t* const far_ = mem + 7 + 0x39E2C41;  // the caller's memory is that long
    const auto call = [&] { return reinterpret_cast<Three>(reinterpret_cast<void*>(mem))(0, 0, 0); };
    const auto is = [&](uint64_t more) {
        const uint64_t some = 0x1000, none = 0;
        memcpy(far_, &some, 8);
        const bool a = call() == 0x1007 + more;
        memcpy(far_, &none, 8);
        return a && call() == 3 + more;
    };
    if (!is(0)) return *out = "the stand-in doesn't run", false;
    const std::vector<uint8_t> was(mem, mem + 0x200);
    std::string why, notes;
    for (int round = 0; round < 12; ++round) {
        Hook h{0, reinterpret_cast<void (*)(void*)>(&threeOurs<0>), reinterpret_cast<void (**)(void*)>(&g_three[0]), "the snow's stand-in"};
        h.notes = &notes;
        if (!put(h, reinterpret_cast<uint64_t>(mem), &why)) return *out = "not taken: " + why, false;
        if (!is(0)) return *out = "put in: it should lead straight on", false;
        on(h, true);
        if (!is(1000)) return *out = "switched on: ours and then the game's should run", false;
        takeOut(h);
        if (!is(0) || memcmp(mem, was.data(), was.size())) return *out = "taken out: not as it was", false;
    }
    if (notes.find("the game's own") == std::string::npos) return *out = "it should be known as the game's own", false;
    return true;
}
bool plainTest(uint8_t* mem, std::string* out) {
    // What comes after the known bytes is made up: enough to see that everything arrives and comes back
    const std::vector<uint8_t> code[4] = {
        {0x0F, 0xB6, 0xC1, 0x48, 0x8D, 0x0C, 0x40, 0xC1, 0xE1, 0x04, 0x48, 0x03, 0x0D, 0x2F, 0, 0, 0, 0x48, 0x8D, 0x04, 0x11, 0xC3},  // body * 48 + what's 40h up + item
        {0x56, 0x53, 0x85, 0xD2, 0x74, 0x78, 0x83, 0x79, 0x04, 0x00, 0x74, 0x76, 0x44, 0x8B, 0x09, 0x45, 0x85, 0xC9, 0xB8, 7, 0, 0, 0, 0x5B, 0x5E, 0xC3},  // no item: 3 (by the "je"); else 7
        {0x56, 0x57, 0x53, 0x48, 0x83, 0xEC, 0x20, 0x48, 0x8D, 0x71, 0x28, 0x48, 0x89, 0xCB, 0x89, 0xD7, 0x48, 0x8D, 0x04, 0x3E, 0x48, 0x83, 0xC4, 0x20, 0x5B, 0x5F, 0x5E, 0xC3},  // where + 28h + item
        {0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53, 0x48, 0x83, 0xEC, 0x78, 0x48, 0x8D, 0x04, 0x11, 0x48, 0x83, 0xC4, 0x78, 0x5B, 0x5D, 0x5F, 0x5E,
         0x41, 0x5C, 0x41, 0x5D, 0x41, 0x5E, 0x41, 0x5F, 0xC3},  // file + key
    };
    for (int i = 0; i < 4; ++i) memset(mem + 0x100 * i, 0xCC, 0x100), memcpy(mem + 0x100 * i, code[i].data(), code[i].size());
    const uint64_t five = 5;
    memcpy(mem + 0x40, &five, 8);
    const uint8_t none[] = {0xB8, 3, 0, 0, 0, 0x5B, 0x5E, 0xC3};  // where the "je" goes, +7Eh
    memcpy(mem + 0x100 + 0x7E, none, sizeof none);
    alignas(8) static const uint32_t full[4] = {1, 1, 0, 0};
    const uint64_t list = reinterpret_cast<uint64_t>(full), base = reinterpret_cast<uint64_t>(mem);
    const auto at = [&](int i) { return reinterpret_cast<Three>(reinterpret_cast<void*>(mem + 0x100 * i)); };
    const auto right = [&](uint64_t more, int on) {  // on: how many of the three answer with ours
        const auto plus = [&](int i) { return i < on ? more : 0; };
        return at(0)(0x101, 70, 0) == 48 + 5 + 70 + plus(0) && at(1)(list, 9, 0) == 7 + plus(1) && at(1)(list, 0, 0) == 3 + plus(1) && at(2)(4096, 8, 0) == 4096 + 40 + 8 + plus(2) && at(3)(4096, 9, 0) == 4096 + 9 + plus(3);
    };
    if (!right(0, 0)) return *out = "the stand-ins don't run", false;
    const std::vector<uint8_t> was(mem, mem + 0x400);
    void (*const ours[4])(void*) = {reinterpret_cast<void (*)(void*)>(&threeOurs<0>), reinterpret_cast<void (*)(void*)>(&threeOurs<1>), reinterpret_cast<void (*)(void*)>(&threeOurs<2>), reinterpret_cast<void (*)(void*)>(&threeOurs<3>)};
    std::string why;
    for (int round = 0; round < 12; ++round) {
        Hook h[4];
        for (int i = 0; i < 4; ++i) h[i] = Hook{uint32_t(0x100 * i), ours[i], reinterpret_cast<void (**)(void*)>(&g_three[i]), "a stand-in"};
        for (int i = 0; i < 4; ++i) {
            if (!put(h[i], base, &why)) return *out = util::fmt("no. %d isn't taken: %s", i, why.c_str()), false;
            if (!right(1000, i)) return *out = util::fmt("no. %d put in: it should lead straight on", i), false;
            on(h[i], true);
            if (!right(1000, i + 1)) return *out = util::fmt("no. %d switched on: ours and then the game's should run", i), false;
        }
        for (Hook& x : h) takeOut(x);
        if (!right(0, 0) || memcmp(mem, was.data(), was.size())) return *out = "taken out: not as it was", false;
    }
    return true;
}
#endif
}  // namespace gatehook
