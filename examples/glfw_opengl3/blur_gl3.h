// Background blur for Tessera on OpenGL 3 (shell::set_blur_hook): behind the menu and overlays
// when users make them see-through. Copy this file into your app and call blur_gl3_install() once
// after ImGui_ImplOpenGL3_Init, with your GLSL version string and your loader's get-proc function
// (glfwGetProcAddress, SDL_GL_GetProcAddress...).
//
// What runs, inside ImGui's renderer, for each see-through panel:
//   1. the part of the bound framebuffer under the panel is copied to a texture,
//   2. blurred with a separable Gaussian (horizontal, vertical, twice) between two textures,
//   3. drawn back over the same rect, inside the panel's rounded corners.
// Tessera then draws the panel on top, and ImGui restores its render state.
#pragma once
// Include it after your GL header (it uses the GL 1.1 calls from there and loads the rest).

#include <tessera/tessera.h>

#include <algorithm>
#include <cstdio>
#include <string>
#include <type_traits>

// The few GL 2/3 names this needs, so it works over a plain GL 1.1 header (Windows' <GL/gl.h>).
#ifndef APIENTRY
#define APIENTRY
#endif
#ifndef GL_FRAGMENT_SHADER
#define GL_FRAGMENT_SHADER 0x8B30
#define GL_VERTEX_SHADER 0x8B31
#define GL_COMPILE_STATUS 0x8B81
#define GL_LINK_STATUS 0x8B82
#endif
#ifndef GL_FRAMEBUFFER
#define GL_FRAMEBUFFER 0x8D40
#define GL_READ_FRAMEBUFFER 0x8CA8
#define GL_DRAW_FRAMEBUFFER 0x8CA9
#define GL_DRAW_FRAMEBUFFER_BINDING 0x8CA6
#define GL_READ_FRAMEBUFFER_BINDING 0x8CAA
#define GL_COLOR_ATTACHMENT0 0x8CE0
#endif
#ifndef GL_TEXTURE0
#define GL_TEXTURE0 0x84C0
#endif
#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

namespace blur_gl3 {

typedef unsigned int (APIENTRY* PFN_CreateShader)(unsigned int);
typedef void (APIENTRY* PFN_ShaderSource)(unsigned int, int, const char* const*, const int*);
typedef void (APIENTRY* PFN_CompileShader)(unsigned int);
typedef void (APIENTRY* PFN_GetShaderiv)(unsigned int, unsigned int, int*);
typedef void (APIENTRY* PFN_GetShaderInfoLog)(unsigned int, int, int*, char*);
typedef unsigned int (APIENTRY* PFN_CreateProgram)();
typedef void (APIENTRY* PFN_AttachShader)(unsigned int, unsigned int);
typedef void (APIENTRY* PFN_LinkProgram)(unsigned int);
typedef void (APIENTRY* PFN_GetProgramiv)(unsigned int, unsigned int, int*);
typedef void (APIENTRY* PFN_UseProgram)(unsigned int);
typedef void (APIENTRY* PFN_DeleteShader)(unsigned int);
typedef int (APIENTRY* PFN_GetUniformLocation)(unsigned int, const char*);
typedef void (APIENTRY* PFN_Uniform1i)(int, int);
typedef void (APIENTRY* PFN_Uniform2f)(int, float, float);
typedef void (APIENTRY* PFN_Uniform4f)(int, float, float, float, float);
typedef void (APIENTRY* PFN_GenFramebuffers)(int, unsigned int*);
typedef void (APIENTRY* PFN_BindFramebuffer)(unsigned int, unsigned int);
typedef void (APIENTRY* PFN_FramebufferTexture2D)(unsigned int, unsigned int, unsigned int, unsigned int, int);
typedef void (APIENTRY* PFN_GenVertexArrays)(int, unsigned int*);
typedef void (APIENTRY* PFN_BindVertexArray)(unsigned int);
typedef void (APIENTRY* PFN_ActiveTexture)(unsigned int);
typedef void (APIENTRY* PFN_BlendFuncSeparate)(unsigned int, unsigned int, unsigned int, unsigned int);

struct State {
    PFN_CreateShader CreateShader; PFN_ShaderSource ShaderSource; PFN_CompileShader CompileShader;
    PFN_GetShaderiv GetShaderiv; PFN_GetShaderInfoLog GetShaderInfoLog; PFN_CreateProgram CreateProgram;
    PFN_AttachShader AttachShader; PFN_LinkProgram LinkProgram; PFN_GetProgramiv GetProgramiv;
    PFN_UseProgram UseProgram; PFN_DeleteShader DeleteShader; PFN_GetUniformLocation GetUniformLocation;
    PFN_Uniform1i Uniform1i; PFN_Uniform2f Uniform2f; PFN_Uniform4f Uniform4f;
    PFN_GenFramebuffers GenFramebuffers; PFN_BindFramebuffer BindFramebuffer; PFN_FramebufferTexture2D FramebufferTexture2D;
    PFN_GenVertexArrays GenVertexArrays; PFN_BindVertexArray BindVertexArray; PFN_ActiveTexture ActiveTexture;
    PFN_BlendFuncSeparate BlendFuncSeparate;
    unsigned int blur = 0, composite = 0, vao = 0;
    unsigned int tex[2] = {}, fbo[2] = {};
    int tw = 0, th = 0;
};
inline State& state() { static State s; return s; }

static const char* kVertex = R"(
out vec2 uv;
void main() {
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    uv = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";
static const char* kBlur = R"(
in vec2 uv;
out vec4 color;
uniform sampler2D tex;
uniform vec2 dir;
uniform vec2 texel;
uniform vec4 params;   // spacing, -, uv_max.xy
void main() {
    float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec2 uv_max = params.zw, lo = texel * 0.5, hi = uv_max - texel * 0.5;
    vec2 p = min(uv, hi);
    vec4 c = texture(tex, p) * w[0];
    for (int k = 1; k < 5; k++) {
        vec2 o = dir * texel * (float(k) * params.x);
        c += texture(tex, min(p + o, hi)) * w[k];
        c += texture(tex, max(p - o, lo)) * w[k];
    }
    color = c;
}
)";
static const char* kComposite = R"(
in vec2 uv;
out vec4 color;
uniform sampler2D tex;
uniform vec4 rect;     // the panel in framebuffer pixels, bottom-left origin: min.xy, max.xy
uniform vec4 params;   // rounding, alpha, uv_max.xy
void main() {
    vec2 p = gl_FragCoord.xy, mn = rect.xy, mx = rect.zw;
    float r = params.x;
    vec2 q = abs(p - (mn + mx) * 0.5) - ((mx - mn) * 0.5 - r);
    float d = length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;   // rounded-rect distance
    vec4 c = texture(tex, (p - mn) / (mx - mn) * params.zw);
    color = vec4(c.rgb, clamp(0.5 - d, 0.0, 1.0) * params.y);
}
)";

