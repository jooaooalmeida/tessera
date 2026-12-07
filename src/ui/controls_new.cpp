// Tessera widgets, part three: dragged numbers and vectors, the gradient editor, sections, tabs,
// trees and tables.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

#ifndef K_FIELD
#define K_FIELD (style::metrics().field)    // combos, colours, keybinds, inputs
#endif

namespace ts {
namespace ui {

// Tessera's font and style for a begin / end pair drawn outside ts::render() (a Scope can't span two calls).
static bool scope_begin() {
    Context& c = ctx();
    if (c.in_render) return false;
    if (c.body) ImGui::PushFont(c.body, c.fs);
    push_style();
    c.in_render = true;
    return true;
}
static void scope_end(bool pushed) {
    if (!pushed) return;
    Context& c = ctx();
    pop_style();
    if (c.body) ImGui::PopFont();
    c.in_render = false;
}

// ---------------------------------------------------------------------------------------------
// Dragged numbers
// ---------------------------------------------------------------------------------------------
static float drag_speed(const DragOpts& o, bool is_int) {
    if (o.speed > 0.f) return o.speed;
    if (o.min > -FLT_MAX && o.max < FLT_MAX && o.max > o.min) return (o.max - o.min) / 300.f;
    return is_int ? 0.1f : 0.01f;
}

static void drag_text(char* buf, size_t n, float v, const DragOpts& o, bool is_int) {
    if (is_int) snprintf(buf, n, o.fmt && strchr(o.fmt, 'd') ? o.fmt : "%d", (int)std::lround(v));
    else snprintf(buf, n, o.fmt ? o.fmt : "%.2f", v);
}

// One dragged field in box b. axis: a letter drawn at the start in axis_col ("" : none).
static bool drag_field(const char* id, float* v, const DragOpts& o, bool is_int, Box b, DragState& st, const char* axis, ImVec4 axis_col) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushID(id);
    bool changed = false;
    auto clamp_v = [&](float x) { x = std::min(std::max(x, o.min), o.max); return is_int ? (float)std::lround(x) : x; };
    float ax_w = axis && *axis ? 18_dp : 0.f;
    if (st.editing) {   // typing a value: Enter or leaving the field applies it, Esc drops it
        field_frame(dl, b.min, b.max, 0.f, 1.f, 7_rd);
        ImGui::SetCursorScreenPos(ImVec2(b.min.x + 1_dp, text_top_for(c.body, c.fs, b.center().y) - 7_dp));
        ImGui::SetNextItemWidth(b.w() - 2_dp);
        if (st.focus) { ImGui::SetKeyboardFocusHere(); st.focus = false; }
        push_text_colors(T().text, T().faint);
        ImGui::InputText("##edit", st.buf, sizeof st.buf, ImGuiInputTextFlags_AutoSelectAll | ImGuiInputTextFlags_CharsScientific);
        ImGui::PopStyleColor(2);
        st.edit_frames++;
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) st.editing = false;
        else if (ImGui::IsItemDeactivated() || (!ImGui::IsItemActive() && st.edit_frames > 2)) {
            char* e = nullptr;
            float nv = strtof(st.buf, &e);
            if (e != st.buf && std::isfinite(nv)) { nv = clamp_v(nv); if (nv != *v) { *v = nv; changed = true; } }
            st.editing = false;
        }
        ImGui::PopID();
        return changed;
    }
    ImGui::SetCursorScreenPos(b.min);
    ImGui::InvisibleButton("##drag", b.size());
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImGuiIO& io = ImGui::GetIO();
    if (hov || act) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
    if (ImGui::IsItemActivated()) { st.start = *v; st.travel = 0.f; }
    if (act && io.MouseDelta.x != 0.f) {
        float k = io.KeyShift ? 0.1f : io.KeyCtrl ? 10.f : 1.f;
        st.travel += std::fabs(io.MouseDelta.x);
        st.start += io.MouseDelta.x * drag_speed(o, is_int) * k;
        st.start = std::min(std::max(st.start, o.min), o.max);
        float nv = clamp_v(st.start);
        if (nv != *v) { *v = nv; changed = true; }
    }
    if (ImGui::IsItemDeactivated() && st.travel < 3_dp) {   // a click: type a value instead
        st.editing = st.focus = true;
        st.edit_frames = 0;
        drag_text(st.buf, sizeof st.buf, *v, o, is_int);
    }
    float hv = anim(ImGui::GetID("h"), hov || act ? 1.f : 0.f, 18.f);
    field_frame(dl, b.min, b.max, hv, act ? 1.f : 0.f, 7_rd);
    Box tb = b.inset(8_dp, 0.f);
    if (ax_w > 0.f) {
        Box ab = tb.take_left(ax_w - 6_dp, 4_dp);
        text_in(dl, c.bold, c.fs - 1.5_dp, ab, col(axis_col), axis, AlignCenter);
    }
    char buf[32];
    drag_text(buf, sizeof buf, *v, o, is_int);
    text_in(dl, c.body, c.fs - 0.5_dp, tb, col(T().text), buf, ax_w > 0.f ? AlignLeft : AlignCenter);
    ImGui::PopID();
    return changed;
}

