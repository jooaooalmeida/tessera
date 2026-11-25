// Tessera ts::ui: controls on plain values, tooltips, popovers, menus.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// ui: tooltips, popovers, menus
// ---------------------------------------------------------------------------------------------
namespace ui {

bool button(const char* label, const ButtonOpts& o) {
    Scope scope;
    Context& c = ctx();
    float row_w = c.next_row ? c.next_row_width : 0.f;   // a component's row button spans the row
    c.next_row = nullptr;
    std::string shown = shown_label(label);
    bool has_icon = o.icon && *o.icon, has_text = !shown.empty();
    float h = o.size_px.x > 0.f ? o.size_px.y : o.size.y > 0.f ? dp(o.size.y) : 32_dp;
    float natural = has_text ? (has_icon ? 16_dp + 7_dp : 0.f) + text_w(c.body, c.fs - 0.5_dp, shown.c_str()) + 28_dp : h;
    float w = o.size_px.x > 0.f ? o.size_px.x : o.size.x > 0.f ? dp(o.size.x) : o.size.x < 0.f ? (row_w > 0.f ? row_w : ImGui::GetContentRegionAvail().x) : std::ceil(natural);
    return small_button(label, o.icon, shown.c_str(), ImVec2(std::max(1.f, w), h), o.primary, o.danger);
}

void set_eyedropper(Eyedropper fn) { ctx().eyedropper = std::move(fn); }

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
    if (!o.flat || hv > 0.f || lit > 0.f) fill_rect(dl, p + in, p + ImVec2(s, s) - in, col(bg), rounding, o.flat ? std::max(hv, lit) : 1.f);
    icon_centered(dl, p + ImVec2(s * 0.5f, s * 0.5f), std::round(s * 0.5f), col(mix(mix(t.muted, t.text, hv), t.accent_text, lit)), icon);
    if (o.tooltip) tip(hov, (const void*)(uintptr_t)iid, o.tooltip);
    return clicked;
}

