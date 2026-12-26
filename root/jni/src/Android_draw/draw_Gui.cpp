#include <time.h>
// ============================================================
//  draw_Gui.cpp — v5.6
//  1. 三个下拉框（外观主题/主题配色/导航样式）全部恢复原生 lgx::PopMenu 液态玻璃下拉框，
//     点击触发器保留苹果官方极简风格（纯文字 + > 箭头，无按钮边框）
//  2. 所有开关与按钮默认一排两个（竖向/横向收起参数栏均生效），展开参数栏自动丝滑过渡为一行一个
//  3. 拖动条永远一行一个满宽显示，不放双列
//  4. 所有按钮（含右上角「参数/收起」）跟随窗口圆角调节实时联动
//  5. 彻底修复上下滑动抽搐（先钳制再绘制 + 速度低通滤波 + 边界清零）
//  6. 底部悬浮 lgx::TabStrip 独立窗口增加四周安全留白，消除截断与方框感
//  7. 横屏展开参数栏适度放宽总宽，不挤压中栏；竖屏悬浮窗放大（宽度贴近屏幕不溢出，高度拉大）
//  8. 横向导航栏模式下放大左上角头像
// ============================================================

#include "draw.h"
#include "native_surface/Blurred.h"
#include "Transform3D.h"
#include "menu3d_fbo.h"
#include <android/sensor.h>
extern "C" {
    bool  g_nrBlurActive   = false;
    float g_nrBlurX        = 0.0f;
    float g_nrBlurY        = 0.0f;
    float g_nrBlurW        = 0.0f;
    float g_nrBlurH        = 0.0f;
    float g_nrBlurR        = 0.0f;
    bool  g_nrBlurLight    = false;
    int   g_nrBlurRadius   = 100;
    float g_nrGlassOpacity = 0.0f;
    bool  g_nrMenuVisible  = false;
    float g_nrMenuX        = 0.0f;
    float g_nrMenuY        = 0.0f;
    float g_nrMenuW        = 0.0f;
    float g_nrMenuH        = 0.0f;
    float g_nrIslandX      = 0.0f;
    float g_nrIslandY      = 0.0f;
    float g_nrIslandW      = 160.0f;
    float g_nrIslandH      = 34.0f;
    int   g_nrRecWantState = 0; // 0=none, 1=start, 2=stop
    void  noroot_toggle_menu();
    void  noroot_set_menu_visible(bool v);
    void  noroot_set_rec_state(bool active, float elapsed);
    void  noroot_push_notice(const char* text);
    void  noroot_reset_session_state();
    TextureInfo noroot_load_texture_mem(void* data, int size);
    unsigned int noroot_get_bg_tex(bool blurred);
}

#include "Android_draw/glasmio_glass.h"
#include "Android_touch/TouchHelperA.h"
#include "ytbl/GlassUI.h"
#include "font.h"
#include "picture/avatar.h"
#include "imgui_internal.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <csignal>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <unordered_map>
#include <string>

namespace {

// ===================== 二阶阻尼弹簧 =====================
struct Spring {
    float val = 0.0f;
    float vel = 0.0f;
    bool  init = false;

    void Snap(float v) { val = v; vel = 0.0f; init = true; }

    float Step(float target, float dt, float dampingRatio, float stiffness) {
        if (!init) { val = target; vel = 0.0f; init = true; return val; }
        dt = std::clamp(dt, 0.001f, 0.033f);
        const int sub = 6;
        const float h = dt / (float)sub;
        const float c = 2.0f * dampingRatio * std::sqrt(stiffness);
        for (int i = 0; i < sub; ++i) {
            float force = -stiffness * (val - target) - c * vel;
            vel += force * h;
            val += vel * h;
        }
        if (std::fabs(val - target) < 0.0005f && std::fabs(vel) < 0.003f) {
            val = target;
            vel = 0.0f;
        }
        return val;
    }
};

// ===================== 4 个 Tab 自定义矢量图标 =====================
static void LgxIconHome(lgx::Canvas& c, const lgx::Point& mid, float sz, unsigned int col, void*) {
    float r = sz * 0.44f;
    float lw = std::max(2.0f, r * 0.17f);
    lgx::Point p0(mid.x, mid.y - r * 0.72f);
    lgx::Point p1(mid.x - r * 0.80f, mid.y - r * 0.05f);
    lgx::Point p2(mid.x + r * 0.80f, mid.y - r * 0.05f);
    c.line(p1, p0, col, lw);
    c.line(p0, p2, col, lw);
    c.strokeRect(lgx::Box(mid.x - r * 0.54f, mid.y - r * 0.05f, mid.x + r * 0.54f, mid.y + r * 0.72f), r * 0.12f, lw, col);
}

static void LgxIconSun(lgx::Canvas& c, const lgx::Point& mid, float sz, unsigned int col, void*) {
    float r = sz * 0.44f;
    float lw = std::max(2.0f, r * 0.16f);
    c.fillCircle(mid, r * 0.34f, col, 16);
    for (int i = 0; i < 8; ++i) {
        float a = i * 3.1415926f * 0.25f;
        c.line(lgx::Point(mid.x + cosf(a) * r * 0.52f, mid.y + sinf(a) * r * 0.52f),
               lgx::Point(mid.x + cosf(a) * r * 0.82f, mid.y + sinf(a) * r * 0.82f), col, lw * 0.9f);
    }
}

static void LgxIconSliders(lgx::Canvas& c, const lgx::Point& mid, float sz, unsigned int col, void*) {
    float r = sz * 0.44f;
    float lw = std::max(2.0f, r * 0.15f);
    for (int i = -1; i <= 1; ++i) {
        float y = mid.y + i * r * 0.48f;
        c.line(lgx::Point(mid.x - r * 0.74f, y), lgx::Point(mid.x + r * 0.74f, y), col, lw);
        c.fillCircle(lgx::Point(mid.x + (i == 0 ? r * 0.26f : -r * 0.26f), y), r * 0.17f, col, 12);
    }
}

static void LgxIconGrid(lgx::Canvas& c, const lgx::Point& mid, float sz, unsigned int col, void*) {
    float r = sz * 0.44f;
    float lw = std::max(2.0f, r * 0.15f);
    float s = r * 0.32f, g = r * 0.12f;
    c.strokeRect(lgx::Box(mid.x - g - s * 2, mid.y - g - s * 2, mid.x - g, mid.y - g), 2.5f, lw, col);
    c.strokeRect(lgx::Box(mid.x + g, mid.y - g - s * 2, mid.x + g + s * 2, mid.y - g), 2.5f, lw, col);
    c.strokeRect(lgx::Box(mid.x - g - s * 2, mid.y + g, mid.x - g, mid.y + g + s * 2), 2.5f, lw, col);
    c.strokeRect(lgx::Box(mid.x + g, mid.y + g, mid.x + g + s * 2, mid.y + g + s * 2), 2.5f, lw, col);
}

// ===================== 原生 LiquidGlass-Cpp 组件池 =====================
static lgx::TabStrip s_BottomTabs;
static lgx::PopMenu  s_MenuTheme;
static lgx::PopMenu  s_MenuAccent;
static lgx::PopMenu  s_MenuNav;
static lgx::PopMenu  s_Menu3D;
static lgx::PopMenu  s_Menu3DReset;
static int    s_3DResetMode   = 2;     // 0=关闭, 1=松手即复原, 2=3秒复原
static float  s_3DIdleTimer   = 0.0f;
static int    s_3DMode        = 0;     // 0=关闭, 1=拖拽, 2=陀螺仪
static float  s_3DYaw         = 0.0f;
static float  s_3DPitch       = 0.0f;
static float  s_3DTargetYaw   = 0.0f;
static float  s_3DTargetPitch = 0.0f;
static float  s_3DVelYaw      = 0.0f;
static float  s_3DVelPitch    = 0.0f;
static bool   s_3DDragging    = false;
static ImVec2 s_3DLastMouse(0.0f, 0.0f);
static ui3d::Cam3D s_Cam3D;

static ASensorManager*     s_RootSM = nullptr;
static ASensorEventQueue*  s_RootSQ = nullptr;
static const ASensor*      s_RootSens = nullptr;
static ALooper*            s_RootLooper = nullptr;
static bool                s_RootGyroInit = false;
static bool                s_RootGyroHasBase = false;
static float               s_RootGyroBaseY = 0.0f, s_RootGyroBaseP = 0.0f;
static float               s_RootGyroYaw = 0.0f, s_RootGyroPitch = 0.0f;

static void PollRootGyro() {
    if (!s_RootGyroInit) {
        s_RootGyroInit = true;
        s_RootLooper = ALooper_forThread();
        if (!s_RootLooper) s_RootLooper = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
        s_RootSM = ASensorManager_getInstance();
        if (s_RootSM) {
            // 15 = ASENSOR_TYPE_GAME_ROTATION_VECTOR, 11 = ROTATION_VECTOR, 1 = ACCELEROMETER
            s_RootSens = ASensorManager_getDefaultSensor(s_RootSM, 15);
            if (!s_RootSens) s_RootSens = ASensorManager_getDefaultSensor(s_RootSM, 11);
            if (!s_RootSens) s_RootSens = ASensorManager_getDefaultSensor(s_RootSM, ASENSOR_TYPE_ACCELEROMETER);
            if (s_RootSens && s_RootLooper) {
                s_RootSQ = ASensorManager_createEventQueue(s_RootSM, s_RootLooper, ALOOPER_POLL_CALLBACK, nullptr, nullptr);
                if (s_RootSQ) {
                    ASensorEventQueue_enableSensor(s_RootSQ, s_RootSens);
                    ASensorEventQueue_setEventRate(s_RootSQ, s_RootSens, 10000); // 100 Hz
                }
            }
        }
    }
    if (!s_RootSQ) return;
    ASensorEvent ev[8];
    ssize_t n;
    while ((n = ASensorEventQueue_getEvents(s_RootSQ, ev, 8)) > 0) {
        const ASensorEvent& e = ev[n - 1];
        float rawY = 0.0f, rawP = 0.0f;
        if (e.type == 15 || e.type == 11) {
            float x = e.data[0], y = e.data[1], z = e.data[2];
            float w = sqrtf(std::max(0.0f, 1.0f - (x*x + y*y + z*z)));
            // Fast quaternion -> roll/pitch
            float sinr = 2.0f * (w * x + y * z);
            float cosr = 1.0f - 2.0f * (x * x + y * y);
            rawP = atan2f(sinr, cosr);
            float sinp = 2.0f * (w * y - z * x);
            rawY = (fabsf(sinp) >= 1.0f) ? copysignf(1.570796f, sinp) : asinf(sinp);
        } else if (e.type == ASENSOR_TYPE_ACCELEROMETER) {
            rawY = std::clamp(e.acceleration.x / 9.81f, -1.0f, 1.0f) * 0.55f;
            rawP = std::clamp((e.acceleration.y - 4.5f) / 9.81f, -1.0f, 1.0f) * 0.40f;
        }
        if (!s_RootGyroHasBase) {
            s_RootGyroBaseY = rawY;
            s_RootGyroBaseP = rawP;
            s_RootGyroHasBase = true;
        }
        s_RootGyroYaw   = (rawY - s_RootGyroBaseY) * 1.15f;
        s_RootGyroPitch = (rawP - s_RootGyroBaseP) * 1.05f;
    }
}

static const char* Mode3DName(int m) {
    if (m == 1) return "拖拽";
    if (m == 2) return "陀螺仪";
    return "关闭";
}
static const char* Reset3DName(int m) {
    if (m == 1) return "松手即复原";
    if (m == 2) return "3秒复原";
    return "关闭";
}
static void Apply3DProjectDrawList(ImDrawList* list, int vtxStart, const ImVec2& wp, const ui3d::Cam3D& cam, const ImVec2& scr) {
    if (!list || (fabsf(cam.yaw) <= 0.0008f && fabsf(cam.pitch) <= 0.0008f)) return;
    int vtxCount = list->VtxBuffer.Size;
    if (vtxStart < 0) vtxStart = 0;
    for (int i = vtxStart; i < vtxCount; ++i) {
        ImVec2& p = list->VtxBuffer.Data[i].pos;
        p = cam.Project(p.x - wp.x, p.y - wp.y, 0.0f);
    }
    // Expand clip rects to full screen so tilted 3D corners are never sliced off
    for (int c = 0; c < list->CmdBuffer.Size; ++c) {
        ImDrawCmd& cmd = list->CmdBuffer.Data[c];
        if (cmd.UserCallback == nullptr) {
            cmd.ClipRect = ImVec4(0.0f, 0.0f, scr.x, scr.y);
        }
    }
}
static bool          s_MenusInit = false;

static std::unordered_map<std::string, lgx::Toggle>     s_LgxToggles;
static std::unordered_map<std::string, lgx::Slider>     s_LgxSliders;
static std::unordered_map<std::string, lgx::PillButton> s_LgxButtons;

static bool s_LgxThemeSynced = false;
static bool s_LgxLastLight   = false;

// ===================== 全局状态 =====================
static bool   s_Light           = false;
static int    s_AccentIdx       = 0;       // 0海蓝 1森林绿 2紫罗兰 3珊瑚红
static int    s_TabLayout       = 0;       // 0侧边竖栏  1底部横栏(真实 lgx::TabStrip)
static bool   s_BlurEnabled     = true;
static int    s_BgMode          = 0;   // 0=模糊背景, 1=原图背景, 2=柔和磨砂
static bool   s_DynamicBlur     = true;
static int    s_BlurRadius      = 100;
static float  s_WinCornerDp     = 40.0f;
static float  s_GlassOpacity    = 0.0f;
static bool   s_IslandAlways    = true;
static bool   s_IslandWave      = true;
static bool   s_IslandRecDot    = true;
static float  s_IslandScale     = 1.45f;   // 0.70 ~ 1.45
static bool   s_ShowFps         = true;
static bool   s_WinVisible      = false;

static float  s_IntroTime       = 0.0f;
static double s_IntroStartWall  = 0.0;
static double s_WaveStartWall   = 0.0;
static double GetMonotonicSec() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
static bool   s_IntroAutoOpen   = true;
static int    s_WarmupFrames    = 0;
static bool   s_PrevDrawWin     = false;

static Spring s_OpenSpring;
static Spring s_TabPosSpring;
static Spring s_TabPressSpring;
static Spring s_TabLayoutSpring;
static Spring s_PageAnimSpring;
static Spring s_RightRailSpring;
static Spring s_TwoColSpring;              // 0=单列, 1=双列
static Spring s_ChevronSpring;
static Spring s_NoticeSpring;
static Spring s_IslandWidthSpring;
static Spring s_IslandInteractSpring;

static constexpr int kTabCount  = 4; // 后续新增 tab 同步改此处、kTabNames 和 DrawTabIconImGui
static int    s_ActiveTab       = 0;
static bool   s_TabDragging     = false;
static bool   s_TabScrubMoved   = false;
static bool   s_TabStartedOnInd = false;
static float  s_TabPressStartY  = 0.0f;
static float  s_TabDragY        = 0.0f;
static float  s_TabLastIndY     = 0.0f;
static float  s_TabIndVel       = 0.0f;

// 竖向导航栏独立惯性滚动
static float  s_LeftTabScrollY       = 0.0f;
static float  s_LeftTabScrollVel     = 0.0f;
static bool   s_LeftTabScrolling     = false;
static bool   s_LeftTabScrollMoved   = false;
static float  s_LeftTabScrollStartMY = 0.0f;
static float  s_LeftTabScrollStartV  = 0.0f;
static float  s_LeftTabLastMY        = 0.0f;
static bool   s_RightExpanded   = false;   // 默认收起，一上来就呈现精致双列！
static float  s_DpScale         = 2.60f;
static float  s_Time            = 0.0f;
static float  s_IslandCX        = 0.0f;
static float  s_IslandCY        = 0.0f;
static float  s_IslandCurW      = 160.0f;
static float  s_IslandCurH      = 34.0f;
static float  s_MotionSpeed     = 0.0f;

// 顺滑无抽搐惯性滚动
static float  s_ScrollY[4]         = {0, 0, 0, 0};
static float  s_MaxScroll[4]       = {0, 0, 0, 0};
static float  s_ScrollVel          = 0.0f;
static bool   s_ScrollActive       = false;
static bool   s_ScrollIsDragging   = false;
static bool   s_ScrollBlockedTouch = false;
static float  s_ScrollStartY       = 0.0f;
static float  s_ScrollStartYVal    = 0.0f;
static float  s_ScrollLastY        = 0.0f;
static bool   s_AnyControlHitFrame = false;
static bool   s_AnySliderDragging  = false;

static char   s_NoticeText[96]  = "";
static float  s_NoticeTimer     = 0.0f;
static bool   s_NoticeHasBar    = false;
static float  s_NoticeBarFrac   = 0.0f;
static bool   s_SliderDraggingNow = false;

static TextureInfo s_AvatarTex = {0};
static bool s_AvatarTried = false;

// ===================== 内置 Root 录屏（/system/bin/screenrecord）=====================
static bool  s_RecActive    = false;
static bool  s_RecStopping  = false;
static pid_t s_RecPid       = -1;
static float s_RecElapsed   = 0.0f;
static char  s_RecPath[256] = "";
static char  s_RecFile[96]  = "";

static void PushNotice(const char* text, float duration = 1.8f);

static void StartScreenRecord() {
#ifdef NOROOT_BUILD
    g_nrRecWantState = 1;
    PushNotice("正在启动录屏...");
    return;
#endif
    if (s_RecActive || s_RecPid > 0) return;
    mkdir("/sdcard/Movies", 0777);
    mkdir("/sdcard/Movies/ScreenRec", 0777);

    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    localtime_r(&now, &tmBuf);
    std::snprintf(s_RecFile, sizeof(s_RecFile),
                  "AKUN_%04d%02d%02d_%02d%02d%02d.mp4",
                  tmBuf.tm_year + 1900, tmBuf.tm_mon + 1, tmBuf.tm_mday,
                  tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    std::snprintf(s_RecPath, sizeof(s_RecPath),
                  "/sdcard/Movies/ScreenRec/%s", s_RecFile);

    pid_t pid = fork();
    if (pid == 0) {
        int devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > 2) close(devnull);
        }
        execl("/system/bin/screenrecord", "screenrecord",
              "--bit-rate", "8000000", s_RecPath, (char*)nullptr);
        _exit(127);
    } else if (pid > 0) {
        s_RecPid      = pid;
        s_RecActive   = true;
        s_RecStopping = false;
        s_RecElapsed  = 0.0f;
        PushNotice("开始录屏...");
    } else {
        PushNotice("录屏启动失败");
    }
}

