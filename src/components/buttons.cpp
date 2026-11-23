// component::Buttons: several equally wide buttons sharing a row.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

Buttons::Buttons(std::vector<ButtonItem> items) : items_(std::move(items)) {
    for (auto& b : items_) source_.push_back(b.label);
    shown_ = source_;
}

float Buttons::height(float width) const {
    (void)width;
    return style::metrics().button;
}

void Buttons::draw(Ctx& c) {
    const size_t n = items_.size();
    if (n == 0) return;
    const float gap = 8_dp;
    // an armed confirm button waits 3 s for its second click
    if (armed_ >= 0 && animation::time() - armed_at_ > 3.0) armed_ = -1;
    Box rest = c.row;
    float w = std::floor((rest.w() - gap * (float)(n - 1)) / (float)n);
    bool any_hovered = false;
    for (size_t i = 0; i < n; i++) {
        const ButtonItem& b = items_[i];
        Box cell = i + 1 == n ? rest : rest.take_left(w, gap);
        bool armed = armed_ == (int)i;
        std::string id = std::string(armed ? i18n::builtin("ui.confirm_delete") : shown_[i].c_str()) + "###b" + std::to_string(i);   // ### : the id stays while the text changes (it animates)
        ImGui::SetCursorScreenPos(cell.min);
        bool clicked = ui::button(id.c_str(), {.icon = armed ? TS_ICON_TRIANGLE_ALERT : b.icon, .primary = b.primary && !armed, .danger = b.danger || armed,
                                               .size_px = ImVec2(cell.w(), cell.h())});
        bool hov = ImGui::IsItemHovered();
        any_hovered |= hov;
        if (clicked) {
            if (b.confirm && !armed) { armed_ = (int)i; armed_at_ = animation::time(); }
            else { armed_ = -1; if (b.on_click) b.on_click(); }
        }
        if (hov) tooltip(true);
    }
    // a click anywhere else disarms
    if (armed_ >= 0 && !any_hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) armed_ = -1;
    if (armed_ >= 0) animation::moving();   // the timeout needs frames
}

std::string Buttons::search_text() const {
    std::string r;
    for (auto& n : shown_) r += (r.empty() ? "" : " ") + n;
    return r;
}

} // namespace component
} // namespace ts