bool toggle(const char* label, bool* v, float reserve) {
    return control(label, [&](RowSpec& r, bool labelled) { return toggle_core(r, v, row_width(labelled, 36_dp), false, reserve); });
}
bool checkbox(const char* label, bool* v, float reserve) {
    return control(label, [&](RowSpec& r, bool labelled) { return toggle_core(r, v, row_width(labelled, 18_dp), true, reserve); });
}
bool slider(const char* label, float* v, float min, float max, const char* fmt, const SliderOpts& o) {
    return control(label, [&](RowSpec& r, bool labelled) {
        return slider_core(r, SliderFloat, v, min, max, fmt, o, state(ImGui::GetID("##st")).slider, row_width(labelled, 0.f), !labelled);
    });
}
bool slider(const char* label, int* v, int min, int max, const char* fmt, const SliderOpts& o) {
    return control(label, [&](RowSpec& r, bool labelled) {
        return slider_core(r, SliderInt, v, (float)min, (float)max, fmt, o, state(ImGui::GetID("##st")).slider, row_width(labelled, 0.f), !labelled);
    });
}
bool range(const char* label, ImVec2* lo_hi, float min, float max, const char* fmt, const SliderOpts& o) {
    return control(label, [&](RowSpec& r, bool labelled) {
        return slider_core(r, SliderRange, lo_hi, min, max, fmt, o, state(ImGui::GetID("##st")).slider, row_width(labelled, 0.f), !labelled);
    });
}
bool segmented(const char* label, int* sel, const std::vector<std::string>& options) {
    return control(label, [&](RowSpec& r, bool labelled) { return segmented_core(r, sel, options, row_width(labelled, 0.f)); });
}
bool segmented(const char* label, int* sel, std::initializer_list<const char*> options) {
    std::vector<std::string> o(options.begin(), options.end());
    return segmented(label, sel, o);
}
static std::vector<Option> as_options(const std::vector<std::string>& names) { return std::vector<Option>(names.begin(), names.end()); }
static std::vector<Option> as_options(std::initializer_list<const char*> names) { return std::vector<Option>(names.begin(), names.end()); }
bool combo(const char* label, int* sel, const std::vector<Option>& options) {
    return control(label, [&](RowSpec& r, bool labelled) { return combo_core(r, sel, nullptr, options, row_width(labelled, 0.f), !labelled, state(ImGui::GetID("##st")).combo); });
}
bool combo(const char* label, int* sel, const std::vector<std::string>& options) { return combo(label, sel, as_options(options)); }
bool combo(const char* label, int* sel, std::initializer_list<const char*> options) { return combo(label, sel, as_options(options)); }
bool multi(const char* label, uint64_t* mask, const std::vector<Option>& options) {
    return control(label, [&](RowSpec& r, bool labelled) { return combo_core(r, nullptr, mask, options, row_width(labelled, 0.f), !labelled, state(ImGui::GetID("##st")).combo); });
}
bool multi(const char* label, uint64_t* mask, const std::vector<std::string>& options) { return multi(label, mask, as_options(options)); }
bool multi(const char* label, uint64_t* mask, std::initializer_list<const char*> options) { return multi(label, mask, as_options(options)); }
bool input(const char* label, std::string* text, const InputOpts& o) {
    return control(label, [&](RowSpec& r, bool labelled) { return input_core(r, text, o, row_width(labelled, 0.f)); });
}
bool input(const char* label, std::string* text, const char* hint, bool on_enter) {
    InputOpts o;
    if (hint) o.hint = hint;
    o.on_enter = on_enter;
    return input(label, text, o);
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
        int changed = color_button_core(e, state(ImGui::GetID("##st")).color, "##color", ImVec2(p.x + w - 38_dp, p.y + 6_dp), ImVec2(38_dp, 20_dp));
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, 32_dp));
        return (changed & ColorEdit::Value) != 0;
    });
}
bool color(const char* label, Var<ImVec4> v, bool alpha) {
    Setting* s = v.setting();
    IM_ASSERT(s && "invalid ts::Var");
    return control(label, [&](RowSpec& r, bool labelled) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        ImVec2 p = ImGui::GetCursorScreenPos();
        float w = row_width(labelled, 38_dp);
        if (labelled) {
            ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - 48_dp), 32_dp));
            bool hov = ImGui::IsItemHovered();
            if (r.tooltip && *r.tooltip) tip(hov, r.key, r.tooltip);
            row_label(dl, r, p, 32_dp, hov ? 1.f : 0.f, w - 48_dp);
        }
        Value before = s->stored();
        color_button(s->owner, s, state(ImGui::GetID("##st")).color, ImVec2(p.x + w - 38_dp, p.y + 6_dp), ImVec2(38_dp, 20_dp), alpha);   // fires the change
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, 32_dp));
        return !stored_equals(s, before);
    });
}
bool keybind(const char* label, Var<Keybind> k) {
    Setting* s = k.setting();
    IM_ASSERT(s && "invalid ts::Var");
    return control(label, [&](RowSpec& r, bool labelled) {
        // the capture is keyed by the setting, so Var::active() can tell it's capturing
        if (!key_row_core(r, (Keybind*)s->ptr(), s, row_width(labelled, 110_dp))) return false;
        s->latch = false;   // a new key starts untoggled
        fire_changed(s);
        return true;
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
void release_focus() { ImGui::ClearActiveID(); }
void set_next_width(float px) { ctx().next_width = px; }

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
bool any_popup_open() { return popups_visible() || modals_visible(); }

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
    if (!unset(o.anchor) && st.mirrored) a = Box(ImVec2(st.mirror_axis2 - a.max.x, a.min.y), ImVec2(st.mirror_axis2 - a.min.x, a.max.y));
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
    const char* hint = o.hint;
    if (o.shortcut && (!hint || !*hint)) hint = ImGui::GetKeyChordName(o.shortcut);
    bool clicked = menu_item_ex(label, o.icon, shown.c_str(), hint, o.enabled, ImGui::GetContentRegionAvail().x, o.checked, o.danger, reserve);
    // the shortcut clicks it while its menu is open
    if (!clicked && o.shortcut && o.enabled && c.current_popup && c.popups[c.current_popup].open && ImGui::IsKeyChordPressed(o.shortcut)) clicked = true;
    if (clicked && !o.keep_open) popup_close_current();
    return clicked;
}

bool begin_submenu(const char* label, const char* icon, float width) {
    Context& c = ctx();
    std::string shown = shown_label(label);
    ImGui::PushID(label);
    bool open = popup_is_open("##sub");
    float rw = ImGui::GetContentRegionAvail().x;
    bool reserve = c.current_popup && c.popups[c.current_popup].checks;
    bool clicked = menu_item_ex("##row", icon, shown.c_str(), nullptr, true, rw, false, false, reserve);
    bool hov = ImGui::IsItemHovered();
    Box row(ImGui::GetItemRectMin(), ImGui::GetItemRectMax());
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 cc(row.max.x - 16_dp, row.center().y);
    ImVec2 pts[3] = {cc + ImVec2(-1.75_dp, -3.5_dp), cc + ImVec2(1.75_dp, 0.f), cc + ImVec2(-1.75_dp, 3.5_dp)};
    polyline(dl, pts, 3, col(open || hov ? T().text : T().faint), 1.5_dp);
    if (c.current_popup) {   // room for the chevron
        PopupState& ps = c.popups[c.current_popup];
        ps.report_w = std::max(ps.report_w, std::ceil((icon && *icon ? 32_dp : 12_dp) + text_w(c.body, c.fs - 0.5_dp, shown.c_str()) + 16_dp + 30_dp));
    }
    // opens after a short hover, a click or Right arrow; another row hovered for a moment closes it
    ImGuiStorage* store = ImGui::GetStateStorage();
    float* hover_t = store->GetFloatRef(ImGui::GetID("##ht"), 0.f);
    float* away_t = store->GetFloatRef(ImGui::GetID("##at"), 0.f);
    float dt = ImGui::GetIO().DeltaTime;
    *hover_t = hov ? *hover_t + dt : 0.f;
    if (!open && (clicked || *hover_t > 0.12f || (hov && ImGui::IsKeyPressed(ImGuiKey_RightArrow)))) {
        popup_open("##sub", true);
        open = true;
    }
    if (open) {
        auto sub = c.popups.find(ImGui::GetID("##sub"));
        bool in_sub = sub != c.popups.end() && sub->second.rect.contains(ImGui::GetIO().MousePos);
        bool elsewhere = !hov && !in_sub && ImGui::IsWindowHovered();
        *away_t = elsewhere ? *away_t + dt : 0.f;
        if (*away_t > 0.3f || (in_sub && ImGui::IsKeyPressed(ImGuiKey_LeftArrow))) { close_popover("##sub"); *away_t = 0.f; }
    }
    PopoverOpts po;
    po.side = Side::Right;
    po.gap = 4.f;
    po.width = width;
    if (!begin_popover("##sub", po)) { ImGui::PopID(); return false; }
    return true;
}

void end_submenu() {
    end_popover();
    ImGui::PopID();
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
