#pragma once
// ts::style: the theme's colours, design tokens and fades.
#include "core.h"

namespace ts {

namespace detail {
extern float g_dp;      // logical pixels per design pixel (style::dp)
extern float g_round;   // logical pixels per design pixel of a corner radius (style::radius)
extern float g_dense;   // row height factor of the theme's density (style::metrics)
} // namespace detail

// Theme colours and metrics.
namespace style {
// The theme's colours.
struct Colors {
    ImVec4 bg, sidebar, surface, raised, hover, border;   // neutrals, darkest to lightest (border is translucent)
    ImVec4 text, muted, faint;                            // text levels
    ImVec4 accent, accent_text, on_accent;                // accent, accent readable as text, ink drawn on the accent
    ImVec4 shadow, danger, warning, success, info;        // shadows, and status colours (destructive, caution, done, neutral)
    // The outline High contrast gives every filled shape (tracks, pills, swatches, buttons): a strong
    // border colour while High contrast is on, transparent otherwise. draw::fill() and draw::field()
    // apply it for you, so a component drawn with them follows the setting without checking it.
    ImVec4 edge;
    ImVec4 selection;   // behind selected things: a picked list row, selected text, a search match
    ImVec4 focus;       // the ring around the control that has keyboard / gamepad focus
    ImVec4 scrim;       // what dims the screen behind a modal
};
// The current theme: light / dark, the user's palette, accent and High contrast. Animated while it
// transitions, so read it every frame instead of keeping a copy.
const Colors& colors();
// The accent as it looks right now: users can animate it (rainbow, pulse, gradient); `along` picks
// a point on a gradient (0..1).
ImVec4 accent(float along = 0.f);
bool dark();
// The menu is being drawn in a right-to-left layout (an RTL language): Tessera mirrors it, so code
// drawing a direction (an arrow, a progress that fills one way) can check this. Text, icons and
// draw::begin_rigid() blocks are moved, not flipped.
bool mirrored();
// The user's High contrast setting (Settings > Interface). Drawing with the theme's tokens and
// draw::fill() already follows it; check this only for something the tokens can't express.
bool high_contrast();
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
// ImGui draws its own text (text fields): push Text and TextDisabled so they fade like col() does.
// Pop with ImGui::PopStyleColor(2).
void push_text_colors(ImVec4 text, ImVec4 hint);

// Design pixels (100% scale) to logical pixels: follows the user's Interface scale.
float dp(float v);
// A corner radius in design pixels to logical pixels: follows the Interface scale and the theme's
// roundness (0 = square corners, 1 = Tessera's own, up to 2).
float radius(float v);
// The same as literals: 30_dp == dp(30), 8_rd == radius(8). Bring them in with
// `using namespace ts::style::literals;`.
namespace literals {
inline float operator""_dp(long double v) { return (float)v * detail::g_dp; }
inline float operator""_dp(unsigned long long v) { return (float)v * detail::g_dp; }
inline float operator""_rd(long double v) { return (float)v * detail::g_round; }
inline float operator""_rd(unsigned long long v) { return (float)v * detail::g_round; }
} // namespace literals
// The contrast ratio of a foreground colour over a background (WCAG 2: 1 to 21; text wants 4.5,
// large text and shapes 3). A translucent foreground is blended over the background first.
float contrast(ImVec4 fg, ImVec4 bg);
// Colour arithmetic for blending theme colours (hover / active states, fades of your own).
inline ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }
inline ImVec4 with_alpha(ImVec4 c, float a) { c.w = a; return c; }   // c with alpha a
enum class TextSize { Body, Control, Small, Hint, Tiny, Title };   // labels, button / field text, paragraphs, hints, chips, headline numbers
float text_size(TextSize s = TextSize::Body);                       // in pixels
enum class Weight { Regular, Bold };                                // see font::get()
enum class Shape { Small, Control, Card, Window };                 // chips, fields and buttons, cards and popovers, the menu
float rounding(Shape s = Shape::Control);                           // in pixels, with the theme's roundness
// How tightly rows are packed: part of the theme (Settings > Theme > Shape), saved in theme files.
enum class Density { Compact, Normal, Comfortable };
Density density();
float roundness();                                                  // the theme's corner roundness, 0..2 (1 = default)
// The menu's row metrics, in pixels: switch rows, field rows (combos, inputs), slider rows,
// buttons, the gap between rows and a card's padding. They follow the theme's density.
struct Metrics { float row, field, slider, button, gap, pad; };
Metrics metrics();
} // namespace style

} // namespace ts
