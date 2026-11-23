// component::DateRange: a field showing a span of dates; its popover has quick ranges and a calendar.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

// The quick ranges: a built-in string and the span it picks, ending today unless it says otherwise.
struct DateRangePreset { const char* key; int kind; };
static const DateRangePreset kDateRangePresets[] = {
    {"ui.range_today", 0}, {"ui.range_7d", 1}, {"ui.range_30d", 2}, {"ui.range_month", 3}, {"ui.range_last_month", 4}, {"ui.range_year", 5}};

static ImVec2 date_range_preset(int kind) {
    int today = today_days(), y, m;
    date_ymd(today, &y, &m, nullptr);
    switch (kind) {
    case 0: return ImVec2((float)today, (float)today);
    case 1: return ImVec2((float)(today - 6), (float)today);
    case 2: return ImVec2((float)(today - 29), (float)today);
    case 3: return ImVec2((float)date_days(y, m, 1), (float)today);
    case 4: {
        int py = m == 1 ? y - 1 : y, pm = m == 1 ? 12 : m - 1;
        return ImVec2((float)date_days(py, pm, 1), (float)(date_days(y, m, 1) - 1));
    }
    default: return ImVec2((float)date_days(y, 1, 1), (float)today);
    }
}

float DateRange::control_width(float width) const { return std::min(width, std::round(228_dp)); }
float DateRange::min_control_width() const { return std::round(180_dp); }

void DateRange::clamp(ImVec2& value) const {
    int a = (int)std::lround(value.x), b = (int)std::lround(value.y);
    if (a > b) std::swap(a, b);
    a = std::clamp(a, first_, last_);
    b = std::clamp(b, first_, last_);
    value = ImVec2((float)a, (float)b);
}

std::string DateRange::format(const ImVec2& value) const {
    int a = (int)std::lround(value.x), b = (int)std::lround(value.y);
    if (a == b) return date_text(a);
    return date_text(a) + " - " + date_text(b);
}

std::string DateRange::search_text() const {
    std::string r;
    for (const DateRangePreset& p : kDateRangePresets) { r += i18n::builtin(p.key); r += ' '; }
    return r;
}

bool DateRange::draw(Ctx& c, ImVec2& value) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    bool changed = false;
    Box field = c.control.right(c.control.w(), style::metrics().field);
    ImGui::SetCursorScreenPos(field.min);
    if (ImGui::InvisibleButton("##range", field.size())) ui::toggle_popover("cal");
    bool hov = ImGui::IsItemHovered();
    bool open = ui::popover_open("cal");
    float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float op = animation::anim(ImGui::GetID("o"), open ? 1.f : 0.f, 16.f);
    draw::field(field, hv, op, -1.f, dl);
    Box in = field.inset(10_dp, 0.f);
    draw::icon_in(in.take_left(16_dp, 8_dp), TS_ICON_CALENDAR_RANGE, {.color = style::mix(t.muted, t.accent_text, op), .px = style::dp(14), .dl = dl});
    std::string shown = format(value);
    draw::text_in(in, shown.c_str(), {.size = style::TextSize::Control, .dl = dl});

    if (ui::begin_popover("cal", {.align = 1.f, .padding = 8.f})) {
        // quick ranges on the left, the calendar on the right
        ImVec2 p = ImGui::GetCursorScreenPos();
        const float list_w = std::round(132_dp), row_h = std::round(30_dp);
        ImDrawList* pdl = ImGui::GetWindowDrawList();
        for (int i = 0; i < (int)(sizeof kDateRangePresets / sizeof kDateRangePresets[0]); i++) {
            ImVec2 span = date_range_preset(kDateRangePresets[i].kind);
            clamp(span);
            bool is_now = span.x == value.x && span.y == value.y;
            Box rb = Box::at(ImVec2(p.x, p.y + (row_h + 2_dp) * (float)i), ImVec2(list_w, row_h));
            ImGui::PushID(i);
            ImGui::SetCursorScreenPos(rb.min);
            if (ImGui::InvisibleButton("##preset", rb.size())) {
                if (!is_now) { value = span; changed = true; }
                ui::close_popover();
            }
            float rh = animation::anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
            ImGui::PopID();
            if (is_now) pdl->AddRectFilled(rb.min, rb.max, style::col(t.accent, 0.14f), style::rounding(style::Shape::Small));
            else if (rh > 0.f) pdl->AddRectFilled(rb.min, rb.max, style::col(t.hover, rh * 0.7f), style::rounding(style::Shape::Small));
            draw::text_in(rb.inset(10_dp, 0.f), i18n::builtin(kDateRangePresets[i].key),
                          {.color = is_now ? t.accent_text : t.text, .size = style::TextSize::Control, .dl = pdl});
        }
        float sep_x = p.x + list_w + 8_dp;
        ImGui::SetCursorScreenPos(ImVec2(sep_x + 9_dp, p.y));
        int a = (int)value.x, b = (int)value.y;
        if (ui::calendar_range("##cal", &a, &b, {.first = first_, .last = last_})) {
            ImVec2 nv((float)a, (float)b);
            if (nv.x != value.x || nv.y != value.y) { value = nv; changed = true; }
            ui::close_popover();
        }
        float bottom = ImGui::GetItemRectMax().y;
        pdl->AddLine(ImVec2(sep_x, p.y), ImVec2(sep_x, bottom), style::col(t.border));
        ui::end_popover();
    }
    return changed;
}

} // namespace component
} // namespace ts
