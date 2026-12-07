// Tessera widgets. Each item reserves exactly item_height() and draws itself with ImDrawList.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

#define K_ROW (style::metrics().row)        // toggles, checkboxes
#define K_FIELD (style::metrics().field)    // combos, colours, keybinds, inputs
#define K_SLIDER (style::metrics().slider)

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------

bool is_enabled(Row& it) { return !it.enabled || it.enabled(); }
bool item_visible(Row& it) { return !it.visible || it.visible(); }

static float badge_w(Row& it) { return it.badge.empty() ? 0.f : std::round(text_w(ctx().bold, ctx().fs - 4_dp, it.badge.c_str()) + 10_dp) + 6_dp; }
static bool has_binds(Row& it) {
    return it.s && it.s->vb && !it.s->vbinds.empty();
}
static bool binds_lit(Row& it) {
    return it.s && it.s->overridden;
}

// A built-in item's row: its label, tooltip and decorations.
RowSpec item_row(Row& it) {
    RowSpec r;
    r.label = it.label.c_str();
    r.tooltip = it.tooltip.c_str();
    r.key = &it;
    r.item = &it;
    r.lit = it.s && it.s->overridden;
    return r;
}
static bool has_label(const RowSpec& r) { return r.label && *r.label; }
static bool has_tip(const RowSpec& r) { return r.tooltip && *r.tooltip; }

// width of everything after the label text: info icon, binds icon, badge
static float label_tail(const RowSpec& r) {
    return (has_tip(r) ? 18_dp : 0.f) + (r.item && has_binds(*r.item) ? 18_dp : 0.f) + (r.item ? badge_w(*r.item) : 0.f);
}
float label_tail(Row& it) { return label_tail(item_row(it)); }

// Label on the left of a row; max_w clips long labels before they reach the control.
void row_label(ImDrawList* dl, const RowSpec& r, ImVec2 p, float h, float hover, float max_w) {
    Context& c = ctx();
    const char* label = r.label ? r.label : "";
    max_w -= r.label_reserve;   // the row's attachments sit there
    if (r.item) {   // where the modified dot goes (draw_item)
        r.item->label_frame = ImGui::GetFrameCount();
        r.item->label_at = p;
        r.item->label_h = h;
        r.item->label_end = p.x + max_w;
    }
    float lw = text_w(c.body, c.fs, label);
    float shown_w = std::max(0.f, std::min(lw, max_w - label_tail(r)));
    Box lb = Box::at(p, ImVec2(shown_w, h));
    rigid_begin(dl, &lb);   // right-to-left layout: the highlight stays on its text
    if (r.item) highlight_matches(dl, c.body, c.fs, lb, label);   // the menu's search
    text_in(dl, c.body, c.fs, lb, col(mix(mix(T().text, T().muted, 0.12f), T().text, hover)), label);
    rigid_end();
    float x = lb.max.x, cy = lb.center().y;
    if (has_tip(r)) {
        // the info icon explains itself on hover, whatever part of the row normally shows the tooltip
        ImVec2 ic(x + 12_dp, cy);
        bool ih = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ic - ImVec2(9_dp, 9_dp), ic + ImVec2(9_dp, 9_dp));
        bool row_disabled = (GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;   // its "why" tooltip wins
        if (ih && !row_disabled) tip(true, r.key, r.tooltip);
        icon_centered(dl, ic, c.fs - 1.5_dp, col(mix(T().faint, T().muted, ih ? 1.f : hover)), TS_ICON_INFO);
        x += 18_dp;
    }
    if (r.item && has_binds(*r.item)) {   // this setting has value binds; lit while one is holding a value
        Row& it = *r.item;
        float on = anim(it.uid ^ 0xB1Du, binds_lit(it) ? 1.f : 0.f, 18.f);
        icon_centered(dl, ImVec2(x + 12_dp, cy), c.fs - 2_dp, col(mix(T().faint, T().accent_text, on)), TS_ICON_KEYBOARD);
        x += 18_dp;
    }
    if (r.item && !r.item->badge.empty()) draw_badge(dl, ImVec2(x + 6_dp, cy), r.item->badge.c_str());
}
void label_text(ImDrawList* dl, Row& it, ImVec2 p, float h, float hover, float max_w) { row_label(dl, item_row(it), p, h, hover, max_w); }

void row_tip(const RowSpec& r, bool hovered) { if (has_tip(r)) tip(hovered, r.key, r.tooltip); }
void tooltip_for(Row& it, bool hovered) { tip(hovered, &it, it.tooltip.c_str()); }

int fmt_decimals(const std::string& fmt) {
    size_t p = fmt.find('.');
    if (p == std::string::npos || p + 1 >= fmt.size()) return -1;
    return std::isdigit((unsigned char)fmt[p + 1]) ? fmt[p + 1] - '0' : -1;
}

// Round to the precision the user can see, so configs stay small and values look like what's shown.
float quantize(float v, const std::string& fmt) {
    int d = fmt_decimals(fmt);
    if (d < 0) return v;
    float m = std::pow(10.f, (float)d);
    return std::round(v * m) / m;
}

void fill_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 fill, float rounding, float alpha) {
    dl->AddRectFilled(a, b, fill, rounding);
    if (T().edge.w > 0.004f) stroke_rect(dl, a, b, col(T().edge, alpha), rounding, 1.f);
}

void field_frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float hover, float active, float rounding) {
    if (rounding < 0.f) rounding = 8_rd;
    dl->AddRectFilled(a, b, col(mix(T().raised, T().hover, hover * 0.6f)), rounding);
    ImVec4 edge = T().edge.w > T().border.w ? T().edge : T().border;   // High contrast: the stronger edge
    dl->AddRect(a, b, col(mix(edge, T().accent, active * 0.85f)), rounding);
}

// A colour swatch showing what the colour does: animated colours animate, gradients show both stops.
static void swatch(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec4 c0, ImVec4 c1, bool gradient, float rounding, float hover) {
    if (c0.w < 0.999f || c1.w < 0.999f) checker(dl, a, b, rounding, 6_dp);
    if (gradient) gradient_rect(dl, a, b, rounding, a, ImVec2(b.x, a.y), with_alpha(c0, c0.w * style_alpha_for(c0)), with_alpha(c1, c1.w * style_alpha_for(c1)));
    else dl->AddRectFilled(a, b, col(c0), rounding);
    dl->AddRect(a, b, col(mix(T().edge.w > T().border.w ? T().edge : T().border, T().text, hover * 0.35f)), rounding);
}

// Popups. ImGui's own popups close instantly, so these are plain windows kept on top with their
// own open state: they fade and slide in *and* out, close on an outside click or Esc, and the
// control that opened one toggles it (clicking a swatch again closes its picker).
// The window is exactly the card; its shadow is drawn outside the window bounds, so no invisible
// margin can cover (and steal clicks from) the control that opened it.
// Height comes from the previous frame's measured content, so the window never needs ImGui's
// hidden first auto-fit frame (which made opening feel a frame late).

// Popups opened from inside another popup (a combo in a popover) keep their parents open: this
// walks the chain from the popup being drawn.
static bool in_current_chain(ImGuiID gid) {
    Context& c = ctx();
    ImGuiID at = c.current_popup;
    for (int depth = 0; at && depth < 16; depth++) {
        if (at == gid) return true;
        auto it = c.popups.find(at);
        at = it == c.popups.end() ? 0 : it->second.parent;
    }
    return false;
}

static bool is_descendant(ImGuiID child, ImGuiID ancestor) {
    Context& c = ctx();
    for (int depth = 0; child && depth < 16; depth++) {
        auto it = c.popups.find(child);
        if (it == c.popups.end()) return false;
        child = it->second.parent;
        if (child == ancestor) return true;
    }
    return false;
}

void popup_open(const char* id, bool from_item) {
    Context& c = ctx();
    auto& g_popups = c.popups;
    ImGuiID gid = ImGui::GetID(id);
    for (auto& kv : g_popups) if (kv.first != gid && !in_current_chain(kv.first)) kv.second.open = false;   // one at a time
    PopupState& st = g_popups[gid];
    st.open = true;
    st.opened_frame = ImGui::GetFrameCount();
    st.opener_min = from_item ? ImGui::GetItemRectMin() : ImVec2(0, 0);
    st.opener_max = from_item ? ImGui::GetItemRectMax() : ImVec2(0, 0);
    ImVec2 m = ImGui::GetIO().MousePos;
    st.mirrored = mirroring();
    if (st.mirrored) {   // right-to-left layout: the opener as it's seen, and the real mouse
        st.mirror_axis2 = c.mirror.axis2;
        Box o = mirror_box(Box(st.opener_min, st.opener_max));
        if (from_item) { st.opener_min = o.min; st.opener_max = o.max; }
        m = c.mirror.real_mouse;
    }
    st.anchor = from_item ? Box(st.opener_min, st.opener_max) : Box(m, m);
    st.parent = c.current_popup;
}
bool popup_is_open(const char* id) { auto& g_popups = ctx().popups; auto it = g_popups.find(ImGui::GetID(id)); return it != g_popups.end() && it->second.open; }
void popup_toggle(const char* id) {
    if (popup_is_open(id)) ctx().popups[ImGui::GetID(id)].open = false;
    else popup_open(id, true);
}
void popup_close_current() { Context& c = ctx(); if (c.current_popup) c.popups[c.current_popup].open = false; }
void popups_close_all() { for (auto& kv : ctx().popups) kv.second.open = false; }
bool popups_visible() {
    int now = ImGui::GetFrameCount();
    for (auto& kv : ctx().popups) {
        const PopupState& p = kv.second;
        if ((p.open || p.t > 0.f) && now - std::max(p.drawn_frame, p.opened_frame) <= 2) return true;
    }
    return false;
}

