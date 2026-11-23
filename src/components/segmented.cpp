// component::Segmented: options in a pill with a sliding highlight.
#include "internal.h"

#include <algorithm>

namespace ts {
namespace component {

float Segmented::height(float width) const { return segmented_core_height(item_row(*row()), shown_, width); }
bool Segmented::draw(Ctx& c, int& value) { return segmented_core(item_row(*row()), &value, shown_, c.row.w()); }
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
