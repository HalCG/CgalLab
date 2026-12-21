#include "cgal/Repair.hpp"

#include <CGAL/Polygon_mesh_processing/connected_components.h>
#include <CGAL/Polygon_mesh_processing/border.h>
#include <CGAL/Polygon_mesh_processing/triangulate_hole.h>

#include <vector>

namespace PMP = CGAL::Polygon_mesh_processing;

namespace cgal_repair {

bool keepLargestComponent(Mesh& mesh, std::string& err, std::size_t& removedFaces) {
    removedFaces = 0;
    try {
        if (mesh.is_empty()) {
            err = "empty mesh";
            return false;
        }
        const std::size_t before = mesh.number_of_faces();
        // 按面邻接连通分量，保留最大的 1 个；其余面删除
        const std::size_t kept = PMP::keep_largest_connected_components(mesh, 1);
        mesh.collect_garbage(); // 压缩 removed 槽，后续稠密下标才干净
        removedFaces = before > mesh.number_of_faces() ? before - mesh.number_of_faces() : 0;
        err = "componentsKept=" + std::to_string(kept);
        return true;
    } catch (const std::exception& ex) {
        err = std::string("keepLargest: ") + ex.what();
        return false;
    } catch (...) {
        err = "keepLargest unknown exception";
        return false;
    }
}

// 沿边界 next 走一圈，得到环长度（半边数）
static std::size_t cycleLength(const Mesh& mesh, halfedge_descriptor h) {
    std::size_t n = 0;
    halfedge_descriptor cur = h;
    do {
        ++n;
        cur = next(cur, mesh);
        if (n > mesh.number_of_halfedges() + 2) break; // 防坏拓扑死循环
    } while (cur != h);
    return n;
}

bool fillHoles(Mesh& mesh, bool onlyLargest, std::string& err, std::size_t& holesFilled) {
    holesFilled = 0;
    try {
        // 每个边界环给出一条代表半边
        std::vector<halfedge_descriptor> cycles;
        PMP::extract_boundary_cycles(mesh, std::back_inserter(cycles));
        if (cycles.empty()) {
            err = "no holes";
            return true;
        }

        if (onlyLargest) {
            halfedge_descriptor best = cycles.front();
            std::size_t bestLen = cycleLength(mesh, best);
            for (halfedge_descriptor h : cycles) {
                std::size_t len = cycleLength(mesh, h);
                if (len > bestLen) {
                    bestLen = len;
                    best = h;
                }
            }
            cycles = {best};
        }

        for (halfedge_descriptor h : cycles) {
            std::vector<face_descriptor> patch;
            // 在孔的边界折线上三角剖分，插入补丁面（几何启发偏「补平」）
            PMP::triangulate_hole(mesh, h, std::back_inserter(patch));
            if (!patch.empty()) ++holesFilled;
        }
        mesh.collect_garbage();
        err = "holesFilled=" + std::to_string(holesFilled);
        return true;
    } catch (const std::exception& ex) {
        err = std::string("fillHoles: ") + ex.what();
        return false;
    } catch (...) {
        err = "fillHoles unknown exception";
        return false;
    }
}

} // namespace cgal_repair