static float field_width(bool labelled, float w, float natural) {
    if (!labelled) return w;
    return std::min(std::max(w * 0.52f, natural), std::max(natural, std::min(w - 72_dp, 300_dp)));
}

// the label column of a dragged row
static void drag_label(const RowSpec& r, ImVec2 p, float w, float fw) {
    ImGui::SetCursorScreenPos(p);
    ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - fw - 8_dp), K_FIELD));
    bool hov = ImGui::IsItemHovered();
    row_tip(r, hov);
    row_label(ImGui::GetWindowDrawList(), r, p, K_FIELD, hov ? 1.f : 0.f, w - fw - 8_dp);
}

static bool drag_row(const char* label, float* v, int n, const DragOpts& o, bool is_int) {
    return control(label, [&](RowSpec& r, bool labelled) {
        float w = row_width(labelled, n == 1 ? 90_dp : 0.f);
        ImVec2 p = ImGui::GetCursorScreenPos();
        float fw = field_width(labelled, w, n == 1 ? 90_dp : 64_dp * n + 6_dp * (n - 1));
        if (labelled) drag_label(r, p, w, fw);
        Box field(ImVec2(p.x + w - fw, p.y), ImVec2(p.x + w, p.y + K_FIELD));
        UiControlState& st = state(ImGui::GetID("##st"));
        static const char* axes[4] = {"X", "Y", "Z", "W"};
        const ImVec4 tint[4] = {ImVec4(0.94f, 0.36f, 0.36f, 1.f), ImVec4(0.30f, 0.80f, 0.45f, 1.f), ImVec4(0.38f, 0.58f, 0.98f, 1.f), T().muted};
        bool changed = false;
        for (int i = 0; i < n; i++) {
            char id[8];
            snprintf(id, sizeof id, "##d%d", i);
            changed |= drag_field(id, &v[i], o, is_int, field.split_x(i, n, 6_dp), st.drag[i], n > 1 ? axes[i] : "", tint[i]);
        }
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, K_FIELD));
        return changed;
    });
}

bool drag(const char* label, float* v, const DragOpts& o) { return drag_row(label, v, 1, o, false); }
bool drag(const char* label, int* v, const DragOpts& o) {
    float f = (float)*v;
    if (!drag_row(label, &f, 1, o, true)) return false;
    int nv = (int)std::lround(f);
    if (nv == *v) return false;
    *v = nv;
    return true;
}
bool vec2(const char* label, float v[2], const DragOpts& o) { return drag_row(label, v, 2, o, false); }
bool vec3(const char* label, float v[3], const DragOpts& o) { return drag_row(label, v, 3, o, false); }
bool vec4(const char* label, float v[4], const DragOpts& o) { return drag_row(label, v, 4, o, false); }

} // namespace ui

