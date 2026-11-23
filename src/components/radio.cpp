// component::Radio: a column of radio buttons under the label.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>

namespace ts {
namespace component {
using namespace style::literals;

// the label line (when there is a label) and one 28 design px line per option
static float radio_label_h(const char* label) { return *label ? 24_dp : 0.f; }

float Radio::height(float width) const {
    (void)width;
    return radio_label_h(label()) + (float)shown_.size() * 28_dp;
}

bool Radio::draw(Ctx& c, int& value) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    Box rest = c.row;
    bool changed = false;
    float lh = radio_label_h(label());
    if (lh > 0.f) {
        Box line = rest.take_top(lh);
        bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(line.min, ImVec2(line.max.x, line.min.y + 20_dp));
        draw_label(c, line.min, 20_dp, hov ? 1.f : 0.f, line.w());
        tooltip(hov);
    }
    const float h = 28_dp, d = 16_dp;
    for (size_t i = 0; i < shown_.size(); i++) {
        Box opt = rest.take_top(h);
        ImGui::PushID((int)i);
        ImGui::SetCursorScreenPos(opt.min);
        if (ImGui::InvisibleButton("##opt", opt.size()) && value != (int)i) { value = (int)i; changed = true; }
        bool hov = ImGui::IsItemHovered(), held = ImGui::IsItemActive();
        float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
        float on = animation::anim(ImGui::GetID("on"), value == (int)i ? 1.f : 0.f, 16.f);
        float pr = animation::anim(ImGui::GetID("pr"), held ? 1.f : 0.f, 24.f);
        ImGui::PopID();

        Box dot = opt.left(d, d);
        ImVec2 ctr = dot.center();
        float r = d * 0.5f;
        dl->AddCircleFilled(ctr, r, style::col(style::mix(t.raised, t.hover, hv * 0.6f)));
        dl->AddCircle(ctr, r - 0.5f, style::col(style::mix(style::mix(t.border, t.faint, hv * 0.6f), t.accent, on)), 0, 1_dp + on * 0.5_dp);
        if (on > 0.01f) dl->AddCircleFilled(ctr, (r - 4.5_dp) * on * (1.f - 0.15f * pr), style::col(t.accent, on));
        Box text = opt;
        text.take_left(d + 10_dp);
        draw::text_in(text, shown_[i].c_str(), {.color = style::mix(style::mix(t.muted, t.text, 0.55f + 0.45f * hv), t.text, on), .size = style::TextSize::Control, .dl = dl});
    }
    return changed;
}

void Radio::clamp(int& value) const {
    if (!source_.empty()) value = std::max(0, std::min(value, (int)source_.size() - 1));
}
std::string Radio::format(const int& value) const { return value >= 0 && value < (int)shown_.size() ? shown_[(size_t)value] : "-"; }
std::string Radio::search_text() const {
    std::string r;
    for (auto& n : shown_) r += (r.empty() ? "" : " ") + n;
    return r;
}

} // namespace component
} // namespace ts
