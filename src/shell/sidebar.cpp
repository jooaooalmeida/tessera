// The shell's sidebar: logo, tabs, profile.
#include "shell_ui.h"

#include <algorithm>
#include <cmath>
#include <unordered_map>

namespace ts {
namespace shell_ui {
using namespace style::literals;

#if IMGUI_VERSION_NUM >= 19300
static const ImDrawFlags kSidebarRoundRight = ImDrawFlags_RoundRight;
#else
static const ImDrawFlags kSidebarRoundRight = ImDrawFlags_RoundCornersRight;
#endif

static void draw_avatar(ImDrawList* dl, ImVec2 center, float r, float alpha) {
    const style::Colors& t = style::colors();
    ImVec2 a = center - ImVec2(r, r), b = center + ImVec2(r, r);
    ImTextureID avatar = shell::avatar();
    image::Image pic = shell::avatar_image();
    if (pic.valid() && pic.state() != image::State::Failed) draw::image(Box(a, b), pic, {.rounding = r, .tint = ImVec4(1, 1, 1, alpha), .dl = dl});
    else if (avatar != ImTextureID_Invalid) dl->AddImageRounded(ImTextureRef(avatar), a, b, ImVec2(0, 0), ImVec2(1, 1), style::col(ImVec4(1, 1, 1, 1), alpha), r);
    else draw::initials(center, r, shell::user_name(), style::mix(t.raised, t.accent, 0.22f), t.accent_text, alpha, dl);
    draw::stroke(Box(a, b), style::with_alpha(t.text, 0.08f), r, 1.f, alpha, dl);
    // online dot with a ring in the sidebar colour
    ImVec2 dot = center + ImVec2(r * 0.72f, r * 0.72f);
    dl->AddCircleFilled(dot, 4.5_dp, style::col(t.sidebar, alpha));
    dl->AddCircleFilled(dot, 3_dp, style::col(t.success, alpha));
}

} // namespace shell_ui

// Drawn by the menu window. sw: the sidebar's width (pixels); collapse: 0..1, the compact rail.
void draw_sidebar(ImDrawList* dl, ImVec2 wp, ImVec2 ws, float sw, float collapse) {
    using namespace style::literals;
    shell_ui::State& st = shell_ui::state();
    const style::Colors& t = style::colors();
    const shell::Options& opt = shell::options();
    float label_a = std::clamp(1.f - collapse * 2.f, 0.f, 1.f);
    shell::Tab* current = shell::current_tab();
    bool searching = shell::search()[0] != 0;

    // brand. The collapse button sits at its end; collapsed, the logo turns into the expand button on hover
    Var<bool> collapsed = settings::get<bool>("settings.interface.sidebar_collapsed");
    bool is_collapsed = collapsed.valid() && collapsed.value();
    ImVec2 logo(wp.x + 18_dp, wp.y + 18_dp);
    float logo_hv = 0.f;
    // The logo only turns into the expand button once the rail has settled and the mouse has moved
    // since the sidebar was folded: the click that folded it must not light up the logo
    ImVec2 mouse = ImGui::GetIO().MousePos;
    if (is_collapsed != st.was_collapsed) { st.was_collapsed = is_collapsed; st.fold_mouse = mouse; st.fold_moved = false; }
    if (std::fabs(mouse.x - st.fold_mouse.x) + std::fabs(mouse.y - st.fold_mouse.y) > 2.f) st.fold_moved = true;
    if (is_collapsed && collapse > 0.98f) {
        ImGui::SetCursorScreenPos(logo);
        bool clicked = ImGui::InvisibleButton("##expand", ImVec2(32_dp, 32_dp));
        bool lhov = ImGui::IsItemHovered(ImGuiHoveredFlags_NoNavOverride) && st.fold_moved;
        if (clicked && st.fold_moved && collapsed.valid()) collapsed.set(false);
        logo_hv = animation::anim(ImGui::GetID("logo_hov"), lhov ? 1.f : 0.f, 18.f);
        ui::tooltip(lhov, &st.fold_mouse, i18n::builtin("ui.expand_sidebar"));
    } else {
        animation::snap(ImGui::GetID("logo_hov"), 0.f);
    }
    dl->AddRectFilled(logo, logo + ImVec2(32_dp, 32_dp), style::col(style::mix(t.accent, t.hover, logo_hv)), 9_rd);
    draw::icon_at(logo + ImVec2(16_dp, 16_dp), opt.logo_icon, {.color = t.on_accent, .alpha = 1.f - logo_hv, .px = 18_dp, .dl = dl});
    if (logo_hv > 0.f) draw::icon_at(logo + ImVec2(16_dp, 16_dp), TS_ICON_PANEL_LEFT_OPEN, {.color = t.text, .alpha = logo_hv, .px = 16_dp, .dl = dl});
    if (label_a > 0.f) {
        // the collapse button fades out where it is (at the expanded sidebar's end, clipped by the
        // narrowing sidebar) instead of sliding along over the brand
        const float cb = 28_dp;
        ImVec2 cp(std::round(wp.x + 210_dp - 12_dp - cb), std::round(logo.y + 2_dp));
        dl->PushClipRect(wp, ImVec2(wp.x + sw - 1.f, wp.y + ws.y), true);
        ImGui::SetCursorScreenPos(cp);
        bool cclick = ImGui::InvisibleButton("##collapse", ImVec2(cb, cb));
        bool chov = ImGui::IsItemHovered(ImGuiHoveredFlags_NoNavOverride) && !is_collapsed && cp.x + cb <= wp.x + sw;
        if (cclick && chov && collapsed.valid()) collapsed.set(true);
        float h = animation::anim(ImGui::GetID("col_hov"), chov ? 1.f : 0.f, 18.f);
        if (h > 0.f) dl->AddRectFilled(cp, cp + ImVec2(cb, cb), style::col(t.hover, h * 0.7f * label_a), 7_rd);
        draw::icon_at(cp + ImVec2(cb * 0.5f, cb * 0.5f), TS_ICON_PANEL_LEFT_CLOSE, {.color = style::mix(t.faint, t.text, h), .alpha = label_a, .px = 15_dp, .dl = dl});
        ui::tooltip(chov, collapsed.setting(), i18n::builtin("ui.collapse_sidebar"));
        dl->PopClipRect();
    }
    if (label_a > 0.f) {
        dl->PushClipRect(wp, ImVec2(wp.x + sw - 8_dp, wp.y + ws.y), true);
        // two lines centred as a block on the logo
        Box lines = Box::at(ImVec2(logo.x + 44_dp, logo.y), ImVec2(210_dp - 104_dp, 32_dp));   // the expanded width: clipped, not re-ellipsised, while folding
        draw::text_in(lines.take_top(17_dp, 1_dp), opt.title.c_str(), {.color = t.text, .alpha = label_a, .px = style::text_size() + 1_dp, .weight = style::Weight::Bold, .dl = dl});
        draw::text_in(lines, opt.subtitle.c_str(), {.color = t.faint, .alpha = label_a, .size = style::TextSize::Hint, .dl = dl});
        dl->PopClipRect();
    }

    const float row_h = 38_dp, x0 = wp.x + 12_dp, rw = sw - 24_dp;
    float y = wp.y + 78_dp;
    float active_y = -1.f;
    std::unordered_map<shell::Tab*, float> row_y;   // this frame's row offsets, for the sliding highlight
    auto tab_row = [&](shell::Tab* tab, float ry) {
        ImGui::SetCursorScreenPos(ImVec2(x0, ry));
        ImGui::PushID(tab);
        bool clicked = ImGui::InvisibleButton("##tab", ImVec2(rw, row_h));
        bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) shell_ui::request_scope_menu(tab, nullptr);
        if (clicked && (current != tab || searching)) { shell::open(*tab); current = tab; searching = false; }
        bool act = current == tab && !searching;
        float h = animation::anim(ImGui::GetID("hov"), hov && !act ? 1.f : 0.f, 18.f);
        float a = animation::anim(ImGui::GetID("act"), act ? 1.f : 0.f, 16.f);
        if (h > 0.f) dl->AddRectFilled(ImVec2(x0, ry), ImVec2(x0 + rw, ry + row_h), style::col(t.hover, h * 0.55f), 8_rd);
        if (act) active_y = ry;
        row_y[tab] = ry - wp.y;
        ImVec4 ic = style::mix(style::mix(t.muted, t.text, h), t.accent_text, a);
        ImVec4 tc = style::mix(style::mix(t.muted, t.text, h), t.text, a);
        // fixed x: the centre of the collapsed rail, so icons don't drift while the width animates
        float icx = wp.x + 34_dp;
        const char* icon = tab->icon().empty() ? TS_ICON_CIRCLE : tab->icon().c_str();
        draw::icon_at(ImVec2(icx, ry + row_h * 0.5f), icon, {.color = ic, .px = 17_dp, .dl = dl});
        {   // the indicator dot (Configs: unsaved changes)
            float dt = animation::anim(ImGui::GetID("dirty"), tab->indicated() ? 1.f : 0.f, 16.f);
            if (dt > 0.01f) {
                ImVec2 dc(icx + 8_dp, ry + row_h * 0.5f - 8_dp);
                dl->AddCircleFilled(dc, 4.5_dp * animation::ease_out(dt), style::col(act ? t.raised : t.sidebar, dt));
                dl->AddCircleFilled(dc, 3_dp * animation::ease_out(dt), style::col(t.warning, dt));
            }
        }
        const std::string& badge = tab->badge_text();
        if (label_a > 0.f) {
            Box lb(ImVec2(x0 + 40_dp, ry), ImVec2(x0 + rw - 8_dp, ry + row_h));
            if (!badge.empty()) {
                float bw = draw::text_size(badge.c_str(), {.px = style::text_size() - 4_dp, .weight = style::Weight::Bold}).x + 10_dp;
                draw::badge(ImVec2(lb.max.x - bw, lb.center().y), badge.c_str(), label_a, dl);
                lb.max.x -= bw + 6_dp;
            }
            draw::text_in(lb, tab->label().c_str(), {.color = tc, .alpha = label_a, .dl = dl});
        } else if (!badge.empty()) {   // collapsed: a dot where the badge would be
            dl->AddCircleFilled(ImVec2(icx + 9_dp, ry + row_h * 0.5f - 9_dp), 3_dp, style::col(t.accent, 1.f - label_a));
        }
        if (collapse > 0.5f) ui::tooltip(hov, tab, tab->label().c_str());
        else if (tab->indicated() && !tab->indicator_tooltip().empty()) ui::tooltip(hov, tab, tab->indicator_tooltip().c_str());
        ImGui::PopID();
    };

