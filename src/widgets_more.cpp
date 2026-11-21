// Tessera widgets, part two: segmented control, curve editor, list editor, preview canvas.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>

namespace ts {

static const Theme& T() { return ctx().theme; }

// ---------------------------------------------------------------------------------------------
// Segmented control: equal segments with a highlight that slides to the selection.
// The highlight offset is relative to the control, so moving or scrolling never animates it.
// ---------------------------------------------------------------------------------------------
int segment_control(const char* id, const char* const* labels, int n, int sel, ImVec2 pos, ImVec2 size, float fs) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushID(id);
    const float pad = 3_dp;
    pos = ImVec2(std::round(pos.x), std::round(pos.y));
    dl->AddRectFilled(pos, pos + size, col(T().raised), 8_dp);
    float sw = (size.x - pad * 2.f) / std::max(1, n);
    // highlight first (under the labels), eased toward the selection
    // the highlight is kept as a fraction (selection index), so a width change never animates it;
    // only a new selection slides
    ImGuiID ix = ImGui::GetID("##ind");
    float target = (float)sel;
    auto it = c.anims.find(ix);
    if (it == c.anims.end() || reduced_motion()) it = c.anims.insert_or_assign(ix, target).first;
    it->second += (target - it->second) * anim_k(18.f);
    if (std::fabs(target - it->second) < 0.002f) it->second = target;
    ImVec2 ha(std::round(pos.x + pad + it->second * sw), pos.y + pad), hb(std::round(ha.x + sw), pos.y + size.y - pad);
    bool dark = *c.dark;
    if (!dark) dl->AddRectFilled(ha + ImVec2(0, 1_dp), hb + ImVec2(0, 1.5_dp), col(T().shadow, 0.6f), 6_dp);
    dl->AddRectFilled(ha, hb, col(dark ? T().hover : T().surface), 6_dp);
    int result = sel;
    for (int i = 0; i < n; i++) {
        ImVec2 a(pos.x + pad + sw * i, pos.y + pad);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##seg", ImVec2(sw, size.y - pad * 2.f))) result = i;
        float hv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
        float at = anim(ImGui::GetID("a"), i == sel ? 1.f : 0.f, 16.f);
        ImGui::PopID();
        text_in(dl, c.body, fs, Box(ImVec2(a.x + 4_dp, pos.y), ImVec2(a.x + sw - 4_dp, pos.y + size.y)), col(mix(mix(T().muted, T().text, hv * 0.6f), T().text, at)), labels[i], AlignCenter);
    }
    ImGui::PopID();
    return result;
}

static float seg_need(Item& it) {
    Context& c = ctx();
    float mw = 0.f;
    for (auto& o : it.options) mw = std::max(mw, text_w(c.body, c.fs - 0.5_dp, o.c_str()));
    return std::round((mw + 22_dp) * (float)it.options.size() + 6_dp);
}

static bool seg_inline(Item& it, float w) {
    Context& c = ctx();
    float lw = text_w(c.body, c.fs, it.label.c_str()) + (it.tooltip.empty() ? 0.f : 18_dp) + 16_dp;
    return it.label.empty() || lw + seg_need(it) <= w;
}

float segmented_height(Item& it, float w) { return seg_inline(it, w) ? 32_dp : 20_dp + 4_dp + 32_dp; }

void draw_segmented(Item& it, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool inl = seg_inline(it, w);
    std::vector<const char*> labels;
    for (auto& o : it.options) labels.push_back(o.c_str());
    int& v = *(int*)it.s->ptr();
    ImVec2 sp;
    ImVec2 ss;
    if (inl) {
        float need = std::min(seg_need(it), w);
        ss = ImVec2(it.label.empty() ? w : need, 30_dp);
        sp = ImVec2(p.x + w - ss.x, p.y + 1_dp);
        ImGui::SetCursorScreenPos(p);
        ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - ss.x - 8_dp), 32_dp));
        tip(ImGui::IsItemHovered(), &it, it.tooltip.c_str());
        if (!it.label.empty()) label_text(dl, it, p, 32_dp, ImGui::IsItemHovered() ? 1.f : 0.f, w - ss.x - 8_dp);
    } else {
        label_text(dl, it, p, 20_dp, 0.f, w);
        sp = ImVec2(p.x, p.y + 24_dp);
        ss = ImVec2(w, 32_dp);
    }
    int nv = segment_control("##segc", labels.data(), (int)labels.size(), std::min(std::max(v, 0), (int)labels.size() - 1), sp, ss, c.fs - 0.5_dp);
    if (nv != v) { v = nv; fire_changed(it.s); }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, segmented_height(it, w)));
}

