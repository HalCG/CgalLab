#include "cgal/Simplify.hpp"

#include <CGAL/Surface_mesh_simplification/edge_collapse.h>
#include <CGAL/Surface_mesh_simplification/Policies/Edge_collapse/Edge_count_ratio_stop_predicate.h>
#include <CGAL/Surface_mesh_simplification/Policies/Edge_collapse/Edge_count_stop_predicate.h>
#include <CGAL/Surface_mesh_simplification/Policies/Edge_collapse/Edge_length_cost.h>
#include <CGAL/Surface_mesh_simplification/Policies/Edge_collapse/Midpoint_placement.h>

#include <algorithm>

namespace SMS = CGAL::Surface_mesh_simplification;

namespace cgal_simplify {

bool simplify(Mesh& mesh, const SimplifyParams& params, std::string& err, std::size_t& removedEdges) {
    removedEdges = 0;
    try {
        if (mesh.is_empty()) {
            err = "empty mesh";
            return false;
        }

        // 约束图：标记为 true 的边不会被折叠
        auto constrained = mesh.add_property_map<edge_descriptor, bool>("e:constrained", false).first;
        if (params.protectBorder) {
            for (edge_descriptor e : edges(mesh)) {
                if (mesh.is_removed(e)) continue;
                constrained[e] = is_border(e, mesh);
            }
        }

        const std::size_t before = mesh.number_of_edges();

        if (params.targetFaces > 0) {
            // 三角网格粗略：E ≈ 1.5 F（封闭）或略多（开口）
            const std::size_t stopEdges = static_cast<std::size_t>(std::max(3, params.targetFaces) * 3 / 2);
            SMS::Edge_count_stop_predicate<Mesh> stop(stopEdges);
            removedEdges = SMS::edge_collapse(
                mesh, stop,
                CGAL::parameters::edge_is_constrained_map(constrained)
                    .get_cost(SMS::Edge_length_cost<Mesh>())
                    .get_placement(SMS::Midpoint_placement<Mesh>()));
        } else {
            double ratio = params.stopRatio;
            if (!(ratio > 0.0 && ratio < 1.0)) ratio = 0.5;
            SMS::Edge_count_ratio_stop_predicate<Mesh> stop(ratio);
            removedEdges = SMS::edge_collapse(
                mesh, stop,
                CGAL::parameters::edge_is_constrained_map(constrained)
                    .get_cost(SMS::Edge_length_cost<Mesh>())
                    .get_placement(SMS::Midpoint_placement<Mesh>()));
        }

        mesh.collect_garbage();
        mesh.remove_property_map(constrained);
        if (removedEdges == 0 && before > mesh.number_of_edges())
            removedEdges = before - mesh.number_of_edges();
        err = "removedEdges=" + std::to_string(removedEdges);
        return true;
    } catch (const std::exception& ex) {
        err = std::string("simplify: ") + ex.what();
        return false;
    } catch (...) {
        err = "simplify unknown exception";
        return false;
    }
}

} // namespace cgal_simplify
