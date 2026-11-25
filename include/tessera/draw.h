#pragma once
// ts::draw: text, icons, cards, fields and other shapes in Tessera's style.
#include "image.h"
#include "style.h"

namespace ts {

// Drawing helpers. Each draws into the current ImGui window's draw list unless one is given, and
// applies the current fade to the colours it's given.
namespace draw {
enum class Align { Left, Center, Right };
// What text_in() does with text too long for its box.
enum class Overflow {
    Ellipsis,   // shortened with "..." at the end (the default)
    Clip,       // cut at the box's edge
};
struct TextOpts {
    ImVec4 color = ImVec4(0, 0, 0, -1);   // alpha < 0: the theme's text colour
    float alpha = 1.f;
    style::TextSize size = style::TextSize::Body;
    float px = 0.f;                       // explicit size in pixels (overrides size)
    style::Weight weight = style::Weight::Regular;
    Align align = Align::Left;
    ImDrawList* dl = nullptr;
    Overflow overflow = Overflow::Ellipsis;   // text_in(): too long for the box
    int max_lines = 0;                    // wrapped text() / text_size(): at most this many lines, the last
                                          // ending in "..." (0: no limit)
};
// Text centred vertically on its cap height (the optical centre), aligned horizontally; too long for
// the box, it follows o.overflow.
void text_in(const Box& b, const char* s, const TextOpts& o = {});
// Text with its top-left at p (wrapped at `wrap` pixels when > 0), snapped to physical pixels.
void text(ImVec2 p, const char* s, const TextOpts& o = {}, float wrap = 0.f);
ImVec2 text_size(const char* s, const TextOpts& o = {}, float wrap = 0.f);
// s shortened with "..." so it fits max_w pixels in o's font and size (unchanged when it fits).
std::string fit(const char* s, float max_w, const TextOpts& o = {});
// Rich text: text with a little markup, at p (wrapped at `wrap` pixels when > 0), in o's size and colour.
//   **bold**   `code`   [accent]coloured[/]   :icon-name:   \ escapes the next character
// Colours: [accent] [muted] [faint] [danger] [warning] [success] [info] or [#RRGGBB], closed by [/]
// (they nest). Icons are Lucide names (":crosshair:"); unknown tags and names stay as written.
// Tooltips and alert bodies use it, so their text can carry markup too.
void rich(ImVec2 p, const char* markup, const TextOpts& o = {}, float wrap = 0.f);
ImVec2 rich_size(const char* markup, const TextOpts& o = {}, float wrap = 0.f);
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
// A loading spinner: an arc that turns and breathes. radius in pixels, thickness in design pixels;
// color alpha < 0: the accent. Keeps shell::needs_frame() true.
void spinner(ImVec2 center, float radius, ImVec4 color = ImVec4(0, 0, 0, -1), float thickness = 2.f, ImDrawList* dl = nullptr);
// A placeholder for content that is still loading: a soft shape with a light sweeping across it.
// rounding < 0: style::rounding(Shape::Small). Keeps shell::needs_frame() true.
void skeleton(const Box& b, float rounding = -1.f, ImDrawList* dl = nullptr);
// In a right-to-left layout, what's drawn between these moves to its mirrored place as one block
// instead of being flipped: a chart, a picture, a text field, a run of text drawn piece by piece.
// box: the block's extent (nullptr: what it drew); with a box, the mouse maps onto the block while it
// draws, so controls in it (an ImGui text field) are hit where they're seen. Text and icons drawn with
// ts::draw already move as blocks. No effect in a left-to-right layout.
void begin_rigid(ImDrawList* dl = nullptr, const Box* box = nullptr);
void end_rigid();
// How a picture fills its box.
enum class Fit {
    Cover,     // fills the box, cropping what spills over (the default: avatars, thumbnails)
    Contain,   // the whole picture, centred, with empty bands where the shapes differ
    Stretch,   // fills the box, distorted when the shapes differ
};
struct ImageOpts {
    float rounding = 0.f;                // pixels; < 0: style::rounding(Shape::Small); half the box: a circle
    ImVec4 tint = ImVec4(1, 1, 1, 1);    // multiplies the picture (alpha fades it)
    Fit fit = Fit::Cover;
    bool placeholder = true;             // a skeleton while it loads, a faint icon when it failed
    ImDrawList* dl = nullptr;
};
// A picture in a box (image::Image); animated GIFs play.
void image(const Box& b, const image::Image& img, const ImageOpts& o = {});
// A hairline across b, centred vertically; with a label, the line breaks around the label in the
// middle (or at the left with label_left).
void divider(const Box& b, const char* label = nullptr, bool label_left = false, ImDrawList* dl = nullptr);
} // namespace draw

} // namespace ts
