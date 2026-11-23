// component::List: an editable list of strings.
#include "internal.h"

#include <algorithm>
#include <cstdio>

namespace ts {
namespace component {

// ---------------------------------------------------------------------------------------------
// List editor: rows with a grip (drag to reorder) and a remove button, plus an add field.
// Rows animate: new ones grow in, removed ones collapse out, and the rest slide to their places.
// A dragged row lifts out of the list and follows the cursor while the others make room, then
// settles into its new place when dropped.
// ---------------------------------------------------------------------------------------------
static const float kListRow = 30.f;

float List::height(float width) const {
    (void)width;
    return 20_dp + 4_dp + std::max(1.f, state_.shown) * dp(kListRow) + 6_dp + 6_dp + 32_dp;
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
static void list_sync(detail::ListState& st, const std::vector<std::string>& v) {
    std::vector<detail::ListState::Entry>& rows = st.rows;
    for (auto& r : rows) if (r.alive) { r.alive = false; r.order -= 0.5f; }   // leaving rows hold their spot
    std::unordered_map<std::string, int> seen;
    for (size_t i = 0; i < v.size(); i++) {
        int dup = seen[v[i]]++;
        detail::ListState::Entry* row = nullptr;
        for (auto& r : rows) if (!r.alive && r.key == v[i] && r.dup == dup && r.t > 0.f) { row = &r; break; }
        if (!row) {
            detail::ListState::Entry n;
            n.key = v[i]; n.dup = dup;
            n.t = st.init ? 0.f : 1.f;   // the first time the list is shown, rows are just there
            n.y = (float)i;
            rows.push_back(n);
            row = &rows.back();
        }
        row->alive = true;
        row->order = (float)i;
    }
    st.init = true;
    std::stable_sort(rows.begin(), rows.end(), [](const detail::ListState::Entry& a, const detail::ListState::Entry& b) { return a.order < b.order; });
}

bool List::draw(Ctx& cx, std::vector<std::string>& v) {
    Context& c = ctx();
    Row& it = *row();
    detail::ListState& st = state_;
    ImDrawList* dl = cx.dl;
    ImVec2 p = cx.row.min;
    float w = cx.row.w();
    const float rstep = dp(kListRow), rh = rstep - 2_dp;
    label_text(dl, it, p, 20_dp, 0.f, w - 30_dp);
    char n[16];
    snprintf(n, sizeof n, "%d", (int)v.size());
    float nw = std::max(18_dp, text_w(c.body, c.fs - 2.5_dp, n) + 12_dp);
    Box badge = Box::at(ImVec2(p.x + w - nw, p.y + 1_dp), ImVec2(nw, 18_dp));
    dl->AddRectFilled(badge.min, badge.max, col(T().raised), 9_dp);
    text_in(dl, c.body, c.fs - 2.5_dp, badge, col(T().muted), n, AlignCenter);

    list_sync(st, v);
    std::vector<detail::ListState::Entry>& rows = st.rows;
    float k = anim_k(18.f), ky = reduced_motion() ? 1.f : anim_k(22.f);
    // the box is as tall as the rows it shows (in row units, eased)
    float shown = 0.f;
    for (auto& r : rows) { ease_toward(r.t, r.alive ? 1.f : 0.f, k); shown += r.t; }
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const detail::ListState::Entry& r) { return !r.alive && r.t <= 0.f; }), rows.end());   // done leaving
    st.shown = shown;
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
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) st.drag_row = -1;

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
        detail::ListState::Entry& r = rows[ri];
        if (r.t <= 0.f) continue;
        int i = r.alive ? (int)r.order : -1;
        float ry = y0 + r.y * rstep;
        bool lifted = r.alive && st.drag_row == i;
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
            if (ImGui::IsItemActivated()) st.drag_grab = ImGui::GetIO().MousePos.y - ry;
            if (ract && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3_dp)) st.drag_row = i;
            if (st.drag_row == i) {
                // follows the cursor freely; the entry moves to whichever slot its centre is over
                float maxy = (float)(v.size() - 1) * rstep;
                drag_y = clampf(ImGui::GetIO().MousePos.y - st.drag_grab - y0, 0.f, std::max(0.f, maxy));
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
                    st.drag_row = target;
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
            if (ract || rhov) ImGui::SetMouseCursor(st.drag_row == i ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);
        }
        float hv = anim(ImGui::GetID("h"), (rhov || xhov) && st.drag_row < 0 ? 1.f : 0.f, 20.f);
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
    bool enter = ImGui::InputTextWithHint("##add", hint_.empty() ? ui_text("ui.list_add_hint") : hint_.c_str(), (char*)st.add_buf.c_str(), st.add_buf.capacity() + 1,
                                          ImGuiInputTextFlags_CallbackResize | ImGuiInputTextFlags_EnterReturnsTrue, add_cb, &st.add_buf);
    ImGui::PopStyleColor(2);
    ImGui::SetCursorScreenPos(ImVec2(fa.x + fw + 6_dp, fa.y));
    bool add = small_button("##addb", TS_ICON_PLUS, nullptr, ImVec2(bw, fh), true);
    tip(ImGui::IsItemHovered(), &st.add_buf, ui_text("ui.list_add"));
    if ((add || enter) && !st.add_buf.empty()) {
        std::string s = st.add_buf.c_str();
        if (std::find(v.begin(), v.end(), s) == v.end()) { v.push_back(s); changed = true; }
        st.add_buf.clear();
        if (enter) ImGui::SetKeyboardFocusHere(-1);
    }
    return changed;
}

} // namespace component
} // namespace ts