// The window shared by every popup: fades and slides in from `slide` (an offset, eased away),
// stays on top, and closes on a press outside it (and outside its opener and the popups opened
// from it) or Esc. measuring: drawn invisibly, without input, to measure its content once.
bool popup_window(ImGuiID gid, PopupState& st, ImVec2 pos, ImVec2 size, float pad, ImVec2 slide, bool measuring) {
    Context& c = ctx();
    st.drawn_frame = ImGui::GetFrameCount();
    float e = measuring ? 0.f : ease_out(st.t);
    char name[32];
    snprintf(name, sizeof name, "##tspop%08X", gid);
    float travel = motion_px(1.f - e);
    ImGui::SetNextWindowPos(ImVec2(std::round(pos.x + slide.x * travel), std::round(pos.y + slide.y * travel)));
    ImGui::SetNextWindowSize(size);
    mirror_suspend();   // its own window: real mouse, not mirrored (end_popup_anim resumes)
    push_panel_fade(measuring ? 0.0004f : e);   // a hair above 0: ImGui skips windows at alpha 0
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings |
                             ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoScrollWithMouse;
    if (!st.open || measuring) flags |= ImGuiWindowFlags_NoInputs;
    ImGui::Begin(name, nullptr, flags);
    ImGui::PopStyleColor();
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    st.prev_current = c.current_popup;
    c.current_popup = gid;
    ImVec2 wp = ImGui::GetWindowPos(), ws = ImGui::GetWindowSize();
    st.rect = Box(wp, wp + ws);

    // close on a press outside the popup (and outside its opener, which toggles it itself), or Esc
    if (st.open && !measuring && ImGui::GetFrameCount() != st.opened_frame) {
        ImVec2 m = ImGui::GetIO().MousePos;
        bool pressed = ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
        bool inside = ImGui::IsMouseHoveringRect(wp, wp + ws, false);
        for (auto& kv : c.popups)   // a popup opened from this one counts as inside
            if (!inside && kv.first != gid && (kv.second.open || kv.second.t > 0.f) && kv.second.rect.contains(m) && is_descendant(kv.first, gid)) inside = true;
        bool on_opener = st.opener_max.x > st.opener_min.x && ImGui::IsMouseHoveringRect(st.opener_min, st.opener_max, false);
        bool capturing = c.capture_id != nullptr || c.eyedropping;
        if ((pressed && !inside && !on_opener && !capturing) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !capturing)) st.open = false;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRectFullScreen();   // the shadow lives outside the window
    draw_shadow(dl, wp, wp + ws, 10_rd, 0.9f, 0.45f);
    dl->PopClipRect();
    dl->AddRectFilled(wp, wp + ws, panel_col(mix(T().surface, T().raised, raw(c.dark) ? 0.5f : 0.f)), 10_rd);
    dl->AddRect(wp, wp + ws, panel_col(T().border), 10_rd);
    return true;
}

bool begin_popup_anim(const char* id, ImVec2 pos, float width, float pad, float est_h) {
    Context& c = ctx();
    ImGuiID gid = ImGui::GetID(id);
    auto found = c.popups.find(gid);
    if (found == c.popups.end()) return false;
    PopupState& st = found->second;
    ease_toward(st.t, st.open ? 1.f : 0.f, anim_k(22.f));
    if (!st.open && st.t < 0.01f) { st.t = 0.f; return false; }
    if (st.h <= 0.f || st.scale != c.scale) { st.h = est_h > 0.f ? est_h + pad * 2.f : 120_dp; st.scale = c.scale; }
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    if (st.mirrored) pos.x = st.mirror_axis2 - pos.x - width;   // laid out in the menu's (mirrored) terms
    pos.x = clampf(pos.x, 4_dp, std::max(4_dp, disp.x - width - 4_dp));
    return popup_window(gid, st, pos, ImVec2(width, st.h), pad, ImVec2(0.f, -8_dp), false);
}

void end_popup_anim() {
    // measure content for next frame's height (and width, for popovers that fit their content)
    Context& c = ctx();
    bool restyle = false;
    if (c.current_popup) {
        PopupState& st = c.popups[c.current_popup];
        float h = ImGui::GetCursorPosY() - ImGui::GetStyle().ItemSpacing.y + ImGui::GetStyle().WindowPadding.y;
        st.h = std::round(h);
        ImGuiWindow* w = ImGui::GetCurrentWindow();
        float pad = ImGui::GetStyle().WindowPadding.x;
        st.fit_w = std::round(std::max(st.report_w + pad * 2.f, w->DC.CursorMaxPos.x - w->Pos.x + pad));
        st.report_w = 0.f;
        st.checks = st.checks_next;
        st.checks_next = false;
        st.measured = true;
        restyle = st.style_pushed;
        st.style_pushed = false;
        c.current_popup = st.prev_current;
    }
    ImGui::End();
    mirror_resume();
    ImGui::PopStyleVar(3);
    pop_fade();
    if (restyle) {   // a popover drawn outside ts::render() pushed Tessera's style and font
        pop_style();
        if (c.body) ImGui::PopFont();
    }
}

// The text a control shows, remembered per item so a change animates: returns the state, eased.
static LabelSwap& label_swap(ImGuiID item, const char* label, const char* icon) {
    auto& map = ctx().label_swaps;
    auto found = map.find(item);
    if (found == map.end()) {   // first sight: no animation
        LabelSwap s;
        s.now = label ? label : "";
        s.now_icon = icon ? icon : "";
        found = map.emplace(item, std::move(s)).first;
    }
    LabelSwap& s = found->second;
    const char* l = label ? label : "";
    const char* i = icon ? icon : "";
    if (s.now != l || s.now_icon != i) {
        s.prev = s.now; s.prev_icon = s.now_icon;
        s.now = l; s.now_icon = i;
        s.t = reduced_motion() ? 1.f : 0.f;
    }
    if (s.t < 1.f) {   // about a fifth of a second, at the user's animation speed
        float speed = ctx().anim_speed.valid() ? raw(ctx().anim_speed) : 1.f;
        s.t = std::min(1.f, s.t + ctx().dt * 5.f * speed);
        keep_animating();
    }
    return s;
}

// Draw `draw(text, icon, alpha, dy)` once, or twice while the text is changing: the old one fading
// out upwards, the new one fading in from below, inside clip.
template <class F>
static void draw_swapped(LabelSwap& s, ImDrawList* dl, Box clip, F draw) {
    if (s.t >= 1.f) { draw(s.now.c_str(), s.now_icon.c_str(), 1.f, 0.f); return; }
    float e = ease_out(s.t);
    float d = motion_px(7_dp);
    dl->PushClipRect(clip.min, clip.max, true);
    draw(s.prev.c_str(), s.prev_icon.c_str(), 1.f - e, -d * e);
    draw(s.now.c_str(), s.now_icon.c_str(), e, d * (1.f - e));
    dl->PopClipRect();
}

bool small_button(const char* id, const char* icon, const char* label, ImVec2 size, bool primary, bool danger) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 a = ImGui::GetCursorScreenPos();
    bool clicked = ImGui::InvisibleButton(id, size);
    ImGuiID item = ImGui::GetItemID();   // keyed by this button, so neighbours don't share a hover
    float h = anim(ImHashStr("h", 0, item), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
    bool held = ImGui::IsItemActive();
    float press = anim(ImHashStr("p", 0, item), held ? 1.f : 0.f, 30.f);
    ImVec2 inset(press * 1_dp, press * 1_dp);
    ImVec2 b = a + size;
    // the kind (plain, primary, danger) blends, so arming a click-to-confirm button turns it red smoothly
    float pm = anim(ImHashStr("pm", 0, item), primary ? 1.f : 0.f, 16.f);
    float dg = anim(ImHashStr("dg", 0, item), danger ? 1.f : 0.f, 16.f);
    const Theme& t = T();
    ImVec4 edge = t.edge.w > t.border.w ? t.edge : t.border;
    ImVec4 fill = mix(mix(t.raised, t.hover, h * 0.6f), mix(t.accent, ImVec4(1, 1, 1, 1), h * 0.12f), pm);
    ImVec4 line = mix(edge, with_alpha(t.accent, 0.f), pm);
    fill = mix(fill, with_alpha(t.danger, 0.14f + 0.10f * h), dg);
    line = mix(line, with_alpha(t.danger, 0.45f), dg);
    dl->AddRectFilled(a + inset, b - inset, col(fill), 8_rd);
    if (line.w > 0.004f) stroke_rect(dl, a + inset, b - inset, col(line), 8_rd, 1.f);
    ImVec4 fg = mix(mix(mix(t.muted, t.text, 0.55f + 0.45f * h), t.on_accent, pm), t.danger, dg);
    // icon + label centred as one group; a change of text slides the new one in
    LabelSwap& sw = label_swap(item, label, icon);
    draw_swapped(sw, dl, Box(a, b), [&](const char* lb, const char* ic, float alpha, float dy) {
        bool has_icon = ic && *ic, has_label = lb && *lb;
        float iw = has_icon ? 16_dp : 0.f, gap = has_icon && has_label ? 7_dp : 0.f;
        float lw = has_label ? text_w(c.body, c.fs - 0.5_dp, lb) : 0.f;
        float gw = std::min(iw + gap + lw, size.x - 12_dp);
        Box group = Box::at(ImVec2(std::round(a.x + (size.x - gw) * 0.5f), std::round(a.y + dy)), ImVec2(gw, size.y));
        if (has_icon) icon_in(dl, group.take_left(iw, gap), 15_dp, col(fg, alpha), ic);
        if (has_label) text_in(dl, c.body, c.fs - 0.5_dp, group, col(fg, alpha), lb);
    });
    return clicked;
}

// A menu row: optional icon, label, a hint on the right and an optional check mark. Rows span the
// popup, so they keep out of its content measurement and report their natural width instead.
bool menu_item_ex(const char* id, const char* icon, const char* label, const char* hint, bool enabled, float rw, bool checked, bool danger, bool reserve_check) {
    Context& c = ctx();
    ImGuiWindow* win = ImGui::GetCurrentWindow();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 ra = ImGui::GetCursorScreenPos();
    const float rh = 30_dp;
    bool has_icon = icon && *icon, has_hint = hint && *hint;
    float lead = has_icon ? 32_dp : 12_dp, tail = reserve_check ? 30_dp : 10_dp;
    float hint_w = has_hint ? text_w(c.body, c.fs - 2_dp, hint) + 8_dp : 0.f;
    float natural = std::ceil(lead + text_w(c.body, c.fs - 0.5_dp, label) + 16_dp + hint_w + tail);
    if (c.current_popup) { PopupState& st = c.popups[c.current_popup]; st.report_w = std::max(st.report_w, natural); }
    float max_x = win->DC.CursorMaxPos.x;
    if (!enabled) ImGui::BeginDisabled();
    bool clicked = ImGui::InvisibleButton(id, ImVec2(rw, rh));
    // keyed by this row's button: the rows of one popup share an ID scope, so GetID("h") gave
    // them all one animation and hovering any row lit up every row
    float hv = anim(ImHashStr("h", 0, ImGui::GetItemID()), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
    if (!enabled) ImGui::EndDisabled();
    win->DC.CursorMaxPos.x = max_x;
    if (hv > 0.f) dl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(danger ? with_alpha(T().danger, 0.12f) : T().hover, danger ? hv : hv * 0.7f), 6_rd);
    ImVec4 fg = !enabled ? T().faint : danger ? T().danger : mix(mix(T().muted, T().text, 0.7f), T().text, hv);
    if (checked && !danger && enabled) fg = T().accent_text;
    Box rb(ra + ImVec2(lead, 0.f), ra + ImVec2(rw - 10_dp, rh));
    if (reserve_check) {
        Box ck = rb.take_right(20_dp, 6_dp);
        if (checked) draw_check(dl, ImVec2(ck.min.x + 2_dp, ra.y + 7_dp), 16_dp, 1.f, col(T().accent_text), 1.75f);
    }
    if (has_hint) text_in(dl, c.body, c.fs - 2_dp, rb.take_right(hint_w - 8_dp, 8_dp), col(T().faint), hint, AlignRight);
    // a change of text (a confirm step) slides in like a button's
    LabelSwap& sw = label_swap(ImGui::GetItemID(), label, icon);
    draw_swapped(sw, dl, Box(ra, ra + ImVec2(rw, rh)), [&](const char* lb, const char* ic, float alpha, float dy) {
        if (ic && *ic) icon_centered(dl, ra + ImVec2(16_dp, rh * 0.5f + dy), 14_dp, col(fg, alpha), ic);
        Box tb = rb;
        tb.min.y += dy; tb.max.y += dy;
        text_in(dl, c.body, c.fs - 0.5_dp, tb, col(fg, alpha), lb);
    });
    (void)has_icon;
    return clicked && enabled;
}

