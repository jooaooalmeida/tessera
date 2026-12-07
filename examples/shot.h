// Headless screenshot mode shared by the demo hosts that have one (GLFW + Metal, Win32 + Direct3D 11):
//   tessera_demo --shot out.png [opts] render offscreen and save a PNG (for docs and testing)
//     --frames N        frames to simulate at 60 fps (default 90)
//     --tab NAME        open a tab, --sub N picks its subtab
//     --light           light theme        --closed   menu hidden
//     --search TEXT     type into search   --toasts   show sample notifications
//     --click X,Y       click at a point     --rclick X,Y   right-click
//     --drag X,Y,X2,Y2  press, move and keep holding (to capture a drag in progress)
//     --dragrel X,Y,X2,Y2  the same, then release
//     --key NAME        press a key after the clicks (ImGui key name: Tab, DownArrow, Enter...)
//     --wheel X,Y,N     scroll the wheel N notches at a point (negative: down)
//     --move X,Y        final mouse position (hover states)
//     --crop X,Y,W,H    save only this region (points), at full pixel density
//     --zoom N          upscale the saved image N times (nearest neighbour)
//     --shift           hold Shift for the whole run
//     --size WxH        window size in points (default 1280x800)
//     --configs DIR     use this config folder as-is (default: a fresh temporary one)
//     --scale F         interface scale (1.25 = 125%)   --lang FILE  load a language file
//     --set PATH=VALUE  set a setting before the first frame (bool, int or float), e.g. settings.theme.roundness=0
//     --sleep MS        real milliseconds to wait each frame (pictures fetched from the web need real time)
//   tessera_demo --export-lang FILE    write a translation template with every key, then exit
//   tessera_demo --check-lang FILE     list what a language file is missing and what it has that nothing uses
#pragma once
#include "imgui.h"
#include <tessera/tessera.h>

#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <chrono>
#include <string>
#include <thread>
#include <vector>

namespace shot {

struct Args {
    const char* shot = nullptr;
    int frames = 90;
    const char* tab = nullptr;
    int sub = 0;
    bool light = false, closed = false, toasts = false, shift = false;
    const char* search = nullptr;
    struct Action { int kind; ImVec2 a, b; ImGuiKey key = ImGuiKey_None; };   // 0 click, 1 right click, 2 drag and hold, 3 drag and release, 4 key, 5 wheel
    std::vector<Action> actions;
    float crop[4] = {0, 0, 0, 0};
    int zoom = 1;
    ImVec2 move = ImVec2(-1, -1);
    int w = 1280, h = 800;
    float scale = 0.f;
    const char* lang = nullptr;
    const char* export_lang = nullptr;
    const char* check_lang = nullptr;
    const char* configs = nullptr;
    std::vector<std::string> sets;   // --set path=value
    int sleep_ms = 0;                // --sleep
};

inline ImVec2 parse_xy(const char* s) { float x = 0, y = 0; sscanf(s, "%f,%f", &x, &y); return ImVec2(x, y); }

inline ImGuiKey key_by_name(const char* name) {
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++)
        if (!strcmp(ImGui::GetKeyName((ImGuiKey)k), name)) return (ImGuiKey)k;
    return ImGuiKey_None;
}

