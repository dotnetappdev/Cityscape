// ---------------------------------------------------------------------------
//  Vehicle bodies, in metres. A body is one smooth skin worked out from its side
//  view, its plan and its cross-section, with real openings for the wheels.
//  Windows, lamps and trim are pieces of that same skin, so they follow its curves.
//  +Z is forward, X is across, and the road is at 0.
// ---------------------------------------------------------------------------
#pragma once

#include "render/mesh.h"

#include <array>
#include <vector>

namespace cityscape::bodywork {

// A line through points, going smoothly between them and never beyond them.
class Line {
public:
    Line() = default;
    Line(std::initializer_list<std::pair<float, float>> points);
    float at(float z) const;
    float from() const { return z_.front(); }
    float to() const { return z_.back(); }
private:
    std::vector<float> z_, v_, m_;
};

struct Arch { float z, y, r; };         // the middle of the wheel, and how big the opening is

struct Shape {
    Line top;               // the height down the middle: bonnet, screen, roof, boot
    Line belt;              // the shoulder, where glass meets metal
    Line half;              // how far out the side is
    Line sill;              // the bottom edge
    Line rail;              // how far out the edge of the roof is, as a share of `half`
    std::vector<Arch> arches;
    float lean = 0.0f;      // how far back a flat front leans for each metre above 1
    float drop = 0.09f;     // how far the edge of the roof is below the middle
    bool  box = false;      // slab sides, for a bus or a lorry's cab
};

class Body {
public:
    struct Corner { Vec3 p, n; float z = 0, u = 0; };
    Body(MeshBuilder& mb, Shape s, int detail);
    // A place on the skin. `u` goes round: -1 the left sill, 0 the middle of the roof, 1 the right sill.
    Vec3 on(float z, float u, float out = 0.0f) const;
    // The `u`, on the right, where the skin at z is this high.
    float up(float z, float height) const;
    void skin(const Color& c);
    // A piece of the skin with four corners, each a distance along and a height, on both
    // sides of the vehicle: back bottom, front bottom, front top, back top.
    struct At { float z, y; };
    void side(const At& a, const At& b, const At& c, const At& d, const Color& colour, float out = 0.004f, int across = 6) const;
    // A piece over the top between two places along, reaching `u` to each side at either end.
    void over(float z0, float z1, float u0, float u1, const Color& colour, float out = 0.004f, int along = 6) const;
    // Where the nose (or the tail) is, `x` out from the middle and `y` up.
    float edge(float x, float y, bool nose) const;
    // A piece laid round the nose or the tail, from `x0` out to `x1`, between two heights at
    // either end. On both sides alike.
    void face(bool nose, float x0, float lo0, float hi0, float x1, float lo1, float hi1, const Color& colour, float out = 0.008f, int columns = 8) const;
    // A thin line up the side between two heights: the edge of a door.
    void seam(float z0, float y0, float z1, float y1, const Color& c, float wide = 0.010f) const;
    float front() const { return s_.top.to(); }
    float back() const { return s_.top.from(); }
    const Shape& shape() const { return s_; }

private:
    void cut(const std::vector<Corner>& corners, const Color& colour, float out = 0.0f) const;
    std::vector<std::array<Corner, 3>> faces_; mutable std::vector<std::array<Vec3, 3>> ends_[2];
    void sheet(const std::vector<Vec3>& p, const std::vector<Vec3>& n, int columns, const Color& c, bool flip) const;
    MeshBuilder& mb_; Shape s_; int detail_;
};

// A ring of points (how far out along the axle, how far from it) spun round an axle that
// lies along X. `flip` for the left-hand side.
void spin(MeshBuilder& mb, const Vec3& hub, const std::vector<Vec2>& ring, int sides, const Color& c, bool flip);

} // namespace cityscape::bodywork
