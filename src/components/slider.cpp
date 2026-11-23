// component::Slider, IntSlider and Range: label and value on top, the track below.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cstdio>

namespace ts {
namespace component {

static std::string slider_text(const std::string& fmt, double v, bool is_int) {
    char b[64];
    if (is_int) snprintf(b, sizeof b, fmt.c_str(), (int)v);
    else snprintf(b, sizeof b, fmt.c_str(), v);
    return b;
}

float Slider::height(float width) const { (void)width; return style::metrics().slider; }
bool Slider::draw(Ctx& c, float& value) {
    next_control_is_row(c);
    return ui::slider(label(), &value, min_, max_, fmt_.c_str());
}
void Slider::clamp(float& value) const { value = std::clamp(value, std::min(min_, max_), std::max(min_, max_)); }
std::string Slider::format(const float& value) const { return slider_text(fmt_, value, false); }

float IntSlider::height(float width) const { (void)width; return style::metrics().slider; }
bool IntSlider::draw(Ctx& c, int& value) {
    next_control_is_row(c);
    return ui::slider(label(), &value, min_, max_, fmt_.c_str());
}
void IntSlider::clamp(int& value) const { value = std::max(std::min(min_, max_), std::min(value, std::max(min_, max_))); }
std::string IntSlider::format(const int& value) const { return slider_text(fmt_, value, true); }

float Range::height(float width) const { (void)width; return style::metrics().slider; }
bool Range::draw(Ctx& c, ImVec2& value) {
    next_control_is_row(c);
    return ui::range(label(), &value, min_, max_, fmt_.c_str());
}
void Range::clamp(ImVec2& value) const {
    float lo = std::min(min_, max_), hi = std::max(min_, max_);
    value.x = std::clamp(value.x, lo, hi);
    value.y = std::clamp(value.y, lo, hi);
    if (value.x > value.y) std::swap(value.x, value.y);
}
std::string Range::format(const ImVec2& value) const { return slider_text(fmt_, value.x, false) + " - " + slider_text(fmt_, value.y, false); }

} // namespace component
} // namespace ts
