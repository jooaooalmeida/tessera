// Tessera drawing helpers: text, icons, cards, gradients, shapes.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <vector>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------------------------
// Right-to-left text is measured and drawn in display order (style/bidi.cpp)
ImVec2 text_size(ImFont* f, float size, const char* s, const char* e) {
    std::string tmp;
    if (const char* d = display_text(s, e, tmp)) return f->CalcTextSizeA(size, FLT_MAX, 0.f, d);
    return f->CalcTextSizeA(size, FLT_MAX, 0.f, s, e);
}
float text_w(ImFont* f, float size, const char* s) { return text_size(f, size, s, nullptr).x; }

// ImGui truncates text positions to whole *logical* pixels, which on a 2x screen moves glyphs by
// up to a physical pixel. We snap to physical pixels ourselves and tell ImGui not to snap.
static float px_scale() {
    float d = ImGui::GetIO().DisplayFramebufferScale.x;
    return d > 0.f ? d : 1.f;
}
static ImVec2 snap_px(ImVec2 p) {
    float d = px_scale();
    return ImVec2(std::round(p.x * d) / d, std::round(p.y * d) / d);
}
void add_text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 c, const char* s, const char* e, float wrap) {
    std::string tmp;
    if (wrap > 0.f && has_rtl(s, e)) {   // wrap in reading order, then put each line in display order
        const char* end = e ? e : s + strlen(s);
        for (const char* at = s; at < end;) {
            const char* brk = f->CalcWordWrapPosition(size, at, end, wrap);
            const char* nl = (const char*)memchr(at, '\n', (size_t)(brk - at));
            if (nl) brk = nl;
            if (brk == at) brk = at + 1;
            add_text(dl, f, size, p, c, at, brk, 0.f);
            p.y += size;
            at = brk;
            while (at < end && (*at == ' ' || *at == '\n')) at++;
        }
        return;
    }
    if (const char* d = display_text(s, e, tmp)) { s = d; e = nullptr; }
    rigid_begin(dl, nullptr);   // right-to-left layout: a run of text moves, it isn't flipped
#if IMGUI_VERSION_NUM >= 19300
    dl->PushDrawFlag(ImDrawFlags_TextNoPixelSnap, true);
    dl->AddText(f, size, snap_px(p), c, s, e, wrap);
    dl->PopDrawFlag();
#else
    dl->AddText(f, size, ImVec2(std::floor(p.x), std::floor(p.y)), c, s, e, wrap);
#endif
    rigid_end();
}

void arc(ImDrawList* dl, ImVec2 center, float r, float a0, float a1, ImU32 c, float thickness) {
    float span = a1 - a0;
    if (std::fabs(span) < 0.001f) return;
    int n = std::max(4, (int)(std::fabs(span) * r * 0.8f));
    ImVector<ImVec2> pts;
    pts.resize(n + 1);
    for (int i = 0; i <= n; i++) {
        float a = a0 + span * (float)i / (float)n;
        pts[i] = ImVec2(center.x + std::cos(a) * r, center.y + std::sin(a) * r);
    }
    dl->PushDrawFlag(ImDrawFlags_AALineEnds, true);
    polyline(dl, pts.Data, pts.Size, c, thickness);
    dl->PopDrawFlag();
}

// Cap-height metrics per (font, size): the ink top/bottom of "H" relative to the text origin.
static void cap_metrics(ImFont* f, float size, float& top, float& bottom) {
    std::vector<CapMetrics>& cache = ctx().cap_cache;
    for (auto& k : cache) if (k.f == f && k.size == size) { top = k.top; bottom = k.bottom; return; }
    top = size * 0.25f; bottom = size * 0.95f;
    if (ImFontBaked* b = f->GetFontBaked(size)) {
        if (const ImFontGlyph* g = b->FindGlyph((ImWchar)'H')) {
            float k = size / b->Size;
            top = g->Y0 * k; bottom = g->Y1 * k;
            // bitmap quads include a pixel of padding on each side; trim it back to ink
            float pad = 1.f / std::max(1.f, b->RasterizerDensity);
            top += pad; bottom -= pad;
        }
    }
    if (cache.size() > 256) cache.clear();
    cache.push_back({f, size, top, bottom});
}

