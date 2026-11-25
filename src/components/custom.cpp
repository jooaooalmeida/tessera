// component::Custom: raw ImGui inside the card, as tall as it drew last frame.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>

namespace ts {
namespace component {

float Custom::height(float width) const {
    (void)width;
    return last_h_;
}

void Custom::draw(Ctx& c) {
    float w = c.row.w();
    draw::begin_rigid(c.dl, &c.row);   // right-to-left layout: raw ImGui (its own text) moves as one block
    ImGui::BeginGroup();
    ImGui::PushItemWidth(w);
    if (fn_) fn_(w);
    ImGui::PopItemWidth();
    ImGui::EndGroup();
    draw::end_rigid();
    last_h_ = std::max(1.f, ImGui::GetItemRectSize().y);
}

} // namespace component
} // namespace ts
