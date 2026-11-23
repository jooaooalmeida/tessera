// component::Select: an always-visible list of options.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>

namespace ts {
namespace component {
using namespace style::literals;

float Select::height(float width) const {
    (void)width;
    return 24_dp + std::min((int)shown_.size(), rows_) * 30_dp + 8_dp;
}

bool Select::draw(Ctx& c, int& v) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.row.min;
    float w = c.row.w();
    draw_label(c, p, 20_dp, 0.f, w);
    int rows = std::min((int)shown_.size(), rows_);
    const float step = 30_dp, rh = 28_dp;
    ImVec2 la(p.x, p.y + 24_dp), lb(p.x + w, la.y + rows * step + 8_dp);
    dl->AddRectFilled(la, lb, style::col(t.raised), 8_dp);
    dl->AddRect(la, lb, style::col(t.border), 8_dp);
    ImGui::SetCursorScreenPos(la + ImVec2(4_dp, 4_dp));
    bool scroll = (int)shown_.size() > rows;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2_dp));
    ImGui::BeginChild("##sel", ImVec2(w - 8_dp, rows * step), 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    bool changed = false;
    float rw = w - 8_dp - (scroll ? 10_dp : 0.f);
    for (size_t i = 0; i < shown_.size(); i++) {
        ImGui::PushID((int)i);
        ImVec2 ra = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##r", ImVec2(rw, rh))) { v = (int)i; changed = true; }
        float rhv = animation::anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
        float rs = animation::anim(ImGui::GetID("s"), v == (int)i ? 1.f : 0.f, 18.f);
        if (rs > 0.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, rh), style::col(t.accent, 0.14f * rs), 6_dp);
        if (rhv > 0.f && rs < 1.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, rh), style::col(t.hover, rhv * 0.6f * (1.f - rs)), 6_dp);
        if (rs > 0.f) cdl->AddRectFilled(ra + ImVec2(0, 8_dp), ra + ImVec2(3_dp, 20_dp), style::col(t.accent, rs), 2_dp);
        draw::text_in(Box(ra + ImVec2(12_dp, 0.f), ra + ImVec2(rw - 8_dp, rh)), shown_[i].c_str(),
                      {.color = style::mix(style::mix(t.muted, t.text, 0.6f + 0.4f * rhv), t.accent_text, rs), .size = style::TextSize::Control, .dl = cdl});
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    return changed;
}

void Select::clamp(int& value) const {
    if (!source_.empty()) value = std::max(0, std::min(value, (int)source_.size() - 1));
}
std::string Select::format(const int& value) const { return value >= 0 && value < (int)shown_.size() ? shown_[(size_t)value] : "-"; }
std::string Select::search_text() const {
    std::string r;
    for (auto& n : shown_) r += (r.empty() ? "" : " ") + n;
    return r;
}

} // namespace component
} // namespace ts
