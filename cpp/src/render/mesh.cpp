#include "render/mesh.h"
#include "math/bend.h"
#include "platform/gl.h"

#include <unordered_map>
#include <cstring>
#include <array>
#include <cmath>
#include <utility>

namespace cityscape {

// --- Mesh -----------------------------------------------------------------

Mesh::~Mesh() { release(); }

Mesh::Mesh(Mesh&& o) noexcept
    : vao_(o.vao_), vbo_(o.vbo_), ebo_(o.ebo_),
      indexCount_(o.indexCount_), vertexCapacity_(o.vertexCapacity_),
      indexCapacity_(o.indexCapacity_), boundsMin_(o.boundsMin_), boundsMax_(o.boundsMax_) {
    o.vao_ = o.vbo_ = o.ebo_ = 0;
    o.indexCount_ = o.vertexCapacity_ = o.indexCapacity_ = 0;
}

Mesh& Mesh::operator=(Mesh&& o) noexcept {
    if (this != &o) {
        release();
        vao_ = o.vao_; vbo_ = o.vbo_; ebo_ = o.ebo_;
        indexCount_ = o.indexCount_;
        vertexCapacity_ = o.vertexCapacity_;
        indexCapacity_  = o.indexCapacity_;
        boundsMin_ = o.boundsMin_; boundsMax_ = o.boundsMax_;
        o.vao_ = o.vbo_ = o.ebo_ = 0;
        o.indexCount_ = o.vertexCapacity_ = o.indexCapacity_ = 0;
    }
    return *this;
}

void Mesh::release() {
    if (ebo_) { gl::DeleteBuffers(1, &ebo_); ebo_ = 0; }
    if (vbo_) { gl::DeleteBuffers(1, &vbo_); vbo_ = 0; }
    if (vao_) { gl::DeleteVertexArrays(1, &vao_); vao_ = 0; }
    indexCount_ = vertexCapacity_ = indexCapacity_ = 0;
}

void Mesh::upload(const std::vector<Vertex>& vertices,
                  const std::vector<uint32_t>& indices,
                  bool dynamic) {
    indexCount_ = uint32_t(indices.size());
    if (vertices.empty() || indices.empty()) {
        indexCount_ = 0;
        boundsMin_ = boundsMax_ = Vec3{};
        return;
    }

    boundsMin_ = boundsMax_ = vertices[0].position;
    for (const Vertex& v : vertices) {
        boundsMin_ = minv(boundsMin_, v.position);
        boundsMax_ = maxv(boundsMax_, v.position);
    }

    if (!vao_) {
        gl::GenVertexArrays(1, &vao_);
        gl::GenBuffers(1, &vbo_);
        gl::GenBuffers(1, &ebo_);
    }

    const gl::GLenum usage = dynamic ? gl::DYNAMIC_DRAW : gl::STATIC_DRAW;
    const auto vertexBytes = gl::GLsizeiptr(vertices.size() * sizeof(Vertex));
    const auto indexBytes  = gl::GLsizeiptr(indices.size() * sizeof(uint32_t));

    gl::BindVertexArray(vao_);

    gl::BindBuffer(gl::ARRAY_BUFFER, vbo_);
    // Reallocating every frame stalls the driver, so grow the store only when
    // the new data no longer fits and overwrite in place otherwise.
    if (vertices.size() > vertexCapacity_) {
        gl::BufferData(gl::ARRAY_BUFFER, vertexBytes, vertices.data(), usage);
        vertexCapacity_ = uint32_t(vertices.size());
    } else {
        gl::BufferSubData(gl::ARRAY_BUFFER, 0, vertexBytes, vertices.data());
    }

    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, ebo_);
    if (indices.size() > indexCapacity_) {
        gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, indexBytes, indices.data(), usage);
        indexCapacity_ = uint32_t(indices.size());
    } else {
        gl::BufferSubData(gl::ELEMENT_ARRAY_BUFFER, 0, indexBytes, indices.data());
    }

    describe();
    gl::BindVertexArray(0);
}

void Mesh::describe() {
    constexpr auto stride = gl::GLsizei(sizeof(Vertex));
    gl::VertexAttribPointer(0, 3, gl::FLOAT, gl::FALSE_, stride,
                            reinterpret_cast<const void*>(offsetof(Vertex, position)));
    gl::EnableVertexAttribArray(0);
    gl::VertexAttribPointer(1, 3, gl::FLOAT, gl::FALSE_, stride,
                            reinterpret_cast<const void*>(offsetof(Vertex, normal)));
    gl::EnableVertexAttribArray(1);
    // Normalised unsigned bytes, so the shader sees colour in 0..1.
    // Roughness, metalness and specular, normalised to 0..1 in the shader.
    gl::EnableVertexAttribArray(3);
    gl::VertexAttribPointer(3, 4, gl::UNSIGNED_BYTE, gl::TRUE_, stride,
                            reinterpret_cast<const void*>(offsetof(Vertex, surface)));

    gl::VertexAttribPointer(2, 4, gl::UNSIGNED_BYTE, gl::TRUE_, stride,
                            reinterpret_cast<const void*>(offsetof(Vertex, color)));
    gl::EnableVertexAttribArray(2);
}

