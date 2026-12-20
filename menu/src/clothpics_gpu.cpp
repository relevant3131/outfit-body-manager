// Outfit & Body Manager 1.2.0: copies of part of the game's frame for the clothing pictures (clothpics_gpu.h says how).
//
// Cost when no picture is being made: one check of a number a frame. While one is: a copy of a few hundred pixels
// square (a fraction of a millisecond of the GPU's time), and for the black background a copy of the whole frame put
// back over up to ten frames. Nothing here waits for the GPU: a fence says when the copies can be read, and they are
// read on the picture maker's own thread, not this one.
#include "clothpics_gpu.h"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#ifdef _WIN32
#include <d3d12.h>
#endif

namespace clothgpu {
namespace {
std::mutex g_mu;
int g_stage = Idle;
Region g_region;
bool g_hold = false, g_back = false, g_abort = false;
int g_copied = 0, g_held = 0, g_sinceBack = 0;
std::atomic<unsigned long long> g_lastFrame{0};
constexpr int kMaxHeldFrames = 10;  // the picture on screen holds still for at most this many frames

unsigned long long nowMs() { return GetTickCount64(); }

// The size of the copy, in the frame's pixels. A region of no size, or off the frame, gives false.
bool pixelsOf(int fw, int fh, int* x, int* y, int* w, int* h) {
    const float x0 = std::max(0.f, std::min(1.f, g_region.x0)), x1 = std::max(0.f, std::min(1.f, g_region.x1));
    const float y0 = std::max(0.f, std::min(1.f, g_region.y0)), y1 = std::max(0.f, std::min(1.f, g_region.y1));
    *x = int(x0 * float(fw)), *y = int(y0 * float(fh));
    *w = std::min(fw - *x, int(std::lround((x1 - x0) * float(fw))));
    *h = std::min(fh - *y, int(std::lround((y1 - y0) * float(fh))));
    return *w >= 16 && *h >= 16 && *w <= 2048 && *h <= 2048;
}

// After a frame's copy: hold on (the hidden frames), or go on to reading them.
void afterCopy() {
    if (g_stage == Want) {
        g_stage = g_hold && !g_abort ? Holding : Flushing;
        return;
    }
    ++g_held;
    if (g_back) ++g_sinceBack;
    if (g_abort || (g_back && g_sinceBack >= 2) || g_held >= kMaxHeldFrames) g_stage = Flushing;
}

#ifdef _WIN32
// ---- Direct3D 12 ------------------------------------------------------------------------------------------------------
typedef struct VhPresent {
    uint32_t size;
    void* swapChain;
    void* queue;
    void* device;
    void* commandList;
    void* backBuffer;
    uint64_t rtv;
    int width, height;
    uint32_t format;
} VhPresent;
typedef void (*VhPresentFn)(const VhPresent* info, void* ctx);
typedef int (*PresentRegisterFn)(VhPresentFn, void*);
typedef BOOL (*PresentUnregisterFn)(int);

int g_id = 0;
ID3D12Device* g_dev = nullptr;        // the game's (not ours to release)
ID3D12Resource* g_readback = nullptr;  // where the copies go, read by the CPU
UINT64 g_readbackSize = 0;
ID3D12Resource* g_saved = nullptr;     // the frame from just before the character was hidden
ID3D12Fence* g_fence = nullptr;
UINT64 g_fenceValue = 0;
bool g_signalled = false;
void* g_mapped = nullptr;
DXGI_FORMAT g_fmt = DXGI_FORMAT_UNKNOWN;
int g_fw = 0, g_fh = 0, g_cx = 0, g_cy = 0, g_cw = 0, g_ch = 0;
UINT g_pitch = 0;
UINT64 g_slot = 0;

int bytesPer(DXGI_FORMAT f) {
    switch (f) {
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8A8_UNORM: case DXGI_FORMAT_B8G8R8A8_UNORM_SRGB: case DXGI_FORMAT_B8G8R8A8_TYPELESS:
    case DXGI_FORMAT_B8G8R8X8_UNORM: case DXGI_FORMAT_B8G8R8X8_UNORM_SRGB:
    case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_TYPELESS:
        return 4;
    case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_TYPELESS:
        return 8;
    default:
        return 0;
    }
}
void transition(ID3D12GraphicsCommandList* l, ID3D12Resource* r, D3D12_RESOURCE_STATES a, D3D12_RESOURCE_STATES b) {
    D3D12_RESOURCE_BARRIER br = {};
    br.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    br.Transition.pResource = r;
    br.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
    br.Transition.StateBefore = a;
    br.Transition.StateAfter = b;
    l->ResourceBarrier(1, &br);
}
void releaseSaved() {
    if (g_saved) g_saved->Release();
    g_saved = nullptr;
}
void releaseAll() {
    if (g_readback && g_mapped) g_readback->Unmap(0, nullptr);
    g_mapped = nullptr;
    if (g_readback) g_readback->Release();
    g_readback = nullptr, g_readbackSize = 0;
    releaseSaved();
    if (g_fence) g_fence->Release();
    g_fence = nullptr, g_fenceValue = 0;
}
// The copy of the region into slot i of the readback buffer (the back buffer is in COPY_SOURCE).
void copyRegion(ID3D12GraphicsCommandList* l, ID3D12Resource* bb, int i) {
    D3D12_TEXTURE_COPY_LOCATION dst = {}, src = {};
    dst.pResource = g_readback;
    dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
    dst.PlacedFootprint.Offset = g_slot * UINT64(i);
    dst.PlacedFootprint.Footprint.Format = g_fmt;
    dst.PlacedFootprint.Footprint.Width = UINT(g_cw);
    dst.PlacedFootprint.Footprint.Height = UINT(g_ch);
    dst.PlacedFootprint.Footprint.Depth = 1;
    dst.PlacedFootprint.Footprint.RowPitch = g_pitch;
    src.pResource = bb;
    src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
    src.SubresourceIndex = 0;
    const D3D12_BOX box = {UINT(g_cx), UINT(g_cy), 0, UINT(g_cx + g_cw), UINT(g_cy + g_ch), 1};
    l->CopyTextureRegion(&dst, 0, 0, 0, &src, &box);
}
// The first frame: what's needed made (once, or bigger), the region copied, and the whole frame kept for the hold.
bool prepare(const VhPresent* in) {
    ID3D12Device* dev = static_cast<ID3D12Device*>(in->device);
    if (dev != g_dev) releaseAll(), g_dev = dev;
    g_fmt = DXGI_FORMAT(in->format);
    const int bpp = bytesPer(g_fmt);
    if (!bpp || !pixelsOf(in->width, in->height, &g_cx, &g_cy, &g_cw, &g_ch)) return false;
    g_fw = in->width, g_fh = in->height;
    g_pitch = (UINT(g_cw * bpp) + 255u) & ~255u;
    g_slot = (UINT64(g_pitch) * UINT64(g_ch) + 511u) & ~UINT64(511);
    const UINT64 need = g_slot * UINT64(1 + kMaxHold);
    if (need > g_readbackSize) {
        if (g_readback && g_mapped) g_readback->Unmap(0, nullptr);
        g_mapped = nullptr;
        if (g_readback) g_readback->Release();
        g_readback = nullptr, g_readbackSize = 0;
        D3D12_HEAP_PROPERTIES hp = {};
        hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC d = {};
        d.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        d.Width = need;
        d.Height = 1, d.DepthOrArraySize = 1, d.MipLevels = 1;
        d.Format = DXGI_FORMAT_UNKNOWN;
        d.SampleDesc.Count = 1;
        d.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        if (FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                __uuidof(ID3D12Resource), reinterpret_cast<void**>(&g_readback))))
            return g_readback = nullptr, false;
        g_readbackSize = need;
    }
    if (!g_fence && FAILED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, __uuidof(ID3D12Fence), reinterpret_cast<void**>(&g_fence))))
        return g_fence = nullptr, false;
    releaseSaved();
    if (g_hold) {
        ID3D12Resource* bb = static_cast<ID3D12Resource*>(in->backBuffer);
        D3D12_RESOURCE_DESC d = bb->GetDesc();
        D3D12_HEAP_PROPERTIES hp = {};
        hp.Type = D3D12_HEAP_TYPE_DEFAULT;
        if (d.SampleDesc.Count != 1 || FAILED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &d, D3D12_RESOURCE_STATE_COPY_DEST, nullptr,
                                                                          __uuidof(ID3D12Resource), reinterpret_cast<void**>(&g_saved))))
            g_saved = nullptr, g_hold = false;  // no hold then: a picture without the black background
    }
    return true;
}
void onPresent(const VhPresent* in, void*) {
    g_lastFrame = nowMs();
    if (!in || in->size < sizeof(VhPresent)) return;
    std::lock_guard<std::mutex> lock(g_mu);
    if (g_stage == Idle || g_stage == Ready) return;
    auto* l = static_cast<ID3D12GraphicsCommandList*>(in->commandList);
    auto* bb = static_cast<ID3D12Resource*>(in->backBuffer);
    auto* q = static_cast<ID3D12CommandQueue*>(in->queue);
    if (!l || !bb || !q) return;
    if (g_stage == Want) {
        if (g_abort || !prepare(in)) {
            g_stage = Idle;
            return;
        }
        transition(l, bb, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
        copyRegion(l, bb, 0);
        if (g_hold) {
            l->CopyResource(g_saved, bb);
            transition(l, g_saved, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_COPY_SOURCE);
        }
        transition(l, bb, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_RENDER_TARGET);
        g_copied = 1, g_held = 0, g_sinceBack = 0, g_signalled = false;
        afterCopy();
        return;
    }
    if (g_stage == Holding) {
        // A frame that isn't the one the copy began on (the window was resized, the game made a new one): no hold.
        if (in->device != g_dev || in->width != g_fw || in->height != g_fh || DXGI_FORMAT(in->format) != g_fmt) {
            g_stage = Flushing, g_abort = true;
        } else {
            transition(l, bb, D3D12_RESOURCE_STATE_RENDER_TARGET, D3D12_RESOURCE_STATE_COPY_SOURCE);
            if (g_copied < 1 + kMaxHold && !g_abort) copyRegion(l, bb, g_copied++);
            transition(l, bb, D3D12_RESOURCE_STATE_COPY_SOURCE, D3D12_RESOURCE_STATE_COPY_DEST);
            l->CopyResource(bb, g_saved);  // what shows: the frame from before, the character in it
            transition(l, bb, D3D12_RESOURCE_STATE_COPY_DEST, D3D12_RESOURCE_STATE_RENDER_TARGET);
            afterCopy();
            return;
        }
    }
    if (g_stage == Flushing) {
        if (in->device != g_dev) {  // a new device: the old one's copies are gone with it
            g_readback = nullptr, g_readbackSize = 0, g_saved = nullptr, g_fence = nullptr, g_mapped = nullptr, g_dev = nullptr;
            g_stage = Idle;
            return;
        }
        if (!g_signalled) {  // the copies' frame went to the GPU before this one: a mark after it
            q->Signal(g_fence, ++g_fenceValue);
            g_signalled = true;
            return;
        }
        if (g_fence->GetCompletedValue() < g_fenceValue) return;
        releaseSaved();
        if (g_abort) {
            g_stage = Idle;
            return;
        }
        if (!g_mapped) {
            const D3D12_RANGE all = {0, SIZE_T(g_readbackSize)};
            if (FAILED(g_readback->Map(0, &all, &g_mapped))) g_mapped = nullptr;
        }
        g_stage = g_mapped ? Ready : Idle;
    }
}

float half(uint16_t h) {
    const uint32_t s = uint32_t(h >> 15) << 31, e = (h >> 10) & 31, m = h & 1023;
    uint32_t f;
    if (e == 0) {
        if (!m) f = s;
        else {
            float v = std::ldexp(float(m), -24);
            return s ? -v : v;
        }
    } else if (e == 31) f = s | 0x7F800000u | (m << 13);
    else f = s | ((e + 112) << 23) | (m << 13);
    float out;
    memcpy(&out, &f, 4);
    return out;
}
uint32_t srgb8(float linear) {
    if (!(linear > 0.f)) return 0;
    if (linear >= 1.f) return 255;
    const float v = linear <= 0.0031308f ? linear * 12.92f : 1.055f * std::pow(linear, 1.f / 2.4f) - 0.055f;
    return uint32_t(std::lround(v * 255.f));
}
uint32_t pixel(const uint8_t* p) {
    switch (g_fmt) {
    case DXGI_FORMAT_R8G8B8A8_UNORM: case DXGI_FORMAT_R8G8B8A8_UNORM_SRGB: case DXGI_FORMAT_R8G8B8A8_TYPELESS:
        return 0xFF000000u | uint32_t(p[0]) << 16 | uint32_t(p[1]) << 8 | p[2];
    case DXGI_FORMAT_R10G10B10A2_UNORM: case DXGI_FORMAT_R10G10B10A2_TYPELESS: {
        uint32_t v;
        memcpy(&v, p, 4);
        return 0xFF000000u | ((v >> 2) & 255) << 16 | ((v >> 12) & 255) << 8 | ((v >> 22) & 255);
    }
    case DXGI_FORMAT_R16G16B16A16_FLOAT: case DXGI_FORMAT_R16G16B16A16_TYPELESS: {
        uint16_t c[3];
        memcpy(c, p, 6);
        return 0xFF000000u | srgb8(half(c[0])) << 16 | srgb8(half(c[1])) << 8 | srgb8(half(c[2]));
    }
    default:  // BGRA
        return 0xFF000000u | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0];
    }
}
#else
// ---- The simulator: the same steps on frames handed in by the test -------------------------------------------------
int g_cw = 0, g_ch = 0;
std::vector<std::vector<uint32_t>> g_copies;
std::vector<uint32_t> g_saved;
#endif
}  // namespace