bool menu_row(const char* id, const char* icon, const char* label, const char* hint, bool enabled, float rw) {
    return menu_item_ex(id, icon, label, hint, enabled, rw, false, false, false);
}

// ---------------------------------------------------------------------------------------------
// Keybinds
// ---------------------------------------------------------------------------------------------
void key_label(const Keybind& k, char* buf, size_t n) {
    if (k.key == ImGuiKey_None && !k.mods) { snprintf(buf, n, "%s", k.mode == BindMode::Always ? ui_text("ui.key_always") : ui_text("ui.key_none")); return; }
    const char* name = k.key == ImGuiKey_None ? "" : ImGui::GetKeyName(k.key);   // no key: just the modifiers ("Ctrl+")
    struct { ImGuiKey key; const char* label; } pretty[] = {
        {ImGuiKey_MouseLeft, "M1"}, {ImGuiKey_MouseRight, "M2"}, {ImGuiKey_MouseMiddle, "M3"}, {ImGuiKey_MouseX1, "M4"},
        {ImGuiKey_MouseX2, "M5"}, {ImGuiKey_LeftShift, "LShift"}, {ImGuiKey_RightShift, "RShift"}, {ImGuiKey_LeftCtrl, "LCtrl"},
        {ImGuiKey_RightCtrl, "RCtrl"}, {ImGuiKey_LeftAlt, "LAlt"}, {ImGuiKey_RightAlt, "RAlt"}, {ImGuiKey_LeftSuper, "LCmd"},
        {ImGuiKey_RightSuper, "RCmd"}, {ImGuiKey_Escape, "Esc"}, {ImGuiKey_GraveAccent, "`"}, {ImGuiKey_CapsLock, "Caps"},
        // gamepad (named after the Xbox layout, as ImGui's backends map every pad to it)
        {ImGuiKey_GamepadFaceDown, "Pad A"}, {ImGuiKey_GamepadFaceRight, "Pad B"}, {ImGuiKey_GamepadFaceLeft, "Pad X"},
        {ImGuiKey_GamepadFaceUp, "Pad Y"}, {ImGuiKey_GamepadL1, "LB"}, {ImGuiKey_GamepadR1, "RB"}, {ImGuiKey_GamepadL2, "LT"},
        {ImGuiKey_GamepadR2, "RT"}, {ImGuiKey_GamepadL3, "LS"}, {ImGuiKey_GamepadR3, "RS"}, {ImGuiKey_GamepadStart, "Start"},
        {ImGuiKey_GamepadBack, "Back"}, {ImGuiKey_GamepadDpadUp, "D-pad Up"}, {ImGuiKey_GamepadDpadDown, "D-pad Down"},
        {ImGuiKey_GamepadDpadLeft, "D-pad Left"}, {ImGuiKey_GamepadDpadRight, "D-pad Right"},
        {ImGuiKey_GamepadLStickUp, "LS Up"}, {ImGuiKey_GamepadLStickDown, "LS Down"}, {ImGuiKey_GamepadLStickLeft, "LS Left"},
        {ImGuiKey_GamepadLStickRight, "LS Right"}, {ImGuiKey_GamepadRStickUp, "RS Up"}, {ImGuiKey_GamepadRStickDown, "RS Down"},
        {ImGuiKey_GamepadRStickLeft, "RS Left"}, {ImGuiKey_GamepadRStickRight, "RS Right"},
    };
    for (auto& p : pretty) if (p.key == k.key) name = p.label;
    // ImGui maps Cmd to ImGuiMod_Ctrl on macOS (and the Ctrl key to ImGuiMod_Super), so name them as pressed
    bool mac = mac_keys();
    char ctrl[24];
    snprintf(ctrl, sizeof ctrl, "%s+", shortcut_mod());
    const char* super = mac ? "Ctrl+" : "Win+";
    snprintf(buf, n, "%s%s%s%s%s", (k.mods & ImGuiMod_Ctrl) ? ctrl : "", (k.mods & ImGuiMod_Super) ? super : "", (k.mods & ImGuiMod_Shift) ? "Shift+" : "",
             (k.mods & ImGuiMod_Alt) ? (mac ? "Opt+" : "Alt+") : "", name);
}

static bool mods_held(int mods) { return (ImGui::GetIO().KeyMods & mods) == mods; }
bool key_down(const Keybind& k) { return k.key != ImGuiKey_None && ImGui::IsKeyDown(k.key) && mods_held(k.mods); }
bool key_pressed_kb(const Keybind& k) { return k.key != ImGuiKey_None && ImGui::IsKeyPressed(k.key, false) && mods_held(k.mods); }

void process_keybinds() {
    Context& c = ctx();
    // a capture ends when its chip is no longer drawn (popup closed, page changed, menu hidden)
    // (a chip in the menu: also when the menu closes; ts::ui::keybind chips live in host windows)
    if (c.capture_id && ((!c.open && c.capture_in_menu) || c.capture_seen < ImGui::GetFrameCount() - 1)) { c.capture_id = nullptr; c.capture_mod = ImGuiKey_None; }
    bool typing = ImGui::GetIO().WantTextInput;
    for (Setting& s : c.settings) {
        if (s.kind != Kind::Key) continue;
        const Keybind& k = *(Keybind*)s.ptr();
        if (k.mode == BindMode::Toggle && !typing && detail::key_pressed(&s)) s.latch = !s.latch;
    }
}

void begin_capture(const void* id) {
    Context& c = ctx();
    c.capture_id = id;
    c.capture_in_menu = c.in_menu;
    c.capture_frames = 0;
    c.capture_seen = ImGui::GetFrameCount();
    c.capture_mod = ImGuiKey_None;
}

static bool is_mod_key(ImGuiKey k) {
    return k == ImGuiKey_LeftCtrl || k == ImGuiKey_RightCtrl || k == ImGuiKey_LeftShift || k == ImGuiKey_RightShift ||
           k == ImGuiKey_LeftAlt || k == ImGuiKey_RightAlt || k == ImGuiKey_LeftSuper || k == ImGuiKey_RightSuper;
}

// Waits for a key. Modifiers held with it become part of the bind (Ctrl+Shift+X); a modifier
// pressed and released on its own binds that modifier. Esc cancels, Backspace clears.
int poll_capture(Keybind& kb, const void* id) {
    Context& c = ctx();
    if (c.capture_id != id) return 0;
    c.capture_seen = ImGui::GetFrameCount();
    if (++c.capture_frames < 3) return 0;
    auto done = [&] { c.capture_id = nullptr; c.capture_mod = ImGuiKey_None; };
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++) {
        ImGuiKey key = (ImGuiKey)k;
        if (key >= ImGuiKey_ReservedForModCtrl && key <= ImGuiKey_ReservedForModSuper) continue;
        if (key == ImGuiKey_MouseWheelX || key == ImGuiKey_MouseWheelY) continue;
        if (!ImGui::IsKeyPressed(key, false)) continue;
        if (key == ImGuiKey_Escape) { done(); return 0; }
        if (key == ImGuiKey_Backspace || key == ImGuiKey_Delete) { kb.key = ImGuiKey_None; kb.mods = 0; done(); return 1; }
        if (key == ImGuiKey_MouseLeft && !ImGui::IsItemHovered()) { done(); return 0; }   // clicking elsewhere cancels
        if (is_mod_key(key)) { c.capture_mod = key; continue; }
        kb.key = key;
        kb.mods = ImGui::GetIO().KeyMods & (ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiMod_Alt | ImGuiMod_Super);
        done();
        return 1;
    }
    if (c.capture_mod != ImGuiKey_None && !ImGui::IsKeyDown(c.capture_mod)) {
        kb.key = c.capture_mod;
        kb.mods = 0;
        done();
        return 1;
    }
    return 0;
}

// The text a key chip shows: the key, or while capturing "Press a key" / the held modifiers.
void key_chip_text(const Keybind& kb, const void* id, char* buf, size_t n) {
    if (ctx().capture_id != id) { key_label(kb, buf, n); return; }
    int held = ImGui::GetIO().KeyMods & ImGuiMod_Mask_;
    if (ctx().capture_mod != ImGuiKey_None || held) {
        Keybind preview(ImGuiKey_None, BindMode::Hold, held);
        char mods[48];
        key_label(preview, mods, sizeof mods);   // "Ctrl+Shift+"
        snprintf(buf, n, "%s...", preview.mods ? mods : "");
    } else snprintf(buf, n, "%s", ui_text("ui.press_key"));
}

// Draws a key chip whose right edge is at rt.x; returns its width. Click to capture; with modes,
// right-click picks hold / toggle / always. max_w > 0 caps the width: the mode goes first, then
// the key text is shortened with an ellipsis (the full text is in the tooltip).
float key_chip_ex(Keybind& kb, const void* id, ImVec2 rt, float h, bool compact, bool* changed, float max_w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool capturing = c.capture_id == id;
    char buf[64];
    key_chip_text(kb, id, buf, sizeof buf);
    const char* mode = kb.mode == BindMode::Hold ? ui_text("ui.mode_hold") : kb.mode == BindMode::Toggle ? ui_text("ui.mode_toggle") : "";
    bool show_mode = !compact && !capturing && kb.key != ImGuiKey_None && *mode && changed;
    float fs = compact ? c.fs - 1.5_dp : c.fs - 1_dp;
    float tw = text_size(c.body, fs, buf).x;
    float mw = show_mode ? text_size(c.body, fs - 1_dp, mode).x + 8_dp : 0.f;
    const float pad = compact ? 14_dp : 22_dp, min_w = compact ? 34_dp : 64_dp;
    float w = std::round(std::max(min_w, tw + mw + pad));
    bool squeezed = false;
    if (max_w > 0.f && w > max_w) {
        mw = 0.f; show_mode = false;
        w = std::round(std::max(std::min(min_w, max_w), std::min(tw + pad, max_w)));
        if (tw + pad > w) { tw = std::max(0.f, w - pad); squeezed = true; }
    }
    ImVec2 pa(rt.x - w, rt.y);
    ImGui::SetCursorScreenPos(pa);
    ImGui::PushID(id);
    bool clicked = ImGui::InvisibleButton("##key", ImVec2(w, h), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
    bool hov = ImGui::IsItemHovered();
    if (clicked && ImGui::IsMouseReleased(ImGuiMouseButton_Left) && !capturing) begin_capture(id);
    if (changed && ImGui::IsItemClicked(ImGuiMouseButton_Right)) { popup_open("##mode", true); c.right_consumed_frame = ImGui::GetFrameCount(); }
    if (capturing && poll_capture(kb, id) && changed) *changed = true;
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float cap = anim(ImGui::GetID("c"), capturing ? 1.f : 0.f, 16.f);
    float pulse = capturing ? 0.55f + 0.45f * std::sin((float)c.time * 7.f) : 1.f;
    field_frame(dl, pa, pa + ImVec2(w, h), hv, cap, 6_rd);
    ImVec4 tc = kb.key == ImGuiKey_None && !capturing ? T().faint : (capturing ? T().accent_text : mix(T().muted, T().text, 0.7f + 0.3f * hv));
    Box content = Box::at(ImVec2(std::round(pa.x + (w - tw - mw) * 0.5f), pa.y), ImVec2(tw + mw, h));
    text_in(dl, c.body, fs, content.take_left(tw), col(tc, pulse), buf);
    if (show_mode) text_in(dl, c.body, fs - 1_dp, content, col(T().faint), mode, AlignRight);
    if (squeezed && hov && !capturing) tip(true, id, buf);   // shortened: the tooltip shows it whole
    else tip(hov && !capturing, id, changed ? ui_text("ui.key_hint") : ui_text("ui.key_hint_short"));

    if (changed && begin_popup_anim("##mode", ImVec2(pa.x + w - 150_dp, pa.y + h + 6_dp), 150_dp, 5_dp, 3 * 30_dp - 2_dp)) {
        const char* names[] = {ui_text("ui.mode_hold"), ui_text("ui.mode_toggle"), ui_text("ui.mode_always")};
        for (int i = 0; i < 3; i++) {
            ImGui::PushID(i);
            ImVec2 ra = ImGui::GetCursorScreenPos();
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            const float rw = 140_dp, rh = 28_dp;
            if (ImGui::InvisibleButton("##m", ImVec2(rw, rh))) { kb.mode = (BindMode)i; *changed = true; popup_close_current(); }
            float rhv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 20.f);
            if (rhv > 0.f) pdl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(T().hover, rhv * 0.7f), 6_rd);
            bool sel = (int)kb.mode == i;
            text_in(pdl, c.body, c.fs - 0.5_dp, Box::at(ra + ImVec2(10_dp, 0.f), ImVec2(100_dp, rh)), col(sel ? T().accent_text : T().text), names[i]);
            if (sel) draw_check(pdl, ra + ImVec2(rw - 24_dp, 6_dp), 16_dp, 1.f, col(T().accent_text), 1.75f);
            ImGui::PopID();
        }
        end_popup_anim();
    }
    ImGui::PopID();
    return w;
}

