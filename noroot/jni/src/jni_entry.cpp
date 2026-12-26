// ============================================================
//  jni_entry.cpp — 免Root 原版 ImGui + LiquidGlass-Cpp 实时背景折射核心 (v3.5)
//  - 单窗口架构：彻底零残留、零双框、零透屏
//  - 缓存式 1/4 分辨率真双通道可分离高斯模糊 FBO：零马赛克、零重影、极速流畅
//  - 完整保存/恢复所有 GL 状态，杜绝头像/指示器丢失
// ============================================================
#include <jni.h>
#include <android/log.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <mutex>
#include <queue>
#include <string>
#include <unistd.h>

#include "draw.h"
#include "Android_draw/glasmio_glass.h"
#include "glass/GlassBackend.h"
#include "ytbl/GlassUI.h"
#include "font.h"
#include "native_surface/Blurred.h"
#include "imgui_impl_opengl3.h"
#include "stb_image.h"
#include "picture/menu_bg_data.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "AKUN_NR", __VA_ARGS__)

// ---- Stubs for Root-only globals referenced by draw_Gui.cpp ----
int  abs_ScreenX = 0, abs_ScreenY = 0;
int  native_window_screen_x = 0, native_window_screen_y = 0;
bool permeate_record = false;
bool permeate_record_ini = false;
struct Last_ImRect LastCoordinate = {0, 0, 0, 0};
std::unique_ptr<AndroidImgui> graphics = nullptr;
ANativeWindow *window = nullptr;
android::ANativeWindowCreator::DisplayInfo displayInfo = {};
ImGuiWindow *g_window = nullptr;
std::unique_ptr<Blurred> g_Blurred = nullptr;

void Blurred::UpdateBlurWindow(const ImVec2&, const ImVec2&, float, bool, int) {}
void Blurred::SetTheme(bool) {}

extern "C" TextureInfo noroot_load_texture_mem(void* data, int size) {
    TextureInfo info = {0};
    if (!data || size <= 0) return info;
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load_from_memory(reinterpret_cast<const unsigned char*>(data), size, &w, &h, &ch, 4);
    if (!px || w <= 0 || h <= 0) {
        if (px) stbi_image_free(px);
        return info;
    }
    GLint prevTex = 0, prevAlign = 4;
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    glGetIntegerv(GL_UNPACK_ALIGNMENT, &prevAlign);

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);

    glPixelStorei(GL_UNPACK_ALIGNMENT, prevAlign);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    stbi_image_free(px);
    info.DS = (ImTextureID)(uintptr_t)tex;
    info.w = w;
    info.h = h;
    return info;
}

TextureInfo AndroidImgui::LoadTextureFromMemory(void* data, int size) {
    return noroot_load_texture_mem(data, size);
}

namespace Touch {
void SetTouchObstacle(My_Vector2 *, My_Vector2 *, int) {}
void setOrientation(int) {}
}

// ---- Exports from draw_Gui.cpp (#ifdef NOROOT_BUILD) ----
extern "C" {
    extern bool  g_nrBlurActive;
    extern float g_nrBlurX;
    extern float g_nrBlurY;
    extern float g_nrBlurW;
    extern float g_nrBlurH;
    extern float g_nrBlurR;
    extern bool  g_nrBlurLight;
    extern int   g_nrBlurRadius;
    extern float g_nrGlassOpacity;
    extern bool  g_nrMenuVisible;
    extern float g_nrMenuX;
    extern float g_nrMenuY;
    extern float g_nrMenuW;
    extern float g_nrMenuH;
    extern float g_nrIslandX;
    extern float g_nrIslandY;
    extern float g_nrIslandW;
    extern float g_nrIslandH;
    extern int   g_nrRecWantState;
    extern int   g_nrBgMode;
    extern float g_nr3DYaw;
    extern float g_nr3DPitch;
    extern float g_nr3DDist;
    extern float g_nr3DFocal;
    float g_nrGyroYaw   = 0.0f;
    float g_nrGyroPitch = 0.0f;
    void noroot_toggle_menu();
    void noroot_set_menu_visible(bool v);
    void noroot_set_rec_state(bool active, float elapsed);
    void noroot_push_notice(const char* text);
    void noroot_reset_session_state();
}
extern void ResetAvatarTexture();

