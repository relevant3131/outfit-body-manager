// SolaceVI 2.0.1: where a garment's own bones go with Clothes Fit. Only the sums, no game in it: bodyshape.cpp's pose hook uses it, and
// the menu test runs it on a stand-in for a skeleton.
//
// A build of the body (another piece of clothing, a look, a load) can move the bones to other places in the same skeleton object (the
// same as in standing.h). Up to 2.0.0 what was known of a bone was kept by its place: with a character going on piece by piece, a bone got
// the resting place of whatever had been there before, and its clothes stayed wrong until the fit went back to 0. So it goes by the bone now:
// its place is read off the skeleton's own table on every pass, and what's known of it goes along with it.
#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>

namespace clothesfit {
// Within a hair of what we wrote, not to the last bit: the game can hand it back rounded (1.1.4: a player's thighs kept growing)
inline bool stillOurs(const float* d, const float* last, float tol) {
    return std::fabs(d[0] - last[0]) <= tol && std::fabs(d[1] - last[1]) <= tol && std::fabs(d[2] - last[2]) <= tol;
}
// The game's own value taken as the base, kept near the bone's rest (the value first seen, before anything of ours): a
// base that has wandered further than any pose moves the bone is ours coming back, and goes back to the rest.
inline void takeBase(float* bt, const float* d, float* rest, bool& restSeen, float spread) {
    bt[0] = d[0], bt[1] = d[1], bt[2] = d[2];
    if (!restSeen) { memcpy(rest, bt, 12); restSeen = true; return; }
    const float dx = bt[0] - rest[0], dy = bt[1] - rest[1], dz = bt[2] - rest[2];
    const float r = std::sqrt(rest[0] * rest[0] + rest[1] * rest[1] + rest[2] * rest[2]);
    if (std::sqrt(dx * dx + dy * dy + dz * dz) > spread + r * 0.25f) memcpy(bt, rest, 12);
}
struct Bone {
    int id = -1;                 // which of the garment bones it is
    int bone = -1, slot = -1;    // its index in the skeleton, and the place it was at last
    float bt[3] = {}, lt[3] = {}, rt[3] = {};  // the game's own value, the one we wrote, and the rest
    bool seen = false, rtSeen = false, moved = false;  // moved: at another place than the one those were read at
};
// The place bone B has now (tab: the skeleton's table, a place for each of `count` bones; n: how many places there are); -1: none.
inline int place(Bone& b, const short* tab, unsigned count, int n) {
    if (b.bone < 0 || unsigned(b.bone) >= count) return -1;
    const int at = tab[b.bone];
    if (at < 0 || at >= n) return -1;
    if (at != b.slot) b.slot = at, b.moved = b.seen || b.rtSeen;
    return at;
}
// What's known of B from the set before (the same skeleton object).
inline void carry(Bone& b, const Bone& was) {
    const int bone = b.bone, slot = b.slot;
    b = was;
    b.bone = bone, b.slot = slot;
    b.moved = was.moved || was.slot != slot;
}
// The game's own value of B, with D what's at its place now.
inline void base(Bone& b, const float* d) {
    if (b.moved) {  // at a new place: ours if it came along, else what the build put there, which is its rest from now on
        b.moved = false;
        const auto off = [d](const float* v) { return std::fabs(d[0] - v[0]) + std::fabs(d[1] - v[1]) + std::fabs(d[2] - v[2]); };
        if (!b.seen || off(b.lt) > off(b.bt)) memcpy(b.bt, d, 12), memcpy(b.rt, d, 12), b.rtSeen = true;
        return;
    }
    if (!b.seen || !stillOurs(d, b.lt, 2e-4f)) takeBase(b.bt, d, b.rt, b.rtSeen, 0.03f);
}
// Moved by OFF metres away from the body bone's own line (its x axis runs along the bone), with PUSH of the body's swing on top.
inline bool outward(const Bone& b, float off, const float* push, float* to) {
    const float len = std::sqrt(b.bt[1] * b.bt[1] + b.bt[2] * b.bt[2]);
    if (!std::isfinite(len)) return false;
    float o = len < 0.01f ? 0.f : off;
    if (o < -len * 0.8f) o = -len * 0.8f;  // never through the bone
    const float ul = len < 0.01f ? 1.f : len;
    to[0] = b.bt[0] + push[0], to[1] = b.bt[1] + b.bt[1] / ul * o + push[1], to[2] = b.bt[2] + b.bt[2] / ul * o + push[2];
    return true;
}
// Longer along its own line by OFF metres.
inline bool longer(const Bone& b, float off, float* to) {
    const float al = std::sqrt(b.bt[0] * b.bt[0] + b.bt[1] * b.bt[1] + b.bt[2] * b.bt[2]);
    if (!std::isfinite(al) || al < 0.01f) return false;
    const float k = 1.f + std::max(0.f, off) / al;
    for (int a = 0; a < 3; ++a) to[a] = b.bt[a] * k;
    return true;
}
inline void wrote(Bone& b, float* d, const float* to) {
    memcpy(d, to, 12), memcpy(b.lt, to, 12);
    b.seen = true;
}
}  // namespace clothesfit
