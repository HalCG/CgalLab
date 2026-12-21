#include "cgal/MeshIO.hpp"

#include <CGAL/IO/polygon_mesh_io.h>
#include <CGAL/boost/graph/helpers.h>

namespace cgal_io {

bool loadPolygonMesh(const std::string& path, Mesh& mesh, std::string& err) {
    mesh.clear();
    try {
        // CGAL 统一入口：内部按后缀选择解析器
        if (!CGAL::IO::read_polygon_mesh(path, mesh) || mesh.is_empty()) {
            err = "CGAL::IO::read_polygon_mesh failed: " + path;
            return false;
        }
        // 许多 PMP 算法默认三角网格；非三角先保留，需要时再三角化
        if (!CGAL::is_triangle_mesh(mesh)) {
            // 可在此调用 PMP::triangulate_faces；当前留给显式预处理
        }
        return true;
    } catch (const std::exception& ex) {
        err = std::string("load exception: ") + ex.what();
        mesh.clear();
        return false;
    } catch (...) {
        err = "load unknown exception";
        mesh.clear();
        return false;
    }
}

bool savePolygonMesh(const std::string& path, const Mesh& mesh, std::string& err) {
    try {
        if (mesh.is_empty()) {
            err = "empty mesh";
            return false;
        }
        if (!CGAL::IO::write_polygon_mesh(path, mesh, CGAL::parameters::stream_precision(17))) {
            err = "CGAL::IO::write_polygon_mesh failed: " + path;
            return false;
        }
        err.clear();
        return true;
    } catch (const std::exception& ex) {
        err = std::string("save exception: ") + ex.what();
        return false;
    } catch (...) {
        err = "save unknown exception";
        return false;
    }
}

} // namespace cgal_io
