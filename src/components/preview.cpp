// component::Preview: an inset canvas with a faint dot grid; the app draws into it.
#include "internal.h"

namespace ts {
namespace component {

float Preview::height(float width) const {
    (void)width;
    return style::dp(height_);
}

void Preview::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.row.min, b = c.row.max;
    float r = style::rounding(style::Shape::Control);
    dl->AddRectFilled(p, b, style::col(style::dark() ? mix(t.bg, t.sidebar, 0.5f) : t.raised), r);
    const float step = style::dp(14.f), dot = style::dp(1.f), edge = style::dp(2.f);
    for (float y = p.y + step; y < b.y - edge; y += step)
        for (float x = p.x + step; x < b.x - edge; x += step)
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + dot, y + dot), style::col(t.faint, 0.35f));
    dl->PushClipRect(p + ImVec2(1, 1), b - ImVec2(1, 1), true);
    if (draw_) draw_(dl, p, b);
    dl->PopClipRect();
    dl->AddRect(p, b, style::col(t.border), r);
}

} // namespace component
} // namespace ts
