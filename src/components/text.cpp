// component::Text: a muted paragraph that wraps to the row.
#include "internal.h"

#include <cfloat>

namespace ts {
namespace component {

float Text::height(float width) const {
    return font::get()->CalcTextSizeA(style::text_size(style::TextSize::Small), FLT_MAX, width, label()).y + style::dp(2.f);
}

void Text::draw(Ctx& c) {
    add_text(c.dl, font::get(), style::text_size(style::TextSize::Small), c.row.min, style::col(style::colors().muted), label(), nullptr, c.row.w());
}

} // namespace component
} // namespace ts
