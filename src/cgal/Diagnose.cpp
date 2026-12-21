#include "cgal/Diagnose.hpp"

#include <CGAL/Polygon_mesh_processing/border.h>
#include <CGAL/Polygon_mesh_processing/manifoldness.h>
#include <CGAL/Polygon_mesh_processing/measure.h>
#include <CGAL/Polygon_mesh_processing/self_intersections.h>

#include <cmath>
#include <limits>
#include <sstream>
#include <unordered_set>

namespace PMP = CGAL::Polygon_mesh_processing;

namespace cgal_diagnose {

void buildVertexIndexMap(const Mesh& mesh,
                         std::vector<vertex_descriptor>& verts,
                         std::vector<std::uint32_t>& denseOf) {
    verts.clear();
    denseOf.assign(static_cast<std::size_t>(mesh.num_vertices()),
                   std::numeric_limits<std::uint32_t>::max());
    std::uint32_t i = 0;
    for (vertex_descriptor v : vertices(mesh)) {
        if (mesh.is_removed(v)) continue;
        const auto idx = static_cast<std::size_t>(v.idx());
        if (idx >= denseOf.size()) denseOf.resize(idx + 1, std::numeric_limits<std::uint32_t>::max());
        denseOf[idx] = i++;
        verts.push_back(v);
    }
}

static std::uint32_t denseFaceIndex(const Mesh& mesh, face_descriptor f) {
    std::uint32_t i = 0;
    for (face_descriptor g : faces(mesh)) {
        if (mesh.is_removed(g)) continue;
        if (g == f) return i;
        ++i;
    }
    return std::numeric_limits<std::uint32_t>::max();
}

static void appendEdgeHighlight(const Mesh& mesh,
                                edge_descriptor e,
                                const std::vector<std::uint32_t>& denseOf,
                                std::vector<std::array<std::uint32_t, 2>>& out) {
    vertex_descriptor va = source(mesh.halfedge(e), mesh);
    vertex_descriptor vb = target(mesh.halfedge(e), mesh);
    const auto ia = static_cast<std::size_t>(va.idx());
    const auto ib = static_cast<std::size_t>(vb.idx());
    if (ia >= denseOf.size() || ib >= denseOf.size()) return;
    if (denseOf[ia] == std::numeric_limits<std::uint32_t>::max()) return;
    if (denseOf[ib] == std::numeric_limits<std::uint32_t>::max()) return;
    out.push_back({denseOf[ia], denseOf[ib]});
}

// ---------------------------------------------------------------------------
// 开放边界：半边无面。填洞输入；体积不可靠；remesh 时常需保护。
DiagnoseResult findBorders(const Mesh& mesh) {
    DiagnoseResult r;
    std::vector<vertex_descriptor> verts;
    std::vector<std::uint32_t> denseOf;
    buildVertexIndexMap(mesh, verts, denseOf);

    std::vector<halfedge_descriptor> borders;
    try {
        PMP::border_halfedges(faces(mesh), mesh, std::back_inserter(borders));
    } catch (...) {
        r.reportText = "border_halfedges failed";
        return r;
    }
    r.borderEdges = borders.size();
    std::unordered_set<std::uint32_t> seenEdges;
    for (halfedge_descriptor h : borders) {
        edge_descriptor e = edge(h, mesh);
        const std::uint32_t eid = static_cast<std::uint32_t>(e.idx());
        if (!seenEdges.insert(eid).second) continue; // 一条无向边只高亮一次
        appendEdgeHighlight(mesh, e, denseOf, r.edgeHighlights);
    }
    std::ostringstream os;
    os << "[Borders] halfedges=" << r.borderEdges
       << " uniqueEdges=" << r.edgeHighlights.size();
    r.reportText = os.str();
    return r;
}

// ---------------------------------------------------------------------------
// 非流形：边两侧异常 / 顶点伞不唯一。边折叠与填洞的天敌。
// 注意：PMP::non_manifold_vertices 输出的是半边，不是 Vertex_index。
DiagnoseResult findNonManifold(const Mesh& mesh) {
    DiagnoseResult r;
    std::vector<vertex_descriptor> verts;
    std::vector<std::uint32_t> denseOf;
    buildVertexIndexMap(mesh, verts, denseOf);

    try {
        for (edge_descriptor e : edges(mesh)) {
            if (mesh.is_removed(e)) continue;
            halfedge_descriptor h = halfedge(e, mesh);
            halfedge_descriptor o = opposite(h, mesh);
            // 两侧都是 border：孤立边或异常拓扑，标为可疑
            if (is_border(h, mesh) && is_border(o, mesh)) {
                ++r.nonManifoldEdges;
                appendEdgeHighlight(mesh, e, denseOf, r.edgeHighlights);
            }
        }
    } catch (...) {
    }

    try {
        std::vector<halfedge_descriptor> nmh;
        PMP::non_manifold_vertices(mesh, std::back_inserter(nmh));
        std::unordered_set<std::uint32_t> nmVerts;
        for (halfedge_descriptor h0 : nmh) {
            if (h0 == Mesh::null_halfedge()) continue;
            vertex_descriptor v = target(h0, mesh);
            nmVerts.insert(static_cast<std::uint32_t>(v.idx()));
            // 把该顶点一圈边都标红，便于在视口里找「捏合点」
            for (halfedge_descriptor h : CGAL::halfedges_around_target(h0, mesh)) {
                appendEdgeHighlight(mesh, edge(h, mesh), denseOf, r.edgeHighlights);
            }
        }
        r.nonManifoldVertices = nmVerts.size();
    } catch (const std::exception& ex) {
        r.reportText = std::string("[Non-manifold] vertex scan failed: ") + ex.what();
        return r;
    } catch (...) {
        r.reportText = "[Non-manifold] vertex scan failed";
        return r;
    }

    std::ostringstream os;
    os << "[Non-manifold] suspiciousEdges=" << r.nonManifoldEdges
       << " vertices=" << r.nonManifoldVertices;
    r.reportText = os.str();
    return r;
}

// ---------------------------------------------------------------------------
// 退化面：面积≈0 → 法向不稳、谓词接近 0，后续求交噪声大
DiagnoseResult findDegenerate(const Mesh& mesh, double areaEps) {
    DiagnoseResult r;
    std::uint32_t fi = 0;
    for (face_descriptor f : faces(mesh)) {
        if (mesh.is_removed(f)) continue;
        double a = 0.0;
        try {
            a = PMP::face_area(f, mesh);
        } catch (...) {
            a = 0.0;
        }
        if (!(a > areaEps) || !std::isfinite(a)) {
            ++r.degenerateFaces;
            r.faceHighlights.push_back(fi);
        }
        ++fi;
    }
    std::ostringstream os;
    os << "[Degenerate] faces=" << r.degenerateFaces << " (areaEps=" << areaEps << ")";
    r.reportText = os.str();
    return r;
}

// ---------------------------------------------------------------------------
// 自交：几何穿插。拓扑可能仍「流形」。布尔/remesh 前必须知情。
DiagnoseResult findSelfIntersections(const Mesh& mesh) {
    DiagnoseResult r;
    try {
        std::vector<std::pair<face_descriptor, face_descriptor>> pairs;
        PMP::self_intersections(faces(mesh), mesh, std::back_inserter(pairs));
        r.hasSelfIntersection = !pairs.empty();
        std::unordered_set<std::uint32_t> marked;
        for (const auto& p : pairs) {
            for (face_descriptor f : {p.first, p.second}) {
                std::uint32_t di = denseFaceIndex(mesh, f);
                if (di == std::numeric_limits<std::uint32_t>::max()) continue;
                if (marked.insert(di).second) r.faceHighlights.push_back(di);
            }
        }
        r.selfIntersectingFaces = r.faceHighlights.size();
    } catch (const std::exception& ex) {
        r.reportText = std::string("[Self-intersect] failed: ") + ex.what();
        return r;
    } catch (...) {
        r.reportText = "[Self-intersect] unknown failure";
        return r;
    }
    std::ostringstream os;
    os << "[Self-intersect] faces=" << r.selfIntersectingFaces
       << (r.hasSelfIntersection ? " YES" : " no");
    r.reportText = os.str();
    return r;
}

DiagnoseResult runAll(const Mesh& mesh, bool checkSelfIntersect) {
    DiagnoseResult all;
    auto mergeEdges = [&](const DiagnoseResult& part) {
        all.edgeHighlights.insert(all.edgeHighlights.end(),
                                  part.edgeHighlights.begin(), part.edgeHighlights.end());
    };
    auto mergeFaces = [&](const DiagnoseResult& part) {
        all.faceHighlights.insert(all.faceHighlights.end(),
                                  part.faceHighlights.begin(), part.faceHighlights.end());
    };

    auto b = findBorders(mesh);
    all.borderEdges = b.borderEdges;
    mergeEdges(b);

    auto nm = findNonManifold(mesh);
    all.nonManifoldEdges = nm.nonManifoldEdges;
    all.nonManifoldVertices = nm.nonManifoldVertices;
    mergeEdges(nm);

    auto deg = findDegenerate(mesh);
    all.degenerateFaces = deg.degenerateFaces;
    mergeFaces(deg);

    std::ostringstream report;
    report << "=== Diagnose Report ===\n"
           << b.reportText << "\n"
           << nm.reportText << "\n"
           << deg.reportText << "\n";

    if (checkSelfIntersect) {
        auto si = findSelfIntersections(mesh);
        all.hasSelfIntersection = si.hasSelfIntersection;
        all.selfIntersectingFaces = si.selfIntersectingFaces;
        mergeFaces(si);
        report << si.reportText << "\n";
    } else {
        report << "[Self-intersect] skipped\n";
    }

    report << "highlightEdges=" << all.edgeHighlights.size()
           << " highlightFaces=" << all.faceHighlights.size() << "\n";
    all.reportText = report.str();
    return all;
}

} // namespace cgal_diagnose
