// Tessera's public UI toolkit: ts::style, ts::motion, ts::draw (and, further down, ts::ui).
// These are the helpers the menu itself draws with; the private names in internal.h and the public
// ones here share one implementation.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>

namespace ts {

static ImDrawList* dl_or(ImDrawList* dl) { return dl ? dl : ImGui::GetWindowDrawList(); }

// ---------------------------------------------------------------------------------------------
// Host integration
// ---------------------------------------------------------------------------------------------
bool shell::needs_frame() {
    Context& c = ctx();
    if (c.first_frame || c.busy_frame >= c.render_frame) return true;   // something moved in the last frame
    if (!c.toasts.empty() || c.capture_id || c.flash_t > 0.f) return true;
    if (ImGui::GetIO().WantTextInput) return true;                      // the text cursor blinks
    if (c.time - c.last_change < 0.6) return true;                       // per-machine values save after a short pause
    if (c.open_t > 0.f) {                                                // animated colours in the menu (rainbow, pulse)
        for (Setting& s : c.settings)
            if (s.fx && color_fx(&s).mode != 0 && color_fx(&s).mode != 3) return true;
    }
    return false;
}
bool input::wants_mouse() {
    Context& c = ctx();
    if (ImGui::GetIO().WantCaptureMouse || c.toast_hovered || c.overlay_hovered || c.dragging) return true;
    for (auto& kv : c.popups) if (kv.second.open) return true;   // a click outside an open popover only closes it
    return false;
}
std::string input::key_name(const Keybind& k) {
    char b[64];
    key_label(k, b, sizeof b);
    return b;
}
bool input::wants_keyboard() { return ImGui::GetIO().WantTextInput || ctx().capture_id != nullptr; }

// ---------------------------------------------------------------------------------------------
// style
// ---------------------------------------------------------------------------------------------
namespace style {
const Colors& colors() { return ctx().theme; }
ImVec4 accent(float along) { return detail::live_color(ctx().accent.setting(), along); }
bool dark() { return raw(ctx().dark); }
ImU32 col(const ImVec4& c, float alpha) { return ts::col(c, alpha); }
ImU32 panel_col(const ImVec4& c, float alpha) { return ts::panel_col(c, alpha); }
void push_fade(float f) { ts::push_fade(f); }
void push_panel_fade(float f) { ts::push_panel_fade(f); }
void pop_fade() { ts::pop_fade(); }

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
float ease_out(float t) { return ts::ease_out(t); }
float distance(float px) { return motion_px(px); }
bool reduced() { return reduced_motion(); }
float dt() { return ctx().dt; }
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
ImVec2 text_size(const char* s, const TextOpts& o, float wrap) {
    return text_font(o)->CalcTextSizeA(text_px(o), FLT_MAX, wrap, s);
}
float cap_height(style::TextSize s, style::Weight w) { return ts::cap_height(font::get(w), style::text_size(s)); }

void icon_at(ImVec2 center, const char* icon, const IconOpts& o) {
    icon_centered(dl_or(o.dl), center, o.px > 0.f ? o.px : ctx().fs, col(text_color(o.color), o.alpha), icon);
}
void icon_in(const Box& b, const char* icon, const IconOpts& o) { icon_at(b.center(), icon, o); }

void card(const Box& b, float alpha, float rounding, ImDrawList* dl) { draw_card(dl_or(dl), b.min, b.max, alpha, rounding < 0.f ? 10_dp : rounding); }
void shadow(const Box& b, float rounding, float alpha, float spread, ImDrawList* dl) { draw_shadow(dl_or(dl), b.min, b.max, rounding, alpha, spread); }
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

// ---------------------------------------------------------------------------------------------
// ui: tooltips, popovers, menus
// ---------------------------------------------------------------------------------------------
namespace ui {
static const Theme& T() { return ts::ctx().theme; }   // (not the shared spelling: the amalgamator dedupes that one at namespace scope)

// "Label##id": the part shown
static std::string shown_label(const char* label) {
    const char* end = strstr(label, "##");
    return end ? std::string(label, end) : std::string(label);
}

// A control drawn outside ts::render() (in a host window) gets Tessera's font and ImGui style
// while it draws, so ImGui's own parts (text fields, popups) look the same as in the menu.
struct Scope {
    bool pushed = false;
    Scope() {
        Context& c = ctx();
        if (c.in_render) return;
        if (c.body) ImGui::PushFont(c.body, c.fs);
        push_style();
        c.in_render = pushed = true;
    }
    ~Scope() {
        if (!pushed) return;
        Context& c = ctx();
        pop_style();
        if (c.body) ImGui::PopFont();
        c.in_render = false;
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

static ControlState& state(ImGuiID id) { return ctx().control_states[id]; }

// A labelled control spans the content region; a bare one has its natural width (or ImGui's item
// width). SetNextItemWidth() wins over both.
static float row_width(bool labelled, float natural) {
    ImGuiContext& g = *GImGui;
    if (g.NextItemData.HasFlags & ImGuiNextItemDataFlags_HasWidth) return std::max(1.f, ImGui::CalcItemWidth());
    if (labelled) return std::max(1.f, ImGui::GetContentRegionAvail().x);
    return natural > 0.f ? natural : std::max(1.f, ImGui::CalcItemWidth());
}

// Runs a control's body inside its id scope and one item group.
template <class F> static bool control(const char* label, F&& body) {
    Scope scope;
    std::string shown = shown_label(label);
    RowSpec r;
    r.label = shown.c_str();
    ImGui::PushID(label);
    ImGui::BeginGroup();
    bool changed = body(r, !shown.empty());
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}

bool button(const char* label, const ButtonOpts& o) {
    Scope scope;
    Context& c = ctx();
    std::string shown = shown_label(label);
    bool has_icon = o.icon && *o.icon, has_text = !shown.empty();
    float h = o.size.y > 0.f ? dp(o.size.y) : 32_dp;
    float natural = has_text ? (has_icon ? 16_dp + 7_dp : 0.f) + text_w(c.body, c.fs - 0.5_dp, shown.c_str()) + 28_dp : h;
    float w = o.size.x > 0.f ? dp(o.size.x) : o.size.x < 0.f ? ImGui::GetContentRegionAvail().x : std::ceil(natural);
    return small_button(label, o.icon, shown.c_str(), ImVec2(std::max(1.f, w), h), o.primary, o.danger);
}

bool icon_button(const char* id, const char* icon, const IconButtonOpts& o) {
    Scope scope;
    const Theme& t = ctx().theme;
    float s = o.size > 0.f ? dp(o.size) : 32_dp;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(s, s));
    ImGuiID iid = ImGui::GetItemID();   // keyed by this button, so neighbours don't share a hover
    bool hov = ImGui::IsItemHovered();
    float hv = anim(ImHashStr("h", 0, iid), hov ? 1.f : 0.f, 18.f);
    float pr = anim(ImHashStr("p", 0, iid), ImGui::IsItemActive() ? 1.f : 0.f, 30.f);
    float lit = anim(ImHashStr("l", 0, iid), o.lit ? 1.f : 0.f, 16.f);
    ImVec2 in(pr, pr);
    float rounding = o.round ? s * 0.5f : 9_dp;
    ImVec4 base = o.flat ? with_alpha(t.hover, t.hover.w * hv) : mix(t.raised, t.hover, hv);
    ImVec4 bg = mix(base, with_alpha(t.accent, 0.16f + 0.08f * hv), lit);
    if (bg.w > 0.f) dl->AddRectFilled(p + in, p + ImVec2(s, s) - in, col(bg), rounding);
    icon_centered(dl, p + ImVec2(s * 0.5f, s * 0.5f), std::round(s * 0.5f), col(mix(mix(t.muted, t.text, hv), t.accent_text, lit)), icon);
    if (o.tooltip) tip(hov, (const void*)(uintptr_t)iid, o.tooltip);
    return clicked;
}

bool toggle(const char* label, bool* v) {
    return control(label, [&](RowSpec& r, bool labelled) { return toggle_core(r, v, row_width(labelled, 36_dp), false); });
}
bool checkbox(const char* label, bool* v) {
    return control(label, [&](RowSpec& r, bool labelled) { return toggle_core(r, v, row_width(labelled, 18_dp), true); });
}
bool slider(const char* label, float* v, float min, float max, const char* fmt) {
    return control(label, [&](RowSpec& r, bool labelled) {
        return slider_core(r, SliderFloat, v, min, max, fmt, state(ImGui::GetID("##st")), row_width(labelled, 0.f), !labelled);
    });
}
bool slider(const char* label, int* v, int min, int max, const char* fmt) {
    return control(label, [&](RowSpec& r, bool labelled) {
        return slider_core(r, SliderInt, v, (float)min, (float)max, fmt, state(ImGui::GetID("##st")), row_width(labelled, 0.f), !labelled);
    });
}
bool range(const char* label, ImVec2* lo_hi, float min, float max, const char* fmt) {
    return control(label, [&](RowSpec& r, bool labelled) {
        return slider_core(r, SliderRange, lo_hi, min, max, fmt, state(ImGui::GetID("##st")), row_width(labelled, 0.f), !labelled);
    });
}
bool segmented(const char* label, int* sel, const std::vector<std::string>& options) {
    return control(label, [&](RowSpec& r, bool labelled) { return segmented_core(r, sel, options, row_width(labelled, 0.f)); });
}
bool segmented(const char* label, int* sel, std::initializer_list<const char*> options) {
    std::vector<std::string> o(options.begin(), options.end());
    return segmented(label, sel, o);
}
bool combo(const char* label, int* sel, const std::vector<std::string>& options) {
    return control(label, [&](RowSpec& r, bool labelled) { return combo_core(r, sel, nullptr, options, row_width(labelled, 0.f), !labelled); });
}
bool multi(const char* label, uint64_t* mask, const std::vector<std::string>& options) {
    return control(label, [&](RowSpec& r, bool labelled) { return combo_core(r, nullptr, mask, options, row_width(labelled, 0.f), !labelled); });
}
bool input(const char* label, std::string* text, const char* hint) {
    return control(label, [&](RowSpec& r, bool labelled) { return input_core(r, text, hint, row_width(labelled, 0.f)); });
}
bool color(const char* label, ImVec4* c, bool alpha) {
    return control(label, [&](RowSpec& r, bool labelled) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = row_width(labelled, 38_dp);
        if (labelled) {
            ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - 48_dp), 32_dp));
            row_label(dl, r, p, 32_dp, ImGui::IsItemHovered() ? 1.f : 0.f, w - 48_dp);
        }
        ColorEdit e;
        e.v = c;
        e.c2_default = e.show0 = e.show1 = *c;
        e.alpha = alpha;
        int changed = color_button_core(e, state(ImGui::GetID("##st")), "##color", ImVec2(p.x + w - 38_dp, p.y + 6_dp), ImVec2(38_dp, 20_dp));
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, 32_dp));
        return (changed & ColorEdit::Value) != 0;
    });
}
bool keybind(const char* label, Keybind* k) {
    return control(label, [&](RowSpec& r, bool labelled) {
        const void* id = (const void*)(uintptr_t)ImGui::GetID("##key");
        return key_row_core(r, k, id, row_width(labelled, 110_dp));
    });
}
void badge(const char* text) {
    Scope scope;
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = 16_dp;
    float w = draw_badge(ImGui::GetWindowDrawList(), ImVec2(p.x, p.y + h * 0.5f), text);
    ImGui::Dummy(ImVec2(w, h));
}

