// component::TextArea: a multi-line text field under its label.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <cmath>

namespace ts {
namespace component {
using namespace style::literals;

// grows the string when ImGui needs a bigger buffer
static int textarea_resize(ImGuiInputTextCallbackData* d) {
    if (d->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* s = static_cast<std::string*>(d->UserData);
        s->resize((size_t)d->BufTextLen);
        d->Buf = s->data();
    }
    return 0;
}

static float textarea_label_h(const char* label) { return *label ? 24_dp : 0.f; }
static float textarea_field_h(int lines) {
    return std::round(ImGui::GetTextLineHeight() * (float)lines + 9_dp * 2.f);
}

float TextArea::height(float width) const {
    (void)width;
    return textarea_label_h(label()) + textarea_field_h(lines_);
}

bool TextArea::draw(Ctx& c, std::string& value) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    Box rest = c.row;
    float lh = textarea_label_h(label());
    if (lh > 0.f) {
        Box line = rest.take_top(lh);
        bool hov = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(line.min, ImVec2(line.max.x, line.min.y + 20_dp));
        draw_label(c, line.min, 20_dp, hov ? 1.f : 0.f, line.w());
        tooltip(hov);
    }
    Box field = rest;
    float ac = animation::anim(ImGui::GetID("a"), active_ ? 1.f : 0.f, 18.f);
    draw::field(field, 0.f, ac, -1.f, dl);

    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10_dp, 9_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 8_dp);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
    style::push_text_colors(t.text, t.faint);
    ImGui::SetCursorScreenPos(field.min);
    draw::begin_rigid(c.dl, &field);   // right-to-left layout: the field moves, its text reads the right way
    ImGuiInputTextFlags flags = ImGuiInputTextFlags_CallbackResize;
#if IMGUI_VERSION_NUM >= 19300
    flags |= ImGuiInputTextFlags_WordWrap;
#endif
    bool changed = ImGui::InputTextMultiline("##text", value.data(), value.capacity() + 1, field.size(), flags, textarea_resize, &value);
    active_ = ImGui::IsItemActive();
    draw::end_rigid();
    ImGui::PopStyleColor(4);
    ImGui::PopStyleVar(2);
    if (value.empty() && !active_ && !hint_.empty())
        draw::text(field.min + ImVec2(10_dp, 9_dp), hint_.c_str(), {.color = t.faint, .size = style::TextSize::Control, .dl = dl}, field.w() - 20_dp);
    return changed;
}

} // namespace component
} // namespace ts