    // the active pill is drawn under the rows at an eased offset, so it slides between them.
    // The offset is relative to the window, so dragging the menu doesn't animate it.
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    std::vector<shell::Tab*> bottom;
    for (shell::Tab* tab : shell::tabs()) {
        if (tab->at_bottom()) { bottom.push_back(tab); continue; }
        tab_row(tab, y);
        y += row_h + 2_dp;
    }
    // bottom() tabs stack up from the profile
    float by0 = wp.y + ws.y - 64_dp - row_h - (float)(bottom.empty() ? 0 : bottom.size() - 1) * (row_h + 2_dp);
    for (size_t i = 0; i < bottom.size(); i++) tab_row(bottom[i], std::max(y + 8_dp, by0 + (float)i * (row_h + 2_dp)));
    split.SetCurrentChannel(dl, 0);
    if (active_y >= 0.f) {
        // the highlight slides from the previous tab's row to the new one, both read from this
        // frame's layout: moving or resizing the menu (the Settings row sits at the bottom) can
        // never leave it behind, even mid-slide
        shell::Tab*& from = st.tab_slide_from;
        shell::Tab*& to = st.tab_slide_to;
        float& slide = st.tab_slide;
        shell::Tab* cur = current;
        if (cur != to) { from = to ? to : cur; to = cur; slide = animation::reduced() ? 1.f : 0.f; }
        animation::ease_toward(slide, 1.f, animation::factor(18.f), 0.001f);
        auto fy = row_y.find(from), ty = row_y.find(to);
        float y1 = ty != row_y.end() ? ty->second : active_y - wp.y;
        float y0 = fy != row_y.end() ? fy->second : y1;
        float iy = std::round(wp.y + y0 + (y1 - y0) * slide);
        dl->AddRectFilled(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), style::col(t.raised), 8_rd);
        dl->AddRect(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), style::col(t.border), 8_rd);
        dl->AddRectFilled(ImVec2(wp.x, iy + 11_dp), ImVec2(wp.x + 3_dp, iy + row_h - 11_dp), style::col(t.accent), 2_rd, shell_ui::kSidebarRoundRight);
    }
    split.Merge(dl);

    // profile (a click opens its menu) and the Settings gear
    float by = wp.y + ws.y - 56_dp;
    dl->AddLine(ImVec2(wp.x + 12_dp, by - 6_dp), ImVec2(wp.x + sw - 12_dp, by - 6_dp), style::col(t.border));
    const float btn = 32_dp;
    bool gear = opt.settings && label_a > 0.f;
    float gear_w = gear ? btn + 6_dp : 0.f;
    Box prof = Box::at(ImVec2(x0, by), ImVec2(rw - gear_w, 44_dp));
    ImGui::SetCursorScreenPos(prof.min);
    if (ImGui::InvisibleButton("##profile", prof.size())) ui::toggle_popover("##profile_menu");
    bool phov = ImGui::IsItemHovered();
    if (phov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) ui::open_popover("##profile_menu");
    bool popen = ui::popover_open("##profile_menu");
    float ph = animation::anim(ImGui::GetID("prof_hov"), phov || popen ? 1.f : 0.f, 18.f);
    if (ph > 0.f) dl->AddRectFilled(prof.min, prof.max, style::col(t.hover, ph * 0.6f), 8_rd);
    if (collapse > 0.5f) ui::tooltip(phov && !popen, &st, shell::user_name().c_str());
    {
        // fixed x while expanded; the collapsed rail centres it
        ImVec2 ac(std::round(x0 + 18_dp + (wp.x + 34_dp - x0 - 18_dp) * collapse), by + 22_dp);
        shell_ui::draw_avatar(dl, ac, 16_dp, 1.f);
        if (label_a > 0.f) {
            float lx = ac.x + 26_dp, lw = prof.max.x - 8_dp - lx;
            std::string status = shell::user_status();
            const std::string& name = shell::user_name();
            const draw::TextOpts name_opts{.color = t.text, .alpha = label_a, .size = style::TextSize::Control, .weight = style::Weight::Bold, .dl = dl};
            if (status.empty()) draw::text_in(Box::at(ImVec2(lx, ac.y - 9_dp), ImVec2(lw, 18_dp)), name.c_str(), name_opts);
            else {   // name + plan centred as a block on the avatar
                Box lines = Box::at(ImVec2(lx, ac.y - 15_dp), ImVec2(lw, 30_dp));
                draw::text_in(lines.take_top(16_dp, 1_dp), name.c_str(), name_opts);
                draw::text_in(lines, status.c_str(), {.color = t.muted, .alpha = label_a, .size = style::TextSize::Tiny, .dl = dl});
            }
        }
    }
    if (gear) {
        ImVec2 bp(std::round(x0 + rw - btn), by + 6_dp);
        ImGui::SetCursorScreenPos(bp);
        bool on = shell::settings_open();
        if (ImGui::InvisibleButton("##gear", ImVec2(btn, btn))) { if (on) shell::close_settings(); else shell::open_settings(); }
        bool ghov = ImGui::IsItemHovered();
        float h = animation::anim(ImGui::GetID("gear_hov"), ghov ? 1.f : 0.f, 18.f);
        float lit = animation::anim(ImGui::GetID("gear_on"), on ? 1.f : 0.f, 16.f);
        float bga = std::max(h * 0.7f, lit);
        if (bga > 0.f) dl->AddRectFilled(bp, bp + ImVec2(btn, btn), style::col(t.hover, bga * label_a), 8_rd);
        draw::icon_at(bp + ImVec2(btn * 0.5f, btn * 0.5f), TS_ICON_SETTINGS, {.color = style::mix(style::mix(t.muted, t.text, h), t.accent_text, lit), .alpha = label_a, .px = 16_dp, .dl = dl});
        ui::tooltip(ghov, &opt, i18n::builtin("ui.settings"));
    }
    shell_ui::profile_menu_popover();
}