bool Mesh::open(uint32_t vertices, uint32_t indices, Vertex*& v, uint32_t*& i) {
    indexCount_ = indices;
    if (!vertices || !indices) { indexCount_ = 0; return false; }
    const bool fresh = !vao_;
    if (fresh) { gl::GenVertexArrays(1, &vao_); gl::GenBuffers(1, &vbo_); gl::GenBuffers(1, &ebo_); }
    gl::BindVertexArray(vao_); gl::BindBuffer(gl::ARRAY_BUFFER, vbo_);
    if (vertices > vertexCapacity_) { vertexCapacity_ = vertices + vertices / 4; gl::BufferData(gl::ARRAY_BUFFER, gl::GLsizeiptr(size_t(vertexCapacity_) * sizeof(Vertex)), nullptr, gl::STREAM_DRAW); }
    gl::BindBuffer(gl::ELEMENT_ARRAY_BUFFER, ebo_);
    if (indices > indexCapacity_) { indexCapacity_ = indices + indices / 4; gl::BufferData(gl::ELEMENT_ARRAY_BUFFER, gl::GLsizeiptr(size_t(indexCapacity_) * sizeof(uint32_t)), nullptr, gl::STREAM_DRAW); }
    if (fresh) describe();
    // The old contents may still be being drawn. Throwing them away gets new
    // memory at once, instead of waiting for the card to finish.
    const gl::GLbitfield how = gl::MAP_WRITE_BIT | gl::MAP_INVALIDATE_BUFFER_BIT;
    v = static_cast<Vertex*>(gl::MapBufferRange(gl::ARRAY_BUFFER, 0, gl::GLsizeiptr(size_t(vertices) * sizeof(Vertex)), how));
    i = static_cast<uint32_t*>(gl::MapBufferRange(gl::ELEMENT_ARRAY_BUFFER, 0, gl::GLsizeiptr(size_t(indices) * sizeof(uint32_t)), how));
    mapped_ = v && i;
    if (!mapped_) {
        if (v) gl::UnmapBuffer(gl::ARRAY_BUFFER);
        if (i) gl::UnmapBuffer(gl::ELEMENT_ARRAY_BUFFER);
        spareV_.resize(vertices); spareI_.resize(indices); v = spareV_.data(); i = spareI_.data();
    }
    gl::BindVertexArray(0);
    return true;
}

void Mesh::close() {
    gl::BindVertexArray(vao_); gl::BindBuffer(gl::ARRAY_BUFFER, vbo_);
    if (mapped_) {
        // Rarely, the memory is lost while it is being written: skip that frame.
        if (!gl::UnmapBuffer(gl::ARRAY_BUFFER)) indexCount_ = 0;
        if (!gl::UnmapBuffer(gl::ELEMENT_ARRAY_BUFFER)) indexCount_ = 0;
    } else {
        gl::BufferSubData(gl::ARRAY_BUFFER, 0, gl::GLsizeiptr(spareV_.size() * sizeof(Vertex)), spareV_.data());
        gl::BufferSubData(gl::ELEMENT_ARRAY_BUFFER, 0, gl::GLsizeiptr(spareI_.size() * sizeof(uint32_t)), spareI_.data());
    }
    mapped_ = false; gl::BindVertexArray(0);
}

void Mesh::draw() const {
    if (!vao_ || indexCount_ == 0) return;
    gl::BindVertexArray(vao_);
    gl::DrawElements(gl::TRIANGLES, gl::GLsizei(indexCount_), gl::UNSIGNED_INT, nullptr);
    gl::BindVertexArray(0);
    ++tally.calls; tally.triangles += indexCount_ / 3;
}

Mesh::Tally Mesh::tally;
static Mat4 gLook = Mat4::identity(); static bool gLookBent = false;
void Mesh::look(const Mat4& m, bool bent) { gLook = m; gLookBent = bent && bend::on; }

void Mesh::drawIfSeen() const {
    if (!vao_ || indexCount_ == 0) return;
    if (sees(boundsMin_, boundsMax_)) draw();
}

bool Mesh::sees(const Vec3& low, const Vec3& high) {
    Vec3 lo = low, hi = high;
    if (gLookBent) {
        // Where the box ends up, with room for its sides having bowed.
        Vec3 least{1e9f, 0, 1e9f}, most{-1e9f, 0, -1e9f}; for (int k = 0; k < 5; ++k) { const Vec3 s = k == 4 ? bend::shift((low.x + high.x) * 0.5f, (low.z + high.z) * 0.5f) : bend::shift(k & 1 ? high.x : low.x, k & 2 ? high.z : low.z); least.x = std::min(least.x, s.x); least.z = std::min(least.z, s.z); most.x = std::max(most.x, s.x); most.z = std::max(most.z, s.z); }
        const float room = std::max(high.x - low.x, high.z - low.z) * 0.06f; lo.x += least.x - room; lo.z += least.z - room; hi.x += most.x + room; hi.z += most.z + room;
    }
    // Outside if all eight corners are past the same edge. The near and far ends
    // do not count: a shadow can fall from beyond them.
    int past[4] = {};
    for (int k = 0; k < 8; ++k) {
        const Vec4 c = gLook * Vec4{Vec3{k & 1 ? hi.x : lo.x, k & 2 ? hi.y : lo.y, k & 4 ? hi.z : lo.z}, 1.0f};
        past[0] += c.x > c.w; past[1] += c.x < -c.w; past[2] += c.y > c.w; past[3] += c.y < -c.w;
    }
    for (int p : past) if (p == 8) return false;
    return true;
}

// --- MeshBuilder ----------------------------------------------------------

void MeshBuilder::split(float most) {
    // The longest side first, and always by its own length alone, so that two
    // triangles sharing a side both cut it in the same place and no crack opens.
    std::unordered_map<uint64_t, uint32_t> cut; std::vector<uint32_t> todo; todo.swap(indices_); std::vector<uint32_t> kept; kept.reserve(todo.size());
    const auto across = [&](uint32_t a, uint32_t b) { const Vec3 d = vertices_[a].position - vertices_[b].position; return d.x * d.x + d.z * d.z; };
    const auto middle = [&](uint32_t a, uint32_t b) {
        const auto [it, fresh] = cut.try_emplace((uint64_t(std::min(a, b)) << 32) | std::max(a, b), uint32_t(vertices_.size())); if (!fresh) return it->second;
        Vertex v = vertices_[a]; const Vertex w = vertices_[b]; v.position = (v.position + w.position) * 0.5f; v.normal = (v.normal + w.normal).normalised();
        uint8_t p[4], q[4]; std::memcpy(p, &v.color, 4); std::memcpy(q, &w.color, 4); for (int i = 0; i < 4; ++i) p[i] = uint8_t((int(p[i]) + int(q[i]) + 1) / 2); std::memcpy(&v.color, p, 4);
        static_assert(sizeof(v.surface) == 4); std::memcpy(p, &v.surface, 4); std::memcpy(q, &w.surface, 4); for (int i = 0; i < 3; ++i) p[i] = uint8_t((int(p[i]) + int(q[i]) + 1) / 2); std::memcpy(&v.surface, p, 4);
        vertices_.push_back(v); return it->second;
    };
    std::vector<std::array<uint32_t, 3>> stack; const float far = most * most;
    for (size_t i = 0; i + 2 < todo.size(); i += 3) {
        stack.push_back({todo[i], todo[i + 1], todo[i + 2]});
        while (!stack.empty()) {
            const auto t = stack.back(); stack.pop_back(); const float ab = across(t[0], t[1]), bc = across(t[1], t[2]), ca = across(t[2], t[0]), top = std::max({ab, bc, ca});
            if (top <= far) { kept.insert(kept.end(), t.begin(), t.end()); continue; }
            const int k = top == ab ? 0 : top == bc ? 1 : 2; const uint32_t a = t[size_t(k)], b = t[size_t((k + 1) % 3)], c = t[size_t((k + 2) % 3)], m = middle(a, b); stack.push_back({a, m, c}); stack.push_back({m, b, c});
        }
    }
    indices_ = std::move(kept);
}