float text_top_for(ImFont* f, float size, float cy) {
    float top, bottom;
    cap_metrics(f, size, top, bottom);
    return cy - (top + bottom) * 0.5f;
}

float cap_height(ImFont* f, float size) { float t, b; cap_metrics(f, size, t, b); return b - t; }

void text_on_baseline(ImDrawList* dl, ImFont* f, float size, float x, float baseline, ImU32 c, const char* s) {
    float top, bottom;
    cap_metrics(f, size, top, bottom);
    add_text(dl, f, size, ImVec2(x, baseline - bottom), c, s);
}

static bool debug_guides() { static const bool d = getenv("TESSERA_DEBUG_ICONS") != nullptr; return d; }

// The longest start of `s` that fits in max_w with an ellipsis after it ("Ctrl+Shift+Al…"). Cuts
// on UTF-8 character boundaries; returns s unchanged when it already fits.
std::string fit_text(ImFont* f, float size, const char* s, float max_w) {
    if (text_w(f, size, s) <= max_w + 0.5f) return s;
    const char* dots = f->IsGlyphInFont((ImWchar)0x2026) ? "\xE2\x80\xA6" : "...";
    float dw = text_w(f, size, dots);
    std::vector<const char*> cuts;   // every character boundary after the first character
    for (const char* p = s; *p;) {
        unsigned int cp;
        int n = ImTextCharFromUtf8(&cp, p, nullptr);
        p += n > 0 ? n : 1;
        cuts.push_back(p);
    }
    // binary search the last cut that fits, trailing spaces and separators dropped
    int lo = 0, hi = (int)cuts.size() - 1, best = -1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (text_size(f, size, s, cuts[(size_t)mid]).x + dw <= max_w + 0.5f) { best = mid; lo = mid + 1; } else hi = mid - 1;
    }
    if (best < 0) return dots;
    const char* e = cuts[(size_t)best];
    while (e > s && (e[-1] == ' ' || e[-1] == '+')) e--;
    return std::string(s, e) + dots;
}

void text_in(ImDrawList* dl, ImFont* f, float size, const Box& b, ImU32 c, const char* s, Align align) {
    float tw = text_w(f, size, s);
    std::string fitted;
    if (tw > b.w() + 0.5f && b.w() > 0.f) {   // too long for the box: shorten it with an ellipsis
        fitted = fit_text(f, size, s, b.w());
        s = fitted.c_str();
        tw = text_w(f, size, s);
    }
    float x = align == AlignLeft ? b.min.x : align == AlignCenter ? b.min.x + (b.w() - tw) * 0.5f : b.max.x - tw;
    float y = text_top_for(f, size, b.center().y);
    bool clip = tw > b.w() + 0.5f;   // not even an ellipsis fits
    if (clip) { dl->PushClipRect(ImVec2(b.min.x, b.min.y - size), ImVec2(b.max.x, b.max.y + size), true); x = b.min.x; }
    add_text(dl, f, size, ImVec2(x, y), c, s);
    if (clip) dl->PopClipRect();
    if (debug_guides()) {   // box in cyan, cap-height band in yellow: the band should sit centred in the box
        float top, bottom;
        cap_metrics(f, size, top, bottom);
        dl->AddRect(b.min, b.max, IM_COL32(0, 220, 255, 110));
        dl->AddLine(ImVec2(x, y + top), ImVec2(x + tw, y + top), IM_COL32(255, 220, 0, 160));
        dl->AddLine(ImVec2(x, y + bottom), ImVec2(x + tw, y + bottom), IM_COL32(255, 220, 0, 160));
    }
}

