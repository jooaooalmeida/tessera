// Tessera demo menu. Backend independent: call demo_build() once after ts::init(), and
// demo_frame() every frame before ts::render().
#define IMGUI_DEFINE_MATH_OPERATORS
#include "demo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <string>
#include <tessera/tessera.h>

#if defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#elif defined(__APPLE__)
#include <mach-o/dyld.h>
#endif

namespace {
ts::Graph* g_speed = nullptr;
ts::Ref<bool>* g_bhop = nullptr;
float g_time = 0.f;

// ESP settings the preview card reads
struct Esp {
    ts::Var<bool> on, boxes, names, health, skeleton;
    ts::Var<ImVec4> box_col, name_col, skel_col;
    ts::Var<int> style, dist;
} g_esp;

ImU32 u32(ImVec4 c, float a = 1.f) { c.w *= a * ImGui::GetStyle().Alpha; return ImGui::ColorConvertFloat4ToU32(c); }

// ImGui 1.92.8 swapped AddRect's thickness / flags arguments and 1.93 renamed the corner flags;
// these keep the demo building on any version Tessera supports.
void outline(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c, float thickness) {
#if IMGUI_VERSION_NUM >= 19280
    dl->AddRect(a, b, c, 0.f, thickness, 0);
#else
    dl->AddRect(a, b, c, 0.f, 0, thickness);
#endif
}
#if IMGUI_VERSION_NUM >= 19300
const ImDrawFlags kRoundBottom = ImDrawFlags_RoundBottomLeft | ImDrawFlags_RoundBottomRight;
#else
const ImDrawFlags kRoundBottom = ImDrawFlags_RoundCornersBottom;
#endif

// A stand-in player drawn from the ESP settings, so changes show up as you make them.
void draw_esp_preview(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    float s = (b.y - a.y) / 200.f;   // follows the interface scale
    // a dusky scene behind the player, the same in both themes (it stands in for the game)
    dl->AddRectFilled(a, b, u32(ImVec4(0.09f, 0.11f, 0.15f, 1)), 7.f * s);
    dl->AddRectFilled(ImVec2(a.x, (a.y + b.y) * 0.5f + 60.f * s), b, u32(ImVec4(0, 0, 0, 0.18f)), 7.f * s, kRoundBottom);
    ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f + 8.f * s);
    float h = 128.f * s, w = 56.f * s;
    ImVec2 p0(c.x - w * 0.5f, c.y - h * 0.5f), p1(c.x + w * 0.5f, c.y + h * 0.5f);
    bool on = g_esp.on.active();
    float alpha = on ? 1.f : 0.35f;
    // the figure
    ImU32 body = u32(ImVec4(0.55f, 0.60f, 0.68f, 0.55f));
    dl->AddCircleFilled(ImVec2(c.x, p0.y + 13.f * s), 11.f * s, body);
    dl->AddRectFilled(ImVec2(c.x - 17.f * s, p0.y + 27.f * s), ImVec2(c.x + 17.f * s, c.y + 14.f * s), body, 8.f * s);
    dl->AddRectFilled(ImVec2(c.x - 15.f * s, c.y + 12.f * s), ImVec2(c.x - 3.f * s, p1.y), body, 5.f * s);
    dl->AddRectFilled(ImVec2(c.x + 3.f * s, c.y + 12.f * s), ImVec2(c.x + 15.f * s, p1.y), body, 5.f * s);
    if (g_esp.skeleton.active()) {
        ImU32 sk = u32(g_esp.skel_col.live(), alpha);
        ImVec2 neck(c.x, p0.y + 26.f * s), hip(c.x, c.y + 10.f * s);
        dl->AddLine(neck, hip, sk, 1.5f * s);
        dl->AddLine(neck, ImVec2(c.x - 24.f * s, c.y - 4.f * s), sk, 1.5f * s);
        dl->AddLine(neck, ImVec2(c.x + 24.f * s, c.y - 4.f * s), sk, 1.5f * s);
        dl->AddLine(hip, ImVec2(c.x - 9.f * s, p1.y - 2.f * s), sk, 1.5f * s);
        dl->AddLine(hip, ImVec2(c.x + 9.f * s, p1.y - 2.f * s), sk, 1.5f * s);
    }
    if (g_esp.boxes.active()) {
        ImVec4 bc = g_esp.box_col.live();
        ImU32 col = u32(bc, alpha), shade = u32(ImVec4(0, 0, 0, 0.5f), alpha);
        int style = g_esp.style.value();
        if (style == 0) { outline(dl, p0 - ImVec2(1, 1), p1 + ImVec2(1, 1), shade, 3.f * s); outline(dl, p0, p1, col, 1.5f * s); }
        else if (style == 1) {
            float l = 12.f * s;
            ImVec2 cs[4] = {p0, ImVec2(p1.x, p0.y), p1, ImVec2(p0.x, p1.y)};
            for (int i = 0; i < 4; i++) {
                float sx = (i == 1 || i == 2) ? -1.f : 1.f, sy = i >= 2 ? -1.f : 1.f;
                dl->AddLine(cs[i], cs[i] + ImVec2(l * sx, 0), col, 2.f * s);
                dl->AddLine(cs[i], cs[i] + ImVec2(0, l * sy), col, 2.f * s);
            }
        } else {   // a simple 3D box: two faces joined at the corners
            ImVec2 d(10.f * s, -8.f * s);
            outline(dl, p0, p1, col, 1.25f * s);
            outline(dl, p0 + d, p1 + d, u32(bc, alpha * 0.55f), 1.25f * s);
            ImVec2 cs[4] = {p0, ImVec2(p1.x, p0.y), p1, ImVec2(p0.x, p1.y)};
            for (auto& q : cs) dl->AddLine(q, q + d, u32(bc, alpha * 0.55f), 1.25f * s);
        }
    }
    if (g_esp.health.active()) {   // health bar, green to red from the top
        float hp = 0.72f;
        ImVec2 h0(p0.x - 8.f * s, p0.y), h1(p0.x - 5.f * s, p1.y);
        dl->AddRectFilled(h0 - ImVec2(1, 1), h1 + ImVec2(1, 1), u32(ImVec4(0, 0, 0, 0.6f), alpha));
        float top = h1.y - (h1.y - h0.y) * hp;
        dl->AddRectFilledMultiColor(ImVec2(h0.x, top), h1, u32(ImVec4(0.30f, 0.86f, 0.45f, 1), alpha), u32(ImVec4(0.30f, 0.86f, 0.45f, 1), alpha),
                                    u32(ImVec4(0.95f, 0.75f, 0.25f, 1), alpha), u32(ImVec4(0.95f, 0.75f, 0.25f, 1), alpha));
    }
    ImFont* f = ts::font_bold();
    float fs = 12.f * s;
    if (g_esp.names.active()) {
        const char* name = "nova";
        ImVec2 ts_ = f->CalcTextSizeA(fs, 1e9f, 0.f, name);
        dl->AddText(f, fs, ImVec2(c.x - ts_.x * 0.5f, p0.y - ts_.y - 4.f * s), u32(g_esp.name_col.live(), alpha), name);
    }
    char dist[32];
    snprintf(dist, sizeof dist, "%d m", std::min(42, g_esp.dist.value()));
    ImVec2 ds = ts::font_body()->CalcTextSizeA(fs - 1.f, 1e9f, 0.f, dist);
    dl->AddText(ts::font_body(), fs - 1.f, ImVec2(c.x - ds.x * 0.5f, p1.y + 4.f * s), u32(ImVec4(0.75f, 0.78f, 0.84f, 0.9f), alpha), dist);
}
} // namespace

