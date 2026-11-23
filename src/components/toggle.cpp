// component::Toggle and Checkbox: a switch (or box) row; clicking anywhere on the row flips it.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {
using namespace style::literals;

float Toggle::height(float width) const {
    (void)width;
    return style::metrics().row;
}

bool Toggle::draw(Ctx& c, bool& value) {
    ImVec2 p = c.row.min;
    float w = c.row.w();
    float sw_w = checkbox_ ? 0.f : 36_dp;
    float reserve = draw_attachments(c, p.x + w - sw_w - (sw_w > 0.f ? 10_dp : 0.f));   // the swatch sits before the switch
    ImGui::SetCursorScreenPos(p);
    next_control_is_row(c);
    return checkbox_ ? ui::checkbox(label(), &value, reserve) : ui::toggle(label(), &value, reserve);
}

} // namespace component
} // namespace ts
