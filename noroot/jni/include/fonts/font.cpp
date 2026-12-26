// ============================================================
//  fonts/font.cpp  —  全局字体加载实现 (v4.8)
//  使用 ImFontGlyphRangesBuilder 强制包含全部中文 UI 字符 + 高清晰度渲染
// ============================================================

#include "font.h"
#include "字体_glass.h"

static ImFont* g_Font = nullptr;
static ImVector<ImWchar> g_GlyphRanges;

bool Font_Load(float size_pixels)
{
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
        builder.AddText("一三上下不与丝两个中为主久义了二于亮他仪件位低体作使例侧保修停像先光全兰关其内再出击列制前剪功加动化区半单占卡即压原参双发变口只可右同后向含启呈周命和器囊四回图圆在均块域增壳处复外大失头姆始字存安完官定实容宽宿对导射小少就尼局层屏展岛左已帧常幕平序底度开式弹录形影彻径态性总恢悬惯感截所手打折抽拉拖拽持指按挤排搐收改放效散数整文断斯新方无时明映是显景更有未机束条来松板极林果柔标栏样格框森模横橡次欢止正此步死永池波浅测浪浮海消液深清渐渡溢滑滚满滤灵点热物状独率现玻珊理瑚璃生用画界留白的皮相真着矢知矩砂磨示秒积称移程稳窗立竖第筋简箭簧精糊紫累红纯组细结绘绝统续绿缘罗置联背胶能自致航色节苹蓝藏螺行表裁观视角触认让论试调谱败贴起跟边过迎近还远退适选透通速遍道部配重量钮钳锚镜长闭间防阴阵阶阻陀除随隐零雷静非页顶顺顿预题风首驻高默齐"); // AUTO_UI_CJK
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
}

ImFont* Font_Get()
{
    return g_Font;
}