// ---- Engine Dimensions ----
static int    g_width = 1080;
static int    g_height = 2400;

// ---- Embedded Background GL Renderer + Dual Independent 2-Pass Separable Gaussian Blur FBOs + 3D Perspective ----
static GLuint g_bgProg   = 0;
static GLuint g_blurProg = 0;
static GLuint g_bgVao    = 0;
static GLuint g_bgVbo    = 0;

// Separate FBO pairs so Mode 0 (variable radius) & Mode 2 (soft fixed radius) NEVER alias during cross-fade!
static GLuint g_fullBlurFbo[2] = {0, 0};
static GLuint g_fullBlurTex[2] = {0, 0};
static int    g_fullBlurRadius = -1;
static bool   g_fullBlurLand   = false;
static bool   g_fullBlurValid  = false;

static GLuint g_softBlurFbo[2] = {0, 0};
static GLuint g_softBlurTex[2] = {0, 0};
static bool   g_softBlurLand   = false;
static bool   g_softBlurValid  = false;

static int    g_blurW = 0;
static int    g_blurH = 0;

static int    g_lastAnimBgMode = -1;
static GLuint g_transFromTex   = 0;
static GLuint g_transToTex     = 0;
static float  g_bgTransT       = 1.0f;

static TextureInfo g_bgPortTex = {0};
static TextureInfo g_bgLandTex = {0};

static GLint g_uScreen   = -1;
static GLint g_uRect     = -1;
static GLint g_uRadius   = -1;
static GLint g_uUvRect   = -1;
static GLint g_uScrimCol = -1;
static GLint g_uTexFrom  = -1;
static GLint g_uTexTo    = -1;
static GLint g_uBlend    = -1;
static GLint g_uAlpha    = -1;
static GLint g_uYaw      = -1;
static GLint g_uPar      = -1;
static GLint g_uPitch    = -1;
static GLint g_uDist     = -1;
static GLint g_uFocal    = -1;
static GLint g_uZOffset  = -1;
static GLint g_uSolidMode = -1;
static GLint g_uSolidCol = -1;

static GLint g_buDir     = -1;
static GLint g_buTex     = -1;

static const char* kBgVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec2 aPos;
uniform vec2 uScreen;
uniform vec4 uRect;
uniform float uYaw;
uniform float uPitch;
uniform float uDist;
uniform float uFocal;
uniform float uZOffset;
out vec2 vLocal;
void main() {
    vLocal = aPos * uRect.zw;
    vec2 center = uRect.xy + uRect.zw * 0.5;
    float lx = vLocal.x - uRect.z * 0.5;
    float ly = uRect.w * 0.5 - vLocal.y;
    float cy = cos(uYaw), sy = sin(uYaw);
    float cp = cos(uPitch), sp = sin(uPitch);
    float wx = cy * lx + sy * uZOffset;
    float wy = sp * sy * lx + cp * ly - sp * cy * uZOffset;
    float wz = -cp * sy * lx + sp * ly + cp * cy * uZOffset + uDist;
    wz = max(wz, 8.0);
    float k = uFocal / wz;
    vec2 sp2 = vec2(center.x + wx * k, center.y - wy * k);
    vec2 ndc = (sp2 / uScreen) * 2.0 - 1.0;
    // Perspective-correct homogeneous clip coordinates!
    gl_Position = vec4(ndc.x * wz, -ndc.y * wz, 0.0, wz);
}
)";

static const char* kBgFS = R"(#version 300 es
precision highp float;
in vec2 vLocal;
uniform vec4 uRect;
uniform float uRadius;
uniform vec4 uUvRect;
uniform vec4 uScrimCol;
uniform sampler2D uTexFrom;
uniform sampler2D uTexTo;
uniform float uBlend;
uniform vec2 uPar;
uniform float uAlpha;
uniform int uSolidMode;
uniform vec4 uSolidCol;
out vec4 fragColor;

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec2 halfSize = uRect.zw * 0.5;
    float r = clamp(uRadius, 0.0, min(halfSize.x, halfSize.y));
    float d = sdRoundedBox(vLocal - halfSize, halfSize, r);
    float mask = clamp(0.5 - d, 0.0, 1.0);
    if (mask <= 0.001) discard;

    if (uSolidMode == 1) {
        fragColor = vec4(uSolidCol.rgb, uSolidCol.a * mask * uAlpha);
        return;
    }

    vec2 frac = vLocal / max(uRect.zw, vec2(1.0));
    float pMag = clamp(length(uPar) * 14.0, 0.0, 1.0);
    vec2 centered = (frac - 0.5) * (1.0 - 0.10 * pMag) + 0.5;
    vec2 uv = clamp(uUvRect.xy + (centered + uPar) * uUvRect.zw, vec2(0.002), vec2(0.998));
    float e = uBlend * uBlend * (3.0 - 2.0 * uBlend);
    vec3 col = mix(texture(uTexFrom, uv).rgb, texture(uTexTo, uv).rgb, e);
    col = mix(col, uScrimCol.rgb, uScrimCol.a);
    fragColor = vec4(col, mask * uAlpha);
}
)";

