// ---------------------------------------------------------------------------
//  Vertex format, GPU mesh, and the builder every piece of geometry goes
//  through.
//
//  Everything in the game is generated: there are no imported models. Meshes
//  are flat shaded, so vertices are never shared between triangles and each
//  one carries the face normal of the triangle it belongs to.
// ---------------------------------------------------------------------------
#pragma once

#include "math/vec.h"
#include "math/rng.h"
#include "render/color.h"

#include <cstdint>
#include <optional>
#include <string>
#include <functional>
#include <vector>

namespace cityscape {

// How a surface responds to light, packed into four bytes alongside the
// colour. Flat vertex colours alone cannot tell stone from glass from metal:
// they all come out as the same matt plastic. Roughness and metalness are
// what separate them.
struct Surface {
    uint8_t roughness = 230;   // 0 mirror, 255 completely matt
    uint8_t metalness = 0;     // 0 dielectric, 255 metal
    uint8_t specular  = 40;    // reflectance at normal incidence, dielectrics
    uint8_t material  = 0;     // which procedural texture the shader draws
};

namespace surfaces {
// Must match the material switch in kVertexColorLitFS.
enum Material : uint8_t { Plain = 0, MasonryTex, BrickTex, TileTex, GlassTex,
                          AsphaltTex, GroundTex, PlasterTex, FeltTex, LampTex, LeafTex, PaveTex, RoadPaintTex, OldConcreteTex, LeafCardTex, NeedleCardTex };
// The materials a city is actually made of.
inline constexpr Surface Matt     {245,   0,  28, Plain};   // render, plaster, soil
inline constexpr Surface Stone    {225,   0,  38, MasonryTex};   // masonry, concrete
inline constexpr Surface Brick    {238,   0,  32, BrickTex};
inline constexpr Surface Tile     {205,   0,  52, TileTex};   // roof tiles, slate
inline constexpr Surface Glass    { 28,   0, 150, GlassTex};
inline constexpr Surface Metal    { 95, 235,  60, 0};
inline constexpr Surface Paint    {150,  20,  70, 0};   // vehicle bodywork
inline constexpr Surface Foliage  {235,   0,  30, 0};
inline constexpr Surface Asphalt  {215,   0,  34, AsphaltTex};
inline constexpr Surface Water    { 18,   0, 160, 0};
inline constexpr Surface Ground   {245,   0,  24, GroundTex};
inline constexpr Surface Plaster  {240,   0,  28, PlasterTex};
inline constexpr Surface Paving   {225,   0,  34, PaveTex};      // flagstones and kerbs, trodden
inline constexpr Surface RoadPaint{200,   0,  40, RoadPaintTex}; // worn by tyres
inline constexpr Surface OldConcrete{232, 0, 34, OldConcreteTex};// rain-streaked and patched
inline constexpr Surface Leaves   {225,   0,  30, LeafTex};   // canopies: soft and ragged
inline constexpr Surface Lamp     {120,   0,  40, LampTex};   // lit by the grid after dark
inline constexpr Surface Felt     {235,   0,  26, FeltTex};
inline constexpr Surface Skin     {138,   0,  50, 18};       // light goes a little way in
inline constexpr Surface Cloth    {238,   0,  30, 19};       // a soft bloom at the edges
inline constexpr Surface Hair     {118,   0,  70, 20};
}  // namespace surfaces

#pragma pack(push, 1)
struct Vertex {
    Vec3     position;
    Vec3     normal;
    uint32_t color = 0xFFFFFFFFu;   // RGBA8
    Surface  surface;               // roughness, metalness, specular
};
#pragma pack(pop)

// Adds a copy of a model to a list, moved and turned by `t` (which may scale, but
// not shear). This is the hottest loop there is: hundreds of thousands a frame.
template <typename Paint>
inline void stamp(std::vector<Vertex>& into, std::vector<uint32_t>& indices, const std::vector<Vertex>& model, const std::vector<uint32_t>& order, const Mat4& t, Paint&& paint) {
    const uint32_t base = uint32_t(into.size()); into.resize(base + model.size());
    const float a = t.m[0], b = t.m[1], c = t.m[2], d = t.m[4], e = t.m[5], f = t.m[6], g = t.m[8], h = t.m[9], i = t.m[10], x = t.m[12], y = t.m[13], z = t.m[14];
    Vertex* out = into.data() + base;
    for (const Vertex& v : model) {
        const float px = v.position.x, py = v.position.y, pz = v.position.z, nx = v.normal.x, ny = v.normal.y, nz = v.normal.z;
        out->position = {a * px + d * py + g * pz + x, b * px + e * py + h * pz + y, c * px + f * py + i * pz + z};
        out->normal = {a * nx + d * ny + g * nz, b * nx + e * ny + h * nz, c * nx + f * ny + i * nz};
        out->color = v.color; out->surface = v.surface; paint(*out); ++out;
    }
    const size_t first = indices.size(); indices.resize(first + order.size()); uint32_t* q = indices.data() + first; for (uint32_t k : order) *q++ = base + k;
}

// The same, between several models of one thing in different poses. Where one has
// something on the end the others lack, such as a phone in the hand, it keeps it.
struct Mix { const std::vector<Vertex>* model; const std::vector<uint32_t>* order; float share; };
template <typename Paint>
inline void stampMix(std::vector<Vertex>& into, std::vector<uint32_t>& indices, const Mix* mix, int count, const Mat4& t, Paint&& paint) {
    int full = 0, most = 0; for (int k = 1; k < count; ++k) { if (mix[k].model->size() > mix[full].model->size()) full = k; if (mix[k].share > mix[most].share) most = k; }
    const std::vector<Vertex>& big = *mix[full].model; size_t same = big.size(); for (int k = 0; k < count; ++k) same = std::min(same, mix[k].model->size());
    if (count == 1 || big.size() - same > 400) { stamp(into, indices, *mix[most].model, *mix[most].order, t, paint); return; }
    const size_t base = into.size(); stamp(into, indices, big, *mix[full].order, t, paint);
    for (size_t i = 0; i < same; ++i) {
        Vec3 p{}, n{}; for (int k = 0; k < count; ++k) { const Vertex& v = (*mix[k].model)[i]; p += v.position * mix[k].share; n += v.normal * mix[k].share; }
        into[base + i].position = t.transformPoint(p); into[base + i].normal = {t.m[0] * n.x + t.m[4] * n.y + t.m[8] * n.z, t.m[1] * n.x + t.m[5] * n.y + t.m[9] * n.z, t.m[2] * n.x + t.m[6] * n.y + t.m[10] * n.z};
    }
}

static_assert(sizeof(Vertex) == 32, "vertex layout must stay tightly packed");

// A mesh living on the GPU. Move-only: it owns GL object names.
class Mesh {
public:
    Mesh() = default;
    ~Mesh();
    Mesh(const Mesh&)            = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& other) noexcept;
    Mesh& operator=(Mesh&& other) noexcept;

