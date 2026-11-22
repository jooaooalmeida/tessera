// Tessera widgets. Each item reserves exactly item_height() and draws itself with ImDrawList.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

#define K_ROW (30_dp)      // toggles, checkboxes
#define K_FIELD (32_dp)    // combos, colours, keybinds, inputs
#define K_SLIDER (44_dp)

// ---------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------
static const Theme& T() { return ctx().theme; }

static bool is_enabled(Item& it) { return !it.enabled || it.enabled(); }
bool item_visible(Item& it) { return !it.visible || it.visible(); }

static float badge_w(Item& it) { return it.badge.empty() ? 0.f : std::round(text_w(ctx().bold, ctx().fs - 4_dp, it.badge.c_str()) + 10_dp) + 6_dp; }
static bool has_binds(Item& it) {
    return (it.s && it.s->vb && !it.s->vbinds.empty()) || (it.bind && ((Keybind*)it.bind->ptr())->key != ImGuiKey_None);
}
static bool binds_lit(Item& it) {
    if (it.s && it.s->overridden) return true;
    if (it.bind && ((Keybind*)it.bind->ptr())->key != ImGuiKey_None && ((Keybind*)it.bind->ptr())->mode != BindMode::Always) return detail::key_active(it.bind);
    return false;
}

// A built-in item's row: its label, tooltip and decorations.
static RowSpec item_row(Item& it) {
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
static float label_tail(Item& it) { return label_tail(item_row(it)); }

// Label on the left of a row; max_w clips long labels before they reach the control.
void row_label(ImDrawList* dl, const RowSpec& r, ImVec2 p, float h, float hover, float max_w) {
    Context& c = ctx();
    const char* label = r.label ? r.label : "";
    float lw = text_w(c.body, c.fs, label);
    float shown_w = std::max(0.f, std::min(lw, max_w - label_tail(r)));
    Box lb = Box::at(p, ImVec2(shown_w, h));
    if (r.item) highlight_matches(dl, c.body, c.fs, lb, label);   // the menu's search
    text_in(dl, c.body, c.fs, lb, col(mix(mix(T().text, T().muted, 0.12f), T().text, hover)), label);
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
        Item& it = *r.item;
        float on = anim(it.uid ^ 0xB1Du, binds_lit(it) ? 1.f : 0.f, 18.f);
        icon_centered(dl, ImVec2(x + 12_dp, cy), c.fs - 2_dp, col(mix(T().faint, T().accent_text, on)), TS_ICON_KEYBOARD);
        x += 18_dp;
    }
    if (r.item && !r.item->badge.empty()) draw_badge(dl, ImVec2(x + 6_dp, cy), r.item->badge.c_str());
}
void label_text(ImDrawList* dl, Item& it, ImVec2 p, float h, float hover, float max_w) { row_label(dl, item_row(it), p, h, hover, max_w); }

static void row_tip(const RowSpec& r, bool hovered) { if (has_tip(r)) tip(hovered, r.key, r.tooltip); }
static void tooltip_for(Item& it, bool hovered) { tip(hovered, &it, it.tooltip.c_str()); }

static int fmt_decimals(const std::string& fmt) {
    size_t p = fmt.find('.');
    if (p == std::string::npos || p + 1 >= fmt.size()) return -1;
    return std::isdigit((unsigned char)fmt[p + 1]) ? fmt[p + 1] - '0' : -1;
}

// Round to the precision the user can see, so configs stay small and values look like what's shown.
static float quantize(float v, const std::string& fmt) {
    int d = fmt_decimals(fmt);
    if (d < 0) return v;
    float m = std::pow(10.f, (float)d);
    return std::round(v * m) / m;
}

void field_frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float hover, float active, float rounding) {
    if (rounding < 0.f) rounding = 8_dp;
    dl->AddRectFilled(a, b, col(mix(T().raised, T().hover, hover * 0.6f)), rounding);
    dl->AddRect(a, b, col(mix(T().border, T().accent, active * 0.85f)), rounding);
}

// A colour swatch showing what the colour does: animated colours animate, gradients show both stops.
static void swatch(ImDrawList* dl, ImVec2 a, ImVec2 b, ImVec4 c0, ImVec4 c1, bool gradient, float rounding, float hover) {
    if (c0.w < 0.999f || c1.w < 0.999f) checker(dl, a, b, rounding, 6_dp);
    if (gradient) gradient_rect(dl, a, b, rounding, a, ImVec2(b.x, a.y), with_alpha(c0, c0.w * style_alpha_for(c0)), with_alpha(c1, c1.w * style_alpha_for(c1)));
    else dl->AddRectFilled(a, b, col(c0), rounding);
    dl->AddRect(a, b, col(mix(T().border, T().text, hover * 0.35f)), rounding);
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
bool popups_visible() { for (auto& kv : ctx().popups) if (kv.second.open || kv.second.t > 0.f) return true; return false; }

// The window shared by every popup: fades and slides in from `slide` (an offset, eased away),
// stays on top, and closes on a press outside it (and outside its opener and the popups opened
// from it) or Esc. measuring: drawn invisibly, without input, to measure its content once.
bool popup_window(ImGuiID gid, PopupState& st, ImVec2 pos, ImVec2 size, float pad, ImVec2 slide, bool measuring) {
    Context& c = ctx();
    float e = measuring ? 0.f : ease_out(st.t);
    char name[32];
    snprintf(name, sizeof name, "##tspop%08X", gid);
    float travel = motion_px(1.f - e);
    ImGui::SetNextWindowPos(ImVec2(std::round(pos.x + slide.x * travel), std::round(pos.y + slide.y * travel)));
    ImGui::SetNextWindowSize(size);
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
        bool capturing = c.capture_id != nullptr;
        if ((pressed && !inside && !on_opener && !capturing) || (ImGui::IsKeyPressed(ImGuiKey_Escape) && !capturing)) st.open = false;
    }

    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->PushClipRectFullScreen();   // the shadow lives outside the window
    draw_shadow(dl, wp, wp + ws, 10_dp, 0.9f, 0.45f);
    dl->PopClipRect();
    dl->AddRectFilled(wp, wp + ws, panel_col(mix(T().surface, T().raised, raw(c.dark) ? 0.5f : 0.f)), 10_dp);
    dl->AddRect(wp, wp + ws, panel_col(T().border), 10_dp);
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
    ImGui::PopStyleVar(3);
    pop_fade();
    if (restyle) {   // a popover drawn outside ts::render() pushed Tessera's style and font
        pop_style();
        if (c.body) ImGui::PopFont();
    }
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
    ImVec4 fg;
    if (danger) {
        dl->AddRectFilled(a + inset, b - inset, col(with_alpha(T().danger, 0.14f + 0.10f * h)), 8_dp);
        dl->AddRect(a + inset, b - inset, col(with_alpha(T().danger, 0.45f)), 8_dp);
        fg = T().danger;
    } else if (primary) {
        dl->AddRectFilled(a + inset, b - inset, col(mix(T().accent, ImVec4(1, 1, 1, 1), h * 0.12f)), 8_dp);
        fg = T().on_accent;
    } else {
        field_frame(dl, a + inset, b - inset, h, 0.f);
        fg = mix(T().muted, T().text, 0.55f + 0.45f * h);
    }
    // icon + label centred as one group
    bool has_icon = icon && *icon, has_label = label && *label;
    float iw = has_icon ? 16_dp : 0.f, gap = has_icon && has_label ? 7_dp : 0.f;
    float lw = has_label ? text_w(c.body, c.fs - 0.5_dp, label) : 0.f;
    float gw = std::min(iw + gap + lw, size.x - 12_dp);
    Box group = Box::at(ImVec2(std::round(a.x + (size.x - gw) * 0.5f), a.y), ImVec2(gw, size.y));
    if (has_icon) icon_in(dl, group.take_left(iw, gap), 15_dp, col(fg), icon);
    if (has_label) text_in(dl, c.body, c.fs - 0.5_dp, group, col(fg), label);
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
    if (hv > 0.f) dl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(danger ? with_alpha(T().danger, 0.12f) : T().hover, danger ? hv : hv * 0.7f), 6_dp);
    ImVec4 fg = !enabled ? T().faint : danger ? T().danger : mix(mix(T().muted, T().text, 0.7f), T().text, hv);
    if (checked && !danger && enabled) fg = T().accent_text;
    if (has_icon) icon_centered(dl, ra + ImVec2(16_dp, rh * 0.5f), 14_dp, col(fg), icon);
    Box rb(ra + ImVec2(lead, 0.f), ra + ImVec2(rw - 10_dp, rh));
    if (reserve_check) {
        Box ck = rb.take_right(20_dp, 6_dp);
        if (checked) draw_check(dl, ImVec2(ck.min.x + 2_dp, ra.y + 7_dp), 16_dp, 1.f, col(T().accent_text), 1.75f);
    }
    if (has_hint) text_in(dl, c.body, c.fs - 2_dp, rb.take_right(hint_w - 8_dp, 8_dp), col(T().faint), hint, AlignRight);
    text_in(dl, c.body, c.fs - 0.5_dp, rb, col(fg), label);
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

