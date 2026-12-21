#include "cgal/Smooth.hpp"

#include <CGAL/Polygon_mesh_processing/angle_and_area_smoothing.h>
#include <CGAL/Polygon_mesh_processing/border.h>

#include <unordered_map>
#include <vector>

namespace PMP = CGAL::Polygon_mesh_processing;

namespace cgal_smooth {

// 均匀 Laplacian：p ← p + λ (邻点均值 - p)
// 边界顶点固定，减轻外轮廓收缩（完整 Taubin 可用正负 λ 交替保体积）。
static bool laplacianSmooth(Mesh& mesh, const SmoothParams& params, std::string& err) {
    const int iters = params.iterations < 1 ? 1 : params.iterations;
    double lambda = params.timeStep;
    if (!(lambda > 0.0) || lambda > 0.5) lambda = 0.2;

    for (int it = 0; it < iters; ++it) {
        // 两阶段：先算全体新位置，再写回，避免同轮内用到已更新邻居
        std::unordered_map<std::uint32_t, Point_3> next;
        next.reserve(mesh.number_of_vertices());

        for (vertex_descriptor v : vertices(mesh)) {
            if (mesh.is_removed(v)) continue;
            if (CGAL::is_border(v, mesh)) {
                next[static_cast<std::uint32_t>(v.idx())] = mesh.point(v);
                continue;
            }

            Vector_3 sum(0, 0, 0);
            int n = 0;
            halfedge_descriptor h0 = halfedge(v, mesh);
            if (h0 == Mesh::null_halfedge()) {
                next[static_cast<std::uint32_t>(v.idx())] = mesh.point(v);
                continue;
            }
            for (halfedge_descriptor h : CGAL::halfedges_around_target(h0, mesh)) {
                vertex_descriptor u = source(h, mesh);
                sum = sum + (mesh.point(u) - CGAL::ORIGIN);
                ++n;
            }
            if (n == 0) {
                next[static_cast<std::uint32_t>(v.idx())] = mesh.point(v);
                continue;
            }
            Point_3 avg = CGAL::ORIGIN + (sum / static_cast<double>(n));
            const Point_3& p = mesh.point(v);
            Vector_3 d = avg - p;
            next[static_cast<std::uint32_t>(v.idx())] = p + d * lambda;
        }

        for (auto& kv : next) {
            vertex_descriptor v(kv.first);
            if (!mesh.is_removed(v)) mesh.point(v) = kv.second;
        }
    }
    err = "laplacian";
    return true;
}

bool smooth(Mesh& mesh, const SmoothParams& params, std::string& err) {
    try {
        if (mesh.is_empty()) {
            err = "empty mesh";
            return false;
        }
        const int iters = params.iterations < 1 ? 1 : params.iterations;
        if (params.useAngleArea) {
            // use_area_smoothing(false)：面积项需 Ceres；仅角度项即可改善价态
            PMP::angle_and_area_smoothing(
                mesh,
                CGAL::parameters::number_of_iterations(iters)
                    .use_safety_constraints(false)
                    .use_area_smoothing(false));
            err = "angle_smoothing";
            return true;
        }
        return laplacianSmooth(mesh, params, err);
    } catch (const std::exception& ex) {
        err = std::string("smooth: ") + ex.what();
        return false;
    } catch (...) {
        err = "smooth unknown exception";
        return false;
    }
}

} // namespace cgal_smooth
