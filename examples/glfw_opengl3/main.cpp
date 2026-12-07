// Tessera demo host: GLFW + OpenGL 3 (Windows, Linux, macOS).
// The whole integration is the three ts:: calls marked below; everything else is the stock
// Dear ImGui GLFW/OpenGL3 setup.
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include <tessera/tessera.h>
#include "demo.h"

#include <cstdio>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#if defined(__APPLE__)
#include <OpenGL/gl3.h>
#elif defined(_WIN32)
#include <windows.h>
#include <GL/gl.h>
#else
#include <GL/gl.h>
#endif
#include "blur_gl3.h"   // optional: background blur behind see-through panels

int main() {
    if (!glfwInit()) return 1;
#if defined(__APPLE__)
    const char* glsl = "#version 150";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 2);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#else
    const char* glsl = "#version 130";
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 0);
#endif
    GLFWwindow* window = glfwCreateWindow(1280, 800, "Tessera - GLFW + OpenGL 3", nullptr, nullptr);
    if (!window) return 1;
    glfwMakeContextCurrent(window);
    // vsync: frames lock to the refresh rate of the monitor the window is on (so 144 fps on a 144 Hz
    // screen even if another one runs at 240). Occasional missed frames come from the driver and
    // compositor; use the D3D11 host for the lowest latency on Windows.
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;            // no imgui.ini: Tessera keeps its settings in configs/
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // feed the gamepad (the menu's navigation uses it)
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl);
    blur_gl3_install(glsl, [](const char* name) { return (void*)glfwGetProcAddress(name); });

    ts::shell::Options opt;                                   // 1. after the ImGui context and backends
    opt.language_dir = demo_asset("lang");
    demo_options(opt);
    ts::shell::init(opt);
    demo_build();

    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        demo_frame();
        ts::shell::render();                                  // 2. every frame, between NewFrame and Render

        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.09f, 0.11f, 0.15f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ts::shell::shutdown();                                    // 3. before destroying the ImGui context
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
