#pragma once

#include "core/MeshTypes.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace cgal_remesh {

struct RemeshParams {
    double targetEdgeLength = 0.0; // 0 = 用当前平均边长（稳妥默认）
    int iterations = 3;            // 分裂/折叠/翻转/松弛的轮数
    bool protectBorder = true;     // 锁边界，防孔缘漂移
};

struct EdgeLengthHistogram {
    double minLen = 0, maxLen = 0, meanLen = 0;
    int bins = 16;
    std::vector<int> counts;
    std::string textReport; // remesh 前后对照用
};

// 全体面各向同性重网格：边长趋近 target，三角更等边
bool remeshGlobal(Mesh& mesh, RemeshParams params, std::string& err);

// 仅对选中稠密面下标做 remesh；补丁边界边必须约束
bool remeshLocal(Mesh& mesh,
                 const std::vector<std::uint32_t>& selectedFaces,
                 RemeshParams params,
                 std::string& err);

// 面心在球内的面 → 稠密下标列表（局部 remesh 选区）
std::vector<std::uint32_t> selectFacesInSphere(const Mesh& mesh,
                                               double cx, double cy, double cz,
                                               double radius);

EdgeLengthHistogram edgeLengthDistribution(const Mesh& mesh, int bins = 16);

} // namespace cgal_remesh
