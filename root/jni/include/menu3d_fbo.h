#ifndef AKUN_MENU3D_FBO_H
#define AKUN_MENU3D_FBO_H

#include <GLES3/gl3.h>
#include <algorithm>
#include <cmath>
#include "imgui.h"

namespace m3d {

struct State {
    float x = 0, y = 0, w = 0, h = 0, r = 40.0f;
    float pad = 72.0f;
    float yaw = 0.0f, pitch = 0.0f;
    float dist = 1650.0f, focal = 1650.0f;
    bool  isLight = false;
    bool  active = false;
    bool  begunThisFrame = false;

    GLuint fbo = 0, tex = 0;
    int    fboW = 0, fboH = 0;
    GLint  prevFbo = 0;
    GLint  prevVp[4] = {0, 0, 0, 0};

    GLuint prog = 0, vao = 0, vbo = 0;
    GLint  uScreen = -1, uRect = -1, uCenter = -1, uRadius = -1;
    GLint  uYaw = -1, uPitch = -1, uDist = -1, uFocal = -1, uZOffset = -1;
    GLint  uMode = -1, uCol = -1, uTex = -1, uLight = -1;
};

static State g_st;

static const char* kM3dVS = R"(#version 300 es
precision highp float;
layout(location=0) in vec2 aPos;
uniform vec2 uScreen;
uniform vec4 uRect;      // (x, y, w, h)
uniform vec2 uCenter;    // pivot center of the 3D panel
uniform float uYaw;
uniform float uPitch;
uniform float uDist;
uniform float uFocal;
uniform float uZOffset;
out vec2 vScreenUv;
out vec2 vLocal;
void main() {
    vec2 p = uRect.xy + aPos * uRect.zw;
    vLocal = aPos * uRect.zw;
    vScreenUv = vec2(p.x / uScreen.x, 1.0 - p.y / uScreen.y);

    float lx = p.x - uCenter.x;
    float ly = uCenter.y - p.y;
    float cy = cos(uYaw), sy = sin(uYaw);
    float cp = cos(uPitch), sp = sin(uPitch);
    float wx = cy * lx + sy * uZOffset;
    float wy = sp * sy * lx + cp * ly - sp * cy * uZOffset;
    float wz = -cp * sy * lx + sp * ly + cp * cy * uZOffset + uDist;
    wz = max(wz, 8.0);
    float k = uFocal / wz;
    vec2 sp2 = vec2(uCenter.x + wx * k, uCenter.y - wy * k);
    vec2 ndc = (sp2 / uScreen) * 2.0 - 1.0;
    gl_Position = vec4(ndc.x * wz, -ndc.y * wz, 0.0, wz);
}
)";

static const char* kM3dFS = R"(#version 300 es
precision highp float;
in vec2 vScreenUv;
in vec2 vLocal;
uniform vec4 uRect;
uniform float uRadius;
uniform int uMode;       // 0=front unified UI tex, 1=hollow crystal bevel ring (NO solid fill!)
uniform vec4 uCol;
uniform sampler2D uTex;
uniform float uYaw;
uniform float uPitch;
uniform float uLight;
out vec4 fragColor;

float sdRoundedBox(vec2 p, vec2 b, float r) {
    vec2 q = abs(p) - b + vec2(r);
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    if (uMode == 0) {
        vec4 tex = texture(uTex, vScreenUv);
        if (tex.a <= 0.002) discard;
        // Clean directional optical sheen gliding across tilted glass
        vec2 nPos = (vLocal / max(uRect.zw, vec2(1.0))) * 2.0 - 1.0;
        float tiltMag = clamp((abs(uYaw) + abs(uPitch)) * 2.2, 0.0, 1.0);
        float sweep = dot(nPos, normalize(vec2(0.70 + uYaw * 2.0, -0.70 + uPitch * 2.0)));
        float glint = smoothstep(0.55, 1.25, sweep + 0.45) * 0.075 * tiltMag;
        vec3 col = tex.rgb + vec3(glint);
        fragColor = vec4(col, tex.a);
    } else {
        // HOLLOW crystal glass rim ONLY — completely transparent inside so Root live blur NEVER turns deep blue!
        vec2 halfSize = uRect.zw * 0.5;
        float r = clamp(uRadius, 0.0, min(halfSize.x, halfSize.y));
        float d = sdRoundedBox(vLocal - halfSize, halfSize, r);
        float outer = clamp(0.5 - d, 0.0, 1.0);
        float inner = smoothstep(-5.5, -1.0, d);
        float ring = outer * inner;
        if (ring <= 0.002) discard;
        vec3 rimHi = uLight > 0.5 ? vec3(0.98, 0.99, 1.00) : vec3(0.86, 0.91, 1.00);
        fragColor = vec4(mix(uCol.rgb, rimHi, 0.65), uCol.a * ring);
    }
}
)";

