// Tessera's side of component::Base: what every component gets from its row.
#include "internal.h"

#include <algorithm>

namespace ts {

bool detail::Rescan::due() {
    int f = ImGui::GetFrameCount();
    int files = ctx().files_epoch;
    bool d = epoch != files || frame < f - 1;
    epoch = files;
    frame = f;
    return d;
}

namespace component {

float Base::height(float width) const {
    (void)width;
    return style::metrics().field;
}

float Base::control_width(float width) const { return std::min(std::max(width * 0.52f, 120_dp), 220_dp); }

const char* Base::label() const { return row_ ? row_->label.c_str() : ""; }
const char* Base::tooltip_text() const { return row_ ? row_->tooltip.c_str() : ""; }
const char* Base::badge_text() const { return row_ ? row_->badge.c_str() : ""; }

void Base::draw_label(const Ctx& c, ImVec2 pos, float height, float hover, float max_width) const {
    if (row_) row_label(c.dl, item_row(*row_), pos, height, hover, max_width);
}

void Base::tooltip(bool hovered) const {
    if (row_) tip(hovered, row_, row_->tooltip.c_str());
}

void Base::next_control_is_row(const Ctx& c) const {
    ctx().next_row = row_;
    ctx().next_row_width = c.row.w();
}

float Base::draw_attachments(const Ctx& c, float right) const {
    if (!row_ || !row_->color) return 0.f;
    Row& it = *row_;   // the swatch takes its own clicks; the right-click menu acts on it when it's under the mouse
    color_button(&it, it.color, it.color_state, ImVec2(right - 24_dp, c.row.min.y + 6_dp), ImVec2(24_dp, 18_dp), it.color_alpha);
    return 30_dp;
}

} // namespace component
} // namespace ts
