#include "render/MeshRenderer.hpp"
#include "render/GlUtils.hpp"

#include <glad/glad.h>

#include <CGAL/Polygon_mesh_processing/compute_normal.h>

#include <cmath>
#include <vector>

namespace PMP = CGAL::Polygon_mesh_processing;

// 半边 → 稠密数组：与 Diagnose::buildVertexIndexMap / 面遍历顺序一致

static const char* kLitVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
layout(location=1) in vec3 aNrm;
uniform mat4 uMVP;
uniform mat4 uModel;
out vec3 vNrm;
void main(){
  vNrm = mat3(uModel) * aNrm;
  gl_Position = uMVP * vec4(aPos,1.0);
}
)";

static const char* kLitFS = R"(#version 330 core
in vec3 vNrm;
uniform vec3 uLightDir;
uniform vec3 uColor;
uniform int uFlat; // 1=提高环境光，弱化明暗（线框底色）
out vec4 frag;
void main(){
  vec3 n = normalize(vNrm);
  float nd = max(dot(n, normalize(uLightDir)), 0.0);
  float amb = uFlat == 1 ? 0.55 : 0.22;
  float dif = uFlat == 1 ? 0.45 : 0.78;
  frag = vec4(uColor * (amb + dif * nd), 1.0);
}
)";

static const char* kLineVS = R"(#version 330 core
layout(location=0) in vec3 aPos;
uniform mat4 uMVP;
void main(){ gl_Position = uMVP * vec4(aPos,1.0); }
)";

static const char* kLineFS = R"(#version 330 core
uniform vec3 uColor;
out vec4 frag;
void main(){ frag = vec4(uColor, 1.0); }
)";

bool MeshRenderer::init(std::string& err) {
    progLit_ = createShaderProgram(kLitVS, kLitFS, err);
    if (!progLit_) return false;
    progLine_ = createShaderProgram(kLineVS, kLineFS, err);
    if (!progLine_) return false;
    return true;
}

void MeshRenderer::destroyGpu(GpuMesh& g) {
    if (g.vbo) glDeleteBuffers(1, &g.vbo);
    if (g.ebo) glDeleteBuffers(1, &g.ebo);
    if (g.eboHlFaces) glDeleteBuffers(1, &g.eboHlFaces);
    if (g.vboLines) glDeleteBuffers(1, &g.vboLines);
    if (g.vao) glDeleteVertexArrays(1, &g.vao);
    if (g.vaoLines) glDeleteVertexArrays(1, &g.vaoLines);
    g = GpuMesh{};
}

void MeshRenderer::shutdown() {
    for (auto& g : gpu_) destroyGpu(g);
    gpu_.clear();
    if (progLit_) glDeleteProgram(progLit_);
    if (progLine_) glDeleteProgram(progLine_);
    progLit_ = progLine_ = 0;
}