// Draws a key chip whose right edge is at rt.x; returns its width. Click to capture; with modes,
// right-click picks hold / toggle / always.
float key_chip_ex(Keybind& kb, const void* id, ImVec2 rt, float h, bool compact, bool* changed) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    bool capturing = c.capture_id == id;
    char buf[64];
    if (capturing) {
        if (c.capture_mod != ImGuiKey_None || (ImGui::GetIO().KeyMods & ImGuiMod_Mask_)) {
            Keybind preview(ImGuiKey_None, BindMode::Hold, ImGui::GetIO().KeyMods & ImGuiMod_Mask_);
            char mods[48];
            key_label(preview, mods, sizeof mods);   // "Ctrl+Shift+"
            snprintf(buf, sizeof buf, "%s...", preview.mods ? mods : "");
        } else snprintf(buf, sizeof buf, "%s", ui_text("ui.press_key"));
    } else key_label(kb, buf, sizeof buf);
    const char* mode = kb.mode == BindMode::Hold ? ui_text("ui.mode_hold") : kb.mode == BindMode::Toggle ? ui_text("ui.mode_toggle") : "";
    bool show_mode = !compact && !capturing && kb.key != ImGuiKey_None && *mode && changed;
    float fs = compact ? c.fs - 1.5_dp : c.fs - 1_dp;
    float tw = text_size(c.body, fs, buf).x;
    float mw = show_mode ? text_size(c.body, fs - 1_dp, mode).x + 8_dp : 0.f;
    float w = std::round(std::max(compact ? 34_dp : 64_dp, tw + mw + (compact ? 14_dp : 22_dp)));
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
    field_frame(dl, pa, pa + ImVec2(w, h), hv, cap, 6_dp);
    ImVec4 tc = kb.key == ImGuiKey_None && !capturing ? T().faint : (capturing ? T().accent_text : mix(T().muted, T().text, 0.7f + 0.3f * hv));
    Box content = Box::at(ImVec2(std::round(pa.x + (w - tw - mw) * 0.5f), pa.y), ImVec2(tw + mw, h));
    text_in(dl, c.body, fs, content.take_left(tw), col(tc, pulse), buf);
    if (show_mode) text_in(dl, c.body, fs - 1_dp, content, col(T().faint), mode, AlignRight);
    tip(hov && !capturing, id, changed ? ui_text("ui.key_hint") : ui_text("ui.key_hint_short"));

    if (changed && begin_popup_anim("##mode", ImVec2(pa.x + w - 150_dp, pa.y + h + 6_dp), 150_dp, 5_dp, 3 * 30_dp - 2_dp)) {
        const char* names[] = {ui_text("ui.mode_hold"), ui_text("ui.mode_toggle"), ui_text("ui.mode_always")};
        for (int i = 0; i < 3; i++) {
            ImGui::PushID(i);
            ImVec2 ra = ImGui::GetCursorScreenPos();
            ImDrawList* pdl = ImGui::GetWindowDrawList();
            const float rw = 140_dp, rh = 28_dp;
            if (ImGui::InvisibleButton("##m", ImVec2(rw, rh))) { kb.mode = (BindMode)i; *changed = true; popup_close_current(); }
            float rhv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 20.f);
            if (rhv > 0.f) pdl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(T().hover, rhv * 0.7f), 6_dp);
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
    dl->AddRectFilled(ImVec2(tx0, cy - 2_dp), ImVec2(tx1, cy + 2_dp), col(raw(c.dark) ? T().hover : ImVec4(0.88f, 0.89f, 0.92f, 1.f)), 2_dp);
    dl->AddRectFilled(ImVec2(tx0, cy - 2_dp), ImVec2(tx0 + (tx1 - tx0) * f, cy + 2_dp), col(T().accent), 2_dp);
    ImVec2 kc(tx0 + (tx1 - tx0) * f, cy);
    dl->AddCircleFilled(kc, 6_dp + hv, col(T().accent));
    dl->AddCircleFilled(kc, 3.5_dp + hv, col(ImVec4(1, 1, 1, 1)));
    char b[24];
    snprintf(b, sizeof b, fmt, *v);
    text_in(dl, c.body, c.fs - 1_dp, Box(ImVec2(tx1, p.y), ImVec2(p.x + w, p.y + h)), col(T().text), b, AlignRight);
    return changed;
}

