// Tessera theme: palettes, the theme struct, ImGui style, fades.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------------------------
static ImVec4 hex(uint32_t rgb, float a = 1.f) {
    return ImVec4(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, a);
}

static float luminance(ImVec4 c) {
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * lin(c.x) + 0.7152f * lin(c.y) + 0.0722f * lin(c.z);
}

// Text and ticks drawn on the accent: white on deep accents, ink on light ones.
static ImVec4 on_accent_for(ImVec4 a) { return luminance(a) > 0.36f ? hex(0x0B1712) : hex(0xFFFFFF); }

// Ink neutrals with a slight cool cast. Depth, darkest to lightest:
// sidebar < page < card < control < hover. Borders are translucent so they sit well on any layer.
Palette palette_default(bool dark) {
    Palette p;
    if (dark) {
        p.c[PAL_Sidebar] = hex(0x0B0C0F); p.c[PAL_Bg] = hex(0x0F1013); p.c[PAL_Surface] = hex(0x15161A);
        p.c[PAL_Raised] = hex(0x1C1E23); p.c[PAL_Hover] = hex(0x25282E); p.c[PAL_Border] = ImVec4(1.f, 1.f, 1.f, 0.075f);
        p.c[PAL_Text] = hex(0xEDEEF0); p.c[PAL_Muted] = hex(0x9298A4); p.c[PAL_Faint] = hex(0x5E646F);
    } else {
        p.c[PAL_Sidebar] = hex(0xF2F3F5); p.c[PAL_Bg] = hex(0xF9FAFB); p.c[PAL_Surface] = hex(0xFFFFFF);
        p.c[PAL_Raised] = hex(0xF2F3F5); p.c[PAL_Hover] = hex(0xE8EAEE); p.c[PAL_Border] = ImVec4(0.06f, 0.08f, 0.12f, 0.09f);
        p.c[PAL_Text] = hex(0x111318); p.c[PAL_Muted] = hex(0x5A606C); p.c[PAL_Faint] = hex(0x9AA0AA);
    }
    return p;
}

Theme make_theme(const Palette& p, bool dark, ImVec4 a, bool hc) {
    Theme t;
    t.bg = p.c[PAL_Bg]; t.sidebar = p.c[PAL_Sidebar]; t.surface = p.c[PAL_Surface]; t.raised = p.c[PAL_Raised];
    t.hover = p.c[PAL_Hover]; t.border = p.c[PAL_Border]; t.text = p.c[PAL_Text]; t.muted = p.c[PAL_Muted]; t.faint = p.c[PAL_Faint];
    t.accent = a;
    t.on_accent = on_accent_for(a);
    if (dark) {
        t.accent_text = mix(a, hex(0xFFFFFF), 0.22f);   // a touch lighter so text and icons read on dark
        t.shadow = hex(0x000000, 0.6f);
        t.danger = hex(0xF87171); t.warning = hex(0xFBBF24); t.success = hex(0x34D399); t.info = hex(0x60A5FA);
    } else {
        t.accent_text = mix(a, hex(0x000000), 0.18f);   // a touch deeper so text reads on white
        t.shadow = hex(0x101828, 0.12f);
        t.danger = hex(0xDC2626); t.warning = hex(0xD97706); t.success = hex(0x059669); t.info = hex(0x2563EB);
    }
    if (hc) {   // high contrast: full-strength text, brighter secondary text, visible edges
        ImVec4 ink = dark ? hex(0xFFFFFF) : hex(0x000000);
        t.text = ink;
        t.muted = mix(t.muted, ink, 0.45f);
        t.faint = mix(t.faint, ink, 0.4f);
        t.border = with_alpha(dark ? hex(0xFFFFFF) : hex(0x000000), dark ? 0.24f : 0.32f);
        t.hover = mix(t.hover, ink, 0.06f);
        t.accent_text = mix(a, ink, 0.32f);
        t.edge = with_alpha(ink, dark ? 0.42f : 0.55f);
    } else {
        t.edge = with_alpha(t.border, 0.f);
    }
    t.selection = with_alpha(a, dark ? 0.22f : 0.18f);
    t.focus = hc ? (dark ? hex(0xFFFFFF) : hex(0x000000)) : with_alpha(t.accent_text, 0.9f);
    t.scrim = hex(0x000000, dark ? 0.55f : 0.32f);
    return t;
}

