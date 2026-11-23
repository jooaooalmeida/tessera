// Tessera scope menus: reset / copy / paste a card, subtab or tab.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Scope menus: reset / copy / paste a whole card, subtab or tab
// ---------------------------------------------------------------------------------------------
static void group_settings(Group* g, std::vector<Setting*>& out) {
    auto add = [&](Setting* s) { if (s) { out.push_back(s); if (s->fx) out.push_back(s->fx); if (s->vb) out.push_back(s->vb); } };
    for (auto& it : g->items_) { add(it->s); add(it->color); add(it->bind); }
}
static void subtab_settings(Subtab* sub, std::vector<Setting*>& out) { for (auto& g : sub->groups_) group_settings(g.get(), out); }
static void tab_settings(Tab* tab, std::vector<Setting*>& out) { for (auto& sub : tab->subs_) subtab_settings(sub.get(), out); }

struct ScopeText { const char *reset, *copy, *paste, *copied, *pasted, *other; };
static const ScopeText kGroupText  = {"ui.group_reset", "ui.group_copy", "ui.group_paste", "ui.group_copied", "ui.group_pasted", "ui.paste_other_group"};
static const ScopeText kSubtabText = {"ui.subtab_reset", "ui.subtab_copy", "ui.subtab_paste", "ui.subtab_copied", "ui.subtab_pasted", "ui.paste_other_subtab"};
static const ScopeText kTabText    = {"ui.tab_reset", "ui.tab_copy", "ui.tab_paste", "ui.tab_copied", "ui.tab_pasted", "ui.paste_other_tab"};

// collect() fills the scope's settings; only called while the popup is showing
static void scope_menu(const char* popup_id, ImVec2 at, const std::function<void(std::vector<Setting*>&)>& collect, const std::string& name, const ScopeText& k) {
    if (!begin_popup_anim(popup_id, at, 224_dp, 6_dp, 3 * 32_dp - 2_dp)) return;
    std::vector<Setting*> ss;
    collect(ss);
    auto in_scope = [&ss](Setting& s) { return std::find(ss.begin(), ss.end(), &s) != ss.end(); };
    int modified = 0;
    for (Setting* s : ss) if (!s->is_default()) modified++;
    const float rw = 212_dp;
    char hint[32];
    snprintf(hint, sizeof hint, "%d", modified);
    if (menu_row("##sreset", TS_ICON_ROTATE_CCW, ui_text(k.reset), modified ? hint : nullptr, modified > 0, rw)) {
        for (Setting* s : ss) if (!s->is_default()) { s->reset(); fire_changed(s); }
        popup_close_current();
    }
    if (menu_row("##scopy", TS_ICON_COPY, ui_text(k.copy), nullptr, true, rw)) {
        // defaults included: the copy says exactly which settings it covers
        std::string text = config::to_text(encode_filtered(in_scope, true));
        ImGui::SetClipboardText(text.c_str());
        char body[96];
        snprintf(body, sizeof body, ui_text("ui.group_copied_body"), modified, (int)text.size());
        notify(ui_text(k.copied), body, Toast::Success, 2.5f);
        popup_close_current();
    }
    if (menu_row("##spaste", TS_ICON_CLIPBOARD_PASTE, ui_text(k.paste), nullptr, true, rw)) {
        const char* clip = ImGui::GetClipboardText();
        std::vector<uint8_t> blob;
        std::string err;
        int matched = 0, entries = 0;
        // only settings both in the copy and in this scope change, so a subtab's copy pasted on its
        // tab (or a tab's on one of its subtabs) leaves everything else alone
        std::vector<Setting*> hit;
        auto in_both = [&](Setting& s) { if (!in_scope(s)) return false; hit.push_back(&s); return true; };
        if (!clip || !config::from_text(clip, blob)) notify(ui_text("ui.paste_failed"), ui_text("ui.clipboard_no_settings"), Toast::Warning, 3.f);
        else if (!decode_filtered(blob.data(), blob.size(), &err, in_both, &matched, &entries)) notify(ui_text("ui.paste_failed"), err, Toast::Error, 3.f);
        else if (entries > 0 && matched == 0) notify(ui_text("ui.paste_failed"), ui_text(k.other), Toast::Warning, 3.f);
        else {
            decode_filtered(blob.data(), blob.size(), nullptr, [&hit](Setting& s) { return std::find(hit.begin(), hit.end(), &s) != hit.end(); });
            notify(ui_text(k.pasted), name, Toast::Success, 2.5f);
        }
        popup_close_current();
    }
    end_popup_anim();
}

void group_menu(Group* g, ImVec2 at) {
    scope_menu("##gmenu", at, [g](std::vector<Setting*>& out) { group_settings(g, out); }, g->label_, kGroupText);
}

// right-clicked tab or subtab: requested from the sidebar / top bar, opened and drawn at the
// menu window's level so the popup id is the same wherever it was asked for
void request_scope_menu(Tab* tab, Subtab* sub) {
    Context& c = ctx();
    if (!tab || tab == c.settings_tab) return;   // the built-in Settings tab has no scope menu
    c.scope_tab = tab;
    c.scope_sub = sub;
    c.scope_at = ImGui::GetIO().MousePos + ImVec2(2_dp, 2_dp);
    c.scope_request = true;
}
void scope_menu_frame() {
    Context& c = ctx();
    if (c.scope_request) { popup_open("##scope", false); c.scope_request = false; }
    Tab* tab = c.scope_tab;
    Subtab* sub = c.scope_sub;
    if (!tab) return;
    if (sub) scope_menu("##scope", c.scope_at, [sub](std::vector<Setting*>& out) { subtab_settings(sub, out); }, sub->label_, kSubtabText);
    else scope_menu("##scope", c.scope_at, [tab](std::vector<Setting*>& out) { tab_settings(tab, out); }, tab->label_, kTabText);
}

} // namespace ts
