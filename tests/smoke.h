// Shared by the smoke test's translation units: smoke_test.cpp (which compiles Tessera's
// implementation and may poke at internals), toolkit_host.cpp, component_test.cpp and overlay_test.cpp (public header only).
#pragma once
#include "tessera.h"

#include <cstdio>
#include <functional>

extern int g_fail;
extern ImVec2 g_display;
// the host's own ImGui code, run every frame before / after ts::shell::render()
extern std::function<void()> g_host_ui;
extern std::function<void()> g_host_ui_after;

// render n frames headlessly with this delta time
void frame(int n = 1, float dt = 1.f / 60.f);
// move the mouse to p, press and release a button (three frames)
void click(ImVec2 p, int button = 0);
// a host that uses only the public UI toolkit
void toolkit_host(const ts::shell::Options& o);
// a component of the host's own, through the public Component API (component_test.cpp)
void component_test(const ts::shell::Options& o);
// an overlay of the host's own, through the public Overlay API (overlay_test.cpp)
void overlay_test(const ts::shell::Options& o);
// the built-in radio, chips, stepper, progress, alert, info, buttons, date and textarea rows (library_test.cpp)
void library_test(const ts::shell::Options& o);
// the reworked shell: settings screen, configs and scripts tabs, modals, code editor, high contrast (shell_test.cpp)
void shell_test(const ts::shell::Options& o);
// the ui-expansion features: core options, slider options, confirmations, component hooks (expansion_test.cpp)
void expansion_test(const ts::shell::Options& o);

#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x); g_fail++; } } while (0)
