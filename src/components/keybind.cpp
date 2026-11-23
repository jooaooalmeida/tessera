// component::KeybindRow: a key chip; click to capture, right-click for hold / toggle / always.
#include "internal.h"

namespace ts {
namespace component {

bool KeybindRow::draw(Ctx& c, Keybind& value) {
    Setting* s = row()->s;   // the capture is keyed by the setting, so Var::active() can tell it's capturing
    if (!key_row_core(item_row(*row()), &value, s, c.row.w())) return false;
    s->latch = false;        // a new key starts untoggled
    return true;
}

} // namespace component
} // namespace ts