// ---------------------------------------------------------------------------------------------
// Colour picker
// ---------------------------------------------------------------------------------------------
static ImVec4 hsv_to_rgb(float h, float s, float v, float a) {
    ImVec4 r(0, 0, 0, a);
    ImGui::ColorConvertHSVtoRGB(h, s, v, r.x, r.y, r.z);
    return r;
}

static void sync_hsv(float* hsv, const ImVec4& c) {
    float h, s, v;
    ImGui::ColorConvertRGBtoHSV(c.x, c.y, c.z, h, s, v);
    if (s > 0.0001f && v > 0.0001f) hsv[0] = h;
    if (v > 0.0001f) hsv[1] = s;
    hsv[2] = v;
}

// thin labelled slider used inside the picker (animation speed)
static bool mini_slider(const char* id, const char* label, float* v, float mn, float mx, const char* fmt, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = 26_dp, lw = 58_dp, vw = 40_dp;
    ImGui::InvisibleButton(id, ImVec2(w, h));
    bool act = ImGui::IsItemActive(), hov = ImGui::IsItemHovered();
    float tx0 = p.x + lw, tx1 = p.x + w - vw;
    bool changed = false;
    if (act) {
        float t = saturate((ImGui::GetIO().MousePos.x - tx0) / (tx1 - tx0));
        float nv = std::round((mn + (mx - mn) * t) * 10.f) / 10.f;
        if (nv != *v) { *v = nv; changed = true; }
    }
    float hv = anim(ImGui::GetID(id), (hov || act) ? 1.f : 0.f, 18.f);
    text_in(dl, c.body, c.fs - 1_dp, Box::at(p, ImVec2(lw, h)), col(T().muted), label);
    float cy = std::round(p.y + h * 0.5f), f = saturate((*v - mn) / (mx - mn));
    fill_rect(dl, ImVec2(tx0, cy - 2_dp), ImVec2(tx1, cy + 2_dp), col(raw(c.dark) ? T().hover : ImVec4(0.88f, 0.89f, 0.92f, 1.f)), 2_rd);
    dl->AddRectFilled(ImVec2(tx0, cy - 2_dp), ImVec2(tx0 + (tx1 - tx0) * f, cy + 2_dp), col(T().accent), 2_rd);
    ImVec2 kc(tx0 + (tx1 - tx0) * f, cy);
    dl->AddCircleFilled(kc, 6_dp + hv, col(T().accent));
    dl->AddCircleFilled(kc, 3.5_dp + hv, col(ImVec4(1, 1, 1, 1)));
    char b[24];
    snprintf(b, sizeof b, fmt, *v);
    text_in(dl, c.body, c.fs - 1_dp, Box(ImVec2(tx1, p.y), ImVec2(p.x + w, p.y + h)), col(T().text), b, AlignRight);
    return changed;
}

// Colours picked lately (newest first), for the picker's Palette tab.
static void remember_color(ImVec4 v) {
    auto& r = ctx().recent_colors;
    auto same = [&](const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c) == ImGui::ColorConvertFloat4ToU32(v); };
    r.erase(std::remove_if(r.begin(), r.end(), same), r.end());
    r.insert(r.begin(), v);
    if (r.size() > 8) r.resize(8);
}

// The user's saved swatches live beside the per-machine values (one #RRGGBBAA per line).
static std::filesystem::path swatches_path() { return local_path().parent_path() / ".swatches"; }
static std::vector<ImVec4>& saved_colors() {
    Context& c = ctx();
    if (!c.saved_colors_loaded) {
        c.saved_colors_loaded = true;
        std::vector<uint8_t> bytes;
        if (read_file(swatches_path(), bytes)) {
            std::string text(bytes.begin(), bytes.end()), line;
            for (size_t i = 0; i <= text.size(); i++) {
                if (i == text.size() || text[i] == '\n') {
                    Value v;
                    while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
                    if (!line.empty() && value_from_text(Kind::Color, line.c_str(), v) && c.saved_colors.size() < 16) c.saved_colors.push_back(v.c);
                    line.clear();
                } else line += text[i];
            }
        }
    }
    return c.saved_colors;
}
static void save_swatches() {
    std::string text;
    for (const ImVec4& c : saved_colors()) {
        Value v;
        v.kind = Kind::Color;
        v.c = c;
        text += value_to_text(v) + "\n";
    }
    write_file(swatches_path(), std::vector<uint8_t>(text.begin(), text.end()));
}

// A row of swatches; returns the index clicked (-1). right: set to the index right-clicked.
static int swatch_row(const char* id, const std::vector<ImVec4>& colors, float w, int* right = nullptr, bool add_button = false, bool* add = nullptr) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int per_row = 8;
    const float gap = 6_dp, s = std::floor((w - gap * (per_row - 1)) / per_row);
    int n = (int)colors.size() + (add_button ? 1 : 0);
    int clicked = -1;
    ImGui::PushID(id);
    ImVec2 p = ImGui::GetCursorScreenPos();
    for (int i = 0; i < n; i++) {
        ImVec2 a(p.x + (s + gap) * (i % per_row), p.y + (s + gap) * (i / per_row));
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        bool pressed = ImGui::InvisibleButton("##sw", ImVec2(s, s), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        bool hov = ImGui::IsItemHovered();
        float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
        ImGui::PopID();
        Box b = Box::at(a, ImVec2(s, s)).inset(-hv, -hv);
        if (i == (int)colors.size()) {   // the add button
            field_frame(dl, b.min, b.max, hv, 0.f, 6_rd);
            icon_in(dl, b, 13_dp, col(mix(T().muted, T().text, hv)), TS_ICON_PLUS);
            if (pressed && add) *add = true;
            if (hov) tip(true, &colors, ui_text("ui.save_color"));
            continue;
        }
        const ImVec4& c = colors[i];
        if (c.w < 0.999f) checker(dl, b.min, b.max, 6_rd, 4_dp);
        dl->AddRectFilled(b.min, b.max, col(c), 6_rd);
        dl->AddRect(b.min, b.max, col(T().border), 6_rd);
        if (pressed) {
            if (ImGui::IsMouseReleased(ImGuiMouseButton_Right)) { if (right) *right = i; }
            else clicked = i;
        }
        if (hov && right) tip(true, &colors[i], ui_text("ui.remove_color"));
    }
    int rows = (n + per_row - 1) / per_row;
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, rows > 0 ? rows * (s + gap) - gap : 0.f));
    ImGui::PopID();
    return clicked;
}

