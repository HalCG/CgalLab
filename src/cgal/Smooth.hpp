#pragma once

#include "core/MeshTypes.hpp"

#include <string>

namespace cgal_smooth {

struct SmoothParams {
    int iterations = 5;
    // true：PMP 角度光顺（不依赖 Eigen/Ceres）
    // false：均匀 Laplacian，λ = timeStep，边界钉死
    bool useAngleArea = true;
    double timeStep = 0.2; // Laplacian 步长，建议 (0, 0.5]
};

// 光顺只改几何坐标，不改拓扑。过大迭代会抹特征、收缩体积。
bool smooth(Mesh& mesh, const SmoothParams& params, std::string& err);

} // namespace cgal_smooth