namespace {
struct Turned { Vec3 x, y, z; Vec3 operator()(const Vec3& v) const { return x * v.x + y * v.y + z * v.z; } };
Turned turnedBy(const Vec3& k, float a) {
    const float c = std::cos(a), s = std::sin(a), t = 1 - c;
    return {{t * k.x * k.x + c, t * k.x * k.y + s * k.z, t * k.x * k.z - s * k.y}, {t * k.x * k.y - s * k.z, t * k.y * k.y + c, t * k.y * k.z + s * k.x}, {t * k.x * k.z + s * k.y, t * k.y * k.z - s * k.x, t * k.z * k.z + c}};
}
Turned both(const Turned& a, const Turned& b) { return {a(b.x), a(b.y), a(b.z)}; }
} // namespace

void express(std::vector<Vertex>& v, const Features* const* faces, const float* shares, int count, const Mood& mood, const Vec3& target) {
    Vec3 centre[2]{}, pivot{}, side{}, up{}, ahead{}; const Features* main = nullptr; float all = 0;
    for (int k = 0; k < count; ++k) if (const Features* f = faces[k]; f && f->on) { const float w = shares[k]; all += w; if (!main) main = f; centre[0] += f->centre[0] * w; centre[1] += f->centre[1] * w; pivot += f->pivot * w; side += f->side * w; up += f->up * w; ahead += f->ahead * w; }
    if (!main || all < 0.01f) return; const float even = 1.0f / all; centre[0] = centre[0] * even; centre[1] = centre[1] * even; pivot = pivot * even; ahead = ahead.normalised(); up = (up - ahead * dot(up, ahead)).normalised(); side = cross(up, ahead);

    // Where they are looking: the eyes go first and furthest, and the head follows part of the way.
    const Vec3 way = target - (centre[0] + centre[1]) * 0.5f; const float x = dot(way, side), y = dot(way, up), z = dot(way, ahead), yaw = std::atan2(x, z), pitch = std::atan2(y, std::sqrt(x * x + z * z));
    const float k = mood.looks * (1.0f - smoothstepf(1.15f, 1.75f, std::fabs(yaw))) * (1.0f - smoothstepf(0.7f, 1.1f, std::fabs(pitch)));
    const float hy = k * clampf(yaw * 0.62f, -0.85f, 0.85f) + mood.yaw * 0.12f * (1 - k), hp = k * clampf(pitch * 0.5f, -0.35f, 0.35f) + mood.nod, ey = clampf(lerpf(mood.yaw, yaw - hy + mood.yaw * 0.06f, k), -0.48f, 0.48f), ep = clampf(lerpf(mood.pitch, pitch - hp + mood.pitch * 0.06f, k), -0.34f, 0.28f);

    float w[Features::Count]; for (int i = 0; i < Features::Count; ++i) w[i] = mood.w[i];
    // The lids follow the eyes down, and a grin and a blink are not both at full.
    w[Features::Blink] = clampf(w[Features::Blink] + std::max(0.0f, -ep) * 0.75f - std::max(0.0f, ep) * 0.2f, -0.1f, 1.0f); w[Features::Grin] *= 1.0f - 0.35f * std::max(0.0f, w[Features::Blink]);
    for (int q = 0; q < count; ++q) if (const Features* f = faces[q]; f && f->on) for (const Features::Move& m : f->moves) { const float s = w[m.what] * shares[q] * even; if (s == 0.0f || m.at >= v.size()) continue; v[m.at].position += m.d * s; v[m.at].normal += m.n * s; }
    const Turned look = both(turnedBy(up, ey), turnedBy(side, -ep));
    for (int e = 0; e < 2; ++e) for (uint32_t i : main->eye[e]) if (i < v.size()) { v[i].position = centre[e] + look(v[i].position - centre[e]); v[i].normal = look(v[i].normal); }
    if (std::fabs(hy) + std::fabs(hp) + std::fabs(mood.tilt) < 0.002f) return;
    const Turned turn = both(turnedBy(up, hy), both(turnedBy(side, -hp), turnedBy(ahead, mood.tilt)));
    for (const Features::Share& s : main->head) if (s.at < v.size()) { Vertex& c = v[s.at]; const Vec3 p = pivot + turn(c.position - pivot), n = turn(c.normal); if (s.w > 0.995f) { c.position = p; c.normal = n; } else { c.position = lerp(c.position, p, s.w); c.normal = lerp(c.normal, n, s.w); } }
}

void MeshBuilder::clear() {
    vertices_.clear();
    indices_.clear(); features = {};
    current_ = Mat4::identity();
    stack_.clear();
}

void MeshBuilder::pushMatrix() { stack_.push_back(current_); }

void MeshBuilder::popMatrix() {
    if (stack_.empty()) return;          // unbalanced pop: keep the current one
    current_ = stack_.back();
    stack_.pop_back();
}

void MeshBuilder::loadIdentity()              { current_ = Mat4::identity(); }
void MeshBuilder::translate(const Vec3& t)    { current_ = current_ * Mat4::translation(t); }
void MeshBuilder::rotateX(float degrees)      { current_ = current_ * Mat4::rotationX(degrees * kDeg2Rad); }
void MeshBuilder::rotateY(float degrees)      { current_ = current_ * Mat4::rotationY(degrees * kDeg2Rad); }
void MeshBuilder::rotateZ(float degrees)      { current_ = current_ * Mat4::rotationZ(degrees * kDeg2Rad); }
void MeshBuilder::scale(const Vec3& s)        { current_ = current_ * Mat4::scaling(s); }

