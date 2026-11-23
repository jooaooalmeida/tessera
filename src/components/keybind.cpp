// component::KeybindRow: a key chip; click to capture, right-click for hold / toggle / always.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace component {

bool KeybindRow::draw(Ctx& c, Keybind& value) {
    (void)value;   // the chip is the setting's own: Var::active() knows while it captures
    next_control_is_row(c);
    ui::keybind(label(), setting());   // changes the setting itself
    return false;
}

} // namespace component
} // namespace ts
