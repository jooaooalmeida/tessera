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
    case Shape::Small: return 6_rd;
    case Shape::Control: return 8_rd;
    case Shape::Card: return 10_rd;
    case Shape::Window: return 12_rd;
    }
    return 8_rd;
}
float radius(float v) { return v * detail::g_round; }
Density density() { Context& c = ctx(); return c.density.valid() ? (Density)std::clamp(raw(c.density), 0, 2) : Density::Normal; }
float roundness() { Context& c = ctx(); return c.roundness.valid() ? std::clamp(raw(c.roundness), 0, 200) / 100.f : 1.f; }
Metrics metrics() {
    // heights follow the density (whole pixels, so rows never straddle one); gaps and padding a little
    auto h = [](float v) { return std::round(v * g_dp * g_dense); };
    float sp = 0.5f + 0.5f * g_dense;
    return Metrics{h(30), h(32), h(44), h(34), std::round(6_dp * sp), std::round(14_dp * sp)};
}
float contrast(ImVec4 fg, ImVec4 bg) {
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    auto lum = [&](ImVec4 c) { return 0.2126f * lin(c.x) + 0.7152f * lin(c.y) + 0.0722f * lin(c.z); };
    ImVec4 f = ImVec4(fg.x * fg.w + bg.x * (1.f - fg.w), fg.y * fg.w + bg.y * (1.f - fg.w), fg.z * fg.w + bg.z * (1.f - fg.w), 1.f);
    float a = lum(f), b = lum(bg);
    return (std::max(a, b) + 0.05f) / (std::min(a, b) + 0.05f);
}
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
    if (o.overflow == Overflow::Clip && text_w(text_font(o), text_px(o), s) > b.w() + 0.5f) {
        ImDrawList* dl = dl_or(o.dl);
        ImFont* f = text_font(o);
        float px = text_px(o);
        dl->PushClipRect(ImVec2(b.min.x, b.min.y - px), ImVec2(b.max.x, b.max.y + px), true);
        add_text(dl, f, px, ImVec2(b.min.x, text_top_for(f, px, b.center().y)), col(text_color(o.color), o.alpha), s);
        dl->PopClipRect();
        return;
    }
    ts::text_in(dl_or(o.dl), text_font(o), text_px(o), b, col(text_color(o.color), o.alpha), s, (ts::Align)o.align);
}
// Wrapped text cut to max_lines, the last line ending in an ellipsis ("" : fits as is).
static std::string clamp_lines(ImFont* f, float px, const char* s, float wrap, int max_lines) {
    if (max_lines <= 0 || wrap <= 0.f) return {};
    const char* p = s;
    const char* end = s + strlen(s);
    for (int line = 0; line < max_lines; line++) {
        if (p >= end) return {};
        const char* brk = f->CalcWordWrapPosition(px, p, end, wrap);
        const char* nl = (const char*)memchr(p, '\n', (size_t)(brk - p));
        if (nl) brk = nl;
        if (line == max_lines - 1) {
            if (brk >= end) return {};
            std::string last(p, end);
            for (char& ch : last) if (ch == '\n') ch = ' ';
            return std::string(s, p) + fit_text(f, px, last.c_str(), wrap);
        }
        p = brk;
        while (p < end && (*p == ' ' || *p == '\n')) p++;
    }
    return {};
}
void text(ImVec2 p, const char* s, const TextOpts& o, float wrap) {
    ImFont* f = text_font(o);
    float px = text_px(o);
    std::string clamped = clamp_lines(f, px, s, wrap, o.max_lines);
    if (!clamped.empty()) s = clamped.c_str();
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
    std::string rtl;
    if (const char* d = display_text(s, nullptr, rtl)) s = d;
    std::string clamped = clamp_lines(text_font(o), text_px(o), s, wrap, o.max_lines);
    return text_font(o)->CalcTextSizeA(text_px(o), FLT_MAX, wrap, clamped.empty() ? s : clamped.c_str());
}
float text_top(float center_y, const TextOpts& o) { return text_top_for(text_font(o), text_px(o), center_y); }
float cap_height(style::TextSize s, style::Weight w) { return ts::cap_height(font::get(w), style::text_size(s)); }

void icon_at(ImVec2 center, const char* icon, const IconOpts& o) {
    icon_centered(dl_or(o.dl), center, o.px > 0.f ? o.px : ctx().fs, col(text_color(o.color), o.alpha), icon);
}
void icon_in(const Box& b, const char* icon, const IconOpts& o) { icon_at(b.center(), icon, o); }

void card(const Box& b, float alpha, float rounding, ImDrawList* dl) { draw_card(dl_or(dl), b.min, b.max, alpha, rounding < 0.f ? 10_rd : rounding); }
void shadow(const Box& b, float rounding, float alpha, float spread, ImDrawList* dl) { draw_shadow(dl_or(dl), b.min, b.max, rounding, alpha, spread); }
void polyline(const ImVec2* points, int n, ImVec4 color, float thickness, ImDrawList* dl) { ts::polyline(dl_or(dl), points, n, col(color), thickness); }
void stroke(const Box& b, ImVec4 color, float rounding, float thickness, float alpha, ImDrawList* dl) { stroke_rect(dl_or(dl), b.min, b.max, col(color, alpha), rounding, thickness); }
void scale_vertices(int vtx0, ImVec2 center, float scale, ImDrawList* dl) { scale_verts(dl_or(dl), vtx0, center, scale, false); }
void fill(const Box& b, ImVec4 color, float rounding, float alpha, ImDrawList* dl) { fill_rect(dl_or(dl), b.min, b.max, col(color, alpha), rounding < 0.f ? 8_rd : rounding, alpha); }
void field(const Box& b, float hover, float active, float rounding, ImDrawList* dl) { field_frame(dl_or(dl), b.min, b.max, hover, active, rounding); }
float badge(ImVec2 lc, const char* text, float alpha, ImDrawList* dl) { return draw_badge(dl_or(dl), lc, text, alpha); }
void gradient_rect(const Box& b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1, ImDrawList* dl) {
    // the corner colours fade like col() would fade them
    c0.w *= style_alpha_for(c0);
    c1.w *= style_alpha_for(c1);
    ts::gradient_rect(dl_or(dl), b.min, b.max, rounding, p0, p1, c0, c1);
}
void checker(const Box& b, float rounding, float cell, ImDrawList* dl) { ts::checker(dl_or(dl), b.min, b.max, rounding, cell); }

