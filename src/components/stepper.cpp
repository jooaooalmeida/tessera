// component::Stepper: a whole number between - and + buttons.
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

float Stepper::control_width(float width) const { return std::min(width, std::round(116_dp)); }
float Stepper::min_control_width() const { return std::round(116_dp); }

bool Stepper::draw(Ctx& c, int& value) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    const float h = style::metrics().field;
    Box field = c.control.right(c.control.w(), h);
    Box mid = field;
    Box minus = mid.take_left(h), plus = mid.take_right(h);
    int before = value;
    const int step_ = opts_.step > 0.f ? std::max(1, (int)std::lround(opts_.step)) : this->step_;   // Ref::step wins

    // the buttons repeat while held (io.KeyRepeatDelay / KeyRepeatRate)
    ImGui::PushItemFlag(ImGuiItemFlags_ButtonRepeat, true);
    float hv[2], pr[2];
    const Box* btn[2] = {&minus, &plus};
    for (int i = 0; i < 2; i++) {
        ImGui::PushID(i);
        ImGui::SetCursorScreenPos(btn[i]->min);
        bool can = i == 0 ? value > min_ : value < max_;
        if (ImGui::InvisibleButton("##step", btn[i]->size()) && can) value = i == 0 ? std::max(min_, value - step_) : std::min(max_, value + step_);
        hv[i] = animation::anim(ImGui::GetID("h"), ImGui::IsItemHovered() && can ? 1.f : 0.f, 18.f);
        pr[i] = animation::anim(ImGui::GetID("p"), ImGui::IsItemActive() && can ? 1.f : 0.f, 24.f);
        ImGui::PopID();
    }
    ImGui::PopItemFlag();

    // arrow keys step while the row is hovered (Shift: ten steps), like a slider's
    bool row_hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(c.row.min, c.row.max) && !c.disabled;
    if (row_hov && !ImGui::GetIO().WantTextInput) {
        int k = ImGui::GetIO().KeyShift ? 10 : 1;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow)) value = std::min(max_, value + step_ * k);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) value = std::max(min_, value - step_ * k);
    }

    draw::field(field, std::max(hv[0], hv[1]) * 0.5f, 0.f, -1.f, dl);
    for (int i = 0; i < 2; i++) {
        bool can = i == 0 ? value > min_ : value < max_;
        Box b = btn[i]->inset(3_dp, 3_dp);
        if (hv[i] > 0.f) dl->AddRectFilled(b.min, b.max, style::col(t.hover, hv[i] * (0.7f + 0.3f * pr[i])), style::rounding(style::Shape::Small));
        draw::icon_in(b, i == 0 ? TS_ICON_MINUS : TS_ICON_PLUS,
                      {.color = can ? style::mix(t.muted, t.text, hv[i]) : t.faint, .px = style::dp(14), .dl = dl});
    }
    // hairlines between the buttons and the number
    dl->AddLine(ImVec2(minus.max.x, field.min.y + 7_dp), ImVec2(minus.max.x, field.max.y - 7_dp), style::col(t.border));
    dl->AddLine(ImVec2(plus.min.x, field.min.y + 7_dp), ImVec2(plus.min.x, field.max.y - 7_dp), style::col(t.border));
    std::string text = format(value);
    draw::text_in(mid, text.c_str(), {.size = style::TextSize::Control, .weight = style::Weight::Bold, .align = draw::Align::Center, .dl = dl});
    return value != before;
}

void Stepper::clamp(int& value) const { value = std::max(min_, std::min(value, max_)); }
bool Stepper::step(int& value, int dir, bool big) {
    int s = opts_.step >= 1.f ? (int)std::lround(opts_.step) : step_;
    int nv = std::max(min_, std::min(value + s * (big ? 10 : 1) * (dir > 0 ? 1 : -1), max_));
    if (nv == value) return false;
    value = nv;
    return true;
}
std::string Stepper::format(const int& value) const {
    char b[64];
    snprintf(b, sizeof b, fmt_.c_str(), value);
    return b;
}

} // namespace component
} // namespace ts