static const char* kBlurVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec2 aPos;
out vec2 vUv;
void main() {
    vUv = aPos;
    gl_Position = vec4(aPos * 2.0 - 1.0, 0.0, 1.0);
}
)";

// True smooth 9-tap separable Gaussian kernel (bilinear-friendly, zero mosaic!)
static const char* kBlurFS = R"(#version 300 es
precision highp float;
in vec2 vUv;
uniform vec2 uDir;
uniform sampler2D uTex;
out vec4 fragColor;

void main() {
    vec3 sum = texture(uTex, vUv).rgb * 0.2270270270;
    sum += texture(uTex, clamp(vUv + uDir * 1.3846153846, 0.0, 1.0)).rgb * 0.3162162162;
    sum += texture(uTex, clamp(vUv - uDir * 1.3846153846, 0.0, 1.0)).rgb * 0.3162162162;
    sum += texture(uTex, clamp(vUv + uDir * 3.2307692308, 0.0, 1.0)).rgb * 0.0702702703;
    sum += texture(uTex, clamp(vUv - uDir * 3.2307692308, 0.0, 1.0)).rgb * 0.0702702703;
    fragColor = vec4(sum, 1.0);
}
)";

static GLuint CompileShader(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    GLint ok = 0;
    glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];
        glGetShaderInfoLog(sh, sizeof(log), nullptr, log);
        LOGI("Shader compile err: %s", log);
        glDeleteShader(sh);
        return 0;
    }
    return sh;
}

static void EnsureBgRenderer() {
    if (g_bgProg == 0) {
        GLuint vs = CompileShader(GL_VERTEX_SHADER, kBgVS);
        GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kBgFS);
        if (vs && fs) {
            g_bgProg = glCreateProgram();
            glAttachShader(g_bgProg, vs);
            glAttachShader(g_bgProg, fs);
            glLinkProgram(g_bgProg);
            glDeleteShader(vs);
            glDeleteShader(fs);
            g_uScreen    = glGetUniformLocation(g_bgProg, "uScreen");
            g_uRect      = glGetUniformLocation(g_bgProg, "uRect");
            g_uRadius    = glGetUniformLocation(g_bgProg, "uRadius");
            g_uUvRect    = glGetUniformLocation(g_bgProg, "uUvRect");
            g_uScrimCol  = glGetUniformLocation(g_bgProg, "uScrimCol");
            g_uTexFrom   = glGetUniformLocation(g_bgProg, "uTexFrom");
            g_uTexTo     = glGetUniformLocation(g_bgProg, "uTexTo");
            g_uBlend     = glGetUniformLocation(g_bgProg, "uBlend");
            g_uAlpha     = glGetUniformLocation(g_bgProg, "uAlpha");
            g_uYaw       = glGetUniformLocation(g_bgProg, "uYaw");
            g_uPar       = glGetUniformLocation(g_bgProg, "uPar");
            g_uPitch     = glGetUniformLocation(g_bgProg, "uPitch");
            g_uDist      = glGetUniformLocation(g_bgProg, "uDist");
            g_uFocal     = glGetUniformLocation(g_bgProg, "uFocal");
            g_uZOffset   = glGetUniformLocation(g_bgProg, "uZOffset");
            g_uSolidMode = glGetUniformLocation(g_bgProg, "uSolidMode");
            g_uSolidCol  = glGetUniformLocation(g_bgProg, "uSolidCol");
        }
    }
    if (g_blurProg == 0) {
        GLuint vs = CompileShader(GL_VERTEX_SHADER, kBlurVS);
        GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kBlurFS);
        if (vs && fs) {
            g_blurProg = glCreateProgram();
            glAttachShader(g_blurProg, vs);
            glAttachShader(g_blurProg, fs);
            glLinkProgram(g_blurProg);
            glDeleteShader(vs);
            glDeleteShader(fs);
            g_buDir = glGetUniformLocation(g_blurProg, "uDir");
            g_buTex = glGetUniformLocation(g_blurProg, "uTex");
        }
    }
    if (g_bgVao == 0) {
        static const float kQuad[12] = {
            0.0f, 0.0f,  1.0f, 0.0f,  1.0f, 1.0f,
            0.0f, 0.0f,  1.0f, 1.0f,  0.0f, 1.0f
        };
        GLint prevVao = 0, prevVbo = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);

        glGenVertexArrays(1, &g_bgVao);
        glGenBuffers(1, &g_bgVbo);
        glBindVertexArray(g_bgVao);
        glBindBuffer(GL_ARRAY_BUFFER, g_bgVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);

        glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
        glBindVertexArray(prevVao);
    }
    if (g_bgPortTex.DS == 0) {
        g_bgPortTex = noroot_load_texture_mem((void*)g_MenuBgPortraitJpg, (int)g_MenuBgPortraitJpg_len);
    }
    if (g_bgLandTex.DS == 0) {
        g_bgLandTex = noroot_load_texture_mem((void*)g_MenuBgLandscapeJpg, (int)g_MenuBgLandscapeJpg_len);
    }
}

