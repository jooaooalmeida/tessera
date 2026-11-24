// component::Preview: an inset canvas with a faint dot grid; the app draws into it.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {
using namespace style::literals;

float Preview::height(float width) const {
    (void)width;
    return style::dp(height_);
}

void Preview::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.row.min, b = c.row.max;
    dl->AddRectFilled(p, b, style::col(style::dark() ? style::mix(t.bg, t.sidebar, 0.5f) : t.raised), 8_rd);
    const float step = 14_dp;
    for (float y = p.y + step; y < b.y - 2_dp; y += step)
        for (float x = p.x + step; x < b.x - 2_dp; x += step)
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 1_dp, y + 1_dp), style::col(t.faint, 0.35f));
    dl->PushClipRect(p + ImVec2(1, 1), b - ImVec2(1, 1), true);
    if (draw_) draw_(dl, p, b);
    dl->PopClipRect();
    dl->AddRect(p, b, style::col(t.border), 8_rd);
}

} // namespace component
} // namespace ts