// The eyedropper: a screen-wide window over everything that waits for a click and samples the
// colour there through the app's function. Esc or a right click gives up.
static bool eyedropper_window(ImVec4* out) {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    ImGui::SetNextWindowPos(ImVec2(0, 0));
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("##ts_eyedropper", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoNav);
    ImGui::PopStyleVar();
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    bool picked = ImGui::InvisibleButton("##everywhere", io.DisplaySize);
    ImVec4 under(0, 0, 0, 1);
    bool readable = c.eyedropper && c.eyedropper(io.MousePos, &under);
    // a loupe by the cursor: the colour under it
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    ImVec2 m = io.MousePos, a = m + ImVec2(14_dp, 14_dp), b = a + ImVec2(30_dp, 30_dp);
    draw_shadow(dl, a, b, 8_dp, 0.8f, 0.4f);
    if (readable) dl->AddRectFilled(a, b, col(with_alpha(under, 1.f)), 8_dp);
    else checker(dl, a, b, 8_dp, 5_dp);
    dl->AddRect(a, b, col(ImVec4(1, 1, 1, 1)), 8_dp, 0, 2_dp);
    ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    ImGui::End();
    if (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { c.eyedropping = false; return false; }
    if (picked) {
        c.eyedropping = false;
        if (readable) { *out = with_alpha(under, 1.f); return true; }
    }
    return false;
}

void sync_picker_hsv(detail::ColorState& cs, const ImVec4& c) { cs.stop = 0; sync_hsv(cs.hsv[0], c); sync_hsv(cs.hsv[1], c); }

// Returns ColorEdit::Value when the colour changed, ColorEdit::Fx when its animation did.
static int picker(ColorEdit& e, detail::ColorState& cs) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = 216_dp;
    int changed = 0;
    ColorFx none;
    ColorFx& fx = e.fx ? *e.fx : none;
    bool has_fx = e.fx != nullptr;
    bool alpha = e.alpha;

    // Palette | Custom, and the eyedropper when the app can read the screen
    {
        const char* tabs[] = {ui_text("ui.palette"), ui_text("ui.custom")};
        ImVec2 sp = ImGui::GetCursorScreenPos();
        float tw = c.eyedropper ? w - 34_dp : w;
        c.color_tab = segment_control("##tab", tabs, 2, c.color_tab, sp, ImVec2(tw, 28_dp), c.fs - 2_dp);
        if (c.eyedropper) {
            ImGui::SetCursorScreenPos(ImVec2(sp.x + w - 28_dp, sp.y));
            if (ui::icon_button("##eyedrop", TS_ICON_PIPETTE, {.lit = c.eyedropping && c.eyedrop_owner == ImGui::GetID("##eyedrop"), .size = 28.f, .tooltip = ui_text("ui.eyedropper")})) {
                c.eyedropping = !c.eyedropping;
                c.eyedrop_owner = ImGui::GetID("##eyedrop");
            }
        }
        ImGui::SetCursorScreenPos(sp);
        ImGui::Dummy(ImVec2(w, 28_dp));
        ImGui::Dummy(ImVec2(1, 6_dp));
    }
    ImVec4 dropped;
    bool eyedropped = c.eyedropping && c.eyedrop_owner == ImGui::GetID("##eyedrop") && eyedropper_window(&dropped);

    // animation mode
    if (has_fx) {
        const char* modes[] = {ui_text("ui.fx_static"), ui_text("ui.fx_rainbow"), ui_text("ui.fx_pulse"), ui_text("ui.fx_gradient")};
        ImVec2 sp = ImGui::GetCursorScreenPos();
        int m = segment_control("##fxmode", modes, 4, fx.mode, sp, ImVec2(w, 28_dp), c.fs - 2_dp);
        ImGui::SetCursorScreenPos(sp);
        ImGui::Dummy(ImVec2(w, 28_dp));
        if (m != fx.mode) {
            fx.mode = m;
            if ((m == 2 || m == 3) && !fx.has_c2) { fx.c2 = e.c2_default; fx.has_c2 = true; }
            changed |= ColorEdit::Fx;
            if (m < 2) cs.stop = 0;
        }
        ImGui::Dummy(ImVec2(1, 6_dp));
    }
    bool two_stops = has_fx && (fx.mode == 2 || fx.mode == 3);
    if (!two_stops) cs.stop = 0;
    // which colour is edited: the base, or the second stop of a pulse / gradient
    ImVec4 base = *e.v;
    ImVec4 v = cs.stop == 1 ? fx.c2 : base;
    float* hsv = cs.hsv[cs.stop];

    if (two_stops) {   // two stop buttons: "From" / "To"
        ImVec2 sp = ImGui::GetCursorScreenPos();
        float bw = (w - 6_dp) * 0.5f, bh = 28_dp;
        for (int i = 0; i < 2; i++) {
            ImVec2 a(sp.x + i * (bw + 6_dp), sp.y);
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##stop", ImVec2(bw, bh)) && cs.stop != i) { cs.stop = i; sync_hsv(cs.hsv[i], i == 0 ? base : fx.c2); }
            float hv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
            ImGui::PopID();
            bool sel = cs.stop == i;
            field_frame(dl, a, a + ImVec2(bw, bh), hv, sel ? 1.f : 0.f, 6_rd);
            ImVec4 sc = i == 0 ? base : fx.c2;
            Box row = Box::at(a, ImVec2(bw, bh)).inset(6_dp, 0.f);
            Box sw = row.take_left(16_dp, 8_dp).left(16_dp, 16_dp);
            if (sc.w < 0.999f) checker(dl, sw.min, sw.max, 4_rd, 4_dp);
            dl->AddRectFilled(sw.min, sw.max, col(sc), 4_rd);
            dl->AddRect(sw.min, sw.max, col(T().border), 4_rd);
            text_in(dl, c.body, c.fs - 1_dp, row, col(sel ? T().text : T().muted), i == 0 ? ui_text("ui.fx_from") : ui_text("ui.fx_to"));
        }
        ImGui::SetCursorScreenPos(sp);
        ImGui::Dummy(ImVec2(w, bh));
        ImGui::Dummy(ImVec2(1, 6_dp));
    }

    bool edited = false;
    if (eyedropped) { v = with_alpha(dropped, alpha ? v.w : 1.f); sync_hsv(hsv, v); edited = true; remember_color(v); }
    if (c.color_tab == 0) {   // Palette: the theme's colours, recent ones and the user's own
        auto heading = [&](const char* key) {
            ImVec2 hp = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(w, 18_dp));
            text_in(ImGui::GetWindowDrawList(), c.bold, c.fs - 2.5_dp, Box::at(hp, ImVec2(w, 16_dp)), col(T().faint), ui_text(key));
        };
        auto pick = [&](ImVec4 nv) {
            if (!alpha) nv.w = 1.f;
            v = nv;
            sync_hsv(hsv, v);
            edited = true;
            remember_color(v);
        };
        const Theme& t = T();
        std::vector<ImVec4> theme = {t.accent, t.info, t.success, t.warning, t.danger, t.text, t.muted, t.surface};
        heading("ui.theme_colors");
        int k = swatch_row("##theme", theme, w);
        if (k >= 0) pick(with_alpha(theme[k], v.w));
        std::vector<ImVec4> recent = c.recent_colors;
        if (!recent.empty()) {
            ImGui::Dummy(ImVec2(1, 6_dp));
            heading("ui.recent_colors");
            if ((k = swatch_row("##recent", recent, w)) >= 0) pick(recent[k]);
        }
        ImGui::Dummy(ImVec2(1, 6_dp));
        heading("ui.saved_colors");
        std::vector<ImVec4> saved = saved_colors();
        int right = -1;
        bool add = false;
        if ((k = swatch_row("##saved", saved, w, &right, saved.size() < 16, &add)) >= 0) pick(saved[k]);
        if (add) { saved_colors().push_back(v); save_swatches(); }
        if (right >= 0 && right < (int)saved_colors().size()) { saved_colors().erase(saved_colors().begin() + right); save_swatches(); }
    }
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float sq_h = 150_dp;
    if (c.color_tab == 1) {   // Custom: saturation / value square, hue and alpha bars
    ImGui::InvisibleButton("##sv", ImVec2(w, sq_h));
    if (ImGui::IsItemDeactivated()) remember_color(hsv_to_rgb(hsv[0], hsv[1], hsv[2], v.w));
    if (ImGui::IsItemActive()) {
        ImVec2 m = ImGui::GetIO().MousePos;
        hsv[1] = saturate((m.x - p.x) / w);
        hsv[2] = 1.f - saturate((m.y - p.y) / sq_h);
        edited = true;
    }
    ImVec4 hue = hsv_to_rgb(hsv[0], 1.f, 1.f, 1.f);
    // white -> hue across, then transparent -> black down: two linear gradients on a real rounded rect
    ImVec2 q = p + ImVec2(w, sq_h);
    gradient_rect(dl, p, q, 8_rd, p, ImVec2(q.x, p.y), ImVec4(1, 1, 1, 1), hue);
    gradient_rect(dl, p, q, 8_rd, p, ImVec2(p.x, q.y), ImVec4(0, 0, 0, 0), ImVec4(0, 0, 0, 1));
    dl->AddRect(p, q, col(ImVec4(1, 1, 1, 0.06f)), 8_rd);
    ImVec2 cur(p.x + hsv[1] * w, p.y + (1.f - hsv[2]) * sq_h);
    dl->AddCircleFilled(cur, 7_dp, col(hsv_to_rgb(hsv[0], hsv[1], hsv[2], 1.f)));
    dl->AddCircle(cur, 7_dp, col(ImVec4(1, 1, 1, 1)), 0, 2_dp);
    dl->AddCircle(cur, 8_dp, col(ImVec4(0, 0, 0, 0.25f)));

    // hue bar
    ImGui::Dummy(ImVec2(1, 6_dp));
    ImVec2 hp = ImGui::GetCursorScreenPos();
    const float bh = 12_dp;
    ImGui::InvisibleButton("##hue", ImVec2(w, bh));
    // knobs travel inside the bar (inset by their radius) so they never hang over its ends
    const float kr = 7_dp, tw = w - kr * 2.f;
    if (ImGui::IsItemActive()) { hsv[0] = saturate((ImGui::GetIO().MousePos.x - hp.x - kr) / tw) * 0.9999f; edited = true; }
    if (ImGui::IsItemDeactivated()) remember_color(hsv_to_rgb(hsv[0], hsv[1], hsv[2], v.w));
    gradient_pill(dl, hp, hp + ImVec2(w, bh), [](float t) { return hsv_to_rgb(std::min(t, 0.9999f), 1.f, 1.f, 1.f); }, 96);
    float hx = hp.x + kr + hsv[0] * tw;
    dl->AddCircleFilled(ImVec2(hx, hp.y + bh * 0.5f), kr, col(hue));
    dl->AddCircle(ImVec2(hx, hp.y + bh * 0.5f), kr, col(ImVec4(1, 1, 1, 1)), 0, 2_dp);

    // alpha bar
    if (alpha) {
        ImGui::Dummy(ImVec2(1, 6_dp));
        ImVec2 ap = ImGui::GetCursorScreenPos();
        ImGui::InvisibleButton("##alpha", ImVec2(w, bh));
        if (ImGui::IsItemActive()) { v.w = saturate((ImGui::GetIO().MousePos.x - ap.x - kr) / tw); edited = true; }
        if (ImGui::IsItemDeactivated()) remember_color(v);
        checker(dl, ap, ap + ImVec2(w, bh), bh * 0.5f, 6_dp);
        ImVec4 solid = with_alpha(v, 1.f);
        gradient_pill(dl, ap, ap + ImVec2(w, bh), [solid](float t) { return with_alpha(solid, t); }, 32);
        float ax = ap.x + kr + v.w * tw;
        dl->AddCircleFilled(ImVec2(ax, ap.y + bh * 0.5f), kr, col(solid));
        dl->AddCircle(ImVec2(ax, ap.y + bh * 0.5f), kr, col(ImVec4(1, 1, 1, 1)), 0, 2_dp);
    }
    if (edited) v = hsv_to_rgb(hsv[0], hsv[1], hsv[2], v.w);
    }   // Custom

    // hex field + preview
    ImGui::Dummy(ImVec2(1, 8_dp));
    ImVec2 rp = ImGui::GetCursorScreenPos();
    const float fh = 28_dp;
    if (v.w < 0.999f) checker(dl, rp, rp + ImVec2(30_dp, fh), 6_rd, 6_dp);
    dl->AddRectFilled(rp, rp + ImVec2(30_dp, fh), col(v), 6_rd);
    dl->AddRect(rp, rp + ImVec2(30_dp, fh), col(T().border), 6_rd);
    char hexbuf[16];
    ImU32 u = ImGui::ColorConvertFloat4ToU32(v);
    if (alpha) snprintf(hexbuf, sizeof hexbuf, "#%02X%02X%02X%02X", u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF, u >> 24);
    else snprintf(hexbuf, sizeof hexbuf, "#%02X%02X%02X", u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF);
    ImVec2 fa = rp + ImVec2(38_dp, 0);
    bool fact = ImGui::GetActiveID() == ImGui::GetID("##hex");
    field_frame(dl, fa, fa + ImVec2(w - 38_dp, fh), 0.f, fact ? 1.f : 0.f, 6_rd);
    ImGui::SetCursorScreenPos(ImVec2(fa.x + 2_dp, text_top_for(c.body, c.fs, fa.y + fh * 0.5f) - 7_dp));
    ImGui::SetNextItemWidth(w - 42_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8_dp, 7_dp));
    push_text_colors(T().text, T().faint);
    bool hex_edited = ImGui::InputText("##hex", hexbuf, sizeof hexbuf, ImGuiInputTextFlags_CharsHexadecimal | ImGuiInputTextFlags_CharsUppercase | ImGuiInputTextFlags_AutoSelectAll);
    ImGui::PopStyleColor(2);
    if (hex_edited) {
        const char* h = hexbuf[0] == '#' ? hexbuf + 1 : hexbuf;
        size_t n = strlen(h);
        if (n == 6 || n == 8) {
            unsigned int r = 0, g = 0, b = 0, a = 255;
            sscanf(h, "%02x%02x%02x", &r, &g, &b);
            if (n == 8) sscanf(h + 6, "%02x", &a);
            v = ImVec4(r / 255.f, g / 255.f, b / 255.f, alpha ? a / 255.f : 1.f);
            sync_hsv(hsv, v);
            edited = true;
            remember_color(v);
        }
    }
    ImGui::PopStyleVar();

    if (edited) {
        if (cs.stop == 1) { fx.c2 = v; fx.has_c2 = true; changed |= ColorEdit::Fx; }
        else { *e.v = v; changed |= ColorEdit::Value; }
    }

    // animation speed (rainbow, pulse)
    if (has_fx && (fx.mode == 1 || fx.mode == 2)) {
        ImGui::Dummy(ImVec2(1, 6_dp));
        float sp = fx.speed;
        if (mini_slider("##fxspeed", ui_text("ui.fx_speed"), &sp, 0.1f, 3.f, "%.1fx", w)) { fx.speed = sp; changed |= ColorEdit::Fx; }
    }
    return changed;
}

