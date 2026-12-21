#pragma once

#include "core/MeshTypes.hpp"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cgal_diagnose {

// 诊断输出：计数 + 可渲染高亮 + 可复制报告
// 高亮一律用「稠密下标」（跳过 removed 的遍历序），与 MeshRenderer 一致
struct DiagnoseResult {
    std::size_t borderEdges = 0;
    std::size_t nonManifoldEdges = 0;
    std::size_t nonManifoldVertices = 0;
    std::size_t degenerateFaces = 0;
    std::size_t selfIntersectingFaces = 0;
    bool hasSelfIntersection = false;

    std::vector<std::array<std::uint32_t, 2>> edgeHighlights; // 稠密顶点对
    std::vector<std::uint32_t> faceHighlights;                // 稠密面下标

    std::string reportText;
};

// Vertex_index.idx → 稠密 [0..Vlive)，removed 为 invalid
void buildVertexIndexMap(const Mesh& mesh,
                         std::vector<vertex_descriptor>& verts,
                         std::vector<std::uint32_t>& denseOf);

// 一次跑完四类检查（自交可关，大网格省时间）
DiagnoseResult runAll(const Mesh& mesh, bool checkSelfIntersect);

DiagnoseResult findBorders(const Mesh& mesh);
DiagnoseResult findNonManifold(const Mesh& mesh);
DiagnoseResult findDegenerate(const Mesh& mesh, double areaEps = 1e-16);
DiagnoseResult findSelfIntersections(const Mesh& mesh);

} // namespace cgal_diagnose