inline unsigned int program(const char* version, const char* fs_src) {
    State& s = state();
    auto shader = [&](unsigned int type, const char* src) {
        unsigned int sh = s.CreateShader(type);
        const char* parts[2] = {version, src};
        s.ShaderSource(sh, 2, parts, nullptr);
        s.CompileShader(sh);
        int ok = 0;
        s.GetShaderiv(sh, GL_COMPILE_STATUS, &ok);
        if (!ok) { char log[512] = {}; s.GetShaderInfoLog(sh, sizeof log, nullptr, log); fprintf(stderr, "blur_gl3: %s\n", log); }
        return sh;
    };
    unsigned int vs = shader(GL_VERTEX_SHADER, kVertex), fs = shader(GL_FRAGMENT_SHADER, fs_src);
    unsigned int p = s.CreateProgram();
    s.AttachShader(p, vs);
    s.AttachShader(p, fs);
    s.LinkProgram(p);
    s.DeleteShader(vs);
    s.DeleteShader(fs);
    int ok = 0;
    s.GetProgramiv(p, GL_LINK_STATUS, &ok);
    return ok ? p : 0;
}

inline void ensure_targets(int w, int h) {
    State& s = state();
    if (s.tex[0] && w <= s.tw && h <= s.th) return;
    s.tw = (std::max)(w, s.tw);
    s.th = (std::max)(h, s.th);
    if (!s.tex[0]) { glGenTextures(2, s.tex); s.GenFramebuffers(2, s.fbo); }
    for (int i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, s.tex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, s.tw, s.th, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        s.BindFramebuffer(GL_FRAMEBUFFER, s.fbo[i]);
        s.FramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, s.tex[i], 0);
    }
}

