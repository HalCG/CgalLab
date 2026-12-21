#pragma once

#include "core/MeshTypes.hpp"

#include <string>

namespace cgal_normals {

// 计算面/顶点法向，写入属性 "f:normal" / "v:normal"。
// 面法向 = 边叉积（依赖半边朝向）；顶点法向 = 邻面加权平均。
bool compute(Mesh& mesh, std::string& err);

// 统一相邻面朝向；若封闭则尽量调整为朝外（体积/布尔约定）。
// 结束后会重算 v:normal/f:normal，保证光照与朝向一致。
//
// 局限（实操见 docs/数据状态与事故记录.md 案例 A）：
//   orient 只在同一连通分量内传播；CC>1 时各块朝向互不相关，
//   开口网格跳过「整模朝外」。看起来一体的 OBJ 仍可能 CC 很多。
//   注意：仅 compute_normals 往往更好看（不改绕序）；orient 会重写绕序，
//   可能把文件里已朝外的整块翻错——勿误判为算法/显示 bug。
bool orient(Mesh& mesh, std::string& err);

// 全体翻转面朝向（半边环反向），并重算法向属性。
// 注意：只 reverse 不重算时，渲染仍读旧法向，视觉上会「没反应」。
bool reverseOrientation(Mesh& mesh, std::string& err);

} // namespace cgal_normals
