// ============================================================
//  main.cpp  —  程序入口 + 全局状态
//  职责：全局变量定义、初始化、预处理、主循环
//  流程：选择渲染后端 → 创建窗口 → 加载字体 → 主循环渲染
// ============================================================

#include "draw.h"
#include "Android_draw/glasmio_glass.h"
extern void ResetAvatarTexture();
#include "GraphicsManager.h"
#include "font.h"                   // 全局字体加载
#include "native_surface/Blurred.h" // 高斯模糊（g_Blurred 全局单例）
#include "change.h"
#include "glass/GlassBackend.h"   // 液态玻璃组件库运行时
#include "ytbl/GlassUI.h"

// ===================== 全局变量定义 =====================

int  abs_ScreenX = 0, abs_ScreenY = 0;     // 屏幕绝对坐标（短边/长边）
int  native_window_screen_x = 0;            // Native 窗口宽
int  native_window_screen_y = 0;            // Native 窗口高

bool permeate_record     = false;           // 录制穿透：当前是否开启
bool permeate_record_ini = false;           // 录制穿透：是否需要重建窗口

struct Last_ImRect LastCoordinate = {0, 0, 0, 0};  // 录制穿透前窗口位置

std::unique_ptr<AndroidImgui> graphics;     // 图形渲染接口
ANativeWindow *window = nullptr;            // Native 窗口
android::ANativeWindowCreator::DisplayInfo displayInfo;  // 屏幕信息
ImGuiWindow *g_window = nullptr;            // ImGui 窗口指针

static const float FONT_SIZE = 46.0f;       // 全局字号
TextureInfo my_picture = {0};               // 图片纹理（延迟加载）

// ===================== 初始化：字体 & 样式 =====================

void init_My_drawdata() {
    Font_Load(FONT_SIZE);                     // 加载中文字体
    ImGui::GetStyle().ScaleAllSizes(2.0f);    // 全局缩放 2x（适配高DPI）
}

// ===================== 获取屏幕信息 =====================

void screen_config() {
    ::displayInfo = android::ANativeWindowCreator::GetDisplayInfo();
}

// ===================== 每帧预处理 =====================

void drawBegin() {
    // ---------- 防录屏开关 → 动态同步主窗 & 模糊窗 eSkipScreenshot 标志（零销毁零闪烁）----------
    if (::permeate_record_ini) {
        if (::window != nullptr) {
            android::ANativeWindowCreator::ToggleSecureFlag(::window, permeate_record);
        }
        if (g_Blurred) {
            g_Blurred->SetSkipScreenshot(permeate_record);
        }
        permeate_record_ini = false;
    }

    // ---------- 屏幕方向变化 → 重置触摸 & 窗口位置 ----------
    static uint32_t orientation = -1;
    screen_config();
    if (orientation != displayInfo.orientation) {
        orientation = displayInfo.orientation;
        Touch::setOrientation(displayInfo.orientation);

        if (g_window != nullptr) {
            g_window->Pos.x = 100;           // 重置到默认位置
            g_window->Pos.y = 125;
        }
    }
}

// ===================== 程序入口 =====================

int main(int argc, char *argv[]) {
    // ---- 1. 选择渲染后端（OpenGL ES 3.0）----
    // 液态玻璃组件库与 glasmio 透镜渲染器都是 GLES3 shader，统一走 OpenGL 后端
    ::graphics = GraphicsManager::getGraphicsInterface(GraphicsManager::OPENGL);

    // ---- 2. 获取屏幕信息，计算画布尺寸 ----
    ::screen_config();

    int max_dim = (::displayInfo.height > ::displayInfo.width)
                    ? ::displayInfo.height : ::displayInfo.width;

    ::native_window_screen_x = max_dim;      // 画布宽 = 屏幕长边
    ::native_window_screen_y = max_dim;      // 画布高 = 屏幕长边（正方形画布）
    ::abs_ScreenX = max_dim;                 // 绝对坐标 X
    ::abs_ScreenY = (::displayInfo.height < ::displayInfo.width)
                      ? ::displayInfo.height : ::displayInfo.width;

    // ---- 3. 创建悬浮窗 ----
    ::window = android::ANativeWindowCreator::Create(
        "test", native_window_screen_x, native_window_screen_y, permeate_record);

    graphics->Init_Render(::window, native_window_screen_x, native_window_screen_y);

    // ---- 4. 初始化触摸系统 ----
    Touch::Init({(float)::abs_ScreenX, (float)::abs_ScreenY}, false);
    Touch::setOrientation(displayInfo.orientation);

    // ---- 5. 加载字体 & 样式 ----
    ::init_My_drawdata();

    // ---- 5.1 液态玻璃组件库初始化（当前 EGL/GLES3 上下文就绪）----
    glass_host::InstallBackend();
    glass_host::Startup();

    // ---- 6. 主渲染循环 ----
    bool running = true;
    while (running) {
        drawBegin();                      // 预处理（穿透切换、旋转检测）
        lgx::beginFrame(ImGui::GetIO().DeltaTime);  // 液态玻璃库帧开始
        graphics->NewFrame();             // ImGui 新帧
        glass_host::SyncFrameState();     // 喂显示尺寸/指针状态给玻璃库
        Layout_tick_UI(&running);         // 绘制 UI（动画/模糊/触摸都在这里）
        graphics->EndFrame();             // 提交渲染
    }

    // ---- 7. 清理资源 ----
    glasmio::Shutdown();
    ResetAvatarTexture();
    glass_host::Shutdown();
    graphics->Shutdown();
    android::ANativeWindowCreator::Destroy(::window);
    return 0;
}