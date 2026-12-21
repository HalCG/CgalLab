#include "app/Application.hpp"

#include "cgal/Stats.hpp"
#include "cgal/Normals.hpp"
#include "cgal/Diagnose.hpp"
#include "cgal/Repair.hpp"

#include <glad/glad.h>
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <sstream>

namespace {

double elapsedMs(std::chrono::steady_clock::time_point t0) {
    using namespace std::chrono;
    return duration<double, std::milli>(steady_clock::now() - t0).count();
}

constexpr float kTopBarH = 48.0f;
constexpr float kPanelW = 380.0f;

const char* kStepNames[] = {
    "加载", "统计", "法向", "诊断", "清洗", "简化", "Remesh", "日志",
};

} // namespace

bool Application::init(GLFWwindow* window, const std::string& objPath, std::string& err) {
    window_ = window;
    glfwGetFramebufferSize(window_, &fbW_, &fbH_);
    if (!renderer_.init(err)) return false;

    std::snprintf(pathBuf_, sizeof(pathBuf_), "%s", objPath.c_str());
    std::snprintf(exportBuf_, sizeof(exportBuf_), "%s", "export.obj");
    loadPath_ = objPath;

    std::string loadErr;
    if (!session_.loadFile(objPath, loadErr)) {
        status_ = "加载失败: " + loadErr + "（可在「加载」步重新指定路径）";
    } else {
        status_ = "已加载 " + objPath;
        if (auto* e = session_.active())
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        fitCamera();
    }
    syncGpu(true);
    return true;
}

void Application::shutdown() {
    renderer_.shutdown();
}

void Application::fitCamera() {
    Vec3 bmin, bmax;
    if (renderer_.sceneBounds(session_, bmin, bmax))
        camera_.fitBounds(bmin, bmax);
}

void Application::syncGpu(bool force) {
    renderer_.setShowNormals(showNormals_);
    renderer_.setShowHighlights(showHighlights_);
    renderer_.syncSession(session_, force);
}

void Application::invalidateStatsCache() {
    statsCacheValid_ = false;
}

void Application::ensureStatsCache() {
    const MeshEntry* e = session_.active();
    if (!e) {
        statsCacheValid_ = false;
        cachedStatsActive_ = -1;
        return;
    }
    const int ai = session_.activeIndex();
    if (statsCacheValid_ && cachedStatsActive_ == ai) return;
    cachedStats_ = cgal_stats::compute(e->mesh);
    cachedStatsActive_ = ai;
    statsCacheValid_ = true;
}

void Application::markDirtyAndSync(MeshEntry& e, bool recomputeNormals) {
    if (recomputeNormals) {
        std::string nerr;
        cgal_normals::compute(e.mesh, nerr);
    }
    e.dirty = true;
    invalidateStatsCache();
    syncGpu();
}

bool Application::runTimed(const char* name, const std::string& params,
                           const std::function<bool(std::string& msg)>& fn) {
    auto t0 = std::chrono::steady_clock::now();
    std::string msg;
    bool ok = false;
    try {
        ok = fn(msg);
    } catch (const std::exception& ex) {
        msg = std::string("exception: ") + ex.what();
        ok = false;
    } catch (...) {
        msg = "unknown exception";
        ok = false;
    }
    const double ms = elapsedMs(t0);
    if (!ok && msg.empty()) msg = "failed";
    if (ok && msg.empty()) msg = "ok";
    session_.pushLog(OpLog{name, params, ms, msg});
    status_ = std::string(name) + (ok ? " OK " : " FAIL ") + msg +
              " | " + std::to_string(ms) + " ms";
    return ok;
}

void Application::onFramebufferResize(int w, int h) {
    fbW_ = std::max(w, 1);
    fbH_ = std::max(h, 1);
}

