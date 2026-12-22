// Outfit & Body Manager 1.3.3 - the nose, lips and brows sliders (NYZADAYZ's request for face sliders like an RPG
// creator; Nate: "specific stuff like the nose"). Our own code.
//
// What it rests on (facts about the game, learnt from the Modmee Character Editor's notes, GPL-3.0, no code taken):
//   - The face skin isn't on bones: the nose and lips can only be reshaped in the head model itself. The protagonists'
//     close-up heads sit in the game's memory as blobs that start on a 64 KiB boundary with the 8 bytes
//     0x03D6C42600004042: u32 0x4042, then a table of stream offsets (u32 each from +4; offset = (value >> 8) * 2), the
//     position box's base (3 floats at +0x60) and step (3 floats at +0x70), and the positions from +0x80, 8 bytes each,
//     up to the first other stream. The second stream is the normals; their first 8 bytes tell Jason's own head from
//     Lucia's.
//   - A position packs the height in 24 bits (bytes 0, 2-3: base[0] + step[0] * a), front-to-back in 24 bits (bytes 1,
//     4-5: base[1] + step[1] * b; the face looks to -Y) and side to side in 16 bits (bytes 6-7: base[2] + step[2] * c).
//   - The renderer keeps its own copy for the graphics card: the change shows once the renderer is told the range
//     changed. LarpCity's renderer offers that by name (larp_refresh, with larp_refresh_version answering 1). On others the
//     reshaped head may show only after the game loads the head again; we never call into a renderer's own code.
//
// Safety: the memory search runs on a thread of its own and reads through ReadProcessMemory (a page that's gone is a
// failed read, not a crash). Before every write the blob must still hold the same head and exactly the words we expect
// (the game's own, or ours from last time): a head the game freed or reloaded is let go, never written. The game's own
// words are put back when the sliders return to 0, on another character, and before the plugins reload. Small, adult
// changes only: a few millimetres at most.
#include "obm_engine.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>
#include <thread>
#include <vector>