Theme lerp(const Theme& a, const Theme& b, float t) {
    Theme r;
    const ImVec4* pa = &a.bg; const ImVec4* pb = &b.bg; ImVec4* pr = &r.bg;
    for (size_t i = 0; i < sizeof(Theme) / sizeof(ImVec4); i++) pr[i] = mix(pa[i], pb[i], t);
    return r;
}

void push_style() {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImGui::PushStyleColor(ImGuiCol_Text, t.text);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, t.faint);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, t.bg);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, t.surface);
    ImGui::PushStyleColor(ImGuiCol_Border, t.border);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, t.selection);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, t.hover);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, t.faint);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, t.muted);
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));   // our widgets draw their own focus states
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, t.accent);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12_rd);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10_rd);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8_rd);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10_dp, 7_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8_dp, 6_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 6_rd);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.f);
}
void pop_style() { ImGui::PopStyleVar(10); ImGui::PopStyleColor(16); }

// ---------------------------------------------------------------------------------------------
// Fades
// ---------------------------------------------------------------------------------------------
void push_fade(float f) {
    Context& c = ctx();
    f = saturate(f);
    c.fade_stack.push_back(ImVec2(c.fade, c.panel));
    c.fade *= f;
    c.panel *= f;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * f);
}

void push_panel_fade(float f) {
    Context& c = ctx();
    f = saturate(f);
    float base = saturate(f * 2.f), content = saturate(f * 2.f - 1.f);
    c.fade_stack.push_back(ImVec2(c.fade, c.panel));
    c.panel = c.fade * base;
    c.fade *= content;
    // ImGui skips a window whose style alpha is 0, base and all: keep it a hair above. Tessera's own
    // content still draws at 0 (style_alpha_for follows c.fade, not the style alpha)
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(ImGui::GetStyle().Alpha * content, base > 0.f ? 0.001f : 0.f));
}

void pop_fade() {
    Context& c = ctx();
    ImGui::PopStyleVar();
    if (!c.fade_stack.empty()) { c.fade = c.fade_stack.back().x; c.panel = c.fade_stack.back().y; c.fade_stack.pop_back(); }
}

ImU32 panel_col(const ImVec4& v, float a) {
    Context& c = ctx();
    float rest = c.fade > 0.0001f ? std::min(1.f, ImGui::GetStyle().Alpha / c.fade) : 1.f;   // BeginDisabled and the like
    return ImGui::ColorConvertFloat4ToU32(ImVec4(v.x, v.y, v.z, v.w * a * rest * c.panel));
}

float style_alpha_for(const ImVec4& col_) {
    float sa = ImGui::GetStyle().Alpha;
    if (!g_ctx) return sa;
    float f = g_ctx->fade;
    if (f >= 0.999f) return sa;
    if (f <= 0.0001f) return 0.f;
    float rest = std::min(1.f, sa / f);   // dimming that isn't a fade (BeginDisabled) stays linear
    // contrast with the page background, weighted by the colour's own opacity
    auto lum = [](const ImVec4& v) { return 0.2126f * v.x + 0.7152f * v.y + 0.0722f * v.z; };
    float d = std::fabs(lum(col_) - lum(g_ctx->theme.bg)) * saturate(col_.w);
    return rest * std::pow(f, 1.f + 2.f * d);
}

void push_text_colors(ImVec4 text, ImVec4 hint) {
    float sa = ImGui::GetStyle().Alpha;
    auto adj = [sa](ImVec4 c) { if (sa > 0.0001f) c.w *= style_alpha_for(c) / sa; return c; };   // ImGui multiplies by sa itself
    ImGui::PushStyleColor(ImGuiCol_Text, adj(text));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, adj(hint));
}

} // namespace ts