// The folder holding the running executable ("" if the platform won't say).
static std::filesystem::path exe_dir() {
    namespace fs = std::filesystem;
    std::error_code ec;
#if defined(_WIN32)
    wchar_t buf[MAX_PATH];
    DWORD n = GetModuleFileNameW(nullptr, buf, MAX_PATH);
    if (n > 0 && n < MAX_PATH) return fs::path(buf).parent_path();
#elif defined(__APPLE__)
    char buf[4096];
    uint32_t size = sizeof buf;
    if (_NSGetExecutablePath(buf, &size) == 0) return fs::weakly_canonical(fs::path(buf), ec).parent_path();
#else
    fs::path p = fs::read_symlink("/proc/self/exe", ec);
    if (!ec) return p.parent_path();
#endif
    return {};
}

std::string demo_asset(const char* rel) {
    // beside the executable (the build copies the assets there), then the working directory and
    // its examples folder, then the source checkout the build was configured from
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::path exe = exe_dir();
    if (!exe.empty() && fs::exists(exe / rel, ec)) return (exe / rel).string();
    for (fs::path p : {fs::path(rel), fs::path("examples") / rel})
        if (fs::exists(p, ec)) return p.string();
#ifdef TESSERA_EXAMPLES_DIR
    return (fs::path(TESSERA_EXAMPLES_DIR) / rel).string();
#else
    return rel;
#endif
}

