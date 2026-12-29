// ---------------------------------------------------------------------------
//  Everything that moves, drawn afresh each frame: a list of models to stamp
//  out and where. Whatever is off the screen is dropped as it is added. The
//  rest is worked out by every core the computer has, straight into the
//  graphics card's memory.
// ---------------------------------------------------------------------------
#pragma once

#include "mesh/citizen_mesh.h"
#include "render/mesh.h"

#include <functional>
#include <vector>

namespace cityscape {

// Runs fn(0) to fn(count - 1) across the computer's cores, and waits for them all.
void together(int count, const std::function<void(int)>& fn);

class Stamps {
public:
    // What the camera can see, set once a frame. Until then nothing is dropped.
    static void look(const Mat4& viewProjection);
    static bool sees(const Vec3& at, float size);

    void begin() { jobs_.clear(); dyes_.clear(); patches_.clear(); moods_.clear(); vertices_ = indices_ = 0; }
    void add(const std::vector<Vertex>& model, const std::vector<uint32_t>& order, const Mat4& t) { const Mix one{&model, &order, 1.0f}; put(&one, 1, t, nullptr); }
    void add(const std::vector<Vertex>& model, const std::vector<uint32_t>& order, const Mat4& t, const citizenmesh::Dye& dye) { const Mix one{&model, &order, 1.0f}; put(&one, 1, t, &dye); }
    // Between several poses of one thing. The models must last until `finish`.
    void add(const Mix* mix, int count, const Mat4& t) { put(mix, count, t, nullptr); }
    void add(const Mix* mix, int count, const Mat4& t, const citizenmesh::Dye& dye) { put(mix, count, t, &dye); }
    // The same, with a face that is doing something.
    void add(const Mix* mix, int count, const Mat4& t, const citizenmesh::Dye* dye, const Mood& mood) { put(mix, count, t, dye); jobs_.back().mood = int(moods_.size()); moods_.push_back({mood, t.inverted().transformPoint(mood.target)}); }
    // Moves some corners of the last model added: a wheel, say.
    void move(uint32_t from, uint32_t to, const Mat4& t);
    int  corners() const { return int(vertices_); }
    void finish(Mesh& mesh);

private:
    struct Dyed { citizenmesh::Dye dye; citizenmesh::Dyes of; };
    struct Job { Mix mix[4]; int count; Mat4 t; int dye; uint32_t vertex, index; size_t patch, patches; int mood = -1; };
    struct Felt { Mood mood; Vec3 target; };
    struct Patch { uint32_t from, to; Mat4 t; };
    void put(const Mix* mix, int count, const Mat4& t, const citizenmesh::Dye* dye);
    void stamp(const Job& j, Vertex* vertices, uint32_t* indices) const;

    std::vector<Job>   jobs_;
    std::vector<Dyed>  dyes_;
    std::vector<Patch> patches_;
    std::vector<Felt>  moods_;
    uint32_t vertices_ = 0, indices_ = 0;
};

} // namespace cityscape
