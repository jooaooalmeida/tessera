// The shell's page content: group cards in masonry columns, search results.
#include "shell_ui.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

namespace ts {
using namespace style::literals;
namespace shell_ui {

// ---------------------------------------------------------------------------------------------
// Content: groups in two masonry columns (one when narrow)
// ---------------------------------------------------------------------------------------------
struct CardSpec {
    shell::Group* group = nullptr;   // null for search cards
    std::string title, crumb;        // search cards: tab label, subtab label
    const char* icon = nullptr;
    std::vector<shell::RowView> items;
    float* height;
    int column;
    shell::Tab* jump_tab = nullptr;  // search results: click the title to jump
    int jump_sub = 0;
};

void remember_search(const char* query) {
    std::string q = query ? query : "";
    while (!q.empty() && q.back() == ' ') q.pop_back();
    while (!q.empty() && q.front() == ' ') q.erase(q.begin());
    Var<std::vector<std::string>> recent = settings::get<std::vector<std::string>>("search.recent");
    if (q.empty() || !recent.valid()) return;
    std::vector<std::string> list = recent.value();
    list.erase(std::remove(list.begin(), list.end(), q), list.end());
    list.insert(list.begin(), q);
    if (list.size() > 6) list.resize(6);
    recent.set(list);
}

void reveal(shell::RowView row) {
    remember_search(shell::search());
    shell::Subtab& sub = row.group().subtab();
    shell::Tab& tab = sub.tab();
    std::vector<shell::Subtab*> subs = tab.subtabs();
    for (size_t i = 0; i < subs.size(); i++) if (subs[i] == &sub) tab.set_current((int)i);
    shell::open(tab);
    State& s = state();
    s.search_open = false;
    s.flash = row;
    s.flash_t = 1.6f;
    s.flash_scroll = true;
}

static void header_switch(ImDrawList* dl, Var<bool> v, ImVec2 p) {
    const style::Colors& t = style::colors();
    bool on_now = v.value();
    const float w = 30_dp, h = 18_dp;
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(v.setting());
    if (ImGui::InvisibleButton("##hsw", ImVec2(w, h))) { on_now = !on_now; v.set(on_now); }
    bool hov = ImGui::IsItemHovered();
    float on = animation::anim(ImGui::GetID("on"), on_now ? 1.f : 0.f, 16.f);
    float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    ui::tooltip(hov, v.setting(), on_now ? i18n::builtin("ui.group_turn_off") : i18n::builtin("ui.group_turn_on"));
    ImGui::PopID();
    ImVec4 off = style::dark() ? style::mix(t.hover, t.faint, hv * 0.35f) : style::mix(ImVec4(0.82f, 0.84f, 0.87f, 1.f), ImVec4(0.74f, 0.76f, 0.80f, 1.f), hv);
    draw::fill(Box(p, p + ImVec2(w, h)), style::mix(off, t.accent, on), h * 0.5f, 1.f, dl);
    float kr = h * 0.5f - 3_dp;
    ImVec2 kc(p.x + 3_dp + kr + (w - 6_dp - kr * 2.f) * on, p.y + h * 0.5f);
    dl->AddCircleFilled(kc + ImVec2(0, 1_dp), kr, style::col(ImVec4(0, 0, 0, 0.22f)));
    dl->AddCircleFilled(kc, kr, style::col(ImVec4(1, 1, 1, 1)));
}

static float draw_group(ImDrawList* dl, const CardSpec& card, ImVec2 pos, float w) {
    State& st = state();
    const style::Colors& t = style::colors();
    const char* search = shell::search();
    const float pad = 14_dp;
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    float prev_h = std::max(*card.height, 40_dp);
    bool card_hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(pos, pos + ImVec2(w, prev_h));
    shell::Group* g = card.group;
    Var<bool> hdr = g ? g->header() : Var<bool>();
    bool group_on = !hdr.valid() || hdr.value();

    float y = pos.y + pad - 1_dp;
    bool has_title = !card.title.empty();
    if (has_title) {
        const float th = std::round(style::text_size() + 4_dp);
        Box row = Box::at(ImVec2(pos.x + pad, y), ImVec2(w - pad * 2.f, th));
        const draw::TextOpts bold{.size = style::TextSize::Control, .weight = style::Weight::Bold, .dl = dl};
        const draw::TextOpts body{.size = style::TextSize::Control, .dl = dl};
        if (card.jump_tab) {   // search result: breadcrumb "icon Tab > Subtab", click to open the page
            float tw = draw::text_size(card.title.c_str(), bold).x;
            float cw = card.crumb.empty() ? 0.f : draw::text_size(card.crumb.c_str(), body).x + 22_dp;
            ImGui::SetCursorScreenPos(row.min);
            ImGui::PushID(card.title.c_str());
            ImGui::PushID(card.crumb.c_str());
            if (ImGui::InvisibleButton("##jump", ImVec2(std::min(row.w(), 22_dp + tw + cw + 20_dp), th))) {
                card.jump_tab->set_current(card.jump_sub);
                shell::open(*card.jump_tab);
            }
            bool hov = ImGui::IsItemHovered();
            float ha = animation::anim(ImGui::GetID("ha"), hov ? 1.f : 0.f, 18.f);
            ui::tooltip(hov, card.jump_tab, i18n::builtin("ui.open_page"));
            ImGui::PopID();
            ImGui::PopID();
            Box r = row;
            draw::icon_in(r.take_left(16_dp, 6_dp), card.icon && *card.icon ? card.icon : TS_ICON_CIRCLE, {.color = style::mix(t.muted, t.accent_text, ha), .px = 14_dp, .dl = dl});
            draw::TextOpts title = bold;
            title.color = style::mix(t.text, t.accent_text, ha);
            draw::text_in(r.take_left(tw, 4_dp), card.title.c_str(), title);
            if (!card.crumb.empty()) {
                draw::icon_in(r.take_left(14_dp, 4_dp), TS_ICON_CHEVRON_RIGHT, {.color = t.faint, .px = 12_dp, .dl = dl});
                draw::TextOpts crumb = body;
                crumb.color = style::mix(t.muted, t.text, ha);
                draw::text_in(r.take_left(cw - 22_dp, 6_dp), card.crumb.c_str(), crumb);
            }
            draw::icon_in(r.take_left(14_dp), TS_ICON_ARROW_UP_RIGHT, {.color = style::mix(t.faint, t.accent_text, ha), .alpha = ha, .px = 12_dp, .dl = dl});
        } else {
            Box r = row;
            // header controls on the right: switch, then the "..." menu (fades in on hover)
            if (hdr.valid()) {
                header_switch(dl, hdr, ImVec2(r.max.x - 30_dp, std::round(r.center().y - 9_dp)));
                r.take_right(30_dp, 8_dp);
            }
            ImGui::PushID(g);
            if (g->actions()) {   // the card's reset / copy / paste menu, when it was made with one
                Box mb = r.take_right(22_dp, 6_dp).right(22_dp, 22_dp);
                ImGui::SetCursorScreenPos(mb.min);
                bool menu_open = ui::popover_open("##gmenu");
                if (ImGui::InvisibleButton("##gm", mb.size())) ui::toggle_popover("##gmenu");
                bool mhov = ImGui::IsItemHovered();
                ui::tooltip(mhov, g, i18n::builtin("ui.group_menu"));
                // right-click anywhere on the header opens it too, at the mouse
                if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(pos.x, pos.y), ImVec2(pos.x + w, row.max.y + 4_dp)))
                    ui::open_context_menu("##gmenu");
                float vis = animation::anim(ImGui::GetID("gmv"), (card_hov || menu_open) ? 1.f : 0.f, 16.f);
                float mh = animation::anim(ImGui::GetID("gmh"), (mhov || menu_open) ? 1.f : 0.f, 18.f);
                if (mh > 0.01f) dl->AddRectFilled(mb.min, mb.max, style::col(t.hover, mh * 0.8f * vis), 6_rd);
                if (vis > 0.01f) draw::icon_in(mb, TS_ICON_ELLIPSIS, {.color = style::mix(t.faint, t.text, mh), .alpha = vis, .px = 15_dp, .dl = dl});
                group_menu(*g);
            }
            ImGui::PopID();
            draw::TextOpts title = bold;
            title.color = style::mix(t.faint, t.text, group_on ? 1.f : 0.6f);
            draw::text_in(r, card.title.c_str(), title);
        }
        y += th + 8_dp;
    }
    const float inner = w - pad * 2.f;
    const float view_top = ImGui::GetWindowPos().y - 200_dp, view_bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() + 200_dp;
    if (!group_on) ImGui::BeginDisabled();
    ImGui::PushClipRect(ImVec2(pos.x + 1_dp, pos.y), ImVec2(pos.x + w - 1_dp, FLT_MAX), true);   // rows stay inside the card
    for (const shell::RowView& it : card.items) {
        // rows shown and hidden by visible_if grow / shrink and fade instead of popping; the rows
        // below (and the card's height) follow, since y advances by the revealed height
        bool shown = it.visible();
        ImGuiID reveal_id = it.id() ^ 0x7E7Eu;
        float reveal = animation::reduced() ? animation::snap(reveal_id, shown ? 1.f : 0.f) : animation::anim(reveal_id, shown ? 1.f : 0.f, 16.f);
        if (reveal <= 0.f) continue;
        ImVec2 ip(pos.x + pad, y);
        ImGui::SetCursorScreenPos(ip);
        float h = it.height(inner);
        if (reveal < 1.f) {
            float e = reveal;   // anim() already eases out; easing again made rows jump in
            ImGui::PushClipRect(ImVec2(pos.x, ip.y - 3_dp), ImVec2(pos.x + w, ip.y + (h + 3_dp) * e), true);
            style::push_fade(e);
            if (!shown) ImGui::BeginDisabled();   // a row on its way out can't be clicked
            it.draw(inner);
            if (!shown) ImGui::EndDisabled();
            style::pop_fade();
            ImGui::PopClipRect();
            y += (h + 6_dp) * e;
            continue;
        }
        // search: the keyboard-selected result gets a ring; a jumped-to setting pulses
        bool selected = search[0] && st.search_sel >= 0 && st.search_sel < (int)st.search_items.size() && st.search_items[(size_t)st.search_sel] == it;
        // well out of view: only its space (a search lists thousands of rows in one card)
        if ((ip.y > view_bottom || ip.y + h < view_top) && !selected && !st.nav_scroll && !(it == st.flash && st.flash_scroll)) {
            y += h + 6_dp;
            continue;
        }
        float sel = animation::anim(it.id() ^ 0x5E1u, selected ? 1.f : 0.f, 20.f);
        if (sel > 0.01f) {
            dl->AddRectFilled(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), style::col(t.accent, 0.07f * sel), 8_rd);
            draw::stroke(Box(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp)), t.accent, 8_rd, 1.5_dp, 0.7f * sel, dl);
        }
        if (it == st.flash && st.flash_t > 0.f) {
            if (st.flash_scroll) { ImGui::SetScrollHereY(0.35f); st.flash_scroll = false; }
            float k = std::clamp(st.flash_t / 1.6f, 0.f, 1.f);
            float pulse = 0.5f + 0.5f * std::cos((1.f - k) * 3.14159265358979323846f * 4.f);
            dl->AddRectFilled(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), style::col(t.accent, 0.16f * k * pulse + 0.04f * k), 8_rd);
        }
        it.draw(inner);
        // the keyboard / gamepad focus ring
        float nav = animation::anim(it.id() ^ 0xF0C5u, st.nav_visible && it == st.nav_row ? 1.f : 0.f, 22.f);
        if (nav > 0.01f) {
            Box ring(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp));
            draw::stroke(ring, t.focus, 8_rd, 2_dp, nav, dl);
        }
        if (st.nav_scroll && it == st.nav_row) {   // into view when it's (partly) outside
            float top = ImGui::GetWindowPos().y, bottom = top + ImGui::GetWindowHeight();
            if (ip.y < top + 8_dp || ip.y + h > bottom - 8_dp) { ImGui::SetCursorScreenPos(ip); ImGui::SetScrollHereY(0.4f); }
            st.nav_scroll = false;
        }
        y += h + 6_dp;
    }
    ImGui::PopClipRect();
    if (!group_on) ImGui::EndDisabled();
    y += pad - 6_dp;
    float h = std::round(y - pos.y);
    split.SetCurrentChannel(dl, 0);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), style::col(t.surface), 10_rd);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), style::col(t.border), 10_rd);
    split.Merge(dl);
    return h;
}