static void StopScreenRecord(bool syncWait = false) {
#ifdef NOROOT_BUILD
    (void)syncWait;
    g_nrRecWantState = 2;
    PushNotice("正在保存录屏...");
    return;
#endif
    if (s_RecPid <= 0) {
        s_RecActive = false;
        s_RecStopping = false;
        return;
    }
    kill(s_RecPid, SIGINT);
    s_RecStopping = true;
    if (syncWait) {
        int status = 0;
        for (int i = 0; i < 30; ++i) {
            if (waitpid(s_RecPid, &status, WNOHANG) == s_RecPid) break;
            usleep(50000);
        }
        s_RecPid = -1;
        s_RecActive = false;
        s_RecStopping = false;
    } else {
        PushNotice("正在保存录屏...");
    }
}

static void UpdateScreenRecord(float dt) {
    if (s_RecPid <= 0) return;
    if (s_RecActive && !s_RecStopping) {
        s_RecElapsed += dt;
    }
    int status = 0;
    pid_t r = waitpid(s_RecPid, &status, WNOHANG);
    if (r == s_RecPid) {
        bool wasStop = s_RecStopping;
        s_RecPid = -1;
        s_RecActive = false;
        s_RecStopping = false;
        if (wasStop || WIFEXITED(status)) {
            char msg[128];
            std::snprintf(msg, sizeof(msg), "已存: Movies/ScreenRec");
            PushNotice(msg);
        } else {
            PushNotice("录屏已结束");
        }
    }
}

// ===================== 配置持久化（退出重启自动恢复外观配置）=====================
static bool  s_CfgLoaded = false;
static bool  s_CfgDirty  = false;
static float s_CfgSaveTimer = 0.0f;

static const char* GetCfgPath() {
#ifdef NOROOT_BUILD
    return "/data/data/com.yuanbao.imguitpl.noroot/files/akun_cfg.ini";
#else
    return "/data/local/tmp/lg_tpl_cfg.ini";
#endif
}

static void SaveConfigNow() {
    FILE* f = std::fopen(GetCfgPath(), "w");
    if (!f) f = std::fopen("lg_tpl_cfg.ini", "w");
    if (!f) return;
    std::fprintf(f,
        "light=%d\naccent=%d\ntab_layout=%d\nblur=%d\ndyn_blur=%d\n"
        "blur_radius=%d\ncorner=%d\nopacity=%d\nisland_always=%d\n"
        "island_wave=%d\nisland_recdot=%d\nisland_scale=%d\nshow_fps=%d\n"
        "right_expanded=%d\npermeate=%d\n",
        s_Light ? 1 : 0, s_AccentIdx, s_TabLayout,
        s_BlurEnabled ? 1 : 0, s_DynamicBlur ? 1 : 0,
        s_BlurRadius, (int)std::lround(s_WinCornerDp), (int)std::lround(s_GlassOpacity * 100.0f),
        s_IslandAlways ? 1 : 0, s_IslandWave ? 1 : 0, s_IslandRecDot ? 1 : 0,
        (int)std::lround(s_IslandScale * 100.0f), s_ShowFps ? 1 : 0,
        s_RightExpanded ? 1 : 0, permeate_record ? 1 : 0);
    std::fclose(f);
    s_CfgDirty = false;
}

static void MarkCfgDirty() {
    s_CfgDirty = true;
    s_CfgSaveTimer = 0.35f;
}

static void LoadConfigOnce() {
    if (s_CfgLoaded) return;
    s_CfgLoaded = true;
    FILE* f = std::fopen(GetCfgPath(), "r");
    if (!f) f = std::fopen("lg_tpl_cfg.ini", "r");
    if (!f) return;
    char line[128];
    while (std::fgets(line, sizeof(line), f)) {
        char key[64]; int v = 0;
        if (std::sscanf(line, "%63[^=]=%d", key, &v) != 2) continue;
        std::string k(key);
        if (k == "light") s_Light = (v != 0);
        else if (k == "accent") s_AccentIdx = std::clamp(v, 0, 3);
        else if (k == "tab_layout") s_TabLayout = std::clamp(v, 0, 1);
        else if (k == "blur") { /* Root always defaults to live blur on startup */ }
        else if (k == "mode3d") s_3DMode = std::clamp(v, 0, 2);
        else if (k == "reset3d") s_3DResetMode = std::clamp(v, 0, 2);
        else if (k == "dyn_blur") s_DynamicBlur = (v != 0);
        else if (k == "blur_radius") s_BlurRadius = std::clamp(v, 20, 240);
        else if (k == "corner") s_WinCornerDp = (float)std::clamp(v, 10, 40);
        else if (k == "opacity") s_GlassOpacity = 0.0f;
        else if (k == "island_always") s_IslandAlways = (v != 0);
        else if (k == "island_wave") s_IslandWave = (v != 0);
        else if (k == "island_recdot") s_IslandRecDot = (v != 0);
        else if (k == "island_scale") s_IslandScale = std::clamp(v, 70, 145) * 0.01f;
        else if (k == "show_fps") s_ShowFps = (v != 0);
        else if (k == "right_expanded") s_RightExpanded = (v != 0);
        else if (k == "permeate") {
            permeate_record = (v != 0);
            permeate_record_ini = true;
        }
    }
    std::fclose(f);
}

static inline float SnapStep(float v, float step, float minV, float maxV) {
    float s = std::round(v / step) * step;
    return std::clamp(s, minV, maxV);
}

static inline float Dp(float v) { return v * s_DpScale; }
static inline float Clamp01(float v) { return std::clamp(v, 0.0f, 1.0f); }
static inline float Smooth01(float t) { t = Clamp01(t); return t * t * (3.0f - 2.0f * t); }
static inline float Lerp(float a, float b, float t) { return a + (b - a) * t; }
static inline float CardRadius(float sc, float ratio = 0.56f) {
    return std::clamp(Dp(s_WinCornerDp * ratio) * sc, Dp(4.0f) * sc, Dp(24.0f) * sc);
}
static inline float BtnCornerDp() {
    return std::clamp(s_WinCornerDp * 0.45f, 5.0f, 18.0f);
}
static inline bool AnyMenuOpen() {
    return s_MenuTheme.isOpen() || s_MenuAccent.isOpen() || s_MenuNav.isOpen() || s_Menu3D.isOpen() || s_Menu3DReset.isOpen();
}

static void PushNotice(const char* text, float duration) {
    std::snprintf(s_NoticeText, sizeof(s_NoticeText), "%s", text);
    s_NoticeTimer  = duration;
    s_NoticeHasBar = false;
}

static void PushSliderNotice(const char* label, const char* valueText, float frac) {
    std::snprintf(s_NoticeText, sizeof(s_NoticeText), "%s %s", label, valueText);
    s_NoticeTimer       = 0.72f;
    s_NoticeHasBar      = true;
    s_NoticeBarFrac     = Clamp01(frac);
    s_SliderDraggingNow = true;
}

static void SyncLgxTheme(bool animate) {
    lgx::GlassColors colors;
    if (s_Light) {
        colors.primary   = lgx::Rgba(0.96f, 0.97f, 0.99f, 1.0f);
        colors.secondary = lgx::Rgba(0.88f, 0.90f, 0.95f, 1.0f);
    } else {
        colors.primary   = lgx::Rgba(0.08f, 0.09f, 0.12f, 1.0f);
        colors.secondary = lgx::Rgba(0.13f, 0.15f, 0.20f, 1.0f);
    }
    lgx::setGlassColors(colors, animate);
    s_LgxThemeSynced = true;
    s_LgxLastLight   = s_Light;
}

static const char* AccentName(int idx) {
    static const char* kNames[4] = {"海蓝", "森林绿", "紫罗兰", "珊瑚红"};
    return kNames[std::clamp(idx, 0, 3)];
}

static ImVec4 AccentColorFor(int idx) {
    switch (idx) {
        case 1:  return ImVec4(0.204f, 0.780f, 0.349f, 1.0f);
        case 2:  return ImVec4(0.686f, 0.322f, 0.871f, 1.0f);
        case 3:  return ImVec4(1.000f, 0.271f, 0.227f, 1.0f);
        default: return ImVec4(0.000f, 0.478f, 1.000f, 1.0f);
    }
}

static ImVec4 AccentColor() { return AccentColorFor(s_AccentIdx); }

static unsigned int AccentArgb() {
    ImVec4 c = AccentColor();
    return 0xFF000000u
         | ((unsigned int)(Clamp01(c.x) * 255.0f) << 16)
         | ((unsigned int)(Clamp01(c.y) * 255.0f) << 8)
         | ((unsigned int)(Clamp01(c.z) * 255.0f));
}

struct Theme {
    ImVec4 content, secondary, accent, danger, green;
    ImVec4 winTint, railTint, cardTint;
    ImVec4 islandBg, islandText;
};

static Theme GetTheme() {
    ImVec4 acc = AccentColor();
    if (s_Light) {
        return {
            ImVec4(0.05f, 0.06f, 0.09f, 0.98f),
            ImVec4(0.24f, 0.27f, 0.34f, 0.94f),
            acc,
            ImVec4(1.00f, 0.200f, 0.160f, 1.00f),
            ImVec4(0.160f, 0.760f, 0.320f, 1.00f),
            ImVec4(0.95f, 0.96f, 0.99f, std::clamp((s_GlassOpacity - 0.08f) * 0.42f, 0.00f, 0.35f)),
            ImVec4(0.96f, 0.97f, 0.99f, std::clamp(0.04f + s_GlassOpacity * 0.78f, 0.05f, 0.68f)),
            ImVec4(0.98f, 0.98f, 1.00f, std::clamp(0.08f + s_GlassOpacity * 0.82f, 0.10f, 0.76f)),
            ImVec4(0.06f, 0.07f, 0.09f, 0.92f),
            ImVec4(0.98f, 0.985f, 1.00f, 1.00f),
        };
    } else {
        return {
            ImVec4(0.96f, 0.97f, 0.99f, 0.97f),
            ImVec4(0.72f, 0.75f, 0.82f, 0.88f),
            acc,
            ImVec4(1.00f, 0.27f, 0.23f, 1.00f),
            ImVec4(0.19f, 0.82f, 0.35f, 1.00f),
            ImVec4(0.05f, 0.06f, 0.09f, std::clamp((s_GlassOpacity - 0.08f) * 0.48f, 0.00f, 0.40f)),
            ImVec4(0.07f, 0.08f, 0.12f, std::clamp(0.05f + s_GlassOpacity * 0.82f, 0.06f, 0.74f)),
            ImVec4(0.09f, 0.11f, 0.16f, std::clamp(0.08f + s_GlassOpacity * 0.88f, 0.10f, 0.82f)),
            ImVec4(0.04f, 0.043f, 0.055f, 1.00f),
            ImVec4(0.98f, 0.985f, 1.00f, 1.00f),
        };
    }
}

static inline ImU32 U32(const ImVec4& c, float alphaMul = 1.0f) {
    ImVec4 t = c;
    t.w = Clamp01(t.w * alphaMul);
    return ImGui::GetColorU32(t);
}

static void EnsureAvatar() {
    if (s_AvatarTried && s_AvatarTex.DS != 0) return;
    s_AvatarTried = true;
#ifdef NOROOT_BUILD
    s_AvatarTex = noroot_load_texture_mem(
        const_cast<unsigned char*>(avatar_png),
        static_cast<int>(sizeof(avatar_png))
    );
#else
    if (graphics) {
        s_AvatarTex = graphics->LoadTextureFromMemory(
            const_cast<unsigned char*>(avatar_png),
            static_cast<int>(sizeof(avatar_png))
        );
    }
#endif
}

static void EnsureMenus() {
    if (s_MenusInit) return;
    s_MenusInit = true;
    s_MenuTheme.setOpen(false, false);
    s_MenuAccent.setOpen(false, false);
    s_MenuNav.setOpen(false, false);
    s_Menu3D.setOpen(false, false);
    s_Menu3DReset.setOpen(false, false);
}

static void AddTextCentered(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, const char* text, float fontSize) {
    ImFont* f = ImGui::GetFont();
    ImVec2 ts = f->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
    dl->AddText(f, fontSize, ImVec2(a.x + (b.x - a.x - ts.x) * 0.5f, a.y + (b.y - a.y - ts.y) * 0.5f), col, text);
}

