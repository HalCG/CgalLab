#pragma once
#include "math/Types.hpp"

// =============================================================================
// 轨道相机（Orbit）
//
// 观察点 = target + 方向(yaw,pitch) * distance
//   yaw   ：水平绕 Y（弧度）
//   pitch ：俯仰，限制在 ±1.5 避免万向锁附近翻转
//
// 屏幕约定：像素原点在左上，y 向下（与 GLFW/ImGui 一致）
// 拾取可接：screenToRay → AABB / 三角求交
// =============================================================================
struct Camera {
    Vec3 target{0, 0, 0}; // 轨道注视点（世界坐标）
    float distance = 3.0f; // 眼到 target 的距离
    float yaw = 0.6f;      // 水平角（弧度）
    float pitch = 0.4f;    // 俯仰角（弧度）
    float fovY = 45.0f * 3.14159265f / 180.0f; // 垂直视场角
    float znear = 0.05f;   // 近裁剪面
    float zfar = 100.0f;   // 远裁剪面（fitBounds 时会按包围盒放大）

    // 由球坐标还原眼睛位置
    Vec3 eye() const {
        float cp = std::cos(pitch), sp = std::sin(pitch);
        float cy = std::cos(yaw), sy = std::sin(yaw);
        // 单位方向：水平面投影长度 cos(pitch)，高度 sin(pitch)
        Vec3 dir{cp * cy, sp, cp * sy};
        return target + dir * distance;
    }

    Mat4 view() const { return Mat4::lookAt(eye(), target, {0, 1, 0}); }
    Mat4 proj(float aspect) const { return Mat4::perspective(fovY, aspect, znear, zfar); }

    // dx/dy：弧度增量（Application 里把像素位移乘了 0.005）
    void orbit(float dx, float dy) {
        yaw += dx;
        pitch = std::clamp(pitch + dy, -1.5f, 1.5f);
    }

    // delta>0 滚轮远离：缩小 distance；限制在 [0.2, 80]
    void zoom(float delta) {
        distance = std::clamp(distance * (1.0f - delta * 0.1f), 0.2f, 80.0f);
    }

    // 屏幕像素拖拽 → 沿相机右/上平移 target（跟手）
    // dxPx>0 鼠标右移；dyPx>0 鼠标下移
    void pan(float dxPx, float dyPx, int fbH) {
        const float h = std::max(float(fbH), 1.0f);
        // 在 target 深度处，一像素对应的世界长度
        const float worldPerPx = 2.0f * distance * std::tan(fovY * 0.5f) / h;
        float cp = std::cos(pitch), sp = std::sin(pitch);
        float cy = std::cos(yaw), sy = std::sin(yaw);
        Vec3 forward{cp * cy, sp, cp * sy};
        Vec3 right = cross(Vec3{0, 1, 0}, forward);
        if (right.lengthSq() < 1e-10f) right = Vec3{1, 0, 0};
        else right = right.normalized();
        Vec3 up = cross(forward, right).normalized();
        // 右移场景跟手：target 向右移取负号（常见轨道习惯）
        target = target + right * (-dxPx * worldPerPx) + up * (dyPx * worldPerPx);
    }

    // 像素 → 世界射线（原点=眼睛，方向单位化）
    void screenToRay(float px, float py, int fbW, int fbH, Vec3& outOrigin, Vec3& outDir) const;

    // 射线与平面求交；相机后方或平行则失败
    bool unprojectToPlane(float px, float py, int fbW, int fbH, Vec3 planePoint, Vec3 planeNormal,
                          Vec3& outWorld) const;

    // 世界点 → 屏幕像素；在相机后方返回 false
    bool worldToScreen(Vec3 world, int fbW, int fbH, Vec2& outPx) const;

    // 用 AABB 设置 target/distance/near/far，使物体大致满屏
    void fitBounds(Vec3 bmin, Vec3 bmax);
};