static void draw_groups(std::vector<CardSpec>& cards, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = 14_dp;
    bool one_column = w < 520_dp;
    float colw = one_column ? w : std::floor((w - gap) * 0.5f);
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float colh[2] = {0.f, 0.f};
    // cards scrolled well out of view keep last frame's height and aren't drawn (a search over a
    // big app lists thousands of rows); not while a row is being scrolled to
    State& st = state();
    const float view_top = ImGui::GetWindowPos().y - 200_dp, view_bottom = ImGui::GetWindowPos().y + ImGui::GetWindowHeight() + 200_dp;
    const bool may_skip = !st.nav_scroll && !st.flash_scroll;
    auto draw_or_skip = [&](const CardSpec& card, ImVec2 p, float cw) {
        float known = *card.height;
        if (may_skip && known > 0.f && (p.y > view_bottom || p.y + known < view_top)) return known;
        return draw_group(dl, card, p, cw);
    };
    for (auto& card : cards) {
        if (card.column == 2 || one_column) {   // full width: under everything so far
            float y = std::max(colh[0], colh[1]);
            float h = draw_or_skip(card, ImVec2(origin.x, origin.y + y), w);
            *card.height = h;
            colh[0] = colh[1] = y + h + gap;
            continue;
        }
        int ci = card.column;
        if (ci < 0 || ci > 1) ci = colh[1] < colh[0] - 1.f ? 1 : 0;
        ImVec2 p(origin.x + ci * (colw + gap), origin.y + colh[ci]);
        float h = draw_or_skip(card, p, colw);
        *card.height = h;
        colh[ci] += h + gap;
    }
    float total = std::max(colh[0], colh[1]);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(w, std::max(1.f, total - gap)));
}

