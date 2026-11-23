// Tessera page content: group cards in masonry columns, search results.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Content: groups in two masonry columns (one when narrow)
// ---------------------------------------------------------------------------------------------
struct CardSpec {
    Group* group = nullptr;     // null for search cards
    std::string title, crumb;   // search cards: tab label, subtab label
    const char* icon = nullptr;
    std::vector<Item*> items;
    float* height;
    int column;
    Tab* jump_tab = nullptr;    // search results: click the title to jump
    int jump_sub = 0;
};

void jump_to(Item* it) {
    Context& c = ctx();
    Group* g = it->group;
    Tab* tab = g->parent_->parent_;
    for (size_t i = 0; i < tab->subs_.size(); i++) if (tab->subs_[i].get() == g->parent_) tab->active_ = (int)i;
    c.active_tab = tab;
    c.search[0] = 0;
    c.search_open = false;
    c.flash_item = it;
    c.flash_t = 1.6f;
    c.flash_scroll = true;
}

static void header_switch(ImDrawList* dl, Setting* s, ImVec2 p) {
    Context& c = ctx();
    const Theme& t = c.theme;
    bool& v = *(bool*)s->ptr();
    const float w = 30_dp, h = 18_dp;
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(s);
    if (ImGui::InvisibleButton("##hsw", ImVec2(w, h))) { v = !v; fire_changed(s); }
    bool hov = ImGui::IsItemHovered();
    float on = anim(ImGui::GetID("on"), v ? 1.f : 0.f, 16.f);
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    tip(hov, s, v ? ui_text("ui.group_turn_off") : ui_text("ui.group_turn_on"));
    ImGui::PopID();
    ImVec4 off = raw(c.dark) ? mix(t.hover, t.faint, hv * 0.35f) : mix(ImVec4(0.82f, 0.84f, 0.87f, 1.f), ImVec4(0.74f, 0.76f, 0.80f, 1.f), hv);
    dl->AddRectFilled(p, p + ImVec2(w, h), col(mix(off, t.accent, on)), h * 0.5f);
    float kr = h * 0.5f - 3_dp;
    ImVec2 kc(p.x + 3_dp + kr + (w - 6_dp - kr * 2.f) * on, p.y + h * 0.5f);
    dl->AddCircleFilled(kc + ImVec2(0, 1_dp), kr, col(ImVec4(0, 0, 0, 0.22f)));
    dl->AddCircleFilled(kc, kr, col(ImVec4(1, 1, 1, 1)));
}

