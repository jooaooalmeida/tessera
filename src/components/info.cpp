// component::Info: a read-only value beside the label.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

float Info::height(float width) const {
    (void)width;
    return style::metrics().row;
}

float Info::control_width(float width) const {
    std::string v = value_ ? value_() : std::string();
    float w = draw::text_size(v.c_str(), {.size = style::TextSize::Control}).x + (icon_.empty() ? 0.f : 22_dp) + (refresh_ ? 30_dp : 0.f);
    return std::min(std::round(width * 0.6f), std::ceil(w) + 2_dp);
}

void Info::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    std::string v = value_ ? value_() : std::string();
    Box b = c.control;
    if (refresh_) {   // a refresh button at the end
        Box rb = b.take_right(26_dp, 4_dp).right(26_dp, 26_dp);
        ImGui::SetCursorScreenPos(rb.min);
        if (ui::icon_button("##refresh", TS_ICON_REFRESH_CW, {.flat = true, .size = 26.f, .tooltip = i18n::builtin("ui.refresh")})) refresh_();
    }
    // clicking the value copies it; "Copied" shows for a moment
    double now = animation::time();
    bool copied = now - copied_at < 1.2;
    const char* shown = copied ? i18n::builtin("ui.copied") : v.c_str();
    float tw = std::min(b.w(), draw::text_size(shown, {.size = style::TextSize::Control}).x);
    Box text = b.take_right(tw, 8_dp);
    if (!v.empty()) {
        ImGui::SetCursorScreenPos(text.min);
        if (ImGui::InvisibleButton("##copy", ImVec2(std::max(1.f, text.w()), std::max(1.f, text.h())))) { ImGui::SetClipboardText(v.c_str()); copied_at = now; copied = true; }
        bool hov = ImGui::IsItemHovered();
        if (hov) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
        ui::tooltip(hov && !copied, &copied_at, i18n::builtin("ui.click_to_copy"));
        if (copied) animation::moving();
    }
    if (!icon_.empty()) draw::icon_in(b.right(14_dp, b.h()), icon_.c_str(), {.color = t.faint, .px = style::dp(14), .dl = c.dl});
    draw::text_in(text, shown, {.color = copied ? t.accent_text : t.muted, .size = style::TextSize::Control, .align = draw::Align::Right, .dl = c.dl});
}

} // namespace component
} // namespace ts