static void AllocFboPair(GLuint fbo[2], GLuint tex[2], int rw, int rh) {
    glGenFramebuffers(2, fbo);
    glGenTextures(2, tex);
    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, tex[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rw, rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex[i], 0);
    }
}

static void EnsureBlurFbos(int tw, int th) {
    int rw = std::max(64, tw / 3);
    int rh = std::max(64, th / 3);
    if (g_fullBlurFbo[0] != 0 && g_softBlurFbo[0] != 0 && g_blurW == rw && g_blurH == rh) return;
    if (g_fullBlurFbo[0] != 0) {
        glDeleteFramebuffers(2, g_fullBlurFbo);
        glDeleteTextures(2, g_fullBlurTex);
        g_fullBlurFbo[0] = g_fullBlurFbo[1] = 0;
        g_fullBlurTex[0] = g_fullBlurTex[1] = 0;
    }
    if (g_softBlurFbo[0] != 0) {
        glDeleteFramebuffers(2, g_softBlurFbo);
        glDeleteTextures(2, g_softBlurTex);
        g_softBlurFbo[0] = g_softBlurFbo[1] = 0;
        g_softBlurTex[0] = g_softBlurTex[1] = 0;
    }
    g_blurW = rw;
    g_blurH = rh;
    g_fullBlurValid = false;
    g_softBlurValid = false;
    g_lastAnimBgMode = -1;
    g_transFromTex = 0;
    g_transToTex = 0;
    g_bgTransT = 1.0f;

    AllocFboPair(g_fullBlurFbo, g_fullBlurTex, rw, rh);
    AllocFboPair(g_softBlurFbo, g_softBlurTex, rw, rh);
}

static void RunSeparableBlur(GLuint srcTex, int radius, GLuint dstFbo[2], GLuint dstTex[2]) {
    if (!g_blurProg || !g_bgVao || !dstFbo[0] || !dstFbo[1]) return;

    float rNorm = std::clamp((float)radius / 240.0f, 0.05f, 1.0f);
    int passes = (radius >= 160) ? 4 : ((radius >= 80) ? 3 : 2);
    float stepBase = 0.65f + rNorm * 1.65f;

    glDisable(GL_BLEND);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glViewport(0, 0, g_blurW, g_blurH);
    glUseProgram(g_blurProg);
    glBindVertexArray(g_bgVao);
    glActiveTexture(GL_TEXTURE0);
    glUniform1i(g_buTex, 0);

    GLuint curSrc = srcTex;
    for (int p = 0; p < passes; ++p) {
        float scale = stepBase * (0.85f + 0.35f * (float)p);
        glBindFramebuffer(GL_FRAMEBUFFER, dstFbo[0]);
        glBindTexture(GL_TEXTURE_2D, curSrc);
        glUniform2f(g_buDir, scale / (float)g_blurW, 0.0f);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        glBindFramebuffer(GL_FRAMEBUFFER, dstFbo[1]);
        glBindTexture(GL_TEXTURE_2D, dstTex[0]);
        glUniform2f(g_buDir, 0.0f, scale / (float)g_blurH);
        glDrawArrays(GL_TRIANGLES, 0, 6);

        curSrc = dstTex[1];
    }
}