// Centres an icon on its real ink bounds (not its advance box), so every glyph sits dead centre.
// Icons that point somewhere, and their mirror images (a right-to-left layout swaps them).
static const char* mirrored_icon(const char* icon) {
    static const char* pairs[][2] = {
        {TS_ICON_ARROW_LEFT, TS_ICON_ARROW_RIGHT}, {TS_ICON_CHEVRON_LEFT, TS_ICON_CHEVRON_RIGHT},
        {TS_ICON_CHEVRONS_LEFT, TS_ICON_CHEVRONS_RIGHT}, {TS_ICON_ARROW_BIG_LEFT, TS_ICON_ARROW_BIG_RIGHT},
        {TS_ICON_PANEL_LEFT_CLOSE, TS_ICON_PANEL_RIGHT_CLOSE}, {TS_ICON_PANEL_LEFT_OPEN, TS_ICON_PANEL_RIGHT_OPEN},
        {TS_ICON_PANEL_LEFT, TS_ICON_PANEL_RIGHT},
    };
    for (auto& p : pairs) {
        if (!strcmp(icon, p[0])) return p[1];
        if (!strcmp(icon, p[1])) return p[0];
    }
    return icon;
}

void icon_centered(ImDrawList* dl, ImVec2 center, float size, ImU32 c, const char* icon) {
    if (mirroring()) icon = mirrored_icon(icon);
    ImFont* f = ctx().body;
    unsigned int cp = 0;
    ImTextCharFromUtf8(&cp, icon, nullptr);
    ImFontBaked* baked = f->GetFontBaked(size);
    const ImFontGlyph* g = baked ? baked->FindGlyph((ImWchar)cp) : nullptr;
    ImVec2 pos;
    if (g && g->Codepoint == cp) {
        float k = size / baked->Size;
        pos = ImVec2(center.x - (g->X0 + g->X1) * 0.5f * k, center.y - (g->Y0 + g->Y1) * 0.5f * k);
    } else {
        ImVec2 ts = text_size(f, size, icon);
        pos = ImVec2(center.x - ts.x * 0.5f, center.y - size * 0.5f);
    }
    add_text(dl, f, size, pos, c, icon);
    if (debug_guides() && g && baked) {
        float k = size / baked->Size;
        ImVec2 sp = snap_px(pos);
        dl->AddRect(sp + ImVec2(g->X0, g->Y0) * k, sp + ImVec2(g->X1, g->Y1) * k, IM_COL32(255, 0, 255, 90));
        dl->AddLine(center - ImVec2(4, 0), center + ImVec2(4, 0), IM_COL32(255, 0, 255, 200));
        dl->AddLine(center - ImVec2(0, 4), center + ImVec2(0, 4), IM_COL32(255, 0, 255, 200));
    }
}

void draw_shadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float alpha, float spread) {
    const Theme& t = ctx().theme;
    const int layers = 14;
    for (int i = layers; i >= 1; i--) {
        float e = (float)i * 2.2_dp * spread;
        float k = 1.f - (float)i / (float)(layers + 1);
        dl->AddRectFilled(a - ImVec2(e, e - 6_dp * spread), b + ImVec2(e, e + 6_dp * spread), panel_col(t.shadow, alpha * k * k * 0.16f), rounding + e);
    }
}

// The app's blur, run by the renderer between the draw commands before and after this point.
std::function<void(const shell::BlurRegion&)>& blur_hook() {   // outside the context: set before init too
    static std::function<void(const shell::BlurRegion&)> hook;
    return hook;
}
static void blur_callback(const ImDrawList*, const ImDrawCmd* cmd) {
    if (blur_hook() && cmd->UserCallbackData) blur_hook()(*(const shell::BlurRegion*)cmd->UserCallbackData);
}

void request_blur(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float opacity) {
    Context& c = ctx();
    if (!blur_hook() || opacity >= 0.995f || !c.blur.setting() || !c.blur.value()) return;
    // the backend restores its render state after the hook (no reset callback: no blur, rather than
    // a broken frame)
    ImDrawCallback reset = ImGui::GetPlatformIO().DrawCallback_ResetRenderState;
    if (!reset) return;
    float fade = ImGui::GetStyle().Alpha;
    if (fade < 0.01f) return;
    ImGuiIO& io = ImGui::GetIO();
    ImVec2 origin = ImGui::GetMainViewport()->Pos, s = io.DisplayFramebufferScale;
    shell::BlurRegion r;
    r.min = ImVec2((a.x - origin.x) * s.x, (a.y - origin.y) * s.y);
    r.max = ImVec2((b.x - origin.x) * s.x, (b.y - origin.y) * s.y);
    r.rounding = rounding * s.x;
    r.radius = 14_dp * s.x;
    r.alpha = fade;
    dl->AddCallback(blur_callback, &r, sizeof r);
    dl->AddCallback(reset, nullptr);
}

