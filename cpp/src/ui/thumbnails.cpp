#include "ui/thumbnails.h"
#include "buildings/building_database.h"
#include "mesh/building_mesh.h"
#include "platform/gl.h"

#include <cmath>

namespace cityscape {

const Thumbnails::Rect* Thumbnails::find(const std::string& id) const {
    const auto it = rects_.find(id);
    return it == rects_.end() ? nullptr : &it->second;
}

void Thumbnails::build(const std::function<void(const Mesh&, const Mat4&, const Vec3&)>& draw) {
    constexpr int kAtlas = 2720, kW = 204, kH = 170, kColumns = kAtlas / kW;
    gl::GenTextures(1, &texture_);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::TexImage2D(gl::TEXTURE_2D, 0, gl::RGBA8, kAtlas, kAtlas, 0, gl::RGBA, gl::UNSIGNED_BYTE, nullptr);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MAG_FILTER, gl::LINEAR);
    gl::TexParameteri(gl::TEXTURE_2D, gl::TEXTURE_MIN_FILTER, gl::LINEAR_MIPMAP_LINEAR);

    gl::GLuint fbo = 0, depth = 0;
    gl::GenFramebuffers(1, &fbo);
    gl::BindFramebuffer(gl::FRAMEBUFFER, fbo);
    gl::FramebufferTexture2D(gl::FRAMEBUFFER, gl::COLOR_ATTACHMENT0, gl::TEXTURE_2D, texture_, 0);
    gl::GenRenderbuffers(1, &depth);
    gl::BindRenderbuffer(gl::RENDERBUFFER, depth);
    gl::RenderbufferStorage(gl::RENDERBUFFER, gl::DEPTH_COMPONENT24, kAtlas, kAtlas);
    gl::FramebufferRenderbuffer(gl::FRAMEBUFFER, gl::DEPTH_ATTACHMENT, gl::RENDERBUFFER, depth);

    if (gl::CheckFramebufferStatus(gl::FRAMEBUFFER) == gl::FRAMEBUFFER_COMPLETE) {
        gl::Viewport(0, 0, kAtlas, kAtlas);
        gl::ClearColor(0.0f, 0.0f, 0.0f, 0.0f);
        gl::Clear(gl::COLOR_BUFFER_BIT | gl::DEPTH_BUFFER_BIT);
        gl::Enable(gl::DEPTH_TEST);
        gl::Enable(gl::CULL_FACE);
        int slot = 0;
        for (const BuildingDef& d : buildingdb::all()) {
            if (d.isZoneTool || d.isCityTool || d.isRoadTool || d.terrainOp != BuildingDef::TerrainOp::None ||
                d.category == BuildCategory::Demolish || d.category == BuildCategory::Terraform) continue;
            MeshBuilder mb;
            buildingmesh::build(mb, d, 4242);
            if (mb.empty() || slot >= kColumns * (kAtlas / kH)) continue;
            Vec3 lo = mb.vertices()[0].position, hi = lo;
            for (const Vertex& v : mb.vertices()) { lo = minv(lo, v.position); hi = maxv(hi, v.position); }
            Mesh mesh;
            mb.toMesh(mesh);

            const Vec3 centre = (lo + hi) * 0.5f;
            const float r = std::max(0.6f, (hi - lo).length() * 0.5f);
            const Vec3 dir = Vec3{0.75f, 0.62f, 1.0f}.normalised();
            const Vec3 eye = centre + dir * (r * 3.4f);
            const float aspect = float(kW) / float(kH);
            const Mat4 vp = Mat4::perspective(32.0f * kDeg2Rad, aspect, r * 0.5f, r * 8.0f) *
                            Mat4::lookAt(eye, centre, {0.0f, 1.0f, 0.0f});
            const int x = (slot % kColumns) * kW, y = (slot / kColumns) * kH;
            gl::Viewport(x, y, kW, kH);
            draw(mesh, vp, eye);
            // The atlas is stored bottom-up, so the picture's top is at v1.
            const float s = 1.0f / float(kAtlas);
            rects_[d.id] = {float(x) * s, float(y + kH) * s, float(x + kW) * s, float(y) * s};
            ++slot;
        }
    }
    gl::BindFramebuffer(gl::FRAMEBUFFER, gl::windowTarget);
    gl::DeleteFramebuffers(1, &fbo);
    gl::DeleteRenderbuffers(1, &depth);
    gl::BindTexture(gl::TEXTURE_2D, texture_);
    gl::GenerateMipmap(gl::TEXTURE_2D);
    gl::BindTexture(gl::TEXTURE_2D, 0);
}

} // namespace cityscape
