// component::Toggle and Checkbox: a switch (or box) row; clicking anywhere on the row flips it.
#include "internal.h"

namespace ts {
namespace component {

float Toggle::height(float width) const {
    (void)width;
    return style::metrics().row;
}

bool Toggle::draw(Ctx& c, bool& value) {
    // The attached colour swatch is still the row's (phase 4 makes it a general attachment).
    Row& it = *row();
    ImVec2 p = c.row.min;
    float w = c.row.w();
    float reserved = 0.f;
    if (it.color) {   // the swatch first: it takes its own clicks
        float sw_w = checkbox_ ? 0.f : 36_dp;
        float ax = p.x + w - sw_w - (sw_w > 0.f ? 10_dp : 0.f) - 24_dp;
        color_button(it, it.color, it.color_state, ImVec2(ax, p.y + 6_dp), ImVec2(24_dp, 18_dp), it.color_alpha);
        reserved = 30_dp;
        ImGui::SetCursorScreenPos(p);
    }
    return toggle_core(item_row(it), &value, w, checkbox_, reserved);
}

} // namespace component
} // namespace ts
