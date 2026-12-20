// Outfit & Body Manager 1.2.0: the part of the clothing pictures that reads the game's frame (clothpics_gpu.cpp).
//
// ViceHook's presentRegister calls us once a frame on the thread that presents, with the frame's open command list.
// Nothing is recorded unless a picture was asked for: then one small copy of the part of the frame the piece is in (the
// region below), and, for the black background, a few frames in which the character is hidden: those frames are copied
// too, and the frame from just before is put back in their place, so nothing on screen changes (the picture holds still
// for a moment). The copies are read once the GPU is done with them, never waited for.
#pragma once
#include <cstdint>
#include <vector>

namespace clothgpu {
struct Region { float x0 = 0, y0 = 0, x1 = 0, y1 = 0; };  // 0..1 of the frame
enum Stage { Idle = 0, Want = 1, Holding = 2, Flushing = 3, Ready = 4 };
constexpr int kMaxHold = 5;   // frames copied while the character is hidden, at most

bool start();             // registers the frame callback (false: this ViceHook can't, or no frames go through it)
bool working();           // frames have gone through it in the last 2 s
void ask(const Region& r, bool hold);  // Idle only: copy this region on the next frame (hold: then the hidden frames)
int stage();
int copied();             // frames copied so far for this picture (the first is the one with the character)
void characterBack();     // the character is shown again: the frames stop being held a couple of frames later
void abort();             // stop: the held frames end now, and what was copied is thrown away once the GPU is done
// Ready: the copies as 0xAARRGGBB (opaque), w x h each; the first with the character. Back to Idle after.
bool take(int* w, int* h, std::vector<std::vector<uint32_t>>* frames);
void stop();              // the plugin goes: the callback off
#ifdef OBM_TEST
// The simulator: a stand-in frame of w x h pixels (0xAARRGGBB) "presented"; the next one is used for the copies.
void testPresent(const std::vector<uint32_t>& frame, int w, int h);
#endif
}  // namespace clothgpu