static inline GLuint Compile(GLenum t, const char* s) {
    GLuint sh = glCreateShader(t);
    glShaderSource(sh, 1, &s, nullptr);
    glCompileShader(sh);
    return sh;
}

static inline void EnsureInit(int sw, int sh) {
    if (!g_st.prog) {
        GLuint vs = Compile(GL_VERTEX_SHADER, kM3dVS);
        GLuint fs = Compile(GL_FRAGMENT_SHADER, kM3dFS);
        g_st.prog = glCreateProgram();
        glAttachShader(g_st.prog, vs);
        glAttachShader(g_st.prog, fs);
        glLinkProgram(g_st.prog);
        glDeleteShader(vs);
        glDeleteShader(fs);
        g_st.uScreen  = glGetUniformLocation(g_st.prog, "uScreen");
        g_st.uRect    = glGetUniformLocation(g_st.prog, "uRect");
        g_st.uCenter  = glGetUniformLocation(g_st.prog, "uCenter");
        g_st.uRadius  = glGetUniformLocation(g_st.prog, "uRadius");
        g_st.uYaw     = glGetUniformLocation(g_st.prog, "uYaw");
        g_st.uPitch   = glGetUniformLocation(g_st.prog, "uPitch");
        g_st.uDist    = glGetUniformLocation(g_st.prog, "uDist");
        g_st.uFocal   = glGetUniformLocation(g_st.prog, "uFocal");
        g_st.uZOffset = glGetUniformLocation(g_st.prog, "uZOffset");
        g_st.uMode    = glGetUniformLocation(g_st.prog, "uMode");
        g_st.uCol     = glGetUniformLocation(g_st.prog, "uCol");
        g_st.uTex     = glGetUniformLocation(g_st.prog, "uTex");
        g_st.uLight   = glGetUniformLocation(g_st.prog, "uLight");
    }
    if (!g_st.vao) {
        static const float kQuad[12] = {0,0, 1,0, 1,1, 0,0, 1,1, 0,1};
        glGenVertexArrays(1, &g_st.vao);
        glGenBuffers(1, &g_st.vbo);
        glBindVertexArray(g_st.vao);
        glBindBuffer(GL_ARRAY_BUFFER, g_st.vbo);
        glBufferData(GL_ARRAY_BUFFER, sizeof(kQuad), kQuad, GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 2 * sizeof(float), (void*)0);
    }
    if (!g_st.fbo || g_st.fboW != sw || g_st.fboH != sh) {
        if (g_st.fbo) {
            glDeleteFramebuffers(1, &g_st.fbo);
            glDeleteTextures(1, &g_st.tex);
            g_st.fbo = 0; g_st.tex = 0;
        }
        g_st.fboW = sw;
        g_st.fboH = sh;
        glGenFramebuffers(1, &g_st.fbo);
        glGenTextures(1, &g_st.tex);
        glBindTexture(GL_TEXTURE_2D, g_st.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, sw, sh, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glBindFramebuffer(GL_FRAMEBUFFER, g_st.fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_st.tex, 0);
    }
}

static inline void Update(float x, float y, float w, float h, float r, float yaw, float pitch, float dist, float focal, bool isLight) {
    g_st.x = x; g_st.y = y; g_st.w = w; g_st.h = h; g_st.r = r;
    g_st.yaw = yaw; g_st.pitch = pitch;
    g_st.dist = (dist > 100.0f) ? dist : 1650.0f;
    g_st.focal = (focal > 100.0f) ? focal : 1650.0f;
    g_st.isLight = isLight;
    g_st.active = (w > 24.0f && h > 24.0f && (std::fabs(yaw) + std::fabs(pitch) > 0.0015f));
}

static inline void BeginCb(const ImDrawList*, const ImDrawCmd*) {
    if (!g_st.active) { g_st.begunThisFrame = false; return; }
    int sw = std::max(1, (int)std::lround(ImGui::GetIO().DisplaySize.x));
    int sh = std::max(1, (int)std::lround(ImGui::GetIO().DisplaySize.y));
    GLint prevProg=0, prevVao=0, prevVbo=0, prevTex=0, prevAct=0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &g_st.prevFbo);
    glGetIntegerv(GL_VIEWPORT, g_st.prevVp);
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

    EnsureInit(sw, sh);
    glBindFramebuffer(GL_FRAMEBUFFER, g_st.fbo);
    glViewport(0, 0, sw, sh);
    glDisable(GL_SCISSOR_TEST);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
    g_st.begunThisFrame = true;

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevAct);
    glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
}

