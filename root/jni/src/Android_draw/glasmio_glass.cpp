// ============================================================
//  glasmio_glass.cpp — Glasmio-0.1.7 (NativeControlLensOptics.kt)
//  纯 OpenGL ES 3.0 实现：
//  - 圆角矩形 SDF + 球面倒角法线折射 sqrt(u*(2-u))
//  - 7 波段微色散权重 (rw, gw, bw)
//  - 边缘菲涅尔高光 + 极柔内高光 (无直角阴影)
//  - 按需 glCopyTexSubImage2D 实时背景折射采样
// ============================================================
#include "Android_draw/glasmio_glass.h"
#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace glasmio {

namespace {

static GLuint g_Prog    = 0;
static GLuint g_Vao     = 0;
static GLuint g_Vbo     = 0;
static GLuint g_CopyTex = 0;
static int    g_CopyW   = 0;
static int    g_CopyH   = 0;
static float  g_Alpha   = 1.0f;

static GLint u_Viewport   = -1;
static GLint u_Rect       = -1;
static GLint u_Radius     = -1;
static GLint u_Tint       = -1;
static GLint u_Press      = -1;
static GLint u_IsDark     = -1;
static GLint u_Role       = -1;
static GLint u_UseBg      = -1;
static GLint u_BgTex      = -1;
static GLint u_Alpha      = -1;

static const char* kVertSrc = R"(#version 300 es
precision highp float;
layout(location = 0) in vec2 aPos;
uniform vec2 uViewport;
uniform vec4 uRect; // x0, y0, x1, y1 in screen px (top-left origin)
out vec2 vScreenPx;
void main() {
    vec2 p = mix(uRect.xy, uRect.zw, aPos);
    vScreenPx = p;
    vec2 ndc = (p / uViewport) * 2.0 - 1.0;
    ndc.y = -ndc.y;
    gl_Position = vec4(ndc, 0.0, 1.0);
}
)";

static const char* kFragSrc = R"(#version 300 es
precision highp float;
in vec2 vScreenPx;
out vec4 FragColor;

uniform vec2  uViewport;
uniform vec4  uRect;
uniform float uRadius;
uniform vec4  uTint;
uniform float uPress;
uniform float uIsDark;
uniform int   uRole;
uniform int   uUseBg;
uniform sampler2D uBgTex;
uniform float uAlpha;

float sdRoundBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

vec2 sdNormal(vec2 p, vec2 b, float r) {
    float e = 1.0;
    float dx = sdRoundBox(p + vec2(e, 0.0), b, r) - sdRoundBox(p - vec2(e, 0.0), b, r);
    float dy = sdRoundBox(p + vec2(0.0, e), b, r) - sdRoundBox(p - vec2(0.0, e), b, r);
    vec2 g = vec2(dx, dy);
    float l = length(g);
    return l > 1e-4 ? g / l : vec2(0.0, -1.0);
}

