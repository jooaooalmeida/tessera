// Tessera notifications: toasts stacked in a corner, with buttons, progress and handles.
#include "internal.h"

#include <algorithm>
#include <cfloat>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------------------------
static ToastItem* find_toast(uint32_t id) {
    if (!id) return nullptr;
    for (ToastItem& t : ctx().toasts) if (t.id == id) return &t;
    return nullptr;
}

shell::ToastHandle shell::notify(std::string_view title, const ToastOpts& o) {
    Context& c = ctx();
    if (o.merge)   // the same toast again: count it instead of stacking a copy
        for (ToastItem& x : c.toasts)
            if (!x.closing && x.progress < 0.f && o.progress < 0.f && x.type == o.type && x.title == title && x.body == o.body) {
                x.count++;
                x.age = 0.f;
                x.bump = 1.f;
                return ToastHandle(x.id);
            }
    ToastItem t;
    t.title = std::string(title);
    t.body = o.body;
    t.type = o.type;
    t.duration = o.seconds;
    t.actions = o.actions;
    if (t.actions.size() > 3) t.actions.resize(3);
    t.progress = o.progress < 0.f ? -1.f : saturate(o.progress);
    t.shown_progress = std::max(0.f, t.progress);
    t.icon = o.icon;
    t.id = ++c.toast_counter;
    c.toasts.insert(c.toasts.begin(), std::move(t));
    int live = 0;
    for (auto& x : c.toasts) if (!x.closing && ++live > 4) x.closing = true;
    return ToastHandle(c.toast_counter);
}

shell::ToastHandle shell::notify(std::string_view title, std::string_view body, Toast type, float seconds) {
    ToastOpts o;
    o.body = std::string(body);
    o.type = type;
    o.seconds = seconds;
    return notify(title, o);
}

void shell::dismiss_toasts() { for (ToastItem& t : ctx().toasts) t.closing = true; }

bool shell::ToastHandle::alive() const { ToastItem* t = find_toast(id_); return t && !t->closing; }
const shell::ToastHandle& shell::ToastHandle::update(std::string_view title, std::string_view body) const {
    if (ToastItem* t = find_toast(id_)) { t->title = std::string(title); t->body = std::string(body); }
    return *this;
}
const shell::ToastHandle& shell::ToastHandle::body(std::string_view body) const {
    if (ToastItem* t = find_toast(id_)) t->body = std::string(body);
    return *this;
}
const shell::ToastHandle& shell::ToastHandle::type(Toast type) const {
    if (ToastItem* t = find_toast(id_)) t->type = type;
    return *this;
}
const shell::ToastHandle& shell::ToastHandle::progress(float fraction) const {
    if (ToastItem* t = find_toast(id_)) {
        float p = saturate(fraction);
        if (p >= 1.f && t->progress < 1.f) t->age = 0.f;   // done: the countdown starts now
        t->progress = p;
    }
    return *this;
}
const shell::ToastHandle& shell::ToastHandle::keep() const {
    if (ToastItem* t = find_toast(id_)) t->age = 0.f;
    return *this;
}
void shell::ToastHandle::dismiss() const { if (ToastItem* t = find_toast(id_)) t->closing = true; }

