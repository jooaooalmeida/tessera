#pragma once
// ts::draw: text, icons, cards, fields and other shapes in Tessera's style.
#include "style.h"

namespace ts {

// Drawing helpers. Each draws into the current ImGui window's draw list unless one is given, and
// applies the current fade to the colours it's given.
namespace draw {
enum class Align { Left, Center, Right };
struct TextOpts {
    ImVec4 color = ImVec4(0, 0, 0, -1);   // alpha < 0: the theme's text colour
    float alpha = 1.f;
    style::TextSize size = style::TextSize::Body;
    float px = 0.f;                       // explicit size in pixels (overrides size)
    style::Weight weight = style::Weight::Regular;
    Align align = Align::Left;
    ImDrawList* dl = nullptr;
};
// Text centred vertically on its cap height (the optical centre), aligned horizontally, clipped
// to the box only when it doesn't fit.
void text_in(const Box& b, const char* s, const TextOpts& o = {});
// Text with its top-left at p (wrapped at `wrap` pixels when > 0), snapped to physical pixels.
void text(ImVec2 p, const char* s, const TextOpts& o = {}, float wrap = 0.f);
ImVec2 text_size(const char* s, const TextOpts& o = {}, float wrap = 0.f);
// Text starting at x with its baseline at y (pixels): mixed sizes on one line share a baseline.
void text_on_baseline(float x, float baseline, const char* s, const TextOpts& o = {});
float cap_height(style::TextSize s = style::TextSize::Body, style::Weight w = style::Weight::Regular);
// The y of the text's top (pixels) that centres its cap height on center_y, e.g. to place an ImGui
// text field so its text lines up with Tessera's.
float text_top(float center_y, const TextOpts& o = {});
struct IconOpts {
    ImVec4 color = ImVec4(0, 0, 0, -1);   // alpha < 0: the theme's text colour
    float alpha = 1.f;
    float px = 0.f;                       // 0: the body text size
    ImDrawList* dl = nullptr;
};
// An icon (TS_ICON_*) centred on its ink, not its advance box, so every glyph sits dead centre.
void icon_in(const Box& b, const char* icon, const IconOpts& o = {});
void icon_at(ImVec2 center, const char* icon, const IconOpts& o = {});
// A raised card: soft shadow, fill and hairline border. rounding < 0: style::rounding(Shape::Card).
void card(const Box& b, float alpha = 1.f, float rounding = -1.f, ImDrawList* dl = nullptr);
void shadow(const Box& b, float rounding, float alpha = 1.f, float spread = 1.f, ImDrawList* dl = nullptr);
// The frame of a field (combo, input, key chip): hover and active are 0..1.
void field(const Box& b, float hover, float active, float rounding = -1.f, ImDrawList* dl = nullptr);
// A filled rounded rectangle with the theme's edge around it (style::Colors::edge: an outline in
// High contrast, nothing otherwise). Use it for any filled shape a user has to see the bounds of:
// tracks, pills, chips, swatches, buttons. rounding < 0: style::rounding(Shape::Control).
void fill(const Box& b, ImVec4 color, float rounding = -1.f, float alpha = 1.f, ImDrawList* dl = nullptr);
// A small accent pill ("NEW") whose left edge is centred on left_center. Returns its width.
float badge(ImVec2 left_center, const char* text, float alpha = 1.f, ImDrawList* dl = nullptr);
// A true rounded rectangle with a linear gradient from c0 at p0 to c1 at p1.
void gradient_rect(const Box& b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1, ImDrawList* dl = nullptr);
// A checkerboard clipped to a rounded rect (behind translucent colours). cell in pixels.
void checker(const Box& b, float rounding, float cell = 5.f, ImDrawList* dl = nullptr);
// The animated tick of checkboxes: t 0..1 draws it in. size and thickness in pixels / design pixels.
void check_mark(ImVec2 top_left, float size, float t, ImVec4 color, float thickness = 2.f, ImDrawList* dl = nullptr);
// An open line through n points; thickness in pixels.
void polyline(const ImVec2* points, int n, ImVec4 color, float thickness, ImDrawList* dl = nullptr);
// A rounded rectangle's outline; thickness in pixels, alpha multiplies the colour's.
void stroke(const Box& b, ImVec4 color, float rounding, float thickness = 1.f, float alpha = 1.f, ImDrawList* dl = nullptr);
// Scale everything drawn since vertex vtx0 (dl->VtxBuffer.Size before drawing it) about center,
// e.g. a lifted card that comes forward.
void scale_vertices(int vtx0, ImVec2 center, float scale, ImDrawList* dl = nullptr);
// A disc with a name's initials (profiles, spectators): radius in pixels, alpha multiplies both colours.
void initials(ImVec2 center, float radius, const std::string& name, ImVec4 bg, ImVec4 fg, float alpha = 1.f, ImDrawList* dl = nullptr);
// A circular arc from angle a0 to a1 (radians, 0 = right, clockwise on screen).
void arc(ImVec2 center, float r, float a0, float a1, ImVec4 color, float thickness, ImDrawList* dl = nullptr);
} // namespace draw

} // namespace ts
