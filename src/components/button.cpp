// component::Button: a full-width button.
#include "internal.h"

namespace ts {
namespace component {

float Button::height(float width) const {
    (void)width;
    return style::metrics().button;
}

void Button::draw(Ctx& c) {
    if (small_button("##b", icon_.c_str(), label(), c.row.size(), primary_) && on_click_) on_click_();
    tooltip(ImGui::IsItemHovered());
}

} // namespace component
} // namespace ts
