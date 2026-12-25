// =====================================================================
//  液态玻璃组件库(lgx) 的 ImGui 画布后端
//  来源：液态玻璃示例工程 secondary_imgui.cpp 内的 ImGuiCanvasBackend，
//        绘制回调原样照抄，只把宿主侧的初始化/每帧状态同步挪到这里。
// =====================================================================
#include "glass/GlassBackend.h"
#include "ytbl/GlassUI.h"

#include "imgui.h"
#include "imgui_internal.h"

#include <cstdint>

namespace glass_host {
namespace {

static ImU32 Color(unsigned int argb) {
    // lgx 使用 0xAARRGGBB，ImGui 使用 0xAABBGGRR
    const unsigned int a = (argb >> 24) & 0xFF;
    const unsigned int r = (argb >> 16) & 0xFF;
    const unsigned int g = (argb >> 8) & 0xFF;
    const unsigned int b = argb & 0xFF;
    return IM_COL32(r, g, b, a);
}

class ImGuiCanvasBackend final : public lgx::CanvasBackend {
public:
    lgx::Box clipRect() override {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        const ImVec2 min = draw->GetClipRectMin();
        const ImVec2 max = draw->GetClipRectMax();
        return lgx::Box(min.x, min.y, max.x, max.y);
    }

    void onFillRect(const lgx::Box& box, float radius, unsigned int color) override {
        ImGui::GetWindowDrawList()->AddRectFilled(ImVec2(box.left, box.top),
            ImVec2(box.right, box.bottom), Color(color), radius, 0);
    }

    void onStrokeRect(const lgx::Box& box, float radius, float thickness,
                      unsigned int color) override {
        ImGui::GetWindowDrawList()->AddRect(ImVec2(box.left, box.top),
            ImVec2(box.right, box.bottom), Color(color), radius, 0, thickness);
    }

    void onFillPoly(const lgx::Point* points, int count, unsigned int color) override {
        ImVec2 buffer[kVertexLimit];
        if (count < 3 || count > kVertexLimit) return;
        for (int i = 0; i < count; ++i) buffer[i] = ImVec2(points[i].x, points[i].y);
        ImGui::GetWindowDrawList()->AddConvexPolyFilled(buffer, count, Color(color));
    }

    void onFillConcave(const lgx::Point* points, int count, unsigned int color) override {
        ImVec2 buffer[kVertexLimit];
        if (count < 3 || count > kVertexLimit) return;
        for (int i = 0; i < count; ++i) buffer[i] = ImVec2(points[i].x, points[i].y);
        ImGui::GetWindowDrawList()->AddConcavePolyFilled(buffer, count, Color(color));
    }

    void onStrokePoly(const lgx::Point* points, int count, float thickness,
                      unsigned int color) override {
        ImVec2 buffer[kVertexLimit];
        if (count < 2 || count > kVertexLimit) return;
        for (int i = 0; i < count; ++i) buffer[i] = ImVec2(points[i].x, points[i].y);
        ImGui::GetWindowDrawList()->AddPolyline(buffer, count, Color(color), 0, thickness);
    }

    void onLine(const lgx::Point& from, const lgx::Point& to, unsigned int color,
                float thickness) override {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(from.x, from.y), ImVec2(to.x, to.y),
                                            Color(color), thickness);
    }

    void onFillCircle(const lgx::Point& center, float radius, unsigned int color,
                      int segments) override {
        ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(center.x, center.y), radius,
                                                     Color(color), segments);
    }

    void onFillTriangle(const lgx::Point& a, const lgx::Point& b, const lgx::Point& c,
                        unsigned int color) override {
        ImGui::GetWindowDrawList()->AddTriangleFilled(ImVec2(a.x, a.y), ImVec2(b.x, b.y),
                                                       ImVec2(c.x, c.y), Color(color));
    }

    void onFillArc(const lgx::Point& center, float radius, float fromRadians,
                   float toRadians, unsigned int color, int segments) override {
        ImDrawList* draw = ImGui::GetWindowDrawList();
        draw->PathArcTo(ImVec2(center.x, center.y), radius, fromRadians, toRadians, segments);
        draw->PathFillConvex(Color(color));
    }

    void onText(const lgx::Point& position, float size, unsigned int color,
                const char* content, float wrapWidth) override {
        if (content == nullptr) return;
        ImGui::GetWindowDrawList()->AddText(ImGui::GetFont(), size,
            ImVec2(position.x, position.y), Color(color), content, nullptr, wrapWidth);
    }

    void onImage(unsigned int texture, const lgx::Box& box, const lgx::Point& uvMin,
                 const lgx::Point& uvMax, unsigned int color) override {
        if (texture == 0u) return;
        ImGui::GetWindowDrawList()->AddImage(
            (ImTextureID)(intptr_t)texture, ImVec2(box.left, box.top),
            ImVec2(box.right, box.bottom), ImVec2(uvMin.x, uvMin.y),
            ImVec2(uvMax.x, uvMax.y), Color(color));
    }