void MeshRenderer::uploadEntry(const MeshEntry& e, GpuMesh& g) {
    destroyGpu(g); // 先清旧缓冲，避免泄漏

    struct Vtx { float px, py, pz, nx, ny, nz; }; // 交错：位置 + 法向
    std::vector<Vtx> verts;
    verts.reserve(e.mesh.number_of_vertices());

    // denseOf[ Vertex_index.idx() ] = 稠密下标；removed / 未出现 = 0xFFFFFFFF
    std::vector<std::uint32_t> denseOf(static_cast<std::size_t>(e.mesh.num_vertices()),
                                       0xFFFFFFFFu);
    std::vector<vertex_descriptor> order;
    order.reserve(e.mesh.number_of_vertices());

    // 优先用 mesh 上已算好的 "v:normal"；没有则下面现场累加
    Mesh::Property_map<vertex_descriptor, Vector_3> vnormals;
    bool hasN = false;
    {
        auto p = e.mesh.property_map<vertex_descriptor, Vector_3>("v:normal");
        if (p) {
            vnormals = *p;
            hasN = true;
        }
    }

    std::vector<Vector_3> localN;
    if (!hasN) {
        // 用面法向累加到顶点（未面积归一，仅作可视化 fallback）
        localN.resize(static_cast<std::size_t>(e.mesh.num_vertices()), Vector_3(0, 1, 0));
        try {
            for (face_descriptor f : faces(e.mesh)) {
                if (e.mesh.is_removed(f)) continue;
                Vector_3 fn = PMP::compute_face_normal(f, e.mesh);
                for (vertex_descriptor v : CGAL::vertices_around_face(halfedge(f, e.mesh), e.mesh)) {
                    localN[static_cast<std::size_t>(v.idx())] =
                        localN[static_cast<std::size_t>(v.idx())] + fn;
                }
            }
        } catch (...) {
        }
    }

    // ---- 展开顶点 ----
    std::uint32_t di = 0;
    for (vertex_descriptor v : vertices(e.mesh)) {
        if (e.mesh.is_removed(v)) continue;
        const auto idx = static_cast<std::size_t>(v.idx());
        if (idx >= denseOf.size()) denseOf.resize(idx + 1, 0xFFFFFFFFu);
        denseOf[idx] = di++;
        order.push_back(v);
        const Point_3& p = e.mesh.point(v);
        Vector_3 n(0, 1, 0);
        if (hasN) n = vnormals[v];
        else if (idx < localN.size()) n = localN[idx];
        double nl = std::sqrt(n.squared_length());
        if (nl > 1e-18) n = n / nl;
        else n = Vector_3(0, 1, 0);
        verts.push_back({
            static_cast<float>(p.x()), static_cast<float>(p.y()), static_cast<float>(p.z()),
            static_cast<float>(n.x()), static_cast<float>(n.y()), static_cast<float>(n.z())});
    }

    // ---- 展开面：扇形三角化（n 边形 → (n-2) 个三角）----
    g.indices.clear();
    g.indices.reserve(e.mesh.number_of_faces() * 3);
    for (face_descriptor f : faces(e.mesh)) {
        if (e.mesh.is_removed(f)) continue;
        std::vector<std::uint32_t> poly;
        for (vertex_descriptor v : CGAL::vertices_around_face(halfedge(f, e.mesh), e.mesh)) {
            const auto idx = static_cast<std::size_t>(v.idx());
            if (idx >= denseOf.size() || denseOf[idx] == 0xFFFFFFFFu) {
                poly.clear();
                break;
            }
            poly.push_back(denseOf[idx]);
        }
        if (poly.size() < 3) continue;
        for (std::size_t k = 1; k + 1 < poly.size(); ++k) {
            g.indices.push_back(poly[0]);
            g.indices.push_back(poly[k]);
            g.indices.push_back(poly[k + 1]);
        }
    }

    // ---- 主网格 VAO ----
    glGenVertexArrays(1, &g.vao);
    glGenBuffers(1, &g.vbo);
    glGenBuffers(1, &g.ebo);
    glGenBuffers(1, &g.eboHlFaces);
    glGenVertexArrays(1, &g.vaoLines);
    glGenBuffers(1, &g.vboLines);

    glBindVertexArray(g.vao);
    glBindBuffer(GL_ARRAY_BUFFER, g.vbo);
    glBufferData(GL_ARRAY_BUFFER, verts.size() * sizeof(Vtx), verts.data(), GL_DYNAMIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ebo);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, g.indices.size() * sizeof(std::uint32_t), g.indices.data(),
                 GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0); // aPos
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)0);
    glEnableVertexAttribArray(1); // aNrm
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vtx), (void*)(3 * sizeof(float)));
    glBindVertexArray(0);
    g.indexCount = g.indices.size();

    // ---- 高亮面：按稠密面下标取出对应三角索引 ----
    std::vector<std::uint32_t> hlFaceIdx;
    {
        // faceTris[denseFace] = 该面扇形三角的顶点下标列表
        std::vector<std::vector<std::uint32_t>> faceTris;
        faceTris.reserve(e.mesh.number_of_faces());
        for (face_descriptor f : faces(e.mesh)) {
            if (e.mesh.is_removed(f)) continue;
            std::vector<std::uint32_t> poly;
            for (vertex_descriptor v : CGAL::vertices_around_face(halfedge(f, e.mesh), e.mesh)) {
                const auto idx = static_cast<std::size_t>(v.idx());
                if (idx >= denseOf.size() || denseOf[idx] == 0xFFFFFFFFu) {
                    poly.clear();
                    break;
                }
                poly.push_back(denseOf[idx]);
            }
            std::vector<std::uint32_t> tris;
            if (poly.size() >= 3) {
                for (std::size_t k = 1; k + 1 < poly.size(); ++k) {
                    tris.push_back(poly[0]);
                    tris.push_back(poly[k]);
                    tris.push_back(poly[k + 1]);
                }
            }
            faceTris.push_back(std::move(tris));
        }
        for (std::uint32_t fi : e.highlightFaces) {
            if (fi >= faceTris.size()) continue;
            hlFaceIdx.insert(hlFaceIdx.end(), faceTris[fi].begin(), faceTris[fi].end());
        }
        // 局部 remesh 选区也画成高亮面，便于确认球域
        for (std::uint32_t fi : e.selectedFaces) {
            if (fi >= faceTris.size()) continue;
            hlFaceIdx.insert(hlFaceIdx.end(), faceTris[fi].begin(), faceTris[fi].end());
        }
    }
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.eboHlFaces);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, hlFaceIdx.size() * sizeof(std::uint32_t),
                 hlFaceIdx.empty() ? nullptr : hlFaceIdx.data(), GL_DYNAMIC_DRAW);
    g.hlFaceIndexCount = hlFaceIdx.size();

    // ---- 线缓冲：先高亮边，再（可选）法向短线；draw 时用偏移分段 ----
    std::vector<float> lines;
    auto pushP = [&](float x, float y, float z) {
        lines.push_back(x);
        lines.push_back(y);
        lines.push_back(z);
    };
    for (const auto& ed : e.highlightEdges) {
        if (ed[0] >= verts.size() || ed[1] >= verts.size()) continue;
        const Vtx& a = verts[ed[0]];
        const Vtx& b = verts[ed[1]];
        pushP(a.px, a.py, a.pz);
        pushP(b.px, b.py, b.pz);
    }
    g.hlEdgeVertexCount = lines.size() / 3; // GL_LINES 顶点个数

    const std::size_t normalStart = lines.size() / 3;
    if (showNormals_) {
        float scale = 0.02f;
        // 法向长度跟包围盒对角线成比例，避免过大/过小
        if (!verts.empty()) {
            float mn[3] = {verts[0].px, verts[0].py, verts[0].pz};
            float mx[3] = {mn[0], mn[1], mn[2]};
            for (const auto& v : verts) {
                mn[0] = std::min(mn[0], v.px); mn[1] = std::min(mn[1], v.py); mn[2] = std::min(mn[2], v.pz);
                mx[0] = std::max(mx[0], v.px); mx[1] = std::max(mx[1], v.py); mx[2] = std::max(mx[2], v.pz);
            }
            float diag = std::sqrt((mx[0]-mn[0])*(mx[0]-mn[0]) + (mx[1]-mn[1])*(mx[1]-mn[1]) + (mx[2]-mn[2])*(mx[2]-mn[2]));
            scale = std::max(diag * 0.02f, 1e-4f);
        }
        // 抽稀：最多大约 800 根，避免线爆炸
        const int step = std::max(1, static_cast<int>(verts.size()) / 800);
        for (std::size_t i = 0; i < verts.size(); i += static_cast<std::size_t>(step)) {
            const Vtx& v = verts[i];
            pushP(v.px, v.py, v.pz);
            pushP(v.px + v.nx * scale, v.py + v.ny * scale, v.pz + v.nz * scale);
        }
    }
    g.normalLineVertexCount = lines.size() / 3 - normalStart;

    glBindVertexArray(g.vaoLines);
    glBindBuffer(GL_ARRAY_BUFFER, g.vboLines);
    glBufferData(GL_ARRAY_BUFFER, lines.size() * sizeof(float),
                 lines.empty() ? nullptr : lines.data(), GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, 3 * sizeof(float), (void*)0);
    glBindVertexArray(0);

    g.valid = true;
}

