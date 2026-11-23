// Tessera internals: the theme and fades. Not part of the public API.
#pragma once

namespace ts {

// ---------------------------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------------------------
// The palette is the public style::Colors (one type, so style::colors() is the theme itself).
using Theme = style::Colors;
// The user-editable neutrals of one mode (dark or light).
enum { PAL_Bg, PAL_Sidebar, PAL_Surface, PAL_Raised, PAL_Hover, PAL_Border, PAL_Text, PAL_Muted, PAL_Faint, PAL_Count };
struct Palette { ImVec4 c[PAL_Count]; };
Palette palette_default(bool dark);
Theme make_theme(const Palette& p, bool dark, ImVec4 accent, bool high_contrast);
Theme lerp(const Theme& a, const Theme& b, float t);

// Fades go through push_fade(): it multiplies the style alpha (so ImGui's own widgets fade too) and
// records the fade, so col() can tell it apart from BeginDisabled's dimming.
//
// A panel (the menu, a popup, a card overlay, a toast, a tooltip) fades in two stages with
// push_panel_fade(): its base (background, sidebar, card fill, shadow, drawn with panel_col) fades
// on its own over the first half, and everything on it fades over the second half, while the base
// is solid. Fading every layer at once can't look uniform with ordinary blending: each layer drawn
// translucently over the ones below ends up more opaque than the last (window 30%, card on it 51%,
// control on that 66%), so the parts of a panel come apart. Pop either kind with pop_fade().
void push_fade(float f);
void push_panel_fade(float f);
void pop_fade();
// a panel's base colour: follows the panel's base fade instead of its content fade
ImU32 panel_col(const ImVec4& c, float a = 1.f);
// The alpha factor colour c gets from the current style alpha. During a fade, colours that stand
// out from the background (white text on a dark card) fade faster than colours close to it (the
// card itself): with plain alpha the text would linger after its card has visually gone, so a
// fading panel would come apart instead of fading as one piece.
float style_alpha_for(const ImVec4& c);
// ImGui draws its own text (input fields) with plain alpha: this pushes Text and TextDisabled
// adjusted to fade like col() does. Pop with ImGui::PopStyleColor(2).
void push_text_colors(ImVec4 text, ImVec4 hint);
// Every colour goes through col(): it applies the current style alpha (fades, BeginDisabled).
inline ImU32 col(const ImVec4& c, float a = 1.f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a * style_alpha_for(c))); }
inline ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }
inline ImVec4 with_alpha(ImVec4 c, float a) { c.w = a; return c; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clampf(v, 0.f, 1.f); }
inline float ease_out(float t) { t = saturate(t); return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }

} // namespace ts
