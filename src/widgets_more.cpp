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
    ease_toward(it->second, target, anim_k(18.f));
    ImVec2 ha(std::round(pos.x + pad + it->second * sw), pos.y + pad), hb(std::round(ha.x + sw), pos.y + size.y - pad);
    bool dark = raw(c.dark);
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

static float seg_need(const std::vector<std::string>& options) {
    Context& c = ctx();
    float mw = 0.f;
    for (auto& o : options) mw = std::max(mw, text_w(c.body, c.fs - 0.5_dp, o.c_str()));
    return std::round((mw + 22_dp) * (float)options.size() + 6_dp);
}

// beside the label when both fit, else under it
static bool seg_inline(const RowSpec& r, const std::vector<std::string>& options, float w) {
    Context& c = ctx();
    bool labelled = r.label && *r.label;
    float lw = text_w(c.body, c.fs, labelled ? r.label : "") + (r.tooltip && *r.tooltip ? 18_dp : 0.f) + 16_dp;
    return !labelled || lw + seg_need(options) <= w;
}

float segmented_core_height(const RowSpec& r, const std::vector<std::string>& options, float w) { return seg_inline(r, options, w) ? 32_dp : 20_dp + 4_dp + 32_dp; }

// Segmented row: 2-5 options in a pill with a sliding highlight, beside the label (or under it when narrow).
bool segmented_core(const RowSpec& r, int* vp, const std::vector<std::string>& options, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool inl = seg_inline(r, options, w);
    bool labelled = r.label && *r.label;
    std::vector<const char*> labels;
    for (auto& o : options) labels.push_back(o.c_str());
    int& v = *vp;
    ImVec2 sp;
    ImVec2 ss;
    if (inl) {
        float need = std::min(seg_need(options), w);
        ss = ImVec2(labelled ? need : w, 30_dp);
        sp = ImVec2(p.x + w - ss.x, p.y + 1_dp);
        ImGui::SetCursorScreenPos(p);
        if (labelled || r.item) {
            ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - ss.x - 8_dp), 32_dp));
            if (r.tooltip && *r.tooltip) tip(ImGui::IsItemHovered(), r.key, r.tooltip);
            if (labelled) row_label(dl, r, p, 32_dp, ImGui::IsItemHovered() ? 1.f : 0.f, w - ss.x - 8_dp);
        }
    } else {
        row_label(dl, r, p, 20_dp, 0.f, w);
        sp = ImVec2(p.x, p.y + 24_dp);
        ss = ImVec2(w, 32_dp);
    }
    bool changed = false;
    if (!labels.empty()) {
        int nv = segment_control("##segc", labels.data(), (int)labels.size(), std::min(std::max(v, 0), (int)labels.size() - 1), sp, ss, c.fs - 0.5_dp);
        if (nv != v) { v = nv; changed = true; }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, segmented_core_height(r, options, w)));
    return changed;
}

static RowSpec seg_row(Item& it) {
    RowSpec r;
    r.label = it.label.c_str();
    r.tooltip = it.tooltip.c_str();
    r.key = &it;
    r.item = &it;
    return r;
}
float segmented_height(Item& it, float w) { return segmented_core_height(seg_row(it), it.options, w); }
void draw_segmented(Item& it, float w) {
    if (segmented_core(seg_row(it), (int*)it.s->ptr(), it.options, w)) fire_changed(it.s);
}