// The keyboard and the gamepad on the open page: a focus ring between rows, Left / Right and
// Enter / A on the focused one, tabs and subtabs from the shoulders.
static void navigate(const std::vector<CardSpec>& cards) {
    State& st = state();
    ImGuiIO& io = ImGui::GetIO();
    if (!shell::options().navigation) return;
    if (io.MouseDelta.x != 0.f || io.MouseDelta.y != 0.f || ImGui::IsMouseClicked(ImGuiMouseButton_Left)) st.nav_visible = false;
    if (io.WantTextInput || ui::any_popup_open() || input::wants_keyboard()) return;
    auto pressed = [](ImGuiKey k, bool repeat = true) { return ImGui::IsKeyPressed(k, repeat); };
    std::vector<shell::RowView> rows;
    for (const CardSpec& card : cards)
        for (const shell::RowView& it : card.items) if (it.focusable()) rows.push_back(it);
    int n = (int)rows.size(), cur = -1;
    for (int i = 0; i < n; i++) if (rows[(size_t)i] == st.nav_row) cur = i;

    // tabs and subtabs
    int tab_dir = 0, sub_dir = 0;
    if (pressed(ImGuiKey_Tab) && io.KeyCtrl) tab_dir = io.KeyShift ? -1 : 1;
    if (pressed(ImGuiKey_GamepadL1, false)) tab_dir = -1;
    if (pressed(ImGuiKey_GamepadR1, false)) tab_dir = 1;
    if (pressed(ImGuiKey_GamepadL2, false)) sub_dir = -1;
    if (pressed(ImGuiKey_GamepadR2, false)) sub_dir = 1;
    if (tab_dir) {
        std::vector<shell::Tab*> tabs = shell::tabs();
        shell::Tab* now = shell::current_tab();
        int at = 0;
        for (int i = 0; i < (int)tabs.size(); i++) if (tabs[(size_t)i] == now) at = i;
        if (!tabs.empty()) shell::open(*tabs[(size_t)((at + tab_dir + (int)tabs.size()) % (int)tabs.size())]);
        st.nav_row = shell::RowView();
        return;
    }
    if (sub_dir) {
        if (shell::Tab* tab = shell::current_tab()) {
            int ns = (int)tab->subtabs().size();
            if (ns > 1) tab->set_current((tab->current() + sub_dir + ns) % ns);
        }
        st.nav_row = shell::RowView();
        return;
    }
    // B steps back: hide the ring first, then close the menu
    if (pressed(ImGuiKey_GamepadFaceRight, false)) {
        if (st.nav_visible) st.nav_visible = false;
        else shell::set_open(false);
        return;
    }
    if (n == 0) return;
    int move = 0;
    if (pressed(ImGuiKey_DownArrow) || pressed(ImGuiKey_GamepadDpadDown) || pressed(ImGuiKey_GamepadLStickDown) || (pressed(ImGuiKey_Tab) && !io.KeyShift && !io.KeyCtrl)) move = 1;
    if (pressed(ImGuiKey_UpArrow) || pressed(ImGuiKey_GamepadDpadUp) || pressed(ImGuiKey_GamepadLStickUp) || (pressed(ImGuiKey_Tab) && io.KeyShift && !io.KeyCtrl)) move = -1;
    int dir = 0;
    if (pressed(ImGuiKey_RightArrow) || pressed(ImGuiKey_GamepadDpadRight) || pressed(ImGuiKey_GamepadLStickRight)) dir = 1;
    if (pressed(ImGuiKey_LeftArrow) || pressed(ImGuiKey_GamepadDpadLeft) || pressed(ImGuiKey_GamepadLStickLeft)) dir = -1;
    bool press = pressed(ImGuiKey_Enter, false) || pressed(ImGuiKey_KeypadEnter, false) || pressed(ImGuiKey_Space, false) || pressed(ImGuiKey_GamepadFaceDown, false);
    if (!move && !dir && !press) return;
    // the first key only shows where the focus is (the row it was on, or the first)
    if (!st.nav_visible || cur < 0) {
        st.nav_row = rows[(size_t)(cur >= 0 ? cur : move < 0 ? n - 1 : 0)];
        st.nav_visible = true;
        st.nav_scroll = true;
        return;
    }
    if (move) {
        cur = std::min(std::max(cur + move, 0), n - 1);
        st.nav_row = rows[(size_t)cur];
        st.nav_scroll = true;
        return;
    }
    bool big = io.KeyShift || ImGui::IsKeyDown(ImGuiKey_GamepadL1) || ImGui::IsKeyDown(ImGuiKey_GamepadR1);
    if (dir) st.nav_row.step(dir, big);
    if (press) st.nav_row.press();
}

} // namespace shell_ui

