// component::Info: a read-only value beside the label.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

float Info::height(float width) const {
    (void)width;
    return style::metrics().row;
}

float Info::control_width(float width) const {
    std::string v = value_ ? value_() : std::string();
    float w = draw::text_size(v.c_str(), {.size = style::TextSize::Control}).x + (icon_.empty() ? 0.f : 22_dp);
    return std::min(std::round(width * 0.6f), std::ceil(w) + 2_dp);
}

void Info::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    std::string v = value_ ? value_() : std::string();
    Box b = c.control;
    float tw = std::min(b.w(), draw::text_size(v.c_str(), {.size = style::TextSize::Control}).x);
    Box text = b.take_right(tw, 8_dp);
    if (!icon_.empty()) draw::icon_in(b.right(14_dp, b.h()), icon_.c_str(), {.color = t.faint, .px = style::dp(14), .dl = c.dl});
    draw::text_in(text, v.c_str(), {.color = t.muted, .size = style::TextSize::Control, .align = draw::Align::Right, .dl = c.dl});
}

} // namespace component
} // namespace ts