static void DestroyBgRenderer() {
    if (g_bgPortTex.DS != 0) {
        GLuint t = (GLuint)(uintptr_t)g_bgPortTex.DS;
        glDeleteTextures(1, &t);
        g_bgPortTex = {0};
    }
    if (g_bgLandTex.DS != 0) {
        GLuint t = (GLuint)(uintptr_t)g_bgLandTex.DS;
        glDeleteTextures(1, &t);
        g_bgLandTex = {0};
    }
    if (g_fullBlurFbo[0] != 0) {
        glDeleteFramebuffers(2, g_fullBlurFbo);
        glDeleteTextures(2, g_fullBlurTex);
        g_fullBlurFbo[0] = g_fullBlurFbo[1] = 0;
        g_fullBlurTex[0] = g_fullBlurTex[1] = 0;
    }
    if (g_softBlurFbo[0] != 0) {
        glDeleteFramebuffers(2, g_softBlurFbo);
        glDeleteTextures(2, g_softBlurTex);
        g_softBlurFbo[0] = g_softBlurFbo[1] = 0;
        g_softBlurTex[0] = g_softBlurTex[1] = 0;
    }
    if (g_bgVbo) { glDeleteBuffers(1, &g_bgVbo); g_bgVbo = 0; }
    if (g_bgVao) { glDeleteVertexArrays(1, &g_bgVao); g_bgVao = 0; }
    if (g_bgProg) { glDeleteProgram(g_bgProg); g_bgProg = 0; }
    if (g_blurProg) { glDeleteProgram(g_blurProg); g_blurProg = 0; }
    g_fullBlurValid = false;
    g_softBlurValid = false;
    g_fullBlurRadius = -1;
    g_lastAnimBgMode = -1;
    g_transFromTex = 0;
    g_transToTex = 0;
    g_bgTransT = 1.0f;
}