float overlay_opacity() {
    Context& c = ctx();
    return (c.overlay_opacity.setting() ? (float)c.overlay_opacity.value() / 100.f : 1.f) * c.overlay_own_opacity;
}

void draw_card(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha, float rounding) {
    const Theme& t = ctx().theme;
    float op = ctx().in_overlay ? overlay_opacity() : 1.f;   // overlays: the user's opacity, and the blur behind
    float sh = saturate((op - 0.6f) / 0.4f);   // (filled under the card: it would show through)
    draw_shadow(dl, a, b, rounding, alpha * 0.7f * sh * sh, 0.5f);
    if (op < 0.995f) request_blur(dl, a, b, rounding, op);
    dl->AddRectFilled(a, b, panel_col(mix(t.surface, t.raised, raw(ctx().dark) ? 0.35f : 0.f), alpha * op), rounding);
    dl->AddRect(a, b, panel_col(t.border, alpha), rounding);
}

// Sutherland-Hodgman: clip a convex polygon against a convex polygon.
static void clip_convex(std::vector<ImVec2>& poly, const ImVector<ImVec2>& clip, ImVec2 centroid) {
    std::vector<ImVec2> out;
    for (int i = 0; i < clip.Size && !poly.empty(); i++) {
        ImVec2 e0 = clip[i], e1 = clip[(i + 1) % clip.Size];
        ImVec2 ed = e1 - e0;
        if (ImLengthSqr(ed) < 1e-8f) continue;
        float side = ed.x * (centroid.y - e0.y) - ed.y * (centroid.x - e0.x);
        auto inside = [&](ImVec2 q) { float c = ed.x * (q.y - e0.y) - ed.y * (q.x - e0.x); return side >= 0.f ? c >= 0.f : c <= 0.f; };
        out.clear();
        for (size_t j = 0; j < poly.size(); j++) {
            ImVec2 p = poly[j], q = poly[(j + 1) % poly.size()];
            bool pi = inside(p), qi = inside(q);
            if (pi) out.push_back(p);
            if (pi != qi) {
                float d0 = ed.x * (p.y - e0.y) - ed.y * (p.x - e0.x);
                float d1 = ed.x * (q.y - e0.y) - ed.y * (q.x - e0.x);
                float t = d0 / (d0 - d1);
                out.push_back(p + (q - p) * t);
            }
        }
        poly.swap(out);
    }
}

// Fill rect r, cut to the rounded rect (sa, sb, rounding). Used for bars that hug a card's edge.
void fill_clipped(ImDrawList* dl, ImVec2 r0, ImVec2 r1, ImVec2 sa, ImVec2 sb, float rounding, ImU32 c) {
    if (r1.x <= r0.x || r1.y <= r0.y) return;
    dl->PathRect(sa, sb, rounding);
    ImVector<ImVec2> shape;
    shape.swap(dl->_Path);
    dl->PathClear();
    std::vector<ImVec2> poly = {r0, ImVec2(r1.x, r0.y), r1, ImVec2(r0.x, r1.y)};
    clip_convex(poly, shape, (sa + sb) * 0.5f);
    if (poly.size() >= 3) dl->AddConvexPolyFilled(poly.data(), (int)poly.size(), c);
}

// Recolour vertices added since `start` with a linear gradient p0 -> p1, keeping each vertex's own
// alpha (AA fringes, style fade). Shapes drawn white first can be shaded into true rounded gradients.
void shade_verts(ImDrawList* dl, int start, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1) {
    ImVec2 d = p1 - p0;
    float len2 = std::max(ImLengthSqr(d), 1e-6f);
    for (ImDrawVert* v = dl->VtxBuffer.Data + start; v < dl->VtxBuffer.Data + dl->VtxBuffer.Size; v++) {
        float t = saturate(ImDot(v->pos - p0, d) / len2);
        ImVec4 c = mix(c0, c1, t);
        c.w *= (float)((v->col >> IM_COL32_A_SHIFT) & 0xFF) / 255.f;
        v->col = ImGui::ColorConvertFloat4ToU32(c);
    }
}

