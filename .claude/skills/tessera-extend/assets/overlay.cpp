// overlay::Example: <one line: what it shows>.
// Template: copy to src/overlays/<name>.cpp, rename Example, and declare the class (with doc
// comments) in include/tessera/overlay.h. Public headers only.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <cstdio>

namespace ts {
namespace overlay {
using namespace style::literals;   // 30_dp

// In overlay.h:
//   class Example : public Overlay {
//   public:
//       Opts defaults() const override { return {.anchor = Anchor::Top, .offset = {0, 20}}; }   // clear of the built-ins
//       ImVec2 draw(Ctx& c) override;
//       void settings(shell::Group& g) override;                      // its own rows under its toggle
//       void strings(component::Strings& s) override { s.text("unit", unit_src_, unit_); }
//       bool live() const override { return true; }                   // live data keeps frames coming
//       void set_value(float v) { value_ = v; }                       // fed by the app
//   private:
//       float value_ = 0.f;                                           // what it shows
//       Var<bool> compact_;                                           // its own option
//       std::string unit_src_ = "ms", unit_ = "ms";                   // as written / translated
//   };

void Example::settings(shell::Group& g) {
    // ids are paths under settings.overlays.; shown under its toggle while it's on
    compact_ = g.toggle("example_compact", "Compact", false).tooltip("Hides the title.");
}

ImVec2 Example::draw(Ctx& c) {
    // The fade is already applied: draw at full strength with ts::draw / style::col.
    const style::Colors& t = style::colors();
    bool compact = compact_.valid() && compact_.value();
    ImVec2 size(style::dp(compact ? 96.f : 160.f), style::dp(40.f));
    Box box = Box::at(c.pos, size);
    draw::card(box, 1.f, -1.f, c.dl);
    Box row = box.inset(14_dp, 0.f);
    if (!compact) draw::text_in(row.take_left(row.w() * 0.5f, 8_dp), label(), {.color = t.muted, .size = style::TextSize::Small, .dl = c.dl});
    char text[32];
    snprintf(text, sizeof text, "%.0f %s", value_, unit_.c_str());
    draw::text_in(row, text, {.color = t.text, .weight = style::Weight::Bold, .align = draw::Align::Right, .dl = c.dl});
    return size;   // the exact size used: hit-testing, dragging and anchoring use it
}

} // namespace overlay
} // namespace ts

// Registration (app code, or a short form in src/overlays/overlay.cpp):
//   auto& ex = ts::overlay::add<ts::overlay::Example>("example", "Example");
//   ex.set_value(42.f);
//   ts::overlay::find<ts::overlay::Example>("example");   // typed lookup