static void DrawTabIconImGui(ImDrawList* dl, int idx, ImVec2 c, float r, ImU32 col) {
    float lw = std::max(2.2f, r * 0.14f);
    switch (idx) {
        case 0: {
            ImVec2 p0(c.x, c.y - r * 0.72f), p1(c.x - r * 0.76f, c.y - r * 0.06f), p2(c.x + r * 0.76f, c.y - r * 0.06f);
            dl->AddLine(p1, p0, col, lw);
            dl->AddLine(p0, p2, col, lw);
            dl->AddRect(ImVec2(c.x - r * 0.52f, c.y - r * 0.06f), ImVec2(c.x + r * 0.52f, c.y + r * 0.70f), col, r * 0.12f, 0, lw);
            break;
        }
        case 1: {
            dl->AddCircleFilled(c, r * 0.32f, col, 16);
            for (int i = 0; i < 8; ++i) {
                float a = i * 3.1415926f * 0.25f;
                dl->AddLine(ImVec2(c.x + cosf(a) * r * 0.52f, c.y + sinf(a) * r * 0.52f),
                            ImVec2(c.x + cosf(a) * r * 0.80f, c.y + sinf(a) * r * 0.80f), col, lw * 0.9f);
            }
            break;
        }
        case 2: {
            for (int i = -1; i <= 1; ++i) {
                float y = c.y + i * r * 0.46f;
                dl->AddLine(ImVec2(c.x - r * 0.68f, y), ImVec2(c.x + r * 0.68f, y), col, lw * 0.9f);
                dl->AddCircleFilled(ImVec2(c.x + (i == 0 ? r * 0.24f : -r * 0.24f), y), r * 0.16f, col);
            }
            break;
        }
        case 3: default: {
            float s = r * 0.30f, g = r * 0.12f;
            dl->AddRect(ImVec2(c.x - g - s * 2, c.y - g - s * 2), ImVec2(c.x - g, c.y - g), col, 2.5f, 0, lw);
            dl->AddRect(ImVec2(c.x + g, c.y - g - s * 2), ImVec2(c.x + g + s * 2, c.y - g), col, 2.5f, 0, lw);
            dl->AddRect(ImVec2(c.x - g - s * 2, c.y + g), ImVec2(c.x - g, c.y + g + s * 2), col, 2.5f, 0, lw);
            dl->AddRect(ImVec2(c.x + g, c.y + g), ImVec2(c.x + g + s * 2, c.y + g + s * 2), col, 2.5f, 0, lw);
            break;
        }
    }
}

static void DrawChevron(ImDrawList* dl, ImVec2 c, float r, float angleRad, ImU32 col, float lw) {
    float ca = cosf(angleRad), sa = sinf(angleRad);
    auto rot = [&](float x, float y) { return ImVec2(c.x + x * ca - y * sa, c.y + x * sa + y * ca); };
    dl->AddLine(rot(-r * 0.45f, -r * 0.85f), rot(r * 0.45f, 0.0f), col, lw);
    dl->AddLine(rot(r * 0.45f, 0.0f), rot(-r * 0.45f, r * 0.85f), col, lw);
}

extern "C" void root_draw_bg_callback(const ImDrawList*, const ImDrawCmd*);
extern "C" void root_update_bg_rect(float x, float y, float w, float h, float r, bool blurOn, int blurRadius, bool isLight, int bgMode);
extern "C" void root_update_bg_3d(float yaw, float pitch, float dist, float focal);

static float s_BgSelAnim[3] = { 1.0f, 0.0f, 0.0f };
static void DrawBgModePicker(ImVec2 a, float width, float height, const Theme& th, float winAlpha) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float gap = Dp(8.0f);
    float cw = (width - gap * 2.0f) / 3.0f;
    float r = Dp(10.0f);
    const char* labels[3] = { "实时模糊", "原图背景", "模糊背景" };
    unsigned int sharpTex = noroot_get_bg_tex(false);
    unsigned int blurTex  = noroot_get_bg_tex(true);
    bool isLand = (ImGui::GetIO().DisplaySize.x > ImGui::GetIO().DisplaySize.y);
    float srcAspect = isLand ? (1200.0f / 760.0f) : (960.0f / 920.0f);
    float dstAspect = cw / std::max(height, 1.0f);
    float u0 = 0.0f, v0 = 0.0f, du = 1.0f, dv = 1.0f;
    if (srcAspect > dstAspect) {
        du = dstAspect / srcAspect;
        u0 = (1.0f - du) * 0.5f;
    } else {
        dv = srcAspect / dstAspect;
        v0 = std::clamp((1.0f - dv) * 0.34f, 0.0f, 1.0f - dv);
    }
    ImVec2 uvA(u0, v0), uvB(u0 + du, v0 + dv);
    float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
    for (int i = 0; i < 3; ++i) {
        ImVec2 ca(a.x + i * (cw + gap), a.y);
        ImVec2 cb(ca.x + cw, ca.y + height);
        bool active = (s_BgMode == i);
        float target = active ? 1.0f : 0.0f;
        s_BgSelAnim[i] += (target - s_BgSelAnim[i]) * std::min(1.0f, dt * 14.0f);
        float selT = s_BgSelAnim[i];
        if (i == 0) {
            dl->AddRectFilled(ca, cb, IM_COL32(34, 42, 62, (int)(225 * winAlpha)), r);
            dl->AddRectFilled(ImVec2(ca.x + Dp(8), ca.y + Dp(10)), ImVec2(cb.x - Dp(22), ca.y + Dp(15)),
                              IM_COL32(255, 255, 255, (int)(135 * winAlpha)), Dp(2.5f));
            dl->AddRectFilled(ImVec2(ca.x + Dp(8), ca.y + Dp(20)), ImVec2(cb.x - Dp(34), ca.y + Dp(25)),
                              IM_COL32(255, 255, 255, (int)(90 * winAlpha)), Dp(2.5f));
            dl->AddCircleFilled(ImVec2(cb.x - Dp(12), ca.y + Dp(14)), Dp(5.0f),
                                IM_COL32(10, 132, 255, (int)(210 * winAlpha)));
        } else if (i == 1 && sharpTex != 0) {
            dl->AddImageRounded((ImTextureID)(uintptr_t)sharpTex, ca, cb, uvA, uvB,
                                IM_COL32(255, 255, 255, (int)(255 * winAlpha)), r);
        } else if (i == 2 && blurTex != 0) {
            dl->AddImageRounded((ImTextureID)(uintptr_t)blurTex, ca, cb, uvA, uvB,
                                IM_COL32(255, 255, 255, (int)(255 * winAlpha)), r);
        } else {
            dl->AddRectFilled(ca, cb, U32(th.cardTint, winAlpha), r);
        }
        float labelH = Dp(17.0f);
        dl->AddRectFilled(ImVec2(ca.x, cb.y - labelH), cb, IM_COL32(0, 0, 0, (int)(135 * winAlpha)), r, ImDrawFlags_RoundCornersBottom);
        AddTextCentered(dl, ImVec2(ca.x, cb.y - labelH), cb,
                        IM_COL32(255, 255, 255, (int)(245 * winAlpha)), labels[i], Dp(10.0f));
        if (selT > 0.02f) {
            dl->AddRect(ca, cb, U32(th.accent, winAlpha * selT), r, 0, Dp(2.6f));
        } else {
            dl->AddRect(ca, cb, IM_COL32(255, 255, 255, (int)(75 * winAlpha)), r, 0, Dp(1.0f));
        }
        ImGui::SetCursorScreenPos(ca);
        char bid[32];
        std::snprintf(bid, sizeof(bid), "##bg_mode_%d", i);
        if (ImGui::InvisibleButton(bid, ImVec2(cw, height)) && !AnyMenuOpen()) {
            s_BgMode = i;
            if (i == 0) {
                s_BlurEnabled = true;
                PushNotice("背景:实时手机模糊");
            } else if (i == 1) {
                s_BlurEnabled = false;
                PushNotice("背景:原图背景");
            } else {
                s_BlurEnabled = true;
                if (s_BlurRadius < 60) s_BlurRadius = 110;
                PushNotice("背景:模糊背景");
            }
            MarkCfgDirty();
        }
    }
}

static void DrawLgxCard(ImVec2 a, ImVec2 b, float radius, const Theme& th) {
    lgx::PanelStyle st;
    st.corners = lgx::Corners::rounded(radius);
    st.optics.colorBoost   = true;
    st.optics.blurPx       = lgx::px(0.0f);
    st.optics.lensHeightPx = lgx::px(7.5f);
    st.optics.lensAmountPx = lgx::px(18.0f);
    st.optics.depthAmount  = 0.45f;
    st.optics.spectral     = 0.30f;
    st.surface             = lgx::Rgba(0.0f, 0.0f, 0.0f, 0.0f);
    st.surfaceMode         = lgx::SurfaceMode::None;
    st.edgeOn              = true;
    st.edge                = lgx::EdgeLight::gradient();
    st.edge.widthDp        = 1.05f;
    st.edge.softnessDp     = 0.6f;
    st.edge.alpha          = s_Light ? 0.48f : 0.34f;
    st.shadowOn            = false;
    lgx::drawPanel(st, lgx::Box(a.x, a.y, b.x, b.y));
    ImGui::GetWindowDrawList()->AddRectFilled(a, b, U32(th.cardTint, 1.0f), radius);
}

static void DrawLgxRailPanel(ImVec2 a, ImVec2 b, float radius, float alpha, const Theme& th) {
    if (alpha <= 0.02f || b.x <= a.x + 2.0f || b.y <= a.y + 2.0f) return;
    lgx::PanelStyle st;
    st.corners = lgx::Corners::rounded(radius);
    st.optics.colorBoost   = true;
    st.optics.blurPx       = lgx::px(0.0f);
    st.optics.lensHeightPx = lgx::px(8.5f);
    st.optics.lensAmountPx = lgx::px(20.0f);
    st.optics.depthAmount  = 0.44f;
    st.optics.spectral     = 0.28f;
    st.surface             = lgx::Rgba(0.0f, 0.0f, 0.0f, 0.0f);
    st.surfaceMode         = lgx::SurfaceMode::None;
    st.edgeOn              = true;
    st.edge                = lgx::EdgeLight::gradient();
    st.edge.widthDp        = 1.15f;
    st.edge.softnessDp     = 0.6f;
    st.edge.alpha          = (s_Light ? 0.44f : 0.32f) * alpha;
    st.shadowOn            = false;
    lgx::drawPanel(st, lgx::Box(a.x, a.y, b.x, b.y));
    ImGui::GetWindowDrawList()->AddRectFilled(a, b, U32(th.railTint, alpha), radius);
}

static bool DrawLgxSwitchCard(const char* id, const char* label, bool* value,
                              ImVec2 a, ImVec2 b, const Theme& th, float winAlpha, float cardR, bool allowHit) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    DrawLgxCard(a, b, cardR, th);

    float h = b.y - a.y;
    float fs = Dp(12.2f);
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    dl->AddText(ImGui::GetFont(), fs,
                ImVec2(a.x + Dp(11.0f), a.y + (h - ts.y) * 0.5f),
                U32(th.content, winAlpha), label);

    lgx::Toggle& tg = s_LgxToggles[id];
    bool curVal = value ? *value : false;
    if (!tg.busy() && tg.on != curVal) tg.setOn(curVal, true);
    tg.accentColor = 0xFF30D158u;

    float thh = std::clamp(h * 0.66f, Dp(20.0f), Dp(26.0f));
    float tw  = thh * 1.88f;
    ImVec2 ta(b.x - Dp(8.0f) - tw, a.y + (h - thh) * 0.5f);
    ImVec2 mpT = ImGui::GetIO().MousePos;
    bool overToggle = (mpT.x >= ta.x - Dp(6.0f) && mpT.x <= ta.x + tw + Dp(6.0f) &&
                       mpT.y >= ta.y - Dp(6.0f) && mpT.y <= ta.y + thh + Dp(6.0f));
    if (overToggle || tg.busy()) s_AnyControlHitFrame = true;

    bool changed = tg.draw(lgx::Box(ta.x, ta.y, ta.x + tw, ta.y + thh));
    if (changed && value && !AnyMenuOpen()) {
        *value = tg.on;
        char msg[96];
        std::snprintf(msg, sizeof(msg), "%s:%s", label, *value ? "已开启" : "已关闭");
        PushNotice(msg);
        MarkCfgDirty();
        return true;
    }
    return false;
}

static void DrawLgxSlider(const char* id, const char* title, const char* valueText,
                          float* val, float minV, float maxV, float step,
                          ImVec2 a, float width, const Theme& th, float winAlpha) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    float fs = Dp(11.8f);
    dl->AddText(ImGui::GetFont(), fs, a, U32(th.content, winAlpha), title);
    ImVec2 vs = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, valueText);
    dl->AddText(ImGui::GetFont(), fs, ImVec2(a.x + width - vs.x, a.y), U32(th.accent, winAlpha), valueText);

    lgx::Slider& sl = s_LgxSliders[id];
    sl.accentColor = AccentArgb();
    sl.setRange(minV, maxV);
    if (!sl.busy() && std::fabs(sl.value - *val) > (maxV - minV) * 0.005f) {
        sl.value = std::clamp(*val, minV, maxV);
    }

    float trackTop = a.y + Dp(17.5f);
    float trackH   = Dp(20.0f);
    ImVec2 mpS = ImGui::GetIO().MousePos;
    if (mpS.x >= a.x - Dp(6.0f) && mpS.x <= a.x + width + Dp(6.0f) &&
        mpS.y >= trackTop - Dp(8.0f) && mpS.y <= trackTop + trackH + Dp(8.0f)) {
        s_AnyControlHitFrame = true;
    }
    bool changed = sl.draw(lgx::Box(a.x, trackTop, a.x + width, trackTop + trackH));
    if (sl.busy()) s_AnySliderDragging = true;
    if (changed) {
        *val = SnapStep(sl.value, step, minV, maxV);
        float frac = Clamp01((*val - minV) / (maxV - minV));
        PushSliderNotice(title, valueText, frac);
        MarkCfgDirty();
    }
}

static bool DrawLgxButton(const char* id, const char* label, ImVec2 a, ImVec2 b,
                          const Theme& th, bool danger = false, bool activeTint = false, bool allowDuringScroll = false) {
    lgx::PillButton& btn = s_LgxButtons[id];
    btn.label = label;
    btn.textSizeSp = 17.5f;
    btn.interactive = !AnyMenuOpen() && (allowDuringScroll || !s_ScrollIsDragging);
    btn.shadowOn = false;
    btn.cornerRadiusDp = -1.0f;
    btn.tinted = false;
    if (danger) {
        btn.surfaced = true;
        btn.surface = lgx::Rgba(1.0f, 0.231f, 0.188f, 0.90f);
        btn.textColor = 0xFFFFFFFFu;
    } else if (activeTint) {
        ImVec4 ac = AccentColor();
        btn.surfaced = true;
        btn.surface = lgx::Rgba(ac.x, ac.y, ac.z, 0.90f);
        btn.textColor = 0xFFFFFFFFu;
    } else {
        btn.surfaced = false;
        btn.textColor = s_Light ? 0xE812141Au : 0xF5FFFFFFu;
    }
    return btn.draw(lgx::Box(a.x, a.y, b.x, b.y));
}

