#pragma once
#include <cstdint>
#include <climits>
#include "ANativeWindowCreator.h"
#include <EGL/egl.h>
#include <GLES3/gl3.h>
#include "imgui.h"

class Blurred
{
private:

    static constexpr int32_t m_BlurLayer{INT_MAX - 8};
    static constexpr float m_BlurHiddenPos{-32768.0f};
    float m_BlurSurfaceAlpha{30.0f / 255.0f};   // 磨砂层浓度（主题可切换）
    float m_BlurColor[3]{1.0f, 1.0f, 1.0f};    // 磨砂层底色（浅=白 / 深=深灰）
    
    ANativeWindow* m_blur_window;
    EGLDisplay m_blur_display;
    EGLContext m_blur_context;
    EGLSurface m_blur_surface;
    EGLConfig  m_blur_config;
    EGLint m_blur_format;
    int m_blur_width;
    int m_blur_height;
    
    bool InitBlurEGL();
    void ClearBlurSurface();
    bool EnsureBlurWindow(int width, int height);
    
    void DestroyBlurWindow();
    void HideBlurWindow();
    
    void ShutdownBlur();

public:
    void UpdateBlurWindow(const ImVec2& pos, const ImVec2& size, float radius, bool enabled, int blurStrength);
    // 浅色/深色主题切换：同时改磨砂层底色与浓度，并重刷一次 surface
    void SetTheme(bool light);
    // 同步防录屏标志位（eSkipScreenshot），与主悬浮窗保持一致
    void SetSkipScreenshot(bool skip);
    
    Blurred() : m_blur_window(nullptr), m_blur_display(EGL_NO_DISPLAY), m_blur_context(EGL_NO_CONTEXT), m_blur_surface(EGL_NO_SURFACE), m_blur_config(nullptr), m_blur_format(0), m_blur_width(0), m_blur_height(0)
    {
        this->ShutdownBlur();
    }
    
};

extern std::unique_ptr<Blurred> g_Blurred;