#pragma once

#include "core/MeshSession.hpp"
#include "render/Camera.hpp"
#include "render/MeshRenderer.hpp"
#include "cgal/Smooth.hpp"
#include "cgal/Simplify.hpp"
#include "cgal/Remesh.hpp"
#include "cgal/Stats.hpp"

#include <functional>
#include <string>

struct GLFWwindow;

// =============================================================================
// Application：交互壳（不实现几何算法）
//
// 职责拆分：
//   - 输入：鼠标/键盘 → 相机
//   - UI：常驻顶栏 + 右侧单一工具面板（上选步骤、下出参数）
//   - 同步：算法改 mesh 后 mark dirty → MeshRenderer 上传 GPU
//   - 日志：runTimed 统一记耗时，方便对照实验
//
// 算法原理见 docs/算法原理与管线.md
// =============================================================================
class Application {
public:
    bool init(GLFWwindow* window, const std::string& objPath, std::string& err);
    void shutdown();
    void frame();

    void onFramebufferResize(int w, int h);
    void onMouseButton(int button, int action, int mods);
    void onCursorPos(double x, double y);
    void onScroll(double xoff, double yoff);
    void onKey(int key, int action, int mods);

private:
    // 管线步骤：右侧面板顶部切换 → 下方参数区
    enum class UiStep {
        Load = 0,
        Stats,
        Normals,
        Diagnose,
        Clean,
        Simplify,
        Remesh,
        Log,
        Count
    };

    void drawUi();
    void drawTopBar();
    void drawToolPanel(); // 右栏：步骤条 + 当前参数
    void drawStepLoad();
    void drawStepStats();
    void drawStepNormals();
    void drawStepDiagnose();
    void drawStepClean();
    void drawStepSimplify();
    void drawStepRemesh();
    void drawStepLog();

    void syncGpu(bool force = false);
    void fitCamera();
    // 返回算法是否成功；统一写 OpLog + status_
    bool runTimed(const char* name, const std::string& params,
                  const std::function<bool(std::string& msg)>& fn);

    // 拓扑/坐标变更后：可选重算法向、作废统计缓存、dirty + syncGpu
    void markDirtyAndSync(MeshEntry& e, bool recomputeNormals = false);
    void invalidateStatsCache();
    void ensureStatsCache(); // 顶栏/统计步只读缓存，避免每帧 connected_components

    GLFWwindow* window_ = nullptr;
    int fbW_ = 1280;
    int fbH_ = 720;

    MeshSession session_;
    Camera camera_;
    MeshRenderer renderer_;

    std::string status_ = "就绪";
    std::string loadPath_ = "assets/spot.obj";
    std::string exportPath_ = "export.obj";
    char pathBuf_[512]{};
    char exportBuf_[512]{};

    UiStep uiStep_ = UiStep::Load;

    bool diagnoseSelfIntersect_ = true;

    bool fillLargestOnly_ = false;
    cgal_smooth::SmoothParams smoothParams_;
    cgal_simplify::SimplifyParams simplifyParams_;

    cgal_remesh::RemeshParams remeshParams_;
    float localCenter_[3] = {0, 0, 0};
    float localRadius_ = 0.5f;
    bool localCenterFromCentroid_ = true;

    bool showNormals_ = false;
    bool showHighlights_ = true;

    // 活动网格统计缓存（invalidate 于几何变更 / 切换 active）
    cgal_stats::MeshStats cachedStats_{};
    int cachedStatsActive_ = -1;
    bool statsCacheValid_ = false;

    bool rmbDown_ = false;
    bool mmbDown_ = false;
    double lastX_ = 0;
    double lastY_ = 0;
};
