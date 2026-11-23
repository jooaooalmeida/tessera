// Tessera components: what every component gets from its row (component::Base).
#include "internal.h"

#include <algorithm>

namespace ts {

bool detail::Rescan::due(int files_epoch) {
    int f = ImGui::GetFrameCount();
    bool d = epoch != files_epoch || frame < f - 1;
    epoch = files_epoch;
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

void Base::draw_label(const Ctx& c, ImVec2 pos, float height, float hover, float max_width) const {
    if (row_) row_label(c.dl, item_row(*row_), pos, height, hover, max_width);
}

void Base::tooltip(bool hovered) const {
    if (row_) tip(hovered, row_, row_->tooltip.c_str());
}

} // namespace component
} // namespace ts
