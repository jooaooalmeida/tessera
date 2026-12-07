// component::List: an editable list of strings.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <unordered_map>

namespace ts {
namespace component {
using namespace style::literals;

// ---------------------------------------------------------------------------------------------
// List editor: rows with a grip (drag to reorder) and a remove button, plus an add field.
// Rows animate: new ones grow in, removed ones collapse out, and the rest slide to their places.
// A dragged row lifts out of the list and follows the cursor while the others make room, then
// settles into its new place when dropped.
// ---------------------------------------------------------------------------------------------
static const float kListRow = 30.f;

float List::height(float width) const {
    (void)width;
    float add_row = reorder_only_ ? 0.f : 6_dp + 32_dp;   // the add field
    return 20_dp + 4_dp + std::max(1.f, state_.shown) * style::dp(kListRow) + 6_dp + add_row;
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
    const style::Colors& t = style::colors();
    detail::ListState& st = state_;
    ImDrawList* dl = cx.dl;
    ImVec2 p = cx.row.min;
    float w = cx.row.w();
    const float rstep = style::dp(kListRow), rh = rstep - 2_dp;
    draw_label(cx, p, 20_dp, 0.f, w - 30_dp);
    char n[16];
    snprintf(n, sizeof n, "%d", (int)v.size());
    float nw = std::max(18_dp, draw::text_size(n, {.size = style::TextSize::Tiny}).x + 12_dp);
    Box badge = Box::at(ImVec2(p.x + w - nw, p.y + 1_dp), ImVec2(nw, 18_dp));
    draw::fill(badge, t.raised, 9_rd, 1.f, dl);
    draw::text_in(badge, n, {.color = t.muted, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = dl});

    list_sync(st, v);
    std::vector<detail::ListState::Entry>& rows = st.rows;
    float k = animation::factor(18.f), ky = animation::reduced() ? 1.f : animation::factor(22.f);
    // the box is as tall as the rows it shows (in row units, eased)
    float shown = 0.f;
    for (auto& r : rows) { animation::ease_toward(r.t, r.alive ? 1.f : 0.f, k); shown += r.t; }
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const detail::ListState::Entry& r) { return !r.alive && r.t <= 0.f; }), rows.end());   // done leaving
    st.shown = shown;
    float box_rows = std::max(1.f, shown);
    ImVec2 la(p.x, p.y + 24_dp), lb(p.x + w, la.y + box_rows * rstep + 6_dp);
    dl->AddRectFilled(la, lb, style::col(t.raised), 8_rd);
    dl->AddRect(la, lb, style::col(t.border), 8_rd);
    float empty = animation::anim(ImGui::GetID("empty"), v.empty() ? 1.f : 0.f, 18.f);
    if (empty > 0.01f)
        draw::text_in(Box(la, ImVec2(lb.x, la.y + rstep + 6_dp)), i18n::builtin("ui.list_empty"),
                      {.color = t.faint, .alpha = empty, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});

    // targets: each row's slot, in row units, below the rows (growing or shrinking) before it
    float acc = 0.f;
    for (auto& r : rows) {
        float target = acc;
        acc += r.t;
        animation::ease_toward(r.y, target, ky, 0.001f);
    }
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) st.drag_row = -1;

    bool changed = false;
    int remove = -1;
    const float x0 = la.x + 3_dp, y0 = la.y + 3_dp, rw = w - 6_dp;
    // what may go in: not there yet, and fine by the app's check
    auto problem = [&](const std::string& s, int except) -> std::string {
        if (s.empty()) return {};
        for (int i = 0; i < (int)v.size(); i++) if (i != except && v[(size_t)i] == s) return i18n::builtin("ui.list_duplicate");
        return opts_.validate ? opts_.validate(s) : std::string();
    };
    if (st.edit_row >= (int)v.size()) st.edit_row = -1;
    float edit_y = -1.f;       // where the edited entry is drawn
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
                dl->AddRectFilled(ra - ImVec2(e, e - 3_dp * lift_t), rb + ImVec2(e, e + 3_dp * lift_t), style::col(t.shadow, 0.10f * lift_t * a), 6_dp + e);
            }
            dl->AddRectFilled(ra, rb, style::col(style::mix(t.raised, style::dark() ? t.hover : t.surface, lift_t), a), 6_rd);
            draw::stroke(Box(ra, rb), t.accent, 6_rd, 1.f, 0.6f * lift_t * a, dl);
        } else if (h_t > 0.f) dl->AddRectFilled(ra, rb, style::col(t.hover, h_t * 0.5f * a), 6_rd);
        Box row = Box(ra, rb).inset(8_dp, 0.f);
        draw::icon_in(row.take_left(14_dp, 8_dp), TS_ICON_GRIP_VERTICAL, {.color = style::mix(t.faint, lift_t > 0.5f ? t.accent_text : t.muted, std::max(h_t, lift_t)), .alpha = a, .px = 13_dp, .dl = dl});
        row.take_right(26_dp, 4_dp);
        draw::text_in(row, key.c_str(), {.color = t.text, .alpha = a, .size = style::TextSize::Control, .dl = dl});
        if (h_t > 0.01f && lift_t < 0.5f && !reorder_only_) {
            ImVec2 xa(x0 + rw - 26_dp, ra.y + (hh - 22_dp) * 0.5f);
            if (x_t > 0.f) dl->AddRectFilled(xa, xa + ImVec2(22_dp, 22_dp), style::col(style::with_alpha(t.danger, 0.14f), x_t * a), 6_rd);
            draw::icon_at(xa + ImVec2(11_dp, 11_dp), TS_ICON_X, {.color = style::mix(t.faint, t.danger, x_t), .alpha = h_t * a, .px = 13_dp, .dl = dl});
        }
        float sc = 1.f + 0.025f * lift_t;   // comes forward a little
        if (sc > 1.0005f && !animation::reduced()) draw::scale_vertices(vtx0, (ra + rb) * 0.5f, sc, dl);
    };
    dl->PushClipRect(la, lb, true);
    for (size_t ri = 0; ri < rows.size(); ri++) {
        detail::ListState::Entry& r = rows[ri];
        if (r.t <= 0.f) continue;
        int i = r.alive ? (int)r.order : -1;
        float ry = y0 + r.y * rstep;
        bool lifted = r.alive && st.drag_row == i;
        ImGui::PushID(r.key.c_str());
        ImGui::PushID(r.dup);
        float lift = animation::anim(ImGui::GetID("lift"), lifted ? 1.f : 0.f, 20.f);
        r.lift = lift;
        bool rhov = false, xhov = false;
        bool editing = r.alive && st.edit_row == i;
        if (editing) edit_y = ry;
        if (r.alive && !editing) {
            // the row (minus its remove button) is the drag handle
            ImGui::SetCursorScreenPos(ImVec2(x0, ry));
            ImGui::InvisibleButton("##row", ImVec2(reorder_only_ ? rw : rw - 30_dp, rh));
            rhov = ImGui::IsItemHovered();
            bool ract = ImGui::IsItemActive();
            if (rhov && !reorder_only_ && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {   // edit it in place
                st.edit_row = i;
                st.edit_buf = v[(size_t)i];
                st.edit_focus = true;
                st.edit_frames = 0;
            }
            if (ImGui::IsItemActivated()) st.drag_grab = ImGui::GetIO().MousePos.y - ry;
            if (ract && ImGui::IsMouseDragging(ImGuiMouseButton_Left, 3_dp)) st.drag_row = i;
            if (st.drag_row == i) {
                // follows the cursor freely; the entry moves to whichever slot its centre is over
                float maxy = (float)(v.size() - 1) * rstep;
                drag_y = std::clamp(ImGui::GetIO().MousePos.y - st.drag_grab - y0, 0.f, std::max(0.f, maxy));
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
            if (!reorder_only_) {
                ImVec2 xa(x0 + rw - 26_dp, ry + (rh - 22_dp) * 0.5f);
                ImGui::SetCursorScreenPos(xa);
                if (ImGui::InvisibleButton("##x", ImVec2(22_dp, 22_dp))) remove = i;
                xhov = ImGui::IsItemHovered();
            }
            if (ract || rhov) ImGui::SetMouseCursor(st.drag_row == i ? ImGuiMouseCursor_ResizeAll : ImGuiMouseCursor_Hand);
        }
        float hv = animation::anim(ImGui::GetID("h"), (rhov || xhov) && st.drag_row < 0 ? 1.f : 0.f, 20.f);
        float xh = animation::anim(ImGui::GetID("xh"), xhov ? 1.f : 0.f, 20.f);
        ImGui::PopID();
        ImGui::PopID();
        if ((int)ri == drawn_drag) continue;   // drawn last, above the others
        if (editing) continue;                 // the editor takes its place
        draw_row(r.key, ry, r.t, lift, hv, xh);
    }
    // the entry being edited: a field in its place. Enter or leaving it keeps the text (when it may
    // go in), Esc drops it
    if (st.edit_row >= 0 && edit_y >= 0.f && st.drag_row < 0) {
        ImGui::SetCursorScreenPos(ImVec2(x0, std::round(edit_y + (rh - 32_dp) * 0.5f)));
        ui::InputOpts eo = opts_;
        eo.hint.clear();
        eo.on_enter = true;
        int row = st.edit_row;
        eo.validate = [&](const std::string& s) { return problem(s, row); };
        if (st.edit_focus) { ImGui::SetKeyboardFocusHere(); st.edit_focus = false; }
        ui::set_next_width(rw);
        bool enter = ui::input("##edit", &st.edit_buf, eo);
        st.edit_frames++;
        bool left = st.edit_frames > 2 && !ImGui::IsItemActive();
        if (ImGui::IsKeyPressed(ImGuiKey_Escape)) st.edit_row = -1;
        else if (enter || left) {
            std::string s = st.edit_buf;
            if (!s.empty() && problem(s, row).empty() && s != v[(size_t)row]) { v[(size_t)row] = s; changed = true; }
            st.edit_row = -1;
        }
    }
    dl->PopClipRect();
    // the lifted row, above the rest (and not clipped by the box, so it can float over its edge)
    if (drawn_drag >= 0) draw_row(rows[drawn_drag].key, y0 + drag_y, 1.f, std::max(rows[drawn_drag].lift, 0.01f), 0.f, 0.f);
    if (remove >= 0) { v.erase(v.begin() + remove); changed = true; }
    if (reorder_only_) return changed;

    // add row
    ImVec2 fa(p.x, lb.y + 6_dp);
    const float fh = 32_dp, bw = 32_dp;
    float fw = w - bw - 6_dp;
    (void)fh;
    // several lines pasted at once: one entry per line (the field itself only takes one line)
    if (st.add_active && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_V)) {
        const char* clip = ImGui::GetClipboardText();
        if (clip && strchr(clip, '\n')) {
            std::string line;
            for (const char* p = clip;; p++) {
                if (*p == '\n' || !*p) {
                    while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
                    size_t a = line.find_first_not_of(" \t");
                    line = a == std::string::npos ? std::string() : line.substr(a);
                    if (opts_.max_length > 0 && (int)line.size() > opts_.max_length) line.resize((size_t)opts_.max_length);
                    if (!line.empty() && problem(line, -1).empty()) { v.push_back(line); changed = true; }
                    line.clear();
                    if (!*p) break;
                } else line += *p;
            }
            ui::release_focus();
            st.add_buf.clear();
        }
    }
    ImGui::SetCursorScreenPos(fa);
    ui::set_next_width(fw);
    ui::InputOpts ao = opts_;
    if (ao.hint.empty()) ao.hint = i18n::builtin("ui.list_add_hint");
    ao.on_enter = true;
    ao.validate = [&](const std::string& s) { return problem(s, -1); };
    bool enter = ui::input("##add", &st.add_buf, ao);
    st.add_active = ImGui::IsItemActive();
    ImGui::SetCursorScreenPos(ImVec2(fa.x + fw + 6_dp, fa.y));
    bool add = ui::button("##addb", {.icon = TS_ICON_PLUS, .primary = true, .size = ImVec2(32.f, 32.f)});
    ui::tooltip(ImGui::IsItemHovered(), &st.add_buf, i18n::builtin("ui.list_add"));
    if ((add || enter) && !st.add_buf.empty()) {
        std::string s = st.add_buf.c_str();
        if (problem(s, -1).empty()) { v.push_back(s); changed = true; st.add_buf.clear(); }   // a refused entry stays to be fixed
        if (enter) ImGui::SetKeyboardFocusHere(-1);
    }
    return changed;
}

} // namespace component
} // namespace ts