static float draw_group(ImDrawList* dl, const CardSpec& card, ImVec2 pos, float w) {
    Context& c = ctx();
    const Theme& t = c.theme;
    const float pad = 14_dp;
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    float prev_h = std::max(*card.height, 40_dp);
    bool card_hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(pos, pos + ImVec2(w, prev_h));
    Group* g = card.group;
    bool group_on = !g || !g->header_ || *(bool*)g->header_->ptr();

    float y = pos.y + pad - 1_dp;
    bool has_title = !card.title.empty();
    if (has_title) {
        const float th = std::round(c.fs + 4_dp);
        Box row = Box::at(ImVec2(pos.x + pad, y), ImVec2(w - pad * 2.f, th));
        float title_fs = c.fs - 0.5_dp;
        if (card.jump_tab) {   // search result: breadcrumb "icon Tab > Subtab", click to open the page
            float tw = text_w(c.bold, title_fs, card.title.c_str());
            float cw = card.crumb.empty() ? 0.f : text_w(c.body, title_fs, card.crumb.c_str()) + 22_dp;
            ImGui::SetCursorScreenPos(row.min);
            ImGui::PushID(card.title.c_str());
            ImGui::PushID(card.crumb.c_str());
            if (ImGui::InvisibleButton("##jump", ImVec2(std::min(row.w(), 22_dp + tw + cw + 20_dp), th))) {
                c.active_tab = card.jump_tab;
                card.jump_tab->active_ = card.jump_sub;
                c.search[0] = 0;
            }
            bool hov = ImGui::IsItemHovered();
            float ha = anim(ImGui::GetID("ha"), hov ? 1.f : 0.f, 18.f);
            tip(hov, card.jump_tab, ui_text("ui.open_page"));
            ImGui::PopID();
            ImGui::PopID();
            Box r = row;
            icon_in(dl, r.take_left(16_dp, 6_dp), 14_dp, col(mix(t.muted, t.accent_text, ha)), card.icon && *card.icon ? card.icon : TS_ICON_CIRCLE);
            text_in(dl, c.bold, title_fs, r.take_left(tw, 4_dp), col(mix(t.text, t.accent_text, ha)), card.title.c_str());
            if (!card.crumb.empty()) {
                icon_in(dl, r.take_left(14_dp, 4_dp), 12_dp, col(t.faint), TS_ICON_CHEVRON_RIGHT);
                text_in(dl, c.body, title_fs, r.take_left(cw - 22_dp, 6_dp), col(mix(t.muted, t.text, ha)), card.crumb.c_str());
            }
            icon_in(dl, r.take_left(14_dp), 12_dp, col(mix(t.faint, t.accent_text, ha), ha), TS_ICON_ARROW_UP_RIGHT);
        } else {
            Box r = row;
            // header controls on the right: switch, then the "..." menu (fades in on hover)
            if (g && g->header_) {
                header_switch(dl, g->header_, ImVec2(r.max.x - 30_dp, std::round(r.center().y - 9_dp)));
                r.take_right(30_dp, 8_dp);
            }
            ImGui::PushID(g);
            Box mb = r.take_right(22_dp, 6_dp).right(22_dp, 22_dp);
            ImGui::SetCursorScreenPos(mb.min);
            bool menu_open = popup_is_open("##gmenu");
            ImVec2& menu_at = c.group_menu_at;
            if (ImGui::InvisibleButton("##gm", mb.size())) { popup_toggle("##gmenu"); menu_at = ImVec2(mb.max.x - 224_dp, mb.max.y + 6_dp); }
            bool mhov = ImGui::IsItemHovered();
            tip(mhov, g, ui_text("ui.group_menu"));
            // right-click anywhere on the header opens it too
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(pos.x, pos.y), ImVec2(pos.x + w, row.max.y + 4_dp))) {
                popup_open("##gmenu", false);
                menu_at = ImGui::GetIO().MousePos + ImVec2(2_dp, 2_dp);
                c.right_consumed_frame = ImGui::GetFrameCount();
            }
            float vis = anim(ImGui::GetID("gmv"), (card_hov || menu_open) ? 1.f : 0.f, 16.f);
            float mh = anim(ImGui::GetID("gmh"), (mhov || menu_open) ? 1.f : 0.f, 18.f);
            if (mh > 0.01f) dl->AddRectFilled(mb.min, mb.max, col(t.hover, mh * 0.8f * vis), 6_dp);
            if (vis > 0.01f) icon_in(dl, mb, 15_dp, col(mix(t.faint, t.text, mh), vis), TS_ICON_ELLIPSIS);
            group_menu(g, menu_at);
            ImGui::PopID();
            text_in(dl, c.bold, title_fs, r, col(mix(t.faint, t.text, group_on ? 1.f : 0.6f)), card.title.c_str());
        }
        y += th + 8_dp;
    }
    const float inner = w - pad * 2.f;
    if (!group_on) ImGui::BeginDisabled();
    for (Item* it : card.items) {
        // rows shown and hidden by visible_if grow / shrink and fade instead of popping; the rows
        // below (and the card's height) follow, since y advances by the revealed height
        bool shown = item_visible(*it);
        ImGuiID reveal_id = it->uid ^ 0x7E7Eu;
        float reveal = reduced_motion() ? (c.anims[reveal_id] = shown ? 1.f : 0.f) : anim(reveal_id, shown ? 1.f : 0.f, 16.f);
        if (reveal <= 0.f) continue;
        ImVec2 ip(pos.x + pad, y);
        ImGui::SetCursorScreenPos(ip);
        float h = item_height(*it, inner);
        if (reveal < 1.f) {
            float e = reveal;   // anim() already eases out; easing again made rows jump in
            ImGui::PushClipRect(ImVec2(pos.x, ip.y - 3_dp), ImVec2(pos.x + w, ip.y + (h + 3_dp) * e), true);
            push_fade(e);
            if (!shown) ImGui::BeginDisabled();   // a row on its way out can't be clicked
            draw_item(*it, inner);
            if (!shown) ImGui::EndDisabled();
            pop_fade();
            ImGui::PopClipRect();
            y += (h + 6_dp) * e;
            continue;
        }
        // search: the keyboard-selected result gets a ring; a jumped-to setting pulses
        bool selected = c.search[0] && c.search_sel >= 0 && c.search_sel < (int)c.search_items.size() && c.search_items[c.search_sel] == it;
        float sel = anim(it->uid ^ 0x5E1u, selected ? 1.f : 0.f, 20.f);
        if (sel > 0.01f) {
            dl->AddRectFilled(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), col(t.accent, 0.07f * sel), 8_dp);
            stroke_rect(dl, ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), col(t.accent, 0.7f * sel), 8_dp, 1.5_dp);
        }
        if (it == c.flash_item && c.flash_t > 0.f) {
            if (c.flash_scroll) { ImGui::SetScrollHereY(0.35f); c.flash_scroll = false; }
            float k = saturate(c.flash_t / 1.6f);
            float pulse = 0.5f + 0.5f * std::cos((1.f - k) * IM_PI * 4.f);
            dl->AddRectFilled(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), col(t.accent, 0.16f * k * pulse + 0.04f * k), 8_dp);
        }
        draw_item(*it, inner);
        y += h + 6_dp;
    }
    if (!group_on) ImGui::EndDisabled();
    y += pad - 6_dp;
    float h = std::round(y - pos.y);
    split.SetCurrentChannel(dl, 0);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), col(t.surface), 10_dp);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), col(t.border), 10_dp);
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
    for (auto& card : cards) {
        int ci = card.column;
        if (one_column) ci = 0;
        else if (ci < 0 || ci > 1) ci = colh[1] < colh[0] - 1.f ? 1 : 0;
        ImVec2 p(origin.x + ci * (colw + gap), origin.y + colh[ci]);
        float h = draw_group(dl, card, p, colw);
        *card.height = h;
        colh[ci] += h + gap;
    }
    float total = std::max(colh[0], colh[1]);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(w, std::max(1.f, total - gap)));
}

