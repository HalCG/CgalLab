#pragma once

#include "core/MeshTypes.hpp"

#include <string>

namespace cgal_stats {

// 基础体检指标：开口/碎片/尺度，决定后面走填洞还是去壳还是直接 remesh
struct MeshStats {
    std::size_t vertices = 0;
    std::size_t faces = 0;
    std::size_t edges = 0;
    std::size_t borderEdges = 0;  // 边界半边数；0 才可能谈体积
    std::size_t components = 0;   // 面连通分量数
    double area = 0.0;
    double volume = 0.0;
    bool volumeValid = false;     // 仅封闭网格有定义
    bool closed = false;
};

MeshStats compute(const Mesh& mesh);
std::string format(const MeshStats& s);

} // namespace cgal_stats
