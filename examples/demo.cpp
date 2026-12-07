// Tessera demo menu. Backend independent: call demo_build() once after ts::shell::init(), and
// demo_frame() every frame before ts::shell::render().
#define IMGUI_DEFINE_MATH_OPERATORS
#include "demo.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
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
// What a scripting runtime would do when a script starts or reloads, minus running it: the demo
// reads "-- @toggle id Label" and "-- @slider id min max default Label" lines and declares those
// settings (scripts::group), and logs what it found (scripts::log). Your runtime would do this from
// the script's own calls instead.
void demo_script_load(const ts::scripts::Script& s) {
    using namespace ts;
    std::string text = scripts::read(s.name);
    int declared = 0, functions = 0, lines = 0;
    size_t at = 0;
    while (at <= text.size()) {
        size_t end = text.find('\n', at);
        if (end == std::string::npos) end = text.size();
        std::string line = text.substr(at, end - at);
        at = end + 1;
        lines++;
        if (line.find("function ") != std::string::npos) functions++;
        if (line.find("print(") != std::string::npos) scripts::log(s.name, "print: " + line.substr(line.find("print(")));
        char id[64] = {}, label[128] = {};
        float lo = 0, hi = 0, def = 0;
        if (sscanf(line.c_str(), "-- @toggle %63s %127[^\r\n]", id, label) == 2) {
            scripts::group(s.name).toggle(id, label, false);
            declared++;
        } else if (sscanf(line.c_str(), "-- @slider %63s %f %f %f %127[^\r\n]", id, &lo, &hi, &def, label) == 5) {
            scripts::group(s.name).slider(id, label, lo, hi, def, "%.0f");
            declared++;
        }
    }
    char msg[160];
    snprintf(msg, sizeof msg, "Loaded %d lines: %d functions, %d settings", lines, functions, declared);
    scripts::log(s.name, msg);
    if (functions == 0) scripts::log(s.name, "No function to call: the script does nothing", scripts::Level::Warning);
    scripts::set_error(s.name, s.bytes == 0 ? "Empty file: nothing to run" : "");
    if (s.bytes == 0) scripts::log(s.name, "Empty file", scripts::Level::Error);
}

ts::overlay::Graph* g_speed = nullptr;
ts::Ref<bool>* g_bhop = nullptr;
float g_time = 0.f;
// the Components tab's pretend download (Progress rows read it every frame)
float g_download = 0.f;
int g_menu_shown = 0, g_menu_hidden = 0;   // Options::on_open / on_close (Components > Feedback)
float g_toast_progress = -1.f;            // the "Progress" toast's upload (Visuals > World)
ts::shell::ToastHandle g_progress_toast;
bool g_downloading = true;

// a muted, wrapping line under plain-value controls
void demo_hint(const char* text) {
    ImGui::PushStyleColor(ImGuiCol_Text, ts::style::colors().muted);
    ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + ImGui::CalcItemWidth());   // inside the card
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
    ImGui::PopStyleColor();
}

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

void demo_options(ts::shell::Options& o) {
    // a game frees its cursor while the menu is open and takes it back after (here: just counted)
    o.on_open = [] { g_menu_shown++; };
    o.on_close = [] { g_menu_hidden++; };
}