// Returns ColorEdit::Value when the colour changed, ColorEdit::Fx when its animation did.
static int picker(ColorEdit& e, ControlState& cs) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float w = 216_dp;
    int changed = 0;
    ColorFx none;
    ColorFx& fx = e.fx ? *e.fx : none;
    bool has_fx = e.fx != nullptr;
    bool alpha = e.alpha;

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
            field_frame(dl, a, a + ImVec2(bw, bh), hv, sel ? 1.f : 0.f, 6_dp);
            ImVec4 sc = i == 0 ? base : fx.c2;
            Box row = Box::at(a, ImVec2(bw, bh)).inset(6_dp, 0.f);
            Box sw = row.take_left(16_dp, 8_dp).left(16_dp, 16_dp);
            if (sc.w < 0.999f) checker(dl, sw.min, sw.max, 4_dp, 4_dp);
            dl->AddRectFilled(sw.min, sw.max, col(sc), 4_dp);
            dl->AddRect(sw.min, sw.max, col(T().border), 4_dp);
            text_in(dl, c.body, c.fs - 1_dp, row, col(sel ? T().text : T().muted), i == 0 ? ui_text("ui.fx_from") : ui_text("ui.fx_to"));
        }
        ImGui::SetCursorScreenPos(sp);
        ImGui::Dummy(ImVec2(w, bh));
        ImGui::Dummy(ImVec2(1, 6_dp));
    }

    ImVec2 p = ImGui::GetCursorScreenPos();
    // saturation / value square
    const float sq_h = 150_dp;
    ImGui::InvisibleButton("##sv", ImVec2(w, sq_h));
    bool edited = false;
    if (ImGui::IsItemActive()) {
        ImVec2 m = ImGui::GetIO().MousePos;
        hsv[1] = saturate((m.x - p.x) / w);
        hsv[2] = 1.f - saturate((m.y - p.y) / sq_h);
        edited = true;
    }
    ImVec4 hue = hsv_to_rgb(hsv[0], 1.f, 1.f, 1.f);
    // white -> hue across, then transparent -> black down: two linear gradients on a real rounded rect
    ImVec2 q = p + ImVec2(w, sq_h);
    gradient_rect(dl, p, q, 8_dp, p, ImVec2(q.x, p.y), ImVec4(1, 1, 1, 1), hue);
    gradient_rect(dl, p, q, 8_dp, p, ImVec2(p.x, q.y), ImVec4(0, 0, 0, 0), ImVec4(0, 0, 0, 1));
    dl->AddRect(p, q, col(ImVec4(1, 1, 1, 0.06f)), 8_dp);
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
        checker(dl, ap, ap + ImVec2(w, bh), bh * 0.5f, 6_dp);
        ImVec4 solid = with_alpha(v, 1.f);
        gradient_pill(dl, ap, ap + ImVec2(w, bh), [solid](float t) { return with_alpha(solid, t); }, 32);
        float ax = ap.x + kr + v.w * tw;
        dl->AddCircleFilled(ImVec2(ax, ap.y + bh * 0.5f), kr, col(solid));
        dl->AddCircle(ImVec2(ax, ap.y + bh * 0.5f), kr, col(ImVec4(1, 1, 1, 1)), 0, 2_dp);
    }
    if (edited) v = hsv_to_rgb(hsv[0], hsv[1], hsv[2], v.w);

    // hex field + preview
    ImGui::Dummy(ImVec2(1, 8_dp));
    ImVec2 rp = ImGui::GetCursorScreenPos();
    const float fh = 28_dp;
    if (v.w < 0.999f) checker(dl, rp, rp + ImVec2(30_dp, fh), 6_dp, 6_dp);
    dl->AddRectFilled(rp, rp + ImVec2(30_dp, fh), col(v), 6_dp);
    dl->AddRect(rp, rp + ImVec2(30_dp, fh), col(T().border), 6_dp);
    char hexbuf[16];
    ImU32 u = ImGui::ColorConvertFloat4ToU32(v);
    if (alpha) snprintf(hexbuf, sizeof hexbuf, "#%02X%02X%02X%02X", u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF, u >> 24);
    else snprintf(hexbuf, sizeof hexbuf, "#%02X%02X%02X", u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF);
    ImVec2 fa = rp + ImVec2(38_dp, 0);
    bool fact = ImGui::GetActiveID() == ImGui::GetID("##hex");
    field_frame(dl, fa, fa + ImVec2(w - 38_dp, fh), 0.f, fact ? 1.f : 0.f, 6_dp);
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
int color_button_core(ColorEdit& e, ControlState& cs, const void* id, ImVec2 a, ImVec2 size) {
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
    const float ppad = 12_dp;
    float pw = 216_dp + ppad * 2.f;
    ImVec2 pos(a.x + size.x - pw, a.y + size.y + 6_dp);
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    int mode = e.fx ? e.fx->mode : 0;
    float est = (e.alpha ? 268_dp : 250_dp) + (e.fx ? 34_dp : 0.f) + ((mode == 2 || mode == 3) ? 34_dp : 0.f) + ((mode == 1 || mode == 2) ? 32_dp : 0.f);
    if (pos.y + est + ppad * 2.f > disp.y) pos.y = std::max(4_dp, a.y - est - ppad * 2.f - 6_dp);   // flip above when there's no room below
    int changed = 0;
    if (begin_popup_anim("##picker", pos, pw, ppad, est)) {
        changed = picker(e, cs);
        end_popup_anim();
    }
    ImGui::PopID();
    return changed;
}

// A colour setting's swatch: animated colours show live, edits go to the setting and its animation.
static void color_button(Item& it, Setting* s, ImVec2 a, ImVec2 size, bool alpha) {
    if (s == it.color) { it.swatch_min = a; it.swatch_max = a + size; }   // the right-click menu targets it
    ColorFx fx = color_fx(s);
    ColorEdit e;
    e.v = (ImVec4*)s->ptr();
    e.fx = s->fx ? &fx : nullptr;
    e.c2_default = fx_second_color(s);
    e.show0 = detail::live_color(s, 0.f);
    e.gradient = fx.mode == 3;
    e.show1 = e.gradient ? detail::live_color(s, 1.f) : e.show0;
    e.alpha = alpha;
    int changed = color_button_core(e, it.cs, s, a, size);
    if (changed & ColorEdit::Fx) set_color_fx(s, fx);
    if (changed & ColorEdit::Value) fire_changed(s);
}

// ---------------------------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------------------------
float item_height(Item& it, float width) {
    switch (it.type) {
    case IT_Toggle: case IT_Checkbox: return K_ROW;
    case IT_SliderF: case IT_SliderI: case IT_Range: return K_SLIDER;
    case IT_Combo: case IT_Multi: case IT_Color: case IT_Key: case IT_Input: case IT_ComboText: return K_FIELD;
    case IT_Select: return 24_dp + std::min((int)it.options.size(), it.rows) * 30_dp + 8_dp;
    case IT_Button: return 34_dp;
    case IT_Text: return ctx().body->CalcTextSizeA(ctx().fs - 1_dp, FLT_MAX, width, it.label.c_str()).y + 2_dp;
    case IT_Separator: return 9_dp;
    case IT_Custom: return it.last_h;
    case IT_Segmented: return segmented_height(it, width);
    case IT_Curve: return 20_dp + 6_dp + 132_dp;
    case IT_List: return list_height(it);
    case IT_Preview: return dp(it.height);
    case IT_Control: return std::round(dp(it.control_opts.height > 0.f ? it.control_opts.height : 32.f));
    }
    return K_ROW;
}