void MeshBuilder::addTriangle(const Vec3& a, const Vec3& b, const Vec3& c, const Color& color) {
    const Vec3 pa = transformPoint(a);
    const Vec3 pb = transformPoint(b);
    const Vec3 pc = transformPoint(c);

    Vec3 normal = cross(pb - pa, pc - pa);
    const float len = normal.length();
    if (len < 1e-12f) return;            // degenerate, nothing to draw
    normal = normal / len;

    const uint32_t base = uint32_t(vertices_.size());
    const uint32_t packed = color.packed();
    vertices_.push_back({pa, normal, packed, surface_});
    vertices_.push_back({pb, normal, packed, surface_});
    vertices_.push_back({pc, normal, packed, surface_});
    indices_.push_back(base);
    indices_.push_back(base + 1);
    indices_.push_back(base + 2);
}

void MeshBuilder::addSmoothTriangle(const Vec3 (&p)[3], const Vec3 (&n)[3], const Color (&c)[3]) {
    const uint32_t base = uint32_t(vertices_.size());
    for (int i = 0; i < 3; ++i) {
        vertices_.push_back({transformPoint(p[i]), n[i].normalised(), c[i].packed(), surface_});
        indices_.push_back(base + uint32_t(i));
    }
}

void MeshBuilder::addCardTriangle(const Vec3 (&p)[3], const Vec3 (&n)[3], const Color (&c)[3], const Surface (&s)[3]) {
    const uint32_t base = uint32_t(vertices_.size());
    for (int i = 0; i < 3; ++i) {
        vertices_.push_back({transformPoint(p[i]), current_.transformDirection(n[i]).normalised(), c[i].packed(), s[i]});
        indices_.push_back(base + uint32_t(i));
    }
}

void MeshBuilder::append(const MeshBuilder& made) {
    const uint32_t base = uint32_t(vertices_.size()); vertices_.reserve(vertices_.size() + made.vertices_.size()); indices_.reserve(indices_.size() + made.indices_.size());
    for (Vertex v : made.vertices_) { v.position = transformPoint(v.position); v.normal = current_.transformDirection(v.normal).normalised(); vertices_.push_back(v); }
    for (uint32_t i : made.indices_) indices_.push_back(base + i);
}

void MeshBuilder::addGrid(const std::vector<Vec3>& p, const std::vector<Vec3>& n, const std::vector<Color>& c, int columns) {
    const uint32_t base = uint32_t(vertices_.size()), w = uint32_t(columns);
    for (size_t i = 0; i < p.size(); ++i)
        vertices_.push_back({transformPoint(p[i]), current_.transformDirection(n[i]).normalised(), c[i].packed(), surface_});
    for (uint32_t i = 0; i + w < uint32_t(p.size()); i += w)
        for (uint32_t k = 0; k + 1 < w; ++k) {
            const uint32_t a = base + i + k, b = a + w;
            for (uint32_t q : {a, b, b + 1, a, b + 1, a + 1}) indices_.push_back(q);
        }
}

void MeshBuilder::addQuad(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d,
                          const Color& color) {
    if (rooms_ && surface_.material == surfaces::GlassTex) {
        // An upright pane carries where on it you are, which the shader turns into a view of the room.
        const Vec3 pa = transformPoint(a), pb = transformPoint(b), pc = transformPoint(c), pd = transformPoint(d);
        if (std::fabs(pa.y - pb.y) < 0.01f && pd.y - pa.y > 0.06f && pc.y - pb.y > 0.06f && (pb - pa).length() > 0.07f) {
            const Vec3 n = cross(pb - pa, pd - pa).normalised(); const uint32_t base = uint32_t(vertices_.size());
            // One number for the pane, from where it is, so a rebuild finds the same people in.
            // Side by side in a wall of glass they share a storey, and must agree about the rooms they look into.
            const bool sheet = pd.y - pa.y > 0.273f; const Vec3 k = sheet ? Vec3{std::round(n.x * 3), pa.y, std::round(n.z * 3)} : pa;
            const uint32_t h = (uint32_t(int32_t(std::lround(k.x * 50))) * 73856093u) ^ (uint32_t(int32_t(std::lround(k.y * 50))) * 19349663u) ^ (uint32_t(int32_t(std::lround(k.z * 50))) * 83492791u);
            const uint8_t what = rooms_ >= 8 && color.a < 0.09f ? uint8_t(6 * 32 + (rooms_ - 8) * 8 + int((h >> 9) % 7u)) : uint8_t((rooms_ >= 8 ? 1 : color.a < 0.09f && rooms_ == 2 && sheet ? 1 : rooms_ == 3 && color.a >= 0.09f && !sheet ? 2 : rooms_) * 32 + int((h >> 9) % 31u)); const Vec3 p[4] = {pa, pb, pc, pd};
            for (int i = 0; i < 4; ++i) vertices_.push_back({p[i], n, color.packed(), Surface{uint8_t(i == 1 || i == 2 ? 255 : 0), uint8_t(i > 1 ? 255 : 0), what, 28}});
            for (uint32_t q : {0u, 1u, 2u, 0u, 2u, 3u}) indices_.push_back(base + q);
            return;
        }
    }
    addTriangle(a, b, c, color);
    addTriangle(a, c, d, color);
}

void MeshBuilder::addBox(const Vec3& centre, const Vec3& size, const Color& wall,
                         std::optional<Color> top, std::optional<Color> bottom) {
    const Vec3 h = size * 0.5f;
    const float x0 = centre.x - h.x, x1 = centre.x + h.x;
    const float y0 = centre.y - h.y, y1 = centre.y + h.y;
    const float z0 = centre.z - h.z, z1 = centre.z + h.z;

    const Color topColor    = top.value_or(wall.shaded(1.12f));
    const Color bottomColor = bottom.value_or(wall.shaded(0.72f));

    // Slight per-face shading so the silhouette reads without a light source.
    const Color north = wall.shaded(0.94f);
    const Color south = wall.shaded(1.03f);
    const Color east  = wall.shaded(0.88f);
    const Color west  = wall.shaded(0.99f);

    addQuad({x0,y0,z1}, {x1,y0,z1}, {x1,y1,z1}, {x0,y1,z1}, south);  // +Z
    addQuad({x1,y0,z0}, {x0,y0,z0}, {x0,y1,z0}, {x1,y1,z0}, north);  // -Z
    addQuad({x1,y0,z1}, {x1,y0,z0}, {x1,y1,z0}, {x1,y1,z1}, east);   // +X
    addQuad({x0,y0,z0}, {x0,y0,z1}, {x0,y1,z1}, {x0,y1,z0}, west);   // -X
    addQuad({x0,y1,z1}, {x1,y1,z1}, {x1,y1,z0}, {x0,y1,z0}, topColor);
    addQuad({x0,y0,z0}, {x1,y0,z0}, {x1,y0,z1}, {x0,y0,z1}, bottomColor);
}