static void DrawMenuBackgroundGL() {
    if (g_nrMenuW <= 24.0f || g_nrMenuH <= 24.0f) return;
    EnsureBgRenderer();
    bool isLand = (g_width > g_height);
    const TextureInfo& texInfo = isLand ? g_bgLandTex : g_bgPortTex;
    if (!g_bgProg || !g_bgVao || texInfo.DS == 0 || texInfo.w <= 0 || texInfo.h <= 0) return;

    // Save ALL relevant GL state before touching FBOs or shaders
    GLint prevProg = 0, prevVao = 0, prevVbo = 0, prevTex = 0, prevActive = 0, prevFbo = 0;
    GLint prevVp[4] = {0, 0, g_width, g_height};
    GLboolean prevBlend = glIsEnabled(GL_BLEND);
    GLboolean prevScissor = glIsEnabled(GL_SCISSOR_TEST);
    GLboolean prevDepth = glIsEnabled(GL_DEPTH_TEST);
    GLboolean prevCull = glIsEnabled(GL_CULL_FACE);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevVp);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

    EnsureBlurFbos(texInfo.w, texInfo.h);
    GLuint rawTex = (GLuint)(uintptr_t)texInfo.DS;

    // Ensure full blur matches current live g_nrBlurRadius
    int fullRad = std::clamp(g_nrBlurRadius, 20, 250);
    if (!g_fullBlurValid || g_fullBlurRadius != fullRad || g_fullBlurLand != isLand) {
        RunSeparableBlur(rawTex, fullRad, g_fullBlurFbo, g_fullBlurTex);
        g_fullBlurRadius = fullRad;
        g_fullBlurLand   = isLand;
        g_fullBlurValid  = true;
        glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
    }
    // Ensure soft blur (fixed gentle radius 45) is cached separately
    if (!g_softBlurValid || g_softBlurLand != isLand) {
        RunSeparableBlur(rawTex, 45, g_softBlurFbo, g_softBlurTex);
        g_softBlurLand  = isLand;
        g_softBlurValid = true;
        glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
        glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
    }

    GLuint targetTex = rawTex;
    if (g_nrBgMode == 0 && g_fullBlurTex[1] != 0) targetTex = g_fullBlurTex[1];
    else if (g_nrBgMode == 2 && g_softBlurTex[1] != 0) targetTex = g_softBlurTex[1];
    else targetTex = rawTex;

    if (g_lastAnimBgMode != g_nrBgMode) {
        if (g_lastAnimBgMode == -1) {
            g_transFromTex = targetTex;
            g_transToTex   = targetTex;
            g_bgTransT     = 1.0f;
        } else {
            g_transFromTex = g_transToTex ? g_transToTex : targetTex;
            g_transToTex   = targetTex;
            g_bgTransT     = 0.0f;
        }
        g_lastAnimBgMode = g_nrBgMode;
    } else {
        g_transToTex = targetTex;
    }

    float animDt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
    if (g_bgTransT < 1.0f) g_bgTransT = std::min(1.0f, g_bgTransT + animDt * 2.8f);

    // Cover-crop UV matching Android ImageView CENTER_CROP
    float dstAspect = g_nrMenuW / std::max(g_nrMenuH, 1.0f);
    float srcAspect = (float)texInfo.w / (float)texInfo.h;
    float u0 = 0.0f, v0 = 0.0f, du = 1.0f, dv = 1.0f;
    if (srcAspect > dstAspect) {
        du = dstAspect / srcAspect;
        u0 = (1.0f - du) * 0.5f;
    } else {
        dv = srcAspect / dstAspect;
        v0 = (1.0f - dv) * 0.5f;
    }

    float scrimR = g_nrBlurLight ? 0.96f : 0.05f;
    float scrimG = g_nrBlurLight ? 0.97f : 0.06f;
    float scrimB = g_nrBlurLight ? 1.00f : 0.10f;
    float scrimA = g_nrBlurLight ? 0.02f : 0.10f;

    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(g_bgProg);
    glBindVertexArray(g_bgVao);
    glUniform2f(g_uScreen, (float)g_width, (float)g_height);
    glUniform4f(g_uRect, g_nrMenuX, g_nrMenuY, g_nrMenuW, g_nrMenuH);
    glUniform1f(g_uRadius, g_nrBlurR);
    glUniform4f(g_uUvRect, u0, v0, du, dv);
    glUniform4f(g_uScrimCol, scrimR, scrimG, scrimB, scrimA);
    glUniform1f(g_uAlpha, 1.0f);
    glUniform1f(g_uYaw, 0.0f);
    glUniform1f(g_uPitch, 0.0f);
    glUniform2f(g_uPar, -sinf(g_nr3DYaw) * 0.055f, sinf(g_nr3DPitch) * 0.055f);
    glUniform1f(g_uDist, g_nr3DDist > 100.0f ? g_nr3DDist : 1600.0f);
    glUniform1f(g_uFocal, g_nr3DFocal > 100.0f ? g_nr3DFocal : 1600.0f);

    // Subtle extruded 3D glass thickness rim behind the tilted slab
    if (false) {
        glUniform1i(g_uSolidMode, 1);
        float rimR = g_nrBlurLight ? 0.78f : 0.08f;
        float rimG = g_nrBlurLight ? 0.82f : 0.10f;
        float rimB = g_nrBlurLight ? 0.90f : 0.16f;
        static const float kDepths[3] = {-18.0f, -12.0f, -6.0f};
        static const float kAlphas[3] = {0.26f, 0.36f, 0.48f};
        for (int i = 0; i < 3; ++i) {
            glUniform1f(g_uZOffset, kDepths[i]);
            glUniform4f(g_uSolidCol, rimR, rimG, rimB, kAlphas[i]);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
    }

    // Main front textured face
    glUniform1i(g_uSolidMode, 0);
    glUniform1f(g_uZOffset, 0.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_transFromTex ? g_transFromTex : targetTex);
    glUniform1i(g_uTexFrom, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g_transToTex ? g_transToTex : targetTex);
    glUniform1i(g_uTexTo, 1);
    glUniform1f(g_uBlend, g_bgTransT);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // Restore ALL GL state strictly
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevActive);
    glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
    if (!prevBlend) glDisable(GL_BLEND);
    if (prevScissor) glEnable(GL_SCISSOR_TEST);
    if (prevDepth) glEnable(GL_DEPTH_TEST);
    if (prevCull) glEnable(GL_CULL_FACE);
}