// ===================== 原生 lgx::PopMenu 行（苹果极简触发器 + 真液态玻璃下拉框）=====================
static void DrawNativeMenuRow(lgx::PopMenu& menu, const char* label, const char* valueText,
                              bool showDot, ImVec4 dotCol,
                              ImVec2 a, ImVec2 b, const Theme& th, float winAlpha, float cardR) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    DrawLgxCard(a, b, cardR, th);

    float h = b.y - a.y;
    float fs = Dp(12.6f);
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, label);
    dl->AddText(ImGui::GetFont(), fs,
                ImVec2(a.x + Dp(12.0f), a.y + (h - ts.y) * 0.5f),
                U32(th.content, winAlpha), label);

    bool isOpen = menu.isOpen();
    float chevX = b.x - Dp(14.0f);
    DrawChevron(dl, ImVec2(chevX, a.y + h * 0.5f), Dp(4.4f),
                isOpen ? 1.5708f : 0.0f, U32(s_Light ? AccentColor() : ImVec4(1.0f, 1.0f, 1.0f, 0.85f), winAlpha), 2.1f);

    ImVec2 vs = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, valueText);
    float valRight = chevX - Dp(10.0f);
    ImVec4 valCol = s_Light ? AccentColor() : ImVec4(1.0f, 1.0f, 1.0f, 0.96f);
    dl->AddText(ImGui::GetFont(), fs,
                ImVec2(valRight - vs.x, a.y + (h - vs.y) * 0.5f),
                U32(valCol, winAlpha), valueText);

    if (showDot) {
        dl->AddCircleFilled(ImVec2(valRight - vs.x - Dp(9.0f), a.y + h * 0.5f), Dp(4.5f), U32(dotCol, winAlpha), 16);
    }

    // 隐藏原生胶囊按钮外壳，只用原生 lgx::PopMenu 作为真实命中区和液态玻璃下拉框
    menu.capHidden = true;
    menu.capText   = valueText;
    menu.interactive = !s_ScrollIsDragging;
    float capW = std::min(Dp(126.0f), (b.x - a.x) * 0.55f);
    menu.draw(lgx::Box(b.x - capW, a.y + Dp(2.0f), b.x - Dp(4.0f), b.y - Dp(2.0f)));
}

static void SetMenuAction(lgx::MenuEntry& e, const char* caption) {
    e.kind = lgx::EntryKind::Action;
    e.caption = caption;
    e.painter = nullptr;
    e.detail = nullptr;
    e.shortcut = nullptr;
}

static void SetupThemeMenu() {
    s_MenuTheme.count = 2;
    SetMenuAction(s_MenuTheme.entries[0], "深色玻璃");
    SetMenuAction(s_MenuTheme.entries[1], "浅色玻璃");
    s_MenuTheme.cursorRow = s_Light ? 1 : 0;
}

static void SetupAccentMenu() {
    s_MenuAccent.count = 4;
    for (int i = 0; i < 4; ++i) {
        SetMenuAction(s_MenuAccent.entries[i], AccentName(i));
    }
    s_MenuAccent.cursorRow = s_AccentIdx; MarkCfgDirty();
}

static void SetupNavMenu() {
    s_MenuNav.count = 2;
    SetMenuAction(s_MenuNav.entries[0], "侧边竖栏");
    SetMenuAction(s_MenuNav.entries[1], "底部横栏");
    s_MenuNav.cursorRow = s_TabLayout;
}
static void Setup3DMenu() {
    s_Menu3D.count = 3;
    SetMenuAction(s_Menu3D.entries[0], "关闭");
    SetMenuAction(s_Menu3D.entries[1], "拖拽");
    SetMenuAction(s_Menu3D.entries[2], "陀螺仪");
    s_Menu3D.cursorRow = s_3DMode;
}
static void Setup3DResetMenu() {
    s_Menu3DReset.count = 3;
    SetMenuAction(s_Menu3DReset.entries[0], "关闭");
    SetMenuAction(s_Menu3DReset.entries[1], "松手即复原");
    SetMenuAction(s_Menu3DReset.entries[2], "3秒复原");
    s_Menu3DReset.cursorRow = s_3DResetMode;
}

// ===================== 首次打开欢迎动画 =====================
static void DrawWelcomeIntro(float realW, float realH, const Theme& th) {
    if (s_IntroTime < 0.50f || s_IntroTime > 2.55f) return;

    float tIn  = Smooth01((s_IntroTime - 0.50f) / 0.45f);
    float tOut = 1.0f - Smooth01((s_IntroTime - 2.05f) / 0.45f);
    float a    = Clamp01(tIn * tOut);
    if (a <= 0.01f) return;

    float liftY = (1.0f - tIn) * Dp(14.0f) - (1.0f - tOut) * Dp(10.0f);
    float w = Dp(186.0f), h = Dp(92.0f);
    ImVec2 center(realW * 0.5f, realH * 0.5f + liftY);
    ImVec2 pa(center.x - w * 0.5f, center.y - h * 0.5f);
    ImVec2 pb(center.x + w * 0.5f, center.y + h * 0.5f);

    ImDrawList* fg = ImGui::GetForegroundDrawList();
    glasmio::SetGlobalAlpha(a);
    glasmio::DrawGlass(fg, pa, pb, Dp(22.0f), glasmio::LensRole::DropdownPopup,
                       s_Light ? ImVec4(0.96f, 0.97f, 1.0f, 0.72f)
                               : ImVec4(0.10f, 0.12f, 0.16f, 0.78f),
                       0.35f, !s_Light, true);
    glasmio::SetGlobalAlpha(1.0f);

    float fs1 = Dp(16.0f), fs2 = Dp(21.0f);
    ImVec2 ts1 = ImGui::GetFont()->CalcTextSizeA(fs1, FLT_MAX, 0.0f, "欢迎使用");
    ImVec2 ts2 = ImGui::GetFont()->CalcTextSizeA(fs2, FLT_MAX, 0.0f, "雷姆");
    fg->AddText(ImGui::GetFont(), fs1, ImVec2(center.x - ts1.x * 0.5f, pa.y + Dp(20.0f)), U32(th.content, a), "欢迎使用");
    fg->AddText(ImGui::GetFont(), fs2, ImVec2(center.x - ts2.x * 0.5f + Dp(18.0f), pa.y + Dp(46.0f)), U32(th.accent, a), "雷姆");
}

// ===================== 灵动岛胶囊 =====================
static void DrawDynamicIsland(float realW, bool isLandscape, const Theme& th, float dt) {
    if (!s_IslandAlways && s_WinVisible) return;

    if (s_IntroStartWall <= 0.0) s_IntroStartWall = GetMonotonicSec();
    float introElapsed = (float)(GetMonotonicSec() - s_IntroStartWall);
    float introFade = Smooth01((introElapsed - 0.05f) / 0.28f);
    float introExpand = Smooth01((introElapsed - 0.16f) / 0.50f);
    if (introFade <= 0.01f) return;

    s_NoticeTimer = std::max(0.0f, s_NoticeTimer - dt);
    bool showNotice = (s_NoticeTimer > 0.0f && s_NoticeText[0] != '\0');
    float nt = Clamp01(s_NoticeSpring.Step(showNotice ? 1.0f : 0.0f, dt, 0.96f, 260.0f));
    if (!showNotice && nt < 0.05f) {
        s_NoticeHasBar = false;
        s_SliderDraggingNow = false;
    }

    float interactTarget = (s_SliderDraggingNow && showNotice) ? 1.0f : 0.0f;
    float it = Clamp01(s_IslandInteractSpring.Step(interactTarget, dt, 0.92f, 240.0f));
    s_SliderDraggingNow = false;

    UpdateScreenRecord(dt);

    char recLabel[48];
    if (s_RecActive) {
        int totSec = (int)s_RecElapsed;
        std::snprintf(recLabel, sizeof(recLabel), "录屏 %02d:%02d", totSec / 60, totSec % 60);
    }

    const char* txt = (nt > 0.15f && s_NoticeText[0] != '\0')
        ? s_NoticeText
        : (s_RecActive ? recLabel : (s_WinVisible ? "收起悬浮窗" : "展开悬浮窗"));

    float iScale = std::clamp(s_IslandScale, 0.70f, 1.45f) * Lerp(1.0f, 1.15f, it);
    float fs = Dp(11.4f) * iScale;
    ImVec2 ts = ImGui::GetFont()->CalcTextSizeA(fs, FLT_MAX, 0.0f, txt);
    float h = Dp(32.0f) * iScale;

    bool showRecDot = s_RecActive || (s_IslandRecDot && permeate_record);
    float dotSpace  = showRecDot ? Dp(13.0f) * iScale : 0.0f;
    float waveSpace = s_IslandWave ? Dp(25.0f) * iScale : 0.0f;
    float leftSlot  = h + Dp(4.0f) * iScale;
    float rightSlot = waveSpace + Dp(24.0f) * iScale;
    float targetW   = std::clamp(leftSlot + dotSpace + ts.x + rightSlot,
                                 Dp(140.0f) * iScale, std::min(realW - Dp(24.0f), Dp(270.0f) * iScale));
    float w = Lerp(h, s_IslandWidthSpring.Step(targetW, dt, 0.96f, 240.0f), introExpand);
    s_IslandCurW = w;
    s_IslandCurH = h;

    float safeTop = (isLandscape ? Dp(26.0f) : Dp(44.0f)) + Dp(14.0f) * it;
    ImVec2 a((realW - w) * 0.5f, safeTop);
    ImVec2 b(a.x + w, a.y + h);
    s_IslandCX = (a.x + b.x) * 0.5f;
    s_IslandCY = (a.y + b.y) * 0.5f;
#ifdef NOROOT_BUILD
    g_nrIslandX = a.x;
    g_nrIslandY = a.y;
    g_nrIslandW = w;
    g_nrIslandH = h;
#endif

    ImDrawList* fg = ImGui::GetForegroundDrawList();
    fg->AddRectFilled(a, b, IM_COL32(0, 0, 0, (int)(255 * introFade)), h * 0.5f);
    ImU32 islandBorder = s_RecActive
        ? IM_COL32(255, 69, 58, (int)((140 + 55 * (0.5f + 0.5f * sinf(s_Time * 4.5f))) * introFade))
        : IM_COL32(255, 255, 255, (int)((58 + 38 * it) * introFade));
    fg->AddRect(a, b, islandBorder, h * 0.5f, 0, (s_RecActive ? 1.5f : 1.2f) * iScale);

    if (s_NoticeHasBar && nt > 0.05f) {
        float padX = Dp(15.0f) * iScale;
        float barH = Dp(2.4f) * iScale;
        float barW = (w - padX * 2.0f) * s_NoticeBarFrac;
        float barY = b.y - Dp(4.2f) * iScale;
        fg->AddRectFilled(ImVec2(a.x + padX, barY), ImVec2(b.x - padX, barY + barH),
                          IM_COL32(255, 255, 255, (int)(55 * nt * introFade)), barH * 0.5f);
        if (barW > 1.0f) {
            fg->AddRectFilled(ImVec2(a.x + padX, barY), ImVec2(a.x + padX + barW, barY + barH),
                              U32(th.accent, 0.96f * nt * introFade), barH * 0.5f);
        }
    }

    if (s_AvatarTex.DS != 0) {
        float ar = h * 0.36f;
        ImVec2 ac(a.x + h * 0.52f, a.y + h * 0.5f);
        fg->AddImageRounded((ImTextureID)(intptr_t)s_AvatarTex.DS,
                            ImVec2(ac.x - ar, ac.y - ar), ImVec2(ac.x + ar, ac.y + ar),
                            ImVec2(0, 0), ImVec2(1, 1), IM_COL32(255, 255, 255, (int)(255 * introFade)), ar);
    }

    if (showRecDot) {
        float pulse = 0.65f + 0.35f * sinf(s_Time * 4.5f);
        ImVec2 dc(a.x + h + Dp(3.5f) * iScale, a.y + h * 0.5f);
        fg->AddCircleFilled(dc, Dp(5.0f) * iScale, IM_COL32(255, 59, 48, (int)(65 * pulse * introFade)));
        fg->AddCircleFilled(dc, Dp(3.2f) * iScale, IM_COL32(255, 59, 48, (int)(255 * introFade)));
    }

    float waveBaseX = b.x - Dp(22.0f) * iScale - waveSpace;
    if (s_IslandWave) {
        float waveMidY = (a.y + b.y) * 0.5f;
        for (int i = 0; i < 4; ++i) {
            if (s_WaveStartWall <= 0.0) s_WaveStartWall = GetMonotonicSec();
            float waveT = (float)(GetMonotonicSec() - s_WaveStartWall);
            float amp = 0.28f + 0.72f * (0.5f + 0.5f * sinf(waveT * 2.35f + i * 1.15f));
            float bh = Dp(4.0f + 9.0f * amp) * iScale;
            float bx = waveBaseX + Dp(3.0f) * iScale + i * Dp(4.6f) * iScale;
            fg->AddRectFilled(ImVec2(bx, waveMidY - bh * 0.5f),
                              ImVec2(bx + Dp(2.3f) * iScale, waveMidY + bh * 0.5f),
                              U32(th.green, 0.95f * introFade), Dp(1.2f) * iScale);
        }
    }

    float contentAlpha = introFade * Smooth01((introExpand - 0.45f) / 0.55f);
    AddTextCentered(fg,
                    ImVec2(a.x + leftSlot + dotSpace, a.y),
                    ImVec2(waveBaseX - Dp(4.0f) * iScale, b.y),
                    IM_COL32(255, 255, 255, (int)(255 * contentAlpha)), txt, fs);

    float angle = s_ChevronSpring.Step(s_WinVisible ? -1.5708f : 1.5708f, dt, 0.96f, 300.0f);
    ImVec2 cc(b.x - Dp(12.0f) * iScale, a.y + h * 0.5f);
    DrawChevron(fg, cc, Dp(3.6f) * iScale, angle, IM_COL32(255, 255, 255, (int)(230 * introFade)), 2.0f * iScale);

    ImGui::SetNextWindowPos(a, ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(w, h), ImGuiCond_Always);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGui::Begin("##island_hit", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
    if (ImGui::InvisibleButton("##island_btn", ImVec2(w, h))) {
        s_WinVisible = !s_WinVisible;
        s_MenuTheme.setOpen(false, false);
        s_MenuAccent.setOpen(false, false);
        s_MenuNav.setOpen(false, false);
    s_Menu3D.setOpen(false, false);
    s_Menu3DReset.setOpen(false, false);
        s_IntroAutoOpen = true;
        s_IntroTime = 3.0f;
        PushNotice(s_WinVisible ? "悬浮窗已展开" : "悬浮窗已隐藏");
    }
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar();
}

} // namespace