inline void run(const ts::shell::BlurRegion& r) {
    State& s = state();
    GLint draw_fbo = 0, read_fbo = 0, vp[4];
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &draw_fbo);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &read_fbo);
    glGetIntegerv(GL_VIEWPORT, vp);   // ImGui's: the whole framebuffer
    const int fb_w = vp[2], fb_h = vp[3];
    int x0 = (std::max)(0, (int)r.min.x), y0 = (std::max)(0, (int)r.min.y);
    int x1 = (std::min)(fb_w, (int)(r.max.x + 0.999f)), y1 = (std::min)(fb_h, (int)(r.max.y + 0.999f));
    int w = x1 - x0, h = y1 - y0;
    if (w < 2 || h < 2) return;
    int gy0 = fb_h - y1;   // GL counts rows from the bottom

    ensure_targets(w, h);
    // 1. copy what's under the panel
    s.BindFramebuffer(GL_READ_FRAMEBUFFER, (unsigned int)draw_fbo);
    s.ActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, s.tex[0]);
    glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, x0, gy0, w, h);

    // 2. blur it: 0 -> 1 horizontally, 1 -> 0 vertically, twice
    glDisable(GL_BLEND);
    glEnable(GL_SCISSOR_TEST);
    s.BindVertexArray(s.vao);
    s.UseProgram(s.blur);
    s.Uniform1i(s.GetUniformLocation(s.blur, "tex"), 0);
    s.Uniform2f(s.GetUniformLocation(s.blur, "texel"), 1.f / (float)s.tw, 1.f / (float)s.th);
    s.Uniform4f(s.GetUniformLocation(s.blur, "params"), (std::max)(1.f, r.radius / 8.f), 0.f, (float)w / (float)s.tw, (float)h / (float)s.th);
    int dir_at = s.GetUniformLocation(s.blur, "dir");
    glViewport(0, 0, s.tw, s.th);
    glScissor(0, 0, w, h);
    for (int pass = 0; pass < 4; pass++) {
        int from = pass & 1, to = from ^ 1;
        s.BindFramebuffer(GL_FRAMEBUFFER, s.fbo[to]);
        glBindTexture(GL_TEXTURE_2D, s.tex[from]);
        s.Uniform2f(dir_at, (pass & 1) ? 0.f : 1.f, (pass & 1) ? 1.f : 0.f);
        glDrawArrays(GL_TRIANGLES, 0, 3);
    }

    // 3. back onto the framebuffer, inside the rounded rect
    s.BindFramebuffer(GL_DRAW_FRAMEBUFFER, (unsigned int)draw_fbo);
    s.BindFramebuffer(GL_READ_FRAMEBUFFER, (unsigned int)read_fbo);
    glViewport(vp[0], vp[1], vp[2], vp[3]);
    glScissor(x0, gy0, w, h);
    glEnable(GL_BLEND);
    s.BlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    s.UseProgram(s.composite);
    s.Uniform1i(s.GetUniformLocation(s.composite, "tex"), 0);
    s.Uniform4f(s.GetUniformLocation(s.composite, "rect"), (float)x0, (float)gy0, (float)x1, (float)(gy0 + h));
    s.Uniform4f(s.GetUniformLocation(s.composite, "params"), r.rounding, r.alpha, (float)w / (float)s.tw, (float)h / (float)s.th);
    glBindTexture(GL_TEXTURE_2D, s.tex[0]);
    glDrawArrays(GL_TRIANGLES, 0, 3);
}

} // namespace blur_gl3

// Loads what it needs, builds the shaders and registers the hook. glsl_version: the string you gave
// ImGui_ImplOpenGL3_Init ("#version 130", "#version 150"...). false: something failed (no blur; the
// Background blur setting stays greyed out).
inline bool blur_gl3_install(const char* glsl_version, void* (*get_proc)(const char*)) {
    using namespace blur_gl3;
    State& s = state();
    bool ok = true;
    auto load = [&](auto& fn, const char* name) { fn = (std::remove_reference_t<decltype(fn)>)get_proc(name); ok = ok && fn; };
    load(s.CreateShader, "glCreateShader"); load(s.ShaderSource, "glShaderSource"); load(s.CompileShader, "glCompileShader");
    load(s.GetShaderiv, "glGetShaderiv"); load(s.GetShaderInfoLog, "glGetShaderInfoLog"); load(s.CreateProgram, "glCreateProgram");
    load(s.AttachShader, "glAttachShader"); load(s.LinkProgram, "glLinkProgram"); load(s.GetProgramiv, "glGetProgramiv");
    load(s.UseProgram, "glUseProgram"); load(s.DeleteShader, "glDeleteShader"); load(s.GetUniformLocation, "glGetUniformLocation");
    load(s.Uniform1i, "glUniform1i"); load(s.Uniform2f, "glUniform2f"); load(s.Uniform4f, "glUniform4f");
    load(s.GenFramebuffers, "glGenFramebuffers"); load(s.BindFramebuffer, "glBindFramebuffer"); load(s.FramebufferTexture2D, "glFramebufferTexture2D");
    load(s.GenVertexArrays, "glGenVertexArrays"); load(s.BindVertexArray, "glBindVertexArray"); load(s.ActiveTexture, "glActiveTexture");
    load(s.BlendFuncSeparate, "glBlendFuncSeparate");
    if (!ok) return false;
    std::string version = std::string(glsl_version ? glsl_version : "#version 130") + "\n";
    s.blur = program(version.c_str(), kBlur);
    s.composite = program(version.c_str(), kComposite);
    if (!s.blur || !s.composite) return false;
    s.GenVertexArrays(1, &s.vao);   // core profiles draw nothing without one (the triangle needs no buffers)
    ts::shell::set_blur_hook([](const ts::shell::BlurRegion& r) { blur_gl3::run(r); });
    return true;
}
