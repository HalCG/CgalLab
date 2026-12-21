#pragma once

#include "core/MeshTypes.hpp"

#include <string>

namespace cgal_io {

// 按扩展名读入 OBJ / OFF / STL → Surface_mesh。
// STL 常缺拓扑，可能产生缝隙/重复点，后续靠诊断暴露。
bool loadPolygonMesh(const std::string& path, Mesh& mesh, std::string& err);

// 写出多边形网格；精度参数避免坐标被过度截断。
bool savePolygonMesh(const std::string& path, const Mesh& mesh, std::string& err);

} // namespace cgal_io