// Switch or checkbox row. reserved: pixels kept free left of the switch for attachments the
// caller drew first (a toggle's colour swatch).
bool toggle_core(const RowSpec& r, bool* vp, float w, bool checkbox, float reserved) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool& v = *vp;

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
        dl->AddRectFilled(ba, bb, col(mix(mix(T().raised, T().hover, hv * 0.6f), T().accent, on)), 5_dp);
        dl->AddRect(ba, bb, col(mix(mix(T().border, T().faint, hv * 0.6f), T().accent, on)), 5_dp);
        draw_check(dl, ba, bs, on, col(T().on_accent), 2.f);   // the tick draws itself in
        if (has_label(r) || has_tip(r) || r.item) row_label(dl, r, ImVec2(p.x + bs + 10_dp, p.y), K_ROW, hv, ax - p.x - bs - 10_dp);
    } else {
        if (has_label(r) || has_tip(r) || r.item) row_label(dl, r, p, K_ROW, hv, ax - p.x - 8_dp);
        const float th = 20_dp;
        ImVec2 ta(right - sw_w, std::round(p.y + (K_ROW - th) * 0.5f)), tb = ta + ImVec2(sw_w, th);
        ImVec4 off = raw(ctx().dark) ? mix(T().hover, T().faint, hv * 0.35f) : mix(ImVec4(0.82f, 0.84f, 0.87f, 1.f), ImVec4(0.74f, 0.76f, 0.80f, 1.f), hv);
        dl->AddRectFilled(ta, tb, col(mix(off, T().accent, on)), th * 0.5f);
        float kr = 7_dp;
        float stretch = pr * 4_dp;
        float kx0 = ta.x + 3_dp + (sw_w - 6_dp - kr * 2.f - stretch) * on;
        ImVec2 ka(kx0, ta.y + 3_dp), kb(kx0 + kr * 2.f + stretch, ta.y + 3_dp + kr * 2.f);
        dl->AddRectFilled(ka + ImVec2(0, 1_dp), kb + ImVec2(0, 1_dp), col(ImVec4(0, 0, 0, 0.22f)), kr);
        dl->AddRectFilled(ka, kb, col(mix(raw(ctx().dark) ? T().muted : ImVec4(1, 1, 1, 1), ImVec4(1, 1, 1, 1), on)), kr);
    }
    return clicked;
}

static void draw_toggle(Item& it, float w, bool checkbox) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    float reserved = 0.f;
    if (it.color) {   // the swatch first: it takes its own clicks
        float sw_w = checkbox ? 0.f : 36_dp;
        float ax = p.x + w - sw_w - (sw_w > 0.f ? 10_dp : 0.f) - 24_dp;
        color_button(it, it.color, ImVec2(ax, p.y + 6_dp), ImVec2(24_dp, 18_dp), it.color_alpha);
        reserved = 30_dp;
        ImGui::SetCursorScreenPos(p);
    }
    if (toggle_core(item_row(it), (bool*)it.s->ptr(), w, checkbox, reserved)) fire_changed(it.s);
}

static void slider_track(ImDrawList* dl, ImVec2 a, float w, float f0, float f1) {
    const float th = 4_dp;
    ImVec2 ta(a.x, a.y - th * 0.5f), tb(a.x + w, a.y + th * 0.5f);
    dl->AddRectFilled(ta, tb, col(raw(ctx().dark) ? T().hover : ImVec4(0.88f, 0.89f, 0.92f, 1.f)), th * 0.5f);
    if (f1 > f0) dl->AddRectFilled(ImVec2(a.x + w * f0, ta.y), ImVec2(a.x + w * f1, tb.y), col(T().accent), th * 0.5f);
}

static void slider_knob(ImDrawList* dl, ImVec2 c, float hv, float act) {
    float halo = std::max(hv * 0.6f, act);
    if (halo > 0.f) dl->AddCircleFilled(c, 7_dp + 5_dp * halo, col(T().accent, 0.18f * halo));
    float r = 7_dp + act * 1_dp;
    dl->AddCircleFilled(c + ImVec2(0, 1_dp), r, col(ImVec4(0, 0, 0, 0.25f)));
    dl->AddCircleFilled(c, r, col(T().accent));
    dl->AddCircleFilled(c, r - 2.5_dp, col(ImVec4(1, 1, 1, 1)));
}

static float slider_step(int kind, const char* fmt, float mn, float mx) {
    if (kind == SliderInt) return 1.f;
    int d = fmt_decimals(fmt);
    return d >= 0 ? std::pow(10.f, (float)-d) : (mx - mn) / 100.f;
}