namespace shell_ui {
void profile_menu_popover() {
    const shell::Options& opt = shell::options();
    if (!ui::begin_popover("##profile_menu", {.width = 230.f, .side = ui::Side::Above, .gap = 8.f})) return;
    std::string status = shell::user_status();
    ui::menu_header(shell::user_name().c_str(), status.empty() ? nullptr : status.c_str());
    bool in_settings = shell::settings_open();
    if (opt.settings && ui::menu_item(i18n::builtin("ui.settings"), {.icon = TS_ICON_SETTINGS, .checked = in_settings})) {
        if (in_settings) shell::close_settings(); else shell::open_settings();
    }
    bool dark = style::dark();
    if (ui::menu_item(i18n::builtin("ui.dark_mode"), {.icon = TS_ICON_MOON, .checked = dark, .keep_open = true})) theme::set_dark(!dark);
    Var<bool> collapsed = settings::get<bool>("settings.interface.sidebar_collapsed");
    if (collapsed.valid() && ui::menu_item(i18n::builtin("ui.compact_sidebar"), {.icon = TS_ICON_PANEL_LEFT_CLOSE, .checked = collapsed.value()})) collapsed.set(!collapsed.value());
    if (opt.help && ui::menu_item(i18n::builtin("ui.help"), {.icon = TS_ICON_KEYBOARD, .hint = "F1"})) shell::show_help();
    if (const std::function<void()>& fn = shell::profile_menu_items(); fn) { ui::menu_separator(); fn(); }
    ui::end_popover();
}
} // namespace shell_ui

} // namespace ts
