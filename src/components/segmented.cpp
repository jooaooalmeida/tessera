// component::Segmented: options in a pill with a sliding highlight.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

// beside the label when both fit, else under it (as ui::segmented decides)
float Segmented::height(float width) const {
    float mw = 0.f;
    for (auto& o : shown_) mw = std::max(mw, draw::text_size(o.c_str(), {.size = style::TextSize::Control}).x);
    float need = std::round((mw + 22_dp) * (float)shown_.size() + 6_dp);
    const char* l = label();
    bool labelled = *l != 0;
    float lw = draw::text_size(labelled ? l : "").x + (*tooltip_text() ? 18_dp : 0.f) + 16_dp;
    bool beside = !labelled || lw + need <= width;
    return beside ? 32_dp : 20_dp + 4_dp + 32_dp;
}
bool Segmented::draw(Ctx& c, int& value) {
    next_control_is_row(c);
    return ui::segmented(label(), &value, shown_);
}
void Segmented::clamp(int& value) const {
    if (!source_.empty()) value = std::max(0, std::min(value, (int)source_.size() - 1));
}
std::string Segmented::format(const int& value) const { return value >= 0 && value < (int)shown_.size() ? shown_[(size_t)value] : "-"; }
std::string Segmented::search_text() const {
    std::string r;
    for (auto& n : shown_) r += (r.empty() ? "" : " ") + n;
    return r;
}

} // namespace component
} // namespace ts