void MeshBuilder::addBoxMinMax(const Vec3& min, const Vec3& max, const Color& wall,
                               std::optional<Color> top) {
    addBox((min + max) * 0.5f, max - min, wall, top);
}

void MeshBuilder::addGroundedBox(const Vec3& baseCentre, const Vec3& size, const Color& wall,
                                 std::optional<Color> top) {
    addBox({baseCentre.x, baseCentre.y + size.y * 0.5f, baseCentre.z}, size, wall, top);
}

void MeshBuilder::addChamferedBox(const Vec3& baseCentre, const Vec3& size, float chamfer,
                                  const Color& wall, std::optional<Color> top) {
    const float hx = size.x * 0.5f, hz = size.z * 0.5f;
    const float c = std::min(chamfer, std::min(hx, hz) * 0.5f);
    if (c <= 0.002f || size.y <= 0.0f) {
        addGroundedBox(baseCentre, size, wall, top);
        return;
    }

    const float y0 = baseCentre.y, y1 = baseCentre.y + size.y;
    const float cx = baseCentre.x, cz = baseCentre.z;

    // Walked in the same direction as addBox's faces, so each wall ends up
    // wound counter-clockwise seen from outside and keeps its outward normal.
    const float ox[8] = {-hx + c,  hx - c,  hx,      hx,     hx - c, -hx + c, -hx,     -hx};
    const float oz[8] = { hz,      hz,      hz - c, -hz + c, -hz,    -hz,     -hz + c,  hz - c};

    for (int i = 0; i < 8; ++i) {
        const int j = (i + 1) % 8;
        const float ax = cx + ox[i], az = cz + oz[i];
        const float bx = cx + ox[j], bz = cz + oz[j];
        if (std::fabs(ax - bx) < 1e-5f && std::fabs(az - bz) < 1e-5f) continue;

        // Face the light the way a box does, so a chamfered wall sits beside
        // a plain one without a seam in the shading.
        const float dx = bx - ax, dz = bz - az;
        const float len = std::sqrt(dx * dx + dz * dz);
        const float nx = len > 0.0f ? -dz / len : 0.0f;
        const float nz = len > 0.0f ?  dx / len : 0.0f;
        const float lit = 0.955f - nx * 0.055f + nz * 0.045f;

        addQuad({ax, y0, az}, {bx, y0, bz}, {bx, y1, bz}, {ax, y1, az}, wall.shaded(lit));
    }

    const Color topColor = top.value_or(wall.shaded(1.12f));
    for (int i = 0; i < 8; ++i) {
        const int j = (i + 1) % 8;
        addTriangle({cx, y1, cz}, {cx + ox[i], y1, cz + oz[i]}, {cx + ox[j], y1, cz + oz[j]},
                    topColor);
    }
}

// What a carpenter and a plumber add to a bare roof: soffits, fascias with a gutter on
// them, and a capping along the ridge. `eaves` go round with the slope on their left.
void MeshBuilder::dressRoof(const std::vector<std::pair<Vec3, Vec3>>& eaves, const std::vector<std::pair<Vec3, Vec3>>& verges, const Vec3& ridgeA, const Vec3& ridgeB, const Color& color) {
    const float* t = current_.m; const float m = 0.1163f / std::max(0.05f, std::sqrt(t[0] * t[0] + t[1] * t[1] + t[2] * t[2]));    // a metre, at the size this is being drawn
    const Color board = Color{0.82f, 0.80f, 0.76f, 1.0f}, gutter = Color{0.13f, 0.13f, 0.14f, 1.0f};
    const auto bar = [&](const Vec3& a, const Vec3& b, const Vec3& up, const Vec3& out, const Color& c) {      // a square bar from a to b, `up` tall and `out` thick
        const Vec3 p[8] = {a, b, b + up, a + up, a + out, b + out, b + up + out, a + up + out}; addQuad(p[4], p[5], p[6], p[7], c); addQuad(p[3], p[2], p[1], p[0], c); addQuad(p[7], p[6], p[2], p[3], c); addQuad(p[0], p[1], p[5], p[4], c); addQuad(p[0], p[4], p[7], p[3], c); addQuad(p[5], p[1], p[2], p[6], c); };
    pushSurface(surfaces::Matt);
    for (const auto& [a, b] : eaves) {
        const Vec3 along = (b - a).normalised(), out{-along.z, 0, along.x}; const Vec3 o = out * -1.0f;
        bar(a - Vec3{0, 0.17f * m, 0}, b - Vec3{0, 0.17f * m, 0}, {0, 0.17f * m, 0}, o * (0.03f * m), board);
        // Half a pipe, near enough: three sides of one.
        const Vec3 g = o * (0.03f * m) - Vec3{0, 0.05f * m, 0}, A = a + g, B = b + g; const Vec3 q[4] = {{}, o * (0.02f * m) - Vec3{0, 0.06f * m, 0}, o * (0.07f * m) - Vec3{0, 0.06f * m, 0}, o * (0.09f * m)};
        for (int k = 0; k < 3; ++k) { addQuad(A + q[k], B + q[k], B + q[k + 1], A + q[k + 1], gutter); addQuad(A + q[k + 1], B + q[k + 1], B + q[k], A + q[k], gutter.shaded(0.7f)); }
        addTriangle(A, A + q[1], A + q[3], gutter); addTriangle(B, B + q[3], B + q[1], gutter); addTriangle(A + q[1], A + q[2], A + q[3], gutter); addTriangle(B + q[1], B + q[3], B + q[2], gutter);
        // The soffit, back to the wall.
        const Vec3 in = out * (0.6f * m); addQuad(a - Vec3{0, 0.16f * m, 0} + in, b - Vec3{0, 0.16f * m, 0} + in, b - Vec3{0, 0.16f * m, 0}, a - Vec3{0, 0.16f * m, 0}, board.shaded(0.62f)); addQuad(a - Vec3{0, 0.16f * m, 0}, b - Vec3{0, 0.16f * m, 0}, b - Vec3{0, 0.16f * m, 0} + in, a - Vec3{0, 0.16f * m, 0} + in, board.shaded(0.62f));
    }
    for (const auto& [a, b] : verges) {
        // Bargeboards up the gable, and the shaded underside of the tiles behind them.
        const Vec3 flat = Vec3{b.x - a.x, 0, b.z - a.z}.normalised(), out{flat.z, 0, -flat.x}; const Vec3 drop{0, 0.19f * m, 0}; bar(a - drop, b - drop, drop, out * (0.03f * m), board); bar(a - drop, b - drop, drop, out * (-0.03f * m), board);
    }
    popSurface();
    // Ridge tiles, a hoop of four sides, and a joint at every one of them.
    const Vec3 l = ridgeB - ridgeA; const float len = l.length(); if (len < 0.1f * m) return; const Vec3 u = l / len, s = Vec3{-u.z, 0, u.x}; const int n = std::clamp(int(len / (0.45f * m)), 1, 24); pushSurface(surfaces::Plaster); const Color cap = color.shaded(0.86f);
    for (int i = 0; i < n; ++i) {
        const Vec3 a = ridgeA + u * (len * float(i) / float(n)), b = ridgeA + u * (len * (float(i) + 0.96f) / float(n)); const float r = 0.13f * m; const Vec3 h[5] = {s * -r - Vec3{0, 0.10f * m, 0}, s * (-r * 0.75f) + Vec3{0, 0.03f * m, 0}, Vec3{0, 0.075f * m, 0}, s * (r * 0.75f) + Vec3{0, 0.03f * m, 0}, s * r - Vec3{0, 0.10f * m, 0}}; const Color c = cap.shaded(0.93f + 0.14f * float((i * 7) % 5) / 4.0f);
        for (int k = 0; k < 4; ++k) addQuad(b + h[k], a + h[k], a + h[k + 1], b + h[k + 1], c);
        for (int k = 0; k < 3; ++k) { addTriangle(a + h[0], a + h[k + 2], a + h[k + 1], c); addTriangle(b + h[0], b + h[k + 1], b + h[k + 2], c); }
    }
    popSurface();
}

