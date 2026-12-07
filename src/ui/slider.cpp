// Tessera sliders: one handle or two, on a linear or logarithmic track, with steps, ticks and named stops.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace ts {

#define K_SLIDER (style::metrics().slider)
#define K_SLIDER_STOPS (14_dp)   // the line of stop labels under the track

static void slider_track(ImDrawList* dl, ImVec2 a, float w, float f0, float f1) {
    const float th = 4_dp;
    ImVec2 ta(a.x, a.y - th * 0.5f), tb(a.x + w, a.y + th * 0.5f);
    fill_rect(dl, ta, tb, col(raw(ctx().dark) ? T().hover : ImVec4(0.88f, 0.89f, 0.92f, 1.f)), th * 0.5f);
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

// Where values sit along the track: linear, or logarithmic when asked for and the range allows it.
struct SliderMap {
    float mn, mx;
    bool log;
    SliderMap(float a, float b, const ui::SliderOpts& o) : mn(a), mx(b), log(o.log && a > 0.f && b > a) {}
    float frac(float v) const {
        if (mx == mn) return 0.f;
        if (log) return v <= mn ? 0.f : saturate(std::log(v / mn) / std::log(mx / mn));
        return saturate((v - mn) / (mx - mn));
    }
    float value(float f) const { return log ? mn * std::pow(mx / mn, saturate(f)) : mn + (mx - mn) * saturate(f); }
};

static float slider_precision(int kind, const char* fmt, float mn, float mx) {
    if (kind == SliderInt) return 1.f;
    int d = fmt_decimals(fmt);
    return d >= 0 ? std::pow(10.f, (float)-d) : (mx - mn) / 100.f;
}

// The step of a click on an end of the track or a notch of the mouse wheel: the slider's step, or
// the format's precision but no finer than a hundredth of the range, so a wheel crosses a slider in
// a sensible number of notches.
static float slider_nudge(int kind, const char* fmt, float mn, float mx, const ui::SliderOpts& o) {
    if (o.step > 0.f) return kind == SliderInt ? std::max(1.f, std::round(o.step)) : o.step;
    float step = slider_precision(kind, fmt, mn, mx);
    float hundredth = (mx - mn) / 100.f;
    if (step >= hundredth) return step;
    float q = std::ceil(hundredth / step - 1e-4f) * step;   // a whole number of steps
    if (kind == SliderInt) q = std::max(1.f, std::round(q));
    return q;
}

float ui::slider_height(const SliderOpts& o) { return std::round(K_SLIDER + (o.stops.empty() ? 0.f : K_SLIDER_STOPS)); }

// Slider row: label and value on top (click the value to type one), track below. Range sliders
// have two knobs. compact: no label row, just the track (the value shows as a tooltip).
bool slider_core(const RowSpec& r, int kind, void* vp, float mn, float mx, const char* fmt, const ui::SliderOpts& o, detail::SliderState& st, float w, bool compact) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool is_int = kind == SliderInt;
    bool is_range = kind == SliderRange;
    float* fv = (float*)vp;
    int* iv = (int*)vp;
    ImVec2* rv = (ImVec2*)vp;
    const SliderMap map(mn, mx, o);
    const float stops_h = o.stops.empty() ? 0.f : K_SLIDER_STOPS;
    const float label_h = compact ? 0.f : 20_dp;
    const float track_h = K_SLIDER - 20_dp;   // the track's band, centred on the track (follows the density)
    const float total_h = label_h + track_h + stops_h;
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

    // a value on the step and at the format's precision; typed values may leave the range (soft)
    auto snap = [&](float v) {
        if (o.step > 0.f) v = mn + std::round((v - mn) / o.step) * o.step;
        return is_int ? (float)std::lround(v) : quantize(v, fmt);
    };
    auto limit = [&](float v, bool typed) { return typed && o.soft ? v : clampf(v, std::min(mn, mx), std::max(mn, mx)); };

    auto begin_edit = [&] {
        if (compact) return;
        st.editing = true;
        if (is_int) snprintf(st.edit_buf, sizeof st.edit_buf, "%d", *iv);
        else {
            int d = std::max(0, fmt_decimals(fmt));
            snprintf(st.edit_buf, sizeof st.edit_buf, "%.*f", d, *fv);
        }
    };
    auto commit = [&](float v, bool typed) {
        v = limit(snap(v), typed);
        if (is_int) {
            int nv = (int)std::lround(v);
            if (nv != *iv) { *iv = nv; changed = true; }
        } else if (v != *fv) { *fv = v; changed = true; }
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
    const float mouse_x = ImGui::GetIO().MousePos.x;
    auto knob_x = [&](float v) { return p.x + pad + tw * map.frac(v); };
    // the value under the mouse, pulled onto a named stop when the mouse is close to it
    auto mouse_value = [&] {
        for (const ui::SliderStop& s : o.stops)
            if (std::fabs(knob_x(s.value) - mouse_x) < 7_dp) return s.value;
        return map.value((mouse_x - (p.x + pad)) / tw);
    };
    if (ImGui::IsItemActivated() && is_range) {
        float mv = mouse_value();
        st.handle = std::fabs(mv - rv->x) <= std::fabs(mv - rv->y) ? 0 : 1;
        if (rv->x == rv->y) st.handle = mv > rv->y ? 1 : 0;
    }
    // the ends of the track step the value (holding repeats) instead of jumping to the end; a press
    // on a knob that sits there still drags it
    const float mult = ImGui::GetIO().KeyShift ? 10.f : 1.f;
    const float nudge = slider_nudge(kind, fmt, mn, mx, o) * mult;
    auto stepped = [&](float v, int dir) {   // one nudge from v (logarithmic tracks: a hundredth of the track)
        if (map.log && o.step <= 0.f) return map.value(map.frac(v) + dir * 0.01f * mult);
        return v + dir * nudge;
    };
    auto end_zone = [&](float x) { return x < p.x + pad + 9_dp ? -1 : x > p.x + w - pad - 9_dp ? 1 : 0; };
    auto step_by = [&](int dir, int handle) {
        if (is_range) {
            ImVec2& rr = *rv;
            if (handle == 0) { float nv = clampf(snap(stepped(rr.x, dir)), mn, rr.y); changed |= nv != rr.x; rr.x = nv; }
            else { float nv = clampf(snap(stepped(rr.y, dir)), rr.x, mx); changed |= nv != rr.y; rr.y = nv; }
        } else commit(stepped(is_int ? (float)*iv : *fv, dir), false);
    };
    if (ImGui::IsItemActivated()) {
        st.end_step = end_zone(mouse_x);
        float kr = 9_dp;
        if (st.end_step != 0) {
            bool on_knob = is_range ? (std::fabs(mouse_x - knob_x(rv->x)) < kr || std::fabs(mouse_x - knob_x(rv->y)) < kr)
                                    : std::fabs(mouse_x - knob_x(is_int ? (float)*iv : *fv)) < kr;
            if (on_knob) st.end_step = 0;
        }
        if (st.end_step != 0) step_by(st.end_step, st.end_step < 0 ? 0 : 1);
    } else if (act && st.end_step != 0 && end_zone(mouse_x) == st.end_step && ImGui::IsMouseClicked(ImGuiMouseButton_Left, true)) {
        step_by(st.end_step, st.end_step < 0 ? 0 : 1);
    }
    if (!act) st.end_step = 0;
    // the mouse wheel steps a hovered slider (and keeps the page from scrolling under it)
    if (ImGui::IsItemHovered() && !st.editing) {
        ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);
        float wheel = ImGui::GetIO().MouseWheel;
        if (wheel != 0.f) {
            int dir = wheel > 0.f ? 1 : -1;
            int handle = is_range ? (std::fabs(mouse_x - knob_x(rv->x)) <= std::fabs(mouse_x - knob_x(rv->y)) ? 0 : 1) : 0;
            if (is_range && rv->x == rv->y) handle = dir > 0 ? 1 : 0;
            step_by(dir, handle);
        }
    }
    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !is_range && st.end_step == 0) begin_edit();
    if (act && st.end_step == 0) {
        float mv = mouse_value();
        if (is_range) {
            ImVec2& rr = *rv;
            float q = snap(mv);
            if (st.handle == 0) { float nv = std::min(q, rr.y); changed |= nv != rr.x; rr.x = nv; }
            else { float nv = std::max(q, rr.x); changed |= nv != rr.y; rr.y = nv; }
        } else commit(mv, false);
    }
    // arrow keys nudge a hovered slider (Shift = 10 steps)
    bool row_hov = ImGui::IsMouseHoveringRect(p, p + ImVec2(w, total_h)) && ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
    if (row_hov && !st.editing && !is_range && !ImGui::GetIO().WantTextInput && !c.search[0]) {
        float cur = is_int ? (float)*iv : *fv;
        float step = (o.step > 0.f ? nudge / mult : slider_precision(kind, fmt, mn, mx)) * mult;
        auto key_step = [&](int dir) { return map.log && o.step <= 0.f ? stepped(cur, dir) : cur + dir * step; };
        if (ImGui::IsKeyPressed(ImGuiKey_RightArrow) || ImGui::IsKeyPressed(ImGuiKey_UpArrow)) commit(key_step(1), false);
        if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow) || ImGui::IsKeyPressed(ImGuiKey_DownArrow)) commit(key_step(-1), false);
    }
    float hv = anim(ImGui::GetID("h"), hov || row_hov ? 1.f : 0.f, 18.f);
    float ac = anim(ImGui::GetID("a"), act ? 1.f : 0.f, 20.f);
    float vh = anim(ImGui::GetID("vh"), val_hov ? 1.f : 0.f, 20.f);

    if (!compact) {
        row_label(dl, r, p, label_h, hv, w - vw - 16_dp);
        if (!st.editing) {
            Box vb(ImVec2(p.x + w - vw, p.y), ImVec2(p.x + w, p.y + label_h));
            if (vh > 0.f) dl->AddRectFilled(vb.min - ImVec2(6_dp, 1_dp), vb.max + ImVec2(6_dp, 1_dp), col(T().hover, vh * 0.8f), 5_rd);
            float lit = r.lit ? 1.f : std::max(ac, std::max(hv * 0.5f, vh));
            text_in(dl, c.body, c.fs - 0.5_dp, vb, col(mix(T().muted, T().accent_text, lit)), buf, AlignRight);
        }
    }

    float ty = std::round(p.y + label_h + track_h * 0.5f);
    ImVec2 ta(p.x + pad, ty);
    float lo_f, hi_f;   // the filled part of the track
    if (is_range) {
        lo_f = anim(ImGui::GetID("f0"), map.frac(rv->x), 28.f);
        hi_f = anim(ImGui::GetID("f1"), map.frac(rv->y), 28.f);
    } else {
        lo_f = 0.f;
        hi_f = anim(ImGui::GetID("f"), map.frac(is_int ? (float)*iv : *fv), 28.f);
    }
    slider_track(dl, ta, tw, lo_f, hi_f);
    // ticks and stops: small marks on the track, light on the filled part
    auto tick = [&](float f) {
        float x = std::round(ta.x + tw * f);
        bool on = f >= lo_f - 1e-4f && f <= hi_f + 1e-4f;
        dl->AddCircleFilled(ImVec2(x, ty), 1.25_dp, col(on ? T().on_accent : T().muted, on ? 0.75f : 0.7f));
    };
    if (o.ticks >= 2) for (int i = 0; i < o.ticks; i++) tick((float)i / (float)(o.ticks - 1));
    if (!o.stops.empty()) {
        float shown = is_range ? -1.f : (is_int ? (float)*iv : *fv);
        const float fs = style::text_size(style::TextSize::Tiny);
        for (const ui::SliderStop& s : o.stops) {
            float f = map.frac(s.value);
            tick(f);
            float lw = text_w(c.body, fs, s.label.c_str());
            float cx = std::round(ta.x + tw * f);
            float x0 = clampf(cx - lw * 0.5f, p.x, p.x + w - lw);   // labels at the ends stay inside the row
            bool here = shown >= 0.f ? std::fabs(shown - s.value) < 1e-4f : (std::fabs(rv->x - s.value) < 1e-4f || std::fabs(rv->y - s.value) < 1e-4f);
            Box lb(ImVec2(x0, ty + track_h * 0.5f - 4_dp), ImVec2(x0 + lw, ty + track_h * 0.5f - 4_dp + stops_h));
            text_in(dl, c.body, fs, lb, col(here ? T().accent_text : mix(T().faint, T().muted, hv)), s.label.c_str());
        }
    }
    if (is_range) {
        slider_knob(dl, ImVec2(ta.x + tw * lo_f, ty), hv, act && st.handle == 0 ? ac : 0.f);
        slider_knob(dl, ImVec2(ta.x + tw * hi_f, ty), hv, act && st.handle == 1 ? ac : 0.f);
    } else slider_knob(dl, ImVec2(ta.x + tw * hi_f, ty), hv, ac);

    // inline value editor: a compact field in place of the value, same height as the label row
    if (st.editing) {
        const float eh = 24_dp;
        float ew = std::max(72_dp, vw + 28_dp);
        ImVec2 ea(std::round(p.x + w - ew), std::round(p.y + (label_h - eh) * 0.5f));
        dl->AddRectFilled(ea, ea + ImVec2(ew, eh), col(T().raised), 6_rd);
        stroke_rect(dl, ea, ea + ImVec2(ew, eh), col(T().accent), 6_rd, 1.f);
        dl->AddRectFilled(ea - ImVec2(3_dp, 3_dp), ea + ImVec2(ew + 3_dp, eh + 3_dp), col(T().accent, 0.12f), 9_rd);
        const float epad = 4_dp;
        Box edit_box(ea, ea + ImVec2(ew, eh));
        rigid_begin(dl, &edit_box);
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
        rigid_end();
        if (cancel) st.editing = false;
        else if (done || lost) {
            st.editing = false;
            if (st.edit_buf[0]) commit((float)atof(st.edit_buf), true);
        }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, total_h));
    return changed;
}

} // namespace ts