#ifdef NOROOT_BUILD
extern "C" void noroot_toggle_menu() {
    s_WinVisible = !s_WinVisible;
    s_MenuTheme.setOpen(false, false);
    s_MenuAccent.setOpen(false, false);
    s_MenuNav.setOpen(false, false);
    s_Menu3D.setOpen(false, false);
    s_Menu3DReset.setOpen(false, false);
    s_IntroAutoOpen = true;
    s_IntroTime = 3.0f;
    g_nrMenuVisible = s_WinVisible;
    PushNotice(s_WinVisible ? "悬浮窗已展开" : "悬浮窗已隐藏");
}
extern "C" void noroot_set_menu_visible(bool v) {
    s_WinVisible = v;
    s_MenuTheme.setOpen(false, false);
    s_MenuAccent.setOpen(false, false);
    s_MenuNav.setOpen(false, false);
    s_Menu3D.setOpen(false, false);
    s_Menu3DReset.setOpen(false, false);
    s_IntroAutoOpen = true;
    s_IntroTime = 3.0f;
    g_nrMenuVisible = s_WinVisible;
}
extern "C" void noroot_set_rec_state(bool active, float elapsed) {
    s_RecActive = active;
    s_RecStopping = false;
    s_RecElapsed = elapsed;
}
extern "C" void noroot_reset_session_state() {
    s_WinVisible = false;
    s_PrevDrawWin = false;
    s_IntroAutoOpen = true;
    s_IntroTime = 0.0f;
    s_IntroStartWall = 0.0;
    s_WaveStartWall = 0.0;
    s_OpenSpring = {0.0f, 0.0f};
    s_IslandWidthSpring = {0.0f, 0.0f};
    s_IslandInteractSpring = {0.0f, 0.0f};
    s_NoticeText[0] = '\0';
    s_NoticeTimer = 0.0f;
    s_WarmupFrames = 0;
    g_nrMenuVisible = false;
    g_nrMenuW = 0.0f;
    g_nrMenuH = 0.0f;
    g_nrBlurActive = false;
}
extern "C" void noroot_push_notice(const char* text) {
    if (text && text[0]) PushNotice(text, 2.2f);
}
#endif

void ResetAvatarTexture() {
    s_AvatarTex = {0};
    s_AvatarTried = false;
}

void ReapplyGlassTheme() {
    if (g_Blurred) g_Blurred->SetTheme(s_Light);
    SyncLgxTheme(true);
}

