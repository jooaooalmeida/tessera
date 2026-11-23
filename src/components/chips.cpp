// component::Chips: pills that each turn an option on or off, wrapping under the label.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

// Places the chips left to right in a box `width` pixels wide starting at origin, wrapping when a
// chip doesn't fit; fills `out` (when given) and returns the height they take.
static float chips_layout(const std::vector<std::string>& names, ImVec2 origin, float width, std::vector<Box>* out) {
    const float h = 28_dp, gap = 6_dp, check = 14_dp;
    float x = 0.f, y = 0.f;
    for (auto& n : names) {
        // room for the tick that appears when the chip is on, so turning one on never reflows the rows
        float w = std::min(width, std::round(draw::text_size(n.c_str(), {.size = style::TextSize::Control}).x + 24_dp + check));
        if (x > 0.f && x + w > width) { x = 0.f; y += h + gap; }
        if (out) out->push_back(Box::at(ImVec2(origin.x + x, origin.y + y), ImVec2(w, h)));
        x += w + gap;
    }
    return names.empty() ? 0.f : y + h;
}

static float chips_label_h(const char* label) { return *label ? 24_dp : 0.f; }

float Chips::height(float width) const {
    return chips_label_h(label()) + chips_layout(shown_, ImVec2(0, 0), width, nullptr) + 2_dp;
}

bool Chips::draw(Ctx& c, uint64_t& value) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    Box rest = c.row;
    float lh = chips_label_h(label());
    if (lh > 0.f) {
        Box line = rest.take_top(lh);
        bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(line.min, ImVec2(line.max.x, line.min.y + 20_dp));
        draw_label(c, line.min, 20_dp, hov ? 1.f : 0.f, line.w());
        tooltip(hov);
    }
    std::vector<Box> boxes;
    chips_layout(shown_, rest.min, rest.w(), &boxes);
    bool changed = false;
    const float check = 14_dp;
    for (size_t i = 0; i < boxes.size() && i < 64; i++) {
        const Box& b = boxes[i];
        bool sel = (value >> i) & 1ull;
        ImGui::PushID((int)i);
        ImGui::SetCursorScreenPos(b.min);
        if (ImGui::InvisibleButton("##chip", b.size())) { value ^= 1ull << i; changed = true; sel = !sel; }
        bool hov = ImGui::IsItemHovered();
        float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
        float on = animation::anim(ImGui::GetID("on"), sel ? 1.f : 0.f, 16.f);
        ImGui::PopID();

        float r = b.h() * 0.5f;
        dl->AddRectFilled(b.min, b.max, style::col(style::mix(style::mix(t.raised, t.hover, hv * 0.7f), t.accent, on * 0.16f)), r);
        draw::stroke(b, style::mix(style::mix(t.border, t.faint, hv * 0.5f), t.accent, on), r, 1.f, 1.f, dl);
        // the tick slides in from the left and the text follows it, centred in what's left
        Box in = b.inset(12_dp, 0.f);
        float tick_w = check * on;
        Box tick = in.take_left(tick_w);
        if (on > 0.01f) draw::check_mark(ImVec2(tick.min.x, b.center().y - check * 0.5f), check, on, t.accent_text, 1.75f, dl);
        draw::text_in(in, shown_[i].c_str(), {.color = style::mix(style::mix(t.muted, t.text, hv), t.accent_text, on), .size = style::TextSize::Control,
                                              .align = draw::Align::Center, .dl = dl});
    }
    return changed;
}

void Chips::clamp(uint64_t& value) const {
    if (source_.size() < 64) value &= (1ull << source_.size()) - 1ull;
}
std::string Chips::format(const uint64_t& value) const {
    std::string r;
    for (size_t i = 0; i < shown_.size() && i < 64; i++) if (value & (1ull << i)) r += (r.empty() ? "" : ", ") + shown_[i];
    return r.empty() ? i18n::builtin("ui.none") : r;
}
std::string Chips::search_text() const {
    std::string r;
    for (auto& n : shown_) r += (r.empty() ? "" : " ") + n;
    return r;
}

} // namespace component
} // namespace ts
