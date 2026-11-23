// component::Example: <one line: what the row is and does>.
// Template: copy to src/components/<name>.cpp, rename Example, and declare the class (with doc
// comments) in include/tessera/component.h. Public headers only.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <string>

namespace ts {
namespace component {
using namespace style::literals;   // 30_dp

// Helpers are file-local, but every file in src/ shares one translation unit in the single
// header: prefix their names with the component's (example_...).
static std::string example_text(int v) { return std::to_string(v); }

float Example::height(float width) const {
    (void)width;
    return style::metrics().field;   // .row 30 dp (switches), .field 32, .slider 44, .button 34
}

bool Example::draw(Ctx& c, int& value) {
    // Either reuse a ts::ui control (it spans the row and takes the row's label and decorations):
    //     next_control_is_row(c);
    //     return ui::slider(label(), &value, min_, max_);
    // or draw it with the foundation modules, as below. With Layout::Label, Tessera has drawn the
    // label; the control goes in c.control (the cursor starts at its top-left).
    const style::Colors& t = style::colors();
    Box b = c.control;
    bool changed = false;
    ImGui::SetCursorScreenPos(b.min);
    if (ImGui::InvisibleButton("##example", b.size())) { value = std::min(value + 1, max_); changed = true; }
    bool hovered = ImGui::IsItemHovered();
    float hv = animation::anim(ImGui::GetID("h"), hovered ? 1.f : 0.f, 18.f);   // keyed by this row's id scope
    draw::field(b, hv, 0.f, -1.f, c.dl);
    draw::text_in(b.inset(10_dp, 0.f), example_text(value).c_str(), {.color = style::mix(t.muted, t.text, hv), .size = style::TextSize::Control, .dl = c.dl});
    return changed;   // true only in frames where the value changed: undo, on_change and configs follow
}

void Example::clamp(int& value) const { value = std::clamp(value, min_, max_); }   // configs, paste and binds

std::string Example::format(const int& value) const { return example_text(value); }  // the binds editor

} // namespace component
} // namespace ts
