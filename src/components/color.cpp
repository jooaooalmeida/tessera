// component::Color: a swatch that opens the colour picker (with animation modes).
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>

namespace ts {
namespace component {

bool Color::draw(Ctx& c, ImVec4& value) {
    (void)value;   // edited through the setting: the picker also edits its animation
    next_control_is_row(c);
    ui::color(label(), setting(), alpha_);   // changes the setting itself
    return false;
}

void Color::clamp(ImVec4& v) const { v = ImVec4(std::clamp(v.x, 0.f, 1.f), std::clamp(v.y, 0.f, 1.f), std::clamp(v.z, 0.f, 1.f), std::clamp(v.w, 0.f, 1.f)); }

} // namespace component
} // namespace ts
