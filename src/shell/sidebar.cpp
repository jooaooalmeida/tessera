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
    if (avatar != ImTextureID_Invalid) dl->AddImageRounded(ImTextureRef(avatar), a, b, ImVec2(0, 0), ImVec2(1, 1), style::col(ImVec4(1, 1, 1, 1), alpha), r);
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
    shell::Tab* settings = shell::settings_tab();
    bool searching = shell::search()[0] != 0;

    // brand
    ImVec2 logo(wp.x + 18_dp, wp.y + 18_dp);
    dl->AddRectFilled(logo, logo + ImVec2(32_dp, 32_dp), style::col(t.accent), 9_dp);
    draw::icon_at(logo + ImVec2(16_dp, 16_dp), opt.logo_icon, {.color = t.on_accent, .px = 18_dp, .dl = dl});
    if (label_a > 0.f) {
        dl->PushClipRect(wp, ImVec2(wp.x + sw - 8_dp, wp.y + ws.y), true);
        // two lines centred as a block on the logo
        Box lines = Box::at(ImVec2(logo.x + 44_dp, logo.y), ImVec2(sw - 70_dp, 32_dp));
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
        if (h > 0.f) dl->AddRectFilled(ImVec2(x0, ry), ImVec2(x0 + rw, ry + row_h), style::col(t.hover, h * 0.55f), 8_dp);
        if (act) active_y = ry;
        row_y[tab] = ry - wp.y;
        ImVec4 ic = style::mix(style::mix(t.muted, t.text, h), t.accent_text, a);
        ImVec4 tc = style::mix(style::mix(t.muted, t.text, h), t.text, a);
        // fixed x: the centre of the collapsed rail, so icons don't drift while the width animates
        float icx = wp.x + 34_dp;
        const char* icon = tab->icon().empty() ? TS_ICON_CIRCLE : tab->icon().c_str();
        draw::icon_at(ImVec2(icx, ry + row_h * 0.5f), icon, {.color = ic, .px = 17_dp, .dl = dl});
        if (tab == settings) {
            float dt = animation::anim(ImGui::GetID("dirty"), config::dirty() ? 1.f : 0.f, 16.f);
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
        else if (tab == settings && config::dirty()) ui::tooltip(hov, tab, i18n::builtin("ui.unsaved_changes"));
        ImGui::PopID();
    };

    // the active pill is drawn under the rows at an eased offset, so it slides between them.
    // The offset is relative to the window, so dragging the menu doesn't animate it.
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    for (shell::Tab* tab : shell::tabs()) {
        if (tab == settings) continue;
        tab_row(tab, y);
        y += row_h + 2_dp;
    }
    float settings_y = wp.y + ws.y - 64_dp - row_h;
    if (settings) tab_row(settings, settings_y);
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
        dl->AddRectFilled(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), style::col(t.raised), 8_dp);
        dl->AddRect(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), style::col(t.border), 8_dp);
        dl->AddRectFilled(ImVec2(wp.x, iy + 11_dp), ImVec2(wp.x + 3_dp, iy + row_h - 11_dp), style::col(t.accent), 2_dp, shell_ui::kSidebarRoundRight);
    }
    split.Merge(dl);

    // profile + collapse button
    float by = wp.y + ws.y - 56_dp;
    dl->AddLine(ImVec2(wp.x + 12_dp, by - 6_dp), ImVec2(wp.x + sw - 12_dp, by - 6_dp), style::col(t.border));
    const float btn = 32_dp;
    if (label_a > 0.f) {
        ImVec2 ac(x0 + 18_dp, by + 22_dp);
        shell_ui::draw_avatar(dl, ac, 16_dp, label_a);
        float lx = ac.x + 26_dp, lw = x0 + rw - btn - 8_dp - lx;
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
    Var<bool> collapsed = settings::get<bool>("settings.interface.sidebar_collapsed");
    bool is_collapsed = collapsed.valid() && collapsed.value();
    float bx = x0 + (rw - btn) - (rw - btn) * 0.5f * collapse;
    ImVec2 bp(std::round(bx), by + 6_dp);
    ImGui::SetCursorScreenPos(bp);
    if (ImGui::InvisibleButton("##collapse", ImVec2(btn, btn)) && collapsed.valid()) collapsed.set(!is_collapsed);
    bool chov = ImGui::IsItemHovered();
    float h = animation::anim(ImGui::GetID("col_hov"), chov ? 1.f : 0.f, 18.f);
    dl->AddRectFilled(bp, bp + ImVec2(btn, btn), style::col(t.hover, h * 0.6f), 8_dp);
    draw::icon_at(bp + ImVec2(btn * 0.5f, btn * 0.5f), is_collapsed ? TS_ICON_PANEL_LEFT_OPEN : TS_ICON_PANEL_LEFT_CLOSE, {.color = style::mix(t.muted, t.text, h), .px = 16_dp, .dl = dl});
    ui::tooltip(chov, collapsed.setting(), is_collapsed ? i18n::builtin("ui.expand_sidebar") : i18n::builtin("ui.collapse_sidebar"));
}

} // namespace ts