// ---------------------------------------------------------------------------------------------
// Curve editor: points joined by a smooth monotone line. Click empty space to add a point, drag a
// point to move it, double-click (or hover + Delete) to remove it. The end points only move up and down.
// ---------------------------------------------------------------------------------------------
void draw_curve(Item& it, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    Curve& cv = *(Curve*)it.s->ptr();
    if (cv.points.size() < 2) normalize_curve(cv);
    std::vector<ImVec2>& pts = cv.points;
    const float label_h = 20_dp, bh = 132_dp, pad = 12_dp, grab = 9_dp;

    ImVec2 a(p.x, p.y + label_h + 6_dp), b(p.x + w, a.y + bh);
    ImVec2 ia = a + ImVec2(pad, pad), ib = b - ImVec2(pad, pad);
    auto map = [&](ImVec2 q) { return ImVec2(ia.x + (ib.x - ia.x) * q.x, ib.y - (ib.y - ia.y) * q.y); };
    auto unmap = [&](ImVec2 m) {
        return ImVec2(std::round(saturate((m.x - ia.x) / (ib.x - ia.x)) * 100.f) / 100.f, std::round(saturate((ib.y - m.y) / (ib.y - ia.y)) * 100.f) / 100.f);
    };

    // interaction
    ImGui::SetCursorScreenPos(a);
    ImGui::InvisibleButton("##curve", b - a);
    bool hov = ImGui::IsItemHovered(), act = ImGui::IsItemActive();
    ImVec2 m = ImGui::GetIO().MousePos;
    int near = -1;
    float best = grab * grab;
    for (int i = 0; i < (int)pts.size(); i++) {
        float d = ImLengthSqr(m - map(pts[i]));
        if (d <= best) { best = d; near = i; }
    }
    bool changed = false;
    auto removable = [&](int i) { return i > 0 && i < (int)pts.size() - 1; };
    if (ImGui::IsItemActivated()) {
        it.handle = near;
        if (near < 0 && (int)pts.size() < Curve::kMaxPoints) {   // add a point here and start dragging it
            ImVec2 q = unmap(m);
            size_t at = 1;
            while (at < pts.size() - 1 && pts[at].x < q.x) at++;
            if (q.x - pts[at - 1].x >= 0.01f && pts[at].x - q.x >= 0.01f) {
                pts.insert(pts.begin() + (long)at, q);
                it.handle = (int)at;
                changed = true;
            }
        }
    }
    if (hov && near >= 0 && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && removable(near)) {
        pts.erase(pts.begin() + near);
        it.handle = -1;
        near = -1;
        changed = true;
    } else if (act && it.handle >= 0 && it.handle < (int)pts.size()) {
        int i = it.handle;
        ImVec2 q = unmap(m);
        if (i == 0) q.x = 0.f;
        else if (i == (int)pts.size() - 1) q.x = 1.f;
        else q.x = clampf(q.x, pts[i - 1].x + 0.01f, pts[i + 1].x - 0.01f);   // points keep their order
        if (q.x != pts[i].x || q.y != pts[i].y) { pts[i] = q; changed = true; }
    }
    if (!act) it.handle = -1;
    if (hov && !act && near >= 0 && removable(near) && !ImGui::GetIO().WantTextInput &&
        (ImGui::IsKeyPressed(ImGuiKey_Delete) || ImGui::IsKeyPressed(ImGuiKey_Backspace))) {
        pts.erase(pts.begin() + near);
        near = -1;
        changed = true;
    }
    if (changed) fire_changed(it.s);
    tip(hov && !act, &it, it.tooltip.empty() ? ui_text("ui.curve_hint") : it.tooltip.c_str());
    if (hov || act) ImGui::SetMouseCursor(near >= 0 || it.handle >= 0 ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);

    // label row: the point under the cursor (or being dragged) reads out its position
    int focus = it.handle >= 0 ? it.handle : (hov ? near : -1);
    char val[48] = "";
    if (focus >= 0 && focus < (int)pts.size()) snprintf(val, sizeof val, "%.2f, %.2f", pts[focus].x, pts[focus].y);
    else snprintf(val, sizeof val, "%d", (int)pts.size());
    float vw = text_w(c.body, c.fs - 2_dp, val);
    float need = text_w(c.body, c.fs, it.label.c_str()) + 40_dp + (it.badge.empty() ? 0.f : 40_dp) + (it.tooltip.empty() ? 0.f : 18_dp);
    bool show_val = need + vw <= w || focus >= 0;
    label_text(dl, it, p, label_h, 0.f, show_val ? w - vw - 12_dp : w);
    if (show_val) {
        float inset = focus < 0 ? 6_dp : 0.f;   // the count pill's padding stays inside the row
        Box vb(ImVec2(p.x + w - vw - inset, p.y), ImVec2(p.x + w - inset, p.y + label_h));
        if (focus < 0) {   // a point count in a small pill
            Box pill = vb.inset(-6_dp, 1_dp);
            dl->AddRectFilled(pill.min, pill.max, col(T().raised), 9_dp);
        }
        text_in(dl, c.body, c.fs - 2_dp, vb, col(focus >= 0 ? T().accent_text : T().muted), val, AlignRight);
    }

    // canvas
    dl->AddRectFilled(a, b, col(T().raised), 8_dp);
    dl->AddRect(a, b, col(mix(T().border, T().faint, hov ? 0.4f : 0.f)), 8_dp);
    for (int i = 1; i < 4; i++) {   // quarter grid
        float gx = std::floor(ia.x + (ib.x - ia.x) * i / 4.f) + 0.5f, gy = std::floor(ia.y + (ib.y - ia.y) * i / 4.f) + 0.5f;
        dl->AddLine(ImVec2(gx, ia.y), ImVec2(gx, ib.y), col(T().border));
        dl->AddLine(ImVec2(ia.x, gy), ImVec2(ib.x, gy), col(T().border));
    }
    dl->AddLine(map(ImVec2(0, 0)), map(ImVec2(1, 1)), col(T().faint, 0.35f), 1_dp);

    // the curve, with a soft fill under it
    const int samples = 72;
    ImVec2 line[samples + 1];
    for (int i = 0; i <= samples; i++) { float x = (float)i / samples; line[i] = map(ImVec2(x, cv.eval(x))); }
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    ImU32 top = col(T().accent, 0.16f), bot = col(T().accent, 0.f);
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
    polyline(dl, line, samples + 1, col(T().accent), 2_dp);

    // a dot running along the curve previews the timing
    if (!reduced_motion()) {
        float x = std::fmod((float)c.time * 0.6f, 1.4f);
        if (x <= 1.f) dl->AddCircleFilled(map(ImVec2(x, cv.eval(x))), 3.5_dp, col(T().text, 0.8f));
    }
    // a ghost of where a click would add a point
    if (hov && !act && near < 0 && (int)pts.size() < Curve::kMaxPoints) {
        ImVec2 q = unmap(m);
        dl->AddCircle(map(ImVec2(q.x, cv.eval(q.x))), 5_dp, col(T().accent, 0.5f), 0, 1.5_dp);
    }
    // points: ends are smaller (they only move vertically)
    for (int i = 0; i < (int)pts.size(); i++) {
        ImVec2 hc = map(pts[i]);
        bool end = !removable(i);
        float hh = anim(it.uid ^ (0xC0u + (ImGuiID)i * 7919u), (i == near && hov) || i == it.handle ? 1.f : 0.f, 18.f);
        float r = end ? 4.5_dp : 6_dp;
        dl->AddCircleFilled(hc, r + 4_dp * hh, col(T().accent, 0.15f * hh));
        dl->AddCircleFilled(hc, r, col(T().accent));
        dl->AddCircleFilled(hc, r - 2.5_dp, col(ImVec4(1, 1, 1, 1)));
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, label_h + 6_dp + bh));
}

