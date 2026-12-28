// 2.0.0 beta 19 - the pose of one person on another (bodyshape.cpp, borrowPose): the plain part, tested without the game.
// Nate, 28 Dec: "for stuff that goes on the wrist [...] the arm needs to come out like the store where it shows the arm". The game's store page
// raises the arm of its own copy of the lead, and the copy is out of sight when your own ped stands in for it. So your ped gets the turns of the
// copy's bones from the waist up: not the head's face, not the legs, and no lengths, which are each body's own.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace posecopy {
// The bones under `spine`, itself too, without what hangs on `head`. parents[i] is the bone i hangs on, -1 none.
inline std::vector<int> upperBody(const std::vector<int16_t>& parents, int spine, int head) {
    std::vector<int> v;
    const int n = int(parents.size());
    if (spine < 0 || spine >= n) return v;
    for (int i = 0; i < n; ++i) {
        int at = i, steps = 0;
        bool under = false;
        for (; at >= 0 && at < n && steps < 64; at = parents[size_t(at)], ++steps) {
            if (at == head && at != i) break;
            if (at == spine) { under = true; break; }
        }
        if (under) v.push_back(i);
    }
    return v;
}
// Is an arm up? Hands hang a little under the hip; the store holds one up well over it. was: up until now (no going back and forth in between).
inline bool armUp(float hip, float left, float right, bool was) { return (left > right ? left : right) - hip > (was ? 0.06f : 0.14f); }
// A turn (x, y, z, w) part of the way from one to the other. False: it isn't one, nothing written.
inline bool turnTo(float* q, const float* to, float w) {
    const float n = to[0] * to[0] + to[1] * to[1] + to[2] * to[2] + to[3] * to[3];
    if (!(n > 0.9f && n < 1.1f)) return false;
    const float side = q[0] * to[0] + q[1] * to[1] + q[2] * to[2] + q[3] * to[3] < 0 ? -1.f : 1.f;
    float o[4], l = 0;
    for (int i = 0; i < 4; ++i) o[i] = q[i] + (to[i] * side - q[i]) * w, l += o[i] * o[i];
    l = std::sqrt(l);
    if (!(l > 0.1f && l < 10.f)) return false;
    for (int i = 0; i < 4; ++i) q[i] = o[i] / l;
    return true;
}
inline float towards(float is, float want, float step) { return is < want ? (is + step > want ? want : is + step) : (is - step < want ? want : is - step); }
}  // namespace posecopy