// A swatch that opens the picker. id scopes the picker popup.
int color_button_core(ColorEdit& e, detail::ColorState& cs, const void* id, ImVec2 a, ImVec2 size) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(a);
    ImGui::PushID(id);
    if (ImGui::InvisibleButton("##sw", size)) {
        popup_toggle("##picker");
        cs.stop = 0;
        sync_hsv(cs.hsv[0], *e.v);
        sync_hsv(cs.hsv[1], e.fx && e.fx->has_c2 ? e.fx->c2 : e.c2_default);
    }
    float h = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
    float open = anim(ImGui::GetID("o"), popup_is_open("##picker") ? 1.f : 0.f, 18.f);
    swatch(dl, a, a + size, e.show0, e.show1, e.gradient, 6_dp, std::max(h, open));
    int changed = color_popup(e, cs, "##picker", Box(a, a + size));
    ImGui::PopID();
    return changed;
}

int color_popup(ColorEdit& e, detail::ColorState& cs, const char* id, Box anchor) {
    const float ppad = 12_dp;
    float pw = 216_dp + ppad * 2.f;
    ImVec2 pos(anchor.max.x - pw, anchor.max.y + 6_dp);
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    int mode = e.fx ? e.fx->mode : 0;
    float est = (e.alpha ? 268_dp : 250_dp) + 34_dp + (e.fx ? 34_dp : 0.f) + ((mode == 2 || mode == 3) ? 34_dp : 0.f) + ((mode == 1 || mode == 2) ? 32_dp : 0.f);
    if (pos.y + est + ppad * 2.f > disp.y) pos.y = std::max(4_dp, anchor.min.y - est - ppad * 2.f - 6_dp);   // flip above when there's no room below
    int changed = 0;
    if (begin_popup_anim(id, pos, pw, ppad, est)) {
        changed = picker(e, cs);
        end_popup_anim();
    }
    return changed;
}

// A colour setting's swatch: animated colours show live, edits go to the setting and its animation.
void color_button(Row* it, Setting* s, detail::ColorState& cs, ImVec2 a, ImVec2 size, bool alpha) {
    if (it && s == it->color) { it->swatch_min = a; it->swatch_max = a + size; }   // the right-click menu targets it
    ColorFx fx = color_fx(s);
    ColorEdit e;
    e.v = (ImVec4*)s->ptr();
    e.fx = s->fx ? &fx : nullptr;
    e.c2_default = fx_second_color(s);
    e.show0 = detail::live_color(s, 0.f);
    e.gradient = fx.mode == 3;
    e.show1 = e.gradient ? detail::live_color(s, 1.f) : e.show0;
    e.alpha = alpha;
    int changed = color_button_core(e, cs, s, a, size);
    if (changed & ColorEdit::Fx) set_color_fx(s, fx);
    if (changed & ColorEdit::Value) fire_changed(s);
}

// Switch or checkbox row. reserved: pixels kept free left of the switch for attachments the
// caller drew first (a toggle's colour swatch).
bool toggle_core(const RowSpec& rs, bool* vp, float w, bool checkbox, float reserved) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool& v = *vp;
    // a row's attachments sit before the switch: the reserve already keeps the label clear of them
    reserved = std::max(reserved, rs.label_reserve);
    RowSpec r = rs;
    r.label_reserve = 0.f;

    // attachments sit between the label and the switch and take their own clicks
    float right = p.x + w;
    float sw_w = checkbox ? 0.f : 36_dp;
    float ax = right - sw_w - (sw_w > 0.f ? 10_dp : 0.f) - reserved;

    bool clicked = false, hov = false, held = false;
    if (ax - p.x >= 1.f || checkbox) {
        ImGui::SetCursorScreenPos(p);
        clicked = ImGui::InvisibleButton("##row", ImVec2(std::max(1.f, ax - p.x), K_ROW));
        hov = ImGui::IsItemHovered();
        held = ImGui::IsItemActive();
        row_tip(r, hov);
    }
    if (!checkbox) {
        ImGui::SetCursorScreenPos(ImVec2(right - sw_w, p.y));
        clicked |= ImGui::InvisibleButton("##sw", ImVec2(sw_w, K_ROW));
        hov |= ImGui::IsItemHovered();
        held |= ImGui::IsItemActive();
    }
    if (clicked) v = !v;
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float on = anim(ImGui::GetID("on"), v ? 1.f : 0.f, 16.f);
    float pr = anim(ImGui::GetID("pr"), held ? 1.f : 0.f, 24.f);

    if (checkbox) {
        const float bs = 18_dp;
        ImVec2 ba(p.x, std::round(p.y + (K_ROW - bs) * 0.5f)), bb = ba + ImVec2(bs, bs);
        dl->AddRectFilled(ba, bb, col(mix(mix(T().raised, T().hover, hv * 0.6f), T().accent, on)), 5_rd);
        dl->AddRect(ba, bb, col(mix(mix(T().border, T().faint, hv * 0.6f), T().accent, on)), 5_rd);
        draw_check(dl, ba, bs, on, col(T().on_accent), 2.f);   // the tick draws itself in
        if (has_label(r) || has_tip(r) || r.item) row_label(dl, r, ImVec2(p.x + bs + 10_dp, p.y), K_ROW, hv, ax - p.x - bs - 10_dp);
    } else {
        if (has_label(r) || has_tip(r) || r.item) row_label(dl, r, p, K_ROW, hv, ax - p.x - 8_dp);
        const float th = 20_dp;
        ImVec2 ta(right - sw_w, std::round(p.y + (K_ROW - th) * 0.5f)), tb = ta + ImVec2(sw_w, th);
        ImVec4 off = raw(ctx().dark) ? mix(T().hover, T().faint, hv * 0.35f) : mix(ImVec4(0.82f, 0.84f, 0.87f, 1.f), ImVec4(0.74f, 0.76f, 0.80f, 1.f), hv);
        fill_rect(dl, ta, tb, col(mix(off, T().accent, on)), th * 0.5f);
        float kr = 7_dp;
        float stretch = pr * 4_dp;
        float kx0 = ta.x + 3_dp + (sw_w - 6_dp - kr * 2.f - stretch) * on;
        ImVec2 ka(kx0, ta.y + 3_dp), kb(kx0 + kr * 2.f + stretch, ta.y + 3_dp + kr * 2.f);
        dl->AddRectFilled(ka + ImVec2(0, 1_dp), kb + ImVec2(0, 1_dp), col(ImVec4(0, 0, 0, 0.22f)), kr);
        dl->AddRectFilled(ka, kb, col(mix(raw(ctx().dark) ? T().muted : ImVec4(1, 1, 1, 1), ImVec4(1, 1, 1, 1), on)), kr);
    }
    return clicked;
}

static std::string multi_summary(const std::vector<ui::Option>& options, uint64_t m) {
    std::string r;
    int n = 0;
    for (size_t i = 0; i < options.size() && i < 64; i++)
        if (!options[i].header && (m & (1ull << i))) { if (n++) r += ", "; r += options[i].label; }
    return r;
}

static bool pickable(const ui::Option& o) { return !o.header && o.enabled; }