// ---------------------------------------------------------------------------------------------
// List editor: rows with a grip (drag to reorder) and a remove button, plus an add field.
// Rows animate: new ones grow in, removed ones collapse out, and the rest slide to their places.
// A dragged row lifts out of the list and follows the cursor while the others make room, then
// settles into its new place when dropped.
// ---------------------------------------------------------------------------------------------
static const float kListRow = 30.f;

float list_height(Item& it) {
    return 20_dp + 4_dp + std::max(1.f, it.list_rows_shown) * dp(kListRow) + 6_dp + 6_dp + 32_dp;
}

static int add_cb(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        std::string* s = (std::string*)d->UserData;
        s->resize((size_t)d->BufTextLen);
        d->Buf = (char*)s->c_str();
    }
    return 0;
}

// match the animated rows to the entries (by text; repeated entries by occurrence)
static void list_sync(Item& it, const std::vector<std::string>& v) {
    std::vector<Item::ListRow>& rows = it.list_rows;
    for (auto& r : rows) if (r.alive) { r.alive = false; r.order -= 0.5f; }   // leaving rows hold their spot
    std::unordered_map<std::string, int> seen;
    for (size_t i = 0; i < v.size(); i++) {
        int dup = seen[v[i]]++;
        Item::ListRow* row = nullptr;
        for (auto& r : rows) if (!r.alive && r.key == v[i] && r.dup == dup && r.t > 0.f) { row = &r; break; }
        if (!row) {
            Item::ListRow n;
            n.key = v[i]; n.dup = dup;
            n.t = it.list_init ? 0.f : 1.f;   // the first time the list is shown, rows are just there
            n.y = (float)i;
            rows.push_back(n);
            row = &rows.back();
        }
        row->alive = true;
        row->order = (float)i;
    }
    it.list_init = true;
    std::stable_sort(rows.begin(), rows.end(), [](const Item::ListRow& a, const Item::ListRow& b) { return a.order < b.order; });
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

    list_sync(it, v);
    std::vector<Item::ListRow>& rows = it.list_rows;
    float k = anim_k(18.f), ky = reduced_motion() ? 1.f : anim_k(22.f);
    // the box is as tall as the rows it shows (in row units, eased)
    float shown = 0.f;
    for (auto& r : rows) { ease_toward(r.t, r.alive ? 1.f : 0.f, k); shown += r.t; }
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const Item::ListRow& r) { return !r.alive && r.t <= 0.f; }), rows.end());   // done leaving
    it.list_rows_shown = shown;
    float box_rows = std::max(1.f, shown);
    ImVec2 la(p.x, p.y + 24_dp), lb(p.x + w, la.y + box_rows * rstep + 6_dp);
    dl->AddRectFilled(la, lb, col(T().raised), 8_dp);
    dl->AddRect(la, lb, col(T().border), 8_dp);
    float empty = anim(ImGui::GetID("empty"), v.empty() ? 1.f : 0.f, 18.f);
    if (empty > 0.01f) text_in(dl, c.body, c.fs - 1_dp, Box(la, ImVec2(lb.x, la.y + rstep + 6_dp)), col(T().faint, empty), ui_text("ui.list_empty"), AlignCenter);

    // targets: each row's slot, in row units, below the rows (growing or shrinking) before it
    float acc = 0.f;
    for (auto& r : rows) {
        float target = acc;
        acc += r.t;
        ease_toward(r.y, target, ky, 0.001f);
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) it.drag_row = -1;

    bool changed = false;
    int remove = -1;
    const float x0 = la.x + 3_dp, y0 = la.y + 3_dp, rw = w - 6_dp;
    float drag_y = 0.f;        // its free position (pixels from y0)
    int drawn_drag = -1;       // index into rows
    // a row: a = appear (it grows in from its centre), lift_t = raised card, h_t / x_t = hover
    auto draw_row = [&](const std::string& key, float y, float a, float lift_t, float h_t, float x_t) {
        float hh = rh * std::min(1.f, a * 1.15f);
        ImVec2 ra(x0, std::round(y + (rh - hh) * 0.5f)), rb(x0 + rw, ra.y + hh);
        int vtx0 = dl->VtxBuffer.Size;
        if (lift_t > 0.01f) {   // lifted: a raised card with a soft shadow
            for (int s = 4; s >= 1; s--) {
                float e = s * 2_dp * lift_t;
                dl->AddRectFilled(ra - ImVec2(e, e - 3_dp * lift_t), rb + ImVec2(e, e + 3_dp * lift_t), col(T().shadow, 0.10f * lift_t * a), 6_dp + e);
            }
            dl->AddRectFilled(ra, rb, col(mix(T().raised, raw(c.dark) ? T().hover : T().surface, lift_t), a), 6_dp);
            stroke_rect(dl, ra, rb, col(T().accent, 0.6f * lift_t * a), 6_dp, 1.f);
        } else if (h_t > 0.f) dl->AddRectFilled(ra, rb, col(T().hover, h_t * 0.5f * a), 6_dp);
        Box row = Box(ra, rb).inset(8_dp, 0.f);
        icon_in(dl, row.take_left(14_dp, 8_dp), 13_dp, col(mix(T().faint, lift_t > 0.5f ? T().accent_text : T().muted, std::max(h_t, lift_t)), a), TS_ICON_GRIP_VERTICAL);
        row.take_right(26_dp, 4_dp);
        text_in(dl, c.body, c.fs - 0.5_dp, row, col(T().text, a), key.c_str());
        if (h_t > 0.01f && lift_t < 0.5f) {
            ImVec2 xa(x0 + rw - 26_dp, ra.y + (hh - 22_dp) * 0.5f);
            if (x_t > 0.f) dl->AddRectFilled(xa, xa + ImVec2(22_dp, 22_dp), col(with_alpha(T().danger, 0.14f), x_t * a), 6_dp);
            icon_centered(dl, xa + ImVec2(11_dp, 11_dp), 13_dp, col(mix(T().faint, T().danger, x_t), h_t * a), TS_ICON_X);
        }
        float sc = 1.f + 0.025f * lift_t;   // comes forward a little
        if (sc > 1.0005f && !reduced_motion()) scale_verts(dl, vtx0, (ra + rb) * 0.5f, sc, false);
    };
    dl->PushClipRect(la, lb, true);
    for (size_t ri = 0; ri < rows.size(); ri++) {
        Item::ListRow& r = rows[ri];
        if (r.t <= 0.f) continue;
        int i = r.alive ? (int)r.order : -1;
        float ry = y0 + r.y * rstep;
        bool lifted = r.alive && it.drag_row == i;
        float lift = anim(ImHashStr(r.key.c_str(), 0, it.uid ^ (ImGuiID)r.dup), lifted ? 1.f : 0.f, 20.f);
        r.lift = lift;
        ImGui::PushID(r.key.c_str());
        ImGui::PushID(r.dup);
        bool rhov = false, xhov = false;
        if (r.alive) {
            // the row (minus its remove button) is the drag handle
            ImGui::SetCursorScreenPos(ImVec2(x0, ry));
            ImGui::InvisibleButton("##row", ImVec2(rw - 30_dp, rh));
            rhov = ImGui::IsItemHovered();
            bool ract = ImGui::IsItemActive();
            if (ImGui::IsItemActivated()) it.drag_grab = ImGui::GetIO().MousePos.y - ry;
            if (ract && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3_dp)) it.drag_row = i;
            if (it.drag_row == i) {
                // follows the cursor freely; the entry moves to whichever slot its centre is over
                float maxy = (float)(v.size() - 1) * rstep;
                drag_y = clampf(ImGui::GetIO().MousePos.y - it.drag_grab - y0, 0.f, std::max(0.f, maxy));
                int target = std::min(std::max((int)std::floor((drag_y + rstep * 0.5f) / rstep), 0), (int)v.size() - 1);
                if (target != i) {
                    std::string moved = v[i];
                    v.erase(v.begin() + i);
                    v.insert(v.begin() + target, moved);
                    // the rows it passed move one slot the other way (so none of them is
                    // mistaken for the dragged row later in this loop)
                    for (auto& o : rows) {
                        if (&o == &r || !o.alive) continue;
                        int oi = (int)o.order;
                        if (target > i && oi > i && oi <= target) o.order -= 1.f;
                        else if (target < i && oi >= target && oi < i) o.order += 1.f;
                    }
                    it.drag_row = target;
                    i = target;
                    r.order = (float)target;
                    changed = true;
                }
                drawn_drag = (int)ri;
                r.y = drag_y / rstep;   // when it's dropped it eases from here into its slot
            }
            ImVec2 xa(x0 + rw - 26_dp, ry + (rh - 22_dp) * 0.5f);
            ImGui::SetCursorScreenPos(xa);
            if (ImGui::InvisibleButton("##x", ImVec2(22_dp, 22_dp))) remove = i;
            xhov = ImGui::IsItemHovered();
            if (ract || rhov) ImGui::SetMouseCursor(it.drag_row == i ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);
        }
        float hv = anim(ImGui::GetID("h"), (rhov || xhov) && it.drag_row < 0 ? 1.f : 0.f, 20.f);
        float xh = anim(ImGui::GetID("xh"), xhov ? 1.f : 0.f, 20.f);
        ImGui::PopID();
        ImGui::PopID();
        if ((int)ri == drawn_drag) continue;   // drawn last, above the others
        draw_row(r.key, ry, r.t, lift, hv, xh);
    }
    dl->PopClipRect();
    // the lifted row, above the rest (and not clipped by the box, so it can float over its edge)
    if (drawn_drag >= 0) draw_row(rows[drawn_drag].key, y0 + drag_y, 1.f, std::max(rows[drawn_drag].lift, 0.01f), 0.f, 0.f);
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
    push_text_colors(T().text, T().faint);
    bool enter = ImGui::InputTextWithHint("##add", it.hint.empty() ? ui_text("ui.list_add_hint") : it.hint.c_str(), (char*)it.add_buf.c_str(), it.add_buf.capacity() + 1,
                                          ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue, add_cb, &it.add_buf);
    ImGui::PopStyleColor(2);
    ImGui::SetCursorScreenPos(ImVec2(fa.x + fw + 6_dp, fa.y));
    bool add = small_button("##addb", TS_ICON_PLUS, nullptr, ImVec2(bw, fh), true);
    tip(ImGui::IsItemHovered(), &it.add_buf, ui_text("ui.list_add"));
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
    dl->AddRectFilled(p, b, col(raw(ctx().dark) ? mix(T().bg, T().sidebar, 0.5f) : T().raised), 8_dp);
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
