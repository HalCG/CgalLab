#pragma once

// =============================================================================
// MeshTypes：全仓库统一的 CGAL 网格类型
//
// 内核选型：
//   Simple_cartesian<double> —— 坐标与谓词都用 double。
//   优点：快、MinGW 友好、无需 GMP。
//   风险：近共面/近退化时「定向、相交」等谓词可能判错符号，
//         表现为自交漏检、填洞翻面、后续布尔失败。
//   更稳谓词可换 Epick（精确谓词 + 近似构造）。
//
// 数据结构：
//   Surface_mesh = 半边网格。适合邻接查询、边界环、边折叠、孔洞；
//   渲染时再展开成「稠密顶点数组 + 三角索引」（见 MeshRenderer）。
//
// 描述符（Vertex_index 等）：
//   删面/折叠后可能指向 removed 槽；算法后常 collect_garbage()，
//   且高亮/GPU 使用「遍历非 removed 的稠密下标」，不要把 idx() 当永久数组下标缓存。
// =============================================================================

#include <CGAL/Simple_cartesian.h>
#include <CGAL/Surface_mesh.h>

using Kernel = CGAL::Simple_cartesian<double>;
using Point_3 = Kernel::Point_3;
using Vector_3 = Kernel::Vector_3;
using Mesh = CGAL::Surface_mesh<Point_3>;
using vertex_descriptor = Mesh::Vertex_index;
using halfedge_descriptor = Mesh::Halfedge_index;
using edge_descriptor = Mesh::Edge_index;
using face_descriptor = Mesh::Face_index;
