// ============================================================
//  glasmio_glass.h — 1:1 移植 Glasmio-0.1.7 原生液态玻璃透镜渲染器
//  支持球面倒角 SDF 折射 + 7 波段微色散 + 实时背景采样 (无直角阴影)
// ============================================================
#pragma once
#include "imgui.h"

namespace glasmio {

enum class LensRole {
    GlassPanel = 0,
    ButtonPill,
    SwitchThumb,
    SliderThumb,
    TabIndicator,
    DropdownPopup,
};

void BeginFrame();
void SetGlobalAlpha(float alpha);
void Shutdown();

// 绘制一块真实的液态玻璃矩形/胶囊（captureBackdrop=true 时开启实时 GLSL 背景折射）
void DrawGlass(ImDrawList* dl,
               ImVec2 minPt,
               ImVec2 maxPt,
               float radius,
               LensRole role,
               ImVec4 tintColor,
               float pressAmt,
               bool isDark,
               bool captureBackdrop);

} // namespace glasmio