// ---------------------------------------------------------------------------------------------
// Gradient editor: a bar with a knob per stop
// ---------------------------------------------------------------------------------------------
bool gradient_core(const RowSpec& r, Gradient* gp, float w, UiControlState& st) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    Gradient& g = *gp;
    if (g.stops.size() < 2) g.normalize();
    bool labelled = r.label && *r.label;
    float fw = labelled ? std::min(std::max(w * 0.52f, 140_dp), 260_dp) : w;
    if (labelled) {
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - fw - 8_dp), K_FIELD));
        bool hov = ImGui::IsItemHovered();
        row_tip(r, hov);
        row_label(dl, r, p, K_FIELD, hov ? 1.f : 0.f, w - fw - 8_dp);
    }
    const float kr = 7_dp;
    Box bar(ImVec2(p.x + w - fw + kr, p.y + 9_dp), ImVec2(p.x + w - kr, p.y + K_FIELD - 9_dp));
    float cy = bar.center().y;
    auto x_of = [&](float t) { return bar.min.x + t * bar.w(); };
    auto t_of = [&](float x) { return saturate((x - bar.min.x) / std::max(1.f, bar.w())); };
    bool changed = false;
    ImGuiIO& io = ImGui::GetIO();

    // the bar: click an empty spot to add a stop there
    ImGui::SetCursorScreenPos(ImVec2(bar.min.x - kr, p.y));
    bool bar_clicked = ImGui::InvisibleButton("##bar", ImVec2(bar.w() + kr * 2.f, K_FIELD));
    bool bar_hov = ImGui::IsItemHovered();
    checker(dl, bar.min, bar.max, bar.h() * 0.5f, 5_dp);
    const Gradient snapshot = g;
    gradient_pill(dl, bar.min, bar.max, [&snapshot](float t) { return snapshot.eval(t); }, 64);
    stroke_rect(dl, bar.min, bar.max, col(T().border), bar.h() * 0.5f, 1_dp);

    // knobs, drawn over the bar; the dragged one follows the mouse, dragged away it goes
    int remove = -1, picked = -1;
    for (int i = 0; i < (int)g.stops.size(); i++) {
        ImGui::PushID(i);
        ImVec2 kc(x_of(g.stops[i].pos), cy);
        ImGui::SetCursorScreenPos(kc - ImVec2(kr, kr + 3_dp));
        ImGui::InvisibleButton("##knob", ImVec2(kr * 2.f, kr * 2.f + 6_dp), ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonRight);
        bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
        if (ImGui::IsItemActivated()) { st.stop = i; st.drag[0].travel = 0.f; }
        bool away = false;
        if (act && ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            st.drag[0].travel += std::fabs(io.MouseDelta.x) + std::fabs(io.MouseDelta.y);
            away = g.stops.size() > 2 && std::fabs(io.MousePos.y - cy) > 28_dp;
            float nt = t_of(io.MousePos.x);
            if (nt != g.stops[i].pos && st.drag[0].travel > 2_dp) { g.stops[i].pos = nt; changed = true; }
        }
        if (ImGui::IsItemDeactivated()) {
            if (g.stops.size() > 2 && std::fabs(io.MousePos.y - cy) > 28_dp && st.drag[0].travel > 2_dp) remove = i;
            else if (st.drag[0].travel <= 2_dp) picked = i;
        }
        if (hov && ImGui::IsMouseReleased(ImGuiMouseButton_Right) && g.stops.size() > 2) remove = i;
        if (hov) tip(true, (const void*)(uintptr_t)ImGui::GetItemID(), ui_text("ui.remove_color"));
        float hv = anim(ImGui::GetID("h"), hov || act ? 1.f : 0.f, 18.f);
        float gone = anim(ImGui::GetID("away"), away ? 1.f : 0.f, 18.f);
        ImVec2 at = away ? ImVec2(kc.x, io.MousePos.y) : kc;
        float a = 1.f - gone * 0.6f;
        dl->AddCircleFilled(at + ImVec2(0, 1_dp), kr + 1_dp + hv, col(ImVec4(0, 0, 0, 0.25f), a));
        dl->AddCircleFilled(at, kr + hv, col(ImVec4(1, 1, 1, 1), a));
        dl->AddCircleFilled(at, kr - 2.5_dp + hv * 0.5f, col(with_alpha(g.stops[i].color, 1.f), a));
        if (st.stop == i && popup_is_open("##stop")) dl->AddCircle(at, kr + 2.5_dp + hv, col(T().accent), 0, 1.5_dp);
        ImGui::PopID();
    }
    if (bar_clicked && remove < 0 && picked < 0 && (int)g.stops.size() < Gradient::kMaxStops) {
        float t = t_of(io.MousePos.x);
        g.stops.push_back({t, g.eval(t)});
        st.stop = (int)g.stops.size() - 1;
        changed = true;
    }
    (void)bar_hov;
    if (remove >= 0) {
        g.stops.erase(g.stops.begin() + remove);
        if (st.stop == remove) { st.stop = -1; ctx().popups[ImGui::GetID("##stop")].open = false; }
        else if (st.stop > remove) st.stop--;
        changed = true;
    }
    // keep them sorted, and keep track of the one being edited
    if (changed) {
        Gradient::Stop edited = st.stop >= 0 && st.stop < (int)g.stops.size() ? g.stops[st.stop] : Gradient::Stop{-1.f, {}};
        std::stable_sort(g.stops.begin(), g.stops.end(), [](const Gradient::Stop& a, const Gradient::Stop& b) { return a.pos < b.pos; });
        if (edited.pos >= 0.f)
            for (int i = 0; i < (int)g.stops.size(); i++)
                if (g.stops[i].pos == edited.pos && g.stops[i].color.x == edited.color.x && g.stops[i].color.y == edited.color.y && g.stops[i].color.z == edited.color.z) { st.stop = i; break; }
    }
    // a click on a knob picks its colour
    if (picked >= 0) {
        st.stop = picked;
        ImGui::SetCursorScreenPos(ImVec2(x_of(g.stops[picked].pos) - kr, cy - kr));
        ImGui::Dummy(ImVec2(kr * 2.f, kr * 2.f));
        popup_open("##stop", true);
        sync_picker_hsv(st.color, g.stops[picked].color);
    }
    if (st.stop >= 0 && st.stop < (int)g.stops.size()) {
        ColorEdit e;
        e.v = &g.stops[st.stop].color;
        e.c2_default = e.show0 = e.show1 = *e.v;
        e.alpha = true;
        float kx = x_of(g.stops[st.stop].pos);
        if (color_popup(e, st.color, "##stop", Box(ImVec2(kx - kr, cy - kr), ImVec2(kx + kr, cy + kr))) & ColorEdit::Value) changed = true;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, K_FIELD));
    return changed;
}