void main() {
    vec2 center = (uRect.xy + uRect.zw) * 0.5;
    vec2 halfSz = (uRect.zw - uRect.xy) * 0.5;
    float r = min(uRadius, min(halfSz.x, halfSz.y));
    vec2 p = vScreenPx - center;

    float d = sdRoundBox(p, halfSz, r);
    float aa = 1.25;
    float mask = clamp(0.5 - d / aa, 0.0, 1.0);
    if (mask <= 0.002) discard;

    // 球面倒角剖面 (Glasmio-0.1.7 NativeControlLensOptics.kt)
    float bevelW = min(max(min(halfSz.x, halfSz.y) * 0.42, 10.0), 34.0);
    float u = clamp(-d / bevelW, 0.0, 1.0);
    float h = sqrt(max(u * (2.0 - u), 0.0));
    float slope = (1.0 - u) / max(h, 0.14);
    vec2 n = sdNormal(p, halfSz, r);

    float roleGain = 1.0;
    float specGain = 0.032;
    if (uRole == 4) {        // TabIndicator (真正的液态玻璃基准)
        roleGain = 1.35 + uPress * 0.65;
        specGain = 0.055;
    } else if (uRole == 2 || uRole == 3) { // SwitchThumb / SliderThumb
        roleGain = 1.15 + uPress * 1.10;
        specGain = 0.048;
    } else if (uRole == 5) { // DropdownPopup (磨砂+折射防文字重叠)
        roleGain = 1.25;
        specGain = 0.040;
    } else {
        roleGain = 1.0 + uPress * 0.55;
    }

    vec3 glassCol;
    float outAlpha = uTint.a;

    if (uUseBg == 1) {
        // 屏幕坐标转 GL 纹理坐标 (左下角原点)
        vec2 uv = vec2(vScreenPx.x / uViewport.x, 1.0 - vScreenPx.y / uViewport.y);
        float refractPx = clamp(slope * (3.2 * roleGain), -16.0, 16.0);
        vec2 dir = -n * (refractPx / uViewport);

        // 轻微 3-tap/7-band 色散采样
        float disp = specGain * roleGain * (1.0 - u) * 1.6;
        vec2 uvR = clamp(uv + dir * (1.0 + disp * 4.5), 0.002, 0.998);
        vec2 uvG = clamp(uv + dir, 0.002, 0.998);
        vec2 uvB = clamp(uv + dir * (1.0 - disp * 4.5), 0.002, 0.998);

        vec3 refr = vec3(
            texture(uBgTex, uvR).r,
            texture(uBgTex, uvG).g,
            texture(uBgTex, uvB).b
        );
        // 柔和雾化混合
        glassCol = mix(refr, uTint.rgb, clamp(uTint.a, 0.0, 0.92));
        outAlpha = max(uTint.a, (uRole == 5 ? 0.88 : 0.72));
    } else {
        glassCol = uTint.rgb;
    }

    // 顶部斜光镜面反射 + 菲涅尔边缘高光
    float fresnel = pow(1.0 - u, 2.2);
    vec2 lightDir = normalize(vec2(-0.45, -0.89));
    float ndl = max(dot(n, lightDir), 0.0);
    float rim = smoothstep(-2.4, 0.0, d) * 0.55;
    float topSheen = smoothstep(0.35, 1.0, -p.y / max(halfSz.y, 1.0)) * (uIsDark > 0.5 ? 0.14 : 0.24);

    vec3 hiCol = vec3(1.0);
    float hiStr = (uIsDark > 0.5) ? 0.28 : 0.44;
    glassCol += hiCol * (fresnel * ndl * hiStr * 0.95 + rim * (uIsDark > 0.5 ? 0.24 : 0.36) + topSheen);

    // 极细水晶内描边
    float innerEdge = smoothstep(-1.8, -0.4, d) * (1.0 - smoothstep(-0.4, 0.6, d));
    glassCol = mix(glassCol, vec3(1.0), innerEdge * (uIsDark > 0.5 ? 0.34 : 0.56));

    // 按压微亮晶体反馈
    glassCol += vec3(0.06, 0.07, 0.09) * uPress * (1.0 - u * 0.4);

    FragColor = vec4(glassCol, clamp(outAlpha, 0.0, 1.0) * mask * uAlpha);
}
)";

