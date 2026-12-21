// 无头冒烟：串跑主路径（读入→统计/法向→诊断→清洗→简化→remesh→导出）。
// 用法：CgalLabSmoke.exe [mesh路径]   默认 assets/spot.obj
#include "cgal/MeshIO.hpp"
#include "cgal/Stats.hpp"
#include "cgal/Normals.hpp"
#include "cgal/Diagnose.hpp"
#include "cgal/Repair.hpp"
#include "cgal/Smooth.hpp"
#include "cgal/Simplify.hpp"
#include "cgal/Remesh.hpp"

#include <chrono>
#include <cstdio>
#include <string>

static int gFail = 0;

static void check(bool ok, const char* name, const std::string& detail = {}) {
    if (ok) {
        std::printf("[PASS] %s%s%s\n", name, detail.empty() ? "" : " — ", detail.c_str());
    } else {
        std::printf("[FAIL] %s%s%s\n", name, detail.empty() ? "" : " — ", detail.c_str());
        ++gFail;
    }
}

template <typename F>
static double timedMs(F&& f) {
    using clock = std::chrono::steady_clock;
    auto t0 = clock::now();
    f();
    return std::chrono::duration<double, std::milli>(clock::now() - t0).count();
}

int main(int argc, char** argv) {
    const std::string path = (argc >= 2) ? argv[1] : "assets/spot.obj";
    std::printf("CgalLab smoke_test: %s\n", path.c_str());

    Mesh mesh;
    std::string err;

    // load + stats + normals
    check(cgal_io::loadPolygonMesh(path, mesh, err), "load", err.empty() ? path : err);
    {
        auto st = cgal_stats::compute(mesh);
        check(st.vertices > 0 && st.faces > 0, "stats", cgal_stats::format(st));
    }
    check(cgal_normals::compute(mesh, err), "normals", err);

    // diagnose
    {
        auto r = cgal_diagnose::runAll(mesh, true);
        check(!r.reportText.empty(), "diagnose", r.reportText.substr(0, 160));
    }

    // clean + simplify
    {
        std::size_t removed = 0;
        check(cgal_repair::keepLargestComponent(mesh, err, removed), "keepLargest", err);
    }
    {
        cgal_smooth::SmoothParams sp;
        sp.iterations = 1;
        sp.useAngleArea = true;
        double ms = timedMs([&] { check(cgal_smooth::smooth(mesh, sp, err), "smooth", err); });
        std::printf("       smooth %.1f ms\n", ms);
    }
    {
        Mesh m2 = mesh;
        cgal_simplify::SimplifyParams sp;
        sp.stopRatio = 0.8;
        sp.protectBorder = true;
        std::size_t rem = 0;
        double ms = timedMs([&] { check(cgal_simplify::simplify(m2, sp, err, rem), "simplify", err); });
        std::printf("       simplify removedEdges=%zu  %.1f ms\n", rem, ms);
    }

    // remesh + edge length distribution
    {
        Mesh m3 = mesh;
        cgal_remesh::RemeshParams rp;
        rp.targetEdgeLength = 0.0;
        rp.iterations = 1;
        rp.protectBorder = true;
        double ms = timedMs([&] { check(cgal_remesh::remeshGlobal(m3, rp, err), "remesh", err); });
        auto hist = cgal_remesh::edgeLengthDistribution(m3, 8);
        check(!hist.textReport.empty(), "edgeHist", hist.textReport.substr(0, 200));
        std::printf("       remesh %.1f ms\n", ms);
    }

    {
        const char* outPath = "smoke_export.off";
        check(cgal_io::savePolygonMesh(outPath, mesh, err), "export", err.empty() ? outPath : err);
    }

    std::printf("\n%s (%d failures)\n", gFail ? "SMOKE FAILED" : "SMOKE OK", gFail);
    return gFail ? 1 : 0;
}
