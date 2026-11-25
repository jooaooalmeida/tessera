// Tessera ts::ui: modals - a card over the menu with a dimmed backdrop.
#include "internal.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ts {

bool modals_visible() {
    for (auto& kv : ctx().modals) if (kv.second.open || kv.second.t > 0.f) return true;
    return false;
}
void modals_close_all() { for (auto& kv : ctx().modals) kv.second.open = false; }

namespace ui {

void open_modal(const char* id) {
    Context& c = ctx();
    for (auto& kv : c.modals) kv.second.open = false;   // one at a time
    ModalState& st = c.modals[ImHashStr(id)];
    st.open = true;
    st.opened_frame = ImGui::GetFrameCount();
    popups_close_all();
    ImGui::ClearActiveID();   // the button that opened it lets go
}

void close_modal(const char* id) {
    Context& c = ctx();
    ImGuiID gid = id ? ImHashStr(id) : c.current_modal;
    auto it = c.modals.find(gid);
    if (it != c.modals.end()) it->second.open = false;
}

bool modal_open(const char* id) {
    auto& m = ctx().modals;
    auto it = m.find(ImHashStr(id));
    return it != m.end() && it->second.open;
}

bool begin_modal(const char* id, const ModalOpts& o) {
    Context& c = ctx();
    ImGuiID gid = ImHashStr(id);
    auto found = c.modals.find(gid);
    if (found == c.modals.end()) return false;
    ModalState& st = found->second;
    int frame = ImGui::GetFrameCount();
    if (st.drawn_frame != frame) ease_toward(st.t, st.open ? 1.f : 0.f, anim_k(18.f));
    st.drawn_frame = frame;
    if (!st.open && st.t < 0.01f) { st.t = 0.f; return false; }
    float e = ease_out(st.t);
    mirror_suspend();   // its own window: real mouse, not mirrored (end_modal resumes)

    // the area it covers: the menu while it's shown, else the screen
    ImVec2 disp = ImGui::GetIO().DisplaySize;
    Box area = c.open_t > 0.f && c.menu_rect.w() > 0.f ? c.menu_rect : Box(ImVec2(0, 0), disp);
    bool restyle = !c.in_render;   // drawn outside ts::shell::render(): bring Tessera's look along
    if (restyle) {
        if (c.body) ImGui::PushFont(c.body, c.fs);
        push_style();
    }

    // backdrop: a window over the area that dims it and takes its clicks
    char name[40];
    snprintf(name, sizeof name, "##tsmodalbg%08X", gid);
    ImGui::SetNextWindowPos(area.min);
    ImGui::SetNextWindowSize(area.size());
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGuiWindowFlags bg_flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                                ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoFocusOnAppearing;
    if (!st.open) bg_flags |= ImGuiWindowFlags_NoInputs;
    ImGui::Begin(name, nullptr, bg_flags);
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    bool backdrop_click = st.open && frame != st.opened_frame && ImGui::IsWindowHovered() && ImGui::IsMouseClicked(ImGuiMouseButton_Left);
    float round = area.min.x == 0.f && area.min.y == 0.f ? 0.f : 12_dp;
    ImGui::GetWindowDrawList()->AddRectFilled(area.min, area.max, ImGui::GetColorU32(with_alpha(T().scrim, T().scrim.w * e)), round);
    ImGui::End();
    ImGui::PopStyleColor();
    ImGui::PopStyleVar(2);

    // the card, centred, scaling up a touch as it fades in
    ImVec2 size(o.size.x > 0.f ? dp(o.size.x) : area.w() * 0.88f, o.size.y > 0.f ? dp(o.size.y) : area.h() * 0.88f);
    size = ImVec2(std::round(std::min(size.x, area.w() - 16_dp)), std::round(std::min(size.y, area.h() - 16_dp)));
    ImVec2 pos(std::round(area.center().x - size.x * 0.5f), std::round(area.center().y - size.y * 0.5f + motion_px((1.f - e) * 10_dp)));
    snprintf(name, sizeof name, "##tsmodal%08X", gid);
    ImGui::SetNextWindowPos(pos);
    ImGui::SetNextWindowSize(size);
    push_panel_fade(std::max(e, 0.0004f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0, 0, 0, 0));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav |
                             ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoScrollbar;
    if (!st.open) flags |= ImGuiWindowFlags_NoInputs;
    ImGui::Begin(name, nullptr, flags);
    ImGui::PopStyleColor();
    ImGui::BringWindowToDisplayFront(ImGui::GetCurrentWindow());
    if (frame == st.opened_frame) ImGui::SetWindowFocus();
    c.current_modal = gid;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    Box card(pos, pos + size);
    dl->PushClipRectFullScreen();
    draw_shadow(dl, card.min, card.max, 14_rd, 1.f, 0.8f);
    dl->PopClipRect();
    dl->AddRectFilled(card.min, card.max, panel_col(T().surface), 12_rd);
    stroke_rect(dl, card.min, card.max, panel_col(T().edge.w > T().border.w ? T().edge : T().border), 12_rd, 1.f);

    // header: icon, title, subtitle, close
    const float hh = 52_dp, pad = dp(o.padding);
    Box head = Box::at(card.min, ImVec2(size.x, hh)).inset(pad, 0.f);
    bool want_close = backdrop_click && o.dismissable;
    if (o.dismissable) {
        Box xb = head.take_right(30_dp, 8_dp).right(30_dp, 30_dp);
        ImGui::SetCursorScreenPos(xb.min);
        if (icon_button("##close", TS_ICON_X, {.flat = true, .size = 30.f, .tooltip = i18n::builtin("ui.close")})) want_close = true;
        if (st.open && frame != st.opened_frame && ImGui::IsKeyPressed(ImGuiKey_Escape) && !ImGui::IsAnyItemActive() && !c.capture_id) want_close = true;
    }
    if (o.icon && *o.icon) {
        Box ib = head.take_left(30_dp, 10_dp).left(30_dp, 30_dp);
        dl->AddRectFilled(ib.min, ib.max, col(with_alpha(T().accent, 0.14f)), 8_rd);
        draw::icon_in(ib, o.icon, {.color = T().accent_text, .px = 16_dp, .dl = dl});
    }
    if (o.title) {
        draw::TextOpts title{.color = T().text, .weight = style::Weight::Bold, .dl = dl};
        float tw = std::min(draw::text_size(o.title, title).x, head.w());
        draw::text_in(head.take_left(tw, 10_dp), o.title, title);
    }
    if (o.subtitle && *o.subtitle) draw::text_in(head, o.subtitle, {.color = T().muted, .size = style::TextSize::Small, .dl = dl});
    dl->AddLine(ImVec2(card.min.x, card.min.y + hh - 0.5f), ImVec2(card.max.x, card.min.y + hh - 0.5f), col(T().border));
    if (want_close && (!o.on_close || o.on_close())) st.open = false;

    // the content: a child, so it scrolls and clips inside the card
    ImGui::SetCursorScreenPos(ImVec2(card.min.x, card.min.y + hh));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(pad, pad));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8_dp, 8_dp));
    ImGui::BeginChild("##body", ImVec2(size.x, size.y - hh), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    // remember how to unwind (end_modal)
    ImGui::GetStateStorage()->SetInt(ImGui::GetID("##restyle"), restyle ? 1 : 0);
    ImGui::PushID("##tsmodal_end");
    return true;
}

void end_modal() {
    Context& c = ctx();
    ImGui::PopID();
    bool restyle = ImGui::GetStateStorage()->GetInt(ImGui::GetID("##restyle"), 0) != 0;
    ImGui::EndChild();
    ImGui::PopStyleVar(2);
    ImGui::End();
    mirror_resume();
    ImGui::PopStyleVar(2);
    pop_fade();
    c.current_modal = 0;
    if (restyle) {
        pop_style();
        if (c.body) ImGui::PopFont();
    }
}

} // namespace ui
} // namespace ts
