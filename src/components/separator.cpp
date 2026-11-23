// component::Separator: a thin line between rows.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {
using namespace style::literals;

float Separator::height(float width) const {
    (void)width;
    return 9_dp;
}

void Separator::draw(Ctx& c) {
    float y = c.row.min.y + 4.5_dp;
    c.dl->AddLine(ImVec2(c.row.min.x, y), ImVec2(c.row.max.x, y), style::col(style::colors().border));
}

} // namespace component
} // namespace ts
