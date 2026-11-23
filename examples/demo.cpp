// Tessera demo menu. Backend independent: call demo_build() once after ts::shell::init(), and
// demo_frame() every frame before ts::shell::render().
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
ts::overlay::Graph* g_speed = nullptr;
ts::Ref<bool>* g_bhop = nullptr;
float g_time = 0.f;

// the Toolkit tab's player bar overlay and what it controls
struct Player { bool playing = true, muted = false; float pos = 0.35f; int track = 1; } g_player;

// A component of the app's own, built exactly like the built-in ones (ts::component::Component<T>):
// five stars, hover previews, click sets (click the same star again to clear). Tessera gives it the
// label, tooltip, right-click menu, value binds, undo and configs.
class Stars : public ts::component::Component<int> {
public:
    float height(float) const override { return std::round(ts::style::dp(30.f)); }
    float min_control_width() const override { return 5 * std::round(ts::style::dp(22)); }   // five stars, never squeezed
    bool draw(ts::component::Ctx& c, int& v) override {
        using namespace ts;
        const float s = style::dp(22);
        const Box all = c.control.right(5 * s, c.control.h());   // at the right end of the control
        Box stars = all;
        int hovered = -1;
        bool changed = false;
        for (int i = 0; i < 5; i++) {
            Box star = stars.take_left(s).left(s, s);
            ImGui::SetCursorScreenPos(star.min);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##star", star.size())) { v = v == i + 1 ? 0 : i + 1; changed = true; }
            if (ImGui::IsItemHovered()) hovered = i;
            ImGui::PopID();
        }
        stars = all;
        for (int i = 0; i < 5; i++) {
            Box star = stars.take_left(s).left(s, s);
            bool on = hovered >= 0 ? i <= hovered : i < v;
            ImGui::PushID(i);
            float lit = animation::anim(ImGui::GetID("lit"), on ? 1.f : 0.f, 20.f);
            ImGui::PopID();
            draw::icon_in(star, TS_ICON_STAR, {.color = on ? style::colors().warning : style::colors().faint, .alpha = 0.5f + 0.5f * lit, .px = style::dp(16), .dl = c.dl});
        }
        return changed;
    }
    void clamp(int& v) const override { v = std::clamp(v, 0, 5); }                  // configs, paste and binds stay in range
    std::string format(const int& v) const override { return std::to_string(v) + " / 5"; }   // the binds editor
};

// An overlay of the app's own, built exactly like the built-in ones (ts::overlay::Overlay): the player
// bar, fixed to the top edge and interactive. It's listed: its toggle is in Settings > Overlays, with
// its own option under it.
class PlayerBar : public ts::overlay::Overlay {
public:
    ts::overlay::Opts defaults() const override {
        return {.draggable = false, .interactive = true, .anchor = ts::overlay::Anchor::Top, .offset = {0, 20}, .visible = false, .order = 50};
    }
    void settings(ts::shell::Group& g) override { show_time_ = g.toggle("player_bar_time", "Show playback time", true); }
    ImVec2 draw(ts::overlay::Ctx& c) override {
        using namespace ts;
        const style::Colors& t = style::colors();
        bool show_time = !show_time_.valid() || show_time_.value();
        const float pad = style::dp(8), btn = style::dp(32), gap = style::dp(6), seek_w = style::dp(220), time_w = show_time ? style::dp(92) : 0.f;
        ImVec2 size(pad * 2 + btn * 3 + seek_w + time_w + gap * (show_time ? 4 : 3), btn + pad * 2);
        Box bar = Box::at(c.pos, size);
        draw::card(bar, 1.f, style::rounding(style::Shape::Card), c.dl);
        Box row = bar.inset(pad, pad);
        ImGui::SetCursorScreenPos(row.take_left(btn, gap).min);
        if (ui::icon_button("##play", g_player.playing ? TS_ICON_PAUSE : TS_ICON_PLAY, {.flat = true, .tooltip = "Play / pause"})) g_player.playing = !g_player.playing;
        Box seek = row.take_left(seek_w, gap);
        ImGui::SetCursorScreenPos(ImVec2(seek.min.x, seek.center().y - style::dp(12)));
        ImGui::SetNextItemWidth(seek.w());
        ui::slider("##seek", &g_player.pos, 0.f, 1.f, "%.2f");
        if (show_time) {
            char time[48];
            int sec = (int)(g_player.pos * 1440.f);
            snprintf(time, sizeof time, "%d:%02d / 24:00", sec / 60, sec % 60);
            draw::text_in(row.take_left(time_w, gap), time, {.color = t.muted, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = c.dl});
        }
        ImGui::SetCursorScreenPos(row.take_left(btn, gap).min);
        if (ui::icon_button("##subs", TS_ICON_CAPTIONS, {.lit = ui::popover_open("subs"), .flat = true, .tooltip = "Subtitles"})) ui::toggle_popover("subs");
        if (ui::begin_popover("subs", {.width = 220, .align = 0.5f})) {
            const char* names[] = {"Off", "English", "Portugu\xC3\xAAs"};
            const char* codes[] = {nullptr, "en", "pt"};
            ui::menu_header("Subtitles", "3 tracks");
            for (int i = 0; i < 3; i++)
                if (ui::menu_item(names[i], {.hint = codes[i], .checked = g_player.track == i})) g_player.track = i;
            ui::end_popover();
        }
        ImGui::SetCursorScreenPos(row.take_left(btn).min);
        if (ui::icon_button("##mute", g_player.muted ? TS_ICON_VOLUME_X : TS_ICON_VOLUME_2, {.lit = g_player.muted, .flat = true, .tooltip = "Mute"})) g_player.muted = !g_player.muted;
        return size;
    }

private:
    ts::Var<bool> show_time_;
};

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
    ImFont* f = ts::font::get(ts::style::Weight::Bold);
    float fs = 12.f * s;
    if (g_esp.names.active()) {
        const char* name = "nova";
        ImVec2 ts_ = f->CalcTextSizeA(fs, 1e9f, 0.f, name);
        dl->AddText(f, fs, ImVec2(c.x - ts_.x * 0.5f, p0.y - ts_.y - 4.f * s), u32(g_esp.name_col.live(), alpha), name);
    }
    char dist[32];
    snprintf(dist, sizeof dist, "%d m", std::min(42, g_esp.dist.value()));
    ImVec2 ds = ts::font::get()->CalcTextSizeA(fs - 1.f, 1e9f, 0.f, dist);
    dl->AddText(ts::font::get(), fs - 1.f, ImVec2(c.x - ds.x * 0.5f, p1.y + 4.f * s), u32(ImVec4(0.75f, 0.78f, 0.84f, 0.9f), alpha), dist);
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

