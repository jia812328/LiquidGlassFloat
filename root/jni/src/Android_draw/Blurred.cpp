#include "native_surface/Blurred.h"
#include "Android_draw/draw.h"

bool Blurred::InitBlurEGL()
{
    if (this->m_blur_display != EGL_NO_DISPLAY && this->m_blur_context != EGL_NO_CONTEXT && this->m_blur_config)
    {
        return true;
    }

    const EGLint attribs[] = {
        EGL_BLUE_SIZE, 8,
        EGL_GREEN_SIZE, 8,
        EGL_RED_SIZE, 8,
        EGL_ALPHA_SIZE, 8,
        EGL_DEPTH_SIZE, 16,
        EGL_RENDERABLE_TYPE, EGL_OPENGL_ES3_BIT,
        EGL_SURFACE_TYPE, EGL_WINDOW_BIT,
        EGL_NONE
    };
    
    this->m_blur_display = eglGetDisplay(EGL_DEFAULT_DISPLAY);
    if (this->m_blur_display == EGL_NO_DISPLAY) return false;
    if (!eglInitialize(this->m_blur_display, nullptr, nullptr)) return false;
    
    EGLint numConfigs = 0;
    if (!eglChooseConfig(this->m_blur_display, attribs, &this->m_blur_config, 1, &numConfigs) || numConfigs <= 0) 
        return false;
    if (!eglGetConfigAttrib(this->m_blur_display, this->m_blur_config, EGL_NATIVE_VISUAL_ID, &this->m_blur_format)) 
        return false;
    
    const EGLint contextAttribs[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    this->m_blur_context = eglCreateContext(this->m_blur_display, this->m_blur_config, EGL_NO_CONTEXT, contextAttribs);
    return this->m_blur_context != EGL_NO_CONTEXT;
}

void Blurred::ClearBlurSurface()
{
    if (this->m_blur_display == EGL_NO_DISPLAY || this->m_blur_context == EGL_NO_CONTEXT || this->m_blur_surface == EGL_NO_SURFACE)
            return;

    EGLDisplay prevDisplay = eglGetCurrentDisplay();
    EGLContext prevContext = eglGetCurrentContext();
    EGLSurface prevDraw = eglGetCurrentSurface(EGL_DRAW);
    EGLSurface prevRead = eglGetCurrentSurface(EGL_READ);

    eglMakeCurrent(this->m_blur_display, this->m_blur_surface, this->m_blur_surface, this->m_blur_context);

    glViewport(0, 0, this->m_blur_width, this->m_blur_height);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(this->m_BlurColor[0], this->m_BlurColor[1], this->m_BlurColor[2], this->m_BlurSurfaceAlpha);
    glClear(GL_COLOR_BUFFER_BIT);
    eglSwapBuffers(this->m_blur_display, this->m_blur_surface);

    if (prevDisplay != EGL_NO_DISPLAY)
        eglMakeCurrent(prevDisplay, prevDraw, prevRead, prevContext);
    else
        eglMakeCurrent(this->m_blur_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
}

bool Blurred::EnsureBlurWindow(int width, int height)
{
    if (width <= 0 || height <= 0 || !this->InitBlurEGL()) return false;
    if (this->m_blur_window && this->m_blur_surface != EGL_NO_SURFACE && this->m_blur_width == width && this->m_blur_height == height)
        return true;

    this->DestroyBlurWindow();

    this->m_blur_window = android::ANativeWindowCreator::Create("AImGuiBlur", width, height, permeate_record);
    if (!this->m_blur_window) return false;

    ANativeWindow_acquire(this->m_blur_window);
    ANativeWindow_setBuffersGeometry(this->m_blur_window, width, height, this->m_blur_format);

    this->m_blur_surface = eglCreateWindowSurface(this->m_blur_display, this->m_blur_config, this->m_blur_window, nullptr);
    if (this->m_blur_surface == EGL_NO_SURFACE) {
        this->DestroyBlurWindow();
        return false;
    }

    this->m_blur_width = width;
    this->m_blur_height = height;

    android::ANativeWindowCreator::SetLayer(this->m_blur_window, this->m_BlurLayer);
    android::ANativeWindowCreator::SetPosition(this->m_blur_window, this->m_BlurHiddenPos, this->m_BlurHiddenPos);

    this->ClearBlurSurface();
    return true;
}

void Blurred::HideBlurWindow()
{
    if (!this->m_blur_window) return;
    android::ANativeWindowCreator::SetAlpha(this->m_blur_window, 0.0f);
    android::ANativeWindowCreator::SetCrop(this->m_blur_window, 0, 0, 0, 0);
    android::ANativeWindowCreator::SetCornerRadius(this->m_blur_window, 0.0f);
    android::ANativeWindowCreator::SetBackgroundBlurRadius(this->m_blur_window, 0);
    android::ANativeWindowCreator::SetBlurRegions(this->m_blur_window, {});
    android::ANativeWindowCreator::SetPosition(this->m_blur_window, this->m_BlurHiddenPos, this->m_BlurHiddenPos);
}

void Blurred::DestroyBlurWindow()
{
    if (this->m_blur_display != EGL_NO_DISPLAY && this->m_blur_surface != EGL_NO_SURFACE) {
        eglDestroySurface(this->m_blur_display, this->m_blur_surface);
        this->m_blur_surface = EGL_NO_SURFACE;
    }
    if (this->m_blur_window) {
        ANativeWindow_release(this->m_blur_window);
        android::ANativeWindowCreator::Destroy(this->m_blur_window);
        this->m_blur_window = nullptr;
    }
    this->m_blur_width = this->m_blur_height = 0;
}

void Blurred::ShutdownBlur()
{
    this->DestroyBlurWindow();
    if (this->m_blur_display != EGL_NO_DISPLAY && this->m_blur_context != EGL_NO_CONTEXT) {
        eglDestroyContext(this->m_blur_display, this->m_blur_context);
        this->m_blur_context = EGL_NO_CONTEXT;
    }
    if (this->m_blur_display != EGL_NO_DISPLAY) {
        eglTerminate(this->m_blur_display);
        this->m_blur_display = EGL_NO_DISPLAY;
    }
    this->m_blur_config = nullptr;
    this->m_blur_format = 0;
}

void Blurred::SetTheme(bool light)
{
    this->m_BlurSurfaceAlpha = light ? (30.0f / 255.0f) : (72.0f / 255.0f);
    if (light) {
        this->m_BlurColor[0] = this->m_BlurColor[1] = this->m_BlurColor[2] = 1.0f;
    } else {
        this->m_BlurColor[0] = 0.045f;
        this->m_BlurColor[1] = 0.050f;
        this->m_BlurColor[2] = 0.070f;
    }
    if (this->m_blur_surface != EGL_NO_SURFACE) this->ClearBlurSurface();
}

void Blurred::SetSkipScreenshot(bool skip)
{
    if (!this->m_blur_window) return;
    android::ANativeWindowCreator::ToggleSecureFlag(this->m_blur_window, skip);
}

void Blurred::UpdateBlurWindow(const ImVec2& pos, const ImVec2& size, float radius, bool enabled, int blurStrength)
{
    if (!enabled || size.x < 1 || size.y < 1) {
        this->HideBlurWindow();
        return;
    }

    int w = (int)round(size.x);
    int h = (int)round(size.y);
    
    // 【核心修复】：获取当前设备的屏幕物理尺寸
    auto display = android::ANativeWindowCreator::GetDisplayInfo();
    // 取长宽中的最大值作为正方形画布的边长，这样就算手机横竖屏旋转也绝对够用
    int max_size = display.width > display.height ? display.width : display.height;
    if (max_size < 1) max_size = 3000; // 兜底保护，万一获取失败直接给 3000x3000

    // 向底层申请一个【超大固定尺寸】的画布。
    // 由于尺寸一直等于 max_size，这里永远会直接 return true，彻底告别销毁重建引发的闪烁！
    if (!this->EnsureBlurWindow(max_size, max_size)) return;

    android::ANativeWindowCreator::SetLayer(this->m_blur_window, this->m_BlurLayer);
    android::ANativeWindowCreator::SetPosition(this->m_blur_window, (int)round(pos.x), (int)round(pos.y));
    
    // 【核心修复】：使用 Crop (裁剪) API，从我们庞大的透明画布中，精确切出 ImGui 窗口的大小
    android::ANativeWindowCreator::SetCrop(this->m_blur_window, 0, 0, w, h);
    
    android::ANativeWindowCreator::SetCornerRadius(this->m_blur_window, radius);
    android::ANativeWindowCreator::SetAlpha(this->m_blur_window, this->m_BlurSurfaceAlpha);
    android::ANativeWindowCreator::SetBlurRegions(this->m_blur_window, {});
    android::ANativeWindowCreator::SetBackgroundBlurRadius(this->m_blur_window, blurStrength);
}


std::unique_ptr<Blurred> g_Blurred{std::make_unique<Blurred>()};