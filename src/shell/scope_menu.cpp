// The shell's scope menus: reset / copy / paste a whole card, subtab or tab. Also the shell's state.
#include "shell_ui.h"

#include <cstdio>

namespace ts {
namespace shell_ui {
using namespace style::literals;

State& state() {
    static State* s = new State();   // never destroyed: hosts may shut down from static destructors
    return *s;
}

struct ScopeText { const char *reset, *copy, *paste, *copied, *pasted; };
static const ScopeText kGroupText  = {"ui.group_reset", "ui.group_copy", "ui.group_paste", "ui.group_copied", "ui.group_pasted"};
static const ScopeText kSubtabText = {"ui.subtab_reset", "ui.subtab_copy", "ui.subtab_paste", "ui.subtab_copied", "ui.subtab_pasted"};
static const ScopeText kTabText    = {"ui.tab_reset", "ui.tab_copy", "ui.tab_paste", "ui.tab_copied", "ui.tab_pasted"};

// The menu's rows, for anything with modified() / reset() / copy() / paste() (Group, Subtab, Tab).
template <class Scope>
static void scope_rows(Scope& scope, const std::string& name, const ScopeText& k) {
    int modified = scope.modified();
    char hint[32];
    snprintf(hint, sizeof hint, "%d", modified);
    if (ui::menu_item(i18n::builtin(k.reset), {.icon = TS_ICON_ROTATE_CCW, .hint = modified ? hint : nullptr, .enabled = modified > 0})) scope.reset();
    if (ui::menu_item(i18n::builtin(k.copy), {.icon = TS_ICON_COPY})) {
        std::string text = scope.copy();
        ImGui::SetClipboardText(text.c_str());
        char body[96];
        snprintf(body, sizeof body, i18n::builtin("ui.group_copied_body"), modified, (int)text.size());
        shell::notify(i18n::builtin(k.copied), body, shell::Toast::Success, 2.5f);
    }
    if (ui::menu_item(i18n::builtin(k.paste), {.icon = TS_ICON_CLIPBOARD_PASTE})) {
        const char* clip = ImGui::GetClipboardText();
        std::string err;
        if (scope.paste(clip ? clip : "", &err)) shell::notify(i18n::builtin(k.pasted), name, shell::Toast::Success, 2.5f);
        else shell::notify(i18n::builtin("ui.paste_failed"), err, shell::Toast::Warning, 3.f);
    }
}

void group_menu(shell::Group& g) {
    // from the "..." button: below it, right edges aligned; from a right-click: at the mouse
    if (ui::begin_popover("##gmenu", {.width = 224.f, .align = 1.f, .gap = 6.f, .padding = 6.f})) {
        scope_rows(g, g.label(), kGroupText);
        ui::end_popover();
    }
}

// right-clicked tab or subtab: requested from the sidebar / top bar, opened and drawn at the
// menu window's level so the popup id is the same wherever it was asked for
void request_scope_menu(shell::Tab* tab, shell::Subtab* sub) {
    if (!tab || tab == shell::settings_tab()) return;   // the built-in Settings tab has no scope menu
    if (sub ? !sub->actions() : !tab->actions()) return;   // nothing on it offers reset / copy / paste
    State& s = state();
    s.scope_tab = tab;
    s.scope_sub = sub;
    s.scope_request = true;
}

} // namespace shell_ui

// Drawn every frame by the menu window.
void scope_menu_frame() {
    shell_ui::State& s = shell_ui::state();
    if (s.scope_request) { ui::open_context_menu("##scope"); s.scope_request = false; }
    if (!s.scope_tab) return;
    if (ui::begin_context_menu("##scope", 224.f)) {
        if (s.scope_sub) shell_ui::scope_rows(*s.scope_sub, s.scope_sub->label(), shell_ui::kSubtabText);
        else shell_ui::scope_rows(*s.scope_tab, s.scope_tab->label(), shell_ui::kTabText);
        ui::end_context_menu();
    }
}

// Tessera shut down: the shell forgets its pages (their pointers are gone).
void shell_ui_reset() { shell_ui::state() = shell_ui::State(); }

} // namespace ts
