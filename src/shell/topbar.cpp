// The shell's top bar: page title, subtabs, search, theme switch.
#include "shell_ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ts {
using namespace style::literals;

// ---------------------------------------------------------------------------------------------
// Top bar
// ---------------------------------------------------------------------------------------------
static bool topbar_button(const char* id, ImVec2 p, float s, const char* icon, const char* hint, bool enabled = true) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(p);
    bool clicked = ImGui::InvisibleButton(id, ImVec2(s, s)) && enabled;
    bool hov = ImGui::IsItemHovered() && enabled;
    float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float pr = animation::anim(ImGui::GetID("p"), ImGui::IsItemActive() && enabled ? 1.f : 0.f, 30.f);
    float en = animation::anim(ImGui::GetID("en"), enabled ? 1.f : 0.f, 16.f);
    ImVec2 in(pr, pr);
    draw::fill(Box(p + in, p + ImVec2(s, s) - in), style::mix(t.raised, t.hover, hv), 9_rd, 1.f, dl);
    draw::icon_at(p + ImVec2(s * 0.5f, s * 0.5f), icon, {.color = style::mix(t.muted, t.text, hv), .alpha = 0.35f + 0.65f * en, .px = 16_dp, .dl = dl});
    ui::tooltip(ImGui::IsItemHovered(), id, hint);
    return clicked;
}

// The key ImGui's Ctrl shortcuts use, by name: Cmd on macOS (ConfigMacOSXBehaviors), Ctrl elsewhere.
static bool topbar_mac() { return ImGui::GetIO().ConfigMacOSXBehaviors; }
static const char* topbar_mod() { return topbar_mac() ? i18n::builtin("ui.key_cmd") : i18n::builtin("ui.key_ctrl"); }