// Combo row: a field that opens a list. One of sel (single choice) / mask (multi-select) is set.
// field_only: no label column, the field spans the row. opened: set when the field was clicked.
// The open list takes the keyboard: arrows, Home / End, Page Up / Down, Enter, typing to jump (short
// lists) or a search field (long ones).
bool combo_core(const RowSpec& r, int* sel, uint64_t* mask, const std::vector<ui::Option>& options, float w, bool field_only, ComboState& st, bool* opened) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool multi = mask != nullptr;
    bool changed = false;
    float fw = field_only ? w : std::min(std::max(w * 0.52f, 120_dp), 220_dp);
    ImVec2 fa(p.x + w - fw, p.y), fb(p.x + w, p.y + K_FIELD);
    const int n = (int)options.size();

    bool lhov = false;
    if (!field_only) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - fw - 8_dp), K_FIELD));
        lhov = ImGui::IsItemHovered();
        row_tip(r, lhov);
    }
    ImGui::SetCursorScreenPos(fa);
    if (ImGui::InvisibleButton("##field", ImVec2(fw, K_FIELD))) { popup_toggle("##list"); if (opened) *opened = true; }
    bool hov = ImGui::IsItemHovered();
    if (field_only) row_tip(r, hov);
    bool open = popup_is_open("##list");
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float op = anim(ImGui::GetID("o"), open ? 1.f : 0.f, 16.f);

    int cur = !multi && sel ? *sel : -1;
    int pickables = 0;
    for (auto& o : options) pickables += pickable(o) ? 1 : 0;
    const bool searchable = pickables > 10;

    if (!field_only) row_label(dl, r, p, K_FIELD, std::max(hv, lhov ? 1.f : 0.f), w - fw - 8_dp);
    field_frame(dl, fa, fb, hv, op);
    std::string shown;
    bool empty = false;
    const char* shown_icon = nullptr;
    if (multi) { shown = multi_summary(options, *mask); if (shown.empty()) { shown = ui_text("ui.none"); empty = true; } }
    else if (cur >= 0 && cur < n && !options[cur].header) { shown = options[cur].label; shown_icon = options[cur].icon; }
    else shown = "-";
    Box text_box(fa + ImVec2(11_dp, 0.f), ImVec2(fb.x - 28_dp, fb.y));
    if (shown_icon && *shown_icon) icon_in(dl, text_box.take_left(15_dp, 7_dp), 15_dp, col(T().muted), shown_icon);
    text_in(dl, c.body, c.fs - 0.5_dp, text_box, col(empty ? T().faint : T().text), shown.c_str());
    // chevron rotates as the list opens
    ImVec2 cc(fb.x - 16_dp, fa.y + K_FIELD * 0.5f);
    float ang = op * IM_PI;
    float cs = std::cos(ang), sn = std::sin(ang);
    ImVec2 pts[3] = {ImVec2(-4_dp, -2_dp), ImVec2(0.f, 2_dp), ImVec2(4_dp, -2_dp)};
    for (auto& q : pts) q = ImVec2(cc.x + q.x * cs - q.y * sn, cc.y + q.x * sn + q.y * cs);
    polyline(dl, pts, 3, col(mix(T().muted, T().text, hv)), 1.6_dp);

    // the list as it shows now: every option, or the search's matches (headings go while searching)
    if (open && !st.was_open) {
        st.search.clear();
        st.typed.clear();
        st.focus_search = searchable;
        st.hl = -1;
        if (!multi && cur >= 0 && cur < n && pickable(options[cur])) st.hl = cur;
        for (int i = 0; i < n && st.hl < 0; i++) if (pickable(options[i])) st.hl = i;
        st.scroll_to_hl = true;
    }
    st.was_open = open;
    std::vector<int> list;
    list.reserve(options.size());
    bool filtering = searchable && !st.search.empty();
    for (int i = 0; i < n; i++) {
        if (filtering && (options[i].header || fuzzy_score(options[i].label, st.search) < 0)) continue;
        list.push_back(i);
    }

    // the keyboard, while the list is open
    if (open) {
        auto at = [&](int opt) { for (int k = 0; k < (int)list.size(); k++) if (list[k] == opt) return k; return -1; };
        auto step = [&](int from, int dir) {
            for (int k = from + dir; k >= 0 && k < (int)list.size(); k += dir) if (pickable(options[list[k]])) return list[k];
            return -1;
        };
        auto steps = [&](int from_opt, int dir, int count) {
            int t = from_opt, kk = at(from_opt);
            for (int i = 0; i < count; i++) { int nx = step(kk, dir); if (nx < 0) break; t = nx; kk = at(nx); }
            return t;
        };
        int k = at(st.hl);
        if (k < 0) { st.hl = step(-1, 1); k = at(st.hl); }
        int to = -1;
        if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) to = step(k, 1);
        else if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) to = step(k < 0 ? (int)list.size() : k, -1);
        else if (ImGui::IsKeyPressed(ImGuiKey_Home) && !searchable) to = step(-1, 1);
        else if (ImGui::IsKeyPressed(ImGuiKey_End) && !searchable) to = step((int)list.size(), -1);
        else if (ImGui::IsKeyPressed(ImGuiKey_PageDown)) to = steps(st.hl, 1, 8);
        else if (ImGui::IsKeyPressed(ImGuiKey_PageUp)) to = steps(st.hl, -1, 8);
        if (to >= 0) { st.hl = to; st.scroll_to_hl = true; }
        bool pick = st.hl >= 0 && st.hl < n && at(st.hl) >= 0 && pickable(options[st.hl]) &&
                    (ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter) || (!searchable && ImGui::IsKeyPressed(ImGuiKey_Space)));
        if (pick) {
            if (multi) { if (st.hl < 64) *mask ^= (1ull << st.hl); }
            else { *sel = st.hl; ctx().popups[ImGui::GetID("##list")].open = false; }
            changed = true;
        }
        // typing jumps to the next option that starts with what was typed (short lists; long ones search)
        ImGuiIO& io = ImGui::GetIO();
        if (!searchable && !io.InputQueueCharacters.empty()) {
            double now = ImGui::GetTime();
            if (now - st.typed_at > 0.8) st.typed.clear();
            st.typed_at = now;
            for (ImWchar ch : io.InputQueueCharacters) {
                if (ch <= 32) continue;
                char u[5] = {};
                ImTextCharToUtf8(u, ch);
                st.typed += u;
            }
            std::string want = fold_text(st.typed).text;
            // "aaa": cycle through the options starting with a
            bool same = want.size() > 1 && want.find_first_not_of(want[0]) == std::string::npos;
            if (same) want = want.substr(0, 1);
            if (!want.empty()) {
                bool fresh = st.typed.size() <= 1 || same;   // a new letter moves on; a longer prefix may stay
                for (int s = fresh ? 1 : 0; s <= n; s++) {
                    int i = ((st.hl < 0 ? 0 : st.hl) + s) % std::max(n, 1);
                    if (!pickable(options[i])) continue;
                    if (fold_text(options[i].label).text.rfind(want, 0) == 0) { st.hl = i; st.scroll_to_hl = true; break; }
                }
            }
        }
    }

    const float row_h = 28_dp, row_step = 30_dp, head_step = 26_dp, sep_step = 11_dp, search_h = 36_dp;
    float list_h = 0.f;
    for (int i : list) list_h += !options[i].header ? row_step : options[i].label.empty() ? sep_step : head_step;
    if (list.empty()) list_h = row_step;
    const float max_h = 8 * row_step;
    bool scroll = list_h > max_h;
    float est = std::min(list_h, max_h) - 2_dp + (searchable ? search_h : 0.f);
    if (begin_popup_anim("##list", ImVec2(fa.x, fb.y + 6_dp), fw, 5_dp, est)) {
        float iw = fw - 10_dp;
        if (searchable) {   // the search field, focused when the list opens
            ImDrawList* sdl = ImGui::GetWindowDrawList();
            ImVec2 sa = ImGui::GetCursorScreenPos();
            Box sb = Box::at(sa, ImVec2(iw, 30_dp));
            field_frame(sdl, sb.min, sb.max, 0.f, 1.f, 7_rd);
            icon_in(sdl, Box::at(sa + ImVec2(8_dp, 0.f), ImVec2(14_dp, 30_dp)), 14_dp, col(T().faint), TS_ICON_SEARCH);
            ImGui::SetCursorScreenPos(ImVec2(sa.x + 24_dp, text_top_for(c.body, c.fs, sa.y + 15_dp) - 6_dp));
            ImGui::SetNextItemWidth(iw - 28_dp);
            if (st.focus_search) { ImGui::SetKeyboardFocusHere(); st.focus_search = false; }
            push_text_colors(T().text, T().faint);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4_dp, 6_dp));
            ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
            char buf[128];
            snprintf(buf, sizeof buf, "%s", st.search.c_str());
            if (ImGui::InputTextWithHint("##search", ui_text("ui.search"), buf, sizeof buf)) { st.search = buf; st.hl = -1; st.scroll_to_hl = true; }
            ImGui::PopStyleColor(3);
            ImGui::PopStyleVar();
            ImGui::SetCursorScreenPos(ImVec2(sa.x, sa.y + search_h));
        }
        if (scroll) ImGui::BeginChild("##scroll", ImVec2(iw, max_h), 0, 0);
        if (list.empty()) {
            ImVec2 ra = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(iw, row_h));
            text_in(ImGui::GetWindowDrawList(), c.body, c.fs - 0.5_dp, Box::at(ra + ImVec2(10_dp, 0.f), ImVec2(iw - 20_dp, row_h)), col(T().faint), ui_text("ui.no_matches"));
        }
        ImGuiIO& io = ImGui::GetIO();
        for (int i : list) {
            const ui::Option& o = options[i];
            ImGui::PushID(i);
            ImVec2 ra = ImGui::GetCursorScreenPos();
            float rw = scroll ? iw - 10_dp : iw;
            ImDrawList* rdl = ImGui::GetWindowDrawList();
            if (o.header) {
                if (o.label.empty()) {
                    ImGui::Dummy(ImVec2(rw, sep_step));
                    float y = std::round(ra.y + sep_step * 0.5f);
                    rdl->AddLine(ImVec2(ra.x + 6_dp, y), ImVec2(ra.x + rw - 6_dp, y), col(T().border), 1_dp);
                } else {
                    ImGui::Dummy(ImVec2(rw, head_step));
                    text_in(rdl, c.bold, c.fs - 2_dp, Box(ImVec2(ra.x + 10_dp, ra.y + 4_dp), ImVec2(ra.x + rw - 10_dp, ra.y + head_step)), col(T().faint), o.label.c_str());
                }
                ImGui::PopID();
                continue;
            }
            bool is_sel = multi ? i < 64 && ((*mask >> i) & 1ull) != 0 : cur == i;
            if (!o.enabled) ImGui::BeginDisabled();
            if (ImGui::InvisibleButton("##o", ImVec2(rw, row_h))) {
                if (multi) { if (i < 64) *mask ^= (1ull << i); }
                else { *sel = i; popup_close_current(); }
                changed = true;
            }
            if (!o.enabled) ImGui::EndDisabled();
            if (o.enabled && ImGui::IsItemHovered() && (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f)) st.hl = i;
            if (st.scroll_to_hl && st.hl == i) { if (scroll) ImGui::SetScrollHereY(0.5f); st.scroll_to_hl = false; }
            float rh = anim(ImGui::GetID("h"), st.hl == i ? 1.f : 0.f, 22.f);
            float rs = anim(ImGui::GetID("s"), is_sel ? 1.f : 0.f, 18.f);
            if (rh > 0.f) rdl->AddRectFilled(ra, ra + ImVec2(rw, row_h), col(T().hover, rh * 0.7f), 6_rd);
            float tx = ra.x + 10_dp;
            ImVec4 tc = o.enabled ? mix(T().text, T().accent_text, multi ? 0.f : rs) : T().faint;
            if (multi) {
                ImVec2 ba(ra.x + 9_dp, ra.y + 7_dp), bb = ba + ImVec2(14_dp, 14_dp);
                float a = o.enabled ? 1.f : 0.5f;
                rdl->AddRectFilled(ba, bb, col(mix(T().raised, T().accent, rs), a), 4_rd);
                rdl->AddRect(ba, bb, col(mix(T().border, T().accent, rs), a), 4_rd);
                draw_check(rdl, ba, 14_dp, rs, col(T().on_accent), 1.75f);
                tx += 22_dp;
            }
            if (o.icon && *o.icon) {
                icon_in(rdl, Box::at(ImVec2(tx, ra.y), ImVec2(15_dp, row_h)), 15_dp, col(o.enabled ? mix(T().muted, T().accent_text, multi ? 0.f : rs) : T().faint), o.icon);
                tx += 22_dp;
            }
            Box tb(ImVec2(tx, ra.y), ImVec2(ra.x + rw - 28_dp, ra.y + row_h));
            if (filtering) highlight_spans(rdl, c.body, c.fs - 0.5_dp, tb, o.label.c_str(), st.search.c_str());
            text_in(rdl, c.body, c.fs - 0.5_dp, tb, col(tc), o.label.c_str());
            if (!multi) draw_check(rdl, ImVec2(ra.x + rw - 24_dp, ra.y + 6_dp), 16_dp, rs, col(T().accent_text), 1.75f);
            ImGui::PopID();
        }
        if (scroll) ImGui::EndChild();
        end_popup_anim();
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
    return changed;
}

