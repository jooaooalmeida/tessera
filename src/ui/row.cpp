// Tessera rows: how a row is carved, drawn and validated, its right-click menu and confirmations.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------------------------
// How a row is carved at a width. Layout::Label rows with a label put the label beside the control
// or, when the control's minimum leaves the label too little room, on a line of its own above it.
RowCarve carve_row(Row& it, float w) {
    component::Base& comp = *it.comp;
    RowCarve k;
    k.labelled = comp.layout() == component::Layout::Label && !it.label.empty();
    k.control_h = comp.height(w);
    k.h = k.control_h;
    k.cw = w;
    if (!k.labelled) return k;
    float natural = std::max(comp.control_width(w), comp.min_control_width());
    float need = std::round(it.need_cw * 1_dp);
    k.measure = need <= natural + 0.5f;   // a measured need not applied yet: keep measuring
    k.cw = std::min(w, std::max(natural, need));
    // the label keeps its full width when it can, and at least about a third of the row
    float label_w = text_w(ctx().body, ctx().fs, it.label.c_str()) + label_tail(it) + (it.color ? 30_dp : 0.f);
    float want = std::min(label_w, std::max(72_dp, std::round(w * 0.36f)));
    if (w - k.cw - 8_dp < want) {
        k.stacked = true;
        k.cw = w;
        k.label_h = std::round(style::metrics().field * 0.75f);
        k.control_h = comp.height(w);
        k.h = k.label_h + k.control_h;
    }
    return k;
}

float item_height(Row& it, float width) { return carve_row(it, width).h; }

// ---------------------------------------------------------------------------------------------
// Validation: values from configs, the clipboard or value binds stay inside what the widget allows
// ---------------------------------------------------------------------------------------------
void clamp_value(Setting* s, Value& v) {
    Row* it = s ? s->owner : nullptr;
    if (!it || it->s != s || v.kind != s->kind) return;   // companions (colour, key, binds) have no range
    // values that aren't numbers fall back to the default, the rest go through the component
    if (v.kind == Kind::Float && !std::isfinite(v.f)) v.f = s->def.f;
    if (v.kind == Kind::Vec2 && (!std::isfinite(v.v.x) || !std::isfinite(v.v.y))) v.v = s->def.v;
    it->comp->clamp_erased(v.ptr());
}

void sanitize(Setting* s) {
    Value v = s->stored();
    clamp_value(s, v);
    if (!stored_equals(s, v)) store_value(s, v);
}

// ---------------------------------------------------------------------------------------------
// Right-click menu (reset / copy / paste / key binds) and the "changed" marker
// ---------------------------------------------------------------------------------------------
// A component's row: Tessera carves it, draws the label column (Layout::Label) and hands the rest
// to the component, then fires the change.
static bool draw_component(Row& it, float w) {
    component::Base& comp = *it.comp;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    RowCarve k = carve_row(it, w);
    float h = k.h;
    bool label_column = comp.layout() == component::Layout::Label;
    bool labelled = k.labelled;
    Box row = Box::at(p, ImVec2(w, h));
    Box control, label;
    if (k.stacked) {   // label on its own line, the control spans the row under it
        label = Box::at(p, ImVec2(w, k.label_h));
        control = Box(ImVec2(p.x, p.y + k.label_h), row.max);
    } else {
        control = Box(ImVec2(p.x + w - k.cw, p.y), row.max);
        label = labelled ? Box(p, ImVec2(std::max(p.x, control.min.x - 8_dp), p.y + h)) : Box(p, ImVec2(p.x, p.y + h));
    }
    bool disabled = (GImGui->CurrentItemFlags & ImGuiItemFlags_Disabled) != 0;
    bool row_hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(row.min, row.max);
    if (labelled) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, label.w()), label.h()));
        tooltip_for(it, ImGui::IsItemHovered());
    } else if (label_column) tooltip_for(it, row_hov);   // the control's own tooltips (drawn after) win
    float hv = anim(ImGui::GetID("h"), row_hov ? 1.f : 0.f, 18.f);
    float en = anim(ImGui::GetID("en"), disabled ? 0.f : 1.f, 16.f);
    ControlCtx cx;
    cx.row = row;
    cx.label = label;
    cx.control = control;
    cx.hover = hv;
    cx.enabled = en;
    cx.disabled = disabled;
    cx.dl = dl;
    if (it.color) {   // attachments first: they take their own clicks
        Box line = comp.attachment_line(cx);
        color_button(&it, it.color, it.color_state, ImVec2(line.max.x - 24_dp, line.min.y + (line.h() - 18_dp) * 0.5f), ImVec2(24_dp, 18_dp), it.color_alpha);
        cx.attachments = 30_dp;
    }
    if (labelled) label_text(dl, it, p, label.h(), hv, label.w() - cx.attachments);
    ImGui::SetCursorScreenPos(control.min);
    ImGui::PushID("##control");
    ImGui::BeginGroup();
    int vtx0 = dl->VtxBuffer.Size;
    // Ref::confirm: the control edits a copy, and the setting only changes once the user confirms
    const bool confirming = it.s && !it.confirm.empty();
    if (confirming && !it.confirm_gesture && !it.confirm_pending) it.confirm_scratch = get_value(it.s);
    void* target = it.s ? (confirming ? it.confirm_scratch.ptr() : it.s->ptr()) : it.hosted;
    bool changed = comp.draw_erased(cx, target);
    ImGui::EndGroup();
    ImGui::PopID();
    if (confirming) {
        if (changed) it.confirm_gesture = true;
        // decided when the gesture ends (the button is up and no field is being edited), in the
        // same frame, so undo never sees the change before the user confirms it
        if (it.confirm_gesture && !ImGui::IsMouseDown(ImGuiMouseButton_Left) && !ImGui::IsAnyItemActive()) {
            it.confirm_gesture = false;
            clamp_value(it.s, it.confirm_scratch);
            if (!same_value(it.confirm_scratch, get_value(it.s))) {
                if (!it.confirm_when || it.confirm_when(it.confirm_scratch.ptr())) {
                    it.confirm_pending = true;
                    popup_open("##confirm", false);
                } else { store_value(it.s, it.confirm_scratch); fire_changed(it.s); }
            }
        }
        changed = false;   // the setting itself hasn't changed (yet)
    }
    // a control that drew into the label column needs more room than it was given: it gets what it
    // took from the next frame on (beside the label if that still fits, above it otherwise)
    if (labelled && !k.stacked && k.measure) {
        float left = ImGui::GetItemRectMin().x;
        for (int i = vtx0; i < dl->VtxBuffer.Size; i++) left = std::min(left, dl->VtxBuffer[i].pos.x);
        if (control.min.x - left > 4_dp) it.need_cw = std::max(it.need_cw, std::ceil((control.max.x - left + 2_dp) / 1_dp));
    }
    if (changed && it.s) fire_changed(it.s);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    return changed;
}

