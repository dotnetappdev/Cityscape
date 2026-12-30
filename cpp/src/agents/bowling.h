// Ten-pin bowling: the pins, the ball and the scoring, with nothing drawn. x is
// across the lane, z runs from the foul line to the pins, all in metres.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace cityscape::bowling {

constexpr float kHead = 18.29f, kHalf = 0.527f, kBall = 0.108f, kPin = 0.058f, kTall = 0.38f;

struct Pin  { float x = 0, z = 0, vx = 0, vz = 0, tilt = 0, fall = 0, dirX = 0, dirZ = 1; bool down = false, gone = false; };
struct Ball { float x = 0, z = 0, vx = 0, vz = 0, hook = 0, turned = 0; bool gutter = false; };

struct Rack {
    std::array<Pin, 10> pins;
    Rack() { set(); }
    void set();
    int  standing() const { int n = 0; for (const Pin& p : pins) n += !p.down && !p.gone; return n; }
    void clear() { for (Pin& p : pins) if (p.down) p.gone = true; }
    // Moves everything on; returns how many pins went over in that time.
    int  step(Ball& ball, float dt);
    bool still() const;
};

// Where a game has got to: which frame, which ball in it, and whether it wants a full set of pins.
struct Where { int frame = 0, ball = 0; bool fresh = true, over = false; };
Where where(const std::vector<uint8_t>& rolls);
// Running totals for the ten frames, -1 for those not known yet; returns the last known.
int   totals(const std::vector<uint8_t>& rolls, std::array<int, 10>& out);
// What goes in the little boxes: X, /, - or a number.
std::array<std::array<char, 3>, 10> marks(const std::vector<uint8_t>& rolls);

} // namespace cityscape::bowling
