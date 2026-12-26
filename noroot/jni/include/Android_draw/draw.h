// ============================================================
//  draw.h  —  绘制模块头文件
//  声明全局变量与函数，供 main.cpp 和 draw_Gui.cpp 共用
// ============================================================

#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <memory>

#include "imgui.h"
#include "imgui_internal.h"
#include "native_surface/ANativeWindowCreator.h"
#include "AndroidImgui.h"
#include "TouchHelperA.h"

// ---- 全局对象 ----
extern std::unique_ptr<AndroidImgui> graphics;      // 渲染管理器
extern ANativeWindow *window;                        // 悬浮窗句柄
extern android::ANativeWindowCreator::DisplayInfo displayInfo; // 屏幕信息
extern ImGuiWindow *g_window;                        // 当前窗口

// ---- 屏幕尺寸 ----
extern int abs_ScreenX, abs_ScreenY;                 // 绝对屏幕宽/高
extern int native_window_screen_x, native_window_screen_y; // 悬浮窗宽/高

// ---- 录制穿透 ----
struct Last_ImRect
{
    float Pos_x, Pos_y;
    float Size_x, Size_y;
};
extern struct Last_ImRect LastCoordinate;            // 上次窗口位置（重建窗口时恢复）
extern bool permeate_record;                         // 录制穿透状态
extern bool permeate_record_ini;                     // 是否刚切换录制穿透

// ---- 函数声明 ----
extern void screen_config();                         // 获取屏幕信息
extern void drawBegin();                             // 每帧预处理
extern void Layout_tick_UI(bool *running);            // 绘制 UI
extern void init_My_drawdata();                      // 加载字体 & 样式