// Slider row: label and value on top (click the value to type one), track below. Range sliders
// have two knobs. compact: no label row, just the track (the value shows as a tooltip).
bool slider_core(const RowSpec& r, int kind, void* vp, float mn, float mx, const char* fmt, ControlState& st, float w, bool compact) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool is_int = kind == SliderInt;
    bool is_range = kind == SliderRange;
    float* fv = (float*)vp;
    int* iv = (int*)vp;
    ImVec2* rv = (ImVec2*)vp;
    const float label_h = compact ? 0.f : 20_dp;
    const float total_h = compact ? K_SLIDER - 20_dp : K_SLIDER;
    bool changed = false;

    char buf[64];
    if (is_range) {
        char a[24], b[24];
        snprintf(a, sizeof a, fmt, rv->x);
        snprintf(b, sizeof b, fmt, rv->y);
        snprintf(buf, sizeof buf, "%s - %s", a, b);
    } else if (is_int) snprintf(buf, sizeof buf, fmt, *iv);
    else snprintf(buf, sizeof buf, fmt, *fv);
    float vw = text_size(c.body, c.fs - 0.5_dp, buf).x;

    auto begin_edit = [&] {
        if (compact) return;
        st.editing = true;
        if (is_int) snprintf(st.edit_buf, sizeof st.edit_buf, "%d", *iv);
        else {
            int d = std::max(0, fmt_decimals(fmt));
            snprintf(st.edit_buf, sizeof st.edit_buf, "%.*f", d, *fv);
        }
    };
    auto commit = [&](float v) {
        if (is_int) {
            int nv = (int)clampf((float)std::lround(v), mn, mx);
            if (nv != *iv) { *iv = nv; changed = true; }
        } else {
            float nv = clampf(quantize(v, fmt), mn, mx);
            if (nv != *fv) { *fv = nv; changed = true; }
        }
    };

    // value label: click it to type a value
    bool was_editing = st.editing;
    bool val_hov = false;
    if (!is_range && !was_editing && !compact) {
        ImGui::SetCursorScreenPos(ImVec2(p.x + w - vw - 8_dp, p.y));
        if (ImGui::InvisibleButton("##val", ImVec2(vw + 8_dp, label_h))) begin_edit();
        val_hov = ImGui::IsItemHovered();
        tip(val_hov, &st.edit_buf, ui_text("ui.type_value"));
    }

    // track
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + label_h));
    ImGui::InvisibleButton("##track", ImVec2(w, total_h - label_h));
    bool hov = ImGui::IsItemHovered() || ImGui::IsItemActive();
    bool act = ImGui::IsItemActive();
    if (compact) tip(hov, &st, buf, true);   // no label row: the value shows while hovered or dragged
    else row_tip(r, hov);
    const float pad = 7_dp, tw = w - pad * 2.f;
    float mouse_f = saturate((ImGui::GetIO().MousePos.x - (p.x + pad)) / tw);
    float mouse_v = mn + (mx - mn) * mouse_f;
    if (ImGui::IsItemActivated() && is_range) {
        st.handle = std::fabs(mouse_v - rv->x) <= std::fabs(mouse_v - rv->y) ? 0 : 1;
        if (rv->x == rv->y) st.handle = mouse_v > rv->y ? 1 : 0;
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !is_range) begin_edit();
    if (act) {
        if (is_range) {
            ImVec2& rr = *rv;
            float q = quantize(mouse_v, fmt);
            if (st.handle == 0) { float nv = std::min(q, rr.y); changed |= nv != rr.x; rr.x = nv; }
            else { float nv = std::max(q, rr.x); changed |= nv != rr.y; rr.y = nv; }
        } else commit(mouse_v);
    }
    // arrow keys nudge a hovered slider (Shift = 10 steps)
    bool row_hov = ImGui::IsMouseHoveringRect(p, p + ImVec2(w, total_h)) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (row_hov && !st.editing && !is_range && !ImGui::GetIO().WantTextInput && !c.search[0]) {
        float step = slider_step(kind, fmt, mn, mx) * (ImGui::GetIO().KeyShift ? 10.f : 1.f);
        float cur = is_int ? (float)*iv : *fv;
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow)) commit(cur + step);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) commit(cur - step);
    }
    float hv = anim(ImGui::GetID("h"), hov || row_hov ? 1.f : 0.f, 18.f);
    float ac = anim(ImGui::GetID("a"), act ? 1.f : 0.f, 20.f);
    float vh = anim(ImGui::GetID("vh"), val_hov ? 1.f : 0.f, 20.f);

    if (!compact) {
        row_label(dl, r, p, label_h, hv, w - vw - 16_dp);
        if (!st.editing) {
            Box vb(ImVec2(p.x + w - vw, p.y), ImVec2(p.x + w, p.y + label_h));
            if (vh > 0.f) dl->AddRectFilled(vb.min - ImVec2(6_dp, 1_dp), vb.max + ImVec2(6_dp, 1_dp), col(T().hover, vh * 0.8f), 5_dp);
            float lit = r.lit ? 1.f : std::max(ac, std::max(hv * 0.5f, vh));
            text_in(dl, c.body, c.fs - 0.5_dp, vb, col(mix(T().muted, T().accent_text, lit)), buf, AlignRight);
        }
    }

    float ty = std::round(p.y + label_h + (total_h - label_h) * 0.5f);
    ImVec2 ta(p.x + pad, ty);
    if (is_range) {
        float f0 = anim(ImGui::GetID("f0"), saturate((rv->x - mn) / (mx - mn)), 28.f);
        float f1 = anim(ImGui::GetID("f1"), saturate((rv->y - mn) / (mx - mn)), 28.f);
        slider_track(dl, ta, tw, f0, f1);
        slider_knob(dl, ImVec2(ta.x + tw * f0, ty), hv, act && st.handle == 0 ? ac : 0.f);
        slider_knob(dl, ImVec2(ta.x + tw * f1, ty), hv, act && st.handle == 1 ? ac : 0.f);
    } else {
        float val = is_int ? (float)*iv : *fv;
        float f = anim(ImGui::GetID("f"), saturate((val - mn) / (mx - mn)), 28.f);
        slider_track(dl, ta, tw, 0.f, f);
        slider_knob(dl, ImVec2(ta.x + tw * f, ty), hv, ac);
    }

    // inline value editor: a compact field in place of the value, same height as the label row
    if (st.editing) {
        const float eh = 24_dp;
        float ew = std::max(72_dp, vw + 28_dp);
        ImVec2 ea(std::round(p.x + w - ew), std::round(p.y + (label_h - eh) * 0.5f));
        dl->AddRectFilled(ea, ea + ImVec2(ew, eh), col(T().raised), 6_dp);
        stroke_rect(dl, ea, ea + ImVec2(ew, eh), col(T().accent), 6_dp, 1.f);
        dl->AddRectFilled(ea - ImVec2(3_dp, 3_dp), ea + ImVec2(ew + 3_dp, eh + 3_dp), col(T().accent, 0.12f), 9_dp);
        const float epad = 4_dp;
        ImGui::SetCursorScreenPos(ImVec2(ea.x, text_top_for(c.body, c.fs, ea.y + eh * 0.5f) - epad));
        ImGui::SetNextItemWidth(ew);
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8_dp, epad));
        ImGui::PushStyleVar(ImGuiStyleVar_FrameBorderSize, 0.f);
        if (!was_editing) ImGui::SetKeyboardFocusHere();
        push_text_colors(T().text, T().faint);
        bool done = ImGui::InputText("##edit", st.edit_buf, sizeof st.edit_buf, ImGuiInputTextFlags_CharsDecimal | ImGuiInputTextFlags_EnterReturnsTrue | ImGuiInputTextFlags_AutoSelectAll);
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(2);
        bool cancel = ImGui::IsItemActive() && ImGui::IsKeyPressed(ImGuiKey_Escape);
        bool lost = was_editing && !ImGui::IsItemActive();
        if (cancel) st.editing = false;
        else if (done || lost) {
            st.editing = false;
            if (st.edit_buf[0]) commit((float)atof(st.edit_buf));
        }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, total_h));
    return changed;
}

static void draw_slider(Item& it, float w) {
    int kind = it.type == IT_SliderI ? SliderInt : it.type == IT_Range ? SliderRange : SliderFloat;
    float mn = kind == SliderInt ? (float)it.imin : it.fmin, mx = kind == SliderInt ? (float)it.imax : it.fmax;
    if (slider_core(item_row(it), kind, it.s->ptr(), mn, mx, it.fmt.c_str(), it.cs, w, false)) fire_changed(it.s);
}

static std::string multi_summary(const std::vector<std::string>& options, uint64_t m) {
    std::string r;
    int n = 0;
    for (size_t i = 0; i < options.size(); i++)
        if (m & (1ull << i)) { if (n++) r += ", "; r += options[i]; }
    return r;
}

