#include "cgal/Normals.hpp"

#include <CGAL/Polygon_mesh_processing/compute_normal.h>
#include <CGAL/Polygon_mesh_processing/orientation.h>

namespace PMP = CGAL::Polygon_mesh_processing;

namespace cgal_normals {

// CGAL 6：property_map 返回 optional；没有则 add
static bool getVNormals(Mesh& mesh, Mesh::Property_map<vertex_descriptor, Vector_3>& out) {
    auto existing = mesh.property_map<vertex_descriptor, Vector_3>("v:normal");
    if (existing) {
        out = *existing;
        return true;
    }
    auto created = mesh.add_property_map<vertex_descriptor, Vector_3>("v:normal", Vector_3(0, 0, 0));
    out = created.first;
    return true;
}

static bool getFNormals(Mesh& mesh, Mesh::Property_map<face_descriptor, Vector_3>& out) {
    auto existing = mesh.property_map<face_descriptor, Vector_3>("f:normal");
    if (existing) {
        out = *existing;
        return true;
    }
    auto created = mesh.add_property_map<face_descriptor, Vector_3>("f:normal", Vector_3(0, 0, 0));
    out = created.first;
    return true;
}

bool compute(Mesh& mesh, std::string& err) {
    try {
        Mesh::Property_map<vertex_descriptor, Vector_3> vnormals;
        Mesh::Property_map<face_descriptor, Vector_3> fnormals;
        if (!getVNormals(mesh, vnormals) || !getFNormals(mesh, fnormals)) {
            err = "cannot create normal property maps";
            return false;
        }
        // 内部：面叉积 + 顶点累积邻面法向并单位化
        PMP::compute_normals(mesh, vnormals, fnormals);
        return true;
    } catch (const std::exception& ex) {
        err = std::string("compute_normals: ") + ex.what();
        return false;
    } catch (...) {
        err = "compute_normals unknown exception";
        return false;
    }
}

bool orient(Mesh& mesh, std::string& err) {
    try {
        // 传播半边方向使相邻面一致
        PMP::orient(mesh);
        if (CGAL::is_closed(mesh)) {
            try {
                // 封闭时用体积符号等启发式判断是否朝外
                if (!PMP::is_outward_oriented(mesh))
                    PMP::reverse_face_orientations(mesh);
            } catch (...) {
            }
        }
        // 朝向变了必须重算法向，否则渲染仍用旧的 v:normal，看起来「没反应」
        std::string nerr;
        if (!compute(mesh, nerr)) {
            err = "oriented but normals: " + nerr;
            return false;
        }
        err = "oriented+normals";
        return true;
    } catch (const std::exception& ex) {
        err = std::string("orient: ") + ex.what();
        return false;
    } catch (...) {
        err = "orient unknown exception";
        return false;
    }
}

bool reverseOrientation(Mesh& mesh, std::string& err) {
    try {
        // 只反转面绕序；属性里缓存的法向不会自动变号
        PMP::reverse_face_orientations(mesh);
        std::string nerr;
        if (!compute(mesh, nerr)) {
            err = "flipped but normals: " + nerr;
            return false;
        }
        err = "flipped+normals";
        return true;
    } catch (const std::exception& ex) {
        err = std::string("reverse: ") + ex.what();
        return false;
    } catch (...) {
        err = "reverse unknown exception";
        return false;
    }
}

} // namespace cgal_normals