    void onPushClip(const lgx::Box& box) override {
        ImGui::GetWindowDrawList()->PushClipRect(ImVec2(box.left, box.top),
                                                 ImVec2(box.right, box.bottom), true);
    }

    void onPopClip() override { ImGui::GetWindowDrawList()->PopClipRect(); }

    void onPanelCapture(int index) override {
        ImGui::GetWindowDrawList()->AddCallback(&PanelCaptureCallback,
                                                (void*)(intptr_t)index);
        ImGui::GetWindowDrawList()->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    }

    void onPanelPaint(int index) override {
        ImGui::GetWindowDrawList()->AddCallback(&PanelPaintCallback, (void*)(intptr_t)index);
        ImGui::GetWindowDrawList()->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    }

    lgx::PointerProbe onProbe(const lgx::Box& box, const void* owner,
                              bool interactive) override {
        lgx::PointerProbe probe;
        const ImVec2 size(box.width(), box.height());
        if (size.x <= 0.0f || size.y <= 0.0f) return probe;
        ImGui::SetCursorScreenPos(ImVec2(box.left, box.top));
        if (!interactive) {
            ImGui::Dummy(size);
            return probe;
        }
        ImGui::PushID(owner);
        const bool released = ImGui::InvisibleButton("##lgx_probe", size,
                                                     ImGuiButtonFlags_MouseButtonLeft);
        ImGui::PopID();
        probe.held = ImGui::IsItemActive();
        probe.activated = ImGui::IsItemActivated();
        probe.clicked = released;
        return probe;
    }

    void onBlockPointer(const lgx::Box& box) override {
        (void)box;
        ImGui::SetHoveredID(ImHashStr("##lgx_pointer_shield"));
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            ImGui::ClearActiveID();
        }
    }

    void onClearPointerBlock() override {}

private:
    static constexpr int kVertexLimit = 128;

    static void PanelCaptureCallback(const ImDrawList*, const ImDrawCmd* cmd) {
        const int index = (int)(intptr_t)cmd->UserCallbackData;
        const lgx::Box clip = ClipOf(cmd);
        lgx::runPanelCapture(index, clip);
    }

    static void PanelPaintCallback(const ImDrawList*, const ImDrawCmd* cmd) {
        const int index = (int)(intptr_t)cmd->UserCallbackData;
        const lgx::Box clip = ClipOf(cmd);
        lgx::runPanelPaint(index, clip);
    }

    static lgx::Box ClipOf(const ImDrawCmd* cmd) {
        return lgx::Box(cmd->ClipRect.x, cmd->ClipRect.y, cmd->ClipRect.z, cmd->ClipRect.w);
    }
};

static ImGuiCanvasBackend s_Backend;

static lgx::TextSize MeasureGlassText(const char* content, float size) {
    lgx::TextSize span;
    if (content == nullptr) return span;
    const ImVec2 measured = ImGui::GetFont()->CalcTextSizeA(size, 1.0e6f, 0.0f, content);
    span.width = measured.x;
    span.height = measured.y;
    return span;
}

} // namespace

void InstallBackend() { lgx::attachCanvasBackend(&s_Backend); }

bool Startup() {
    lgx::setScale(2.0f);
    // 关键：不抓屏。lgx 默认会 glCaptureRegion 把当前 framebuffer（ImGui 自己画的内容）
    // 截下来做玻璃折射，结果把上一帧文字又糊一遍叠在卡片上，看起来像"两个悬浮窗"，
    // 还会把头像区域截成黑块。真正的背后模糊由 AImGuiBlur 系统底板负责。
    lgx::setBackdropEnabled(true);
    lgx::setTextMeasurer(MeasureGlassText);
    return lgx::startup();
}

void SyncFrameState() {
    ImGuiIO& io = ImGui::GetIO();
    lgx::Surface surface;
    surface.width = io.DisplaySize.x;
    surface.height = io.DisplaySize.y;
    surface.pixelScaleX = io.DisplayFramebufferScale.x > 0.0f ? io.DisplayFramebufferScale.x : 1.0f;
    surface.pixelScaleY = io.DisplayFramebufferScale.y > 0.0f ? io.DisplayFramebufferScale.y : 1.0f;
    lgx::setSurface(surface);

    lgx::PointerState pointer;
    pointer.x = io.MousePos.x;
    pointer.y = io.MousePos.y;
    pointer.down = ImGui::IsMouseDown(ImGuiMouseButton_Left);
    pointer.pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    pointer.released = ImGui::IsMouseReleased(ImGuiMouseButton_Left);
    lgx::setPointer(pointer);
}

void Shutdown() { lgx::shutdown(); }

} // namespace glass_host
