// Tessera top bar: subtabs, search, theme switch.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Top bar
// ---------------------------------------------------------------------------------------------
static bool icon_button(const char* id, ImVec2 p, float s, const char* icon, const char* hint, bool enabled = true) {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(p);
    bool clicked = ImGui::InvisibleButton(id, ImVec2(s, s)) && enabled;
    bool hov = ImGui::IsItemHovered() && enabled;
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float pr = anim(ImGui::GetID("p"), ImGui::IsItemActive() && enabled ? 1.f : 0.f, 30.f);
    float en = anim(ImGui::GetID("en"), enabled ? 1.f : 0.f, 16.f);
    ImVec2 in(pr, pr);
    dl->AddRectFilled(p + in, p + ImVec2(s, s) - in, col(mix(t.raised, t.hover, hv)), 9_dp);
    icon_centered(dl, p + ImVec2(s * 0.5f, s * 0.5f), 16_dp, col(mix(t.muted, t.text, hv), 0.35f + 0.65f * en), icon);
    tip(ImGui::IsItemHovered(), id, hint);
    return clicked;
}

void draw_topbar(ImDrawList* dl, ImVec2 a, float w) {
    Context& c = ctx();
    const Theme& t = c.theme;
    const float h = 62_dp, bs = 34_dp, sh = 32_dp, pad = 3_dp;
    const float x0 = a.x + 24_dp;
    float right = a.x + w - 20_dp;
    ImVec2 tb(std::round(right - bs), std::round(a.y + (h - bs) * 0.5f));
    float limit = tb.x - 8_dp;   // everything else lives between x0 and here (undo / redo are Ctrl+Z / Ctrl+Shift+Z)

    // --- layout: try roomy first, then give things up one at a time -----------------------------
    Tab* tab = c.active_tab;
    bool has_subs = tab && (tab->subs_.size() > 1 || (tab->subs_.size() == 1 && !tab->subs_[0]->name_.empty()));
    bool searching = c.search[0] || c.search_open;
    const char* title = c.search[0] ? ui_text("ui.search_title") : (tab ? tab->label_.c_str() : "");
    float title_w = text_w(c.bold, c.fs + 3_dp, title);
    char count[48] = "";
    if (c.search[0]) snprintf(count, sizeof count, c.search_count == 1 ? ui_text("ui.result") : ui_text("ui.results"), c.search_count);
    float count_w = count[0] ? text_w(c.body, c.fs - 1_dp, count) + 10_dp : 0.f;
    auto subs_width = [&](float tab_pad) {
        float sw = pad * 2.f;
        for (auto& s : tab->subs_) sw += std::round(text_w(c.body, c.fs - 0.5_dp, s->label_.c_str()) + tab_pad);
        return sw;
    };
    float drop_w = 0.f;
    if (has_subs) for (auto& s : tab->subs_) drop_w = std::max(drop_w, text_w(c.body, c.fs - 0.5_dp, s->label_.c_str()));
    drop_w = std::round(drop_w + 44_dp);

    enum { SubsFull, SubsTight, SubsDrop } subs_mode = SubsFull;
    bool show_title = true, search_field = true;
    float field_min = 150_dp;
    float avail = limit - x0;
    float tw = title_w + 18_dp;
    if (has_subs && !c.search[0]) {
        float full = subs_width(26_dp), tight = subs_width(16_dp);
        if (tw + full + 12_dp + field_min <= avail) {}
        else if (tw + full + 8_dp + bs <= avail) search_field = false;
        else if (full + 8_dp + bs <= avail) { search_field = false; show_title = false; }
        else if (tw + tight + 8_dp + bs <= avail) { search_field = false; subs_mode = SubsTight; }
        else if (tight + 8_dp + bs <= avail) { search_field = false; show_title = false; subs_mode = SubsTight; }
        else { search_field = false; subs_mode = SubsDrop; show_title = tw + drop_w + 8_dp + bs <= avail; }
    } else {
        search_field = tw + count_w + field_min <= avail || c.search[0];
        show_title = tw + count_w + (search_field ? field_min : bs) <= avail;
    }
    // a compact search expands over the subtabs while in use
    bool expanded_search = !search_field && searching;
    bool show_subs = has_subs && !c.search[0] && !expanded_search;
    if (expanded_search) show_title = false;

    float x = x0;
    if (show_title) {
        float tw_clip = std::min(title_w, avail - (show_subs ? 0.f : bs + 8_dp));
        text_in(dl, c.bold, c.fs + 3_dp, Box(ImVec2(x, a.y), ImVec2(x + tw_clip, a.y + h)), col(t.text), title);
        x += tw_clip + 18_dp;
        if (count[0] && !expanded_search) {
            text_in(dl, c.body, c.fs - 1_dp, Box(ImVec2(x - 8_dp, a.y), ImVec2(x - 8_dp + count_w, a.y + h)), col(t.faint), count);
            x += count_w;
        }
    }

    // --- subtabs ------------------------------------------------------------------------------
    float subs_end = x;
    if (show_subs && subs_mode != SubsDrop) {
        float tab_pad = subs_mode == SubsTight ? 16_dp : 26_dp;
        std::vector<float> widths;
        for (auto& s : tab->subs_) widths.push_back(std::round(text_w(c.body, c.fs - 0.5_dp, s->label_.c_str()) + tab_pad));
        float subs_w = subs_width(tab_pad);
        ImVec2 sa(std::round(x), std::round(a.y + (h - sh) * 0.5f));
        dl->AddRectFilled(sa, sa + ImVec2(subs_w, sh), col(t.raised), 9_dp);
        float sx = sa.x + pad;
        ImDrawListSplitter split;
        split.Split(dl, 2);
        split.SetCurrentChannel(dl, 1);
        for (size_t i = 0; i < tab->subs_.size(); i++) {
            ImGui::SetCursorScreenPos(ImVec2(sx, sa.y + pad));
            ImGui::PushID((int)i);
            if (ImGui::InvisibleButton("##sub", ImVec2(widths[i], sh - pad * 2.f))) tab->active_ = (int)i;
            bool hov = ImGui::IsItemHovered();
            if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) request_scope_menu(tab, tab->subs_[i].get());
            float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
            ImGui::PopID();
            bool act = tab->active_ == (int)i;
            float at = anim(ImHashData(&tab->subs_[i], sizeof(void*)), act ? 1.f : 0.f, 16.f);
            text_in(dl, c.body, c.fs - 0.5_dp, Box(ImVec2(sx, sa.y), ImVec2(sx + widths[i], sa.y + sh)), col(mix(mix(t.muted, t.text, hv * 0.6f), t.text, at)), tab->subs_[i]->label_.c_str(), AlignCenter);
            sx += widths[i];
        }
        split.SetCurrentChannel(dl, 0);
        // offsets are relative to the control, so moving the window doesn't animate the pill;
        // switching tabs (or layouts) snaps it instead of flying in from elsewhere
        // slides between the previous and the new subtab, both measured in this frame's layout,
        // so a change of scale, language or spacing puts it straight where it belongs
        Tab*& last_tab = c.sub_slide_tab;
        int& from = c.sub_slide_from;
        int& to = c.sub_slide_to;
        float& slide = c.sub_slide;
        int cur = std::min(tab->active_, (int)tab->subs_.size() - 1);
        if (last_tab != tab) { from = to = cur; slide = 1.f; last_tab = tab; }
        if (cur != to) { from = to; to = cur; slide = reduced_motion() ? 1.f : 0.f; }
        from = std::min(from, (int)widths.size() - 1);
        ease_toward(slide, 1.f, anim_k(18.f), 0.001f);
        auto seg_x = [&](int i) { float x = pad; for (int j = 0; j < i; j++) x += widths[j]; return x; };
        to = std::min(to, (int)widths.size() - 1);
        float ind_x = seg_x(from) + (seg_x(to) - seg_x(from)) * slide;
        float ind_w = widths[from] + (widths[to] - widths[from]) * slide;
        ImVec2 pa(sa.x + ind_x, sa.y + pad), pb(pa.x + ind_w, sa.y + sh - pad);
        bool dark = raw(c.dark);
        if (!dark) dl->AddRectFilled(pa + ImVec2(0, 1_dp), pb + ImVec2(0, 1.5_dp), col(t.shadow, 0.6f), 7_dp);
        dl->AddRectFilled(pa, pb, col(dark ? t.hover : t.surface), 7_dp);
        split.Merge(dl);
        subs_end = sa.x + subs_w;
    } else if (show_subs) {
        // too narrow for the segmented control: the current subtab with a list
        ImVec2 da(std::round(x), std::round(a.y + (h - sh) * 0.5f));
        float dw = std::min(drop_w, limit - bs - 8_dp - x);
        ImGui::SetCursorScreenPos(da);
        if (ImGui::InvisibleButton("##subdrop", ImVec2(dw, sh))) popup_toggle("##subs");
        bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) request_scope_menu(tab, tab->subs_[std::min(tab->active_, (int)tab->subs_.size() - 1)].get());
        bool open = popup_is_open("##subs");
        float hv = anim(ImGui::GetID("sdh"), hov ? 1.f : 0.f, 18.f);
        field_frame(dl, da, da + ImVec2(dw, sh), hv, open ? 1.f : 0.f, 9_dp);
        int cur = std::min(tab->active_, (int)tab->subs_.size() - 1);
        text_in(dl, c.body, c.fs - 0.5_dp, Box(da + ImVec2(12_dp, 0), da + ImVec2(dw - 26_dp, sh)), col(t.text), tab->subs_[cur]->label_.c_str());
        icon_centered(dl, ImVec2(da.x + dw - 15_dp, da.y + sh * 0.5f), 13_dp, col(mix(t.muted, t.text, hv)), open ? TS_ICON_CHEVRON_UP : TS_ICON_CHEVRON_DOWN);
        float pw = std::max(dw, 180_dp);
        if (begin_popup_anim("##subs", ImVec2(da.x, da.y + sh + 6_dp), pw, 5_dp, (float)tab->subs_.size() * 30_dp - 2_dp)) {
            for (size_t i = 0; i < tab->subs_.size(); i++) {
                ImGui::PushID((int)i);
                ImVec2 ra = ImGui::GetCursorScreenPos();
                const float rw = pw - 10_dp, rh = 28_dp;
                if (ImGui::InvisibleButton("##o", ImVec2(rw, rh))) { tab->active_ = (int)i; popup_close_current(); }
                ImDrawList* pdl = ImGui::GetWindowDrawList();
                float rhv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
                bool sel = (int)i == cur;
                if (rhv > 0.f) pdl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(t.hover, rhv * 0.7f), 6_dp);
                text_in(pdl, c.body, c.fs - 0.5_dp, Box(ra + ImVec2(10_dp, 0), ra + ImVec2(rw - 28_dp, rh)), col(sel ? t.accent_text : t.text), tab->subs_[i]->label_.c_str());
                if (sel) draw_check(pdl, ImVec2(ra.x + rw - 24_dp, ra.y + 6_dp), 16_dp, 1.f, col(t.accent_text), 1.75f);
                ImGui::PopID();
            }
            end_popup_anim();
        }
        subs_end = da.x + dw;
    }

    if (icon_button("##theme", tb, bs, raw(c.dark) ? TS_ICON_MOON : TS_ICON_SUN, raw(c.dark) ? ui_text("ui.to_light") : ui_text("ui.to_dark"))) c.dark.set(!raw(c.dark));

    // --- search: a field when there's room, otherwise an icon that expands while in use --------
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) { c.search_open = true; c.search_focus = true; }
    if (!search_field && !searching) {
        char hint[64];
        snprintf(hint, sizeof hint, ui_text("ui.search_hint"), shortcut_mod());
        if (icon_button("##search_btn", ImVec2(limit - bs, tb.y), bs, TS_ICON_SEARCH, hint)) { c.search_open = true; c.search_focus = true; }
    } else {
        float left = expanded_search ? x0 : (show_subs ? subs_end + 12_dp : x);
        float sw = std::round(std::max(std::min(expanded_search ? 420_dp : 240_dp, limit - left), 60_dp));
        if (!expanded_search && !show_subs && c.search[0]) sw = std::round(std::max(limit - left, 60_dp));   // results: the field takes the free space
        ImVec2 sa(limit - sw, tb.y);
        ImGuiID sid = ImGui::GetID("##search");
        bool focused = ImGui::GetActiveID() == sid;
        float fa = anim(ImGui::GetID("search_focus"), focused ? 1.f : 0.f, 16.f);
        dl->AddRectFilled(sa, sa + ImVec2(sw, bs), col(t.raised), 9_dp);
        dl->AddRect(sa, sa + ImVec2(sw, bs), col(mix(t.border, t.accent, fa * 0.8f)), 9_dp);
        icon_centered(dl, ImVec2(sa.x + 17_dp, sa.y + bs * 0.5f), 15_dp, col(mix(t.faint, t.accent_text, fa)), TS_ICON_SEARCH);
        ImGui::SetCursorScreenPos(ImVec2(sa.x + 28_dp, text_top_for(c.body, c.fs, sa.y + bs * 0.5f) - 7_dp));   // cap-centred
        ImGui::SetNextItemWidth(std::max(10.f, sw - (c.search[0] ? 58_dp : 36_dp)));
        if (c.search_focus) { ImGui::SetKeyboardFocusHere(); c.search_focus = false; }
        push_text_colors(t.text, t.faint);
        ImGui::InputTextWithHint("##search", ui_text("ui.search_placeholder"), c.search, sizeof c.search);
        ImGui::PopStyleColor(2);
        bool active = ImGui::IsItemActive();
        if (active && ImGui::IsKeyPressed(ImGuiKey_Escape)) c.search[0] = 0;
        // keyboard: arrows pick a result, Enter opens its page
        if (c.search[0] && (active || !ImGui::GetIO().WantTextInput)) {
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) c.search_sel = std::min(c.search_sel + 1, std::max(0, c.search_count - 1));
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) c.search_sel = std::max(c.search_sel - 1, 0);
            if ((ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && c.search_sel < (int)c.search_items.size()) {
                jump_to(c.search_items[c.search_sel]);
                ImGui::ClearActiveID();
            }
        }
        if (!active && !ImGui::IsItemActivated() && !c.search[0]) c.search_open = false;
        if (!c.search[0] && !focused) {   // shortcut hint, when it fits beside the placeholder
            // macOS: the command symbol (a Lucide icon; Inter's subset has no U+2318) then F, as the
            // system writes shortcuts. Elsewhere: "Ctrl F"
            const float kfs = c.fs - 3_dp;
            char k[32];
            if (mac_keys()) snprintf(k, sizeof k, "F");
            else snprintf(k, sizeof k, "%s F", shortcut_mod());
            const float icon_w = mac_keys() ? 11_dp + 2_dp : 0.f;
            float kw = icon_w + text_w(c.body, kfs, k);
            ImVec2 ka(sa.x + sw - kw - 18_dp, sa.y + 8_dp), kb(sa.x + sw - 7_dp, sa.y + bs - 8_dp);
            if (ka.x > sa.x + 36_dp + text_w(c.body, c.fs, ui_text("ui.search_placeholder")) + 8_dp) {
                dl->AddRectFilled(ka, kb, col(t.hover), 5_dp);
                Box kbox = Box(ka, kb);
                Box inner = Box::at(ImVec2(std::round(kbox.center().x - kw * 0.5f), ka.y), ImVec2(kw, kb.y - ka.y));
                if (mac_keys()) icon_in(dl, inner.take_left(11_dp, 2_dp), 11_dp, col(t.muted), TS_ICON_COMMAND);
                text_in(dl, c.body, kfs, inner, col(t.muted), k);
            }
        }
        if (c.search[0]) {
            ImVec2 xb(sa.x + sw - 29_dp, sa.y + 5_dp);
            ImGui::SetCursorScreenPos(xb);
            if (ImGui::InvisibleButton("##clear", ImVec2(24_dp, 24_dp))) c.search[0] = 0;
            bool xh = ImGui::IsItemHovered();
            if (xh) dl->AddRectFilled(xb, xb + ImVec2(24_dp, 24_dp), col(t.hover), 6_dp);
            icon_centered(dl, xb + ImVec2(12_dp, 12_dp), 14_dp, col(xh ? t.text : t.faint), TS_ICON_X);
        }
    }
    if (c.last_search != c.search) { c.last_search = c.search; c.search_sel = 0; }

    dl->AddLine(ImVec2(a.x, a.y + h - 0.5f), ImVec2(a.x + w, a.y + h - 0.5f), col(t.border));
}

} // namespace ts