inline Args parse(int argc, char** argv) {
    Args a;
    for (int i = 1; i < argc; i++) {
        auto is = [&](const char* f) { return strcmp(argv[i], f) == 0 && i + 1 < argc; };
        if (is("--shot")) a.shot = argv[++i];
        else if (is("--frames")) a.frames = atoi(argv[++i]);
        else if (is("--tab")) a.tab = argv[++i];
        else if (is("--sub")) a.sub = atoi(argv[++i]);
        else if (is("--search")) a.search = argv[++i];
        else if (is("--click")) a.actions.push_back({0, parse_xy(argv[++i]), ImVec2()});
        else if (is("--rclick")) a.actions.push_back({1, parse_xy(argv[++i]), ImVec2()});
        else if (is("--key")) { Args::Action ac{4, ImVec2(), ImVec2()}; ac.key = key_by_name(argv[++i]); a.actions.push_back(ac); }
        else if (is("--drag") || is("--dragrel")) { int kind = strcmp(argv[i], "--drag") ? 3 : 2; float v[4] = {}; sscanf(argv[++i], "%f,%f,%f,%f", &v[0], &v[1], &v[2], &v[3]); a.actions.push_back({kind, ImVec2(v[0], v[1]), ImVec2(v[2], v[3])}); }
        else if (is("--wheel")) { float v[3] = {}; sscanf(argv[++i], "%f,%f,%f", &v[0], &v[1], &v[2]); a.actions.push_back({5, ImVec2(v[0], v[1]), ImVec2(v[2], 0.f)}); }
        else if (is("--zoom")) a.zoom = atoi(argv[++i]);
        else if (is("--crop")) sscanf(argv[++i], "%f,%f,%f,%f", &a.crop[0], &a.crop[1], &a.crop[2], &a.crop[3]);
        else if (is("--move")) a.move = parse_xy(argv[++i]);
        else if (is("--size")) sscanf(argv[++i], "%dx%d", &a.w, &a.h);
        else if (is("--scale")) a.scale = (float)atof(argv[++i]);
        else if (is("--lang")) a.lang = argv[++i];
        else if (is("--export-lang")) a.export_lang = argv[++i];
        else if (is("--check-lang")) a.check_lang = argv[++i];
        else if (is("--configs")) a.configs = argv[++i];
        else if (is("--set")) a.sets.push_back(argv[++i]);
        else if (is("--sleep")) a.sleep_ms = atoi(argv[++i]);
        else if (!strcmp(argv[i], "--light")) a.light = true;
        else if (!strcmp(argv[i], "--closed")) a.closed = true;
        else if (!strcmp(argv[i], "--toasts")) a.toasts = true;
        else if (!strcmp(argv[i], "--shift")) a.shift = true;
    }
    return a;
}

// Shell options for a screenshot run: never touch real configs, and start clean every time.
inline void prepare_options(const Args& a, ts::shell::Options& opt) {
    if (!a.shot) return;
    std::error_code ec;
    std::filesystem::path tmp = std::filesystem::temp_directory_path(ec) / "tessera-shot-configs";
    opt.config_dir = a.configs ? a.configs : tmp.string();   // --configs: reproduce someone's saved state
    if (!a.configs) std::filesystem::remove_all(opt.config_dir, ec);
}

// After ts::shell::init() and the app's own setup. Returns false when the run should exit now
// (--export-lang).
inline bool after_init(const Args& a, int* exit_code) {
    if (a.shot) {
        ts::theme::set_dark(!a.light);
        if (a.tab) ts::shell::select(a.tab, a.sub);
        if (a.closed) ts::shell::set_open(false);
        if (a.scale > 0.f) ts::shell::set_scale(a.scale);
        for (const std::string& s : a.sets) {
            size_t eq = s.find('=');
            if (eq == std::string::npos) continue;
            std::string path = s.substr(0, eq), v = s.substr(eq + 1);
            if (auto b = ts::settings::get<bool>(path); b.valid()) b.set(v == "1" || v == "true" || v == "on");
            else if (auto n = ts::settings::get<int>(path); n.valid()) n.set(atoi(v.c_str()));
            else if (auto f = ts::settings::get<float>(path); f.valid()) f.set((float)atof(v.c_str()));
            else fprintf(stderr, "--set: no bool, int or float setting '%s'\n", path.c_str());
        }
    }
    if (a.export_lang) {
        bool ok = ts::i18n::export_template(a.export_lang);
        printf("%s %s\n", ok ? "wrote" : "FAILED", a.export_lang);
        *exit_code = ok ? 0 : 1;
        return false;
    }
    if (a.check_lang) {
        ts::i18n::Coverage cov;
        std::string err;
        if (!ts::i18n::check(a.check_lang, &cov, &err)) { fprintf(stderr, "%s\n", err.c_str()); *exit_code = 1; return false; }
        printf("%s: %d of %d keys translated (%.0f%%)\n", a.check_lang, cov.translated, cov.keys, cov.ratio() * 100.f);
        for (auto& k : cov.missing) printf("  missing  %s\n", k.c_str());
        for (auto& k : cov.unknown) printf("  unused   %s\n", k.c_str());
        *exit_code = 0;
        return false;
    }
    if (a.lang) { std::string err; if (!ts::i18n::load(a.lang, &err)) fprintf(stderr, "%s\n", err.c_str()); }
    return true;
}

