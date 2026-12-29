// Outfit & Body Manager 2.0.0 beta 25 - when the game stands still, where it stands.
//
// Hanna's log, 29 Dec 00:29:37.977: the ped's face and body went on for the second time, and no line of anybody's after it; 46 s later
// Windows had its "not responding" window over the game. A log ends where the game stops, so it can't say what it stopped in.
//
// So a thread of its own looks twice a second whether the menu's fiber still gets its turn. When it hasn't for kLate seconds and Windows
// says the game's window doesn't answer (a loading screen and the pause menu do), it's written down: what the menu was doing, and the
// calls the script thread and the window's thread are in, as module+offset. Each of the two is held for as long as it takes to copy a
// piece of its stack and goes on; nothing is changed. At most kMost times a session; when the game comes back, that's said too.
#include "obm_engine.h"

#include <atomic>

namespace stall {
namespace {
std::atomic<const char*> g_at{""};
}
void at(const char* what) { g_at.store(what ? what : "", std::memory_order_relaxed); }

#if defined(_WIN32) && defined(_MSC_VER)
namespace {
constexpr double kLate = 5.0;
constexpr double kGone = 8.0;
constexpr int kMost = 3;
constexpr size_t kStack = 48 * 1024;
std::atomic<double> g_beat{0};
std::atomic<DWORD> g_script{0};
std::atomic<bool> g_stop{false}, g_runs{false};
std::atomic<uint64_t> g_job{0};  // the job that runs: a copy of its label, below
char g_jobText[2][64] = {};

struct Copy { uint64_t rip = 0, rsp = 0; size_t n = 0; };
uint64_t g_copy[kStack / 8];
// The thread is held only in here: nothing that could need one of its locks.
bool copyStack(DWORD id, Copy* c) {
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, id);
    if (!t) return false;
    bool ok = false;
    if (SuspendThread(t) != DWORD(-1)) {
        CONTEXT x;
        x.ContextFlags = CONTEXT_CONTROL;
        if (GetThreadContext(t, &x)) {
            c->rip = x.Rip, c->rsp = x.Rsp;
            SIZE_T got = 0;
            size_t want = kStack;
            while (want >= 0x400 && !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(x.Rsp & ~7ull), g_copy, want, &got)) want /= 2;
            c->n = want >= 0x400 ? size_t(got) / 8 : 0;
            ok = true;
        }
        ResumeThread(t);
    }
    CloseHandle(t);
    return ok;
}
// "game+4DA5740", "ntdll.dll+9F3B4", "" when it's no code.
std::string where(uint64_t p) {
    MEMORY_BASIC_INFORMATION mi;
    if (p < 0x10000 || !VirtualQuery(reinterpret_cast<void*>(p), &mi, sizeof mi) || mi.State != MEM_COMMIT || !(mi.Protect & 0xF0)) return "";
    const uint64_t game = reinterpret_cast<uint64_t>(getGameBase()), base = reinterpret_cast<uint64_t>(mi.AllocationBase);
    if (game && p >= game && p < game + gameimage::kSize) return util::fmt("game+%llX", (unsigned long long)(p - game));
    wchar_t path[MAX_PATH] = {};
    if (mi.Type != MEM_IMAGE || !GetModuleFileNameW(reinterpret_cast<HMODULE>(base), path, MAX_PATH)) return util::fmt("(%llX)", (unsigned long long)p);
    const std::wstring w = path;
    return util::fmt("%s+%llX", util::toUtf8(w.substr(w.find_last_of(L"\\/") + 1)).c_str(), (unsigned long long)(p - base));
}
bool afterCall(uint64_t p) {  // a return address: the bytes before it are a call
    uint8_t b[7] = {};
    SIZE_T got = 0;
    if (p < 0x10007 || !ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<void*>(p - 7), b, 7, &got) || got != 7) return false;
    if (b[2] == 0xE8) return true;
    for (int i = 0; i < 6; ++i)  // FF /2: 2 to 7 bytes
        if (b[i] == 0xFF && (b[i + 1] & 0x38) == 0x10) return true;
    return false;
}
void writeThread(const char* what, DWORD id) {
    Copy c;
    if (!id || !copyStack(id, &c)) return util::log("stall: %s: thread %lu can't be looked at", what, id);
    std::string s = where(c.rip);
    if (s.empty()) s = util::fmt("(%llX)", (unsigned long long)c.rip);
    int n = 0;
    for (size_t i = 0; i < c.n && n < 48; ++i) {
        if (g_copy[i] < 0x10000 || g_copy[i] > 0x7FFFFFFFFFFFull) continue;
        const std::string w = where(g_copy[i]);
        if (w.empty() || !afterCall(g_copy[i])) continue;
        s += " < " + w, ++n;
    }
    util::log("stall: %s (thread %lu): %s", what, id, s.c_str());
}
struct Find { DWORD pid; HWND w; };
BOOL CALLBACK mine(HWND w, LPARAM p) {
    Find* f = reinterpret_cast<Find*>(p);
    DWORD pid = 0;
    GetWindowThreadProcessId(w, &pid);
    if (pid != f->pid || !IsWindowVisible(w) || GetWindow(w, GW_OWNER)) return TRUE;
    RECT r{};
    if (!GetWindowRect(w, &r) || r.right - r.left < 320 || r.bottom - r.top < 200) return TRUE;
    f->w = w;
    return FALSE;
}
DWORD WINAPI watch(void* self) {
    static int said = 0;
    static double from = 0;
    HWND window = nullptr;  // found while all is well: a window that hangs may be hidden behind Windows' own
    while (!g_stop.load()) {
        Sleep(500);
        const double now = util::now(), beat = g_beat.load();
        if (beat <= 0) continue;
        if (now - beat < 1.0) {
            if (from > 0) util::log("stall: the game goes on again after %.1f s", now - from), from = 0;
            if (!window || !IsWindow(window)) {
                Find f{GetCurrentProcessId(), nullptr};
                EnumWindows(mine, reinterpret_cast<LPARAM>(&f));
                window = f.w;
            }
            continue;
        }
        // Nothing asks for the fiber any more and the window is fine: a pause, or this copy is being taken out (a hot reload), which this
        // thread would hold up. frame() starts it again.
        const bool hung = window && IsHungAppWindow(window);
        if (now - beat > (hung ? 60.0 : kGone)) break;
        if (from > 0 || now - beat < kLate || said >= kMost || !hung) continue;
        from = beat, ++said;
        const char* is = g_at.load();
        char job[64];
        memcpy(job, g_jobText[g_job.load() & 1], sizeof job);
        job[63] = 0;
        util::log("stall: the game has stood still for %.1f s and its window doesn't answer. The menu was at: %s; its job: %s; %s", now - beat, is && *is ? is : "nothing of its own",
                  job[0] ? job : "none", bodyshape::poseThreads().c_str());
        writeThread("the scripts' thread", g_script.load());
        const DWORD ui = GetWindowThreadProcessId(window, nullptr);
        if (ui && ui != g_script.load()) writeThread("the window's thread", ui);
    }
    g_runs = false;
    FreeLibraryAndExitThread(static_cast<HMODULE>(self), 0);
    return 0;
}
void start() {
    if (g_runs.exchange(true)) return;
    HMODULE self = nullptr;
    if (GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS, reinterpret_cast<LPCWSTR>(&watch), &self)) {
        if (HANDLE t = CreateThread(nullptr, 128 * 1024, watch, self, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr)) return void(CloseHandle(t));
        FreeLibrary(self);
    }
    g_runs = false;
}
}  // namespace
void frame() {
    g_script.store(GetCurrentThreadId(), std::memory_order_relaxed);
    g_beat.store(util::now(), std::memory_order_relaxed);
    if (!g_runs.load() && !g_stop.load()) start();
    static std::string was;
    if (was != jobs::current()) {
        was = jobs::current();
        const uint64_t next = g_job.load() + 1;
        snprintf(g_jobText[next & 1], sizeof g_jobText[0], "%s", was.c_str());
        g_job.store(next);
    }
}
void shutdown() { g_stop = true; }
#else
void frame() {}
void shutdown() {}
#endif
#ifdef OBM_TEST
const char* testAt() { return g_at.load(); }
#endif
}  // namespace stall
