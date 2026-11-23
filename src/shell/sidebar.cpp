// Tessera sidebar: logo, tabs, profile.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Sidebar
// ---------------------------------------------------------------------------------------------
static void draw_avatar(ImDrawList* dl, ImVec2 center, float r, float alpha) {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImVec2 a = center - ImVec2(r, r), b = center + ImVec2(r, r);
    if (c.avatar != ImTextureID_Invalid) dl->AddImageRounded(ImTextureRef(c.avatar), a, b, ImVec2(0, 0), ImVec2(1, 1), col(ImVec4(1, 1, 1, 1), alpha), r);
    else initials_disc(dl, center, r, c.user_name, mix(t.raised, t.accent, 0.22f), t.accent_text, alpha);
    stroke_rect(dl, a, b, col(with_alpha(t.text, 0.08f), alpha), r, 1.f);
    // online dot with a ring in the sidebar colour
    ImVec2 dot = center + ImVec2(r * 0.72f, r * 0.72f);
    dl->AddCircleFilled(dot, 4.5_dp, col(t.sidebar, alpha));
    dl->AddCircleFilled(dot, 3_dp, col(t.success, alpha));
}

void draw_sidebar(ImDrawList* dl, ImVec2 wp, ImVec2 ws, float sw) {
    Context& c = ctx();
    const Theme& t = c.theme;
    float label_a = saturate(1.f - c.sidebar_t * 2.f);

    // brand
    ImVec2 logo(wp.x + 18_dp, wp.y + 18_dp);
    dl->AddRectFilled(logo, logo + ImVec2(32_dp, 32_dp), col(t.accent), 9_dp);
    icon_centered(dl, logo + ImVec2(16_dp, 16_dp), 18_dp, col(t.on_accent), c.opt.logo_icon);
    if (label_a > 0.f) {
        dl->PushClipRect(wp, ImVec2(wp.x + sw - 8_dp, wp.y + ws.y), true);
        // two lines centred as a block on the logo
        Box lines = Box::at(ImVec2(logo.x + 44_dp, logo.y), ImVec2(sw - 70_dp, 32_dp));
        text_in(dl, c.bold, c.fs + 1_dp, lines.take_top(17_dp, 1_dp), col(t.text, label_a), c.opt.title.c_str());
        text_in(dl, c.body, c.fs - 2_dp, lines, col(t.faint, label_a), c.opt.subtitle.c_str());
        dl->PopClipRect();
    }

    const float row_h = 38_dp, x0 = wp.x + 12_dp, rw = sw - 24_dp;
    float y = wp.y + 78_dp;
    float active_y = -1.f;
    std::unordered_map<Tab*, float> row_y;   // this frame's row offsets, for the sliding highlight
    auto tab_row = [&](Tab* tab, float ry) {
        ImGui::SetCursorScreenPos(ImVec2(x0, ry));
        ImGui::PushID(tab);
        bool clicked = ImGui::InvisibleButton("##tab", ImVec2(rw, row_h));
        bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) request_scope_menu(tab, nullptr);
        if (clicked && (c.active_tab != tab || c.search[0])) { c.active_tab = tab; c.search[0] = 0; }
        bool act = c.active_tab == tab && !c.search[0];
        float h = anim(ImGui::GetID("hov"), hov && !act ? 1.f : 0.f, 18.f);
        float a = anim(ImGui::GetID("act"), act ? 1.f : 0.f, 16.f);
        if (h > 0.f) dl->AddRectFilled(ImVec2(x0, ry), ImVec2(x0 + rw, ry + row_h), col(t.hover, h * 0.55f), 8_dp);
        if (act) active_y = ry;
        row_y[tab] = ry - wp.y;
        ImVec4 ic = mix(mix(t.muted, t.text, h), t.accent_text, a);
        ImVec4 tc = mix(mix(t.muted, t.text, h), t.text, a);
        // fixed x: the centre of the collapsed rail, so icons don't drift while the width animates
        float icx = wp.x + 34_dp;
        const char* icon = tab->icon_.empty() ? TS_ICON_CIRCLE : tab->icon_.c_str();
        icon_centered(dl, ImVec2(icx, ry + row_h * 0.5f), 17_dp, col(ic), icon);
        if (tab == c.settings_tab) {
            float dt = anim(ImGui::GetID("dirty"), c.config_dirty ? 1.f : 0.f, 16.f);
            if (dt > 0.01f) {
                ImVec2 dc(icx + 8_dp, ry + row_h * 0.5f - 8_dp);
                dl->AddCircleFilled(dc, 4.5_dp * ease_out(dt), col(act ? t.raised : t.sidebar, dt));
                dl->AddCircleFilled(dc, 3_dp * ease_out(dt), col(t.warning, dt));
            }
        }
        if (label_a > 0.f) {
            Box lb(ImVec2(x0 + 40_dp, ry), ImVec2(x0 + rw - 8_dp, ry + row_h));
            if (!tab->badge_.empty()) {
                float bw = text_w(c.bold, c.fs - 4_dp, tab->badge_.c_str()) + 10_dp;
                draw_badge(dl, ImVec2(lb.max.x - bw, lb.center().y), tab->badge_.c_str(), label_a);
                lb.max.x -= bw + 6_dp;
            }
            text_in(dl, c.body, c.fs, lb, col(tc, label_a), tab->label_.c_str());
        } else if (!tab->badge_.empty()) {   // collapsed: a dot where the badge would be
            dl->AddCircleFilled(ImVec2(icx + 9_dp, ry + row_h * 0.5f - 9_dp), 3_dp, col(t.accent, 1.f - label_a));
        }
        if (c.sidebar_t > 0.5f) tip(hov, tab, tab->label_.c_str());
        else if (tab == c.settings_tab && c.config_dirty) tip(hov, tab, ui_text("ui.unsaved_changes"));
        ImGui::PopID();
    };

    // the active pill is drawn under the rows at an eased offset, so it slides between them.
    // The offset is relative to the window, so dragging the menu doesn't animate it.
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    for (auto& tab : c.tabs) {
        if (tab.get() == c.settings_tab) continue;
        tab_row(tab.get(), y);
        y += row_h + 2_dp;
    }
    float settings_y = wp.y + ws.y - 64_dp - row_h;
    if (c.settings_tab) tab_row(c.settings_tab, settings_y);
    split.SetCurrentChannel(dl, 0);
    if (active_y >= 0.f) {
        // the highlight slides from the previous tab's row to the new one, both read from this
        // frame's layout: moving or resizing the menu (the Settings row sits at the bottom) can
        // never leave it behind, even mid-slide
        Tab*& from = c.tab_slide_from;
        Tab*& to = c.tab_slide_to;
        float& slide = c.tab_slide;
        Tab* cur = c.active_tab;
        if (cur != to) { from = to ? to : cur; to = cur; slide = reduced_motion() ? 1.f : 0.f; }
        ease_toward(slide, 1.f, anim_k(18.f), 0.001f);
        auto fy = row_y.find(from), ty = row_y.find(to);
        float y1 = ty != row_y.end() ? ty->second : active_y - wp.y;
        float y0 = fy != row_y.end() ? fy->second : y1;
        float iy = std::round(wp.y + y0 + (y1 - y0) * slide);
        dl->AddRectFilled(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), col(t.raised), 8_dp);
        dl->AddRect(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), col(t.border), 8_dp);
        dl->AddRectFilled(ImVec2(wp.x, iy + 11_dp), ImVec2(wp.x + 3_dp, iy + row_h - 11_dp), col(t.accent), 2_dp, TS_ROUND_RIGHT);
    }
    split.Merge(dl);

    // profile + collapse button
    float by = wp.y + ws.y - 56_dp;
    dl->AddLine(ImVec2(wp.x + 12_dp, by - 6_dp), ImVec2(wp.x + sw - 12_dp, by - 6_dp), col(t.border));
    const float btn = 32_dp;
    if (label_a > 0.f) {
        ImVec2 ac(x0 + 18_dp, by + 22_dp);
        draw_avatar(dl, ac, 16_dp, label_a);
        float lx = ac.x + 26_dp, lw = x0 + rw - btn - 8_dp - lx;
        std::string status = c.user_status_text.key.empty() ? c.user_status : c.user_status_text.str();
        if (status.empty()) text_in(dl, c.bold, c.fs - 0.5_dp, Box::at(ImVec2(lx, ac.y - 9_dp), ImVec2(lw, 18_dp)), col(t.text, label_a), c.user_name.c_str());
        else {   // name + plan centred as a block on the avatar
            Box lines = Box::at(ImVec2(lx, ac.y - 15_dp), ImVec2(lw, 30_dp));
            text_in(dl, c.bold, c.fs - 0.5_dp, lines.take_top(16_dp, 1_dp), col(t.text, label_a), c.user_name.c_str());
            text_in(dl, c.body, c.fs - 2.5_dp, lines, col(t.muted, label_a), status.c_str());
        }
    }
    float bx = x0 + (rw - btn) - (rw - btn) * 0.5f * c.sidebar_t;
    ImVec2 bp(std::round(bx), by + 6_dp);
    ImGui::SetCursorScreenPos(bp);
    if (ImGui::InvisibleButton("##collapse", ImVec2(btn, btn))) c.sidebar_collapsed.set(!raw(c.sidebar_collapsed));
    bool chov = ImGui::IsItemHovered();
    float h = anim(ImGui::GetID("col_hov"), chov ? 1.f : 0.f, 18.f);
    dl->AddRectFilled(bp, bp + ImVec2(btn, btn), col(t.hover, h * 0.6f), 8_dp);
    icon_centered(dl, bp + ImVec2(btn * 0.5f, btn * 0.5f), 16_dp, col(mix(t.muted, t.text, h)),
                  raw(c.sidebar_collapsed) ? TS_ICON_PANEL_LEFT_OPEN : TS_ICON_PANEL_LEFT_CLOSE);
    tip(chov, &c.sidebar_collapsed, raw(c.sidebar_collapsed) ? ui_text("ui.expand_sidebar") : ui_text("ui.collapse_sidebar"));
}

} // namespace ts