void MeshRenderer::syncSession(MeshSession& session, bool forceAll) {
    auto& entries = session.entries();
    // gpu_ 与 entries 一一对应：多了扩容，少了销毁尾部
    if (gpu_.size() < entries.size()) gpu_.resize(entries.size());
    while (gpu_.size() > entries.size()) {
        destroyGpu(gpu_.back());
        gpu_.pop_back();
    }
    for (std::size_t i = 0; i < entries.size(); ++i) {
        if (forceAll || entries[i].dirty || !gpu_[i].valid) {
            uploadEntry(entries[i], gpu_[i]);
            entries[i].dirty = false;
        }
    }
}

bool MeshRenderer::sceneBounds(const MeshSession& session, Vec3& bmin, Vec3& bmax) const {
    bool any = false;
    bmin = {1e9f, 1e9f, 1e9f};
    bmax = {-1e9f, -1e9f, -1e9f};
    for (const auto& e : session.entries()) {
        if (!e.visible) continue;
        for (vertex_descriptor v : vertices(e.mesh)) {
            if (e.mesh.is_removed(v)) continue;
            const Point_3& p = e.mesh.point(v);
            Vec3 q{static_cast<float>(p.x()), static_cast<float>(p.y()), static_cast<float>(p.z())};
            bmin.x = std::min(bmin.x, q.x); bmin.y = std::min(bmin.y, q.y); bmin.z = std::min(bmin.z, q.z);
            bmax.x = std::max(bmax.x, q.x); bmax.y = std::max(bmax.y, q.y); bmax.z = std::max(bmax.z, q.z);
            any = true;
        }
    }
    return any;
}

