// 3D 投影：把一块面板放进「相机空间」，支持正向投影与反向拾取
#ifndef UI3D_TRANSFORM3D_H
#define UI3D_TRANSFORM3D_H

#include <cmath>
#include "imgui.h"

namespace ui3d {

// 相机放在原点朝 +Z 看，面板中心在 (0,0,dist)
// 面板局部坐标：x 向右，y 向下（和屏幕一致），z 向前（负值 = 远离相机）
struct Cam3D {
    float yaw = 0.0f;
    float pitch = 0.0f;
    float dist = 1600.0f;    // 面板到相机的距离
    float focal = 1600.0f;   // 焦距（像素 / 单位）
    ImVec2 center{0.0f, 0.0f};
    float panelW = 800.0f;
    float panelH = 560.0f;

    // 旋转矩阵 R = Rx(pitch) * Ry(yaw)
    float r00 = 1, r01 = 0, r02 = 0;
    float r10 = 0, r11 = 1, r12 = 0;
    float r20 = 0, r21 = 0, r22 = 1;

    void Update(float y, float p) {
        yaw = y;
        pitch = p;
        float cy = cosf(y), sy = sinf(y);
        float cp = cosf(p), sp = sinf(p);
        r00 = cy;      r01 = 0.0f; r02 = sy;
        r10 = sp * sy; r11 = cp;   r12 = -sp * cy;
        r20 = -cp * sy; r21 = sp;  r22 = cp * cy;
    }

    // 局部坐标 (x,y,z) -> 屏幕像素
    ImVec2 Project(float x, float y, float z = 0.0f) const {
        float lx = x - panelW * 0.5f;
        float ly = panelH * 0.5f - y;   // 屏幕 y 向下，世界 y 向上
        float wx = r00 * lx + r01 * ly + r02 * z;
        float wy = r10 * lx + r11 * ly + r12 * z;
        float wz = r20 * lx + r21 * ly + r22 * z + dist;
        if (wz < 8.0f) wz = 8.0f;
        float k = focal / wz;
        return ImVec2(center.x + wx * k, center.y - wy * k);
    }

    // 屏幕像素 -> 面板局部坐标，返回是否命中
    bool Unproject(const ImVec2& sp, float& u, float& v) const {
        float dx = (sp.x - center.x) / focal;
        float dy = -(sp.y - center.y) / focal;
        float denom = r02 * dx + r12 * dy + r22;
        if (fabsf(denom) < 1e-6f) return false;
        float t = r22 * dist / denom;   // 平面法线 = R * (0,0,1)
        if (t <= 1.0f) return false;
        float px = dx * t;
        float py = dy * t;
        float pz = t - dist;
        float lx = r00 * px + r10 * py + r20 * pz;
        float ly = r01 * px + r11 * py + r21 * pz;
        u = lx + panelW * 0.5f;
        v = panelH * 0.5f - ly;
        return true;
    }
};

} // namespace ui3d

#endif