void MeshBuilder::addGableRoof(const Vec3& baseCentre, const Vec3& footprint, float height,
                               const Color& color, bool ridgeAlongZ, float overhang,
                               std::optional<Color> gableWall, Surface gableSurface) {
    const float hx = footprint.x * 0.5f + overhang;
    const float hz = footprint.z * 0.5f + overhang;
    const float y0 = baseCentre.y;
    const float y1 = baseCentre.y + height;
    const float cx = baseCentre.x, cz = baseCentre.z;

    const Color slopeA = color.shaded(1.05f);
    const Color slopeB = color.shaded(0.9f);
    const Color gable  = gableWall.value_or(color.shaded(0.82f));
    // With a wall colour given, the gable is the wall carried up under the
    // eaves: set back from the overhang and made of what the wall is made of.
    const float in = gableWall ? overhang : 0.0f;

    if (ridgeAlongZ) {
        // Ridge runs along Z, so the two slopes face +X and -X.
        const Vec3 ridgeFront{cx, y1, cz + hz};
        const Vec3 ridgeBack {cx, y1, cz - hz};
        addQuad({cx + hx, y0, cz + hz}, {cx + hx, y0, cz - hz}, ridgeBack, ridgeFront, slopeA);
        addQuad({cx - hx, y0, cz - hz}, {cx - hx, y0, cz + hz}, ridgeFront, ridgeBack, slopeB);
        if (gableWall) pushSurface(gableSurface);
        const float gx = hx - in, gz = hz - in, gy = y0 + height * in / hx;
        if (gableWall) { addQuad({cx - gx, y0, cz + gz}, {cx + gx, y0, cz + gz}, {cx + gx, gy, cz + gz}, {cx - gx, gy, cz + gz}, gable); addQuad({cx + gx, y0, cz - gz}, {cx - gx, y0, cz - gz}, {cx - gx, gy, cz - gz}, {cx + gx, gy, cz - gz}, gable); }
        addTriangle({cx - gx, gy, cz + gz}, {cx + gx, gy, cz + gz}, {cx, y1, cz + gz}, gable);
        addTriangle({cx + gx, gy, cz - gz}, {cx - gx, gy, cz - gz}, {cx, y1, cz - gz}, gable);
        if (gableWall) popSurface();
        if (surface_.material == surfaces::TileTex) dressRoof({{{cx + hx, y0, cz - hz}, {cx + hx, y0, cz + hz}}, {{cx - hx, y0, cz + hz}, {cx - hx, y0, cz - hz}}}, {{{cx + hx, y0, cz + hz}, ridgeFront}, {{cx - hx, y0, cz + hz}, ridgeFront}, {{cx + hx, y0, cz - hz}, ridgeBack}, {{cx - hx, y0, cz - hz}, ridgeBack}}, ridgeBack, ridgeFront, color);
    } else {
        const Vec3 ridgeRight{cx + hx, y1, cz};
        const Vec3 ridgeLeft {cx - hx, y1, cz};
        addQuad({cx - hx, y0, cz + hz}, {cx + hx, y0, cz + hz}, ridgeRight, ridgeLeft, slopeA);
        addQuad({cx + hx, y0, cz - hz}, {cx - hx, y0, cz - hz}, ridgeLeft,  ridgeRight, slopeB);
        if (gableWall) pushSurface(gableSurface);
        const float gx = hx - in, gz = hz - in, gy = y0 + height * in / hz;
        if (gableWall) { addQuad({cx + gx, y0, cz + gz}, {cx + gx, y0, cz - gz}, {cx + gx, gy, cz - gz}, {cx + gx, gy, cz + gz}, gable); addQuad({cx - gx, y0, cz - gz}, {cx - gx, y0, cz + gz}, {cx - gx, gy, cz + gz}, {cx - gx, gy, cz - gz}, gable); }
        addTriangle({cx + gx, gy, cz + gz}, {cx + gx, gy, cz - gz}, {cx + gx, y1, cz}, gable);
        addTriangle({cx - gx, gy, cz - gz}, {cx - gx, gy, cz + gz}, {cx - gx, y1, cz}, gable);
        if (gableWall) popSurface();
        if (surface_.material == surfaces::TileTex) dressRoof({{{cx + hx, y0, cz + hz}, {cx - hx, y0, cz + hz}}, {{cx - hx, y0, cz - hz}, {cx + hx, y0, cz - hz}}}, {{{cx + hx, y0, cz + hz}, ridgeRight}, {{cx + hx, y0, cz - hz}, ridgeRight}, {{cx - hx, y0, cz + hz}, ridgeLeft}, {{cx - hx, y0, cz - hz}, ridgeLeft}}, ridgeLeft, ridgeRight, color);
    }
}