// A row that isn't in a group: a ts::ui control drawn by a component, on the caller's value.
bool draw_hosted(Row& it, float w, void* value) {
    Context& c = ctx();
    bool was = c.in_widget;
    c.in_widget = true;
    it.hosted = value;
    bool changed = draw_component(it, w);
    it.hosted = nullptr;
    c.in_widget = was;
    return changed;
}

// Ref::confirm's question: the reason, the new value, Cancel / Confirm. Closing it any other way
// (Esc, a click outside) cancels.
static void confirm_popover(Row& it, ImVec2 p, float w, float h) {
    Context& c = ctx();
    if (!it.confirm_pending) return;
    if (it.confirm_request) { popup_open("##confirm", false); it.confirm_request = false; }
    if (!popup_is_open("##confirm")) { it.confirm_pending = false; return; }
    const float pw = std::min(w, 280_dp), pad = 10_dp;
    if (!begin_popup_anim("##confirm", ImVec2(p.x + w - pw, p.y + h + 4_dp), pw, pad, 96_dp)) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float tw = pw - pad * 2.f;
    ImVec2 at = ImGui::GetCursorScreenPos();
    ImVec2 rs = text_size(c.body, c.fs, it.confirm.c_str(), nullptr);
    float rh = c.body->CalcTextSizeA(c.fs, FLT_MAX, tw, it.confirm.c_str()).y;
    (void)rs;
    add_text(dl, c.body, c.fs, at, col(T().text), it.confirm.c_str(), nullptr, tw);
    char q[160];
    snprintf(q, sizeof q, ui_text("ui.confirm_change"), format_value(it, it.confirm_scratch).c_str());
    float qy = at.y + rh + 4_dp;
    add_text(dl, c.body, c.fs - 1_dp, ImVec2(at.x, qy), col(T().muted), q, nullptr, tw);
    float qh = c.body->CalcTextSizeA(c.fs - 1_dp, FLT_MAX, tw, q).y;
    ImGui::Dummy(ImVec2(tw, rh + 4_dp + qh + 10_dp));
    const float bw = std::floor((tw - 6_dp) * 0.5f), bh = 28_dp;
    bool cancel = small_button("##cancel", nullptr, ui_text("ui.cancel"), ImVec2(bw, bh));
    ImGui::SameLine(0.f, 6_dp);
    bool ok = small_button("##ok", TS_ICON_CHECK, ui_text("ui.confirm"), ImVec2(bw, bh), true);
    if (ok) { store_value(it.s, it.confirm_scratch); fire_changed(it.s); }
    if (ok || cancel) { it.confirm_pending = false; popup_close_current(); }
    end_popup_anim();
}

bool item_modified(Row& it) {
    auto mod = [](Setting* s) { return s && (!s->is_default() || (s->fx && !s->fx->is_default()) || (s->vb && !s->vb->is_default())); };
    return mod(it.s) || mod(it.color);
}

