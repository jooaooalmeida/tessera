// Tessera host integration: needs_frame, wants_mouse / wants_keyboard, key names.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Host integration
// ---------------------------------------------------------------------------------------------
bool shell::needs_frame() {
    Context& c = ctx();
    if (c.first_frame || c.busy_frame >= c.render_frame) return true;   // something moved in the last frame
    if (!c.toasts.empty() || c.capture_id || c.flash_t > 0.f) return true;
    if (ImGui::GetIO().WantTextInput) return true;                      // the text cursor blinks
    if (c.time - c.last_change < 0.6) return true;                       // per-machine values save after a short pause
    if (c.open_t > 0.f) {                                                // animated colours in the menu (rainbow, pulse)
        for (Setting& s : c.settings)
            if (s.fx && color_fx(&s).mode != 0 && color_fx(&s).mode != 3) return true;
    }
    return false;
}
bool input::wants_mouse() {
    Context& c = ctx();
    if (ImGui::GetIO().WantCaptureMouse || c.toast_hovered || c.overlay_hovered || c.dragging) return true;
    for (auto& kv : c.popups) if (kv.second.open) return true;   // a click outside an open popover only closes it
    return false;
}
std::string input::key_name(const Keybind& k) {
    char b[64];
    key_label(k, b, sizeof b);
    return b;
}
bool input::wants_keyboard() { return ImGui::GetIO().WantTextInput || ctx().capture_id != nullptr; }

} // namespace ts