void MeshBuilder::addHipRoof(const Vec3& baseCentre, const Vec3& footprint, float height,
                             const Color& color, float ridgeFraction, float overhang) {
    const float hx = footprint.x * 0.5f + overhang;
    const float hz = footprint.z * 0.5f + overhang;
    const float y0 = baseCentre.y;
    const float y1 = baseCentre.y + height;
    const float cx = baseCentre.x, cz = baseCentre.z;
    const float rz = hz * clampf(ridgeFraction, 0.0f, 0.95f);

    const Vec3 ridgeFront{cx, y1, cz + rz};
    const Vec3 ridgeBack {cx, y1, cz - rz};

    const Color slopeA = color.shaded(1.05f);
    const Color slopeB = color.shaded(0.9f);
    const Color hip    = color.shaded(0.96f);

    addQuad({cx + hx, y0, cz + hz}, {cx + hx, y0, cz - hz}, ridgeBack, ridgeFront, slopeA);
    addQuad({cx - hx, y0, cz - hz}, {cx - hx, y0, cz + hz}, ridgeFront, ridgeBack, slopeB);
    addTriangle({cx - hx, y0, cz + hz}, {cx + hx, y0, cz + hz}, ridgeFront, hip);
    addTriangle({cx + hx, y0, cz - hz}, {cx - hx, y0, cz - hz}, ridgeBack, hip);
    if (surface_.material == surfaces::TileTex) dressRoof({{{cx + hx, y0, cz - hz}, {cx + hx, y0, cz + hz}}, {{cx - hx, y0, cz + hz}, {cx - hx, y0, cz - hz}}, {{cx + hx, y0, cz + hz}, {cx - hx, y0, cz + hz}}, {{cx - hx, y0, cz - hz}, {cx + hx, y0, cz - hz}}}, {}, ridgeBack, ridgeFront, color);
}

void MeshBuilder::addPyramid(const Vec3& baseCentre, const Vec3& footprint, float height,
                             const Color& color) {
    const float hx = footprint.x * 0.5f;
    const float hz = footprint.z * 0.5f;
    const float y0 = baseCentre.y;
    const Vec3  apex{baseCentre.x, y0 + height, baseCentre.z};
    const float cx = baseCentre.x, cz = baseCentre.z;

    const Vec3 a{cx - hx, y0, cz + hz};
    const Vec3 b{cx + hx, y0, cz + hz};
    const Vec3 c{cx + hx, y0, cz - hz};
    const Vec3 d{cx - hx, y0, cz - hz};

    addTriangle(a, b, apex, color.shaded(1.06f));
    addTriangle(b, c, apex, color.shaded(0.9f));
    addTriangle(c, d, apex, color.shaded(0.96f));
    addTriangle(d, a, apex, color.shaded(1.0f));
}

void MeshBuilder::addCylinder(const Vec3& baseCentre, float radiusBottom, float radiusTop,
                              float height, int sides, const Color& color,
                              bool capTop, bool capBottom, std::optional<Color> topColor) {
    // Anything meant to be round gets enough sides, and smooth normals, to be
    // round. Posts and low-sided shapes keep their facets.
    const bool smooth = sides >= 8;
    sides = smooth ? std::max(24, sides) : std::max(3, sides);
    const float y0 = baseCentre.y;
    const float y1 = baseCentre.y + height;
    const Color cap = topColor.value_or(color.shaded(1.12f));

    for (int i = 0; i < sides; ++i) {
        const float t0 = float(i)     / float(sides) * kTwoPi;
        const float t1 = float(i + 1) / float(sides) * kTwoPi;
        const float c0 = std::cos(t0), s0 = std::sin(t0);
        const float c1 = std::cos(t1), s1 = std::sin(t1);

        const Vec3 b0{baseCentre.x + c0 * radiusBottom, y0, baseCentre.z + s0 * radiusBottom};
        const Vec3 b1{baseCentre.x + c1 * radiusBottom, y0, baseCentre.z + s1 * radiusBottom};
        const Vec3 t0p{baseCentre.x + c0 * radiusTop,   y1, baseCentre.z + s0 * radiusTop};
        const Vec3 t1p{baseCentre.x + c1 * radiusTop,   y1, baseCentre.z + s1 * radiusTop};

        // Facet shading follows the angle, so a cylinder reads as round even
        // with a low side count and no smooth normals.
        const float facing = 0.86f + 0.18f * (0.5f + 0.5f * c0);
        if (!smooth) {
            addQuad(b1, b0, t0p, t1p, color.shaded(facing));
        } else {
            const float lean = height > 1e-4f ? (radiusBottom - radiusTop) / height : 0.0f;
            const Vec3 o = transformPoint(Vec3{});
            const Vec3 n0 = (transformPoint({c0, lean, s0}) - o).normalised();
            const Vec3 n1 = (transformPoint({c1, lean, s1}) - o).normalised();
            addSmoothTriangle({b1, b0, t0p}, {n1, n0, n0}, {color, color, color});
            addSmoothTriangle({b1, t0p, t1p}, {n1, n0, n1}, {color, color, color});
        }

        if (capTop && radiusTop > 1e-5f)
            addTriangle(Vec3{baseCentre.x, y1, baseCentre.z}, t1p, t0p, cap);
        if (capBottom && radiusBottom > 1e-5f)
            addTriangle(Vec3{baseCentre.x, y0, baseCentre.z}, b0, b1, color.shaded(0.7f));
    }
}

void MeshBuilder::addCone(const Vec3& baseCentre, float radius, float height, int sides,
                          const Color& color) {
    addCylinder(baseCentre, radius, 0.0f, height, sides, color, false, true);
}