bool start() {
#ifdef _WIN32
    if (g_id > 0) return true;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    auto reg = vh ? reinterpret_cast<PresentRegisterFn>(reinterpret_cast<void*>(GetProcAddress(vh, "presentRegister"))) : nullptr;
    if (!reg) return false;
    g_id = reg(onPresent, nullptr);
    return g_id > 0;
#else
    g_lastFrame = nowMs();
    return true;
#endif
}
bool working() { return g_lastFrame && nowMs() - g_lastFrame < 2000; }
void ask(const Region& r, bool hold) {
    std::lock_guard<std::mutex> lock(g_mu);
    if (g_stage != Idle) return;
    g_region = r, g_hold = hold, g_back = false, g_abort = false, g_copied = 0, g_held = 0, g_sinceBack = 0;
    g_stage = Want;
}
int stage() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_stage;
}
int copied() {
    std::lock_guard<std::mutex> lock(g_mu);
    return g_copied;
}
void characterBack() {
    std::lock_guard<std::mutex> lock(g_mu);
    g_back = true;
}
void abort() {
    std::lock_guard<std::mutex> lock(g_mu);
    if (g_stage == Want) g_stage = Idle;
    else if (g_stage == Ready) g_stage = Idle;
    else g_abort = true;
}
bool take(int* w, int* h, std::vector<std::vector<uint32_t>>* frames) {
    int n = 0;
    {
        std::lock_guard<std::mutex> lock(g_mu);
        if (g_stage != Ready) return false;
        n = g_copied;
    }
    frames->assign(size_t(n), {});
    *w = g_cw, *h = g_ch;
    // Ready: nothing else touches the copies until the stage goes back to Idle (below), so no lock while reading them.
    for (int i = 0; i < n; ++i) {
        std::vector<uint32_t>& f = (*frames)[size_t(i)];
#ifdef _WIN32
        f.resize(size_t(g_cw) * size_t(g_ch));
        const int bpp = bytesPer(g_fmt);
        const uint8_t* base = static_cast<const uint8_t*>(g_mapped) + g_slot * UINT64(i);
        for (int y = 0; y < g_ch; ++y) {
            const uint8_t* row = base + size_t(g_pitch) * size_t(y);
            for (int x = 0; x < g_cw; ++x) f[size_t(y) * size_t(g_cw) + size_t(x)] = pixel(row + size_t(x) * size_t(bpp));
        }
#else
        f = g_copies[size_t(i)];
#endif
    }
    std::lock_guard<std::mutex> lock(g_mu);
    g_stage = Idle;
    return true;
}
void stop() {
#ifdef _WIN32
    if (g_id <= 0) return;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    auto un = vh ? reinterpret_cast<PresentUnregisterFn>(reinterpret_cast<void*>(GetProcAddress(vh, "presentUnregister"))) : nullptr;
    if (un) un(g_id);
    g_id = 0;
    // The resources are left to the process's end: the GPU may still be using the last frame's copies.
#endif
}

