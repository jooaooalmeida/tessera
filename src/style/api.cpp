// Tessera public style, animation and draw modules (wrapping the private helpers).
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

static ImDrawList* dl_or(ImDrawList* dl) { return dl ? dl : ImGui::GetWindowDrawList(); }

// ---------------------------------------------------------------------------------------------
// style
// ---------------------------------------------------------------------------------------------
namespace style {
const Colors& colors() { return ctx().theme; }
ImVec4 accent(float along) { return detail::live_color(ctx().accent.setting(), along); }
bool dark() { return raw(ctx().dark); }
bool high_contrast() { Context& c = ctx(); return c.high_contrast.valid() && raw(c.high_contrast); }
ImU32 col(const ImVec4& c, float alpha) { return ts::col(c, alpha); }
ImU32 panel_col(const ImVec4& c, float alpha) { return ts::panel_col(c, alpha); }
void push_fade(float f) { ts::push_fade(f); }
void push_panel_fade(float f) { ts::push_panel_fade(f); }
void pop_fade() { ts::pop_fade(); }
void push_text_colors(ImVec4 text, ImVec4 hint) { ts::push_text_colors(text, hint); }

float dp(float v) { return ts::dp(v); }
float text_size(TextSize s) {
    float fs = ctx().fs;
    switch (s) {
    case TextSize::Body: return fs;
    case TextSize::Control: return fs - 0.5_dp;
    case TextSize::Small: return fs - 1_dp;
    case TextSize::Hint: return fs - 2_dp;
    case TextSize::Tiny: return fs - 2.5_dp;
    case TextSize::Title: return fs + 2_dp;
    }
    return fs;
}
float rounding(Shape s) {
    switch (s) {
    case Shape::Small: return 6_dp;
    case Shape::Control: return 8_dp;
    case Shape::Card: return 10_dp;
    case Shape::Window: return 12_dp;
    }
    return 8_dp;
}
Metrics metrics() { return Metrics{30_dp, 32_dp, 44_dp, 34_dp, 6_dp, 14_dp}; }
} // namespace style

// ---------------------------------------------------------------------------------------------
// motion
// ---------------------------------------------------------------------------------------------
namespace animation {
float anim(ImGuiID id, float target, float speed) { return ts::anim(id, target, speed); }
float anim(const void* key, float target, float speed) { return ts::anim(ImHashData(&key, sizeof key, 0x70A4u), target, speed); }
float anim(const char* str_id, float target, float speed) { return ts::anim(str_id, target, speed); }
float factor(float speed) { return anim_k(speed); }
float ease_toward(float& v, float target, float k, float eps) { return ts::ease_toward(v, target, k, eps); }
void moving() { keep_animating(); }
float snap(ImGuiID id, float value) { return ctx().anims[id] = value; }
float ease_out(float t) { return ts::ease_out(t); }
float distance(float px) { return motion_px(px); }
bool reduced() { return reduced_motion(); }
float dt() { return ctx().dt; }
float speed() { Context& c = ctx(); return c.anim_speed.valid() ? std::max(0.05f, raw(c.anim_speed)) : 1.f; }
float ease_in_out(float t) { t = t < 0.f ? 0.f : t > 1.f ? 1.f : t; return t * t * (3.f - 2.f * t); }
double time() { return ctx().time; }
} // namespace animation

