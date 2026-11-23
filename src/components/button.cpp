// component::Button: a full-width button.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {

float Button::height(float width) const {
    (void)width;
    return style::metrics().button;
}

void Button::draw(Ctx& c) {
    std::string id = std::string(label()) + "##b";
    next_control_is_row(c);   // spans the row
    if (ui::button(id.c_str(), {.icon = icon_.c_str(), .primary = primary_, .size = ImVec2(-1.f, 34.f)}) && on_click_) on_click_();
    tooltip(ImGui::IsItemHovered());
}

} // namespace component
} // namespace ts
