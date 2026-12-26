#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include <android/log.h>
#include "draw.h"
#include "stb_image.h"
#include "picture/menu_bg_data.h"

#define LOGI(...) __android_log_print(ANDROID_LOG_INFO, "AKUN_ROOT_BG", __VA_ARGS__)

static float g_rbX = 0, g_rbY = 0, g_rbW = 0, g_rbH = 0, g_rbR = 40.0f;
static bool  g_rbBlurOn = true;
static int   g_rbBlurRadius = 100;
static bool  g_rbLight = false;
static int   g_rbBgMode = 0;
static float g_rbYaw = 0.0f;
static float g_rbPitch = 0.0f;
static float g_rbDist = 1600.0f;
static float g_rbFocal = 1600.0f;

static int   g_lastBgMode = -1;
static float g_rbImgAlpha = 0.0f;
static float g_bgTransT = 1.0f;
static GLuint g_transFromTex = 0;
static GLuint g_transToTex   = 0;

static GLuint g_bgProg = 0, g_blurProg = 0, g_bgVao = 0, g_bgVbo = 0;
static GLuint g_blurFbo[2] = {0, 0}, g_blurTex[2] = {0, 0};
static int    g_blurW = 0, g_blurH = 0;
static int    g_cachedBlurRadius = -1;
static bool   g_cachedBlurLand = false, g_cachedBlurValid = false;
static GLuint g_portTex = 0, g_landTex = 0;
static int    g_portW = 0, g_portH = 0, g_landW = 0, g_landH = 0;

static GLint g_uScreen = -1, g_uRect = -1, g_uRadius = -1, g_uUvRect = -1;
static GLint g_uScrimCol = -1, g_uTexFrom = -1, g_uTexTo = -1, g_uBlend = -1, g_uAlpha = -1;
static GLint g_uPar = -1, g_uYaw = -1, g_uPitch = -1, g_uDist = -1, g_uFocal = -1, g_uZOffset = -1;
static GLint g_uSolidMode = -1, g_uSolidCol = -1;
static GLint g_buDir = -1, g_buTex = -1;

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

static GLuint LoadTexMem(const unsigned char* data, int size, int* ow, int* oh) {
    int w = 0, h = 0, ch = 0;
    unsigned char* px = stbi_load_from_memory(data, size, &w, &h, &ch, 4);
    if (!px || w <= 0 || h <= 0) { if (px) stbi_image_free(px); return 0; }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    stbi_image_free(px);
    *ow = w; *oh = h;
    return tex;
}

static GLuint Comp(GLenum type, const char* src) {
    GLuint sh = glCreateShader(type);
    glShaderSource(sh, 1, &src, nullptr);
    glCompileShader(sh);
    return sh;
}