void Layout_tick_UI(bool *main_thread_flag) {
    LoadConfigOnce();
    EnsureAvatar();
    EnsureMenus();
    if (!s_LgxThemeSynced || s_LgxLastLight != s_Light) {
        SyncLgxTheme(s_LgxThemeSynced);
    }

    const Theme th = GetTheme();
    const float realW = (displayInfo.width  > 0) ? (float)displayInfo.width  : ImGui::GetIO().DisplaySize.x;
    const float realH = (displayInfo.height > 0) ? (float)displayInfo.height : ImGui::GetIO().DisplaySize.y;
    const bool  isLandscape = (realW > realH);
    const float dt = std::min(ImGui::GetIO().DeltaTime, 0.05f);
    if (s_CfgDirty) {
        s_CfgSaveTimer -= dt;
        if (s_CfgSaveTimer <= 0.0f) SaveConfigNow();
    }
    s_Time += dt;
    s_IntroTime += dt;

#ifdef NOROOT_BUILD
    s_IntroAutoOpen = true;
#else
    if (!s_IntroAutoOpen && s_IntroTime >= 2.45f) {
        s_IntroAutoOpen = true;
        s_WinVisible = true;
    }
#endif

    if (isLandscape) {
        float sw = (realW * 0.90f) / 620.0f;
        float sh = (realH * 0.80f) / 378.0f;
        s_DpScale = std::clamp(std::min(sw, sh), 2.00f, 2.90f);
    } else {
        // 竖屏放大：宽度贴近手机屏幕不溢出，高度明显加大
        float sw = (realW * 0.96f) / 510.0f;
        s_DpScale = std::clamp(sw, 1.65f, 2.30f);
    }

    float lgxScale = isLandscape
        ? std::clamp(s_DpScale * 0.56f, 1.38f, 1.88f)
        : std::clamp(s_DpScale * 0.70f, 1.28f, 1.72f);
    lgx::setScale(lgxScale);

    float openP       = s_OpenSpring.Step(s_WinVisible ? 1.0f : 0.0f, dt, 0.96f, 140.0f);
    float openClamped = Clamp01(openP);
    float openEase    = Smooth01(openClamped);
    float visualAlpha = Clamp01(openClamped / 0.14f);

    // DrawDynamicIsland moved AFTER m3d::EndCb so it stays flat above the 3D slab!
    // v5.2: 已移除启动欢迎动画

    bool drawWindow = (openClamped > 0.01f);
    // 首次点击前静默预热着色器/FBO/模糊底板，彻底消除第一次展开卡顿
    if (!drawWindow && s_WarmupFrames < 2) {
        s_WarmupFrames++;
        glasmio::BeginFrame();
        ImGui::SetNextWindowPos(ImVec2(-20.0f, -20.0f), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(8.0f, 8.0f), ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("##lgx_warmup", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing);
        lgx::PanelStyle wpStyle;
        wpStyle.corners = lgx::Corners::rounded(4.0f);
        wpStyle.alpha = 0.0f;
        wpStyle.shadowOn = false;
        wpStyle.edgeOn = false;
        lgx::drawPanel(wpStyle, lgx::Box(-16.0f, -16.0f, -10.0f, -10.0f));
        ImGui::End();
        ImGui::PopStyleVar();
        if (g_Blurred && s_BlurEnabled) {
            g_Blurred->UpdateBlurWindow(ImVec2(-8.0f, -8.0f), ImVec2(2.0f, 2.0f), 1.0f, true, s_BlurRadius);
        }
    }
    if (drawWindow && !s_PrevDrawWin) {
        s_OpenSpring.vel = 0.0f;
    }
    s_PrevDrawWin = drawWindow;
    float blurX = 0, blurY = 0, blurW = 0, blurH = 0;
    float motionVel = std::fabs(s_OpenSpring.vel) + std::fabs(s_RightRailSpring.vel) * 0.5f;
    s_MotionSpeed += (motionVel - s_MotionSpeed) * Clamp01(dt * 12.0f);

    static const char* kTabNames[4] = {"首页", "外观", "调节", "其他"};
    bool showBottomBar = false;
    ImVec2 bBarPos(0, 0), bBarSize(0, 0);

    if (drawWindow) {
        glasmio::BeginFrame();
        glasmio::SetGlobalAlpha(visualAlpha);

        float layoutT = Clamp01(s_TabLayoutSpring.Step((s_TabLayout == 1) ? 1.0f : 0.0f, dt, 0.95f, 220.0f));
        float rightP  = Clamp01(s_RightRailSpring.Step(s_RightExpanded ? 1.0f : 0.0f, dt, 1.00f, 220.0f));
        // 收起参数栏时（无论是竖栏还是横栏！）统一呈现对称双列；展开参数栏自动平滑过渡为单列
        float twoColTarget = !s_RightExpanded ? 1.0f : 0.0f;
        float twoColT = Clamp01(s_TwoColSpring.Step(twoColTarget, dt, 0.95f, 210.0f));

        float gap     = Dp(7.0f);
        float leftW   = Dp(106.0f) * (1.0f - layoutT);
        float leftGap = gap * (1.0f - layoutT);
        // 横屏展开参数栏时放宽整体宽度，少挤压中栏！
        float midW    = isLandscape
            ? (Lerp(Dp(408.0f), Dp(340.0f), rightP) + Dp(62.0f) * layoutT)
            : (Lerp(Dp(376.0f), Dp(260.0f), rightP) + Dp(76.0f) * layoutT);
        float fullRW  = Dp(166.0f);
        float curRW   = fullRW * rightP;
        float rGap    = gap * rightP;
        float winW    = leftW + leftGap + midW + rGap + curRW;
        float baseH   = isLandscape ? (Dp(352.0f) + Dp(24.0f) * layoutT)
                                    : (Dp(468.0f) + Dp(26.0f) * layoutT);

        float safeTopWin = s_IslandCY + s_IslandCurH * 0.5f + Dp(8.0f);
        float maxAvailH  = std::max(Dp(200.0f), realH - safeTopWin - Dp(12.0f));
        float winH       = std::min(baseH, maxAvailH);
        float maxWinW    = realW - Dp(16.0f);
        if (winW > maxWinW) {
            float k = maxWinW / winW;
            midW *= k;
            leftW *= k;
            fullRW *= k;
            curRW *= k;
            winW = maxWinW;
        }

        float targetCX = realW * 0.5f;
        float targetCY = std::clamp(realH * 0.5f + Dp(6.0f),
                                    safeTopWin + winH * 0.5f,
                                    realH - winH * 0.5f - Dp(10.0f));

        float sc = Lerp(0.08f, 1.0f, openEase);
        float cx = Lerp(s_IslandCX, targetCX, openEase);
        float cy = Lerp(s_IslandCY, targetCY, openEase);
        float dw = winW * sc, dh = winH * sc;
        ImVec2 wp(cx - dw * 0.5f, cy - dh * 0.5f);
        ImVec2 ws(dw, dh);

        blurX = wp.x; blurY = wp.y; blurW = ws.x; blurH = ws.y;
#ifndef NOROOT_BUILD
        m3d::Update(wp.x, wp.y, ws.x, ws.y, Dp(s_WinCornerDp) * sc, s_3DYaw, s_3DPitch, s_Cam3D.dist, s_Cam3D.focal, s_Light);
        root_update_bg_rect(wp.x, wp.y, ws.x, ws.y, Dp(s_WinCornerDp) * sc, s_BgMode == 2, s_BlurRadius, s_Light, s_BgMode);
        if (ws.x > 24.0f && ws.y > 24.0f) {
            ImGui::GetBackgroundDrawList()->AddCallback(m3d::BeginCb, nullptr);
            ImGui::GetBackgroundDrawList()->AddCallback(root_draw_bg_callback, nullptr);
            ImGui::GetBackgroundDrawList()->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
        }
#endif

        ImGui::SetNextWindowPos(wp, ImGuiCond_Always);
        ImGui::SetNextWindowSize(ws, ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));

        ImGui::Begin("##v50_glass_root", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoSavedSettings);

        g_window = ImGui::GetCurrentWindow();
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const int vtxStartMain = dl->VtxBuffer.Size;

        // ---- 3D 悬浮窗物理与相机矩阵更新 (Transform3D.h) ----
        {
            float dt3 = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
            float tNow = (float)ImGui::GetTime(); (void)tNow;
            s_Cam3D.center = ImVec2(wp.x + ws.x * 0.5f, wp.y + ws.y * 0.5f);
            s_Cam3D.panelW = ws.x;
            s_Cam3D.panelH = ws.y;
            s_Cam3D.dist   = 1600.0f;
            s_Cam3D.focal  = 1600.0f;

            if (s_3DMode == 0 || !s_WinVisible) {
                s_3DTargetYaw = 0.0f;
                s_3DTargetPitch = 0.0f;
                s_3DVelYaw = 0.0f;
                s_3DVelPitch = 0.0f;
                s_3DDragging = false;
            } else if (s_3DMode == 1) {
                ImGuiIO& io3 = ImGui::GetIO();
                bool overPanel = (io3.MousePos.x >= wp.x && io3.MousePos.x <= wp.x + ws.x &&
                                  io3.MousePos.y >= wp.y && io3.MousePos.y <= wp.y + ws.y);
                bool anyMenuOpen = AnyMenuOpen();
                bool inCenterList = (io3.MousePos.x >= wp.x + leftW * sc && io3.MousePos.x <= wp.x + (leftW + midW) * sc &&
                                     io3.MousePos.y >= wp.y + Dp(48.0f) * sc && io3.MousePos.y <= wp.y + ws.y - Dp(12.0f) * sc);
                if (io3.MouseClicked[0] && overPanel && !inCenterList && !anyMenuOpen && !s_AnyControlHitFrame && !s_AnySliderDragging && !s_TabDragging) {
                    s_3DDragging = true;
                    s_3DIdleTimer = 0.0f;
                    s_3DLastMouse = io3.MousePos;
                    s_3DVelYaw = 0.0f;
                    s_3DVelPitch = 0.0f;
                }
                if (s_3DDragging) {
                    if (io3.MouseDown[0]) {
                        float dx = io3.MousePos.x - s_3DLastMouse.x;
                        float dy = io3.MousePos.y - s_3DLastMouse.y;
                        s_3DLastMouse = io3.MousePos;
                        s_3DVelYaw   = dx * 0.0042f;
                        s_3DVelPitch = -dy * 0.0038f;
                        s_3DIdleTimer = 0.0f;
                        s_3DTargetYaw   = std::clamp(s_3DTargetYaw   + s_3DVelYaw,   -0.46f, 0.46f);
                        s_3DTargetPitch = std::clamp(s_3DTargetPitch + s_3DVelPitch, -0.34f, 0.34f);
                    } else {
                        s_3DDragging = false;
                    }
                } else {
                    s_3DIdleTimer += dt3;
                    if (s_3DResetMode == 1 || (s_3DResetMode == 2 && s_3DIdleTimer >= 3.0f)) {
                        s_3DTargetYaw = 0.0f;
                        s_3DTargetPitch = 0.0f;
                        s_3DVelYaw = 0.0f;
                        s_3DVelPitch = 0.0f;
                    } else {
                        s_3DTargetYaw   = std::clamp(s_3DTargetYaw   + s_3DVelYaw,   -0.46f, 0.46f);
                        s_3DTargetPitch = std::clamp(s_3DTargetPitch + s_3DVelPitch, -0.34f, 0.34f);
                        s_3DVelYaw   *= std::pow(0.08f, dt3);
                        s_3DVelPitch *= std::pow(0.08f, dt3);
                    }
                }
            } else if (s_3DMode == 2) {
                s_3DDragging = false;
#ifdef NOROOT_BUILD
                s_3DTargetYaw   = std::clamp(g_nrGyroYaw,   -0.38f, 0.38f);
                s_3DTargetPitch = std::clamp(g_nrGyroPitch, -0.28f, 0.28f);
#else
                PollRootGyro();
                if (s_RootSQ) {
                    s_3DTargetYaw   = std::clamp(s_RootGyroYaw,   -0.48f, 0.48f);
                    s_3DTargetPitch = std::clamp(s_RootGyroPitch, -0.34f, 0.34f);
                } else {
                    s_3DTargetYaw   = sinf(tNow * 1.6f) * 0.18f;
                    s_3DTargetPitch = cosf(tNow * 1.2f) * 0.12f;
                }
#endif
            }
            float follow = (s_3DMode == 2) ? std::min(1.0f, dt3 * 22.0f) : std::min(1.0f, dt3 * 16.0f);
            s_3DYaw   += (s_3DTargetYaw   - s_3DYaw)   * follow;
            s_3DPitch += (s_3DTargetPitch - s_3DPitch) * follow;
            if (fabsf(s_3DYaw) < 0.0004f && s_3DTargetYaw == 0.0f) s_3DYaw = 0.0f;
            if (fabsf(s_3DPitch) < 0.0004f && s_3DTargetPitch == 0.0f) s_3DPitch = 0.0f;
            s_Cam3D.Update(s_3DYaw, s_3DPitch);
#ifdef NOROOT_BUILD
            g_nr3DYaw   = s_3DYaw;
            g_nr3DPitch = s_3DPitch;
            g_nr3DDist  = s_Cam3D.dist;
            g_nr3DFocal = s_Cam3D.focal;
#else
            root_update_bg_3d(s_3DYaw, s_3DPitch, s_Cam3D.dist, s_Cam3D.focal);
#endif
        }
        const float outerR = Dp(s_WinCornerDp) * sc;
        const float cardR  = CardRadius(sc, 0.56f);

        // 让原生 lgx::PopMenu 知道整个悬浮窗宿主的边界
        lgx::setHostBounds(lgx::Box(wp.x, wp.y, wp.x + ws.x, wp.y + ws.y));

        dl->AddRectFilled(wp, ImVec2(wp.x + ws.x, wp.y + ws.y), U32(th.winTint, visualAlpha), outerR);
        dl->AddRect(wp, ImVec2(wp.x + ws.x, wp.y + ws.y),
                    U32(s_Light ? ImVec4(1, 1, 1, 0.48f) : ImVec4(1, 1, 1, 0.14f), visualAlpha), outerR, 0, 1.2f);

        if (openClamped > 0.20f) {
            // ============ 1. 左侧竖栏 ============
            float leftVis = Clamp01(1.0f - layoutT);
            ImVec2 la = wp;
            ImVec2 lb(wp.x + leftW * sc, wp.y + ws.y);
            if (leftVis > 0.03f) {
                dl->PushClipRect(la, lb, true);
                DrawLgxRailPanel(la, lb, outerR, visualAlpha * leftVis, th);

                float avSz = Dp(62.0f) * sc;
                ImVec2 avA(la.x + (lb.x - la.x - avSz) * 0.5f, la.y + Dp(12.0f) * sc);
                ImVec2 avB(avA.x + avSz, avA.y + avSz);
                if (s_AvatarTex.DS != 0) {
                    dl->AddImageRounded((ImTextureID)(intptr_t)s_AvatarTex.DS, avA, avB,
                                        ImVec2(0, 0), ImVec2(1, 1),
                                        IM_COL32(255, 255, 255, (int)(255 * visualAlpha * leftVis)), avSz * 0.28f);
                }
                AddTextCentered(dl, ImVec2(la.x, avB.y + Dp(4.0f) * sc), ImVec2(lb.x, avB.y + Dp(22.0f) * sc),
                                U32(th.content, visualAlpha * leftVis), "AKUN", Dp(13.0f) * sc);

                float actH = Dp(52.0f) * sc;
                ImVec2 aa(la.x + Dp(7.0f), lb.y - Dp(8.0f) * sc - actH);
                ImVec2 ab(lb.x - Dp(7.0f), lb.y - Dp(8.0f) * sc);

                float tabStartY  = avB.y + Dp(24.0f) * sc;
                float tabViewBot = std::max(tabStartY + Dp(42.0f) * sc, aa.y - Dp(8.0f) * sc);
                float tabViewH   = tabViewBot - tabStartY;
                float tabH       = Dp(42.0f) * sc;
                float tabTotalH  = tabH * (float)kTabCount;
                float leftMaxScr = std::max(0.0f, tabTotalH - tabViewH);
                float leftOver   = Dp(42.0f) * sc;

                bool scrubbing = false;
                if (!AnyMenuOpen() && layoutT < 0.2f) {
                    ImGui::SetCursorScreenPos(ImVec2(la.x + Dp(4.0f), tabStartY));
                    ImGui::InvisibleButton("##tab_scrubber", ImVec2((lb.x - la.x) - Dp(8.0f), tabViewH));
                    const float curMY = ImGui::GetIO().MousePos.y;
                    if (ImGui::IsItemActivated()) {
                        float indScreenTop = tabStartY + (float)s_ActiveTab * tabH - s_LeftTabScrollY;
                        s_TabStartedOnInd      = (curMY >= indScreenTop && curMY <= indScreenTop + tabH);
                        s_TabPressStartY       = curMY;
                        s_TabScrubMoved        = false;
                        s_TabDragging          = false;
                        s_TabDragY             = (float)s_ActiveTab * tabH;
                        s_LeftTabScrollStartMY = curMY;
                        s_LeftTabScrollStartV  = s_LeftTabScrollY;
                        s_LeftTabLastMY        = curMY;
                        s_LeftTabScrollMoved   = false;
                        s_LeftTabScrolling     = false;
                        s_LeftTabScrollVel     = 0.0f;
                    }
                    if (ImGui::IsItemActive()) {
                        if (s_TabStartedOnInd) {
                            scrubbing = true;
                            if (!s_TabScrubMoved && std::fabs(curMY - s_TabPressStartY) > Dp(6.0f)) {
                                s_TabScrubMoved = true;
                            }
                            if (s_TabScrubMoved) {
                                s_TabDragging = true;
                                float rawY = curMY - tabStartY + s_LeftTabScrollY - tabH * 0.5f;
                                s_TabDragY = std::clamp(rawY, 0.0f, std::max(0.0f, tabTotalH - tabH));
                            }
                        } else {
                            // 按在非指示器区域：上下拖拽只滚动竖向 tab 列表，绝不触发指示器跟随！
                            if (!s_LeftTabScrollMoved && std::fabs(curMY - s_LeftTabScrollStartMY) > Dp(6.0f)) {
                                s_LeftTabScrollMoved = true;
                                s_LeftTabScrolling   = true;
                            }
                            if (s_LeftTabScrolling) {
                                float rawScr = s_LeftTabScrollStartV - (curMY - s_LeftTabScrollStartMY);
                                if (rawScr < 0.0f) rawScr *= 0.35f;
                                else if (rawScr > leftMaxScr) rawScr = leftMaxScr + (rawScr - leftMaxScr) * 0.35f;
                                s_LeftTabScrollY = std::clamp(rawScr, -leftOver, leftMaxScr + leftOver);
                                s_LeftTabScrollVel = (s_LeftTabLastMY - curMY) / std::max(dt, 1e-3f);
                            }
                            s_LeftTabLastMY = curMY;
                        }
                    } else if (ImGui::IsItemDeactivated()) {
                        int target = s_ActiveTab;
                        if (s_TabStartedOnInd) {
                            if (s_TabScrubMoved) {
                                target = std::clamp((int)std::round(s_TabDragY / tabH), 0, kTabCount - 1);
                            }
                        } else if (!s_LeftTabScrollMoved) {
                            target = std::clamp((int)std::floor((curMY - tabStartY + s_LeftTabScrollY) / tabH), 0, kTabCount - 1);
                        }
                        if (target != s_ActiveTab) {
                            s_ActiveTab = target;
                            s_BottomTabs.select(target, true);
                            s_ScrollActive = false;
                            s_ScrollIsDragging = false;
                            s_ScrollVel = 0.0f;
                            s_PageAnimSpring.val = 0.0f;
                            s_PageAnimSpring.vel = 0.0f;
                        }
                        s_TabDragging        = false;
                        s_TabScrubMoved      = false;
                        s_TabStartedOnInd    = false;
                        s_LeftTabScrolling   = false;
                        s_LeftTabScrollMoved = false;
                    }
                    if (ImGui::IsItemHovered() && std::fabs(ImGui::GetIO().MouseWheel) > 0.01f) {
                        s_LeftTabScrollY = std::clamp(s_LeftTabScrollY - ImGui::GetIO().MouseWheel * Dp(34.0f), 0.0f, leftMaxScr);
                        s_LeftTabScrollVel = 0.0f;
                    }
                }

                // 竖向导航栏惯性滚动 & 阻尼回弹
                if (!s_LeftTabScrolling) {
                    if (std::fabs(s_LeftTabScrollVel) > 4.0f) {
                        s_LeftTabScrollY += s_LeftTabScrollVel * dt;
                        s_LeftTabScrollVel *= std::exp(-dt * 8.5f);
                    } else {
                        s_LeftTabScrollVel = 0.0f;
                    }
                    if (s_LeftTabScrollY < 0.0f) {
                        s_LeftTabScrollY = Lerp(s_LeftTabScrollY, 0.0f, Clamp01(dt * 12.0f));
                        s_LeftTabScrollVel *= 0.5f;
                        if (s_LeftTabScrollY > -0.5f) s_LeftTabScrollY = 0.0f;
                    } else if (s_LeftTabScrollY > leftMaxScr) {
                        s_LeftTabScrollY = Lerp(s_LeftTabScrollY, leftMaxScr, Clamp01(dt * 12.0f));
                        s_LeftTabScrollVel *= 0.5f;
                        if (s_LeftTabScrollY < leftMaxScr + 0.5f) s_LeftTabScrollY = leftMaxScr;
                    }
                    s_LeftTabScrollY = std::clamp(s_LeftTabScrollY, -leftOver, leftMaxScr + leftOver);
                }

                // 竖向导航栏视口裁剪（独立于底部按钮区）
                ImVec2 tabClipA(la.x, tabStartY);
                ImVec2 tabClipB(lb.x, tabViewBot);
                dl->PushClipRect(tabClipA, tabClipB, true);

                // 与横向 lgx::TabStrip 完全一致的液态玻璃胶囊指示器 + 速度形变 + 双遍裁剪着色！
                float indTargetY = s_TabDragging ? s_TabDragY : ((float)s_ActiveTab * tabH);
                float indY       = s_TabPosSpring.Step(indTargetY, dt, 0.94f, s_TabDragging ? 980.0f : 380.0f);
                float rawIndVel  = (indY - s_TabLastIndY) / std::max(dt, 1e-3f);
                s_TabLastIndY    = indY;
                s_TabIndVel      = Lerp(s_TabIndVel, rawIndVel, Clamp01(dt * 14.0f));
                float indLift    = s_TabPressSpring.Step(scrubbing ? 1.0f : 0.0f, dt, 0.92f, 380.0f);

                float baseIndW = (lb.x - la.x) - Dp(14.0f);
                float baseIndH = tabH - Dp(4.0f);
                float speedFrac = std::clamp(std::fabs(s_TabIndVel) / (tabH * 14.0f), 0.0f, 1.0f);
                float pressSclX = Lerp(1.0f, 1.055f, indLift) * (1.0f - speedFrac * 0.04f);
                float pressSclY = Lerp(1.0f, 1.075f, indLift) / (1.0f - speedFrac * 0.10f);
                float indW = baseIndW * pressSclX;
                float indH = baseIndH * pressSclY;
                float indCX = (la.x + lb.x) * 0.5f;
                float indCY = tabStartY - s_LeftTabScrollY + indY + tabH * 0.5f;
                ImVec2 ia(indCX - indW * 0.5f, indCY - indH * 0.5f);
                ImVec2 ib(indCX + indW * 0.5f, indCY + indH * 0.5f);

                auto drawVertTabs = [&](bool activePass) {
                    for (int i = 0; i < kTabCount; ++i) {
                        ImVec2 ta(la.x + Dp(7.0f), tabStartY - s_LeftTabScrollY + i * tabH);
                        ImVec2 tb(lb.x - Dp(7.0f), ta.y + tabH);
                        if (tb.y < tabStartY - tabH || ta.y > tabViewBot + tabH) continue;
                        ImVec4 iconCol = activePass ? th.accent : th.secondary;
                        ImVec4 textCol = activePass ? th.accent : th.content;
                        float aMul = activePass ? 1.0f : 0.88f;
                        DrawTabIconImGui(dl, i, ImVec2(ta.x + Dp(20.0f) * sc, (ta.y + tb.y) * 0.5f),
                                         Dp(8.0f) * sc, U32(iconCol, visualAlpha * leftVis));
                        float tfs = Dp(12.8f) * sc;
                        dl->AddText(ImGui::GetFont(), tfs,
                                    ImVec2(ta.x + Dp(35.0f) * sc, ta.y + (tabH - tfs) * 0.5f),
                                    U32(textCol, visualAlpha * leftVis * aMul),
                                    kTabNames[i]);
                    }
                };

                // 第1遍：未选中态图标与文字
                drawVertTabs(false);

                // 第2遍：指示器胶囊内裁剪绘制高亮主题色图标与文字（对齐 TabBar.cpp 双遍裁剪效果）
                ImVec2 icA(std::max(ia.x, tabClipA.x), std::max(ia.y, tabClipA.y));
                ImVec2 icB(std::min(ib.x, tabClipB.x), std::min(ib.y, tabClipB.y));
                if (icB.x > icA.x && icB.y > icA.y) {
                    dl->PushClipRect(icA, icB, true);
                    drawVertTabs(true);
                    dl->PopClipRect();
                }

                // 第3遍：顶层液态玻璃胶囊指示器（对齐 lgx::TabStrip 参数：capsule + 透镜折射 + 光谱色散 + 渐变高光 + 内/外阴影）
                {
                    const float idleAlpha  = lgx::config::Layout::TAB_IDLE_ALPHA * (1.0f - indLift);
                    const float pressAlpha = lgx::config::Layout::TAB_PRESS_ALPHA * indLift;
                    const float baseAlpha  = idleAlpha * (1.0f - pressAlpha);
                    const float totalAlpha = pressAlpha + baseAlpha;
                    const float luma = s_Light ? 0.0f
                        : (totalAlpha > lgx::config::Motion::TAB_ALPHA_EPSILON ? baseAlpha / totalAlpha : 0.0f);

                    lgx::PanelStyle st;
                    st.corners             = lgx::Corners::capsule();
                    st.optics.colorBoost   = false;
                    st.optics.blurPx       = 0.0f;
                    st.optics.lensHeightPx = lgx::px(lgx::config::Layout::TAB_PRESS_LENS_HEIGHT_DP) * indLift;
                    st.optics.lensAmountPx = lgx::px(lgx::config::Layout::TAB_PRESS_LENS_AMOUNT_DP) * indLift;
                    st.optics.depthAmount  = 0.0f;
                    st.optics.spectral     = lgx::config::Layout::TAB_SPECTRAL;
                    st.surface             = lgx::Rgba(luma, luma, luma, totalAlpha * visualAlpha * leftVis);
                    st.surfaceMode         = lgx::SurfaceMode::Overlay;
                    st.edge                = lgx::EdgeLight::gradient();
                    st.edge.color          = lgx::config::Render::EDGE_TINT;
                    st.edge.alpha          = (0.28f * (1.0f - indLift) + indLift) * visualAlpha * leftVis;
                    st.edgeOn              = true;
                    st.shadowOn            = indLift > 0.02f;
                    st.shadow              = lgx::DropShadow(
                        lgx::config::Layout::TAB_SHADOW_DP, 0.0f,
                        lgx::config::Layout::TAB_SHADOW_DP / 6.0f,
                        lgx::rgba(lgx::config::Layout::TAB_SHADOW_ALPHA * indLift * visualAlpha * leftVis, 0x000000u),
                        1.0f);
                    st.insetOn             = indLift > 0.02f;
                    st.inset               = lgx::InsetShadow(
                        lgx::px(lgx::config::Layout::TAB_PRESS_INNER_DP) * indLift,
                        indLift * visualAlpha * leftVis);
                    lgx::drawPanel(st, lgx::Box(ia.x, ia.y, ib.x, ib.y));
                }

                // 可滚动时在竖栏右边缘显示细长指示条
                if (leftMaxScr > 1.0f) {
                    float barFrac = std::clamp(tabViewH / tabTotalH, 0.16f, 1.0f);
                    float barH = tabViewH * barFrac;
                    float barPos = std::clamp(s_LeftTabScrollY / leftMaxScr, 0.0f, 1.0f) * (tabViewH - barH);
                    dl->AddRectFilled(
                        ImVec2(lb.x - Dp(3.5f), tabStartY + barPos),
                        ImVec2(lb.x - Dp(1.5f), tabStartY + barPos + barH),
                        U32(th.secondary, (s_LeftTabScrolling ? 0.55f : 0.25f) * visualAlpha * leftVis),
                        Dp(2.0f));
                }

                dl->PopClipRect();
                DrawLgxCard(aa, ab, cardR, th);
                if (!AnyMenuOpen() && layoutT < 0.2f) {
                    ImGui::SetCursorScreenPos(aa);
                    if (ImGui::InvisibleButton("##act_hide", ImVec2(ab.x - aa.x, actH * 0.5f))) {
                        s_WinVisible = false;
                        PushNotice("悬浮窗已隐藏");
                    }
                    ImGui::SetCursorScreenPos(ImVec2(aa.x, aa.y + actH * 0.5f));
                    if (ImGui::InvisibleButton("##act_exit", ImVec2(ab.x - aa.x, actH * 0.5f))) {
                        StopScreenRecord(true);
                        SaveConfigNow(); if (main_thread_flag) *main_thread_flag = false;
                    }
                }
                AddTextCentered(dl, aa, ImVec2(ab.x, aa.y + actH * 0.5f), U32(th.content, visualAlpha * leftVis), "隐藏悬浮窗", Dp(11.4f) * sc);
                AddTextCentered(dl, ImVec2(aa.x, aa.y + actH * 0.5f), ab, U32(th.danger, visualAlpha * leftVis), "退出程序", Dp(11.4f) * sc);
                dl->PopClipRect();
            }

            // ============ 2. 中间内容区 ============
            ImVec2 ma(lb.x + leftGap * sc, wp.y);
            ImVec2 mb(ma.x + midW * sc, wp.y + ws.y);
            DrawLgxRailPanel(ma, mb, outerR, visualAlpha, th);
            float hdrH = Lerp(Dp(38.0f), Dp(48.0f), layoutT) * sc;

            // 横向导航栏模式下放大头像！
            if (layoutT > 0.20f && s_AvatarTex.DS != 0) {
                float sAv = Dp(38.0f) * sc;
                ImVec2 sAa(ma.x + Dp(10.0f) * sc, ma.y + (hdrH - sAv) * 0.5f);
                dl->AddImageRounded((ImTextureID)(intptr_t)s_AvatarTex.DS, sAa,
                                    ImVec2(sAa.x + sAv, sAa.y + sAv),
                                    ImVec2(0, 0), ImVec2(1, 1),
                                    IM_COL32(255, 255, 255, (int)(255 * visualAlpha * layoutT)), sAv * 0.30f);
            }

            AddTextCentered(dl, ma, ImVec2(mb.x, ma.y + hdrH), U32(th.content, visualAlpha), kTabNames[s_ActiveTab], Dp(15.2f) * sc);
            ImVec2 sb(mb.x - Dp(8.0f) * sc, ma.y + hdrH * 0.5f + Dp(13.0f) * sc);
            ImVec2 sa(sb.x - Dp(54.0f) * sc, ma.y + hdrH * 0.5f - Dp(13.0f) * sc);
            if (DrawLgxButton("btn_param", s_RightExpanded ? "收起" : "参数", sa, sb, th, false, false, true)) {
                s_RightExpanded = !s_RightExpanded; MarkCfgDirty();
            }

            float barW = std::min(std::max(Dp(120.0f) * sc, (mb.x - ma.x) - Dp(14.0f) * sc), Dp(320.0f) * sc);
            float barH = std::min(Dp(60.0f) * sc, lgx::px(68.0f));
            float barX = (ma.x + mb.x - barW) * 0.5f;
            float barY = mb.y - barH - Dp(7.0f) * sc;
            if (layoutT > 0.35f) {
                showBottomBar = true;
                bBarPos  = ImVec2(barX, barY);
                bBarSize = ImVec2(barW, barH);
            }

            float pageT = Clamp01(s_PageAnimSpring.Step(1.0f, dt, 0.94f, 320.0f));
            float pageOffsetY = (1.0f - pageT) * Dp(8.0f);
            float pageAlpha   = visualAlpha * (0.35f + 0.65f * pageT);

            ImVec2 viewA(ma.x + Dp(4.0f) * sc, ma.y + hdrH + Dp(2.0f) * sc);
            ImVec2 viewB(mb.x - Dp(4.0f) * sc, showBottomBar ? (barY - Dp(6.0f) * sc) : (mb.y - Dp(4.0f) * sc));
            float viewH = std::max(10.0f, viewB.y - viewA.y);

            // 稳定无抽搐的手指拖拽滚动
            ImVec2 mp = ImGui::GetIO().MousePos;
            bool inBottomTab  = showBottomBar && (mp.x >= barX && mp.x <= barX + barW && mp.y >= barY && mp.y <= barY + barH);
            bool inScrollView = (mp.x >= viewA.x && mp.x <= viewB.x && mp.y >= viewA.y && mp.y <= viewB.y) && !inBottomTab;

            if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                s_ScrollBlockedTouch = false;
            }
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
                if (s_AnyControlHitFrame || s_AnySliderDragging || s_TabDragging || !inScrollView || AnyMenuOpen()) {
                    s_ScrollBlockedTouch = true;
                    s_ScrollActive = false;
                    s_ScrollIsDragging = false;
                } else {
                    s_ScrollBlockedTouch = false;
                    s_ScrollActive     = true;
                    s_ScrollIsDragging = false;
                    s_ScrollStartY     = mp.y;
                    s_ScrollStartYVal  = s_ScrollY[s_ActiveTab];
                    s_ScrollLastY      = mp.y;
                    s_ScrollVel        = 0.0f;
                }
            }
            if (!AnyMenuOpen() && !s_ScrollBlockedTouch && !s_AnySliderDragging && !s_TabDragging) {
                if (s_ScrollActive && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    float totalDelta = mp.y - s_ScrollStartY;
                    if (!s_ScrollIsDragging && std::fabs(totalDelta) > Dp(10.0f)) {
                        s_ScrollIsDragging = true;
                    }
                    if (s_ScrollIsDragging) {
                        // 1:1 绝对锚点映射，彻底消除帧间增量累积抽搐！
                        s_ScrollY[s_ActiveTab] = s_ScrollStartYVal - totalDelta;
                        float dy = mp.y - s_ScrollLastY;
                        s_ScrollLastY = mp.y;
                        float instVel = -dy / std::max(dt, 0.012f);
                        s_ScrollVel = Lerp(s_ScrollVel, instVel, 0.25f);
                    }
                }
                if (s_ScrollActive && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                    s_ScrollActive = false;
                }
                if (inScrollView && std::fabs(ImGui::GetIO().MouseWheel) > 0.01f) {
                    s_ScrollY[s_ActiveTab] -= ImGui::GetIO().MouseWheel * Dp(34.0f);
                    s_ScrollVel = 0.0f;
                }
            } else {
                s_ScrollActive = false;
                s_ScrollIsDragging = false;
                s_ScrollVel = 0.0f;
            }
            s_AnySliderDragging = false;
            s_AnyControlHitFrame = false;

            float curMax = s_MaxScroll[s_ActiveTab];
            float overLim = Dp(26.0f);
            if (!s_ScrollActive) {
                if (std::fabs(s_ScrollVel) > 2.0f) {
                    s_ScrollY[s_ActiveTab] += s_ScrollVel * dt;
                    s_ScrollVel *= std::pow(0.18f, dt);
                } else {
                    s_ScrollVel = 0.0f;
                }
                // 柔和橡皮筋回弹（丝滑不死板）
                if (s_ScrollY[s_ActiveTab] < 0.0f) {
                    s_ScrollY[s_ActiveTab] = Lerp(s_ScrollY[s_ActiveTab], 0.0f, Clamp01(dt * 12.0f));
                    s_ScrollVel *= 0.65f;
                    if (s_ScrollY[s_ActiveTab] > -0.5f) s_ScrollY[s_ActiveTab] = 0.0f;
                } else if (s_ScrollY[s_ActiveTab] > curMax) {
                    s_ScrollY[s_ActiveTab] = Lerp(s_ScrollY[s_ActiveTab], curMax, Clamp01(dt * 12.0f));
                    s_ScrollVel *= 0.65f;
                    if (s_ScrollY[s_ActiveTab] < curMax + 0.5f) s_ScrollY[s_ActiveTab] = curMax;
                }
            } else {
                s_ScrollY[s_ActiveTab] = std::clamp(s_ScrollY[s_ActiveTab], -overLim, curMax + overLim);
            }

            dl->PushClipRect(viewA, viewB, true);

            float cx0 = viewA.x + Dp(10.0f) * sc;
            float cw  = std::max(40.0f, (viewB.x - viewA.x) - Dp(20.0f) * sc);
            float rg  = Dp(6.5f) * sc;
            float ch  = Dp(38.0f) * sc;
            float cy0 = viewA.y + Dp(4.0f) * sc + pageOffsetY - s_ScrollY[s_ActiveTab];
            float contentStartY = cy0;

            auto pairWidth = [&](float fullW) {
                return Lerp(fullW, (fullW - rg) * 0.5f, twoColT);
            };
            auto placePair = [&](float rowY, float itemH, auto&& drawA, auto&& drawB) {
                float pw = pairWidth(cw);
                float bx = Lerp(cx0, cx0 + pw + rg, twoColT);
                float by = Lerp(rowY + itemH + rg, rowY, twoColT);
                drawA(ImVec2(cx0, rowY), ImVec2(cx0 + pw, rowY + itemH));
                drawB(ImVec2(bx, by), ImVec2(bx + pw, by + itemH));
                return rowY + Lerp((itemH + rg) * 2.0f, itemH + rg, twoColT);
            };

            bool allowHits = !AnyMenuOpen() && !inBottomTab;
            bool drewTheme = false, drewAccent = false, drewNav = false, drew3D = false, drew3DReset = false;

            if (s_ActiveTab == 0) {
                cy0 = placePair(cy0, Dp(34.0f) * sc,
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxButton("btn_n", "恢复默认", a, b, th)) {
                            s_BlurRadius = 100; s_WinCornerDp = 40.0f; s_GlassOpacity = 0.0f;
                            s_Light = false; s_AccentIdx = 0; s_BlurEnabled = true; s_DynamicBlur = true;
                            s_IslandScale = 1.45f; s_IslandWave = true; s_IslandRecDot = true;
                            ReapplyGlassTheme(); MarkCfgDirty();
                            PushNotice("已恢复默认参数");
                        }
                    },
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxButton("btn_r", s_RightExpanded ? "收起参数栏" : "展开参数栏", a, b, th)) {
                            s_RightExpanded = !s_RightExpanded; MarkCfgDirty();
                        }
                    });
                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("sw_i", "常驻胶囊", &s_IslandAlways, a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("sw_fps", "显示帧率", &s_ShowFps, a, b, th, pageAlpha, cardR, allowHits); });

                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("sw_w", "波浪组件", &s_IslandWave, a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("sw_rd", "录屏红点", &s_IslandRecDot, a, b, th, pageAlpha, cardR, allowHits); });

            } else if (s_ActiveTab == 1) {
                SetupThemeMenu();
                DrawNativeMenuRow(s_MenuTheme, "外观主题", s_Light ? "浅色玻璃" : "深色玻璃",
                                  false, ImVec4(0,0,0,0), ImVec2(cx0, cy0), ImVec2(cx0 + cw, cy0 + ch), th, pageAlpha, cardR);
                drewTheme = true;
                cy0 += ch + rg;

                SetupAccentMenu();
                DrawNativeMenuRow(s_MenuAccent, "主题配色", AccentName(s_AccentIdx),
                                  true, AccentColor(), ImVec2(cx0, cy0), ImVec2(cx0 + cw, cy0 + ch), th, pageAlpha, cardR);
                drewAccent = true;
                cy0 += ch + rg;

                SetupNavMenu();
                DrawNativeMenuRow(s_MenuNav, "导航样式", s_TabLayout == 1 ? "底部横栏" : "侧边竖栏",
                                  false, ImVec4(0,0,0,0), ImVec2(cx0, cy0), ImVec2(cx0 + cw, cy0 + ch), th, pageAlpha, cardR);
                drewNav = true;
                cy0 += ch + rg;

                DrawBgModePicker(ImVec2(cx0, cy0), cw, Dp(56.0f) * sc, th, pageAlpha);
                cy0 += Dp(56.0f) * sc + rg;

                Setup3DMenu();
                DrawNativeMenuRow(s_Menu3D, "3D 悬浮窗", Mode3DName(s_3DMode),
                                  false, ImVec4(0,0,0,0), ImVec2(cx0, cy0), ImVec2(cx0 + cw, cy0 + ch), th, pageAlpha, cardR);
                drew3D = true;
                cy0 += ch + rg;

                Setup3DResetMenu();
                DrawNativeMenuRow(s_Menu3DReset, "3D 自动复原", Reset3DName(s_3DResetMode),
                                  false, ImVec4(0,0,0,0), ImVec2(cx0, cy0), ImVec2(cx0 + cw, cy0 + ch), th, pageAlpha, cardR);
                drew3DReset = true;
                cy0 += ch + rg;

                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.0f%%", s_IslandScale * 100.0f);
                DrawLgxSlider("ap_is", "灵动岛大小", buf, &s_IslandScale, 0.70f, 1.45f, 0.05f, ImVec2(cx0, cy0 + Dp(3.0f)), cw, th, pageAlpha);
                cy0 += Dp(46.0f) * sc + rg;

                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("ap_b", "高斯模糊", &s_BlurEnabled, a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("ap_db", "动态模糊", &s_DynamicBlur, a, b, th, pageAlpha, cardR, allowHits); });
            } else if (s_ActiveTab == 2) {
                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("rg_f", "显示帧率", &s_ShowFps, a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) {
                        char buf[32];
                        std::snprintf(buf, sizeof(buf), "%.0f FPS", ImGui::GetIO().Framerate);
                        DrawLgxCard(a, b, cardR, th);
                        float cfs = Dp(12.2f) * sc;
                        dl->AddText(ImGui::GetFont(), cfs, ImVec2(a.x + Dp(11.0f), a.y + (ch - cfs) * 0.5f), U32(th.content, pageAlpha), "实时帧率");
                        ImVec2 vs = ImGui::GetFont()->CalcTextSizeA(cfs, FLT_MAX, 0.0f, buf);
                        dl->AddText(ImGui::GetFont(), cfs, ImVec2(b.x - Dp(11.0f) - vs.x, a.y + (ch - cfs) * 0.5f), U32(th.green, pageAlpha), buf);
                    });

                // 拖动条永远一行一个满宽！
                char buf[32];
                std::snprintf(buf, sizeof(buf), "%.0f%%", s_IslandScale * 100.0f);
                DrawLgxSlider("rg_is", "灵动岛大小", buf, &s_IslandScale, 0.70f, 1.45f, 0.05f, ImVec2(cx0, cy0 + Dp(3.0f)), cw, th, pageAlpha);
                cy0 += Dp(46.0f) * sc + rg;

                float br = (float)s_BlurRadius;
                std::snprintf(buf, sizeof(buf), "%d", s_BlurRadius);
                DrawLgxSlider("rg_br", "模糊半径", buf, &br, 20.0f, 240.0f, 10.0f, ImVec2(cx0, cy0 + Dp(3.0f)), cw, th, pageAlpha);
                s_BlurRadius = (int)br;
                cy0 += Dp(46.0f) * sc + rg;

                std::snprintf(buf, sizeof(buf), "%.0f", s_WinCornerDp);
                DrawLgxSlider("rg_cr", "窗口圆角", buf, &s_WinCornerDp, 10.0f, 40.0f, 5.0f, ImVec2(cx0, cy0 + Dp(3.0f)), cw, th, pageAlpha);
                cy0 += Dp(46.0f) * sc + rg;

            } else {
                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxSwitchCard("ot_p", "防录屏", &permeate_record, a, b, th, pageAlpha, cardR, allowHits)) {
                            permeate_record_ini = true;
                            PushNotice(permeate_record ? "防录屏已开启" : "防录屏已关闭");
                        }
                    },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("ot_i", "常驻胶囊", &s_IslandAlways, a, b, th, pageAlpha, cardR, allowHits); });

                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("ot_w", "波浪组件", &s_IslandWave, a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("ot_rd", "录屏红点", &s_IslandRecDot, a, b, th, pageAlpha, cardR, allowHits); });

                {
                    char recBtnTxt[48];
                    if (s_RecActive) {
                        int totSec = (int)s_RecElapsed;
                        std::snprintf(recBtnTxt, sizeof(recBtnTxt), "停止录屏 %02d:%02d", totSec / 60, totSec % 60);
                    } else {
                        std::snprintf(recBtnTxt, sizeof(recBtnTxt), "开始录屏");
                    }
                    if (DrawLgxButton("ot_rec", recBtnTxt,
                                      ImVec2(cx0, cy0), ImVec2(cx0 + cw, cy0 + Dp(38.0f) * sc),
                                      th, s_RecActive)) {
                        if (s_RecActive) StopScreenRecord(false);
                        else StartScreenRecord();
                    }
                    cy0 += Dp(38.0f) * sc + rg;
                }

                {
                    ImVec2 pa(cx0, cy0), pb(cx0 + cw, cy0 + Dp(30.0f) * sc);
                    DrawLgxCard(pa, pb, cardR, th);
                    float pfs = Dp(11.6f) * sc;
                    dl->AddText(ImGui::GetFont(), pfs, ImVec2(pa.x + Dp(11.0f), pa.y + (pb.y - pa.y - pfs) * 0.5f),
                                U32(th.secondary, pageAlpha), "保存位置");
                    const char* pathTxt = "/sdcard/Movies/ScreenRec";
                    ImVec2 pts = ImGui::GetFont()->CalcTextSizeA(pfs, FLT_MAX, 0.0f, pathTxt);
                    dl->AddText(ImGui::GetFont(), pfs, ImVec2(pb.x - Dp(11.0f) - pts.x, pa.y + (pb.y - pa.y - pfs) * 0.5f),
                                U32(th.content, pageAlpha), pathTxt);
                    cy0 += Dp(30.0f) * sc + rg;
                }

                // --- 滚动测试占位功能 ---
                static bool  s_DemoSw[12] = {true, false, true, false, false, true, false, true, false, false, true, false};
                static float s_DemoVal1 = 65.0f;
                static float s_DemoVal2 = 30.0f;
                char dbuf[32];

                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_0", "示例开关 01", &s_DemoSw[0], a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_1", "示例开关 02", &s_DemoSw[1], a, b, th, pageAlpha, cardR, allowHits); });
                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_2", "示例开关 03", &s_DemoSw[2], a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_3", "示例开关 04", &s_DemoSw[3], a, b, th, pageAlpha, cardR, allowHits); });

                std::snprintf(dbuf, sizeof(dbuf), "%.0f%%", s_DemoVal1);
                DrawLgxSlider("dm_sl1", "示例滑块 A", dbuf, &s_DemoVal1, 0.0f, 100.0f, 5.0f, ImVec2(cx0, cy0 + Dp(3.0f)), cw, th, pageAlpha);
                cy0 += Dp(50.0f) * sc;

                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_4", "示例开关 05", &s_DemoSw[4], a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_5", "示例开关 06", &s_DemoSw[5], a, b, th, pageAlpha, cardR, allowHits); });
                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_6", "示例开关 07", &s_DemoSw[6], a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_7", "示例开关 08", &s_DemoSw[7], a, b, th, pageAlpha, cardR, allowHits); });

                std::snprintf(dbuf, sizeof(dbuf), "%.0f", s_DemoVal2);
                DrawLgxSlider("dm_sl2", "示例滑块 B", dbuf, &s_DemoVal2, 0.0f, 100.0f, 5.0f, ImVec2(cx0, cy0 + Dp(3.0f)), cw, th, pageAlpha);
                cy0 += Dp(50.0f) * sc;

                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_8", "示例开关 09", &s_DemoSw[8], a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_9", "示例开关 10", &s_DemoSw[9], a, b, th, pageAlpha, cardR, allowHits); });
                cy0 = placePair(cy0, ch,
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_10", "示例开关 11", &s_DemoSw[10], a, b, th, pageAlpha, cardR, allowHits); },
                    [&](ImVec2 a, ImVec2 b) { DrawLgxSwitchCard("dm_11", "示例开关 12", &s_DemoSw[11], a, b, th, pageAlpha, cardR, allowHits); });
                cy0 = placePair(cy0, Dp(34.0f) * sc,
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxButton("dm_b1", "示例按钮 A", a, b, th)) PushNotice("点击了示例按钮 A");
                    },
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxButton("dm_b2", "示例按钮 B", a, b, th)) PushNotice("点击了示例按钮 B");
                    });


                cy0 = placePair(cy0, Dp(36.0f) * sc,
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxButton("ot_h", "隐藏悬浮窗", a, b, th)) {
                            s_WinVisible = false;
                            PushNotice("悬浮窗已隐藏");
                        }
                    },
                    [&](ImVec2 a, ImVec2 b) {
                        if (DrawLgxButton("ot_e", "退出悬浮窗", a, b, th, true)) {
                            StopScreenRecord(true);
                            SaveConfigNow(); if (main_thread_flag) *main_thread_flag = false;
                        }
                    });
            }

            float extraBotPad = (layoutT > 0.35f) ? Dp(62.0f) * sc : Dp(10.0f) * sc;
            float totalContentH = (cy0 - contentStartY) + extraBotPad;
            s_MaxScroll[s_ActiveTab] = std::max(0.0f, totalContentH - viewH);

            dl->PopClipRect();

            // ============ 3. 右侧参数栏 ============
            if (rightP > 0.01f) {
                ImVec2 ra(mb.x + rGap * sc, wp.y);
                ImVec2 rb(wp.x + ws.x, wp.y + ws.y);
                dl->PushClipRect(ra, rb, true);
                DrawLgxRailPanel(ra, rb, outerR, visualAlpha * rightP, th);
                AddTextCentered(dl, ra, ImVec2(ra.x + fullRW * sc, ra.y + Dp(36.0f) * sc),
                                U32(th.content, visualAlpha * rightP), "参数调节", Dp(13.8f) * sc);

                float rx = ra.x + Dp(12.0f) * sc;
                float rw = (fullRW - Dp(24.0f)) * sc;
                float ry = ra.y + Dp(48.0f) * sc;
                char buf[32];

                float br = (float)s_BlurRadius;
                std::snprintf(buf, sizeof(buf), "%d", s_BlurRadius);
                DrawLgxSlider("r_br", "模糊半径", buf, &br, 20.0f, 240.0f, 10.0f, ImVec2(rx, ry), rw, th, visualAlpha * rightP);
                s_BlurRadius = (int)br;
                ry += Dp(56.0f) * sc;

                std::snprintf(buf, sizeof(buf), "%.0f", s_WinCornerDp);
                DrawLgxSlider("r_cr", "窗口圆角", buf, &s_WinCornerDp, 10.0f, 40.0f, 5.0f, ImVec2(rx, ry), rw, th, visualAlpha * rightP);
                ry += Dp(56.0f) * sc;


                std::snprintf(buf, sizeof(buf), "%.0f%%", s_IslandScale * 100.0f);
                DrawLgxSlider("r_is", "灵动岛大小", buf, &s_IslandScale, 0.70f, 1.45f, 0.05f, ImVec2(rx, ry), rw, th, visualAlpha * rightP);
                dl->PopClipRect();
            }

            // 原生 lgx::PopMenu 液态玻璃下拉弹层绘制（在宿主顶层）
            if (drewTheme || s_MenuTheme.isOpen()) {
                s_MenuTheme.drawOverlay();
                if (s_MenuTheme.activated == 0) {
                    s_Light = false; s_MenuTheme.cursorRow = 0; ReapplyGlassTheme(); MarkCfgDirty(); PushNotice("主题:深色玻璃");
                } else if (s_MenuTheme.activated == 1) {
                    s_Light = true; s_MenuTheme.cursorRow = 1; ReapplyGlassTheme(); MarkCfgDirty(); PushNotice("主题:浅色玻璃");
                }
            }
            if (drewAccent || s_MenuAccent.isOpen()) {
                s_MenuAccent.drawOverlay();
                if (s_MenuAccent.activated >= 0 && s_MenuAccent.activated < 4) {
                    s_AccentIdx = s_MenuAccent.activated;
                    s_MenuAccent.cursorRow = s_AccentIdx; MarkCfgDirty();
                    char msg[64];
                    std::snprintf(msg, sizeof(msg), "配色:%s", AccentName(s_AccentIdx));
                    PushNotice(msg);
                }
            }
            if (drewNav || s_MenuNav.isOpen()) {
                s_MenuNav.drawOverlay();
                if (s_MenuNav.activated == 0) {
                    s_TabLayout = 0; s_MenuNav.cursorRow = 0; MarkCfgDirty(); PushNotice("导航栏:侧边竖栏");
                } else if (s_MenuNav.activated == 1) {
                    s_TabLayout = 1; s_MenuNav.cursorRow = 1; MarkCfgDirty(); PushNotice("导航栏:底部横栏");
                }
            }
            if (drew3D || s_Menu3D.isOpen()) {
                s_Menu3D.drawOverlay();
                if (s_Menu3D.activated >= 0 && s_Menu3D.activated <= 2) {
                    s_3DMode = s_Menu3D.activated;
                    s_Menu3D.cursorRow = s_3DMode;
                    if (s_3DMode == 0) { s_3DTargetYaw = 0.0f; s_3DTargetPitch = 0.0f; } else if (s_3DMode == 2) { s_RootGyroHasBase = false; }
                    MarkCfgDirty();
                    char msg[64];
                    std::snprintf(msg, sizeof(msg), "3D模式:%s", Mode3DName(s_3DMode));
                    PushNotice(msg);
                }
            }
            if (drew3DReset || s_Menu3DReset.isOpen()) {
                s_Menu3DReset.drawOverlay();
                if (s_Menu3DReset.activated >= 0 && s_Menu3DReset.activated <= 2) {
                    s_3DResetMode = s_Menu3DReset.activated;
                    s_Menu3DReset.cursorRow = s_3DResetMode;
                    s_3DIdleTimer = 0.0f;
                    MarkCfgDirty();
                    char msg[64];
                    std::snprintf(msg, sizeof(msg), "3D复原:%s", Reset3DName(s_3DResetMode));
                    PushNotice(msg);
                }
            }
        }

        ImGui::End();
        ImGui::PopStyleColor();
        ImGui::PopStyleVar(2);

        // ============ 4. 独立悬浮底部 lgx::TabStrip（加四周安全留白，绝不截断！）============
        if (showBottomBar && openClamped > 0.25f) {
            float pad = Dp(20.0f);
            ImGui::SetNextWindowPos(ImVec2(bBarPos.x - pad, bBarPos.y - pad), ImGuiCond_Always);
            ImGui::SetNextWindowSize(ImVec2(bBarSize.x + pad * 2.0f, bBarSize.y + pad * 2.0f), ImGuiCond_Always);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
            ImGui::Begin("##floating_tab_win", nullptr,
                         ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                         ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav);
            ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
            const int vtxStartTab = ImGui::GetWindowDrawList()->VtxBuffer.Size;

            s_BottomTabs.titles[0]   = "首页";
            s_BottomTabs.titles[1]   = "外观";
            s_BottomTabs.titles[2]   = "调节";
            s_BottomTabs.titles[3]   = "其他";
            s_BottomTabs.painters[0] = LgxIconHome;
            s_BottomTabs.painters[1] = LgxIconSun;
            s_BottomTabs.painters[2] = LgxIconSliders;
            s_BottomTabs.painters[3] = LgxIconGrid;
            s_BottomTabs.tabCount    = 4;
            s_BottomTabs.iconSizeDp = 28.0f;
            s_BottomTabs.labelSizeDp = 15.0f;
            s_BottomTabs.accentColor = AccentArgb();
            if (s_BottomTabs.activeIndex != s_ActiveTab && !s_BottomTabs.changed) {
                s_BottomTabs.select(s_ActiveTab, true);
            }
            s_BottomTabs.draw(lgx::Box(bBarPos.x, bBarPos.y, bBarPos.x + bBarSize.x, bBarPos.y + bBarSize.y));
            if (s_BottomTabs.changed) {
                s_ActiveTab = s_BottomTabs.activeIndex;
                s_ScrollActive = false;
                s_ScrollIsDragging = false;
                s_ScrollVel = 0.0f;
                s_MenuTheme.setOpen(false, false);
                s_MenuAccent.setOpen(false, false);
                s_MenuNav.setOpen(false, false);
    s_Menu3D.setOpen(false, false);
    s_Menu3DReset.setOpen(false, false);
                s_PageAnimSpring.val = 0.0f;
                s_PageAnimSpring.vel = 0.0f;
            }

            ImGui::End();
            ImGui::PopStyleColor();
            ImGui::PopStyleVar(2);
        }
    }

