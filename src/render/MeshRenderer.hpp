#pragma once

#include "core/MeshSession.hpp"
#include "render/Camera.hpp"

#include <cstdint>
#include <string>
#include <vector>

enum class DisplayMode {
    Shaded = 0,      // 仅 Phong 类着色填色
    ShadedWire = 1,  // 填色 + 黑色三角边（看拓扑）
    WireFaces = 2    // 偏平涂 + 边（裁剪/质量检查）
};

// =============================================================================
// MeshRenderer：半边网格 → OpenGL
//
// 关键约定（必须与 Diagnose 一致）：
//   按 vertices(mesh) / faces(mesh) 跳过 is_removed，依次编号 0..n-1
//   高亮边用 {denseV0, denseV1}；高亮面用 denseFaceIndex
//
// dirty 策略：拓扑/坐标/高亮一变就 uploadEntry 全量重建（demo 规模可接受）
// =============================================================================
class MeshRenderer {
public:
    bool init(std::string& err);
    void shutdown();

    // 遍历 session.entries：forceAll 或 entry.dirty 或 GPU 无效 → 重传
    void syncSession(MeshSession& session, bool forceAll = false);

    void setDisplayMode(DisplayMode m) { displayMode_ = m; }
    DisplayMode displayMode() const { return displayMode_; }
    void setShowNormals(bool v) { showNormals_ = v; }
    bool showNormals() const { return showNormals_; }
    void setShowHighlights(bool v) { showHighlights_ = v; }

    void draw(const Camera& cam, int fbW, int fbH, const MeshSession& session) const;

    // 合并所有 visible 网格顶点得 AABB；无可见点返回 false
    bool sceneBounds(const MeshSession& session, Vec3& bmin, Vec3& bmax) const;

private:
    // 与一个 MeshEntry 对应的 GPU 资源
    struct GpuMesh {
        unsigned vao = 0;          // 主网格：pos+nrm
        unsigned vbo = 0;          // 交错顶点
        unsigned ebo = 0;          // 三角索引（稠密）
        unsigned eboHlFaces = 0;   // 高亮面的索引子集
        unsigned vaoLines = 0;     // 线：高亮边 + 法向短线共用
        unsigned vboLines = 0;
        std::size_t indexCount = 0;           // ebo 元素个数（= 3 * 三角数）
        std::size_t hlFaceIndexCount = 0;     // 高亮面索引个数
        std::size_t hlEdgeVertexCount = 0;    // 高亮边顶点个数（GL_LINES，成对）
        std::size_t normalLineVertexCount = 0; // 法向线段顶点个数
        std::vector<std::uint32_t> indices;   // CPU 侧缓存，便于调试
        bool valid = false;                   // 是否已成功 upload
    };

    void destroyGpu(GpuMesh& g);
    // 核心：Surface_mesh → 稠密数组 → 绑定 VBO/EBO/线缓冲
    void uploadEntry(const MeshEntry& e, GpuMesh& g);

    unsigned progLit_ = 0;   // 光照着色（面）
    unsigned progLine_ = 0;  // 纯色线
    std::vector<GpuMesh> gpu_; // 与 session.entries 下标对齐
    DisplayMode displayMode_ = DisplayMode::ShadedWire;
    bool showNormals_ = false;     // upload 时是否 bake 法向线
    bool showHighlights_ = true;   // draw 时是否画高亮
};