// ---- Engine State ----
static bool   g_initialized = false;
static bool   g_running = true;
static double g_lastTime = 0.0;
static bool   g_firstFrameDone = false;

// ---- Cross-frame Touch Queue ----
struct TouchEvt { int action; float x, y; };
static std::mutex g_touchMutex;
static std::queue<TouchEvt> g_touchQueue;


extern "C" unsigned int noroot_get_bg_tex(bool blurred) {
    GLint prevProg = 0, prevVao = 0, prevVbo = 0, prevFbo = 0, prevTex = 0, prevActive = 0;
    GLint prevVp[4] = {0, 0, g_width, g_height};
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevVp);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevActive);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

    EnsureBgRenderer();
    bool isLand = (g_width > g_height);
    const TextureInfo& texInfo = isLand ? g_bgLandTex : g_bgPortTex;
    GLuint raw = (GLuint)(uintptr_t)texInfo.DS;
    GLuint res = raw;
    if (blurred && raw != 0) {
        EnsureBlurFbos(texInfo.w, texInfo.h);
        if (!g_softBlurValid || g_softBlurLand != isLand) {
            RunSeparableBlur(raw, 45, g_softBlurFbo, g_softBlurTex);
            g_softBlurLand = isLand;
            g_softBlurValid = true;
        }
        if (g_softBlurTex[1] != 0) res = g_softBlurTex[1];
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevActive);
    glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
    return res;
}


extern "C" void noroot_draw_bg_flat_cb(const ImDrawList*, const ImDrawCmd*) {
    DrawMenuBackgroundGL();
}