namespace ui {
bool gradient(const char* label, Gradient* g) {
    return control(label, [&](RowSpec& r, bool labelled) { return gradient_core(r, g, row_width(labelled, 200_dp), state(ImGui::GetID("##st"))); });
}

// ---------------------------------------------------------------------------------------------
// Sections, tabs, trees
// ---------------------------------------------------------------------------------------------
bool begin_section(const char* label, bool default_open, const char* icon) {
    Context& c = ctx();
    bool pushed = scope_begin();
    std::string shown = shown_label(label);
    ImGui::PushID(label);
    ImGuiStorage* store = ImGui::GetStateStorage();
    bool* open = store->GetBoolRef(ImGui::GetID("##open"), default_open);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = (c.next_width > 0.f ? c.next_width : avail_w());
    c.next_width = 0.f;
    const float h = 32_dp;
    if (ImGui::InvisibleButton("##head", ImVec2(w, h))) *open = !*open;
    bool hov = ImGui::IsItemHovered();
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float t = anim(ImGui::GetID("t"), *open ? 1.f : 0.f, 14.f);
    if (hv > 0.f) dl->AddRectFilled(p, p + ImVec2(w, h), col(T().hover, hv * 0.5f), 7_rd);
    Box hb = Box::at(p, ImVec2(w, h)).inset(8_dp, 0.f);
    // chevron: right when closed, down when open
    ImVec2 cc = hb.take_left(12_dp, 8_dp).center();
    float ang = (1.f - ease_out(t)) * -IM_PI * 0.5f;
    float cs = std::cos(ang), sn = std::sin(ang);
    ImVec2 pts[3] = {ImVec2(-4_dp, -2_dp), ImVec2(0.f, 2_dp), ImVec2(4_dp, -2_dp)};
    for (auto& q : pts) q = ImVec2(cc.x + q.x * cs - q.y * sn, cc.y + q.x * sn + q.y * cs);
    polyline(dl, pts, 3, col(mix(T().muted, T().text, hv)), 1.6_dp);
    if (icon && *icon) icon_in(dl, hb.take_left(16_dp, 8_dp), 15_dp, col(T().muted), icon);
    text_in(dl, c.bold, c.fs, hb, col(T().text), shown.c_str());
    SectionFrame f;
    f.start = ImVec2(p.x, p.y + h + 2_dp);
    f.w = w;
    f.t = t;
    f.height_id = ImGui::GetID("##h");
    f.pushed_scope = pushed;
    if (t <= 0.001f) {
        ImGui::SetCursorScreenPos(p);
        ImGui::Dummy(ImVec2(w, h));
        ImGui::PopID();
        scope_end(pushed);
        return false;
    }
    float last = store->GetFloat(f.height_id, 0.f);
    f.clipped = t < 0.999f;
    ImGui::SetCursorScreenPos(f.start);
    if (f.clipped) ImGui::PushClipRect(f.start, f.start + ImVec2(w, std::max(0.f, last * ease_out(t))), true);
    ImGui::BeginGroup();
    c.sections.push_back(f);
    return true;
}

void end_section() {
    Context& c = ctx();
    IM_ASSERT(!c.sections.empty() && "end_section() without begin_section()");
    if (c.sections.empty()) return;
    SectionFrame f = c.sections.back();
    c.sections.pop_back();
    ImGui::EndGroup();
    float h = ImGui::GetItemRectSize().y;
    ImGui::GetStateStorage()->SetFloat(f.height_id, h);
    if (f.clipped) ImGui::PopClipRect();
    ImGui::SetCursorScreenPos(ImVec2(f.start.x, f.start.y - 2_dp - 32_dp));
    ImGui::Dummy(ImVec2(f.w, 32_dp + 2_dp + std::round(h * ease_out(f.t))));
    ImGui::PopID();
    scope_end(f.pushed_scope);
}

bool tabs(const char* id, int* sel, const std::vector<std::string>& labels) {
    Scope scope;
    Context& c = ctx();
    ImGui::PushID(id);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = (c.next_width > 0.f ? c.next_width : avail_w());
    c.next_width = 0.f;
    const float h = 34_dp, gap = 18_dp;
    bool changed = false;
    float x = p.x, ul_x = p.x, ul_w = 0.f;
    float fs = c.fs - 0.5_dp;
    for (int i = 0; i < (int)labels.size(); i++) {
        float tw = text_w(c.body, fs, labels[i].c_str());
        ImGui::SetCursorScreenPos(ImVec2(x, p.y));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##tab", ImVec2(tw + 4_dp, h)) && *sel != i) { *sel = i; changed = true; }
        float hv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
        float on = anim(ImGui::GetID("on"), *sel == i ? 1.f : 0.f, 16.f);
        ImGui::PopID();
        text_in(dl, c.body, fs, Box(ImVec2(x + 2_dp, p.y), ImVec2(x + tw + 2_dp, p.y + h - 2_dp)), col(mix(mix(T().muted, T().text, hv * 0.6f), T().text, on)), labels[i].c_str());
        if (*sel == i) { ul_x = x; ul_w = tw + 4_dp; }
        x += tw + 4_dp + gap;
    }
    dl->AddLine(ImVec2(p.x, p.y + h - 0.5_dp), ImVec2(p.x + w, p.y + h - 0.5_dp), col(T().border), 1_dp);
    // the underline slides (kept relative to the control, so scrolling never animates it)
    float ax = anim(ImGui::GetID("ulx"), ul_x - p.x, 16.f), aw = anim(ImGui::GetID("ulw"), ul_w, 16.f);
    if (aw > 0.5f) dl->AddRectFilled(ImVec2(p.x + ax, p.y + h - 2_dp), ImVec2(p.x + ax + aw, p.y + h), col(T().accent), 1_dp);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h + 6_dp));
    ImGui::PopID();
    return changed;
}
bool tabs(const char* id, int* sel, std::initializer_list<const char*> labels) {
    return tabs(id, sel, std::vector<std::string>(labels.begin(), labels.end()));
}