void Application::onMouseButton(int button, int action, int) {
    ImGuiIO& io = ImGui::GetIO();
    if (io.WantCaptureMouse) return;
    double xd, yd;
    glfwGetCursorPos(window_, &xd, &yd);
    if (button == GLFW_MOUSE_BUTTON_RIGHT) {
        rmbDown_ = (action == GLFW_PRESS);
        lastX_ = xd;
        lastY_ = yd;
    } else if (button == GLFW_MOUSE_BUTTON_MIDDLE) {
        mmbDown_ = (action == GLFW_PRESS);
        lastX_ = xd;
        lastY_ = yd;
    }
}

void Application::onCursorPos(double x, double y) {
    ImGuiIO& io = ImGui::GetIO();
    if (!io.WantCaptureMouse && (rmbDown_ || mmbDown_)) {
        float dx = float(x - lastX_);
        float dy = float(y - lastY_);
        if (mmbDown_) {
            camera_.pan(dx, dy, fbH_);
        } else {
            camera_.orbit(-dx * 0.005f, -dy * 0.005f);
        }
        lastX_ = x;
        lastY_ = y;
    }
}

void Application::onScroll(double, double yoff) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    camera_.zoom(float(yoff));
}

void Application::onKey(int key, int action, int) {
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    if (key == GLFW_KEY_W) {
        int m = (int(renderer_.displayMode()) + 1) % 3;
        renderer_.setDisplayMode(DisplayMode(m));
        const char* names[] = {"Shaded", "Shaded+Wire", "Wire+Faces"};
        status_ = std::string("显示: ") + names[m];
    }
    if (key == GLFW_KEY_F) fitCamera();
}

// -----------------------------------------------------------------------------
// UI：顶栏常驻 + 右侧单一工具面板（步骤与参数同窗，避免左右夹视口）
// -----------------------------------------------------------------------------

void Application::drawUi() {
    drawTopBar();
    drawToolPanel();
}

void Application::drawTopBar() {
    ImGui::SetNextWindowPos(ImVec2(0.0f, 0.0f), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(float(fbW_), kTopBarH), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::Begin("##cgallab_topbar", nullptr, flags);

    // 一行：状态 | 简统 | 显示控件
    const float statusW = float(fbW_) - kPanelW - 280.0f;
    ImGui::BeginChild("##status", ImVec2(std::max(statusW, 160.0f), -1), false,
                      ImGuiWindowFlags_NoScrollbar);
    ImGui::TextUnformatted(status_.c_str());
    ImGui::EndChild();

    ImGui::SameLine();
    if (auto* e = session_.active()) {
        ensureStatsCache();
        ImGui::Text("%s  V=%zu F=%zu CC=%zu %s", e->name.c_str(), cachedStats_.vertices,
                    cachedStats_.faces, cachedStats_.components,
                    cachedStats_.closed ? "[c]" : "[o]");
    } else {
        ImGui::TextDisabled("无活动网格");
    }

    ImGui::SameLine();
    const char* modeNames[] = {"Shaded", "Shaded+Wire", "Wire+Faces"};
    int mode = int(renderer_.displayMode());
    ImGui::SetNextItemWidth(118.0f);
    if (ImGui::Combo("##disp", &mode, modeNames, 3))
        renderer_.setDisplayMode(DisplayMode(mode));
    ImGui::SameLine();
    ImGui::Checkbox("法向", &showNormals_);
    ImGui::SameLine();
    ImGui::Checkbox("高亮", &showHighlights_);
    ImGui::SameLine();
    if (ImGui::SmallButton("适配")) fitCamera();
    ImGui::SameLine();
    ImGui::TextDisabled("RMB/MMB/滚轮 F W");

    ImGui::End();
}

void Application::drawToolPanel() {
    ImGui::SetNextWindowPos(ImVec2(float(fbW_) - kPanelW, kTopBarH), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(kPanelW, float(fbH_) - kTopBarH), ImGuiCond_Always);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoCollapse;
    ImGui::Begin("CgalLab", nullptr, flags);

    // 步骤条：两行按钮，选中高亮，与下方参数同属一窗
    const float btnW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x * 3.0f) * 0.25f;
    for (int i = 0; i < int(UiStep::Count); ++i) {
        if (i > 0 && (i % 4) != 0) ImGui::SameLine();
        const bool selected = (int(uiStep_) == i);
        if (selected) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImGui::GetStyleColorVec4(ImGuiCol_ButtonActive));
        }
        if (ImGui::Button(kStepNames[i], ImVec2(btnW, 0)))
            uiStep_ = UiStep(i);
        if (selected) ImGui::PopStyleColor(2);
    }

    ImGui::Spacing();
    ImGui::Separator();
    ImGui::TextDisabled("%s", kStepNames[int(uiStep_)]);
    ImGui::Spacing();

    ImGui::BeginChild("##stepbody", ImVec2(0, 0), false);
    switch (uiStep_) {
    case UiStep::Load: drawStepLoad(); break;
    case UiStep::Stats: drawStepStats(); break;
    case UiStep::Normals: drawStepNormals(); break;
    case UiStep::Diagnose: drawStepDiagnose(); break;
    case UiStep::Clean: drawStepClean(); break;
    case UiStep::Simplify: drawStepSimplify(); break;
    case UiStep::Remesh: drawStepRemesh(); break;
    case UiStep::Log: drawStepLog(); break;
    default: break;
    }
    ImGui::EndChild();

    ImGui::End();
}

