// Tessera notifications: toasts stacked in the bottom-right corner.
#include "internal.h"

#include <algorithm>
#include <cfloat>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------------------------
void shell::notify(std::string_view title, std::string_view body, Toast type, float seconds) {
    Context& c = ctx();
    ToastItem t;
    t.title = std::string(title);
    t.body = std::string(body);
    t.type = type;
    t.duration = seconds;
    t.id = ++c.toast_counter;
    c.toasts.insert(c.toasts.begin(), std::move(t));
    int live = 0;
    for (auto& x : c.toasts) if (!x.closing && ++live > 4) x.closing = true;
}

void toasts_frame() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float w = 320_dp, pad = 14_dp, gap = 10_dp, icon_r = 16_dp;
    const float title_fs = c.fs, body_fs = c.fs - 1_dp;
    float bottom = io.DisplaySize.y - 20_dp;
    float k = anim_k(14.f);
    c.toast_hovered = false;
    if (!c.toasts.empty()) keep_animating();   // they age, slide and fade

    for (size_t i = 0; i < c.toasts.size(); i++) {
        ToastItem& t = c.toasts[i];
        // layout: [icon disc] [title / body]  [x]
        const float text_x = pad + icon_r * 2.f + 12_dp;
        const float text_w_max = w - text_x - pad - 18_dp;
        float title_h = title_fs + 2_dp;
        float body_h = t.body.empty() ? 0.f : c.body->CalcTextSizeA(body_fs, FLT_MAX, text_w_max, t.body.c_str()).y;
        float block_h = title_h + (body_h > 0.f ? 3_dp + body_h : 0.f);
        float h = std::round(std::max(icon_r * 2.f, block_h) + pad * 2.f);
        float target_y = bottom - h;
        if (t.y < 0.f) t.y = target_y;
        t.y += (target_y - t.y) * k;
        t.in += ((t.closing ? 0.f : 1.f) - t.in) * k;
        float e = ease_out(t.in);
        float x = io.DisplaySize.x - 20_dp - w + motion_px((1.f - e) * 40_dp);
        ImVec2 a(std::round(x), std::round(t.y)), b(a.x + w, a.y + h);
        bool hov = ImGui::IsMouseHoveringRect(a, b, false);
        if (hov) c.toast_hovered = true;
        float hv = anim(ImHashStr("tessera_toast") ^ t.id, hov ? 1.f : 0.f, 16.f);
        if (!hov && !t.closing) t.age += c.dt;
        if (hov && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) t.closing = true;
        if (t.age >= t.duration) t.closing = true;

        const Theme& th = T();
        ImVec4 tint = t.type == Toast::Success ? th.success : t.type == Toast::Warning ? th.warning : t.type == Toast::Error ? th.danger : th.info;
        const char* icon = t.type == Toast::Success ? TS_ICON_CHECK : t.type == Toast::Warning ? TS_ICON_TRIANGLE_ALERT : t.type == Toast::Error ? TS_ICON_X : TS_ICON_INFO;
        push_panel_fade(e);   // card first, then its content (see push_panel_fade)
        draw_card(dl, a, b, 1.f, 12_rd);
        const float ce = 1.f;

        // icon in a tinted disc, centred on the text block (near the title when the body is long)
        float block_top = a.y + (h - block_h) * 0.5f;
        ImVec2 ic(a.x + pad + icon_r, std::round(block_top + block_h * 0.5f));
        if (block_h > icon_r * 2.f + 16_dp) ic.y = std::round(block_top + title_h * 0.5f + icon_r * 0.5f);
        dl->AddCircleFilled(ic, icon_r, col(tint, 0.15f * ce));
        icon_centered(dl, ic, 15_dp, col(tint, ce), icon);

        // time left: a full-width bar flush with the bottom edge, following the card's corners
        float left = 1.f - saturate(t.age / t.duration);
        const float bar_h = 3_dp;
        fill_clipped(dl, ImVec2(a.x, b.y - bar_h), b, a, b, 12_rd, col(tint, 0.14f * ce));
        fill_clipped(dl, ImVec2(a.x, b.y - bar_h), ImVec2(a.x + w * left, b.y), a, b, 12_rd, col(tint, 0.9f * ce));

        Box title(ImVec2(a.x + text_x, block_top), ImVec2(a.x + text_x + text_w_max, block_top + title_h));
        text_in(dl, c.bold, title_fs, title, col(th.text, ce), t.title.c_str());
        if (!t.body.empty()) add_text(dl, c.body, body_fs, ImVec2(a.x + text_x, block_top + title_h + 3_dp), col(th.muted, ce), t.body.c_str(), nullptr, text_w_max);

        // close affordance, only on hover
        if (hv > 0.01f) {
            ImVec2 xc(b.x - 16_dp, a.y + 16_dp);
            dl->AddCircleFilled(xc, 9_dp, col(th.hover, hv * ce));
            icon_centered(dl, xc, 12_dp, col(th.muted, hv * ce), TS_ICON_X);
        }
        pop_fade();
        bottom -= (h + gap) * (t.closing ? e : 1.f);   // closing toasts hand their space back
    }
    for (const ToastItem& t : c.toasts)
        if (t.closing && t.in < 0.02f) c.anims.erase(ImHashStr("tessera_toast") ^ t.id);   // its hover animation goes with it
    c.toasts.erase(std::remove_if(c.toasts.begin(), c.toasts.end(), [](const ToastItem& t) { return t.closing && t.in < 0.02f; }), c.toasts.end());
}

} // namespace ts