void gradient_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1) {
    int start = dl->VtxBuffer.Size;
    dl->PushDrawFlag(ImDrawFlags_UseTexForRoundCorners, false);   // real geometry, so every vertex can be shaded
    dl->AddRectFilled(a, b, col(ImVec4(1, 1, 1, 1)), rounding);
    dl->PopDrawFlag();
    shade_verts(dl, start, p0, p1, c0, c1);
}

// A pill (fully rounded bar) whose colour follows fn(t) along its length: built column by column
// so multi-stop gradients (hue) stay exact, with a soft 1px fringe for anti-aliasing.
void gradient_pill(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::function<ImVec4(float)>& fn, int columns) {
    float r = (b.y - a.y) * 0.5f, cy = (a.y + b.y) * 0.5f, w = b.x - a.x;
    const float fringe = 1.f / std::max(1.f, ImGui::GetIO().DisplayFramebufferScale.y);
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    // columns: the round caps are sampled by angle (dense where the edge curves), the body evenly
    std::vector<float> xs;
    const int cap = 10;
    for (int i = 0; i < cap; i++) xs.push_back(a.x + r - r * std::cos(IM_PI * 0.5f * (float)i / cap));
    int body = std::max(2, columns);
    for (int i = 0; i <= body; i++) xs.push_back(a.x + r + (w - r * 2.f) * (float)i / body);
    for (int i = cap - 1; i >= 0; i--) xs.push_back(b.x - r + r * std::cos(IM_PI * 0.5f * (float)i / cap));
    int n = (int)xs.size() - 1;
    dl->PrimReserve(n * 18, (n + 1) * 4);
    ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
    for (float x : xs) {
        float dx = x < a.x + r ? a.x + r - x : (x > b.x - r ? x - (b.x - r) : 0.f);
        float hh = std::sqrt(std::max(0.f, r * r - dx * dx));
        ImVec4 c = fn(saturate((x - a.x) / w));
        c.w *= style_alpha_for(c);
        ImU32 ci = ImGui::ColorConvertFloat4ToU32(c), co = ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, 0.f));
        float f = fringe * 0.5f;
        dl->PrimWriteVtx(ImVec2(x, cy - hh - f), uv, co);
        dl->PrimWriteVtx(ImVec2(x, cy - std::max(0.f, hh - f)), uv, ci);
        dl->PrimWriteVtx(ImVec2(x, cy + std::max(0.f, hh - f)), uv, ci);
        dl->PrimWriteVtx(ImVec2(x, cy + hh + f), uv, co);
    }
    for (int i = 0; i < n; i++) {
        ImDrawIdx q = (ImDrawIdx)(base + i * 4), nq = (ImDrawIdx)(q + 4);
        for (int k = 0; k < 3; k++) {   // three bands: top fringe, body, bottom fringe
            dl->PrimWriteIdx((ImDrawIdx)(q + k)); dl->PrimWriteIdx((ImDrawIdx)(nq + k)); dl->PrimWriteIdx((ImDrawIdx)(nq + k + 1));
            dl->PrimWriteIdx((ImDrawIdx)(q + k)); dl->PrimWriteIdx((ImDrawIdx)(nq + k + 1)); dl->PrimWriteIdx((ImDrawIdx)(q + k + 1));
        }
    }
}

