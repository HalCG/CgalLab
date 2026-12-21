#pragma once

#include "core/MeshTypes.hpp"

#include <string>

namespace cgal_repair {

// 只保留最大面连通分量，去掉扫描/分割常见的漂浮碎片。
// 建议放在填洞、光顺之前。
bool keepLargestComponent(Mesh& mesh, std::string& err, std::size_t& removedFaces);

// 三角化填洞。前提：边界是简单环。
// onlyLargest=true 时只填「半边数最多」的那一孔（常对应主缺损）。
bool fillHoles(Mesh& mesh, bool onlyLargest, std::string& err, std::size_t& holesFilled);

} // namespace cgal_repair
