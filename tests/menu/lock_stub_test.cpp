// 2.0.0 beta 4: the bytes Lock Controls puts in front of the pad filter (menu/engine/src/pad_lock_stub.h), run for real on this
// machine with Windows' calling convention: what it gives back, what it changes and what it leaves. x86-64 Linux, no game.
#include "pad_lock_stub.h"

#include <cstdio>
#include <cstring>
#include <sys/mman.h>

#define WINCALL __attribute__((ms_abi))
struct PadState { uint32_t buttons; float lt, rt, lx, ly, rx, ry; };
static uint64_t g_time = 1000;
static int g_calls = 0;
static bool g_answer = true;
static void* g_self = nullptr;
WINCALL static uint64_t now() { return g_time; }
WINCALL static bool original(void* self, PadState* out) {
    ++g_calls, g_self = self;
    if (out) *out = {0xFFFF, 0.8f, 0.9f, -1.f, 0.5f, 0.25f, -0.75f};
    return g_answer;
}
static int g_fail = 0, g_pass = 0;
static void check(bool ok, const char* what) { printf("  %s  %s\n", ok ? "ok  " : "FAIL", what); ok ? ++g_pass : ++g_fail; }

int main() {
    printf("== the lock's stub, run\n");
    pads::LockData d{};
    d.orig = reinterpret_cast<void*>(&original), d.now = reinterpret_cast<void*>(&now), d.magic = pads::kLockMagic;
    auto* code = static_cast<unsigned char*>(mmap(nullptr, 4096, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    std::memcpy(code, pads::kLockStub, sizeof pads::kLockStub);
    void* at = &d;
    for (size_t i : pads::kLockStubImm) std::memcpy(code + i, &at, 8);
    mprotect(code, 4096, PROT_READ | PROT_EXEC);
    auto fn = reinterpret_cast<bool(WINCALL*)(void*, PadState*)>(code);
    PadState s{};
    int self = 0;
    check(fn(&self, &s) && s.lt == 0.8f && s.rt == 0.9f && s.buttons == 0xFFFF && g_self == &self, "unlocked: what the pad says, untouched");
    d.until = 1400;
    check(fn(&self, &s) && s.lt == 0 && s.rt == 0, "locked: both triggers read 0");
    check(s.lx == -1.f && s.ly == 0.5f && s.rx == 0.25f && s.ry == -0.75f && s.buttons == 0xFFFF, "the sticks stay (and the buttons are the filter's under it)");
    g_time = 1400;
    check(fn(&self, &s) && s.lt == 0.8f, "past its time: the triggers are back by themselves");
    g_time = 1000, g_answer = false;
    check(!fn(&self, &s) && s.lt == 0.8f, "no reading: passed on as it is");
    g_answer = true;
    check(fn(&self, nullptr), "nowhere to write: nothing written");
    check(g_calls == 5, "the function under it is called once each time");
    // the registers a Windows function must keep: a loop with everything live in them around the call
    unsigned long long sum = 0;
    for (unsigned long long i = 1; i <= 1000; ++i) sum += i * (fn(&self, &s) ? 3 : 1);
    check(sum == 3ull * 500500, "called a thousand times in a row");
    printf("%d passed, %d failed\n", g_pass, g_fail);
    return g_fail != 0;
}