static void EnsureInit() {
    if (!g_bgProg) {
        GLuint vs = Comp(GL_VERTEX_SHADER, kBgVS), fs = Comp(GL_FRAGMENT_SHADER, kBgFS);
        g_bgProg = glCreateProgram();
        glAttachShader(g_bgProg, vs); glAttachShader(g_bgProg, fs); glLinkProgram(g_bgProg);
        glDeleteShader(vs); glDeleteShader(fs);
        g_uScreen = glGetUniformLocation(g_bgProg, "uScreen");
        g_uRect = glGetUniformLocation(g_bgProg, "uRect");
        g_uRadius = glGetUniformLocation(g_bgProg, "uRadius");
        g_uUvRect = glGetUniformLocation(g_bgProg, "uUvRect");
        g_uScrimCol = glGetUniformLocation(g_bgProg, "uScrimCol");
        g_uTexFrom = glGetUniformLocation(g_bgProg, "uTexFrom");
        g_uTexTo = glGetUniformLocation(g_bgProg, "uTexTo");
        g_uBlend = glGetUniformLocation(g_bgProg, "uBlend");
        g_uAlpha = glGetUniformLocation(g_bgProg, "uAlpha");
        g_uYaw = glGetUniformLocation(g_bgProg, "uYaw");
        g_uPar = glGetUniformLocation(g_bgProg, "uPar");
        g_uPitch = glGetUniformLocation(g_bgProg, "uPitch");
        g_uDist = glGetUniformLocation(g_bgProg, "uDist");
        g_uFocal = glGetUniformLocation(g_bgProg, "uFocal");
        g_uZOffset = glGetUniformLocation(g_bgProg, "uZOffset");
        g_uSolidMode = glGetUniformLocation(g_bgProg, "uSolidMode");
        g_uSolidCol = glGetUniformLocation(g_bgProg, "uSolidCol");
    }
    if (!g_blurProg) {
        GLuint vs = Comp(GL_VERTEX_SHADER, kBlurVS), fs = Comp(GL_FRAGMENT_SHADER, kBlurFS);
        g_blurProg = glCreateProgram();
        glAttachShader(g_blurProg, vs); glAttachShader(g_blurProg, fs); glLinkProgram(g_blurProg);
        glDeleteShader(vs); glDeleteShader(fs);
        g_buDir = glGetUniformLocation(g_blurProg, "uDir");
        g_buTex = glGetUniformLocation(g_blurProg, "uTex");
    }
    if (!g_bgVao) {
        static const float kQuad[12] = {0,0, 1,0, 1,1, 0,0, 1,1, 0,1};
        glGenVertexArrays(1, &g_bgVao); glGenBuffers(1, &g_bgVbo);
        glBindVertexArray(g_bgVao); glBindBuffer(GL_ARRAY_BUFFER, g_bgVbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    }
    if (!g_portTex) g_portTex = LoadTexMem(g_MenuBgPortraitJpg, (int)g_MenuBgPortraitJpg_len, &g_portW, &g_portH);
    if (!g_landTex) g_landTex = LoadTexMem(g_MenuBgLandscapeJpg, (int)g_MenuBgLandscapeJpg_len, &g_landW, &g_landH);
}

static void EnsureBlurFbos(int tw, int th) {
    int rw = std::max(64, tw / 3), rh = std::max(64, th / 3);
    if (g_blurFbo[0] && g_blurW == rw && g_blurH == rh) return;
    if (g_blurFbo[0]) { glDeleteFramebuffers(2, g_blurFbo); glDeleteTextures(2, g_blurTex); }
    g_blurW = rw; g_blurH = rh; g_cachedBlurValid = false;
    glGenFramebuffers(2, g_blurFbo); glGenTextures(2, g_blurTex);
    for (int i = 0; i < 2; ++i) {
        glBindTexture(GL_TEXTURE_2D, g_blurTex[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rw, rh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[i]);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_blurTex[i], 0);
    }
}

static void RebuildBlur(GLuint srcTex, int sw, int sh, int radius, bool isLand) {
    EnsureBlurFbos(sw, sh);
    float rNorm = std::clamp((float)radius / 240.0f, 0.05f, 1.0f);
    int passes = (radius >= 160) ? 4 : ((radius >= 90) ? 3 : 2);
    float stepBase = 0.75f + rNorm * 1.45f;
    glDisable(GL_BLEND); glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glViewport(0, 0, g_blurW, g_blurH);
    glUseProgram(g_blurProg); glBindVertexArray(g_bgVao); glUniform1i(g_buTex, 0);
    GLuint cur = srcTex;
    for (int p = 0; p < passes; ++p) {
        float sc = stepBase * (0.85f + 0.35f * (float)p);
        glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[0]);
        glBindTexture(GL_TEXTURE_2D, cur);
        glUniform2f(g_buDir, sc / (float)g_blurW, 0.0f);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        glBindFramebuffer(GL_FRAMEBUFFER, g_blurFbo[1]);
        glBindTexture(GL_TEXTURE_2D, g_blurTex[0]);
        glUniform2f(g_buDir, 0.0f, sc / (float)g_blurH);
        glDrawArrays(GL_TRIANGLES, 0, 6);
        cur = g_blurTex[1];
    }
    g_cachedBlurRadius = radius; g_cachedBlurLand = isLand; g_cachedBlurValid = true;
}

extern "C" void root_update_bg_rect(float x, float y, float w, float h, float r, bool blurOn, int blurRadius, bool isLight, int bgMode) {
    g_rbX = x; g_rbY = y; g_rbW = w; g_rbH = h; g_rbR = r;
    g_rbBlurOn = blurOn; g_rbBlurRadius = blurRadius; g_rbLight = isLight;
    g_rbBgMode = bgMode;
    float dt = std::clamp(ImGui::GetIO().DeltaTime, 0.001f, 0.05f);
    float targetA = (bgMode == 0) ? 0.0f : 1.0f;
    g_rbImgAlpha += (targetA - g_rbImgAlpha) * std::min(1.0f, dt * 8.0f);
    if (g_bgTransT < 1.0f) g_bgTransT = std::min(1.0f, g_bgTransT + dt * 2.8f);
}

extern "C" void root_update_bg_3d(float yaw, float pitch, float dist, float focal) {
    g_rbYaw = yaw;
    g_rbPitch = pitch;
    g_rbDist = (dist > 100.0f) ? dist : 1600.0f;
    g_rbFocal = (focal > 100.0f) ? focal : 1600.0f;
}

extern "C" unsigned int noroot_get_bg_tex(bool blurred) {
    GLint prevProg=0, prevVao=0, prevVbo=0, prevFbo=0, prevTex=0, prevAct=0, prevVp[4]={0,0,0,0};
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevVp);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

    EnsureInit();
    bool isLand = (displayInfo.width > displayInfo.height);
    GLuint raw = isLand ? g_landTex : g_portTex;
    int sw = isLand ? g_landW : g_portW, sh = isLand ? g_landH : g_portH;
    GLuint res = raw;
    if (blurred && raw) {
        int r = (g_rbBlurRadius >= 10) ? g_rbBlurRadius : 100;
        if (!g_cachedBlurValid || g_cachedBlurLand != isLand || g_cachedBlurRadius != r) {
            RebuildBlur(raw, sw, sh, r, isLand);
        }
        if (g_cachedBlurValid && g_blurTex[1]) res = g_blurTex[1];
    }

    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevAct);
    glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
    return res;
}

