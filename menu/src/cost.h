// Outfit & Body Manager 1.3.9 - what the menu costs in the game, for ViceHook.log (cost.cpp).
#pragma once
#include <string>
#include <vector>

namespace cost {
// One part of the frame's work, timed from here to the end of its block. WHAT is a literal.
struct Part {
    explicit Part(const char* what);
    ~Part();
    Part(const Part&) = delete;
    Part& operator=(const Part&) = delete;

private:
    const char* what_;
    double from_;
};
// UI fiber, once a frame after the work: a few lines in the log a minute after the start, then every 5 minutes.
void frame(double now, bool menuOpen);
#ifdef OBM_TEST
void testReset();
std::vector<std::string> testLines(double now);  // the first two lines, as they would be written now
#endif
}  // namespace cost