// Feed this frame's simulated input. Call after the backends' NewFrame, before ImGui::NewFrame().
inline void input(const Args& a, int frame) {
    ImGuiIO& io = ImGui::GetIO();
    if (a.sleep_ms > 0) std::this_thread::sleep_for(std::chrono::milliseconds(a.sleep_ms));
    io.DeltaTime = 1.f / 60.f;   // deterministic animations
    if (a.shift && frame == 1) { io.AddKeyEvent(ImGuiMod_Shift, true); io.AddKeyEvent(ImGuiKey_LeftShift, true); }
    int k = frame - 20;
    for (size_t i = 0; i < a.actions.size(); i++) {
        const Args::Action& ac = a.actions[i];
        int at = (int)i * 12;
        if (ac.kind == 4) {
            if (k == at) io.AddKeyEvent(ac.key, true);
            if (k == at + 1) io.AddKeyEvent(ac.key, false);
            continue;
        }
        if (k == at - 1) io.AddMousePosEvent(ac.a.x, ac.a.y);
        if (ac.kind == 5) {
            if (k == at) io.AddMouseWheelEvent(0.f, ac.b.x);
            continue;
        }
        if (ac.kind >= 2) {   // 2 = drag and keep holding, 3 = drag and release
            if (k == at) io.AddMouseButtonEvent(0, true);
            if (k > at && k <= at + 10) { float t = (k - at) / 10.f; io.AddMousePosEvent(ac.a.x + (ac.b.x - ac.a.x) * t, ac.a.y + (ac.b.y - ac.a.y) * t); }
            if (ac.kind == 3 && k == at + 11) io.AddMouseButtonEvent(0, false);
        } else {
            if (k == at) io.AddMouseButtonEvent(ac.kind, true);
            if (k == at + 1) io.AddMouseButtonEvent(ac.kind, false);
        }
    }
    int after = 20 + (int)a.actions.size() * 12 + 2;
    bool dragging = !a.actions.empty() && a.actions.back().kind == 2;
    bool any_mouse = false;
    for (auto& ac : a.actions) any_mouse |= ac.kind != 4;
    if (frame == after && a.move.x >= 0 && !dragging) io.AddMousePosEvent(a.move.x, a.move.y);
    else if (frame == after && !any_mouse) io.AddMousePosEvent(-FLT_MAX, -FLT_MAX);
    if (a.toasts && frame == 5) {
        ts::shell::notify("Config saved", "Legit", ts::shell::Toast::Success);
        ts::shell::notify("Careful", "Triggerbot is bound to a key you also use to walk.", ts::shell::Toast::Warning);
    }
}

// Right after ImGui::NewFrame().
inline void after_new_frame(const Args& a, int frame) {
    if (a.search && frame == 2) ts::shell::set_search(a.search);
}

// The region to save, in pixels, for a framebuffer fw x fh pixels (crop is in points).
inline void crop_px(const Args& a, int fw, int fh, int* cx, int* cy, int* cw, int* ch) {
    *cx = 0; *cy = 0; *cw = fw; *ch = fh;
    if (a.crop[2] <= 0.f) return;
    float sx = (float)fw / a.w, sy = (float)fh / a.h;
    *cx = (int)(a.crop[0] * sx); if (*cx < 0) *cx = 0;
    *cy = (int)(a.crop[1] * sy); if (*cy < 0) *cy = 0;
    *cw = (int)(a.crop[2] * sx); if (*cw > fw - *cx) *cw = fw - *cx;
    *ch = (int)(a.crop[3] * sy); if (*ch > fh - *cy) *ch = fh - *cy;
}

} // namespace shot
