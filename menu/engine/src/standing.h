// Outfit & Body Manager 1.3.9: how far the hips and the feet move so that a body of another size than the character's own stands
// as it would naturally: feet on the ground, legs as straight as their own. Only the sums, no game in it: bodyshape.cpp's pose hook
// uses it, and the menu test runs it on a stand-in for the game's legs.
//
// The game draws a body of another size around the point its place is kept at, which stays as high over the ground as for the
// character's own size, and puts the hips there at the rig's own height. In the body's own measure the ground is therefore nearer
// for a larger body (its knees bend) and further for a smaller one (its feet can't reach). Everything here is in that measure,
// up is +z, and 0 is that point.
//
// "The character's own size" is the size the game made this body with (gameSize): with somebody's whole look on, that's theirs, and
// the game keeps their place at their height by itself (Nate's log, 25 Dec 23:33:56: "my legs are bent too": Jason 1.027, 1.87 m;
// in a look of 0.945 the game itself had him at 0.945 and 1.72 m, and both 97% of Jason and hips moved as if he still were 1.027
// bent his knees).
#pragma once
#include <algorithm>
#include <cmath>

namespace standing {
struct Legs { float hip[2][3], knee[2][3], foot[2][3]; };  // left and right; the foot's joint, not its sole
// Where the bones a body stands by are in a skeleton's pose. A build of the body (clothes, a look, a load) can move them to other
// places in the same skeleton object, so a place is never kept: only the bones are, and their places are read off the skeleton's own
// table on every pass. (Nate's log, 25 Dec 00:18:45: kept from before his body was there, the places were other bones' by then: "legs
// 3%", nothing moved, and the feet stayed tipped at 49 degrees.)
struct Bones { int root = -1, leg[2][3] = {{-1, -1, -1}, {-1, -1, -1}}, toe[2] = {-1, -1}; };  // leg: thigh, calf, foot
// tab: the table, a place for each of `count` bones; n: how many places there are. False without the root and both legs; a toe that
// has no place is -1.
inline bool places(const Bones& b, const short* tab, unsigned count, int n, Bones* out) {
    auto at = [&](int bone) { return bone < 0 || unsigned(bone) >= count || tab[bone] < 0 || tab[bone] >= n ? -1 : int(tab[bone]); };
    out->root = at(b.root);
    bool ok = out->root >= 0;
    for (int k = 0; k < 2; ++k) {
        for (int j = 0; j < 3; ++j) ok = (out->leg[k][j] = at(b.leg[k][j])) >= 0 && ok;
        out->toe[k] = at(b.toe[k]);
    }
    return ok;
}
struct Move {
    float hips = 0;   // up (+) or down (-)
    float feet = 0;   // and how far down the feet go from where the game had them
    float legs = 0;   // for the log: how far the legs are stretched as the game left them, 1 all the way
    float gap = 0;    // and how far the lower foot was off the ground (a smaller body)
    float floor = 0;  // where a foot's joint is when it stands on the ground (a smaller body; 0: not known)
};
constexpr float kAnkle = 0.08f;     // the foot's joint over the sole
constexpr float kRate = 0.003f;     // the hips move no more than this a pass, so nothing judders within a stride
constexpr float kNatural = 0.985f;  // a leg somebody stands on, of its whole length
constexpr float kLeast = 0.002f, kMost = 0.5f;

constexpr float kHeight = 1.8208f;  // the game's height for a body, in metres, at size 1 (1.027: 1.87 m, 0.945: 1.72 m)

// The size the game made the body with: `seen` is what it last wrote itself (0: nothing yet), `own` the character's own, `set` what
// this menu wrote (the game writing the very same can't be seen). `height`, the game's own height for them (0: can't be read), tells
// which of those it goes by; when none fits it, what was seen. 0: nothing is known.
inline float gameSize(float own, float seen, float set, float height) {
    const float c[3] = {own, seen, set};
    auto real = [](float v) { return v > 0.8f && v < 1.3f; };
    if (height > 1.2f && height < 2.6f) {
        float best = 0, off = 0.012f;
        for (const float v : c) {
            const float e = std::fabs(v * kHeight / height - 1.f);
            if (real(v) && e < off) best = v, off = e;
        }
        if (best > 0) return best;
    }
    return real(seen) ? seen : real(own) ? own : 0.f;
}
inline float dist3(const float* a, const float* b) {
    const float x = a[0] - b[0], y = a[1] - b[1], z = a[2] - b[2];
    return std::sqrt(x * x + y * y + z * z);
}
// How far a leg is bent at the knee, in degrees: 180 is dead straight, somebody standing has about 165 to 178.
inline float knee(const Legs& l, int k) {
    const float a = dist3(l.hip[k], l.knee[k]), b = dist3(l.knee[k], l.foot[k]), c = dist3(l.hip[k], l.foot[k]);
    if (!(a > 0.05f) || !(b > 0.05f)) return 0;
    return std::acos(std::min(1.f, std::max(-1.f, (a * a + b * b - c * c) / (2 * a * b)))) * 57.29578f;
}
// off: how much larger (+) or smaller (-) than the size the game made the body with, as a share of it. ground: how far under the point the
// foot's joint is on somebody standing at their own size (0 not known: a smaller body isn't moved). prev: the hips' last move.
inline Move move(const Legs& l, float off, float ground, float prev) {
    Move m;
    const float hip = std::min(l.hip[0][2], l.hip[1][2]) - std::min(l.foot[0][2], l.foot[1][2]);
    float cap = 1e9f, legs = 0, stretch = 0;
    for (int k = 0; k < 2; ++k) {
        const float whole = dist3(l.hip[k], l.knee[k]) + dist3(l.knee[k], l.foot[k]), reach = whole * 0.995f;
        const float dx = l.foot[k][0] - l.hip[k][0], dy = l.foot[k][1] - l.hip[k][1], dz = l.hip[k][2] - l.foot[k][2];
        const float room = reach * reach - dx * dx - dy * dy;
        cap = std::min(cap, room > 0 ? std::sqrt(room) - dz : 0.f);
        legs = std::max(legs, reach);
        stretch = std::max(stretch, dist3(l.hip[k], l.foot[k]) - kNatural * whole);
    }
    if (!(legs > 0.05f)) return m;
    m.legs = hip / legs;
    // only a body standing on its legs is moved: seated, in a car, lying or swimming the hips are where they belong
    const float up = std::min(1.f, std::max(0.f, (hip * (off > 0 ? 1.f + off : 1.f) / legs - 0.62f) / 0.14f)), s = up * up * (3 - 2 * up);
    float to = 0;
    if (off > 0) to = std::min(off * hip * s, cap);  // never further than both legs reach
    else if (off < 0 && off > -0.3f && ground > 0) {
        const float all = (ground + kAnkle) * (1.f / (1.f + off) - 1.f);  // how much further the ground is
        const float under = -(ground + all);                              // the foot's joint when it's on it
        m.floor = under;
        m.gap = std::min(all, std::max(0.f, std::min(l.foot[0][2], l.foot[1][2]) - under));
        // the feet onto the ground, and the knees a little off their stop again, as somebody stands
        to = -(m.gap + std::min(all - m.gap, std::max(0.f, stretch))) * s;
    }
    if (!std::isfinite(to) || !std::isfinite(prev)) return Move{};
    to = prev + std::min(kRate, std::max(-kRate, to - prev));
    if (std::fabs(to) < kLeast) to = 0;
    if (std::fabs(to) > kMost) return Move{};
    m.hips = to;
    if (to < 0) m.feet = std::min(-to, m.gap * s);
    return m;
}
// The ground too far under a foot, the game stretches the leg and tips the foot, heel up and toes down, to reach it (Nate, 25 Dec:
// "like hes standing on a ledge"). Once the foot itself is down there the toes would be in the ground: the foot is turned about its
// joint until they lie on it, and no further. foot, toe: the two joints, the foot already where it goes. floor: Move's. drop: how much
// lower the toe's joint is than the foot's on somebody standing. slope: how much the ground rises along x and along y. down: how far
// the foot was moved down. False: nothing to turn. to: from the foot's joint to where the toe's goes.
constexpr float kDrop = 0.06f;  // until it has been seen on somebody
inline bool level(const float* foot, const float* toe, float floor, float drop, const float* slope, float down, float* to) {
    if (!(floor < 0) || !(down > 0)) return false;
    const float v[3] = {toe[0] - foot[0], toe[1] - foot[1], toe[2] - foot[2]};
    const float len = std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]), flat = std::sqrt(v[0] * v[0] + v[1] * v[1]);
    if (!(len > 0.03f && len < 0.35f) || flat < 0.1f * len) return false;
    const float ux = v[0] / flat, uy = v[1] / flat;
    float z = v[2], out = flat;
    for (int i = 0; i < 4; ++i) {  // further out as it comes up, and the ground there is another height
        const float ground = floor - drop + slope[0] * (foot[0] + ux * out) + slope[1] * (foot[1] + uy * out);
        const float rise = std::max(0.f, slope[0] * (foot[0] + ux * out) + slope[1] * (foot[1] + uy * out));
        z = std::min(std::min(ground - foot[2], v[2] + down + rise + 0.01f), 0.4f * len);
        z = std::max(z, v[2]);
        out = std::sqrt(std::max(0.f, len * len - z * z));
    }
    if (!(z > v[2] + 0.003f)) return false;
    to[0] = ux * out, to[1] = uy * out, to[2] = z;
    return true;
}
// How far a foot is tipped, in degrees: the toe's joint under the foot's, against its length. 0 is level with it.
inline float tipped(const float* foot, const float* toe) {
    const float d = dist3(foot, toe);
    return d > 0.03f ? std::asin(std::min(1.f, std::max(-1.f, (foot[2] - toe[2]) / d))) * 57.29578f : 0.f;
}
}  // namespace standing