    // Uploads, replacing anything already there. Safe to call every frame for
    // geometry that changes, such as a terrain chunk being re-meshed.
    void upload(const std::vector<Vertex>& vertices,
                const std::vector<uint32_t>& indices,
                bool dynamic = false);

    void draw() const;

    bool     empty()      const { return indexCount_ == 0; }
    uint32_t indexCount() const { return indexCount_; }
    Vec3     boundsMin()  const { return boundsMin_; }
    Vec3     boundsMax()  const { return boundsMax_; }
    Vec3     boundsCentre() const { return (boundsMin_ + boundsMax_) * 0.5f; }

    void release();

private:
    uint32_t vao_ = 0, vbo_ = 0, ebo_ = 0;
    uint32_t indexCount_    = 0;
    uint32_t vertexCapacity_ = 0;
    uint32_t indexCapacity_  = 0;
    Vec3     boundsMin_{}, boundsMax_{};
};

// Accumulates geometry in local space through a transform stack, then hands
// the result to a Mesh.
class MeshBuilder {
public:
    MeshBuilder() { stack_.reserve(8); }

    size_t vertexCount()   const { return vertices_.size(); }
    size_t triangleCount() const { return indices_.size() / 3; }
    bool   empty()         const { return indices_.empty(); }

    void clear();

    // --- transform stack ---
    void pushMatrix();
    void popMatrix();
    void loadIdentity();
    void translate(const Vec3& t);
    void translate(float x, float y, float z) { translate(Vec3{x, y, z}); }
    void rotateX(float degrees);
    void rotateY(float degrees);
    void rotateZ(float degrees);
    void scale(const Vec3& s);
    void scale(float s) { scale(Vec3{s, s, s}); }
    const Mat4& matrix() const { return current_; }

