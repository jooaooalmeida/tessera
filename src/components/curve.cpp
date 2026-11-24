// component::CurveEditor: points joined by a smooth monotone line.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ts {
namespace component {
using namespace style::literals;

// ---------------------------------------------------------------------------------------------
// Curve editor: points joined by a smooth monotone line. Click empty space to add a point, drag a
// point to move it, double-click (or hover + Delete) to remove it. The end points only move up and down.
// ---------------------------------------------------------------------------------------------
float CurveEditor::height(float width) const {
    (void)width;
    return 20_dp + 6_dp + 132_dp;
}

void CurveEditor::clamp(Curve& value) const { value.normalize(); }

// Presets in the right-click menu (CSS easing curves).
bool CurveEditor::menu(Curve& value) {
    struct Preset { const char* key; ImVec4 bezier; bool linear; };
    static const Preset presets[] = {
        {"ui.curve_linear", ImVec4(0.f, 0.f, 1.f, 1.f), true},
        {"ui.curve_ease_in", ImVec4(0.42f, 0.f, 1.f, 1.f), false},
        {"ui.curve_ease_out", ImVec4(0.f, 0.f, 0.58f, 1.f), false},
        {"ui.curve_ease_in_out", ImVec4(0.42f, 0.f, 0.58f, 1.f), false},
        {"ui.curve_s", ImVec4(0.8f, 0.f, 0.2f, 1.f), false},
    };
    bool changed = false;
    ui::menu_header(i18n::builtin("ui.curve_presets"));
    for (const Preset& p : presets) {
        Curve c = p.linear ? Curve() : Curve::from_bezier(p.bezier);
        if (ui::menu_item(i18n::builtin(p.key), {.icon = TS_ICON_SPLINE, .checked = c == value})) { value = c; changed = true; }
    }
    return changed;
}

bool CurveEditor::draw(Ctx& cx, Curve& cv) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = cx.dl;
    ImVec2 p = cx.row.min;
    float w = cx.row.w();
    if (cv.points.size() < 2) cv.normalize();
    std::vector<ImVec2>& pts = cv.points;
    const float label_h = 20_dp, bh = 132_dp, pad = 12_dp, grab = 9_dp;

    ImVec2 a(p.x, p.y + label_h + 6_dp), b(p.x + w, a.y + bh);
    ImVec2 ia = a + ImVec2(pad, pad), ib = b - ImVec2(pad, pad);
    auto map = [&](ImVec2 q) { return ImVec2(ia.x + (ib.x - ia.x) * q.x, ib.y - (ib.y - ia.y) * q.y); };
    auto unmap = [&](ImVec2 m) {
        return ImVec2(std::round(std::clamp((m.x - ia.x) / (ib.x - ia.x), 0.f, 1.f) * 100.f) / 100.f, std::round(std::clamp((ib.y - m.y) / (ib.y - ia.y), 0.f, 1.f) * 100.f) / 100.f);
    };

    // interaction
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##curve", b - a);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImVec2 m = ImGui::GetIO().MousePos;
    int near = -1;
    float best = grab * grab;
    for (int i = 0; i < (int)pts.size(); i++) {
        ImVec2 dv = m - map(pts[i]);
        float d = dv.x * dv.x + dv.y * dv.y;
        if (d <= best) { best = d; near = i; }
    }
    bool changed = false;
    auto removable = [&](int i) { return i > 0 && i < (int)pts.size() - 1; };
    if (ImGui::IsItemActivated()) {
        handle_ = near;
        if (near < 0 && (int)pts.size() < Curve::kMaxPoints) {   // add a point here and start dragging it
            ImVec2 q = unmap(m);
            size_t at = 1;
            while (at < pts.size() - 1 && pts[at].x < q.x) at++;
            if (q.x - pts[at - 1].x >= 0.01f && pts[at].x - q.x >= 0.01f) {
                pts.insert(pts.begin() + (long)at, q);
                handle_ = (int)at;
                changed = true;
            }
        }
    }
    if (hov && near >= 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && removable(near)) {
        pts.erase(pts.begin() + near);
        handle_ = -1;
        near = -1;
        changed = true;
    } else if (act && handle_ >= 0 && handle_ < (int)pts.size()) {
        int i = handle_;
        ImVec2 q = unmap(m);
        if (i == 0) q.x = 0.f;
        else if (i == (int)pts.size() - 1) q.x = 1.f;
        else q.x = std::clamp(q.x, pts[i - 1].x + 0.01f, pts[i + 1].x - 0.01f);   // points keep their order
        if (q.x != pts[i].x || q.y != pts[i].y) { pts[i] = q; changed = true; }
    }
    if (!act) handle_ = -1;
    if (hov && !act && near >= 0 && removable(near) && !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        pts.erase(pts.begin() + near);
        near = -1;
        changed = true;
    }
    ui::tooltip(hov && !act, row(), *tooltip_text() ? tooltip_text() : i18n::builtin("ui.curve_hint"));
    if (hov || act) ImGui::SetMouseCursor(near >= 0 || handle_ >= 0 ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);

