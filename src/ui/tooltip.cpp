// Tessera tooltips: one style for every hint.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Tooltips: one style for every hint, a short delay, a quick fade
// ---------------------------------------------------------------------------------------------
void tip(bool hovered, const void* key, const char* text, bool keep_on_click) {
    if (!hovered || !text || !*text) return;
    Context& c = ctx();
    if (key != c.tip_key) { c.tip_key = key; c.tip_t = 0.f; }
    c.tip_text = text;
    c.tip_frame = ImGui::GetFrameCount();
    c.tip_keep = keep_on_click;
    c.tip_late = c.tips_done_frame == c.tip_frame;   // a host window drawn after ts::render(): shown next frame
}

void tips_frame() {
    Context& c = ctx();
    int now = ImGui::GetFrameCount();
    c.tips_done_frame = now;
    bool live = c.tip_frame == now || (c.tip_late && c.tip_frame == now - 1);
    bool pressed = ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right);
    if (!live || (pressed && !c.tip_keep)) {
        c.tip_t = 0.f;
        c.tip_key = nullptr;
        return;
    }
    c.tip_t += c.dt;
    float a = ease_out((c.tip_t - 0.4f) / 0.14f);
    if (a < 1.f) keep_animating();   // the delay and the fade need frames
    if (a <= 0.f) return;
    const Theme& t = c.theme;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float fs = c.fs - 1_dp, wrap = 240_dp;
    ImVec2 ts = c.body->CalcTextSizeA(fs, FLT_MAX, wrap, c.tip_text.c_str());
    ImVec2 size(std::ceil(ts.x) + 20_dp, std::ceil(ts.y) + 14_dp);
    ImVec2 m = ImGui::GetIO().MousePos, disp = ImGui::GetIO().DisplaySize;
    ImVec2 p(m.x + 12_dp, m.y + 20_dp + motion_px((1.f - a) * 4_dp));
    if (p.x + size.x > disp.x - 8_dp) p.x = disp.x - 8_dp - size.x;
    if (p.y + size.y > disp.y - 8_dp) p.y = m.y - 10_dp - size.y;
    p = ImVec2(std::floor(p.x), std::floor(p.y));
    push_panel_fade(a);
    draw_card(dl, p, p + size, 1.f, 8_rd);
    add_text(dl, c.body, fs, p + ImVec2(10_dp, 7_dp), col(t.text), c.tip_text.c_str(), nullptr, wrap);
    pop_fade();
}

} // namespace ts