void MeshRenderer::draw(const Camera& cam, int fbW, int fbH, const MeshSession& session) const {
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 MVP = cam.proj(aspect) * cam.view();
    Mat4 model = Mat4::identity(); // 暂无刚体变换；后续可接 MeshEntry 位姿
    glEnable(GL_DEPTH_TEST);
    Vec3 L{0.35f, 0.85f, 0.4f};
    L = L.normalized();

    const auto& entries = session.entries();
    for (std::size_t i = 0; i < entries.size() && i < gpu_.size(); ++i) {
        if (!entries[i].visible) continue;
        const GpuMesh& g = gpu_[i];
        if (!g.valid || !g.indexCount) continue;
        const float* col = entries[i].color;

        auto bindLit = [&](float cr, float cg, float cb, int flat) {
            glUseProgram(progLit_);
            glUniformMatrix4fv(glGetUniformLocation(progLit_, "uMVP"), 1, GL_FALSE, MVP.m);
            glUniformMatrix4fv(glGetUniformLocation(progLit_, "uModel"), 1, GL_FALSE, model.m);
            glUniform3f(glGetUniformLocation(progLit_, "uLightDir"), L.x, L.y, L.z);
            glUniform3f(glGetUniformLocation(progLit_, "uColor"), cr, cg, cb);
            glUniform1i(glGetUniformLocation(progLit_, "uFlat"), flat);
        };

        glBindVertexArray(g.vao);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ebo);

        // 1) 填色面
        if (displayMode_ == DisplayMode::Shaded || displayMode_ == DisplayMode::ShadedWire) {
            bindLit(col[0], col[1], col[2], 0);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(g.indexCount), GL_UNSIGNED_INT, nullptr);
        } else if (displayMode_ == DisplayMode::WireFaces) {
            bindLit(col[0] * 0.8f, col[1] * 0.8f, col[2] * 0.8f, 1);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(g.indexCount), GL_UNSIGNED_INT, nullptr);
        }

        // 2) 线框：同一索引缓冲用 GL_LINE 再画一遍；polygon offset 减轻 z-fighting
        if (displayMode_ == DisplayMode::ShadedWire || displayMode_ == DisplayMode::WireFaces) {
            glEnable(GL_POLYGON_OFFSET_LINE);
            glPolygonOffset(-1.0f, -1.0f);
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            glLineWidth(1.0f);
            bindLit(0.05f, 0.05f, 0.08f, 1);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(g.indexCount), GL_UNSIGNED_INT, nullptr);
            glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);
            glDisable(GL_POLYGON_OFFSET_LINE);
        }

        // 3) 高亮面（橙）：用独立 EBO
        if (showHighlights_ && g.hlFaceIndexCount) {
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(-1.0f, -1.0f);
            bindLit(0.95f, 0.35f, 0.15f, 0);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.eboHlFaces);
            glDrawElements(GL_TRIANGLES, static_cast<GLsizei>(g.hlFaceIndexCount), GL_UNSIGNED_INT, nullptr);
            glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g.ebo);
            glDisable(GL_POLYGON_OFFSET_FILL);
        }

        glBindVertexArray(0);

        // 4) 高亮边（红）+ 法向（绿）：同一 line VBO 分段
        if (g.vaoLines && (g.hlEdgeVertexCount || g.normalLineVertexCount)) {
            glUseProgram(progLine_);
            glUniformMatrix4fv(glGetUniformLocation(progLine_, "uMVP"), 1, GL_FALSE, MVP.m);
            glBindVertexArray(g.vaoLines);
            if (showHighlights_ && g.hlEdgeVertexCount) {
                glUniform3f(glGetUniformLocation(progLine_, "uColor"), 1.0f, 0.2f, 0.2f);
                glLineWidth(2.0f);
                glDrawArrays(GL_LINES, 0, static_cast<GLsizei>(g.hlEdgeVertexCount));
            }
            if (showNormals_ && g.normalLineVertexCount) {
                glUniform3f(glGetUniformLocation(progLine_, "uColor"), 0.2f, 0.9f, 0.4f);
                glLineWidth(1.0f);
                glDrawArrays(GL_LINES, static_cast<GLsizei>(g.hlEdgeVertexCount),
                             static_cast<GLsizei>(g.normalLineVertexCount));
            }
            glBindVertexArray(0);
        }
    }
}