bool tree_node(const char* label, const TreeOpts& o, bool* clicked) {
    Scope scope;
    Context& c = ctx();
    std::string shown = shown_label(label);
    ImGui::PushID(label);
    ImGuiStorage* store = ImGui::GetStateStorage();
    bool* open = store->GetBoolRef(ImGui::GetID("##open"), o.default_open);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = avail_w();
    const float h = 28_dp;
    bool pressed = ImGui::InvisibleButton("##node", ImVec2(w, h));
    bool hov = ImGui::IsItemHovered();
    if (pressed && !o.leaf) *open = !*open;
    if (clicked) *clicked = pressed;
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float t = anim(ImGui::GetID("t"), *open && !o.leaf ? 1.f : 0.f, 16.f);
    float sel = anim(ImGui::GetID("s"), o.selected ? 1.f : 0.f, 16.f);
    if (sel > 0.f) dl->AddRectFilled(p, p + ImVec2(w, h), col(with_alpha(T().accent, 0.16f), sel), 6_rd);
    if (hv > 0.f) dl->AddRectFilled(p, p + ImVec2(w, h), col(T().hover, hv * 0.5f), 6_rd);
    Box b = Box::at(p, ImVec2(w, h)).inset(6_dp, 0.f);
    Box cb = b.take_left(12_dp, 6_dp);
    if (!o.leaf) {
        ImVec2 cc = cb.center();
        float ang = (1.f - ease_out(t)) * -IM_PI * 0.5f;
        float cs = std::cos(ang), sn = std::sin(ang);
        ImVec2 pts[3] = {ImVec2(-3.5_dp, -1.75_dp), ImVec2(0.f, 1.75_dp), ImVec2(3.5_dp, -1.75_dp)};
        for (auto& q : pts) q = ImVec2(cc.x + q.x * cs - q.y * sn, cc.y + q.x * sn + q.y * cs);
        polyline(dl, pts, 3, col(mix(T().faint, T().text, hv)), 1.5_dp);
    }
    if (o.icon && *o.icon) icon_in(dl, b.take_left(15_dp, 7_dp), 14_dp, col(mix(T().muted, T().accent_text, sel)), o.icon);
    text_in(dl, c.body, c.fs - 0.5_dp, b, col(mix(T().text, T().accent_text, sel)), shown.c_str());
    ImGui::PopID();
    if (o.leaf || !*open) return false;
    ImGui::Indent(18_dp);
    ImGui::PushID(label);
    return true;
}