static double NowSeconds() {
    struct timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

extern "C" {

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeInit(JNIEnv*, jclass, jint w, jint h) {
    g_width = (w > 0) ? w : 1080;
    g_height = (h > 0) ? h : 2400;
    displayInfo.width = g_width;
    displayInfo.height = g_height;
    displayInfo.orientation = (g_width > g_height) ? 1 : 0;
    abs_ScreenX = g_width;
    abs_ScreenY = g_height;
    native_window_screen_x = g_width;
    native_window_screen_y = g_height;
    g_running = true;
    g_firstFrameDone = false;

    if (!g_initialized) {
        IMGUI_CHECKVERSION();
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2((float)g_width, (float)g_height);

        Font_Load(46.0f);
        ImGui::GetStyle().ScaleAllSizes(2.0f);
        ImGui_ImplOpenGL3_Init("#version 300 es");

        glass_host::InstallBackend();
        glass_host::Startup();

        g_initialized = true;
        LOGI("AKUN ImGui NoRoot v3.5 initialized (%dx%d)", g_width, g_height);
    } else {
        ResetAvatarTexture();
        ImGui_ImplOpenGL3_CreateDeviceObjects();
        glass_host::InstallBackend();
        glass_host::Startup();
    }

    noroot_reset_session_state();
    g_fullBlurValid = false;
    g_softBlurValid = false;
    g_lastAnimBgMode = -1;
    g_transFromTex = 0;
    g_transToTex = 0;
    g_bgTransT = 1.0f;
    g_lastTime = NowSeconds();
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeResize(JNIEnv*, jclass, jint w, jint h) {
    if (w <= 0 || h <= 0) return;
    g_width = w;
    g_height = h;
    displayInfo.width = w;
    displayInfo.height = h;
    displayInfo.orientation = (w > h) ? 1 : 0;
    abs_ScreenX = w;
    abs_ScreenY = h;
    native_window_screen_x = w;
    native_window_screen_y = h;
    g_fullBlurValid = false;
    g_softBlurValid = false;
    g_lastAnimBgMode = -1;
    g_transFromTex = 0;
    g_transToTex = 0;
    g_bgTransT = 1.0f;
    if (g_initialized) {
        ImGui::GetIO().DisplaySize = ImVec2((float)w, (float)h);
    }
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeTouch(JNIEnv*, jclass, jint action, jfloat x, jfloat y) {
    std::lock_guard<std::mutex> lk(g_touchMutex);
    if (action == 2 && !g_touchQueue.empty() && g_touchQueue.back().action == 2) {
        g_touchQueue.back().x = x;
        g_touchQueue.back().y = y;
    } else if (g_touchQueue.size() < 64) {
        g_touchQueue.push({action, x, y});
    }
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeUpdateBgFrame(JNIEnv*, jclass, jbyteArray, jint, jint) {}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeToggleMenu(JNIEnv*, jclass) {
    noroot_toggle_menu();
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeSetMenuVisible(JNIEnv*, jclass, jboolean visible) {
    noroot_set_menu_visible(visible == JNI_TRUE);
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeSetRecState(JNIEnv*, jclass, jboolean active, jfloat elapsed) {
    noroot_set_rec_state(active == JNI_TRUE, elapsed);
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeSetGyro(JNIEnv*, jclass, jfloat yaw, jfloat pitch) {
    g_nrGyroYaw = yaw;
    g_nrGyroPitch = pitch;
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativePushNotice(JNIEnv* env, jclass, jstring msg) {
    if (!msg) return;
    const char* s = env->GetStringUTFChars(msg, nullptr);
    if (s) {
        noroot_push_notice(s);
        env->ReleaseStringUTFChars(msg, s);
    }
}

JNIEXPORT jboolean JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeRenderFrame(JNIEnv*, jclass) {
    if (!g_initialized) return JNI_FALSE;

    double now = NowSeconds();
    float dt = 0.0f;
    if (!g_firstFrameDone) {
        g_firstFrameDone = true;
        dt = 1.0f / 60.0f;
    } else {
        dt = std::clamp((float)(now - g_lastTime), 0.0f, 0.033f);
    }
    g_lastTime = now;

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2((float)g_width, (float)g_height);
    io.DeltaTime = (dt > 0.0001f) ? dt : (1.0f / 60.0f);

    {
        std::lock_guard<std::mutex> lk(g_touchMutex);
        if (!g_touchQueue.empty()) {
            TouchEvt ev = g_touchQueue.front();
            g_touchQueue.pop();
            io.AddMousePosEvent(ev.x, ev.y);
            if (ev.action == 0) {
                io.AddMouseButtonEvent(0, true);
            } else if (ev.action == 1 || ev.action == 3) {
                io.AddMouseButtonEvent(0, false);
            }
        }
    }

    glViewport(0, 0, g_width, g_height);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);

    ImGui_ImplOpenGL3_NewFrame();
    ImGui::NewFrame();

    lgx::beginFrame(io.DeltaTime);
    glass_host::SyncFrameState();

    Layout_tick_UI(&g_running);

    ImGui::Render();

    // Draw cached smoothly-blurred Rem background BEFORE ImGui so LiquidGlass-Cpp refracts real silky pixels!
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    return g_running ? JNI_TRUE : JNI_FALSE;
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeGetState(JNIEnv* env, jclass, jfloatArray outArr) {
    if (!outArr || env->GetArrayLength(outArr) < 17) return;
    jfloat buf[17];
    buf[0]  = g_nrMenuVisible ? 1.0f : 0.0f;
    buf[1]  = g_nrBlurActive  ? 1.0f : 0.0f;
    buf[2]  = g_nrIslandX;
    buf[3]  = g_nrIslandY;
    buf[4]  = g_nrIslandW;
    buf[5]  = g_nrIslandH;
    buf[6]  = (float)g_nrRecWantState;
    buf[7]  = permeate_record ? 1.0f : 0.0f;
    buf[8]  = g_running ? 1.0f : 0.0f;
    buf[9]  = g_nrMenuX;
    buf[10] = g_nrMenuY;
    buf[11] = g_nrMenuW;
    buf[12] = g_nrMenuH;
    buf[13] = g_nrBlurR;
    buf[14] = (float)g_nrBlurRadius;
    buf[15] = g_nrBlurLight ? 1.0f : 0.0f;
    buf[16] = g_nrGlassOpacity;
    g_nrRecWantState = 0;
    env->SetFloatArrayRegion(outArr, 0, 17, buf);
}

JNIEXPORT void JNICALL
Java_com_yuanbao_imguitpl_noroot_NativeBridge_nativeDestroyGL(JNIEnv*, jclass) {
    if (g_initialized) {
        DestroyBgRenderer();
        glass_host::Shutdown();
        ResetAvatarTexture();
        ImGui_ImplOpenGL3_DestroyDeviceObjects();
    }
}

} // extern "C"
