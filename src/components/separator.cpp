// component::Separator: a thin line between rows.
#include "internal.h"

namespace ts {
namespace component {

float Separator::height(float width) const {
    (void)width;
    return style::dp(9.f);
}

void Separator::draw(Ctx& c) {
    float y = c.row.min.y + style::dp(4.5f);
    c.dl->AddLine(ImVec2(c.row.min.x, y), ImVec2(c.row.max.x, y), style::col(style::colors().border));
}

} // namespace component
} // namespace ts
