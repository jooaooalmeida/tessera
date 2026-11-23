// Tessera ts::ui: month calendars for one date or a range (the date pickers' popovers).
#include "internal.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <string>
#include <vector>

namespace ts {
namespace ui {

// Monday = 0 .. Sunday = 6 (1970-01-01 was a Thursday)
static int cal_weekday(int days) { return ((days % 7) + 7 + 3) % 7; }
static int cal_month_len(int y, int m) { return component::date_days(m == 12 ? y + 1 : y, m == 12 ? 1 : m + 1, 1) - component::date_days(y, m, 1); }

// "a | b | c" from a built-in string, trimmed
static std::vector<std::string> cal_names(const char* key) {
    std::vector<std::string> r;
    std::string s = i18n::builtin(key), cur;
    auto push = [&] {
        size_t a = cur.find_first_not_of(' '), b = cur.find_last_not_of(' ');
        r.push_back(a == std::string::npos ? std::string() : cur.substr(a, b - a + 1));
        cur.clear();
    };
    for (char ch : s) { if (ch == '|') push(); else cur += ch; }
    push();
    return r;
}

// One calendar: a single date (*a), or a range (*a..*b) picked with two clicks.
static bool cal_draw(const char* id, int* a, int* b, bool range, const CalendarOpts& o) {
    const Theme& t = T();
    ImGui::PushID(id);
    ImGuiStorage* store = ImGui::GetStateStorage();
    ImGuiID view_id = ImGui::GetID("view"), seen_id = ImGui::GetID("seen"), anchor_id = ImGui::GetID("anchor");
    int frame = ImGui::GetFrameCount();
    // appearing again (not drawn last frame): start on the picked date's month, no half-picked range
    if (store->GetInt(seen_id, -10) < frame - 1) {
        int y, m;
        component::date_ymd(*a, &y, &m, nullptr);
        store->SetInt(view_id, y * 12 + (m - 1));
        store->SetInt(anchor_id, INT_MIN);
    }
    store->SetInt(seen_id, frame);
    int view = store->GetInt(view_id);
    int anchor = store->GetInt(anchor_id, INT_MIN);
    bool picked = false;

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float cell = 32_dp;
    ImVec2 p = ImGui::GetCursorScreenPos();
    float w = cell * 7.f;
    int vy = (int)std::floor(view / 12.0), vm = view - vy * 12 + 1;
    int month_first = component::date_days(vy, vm, 1);
    int month_last = month_first + cal_month_len(vy, vm) - 1;

    // header: < Month Year >
    Box head = Box::at(p, ImVec2(w, 30_dp));
    ImGui::SetCursorScreenPos(head.left(28_dp, 28_dp).min);
    bool can_prev = month_first > o.first, can_next = month_last < o.last;
    if (icon_button("##prev", TS_ICON_CHEVRON_LEFT, {.flat = true, .size = 28.f, .tooltip = i18n::builtin("ui.prev_month")}) && can_prev) view--;
    ImGui::SetCursorScreenPos(head.right(28_dp, 28_dp).min);
    if (icon_button("##next", TS_ICON_CHEVRON_RIGHT, {.flat = true, .size = 28.f, .tooltip = i18n::builtin("ui.next_month")}) && can_next) view++;
    store->SetInt(view_id, view);
    std::vector<std::string> months = cal_names("ui.months");
    std::string title = (vm - 1 < (int)months.size() ? months[(size_t)vm - 1] : std::to_string(vm)) + " " + std::to_string(vy);
    draw::text_in(head, title.c_str(), {.weight = style::Weight::Bold, .align = draw::Align::Center, .dl = dl});

    // weekday initials
    std::vector<std::string> wd = cal_names("ui.weekdays");
    Box days_row = Box::at(ImVec2(p.x, head.max.y + 4_dp), ImVec2(w, 22_dp));
    for (int i = 0; i < 7; i++)
        draw::text_in(Box::at(ImVec2(p.x + cell * (float)i, days_row.min.y), ImVec2(cell, days_row.h())), i < (int)wd.size() ? wd[(size_t)i].c_str() : "",
                      {.color = t.faint, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = dl});

    // six weeks from the Monday on or before the 1st
    int today = component::today_days();
    int start = month_first - cal_weekday(month_first);
    ImVec2 grid(p.x, days_row.max.y + 2_dp);
    // the hovered day, for the range preview (found first, so the band is drawn under the numbers)
    int hovered = INT_MIN;
    ImVec2 mp = ImGui::GetIO().MousePos;
    if (ImGui::IsWindowHovered() && mp.x >= grid.x && mp.x < grid.x + w && mp.y >= grid.y && mp.y < grid.y + cell * 6.f)
        hovered = start + (int)((mp.y - grid.y) / cell) * 7 + (int)((mp.x - grid.x) / cell);
    int lo = *a, hi = range ? *b : *a;
    if (range && anchor != INT_MIN) {   // half-picked: from the first click to the hovered day
        int other = hovered != INT_MIN ? std::clamp(hovered, o.first, o.last) : anchor;
        lo = std::min(anchor, other);
        hi = std::max(anchor, other);
    }
    const float r = style::rounding(style::Shape::Small);
    const ImU32 band = col(t.accent, 0.16f);
    for (int i = 0; i < 42; i++) {
        int day = start + i;
        Box cb = Box::at(ImVec2(grid.x + cell * (float)(i % 7), grid.y + cell * (float)(i / 7)), ImVec2(cell, cell));
        Box bx = cb.inset(1_dp, 1_dp);
        bool in_month = day >= month_first && day <= month_last;
        bool pickable = day >= o.first && day <= o.last;
        ImGui::PushID(i);
        ImGui::SetCursorScreenPos(bx.min);
        if (ImGui::InvisibleButton("##d", bx.size()) && pickable) {
            if (!range) {
                *a = day;
                picked = true;
            } else if (anchor == INT_MIN) {
                anchor = day;
            } else {
                *a = std::min(anchor, day);
                *b = std::max(anchor, day);
                anchor = INT_MIN;
                lo = *a;
                hi = *b;
                picked = true;
            }
        }
        bool dh = ImGui::IsItemHovered() && pickable;
        float dhv = animation::anim(ImGui::GetID("h"), dh ? 1.f : 0.f, 22.f);
        bool end = day == lo || day == hi;
        float sel = animation::anim(ImGui::GetID("s"), end ? 1.f : 0.f, 18.f);
        ImGui::PopID();
        // a range: a soft band from the first to the last day under the filled ends
        if (range && day > lo && day < hi) dl->AddRectFilled(ImVec2(cb.min.x, bx.min.y), ImVec2(cb.max.x, bx.max.y), band);
        if (range && lo != hi && end) {
            float mid = cb.center().x;
            if (day == lo) dl->AddRectFilled(ImVec2(mid, bx.min.y), ImVec2(cb.max.x, bx.max.y), band);
            else dl->AddRectFilled(ImVec2(cb.min.x, bx.min.y), ImVec2(mid, bx.max.y), band);
        }
        if (dhv > 0.f && sel < 1.f) dl->AddRectFilled(bx.min, bx.max, col(t.hover, dhv * 0.8f * (1.f - sel)), r);
        if (sel > 0.f) dl->AddRectFilled(bx.min, bx.max, col(t.accent, sel), r);
        if (day == today && sel < 1.f) draw::stroke(bx, t.accent, r, 1.f, 1.f - sel, dl);
        int dd;
        component::date_ymd(day, nullptr, nullptr, &dd);
        ImVec4 tc = !pickable ? with_alpha(t.faint, t.faint.w * 0.5f) : in_month ? t.text : t.faint;
        draw::text_in(bx, std::to_string(dd).c_str(), {.color = mix(tc, t.on_accent, sel), .size = style::TextSize::Control,
                                                      .weight = day == today ? style::Weight::Bold : style::Weight::Regular, .align = draw::Align::Center, .dl = dl});
    }
    float yb = grid.y + cell * 6.f + 6_dp;
    if (range) {   // what the next click does
        Box hint = Box::at(ImVec2(p.x, yb), ImVec2(w, 18_dp));
        draw::text_in(hint, i18n::builtin(anchor == INT_MIN ? "ui.range_pick_start" : "ui.range_pick_end"),
                      {.color = t.muted, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});
        yb += 20_dp;
    } else if (o.today_button) {
        ImGui::SetCursorScreenPos(ImVec2(p.x, yb));
        bool today_ok = today >= o.first && today <= o.last;
        ImGui::BeginDisabled(!today_ok);
        if (button(i18n::builtin("ui.today"), {.icon = TS_ICON_CALENDAR_CHECK, .size_px = ImVec2(w, std::round(30_dp))}) && today_ok) {
            *a = today;
            picked = true;
        }
        ImGui::EndDisabled();
        yb += std::round(30_dp);
    }
    store->SetInt(anchor_id, anchor);
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, yb - p.y));
    ImGui::PopID();
    return picked;
}

bool calendar(const char* id, int* day, const CalendarOpts& o) { return cal_draw(id, day, nullptr, false, o); }
bool calendar_range(const char* id, int* from, int* to, const CalendarOpts& o) { return cal_draw(id, from, to, true, o); }

} // namespace ui
} // namespace ts