// Combo row: a field that opens a list. One of sel (single choice) / mask (multi-select) is set.
// field_only: no label column, the field spans the row. opened: set when the field was clicked.
bool combo_core(const RowSpec& r, int* sel, uint64_t* mask, const std::vector<std::string>& options, float w, bool field_only, bool* opened) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool multi = mask != nullptr;
    bool changed = false;
    float fw = field_only ? w : std::min(std::max(w * 0.52f, 120_dp), 220_dp);
    ImVec2 fa(p.x + w - fw, p.y), fb(p.x + w, p.y + K_FIELD);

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

    if (!field_only) row_label(dl, r, p, K_FIELD, std::max(hv, lhov ? 1.f : 0.f), w - fw - 8_dp);
    field_frame(dl, fa, fb, hv, op);
    std::string shown;
    bool empty = false;
    if (multi) { shown = multi_summary(options, *mask); if (shown.empty()) { shown = ui_text("ui.none"); empty = true; } }
    else shown = (cur >= 0 && cur < (int)options.size()) ? options[cur] : "-";
    text_in(dl, c.body, c.fs - 0.5_dp, Box(fa + ImVec2(11_dp, 0.f), ImVec2(fb.x - 28_dp, fb.y)), col(empty ? T().faint : T().text), shown.c_str());
    // chevron rotates as the list opens
    ImVec2 cc(fb.x - 16_dp, fa.y + K_FIELD * 0.5f);
    float ang = op * IM_PI;
    float cs = std::cos(ang), sn = std::sin(ang);
    ImVec2 pts[3] = {ImVec2(-4_dp, -2_dp), ImVec2(0.f, 2_dp), ImVec2(4_dp, -2_dp)};
    for (auto& q : pts) q = ImVec2(cc.x + q.x * cs - q.y * sn, cc.y + q.x * sn + q.y * cs);
    polyline(dl, pts, 3, col(mix(T().muted, T().text, hv)), 1.6_dp);

    const int max_rows = 8;
    const float row_h = 28_dp, row_step = 30_dp;
    if (begin_popup_anim("##list", ImVec2(fa.x, fb.y + 6_dp), fw, 5_dp, std::min((int)options.size(), max_rows) * row_step - 2_dp)) {
        float iw = fw - 10_dp;
        bool scroll = (int)options.size() > max_rows;
        if (scroll) ImGui::BeginChild("##scroll", ImVec2(iw, max_rows * row_step), 0, 0);
        for (size_t i = 0; i < options.size(); i++) {
            ImGui::PushID((int)i);
            ImVec2 ra = ImGui::GetCursorScreenPos();
            float rw = scroll ? iw - 10_dp : iw;
            bool is_sel = multi ? ((*mask >> i) & 1ull) != 0 : cur == (int)i;
            if (ImGui::InvisibleButton("##o", ImVec2(rw, row_h))) {
                if (multi) *mask ^= (1ull << i);
                else { *sel = (int)i; popup_close_current(); }
                changed = true;
            }
            ImDrawList* rdl = ImGui::GetWindowDrawList();
            float rh = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
            float rs = anim(ImGui::GetID("s"), is_sel ? 1.f : 0.f, 18.f);
            if (rh > 0.f) rdl->AddRectFilled(ra, ra + ImVec2(rw, row_h), col(T().hover, rh * 0.7f), 6_dp);
            float tx = ra.x + 10_dp;
            if (multi) {
                ImVec2 ba(ra.x + 9_dp, ra.y + 7_dp), bb = ba + ImVec2(14_dp, 14_dp);
                rdl->AddRectFilled(ba, bb, col(mix(T().raised, T().accent, rs)), 4_dp);
                rdl->AddRect(ba, bb, col(mix(T().border, T().accent, rs)), 4_dp);
                draw_check(rdl, ba, 14_dp, rs, col(T().on_accent), 1.75f);
                tx += 22_dp;
            }
            text_in(rdl, c.body, c.fs - 0.5_dp, Box(ImVec2(tx, ra.y), ImVec2(ra.x + rw - 28_dp, ra.y + row_h)), col(mix(T().text, T().accent_text, multi ? 0.f : rs)), options[i].c_str());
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

static void draw_combo(Item& it, float w) {
    Context& c = ctx();
    bool opened = false;
    if (it.type == IT_ComboText) {   // a string value picked from a refreshed list (files): edited as an index
        if (it.refresh && it.rescan.due(c.files_epoch)) it.refresh(it.options, it.values);
        std::string& sv = *(std::string*)it.s->ptr();
        int cur = -1;
        for (size_t i = 0; i < it.values.size(); i++) if (it.values[i] == sv) cur = (int)i;
        if (combo_core(item_row(it), &cur, nullptr, it.options, w, false, &opened) && cur >= 0 && cur < (int)it.values.size()) {
            sv = it.values[cur];
            fire_changed(it.s);
        }
    } else if (it.type == IT_Multi) {
        if (combo_core(item_row(it), nullptr, (uint64_t*)it.s->ptr(), it.options, w, false, &opened)) fire_changed(it.s);
    } else {
        if (combo_core(item_row(it), (int*)it.s->ptr(), nullptr, it.options, w, false, &opened)) fire_changed(it.s);
    }
    if (opened) it.rescan.epoch = -1;
}

static void draw_select(Item& it, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    label_text(dl, it, p, 20_dp, 0.f, w);
    int rows = std::min((int)it.options.size(), it.rows);
    const float step = 30_dp, rh = 28_dp;
    ImVec2 la(p.x, p.y + 24_dp), lb(p.x + w, la.y + rows * step + 8_dp);
    dl->AddRectFilled(la, lb, col(T().raised), 8_dp);
    dl->AddRect(la, lb, col(T().border), 8_dp);
    ImGui::SetCursorScreenPos(la + ImVec2(4_dp, 4_dp));
    bool scroll = (int)it.options.size() > rows;
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2_dp));
    ImGui::BeginChild("##sel", ImVec2(w - 8_dp, rows * step), 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    int& v = *(int*)it.s->ptr();
    float rw = w - 8_dp - (scroll ? 10_dp : 0.f);
    for (size_t i = 0; i < it.options.size(); i++) {
        ImGui::PushID((int)i);
        ImVec2 ra = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##r", ImVec2(rw, rh))) { v = (int)i; fire_changed(it.s); }
        float rhv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
        float rs = anim(ImGui::GetID("s"), v == (int)i ? 1.f : 0.f, 18.f);
        if (rs > 0.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(T().accent, 0.14f * rs), 6_dp);
        if (rhv > 0.f && rs < 1.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(T().hover, rhv * 0.6f * (1.f - rs)), 6_dp);
        if (rs > 0.f) cdl->AddRectFilled(ra + ImVec2(0, 8_dp), ra + ImVec2(3_dp, 20_dp), col(T().accent, rs), 2_dp);
        text_in(cdl, c.body, c.fs - 0.5_dp, Box(ra + ImVec2(12_dp, 0.f), ra + ImVec2(rw - 8_dp, rh)), col(mix(mix(T().muted, T().text, 0.6f + 0.4f * rhv), T().accent_text, rs)), it.options[i].c_str());
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, item_height(it, w)));
}

static void draw_color_row(Item& it, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - 48_dp), K_FIELD));
    bool hov = ImGui::IsItemHovered();
    tooltip_for(it, hov);
    label_text(dl, it, p, K_FIELD, hov ? 1.f : 0.f, w - 48_dp);
    color_button(it, it.s, ImVec2(p.x + w - 38_dp, p.y + 6_dp), ImVec2(38_dp, 20_dp), it.alpha);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
}

// Key row: label, and a chip on the right (click to capture; right-click picks hold / toggle / always).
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
    float kw = key_chip_ex(*k, id, ImVec2(p.x + w, p.y + 3_dp), 26_dp, false, &changed);
    if (labelled) row_label(dl, r, p, K_FIELD, hov ? 1.f : 0.f, w - kw - 8_dp);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
    return changed;
}

static void draw_key_row(Item& it, float w) {
    Setting* s = it.s;
    if (key_row_core(item_row(it), (Keybind*)s->ptr(), s, w)) { s->latch = false; fire_changed(s); }
}

static int input_resize(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        std::string* s = (std::string*)d->UserData;
        s->resize((size_t)d->BufTextLen);
        d->Buf = (char*)s->c_str();
    }
    return 0;
}

// Text field row: label on the left (if any), the field on the right; without a label the field spans the row.
bool input_core(const RowSpec& r, std::string* sp, const char* hint, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool labelled = has_label(r);
    float fw = labelled ? std::min(std::max(w * 0.52f, 120_dp), 220_dp) : w;
    if (labelled) row_label(dl, r, p, K_FIELD, 0.f, w - fw - 8_dp);
    ImVec2 fa(p.x + w - fw, p.y);
    ImGuiID id = ImGui::GetID("##in");
    bool act = ImGui::GetActiveID() == id;
    float ac = anim(ImGui::GetID("a"), act ? 1.f : 0.f, 18.f);
    field_frame(dl, fa, fa + ImVec2(fw, K_FIELD), 0.f, ac);
    std::string& s = *sp;
    ImGui::SetCursorScreenPos(ImVec2(fa.x + 1_dp, text_top_for(c.body, c.fs, fa.y + K_FIELD * 0.5f) - 7_dp));
    ImGui::SetNextItemWidth(fw - 2_dp);
    push_text_colors(T().text, T().faint);
    bool changed = ImGui::InputTextWithHint("##in", hint ? hint : "", (char*)s.c_str(), s.capacity() + 1, ImGuiInputTextFlags_CallbackResize, input_resize, &s);
    ImGui::PopStyleColor(2);
    row_tip(r, ImGui::IsItemHovered());
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
    return changed;
}