void tree_pop() {
    ImGui::PopID();
    ImGui::Unindent(18_dp);
}

// ---------------------------------------------------------------------------------------------
// Tables on ImGui's tables, in Tessera's colours
// ---------------------------------------------------------------------------------------------
bool begin_table(const char* id, const std::vector<std::string>& headers, const TableOpts& o) {
    Context& c = ctx();
    if (headers.empty()) return false;
    bool pushed = scope_begin();
    ImGui::PushStyleColor(ImGuiCol_TableHeaderBg, T().raised);
    ImGui::PushStyleColor(ImGuiCol_TableBorderStrong, T().border);
    ImGui::PushStyleColor(ImGuiCol_TableBorderLight, with_alpha(T().border, T().border.w * 0.7f));
    ImGui::PushStyleColor(ImGuiCol_TableRowBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_TableRowBgAlt, with_alpha(T().hover, T().hover.w * 0.45f));
    ImGui::PushStyleColor(ImGuiCol_HeaderHovered, T().hover);
    ImGui::PushStyleColor(ImGuiCol_HeaderActive, T().hover);
    ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(8_dp, 6_dp));
    ImGuiTableFlags flags = ImGuiTableFlags_BordersOuter | ImGuiTableFlags_BordersInnerH | ImGuiTableFlags_SizingStretchProp;
    if (o.striped) flags |= ImGuiTableFlags_RowBg;
    if (o.resizable) flags |= ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV;
    if (o.sortable) flags |= ImGuiTableFlags_Sortable;
    if (o.height > 0.f) flags |= ImGuiTableFlags_ScrollY;
    bool open = ImGui::BeginTable(id, (int)headers.size(), flags, ImVec2(avail_w(), o.height > 0.f ? dp(o.height) : 0.f));
    if (!open) {
        ImGui::PopStyleVar();
        ImGui::PopStyleColor(7);
        scope_end(pushed);
        return false;
    }
    c.tables.push_back(pushed);
    if (o.height > 0.f) ImGui::TableSetupScrollFreeze(0, 1);
    for (auto& h : headers) ImGui::TableSetupColumn(h.c_str());
    ImGui::PushStyleColor(ImGuiCol_Text, T().muted);
    if (c.bold) ImGui::PushFont(c.bold, c.fs - 1.5_dp);
    ImGui::TableHeadersRow();
    if (c.bold) ImGui::PopFont();
    ImGui::PopStyleColor();
    return true;
}
bool begin_table(const char* id, std::initializer_list<const char*> headers, const TableOpts& o) {
    return begin_table(id, std::vector<std::string>(headers.begin(), headers.end()), o);
}

void table_row(std::initializer_list<const char*> cells) {
    ImGui::TableNextRow();
    for (const char* s : cells) {
        if (!ImGui::TableNextColumn()) break;
        ImGui::TextUnformatted(s ? s : "");
    }
}

bool table_sort(int* column, bool* ascending) {
    ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs();
    if (!specs || !specs->SpecsDirty || specs->SpecsCount < 1) return false;
    if (column) *column = specs->Specs[0].ColumnIndex;
    if (ascending) *ascending = specs->Specs[0].SortDirection != ImGuiSortDirection_Descending;
    specs->SpecsDirty = false;
    return true;
}

void end_table() {
    Context& c = ctx();
    IM_ASSERT(!c.tables.empty() && "end_table() without begin_table()");
    if (c.tables.empty()) return;
    bool pushed = c.tables.back();
    c.tables.pop_back();
    ImGui::EndTable();
    ImGui::PopStyleVar();
    ImGui::PopStyleColor(7);
    scope_end(pushed);
}

} // namespace ui
} // namespace ts