// Drawn by the menu window: the open page's cards, or the search results, w pixels wide.
void draw_content(float w) {
    using namespace shell_ui;
    State& st = state();
    if (st.flash_t > 0.f) { st.flash_t = std::max(0.f, st.flash_t - animation::dt()); animation::moving(); }   // the revealed row's pulse
    std::vector<CardSpec> cards;
    st.search_items.clear();
    const char* search = shell::search();
    if (search[0]) {
        std::string key = std::string(search) + '\x1f' + i18n::builtin("ui.no_results");
        if (key != st.search_key) { st.search_key = std::move(key); st.search_hits.clear(); }
        std::vector<shell::Tab*> all = shell::tabs();
        if (shell::Tab* st_tab = shell::settings_tab(); st_tab && shell::options().settings) all.push_back(st_tab);   // the Settings screen is searchable too
        for (shell::Tab* tab : all) {
            std::vector<shell::Subtab*> subs = tab->subtabs();
            for (size_t si = 0; si < subs.size(); si++) {
                shell::Subtab& sub = *subs[si];
                CardSpec card;
                card.title = tab->label();
                card.crumb = sub.label();
                card.icon = tab->icon().c_str();
                for (shell::Group* g : sub.groups())
                    for (const shell::RowView& it : g->hidden() ? std::vector<shell::RowView>() : g->rows()) {
                        if (!it.has_value()) continue;   // display-only rows
                        if (!it.visible()) continue;
                        auto hit = st.search_hits.try_emplace(it.id(), false);
                        if (hit.second) hit.first->second = it.matches(search);   // a row not seen with this search yet
                        if (hit.first->second) card.items.push_back(it);
                    }
                if (card.items.empty()) continue;
                card.height = &st.search_heights[card.title + "/" + card.crumb];
                card.column = -1;
                card.jump_tab = tab;
                card.jump_sub = (int)si;
                cards.push_back(std::move(card));
            }
        }
        for (auto& card : cards) for (const shell::RowView& it : card.items) st.search_items.push_back(it);
        int count = (int)st.search_items.size();
        if (st.search_sel >= count) st.search_sel = std::max(0, count - 1);
        if (cards.empty()) {
            const style::Colors& t = style::colors();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 p = ImGui::GetCursorScreenPos();
            char msg[160];
            snprintf(msg, sizeof msg, i18n::builtin("ui.no_results"), search);
            dl->AddCircleFilled(ImVec2(p.x + w * 0.5f, p.y + 112_dp), 28_dp, style::col(t.raised));
            draw::icon_at(ImVec2(p.x + w * 0.5f, p.y + 112_dp), TS_ICON_SEARCH_X, {.color = t.faint, .px = 24_dp, .dl = dl});
            draw::text_in(Box::at(ImVec2(p.x, p.y + 152_dp), ImVec2(w, 18_dp)), msg, {.color = t.text, .weight = style::Weight::Bold, .align = draw::Align::Center, .dl = dl});
            draw::text_in(Box::at(ImVec2(p.x, p.y + 174_dp), ImVec2(w, 16_dp)), i18n::builtin("ui.no_results_hint"), {.color = t.muted, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});
            ImGui::Dummy(ImVec2(w, 210_dp));
            return;
        }
    } else if (shell::Tab* tab = shell::current_tab()) {
        std::vector<shell::Subtab*> subs = tab->subtabs();
        if (!subs.empty()) {
            tab->set_current(tab->current());
            for (shell::Group* g : subs[(size_t)tab->current()]->groups()) {
                if (g->hidden()) continue;   // (an overlay's options: in its right-click menu)
                CardSpec card;
                card.group = g;
                card.title = g->label();
                card.items = g->rows();
                card.height = &st.heights[g];
                card.column = g->column();
                cards.push_back(std::move(card));
            }
        }
    }
    if (!search[0]) navigate(cards);
    draw_groups(cards, w);
}

} // namespace ts