void Application::drawStepLoad() {
    ImGui::InputText("路径", pathBuf_, sizeof(pathBuf_));
    if (ImGui::Button("加载 OBJ/OFF/STL", ImVec2(-1, 0))) {
        loadPath_ = pathBuf_;
        std::string err;
        auto t0 = std::chrono::steady_clock::now();
        bool ok = session_.loadFile(loadPath_, err);
        session_.pushLog({"load", loadPath_, elapsedMs(t0), ok ? "ok" : err});
        if (ok) {
            if (auto* e = session_.active())
                markDirtyAndSync(*e, /*recomputeNormals=*/true);
            fitCamera();
            status_ = "已加载 " + loadPath_;
            uiStep_ = UiStep::Stats;
        } else {
            status_ = "加载失败: " + err;
        }
    }

    ImGui::InputText("导出", exportBuf_, sizeof(exportBuf_));
    if (ImGui::Button("导出当前网格", ImVec2(-1, 0))) {
        exportPath_ = exportBuf_;
        std::string err;
        auto t0 = std::chrono::steady_clock::now();
        bool ok = session_.exportActive(exportPath_, err);
        session_.pushLog({"export", exportPath_, elapsedMs(t0), ok ? "ok" : err});
        status_ = ok ? ("已导出 " + exportPath_) : ("导出失败: " + err);
    }

    ImGui::Separator();
    ImGui::Text("多网格");
    ImGui::TextDisabled("单选=活动  勾选=显隐");
    for (int i = 0; i < static_cast<int>(session_.entries().size()); ++i) {
        auto& e = session_.entries()[static_cast<std::size_t>(i)];
        ImGui::PushID(i);
        bool active = (session_.activeIndex() == i);
        if (ImGui::RadioButton("##act", active)) {
            session_.setActiveIndex(i);
            invalidateStatsCache();
        }
        ImGui::SameLine();
        ImGui::Checkbox("##vis", &e.visible);
        ImGui::SameLine();
        ImGui::ColorEdit3("##col", e.color, ImGuiColorEditFlags_NoInputs);
        ImGui::SameLine();
        ImGui::TextUnformatted(e.name.c_str());
        ImGui::PopID();
    }
}

void Application::drawStepStats() {
    MeshEntry* e = session_.active();
    if (!e) {
        ImGui::TextDisabled("无活动网格");
        return;
    }
    ensureStatsCache();
    ImGui::TextWrapped("%s", cgal_stats::format(cachedStats_).c_str());
    if (ImGui::Button("刷新统计", ImVec2(-1, 0))) {
        runTimed("stats", e->name, [&](std::string& msg) {
            invalidateStatsCache();
            ensureStatsCache();
            msg = cgal_stats::format(cachedStats_);
            return true;
        });
    }
}

