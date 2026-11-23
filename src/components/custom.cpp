// component::Custom: raw ImGui inside the card, as tall as it drew last frame.
#include "internal.h"

#include <algorithm>

namespace ts {
namespace component {

float Custom::height(float width) const {
    (void)width;
    return last_h_;
}

void Custom::draw(Ctx& c) {
    float w = c.row.w();
    ImGui::BeginGroup();
    ImGui::PushItemWidth(w);
    if (fn_) fn_(w);
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    last_h_ = std::max(1.f, ImGui::GetItemRectSize().y);
}

} // namespace component
} // namespace ts