void tooltip(const char* text) {
    if (!ImGui::IsItemHovered()) return;
    ImGuiID id = ImGui::GetItemID();
    if (!id) id = ImHashData(&GImGui->LastItemData.Rect, sizeof(ImRect), 0x7177u);   // text and other id-less items
    tip(true, (const void*)(uintptr_t)id, text);
}
void tooltip(bool hovered, const void* key, const char* text) { tip(hovered, key, text); }

static bool unset(const Box& b) { return b.min.x == 0.f && b.min.y == 0.f && b.max.x == 0.f && b.max.y == 0.f; }

void open_popover(const char* id) { popup_open(id, true); }
void toggle_popover(const char* id) { popup_toggle(id); }
void close_popover(const char* id) {
    if (!id) { popup_close_current(); return; }
    auto& p = ctx().popups;
    auto it = p.find(ImGui::GetID(id));
    if (it != p.end()) it->second.open = false;
}
bool popover_open(const char* id) { return popup_is_open(id); }

bool begin_popover(const char* id, const PopoverOpts& o) {
    Context& c = ctx();
    ImGuiID gid = ImGui::GetID(id);
    auto found = c.popups.find(gid);
    if (found == c.popups.end()) return false;
    PopupState& st = found->second;
    if (st.scale != c.scale) { st.measured = false; st.scale = c.scale; }
    // the first time it opens its size is unknown: one invisible frame measures the content, so
    // it never shows at a guessed size or on the wrong side
    bool measuring = st.open && !st.measured;
    if (measuring) keep_animating();
    if (!measuring) {
        ease_toward(st.t, st.open ? 1.f : 0.f, anim_k(22.f));
        if (!st.open && st.t < 0.01f) { st.t = 0.f; return false; }
    }
    const float pad = dp(o.padding), gap = dp(o.gap), margin = 4_dp, slide = 8_dp;
    float w = std::round(o.width > 0.f ? dp(o.width) : (measuring ? 480_dp : std::max(st.fit_w, 1.f)));
    float h = measuring ? 120_dp : std::max(st.h, 1.f);
    Box a = unset(o.anchor) ? st.anchor : o.anchor;
    ImVec2 disp = ImGui::GetIO().DisplaySize;

    // the side: the one asked for, or the opposite one when it has no room there and more room
    auto room = [&](Side s) {
        switch (s) {
        case Side::Below: return disp.y - margin - (a.max.y + gap);
        case Side::Above: return a.min.y - gap - margin;
        case Side::Right: return disp.x - margin - (a.max.x + gap);
        case Side::Left: return a.min.x - gap - margin;
        }
        return 0.f;
    };
    auto opposite = [](Side s) { return s == Side::Below ? Side::Above : s == Side::Above ? Side::Below : s == Side::Right ? Side::Left : Side::Right; };
    Side side = o.side;
    bool vertical = side == Side::Below || side == Side::Above;
    if (room(side) < (vertical ? h : w) && room(opposite(side)) > room(side)) side = opposite(side);

    ImVec2 pos, from;
    switch (side) {
    case Side::Below: pos.y = a.max.y + gap; from = ImVec2(0.f, -slide); break;
    case Side::Above: pos.y = a.min.y - gap - h; from = ImVec2(0.f, slide); break;
    case Side::Right: pos.x = a.max.x + gap; from = ImVec2(-slide, 0.f); break;
    case Side::Left: pos.x = a.min.x - gap - w; from = ImVec2(slide, 0.f); break;
    }
    // along the anchor: aligned as asked, mirrored when that leaves the screen, then kept on it
    auto cross = [&](float lo, float len, float size, float limit) {
        float v = lo + (len - size) * o.align;
        if (v < margin || v + size > limit - margin) {
            float m = lo + (len - size) * (1.f - o.align);
            if (m >= margin && m + size <= limit - margin) v = m;
        }
        return clampf(v, margin, std::max(margin, limit - margin - size));
    };
    if (vertical) {
        pos.x = cross(a.min.x, a.w(), w, disp.x);
        pos.y = clampf(pos.y, margin, std::max(margin, disp.y - margin - h));
    } else {
        pos.y = cross(a.min.y, a.h(), h, disp.y);
        pos.x = clampf(pos.x, margin, std::max(margin, disp.x - margin - w));
    }
    if (!c.in_render && !st.style_pushed) {   // in a host window: Tessera's font and style for the content
        if (c.body) ImGui::PushFont(c.body, c.fs);
        push_style();
        st.style_pushed = true;
    }
    return popup_window(gid, st, pos, ImVec2(w, h), pad, from, measuring);
}
void end_popover() { end_popup_anim(); }