void toasts_frame() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float w = 320_dp, pad = 14_dp, gap = 10_dp, icon_r = 16_dp, btn_h = 26_dp;
    const float title_fs = c.fs, body_fs = c.fs - 1_dp;
    int corner = std::clamp(c.toast_corner.setting() ? c.toast_corner.value() : (int)c.opt.toast_corner, 0, 3);
    bool top = corner >= 2, left = corner == 1 || corner == 3;
    float edge = top ? 20_dp : io.DisplaySize.y - 20_dp;   // the next toast's top (top corners) or bottom
    float k = anim_k(14.f);
    c.toast_hovered = false;
    if (!c.toasts.empty()) keep_animating();   // they age, slide and fade

    for (size_t i = 0; i < c.toasts.size(); i++) {
        ToastItem& t = c.toasts[i];
        const Theme& th = T();
        bool has_progress = t.progress >= 0.f;
        // layout: [icon disc] [title (xN) / body / buttons]  [x]
        const float text_x = pad + icon_r * 2.f + 12_dp;
        const float text_w_max = w - text_x - pad - 18_dp;
        float title_h = title_fs + 2_dp;
        float body_h = t.body.empty() ? 0.f : c.body->CalcTextSizeA(body_fs, FLT_MAX, text_w_max, t.body.c_str()).y;
        float actions_h = t.actions.empty() ? 0.f : 8_dp + btn_h;
        float block_h = title_h + (body_h > 0.f ? 3_dp + body_h : 0.f) + actions_h;
        float h = std::round(std::max(icon_r * 2.f, block_h) + pad * 2.f);
        float target_y = top ? edge : edge - h;
        if (t.y < 0.f) t.y = target_y;
        t.y += (target_y - t.y) * k;
        t.in += ((t.closing ? 0.f : 1.f) - t.in) * k;
        t.bump = std::max(0.f, t.bump - c.dt * 4.f);
        if (has_progress) t.shown_progress += (t.progress - t.shown_progress) * anim_k(10.f);
        float e = ease_out(t.in);
        float slide = motion_px((1.f - e) * 40_dp);
        float x = left ? 20_dp - slide : io.DisplaySize.x - 20_dp - w + slide;
        ImVec2 a(std::round(x), std::round(t.y)), b(a.x + w, a.y + h);
        bool hov = ImGui::IsMouseHoveringRect(a, b, false);
        if (hov) c.toast_hovered = true;
        float hv = anim(ImHashStr("tessera_toast") ^ t.id, hov ? 1.f : 0.f, 16.f);
        bool counting = t.duration > 0.f && (!has_progress || t.progress >= 1.f);   // a running progress toast waits
        if (!hov && !t.closing && counting) t.age += c.dt;
        if (counting && t.age >= t.duration) t.closing = true;

        ImVec4 tint = t.type == Toast::Success ? th.success : t.type == Toast::Warning ? th.warning : t.type == Toast::Error ? th.danger : th.info;
        const char* icon = t.icon ? t.icon : t.type == Toast::Success ? TS_ICON_CHECK : t.type == Toast::Warning ? TS_ICON_TRIANGLE_ALERT : t.type == Toast::Error ? TS_ICON_X : TS_ICON_INFO;
        push_panel_fade(e);   // card first, then its content (see push_panel_fade)
        draw_card(dl, a, b, 1.f, 12_rd);

        // icon in a tinted disc, centred on the text block (near the title when the body is long)
        float block_top = a.y + (h - block_h) * 0.5f;
        ImVec2 ic(a.x + pad + icon_r, std::round(block_top + block_h * 0.5f));
        if (block_h > icon_r * 2.f + 16_dp) ic.y = std::round(block_top + title_h * 0.5f + icon_r * 0.5f);
        dl->AddCircleFilled(ic, icon_r, col(tint, 0.15f));
        icon_centered(dl, ic, 15_dp, col(tint), icon);

        // bottom bar: the progress (a progress toast) or the time left
        const float bar_h = 3_dp;
        float fill = has_progress && t.progress < 1.f ? t.shown_progress : counting ? 1.f - saturate(t.age / t.duration) : 1.f;
        if (t.duration > 0.f || has_progress) {
            fill_clipped(dl, ImVec2(a.x, b.y - bar_h), b, a, b, 12_rd, col(tint, 0.14f));
            fill_clipped(dl, ImVec2(a.x, b.y - bar_h), ImVec2(a.x + w * fill, b.y), a, b, 12_rd, col(tint, 0.9f));
        }

        // title, with the repeat count and a progress toast's percentage on the right
        Box title(ImVec2(a.x + text_x, block_top), ImVec2(a.x + text_x + text_w_max, block_top + title_h));
        if (has_progress && t.progress < 1.f) {
            char pct[16];
            snprintf(pct, sizeof pct, "%d%%", (int)std::lround(t.shown_progress * 100.f));
            float pw = text_size(c.body, body_fs, pct).x;
            text_in(dl, c.body, body_fs, title.take_right(pw), col(th.muted), pct);
            title.take_right(6_dp);
        }
        if (t.count > 1) {
            char cnt[16];
            snprintf(cnt, sizeof cnt, "x%d", t.count);
            float cw = text_size(c.bold, body_fs - 1_dp, cnt).x + 10_dp;
            float pop = 1.f + 0.25f * ease_out(t.bump);
            ImVec2 cc(title.max.x - cw * 0.5f, title.center().y);
            ImVec2 half(cw * 0.5f * pop, 9_dp * pop);
            dl->AddRectFilled(cc - half, cc + half, col(tint, 0.18f), 9_dp);
            text_in(dl, c.bold, (body_fs - 1_dp) * pop, Box(cc - half, cc + half), col(tint), cnt, AlignCenter);
            title.take_right(cw + 6_dp);
        }
        text_in(dl, c.bold, title_fs, title, col(th.text), t.title.c_str());
        float y = block_top + title_h;
        if (!t.body.empty()) { add_text(dl, c.body, body_fs, ImVec2(a.x + text_x, y + 3_dp), col(th.muted), t.body.c_str(), nullptr, text_w_max); y += 3_dp + body_h; }

        // action buttons: the first is the main one
        bool on_button = false;
        if (!t.actions.empty()) {
            float bx = a.x + text_x;
            for (size_t ai = 0; ai < t.actions.size(); ai++) {
                const shell::ToastAction& act = t.actions[ai];
                float bw = std::round(text_size(c.bold, body_fs, act.label.c_str()).x + 22_dp);
                ImVec2 ba(bx, std::round(y + 8_dp)), bb(bx + bw, ba.y + btn_h);
                bool bh = !t.closing && ImGui::IsMouseHoveringRect(ba, bb, false);
                float bhv = anim(ImHashStr("tessera_toast_btn") ^ t.id ^ (ImGuiID)(ai * 2654435761u), bh ? 1.f : 0.f, 18.f);
                bool primary = ai == 0;
                ImVec4 bg = primary ? mix(with_alpha(tint, 0.16f), with_alpha(tint, 0.28f), bhv) : mix(th.raised, th.hover, bhv);
                dl->AddRectFilled(ba, bb, col(bg), 7_rd);
                text_in(dl, c.bold, body_fs, Box(ba, bb), col(primary ? tint : th.text), act.label.c_str(), AlignCenter);
                if (bh) {
                    on_button = true;
                    if (ImGui::IsMouseReleased(ImGuiMouseButton_Left)) {
                        if (act.on_click) act.on_click();
                        t.closing = true;
                    }
                }
                bx += bw + 8_dp;
            }
        }
        if (hov && !on_button && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) t.closing = true;   // a click anywhere else closes it

        // close affordance, only on hover
        if (hv > 0.01f) {
            ImVec2 xc(b.x - 16_dp, a.y + 16_dp);
            dl->AddCircleFilled(xc, 9_dp, col(th.hover, hv));
            icon_centered(dl, xc, 12_dp, col(th.muted, hv), TS_ICON_X);
        }
        pop_fade();
        float step = (h + gap) * (t.closing ? e : 1.f);   // closing toasts hand their space back
        edge += top ? step : -step;
    }
    for (const ToastItem& t : c.toasts)
        if (t.closing && t.in < 0.02f) c.anims.erase(ImHashStr("tessera_toast") ^ t.id);   // its hover animation goes with it
    c.toasts.erase(std::remove_if(c.toasts.begin(), c.toasts.end(), [](const ToastItem& t) { return t.closing && t.in < 0.02f; }), c.toasts.end());
}

} // namespace ts