#ifdef OBM_TEST
void testPresent(const std::vector<uint32_t>& frame, int w, int h) {
    g_lastFrame = nowMs();
    std::lock_guard<std::mutex> lock(g_mu);
    auto crop = [&] {
        std::vector<uint32_t> c(size_t(g_cw) * size_t(g_ch));
        int x0 = 0, y0 = 0, cw = 0, ch = 0;
        pixelsOf(w, h, &x0, &y0, &cw, &ch);
        for (int y = 0; y < g_ch; ++y)
            for (int x = 0; x < g_cw; ++x) c[size_t(y) * size_t(g_cw) + size_t(x)] = frame[size_t(y0 + y) * size_t(w) + size_t(x0 + x)];
        return c;
    };
    if (g_stage == Want) {
        int x0, y0;
        if (g_abort || !pixelsOf(w, h, &x0, &y0, &g_cw, &g_ch)) return void(g_stage = Idle);
        g_copies.assign(1, crop());
        if (g_hold) g_saved = frame;
        g_copied = 1, g_held = 0, g_sinceBack = 0;
        afterCopy();
    } else if (g_stage == Holding) {
        if (g_copied < 1 + kMaxHold && !g_abort) g_copies.push_back(crop()), ++g_copied;
        afterCopy();
    } else if (g_stage == Flushing) {
        g_stage = g_abort ? Idle : Ready;
    }
}
#endif
}  // namespace clothgpu
