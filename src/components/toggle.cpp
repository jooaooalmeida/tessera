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

Box Toggle::attachment_line(const Ctx& c) const {
    float sw_w = checkbox_ ? 0.f : 36_dp;
    return Box(c.row.min, ImVec2(c.row.max.x - sw_w - (sw_w > 0.f ? 10_dp : 0.f), c.row.min.y + style::metrics().row));
}

bool Toggle::draw(Ctx& c, bool& value) {
    next_control_is_row(c);   // keeps its click area and label clear of the attachments
    return checkbox_ ? ui::checkbox(label(), &value) : ui::toggle(label(), &value);
}

} // namespace component
} // namespace ts
