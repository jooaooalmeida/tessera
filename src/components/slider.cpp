// component::Slider, IntSlider and Range: label and value on top, the track below.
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

static std::string slider_text(const std::string& fmt, double v, bool is_int) {
    char b[64];
    if (is_int) snprintf(b, sizeof b, fmt.c_str(), (int)v);
    else snprintf(b, sizeof b, fmt.c_str(), v);
    return b;
}

// Snap a value to min + k * step (step <= 0: unchanged).
static float on_step(float v, float min, float step) { return step > 0.f ? min + std::round((v - min) / step) * step : v; }

// Stop labels as written, kept the first time the language is applied (the options hold the shown ones).
static void stop_strings(Strings& s, ui::SliderOpts& o, std::vector<std::string>& src) {
    if (src.size() != o.stops.size()) { src.clear(); for (auto& st : o.stops) src.push_back(st.label); }
    std::vector<std::string> shown;
    s.list("stops", src, shown);
    for (size_t i = 0; i < o.stops.size() && i < shown.size(); i++) o.stops[i].label = shown[i];
}

// The label line of a slider row, left of its value (as ui::slider lays it out).
static Box slider_label_line(const Box& row, const std::string& value) {
    float vw = draw::text_size(value.c_str(), {.size = style::TextSize::Control}).x;
    return Box(row.min, ImVec2(row.max.x - vw - 16_dp, row.min.y + 20_dp));
}

float Slider::height(float width) const { (void)width; return ui::slider_height(opts_); }
Box Slider::attachment_line(const Ctx& c) const { return slider_label_line(c.row, format(setting().value())); }
bool Slider::draw(Ctx& c, float& value) {
    next_control_is_row(c);
    return ui::slider(label(), &value, min_, max_, fmt_.c_str(), opts_);
}
void Slider::clamp(float& value) const {
    if (!opts_.soft) value = std::clamp(value, std::min(min_, max_), std::max(min_, max_));
    value = on_step(value, min_, opts_.step);
}
void Slider::strings(Strings& s) { stop_strings(s, opts_, stop_src_); }
bool Slider::step(float& value, int dir, bool big) {
    float d = opts_.step > 0.f ? opts_.step : std::fabs(max_ - min_) / 100.f;
    float nv = value + d * (big ? 10.f : 1.f) * (dir > 0 ? 1.f : -1.f);
    nv = std::clamp(nv, std::min(min_, max_), std::max(min_, max_));
    if (nv == value) return false;
    value = nv;
    return true;
}
std::string Slider::format(const float& value) const { return slider_text(fmt_, value, false); }

float IntSlider::height(float width) const { (void)width; return ui::slider_height(opts_); }
Box IntSlider::attachment_line(const Ctx& c) const { return slider_label_line(c.row, format(setting().value())); }
bool IntSlider::draw(Ctx& c, int& value) {
    next_control_is_row(c);
    return ui::slider(label(), &value, min_, max_, fmt_.c_str(), opts_);
}
void IntSlider::clamp(int& value) const {
    if (!opts_.soft) value = std::max(std::min(min_, max_), std::min(value, std::max(min_, max_)));
    value = (int)std::lround(on_step((float)value, (float)min_, opts_.step));
}
void IntSlider::strings(Strings& s) { stop_strings(s, opts_, stop_src_); }
bool IntSlider::step(int& value, int dir, bool big) {
    int d = opts_.step >= 1.f ? (int)std::lround(opts_.step) : 1;
    int nv = std::max(std::min(min_, max_), std::min(value + d * (big ? 10 : 1) * (dir > 0 ? 1 : -1), std::max(min_, max_)));
    if (nv == value) return false;
    value = nv;
    return true;
}
std::string IntSlider::format(const int& value) const { return slider_text(fmt_, value, true); }

float Range::height(float width) const { (void)width; return ui::slider_height(opts_); }
Box Range::attachment_line(const Ctx& c) const { return slider_label_line(c.row, format(setting().value())); }
bool Range::draw(Ctx& c, ImVec2& value) {
    next_control_is_row(c);
    return ui::range(label(), &value, min_, max_, fmt_.c_str(), opts_);
}
void Range::strings(Strings& s) { stop_strings(s, opts_, stop_src_); }
void Range::clamp(ImVec2& value) const {
    float lo = std::min(min_, max_), hi = std::max(min_, max_);
    value.x = std::clamp(value.x, lo, hi);
    value.y = std::clamp(value.y, lo, hi);
    value.x = on_step(value.x, min_, opts_.step);
    value.y = on_step(value.y, min_, opts_.step);
    if (value.x > value.y) std::swap(value.x, value.y);
}
std::string Range::format(const ImVec2& value) const { return slider_text(fmt_, value.x, false) + " - " + slider_text(fmt_, value.y, false); }

} // namespace component
} // namespace ts