// ---------------------------------------------------------------------------------------------
// draw
// ---------------------------------------------------------------------------------------------
namespace draw {
static ImVec4 text_color(const ImVec4& c) { return c.w < 0.f ? ctx().theme.text : c; }
static ImFont* text_font(const TextOpts& o) { return font::get(o.weight); }
static float text_px(const TextOpts& o) { return o.px > 0.f ? o.px : style::text_size(o.size); }

void text_in(const Box& b, const char* s, const TextOpts& o) {
    ts::text_in(dl_or(o.dl), text_font(o), text_px(o), b, col(text_color(o.color), o.alpha), s, (ts::Align)o.align);
}
void text(ImVec2 p, const char* s, const TextOpts& o, float wrap) {
    ImFont* f = text_font(o);
    float px = text_px(o);
    if (o.align != Align::Left && wrap <= 0.f) {   // aligned about p.x: left edge, centre or right edge
        float w = text_w(f, px, s);
        p.x -= o.align == Align::Center ? w * 0.5f : w;
    }
    add_text(dl_or(o.dl), f, px, p, col(text_color(o.color), o.alpha), s, nullptr, wrap);
}
void text_on_baseline(float x, float baseline, const char* s, const TextOpts& o) {
    ts::text_on_baseline(dl_or(o.dl), text_font(o), text_px(o), x, baseline, col(text_color(o.color), o.alpha), s);
}
void initials(ImVec2 center, float radius, const std::string& name, ImVec4 bg, ImVec4 fg, float alpha, ImDrawList* dl) {
    initials_disc(dl_or(dl), center, radius, name, bg, fg, alpha);
}
ImVec2 text_size(const char* s, const TextOpts& o, float wrap) {
    return text_font(o)->CalcTextSizeA(text_px(o), FLT_MAX, wrap, s);
}
float text_top(float center_y, const TextOpts& o) { return text_top_for(text_font(o), text_px(o), center_y); }
float cap_height(style::TextSize s, style::Weight w) { return ts::cap_height(font::get(w), style::text_size(s)); }

void icon_at(ImVec2 center, const char* icon, const IconOpts& o) {
    icon_centered(dl_or(o.dl), center, o.px > 0.f ? o.px : ctx().fs, col(text_color(o.color), o.alpha), icon);
}
void icon_in(const Box& b, const char* icon, const IconOpts& o) { icon_at(b.center(), icon, o); }

void card(const Box& b, float alpha, float rounding, ImDrawList* dl) { draw_card(dl_or(dl), b.min, b.max, alpha, rounding < 0.f ? 10_dp : rounding); }
void shadow(const Box& b, float rounding, float alpha, float spread, ImDrawList* dl) { draw_shadow(dl_or(dl), b.min, b.max, rounding, alpha, spread); }
void polyline(const ImVec2* points, int n, ImVec4 color, float thickness, ImDrawList* dl) { ts::polyline(dl_or(dl), points, n, col(color), thickness); }
void stroke(const Box& b, ImVec4 color, float rounding, float thickness, float alpha, ImDrawList* dl) { stroke_rect(dl_or(dl), b.min, b.max, col(color, alpha), rounding, thickness); }
void scale_vertices(int vtx0, ImVec2 center, float scale, ImDrawList* dl) { scale_verts(dl_or(dl), vtx0, center, scale, false); }
void fill(const Box& b, ImVec4 color, float rounding, float alpha, ImDrawList* dl) { fill_rect(dl_or(dl), b.min, b.max, col(color, alpha), rounding < 0.f ? 8_dp : rounding, alpha); }
void field(const Box& b, float hover, float active, float rounding, ImDrawList* dl) { field_frame(dl_or(dl), b.min, b.max, hover, active, rounding); }
float badge(ImVec2 lc, const char* text, float alpha, ImDrawList* dl) { return draw_badge(dl_or(dl), lc, text, alpha); }
void gradient_rect(const Box& b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1, ImDrawList* dl) {
    // the corner colours fade like col() would fade them
    c0.w *= style_alpha_for(c0);
    c1.w *= style_alpha_for(c1);
    ts::gradient_rect(dl_or(dl), b.min, b.max, rounding, p0, p1, c0, c1);
}
void checker(const Box& b, float rounding, float cell, ImDrawList* dl) { ts::checker(dl_or(dl), b.min, b.max, rounding, cell); }
void check_mark(ImVec2 a, float size, float t, ImVec4 color, float thickness, ImDrawList* dl) { draw_check(dl_or(dl), a, size, t, col(color), thickness); }
void arc(ImVec2 center, float r, float a0, float a1, ImVec4 color, float thickness, ImDrawList* dl) { ts::arc(dl_or(dl), center, r, a0, a1, col(color), thickness); }
} // namespace draw

} // namespace ts