static void draw_input(Item& it, float w) {
    if (input_core(item_row(it), (std::string*)it.s->ptr(), it.hint.c_str(), w)) fire_changed(it.s);
}

// ---------------------------------------------------------------------------------------------
// Validation: values from configs, the clipboard or value binds stay inside what the widget allows
// ---------------------------------------------------------------------------------------------
void clamp_value(Setting* s, Value& v) {
    Item* it = s ? s->owner : nullptr;
    if (!it || it->s != s || v.kind != s->kind) return;   // companions (colour, key, binds) have no range
    auto opt_count = [&] { return (int)it->options.size(); };
    switch (it->type) {
    case IT_SliderF: {
        float lo = std::min(it->fmin, it->fmax), hi = std::max(it->fmin, it->fmax);
        v.f = std::isfinite(v.f) ? clampf(v.f, lo, hi) : s->def.f;
        break;
    }
    case IT_SliderI: v.i = std::max(std::min(it->imin, it->imax), std::min(v.i, std::max(it->imin, it->imax))); break;
    case IT_Range: {
        float lo = std::min(it->fmin, it->fmax), hi = std::max(it->fmin, it->fmax);
        if (!std::isfinite(v.v.x) || !std::isfinite(v.v.y)) { v.v = s->def.v; break; }
        v.v.x = clampf(v.v.x, lo, hi);
        v.v.y = clampf(v.v.y, lo, hi);
        if (v.v.x > v.v.y) std::swap(v.v.x, v.v.y);
        break;
    }
    case IT_Combo: case IT_Select: case IT_Segmented:
        if (opt_count() > 0) v.i = std::max(0, std::min(v.i, opt_count() - 1));
        break;
    case IT_Multi: if (opt_count() < 64) v.m &= (1ull << opt_count()) - 1ull; break;
    case IT_Curve: normalize_curve(v.cv); break;
    case IT_Color:
        v.c = ImVec4(saturate(v.c.x), saturate(v.c.y), saturate(v.c.z), saturate(v.c.w));
        break;
    default: break;
    }
}

void sanitize(Setting* s) {
    Value v = s->stored();
    clamp_value(s, v);
    if (!stored_equals(s, v)) store_value(s, v);
}

// ---------------------------------------------------------------------------------------------
// Right-click menu (reset / copy / paste / key binds) and the "changed" marker
// ---------------------------------------------------------------------------------------------
// IT_Control: the control column's width
static float control_width(Item& it, float w) {
    if (it.control_opts.full_width || it.label.empty()) return w;
    if (it.control_opts.control_width > 0.f) return std::min(w, std::round(dp(it.control_opts.control_width)));
    return std::min(std::max(w * 0.52f, 120_dp), 220_dp);
}

// A host-drawn control: Tessera carves the row and draws the label, the host draws the control.
static void draw_control(Item& it, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = item_height(it, w);
    float cw = control_width(it, w);
    bool labelled = !it.label.empty() && !it.control_opts.full_width;
    Box row = Box::at(p, ImVec2(w, h));
    Box control(ImVec2(p.x + w - cw, p.y), row.max);
    Box label = labelled ? Box(p, ImVec2(std::max(p.x, control.min.x - 8_dp), p.y + h)) : Box(p, ImVec2(p.x, p.y + h));
    bool disabled = (GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    bool row_hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(row.min, row.max);
    if (labelled) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, label.w()), h));
        tooltip_for(it, ImGui::IsItemHovered());
    } else tooltip_for(it, row_hov);   // the control's own tooltips (drawn after) win
    float hv = anim(ImGui::GetID("h"), row_hov ? 1.f : 0.f, 18.f);
    float en = anim(ImGui::GetID("en"), disabled ? 0.f : 1.f, 16.f);
    if (labelled) label_text(dl, it, p, h, hv, label.w());
    ControlCtx cx;
    cx.row = row;
    cx.label = label;
    cx.control = control;
    cx.hover = hv;
    cx.enabled = en;
    cx.disabled = disabled;
    cx.dl = dl;
    ImGui::SetCursorScreenPos(control.min);
    ImGui::PushID("##control");
    ImGui::BeginGroup();
    bool changed = it.control_fn && it.control_fn(cx, it.s ? it.s->ptr() : nullptr);
    ImGui::EndGroup();
    ImGui::PopID();
    if (changed && it.s) fire_changed(it.s);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
}

bool item_modified(Item& it) {
    auto mod = [](Setting* s) { return s && (!s->is_default() || (s->fx && !s->fx->is_default()) || (s->vb && !s->vb->is_default())); };
    return mod(it.s) || mod(it.color) || mod(it.bind);
}

static float label_center_y(Item& it, float w) {
    switch (it.type) {
    case IT_Toggle: case IT_Checkbox: return K_ROW * 0.5f;
    case IT_SliderF: case IT_SliderI: case IT_Range: case IT_Select: case IT_Curve: case IT_List: return 10_dp;
    case IT_Combo: case IT_Multi: case IT_Color: case IT_Key: case IT_Input: case IT_ComboText: return K_FIELD * 0.5f;
    case IT_Segmented: return segmented_height(it, w) > K_FIELD + 1.f ? 10_dp : K_FIELD * 0.5f;
    case IT_Control: return it.control_opts.full_width ? -1.f : item_height(it, w) * 0.5f;
    default: return -1.f;
    }
}