void Application::drawStepNormals() {
    MeshEntry* e = session_.active();
    if (!e) {
        ImGui::TextDisabled("无活动网格");
        return;
    }
    ImGui::TextWrapped("写入 v:normal。清洗/简化/Remesh 成功后会自动重算；仍异常时可手动点。");
    if (ImGui::Button("计算法向", ImVec2(-1, 0))) {
        if (runTimed("normals", e->name, [&](std::string& msg) {
                return cgal_normals::compute(e->mesh, msg);
            })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/false);
        }
    }
    if (ImGui::Button("统一朝向", ImVec2(-1, 0))) {
        // orient 内部已 compute_normals
        if (runTimed("orient", e->name, [&](std::string& msg) {
                return cgal_normals::orient(e->mesh, msg);
            })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/false);
        }
    }
    if (ImGui::Button("翻转", ImVec2(-1, 0))) {
        // reverseOrientation 内部已 compute_normals
        if (runTimed("flip", e->name, [&](std::string& msg) {
                return cgal_normals::reverseOrientation(e->mesh, msg);
            })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/false);
        }
    }
    ImGui::TextDisabled("多 CC / 开口时统一朝向可能分区亮暗，见事故文档。");
}

void Application::drawStepDiagnose() {
    MeshEntry* e = session_.active();
    if (!e) {
        ImGui::TextDisabled("无活动网格");
        return;
    }
    ImGui::Checkbox("含自交检测", &diagnoseSelfIntersect_);

    auto applyDiag = [&](cgal_diagnose::DiagnoseResult&& r, const char* name, double ms) {
        session_.setLastReport(r.reportText);
        session_.pushLog({name, e->name, ms, r.reportText});
        e->highlightEdges = std::move(r.edgeHighlights);
        e->highlightFaces = std::move(r.faceHighlights);
        status_ = session_.lastReport();
        markDirtyAndSync(*e, /*recomputeNormals=*/false);
    };

    if (ImGui::Button("边界", ImVec2(-1, 0))) {
        auto t0 = std::chrono::steady_clock::now();
        applyDiag(cgal_diagnose::findBorders(e->mesh), "diag_border", elapsedMs(t0));
    }
    if (ImGui::Button("非流形", ImVec2(-1, 0))) {
        auto t0 = std::chrono::steady_clock::now();
        applyDiag(cgal_diagnose::findNonManifold(e->mesh), "diag_nm", elapsedMs(t0));
    }
    if (ImGui::Button("退化面", ImVec2(-1, 0))) {
        auto t0 = std::chrono::steady_clock::now();
        applyDiag(cgal_diagnose::findDegenerate(e->mesh), "diag_deg", elapsedMs(t0));
    }
    if (ImGui::Button("自交", ImVec2(-1, 0))) {
        auto t0 = std::chrono::steady_clock::now();
        applyDiag(cgal_diagnose::findSelfIntersections(e->mesh), "diag_si", elapsedMs(t0));
    }
    if (ImGui::Button("一键诊断报告", ImVec2(-1, 0))) {
        auto t0 = std::chrono::steady_clock::now();
        auto r = cgal_diagnose::runAll(e->mesh, diagnoseSelfIntersect_);
        const double ms = elapsedMs(t0);
        session_.setLastReport(r.reportText);
        e->highlightEdges = std::move(r.edgeHighlights);
        e->highlightFaces = std::move(r.faceHighlights);
        session_.pushLog({"diagnose_all", e->name, ms, "see report"});
        status_ = "诊断完成 " + std::to_string(ms) + " ms";
        markDirtyAndSync(*e, /*recomputeNormals=*/false);
    }
    if (ImGui::Button("清除高亮", ImVec2(-1, 0))) {
        session_.clearHighlights(session_.activeIndex());
        syncGpu();
    }

    if (!session_.lastReport().empty()) {
        ImGui::Separator();
        ImGui::TextUnformatted("报告");
        ImGui::BeginChild("##report", ImVec2(-1, 0), true);
        ImGui::TextUnformatted(session_.lastReport().c_str());
        ImGui::EndChild();
    }
}