void demo_build(const char* layout_path) {
    using namespace ts;

    // profile: the status is a translatable text, e.g. for a subscription that ends:
    //   set_user("nova", text("demo.expires", "Expires {0}", {date(expiry_unix_time)}));
    set_user("nova", text("demo.plan", "Lifetime access"));

    // ---- Aim -----------------------------------------------------------------------------------
    auto& aim = tab("Aim", TS_ICON_CROSSHAIR);
    {
        auto& g = aim.subtab("General").group("Targeting");
        g.toggle("enabled", "Enabled", true).keybind(ImGuiKey_MouseX1, BindMode::Hold).tooltip("Aims while its key is held. Right-click to change the key.");
        // a value bind declared in code: holding Alt narrows the field of view (users add their own
        // from the right-click menu)
        g.slider("fov", "Field of view", 1.f, 180.f, 42.f, "%.0f\xC2\xB0").hotkey(ImGuiKey_LeftAlt, 10.f);
        g.combo("bone", "Target bone", {"Head", "Neck", "Chest", "Pelvis"}, 0);
        g.multi("hitboxes", "Hitboxes", {"Head", "Chest", "Stomach", "Arms", "Legs"}, 0b00011);
        g.checkbox("visible_only", "Visible targets only", true);
        g.checkbox("team", "Ignore teammates", true);

        auto& s = aim.subtab("General").group("Smoothing");
        s.slider("smooth", "Smoothing", 1.f, 20.f, 6.5f, "%.1f");
        s.range("reaction", "Reaction time", 0.f, 500.f, 80.f, 160.f, "%.0f ms");
        s.toggle("humanize", "Humanize movement", true);
        s.curve("curve", "Smoothing curve", ts::Curve{{0.f, 0.f}, {0.25f, 0.08f}, {0.55f, 0.62f}, {1.f, 1.f}}).badge("NEW")
            .tooltip("How the aim eases onto a target over time. Click to add a point, drag to move it, double-click a point to remove it.");

        auto& r = aim.subtab("Accuracy").group("Recoil");
        r.toggle("rcs", "Recoil control", true);
        r.slider("rcs_x", "Horizontal", 0, 100, 65, "%d%%");
        r.slider("rcs_y", "Vertical", 0, 100, 80, "%d%%");
        auto& t = aim.subtab("Accuracy").group("Trigger");
        t.toggle("trigger", "Triggerbot").keybind(ImGuiKey_LeftAlt, BindMode::Hold);
        t.slider("delay", "Delay", 0, 300, 40, "%d ms");
        t.checkbox("burst", "Burst fire");
    }

    // ---- Visuals -------------------------------------------------------------------------------
    auto& vis = tab("Visuals", TS_ICON_EYE);
    {
        auto& esp = vis.subtab("Players").group("ESP", 0);
        g_esp.on = esp.header_toggle("esp_enabled", true);
        auto boxes = esp.toggle("boxes", "Boxes", true).color(ImVec4(0.063f, 0.725f, 0.506f, 1.f));
        g_esp.boxes = boxes; g_esp.box_col = boxes.color_var();
        auto names = esp.toggle("names", "Names", true).color(ImVec4(1, 1, 1, 1));
        g_esp.names = names; g_esp.name_col = names.color_var();
        g_esp.health = esp.toggle("health", "Health bar", true);
        auto skel = esp.toggle("skeleton", "Skeleton").color(ImVec4(0.96f, 0.82f, 0.30f, 1.f));
        g_esp.skeleton = skel; g_esp.skel_col = skel.color_var();
        g_esp.style = esp.segmented("box_style", "Box style", {"2D", "Corners", "3D"}, 1).enabled_if([] { return g_esp.boxes.value(); }, "Turn on Boxes first");
        g_esp.dist = esp.slider("max_dist", "Max distance", 10, 500, 250, "%d m");

        auto& pv = vis.subtab("Players").group("Preview", 1);
        pv.preview(200.f, draw_esp_preview);
        pv.text("Changes apply as you make them. Try a rainbow box colour: click its swatch.");

        auto& ch = vis.subtab("Players").group("Chams", 1);
        auto chams = ch.toggle("chams", "Enabled").color(ImVec4(0.36f, 0.56f, 0.98f, 0.8f));
        ch.combo("material", "Material", {"Flat", "Glow", "Metallic", "Wireframe"}, 1).enabled_if([chams] { return chams.value(); }, "Turn on Chams first");
        ch.color("occluded", "Occluded colour", ImVec4(0.95f, 0.42f, 0.42f, 0.6f)).enabled_if([chams] { return chams.value(); }, "Turn on Chams first");
        ch.slider("glow", "Glow strength", 0.f, 1.f, 0.6f, "%.2f").enabled_if([chams] { return chams.value(); }, "Turn on Chams first");

        auto& env = vis.subtab("World").group("Environment");
        env.color("sky", "Sky colour", ImVec4(0.13f, 0.16f, 0.24f, 1.f), false);
        env.slider("brightness", "Brightness", 0.f, 2.f, 1.f, "%.2fx");
        env.toggle("night", "Night mode");
        env.input("skybox", "Custom skybox", "", "sky_name");

        auto& n = vis.subtab("World").group("Notifications");
        n.text("Toasts stack in the corner, pause while hovered and close on click.");
        n.button("Info", [] { notify("Heads up", "This is an informational message.", Toast::Info); }, TS_ICON_INFO);
        n.button("Success", [] { notify("Saved", "Everything went fine.", Toast::Success); }, TS_ICON_CIRCLE_CHECK);
        n.button("Warning", [] { notify("Careful", "Something needs your attention.", Toast::Warning); }, TS_ICON_TRIANGLE_ALERT);
        n.button("Error", [] { notify("Something failed", "The action could not be completed.", Toast::Error); }, TS_ICON_CIRCLE_X);
    }

    // ---- Movement ------------------------------------------------------------------------------
    auto& mov = tab("Movement", TS_ICON_GAUGE).badge("BETA");
    {
        auto& g = mov.group("Movement", 0);
        static auto bhop = g.toggle("bhop", "Bunny hop", true).keybind(ImGuiKey_Space, BindMode::Hold);
        g_bhop = &bhop;
        g.toggle("strafe", "Auto strafe", true);
        g.slider("strafe_speed", "Strafe speed", 0.f, 100.f, 70.f, "%.0f%%");
        g.combo("strafe_mode", "Strafe mode", {"Legit", "Rage", "Directional"}, 0);

        auto& o = mov.group("Speed graph", 1);
        o.text("The graph lives on screen even when the menu is closed. Open the menu to drag it.");
        o.keybind("panic", "Panic key", ImGuiMod_Ctrl | ImGuiKey_End, BindMode::Toggle);
        o.custom([](float w) {
            // a raw ImGui widget inside a card works too
            ImGui::TextDisabled("Samples per second");
            static int rate = 60;
            ImGui::SetNextItemWidth(w);
            ImGui::SliderInt("##rate", &rate, 10, 144);
        });
    }

    // ---- Misc: built from JSON -------------------------------------------------------------------
    on_action("greet", [] { notify("Hello from JSON", "This button was declared in layout.json", Toast::Success); });
    on_action("copy_config", [] { config::export_clipboard(); });
    std::string err;
    if (layout_path && !load_layout_file(layout_path, &err)) notify("Layout failed to load", err, Toast::Error, 8.f);

    // ---- Overlays --------------------------------------------------------------------------------
    g_speed = &overlay::graph("speed", "Speed", "u/s", 0.f, 0.f, 160);
    g_speed->fmt = "%.0f";
    overlay::watermark_ping([] { return 24.f + 6.f * std::sin(g_time * 0.7f); });
    overlay::spectators([] {
        // people come and go every few seconds
        // tr() is resolved every frame, so these follow the language
        const char* first = ts::tr("demo.first_person", "First person");
        const ts::Spectator all[] = {{"marlow", first}, {"kite", ts::tr("demo.free_cam", "Free cam")}, {"juno_7", first}, {"oslo", ts::tr("demo.third_person", "Third person")}};
        std::vector<ts::Spectator> now;
        int phase = (int)(g_time / 3.f);
        for (int i = 0; i < 4; i++) if (((phase + i * 3) % 5) < 3) now.push_back(all[i]);
        return now;
    });
}

void demo_frame() {
    // a fake speed signal: strafing bursts with a little noise
    g_time += ImGui::GetIO().DeltaTime;
    float t = g_time;
    float v = 250.f + 70.f * std::sin(t * 0.9f) + 35.f * std::sin(t * 2.7f + 1.f) + 12.f * std::sin(t * 9.1f);
    if (g_bhop && g_bhop->active()) v += 60.f;
    static float acc = 0.f;
    acc += ImGui::GetIO().DeltaTime;
    while (acc > 1.f / 60.f) { acc -= 1.f / 60.f; g_speed->push(v); }
}