namespace facemesh {
namespace {
constexpr uint64_t kSig = 0x03D6C42600004042ull;
constexpr uint64_t kNrmJason = 0x818109DCBFE01A02ull;
constexpr uint64_t kNrmLucia[2] = {0x801281ED23F92389ull, 0x801281EDBEF24A2Bull};

const char* const kKeys[] = {"nose_w", "nose_l", "nose_u", "nose_b", "nose_bw", "lip_f", "mouth_w", "mouth_u", "brow_u", "brow_f"};
enum { K_NOSE_W, K_NOSE_L, K_NOSE_U, K_NOSE_B, K_NOSE_BW, K_LIP_F, K_MOUTH_W, K_MOUTH_U, K_BROW_U, K_BROW_F, K_COUNT };

struct Hdr {
    uintptr_t at = 0;
    uint32_t n = 0;
    float base[3] = {}, step[3] = {};
    uint64_t nrm8 = 0;
};
// The header of a blob at AT, read from its first 0x80 bytes. False when it isn't a head of this kind.
bool parse(uintptr_t at, const uint8_t* b, Hdr& o, bool (*read)(uintptr_t, void*, size_t)) {
    uint64_t sig;
    memcpy(&sig, b, 8);
    if (sig != kSig) return false;
    o.at = at;
    memcpy(o.base, b + 0x60, 12), memcpy(o.step, b + 0x70, 12);
    uint32_t first = 0xFFFFFFFFu;
    for (int k = 1; k < 23; ++k) {  // the streams' table, up to the box at +0x60
        uint32_t v;
        memcpy(&v, b + k * 4, 4);
        const uint32_t off = (v >> 8) * 2;
        if (v && off > 0x80 && off < first) first = off;
    }
    if (first == 0xFFFFFFFFu) return false;
    o.n = (first - 0x80) / 8;
    if (o.n < 1000 || o.n > 200000) return false;
    for (float f : o.step)
        if (!(f > 0.f) || !std::isfinite(f)) return false;
    uint32_t v2;
    memcpy(&v2, b + 8, 4);  // the second stream: normals
    o.nrm8 = 0;
    return read(at + (v2 >> 8) * 2, &o.nrm8, 8);
}
int whoseHead(uint64_t nrm8) { return nrm8 == kNrmJason ? 1 : (nrm8 == kNrmLucia[0] || nrm8 == kNrmLucia[1]) ? 0 : -1; }

void unpack(uint64_t q, uint32_t& a, uint32_t& b, uint32_t& c) {
    a = uint32_t((((q >> 16) & 0xFFFF) << 8) | (q & 0xFF));
    b = uint32_t((((q >> 32) & 0xFFFF) << 8) | ((q >> 8) & 0xFF));
    c = uint32_t(q >> 48);
}
uint64_t pack(uint32_t a, uint32_t b, uint32_t c) {
    return uint64_t(a & 0xFF) | (uint64_t((a >> 8) & 0xFFFF) << 16) | (uint64_t(b & 0xFF) << 8) | (uint64_t((b >> 8) & 0xFFFF) << 32) |
           (uint64_t(c & 0xFFFF) << 48);
}

// ---- the shapes (pure maths: tested on Linux too) -------------------------------------------------------------------
float smooth(float e0, float e1, float x) {
    float t = (x - e0) / (e1 - e0);
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    return t * t * (3 - 2 * t);
}
// 1 inside [lo, hi], fading to 0 over `soft` outside it
float band(float x, float lo, float hi, float soft) { return smooth(lo - soft, lo, x) * (1 - smooth(hi, hi + soft, x)); }
struct Marks { float tipY = 0, tipZ = 0, chinZ = 0, subZ = 0, mouthZ = 0, browY = 0, browZ = 0; };
// Points of this head found from its shape (X side, Y front-to-back with the face at -Y, Z up, in metres): the nose tip
// is the most forward point near the middle, the chin the lowest point of the front middle line below it, the brow the
// most forward point of the middle line above the nose. The base of the nose and the mouth line lie at the usual
// shares of the nose-tip-to-chin height (about a fifth and a little under half).
bool marks(const std::vector<float>& P, Marks& m) {
    const size_t n = P.size() / 3;
    if (n < 1000) return false;
    size_t tip = SIZE_MAX;
    for (size_t i = 0; i < n; ++i)
        if (std::fabs(P[3 * i]) < 0.02f && (tip == SIZE_MAX || P[3 * i + 1] < P[3 * tip + 1])) tip = i;
    if (tip == SIZE_MAX || std::fabs(P[3 * tip]) > 0.008f) return false;
    m.tipY = P[3 * tip + 1], m.tipZ = P[3 * tip + 2];
    float chin = 1e9f;
    for (size_t i = 0; i < n; ++i) {
        const float x = P[3 * i], y = P[3 * i + 1], z = P[3 * i + 2];
        if (std::fabs(x) < 0.008f && y < m.tipY + 0.045f && z < m.tipZ && z < chin) chin = z;
    }
    const float L = m.tipZ - chin;
    if (!(L > 0.045f && L < 0.14f)) return false;
    m.chinZ = chin, m.subZ = m.tipZ - 0.22f * L, m.mouthZ = m.tipZ - 0.44f * L;
    float by = 1e9f, bz = 0;
    for (size_t i = 0; i < n; ++i) {
        const float x = P[3 * i], y = P[3 * i + 1], z = P[3 * i + 2];
        if (std::fabs(x) < 0.008f && z > m.tipZ + 0.02f && z < m.tipZ + 0.075f && y < by) by = y, bz = z;
    }
    if (by > 1e8f || by < m.tipY) return false;
    m.browY = by, m.browZ = bz;
    return true;
}
// How far one point moves for the slider values V (-1 .. 1 each), added to D (X, Y, Z).
void move(const float* p, const Marks& m, const float* v, float* d) {
    const float X = p[0], Y = p[1], Z = p[2], ax = std::fabs(X);
    const float fromTip = Y - m.tipY;  // how far behind the nose tip
    if (fromTip > 0.08f) return;       // the back of the head: nothing here moves
    // the nose's lower part (tip and nostrils)
    if (v[K_NOSE_W] != 0) {
        const float w = band(Z, m.subZ, m.tipZ + 0.01f, 0.006f) * (1 - smooth(0.016f, 0.03f, ax)) * (1 - smooth(0.025f, 0.04f, fromTip));
        d[0] += X * 0.28f * v[K_NOSE_W] * w;
    }
    if (v[K_NOSE_L] != 0 || v[K_NOSE_U] != 0) {
        const float r = std::sqrt(X * X + (Z - m.tipZ) * (Z - m.tipZ));
        const float w = (1 - smooth(0.008f, 0.024f, r)) * (1 - smooth(0.018f, 0.03f, fromTip));
        d[1] += -0.006f * v[K_NOSE_L] * w;
        d[2] += 0.005f * v[K_NOSE_U] * w;
    }
    // the bridge, from above the tip up to the brow
    if (v[K_NOSE_B] != 0 || v[K_NOSE_BW] != 0) {
        const float w = band(Z, m.tipZ + 0.008f, m.browZ - 0.006f, 0.006f) * (1 - smooth(0.007f, 0.018f, ax)) *
                        (1 - smooth(0.02f, 0.035f, Y - (m.tipY + (Z - m.tipZ) * 0.4f)));
        d[1] += -0.005f * v[K_NOSE_B] * w;
        d[0] += X * 0.3f * v[K_NOSE_BW] * w;
    }
    // the lips: fuller (forward, and away from the line where they meet, which stays shut)
    if (v[K_LIP_F] != 0) {
        const float dz = Z - m.mouthZ;
        const float w = band(Z, m.mouthZ - 0.014f, m.mouthZ + 0.012f, 0.006f) * (1 - smooth(0.02f, 0.03f, ax)) * (1 - smooth(0.02f, 0.035f, fromTip));
        d[1] += -0.004f * v[K_LIP_F] * w;
        d[2] += (dz < 0 ? -1.f : 1.f) * 0.003f * v[K_LIP_F] * w * smooth(0.0015f, 0.006f, std::fabs(dz));
    }
    // the whole mouth: wider or narrower, higher or lower
    if (v[K_MOUTH_W] != 0 || v[K_MOUTH_U] != 0) {
        const float w = band(Z, m.mouthZ - 0.012f, m.mouthZ + 0.01f, 0.008f) * (1 - smooth(0.03f, 0.045f, ax)) * (1 - smooth(0.03f, 0.05f, fromTip));
        d[0] += X * 0.22f * v[K_MOUTH_W] * w;
        d[2] += 0.005f * v[K_MOUTH_U] * w;
    }
    // the brows: higher or lower, the ridge forward or back (the eyelids below stay)
    if (v[K_BROW_U] != 0 || v[K_BROW_F] != 0) {
        const float w = band(Z, m.browZ + 0.002f, m.browZ + 0.024f, 0.006f) * band(ax, 0.008f, 0.058f, 0.008f) *
                        (1 - smooth(0.03f, 0.055f, Y - m.browY));
        d[2] += 0.005f * v[K_BROW_U] * w;
        d[1] += -0.004f * v[K_BROW_F] * w;
    }
}

#if defined(_WIN32) && defined(_MSC_VER)
bool rd(uintptr_t a, void* dst, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), reinterpret_cast<const void*>(a), dst, n, &got) && got == n;
}
bool wr(uintptr_t a, const void* src, size_t n) {
    __try {
        memcpy(reinterpret_cast<void*>(a), src, n);
        return true;
    } __except (EXCEPTION_EXECUTE_HANDLER) {
        return false;
    }
}

