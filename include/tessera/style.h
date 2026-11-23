#pragma once
// ts::style: the theme's colours, design tokens and fades.
#include "core.h"

namespace ts {

// Theme colours and metrics.
namespace style {
struct Colors {
    ImVec4 bg, sidebar, surface, raised, hover, border;   // neutrals, darkest to lightest (border is translucent)
    ImVec4 text, muted, faint;                            // text levels
    ImVec4 accent, accent_text, on_accent;                // accent, accent readable as text, ink drawn on the accent
    ImVec4 shadow, danger, warning, success, info;
};
// The current theme: light / dark, the user's palette, accent and High contrast. Animated while it
// transitions, so read it every frame instead of keeping a copy.
const Colors& colors();
// The accent as it looks right now: users can animate it (rainbow, pulse, gradient); `along` picks
// a point on a gradient (0..1).
ImVec4 accent(float along = 0.f);
bool dark();
// Colour for an ImDrawList call, with the current fade and disabled dimming applied. ts::draw does
// this for you.
ImU32 col(const ImVec4& c, float alpha = 1.f);
// A panel's base colour (card fill, shadow): follows push_panel_fade's base stage.
ImU32 panel_col(const ImVec4& c, float alpha = 1.f);
// Fade what follows (multiplies ImGui's style alpha too, so ImGui widgets fade with it).
void push_fade(float f);
// Fade a panel: its base fades over the first half, everything on it over the second, so a
// translucent stack of layers never comes apart. Draw the base with panel_col().
void push_panel_fade(float f);
void pop_fade();

// Design pixels (100% scale) to logical pixels: follows the user's Interface scale.
float dp(float v);
enum class TextSize { Body, Control, Small, Hint, Tiny, Title };   // labels, button / field text, paragraphs, hints, chips, headline numbers
float text_size(TextSize s = TextSize::Body);                       // in pixels
enum class Weight { Regular, Bold };                                // see font::get()
enum class Shape { Small, Control, Card, Window };                 // chips, fields and buttons, cards and popovers, the menu
float rounding(Shape s = Shape::Control);                           // in pixels
// The menu's row metrics, in pixels: switch rows, field rows (combos, inputs), slider rows,
// buttons, the gap between rows and a card's padding.
struct Metrics { float row, field, slider, button, gap, pad; };
Metrics metrics();
} // namespace style

} // namespace ts