void checker(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float cell) {
    dl->AddRectFilled(a, b, col(ImVec4(0.93f, 0.93f, 0.95f, 1.f)), rounding);
    ImU32 dark = col(ImVec4(0.74f, 0.74f, 0.78f, 1.f));
    rounding = std::min(rounding, std::min(b.x - a.x, b.y - a.y) * 0.5f);
    dl->PathRect(a, b, rounding);
    ImVector<ImVec2> shape;
    shape.swap(dl->_Path);
    dl->PathClear();
    ImVec2 centroid = (a + b) * 0.5f;
    std::vector<ImVec2> poly;
    int row = 0;
    for (float y = a.y; y < b.y - 0.01f; y += cell, row++) {
        for (float x = a.x + (row % 2) * cell; x < b.x - 0.01f; x += cell * 2.f) {
            ImVec2 c0(x, y), c1(std::min(x + cell, b.x), std::min(y + cell, b.y));
            bool corner = (c0.x < a.x + rounding || c1.x > b.x - rounding) && (c0.y < a.y + rounding || c1.y > b.y - rounding);
            if (!corner) { dl->AddRectFilled(c0, c1, dark); continue; }
            poly = {c0, ImVec2(c1.x, c0.y), c1, ImVec2(c0.x, c1.y)};
            clip_convex(poly, shape, centroid);
            if (poly.size() >= 3) dl->AddConvexPolyFilled(poly.data(), (int)poly.size(), dark);
        }
    }
}

void draw_check(ImDrawList* dl, ImVec2 a, float s, float t, ImU32 c, float thickness) {
    if (t <= 0.01f) return;
    ImVec2 p0 = a + ImVec2(s * 0.25f, s * 0.52f), p1 = a + ImVec2(s * 0.43f, s * 0.69f), p2 = a + ImVec2(s * 0.76f, s * 0.33f);
    const float split = 0.38f;
    ImVec2 path[3] = {p0, p1, p2};
    int n = 3;
    if (t < split) { path[1] = p0 + (p1 - p0) * (t / split); n = 2; }
    else path[2] = p1 + (p2 - p1) * ((t - split) / (1.f - split));
    dl->PushDrawFlag(ImDrawFlags_AALineEnds, true);
    polyline(dl, path, n, c, thickness * g_dp);
    dl->PopDrawFlag();
}

void scale_verts(ImDrawList* dl, int vtx0, ImVec2 center, float s, bool clips) {
    for (int i = vtx0; i < dl->VtxBuffer.Size; i++) dl->VtxBuffer[i].pos = center + (dl->VtxBuffer[i].pos - center) * s;
    if (!clips) return;
    for (ImDrawCmd& cmd : dl->CmdBuffer) {
        ImVec2 a = center + (ImVec2(cmd.ClipRect.x, cmd.ClipRect.y) - center) * s;
        ImVec2 b = center + (ImVec2(cmd.ClipRect.z, cmd.ClipRect.w) - center) * s;
        cmd.ClipRect = ImVec4(a.x, a.y, b.x, b.y);
    }
}

void initials_disc(ImDrawList* dl, ImVec2 center, float r, const std::string& name, ImVec4 bg, ImVec4 fg, float alpha) {
    Context& c = ctx();
    dl->AddCircleFilled(center, r, col(bg, alpha));
    char ini[4] = {0};
    int n = 0;
    bool next = true;
    for (char ch : name) {
        if (ch == ' ' || ch == '_' || ch == '-' || ch == '.') { next = true; continue; }
        if (next && n < 2 && std::isalnum((unsigned char)ch)) { ini[n++] = (char)std::toupper((unsigned char)ch); next = false; }
    }
    if (!n) ini[0] = '?';
    float fs = std::max(8.f, r * 0.82f);
    text_in(dl, c.bold, fs, Box(center - ImVec2(r, r), center + ImVec2(r, r)), col(fg, alpha), ini, AlignCenter);
}

float draw_badge(ImDrawList* dl, ImVec2 lc, const char* text, float alpha) {
    Context& c = ctx();
    const Theme& t = c.theme;
    float fs = c.fs - 4_dp;
    float w = std::round(text_w(c.bold, fs, text) + 10_dp), h = 16_dp;
    Box b = Box::at(ImVec2(std::round(lc.x), std::round(lc.y - h * 0.5f)), ImVec2(w, h));
    dl->AddRectFilled(b.min, b.max, col(t.accent, 0.16f * alpha), 5_rd);
    text_in(dl, c.bold, fs, b, col(t.accent_text, alpha), text, AlignCenter);
    return w;
}

} // namespace ts