extern "C" void root_draw_bg_callback(const ImDrawList*, const ImDrawCmd*) {
    bool has3DRim = false;
    if (g_rbW <= 24.0f || g_rbH <= 24.0f || (g_rbImgAlpha <= 0.01f && !has3DRim)) return;

    GLint prevProg=0, prevVao=0, prevVbo=0, prevFbo=0, prevTex=0, prevAct=0, prevVp[4]={0,0,0,0};
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &prevFbo);
    glGetIntegerv(GL_VIEWPORT, prevVp);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

    EnsureInit();
    bool isLand = (displayInfo.width > displayInfo.height);
    GLuint rawTex = isLand ? g_landTex : g_portTex;
    int sw = isLand ? g_landW : g_portW, sh = isLand ? g_landH : g_portH;
    GLuint targetTex = rawTex;
    if (rawTex && g_rbBgMode == 2) {
        int r = std::max(60, g_rbBlurRadius);
        if (!g_cachedBlurValid || g_cachedBlurLand != isLand || g_cachedBlurRadius != r) {
            RebuildBlur(rawTex, sw, sh, r, isLand);
            glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
            glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
        }
        if (g_cachedBlurValid && g_blurTex[1]) targetTex = g_blurTex[1];
    }

    if (g_lastBgMode != g_rbBgMode) {
        if (g_lastBgMode == -1) {
            g_transFromTex = targetTex;
            g_transToTex = targetTex;
            g_bgTransT = 1.0f;
        } else if (g_rbBgMode != 0) {
            g_transFromTex = (g_transToTex != 0) ? g_transToTex : targetTex;
            g_transToTex = targetTex;
            g_bgTransT = 0.0f;
        }
        g_lastBgMode = g_rbBgMode;
    } else if (g_rbBgMode != 0) {
        g_transToTex = targetTex;
    }

    float dstA = g_rbW / std::max(g_rbH, 1.0f), srcA = (float)sw / std::max((float)sh, 1.0f);
    float u0 = 0, v0 = 0, du = 1, dv = 1;
    if (srcA > dstA) { du = dstA / srcA; u0 = (1.0f - du) * 0.5f; }
    else { dv = srcA / dstA; v0 = (1.0f - dv) * 0.5f; }

    float scrimR = g_rbLight ? 0.96f : 0.05f;
    float scrimG = g_rbLight ? 0.97f : 0.06f;
    float scrimB = g_rbLight ? 1.00f : 0.10f;
    float scrimA = g_rbLight ? 0.02f : 0.10f;

    float scrW = ImGui::GetIO().DisplaySize.x;
    float scrH = ImGui::GetIO().DisplaySize.y;

    glDisable(GL_SCISSOR_TEST); glDisable(GL_DEPTH_TEST); glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glUseProgram(g_bgProg); glBindVertexArray(g_bgVao);
    glUniform2f(g_uScreen, scrW, scrH);
    glUniform4f(g_uRect, g_rbX, g_rbY, g_rbW, g_rbH);
    glUniform1f(g_uRadius, g_rbR);
    glUniform4f(g_uUvRect, u0, v0, du, dv);
    glUniform4f(g_uScrimCol, scrimR, scrimG, scrimB, scrimA);
    glUniform1f(g_uYaw, 0.0f);
    glUniform1f(g_uPitch, 0.0f);
    glUniform2f(g_uPar, -sinf(g_rbYaw) * 0.055f, sinf(g_rbPitch) * 0.055f);
    glUniform1f(g_uDist, g_rbDist);
    glUniform1f(g_uFocal, g_rbFocal);

    // Subtle extruded 3D side rim behind the panel (even visible over live blur!)
    if (has3DRim) {
        glUniform1i(g_uSolidMode, 1);
        glUniform1f(g_uAlpha, 1.0f);
        float rimR = g_rbLight ? 0.78f : 0.08f;
        float rimG = g_rbLight ? 0.82f : 0.10f;
        float rimB = g_rbLight ? 0.90f : 0.16f;
        static const float kDepths[3] = {-18.0f, -12.0f, -6.0f};
        static const float kAlphas[3] = {0.22f, 0.30f, 0.42f};
        for (int i = 0; i < 3; ++i) {
            glUniform1f(g_uZOffset, kDepths[i]);
            glUniform4f(g_uSolidCol, rimR, rimG, rimB, kAlphas[i]);
            glDrawArrays(GL_TRIANGLES, 0, 6);
        }
    }

    if (g_rbImgAlpha > 0.01f) {
        glUniform1i(g_uSolidMode, 0);
        glUniform1f(g_uZOffset, 0.0f);
        glUniform1f(g_uAlpha, g_rbImgAlpha);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_transFromTex ? g_transFromTex : targetTex);
        glUniform1i(g_uTexFrom, 0);
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, g_transToTex ? g_transToTex : targetTex);
        glUniform1i(g_uTexTo, 1);
        glUniform1f(g_uBlend, g_bgTransT);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevAct);
    glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
    glBindFramebuffer(GL_FRAMEBUFFER, prevFbo);
    glViewport(prevVp[0], prevVp[1], prevVp[2], prevVp[3]);
}