void demo_build() {
    using namespace ts;
    using namespace ts::shell;

#if defined(_WIN32)
    // the colour picker's eyedropper: only the app can read the screen. This reads the desktop
    // under the point (GDI), which covers the app's own window and anything behind it.
    ui::set_eyedropper([](ImVec2 at, ImVec4* out) {
        HWND hwnd = GetForegroundWindow();
        POINT pt{(LONG)at.x, (LONG)at.y};
        if (!hwnd || !ClientToScreen(hwnd, &pt)) return false;
        HDC dc = GetDC(nullptr);
        COLORREF c = GetPixel(dc, pt.x, pt.y);
        ReleaseDC(nullptr, dc);
        if (c == CLR_INVALID) return false;
        *out = ImVec4(GetRValue(c) / 255.f, GetGValue(c) / 255.f, GetBValue(c) / 255.f, 1.f);
        return true;
    });
#endif

    // profile: the status is a translatable text, e.g. for a subscription that ends:
    //   set_user("nova", i18n::text("demo.expires", "Expires {0}", {i18n::date(expiry_unix_time)}));
    set_user("nova", i18n::text("demo.plan", "Lifetime access"));

    // Configs: a config keeps only its author's id; your backend says who that is. Here a table
    // stands in for it (a real resolver would start a request and return false until it's back).
    config::set_author("u_1001");   // the signed-in user: stamped into configs they create
    config::set_author_resolver([](const std::string& id, config::Author& out) {
        if (id == "u_1001") { out.name = "nova"; out.detail = "You"; return true; }
        if (id == "u_2002") { out.name = "kairo"; out.detail = "Verified"; return true; }
        if (id == "u_3003") { out.name = "mei"; return true; }
        return false;
    });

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
        n.buttons({
            {.label = "Undo", .on_click = [] {
                 notify("Config deleted", {.body = "\"Legit\" was moved to the bin.", .type = Toast::Warning, .seconds = 8.f,
                                           .actions = {{"Undo", [] { notify("Restored", "\"Legit\" is back.", Toast::Success, 2.f); }}, {"Details", [] {}}}});
             }, .icon = TS_ICON_MOUSE_POINTER_CLICK},
            {.label = "Upload", .on_click = [] {
                 g_toast_progress = 0.f;
                 g_progress_toast = notify("Uploading clip", {.body = "clip_0412.mp4", .seconds = 2.5f, .progress = 0.f, .icon = TS_ICON_UPLOAD});
             }, .icon = TS_ICON_UPLOAD},
            {.label = "Repeat", .on_click = [] { notify("Enemy spotted", "North-east, 40 m", Toast::Info, 3.f); }, .icon = TS_ICON_COPY},
        });
        n.buttons({
            {.label = "Sticky", .on_click = [] { notify("Stays until closed", {.body = "seconds = 0. Click it, or Dismiss all.", .seconds = 0.f}); }, .icon = TS_ICON_PIN},
            {.label = "Dismiss all", .on_click = [] { dismiss_toasts(); }, .icon = TS_ICON_X},
        });
        n.text("Repeats count up (x2, x3...) instead of piling up. The corner is a user choice: Settings > Interface > Notifications.");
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

    // ---- Components: every built-in row kind, one page per family ---------------------------------
    auto& lib = tab("Components", TS_ICON_COMPONENT).badge("NEW");
    {
        // text, numbers and dates
        auto& in = lib.subtab("Inputs").group("Text", 0);
        in.input("name", "Display name", "nova", "Your name");
        in.textarea("bio", "About you", "", "A few words about yourself...", 4).tooltip("Multi-line text: Enter starts a new line.");
        in.keybind("shortcut", "Shortcut", ImGuiMod_Ctrl | ImGuiKey_K, BindMode::Toggle);
        in.keybind("quick_search", "Search", ImGuiMod_Ctrl | ImGuiKey_K, BindMode::Toggle)
            .tooltip("Shares Ctrl+K with Shortcut on purpose: the warning sign lists the other row, and both keep working. "
                     "Binding a key that's taken shows a toast. Gamepad buttons bind too (Pad A, LB, D-pad...).");
        in.list("watch", "Watch list", {"Dune", "Arrival", "Blade Runner"}, "Add a film")
            .validate([](const std::string& s) { return s.size() > 40 ? "Keep titles under 40 characters" : ""; })
            .tooltip("Double-click an entry to edit it. Paste several lines to add them all. Entries are unique.");
        in.input("api_key", "API key", "", "sk-...").password().local().tooltip("password(): dots, with an eye to peek. local(): never in shared configs.");
        in.input("tag", "Clan tag", "", "4 letters").max_length(4).allow_chars("ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789")
            .validate([](const std::string& s) { return !s.empty() && s.size() < 2 ? "At least 2 characters" : ""; })
            .tooltip("max_length(4), allow_chars(A-Z 0-9) and validate(): try typing one letter.");
        in.file("skybox", "Skybox image", "", {.filters = {{"Pictures", "*.png;*.jpg"}}, .title = "Pick a skybox", .hint = "No file"})
            .tooltip("The system's file dialog, on its own thread so the frame never waits.");
        auto& code = lib.subtab("Inputs").group("Code", 0);
        code.code("shader", "Fragment shader",
                  "#version 330 core\n// tint everything with the accent\nuniform vec4 accent;\nout vec4 color;\n\nvoid main() {\n    color = mix(vec4(1.0), accent, 0.35);\n}\n",
                  &ui::CodeLanguage::cpp(), 7)
            .tooltip("Highlighted, with line numbers and auto-indent. The button on the right opens it in a modal.");

        auto& num = lib.subtab("Inputs").group("Numbers", 1);
        num.slider("volume", "Volume", 0.f, 100.f, 65.f, "%.0f%%");
        num.slider("threads", "Worker threads", 1, 32, 8);
        num.range("hours", "Working hours", 0.f, 24.f, 9.f, 17.f, "%.0f:00");
        num.stepper("copies", "Copies", 1, 99, 2).tooltip("Click or hold - and +, or hover and use the arrow keys.");
        num.stepper("margin", "Margin", 0, 64, 8, 4, "%d px");
        num.slider("quality", "Quality", 0.f, 100.f, 50.f, "%.0f").stop(0.f, "Low").stop(50.f, "Medium").stop(100.f, "High").step(5.f)
            .tooltip("Named stops: the knob snaps to them when dragged close. step(5): values move in fives.");
        num.slider("frequency", "Cutoff frequency", 20.f, 20000.f, 1000.f, "%.0f Hz").log_scale().ticks(4)
            .tooltip("log_scale(): 20 Hz to 20 kHz, with as much room for the low end as the high end.");
        num.slider("gain", "Gain", 0.f, 2.f, 1.f, "%.2fx").soft_range().tooltip("soft_range(): click the value and type 3 to go past the end.");
        auto& dates = lib.subtab("Inputs").group("Dates and colours", 1);
        dates.date("release", "Release date", -1000000).tooltip("A calendar in the language's own month names and date format.");
        dates.date("deadline", "Deadline", component::date_days(2026, 12, 24), component::date_days(2026, 1, 1), component::date_days(2027, 12, 31))
            .tooltip("Limited to 2026-2027: days outside the range can't be picked.");
        dates.date_range("report", "Report period", component::today_days() - 6, component::today_days()).tooltip("Two clicks pick the first and last day, or pick a quick range on the left.");
        dates.color("highlight", "Highlight colour", ImVec4(0.96f, 0.62f, 0.26f, 1.f));
        dates.color("panel", "Panel colour", ImVec4(0.13f, 0.15f, 0.20f, 1.f), false);

        // picking one or several
        auto& one = lib.subtab("Choices").group("Pick one", 0);
        one.toggle("wifi", "Wi-Fi", true);
        one.checkbox("remember", "Remember me", true);
        one.combo("region", "Region", {"Europe", "North America", "South America", "Asia", "Oceania"}, 0);
        one.combo("weapon", "Weapon", std::vector<ui::Option>{ui::Option::heading("Close range"), {"Knife", TS_ICON_SWORD}, {"Shotgun", TS_ICON_TARGET},
                                                              ui::Option::heading("Long range"), {"Rifle", TS_ICON_CROSSHAIR}, {"Sniper", TS_ICON_SCAN, false},
                                                              ui::Option::separator(), {"Grenade", TS_ICON_BOMB}}, 1)
            .tooltip("ui::Option: icons, headings, a separator and a greyed-out option. Open it and use the arrow keys, or type a letter.");
        one.combo("country", "Country", {"Argentina", "Australia", "Brazil", "Canada", "Deutschland", "Espa\xc3\xb1" "a", "France", "India", "Italia", "Japan",
                                         "M\xc3\xa9xico", "Nederland", "Norge", "Polska", "Portugal", "S\xc3\xa3o Tom\xc3\xa9", "Sverige", "T\xc3\xbcrkiye", "United Kingdom", "United States"}, 4)
            .tooltip("More than 10 options: a search field. Accents and small typos don't matter (try \"mexco\" or \"sao\").");
        one.segmented("align", "Alignment", {"Left", "Centre", "Right"}, 1);
        one.radio("plan", "Plan", {"Free", "Pro", "Team"}, 1).tooltip("Radio buttons: every option visible at once.");
        one.select("server", "Server", {"Frankfurt", "London", "New York", "Sao Paulo", "Singapore", "Sydney"}, 1, 4);

        auto& many = lib.subtab("Choices").group("Pick several", 1);
        many.multi("notify", "Notify me about", {"Mentions", "Replies", "Follows", "Updates"}, 0b0011);
        many.chips("genres", "Genres", {"Action", "Comedy", "Drama", "Horror", "Sci-fi", "Romance", "Thriller", "Documentary"}, 0b10010)
            .tooltip("Chips: a visible alternative to a multi-select combo. Right-click to bind keys to a set.");
        many.chips("weekdays", "Active days", {"Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"}, 0b0011111);
        auto& curve = lib.subtab("Choices").group("Curves and gradients", 1);
        curve.curve("ease", "Fade-in curve", ImVec4(0.42f, 0.f, 0.58f, 1.f));
        curve.gradient("health", "Health colours", Gradient{{0.f, ImVec4(0.94f, 0.27f, 0.27f, 1.f)}, {0.5f, ImVec4(0.98f, 0.75f, 0.14f, 1.f)}, {1.f, ImVec4(0.06f, 0.73f, 0.51f, 1.f)}})
            .tooltip("Drag a stop, click the bar to add one, click a stop for its colour, drag it off to remove it. Read it with value().eval(t).");

        // telling the user things
        auto& fb = lib.subtab("Feedback").group("Alerts", 0);
        fb.alert("Update available", "This release adds radio buttons, chips, steppers, dates and more.", component::Tone::Info);
        fb.alert("Config saved", "Your changes are stored in configs/default.", component::Tone::Success);
        fb.alert("Unsaved changes", "Some settings differ from the loaded config.", component::Tone::Warning);
        fb.alert("Connection lost", "Retrying in 5 seconds. Check your network if this keeps happening.", component::Tone::Danger, TS_ICON_WIFI);
        fb.alert("\xe4\xb8\x96\xe7\x95\x8c \xc2\xb7 \xe6\x97\xa5\xe6\x9c\xac\xe8\xaa\x9e \xc2\xb7 \xed\x95\x9c\xea\xb5\xad\xec\x96\xb4",   // CJK
                 "\xd9\x85\xd8\xb1\xd8\xad\xd8\xa8\xd8\xa7 \xd8\xa8\xd8\xa7\xd9\x84\xd8\xb9\xd8\xa7\xd9\x84\xd9\x85 2026 \xc2\xb7 "   // Arabic, with a number
                 "\xd7\xa9\xd7\x9c\xd7\x95\xd7\x9d \xd7\xa2\xd7\x95\xd7\x9c\xd7\x9d \xc2\xb7 names in any script show, from the system's fonts.",   // Hebrew
                 component::Tone::Info, TS_ICON_LANGUAGES);

        auto& st = lib.subtab("Feedback").group("Status", 1);
        st.progress("Downloading assets", [] { return g_download; }, "%.0f%%", [] { g_downloading = false; notify("Download cancelled", {}, Toast::Warning, 2.f); });
        st.progress("Checking for updates", [] { return -1.f; }, "");
        st.info("Version", [] { return std::string(TESSERA_VERSION); }, TS_ICON_TAG);
        st.info("Menu shown / hidden", [] { return std::to_string(g_menu_shown) + " / " + std::to_string(g_menu_hidden); }, TS_ICON_EYE);   // Options::on_open / on_close
        st.info("Server ping", [] { static int ping = 38; static double at = 0; if (ImGui::GetTime() - at > 2.0) { at = ImGui::GetTime(); ping = 30 + (int)(at * 7) % 25; } return std::to_string(ping) + " ms"; }, TS_ICON_ACTIVITY,
                [] { notify("Pinging...", {}, Toast::Info, 1.5f); });
        st.info("Frame rate", [] {
            char b[32];
            snprintf(b, sizeof b, "%.0f fps", ImGui::GetIO().Framerate);
            return std::string(b);
        }, TS_ICON_CPU);
        st.info("Signed in as", [] { return ts::shell::user_name(); }, TS_ICON_USER);
        st.separator();
        st.text("Progress, Info, Alert, Text and Separator rows are display-only: no setting, nothing to undo.");

        auto& act = lib.subtab("Feedback").group("Actions", 1);
        act.button("Restart download", [] { g_download = 0.f; g_downloading = true; notify("Download restarted", {}, Toast::Info, 2.f); }, TS_ICON_REFRESH_CW, true);
        act.button("Add sample configs from others", [] {
            // as if downloaded from other users: each keeps its author's id (see set_author_resolver)
            const char* names[] = {"kairo - rage", "mei - legit"};
            const char* ids[] = {"u_2002", "u_3003"};
            std::string loaded = ts::config::current();
            for (int i = 0; i < 2; i++) { ts::config::set_author(ids[i]); ts::config::save(names[i]); }
            ts::config::set_author("u_1001");
            ts::config::set_favourite("mei - legit", true);
            if (!loaded.empty()) ts::config::load(loaded);
            ts::shell::notify("Sample configs added", "See them in Configs: authors, a favourite, search and sort.", Toast::Success);
        }, TS_ICON_USERS);
        act.buttons({
            {.label = "Import", .on_click = [] { notify("Imported", "Settings read from the clipboard.", Toast::Success); }, .icon = TS_ICON_DOWNLOAD},
            {.label = "Export", .on_click = [] { notify("Exported", "Settings copied to the clipboard.", Toast::Success); }, .icon = TS_ICON_UPLOAD},
        });
        act.buttons({
            {.label = "Save", .on_click = [] { notify("Saved", {}, Toast::Success, 2.f); }, .icon = TS_ICON_SAVE, .primary = true},
            {.label = "Delete", .on_click = [] { notify("Deleted", "The config was removed.", Toast::Error); }, .icon = TS_ICON_TRASH_2, .danger = true, .confirm = true},
        });
        act.text("Delete asks for a second click within 3 seconds.");

        // what every row gets for free
        auto& rf = lib.subtab("Row features").group("On any row", 0);
        rf.text("Keyboard: Up / Down (or Tab) move a focus ring, Left / Right change the value (Shift: more), Enter or Space "
                "presses, Ctrl+Tab changes tab. Gamepad: d-pad or left stick, A presses, B steps back, LB / RB tabs, LT / RT subtabs.");
        auto master = rf.toggle("master", "Master switch", true).tooltip("Rows below depend on this one.");
        rf.slider("strength", "Strength", 0.f, 1.f, 0.5f, "%.2f")
            .enabled_if([master] { return master.value(); }, "Turn on the master switch first")
            .tooltip("enabled_if(): greyed out, with a reason, while the master switch is off.");
        rf.combo("detail", "Detail level", {"Low", "Medium", "High", "Ultra"}, 2).visible_if([master] { return master.value(); })
            .tooltip("visible_if(): hidden while the master switch is off.");
        rf.toggle("glow", "Glow", true).color(ImVec4(0.55f, 0.36f, 0.98f, 1.f)).badge("NEW")
            .tooltip("A colour attachment and a badge on a switch row.");
        rf.slider("zoom", "Zoom", 1.f, 8.f, 1.f, "%.1fx").hotkey(ImGuiKey_LeftShift, 4.f)
            .tooltip("A value bind declared in code: hold Shift for 4x. Right-click to add your own.");
        rf.input("webhook", "Webhook URL", "", "https://...")
            .menu_item("Paste example", TS_ICON_CLIPBOARD, [] { settings::get<std::string>("components.row_features.webhook").set("https://example.com/hook"); })
            .tooltip("menu_item(): an app action in the row's right-click menu.");
        rf.input("device", "Device name", "This PC").local().tooltip("local(): saved per machine, never in shared configs.");
        rf.toggle("telemetry", "Share usage data", false).keywords("analytics privacy tracking")
            .confirm("Usage data is sent to our servers once a day.", [](const bool& on) { return on; })
            .tooltip("confirm(): asks before turning on. keywords(): search finds it as \"privacy\".");

        auto& hg = lib.subtab("Row features").group("Card header switch", 1);
        hg.header_toggle("enabled", true);
        hg.text("The switch in this card's header turns every row in it on or off.");
        hg.toggle("sound", "Sound effects", true);
        hg.slider("sfx_volume", "Effects volume", 0, 100, 70, "%d%%");
        hg.radio("output", "Output", {"Speakers", "Headphones"}, 0);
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

        // pictures: an animated GIF from a file, a profile picture from the web (ts::image)
        auto& pics = kit.group("Pictures", 1);
        pics.custom_row([](component::Ctx& c) {
            static image::Image gif = image::load(demo_asset("assets/orbit.gif").c_str());
            const style::Colors& t = style::colors();
            Box b = c.row;
            Box pic = b.take_left(b.h(), style::dp(12));
            draw::image(pic, gif, {.rounding = -1.f, .dl = c.dl});
            Box title = b.take_top(b.h() * 0.5f);
            draw::text_in(title, "An animated GIF from a file", {.weight = style::Weight::Bold, .dl = c.dl});
            char info[96];
            if (gif.ready()) snprintf(info, sizeof info, "%dx%d, %d frames  \xC2\xB7  image::load", (int)gif.size().x, (int)gif.size().y, gif.frames());
            else snprintf(info, sizeof info, "%s", gif.state() == image::State::Failed ? gif.error().c_str() : "Loading...");
            draw::text_in(b, info, {.color = t.muted, .size = style::TextSize::Small, .dl = c.dl});
        }, {.height = 56, .full_width = true});
        auto gh = pics.input("github", "GitHub user", "octocat")
                      .tooltip("The picture comes from https://github.com/<user>.png: image::url_for() puts the name in the URL percent-encoded, so it can't change the path.");
        pics.custom_row([gh](component::Ctx& c) {
            const style::Colors& t = style::colors();
            image::Image img = image::from_url(image::url_for("https://github.com/{name}.png", gh.value()));   // cached by URL
            Box b = c.row;
            Box pic = b.take_left(b.h(), style::dp(12));
            draw::image(pic, img, {.rounding = pic.h() * 0.5f, .dl = c.dl});
            const char* state = img.state() == image::State::Loading ? "Fetching in the background..." : img.state() == image::State::Ready ? "Ready: drawn with draw::image" : img.error().c_str();
            draw::text_in(b.take_top(b.h() * 0.5f), "From the web (image::from_url)", {.weight = style::Weight::Bold, .dl = c.dl});
            draw::text_in(b, state, {.color = img.state() == image::State::Failed ? t.danger : t.muted, .size = style::TextSize::Small, .dl = c.dl});
        }, {.height = 48, .full_width = true});
        pics.button("Use as profile picture", [gh] {
            shell::set_avatar(image::from_url(image::url_for("https://github.com/{name}.png", gh.value())));
            notify("Profile picture", "The sidebar shows it now.", Toast::Success);
        }, TS_ICON_CIRCLE_USER);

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

        // loading states, a divider, rich text and a spring, drawn with ts::draw and ts::animation
        r.custom_row([](component::Ctx& c) {
            const style::Colors& t = style::colors();
            Box b = c.row;
            Box head = b.take_top(style::dp(28));
            draw::spinner(ImVec2(head.min.x + style::dp(10), head.center().y), style::dp(8), ImVec4(0, 0, 0, -1), 2.f, c.dl);
            draw::text_in(Box(ImVec2(head.min.x + style::dp(28), head.min.y), head.max), "Loading episodes", {.color = t.muted, .size = style::TextSize::Small, .dl = c.dl});
            Box sk = b.take_top(style::dp(40), style::dp(8));
            Box art = sk.take_left(sk.h(), style::dp(10));
            draw::skeleton(art, -1.f, c.dl);
            draw::skeleton(sk.take_top(style::dp(14), style::dp(8)).take_left_frac(0.7f), -1.f, c.dl);
            draw::skeleton(sk.take_top(style::dp(12)).take_left_frac(0.45f), -1.f, c.dl);
            draw::divider(b.take_top(style::dp(22), style::dp(6)), "rich text", false, c.dl);
            draw::rich(b.min, "**Bold**, `code`, [accent]accent[/], [danger]danger[/] and icons :heart: :zap: in one string.",
                       {.size = style::TextSize::Small, .dl = c.dl}, b.w());
        }, {.height = 150, .full_width = true});
        r.custom_row([](component::Ctx& c) {
            // a spring: the dot follows the mouse across the row, overshooting a little as it lands
            const style::Colors& t = style::colors();
            Box b = c.row.inset(style::dp(10), 0.f);
            float y = std::round(b.center().y);
            c.dl->AddLine(ImVec2(b.min.x, y), ImVec2(b.max.x, y), style::col(t.border), 1.f);
            bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(c.row.min, c.row.max);
            float target = hov ? std::clamp((ImGui::GetIO().MousePos.x - b.min.x) / b.w(), 0.f, 1.f) : 0.5f;
            float x = b.min.x + b.w() * animation::spring("spring_dot", target, 220.f, 12.f);
            c.dl->AddCircleFilled(ImVec2(x, y), style::dp(7), style::col(style::accent()));
            draw::text_in(Box(c.row.min, ImVec2(c.row.max.x, c.row.min.y + style::dp(14))), "hover: a spring follows the mouse",
                          {.color = t.faint, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = c.dl});
        }, {.height = 44, .full_width = true});
        r.custom_row([](component::Ctx& c) {
            // a click replays: a tween slides the bar, five dots pop in one after another (stagger),
            // and the ring beats through keyframes; reduce motion finishes them at once
            static animation::Tween intro;
            const style::Colors& t = style::colors();
            bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(c.row.min, c.row.max);
            if (intro.start < 0.0 || (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Left))) intro.play(1.2f);
            Box b = c.row.inset(style::dp(10), style::dp(16));
            b.max.y = b.min.y + style::dp(22);
            float k = intro.t();
            Box bar = b.take_left(b.w() * 0.4f, style::dp(14));
            c.dl->AddRectFilled(bar.min, bar.max, style::col(t.raised), style::dp(6));
            c.dl->AddRectFilled(bar.min, ImVec2(bar.min.x + bar.w() * k, bar.max.y), style::col(style::accent()), style::dp(6));
            Box dots = b.take_left(b.w() * 0.55f, style::dp(14));
            for (int i = 0; i < 5; i++) {
                float e = animation::stagger(intro.linear(), i, 5, 0.6f);
                ImVec2 p(dots.min.x + dots.w() * (i + 0.5f) / 5.f, dots.center().y);
                c.dl->AddCircleFilled(p, style::dp(6) * animation::ease_out(e), style::col(style::accent(), 0.4f + 0.6f * e));
            }
            static const std::vector<animation::Keyframe> beat = {{0.f, 1.f}, {0.15f, 1.35f, ImVec4(0.3f, 0.f, 0.3f, 1.f)}, {0.3f, 1.f}, {0.45f, 1.2f}, {0.7f, 1.f}, {1.6f, 1.f}};
            float s = animation::reduced() ? 1.f : animation::keyframes(beat, std::fmod((float)animation::time(), 1.6f));
            if (!animation::reduced()) animation::moving();
            c.dl->AddCircle(b.center(), style::dp(7) * s, style::col(t.danger), 0, style::dp(2));
            draw::text_in(Box(c.row.min, ImVec2(c.row.max.x, c.row.min.y + style::dp(14))), "click: a tween, a stagger and keyframes",
                          {.color = t.faint, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = c.dl});
        }, {.height = 54, .full_width = true});
        r.custom_row([](component::Ctx& c) {
            // plural forms and relative time, both following the language file
            static const int64_t started = (int64_t)std::time(nullptr);
            int64_t now = (int64_t)std::time(nullptr);
            std::string line = i18n::plural("demo.files", (int64_t)(now - started) % 7, "{0} file", "{0} files") +
                               "  -  " + i18n::ago(started - 3 * 3600) + "  -  " + i18n::ago(started - 9 * 86400, true);
            draw::text_in(c.row.inset(style::dp(10), 0.f), line.c_str(), {.color = style::colors().muted, .size = style::TextSize::Small, .dl = c.dl});
        }, {.height = 26, .full_width = true});

        // a component of the app's own (Stars, above): a peer of the built-in components
        r.add<Stars>("rating", "Rating", 3).tooltip("A component class of the app's own: hover previews, click sets, right-click resets or binds keys.");
        r.text("Every row in this card is drawn by the app with ts::draw and ts::ui, and still saves, undoes and resets like the built-in rows. The player bar (Settings > Overlays) is an overlay of the app's own.");

        // ts::ui's controls outside settings: icon buttons, popover menus, context menus, badges, tooltips
        auto& u = kit.group("ts::ui controls", 0);
        u.custom_row([](component::Ctx& c) {
            static bool bold = true, italic = false, underline = false;
            static int align = 0, sort = 0;
            static bool pinned = false;
            Box row = c.row;
            const float s = style::metrics().field, gap = style::dp(4);
            // a formatting toolbar: lit icon buttons that toggle
            struct Tool { const char* id; const char* icon; bool* on; const char* tip; };
            Tool tools[] = {{"##b", TS_ICON_BOLD, &bold, "Bold"}, {"##i", TS_ICON_ITALIC, &italic, "Italic"}, {"##u", TS_ICON_UNDERLINE, &underline, "Underline"}};
            for (auto& t : tools) {
                ImGui::SetCursorScreenPos(row.take_left(s, gap).min);
                if (ui::icon_button(t.id, t.icon, {.lit = *t.on, .tooltip = t.tip})) *t.on = !*t.on;
            }
            row.take_left(style::dp(8));
            const char* aligns[] = {TS_ICON_ALIGN_LEFT, TS_ICON_ALIGN_CENTER, TS_ICON_ALIGN_RIGHT};
            for (int i = 0; i < 3; i++) {
                ImGui::SetCursorScreenPos(row.take_left(s, gap).min);
                ImGui::PushID(i);
                if (ui::icon_button("##al", aligns[i], {.lit = align == i, .flat = true})) align = i;
                ImGui::PopID();
            }
            // a round button with a menu in a popover
            ImGui::SetCursorScreenPos(row.take_right(s).min);
            if (ui::icon_button("##more", TS_ICON_MORE_HORIZONTAL, {.lit = ui::popover_open("more"), .round = true, .tooltip = "More"})) ui::toggle_popover("more");
            if (ui::begin_popover("more", {.width = 210, .align = 1.f})) {
                ui::menu_header("Document", "3 pages");
                if (ui::menu_item("Pin to top", {.icon = TS_ICON_BOOKMARK, .checked = pinned, .keep_open = true})) pinned = !pinned;
                if (ui::menu_item("Copy link", {.icon = TS_ICON_LINK, .shortcut = ImGuiMod_Ctrl | ImGuiKey_L})) ts::shell::notify("Link copied", {}, ts::shell::Toast::Success, 2.f);
                ui::menu_item("Share", {.icon = TS_ICON_SHARE, .enabled = false});
                if (ui::begin_submenu("Export as", TS_ICON_DOWNLOAD)) {
                    for (const char* f : {"PDF", "Markdown", "Plain text"})
                        if (ui::menu_item(f)) ts::shell::notify("Exported", f, ts::shell::Toast::Success, 2.f);
                    ui::end_submenu();
                }
                ui::menu_separator();
                const char* sorts[] = {"Newest first", "Oldest first", "By name"};
                for (int i = 0; i < 3; i++) if (ui::menu_item(sorts[i], {.checked = sort == i})) sort = i;
                ui::menu_separator();
                if (ui::menu_item("Delete", {.icon = TS_ICON_TRASH_2, .danger = true})) ts::shell::notify("Deleted", {}, ts::shell::Toast::Error, 2.f);
                ui::end_popover();
            }
        }, {.height = 32, .full_width = true});
        u.custom_row([](component::Ctx& c) {
            const style::Colors& t = style::colors();
            static int likes = 12;
            Box b = c.row;
            // a right-click target with its own context menu
            ImGui::SetCursorScreenPos(b.min);
            ImGui::InvisibleButton("##target", b.size());
            bool hov = ImGui::IsItemHovered();
            if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ui::open_context_menu("ctx");
            ui::tooltip(hov, &likes, "Right-click for a context menu");
            float hv = animation::anim(ImGui::GetID("hv"), hov ? 1.f : 0.f, 18.f);
            c.dl->AddRectFilled(b.min, b.max, style::col(style::mix(t.raised, t.hover, hv * 0.5f)), style::rounding());
            draw::stroke(b, t.border, style::rounding(), 1.f, 1.f, c.dl);
            Box in = b.inset(style::dp(12), 0.f);
            draw::initials(ImVec2(in.min.x + style::dp(14), in.center().y), style::dp(14), "Juno Park", t.accent, t.on_accent, 1.f, c.dl);
            in.take_left(style::dp(38));
            char l[32];
            snprintf(l, sizeof l, "%d", likes);
            Box count = in.take_right(style::dp(44));
            draw::icon_in(count.take_left(style::dp(16), style::dp(6)), TS_ICON_HEART, {.color = t.danger, .px = style::dp(14), .dl = c.dl});
            draw::text_in(count, l, {.color = t.muted, .size = style::TextSize::Small, .dl = c.dl});
            float nw = draw::text_size("Juno Park", {.weight = style::Weight::Bold}).x;
            draw::text_in(in.take_left(nw, style::dp(8)), "Juno Park", {.weight = style::Weight::Bold, .dl = c.dl});
            draw::badge(ImVec2(in.min.x, in.center().y), "PRO", 1.f, c.dl);
            if (ui::begin_context_menu("ctx", 180)) {
                if (ui::menu_item("Like", {.icon = TS_ICON_HEART})) likes++;
                ui::menu_item("Copy name", {.icon = TS_ICON_COPY});
                ui::menu_separator();
                ui::menu_item("Block", {.danger = true});
                ui::end_context_menu();
            }
        }, {.height = 48, .full_width = true});
        u.custom_row([](component::Ctx& c) {
            // a modal of the app's own: a card over the menu with a dimmed backdrop
            static std::string feedback;
            static int mood = 1;
            Box b = c.row;
            ImGui::SetCursorScreenPos(b.min);
            if (ui::button("Send feedback...##fb", {.icon = TS_ICON_MESSAGE_SQUARE, .size_px = b.size()})) ui::open_modal("feedback");
            if (ui::begin_modal("feedback", {.title = "Send feedback", .subtitle = "Goes nowhere: it's a demo", .icon = TS_ICON_MESSAGE_SQUARE, .size = ImVec2(440, 330)})) {
                ui::segmented("How is it going?", &mood, {"Bad", "Fine", "Great"});
                ImGui::Dummy(ImVec2(1, style::dp(4)));
                ui::code_editor("##fbtext", &feedback, {.height = 150, .line_numbers = false});
                int k = ui::modal_footer({{.label = "Cancel"}, {.label = "Send", .icon = TS_ICON_SEND, .primary = true, .enabled = !feedback.empty()}});
                if (k == 1) {
                    ts::shell::notify("Thanks!", "Your feedback was sent to nowhere.", ts::shell::Toast::Success, 2.5f);
                    feedback.clear();
                }
                if (k >= 0) ui::close_modal();
                ui::end_modal();
            }
        }, {.height = 32, .full_width = true});
        u.custom_row([](component::Ctx& c) {
            // a ready-made question: open it, then ask every frame
            Box b = c.row;
            ImGui::SetCursorScreenPos(b.min);
            if (ui::button("Wipe saved data...##wipe", {.icon = TS_ICON_TRASH_2, .danger = true, .size_px = b.size()})) ui::open_modal("wipe");
            ui::Answer a = ui::confirm("wipe", {.title = "Wipe saved data?", .message = "Every config, script and saved colour on this machine goes. This can't be undone (it's a demo: nothing goes).",
                                                .yes = "Wipe", .danger = true, .icon = TS_ICON_TRIANGLE_ALERT});
            if (a == ui::Answer::Yes) ts::shell::notify("Wiped (not really)", {}, ts::shell::Toast::Warning, 2.f);
        }, {.height = 32, .full_width = true});
        u.custom_row([](component::Ctx& c) {
            // ui::calendar on a plain int, outside any setting
            static int day = component::today_days();
            Box b = c.row;
            ImGui::SetCursorScreenPos(b.min);
            std::string label = "Pick a day: " + component::date_text(day) + "##day";
            if (ui::button(label.c_str(), {.icon = TS_ICON_CALENDAR, .size_px = b.size()})) ui::toggle_popover("day");
            if (ui::begin_popover("day", {.padding = 8.f})) {
                if (ui::calendar("##cal", &day)) ui::close_popover();
                ui::end_popover();
            }
        }, {.height = 32, .full_width = true});
        u.text("Toolbars, popover menus, context menus, modals and calendars are plain ts::ui calls: they work in any ImGui window, not just the menu.");

        // every ts::ui control on plain values: what an app uses in windows of its own
        auto& pv = kit.group("Plain-value controls", 1);
        pv.custom([](float) {
            static float pos[3] = {12.5f, 0.f, -4.f}, size[2] = {320.f, 180.f}, sens = 1.25f;
            static int tab = 0, steps = 3, plan = 1, day = component::today_days(), from = component::today_days() - 6, to = component::today_days();
            static uint64_t tags = 0b101;
            static std::vector<std::string> items = {"alpha", "beta"};
            static Gradient heat;
            static Curve ease;
            static std::string path, notes, lua = "local speed = 10\nfunction tick(dt)\n    pos = pos + speed * dt\n    return pos +\nend\n";
            ui::tabs("##pvtabs", &tab, {"Numbers", "Rows", "Layout", "Code"});
            if (tab == 0) {
                ui::drag("Sensitivity", &sens, {.min = 0.f, .max = 10.f});
                ui::vec3("Position", pos, {.speed = 0.1f});
                ui::vec2("Size", size, {.speed = 1.f, .min = 0.f, .fmt = "%.0f"});
                ui::gradient("Heat", &heat);
                demo_hint("Drag a number sideways (Shift: finer, Ctrl: faster), or click it to type.");
            } else if (tab == 1) {
                ui::stepper("Steps", &steps, 0, 10);
                ui::radio("Plan", &plan, {"Free", "Pro", "Team"});
                ui::chips("Tags", &tags, {"red", "green", "blue", "gold"});
                ui::date("Day", &day);
                ui::date_range("Period", &from, &to);
                ui::list("Items", &items, "Add an item");
                ui::curve("Ease", &ease);
                ui::textarea("Notes", &notes, "Anything...", 3);
                ui::file_field("Export to", &path, {.save = true, .filters = {{"Text", "*.txt"}}});
                ui::progress("Syncing", std::fmod((float)ImGui::GetTime() * 0.1f, 1.f));
                ui::alert("Plain values", "Each of these edits a variable of the app's own: no setting, no config.", ui::Tone::Success);
            } else if (tab == 2) {
                if (ui::begin_section("Display", true, TS_ICON_MONITOR)) {
                    if (ui::begin_table("##modes", {"Mode", "Size", "Hz"}, {.sortable = true})) {
                        ui::table_row({"Fullscreen", "2560x1440", "165"});
                        ui::table_row({"Borderless", "2560x1440", "144"});
                        ui::table_row({"Windowed", "1920x1080", "60"});
                        ui::end_table();
                    }
                    ui::end_section();
                }
                if (ui::begin_section("Files", false, TS_ICON_FOLDER)) {
                    static int picked = 2;
                    bool clicked = false;
                    if (ui::tree_node("configs", {.icon = TS_ICON_FOLDER, .default_open = true})) {
                        const char* files[] = {"default.cfg", "legit.cfg", "rage.cfg"};
                        for (int i = 0; i < 3; i++) {
                            ui::tree_node(files[i], {.icon = TS_ICON_FILE, .leaf = true, .selected = picked == i}, &clicked);
                            if (clicked) picked = i;
                        }
                        ui::tree_pop();
                    }
                    ui::tree_node("scripts", {.icon = TS_ICON_FOLDER});
                    ui::end_section();
                }
            } else {
                static int go = 0;
                ui::CodeEditorOpts o{.language = &ui::CodeLanguage::lua(), .height = 150};
                o.marks.push_back({.line = 4, .column = 16, .length = 1, .message = "unexpected 'end' after '+'"});
                o.marks.push_back({.line = 1, .column = 7, .message = "'speed' could be a constant", .warning = true});
                o.go_to_line = &go;
                ui::code_editor("##lua", &lua, o);
                if (ui::button("Go to the error##goerr", {.icon = TS_ICON_CIRCLE_ALERT})) go = 4;
                demo_hint("Ctrl+F find, Ctrl+H replace, Ctrl+G go to line, Ctrl+/ comment, brackets highlight their match.");
            }
        });
    }

    // ---- Scripts: the opt-in Scripts tab. Tessera keeps the files and switches; the app runs them
    // (this demo just reports what it would do)
    scripts::enable({
        .dir = "scripts",
        .extension = ".lua",
        // the header (@name, @description, @author, @version) shows in the list; a name with a
        // slash ("aim/new") makes the script in a subfolder
        .new_script = "-- @name New script\n-- @description Runs while it's switched on.\n-- @author nova\n-- @version 0.1\n-- @toggle verbose Print every frame\n\nlocal frames = 0\n\nfunction on_frame()\n    frames = frames + 1\nend\n",
        .on_enable = [](const scripts::Script& s) {
            demo_script_load(s);
            shell::notify(s.name, "Started (the demo doesn't run Lua, but your app would here)", Toast::Success, 2.f);
        },
        .on_disable = [](const scripts::Script& s) { scripts::log(s.name, "Stopped"); shell::notify(s.name, "Stopped", Toast::Info, 2.f); },
        // saved in the editor, or changed on disk by another editor (Options::watch)
        .on_save = [](const scripts::Script& s) { scripts::log(s.name, "Reloaded"); demo_script_load(s); },
    });
    if (scripts::list().empty()) {   // first scripts to look at: one in the folder, one in a subfolder
        scripts::write("welcome", "-- @name Welcome\n-- @description Scripts live in the scripts folder. Switch them on and off here; the app decides what running one means.\n-- @author Tessera\n-- @version 1.0\n-- @toggle greet Greet on load\n-- @slider ticks 1 10 3 Ticks\n\nlocal greeting = \"Hello from Lua\"\n\nfunction on_load()\n    print(greeting)\n    for i = 1, 3 do\n        print(\"tick\", i * 0.5)\n    end\nend\n");
        scripts::write("movement/auto_strafe", "-- @name Auto strafe\n-- @description Steers in the air for you. Its settings appear under the list while it's on.\n-- @author kairo\n-- @version 2.3\n-- @slider smooth 0 100 40 Smoothing\n-- @toggle only_air Only in the air\n\nfunction on_frame()\nend\n");
    }

    // the profile menu (a click on the profile at the bottom of the sidebar) takes the app's own items
    profile_menu([] {
        if (ui::menu_item("Account", {.icon = TS_ICON_USER})) notify("Account", "Your app's account page would open here.");
        if (ui::menu_item("Sign out", {.icon = TS_ICON_LOG_OUT, .danger = true})) notify("Signed out", "Not really: it's a demo.", Toast::Warning);
    });

    // the player bar: an overlay of the app's own (PlayerBar, above), listed in Settings > Overlays
    overlay::add<PlayerBar>("player_bar", "Player bar");

    // ---- Overlays --------------------------------------------------------------------------------
    g_speed = &overlay::graph("speed", "Speed", "u/s", 0.f, 0.f, 160);
    g_speed->fmt = "%.0f";
    // two series (a legend appears), a threshold the value turns amber past, and min / avg / max;
    // right-click it (menu open) to switch to bars
    g_speed->series(0, "Speed");
    g_speed->series(1, "Average");
    g_speed->has_threshold = true;
    g_speed->threshold = 320.f;
    g_speed->stats = true;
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
    static float avg = 250.f;
    while (acc > 1.f / 60.f) { acc -= 1.f / 60.f; g_speed->push(v); avg += (v - avg) * 0.02f; g_speed->push(1, avg); }

    // the "Progress" toast's upload: a few seconds, then the toast says it's done and counts down
    if (g_toast_progress >= 0.f && g_progress_toast.alive()) {
        g_toast_progress = std::min(1.f, g_toast_progress + ImGui::GetIO().DeltaTime / 3.f);
        g_progress_toast.progress(g_toast_progress);
        if (g_toast_progress >= 1.f) { g_progress_toast.update("Uploaded", "clip_0412.mp4 is online").type(ts::shell::Toast::Success); g_toast_progress = -1.f; }
    }

    // the Components tab's download fills in about 20 s, then waits for "Restart download"
    if (g_downloading) {
        g_download += ImGui::GetIO().DeltaTime / 20.f;
        if (g_download >= 1.f) { g_download = 1.f; g_downloading = false; }
    }

    // playback moves the player bar's seek bar
    if (g_player.playing) {
        ts::Var<float> speed = ts::settings::get<float>("toolkit.speed");
        g_player.pos += ImGui::GetIO().DeltaTime / 1440.f * (speed.valid() ? speed.value() : 1.f);
        if (g_player.pos > 1.f) g_player.pos = 0.f;
    }
}