// ---------------------------------------------------------------------------------------------
// Curve editor: CSS-style cubic bezier, two handles. y is up; values stay within 0..1.
// ---------------------------------------------------------------------------------------------
void draw_curve(Item& it, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec4& cv = *(ImVec4*)it.s->ptr();
    const float label_h = 20_dp, bh = 132_dp, pad = 12_dp;
    char val[48];
    snprintf(val, sizeof val, "%.2f, %.2f, %.2f, %.2f", cv.x, cv.y, cv.z, cv.w);
    // the numbers show only when they fit beside the label (or while a handle is dragged)
    float vw = text_w(c.body, c.fs - 2_dp, val);
    float need = text_w(c.body, c.fs, it.label.c_str()) + 60_dp + (it.badge.empty() ? 0.f : 40_dp) + (it.tooltip.empty() ? 0.f : 18_dp);
    bool show_val = need + vw <= w || ImGui::GetActiveID() == ImGui::GetID("##curve");
    label_text(dl, it, p, label_h, 0.f, show_val ? w - vw - 12_dp : w);
    if (show_val) text_in(dl, c.body, c.fs - 2_dp, Box(ImVec2(p.x + w - vw, p.y), ImVec2(p.x + w, p.y + label_h)), col(T().faint), val, AlignRight);

    ImVec2 a(p.x, p.y + label_h + 6_dp), b(p.x + w, a.y + bh);
    dl->AddRectFilled(a, b, col(T().raised), 8_dp);
    dl->AddRect(a, b, col(T().border), 8_dp);
    ImVec2 ia = a + ImVec2(pad, pad), ib = b - ImVec2(pad, pad);
    auto map = [&](float x, float y) { return ImVec2(ia.x + (ib.x - ia.x) * x, ib.y - (ib.y - ia.y) * y); };
    for (int i = 1; i < 4; i++) {   // quarter grid
        float gx = std::floor(ia.x + (ib.x - ia.x) * i / 4.f) + 0.5f, gy = std::floor(ia.y + (ib.y - ia.y) * i / 4.f) + 0.5f;
        dl->AddLine(ImVec2(gx, ia.y), ImVec2(gx, ib.y), col(T().border));
        dl->AddLine(ImVec2(ia.x, gy), ImVec2(ib.x, gy), col(T().border));
    }
    dl->AddLine(map(0, 0), map(1, 1), col(T().faint, 0.35f), 1_dp);

    // interaction: grab the nearest handle
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##curve", b - a);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImVec2 m = ImGui::GetIO().MousePos;
    ImVec2 h1 = map(cv.x, cv.y), h2 = map(cv.z, cv.w);
    int near = ImLengthSqr(m - h1) <= ImLengthSqr(m - h2) ? 0 : 1;
    if (ImGui::IsItemActivated()) it.handle = near;
    if (hov && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) { cv = it.s->def.c; fire_changed(it.s); }
    else if (act) {
        float x = std::round(saturate((m.x - ia.x) / (ib.x - ia.x)) * 100.f) / 100.f;
        float y = std::round(saturate((ib.y - m.y) / (ib.y - ia.y)) * 100.f) / 100.f;
        ImVec4 nv = cv;
        if (it.handle == 0) { nv.x = x; nv.y = y; } else { nv.z = x; nv.w = y; }
        if (nv.x != cv.x || nv.y != cv.y || nv.z != cv.z || nv.w != cv.w) { cv = nv; fire_changed(it.s); }
    }
    tip(hov && !act, &it, it.tooltip.empty() ? ui("ui.curve_hint") : it.tooltip.c_str());
    h1 = map(cv.x, cv.y); h2 = map(cv.z, cv.w);

    // handle arms, the curve, then the knobs
    dl->AddLine(map(0, 0), h1, col(T().accent, 0.45f), 1.5_dp);
    dl->AddLine(map(1, 1), h2, col(T().accent, 0.45f), 1.5_dp);
    ImVec2 pts[49];
    for (int i = 0; i <= 48; i++) {
        float t = i / 48.f, u = 1.f - t;
        float x = 3.f * u * u * t * cv.x + 3.f * u * t * t * cv.z + t * t * t;
        float y = 3.f * u * u * t * cv.y + 3.f * u * t * t * cv.w + t * t * t;
        pts[i] = map(x, y);
    }
    polyline(dl, pts, 49, col(T().accent), 2_dp);
    // a dot running along the curve previews the timing
    if (!reduced_motion()) {
        float x = std::fmod((float)c.time * 0.6f, 1.4f);
        if (x <= 1.f) {
            ImVec2 d = map(x, bezier(cv, x));
            dl->AddCircleFilled(d, 3.5_dp, col(T().text, 0.8f));
        }
    }
    dl->AddCircleFilled(map(0, 0), 3_dp, col(T().faint));
    dl->AddCircleFilled(map(1, 1), 3_dp, col(T().faint));
    for (int i = 0; i < 2; i++) {
        ImVec2 hc = i == 0 ? h1 : h2;
        float hh = anim(it.uid ^ (0xC0u + i), ((hov && near == i) || (act && it.handle == i)) ? 1.f : 0.f, 18.f);
        dl->AddCircleFilled(hc, 6_dp + 4_dp * hh, col(T().accent, 0.15f * hh));
        dl->AddCircleFilled(hc, 6_dp, col(T().accent));
        dl->AddCircleFilled(hc, 3.5_dp, col(ImVec4(1, 1, 1, 1)));
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, label_h + 6_dp + bh));
}