void MeshBuilder::addFacetedSphere(const Vec3& centre, const Vec3& radii, int rings, int segments,
                                   const Color& color, float jitter, Rng* rng) {
    rings    = std::max(2, rings);
    segments = std::max(3, segments);

    // Pre-compute the ring positions so adjacent quads share exact corners and
    // the surface has no cracks, even once jitter is applied.
    std::vector<std::vector<Vec3>> ringPoints(size_t(rings + 1));
    for (int r = 0; r <= rings; ++r) {
        const float phi = float(r) / float(rings) * kPi;
        const float sy = std::cos(phi);
        const float sr = std::sin(phi);
        ringPoints[size_t(r)].resize(size_t(segments + 1));
        for (int s = 0; s <= segments; ++s) {
            const float theta = float(s % segments) / float(segments) * kTwoPi;
            float jx = 1.0f, jy = 1.0f, jz = 1.0f;
            if (jitter > 0.0f && rng) {
                jx = 1.0f + rng->bell() * jitter;
                jy = 1.0f + rng->bell() * jitter;
                jz = 1.0f + rng->bell() * jitter;
            }
            ringPoints[size_t(r)][size_t(s)] = {
                centre.x + std::cos(theta) * sr * radii.x * jx,
                centre.y + sy * radii.y * jy,
                centre.z + std::sin(theta) * sr * radii.z * jz,
            };
        }
        // Close the ring exactly rather than relying on the wrapped sample.
        ringPoints[size_t(r)][size_t(segments)] = ringPoints[size_t(r)][0];
    }

    for (int r = 0; r < rings; ++r) {
        const float shade = 0.84f + 0.26f * (1.0f - float(r) / float(rings));
        const Color c = color.shaded(shade);
        for (int s = 0; s < segments; ++s) {
            const Vec3& a = ringPoints[size_t(r)][size_t(s)];
            const Vec3& b = ringPoints[size_t(r)][size_t(s + 1)];
            const Vec3& cc = ringPoints[size_t(r + 1)][size_t(s + 1)];
            const Vec3& d = ringPoints[size_t(r + 1)][size_t(s)];
            if (surface_.material == surfaces::LeafTex) {
                // A canopy is a soft mass, not a cut stone.
                const Vec3 o = transformPoint(centre);
                auto out = [&](const Vec3& p) { return (transformPoint(p) - o).normalised(); };
                const Vec3 na = out(a), nb = out(b), nc = out(cc), nd = out(d);
                if (r > 0)         addSmoothTriangle({a, b, cc}, {na, nb, nc}, {c, c, c});
                if (r < rings - 1) addSmoothTriangle({a, cc, d}, {na, nc, nd}, {c, c, c});
                continue;
            }
            if (r == 0)              addTriangle(a, cc, d, c);        // top fan
            else if (r == rings - 1) addTriangle(a, b, cc, c);        // bottom fan
            else                     addQuad(a, b, cc, d, c);
        }
    }
}

void MeshBuilder::addFlatQuad(const Vec3& centre, float sizeX, float sizeZ, const Color& color) {
    const float hx = sizeX * 0.5f, hz = sizeZ * 0.5f;
    // Counter-clockwise seen from above, so the quad faces up.
    addQuad({centre.x - hx, centre.y, centre.z - hz},
            {centre.x - hx, centre.y, centre.z + hz},
            {centre.x + hx, centre.y, centre.z + hz},
            {centre.x + hx, centre.y, centre.z - hz}, color);
}

void MeshBuilder::addPanel(const Vec3& centre, float width, float height, const Color& color) {
    const float hw = width * 0.5f, hh = height * 0.5f;
    addQuad({centre.x - hw, centre.y - hh, centre.z},
            {centre.x + hw, centre.y - hh, centre.z},
            {centre.x + hw, centre.y + hh, centre.z},
            {centre.x - hw, centre.y + hh, centre.z}, color);
}

void MeshBuilder::drape(size_t firstIndex, float baseY, float below, const std::function<float(float, float)>& rise) {
    if (below <= 0.0f) {
        // The lot of it, whatever its height: a yard with things standing about on it.
        std::vector<bool> done(vertices_.size(), false); for (size_t i = firstIndex; i < indices_.size(); ++i) if (const uint32_t v = indices_[i]; !done[v]) { done[v] = true; Vertex& p = vertices_[v]; p.position.y += std::max(0.0f, rise(p.position.x, p.position.z)); } return;
    }
    std::vector<uint32_t> kept(indices_.begin() + long(firstIndex), indices_.end());
    indices_.resize(firstIndex);
    constexpr float kEdge = 0.3f;
    const auto lift = [&](Vertex& v) { v.position.y += std::max(0.0f, rise(v.position.x, v.position.z)); };
    // Halves the longest side until the pieces are small enough to follow the
    // ground. Neighbours split a shared side at the same point, so no cracks.
    const std::function<void(const Vertex&, const Vertex&, const Vertex&, int)> cut =
        [&](const Vertex& a, const Vertex& b, const Vertex& c, int depth) {
            const float ab = (b.position - a.position).length(), bc = (c.position - b.position).length(), ca = (a.position - c.position).length();
            const float longest = std::max({ab, bc, ca});
            if (longest <= kEdge || depth > 14) {
                for (Vertex v : {a, b, c}) { lift(v); indices_.push_back(uint32_t(vertices_.size())); vertices_.push_back(v); }
                return;
            }
            const auto halve = [&](const Vertex& p, const Vertex& q, const Vertex& r) {
                Vertex m = p;
                m.position = (p.position + q.position) * 0.5f;
                cut(p, m, r, depth + 1);
                cut(m, q, r, depth + 1);
            };
            if (longest == ab) halve(a, b, c); else if (longest == bc) halve(b, c, a); else halve(c, a, b);
        };
    for (size_t i = 0; i + 2 < kept.size(); i += 3) {
        const Vertex a = vertices_[kept[i]], b = vertices_[kept[i + 1]], c = vertices_[kept[i + 2]];
        const auto low = [&](const Vertex& v) { return v.position.y > baseY + 0.001f && v.position.y < baseY + below && v.normal.y > 0.9f; };
        if (low(a) && low(b) && low(c)) cut(a, b, c, 0);
        else indices_.insert(indices_.end(), {kept[i], kept[i + 1], kept[i + 2]});
    }
}

void MeshBuilder::toMesh(Mesh& target, bool dynamic) const {
    target.upload(vertices_, indices_, dynamic);
}

} // namespace cityscape
