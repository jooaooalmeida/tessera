// component::Input: a text field.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {

bool Input::draw(Ctx& c, std::string& value) {
    next_control_is_row(c);
    return ui::input(label(), &value, hint_.c_str());
}

} // namespace component
} // namespace ts