std::string fit(const char* s, float max_w, const TextOpts& o) { return fit_text(text_font(o), text_px(o), s, max_w); }

void spinner(ImVec2 center, float radius, ImVec4 color, float thickness, ImDrawList* dl) {
    keep_animating();
    float t = (float)ctx().time * animation::speed();
    float spin = reduced_motion() ? 0.f : t * 5.2f;
    // the arc grows and shrinks while it turns (with Reduce motion: a steady arc that pulses)
    float breathe = 0.5f + 0.5f * std::sin(t * 2.4f);
    float len = reduced_motion() ? 1.6f : 0.9f + 2.8f * breathe;
    ImVec4 c = color.w < 0.f ? style::accent() : color;
    if (reduced_motion()) c.w *= 0.55f + 0.45f * breathe;
    dl = dl_or(dl);
    dl->AddCircle(center, radius, col(with_alpha(c, c.w * 0.18f)), 0, dp(thickness));
    ts::arc(dl, center, radius, spin, spin + len, col(c), dp(thickness));
}

void skeleton(const Box& b, float rounding, ImDrawList* dl) {
    keep_animating();
    dl = dl_or(dl);
    if (rounding < 0.f) rounding = style::rounding(style::Shape::Small);
    const Theme& t = ctx().theme;
    ImVec4 base = mix(t.raised, t.hover, 0.5f);
    fill_rect(dl, b.min, b.max, col(base), rounding);
    if (reduced_motion()) return;
    // a soft band of light sweeping left to right every 1.4 s, in screen space so neighbours line up
    float period = 1.4f / animation::speed();
    float f = std::fmod((float)ctx().time, period) / period;
    float band = std::max(80_dp, b.w() * 0.35f);
    float x = b.min.x - band + (b.w() + band * 2.f) * f;
    ImVec4 lit = with_alpha(mix(t.hover, t.text, 0.08f), 0.55f);
    // the band in thin vertical slices, each cut to the shape's height at its x (rounded corners and
    // circles keep their outline), brightest in the middle of the band
    float r = std::min(rounding, std::min(b.w(), b.h()) * 0.5f);
    const float slice = std::max(1.f, 2_dp);
    for (float sx = std::max(b.min.x, x - band * 0.5f); sx < std::min(b.max.x, x + band * 0.5f); sx += slice) {
        float x1 = std::min(sx + slice, b.max.x), mid = (sx + x1) * 0.5f;
        float k = 1.f - std::fabs(((mid - (x - band * 0.5f)) / band) * 2.f - 1.f);
        if (k <= 0.f) continue;
        float inset = 0.f;   // how far the corners cut in at this x
        float dx = mid < b.min.x + r ? b.min.x + r - mid : mid > b.max.x - r ? mid - (b.max.x - r) : 0.f;
        if (dx > 0.f) inset = r - std::sqrt(std::max(0.f, r * r - dx * dx));
        if (b.min.y + inset >= b.max.y - inset) continue;
        dl->AddRectFilled(ImVec2(sx, b.min.y + inset), ImVec2(x1, b.max.y - inset), col(lit, saturate(k)));
    }
}

void divider(const Box& b, const char* label, bool label_left, ImDrawList* dl) {
    dl = dl_or(dl);
    const Theme& t = ctx().theme;
    float y = std::floor(b.center().y) + 0.5f;
    ImU32 lc = col(t.border);
    if (!label || !*label) { dl->AddLine(ImVec2(b.min.x, y), ImVec2(b.max.x, y), lc); return; }
    float fs = style::text_size(style::TextSize::Hint);
    float tw = std::min(text_w(ctx().body, fs, label), b.w() - 24_dp);
    float gap = 8_dp;
    float x0 = label_left ? b.min.x : std::round(b.center().x - tw * 0.5f);
    if (!label_left) dl->AddLine(ImVec2(b.min.x, y), ImVec2(x0 - gap, y), lc);
    ts::text_in(dl, ctx().body, fs, Box(ImVec2(x0, b.min.y), ImVec2(x0 + tw, b.max.y)), col(t.faint), label);
    dl->AddLine(ImVec2(x0 + tw + gap, y), ImVec2(b.max.x, y), lc);
}
void check_mark(ImVec2 a, float size, float t, ImVec4 color, float thickness, ImDrawList* dl) { draw_check(dl_or(dl), a, size, t, col(color), thickness); }
void arc(ImVec2 center, float r, float a0, float a1, ImVec4 color, float thickness, ImDrawList* dl) { ts::arc(dl_or(dl), center, r, a0, a1, col(color), thickness); }
} // namespace draw

} // namespace ts