void Application::drawStepClean() {
    MeshEntry* e = session_.active();
    if (!e) {
        ImGui::TextDisabled("无活动网格");
        return;
    }
    ImGui::TextWrapped("推荐：去小壳 → 填洞 → 光顺 →（下一步）简化。");

    if (ImGui::Button("只留最大连通域", ImVec2(-1, 0))) {
        if (runTimed("keep_largest", e->name, [&](std::string& msg) {
                std::size_t removed = 0;
                bool ok = cgal_repair::keepLargestComponent(e->mesh, msg, removed);
                if (ok) {
                    msg = "removedFaces=" + std::to_string(removed) + " " + msg;
                    e->highlightEdges.clear();
                    e->highlightFaces.clear();
                }
                return ok;
            })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        }
    }

    ImGui::Checkbox("只填最大孔", &fillLargestOnly_);
    if (ImGui::Button("填洞", ImVec2(-1, 0))) {
        if (runTimed("fill_holes", fillLargestOnly_ ? "largest" : "all", [&](std::string& msg) {
                std::size_t n = 0;
                bool ok = cgal_repair::fillHoles(e->mesh, fillLargestOnly_, msg, n);
                if (ok) msg = "holes=" + std::to_string(n) + " " + msg;
                return ok;
            })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        }
    }

    ImGui::Separator();
    ImGui::SliderInt("光顺迭代", &smoothParams_.iterations, 1, 50);
    ImGui::Checkbox("angle+area", &smoothParams_.useAngleArea);
    if (!smoothParams_.useAngleArea)
        ImGui::InputDouble("time_step", &smoothParams_.timeStep, 0.0, 0.0, "%.6f");
    if (ImGui::Button("光顺", ImVec2(-1, 0))) {
        if (runTimed("smooth",
                     "iters=" + std::to_string(smoothParams_.iterations),
                     [&](std::string& msg) {
                         return cgal_smooth::smooth(e->mesh, smoothParams_, msg);
                     })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        }
    }
}

void Application::drawStepSimplify() {
    MeshEntry* e = session_.active();
    if (!e) {
        ImGui::TextDisabled("无活动网格");
        return;
    }
    ImGui::InputInt("目标面数(0=用比例)", &simplifyParams_.targetFaces);
    ImGui::InputDouble("stopRatio", &simplifyParams_.stopRatio, 0.05, 0.1, "%.2f");
    ImGui::Checkbox("保护边界", &simplifyParams_.protectBorder);
    if (ImGui::Button("简化(边折叠)", ImVec2(-1, 0))) {
        if (runTimed("simplify",
                     "targetF=" + std::to_string(simplifyParams_.targetFaces) +
                         " ratio=" + std::to_string(simplifyParams_.stopRatio),
                     [&](std::string& msg) {
                         std::size_t rem = 0;
                         bool ok = cgal_simplify::simplify(e->mesh, simplifyParams_, msg, rem);
                         if (ok) msg = "removedEdges~=" + std::to_string(rem) + " " + msg;
                         return ok;
                     })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        }
    }
}