static bool has_word(const std::string& hay_lower, const std::string& w) { return hay_lower.find(w) != std::string::npos; }

static bool item_matches(Item& it, Group& g, Subtab& sub, Tab& tab, const std::vector<std::string>& words) {
    std::string hay = lower_utf8(it.label + " " + it.label_src + " " + it.id + " " + it.tooltip + " " + g.label_ + " " + sub.label_ + " " + tab.label_);
    for (auto& o : it.options) hay += " " + lower_utf8(o);
    for (auto& w : words) if (!has_word(hay, w)) return false;
    return true;
}

void draw_content(float w) {
    Context& c = ctx();
    std::vector<CardSpec> cards;
    c.search_items.clear();
    if (c.search[0]) {
        std::vector<std::string> words;
        search_words(words);
        for (auto& tab : c.tabs) {
            for (size_t si = 0; si < tab->subs_.size(); si++) {
                Subtab& sub = *tab->subs_[si];
                CardSpec card;
                card.title = tab->label_;
                card.crumb = sub.label_;
                card.icon = tab->icon_.c_str();
                for (auto& g : sub.groups_)
                    for (auto& it : g->items_) {
                        if (it->type == IT_Text || it->type == IT_Separator || it->type == IT_Custom || it->type == IT_Preview || (it->type == IT_Control && !it->s)) continue;
                        if (!item_visible(*it)) continue;
                        if (item_matches(*it, *g, sub, *tab, words)) card.items.push_back(it.get());
                    }
                if (card.items.empty()) continue;
                card.height = &c.search_heights[card.title + "/" + card.crumb];
                card.column = -1;
                card.jump_tab = tab.get();
                card.jump_sub = (int)si;
                cards.push_back(std::move(card));
            }
        }
        for (auto& card : cards) for (Item* it : card.items) c.search_items.push_back(it);
        c.search_count = (int)c.search_items.size();
        if (c.search_sel >= c.search_count) c.search_sel = std::max(0, c.search_count - 1);
        if (cards.empty()) {
            const Theme& t = c.theme;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 p = ImGui::GetCursorScreenPos();
            char msg[160];
            snprintf(msg, sizeof msg, ui_text("ui.no_results"), c.search);
            dl->AddCircleFilled(ImVec2(p.x + w * 0.5f, p.y + 112_dp), 28_dp, col(t.raised));
            icon_centered(dl, ImVec2(p.x + w * 0.5f, p.y + 112_dp), 24_dp, col(t.faint), TS_ICON_SEARCH_X);
            text_in(dl, c.bold, c.fs, Box::at(ImVec2(p.x, p.y + 152_dp), ImVec2(w, 18_dp)), col(t.text), msg, AlignCenter);
            text_in(dl, c.body, c.fs - 1_dp, Box::at(ImVec2(p.x, p.y + 174_dp), ImVec2(w, 16_dp)), col(t.muted), ui_text("ui.no_results_hint"), AlignCenter);
            ImGui::Dummy(ImVec2(w, 210_dp));
            return;
        }
    } else if (c.active_tab && !c.active_tab->subs_.empty()) {
        Tab& tab = *c.active_tab;
        tab.active_ = std::min(tab.active_, (int)tab.subs_.size() - 1);
        for (auto& g : tab.subs_[tab.active_]->groups_) {
            CardSpec card;
            card.group = g.get();
            card.title = g->label_;
            for (auto& it : g->items_) card.items.push_back(it.get());
            card.height = &g->height_;
            card.column = g->column_;
            cards.push_back(std::move(card));
        }
    }
    draw_groups(cards, w);
}

} // namespace ts
