// component::Color: a swatch that opens the colour picker (with animation modes).
#include "internal.h"

#include <algorithm>

namespace ts {
namespace component {

bool Color::draw(Ctx& c, ImVec4& value) {
    (void)value;   // edited through the setting: the picker also edits its animation companion
    Row& it = *row();
    ImVec2 p = c.row.min;
    float w = c.row.w(), h = style::metrics().field;
    ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - 38_dp - 10_dp), h));
    bool hov = ImGui::IsItemHovered();
    tooltip(hov);
    draw_label(c, p, h, hov ? 1.f : 0.f, w - 48_dp);
    color_button(it, it.s, state_, ImVec2(p.x + w - 38_dp, p.y + 6_dp), ImVec2(38_dp, 20_dp), alpha_);   // fires its own changes
    return false;
}

void Color::clamp(ImVec4& v) const { v = ImVec4(std::clamp(v.x, 0.f, 1.f), std::clamp(v.y, 0.f, 1.f), std::clamp(v.z, 0.f, 1.f), std::clamp(v.w, 0.f, 1.f)); }

} // namespace component
} // namespace ts
