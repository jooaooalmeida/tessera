// Tessera, minimal: a stock Dear ImGui GLFW + OpenGL 3 program with a Tessera menu added.
// Everything Tessera-specific is marked with a "Tessera" comment. Build instructions are in
// docs/getting-started.md (no CMake needed: it's a list of .cpp files for your compiler).
#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"
#include "tessera.h"                                    // Tessera: the single header

#include <cmath>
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

// Your app's own state. Tessera can store values itself, or point at variables you already have.
static float g_zoom = 1.f;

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
#endif
    GLFWwindow* window = glfwCreateWindow(1280, 800, "Tessera - minimal", nullptr, nullptr);
    if (!window) return 1;
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::GetIO().IniFilename = nullptr;            // no imgui.ini: Tessera keeps its settings in configs/
    ImGui::GetIO().ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;   // feed the gamepad (the menu's navigation uses it)
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init(glsl);

    // Tessera: set up once, after the ImGui context and backends, before the first frame
    ts::shell::Options opt;
    opt.title = "My App";
    opt.menu_key = ImGuiKey_Insert;                     // shows / hides the menu
    ts::shell::init(opt);

    // Tessera: build the menu. Keep the handles: reading one is a pointer read.
    auto& scene = ts::shell::tab("Scene", TS_ICON_SHAPES);
    auto& look = scene.group("Circle");
    auto show = look.toggle("show", "Show circle", true).color(ImVec4(0.06f, 0.73f, 0.51f, 1.f));
    auto radius = look.slider("radius", "Radius", 10.f, 300.f, 120.f, "%.0f px");
    auto sides = look.slider("sides", "Sides", 3, 64, 48);
    auto shape = look.segmented("fill", "Style", {"Outline", "Filled"}, 1);
    look.slider("zoom", "Zoom", 0.5f, 2.f, 1.f, "%.2fx").bind(&g_zoom);   // writes straight into g_zoom

    auto& motion = scene.group("Motion");
    auto spin = motion.toggle("spin", "Spin", true)
                    .tooltip("Right-click any setting to bind keys to it.");
    auto speed = motion.slider("speed", "Speed", 0.f, 5.f, 1.f, "%.1f");
    motion.button("Say hello", [] { ts::shell::notify("Hello", "Buttons run any code you give them.", ts::shell::Toast::Success); });

    // Tessera: an overlay widget that stays on screen even when the menu is closed
    ts::overlay::Graph& fps = ts::overlay::graph("fps", "Frame rate", "fps");

    float angle = 0.f;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // Your app, using the values (Tessera already handled the menu key and key binds)
        ImGuiIO& io = ImGui::GetIO();
        fps.push(io.Framerate);
        if (spin.active()) angle += speed.value() * io.DeltaTime;   // on and usable (a key bind may be holding it)
        if (show.active()) {
            ImDrawList* dl = ImGui::GetBackgroundDrawList();
            ImVec2 c(io.DisplaySize.x * 0.5f, io.DisplaySize.y * 0.5f);
            float r = radius.value() * g_zoom;
            ImU32 color = ImGui::ColorConvertFloat4ToU32(show.color_var().live());   // live(): animated colours too
            dl->PathClear();
            for (int i = 0; i < sides.value(); i++) {
                float a = angle + 6.2831853f * (float)i / (float)sides.value();
                dl->PathLineTo(ImVec2(c.x + std::cos(a) * r, c.y + std::sin(a) * r));
            }
            if (shape.value() == 1) dl->PathFillConvex(color); else dl->PathStroke(color, ImDrawFlags_Closed, 3.f);
        }
        // Clicks and keys that land on the menu shouldn't also reach your app
        if (!io.WantCaptureMouse && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) { /* your click handling */ }

        ts::shell::render();                                   // Tessera: every frame, between NewFrame and Render

        ImGui::Render();
        int w, h;
        glfwGetFramebufferSize(window, &w, &h);
        glViewport(0, 0, w, h);
        glClearColor(0.09f, 0.11f, 0.15f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
        glfwSwapBuffers(window);
    }

    ts::shell::shutdown();                                     // Tessera: before destroying the ImGui context
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}