// ---------------------------------------------------------------------------------------------
// List editor: rows with a grip (drag to reorder) and a remove button, plus an add field.
// ---------------------------------------------------------------------------------------------
static const float kListRow = 30.f;

float list_height(Item& it) {
    int n = (int)((std::vector<std::string>*)it.s->ptr())->size();
    return 20_dp + 4_dp + std::max(1, n) * dp(kListRow) + 6_dp + 6_dp + 32_dp;
}

static int add_cb(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        std::string* s = (std::string*)d->UserData;
        s->resize((size_t)d->BufTextLen);
        d->Buf = (char*)s->c_str();
    }
    return 0;
}

void draw_list(Item& it, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    auto& v = *(std::vector<std::string>*)it.s->ptr();
    const float rstep = dp(kListRow), rh = rstep - 2_dp;
    label_text(dl, it, p, 20_dp, 0.f, w - 30_dp);
    char n[16];
    snprintf(n, sizeof n, "%d", (int)v.size());
    float nw = std::max(18_dp, text_w(c.body, c.fs - 2.5_dp, n) + 12_dp);
    Box badge = Box::at(ImVec2(p.x + w - nw, p.y + 1_dp), ImVec2(nw, 18_dp));
    dl->AddRectFilled(badge.min, badge.max, col(T().raised), 9_dp);
    text_in(dl, c.body, c.fs - 2.5_dp, badge, col(T().muted), n, AlignCenter);

    int rows = std::max(1, (int)v.size());
    ImVec2 la(p.x, p.y + 24_dp), lb(p.x + w, la.y + rows * rstep + 6_dp);
    dl->AddRectFilled(la, lb, col(T().raised), 8_dp);
    dl->AddRect(la, lb, col(T().border), 8_dp);
    if (v.empty()) text_in(dl, c.body, c.fs - 1_dp, Box(la, lb), col(T().faint), ui("ui.list_empty"), AlignCenter);
    bool changed = false;
    int remove = -1;
    for (int i = 0; i < (int)v.size(); i++) {
        ImVec2 ra(la.x + 3_dp, la.y + 3_dp + i * rstep);
        float rw = w - 6_dp;
        ImGui::PushID(v[i].c_str());   // by content: the active row keeps its id while it moves
        // remove button (right), the rest of the row is the drag handle
        ImVec2 xa(ra.x + rw - 26_dp, ra.y + (rh - 22_dp) * 0.5f);
        ImGui::SetCursorScreenPos(ra);
        ImGui::InvisibleButton("##row", ImVec2(rw - 30_dp, rh));
        bool rhov = ImGui::IsItemHovered(), ract = ImGui::IsItemActive();
        if (ract && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3_dp)) {
            it.drag_row = i;
            int target = (int)std::floor((ImGui::GetIO().MousePos.y - la.y - 3_dp) / rstep);
            target = std::min(std::max(target, 0), (int)v.size() - 1);
            if (target != i) { std::string moved = v[i]; v.erase(v.begin() + i); v.insert(v.begin() + target, moved); it.drag_row = target; changed = true; }
        }
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) it.drag_row = -1;
        ImGui::SetCursorScreenPos(xa);
        if (ImGui::InvisibleButton("##x", ImVec2(22_dp, 22_dp))) remove = i;
        bool xhov = ImGui::IsItemHovered();
        float hv = anim(ImGui::GetID("h"), (rhov || xhov || it.drag_row == i) ? 1.f : 0.f, 20.f);
        float xh = anim(ImGui::GetID("xh"), xhov ? 1.f : 0.f, 20.f);
        ImGui::PopID();
        bool dragging = it.drag_row == i;
        if (dragging) {
            dl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(*c.dark ? T().hover : T().surface), 6_dp);
            stroke_rect(dl, ra, ra + ImVec2(rw, rh), col(T().accent, 0.7f), 6_dp, 1.f);
        } else if (hv > 0.f) dl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(T().hover, hv * 0.5f), 6_dp);
        Box row = Box::at(ra, ImVec2(rw, rh)).inset(8_dp, 0.f);
        icon_in(dl, row.take_left(14_dp, 8_dp), 13_dp, col(mix(T().faint, T().muted, hv)), TS_ICON_GRIP_VERTICAL);
        row.take_right(26_dp, 4_dp);
        text_in(dl, c.body, c.fs - 0.5_dp, row, col(T().text), v[i].c_str());
        if (hv > 0.01f) {
            if (xh > 0.f) dl->AddRectFilled(xa, xa + ImVec2(22_dp, 22_dp), col(with_alpha(T().danger, 0.14f), xh), 6_dp);
            icon_centered(dl, xa + ImVec2(11_dp, 11_dp), 13_dp, col(mix(T().faint, T().danger, xh), hv), TS_ICON_X);
        }
        if (ract || rhov) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
    }
    if (remove >= 0) { v.erase(v.begin() + remove); changed = true; }

    // add row
    ImVec2 fa(p.x, lb.y + 6_dp);
    const float fh = 32_dp, bw = 32_dp;
    float fw = w - bw - 6_dp;
    ImGuiID iid = ImGui::GetID("##add");
    bool act = ImGui::GetActiveID() == iid;
    float ac = anim(ImGui::GetID("addf"), act ? 1.f : 0.f, 18.f);
    field_frame(dl, fa, fa + ImVec2(fw, fh), 0.f, ac);
    ImGui::SetCursorScreenPos(ImVec2(fa.x + 1_dp, text_top_for(c.body, c.fs, fa.y + fh * 0.5f) - 7_dp));
    ImGui::SetNextItemWidth(fw - 2_dp);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, T().faint);
    bool enter = ImGui::InputTextWithHint("##add", it.hint.empty() ? ui("ui.list_add_hint") : it.hint.c_str(), (char*)it.add_buf.c_str(), it.add_buf.capacity() + 1,
                                          ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue, add_cb, &it.add_buf);
    ImGui::PopStyleColor();
    ImGui::SetCursorScreenPos(ImVec2(fa.x + fw + 6_dp, fa.y));
    bool add = small_button("##addb", TS_ICON_PLUS, nullptr, ImVec2(bw, fh), true);
    tip(ImGui::IsItemHovered(), &it.add_buf, ui("ui.list_add"));
    if ((add || enter) && !it.add_buf.empty()) {
        std::string s = it.add_buf.c_str();
        if (std::find(v.begin(), v.end(), s) == v.end()) { v.push_back(s); changed = true; }
        it.add_buf.clear();
        if (enter) ImGui::SetKeyboardFocusHere(-1);
    }
    if (changed) fire_changed(it.s);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, list_height(it)));
}

// ---------------------------------------------------------------------------------------------
// Preview: an inset canvas with a faint dot grid; the app draws into it.
// ---------------------------------------------------------------------------------------------
void draw_preview(Item& it, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    float h = dp(it.height);
    ImVec2 b = p + ImVec2(w, h);
    dl->AddRectFilled(p, b, col(*ctx().dark ? mix(T().bg, T().sidebar, 0.5f) : T().raised), 8_dp);
    const float step = 14_dp;
    for (float y = p.y + step; y < b.y - 2_dp; y += step)
        for (float x = p.x + step; x < b.x - 2_dp; x += step)
            dl->AddRectFilled(ImVec2(x, y), ImVec2(x + 1_dp, y + 1_dp), col(T().faint, 0.35f));
    dl->PushClipRect(p + ImVec2(1, 1), b - ImVec2(1, 1), true);
    if (it.draw) it.draw(dl, p, b);
    dl->PopClipRect();
    dl->AddRect(p, b, col(T().border), 8_dp);
    ImGui::Dummy(ImVec2(w, h));
}

} // namespace ts