static GLuint CompileShader(GLenum type, const char* src) {
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static bool EnsureProgram() {
    if (g_Prog != 0) return true;
    GLuint vs = CompileShader(GL_VERTEX_SHADER, kVertSrc);
    GLuint fs = CompileShader(GL_FRAGMENT_SHADER, kFragSrc);
    if (!vs || !fs) {
        if (vs) glDeleteShader(vs);
        if (fs) glDeleteShader(fs);
        return false;
    }
    g_Prog = glCreateProgram();
    glAttachShader(g_Prog, vs);
    glAttachShader(g_Prog, fs);
    glLinkProgram(g_Prog);
    glDeleteShader(vs);
    glDeleteShader(fs);

    GLint ok = 0;
    glGetProgramiv(g_Prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        glDeleteProgram(g_Prog);
        g_Prog = 0;
        return false;
    }

    u_Viewport = glGetUniformLocation(g_Prog, "uViewport");
    u_Rect     = glGetUniformLocation(g_Prog, "uRect");
    u_Radius   = glGetUniformLocation(g_Prog, "uRadius");
    u_Tint     = glGetUniformLocation(g_Prog, "uTint");
    u_Press    = glGetUniformLocation(g_Prog, "uPress");
    u_IsDark   = glGetUniformLocation(g_Prog, "uIsDark");
    u_Role     = glGetUniformLocation(g_Prog, "uRole");
    u_UseBg    = glGetUniformLocation(g_Prog, "uUseBg");
    u_BgTex    = glGetUniformLocation(g_Prog, "uBgTex");
    u_Alpha    = glGetUniformLocation(g_Prog, "uAlpha");

    static const float quad[12] = {
        0.f, 0.f, 1.f, 0.f, 1.f, 1.f,
        0.f, 0.f, 1.f, 1.f, 0.f, 1.f
    };
    glGenVertexArrays(1, &g_Vao);
    glGenBuffers(1, &g_Vbo);
    glBindVertexArray(g_Vao);
    glBindBuffer(GL_ARRAY_BUFFER, g_Vbo);
    glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    glBindVertexArray(0);
    return true;
}

struct GlassCmd {
    ImVec4 rect;
    float  radius;
    ImVec4 tint;
    float  press;
    float  isDark;
    int    role;
    bool   captureBg;
    float  alpha;
    ImVec4 clipRect;
    float  vpW, vpH;
};

static std::vector<GlassCmd> s_CmdPool;

static void RenderGlassCallback(const ImDrawList* dl, const ImDrawCmd* cmd) {
    (void)dl;
    size_t idx = (size_t)(intptr_t)cmd->UserCallbackData;
    if (idx >= s_CmdPool.size()) return;
    if (!EnsureProgram()) return;

    const GlassCmd& c = s_CmdPool[idx];

    // 保存 GL 状态
    GLint prevProg = 0, prevVao = 0, prevTex = 0, prevAct = 0;
    GLint prevBlend = 0, prevSrcRGB = 0, prevDstRGB = 0, prevSrcA = 0, prevDstA = 0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);
    prevBlend = glIsEnabled(GL_BLEND);
    glGetIntegerv(GL_BLEND_SRC_RGB, &prevSrcRGB);
    glGetIntegerv(GL_BLEND_DST_RGB, &prevDstRGB);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevSrcA);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevDstA);

    int vp[4] = {0, 0, (int)c.vpW, (int)c.vpH};
    glGetIntegerv(GL_VIEWPORT, vp);
    int w = std::max(1, vp[2]);
    int h = std::max(1, vp[3]);

    int useBg = 0;
    if (c.captureBg) {
        if (!g_CopyTex || g_CopyW != w || g_CopyH != h) {
            if (!g_CopyTex) glGenTextures(1, &g_CopyTex);
            glBindTexture(GL_TEXTURE_2D, g_CopyTex);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            g_CopyW = w;
            g_CopyH = h;
        }
        glBindTexture(GL_TEXTURE_2D, g_CopyTex);
        // 只拷贝该控件附近的屏幕区域，省带宽且顺滑！
        int rx0 = std::clamp((int)std::floor(c.rect.x) - 24, 0, w - 1);
        int ry0 = std::clamp(h - (int)std::ceil(c.rect.w) - 24, 0, h - 1);
        int rx1 = std::clamp((int)std::ceil(c.rect.z) + 24, rx0 + 1, w);
        int ry1 = std::clamp(h - (int)std::floor(c.rect.y) + 24, ry0 + 1, h);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, rx0, ry0, rx0, ry0, rx1 - rx0, ry1 - ry0);
        useBg = 1;
    }

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g_Prog);
    glUniform2f(u_Viewport, c.vpW, c.vpH);
    glUniform4f(u_Rect, c.rect.x, c.rect.y, c.rect.z, c.rect.w);
    glUniform1f(u_Radius, c.radius);
    glUniform4f(u_Tint, c.tint.x, c.tint.y, c.tint.z, c.tint.w);
    glUniform1f(u_Press, c.press);
    glUniform1f(u_IsDark, c.isDark);
    glUniform1i(u_Role, c.role);
    glUniform1i(u_UseBg, useBg);
    glUniform1i(u_BgTex, 0);
    glUniform1f(u_Alpha, c.alpha);

    glBindVertexArray(g_Vao);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    // 恢复 GL 状态
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevAct);
    if (!prevBlend) glDisable(GL_BLEND);
    glBlendFuncSeparate(prevSrcRGB, prevDstRGB, prevSrcA, prevDstA);
}

} // namespace

void BeginFrame() {
    s_CmdPool.clear();
    g_Alpha = 1.0f;
}

void SetGlobalAlpha(float alpha) {
    g_Alpha = std::clamp(alpha, 0.0f, 1.0f);
}

void Shutdown() {
    if (g_CopyTex) { glDeleteTextures(1, &g_CopyTex); g_CopyTex = 0; g_CopyW = g_CopyH = 0; }
    if (g_Vbo)     { glDeleteBuffers(1, &g_Vbo); g_Vbo = 0; }
    if (g_Vao)     { glDeleteVertexArrays(1, &g_Vao); g_Vao = 0; }
    if (g_Prog)    { glDeleteProgram(g_Prog); g_Prog = 0; }
    s_CmdPool.clear();
}

void DrawGlass(ImDrawList* dl,
               ImVec2 minPt,
               ImVec2 maxPt,
               float radius,
               LensRole role,
               ImVec4 tintColor,
               float pressAmt,
               bool isDark,
               bool captureBackdrop) {
    if (!dl || maxPt.x <= minPt.x + 1.0f || maxPt.y <= minPt.y + 1.0f) return;
    if (g_Alpha <= 0.005f) return;

    GlassCmd c;
    c.rect      = ImVec4(minPt.x, minPt.y, maxPt.x, maxPt.y);
    c.radius    = radius;
    c.tint      = tintColor;
    c.press     = std::clamp(pressAmt, 0.0f, 1.5f);
    c.isDark    = isDark ? 1.0f : 0.0f;
    c.role      = (int)role;
    c.captureBg = captureBackdrop;
    c.alpha     = g_Alpha;
    c.vpW       = ImGui::GetIO().DisplaySize.x;
    c.vpH       = ImGui::GetIO().DisplaySize.y;

    size_t idx = s_CmdPool.size();
    s_CmdPool.push_back(c);
    dl->AddCallback(RenderGlassCallback, (void*)(intptr_t)idx);
    dl->AddCallback(ImDrawCallback_ResetRenderState, nullptr);
}

} // namespace glasmio