static inline void EndCb(const ImDrawList*, const ImDrawCmd*) {
    if (!g_st.begunThisFrame) return;
    g_st.begunThisFrame = false;

    int sw = std::max(1, (int)std::lround(ImGui::GetIO().DisplaySize.x));
    int sh = std::max(1, (int)std::lround(ImGui::GetIO().DisplaySize.y));
    GLint prevProg=0, prevVao=0, prevVbo=0, prevTex=0, prevAct=0;
    glGetIntegerv(GL_CURRENT_PROGRAM, &prevProg);
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &prevVao);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &prevVbo);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &prevAct);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &prevTex);

    glBindFramebuffer(GL_FRAMEBUFFER, g_st.prevFbo);
    glViewport(g_st.prevVp[0], g_st.prevVp[1], g_st.prevVp[2], g_st.prevVp[3]);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    glUseProgram(g_st.prog);
    glBindVertexArray(g_st.vao);
    float cx = g_st.x + g_st.w * 0.5f;
    float cy = g_st.y + g_st.h * 0.5f;
    glUniform2f(g_st.uScreen, (float)sw, (float)sh);
    glUniform2f(g_st.uCenter, cx, cy);
    glUniform1f(g_st.uRadius, g_st.r);
    glUniform1f(g_st.uYaw, g_st.yaw);
    glUniform1f(g_st.uPitch, g_st.pitch);
    glUniform1f(g_st.uDist, g_st.dist);
    glUniform1f(g_st.uFocal, g_st.focal);
    glUniform1f(g_st.uLight, g_st.isLight ? 1.0f : 0.0f);

    // PURE 3D: ZERO black drop shadow! ONLY subtle hollow crystal glass bevel thickness rim!
    glUniform1i(g_st.uMode, 1);
    glUniform4f(g_st.uRect, g_st.x, g_st.y, g_st.w, g_st.h);
    float rr = g_st.isLight ? 0.96f : 0.80f;
    float rg = g_st.isLight ? 0.98f : 0.86f;
    float rb = g_st.isLight ? 1.00f : 0.98f;
    static const float kDepths[5] = {-20.0f, -15.0f, -10.0f, -5.5f, -1.5f};
    static const float kAlphas[5] = {0.10f, 0.14f, 0.19f, 0.25f, 0.34f};
    for (int i = 0; i < 5; ++i) {
        glUniform1f(g_st.uZOffset, kDepths[i]);
        glUniform4f(g_st.uCol, rr, rg, rb, kAlphas[i]);
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    // Full-resolution unified UI + background + ALL lgx widgets in exact 1:1 3D!
    float pad = g_st.pad;
    glUniform1i(g_st.uMode, 0);
    glUniform1f(g_st.uZOffset, 0.0f);
    glUniform4f(g_st.uRect, g_st.x - pad, g_st.y - pad, g_st.w + pad * 2.0f, g_st.h + pad * 2.0f);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_st.tex);
    glUniform1i(g_st.uTex, 0);
    glDrawArrays(GL_TRIANGLES, 0, 6);

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, prevTex);
    glActiveTexture(prevAct);
    glBindBuffer(GL_ARRAY_BUFFER, prevVbo);
    glBindVertexArray(prevVao);
    glUseProgram(prevProg);
}

static inline void Destroy() {
    if (g_st.fbo) { glDeleteFramebuffers(1, &g_st.fbo); g_st.fbo = 0; }
    if (g_st.tex) { glDeleteTextures(1, &g_st.tex); g_st.tex = 0; }
    if (g_st.vbo) { glDeleteBuffers(1, &g_st.vbo); g_st.vbo = 0; }
    if (g_st.vao) { glDeleteVertexArrays(1, &g_st.vao); g_st.vao = 0; }
    if (g_st.prog) { glDeleteProgram(g_st.prog); g_st.prog = 0; }
    g_st.fboW = 0; g_st.fboH = 0;
}

} // namespace m3d

#endif