void open_context_menu(const char* id) { popup_open(id, false); }
bool begin_context_menu(const char* id, float width) {
    PopoverOpts o;
    o.width = width;
    o.gap = 2.f;
    return begin_popover(id, o);
}
void end_context_menu() { end_popup_anim(); }

// menu rows span the popover: they keep out of its width measurement and report what they need
static void report_width(float natural) {
    Context& c = ctx();
    if (c.current_popup) { PopupState& st = c.popups[c.current_popup]; st.report_w = std::max(st.report_w, natural); }
}

void menu_header(const char* title, const char* hint) {
    Context& c = ctx();
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    const float h = 30_dp;
    bool has_hint = hint && *hint;
    float hint_w = has_hint ? text_w(c.body, c.fs - 2_dp, hint) : 0.f;
    report_width(std::ceil(12_dp + text_w(c.bold, c.fs - 0.5_dp, title) + (has_hint ? 16_dp + hint_w : 0.f) + 12_dp));
    float max_x = win->DC.CursorMaxPos.x;
    ImGui::Dummy(ImVec2(w, h));
    win->DC.CursorMaxPos.x = max_x;
    Box r(ImVec2(p.x + 12_dp, p.y), ImVec2(p.x + w - 12_dp, p.y + h));
    if (has_hint) text_in(dl, c.body, c.fs - 2_dp, r.take_right(hint_w, 8_dp), col(T().faint), hint, AlignRight);
    text_in(dl, c.bold, c.fs - 0.5_dp, r, col(T().text), title);
    menu_separator();
}

bool menu_item(const char* label, const MenuItemOpts& o) {
    Context& c = ctx();
    bool reserve = o.checked;
    if (c.current_popup) {   // one row checked: every row keeps room for the mark, so hints line up
        PopupState& st = c.popups[c.current_popup];
        if (o.checked) st.checks_next = true;
        reserve = reserve || st.checks;
    }
    std::string shown = shown_label(label);
    bool clicked = menu_item_ex(label, o.icon, shown.c_str(), o.hint, o.enabled, ImGui::GetContentRegionAvail().x, o.checked, o.danger, reserve);
    if (clicked && !o.keep_open) popup_close_current();
    return clicked;
}

void menu_separator() {
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = ImGui::GetContentRegionAvail().x;
    float max_x = win->DC.CursorMaxPos.x;
    ImGui::Dummy(ImVec2(w, 7_dp));
    win->DC.CursorMaxPos.x = max_x;
    float y = std::floor(p.y + 3_dp) + 0.5f;
    ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + 6_dp, y), ImVec2(p.x + w - 6_dp, y), col(T().border));
}
} // namespace ui

} // namespace ts