void Application::drawStepRemesh() {
    MeshEntry* e = session_.active();
    if (!e) {
        ImGui::TextDisabled("无活动网格");
        return;
    }

    ImGui::InputDouble("目标边长(0=均值)", &remeshParams_.targetEdgeLength, 0.0, 0.0, "%.5f");
    ImGui::SliderInt("remesh迭代", &remeshParams_.iterations, 1, 10);
    ImGui::Checkbox("保护边界##rm", &remeshParams_.protectBorder);
    if (ImGui::Button("全局 Remesh", ImVec2(-1, 0))) {
        if (runTimed("remesh_global",
                     "L=" + std::to_string(remeshParams_.targetEdgeLength),
                     [&](std::string& msg) {
                         bool ok = cgal_remesh::remeshGlobal(e->mesh, remeshParams_, msg);
                         if (ok) e->selectedFaces.clear();
                         return ok;
                     })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        }
    }
    ImGui::TextDisabled("成功后已自动重算法向（消除斑马条纹）。");

    ImGui::Separator();
    ImGui::Text("局部球选");
    ImGui::Checkbox("球心=网格质心", &localCenterFromCentroid_);
    ImGui::InputFloat3("局部球心", localCenter_);
    ImGui::InputFloat("局部半径", &localRadius_);
    if (ImGui::Button("选局部面(球域)")) {
        double cx = localCenter_[0], cy = localCenter_[1], cz = localCenter_[2];
        if (localCenterFromCentroid_) {
            Vec3 bmin, bmax;
            if (renderer_.sceneBounds(session_, bmin, bmax)) {
                cx = 0.5 * (bmin.x + bmax.x);
                cy = 0.5 * (bmin.y + bmax.y);
                cz = 0.5 * (bmin.z + bmax.z);
                localCenter_[0] = float(cx);
                localCenter_[1] = float(cy);
                localCenter_[2] = float(cz);
            }
        }
        e->selectedFaces = cgal_remesh::selectFacesInSphere(e->mesh, cx, cy, cz, localRadius_);
        e->highlightFaces = e->selectedFaces;
        status_ = "局部选面=" + std::to_string(e->selectedFaces.size());
        markDirtyAndSync(*e, /*recomputeNormals=*/false);
    }
    ImGui::SameLine();
    if (ImGui::Button("局部 Remesh")) {
        if (runTimed("remesh_local",
                     "faces=" + std::to_string(e->selectedFaces.size()),
                     [&](std::string& msg) {
                         bool ok = cgal_remesh::remeshLocal(e->mesh, e->selectedFaces, remeshParams_, msg);
                         if (ok) {
                             e->selectedFaces.clear();
                             e->highlightFaces.clear();
                         }
                         return ok;
                     })) {
            markDirtyAndSync(*e, /*recomputeNormals=*/true);
        }
    }

    ImGui::Separator();
    if (ImGui::Button("边长分布", ImVec2(-1, 0))) {
        auto t0 = std::chrono::steady_clock::now();
        auto h = cgal_remesh::edgeLengthDistribution(e->mesh, 16);
        session_.setEdgeLengthReport(h.textReport);
        session_.pushLog({"edge_hist", e->name, elapsedMs(t0), "bins=16"});
        status_ = "边长 mean=" + std::to_string(h.meanLen);
    }
    if (!session_.edgeLengthReport().empty()) {
        ImGui::BeginChild("##edgehist", ImVec2(-1, 0), true);
        ImGui::TextUnformatted(session_.edgeLengthReport().c_str());
        ImGui::EndChild();
    }
}

void Application::drawStepLog() {
    if (ImGui::Button("清空日志", ImVec2(-1, 0))) session_.clearLogs();
    ImGui::BeginChild("logscroll", ImVec2(0, 0), true);
    const auto& logs = session_.logs();
    for (int i = static_cast<int>(logs.size()) - 1; i >= 0; --i) {
        const auto& L = logs[static_cast<std::size_t>(i)];
        ImGui::TextWrapped("[%d] %s | %.2f ms | %s | %s", i, L.name.c_str(), L.ms,
                           L.params.c_str(), L.msg.c_str());
    }
    ImGui::EndChild();
}

void Application::frame() {
    static bool prevShowNormals = showNormals_;
    if (prevShowNormals != showNormals_) {
        session_.markDirty();
        prevShowNormals = showNormals_;
    }
    syncGpu(false);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    drawUi();

    glViewport(0, 0, fbW_, fbH_);
    glClearColor(0.12f, 0.13f, 0.15f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    renderer_.setShowNormals(showNormals_);
    renderer_.setShowHighlights(showHighlights_);
    renderer_.draw(camera_, fbW_, fbH_, session_);

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}