    // label row: the point under the cursor (or being dragged) reads out its position
    int focus = handle_ >= 0 ? handle_ : (hov ? near : -1);
    char val[48] = "";
    if (focus >= 0 && focus < (int)pts.size()) snprintf(val, sizeof val, "%.2f, %.2f", pts[focus].x, pts[focus].y);
    else snprintf(val, sizeof val, "%d", (int)pts.size());
    float vw = draw::text_size(val, {.size = style::TextSize::Hint}).x;
    float need = draw::text_size(label()).x + 40_dp + (*badge_text() ? 40_dp : 0.f) + (*tooltip_text() ? 18_dp : 0.f);
    bool show_val = need + vw <= w || focus >= 0;
    draw_label(cx, p, label_h, 0.f, show_val ? w - vw - 12_dp : w);
    if (show_val) {
        float inset = focus < 0 ? 6_dp : 0.f;   // the count pill's padding stays inside the row
        Box vb(ImVec2(p.x + w - vw - inset, p.y), ImVec2(p.x + w - inset, p.y + label_h));
        if (focus < 0) {   // a point count in a small pill
            Box pill = vb.inset(-6_dp, 1_dp);
            draw::fill(pill, t.raised, 9_dp, 1.f, dl);
        }
        draw::text_in(vb, val, {.color = focus >= 0 ? t.accent_text : t.muted, .size = style::TextSize::Hint, .align = draw::Align::Right, .dl = dl});
    }

    // canvas
    dl->AddRectFilled(a, b, style::col(t.raised), 8_dp);
    dl->AddRect(a, b, style::col(style::mix(t.border, t.faint, hov ? 0.4f : 0.f)), 8_dp);
    for (int i = 1; i < 4; i++) {   // quarter grid
        float gx = std::floor(ia.x + (ib.x - ia.x) * i / 4.f) + 0.5f, gy = std::floor(ia.y + (ib.y - ia.y) * i / 4.f) + 0.5f;
        dl->AddLine(ImVec2(gx, ia.y), ImVec2(gx, ib.y), style::col(t.border));
        dl->AddLine(ImVec2(ia.x, gy), ImVec2(ib.x, gy), style::col(t.border));
    }
    dl->AddLine(map(ImVec2(0, 0)), map(ImVec2(1, 1)), style::col(t.faint, 0.35f), 1_dp);

    // the curve, with a soft fill under it
    const int samples = 72;
    ImVec2 line[samples + 1];
    for (int i = 0; i <= samples; i++) { float x = (float)i / samples; line[i] = map(ImVec2(x, cv.eval(x))); }
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    ImU32 top = style::col(t.accent, 0.16f), bot = style::col(t.accent, 0.f);
    dl->PrimReserve(samples * 6, samples * 4);
    for (int i = 0; i < samples; i++) {
        ImDrawIdx idx = (ImDrawIdx)dl->_VtxCurrentIdx;
        dl->PrimWriteVtx(line[i], uv, top);
        dl->PrimWriteVtx(line[i + 1], uv, top);
        dl->PrimWriteVtx(ImVec2(line[i + 1].x, ib.y), uv, bot);
        dl->PrimWriteVtx(ImVec2(line[i].x, ib.y), uv, bot);
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 1)); dl->PrimWriteIdx((ImDrawIdx)(idx + 2));
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 2)); dl->PrimWriteIdx((ImDrawIdx)(idx + 3));
    }
    draw::polyline(line, samples + 1, t.accent, 2_dp, dl);

    // a dot running along the curve previews the timing
    if (!animation::reduced()) {
        float x = std::fmod((float)animation::time() * 0.6f, 1.4f);
        if (x <= 1.f) dl->AddCircleFilled(map(ImVec2(x, cv.eval(x))), 3.5_dp, style::col(t.text, 0.8f));
    }
    // a ghost of where a click would add a point
    if (hov && !act && near < 0 && (int)pts.size() < Curve::kMaxPoints) {
        ImVec2 q = unmap(m);
        dl->AddCircle(map(ImVec2(q.x, cv.eval(q.x))), 5_dp, style::col(t.accent, 0.5f), 0, 1.5_dp);
    }
    // points: ends are smaller (they only move vertically)
    for (int i = 0; i < (int)pts.size(); i++) {
        ImVec2 hc = map(pts[i]);
        bool end = !removable(i);
        float hh = animation::anim(ImGui::GetID(0x7C0 + i), (i == near && hov) || i == handle_ ? 1.f : 0.f, 18.f);
        float r = end ? 4.5_dp : 6_dp;
        dl->AddCircleFilled(hc, r + 4_dp * hh, style::col(t.accent, 0.15f * hh));
        dl->AddCircleFilled(hc, r, style::col(t.accent));
        dl->AddCircleFilled(hc, r - 2.5_dp, style::col(ImVec4(1, 1, 1, 1)));
    }
    return changed;
}


} // namespace component
} // namespace ts
