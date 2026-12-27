// Outfit & Body Manager 2.0.0 beta 4 - Lock Controls: the menu's own small stub that keeps a pad's two triggers from the game
// (pads.cpp puts it in front of the pad filter the first time the controls are locked, never before). A header of its own, so
// tests/menu/lock_stub_test.cpp can run these very bytes with Windows' calling convention.
//
// With its data block d (its address in the three zeroed imm64 fields): r = d->orig(self, out); if r is true, out isn't null and
// GetTickCount64() < d->until, the eight bytes at out + 4 (GameInputGamepadState's leftTrigger and rightTrigger) are 0. Returns r.
//   push rsi / push rbx / sub rsp,28h / mov rsi,rdx / mov r10,d / call [r10] / mov ebx,eax / test bl,bl / je done / test rsi,rsi /
//   je done / mov r10,d / call [r10+10h] / mov r10,d / cmp rax,[r10+8] / jae done / xor r11d,r11d / mov [rsi+4],r11 /
//   done: mov eax,ebx / add rsp,28h / pop rbx / pop rsi / ret
#pragma once
#include <cstddef>
#include <cstdint>
namespace pads {
const unsigned char kLockStub[] = {
    0x56, 0x53, 0x48, 0x83, 0xEC, 0x28, 0x48, 0x89, 0xD6, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x41,
    0xFF, 0x12, 0x89, 0xC3, 0x84, 0xDB, 0x74, 0x2A, 0x48, 0x85, 0xF6, 0x74, 0x25, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x41, 0xFF, 0x52, 0x10, 0x49, 0xBA, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x49, 0x3B, 0x42,
    0x08, 0x73, 0x07, 0x45, 0x31, 0xDB, 0x4C, 0x89, 0x5E, 0x04, 0x89, 0xD8, 0x48, 0x83, 0xC4, 0x28, 0x5B, 0x5E, 0xC3};
const size_t kLockStubImm[3] = {11, 35, 49};
struct LockData {
    void* orig;               // +0  what was in the slot: the pad filter, or the reading's own
    volatile uint64_t until;  // +8  the triggers read 0 while GetTickCount64() is below this
    void* now;                // +16 GetTickCount64
    uint32_t magic;           // +24
};
static_assert(offsetof(LockData, until) == 8 && offsetof(LockData, now) == 16, "the stub reads these offsets");
constexpr uint32_t kLockMagic = 0x4C4B424F;  // "OBKL"
}  // namespace pads