static void item_context(Item& it, ImVec2 p, float w, float h) {
    Context& c = ctx();
    if (!it.s) return;
    ImVec2& menu_pos = c.ctx_menu_at;
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && c.right_consumed_frame != ImGui::GetFrameCount() &&
        ImGui::IsMouseHoveringRect(p, p + ImVec2(w, h)) && ImGui::IsWindowHovered()) {
        popup_open("##ctx", false);
        menu_pos = ImGui::GetIO().MousePos;
        c.right_consumed_frame = ImGui::GetFrameCount();
        // the menu acts on what was right-clicked: the colour swatch, or else the setting's value
        it.ctx_color = it.color && it.swatch_max.x > it.swatch_min.x && ImGui::IsMouseHoveringRect(it.swatch_min, it.swatch_max);
    }
    bool on_color = it.ctx_color && it.color;
    Setting* target = on_color ? it.color : it.s;
    bool can_bind = !on_color && bindable(it) && it.s->vb;
    int extra = on_color ? 0 : (int)it.menu.size();
    float est = (can_bind ? 4 : 3) * 32_dp - 2_dp + (extra ? 9_dp + extra * 32_dp : 0.f);
    if (!begin_popup_anim("##ctx", menu_pos + ImVec2(2_dp, 2_dp), 212_dp, 6_dp, est)) {
        value_binds_popup(it);
        return;
    }
    const float rw = 200_dp;
    auto mod = [](Setting* s) { return s && (!s->is_default() || (s->fx && !s->fx->is_default()) || (s->vb && !s->vb->is_default())); };
    bool modified = on_color ? mod(it.color) : mod(it.s) || mod(it.bind);
    if (menu_row("##reset", TS_ICON_ROTATE_CCW, ui_text("ui.reset_default"), nullptr, modified, rw)) {
        auto rs = [](Setting* s) {
            if (!s) return;
            s->reset(); fire_changed(s);
            if (s->fx) { s->fx->reset(); fire_changed(s->fx); }
            if (s->vb) { s->vb->reset(); fire_changed(s->vb); }
        };
        if (on_color) rs(it.color);
        else { rs(it.s); rs(it.bind); }
        popup_close_current();
    }
    std::string v = value_to_text(target->stored());
    std::string shown = v.size() > 14 ? v.substr(0, 13) + "..." : v;
    for (char& ch : shown) if (ch == '\n') ch = ',';
    if (menu_row("##copy", TS_ICON_COPY, ui_text(on_color ? "ui.copy_color" : "ui.copy_value"), shown.c_str(), true, rw)) { ImGui::SetClipboardText(v.c_str()); popup_close_current(); }
    if (menu_row("##paste", TS_ICON_CLIPBOARD_PASTE, ui_text(on_color ? "ui.paste_color" : "ui.paste_value"), nullptr, true, rw)) {
        const char* clip = ImGui::GetClipboardText();
        Value nv;
        if (clip && value_from_text(target->kind, clip, nv)) { clamp_value(target, nv); store_value(target, nv); fire_changed(target); }
        else notify(ui_text("ui.cant_paste"), clip && *clip ? ui_text("ui.cant_paste_kind") : ui_text("ui.clipboard_empty"), Toast::Warning, 3.f);
        popup_close_current();
    }
    bool open_binds = false;
    if (can_bind) {
        char n[16];
        int count = (int)it.s->vbinds.size() + (it.bind && ((Keybind*)it.bind->ptr())->key != ImGuiKey_None ? 1 : 0);
        snprintf(n, sizeof n, "%d", count);
        if (menu_row("##binds", TS_ICON_KEYBOARD, ui_text("ui.key_binds"), count ? n : nullptr, true, rw)) {
            popup_close_current();
            open_binds = true;
        }
    }
    int run = -1;
    if (extra) {
        ImVec2 sp = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(rw, 7_dp));
        ImGui::GetWindowDrawList()->AddLine(ImVec2(sp.x + 6_dp, std::floor(sp.y + 3_dp) + 0.5f), ImVec2(sp.x + rw - 6_dp, std::floor(sp.y + 3_dp) + 0.5f), col(T().border));
        for (int i = 0; i < extra; i++) {
            ImGui::PushID(i);
            const Item::MenuEntry& m = it.menu[(size_t)i];
            if (menu_row("##host", m.icon.empty() ? TS_ICON_CHEVRON_RIGHT : m.icon.c_str(), m.label.c_str(), nullptr, true, rw)) { run = i; popup_close_current(); }
            ImGui::PopID();
        }
    }
    end_popup_anim();
    if (run >= 0 && it.menu[(size_t)run].fn) it.menu[(size_t)run].fn();   // outside the menu, so it may open popups of its own
    if (open_binds) open_value_binds(menu_pos);   // outside the menu window, so the id is the item's
    value_binds_popup(it);
}

void draw_item(Item& it, float w) {
    Context& c = ctx();
    c.in_widget = true;
    ImGui::PushID((int)it.uid);
    it.swatch_min = it.swatch_max = ImVec2(0, 0);   // set again if the swatch is drawn this frame
    bool disabled = !is_enabled(it);
    bool group_off = it.group && it.group->header_ && !*(bool*)it.group->header_->ptr();
    if (disabled) ImGui::BeginDisabled();
    ImVec2 p = ImGui::GetCursorScreenPos();
    switch (it.type) {
    case IT_Toggle: draw_toggle(it, w, false); break;
    case IT_Checkbox: draw_toggle(it, w, true); break;
    case IT_SliderF: case IT_SliderI: case IT_Range: draw_slider(it, w); break;
    case IT_Combo: case IT_Multi: case IT_ComboText: draw_combo(it, w); break;
    case IT_Select: draw_select(it, w); break;
    case IT_Color: draw_color_row(it, w); break;
    case IT_Key: draw_key_row(it, w); break;
    case IT_Input: draw_input(it, w); break;
    case IT_Segmented: draw_segmented(it, w); break;
    case IT_Curve: draw_curve(it, w); break;
    case IT_List: draw_list(it, w); break;
    case IT_Preview: draw_preview(it, w); break;
    case IT_Control: draw_control(it, w); break;
    case IT_Button: {
        if (small_button("##b", it.icon.c_str(), it.label.c_str(), ImVec2(w, 34_dp), it.primary) && it.action) it.action();
        tooltip_for(it, ImGui::IsItemHovered());
        break;
    }
    case IT_Text: {
        add_text(ImGui::GetWindowDrawList(), c.body, c.fs - 1_dp, p, col(T().muted), it.label.c_str(), nullptr, w);
        ImGui::Dummy(ImVec2(w, item_height(it, w)));
        break;
    }
    case IT_Separator: {
        ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x, p.y + 4.5_dp), ImVec2(p.x + w, p.y + 4.5_dp), col(T().border));
        ImGui::Dummy(ImVec2(w, 9_dp));
        break;
    }
    case IT_Custom: {
        ImGui::BeginGroup();
        ImGui::PushItemWidth(w);
        if (it.custom) it.custom(w);
        ImGui::PopItemWidth();
        ImGui::EndGroup();
        it.last_h = std::max(1.f, ImGui::GetItemRectSize().y);
        break;
    }
    }
    if (disabled) ImGui::EndDisabled();
    float h = item_height(it, w);
    // disabled rows explain themselves on hover
    if ((disabled || group_off) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(p, p + ImVec2(w, h))) {
        const char* why = group_off ? ui_text("ui.group_off") : (it.reason.empty() ? nullptr : it.reason.c_str());
        if (why) tip(true, &it.reason, why, true);   // clicking a disabled row does nothing, so the reason stays up
    }
    // a small accent dot right after the label marks values that differ from their defaults
    float ly = label_center_y(it, w);
    if (ly >= 0.f && !it.label.empty()) {
        float m = anim(ImGui::GetID("mod"), item_modified(it) ? 1.f : 0.f, 16.f);
        if (m > 0.01f) {
            float lx = (it.type == IT_Checkbox ? 28_dp : 0.f) + text_w(c.body, c.fs, it.label.c_str()) + label_tail(it);
            // stays clear of the control on the right (checkboxes have none, toggles a switch and swatch)
            float cap = it.type == IT_Checkbox ? w - 10_dp : it.type == IT_Toggle ? w - 56_dp - (it.color ? 30_dp : 0.f) : it.type == IT_Control ? w - control_width(it, w) - 8_dp : w * 0.5f;
            if (lx + 9_dp <= cap)   // when the label is clipped there's no free spot for it
                ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + lx + 9_dp, p.y + ly), 2.5_dp * ease_out(m), col(T().accent, m * (disabled || group_off ? 0.4f : 0.9f)));
        }
    }
    if (!disabled && !group_off) item_context(it, p, w, h);
    ImGui::PopID();
    c.in_widget = false;
}

} // namespace ts