#ifdef NOROOT_BUILD
    g_nrMenuVisible = s_WinVisible;
    if (drawWindow) {
        g_nrMenuX = blurX;
        g_nrMenuY = blurY;
        g_nrMenuW = blurW;
        g_nrMenuH = blurH;
    } else {
        g_nrMenuW = 0.0f;
        g_nrMenuH = 0.0f;
    }
    if (drawWindow) {
        int dynBoost = s_DynamicBlur ? (int)std::min(70.0f, s_MotionSpeed * 22.0f) : 0;
        g_nrBlurActive   = s_BlurEnabled;
        g_nrBlurX        = blurX;
        g_nrBlurY        = blurY;
        g_nrBlurW        = blurW;
        g_nrBlurH        = blurH;
        g_nrBlurR        = Dp(s_WinCornerDp) * std::clamp(openEase, 0.30f, 1.0f);
        g_nrBlurLight    = s_Light;
        g_nrBlurRadius   = std::clamp(s_BlurRadius + dynBoost, 20, 250);
        g_nrGlassOpacity = s_GlassOpacity;
    } else {
        g_nrBlurActive = false;
    }
#endif
    if (g_Blurred) {
        if (drawWindow && s_BgMode == 0) {
            int dynBoost = s_DynamicBlur ? (int)std::min(70.0f, s_MotionSpeed * 22.0f) : 0;
            int effBlur  = std::clamp(s_BlurRadius + dynBoost, 20, 250);
            float effR   = Dp(s_WinCornerDp) * std::clamp(openEase, 0.30f, 1.0f);
            g_Blurred->UpdateBlurWindow(ImVec2(blurX, blurY), ImVec2(blurW, blurH),
                                        effR, true, effBlur);
        } else if (s_WarmupFrames >= 2) {
            g_Blurred->UpdateBlurWindow(ImVec2(0, 0), ImVec2(0, 0), 0.0f, false, 0);
        }
    }

    My_Vector2 obsPos[2], obsSize[2];
    int obsCount = 0;
    if (drawWindow) {
        obsPos[obsCount]  = {blurX, blurY};
        obsSize[obsCount] = {blurW, blurH};
        obsCount++;
    }
    float safeTop = isLandscape ? Dp(26.0f) : Dp(42.0f);
    obsPos[obsCount]  = {(realW - s_IslandCurW) * 0.5f, safeTop};
    obsSize[obsCount] = {s_IslandCurW, s_IslandCurH + Dp(20.0f)};
    obsCount++;
    if (drawWindow) {
        ImGui::GetForegroundDrawList()->AddCallback(m3d::EndCb, nullptr);
        ImGui::GetForegroundDrawList()->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
    }
    DrawDynamicIsland(realW, isLandscape, th, dt);
    Touch::SetTouchObstacle(obsPos, obsSize, obsCount);
}
