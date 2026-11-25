// component::GradientEditor and component::FilePath: a colour gradient, and a path with a browse button.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {

bool GradientEditor::draw(Ctx& c, Gradient& value) {
    next_control_is_row(c);
    return ui::gradient(label(), &value);
}

std::string GradientEditor::format(const Gradient& value) const { return std::to_string(value.stops.size()) + " stops"; }

bool FilePath::draw(Ctx& c, std::string& value) {
    next_control_is_row(c);
    return ui::file_field(label(), &value, opts_);
}

} // namespace component
} // namespace ts
