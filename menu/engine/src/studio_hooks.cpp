// Outfit & Body Manager 2.0.0 beta - Solace Clothing Studio: our answer in front of one of the game's script commands (see studio_hooks.h).
//
// Credits: that these commands all start alike, and with what, is from the engine this menu is built on (MIT licence, see
// menu/engine/LICENSE), its pull request #446 by D-E-N-U.
#include "studio_hooks.h"

#include "obm_engine.h"

#include <atomic>
#include <cstdlib>
#include <cstring>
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
std::string ownerOf(uint64_t, uint64_t) { return ""; }
#endif
uint64_t slotRead(uint64_t s) { return canRead(s, 8, false) ? *reinterpret_cast<const uint64_t*>(s) : 0; }

struct Near { uint8_t* page; size_t used; };
std::vector<Near> g_pages;
bool reaches(uint64_t from, uint64_t to) { return std::llabs(int64_t(to) - int64_t(from + 5)) < 0x7FFF0000ll; }
uint8_t* newGate(uint64_t at) {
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
}  // namespace

bool still(const Hook& h) { return h.in && canRead(h.at, 8, true) && memcmp(reinterpret_cast<const void*>(h.at), h.now, 5) == 0; }

bool put(Hook& h, uint64_t base, std::string* why) {
    if (h.in && still(h)) return true;
    if (h.in) takeOut(h);  // something else is there now: a new gate in front of it, the old one passes through
    h.at = base + h.rva;
    uint8_t b[24] = {};
    if (!base || !canRead(h.at, sizeof b, true)) return util::log("studio: %s (game+0x%X) can't be read", h.what, h.rva), *why = "this copy of the game isn't one it knows", false;
    memcpy(b, reinterpret_cast<const void*>(h.at), sizeof b);
    const Look l = look(b, h.at, slotRead);
    const std::string owner = l.start == Start::Jump ? ownerOf(l.to, base) : "";
    const bool inGame = l.to >= base && l.to - base < gameimage::kSize;
    util::log("studio: %s (game+0x%X) starts with %s: %s", h.what, h.rva, hex(b, sizeof b).c_str(),
              l.start == Start::Own ? "the game's own"
              : l.start == Start::Unknown ? "not known"
                                          : util::fmt("a jump to %llX%s, %s", (unsigned long long)l.to, inGame ? " (in the game's own copy)" : "",
                                                      owner.empty() ? "whose isn't known" : owner.c_str()).c_str());
    if (l.start == Start::Unknown) return *why = "the game's code isn't as it should be there: another mod changed it, or this copy of the game is another one", false;
    if (l.start == Start::Jump && !canRead(l.to, 1, true)) return *why = (owner.empty() ? std::string("another mod") : owner) + " is in the way", false;
    if (!(h.gate = newGate(h.at))) return util::log("studio: no memory near the game for it"), *why = "there's no memory for it near the game", false;
    uint8_t* const g = h.gate;
    memset(g, 0xCC, kGate);
    const uint8_t lead[6] = {0xFF, 0x25, 0x0A, 0, 0, 0};  // jmp [rip+0Ah]: +10h
    memcpy(g, lead, 6);
    uint64_t before = l.to;
    if (l.start == Start::Own) {
        uint8_t* t = g + 0x20;
        memcpy(t, b, size_t(l.moved));
        const uint8_t jmp[6] = {0xFF, 0x25, 0, 0, 0, 0};
        memcpy(t + l.moved, jmp, 6);
        const uint64_t back = h.at + uint64_t(l.moved);
        memcpy(t + l.moved + 6, &back, 8);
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
    if (!write8(h.at, h.now)) return util::log("studio: %s can't be written to", h.what), *why = "the game's code can't be changed on this setup", false;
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
        util::log("studio: %s was changed by something else meanwhile: ours only passes through now", h.what);
    }
    h.in = false;
}
}  // namespace gatehook