// ---- the search (a thread of its own) --------------------------------------------------------------------------------
std::atomic<int> g_state{0};  // 0 idle, 1 searching, 2 done
std::atomic<bool> g_stop{false};
std::thread g_thread;
std::mutex g_lock;
std::vector<Hdr> g_found;  // under g_lock
void search() {
    std::vector<Hdr> found;
    MEMORY_BASIC_INFORMATION mbi{};
    uintptr_t a = 0x10000;
    while (!g_stop && found.size() < 32 && VirtualQuery(reinterpret_cast<const void*>(a), &mbi, sizeof mbi) == sizeof mbi) {
        const uintptr_t base = uintptr_t(mbi.BaseAddress), end = base + mbi.RegionSize;
        const DWORD pr = mbi.Protect & 0xFF;
        const bool ok = mbi.State == MEM_COMMIT && !(mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) && pr != 0 && pr != PAGE_EXECUTE;
        if (ok)
            for (uintptr_t p = (base + 0xFFFF) & ~uintptr_t(0xFFFF); p + 0x80 <= end && !g_stop; p += 0x10000) {
                uint64_t sig = 0;
                if (!rd(p, &sig, 8) || sig != kSig) continue;
                uint8_t hdr[0x80];
                Hdr h;
                if (rd(p, hdr, sizeof hdr) && parse(p, hdr, h, rd) && whoseHead(h.nrm8) >= 0) found.push_back(h);
            }
        if (end <= a) break;
        a = end;
    }
    std::lock_guard<std::mutex> l(g_lock);
    g_found = std::move(found);
    g_state = 2;
}

