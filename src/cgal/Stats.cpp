#include "cgal/Stats.hpp"

#include <CGAL/Polygon_mesh_processing/measure.h>
#include <CGAL/Polygon_mesh_processing/connected_components.h>
#include <CGAL/Polygon_mesh_processing/border.h>

#include <boost/property_map/property_map.hpp>

#include <map>
#include <sstream>
#include <vector>

namespace PMP = CGAL::Polygon_mesh_processing;

namespace cgal_stats {

MeshStats compute(const Mesh& mesh) {
    MeshStats s;
    s.vertices = mesh.number_of_vertices();
    s.faces = mesh.number_of_faces();
    s.edges = mesh.number_of_edges();

    // —— 边界：无对面的半边。有边界 ⇒ 开口，体积无定义 ——
    try {
        std::vector<halfedge_descriptor> borders;
        PMP::border_halfedges(faces(mesh), mesh, std::back_inserter(borders));
        s.borderEdges = borders.size();
        s.closed = borders.empty();
    } catch (...) {
        s.borderEdges = 0;
        s.closed = false;
    }

    // —— 连通分量：面沿共享边可达；扫描件常有飞点小壳 ——
    try {
        std::map<face_descriptor, std::size_t> fcc;
        s.components = PMP::connected_components(mesh, boost::make_assoc_property_map(fcc));
    } catch (...) {
        s.components = 0;
    }

    try {
        s.area = PMP::area(mesh);
    } catch (...) {
        s.area = 0.0;
    }

    // 体积依赖封闭流形朝向；开口网格强行算无物理意义
    s.volumeValid = false;
    s.volume = 0.0;
    if (s.closed) {
        try {
            s.volume = PMP::volume(mesh);
            s.volumeValid = true;
        } catch (...) {
            s.volumeValid = false;
        }
    }
    return s;
}

std::string format(const MeshStats& s) {
    std::ostringstream os;
    os << "V=" << s.vertices
       << "  F=" << s.faces
       << "  E=" << s.edges
       << "  borderE=" << s.borderEdges
       << "  CC=" << s.components
       << "  area=" << s.area;
    if (s.volumeValid) os << "  vol=" << s.volume;
    else os << "  vol=n/a";
    os << (s.closed ? "  [closed]" : "  [open]");
    return os.str();
}

} // namespace cgal_stats
