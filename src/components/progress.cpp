// component::Progress: a progress bar with the label and a percentage above it.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ts {
namespace component {
using namespace style::literals;

float Progress::height(float width) const {
    (void)width;
    return std::round(38_dp);
}

void Progress::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    float v = value_ ? value_() : 0.f;
    bool unknown = !(v >= 0.f);   // negative or NaN
    Box rest = c.row;
    Box line = rest.take_top(22_dp);
    if (!unknown && !fmt_.empty()) {
        char b[48];
        snprintf(b, sizeof b, fmt_.c_str(), std::min(v, 1.f) * 100.f);
        float tw = draw::text_size(b, {.size = style::TextSize::Small}).x;
        draw::text_in(line.take_right(tw, 8_dp), b, {.color = t.muted, .size = style::TextSize::Small, .align = draw::Align::Right, .dl = dl});
    }
    bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(c.row.min, c.row.max);
    if (*label()) draw_label(c, line.min, line.h(), 0.f, line.w());
    tooltip(hov);

    const float th = 6_dp;
    Box track = Box::at(ImVec2(rest.min.x, std::round(rest.center().y - th * 0.5f)), ImVec2(rest.w(), th));
    draw::fill(track, t.hover, th * 0.5f, 1.f, dl);
    if (unknown) {
        // a segment sweeping back and forth (holding still in the middle with Reduce motion)
        float seg = std::max(th * 2.f, track.w() * 0.3f);
        float k = animation::reduced() ? 0.5f : 0.5f - 0.5f * std::cos((float)std::fmod(animation::time(), 2.0) * 3.14159265f);
        float x = track.min.x + (track.w() - seg) * k;
        dl->AddRectFilled(ImVec2(x, track.min.y), ImVec2(x + seg, track.max.y), style::col(style::accent(k)), th * 0.5f);
        if (!animation::reduced()) animation::moving();
        shown_ = -1.f;
        return;
    }
    float target = std::clamp(v, 0.f, 1.f);
    if (shown_ < 0.f) shown_ = target;   // the first frame starts where it is
    animation::ease_toward(shown_, target, animation::factor(12.f));
    float w = track.w() * shown_;
    if (w >= 1.f) draw::gradient_rect(Box(track.min, ImVec2(track.min.x + std::max(w, th), track.max.y)), th * 0.5f, track.min, track.max,
                                      style::accent(0.f), style::accent(1.f), dl);
}

} // namespace component
} // namespace ts