// ---- the heads we shape ------------------------------------------------------------------------------------------------
struct Head {
    Hdr h;
    int who = -1;
    std::vector<uint64_t> orig, cur;  // the game's own words; ours while they're in (empty: not in)
    std::vector<float> P;             // orig, decoded: X, Y, Z
    Marks m;
    bool marked = false;
};
std::vector<Head> g_heads;
float g_applied[K_COUNT] = {};
int g_appliedLead = -2;
double g_nextSearch = 0, g_nextCheck = 0, g_changedAt = 0;
bool g_hooked = false, g_saidNoHead = false, g_saidRefresh = false;

using RefreshFn = uint32_t(__stdcall*)(size_t, size_t);
using VersionFn = uint32_t(__stdcall*)();
RefreshFn g_refresh = nullptr;
int g_refreshState = 0;  // 0 not looked, 1 there, -1 none, -2 it faulted: never again
int callVersion(VersionFn f) {
    __try { return f() == 1 ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
int callRefresh(RefreshFn f, uintptr_t at, size_t n) {
    __try { return f(size_t(at), n) ? 1 : 0; } __except (EXCEPTION_EXECUTE_HANDLER) { return -1; }
}
void refresh(const Head& hd) {
    if (g_refreshState == 0) {
        g_refreshState = -1;
        const HMODULE exe = GetModuleHandleW(nullptr);
        auto fn = reinterpret_cast<RefreshFn>(reinterpret_cast<void*>(GetProcAddress(exe, "larp_refresh")));
        auto ver = reinterpret_cast<VersionFn>(reinterpret_cast<void*>(GetProcAddress(exe, "larp_refresh_version")));
        if (fn && ver && callVersion(ver) == 1) g_refresh = fn, g_refreshState = 1;
        util::log("facemesh: %s", g_refreshState == 1 ? "the renderer's refresh is there: changes show at once"
                                                       : "this renderer has no refresh by name: the reshaped head may show only after the game loads it again");
    }
    if (g_refreshState != 1) return;
    const int r = callRefresh(g_refresh, hd.h.at, 0x80 + size_t(hd.h.n) * 8);
    if (r < 0) {
        g_refreshState = -2;
        util::log("facemesh: the renderer's refresh faulted: not called again this session");
    }
}
// The blob still holds this head (same header) and exactly WORDS.
bool holds(const Head& hd, const std::vector<uint64_t>& words) {
    uint8_t hdr[0x80];
    Hdr now;
    if (!rd(hd.h.at, hdr, sizeof hdr) || !parse(hd.h.at, hdr, now, rd) || now.n != hd.h.n || memcmp(now.base, hd.h.base, 12) ||
        memcmp(now.step, hd.h.step, 12) || now.nrm8 != hd.h.nrm8)
        return false;
    std::vector<uint64_t> mem(hd.h.n);
    return rd(hd.h.at + 0x80, mem.data(), mem.size() * 8) && !memcmp(mem.data(), words.data(), mem.size() * 8);
}
bool take(const Hdr& h, Head& out) {
    out = Head{};
    out.h = h, out.who = whoseHead(h.nrm8);
    out.orig.resize(h.n);
    if (!rd(h.at + 0x80, out.orig.data(), size_t(h.n) * 8)) return false;
    out.P.resize(size_t(h.n) * 3);
    for (uint32_t i = 0; i < h.n; ++i) {
        uint32_t a, b, c;
        unpack(out.orig[i], a, b, c);
        out.P[3 * i + 0] = h.base[2] + h.step[2] * float(c);
        out.P[3 * i + 1] = h.base[1] + h.step[1] * float(b);
        out.P[3 * i + 2] = h.base[0] + h.step[0] * float(a);
    }
    out.marked = marks(out.P, out.m);
    if (!out.marked) util::log("facemesh: a head at %p has a shape these sliders don't know: left alone", reinterpret_cast<void*>(h.at));
    return true;
}
// Puts the game's own words back where ours are (only where ours are still exactly in).
void giveBack(Head& hd) {
    if (hd.cur.empty()) return;
    if (holds(hd, hd.cur) && wr(hd.h.at + 0x80, hd.orig.data(), hd.orig.size() * 8)) refresh(hd);
    hd.cur.clear();
}
void giveBackAll() {
    for (Head& hd : g_heads) giveBack(hd);
}
// Our shape for V into HD (from the game's own words).
bool shape(Head& hd, const float* v) {
    if (!hd.marked) return false;
    const std::vector<uint64_t>& expect = hd.cur.empty() ? hd.orig : hd.cur;
    std::vector<uint64_t> words(hd.orig);
    auto q = [](float x, float base, float step, float hi) {
        const float t = std::round((x - base) / step);
        return uint32_t(t < 0 ? 0 : t > hi ? hi : t);
    };
    for (uint32_t i = 0; i < hd.h.n; ++i) {
        float d[3] = {0, 0, 0};
        move(&hd.P[3 * i], hd.m, v, d);
        if (d[0] == 0 && d[1] == 0 && d[2] == 0) continue;
        const float x = hd.P[3 * i] + d[0], y = hd.P[3 * i + 1] + d[1], z = hd.P[3 * i + 2] + d[2];
        words[i] = pack(q(z, hd.h.base[0], hd.h.step[0], 16777215.f), q(y, hd.h.base[1], hd.h.step[1], 16777215.f), q(x, hd.h.base[2], hd.h.step[2], 65535.f));
    }
    if (!holds(hd, expect)) return false;  // the game changed or freed it: let go
    if (!wr(hd.h.at + 0x80, words.data(), words.size() * 8)) return false;
    hd.cur = std::move(words);
    refresh(hd);
    return true;
}
void unloadHandler() {
    g_stop = true;
    if (g_thread.joinable()) g_thread.join();
    giveBackAll();
    g_heads.clear();
}
#endif
}  // namespace

void tick(double now) {
#if defined(_WIN32) && defined(_MSC_VER)
    const int lead = game::lead();
    float v[K_COUNT];
    bool any = false;
    for (int k = 0; k < K_COUNT; ++k) v[k] = lead >= 0 ? bodyshape::meshFace(lead, kKeys[k]) : 0.f, any = any || v[k] != 0;
    const bool changed = lead != g_appliedLead || memcmp(v, g_applied, sizeof v) != 0;
    if (changed && g_changedAt == 0) g_changedAt = now;
    if (!any) {
        if (!g_heads.empty()) giveBackAll(), g_heads.clear();
        memcpy(g_applied, v, sizeof v), g_appliedLead = lead, g_changedAt = 0;
        return;
    }
    if (!g_hooked) g_hooked = true, util::onPluginUnload(unloadHandler);
    // the search: when we have no head of this lead's, at most every 20 seconds
    if (g_state == 2) {
        if (g_thread.joinable()) g_thread.join();
        std::vector<Hdr> found;
        {
            std::lock_guard<std::mutex> l(g_lock);
            found = g_found;
        }
        g_state = 0;
        for (const Hdr& h : found) {
            if (std::any_of(g_heads.begin(), g_heads.end(), [&](const Head& x) { return x.h.at == h.at; })) continue;
            Head hd;
            if (take(h, hd)) g_heads.push_back(std::move(hd));
        }
        util::log("facemesh: %zu head(s) of Jason's or Lucia's in memory", found.size());
        g_changedAt = now - 1;  // put the shape in now
    }
    const bool haveMine = std::any_of(g_heads.begin(), g_heads.end(), [lead](const Head& x) { return x.who == lead && x.marked; });
    if (!haveMine && g_state == 0 && now >= g_nextSearch) {
        g_nextSearch = now + 20.0;
        g_stop = false;
        g_state = 1;
        g_thread = std::thread(search);
    }
    if (!haveMine) {
        if (!g_saidNoHead && g_state == 0 && now > g_nextSearch - 15.0) {
            g_saidNoHead = true;
            util::log("facemesh: no head of %s's own found (a face swap, or the close-up head not loaded yet)", lead == 1 ? "Jason" : "Lucia");
        }
        return;
    }
    // a second after the last change, the shape goes in (not on every step of a slider)
    if (g_changedAt > 0 && now - g_changedAt >= 0.35) {
        g_changedAt = 0;
        memcpy(g_applied, v, sizeof v), g_appliedLead = lead;
        for (size_t i = 0; i < g_heads.size();) {
            Head& hd = g_heads[i];
            bool keep = true;
            if (hd.who != lead) giveBack(hd);
            else if (!shape(hd, v)) keep = false;
            if (!keep) {
                util::log("facemesh: the head at %p changed under us (the game reloaded it): let go", reinterpret_cast<void*>(hd.h.at));
                g_heads.erase(g_heads.begin() + long(i));
                g_nextSearch = now + 2.0;
                continue;
            }
            ++i;
        }
        return;
    }
    // every second: our words still in? A head the game loaded again gets our shape again, from its own words
    if (now >= g_nextCheck) {
        g_nextCheck = now + 1.0;
        for (size_t i = 0; i < g_heads.size();) {
            Head& hd = g_heads[i];
            if (hd.who == lead && !hd.cur.empty() && !holds(hd, hd.cur)) {
                g_heads.erase(g_heads.begin() + long(i));
                g_nextSearch = now + 2.0;
                g_changedAt = now;
                continue;
            }
            ++i;
        }
    }
#else
    (void)now;
#endif
}

#ifdef OBM_TEST
// The shapes on a made-up head (tests/menu): the marks found, and each slider moving only its own part.
bool selfTest(std::string* why) {
    std::vector<float> P;
    auto add = [&P](float x, float y, float z) { P.push_back(x), P.push_back(y), P.push_back(z); };
    // a rough head: a sphere 7 cm in radius at (0, 0, 0.05), a nose ridge in front, a chin below
    for (int i = 0; i < 2000; ++i) {
        const float t = float(i) / 2000.f * 6.2831853f * 7.f, u = float(i) / 2000.f * 3.1415927f;
        add(0.07f * std::sin(u) * std::cos(t), 0.07f * std::sin(u) * std::sin(t), 0.05f + 0.1f * std::cos(u));
    }
    add(0.f, -0.12f, 0.06f);     // the nose tip
    add(0.f, -0.10f, 0.0f);      // the chin's lowest front point
    add(0.f, -0.105f, 0.10f);    // the brow
    add(0.004f, -0.118f, 0.058f);  // beside the tip
    Marks m;
    if (!marks(P, m)) return *why = "the marks weren't found", false;
    if (std::fabs(m.tipY + 0.12f) > 1e-4f || std::fabs(m.chinZ) > 1e-4f || std::fabs(m.browZ - 0.10f) > 1e-4f)
        return *why = "the marks are in the wrong places", false;
    float v[K_COUNT] = {};
    v[K_NOSE_L] = 1.f;
    float d[3] = {0, 0, 0};
    move(&P[P.size() - 3], m, v, d);
    if (!(d[1] < -0.002f)) return *why = "Nose Length didn't move the tip forward", false;
    float back[3] = {0, 0, 0};
    const float far[3] = {0.f, 0.07f, 0.05f};
    for (int k = 0; k < K_COUNT; ++k) v[k] = 1.f;
    move(far, m, v, back);
    if (back[0] != 0 || back[1] != 0 || back[2] != 0) return *why = "the back of the head moved", false;
    uint32_t a, b, c;
    unpack(pack(0xABCDEF, 0x123456, 0xBEEF), a, b, c);
    if (a != 0xABCDEF || b != 0x123456 || c != 0xBEEF) return *why = "packing a position isn't the inverse of unpacking it", false;
    return true;
}
#endif
}  // namespace facemesh