static void item_context(Row& it, ImVec2 p, float w, float h) {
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
    bool modified = on_color ? mod(it.color) : mod(it.s);
    if (menu_row("##reset", TS_ICON_ROTATE_CCW, ui_text("ui.reset_default"), nullptr, modified, rw)) {
        auto rs = [](Setting* s) {
            if (!s) return;
            s->reset(); fire_changed(s);
            if (s->fx) { s->fx->reset(); fire_changed(s->fx); }
            if (s->vb) { s->vb->reset(); fire_changed(s->vb); }
        };
        if (on_color) rs(it.color);
        else { rs(it.s); it.comp->on_reset(); }
        popup_close_current();
    }
    std::string v = value_to_text(target->stored());
    std::string shown = v.size() > 14 ? v.substr(0, 13) + "..." : v;
    for (char& ch : shown) if (ch == '\n') ch = ',';
    if (menu_row("##copy", TS_ICON_COPY, ui_text(on_color ? "ui.copy_color" : "ui.copy_value"), shown.c_str(), true, rw)) { ImGui::SetClipboardText(v.c_str()); popup_close_current(); }
    if (menu_row("##paste", TS_ICON_CLIPBOARD_PASTE, ui_text(on_color ? "ui.paste_color" : "ui.paste_value"), nullptr, true, rw)) {
        const char* clip = ImGui::GetClipboardText();
        Value nv;
        if (clip && value_from_text(target->kind, clip, nv)) { clamp_value(target, nv); store_value(target, nv); fire_changed(target); if (!on_color) it.comp->on_paste(); }
        else notify(ui_text("ui.cant_paste"), clip && *clip ? ui_text("ui.cant_paste_kind") : ui_text("ui.clipboard_empty"), Toast::Warning, 3.f);
        popup_close_current();
    }
    bool open_binds = false;
    if (can_bind) {
        char n[16];
        int count = (int)it.s->vbinds.size();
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
            const Row::MenuEntry& m = it.menu[(size_t)i];
            if (menu_row("##host", m.icon.empty() ? TS_ICON_CHEVRON_RIGHT : m.icon.c_str(), m.label.c_str(), nullptr, true, rw)) { run = i; popup_close_current(); }
            ImGui::PopID();
        }
    }
    // the component's own rows (component::Component::menu), after a divider when it drew any last time
    if (!on_color) {
        if (it.menu_rows) {
            ImVec2 sp = ImGui::GetCursorScreenPos();
            ImGui::Dummy(ImVec2(rw, 7_dp));
            ImGui::GetWindowDrawList()->AddLine(ImVec2(sp.x + 6_dp, std::floor(sp.y + 3_dp) + 0.5f), ImVec2(sp.x + rw - 6_dp, std::floor(sp.y + 3_dp) + 0.5f), col(T().border));
        }
        float y0 = ImGui::GetCursorScreenPos().y;
        ImGui::PushID("##comp");
        if (it.comp->menu_erased(it.s->ptr())) fire_changed(it.s);
        ImGui::PopID();
        it.menu_rows = ImGui::GetCursorScreenPos().y > y0 + 0.5f;
    }
    end_popup_anim();
    if (run >= 0 && it.menu[(size_t)run].fn) it.menu[(size_t)run].fn();   // outside the menu, so it may open popups of its own
    if (open_binds) open_value_binds(menu_pos);   // outside the menu window, so the id is the item's
    value_binds_popup(it);
}

void draw_item(Row& it, float w) {
    Context& c = ctx();
    c.in_widget = true;
    ImGui::PushID((int)it.uid);
    it.swatch_min = it.swatch_max = ImVec2(0, 0);   // set again if the swatch is drawn this frame
    bool disabled = !is_enabled(it);
    bool group_off = it.group && it.group->header_ && !*(bool*)it.group->header_->ptr();
    if (disabled) ImGui::BeginDisabled();
    ImVec2 p = ImGui::GetCursorScreenPos();
    draw_component(it, w);
    if (disabled) ImGui::EndDisabled();
    float h = item_height(it, w);
    // disabled rows explain themselves on hover
    if ((disabled || group_off) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(p, p + ImVec2(w, h))) {
        const char* why = group_off ? ui_text("ui.group_off") : (it.reason.empty() ? nullptr : it.reason.c_str());
        if (why) tip(true, &it.reason, why, true);   // clicking a disabled row does nothing, so the reason stays up
    }
    // a small accent dot right after the label marks values that differ from their defaults
    // (wherever the label was drawn this frame)
    if (it.label_frame == ImGui::GetFrameCount() && !it.label.empty()) {
        float ly = it.label_at.y - p.y + it.label_h * 0.5f;
        float m = anim(ImGui::GetID("mod"), item_modified(it) ? 1.f : 0.f, 16.f);
        if (m > 0.01f) {
            float lx = it.label_at.x - p.x + text_w(c.body, c.fs, it.label.c_str()) + label_tail(it);
            // stays clear of the control on the right: inside the label's room
            float cap = it.label_end - p.x;
            if (lx + 9_dp <= cap)   // when the label is clipped there's no free spot for it
                ImGui::GetWindowDrawList()->AddCircleFilled(ImVec2(p.x + lx + 9_dp, p.y + ly), 2.5_dp * ease_out(m), col(T().accent, m * (disabled || group_off ? 0.4f : 0.9f)));
        }
    }
    if (!disabled && !group_off) item_context(it, p, w, h);
    confirm_popover(it, p, w, h);
    ImGui::PopID();
    c.in_widget = false;
}

} // namespace ts
