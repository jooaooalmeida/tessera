// component::Alert: a tinted callout with an icon, a bold title and a wrapping body.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

static ImVec4 alert_color(Tone tone) {
    const style::Colors& t = style::colors();
    switch (tone) {
    case Tone::Success: return t.success;
    case Tone::Warning: return t.warning;
    case Tone::Danger: return t.danger;
    case Tone::Info: break;
    }
    return t.info;
}
static const char* alert_icon(Tone tone) {
    switch (tone) {
    case Tone::Success: return TS_ICON_CIRCLE_CHECK;
    case Tone::Warning: return TS_ICON_TRIANGLE_ALERT;
    case Tone::Danger: return TS_ICON_OCTAGON_ALERT;
    case Tone::Info: break;
    }
    return TS_ICON_INFO;
}

// the text column: the row minus the padding and the icon column
static float alert_text_w(float width) { return std::max(1.f, width - 12_dp * 2.f - 16_dp - 10_dp); }

float Alert::height(float width) const {
    float tw = alert_text_w(width), h = 0.f;
    const char* title = label();
    if (*title) h += draw::text_size(title, {.weight = style::Weight::Bold}, tw).y;
    if (!body_.empty()) h += (*title ? 3_dp : 0.f) + draw::rich_size(body_.c_str(), {.size = style::TextSize::Small}, tw).y;
    return std::round(std::max(h, 16_dp) + 11_dp * 2.f);
}

void Alert::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec4 tint = alert_color(tone_);
    float r = style::rounding(style::Shape::Control);
    dl->AddRectFilled(c.row.min, c.row.max, style::col(style::mix(t.raised, tint, style::dark() ? 0.12f : 0.08f)), r);
    draw::stroke(c.row, tint, r, 1.f, 0.35f, dl);
    Box in = c.row.inset(12_dp, 11_dp);
    Box icon = in.take_left(16_dp, 10_dp);
    const char* title = label();
    // the icon sits on the first line of text
    float first_h = draw::text_size("A", {.weight = style::Weight::Bold}).y;
    draw::icon_in(Box::at(icon.min, ImVec2(16_dp, first_h)), icon_.empty() ? alert_icon(tone_) : icon_.c_str(), {.color = tint, .px = style::dp(15), .dl = dl});
    float y = in.min.y;
    if (*title) {
        draw::text(ImVec2(in.min.x, y), title, {.weight = style::Weight::Bold, .dl = dl}, in.w());
        y += draw::text_size(title, {.weight = style::Weight::Bold}, in.w()).y + 3_dp;
    }
    if (!body_.empty()) draw::rich(ImVec2(in.min.x, y), body_.c_str(), {.color = t.muted, .size = style::TextSize::Small, .dl = dl}, in.w());
    tooltip(ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(c.row.min, c.row.max));
}

} // namespace component
} // namespace ts
