// component::Code: a code editor under its label, with a button that opens it in a modal.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <cmath>
#include <cstdio>

namespace ts {
namespace component {
using namespace style::literals;

static float code_editor_h(int lines) { return std::round(ImGui::GetTextLineHeight() * (float)lines + 16_dp); }

float Code::height(float width) const {
    (void)width;
    return 26_dp + code_editor_h(lines_);
}

bool Code::draw(Ctx& c, std::string& value) {
    const style::Colors& t = style::colors();
    Box rest = c.row;
    Box line = rest.take_top(26_dp);
    // the expand button at the end of the label line
    Box xb = line.take_right(24_dp, 6_dp).right(24_dp, 24_dp);
    ImGui::SetCursorScreenPos(xb.min);
    char modal_id[48];   // modal ids are global: one per row
    snprintf(modal_id, sizeof modal_id, "##ts_code_%p", (const void*)this);
    if (ui::icon_button("##expand", TS_ICON_MAXIMIZE_2, {.flat = true, .size = 24.f, .tooltip = i18n::builtin("ui.open_editor")})) ui::open_modal(modal_id);
    bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(line.min, ImVec2(line.max.x, line.min.y + 20_dp));
    if (*label()) draw_label(c, line.min, 20_dp, hov ? 1.f : 0.f, line.w());
    tooltip(hov);

    ImGui::SetCursorScreenPos(rest.min);
    ui::set_next_width(rest.w());
    bool changed = ui::code_editor("##code", &value, {.language = language_, .height = rest.h() / style::dp(1.f)});

    // the modal: the same text with room to work, and where the cursor is
    char sub[96] = "";
    if (language_) snprintf(sub, sizeof sub, "%s", language_->name.c_str());
    if (ui::begin_modal(modal_id, {.title = *label() ? label() : i18n::builtin("ui.code"), .subtitle = sub, .icon = TS_ICON_CODE})) {
        int ln = 1, col = 1;
        float status_h = 22_dp;
        ImVec2 avail = ImGui::GetContentRegionAvail();
        changed |= ui::code_editor("##big", &value, {.language = language_, .height = (avail.y - status_h - 8_dp) / style::dp(1.f), .cursor_line = &ln, .cursor_column = &col});
        char pos[64];
        snprintf(pos, sizeof pos, i18n::builtin("ui.line_column"), ln, col);
        ImVec2 p = ImGui::GetCursorScreenPos();
        draw::text_in(Box::at(p, ImVec2(avail.x, status_h)), pos, {.color = t.muted, .size = style::TextSize::Small, .align = draw::Align::Right});
        ImGui::Dummy(ImVec2(avail.x, status_h));
        ui::end_modal();
    }
    return changed;
}

} // namespace component
} // namespace ts
