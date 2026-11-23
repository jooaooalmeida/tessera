// component::Text: a muted paragraph that wraps to the row.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <cfloat>

namespace ts {
namespace component {
using namespace style::literals;

float Text::height(float width) const {
    return font::get()->CalcTextSizeA(style::text_size(style::TextSize::Small), FLT_MAX, width, label()).y + 2_dp;
}

void Text::draw(Ctx& c) {
    draw::text(c.row.min, label(), {.color = style::colors().muted, .size = style::TextSize::Small, .dl = c.dl}, c.row.w());
}

} // namespace component
} // namespace ts
