#pragma once

#include "core/MeshTypes.hpp"

#include <string>

namespace cgal_simplify {

struct SimplifyParams {
    // targetFaces > 0：停在约该面数；否则按 stopRatio 保留边比例
    int targetFaces = 0;
    double stopRatio = 0.5; // 例如 0.5 ≈ 边数减半
    bool protectBorder = true; // 边界边不折叠，防外轮廓塌缩
};

// 边折叠简化：反复选代价最小边折叠，直到停条件。
// 本仓库代价=边长、新点=中点（易讲清折叠骨架）；保形更好可换 QEM 代价。
bool simplify(Mesh& mesh, const SimplifyParams& params, std::string& err, std::size_t& removedEdges);

} // namespace cgal_simplify