// Key row: label, and a chip on the right (click to capture; right-click picks hold / toggle / always).
// Every key bound in the menu (keybind rows, the menu key, value binds), collected once a frame:
// two rows may share a key on purpose, so a shared key is only pointed out, never refused.
struct BoundKey { const void* id; Keybind key; std::string label; };
static const std::vector<BoundKey>& bound_keys() {
    static std::vector<BoundKey> list;
    static int frame = -1;
    if (frame == ImGui::GetFrameCount()) return list;
    frame = ImGui::GetFrameCount();
    list.clear();
    Context& c = ctx();
    for (auto& tab : c.tabs)
        for (auto& sub : tab->subs_)
            for (auto& g : sub->groups_)
                for (auto& it : g->items_) {
                    if (!it->s) continue;
                    if (it->s->kind == Kind::Key && ((Keybind*)it->s->ptr())->key != ImGuiKey_None)
                        list.push_back({it->s, *(Keybind*)it->s->ptr(), it->label});
                    if (it->s->vb)
                        for (const ValueBind& b : it->s->vbinds)
                            if (b.key.key != ImGuiKey_None) list.push_back({&b, b.key, it->label + "  " + format_value(*it, b.value)});
                }
    return list;
}
static bool same_key(const Keybind& a, const Keybind& b) { return a.key == b.key && a.mods == b.mods; }

std::vector<std::string> key_conflicts(const Keybind& k, const void* id) {
    std::vector<std::string> out;
    if (k.key == ImGuiKey_None) return out;
    for (const BoundKey& b : bound_keys())
        if (b.id != id && same_key(b.key, k)) out.push_back(b.label);
    return out;
}

bool key_row_core(const RowSpec& r, Keybind* k, const void* id, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool labelled = has_label(r) || r.item;
    bool hov = false;
    if (labelled) {
        ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - 110_dp), K_FIELD));
        hov = ImGui::IsItemHovered();
        row_tip(r, hov);
    }
    bool changed = false;
    // the chip grows with the key text but leaves the label room (it shortens the text past that)
    float max_kw = labelled ? std::max(64_dp, std::round(w * 0.55f)) : w;
    float kw = key_chip_ex(*k, id, ImVec2(p.x + w, p.y + 3_dp), 26_dp, false, &changed, max_kw);
    // a bound key gets an x before the chip while the row is hovered (unbinding without capturing)
    bool row_hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(p, p + ImVec2(w, K_FIELD));
    if (k->key != ImGuiKey_None && labelled && ctx().capture_id != id) {
        ImVec2 xa(p.x + w - kw - 26_dp, p.y + (K_FIELD - 22_dp) * 0.5f);
        ImGui::SetCursorScreenPos(xa);
        bool clicked = ImGui::InvisibleButton("##clear", ImVec2(22_dp, 22_dp));
        bool xh = ImGui::IsItemHovered();
        float show = anim(ImGui::GetID("clr"), row_hov ? 1.f : 0.f, 18.f), xhv = anim(ImGui::GetID("clrh"), xh ? 1.f : 0.f, 20.f);
        if (show > 0.01f) {
            if (xhv > 0.f) dl->AddRectFilled(xa, xa + ImVec2(22_dp, 22_dp), col(with_alpha(T().danger, 0.14f), xhv * show), 6_rd);
            icon_centered(dl, xa + ImVec2(11_dp, 11_dp), 12_dp, col(mix(T().faint, T().danger, xhv), show), TS_ICON_X);
            if (xh) tip(true, (const void*)(uintptr_t)ImGui::GetItemID(), ui_text("ui.clear"));
        }
        if (clicked && show > 0.5f) { *k = Keybind(ImGuiKey_None, k->mode); changed = true; }
        kw += 26_dp;
    }
    // the same key on another row: a warning sign (both keep working; the user may want that)
    std::vector<std::string> others = ctx().capture_id == id ? std::vector<std::string>() : key_conflicts(*k, id);
    if (!others.empty()) {
        std::string list;
        for (const std::string& o : others) list += (list.empty() ? "" : ", ") + o;
        if (changed && k->key != ImGuiKey_None) {   // just bound: say so once
            char title[96];
            key_label(*k, title, sizeof title);
            shell::notify(std::string(title) + " - " + ui_text("ui.key_shared"), list, shell::Toast::Warning);
        }
        if (labelled) {
            ImVec2 wa(p.x + w - kw - 22_dp, p.y + (K_FIELD - 20_dp) * 0.5f);
            ImGui::SetCursorScreenPos(wa);
            ImGui::InvisibleButton("##shared", ImVec2(20_dp, 20_dp));
            icon_centered(dl, wa + ImVec2(10_dp, 10_dp), 13_dp, col(T().warning), TS_ICON_ALERT_TRIANGLE);
            if (ImGui::IsItemHovered()) {
                std::string tipt = std::string(ui_text("ui.key_also")) + " " + list;
                tip(true, (const void*)(uintptr_t)ImGui::GetItemID(), tipt.c_str());
            }
            kw += 22_dp;
        }
    }
    if (labelled) row_label(dl, r, p, K_FIELD, hov ? 1.f : 0.f, w - kw - 8_dp);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
    return changed;
}

struct InputCallbackData {
    std::string* s = nullptr;          // resized as the text grows (nullptr: a fixed buffer)
    const std::string* allow = nullptr;
};

static int input_callback(ImGuiInputTextCallbackData* d) {
    InputCallbackData* cd = (InputCallbackData*)d->UserData;
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize && cd->s) {
        cd->s->resize((size_t)d->BufTextLen);
        d->Buf = (char*)cd->s->c_str();
    }
    if (d->EventFlag == ImGuiInputTextFlags_CallbackCharFilter && cd->allow && !cd->allow->empty()) {
        char u[5] = {};
        ImTextCharToUtf8(u, d->EventChar);
        if (cd->allow->find(u) == std::string::npos) return 1;   // not allowed: dropped
    }
    return 0;
}

// a small icon button inside a field (clear, reveal); true when clicked
static bool field_icon_button(const char* id, const char* icon, Box b, const char* tooltip = nullptr) {
    ImGui::SetCursorScreenPos(b.min);
    bool clicked = ImGui::InvisibleButton(id, b.size());
    bool hov = ImGui::IsItemHovered();
    float hv = anim(ImGui::GetItemID(), hov ? 1.f : 0.f, 18.f);
    icon_in(ImGui::GetWindowDrawList(), b, 14_dp, col(mix(T().faint, T().text, hv)), icon);
    if (tooltip) tip(hov, (const void*)(uintptr_t)ImGui::GetItemID(), tooltip);
    return clicked;
}

// Text field row: label on the left (if any), the field on the right; without a label the field spans the row.
bool input_core(const RowSpec& r, std::string* sp, const ui::InputOpts& o, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool labelled = has_label(r);
    float fw = labelled ? std::min(std::max(w * 0.52f, 120_dp), 220_dp) : w;
    std::string& s = *sp;
    std::string problem = o.validate ? o.validate(s) : std::string();
    bool invalid = !problem.empty();
    if (labelled) row_label(dl, r, p, K_FIELD, 0.f, w - fw - 8_dp);
    ImVec2 fa(p.x + w - fw, p.y);
    ImGuiID id = ImGui::GetID("##in");
    bool act = ImGui::GetActiveID() == id;
    float ac = anim(ImGui::GetID("a"), act ? 1.f : 0.f, 18.f);
    float bad = anim(ImGui::GetID("bad"), invalid ? 1.f : 0.f, 16.f);
    Box field_box(fa, fa + ImVec2(fw, K_FIELD));
    field_frame(dl, field_box.min, field_box.max, 0.f, ac);
    if (bad > 0.f) stroke_rect(dl, field_box.min, field_box.max, col(T().danger, bad), 8_rd, 1.5_dp);
    rigid_begin(dl, &field_box);   // right-to-left layout: the field moves, its text reads the right way
    bool changed = false;
    // what sits inside the field: an icon at the start; clear, reveal and the problem at the end
    Box inner = field_box.inset(1_dp, 0.f);
    if (o.icon && *o.icon) icon_in(dl, inner.take_left(26_dp), 14_dp, col(T().faint), o.icon);
    bool* reveal = o.password ? ImGui::GetStateStorage()->GetBoolRef(ImGui::GetID("##reveal"), false) : nullptr;
    if (o.password && field_icon_button("##eye", *reveal ? TS_ICON_EYE_OFF : TS_ICON_EYE, inner.take_right(26_dp))) *reveal = !*reveal;
    if (o.clear_button && !s.empty() && field_icon_button("##clear", TS_ICON_X, inner.take_right(26_dp), ui_text("ui.clear"))) {
        s.clear();
        changed = true;
    }
    if (invalid) {
        Box ib = inner.take_right(24_dp);
        icon_in(dl, ib, 14_dp, col(T().danger), TS_ICON_CIRCLE_ALERT);
        tip(ImGui::IsMouseHoveringRect(ib.min, ib.max), (const void*)(uintptr_t)(id + 1), problem.c_str());
    }
    float text_y = text_top_for(c.body, c.fs, fa.y + K_FIELD * 0.5f);
    ImGui::SetCursorScreenPos(ImVec2(inner.min.x, text_y - 7_dp));
    ImGui::SetNextItemWidth(std::max(1.f, inner.w()));
    push_text_colors(T().text, T().faint);
    ImGuiInputTextFlags flags = (o.on_enter ? ImGuiInputTextFlags_EnterReturnsTrue : 0);
    if (o.password && !*reveal) flags |= ImGuiInputTextFlags_Password;
    if (!o.allow.empty()) flags |= ImGuiInputTextFlags_CallbackCharFilter;
    // a hint in a right-to-left script is drawn here, shaped and ordered (ImGui draws its own as is)
    const char* hint = o.hint.empty() ? nullptr : o.hint.c_str();
    bool own_hint = hint && has_rtl(hint, nullptr);
    if (own_hint && s.empty()) add_text(dl, c.body, c.fs, ImVec2(inner.min.x + ImGui::GetStyle().FramePadding.x, text_y), col(T().faint), hint);
    InputCallbackData cd;
    cd.allow = &o.allow;
    bool edited;
    if (o.max_length > 0) {   // a fixed buffer: ImGui stops at its size (typing and pasting)
        std::vector<char> buf((size_t)o.max_length + 1, 0);
        memcpy(buf.data(), s.data(), std::min(s.size(), (size_t)o.max_length));
        edited = ImGui::InputTextWithHint("##in", hint && !own_hint ? hint : "", buf.data(), buf.size(), flags, input_callback, &cd);
        std::string now(buf.data());
        if (now != s) s = now;
    } else {
        cd.s = &s;
        edited = ImGui::InputTextWithHint("##in", hint && !own_hint ? hint : "", (char*)s.c_str(), s.capacity() + 1, flags | ImGuiInputTextFlags_CallbackResize, input_callback, &cd);
    }
    changed |= edited;
    ImGui::PopStyleColor(2);
    bool fhov = ImGui::IsItemHovered();
    if (invalid && fhov) tip(true, (const void*)(uintptr_t)(id + 1), problem.c_str());
    else row_tip(r, fhov);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
    rigid_end();
    return changed;
}

} // namespace ts