// Drawn by the menu window: a is the top-left of the content area, w its width (pixels).
void draw_topbar(ImDrawList* dl, ImVec2 a, float w) {
    shell_ui::State& st = shell_ui::state();
    const style::Colors& t = style::colors();
    char search[96];
    snprintf(search, sizeof search, "%s", shell::search());
    const draw::TextOpts body{.dl = dl};
    const draw::TextOpts control{.size = style::TextSize::Control, .dl = dl};
    const float h = 62_dp, bs = 34_dp, sh = 32_dp, pad = 3_dp;
    float x0 = a.x + 24_dp;
    float right = a.x + w - 20_dp;
    ImVec2 tb(std::round(right - bs), std::round(a.y + (h - bs) * 0.5f));
    // the Settings screen: a way back to where you were (Esc does the same)
    if (shell::settings_open()) {
        if (topbar_button("##back", ImVec2(std::round(x0 - 6_dp), tb.y), bs, TS_ICON_ARROW_LEFT, i18n::builtin("ui.back"))) shell::close_settings();
        x0 += bs + 6_dp;
    }
    float limit = tb.x - 8_dp;   // everything else lives between x0 and here (undo / redo are Ctrl+Z / Ctrl+Shift+Z)

    // --- layout: try roomy first, then give things up one at a time -----------------------------
    shell::Tab* tab = shell::current_tab();
    std::vector<shell::Subtab*> subs = tab ? tab->subtabs() : std::vector<shell::Subtab*>();
    bool has_subs = tab && (subs.size() > 1 || (subs.size() == 1 && !subs[0]->name().empty()));
    bool searching = search[0] || st.search_open;
    const draw::TextOpts title_opts{.color = t.text, .px = style::text_size() + 3_dp, .weight = style::Weight::Bold, .dl = dl};
    const char* title = search[0] ? i18n::builtin("ui.search_title") : (tab ? tab->label().c_str() : "");
    float title_w = draw::text_size(title, title_opts).x;
    char count[48] = "";
    int search_count = (int)st.search_items.size();
    if (search[0]) snprintf(count, sizeof count, "%s", i18n::plural("ui.results", search_count, i18n::builtin("ui.results.one"), i18n::builtin("ui.results")).c_str());
    const draw::TextOpts count_opts{.color = t.faint, .size = style::TextSize::Small, .dl = dl};
    float count_w = count[0] ? draw::text_size(count, count_opts).x + 10_dp : 0.f;
    auto subs_width = [&](float tab_pad) {
        float sw = pad * 2.f;
        for (auto* s : subs) sw += std::round(draw::text_size(s->label().c_str(), control).x + tab_pad);
        return sw;
    };
    float drop_w = 0.f;
    if (has_subs) for (auto* s : subs) drop_w = std::max(drop_w, draw::text_size(s->label().c_str(), control).x);
    drop_w = std::round(drop_w + 44_dp);

    enum { SubsFull, SubsTight, SubsDrop } subs_mode = SubsFull;
    bool show_title = true, search_field = true;
    float field_min = 150_dp;
    float avail = limit - x0;
    float tw = title_w + 18_dp;
    if (has_subs && !search[0]) {
        float full = subs_width(26_dp), tight = subs_width(16_dp);
        if (tw + full + 12_dp + field_min <= avail) {}
        else if (tw + full + 8_dp + bs <= avail) search_field = false;
        else if (full + 8_dp + bs <= avail) { search_field = false; show_title = false; }
        else if (tw + tight + 8_dp + bs <= avail) { search_field = false; subs_mode = SubsTight; }
        else if (tight + 8_dp + bs <= avail) { search_field = false; show_title = false; subs_mode = SubsTight; }
        else { search_field = false; subs_mode = SubsDrop; show_title = tw + drop_w + 8_dp + bs <= avail; }
    } else {
        search_field = tw + count_w + field_min <= avail || search[0];
        show_title = tw + count_w + (search_field ? field_min : bs) <= avail;
    }
    // a compact search expands over the subtabs while in use
    bool expanded_search = !search_field && searching;
    bool show_subs = has_subs && !search[0] && !expanded_search;
    if (expanded_search) show_title = false;

    float x = x0;
    if (show_title) {
        float tw_clip = std::min(title_w, avail - (show_subs ? 0.f : bs + 8_dp));
        draw::text_in(Box(ImVec2(x, a.y), ImVec2(x + tw_clip, a.y + h)), title, title_opts);
        x += tw_clip + 18_dp;
        if (count[0] && !expanded_search) {
            draw::text_in(Box(ImVec2(x - 8_dp, a.y), ImVec2(x - 8_dp + count_w, a.y + h)), count, count_opts);
            x += count_w;
        }
    }

    // --- subtabs ------------------------------------------------------------------------------
    float subs_end = x;
    if (show_subs && subs_mode != SubsDrop) {
        float tab_pad = subs_mode == SubsTight ? 16_dp : 26_dp;
        std::vector<float> widths;
        for (auto* s : subs) widths.push_back(std::round(draw::text_size(s->label().c_str(), control).x + tab_pad));
        float subs_w = subs_width(tab_pad);
        ImVec2 sa(std::round(x), std::round(a.y + (h - sh) * 0.5f));
        draw::fill(Box(sa, sa + ImVec2(subs_w, sh)), t.raised, 9_rd, 1.f, dl);
        float sx = sa.x + pad;
        ImDrawListSplitter split;
        split.Split(dl, 2);
        split.SetCurrentChannel(dl, 1);
        for (size_t i = 0; i < subs.size(); i++) {
            ImGui::SetCursorScreenPos(ImVec2(sx, sa.y + pad));
            ImGui::PushID((int)i);
            if (ImGui::InvisibleButton("##sub", ImVec2(widths[i], sh - pad * 2.f))) tab->set_current((int)i);
            bool hov = ImGui::IsItemHovered();
            if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) shell_ui::request_scope_menu(tab, subs[i]);
            float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
            ImGui::PopID();
            bool act = tab->current() == (int)i;
            float at = animation::anim((const void*)subs[i], act ? 1.f : 0.f, 16.f);
            draw::text_in(Box(ImVec2(sx, sa.y), ImVec2(sx + widths[i], sa.y + sh)), subs[i]->label().c_str(),
                          {.color = style::mix(style::mix(t.muted, t.text, hv * 0.6f), t.text, at), .size = style::TextSize::Control, .align = draw::Align::Center, .dl = dl});
            sx += widths[i];
        }
        split.SetCurrentChannel(dl, 0);
        // offsets are relative to the control, so moving the window doesn't animate the pill;
        // switching tabs (or layouts) snaps it instead of flying in from elsewhere
        // slides between the previous and the new subtab, both measured in this frame's layout,
        // so a change of scale, language or spacing puts it straight where it belongs
        shell::Tab*& last_tab = st.sub_slide_tab;
        int& from = st.sub_slide_from;
        int& to = st.sub_slide_to;
        float& slide = st.sub_slide;
        int cur = tab->current();
        if (last_tab != tab) { from = to = cur; slide = 1.f; last_tab = tab; }
        if (cur != to) { from = to; to = cur; slide = animation::reduced() ? 1.f : 0.f; }
        from = std::min(from, (int)widths.size() - 1);
        animation::ease_toward(slide, 1.f, animation::factor(18.f), 0.001f);
        auto seg_x = [&](int i) { float x = pad; for (int j = 0; j < i; j++) x += widths[j]; return x; };
        to = std::min(to, (int)widths.size() - 1);
        float ind_x = seg_x(from) + (seg_x(to) - seg_x(from)) * slide;
        float ind_w = widths[from] + (widths[to] - widths[from]) * slide;
        ImVec2 pa(sa.x + ind_x, sa.y + pad), pb(pa.x + ind_w, sa.y + sh - pad);
        bool dark = style::dark();
        if (!dark) dl->AddRectFilled(pa + ImVec2(0, 1_dp), pb + ImVec2(0, 1.5_dp), style::col(t.shadow, 0.6f), 7_rd);
        draw::fill(Box(pa, pb), dark ? t.hover : t.surface, 7_rd, 1.f, dl);
        split.Merge(dl);
        subs_end = sa.x + subs_w;
    } else if (show_subs) {
        // too narrow for the segmented control: the current subtab with a list
        ImVec2 da(std::round(x), std::round(a.y + (h - sh) * 0.5f));
        float dw = std::min(drop_w, limit - bs - 8_dp - x);
        ImGui::SetCursorScreenPos(da);
        if (ImGui::InvisibleButton("##subdrop", ImVec2(dw, sh))) ui::toggle_popover("##subs");
        bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) shell_ui::request_scope_menu(tab, subs[(size_t)tab->current()]);
        bool open = ui::popover_open("##subs");
        float hv = animation::anim(ImGui::GetID("sdh"), hov ? 1.f : 0.f, 18.f);
        draw::field(Box(da, da + ImVec2(dw, sh)), hv, open ? 1.f : 0.f, 9_rd, dl);
        int cur = tab->current();
        draw::text_in(Box(da + ImVec2(12_dp, 0), da + ImVec2(dw - 26_dp, sh)), subs[(size_t)cur]->label().c_str(), {.color = t.text, .size = style::TextSize::Control, .dl = dl});
        draw::icon_at(ImVec2(da.x + dw - 15_dp, da.y + sh * 0.5f), open ? TS_ICON_CHEVRON_UP : TS_ICON_CHEVRON_DOWN, {.color = style::mix(t.muted, t.text, hv), .px = 13_dp, .dl = dl});
        float pw = std::max(dw, 180_dp);
        if (ui::begin_popover("##subs", {.width = pw / style::dp(1.f), .gap = 6.f, .padding = 5.f})) {
            for (size_t i = 0; i < subs.size(); i++) {
                ImGui::PushID((int)i);
                ImVec2 ra = ImGui::GetCursorScreenPos();
                const float rw = pw - 10_dp, rh = 28_dp;
                if (ImGui::InvisibleButton("##o", ImVec2(rw, rh))) { tab->set_current((int)i); ui::close_popover(); }
                ImDrawList* pdl = ImGui::GetWindowDrawList();
                float rhv = animation::anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
                bool sel = (int)i == cur;
                if (rhv > 0.f) pdl->AddRectFilled(ra, ra + ImVec2(rw, rh), style::col(t.hover, rhv * 0.7f), 6_rd);
                draw::text_in(Box(ra + ImVec2(10_dp, 0), ra + ImVec2(rw - 28_dp, rh)), subs[i]->label().c_str(), {.color = sel ? t.accent_text : t.text, .size = style::TextSize::Control, .dl = pdl});
                if (sel) draw::check_mark(ImVec2(ra.x + rw - 24_dp, ra.y + 6_dp), 16_dp, 1.f, t.accent_text, 1.75f, pdl);
                ImGui::PopID();
            }
            ui::end_popover();
        }
        subs_end = da.x + dw;
    }

    bool dark = style::dark();
    if (topbar_button("##theme", tb, bs, dark ? TS_ICON_MOON : TS_ICON_SUN, dark ? i18n::builtin("ui.to_light") : i18n::builtin("ui.to_dark"))) theme::set_dark(!dark);

    // --- search: a field when there's room, otherwise an icon that expands while in use --------
    if (!ImGui::GetIO().WantTextInput && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) { st.search_open = true; st.search_focus = true; }   // a text field (the code editor's find) keeps its own
    if (!search_field && !searching) {
        char hint[64];
        snprintf(hint, sizeof hint, i18n::builtin("ui.search_hint"), topbar_mod());
        if (topbar_button("##search_btn", ImVec2(limit - bs, tb.y), bs, TS_ICON_SEARCH, hint)) { st.search_open = true; st.search_focus = true; }
    } else {
        float left = expanded_search ? x0 : (show_subs ? subs_end + 12_dp : x);
        float sw = std::round(std::max(std::min(expanded_search ? 420_dp : 240_dp, limit - left), 60_dp));
        if (!expanded_search && !show_subs && search[0]) sw = std::round(std::max(limit - left, 60_dp));   // results: the field takes the free space
        ImVec2 sa(limit - sw, tb.y);
        bool focused = st.search_active;   // as of last frame: the frame is drawn before the field
        float fa = animation::anim(ImGui::GetID("search_focus"), focused ? 1.f : 0.f, 16.f);
        Box search_box(sa, sa + ImVec2(sw, bs));
        draw::begin_rigid(dl, &search_box);   // right-to-left layout: the whole field moves, it isn't flipped
        dl->AddRectFilled(sa, sa + ImVec2(sw, bs), style::col(t.raised), 9_rd);
        dl->AddRect(sa, sa + ImVec2(sw, bs), style::col(style::mix(t.border, t.accent, fa * 0.8f)), 9_rd);
        draw::icon_at(ImVec2(sa.x + 17_dp, sa.y + bs * 0.5f), TS_ICON_SEARCH, {.color = style::mix(t.faint, t.accent_text, fa), .px = 15_dp, .dl = dl});
        ImGui::SetCursorScreenPos(ImVec2(sa.x + 28_dp, draw::text_top(sa.y + bs * 0.5f) - 7_dp));   // cap-centred
        ImGui::SetNextItemWidth(std::max(10.f, sw - (search[0] ? 58_dp : 36_dp)));
        if (st.search_focus) { ImGui::SetKeyboardFocusHere(); st.search_focus = false; }
        style::push_text_colors(t.text, t.faint);
        // the placeholder is drawn here, so a right-to-left one is shaped and ordered like all text
        if (!search[0]) {
            ImVec2 tp = ImGui::GetCursorScreenPos() + ImGui::GetStyle().FramePadding;
            tp.y = std::floor(tp.y);   // where ImGui puts a hint
            draw::text(tp, i18n::builtin("ui.search_placeholder"), {.color = t.faint, .dl = dl});
        }
        if (ImGui::InputText("##search", search, sizeof search)) shell::set_search(search);
        ImGui::PopStyleColor(2);
        bool active = ImGui::IsItemActive();
        // recent searches under the empty field
        Var<std::vector<std::string>> recent = settings::get<std::vector<std::string>>("search.recent");
        bool has_recent = recent.valid() && !recent.value().empty();
        if (ImGui::IsItemActivated() && !search[0] && has_recent) ui::open_popover("##recent");
        if (search[0] && ui::popover_open("##recent")) ui::close_popover("##recent");
        st.search_active = active;
        if (active && ImGui::IsKeyPressed(ImGuiKey_Escape)) { search[0] = 0; shell::set_search(""); }
        // keyboard: arrows pick a result, Enter opens its page
        if (search[0] && (active || !ImGui::GetIO().WantTextInput)) {
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) st.search_sel = std::min(st.search_sel + 1, std::max(0, search_count - 1));
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) st.search_sel = std::max(st.search_sel - 1, 0);
            if ((ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && st.search_sel < (int)st.search_items.size()) {   // (reveal remembers the query)
                shell_ui::reveal(st.search_items[(size_t)st.search_sel]);
                search[0] = 0;
                ui::release_focus();
            }
        }
        if (!active && !ImGui::IsItemActivated() && !search[0]) st.search_open = false;
        if (!search[0] && !focused) {   // shortcut hint, when it fits beside the placeholder
            // macOS: the command symbol (a Lucide icon; Inter's subset has no U+2318) then F, as the
            // system writes shortcuts. Elsewhere: "Ctrl F"
            const draw::TextOpts key_opts{.color = t.muted, .px = style::text_size() - 3_dp, .dl = dl};
            char k[32];
            if (topbar_mac()) snprintf(k, sizeof k, "F");
            else snprintf(k, sizeof k, "%s F", topbar_mod());
            const float icon_w = topbar_mac() ? 11_dp + 2_dp : 0.f;
            float kw = icon_w + draw::text_size(k, key_opts).x;
            ImVec2 ka(sa.x + sw - kw - 18_dp, sa.y + 8_dp), kb(sa.x + sw - 7_dp, sa.y + bs - 8_dp);
            if (ka.x > sa.x + 36_dp + draw::text_size(i18n::builtin("ui.search_placeholder"), body).x + 8_dp) {
                dl->AddRectFilled(ka, kb, style::col(t.hover), 5_rd);
                Box kbox = Box(ka, kb);
                Box inner = Box::at(ImVec2(std::round(kbox.center().x - kw * 0.5f), ka.y), ImVec2(kw, kb.y - ka.y));
                if (topbar_mac()) draw::icon_in(inner.take_left(11_dp, 2_dp), TS_ICON_COMMAND, {.color = t.muted, .px = 11_dp, .dl = dl});
                draw::text_in(inner, k, key_opts);
            }
        }
        if (search[0]) {
            ImVec2 xb(sa.x + sw - 29_dp, sa.y + 5_dp);
            ImGui::SetCursorScreenPos(xb);
            if (ImGui::InvisibleButton("##clear", ImVec2(24_dp, 24_dp))) { search[0] = 0; shell::set_search(""); }
            bool xh = ImGui::IsItemHovered();
            if (xh) dl->AddRectFilled(xb, xb + ImVec2(24_dp, 24_dp), style::col(t.hover), 6_rd);
            draw::icon_at(xb + ImVec2(12_dp, 12_dp), TS_ICON_X, {.color = xh ? t.text : t.faint, .px = 14_dp, .dl = dl});
        }
        draw::end_rigid();
        if (ui::begin_popover("##recent", {.width = sw / 1_dp, .anchor = search_box})) {
            draw::text(ImGui::GetCursorScreenPos() + ImVec2(8_dp, 4_dp), i18n::builtin("ui.recent_searches"),
                       {.color = t.faint, .size = style::TextSize::Small});
            ImGui::Dummy(ImVec2(1.f, 22_dp));
            std::vector<std::string> list = recent.valid() ? recent.value() : std::vector<std::string>();
            for (size_t i = 0; i < list.size(); i++) {
                ImGui::PushID((int)i);
                if (ui::menu_item(list[i].c_str(), {.icon = TS_ICON_HISTORY})) {
                    snprintf(search, sizeof search, "%s", list[i].c_str());
                    shell::set_search(search);
                    st.search_open = true;
                    st.search_focus = true;
                    ui::close_popover();
                }
                ImGui::PopID();
            }
            ui::menu_separator();
            if (ui::menu_item(i18n::builtin("ui.clear_recent"), {.icon = TS_ICON_TRASH_2})) { recent.set({}); ui::close_popover(); }
            ui::end_popover();
        }
    }
    if (st.last_search != shell::search()) { st.last_search = shell::search(); st.search_sel = 0; }

    dl->AddLine(ImVec2(a.x, a.y + h - 0.5f), ImVec2(a.x + w, a.y + h - 0.5f), style::col(t.border));
    shell_ui::draw_help();
}

} // namespace ts