    // --- primitives ---
    // Winding is counter-clockwise when seen from the front.
    void addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Color& color);
    void addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, const Color& color);

    // Everything added from here on is made of this. The builder keeps it as
    // state rather than threading a material through every call, because a
    // single archetype switches between masonry, glass and metal many times.
    void setSurface(const Surface& s) { surface_ = s; }
    const Surface& surface() const { return surface_; }
    // Saves and restores the current surface alongside the transform.
    // Rewrites the surface of everything built so far, from its colour.
    template <typename F> void resurface(F&& f) { for (Vertex& v : vertices_) v.surface = f(v.color, v.surface); }
    void pushSurface(const Surface& s) { surfaceStack_.push_back(surface_); surface_ = s; }
    void popSurface() {
        if (!surfaceStack_.empty()) { surface_ = surfaceStack_.back(); surfaceStack_.pop_back(); }
    }

    std::vector<Vertex>& mutableVertices() { return vertices_; }
    // A model built elsewhere, colours, surfaces and all.
    void addModel(const std::vector<Vertex>& v, const std::vector<uint32_t>& order) { const uint32_t base = uint32_t(vertices_.size()); for (const Vertex& p : v) vertices_.push_back({transformPoint(p.position), current_.transformDirection(p.normal).normalised(), p.color, p.surface}); for (uint32_t k : order) indices_.push_back(base + k); }

    // Per-corner normals and colours, for ground that should roll rather than
    // break into facets. World space only: normals are not transformed.
    void addSmoothTriangle(const Vec3 (&p)[3], const Vec3 (&n)[3], const Color (&c)[3]);

    // A triangle whose corners each carry their own surface: cut-out leaves.
    void addCardTriangle(const Vec3 (&p)[3], const Vec3 (&n)[3], const Color (&c)[3], const Surface (&s)[3]);
    // A smooth sheet of shared points, `columns` to a row, front face to the
    // side that rows x columns turn towards.
    void addGrid(const std::vector<Vec3>& p, const std::vector<Vec3>& n, const std::vector<Color>& c, int columns);
    void addBox(const Vec3& centre, const Vec3& size, const Color& wall,
                std::optional<Color> top = std::nullopt,
                std::optional<Color> bottom = std::nullopt);
    void addBoxMinMax(const Vec3& min, const Vec3& max, const Color& wall,
                      std::optional<Color> top = std::nullopt);
    // Like addBox but positioned by the centre of its base, which is how
    // buildings are placed on the ground.
    void addGroundedBox(const Vec3& baseCentre, const Vec3& size, const Color& wall,
                        std::optional<Color> top = std::nullopt);

    // A box with its vertical corners cut off, positioned like addGroundedBox.
    // Four right-angled corners on every mass is what makes a town of boxes
    // look like a town of boxes; taking a slice off each one reads as
    // architecture at almost no cost.
    void addChamferedBox(const Vec3& baseCentre, const Vec3& size, float chamfer,
                         const Color& wall, std::optional<Color> top = std::nullopt);

    void addGableRoof(const Vec3& baseCentre, const Vec3& footprint, float height,
                      const Color& color, bool ridgeAlongZ = true, float overhang = 0.08f,
                      std::optional<Color> gableWall = std::nullopt,
                      Surface gableSurface = surfaces::Stone);
    void addHipRoof(const Vec3& baseCentre, const Vec3& footprint, float height,
                    const Color& color, float ridgeFraction = 0.4f, float overhang = 0.08f);
    void addPyramid(const Vec3& baseCentre, const Vec3& footprint, float height,
                    const Color& color);

    void addCylinder(const Vec3& baseCentre, float radiusBottom, float radiusTop,
                     float height, int sides, const Color& color,
                     bool capTop = true, bool capBottom = false,
                     std::optional<Color> topColor = std::nullopt);
    void addCone(const Vec3& baseCentre, float radius, float height, int sides,
                 const Color& color);
    void addFacetedSphere(const Vec3& centre, const Vec3& radii, int rings, int segments,
                          const Color& color, float jitter = 0.0f, Rng* rng = nullptr);

    // Flat on the ground, facing up. Used for road surfaces and zone overlays.
    void addFlatQuad(const Vec3& centre, float sizeX, float sizeZ, const Color& color);
    // Upright, facing -Z before the current transform. Used for signs.
    void addPanel(const Vec3& centre, float width, float height, const Color& color);

    const std::vector<Vertex>&   vertices() const { return vertices_; }
    const std::vector<uint32_t>& indices()  const { return indices_; }

    // Lays the flat paving added since `firstIndex` over ground that rises
    // through it. `rise(x, z)` is how far the ground stands above `baseY`.
    void drape(size_t firstIndex, float baseY, float below, const std::function<float(float, float)>& rise);

    // Uploads into `target`, leaving the builder's contents intact.
    void toMesh(Mesh& target, bool dynamic = false) const;

private:
    Vec3 transformPoint(const Vec3& p) const { return current_.transformPoint(p); }

    std::vector<Vertex>   vertices_;
    std::vector<uint32_t> indices_;
    Mat4                  current_ = Mat4::identity();
    std::vector<Mat4>     stack_;
    Surface               surface_ = surfaces::Matt;
    std::vector<Surface>  surfaceStack_;
};

} // namespace cityscape
