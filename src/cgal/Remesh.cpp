#include "cgal/Remesh.hpp"

#include <CGAL/Polygon_mesh_processing/remesh.h>
#include <CGAL/Polygon_mesh_processing/border.h>

#include <algorithm>
#include <cmath>
#include <sstream>
#include <unordered_set>

namespace PMP = CGAL::Polygon_mesh_processing;

namespace cgal_remesh {

static double meanEdgeLength(const Mesh& mesh) {
    double sum = 0.0;
    std::size_t n = 0;
    for (edge_descriptor e : edges(mesh)) {
        if (mesh.is_removed(e)) continue;
        halfedge_descriptor h = halfedge(e, mesh);
        const Point_3& a = mesh.point(source(h, mesh));
        const Point_3& b = mesh.point(target(h, mesh));
        sum += std::sqrt(CGAL::squared_distance(a, b));
        ++n;
    }
    return n ? (sum / static_cast<double>(n)) : 0.01;
}

static double resolveTarget(const Mesh& mesh, RemeshParams& params) {
    if (!(params.targetEdgeLength > 0.0))
        params.targetEdgeLength = meanEdgeLength(mesh);
    if (!(params.targetEdgeLength > 0.0))
        params.targetEdgeLength = 0.01;
    return params.targetEdgeLength;
}

bool remeshGlobal(Mesh& mesh, RemeshParams params, std::string& err) {
    try {
        if (mesh.is_empty()) {
            err = "empty mesh";
            return false;
        }
        const double target = resolveTarget(mesh, params);
        const int iters = params.iterations < 1 ? 1 : params.iterations;

        // 约束边：过长不劈、过短不折、松弛时也尽量不动端点
        auto constraints = mesh.add_property_map<edge_descriptor, bool>("e:remesh_constrained", false).first;
        if (params.protectBorder) {
            for (edge_descriptor e : edges(mesh)) {
                if (mesh.is_removed(e)) continue;
                constraints[e] = is_border(e, mesh);
            }
        }

        // 内部循环大致：split 长边 → collapse 短边 → flip 改善价态 → 切向松弛
        PMP::isotropic_remeshing(
            faces(mesh),
            target,
            mesh,
            CGAL::parameters::number_of_iterations(iters)
                .protect_constraints(params.protectBorder)
                .edge_is_constrained_map(constraints));

        mesh.collect_garbage();
        mesh.remove_property_map(constraints);
        err = "target=" + std::to_string(target) + " iters=" + std::to_string(iters);
        return true;
    } catch (const std::exception& ex) {
        err = std::string("remeshGlobal: ") + ex.what();
        return false;
    } catch (...) {
        err = "remeshGlobal unknown exception";
        return false;
    }
}

bool remeshLocal(Mesh& mesh,
                 const std::vector<std::uint32_t>& selectedFaces,
                 RemeshParams params,
                 std::string& err) {
    try {
        if (mesh.is_empty()) {
            err = "empty mesh";
            return false;
        }
        if (selectedFaces.empty()) {
            err = "no selected faces";
            return false;
        }

        // 稠密下标 → face_descriptor
        std::vector<face_descriptor> all;
        all.reserve(mesh.number_of_faces());
        for (face_descriptor f : faces(mesh)) {
            if (!mesh.is_removed(f)) all.push_back(f);
        }

        std::unordered_set<std::uint32_t> sel(selectedFaces.begin(), selectedFaces.end());
        std::vector<face_descriptor> patch;
        for (std::uint32_t i = 0; i < all.size(); ++i) {
            if (sel.count(i)) patch.push_back(all[i]);
        }
        if (patch.empty()) {
            err = "selection empty after map";
            return false;
        }

        const double target = resolveTarget(mesh, params);
        const int iters = params.iterations < 1 ? 1 : params.iterations;

        auto constraints = mesh.add_property_map<edge_descriptor, bool>("e:remesh_local_c", false).first;
        // 补丁边界（一侧不在选区）必须锁住，否则与未 remesh 区域接缝撕裂
        for (face_descriptor f : patch) {
            for (halfedge_descriptor h : CGAL::halfedges_around_face(halfedge(f, mesh), mesh)) {
                edge_descriptor e = edge(h, mesh);
                face_descriptor f2 = face(opposite(h, mesh), mesh);
                bool neighborIn = false;
                if (f2 != Mesh::null_face()) {
                    for (std::uint32_t i = 0; i < all.size(); ++i) {
                        if (all[i] == f2 && sel.count(i)) {
                            neighborIn = true;
                            break;
                        }
                    }
                }
                if (!neighborIn || is_border(e, mesh))
                    constraints[e] = true;
            }
        }
        if (params.protectBorder) {
            for (edge_descriptor e : edges(mesh)) {
                if (is_border(e, mesh)) constraints[e] = true;
            }
        }

        PMP::isotropic_remeshing(
            patch,
            target,
            mesh,
            CGAL::parameters::number_of_iterations(iters)
                .protect_constraints(true)
                .edge_is_constrained_map(constraints));

        mesh.collect_garbage();
        mesh.remove_property_map(constraints);
        err = "localFaces=" + std::to_string(patch.size());
        return true;
    } catch (const std::exception& ex) {
        err = std::string("remeshLocal: ") + ex.what();
        return false;
    } catch (...) {
        err = "remeshLocal unknown exception";
        return false;
    }
}

std::vector<std::uint32_t> selectFacesInSphere(const Mesh& mesh,
                                               double cx, double cy, double cz,
                                               double radius) {
    std::vector<std::uint32_t> out;
    const double r2 = radius * radius;
    Point_3 c(cx, cy, cz);
    std::uint32_t i = 0;
    for (face_descriptor f : faces(mesh)) {
        if (mesh.is_removed(f)) continue;
        Vector_3 sum(0, 0, 0);
        int n = 0;
        for (vertex_descriptor v : CGAL::vertices_around_face(halfedge(f, mesh), mesh)) {
            sum = sum + (mesh.point(v) - CGAL::ORIGIN);
            ++n;
        }
        if (n > 0) {
            Point_3 bary = CGAL::ORIGIN + (sum / static_cast<double>(n));
            if (CGAL::squared_distance(bary, c) <= r2) out.push_back(i);
        }
        ++i;
    }
    return out;
}

EdgeLengthHistogram edgeLengthDistribution(const Mesh& mesh, int bins) {
    EdgeLengthHistogram h;
    h.bins = bins < 2 ? 2 : bins;
    h.counts.assign(static_cast<std::size_t>(h.bins), 0);

    std::vector<double> lens;
    lens.reserve(mesh.number_of_edges());
    for (edge_descriptor e : edges(mesh)) {
        if (mesh.is_removed(e)) continue;
        halfedge_descriptor he = halfedge(e, mesh);
        const Point_3& a = mesh.point(source(he, mesh));
        const Point_3& b = mesh.point(target(he, mesh));
        lens.push_back(std::sqrt(CGAL::squared_distance(a, b)));
    }
    if (lens.empty()) {
        h.textReport = "no edges";
        return h;
    }

    h.minLen = h.maxLen = lens.front();
    double sum = 0.0;
    for (double L : lens) {
        h.minLen = std::min(h.minLen, L);
        h.maxLen = std::max(h.maxLen, L);
        sum += L;
    }
    h.meanLen = sum / static_cast<double>(lens.size());

    const double span = std::max(h.maxLen - h.minLen, 1e-30);
    for (double L : lens) {
        int bi = static_cast<int>((L - h.minLen) / span * (h.bins - 1e-9));
        if (bi < 0) bi = 0;
        if (bi >= h.bins) bi = h.bins - 1;
        h.counts[static_cast<std::size_t>(bi)]++;
    }

    std::ostringstream os;
    os << "edges=" << lens.size()
       << " min=" << h.minLen
       << " mean=" << h.meanLen
       << " max=" << h.maxLen << "\n";
    int peak = 0;
    for (int c : h.counts) peak = std::max(peak, c);
    for (int i = 0; i < h.bins; ++i) {
        const double lo = h.minLen + span * i / h.bins;
        const double hi = h.minLen + span * (i + 1) / h.bins;
        os << "[" << lo << "," << hi << ") ";
        const int bar = peak > 0 ? (h.counts[static_cast<std::size_t>(i)] * 40 / peak) : 0;
        for (int k = 0; k < bar; ++k) os << '#';
        os << " " << h.counts[static_cast<std::size_t>(i)] << "\n";
    }
    h.textReport = os.str();
    return h;
}

} // namespace cgal_remesh