void demo_build() {
    using namespace ts;
    using namespace ts::shell;

    // profile: the status is a translatable text, e.g. for a subscription that ends:
    //   set_user("nova", i18n::text("demo.expires", "Expires {0}", {i18n::date(expiry_unix_time)}));
    set_user("nova", i18n::text("demo.plan", "Lifetime access"));

    // ---- Aim -----------------------------------------------------------------------------------
    auto& aim = tab("Aim", TS_ICON_CROSSHAIR);
    {
        auto& g = aim.subtab("General").group("Targeting");
        g.toggle("enabled", "Enabled", true).tooltip("Right-click to add key binds of your own.");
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
        t.toggle("trigger", "Triggerbot");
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
        static auto bhop = g.toggle("bhop", "Bunny hop", true);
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

    // ---- Toolkit: built only from the public API, like the built-ins (ts::style, ts::draw, ts::ui, --
    // Group::control, a component and an overlay of the app's own). See docs/getting-started.md.
    auto& kit = tab("Toolkit", TS_ICON_BLOCKS).badge("NEW");
    {
        auto& g = kit.group("Custom controls", 0);
        // a text value with a host-drawn control: saved with configs, undoable, resettable
        g.control<std::string>("folder", "Video folder", "", [](component::Ctx& c, std::string& v) {
            static const char* folders[] = {"~/Videos", "~/Movies/Series", "D:/Media/Anime"};
            static int next = 0;
            Box b = c.control;
            ImGui::SetCursorScreenPos(b.take_right(style::dp(84), style::dp(8)).min);
            bool changed = false;
            if (ui::button("Browse##folder", {.icon = TS_ICON_FOLDER_OPEN, .size = {84, 32}})) {
                v = folders[next++ % 3];   // a real host opens a folder dialog here
                changed = true;
            }
            draw::text_in(b, v.empty() ? "Not set" : v.c_str(), {.color = v.empty() ? style::colors().faint : style::colors().muted, .size = style::TextSize::Control});
            return changed;
        }, {.min_width = 160})
            .tooltip("A custom control: saved with configs, undoable, and reset from the right-click menu.")
            .menu_item("Detect automatically", TS_ICON_WAND_SPARKLES, [] { settings::get<std::string>("toolkit.folder").set("~/Videos"); });

        // an option drawn with ts::draw and plain ImGui buttons, in the theme's colours
        g.control<int>("marker", "Marker colour", 0, [](component::Ctx& c, int& v) {
            const style::Colors& t = style::colors();
            const ImVec4 colors[] = {t.accent, t.info, t.success, t.warning, t.danger};
            const float d = style::dp(18), gap = style::dp(8);
            Box b = c.control;
            Box dots = b.take_right(5 * d + 4 * gap);
            bool changed = false;
            for (int i = 0; i < 5; i++) {
                Box dot = dots.take_left(d, gap).left(d, d);
                ImGui::SetCursorScreenPos(dot.min);
                ImGui::PushID(i);
                if (ImGui::InvisibleButton("##dot", dot.size())) { v = i; changed = true; }
                float hv = animation::anim(ImGui::GetItemID(), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
                float sel = animation::anim(ImGui::GetID("sel"), v == i ? 1.f : 0.f, 16.f);
                ImGui::PopID();
                ImVec2 ctr = dot.center();
                c.dl->AddCircleFilled(ctr, d * 0.5f - style::dp(2) * (1.f - hv), style::col(colors[i]));
                if (sel > 0.01f) c.dl->AddCircle(ctr, d * 0.5f + style::dp(3), style::col(colors[i], sel), 0, style::dp(1.5f));
            }
            return changed;
        }, {.height = 30, .min_width = 5 * 18 + 4 * 8 + 4});

        // a float shown as a segmented control: custom bool / int / float controls take value binds
        g.control<float>("speed", "Playback speed", 1.f, [](component::Ctx& c, float& v) {
            static const float speeds[] = {0.5f, 1.f, 1.5f, 2.f};
            int sel = 1;
            for (int i = 0; i < 4; i++) if (std::fabs(v - speeds[i]) < 0.01f) sel = i;
            ImGui::SetNextItemWidth(c.control.w());
            if (!ui::segmented("##speed", &sel, {"0.5x", "1x", "1.5x", "2x"})) return false;
            v = speeds[sel];
            return true;
        }, {.min_width = 176}).tooltip("Right-click to bind keys to speeds, like any built-in slider.");

        auto& r = kit.group("Drawn with the toolkit", 1);
        // display-only content in the same row box
        r.custom_row([](component::Ctx& c) {
            const style::Colors& t = style::colors();
            Box b = c.row;
            c.dl->AddRectFilled(b.min, b.max, style::col(t.raised), style::rounding());
            Box in = b.inset(style::dp(10), style::dp(10));
            Box art = in.take_left(in.h(), style::dp(12));
            draw::gradient_rect(art, style::rounding(style::Shape::Small), art.min, art.max, style::accent(0.f), style::accent(1.f), c.dl);
            draw::icon_in(art, TS_ICON_CLAPPERBOARD, {.color = t.on_accent, .px = style::dp(18), .dl = c.dl});
            Box title = in.take_top(in.h() * 0.5f);
            const char* name = "Episode 4: The Long Night";
            const float badge_w = style::dp(40);   // "NEW" and the gap before it
            float tw = std::min(draw::text_size(name, {.weight = style::Weight::Bold}).x, std::max(0.f, title.w() - badge_w));
            draw::text_in(title.left(tw, title.h()), name, {.weight = style::Weight::Bold, .dl = c.dl});   // shortened with "..." when narrow
            draw::badge(ImVec2(title.min.x + tw + style::dp(8), title.center().y), "NEW", 1.f, c.dl);
            draw::text_in(in, "Season 2  \xC2\xB7  47 min", {.color = t.muted, .size = style::TextSize::Small, .dl = c.dl});
        }, {.height = 64, .full_width = true});

        // a component of the app's own (Stars, above): a peer of the built-in components
        r.add<Stars>("rating", "Rating", 3).tooltip("A component class of the app's own: hover previews, click sets, right-click resets or binds keys.");
        r.text("Every row in this card is drawn by the app with ts::draw and ts::ui, and still saves, undoes and resets like the built-in rows. The player bar (Settings > Overlays) is an overlay of the app's own.");
    }

    // the player bar: an overlay of the app's own (PlayerBar, above), listed in Settings > Overlays
    overlay::add<PlayerBar>("player_bar", "Player bar");

    // ---- Overlays --------------------------------------------------------------------------------
    g_speed = &overlay::graph("speed", "Speed", "u/s", 0.f, 0.f, 160);
    g_speed->fmt = "%.0f";
    overlay::watermark_ping([] { return 24.f + 6.f * std::sin(g_time * 0.7f); });
    overlay::spectators([] {
        // people come and go every few seconds
        // tr() is resolved every frame, so these follow the language
        const char* first = ts::i18n::tr("demo.first_person", "First person");
        const ts::overlay::Spectator all[] = {{"marlow", first}, {"kite", ts::i18n::tr("demo.free_cam", "Free cam")}, {"juno_7", first}, {"oslo", ts::i18n::tr("demo.third_person", "Third person")}};
        std::vector<ts::overlay::Spectator> now;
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

    // playback moves the player bar's seek bar
    if (g_player.playing) {
        ts::Var<float> speed = ts::settings::get<float>("toolkit.speed");
        g_player.pos += ImGui::GetIO().DeltaTime / 1440.f * (speed.valid() ? speed.value() : 1.f);
        if (g_player.pos > 1.f) g_player.pos = 0.f;
    }
}
