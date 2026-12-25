// ============================================================
//  fonts/font.cpp  —  全局字体加载实现 (v4.8)
//  使用 ImFontGlyphRangesBuilder 强制包含全部中文 UI 字符 + 高清晰度渲染
// ============================================================

#include "font.h"

// font_data.h 由 native/gen_assets.py 从 assets/fonts/app.ttf 生成（不随仓库分发字体文件）
#if __has_include("font_data.h")
#include "font_data.h"
#define LG_HAS_FONT_DATA 1
#else
#define LG_HAS_FONT_DATA 0
#endif

static ImFont* g_Font = nullptr;
static ImVector<ImWchar> g_GlyphRanges;

bool Font_Load(float size_pixels)
{
#if !LG_HAS_FONT_DATA
    // 没有内嵌字体：不接管字体，直接用 ImGui 自带的默认字体（仅 ASCII 可见）
    (void)size_pixels;
    g_Font = nullptr;
    return false;
#else
    ImGuiIO& io = ImGui::GetIO();
    io.Fonts->Clear();

    if (g_GlyphRanges.empty()) {
        ImFontGlyphRangesBuilder builder;
        builder.AddRanges(io.Fonts->GetGlyphRangesChineseSimplifiedCommon());
        builder.AddText(
            "首页外观调节其他比翼鸟隐藏悬浮窗退出程序参数收起"
            "测试胶囊通知恢复默认设置浅色主题深色玻璃浅色玻璃外观主题高斯模糊"
            "动态模糊录制穿透常驻胶囊显示帧率实时帧率当前帧率液态透镜模糊半径窗口圆角"
            "玻璃浓度这是一条液态玻璃通知已切换至已开启已关闭已恢复默认参数"
            "点击收起展开悬浮窗已就绪海蓝森林绿紫罗兰珊瑚红主题色已更新"
            "帧率囊驻透璃棱镜阻尼动态欢迎使用雷姆导航栏样式侧边竖栏底部横栏"
            "灵动岛大小波浪组件录屏红点提示大小件实屏岛时"
            "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz"
            "：！？。，、（）【】《》—…·×%°:+-./ "
        );
        builder.BuildRanges(&g_GlyphRanges);
    }

    ImFontConfig config;
    config.FontDataOwnedByAtlas = false;
    config.OversampleH = 2;
    config.OversampleV = 1;
    config.PixelSnapH = true;
    config.SizePixels = size_pixels;

    g_Font = io.Fonts->AddFontFromMemoryTTF(
        (void*)font_v,
        font_v_size,
        0.0f,
        &config,
        g_GlyphRanges.Data
    );

    return g_Font != nullptr;
#endif
}

ImFont* Font_Get()
{
    return g_Font;
}
