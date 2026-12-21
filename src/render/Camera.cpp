#include "render/Camera.hpp"

void Camera::screenToRay(float px, float py, int fbW, int fbH, Vec3& outOrigin, Vec3& outDir) const {
    float aspect = float(fbW) / float(std::max(fbH, 1));
    // 像素 → NDC：x/y ∈ [-1,1]，且 y 翻成向上
    float ndcX = (px / float(fbW)) * 2.0f - 1.0f;
    float ndcY = 1.0f - (py / float(fbH)) * 2.0f;
    float tanHalf = std::tan(fovY * 0.5f);
    // 视空间里近平面上的方向（z 朝向相机前方取 -1）
    Vec3 viewDir{ndcX * tanHalf * aspect, ndcY * tanHalf, -1.0f};
    viewDir = viewDir.normalized();

    // 相机基：f 朝 target，s 右，u 上
    Vec3 e = eye();
    Vec3 f = (target - e).normalized();
    Vec3 s = cross(f, {0, 1, 0}).normalized();
    Vec3 u = cross(s, f);
    outOrigin = e;
    // 视空间 (x,y,-z) 变到世界
    outDir = (s * viewDir.x + u * viewDir.y + f * (-viewDir.z)).normalized();
}

bool Camera::unprojectToPlane(float px, float py, int fbW, int fbH, Vec3 planePoint, Vec3 planeNormal,
                              Vec3& outWorld) const {
    Vec3 o, d;
    screenToRay(px, py, fbW, fbH, o, d);
    float denom = dot(planeNormal, d);
    if (std::fabs(denom) < 1e-8f) return false; // 射线平行平面
    float t = dot(planeNormal, planePoint - o) / denom;
    if (t < 0.0f) return false; // 交点在眼睛后方
    outWorld = o + d * t;
    return true;
}

bool Camera::worldToScreen(Vec3 world, int fbW, int fbH, Vec2& outPx) const {
    float aspect = float(fbW) / float(std::max(fbH, 1));
    Mat4 MVP = proj(aspect) * view();
    Vec4 clip = MVP.mul(Vec4{world.x, world.y, world.z, 1.0f});
    if (std::fabs(clip.w) < 1e-8f) return false;
    if (clip.w <= 0.0f) return false; // 相机后方
    float ndcX = clip.x / clip.w;
    float ndcY = clip.y / clip.w;
    outPx.x = (ndcX * 0.5f + 0.5f) * float(fbW);
    outPx.y = (1.0f - (ndcY * 0.5f + 0.5f)) * float(fbH); // 再翻回左上原点
    return true;
}

void Camera::fitBounds(Vec3 bmin, Vec3 bmax) {
    Vec3 c = (bmin + bmax) * 0.5f;
    Vec3 ext = bmax - bmin;
    // 用包围盒最长边估半径，再乘 2.5 留边
    float R = std::max({ext.x, ext.y, ext.z, 0.1f});
    target = c;
    distance = R * 2.5f;
    znear = std::max(0.01f, distance * 0.01f);
    zfar = std::max(znear + 1.0f, distance * 20.0f);
}
