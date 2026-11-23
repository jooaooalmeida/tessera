// component::DatePicker: a date field that opens a calendar; date_days / date_ymd / today_days / date_text.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>
#include <ctime>

namespace ts {
namespace component {
using namespace style::literals;

// Howard Hinnant's civil-date algorithms (public domain): exact for every proleptic Gregorian date.
int date_days(int y, int m, int d) {
    y -= m <= 2;
    const int era = (y >= 0 ? y : y - 399) / 400;
    const int yoe = y - era * 400;                                 // [0, 399]
    const int doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;   // [0, 365]
    const int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;          // [0, 146096]
    return era * 146097 + doe - 719468;
}

void date_ymd(int days, int* year, int* month, int* day) {
    days += 719468;
    const int era = (days >= 0 ? days : days - 146096) / 146097;
    const int doe = days - era * 146097;
    const int yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const int doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    const int mp = (5 * doy + 2) / 153;
    const int d = doy - (153 * mp + 2) / 5 + 1;
    const int m = mp < 10 ? mp + 3 : mp - 9;
    if (year) *year = yoe + era * 400 + (m <= 2);
    if (month) *month = m;
    if (day) *day = d;
}

int today_days() {
    std::time_t now = std::time(nullptr);
    const std::tm* lt = std::localtime(&now);
    return lt ? date_days(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday) : (int)(now / 86400);
}

// Monday = 0 .. Sunday = 6 (1970-01-01 was a Thursday)
static int date_weekday(int days) { return ((days % 7) + 7 + 3) % 7; }

std::string date_text(int days) {
    int y, m, d;
    date_ymd(days, &y, &m, &d);
    std::tm tmv{};
    tmv.tm_year = y - 1900;
    tmv.tm_mon = m - 1;
    tmv.tm_mday = d;
    tmv.tm_wday = (date_weekday(days) + 1) % 7;   // tm counts from Sunday
    tmv.tm_yday = days - date_days(y, 1, 1);
    char b[64];
    if (!std::strftime(b, sizeof b, i18n::builtin("ui.date_format"), &tmv)) std::strftime(b, sizeof b, "%d/%m/%Y", &tmv);
    return b;
}

float DatePicker::control_width(float width) const { return std::min(width, std::round(152_dp)); }
float DatePicker::min_control_width() const { return std::round(152_dp); }

void DatePicker::clamp(int& value) const { value = std::max(first_, std::min(value, last_)); }

std::string DatePicker::format(const int& value) const { return date_text(value); }

bool DatePicker::draw(Ctx& c, int& value) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    bool changed = false;
    Box field = c.control.right(c.control.w(), style::metrics().field);
    ImGui::SetCursorScreenPos(field.min);
    if (ImGui::InvisibleButton("##date", field.size())) ui::toggle_popover("cal");
    bool hov = ImGui::IsItemHovered();
    bool open = ui::popover_open("cal");
    float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float op = animation::anim(ImGui::GetID("o"), open ? 1.f : 0.f, 16.f);
    draw::field(field, hv, op, -1.f, dl);
    Box in = field.inset(10_dp, 0.f);
    draw::icon_in(in.take_left(16_dp, 8_dp), TS_ICON_CALENDAR, {.color = style::mix(t.muted, t.accent_text, op), .px = style::dp(14), .dl = dl});
    std::string shown = format(value);
    draw::text_in(in, shown.c_str(), {.size = style::TextSize::Control, .dl = dl});

    if (ui::begin_popover("cal", {.align = 1.f, .padding = 8.f})) {
        int v = value;
        if (ui::calendar("##cal", &v, {.first = first_, .last = last_})) {
            if (v != value) { value = v; changed = true; }
            ui::close_popover();
        }
        ui::end_popover();
    }
    return changed;
}

} // namespace component
} // namespace ts
