// Tessera translations.
//
// A language is a flat map id -> text. Files are either lines of "key = text" ('#' comments,
// "\n" for a line break) or a JSON object whose nested objects join with dots ("_" is the
// object's own text). Settings are
// keyed by their path, so the same ids you use in code ("aim.general.fov") translate them.
// Built-in strings use "ui.*" keys; i18n::export_template() writes every key in use.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <sstream>

namespace ts {

// Built-in strings and their English text.
struct UiString { const char* key; const char* en; };
static const UiString kUi[] = {
    {"ui.search_title", "Search"},
    {"ui.search_placeholder", "Search settings"},
    {"ui.search_hint", "Search (%s+F)"},
    {"ui.key_ctrl", "Ctrl"},
    {"ui.key_cmd", "Cmd"},
    {"ui.results.one", "%d result"},
    {"ui.results", "%d results"},
    {"ui.no_results", "Nothing matches \"%s\""},
    {"ui.no_results_hint", "Try a shorter word, or the name of a tab"},
    {"ui.open_page", "Open this page"},
    {"ui.undone", "Undone"},
    {"ui.redone", "Redone"},
    {"ui.n_settings", "%d settings"},
    {"ui.curve_presets", "Presets"},
    {"ui.search", "Search"},
    {"ui.no_matches", "No matches"},
    {"ui.browse", "Browse"},
    {"ui.palette", "Palette"},
    {"ui.custom", "Custom"},
    {"ui.theme_colors", "Theme"},
    {"ui.recent_colors", "Recent"},
    {"ui.saved_colors", "Saved"},
    {"ui.save_color", "Save this colour"},
    {"ui.remove_color", "Right-click to remove"},
    {"ui.eyedropper", "Pick a colour from the screen"},
    {"ui.find", "Find"},
    {"ui.replace", "Replace"},
    {"ui.replace_all", "All"},
    {"ui.go_to_line", "Go to line"},
    {"ui.n_of_m", "%d of %d"},
    {"ui.clear", "Clear"},
    {"ui.list_duplicate", "Already in the list"},
    {"ui.copied", "Copied"},
    {"ui.click_to_copy", "Click to copy"},
    {"ui.refresh", "Refresh"},
    {"ui.eta_s", "%ds left"},
    {"ui.eta_m", "%dm left"},
    {"ui.eta_h", "%dh left"},
    {"ui.weeks_ago", "%lldw ago"},
    {"ui.months_ago", "%lldmo ago"},
    {"ui.years_ago", "%lldy ago"},
    {"ui.ago_now_long", "just now"},
    {"ui.ago_minutes_long", "%lld minutes ago"},
    {"ui.ago_minutes_long.one", "a minute ago"},
    {"ui.ago_hours_long", "%lld hours ago"},
    {"ui.ago_hours_long.one", "an hour ago"},
    {"ui.ago_days_long", "%lld days ago"},
    {"ui.ago_days_long.one", "yesterday"},
    {"ui.ago_weeks_long", "%lld weeks ago"},
    {"ui.ago_weeks_long.one", "last week"},
    {"ui.ago_months_long", "%lld months ago"},
    {"ui.ago_months_long.one", "last month"},
    {"ui.ago_years_long", "%lld years ago"},
    {"ui.ago_years_long.one", "last year"},
    {"ui.n_settings.one", "%d setting"},
    {"ui.contrast_ok", "All text meets WCAG AA"},
    {"ui.contrast_low", "Some text is hard to read"},
    {"ui.contrast_pair", "%s: %.1f:1 (needs %.1f)"},
    {"ui.contrast_text_bg", "Text on the background"},
    {"ui.contrast_text_card", "Text on cards"},
    {"ui.contrast_text_control", "Text on controls"},
    {"ui.contrast_muted", "Secondary text on cards"},
    {"ui.contrast_faint", "Faint text on cards"},
    {"ui.contrast_accent", "Accent text on cards"},
    {"ui.contrast_on_accent", "Text on the accent"},
    {"ui.curve_linear", "Linear"},
    {"ui.curve_ease_in", "Ease in"},
    {"ui.curve_ease_out", "Ease out"},
    {"ui.curve_ease_in_out", "Ease in-out"},
    {"ui.curve_s", "S-curve"},
    {"ui.confirm", "Confirm"},
    {"ui.cancel", "Cancel"},
    {"ui.confirm_change", "Change to %s?"},
    {"ui.to_light", "Switch to light theme"},
    {"ui.to_dark", "Switch to dark theme"},
    {"ui.expand_sidebar", "Expand sidebar"},
    {"ui.collapse_sidebar", "Collapse sidebar"},
    {"ui.unsaved_changes", "Unsaved config changes"},
    {"ui.no_config_to_save", "No config to save to"},
    {"ui.no_config_to_save_body", "Name one in Settings > Configs"},
    // groups
    {"ui.group_menu", "Group actions"},
    {"ui.group_reset", "Reset group"},
    {"ui.group_copy", "Copy group"},
    {"ui.group_paste", "Paste group"},
    {"ui.group_copied", "Group copied"},
    {"ui.group_copied_body", "%d changed, %d characters"},
    {"ui.group_pasted", "Group pasted"},
    {"ui.group_turn_on", "Turn this group on"},
    {"ui.group_turn_off", "Turn this group off"},
    {"ui.group_off", "This group is turned off"},
    {"ui.paste_failed", "Can't paste that"},
    {"ui.paste_other_group", "Those settings belong to another group"},
    {"ui.subtab_reset", "Reset subtab"},
    {"ui.subtab_copy", "Copy subtab"},
    {"ui.subtab_paste", "Paste subtab"},
    {"ui.subtab_copied", "Subtab copied"},
    {"ui.subtab_pasted", "Subtab pasted"},
    {"ui.paste_other_subtab", "Those settings belong to another subtab"},
    {"ui.tab_reset", "Reset tab"},
    {"ui.tab_copy", "Copy tab"},
    {"ui.tab_paste", "Paste tab"},
    {"ui.tab_copied", "Tab copied"},
    {"ui.tab_pasted", "Tab pasted"},
    {"ui.paste_other_tab", "Those settings belong to another tab"},
    {"ui.clipboard_no_settings", "The clipboard doesn't hold copied settings"},
    // settings rows
    {"ui.reset_default", "Reset to default"},
    {"ui.copy_value", "Copy value"},
    {"ui.paste_value", "Paste value"},
    {"ui.copy_color", "Copy colour"},
    {"ui.paste_color", "Paste colour"},
    {"ui.cant_paste", "Can't paste that here"},
    {"ui.cant_paste_kind", "The clipboard holds a different kind of value"},
    {"ui.clipboard_empty", "The clipboard is empty"},
    {"ui.type_value", "Click to type a value"},
    {"ui.none", "None"},
    {"ui.on", "On"},
    {"ui.off", "Off"},
    {"ui.curve_hint", "Click to add a point and drag to move it. Double-click a point to remove it."},
    {"ui.list_empty", "No entries yet"},
    {"ui.list_add", "Add"},
    {"ui.list_add_hint", "Add an entry"},
    // dates (component::DatePicker)
    {"ui.months", "January | February | March | April | May | June | July | August | September | October | November | December"},
    {"ui.weekdays", "Mo | Tu | We | Th | Fr | Sa | Su"},
    {"ui.today", "Today"},
    {"ui.prev_month", "Previous month"},
    {"ui.next_month", "Next month"},
    {"ui.range_today", "Today"},
    {"ui.range_7d", "Last 7 days"},
    {"ui.range_30d", "Last 30 days"},
    {"ui.range_month", "This month"},
    {"ui.range_last_month", "Last month"},
    {"ui.range_year", "This year"},
    {"ui.range_pick_start", "Click the first day"},
    {"ui.range_pick_end", "Now click the last day"},
    // keys
    {"ui.key_none", "None"},
    {"ui.key_always", "Always"},
    {"ui.press_key", "Press a key"},
    {"ui.mode_hold", "Hold"},
    {"ui.mode_toggle", "Toggle"},
    {"ui.mode_always", "Always"},
    {"ui.key_hint", "Click to bind (hold modifier keys for a combination). Right-click for hold / toggle / always. Esc cancels, Backspace clears."},
    {"ui.key_hint_short", "Click to bind. Esc cancels, Backspace clears."},
    {"ui.key_binds", "Key binds"},
    {"ui.key_shared", "already in use"},
    {"ui.recent_searches", "Recent searches"},
    {"ui.search_configs", "Search configs"},
    {"ui.search_scripts", "Search scripts"},
    {"ui.sort_on_first", "On first"},
    {"ui.sort_changed", "Recently changed"},
    {"ui.script_reloaded", "Changed on disk: reloaded"},
    {"ui.log", "Log"},
    {"ui.log_empty", "Nothing logged yet."},
    {"ui.clear_log", "Clear"},
    {"ui.show_log", "Show log"},
    {"ui.log_count", "%d logged"},
    {"ui.no_script_matches", "No script matches"},
    {"ui.by_author", "by %s"},
    {"ui.sort_newest", "Newest"},
    {"ui.sort_name", "Name"},
    {"ui.sort_author", "Author"},
    {"ui.favourite", "Favourite"},
    {"ui.unfavourite", "Remove from favourites"},
    {"ui.backups", "Restore a backup"},
    {"ui.no_backups", "No backups yet"},
    {"ui.backup_loaded", "Backup loaded"},
    {"ui.backup_loaded_body", "Save to keep it, or load the config again to go back."},
    {"ui.no_config_matches", "No config matches"},
    {"ui.clear_recent", "Clear recent searches"},
    {"ui.help", "Keyboard shortcuts"},
    {"ui.help_menu", "Menu"},
    {"ui.help_navigation", "Keyboard navigation"},
    {"ui.help_gamepad", "Gamepad"},
    {"ui.help_app", "Your binds"},
    {"ui.help.toggle_menu", "Show / hide the menu"},
    {"ui.help.search", "Search settings"},
    {"ui.help.undo", "Undo"},
    {"ui.help.redo", "Redo"},
    {"ui.help.save", "Save the config"},
    {"ui.help.help", "This list"},
    {"ui.help.move", "Move between rows"},
    {"ui.help.change", "Change the value (Shift: more)"},
    {"ui.help.press", "Press / toggle"},
    {"ui.help.tabs", "Next / previous tab"},
    {"ui.help.subtabs", "Next / previous subtab"},
    {"ui.help.back", "Back / close the menu"},
    {"ui.help.none", "Nothing bound yet."},
    {"ui.help.action", "Action"},
    {"ui.help.keys", "Keys"},
    {"ui.key_also", "Also bound to:"},
    {"ui.vb_none", "No key binds yet"},
    {"ui.vb_add", "Add key bind"},
    {"ui.vb_hold", "Hold"},
    {"ui.vb_toggle", "Toggle"},
    {"ui.vb_flip", "Flip"},
    {"ui.vb_next", "Next"},
    {"ui.vb_action_hint", "Click to change what the key does"},
    {"ui.vb_value_hint", "Click to change the value"},
    {"ui.vb_value_hint_number", "Click to use the slider's current value"},
    // colours
    {"ui.fx_static", "Static"},
    {"ui.fx_rainbow", "Rainbow"},
    {"ui.fx_pulse", "Pulse"},
    {"ui.fx_gradient", "Gradient"},
    {"ui.fx_from", "From"},
    {"ui.fx_to", "To"},
    {"ui.fx_speed", "Speed"},
    // overlays
    {"ui.keybinds", "Keybinds"},
    {"ui.nothing_bound", "Nothing bound"},
    {"ui.no_active_binds", "None active"},
    {"ui.spectators", "Spectators"},
    {"ui.nobody_watching", "Nobody is watching"},
    {"ui.drag_to_move", "Drag to move. Right-click for options"},
    {"ui.overlay_locked", "Locked. Right-click for options"},
    {"ui.overlay_size", "Size"},
    {"ui.overlay_opacity", "Opacity"},
    {"ui.overlay_lock", "Lock position"},
    {"ui.overlay_reset", "Reset position and size"},
    {"ui.overlay_hide", "Hide"},
    {"ui.hold_shift", "Hold Shift to snap to the grid"},
    {"ui.snapping", "Snapping to the grid"},
    // configs
    {"ui.close", "Close"},
    {"ui.back", "Back"},
    {"ui.settings", "Settings"},
    {"ui.dark_mode", "Dark mode"},
    {"ui.compact_sidebar", "Compact sidebar"},
    {"ui.more", "More"},
    {"ui.edit", "Edit"},
    {"ui.rename", "Rename"},
    {"ui.revert", "Revert"},
    {"ui.code", "Code"},
    {"ui.open_editor", "Open in the editor"},
    {"ui.line_column", "Ln %d, Col %d"},
    {"ui.loaded", "Loaded"},
    {"ui.unsaved", "Unsaved"},
    {"ui.save_here", "Save current settings here"},
    {"ui.no_configs_title", "No configs yet"},
    {"ui.confirm_reset", "Click again to reset"},
    {"ui.config_folder", "Configs are files in the %s folder."},
    {"ui.new_script_hint", "New script name"},
    {"ui.new_script", "New script"},
    {"ui.script_create_failed", "Couldn't create the script"},
    {"ui.no_scripts_title", "No scripts yet"},
    {"ui.no_scripts", "Name one above to start writing."},
    {"ui.script_turn_on", "Turn on"},
    {"ui.script_turn_off", "Turn off"},
    {"ui.script_saved", "Saved"},
    {"ui.script_save_failed", "Couldn't save the script"},
    {"ui.unsaved_script", "Unsaved changes"},
    {"ui.unsaved_script_body", "Close again to discard them, or press Ctrl+S to save."},
    {"ui.no_configs", "Name one above and press Create."},
    {"ui.new_config_hint", "New config name"},
    {"ui.create", "Create"},
    {"ui.selected", "Selected"},
    {"ui.select_config", "Select a config"},
    {"ui.load", "Load"},
    {"ui.save", "Save"},
    {"ui.delete", "Delete"},
    {"ui.confirm_delete", "Click to confirm"},
    {"ui.copy", "Copy"},
    {"ui.paste", "Paste"},
    {"ui.reset", "Reset"},
    {"ui.reset_all", "Reset to defaults"},
    {"ui.copy_config_hint", "Copy every changed setting as one line of text"},
    {"ui.paste_config_hint", "Apply settings someone copied as text"},
    {"ui.settings_reset", "Settings reset"},
    {"ui.settings_reset_body", "Every value is back to its default"},
    {"ui.file_meta", "%s  -  %zu bytes"},
    {"ui.just_now", "just now"},
    {"ui.minutes_ago", "%lldm ago"},
    {"ui.hours_ago", "%lldh ago"},
    {"ui.days_ago", "%lldd ago"},
    {"ui.config_copied", "Config copied"},
    {"ui.config_copied_body", "%zu characters, ready to paste"},
    {"ui.config_imported", "Config imported"},
    {"ui.config_imported_body", "Save it to keep it"},
    {"ui.config_saved", "Config saved"},
    {"ui.config_loaded", "Config loaded"},
    {"ui.config_deleted", "Config deleted"},
    {"ui.import_failed", "Import failed"},
    {"ui.load_failed", "Load failed"},
    {"ui.save_failed", "Save failed"},
    {"ui.cant_save", "Can't save"},
    {"ui.cant_save_body", "Give it a name"},
    {"ui.clipboard_no_config", "The clipboard doesn't hold a config"},
    {"ui.err_not_config", "Not a Tessera config"},
    {"ui.err_newer", "Made by a newer version"},
    {"ui.err_damaged", "Damaged or incomplete"},
    // themes
    {"ui.preset_graphite", "Graphite"},
    {"ui.preset_midnight", "Midnight"},
    {"ui.preset_carbon", "Carbon"},
    {"ui.preset_paper", "Paper"},
    {"ui.preset_sand", "Sand"},
    {"ui.preset_mist", "Mist"},
    {"ui.accent_emerald", "Emerald"},
    {"ui.accent_teal", "Teal"},
    {"ui.accent_sky", "Sky"},
    {"ui.accent_blue", "Blue"},
    {"ui.accent_amber", "Amber"},
    {"ui.accent_orange", "Orange"},
    {"ui.accent_rose", "Rose"},
    {"ui.accent_lime", "Lime"},
    {"ui.no_themes", "No saved themes"},
    {"ui.new_theme_hint", "Theme name"},
    {"ui.reset_theme_hint", "Default colours and accent"},
    {"ui.theme_saved", "Theme saved"},
    {"ui.theme_loaded", "Theme loaded"},
    {"ui.theme_deleted", "Theme deleted"},
    {"ui.theme_copied", "Theme copied"},
    {"ui.theme_copied_body", "Paste it in Settings > Theme on another machine"},
    {"ui.theme_applied", "Theme applied"},
    {"ui.clipboard_no_theme", "The clipboard doesn't hold a theme"},
    {"ui.language_failed", "Language failed to load"},
    {"ui.language_loaded", "Language changed"},
    {"ui.date_format", "%d/%m/%Y"},
};

// ---------------------------------------------------------------------------------------------
// Lookup
// ---------------------------------------------------------------------------------------------
static const char* english(const char* key) {
    for (auto& s : kUi) if (!strcmp(s.key, key)) return s.en;
    return nullptr;
}

const char* ui_text(const char* key) {
    // cached by the key's address (keys are literals), rebuilt when the language changes
    Context& c = ctx();
    auto& cache = c.ui_cache;
    if (c.ui_cache_gen != c.lang_gen) { cache.clear(); c.ui_cache_gen = c.lang_gen; }
    auto it = cache.find(key);
    if (it != cache.end()) return it->second;
    const char* r = nullptr;
    auto t = c.lang.find(key);
    if (t != c.lang.end()) r = t->second.c_str();
    if (!r) r = english(key);
    if (!r) { IM_ASSERT(false && "unknown ui string"); r = key; }
    cache[key] = r;
    return r;
}

bool mac_keys() { return ImGui::GetIO().ConfigMacOSXBehaviors; }
const char* shortcut_mod() { return mac_keys() ? ui_text("ui.key_cmd") : ui_text("ui.key_ctrl"); }

const char* i18n::tr(const char* key, const char* fallback) {
    Context& c = ctx();
    if (c.app_strings.find(key) == c.app_strings.end()) c.app_strings[key] = fallback ? fallback : "";
    auto t = c.lang.find(key);
    return t != c.lang.end() ? t->second.c_str() : fallback;
}

Text i18n::text(std::string_view key, std::string_view fallback, std::vector<std::string> args) {
    Text t{std::string(key), std::string(fallback), std::move(args)};
    if (has_ctx()) ctx().app_strings.emplace(t.key, t.fallback);
    return t;
}

std::string i18n::Text::str() const {
    std::string pattern = key.empty() ? fallback : tr(key.c_str(), fallback.c_str());
    std::string out;
    for (size_t i = 0; i < pattern.size(); i++) {
        if (pattern[i] == '{' && i + 2 < pattern.size() && std::isdigit((unsigned char)pattern[i + 1]) && pattern[i + 2] == '}') {
            size_t n = (size_t)(pattern[i + 1] - '0');
            if (n < args.size()) out += args[n];
            i += 2;
        } else out += pattern[i];
    }
    return out;
}

std::string i18n::date(int64_t unix_seconds) {
    std::time_t t = (std::time_t)unix_seconds;
    std::tm tmv = *std::localtime(&t);
    char b[64];
    if (!std::strftime(b, sizeof b, ui_text("ui.date_format"), &tmv)) std::strftime(b, sizeof b, "%d/%m/%Y", &tmv);
    return b;
}

std::string tr_key_for(Group* g, const std::string& text) { return g->key() + "." + slugify(text).substr(0, 40); }

static std::string lookup(const std::string& key, const std::string& fallback) {
    auto& m = ctx().lang;
    auto t = m.find(key);
    return t != m.end() ? t->second : fallback;
}

// printf conversions in order ("%d", "%zu", "%s"...): a translation must use the same ones,
// otherwise a bad file could crash the formatter.
static std::string conversions(const std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] != '%') continue;
        if (i + 1 < s.size() && s[i + 1] == '%') { i++; continue; }
        size_t j = i + 1;
        while (j < s.size() && strchr("-+ #0123456789.", s[j])) j++;
        std::string len;
        while (j < s.size() && strchr("hlLzjt", s[j])) len += s[j++];
        if (j < s.size()) r += len + s[j] + ",";
        i = j;
    }
    return r;
}

// "a | b | c" -> {"a", "b", "c"} (items trimmed); "" -> {}
static std::vector<std::string> split_list(const std::string& text) {
    std::vector<std::string> parts;
    size_t start = 0;
    while (!text.empty() && start <= text.size()) {
        size_t bar = text.find('|', start);
        std::string part = text.substr(start, bar == std::string::npos ? std::string::npos : bar - start);
        while (!part.empty() && part.front() == ' ') part.erase(part.begin());
        while (!part.empty() && part.back() == ' ') part.pop_back();
        parts.push_back(part);
        if (bar == std::string::npos) break;
        start = bar + 1;
    }
    return parts;
}

static std::string join_list(const std::vector<std::string>& items) {
    std::string o;
    for (size_t i = 0; i < items.size(); i++) o += (i ? " | " : "") + items[i];
    return o;
}

namespace detail {
// Builds the component::Strings a component names its text through.
struct StringsAccess {
    using TextFn = std::function<void(const std::string&, const std::string&, std::string&)>;
    using ListFn = std::function<void(const std::string&, const std::vector<std::string>&, std::vector<std::string>&)>;
    static component::Strings make(const std::string& key, TextFn text, ListFn list) {
        component::Strings s;
        s.key_ = key;
        s.text_ = std::move(text);
        s.list_ = std::move(list);
        return s;
    }
};
} // namespace detail

void component::Strings::text(const char* suffix, const std::string& source, std::string& shown) {
    if (text_) text_(key_ + "." + suffix, source, shown);
}
void component::Strings::list(const char* suffix, const std::vector<std::string>& source, std::vector<std::string>& shown) {
    if (list_) list_(key_ + "." + suffix, source, shown);
}

const char* i18n::builtin(const char* key) { return ui_text(key); }

// ---------------------------------------------------------------------------------------------
// Plurals
// ---------------------------------------------------------------------------------------------
// The CLDR plural category of n under a language's rule ("_plural" in its file).
static const char* plural_category(long long n) {
    std::string rule = lookup("_plural", "one_other");
    long long a = n < 0 ? -n : n, m10 = a % 10, m100 = a % 100;
    if (rule == "none" || rule == "ja" || rule == "zh" || rule == "ko" || rule == "vi" || rule == "th" || rule == "id") return "other";
    if (rule == "fr" || rule == "pt_BR") return a <= 1 ? "one" : "other";
    if (rule == "slavic" || rule == "ru" || rule == "uk" || rule == "be" || rule == "sr" || rule == "hr" || rule == "bs") {
        if (m10 == 1 && m100 != 11) return "one";
        if (m10 >= 2 && m10 <= 4 && (m100 < 12 || m100 > 14)) return "few";
        return "many";
    }
    if (rule == "pl") {
        if (a == 1) return "one";
        if (m10 >= 2 && m10 <= 4 && (m100 < 12 || m100 > 14)) return "few";
        return "many";
    }
    if (rule == "cs" || rule == "sk") return a == 1 ? "one" : (a >= 2 && a <= 4) ? "few" : "other";
    if (rule == "ar") {
        if (a == 0) return "zero";
        if (a == 1) return "one";
        if (a == 2) return "two";
        if (m100 >= 3 && m100 <= 10) return "few";
        if (m100 >= 11) return "many";
        return "other";
    }
    return a == 1 ? "one" : "other";
}

// n in place of the first {0}, %d or %lld.
static std::string with_count(const std::string& pattern, long long n) {
    std::string num = std::to_string(n);
    for (const char* tok : {"{0}", "%lld", "%d"}) {
        size_t at = pattern.find(tok);
        if (at != std::string::npos) return pattern.substr(0, at) + num + pattern.substr(at + strlen(tok));
    }
    return pattern;
}

// A counted built-in string: the language's form for n's category ("ui.n_settings.few"), else the
// key's own text (English has ".one" forms for some), with n filled in.
std::string ui_count(const char* key, long long n) {
    Context& c = ctx();
    std::string cat = std::string(key) + "." + plural_category(n);
    auto t = c.lang.find(cat);
    if (t != c.lang.end()) return with_count(t->second, n);
    if (c.lang.find(key) == c.lang.end() && n == 1)   // English: a ".one" form where it has one
        if (const char* one = english((std::string(key) + ".one").c_str())) return with_count(one, n);
    return with_count(ui_text(key), n);
}

std::string i18n::plural(const char* key, int64_t n, const char* one, const char* other) {
    Context& c = ctx();
    std::string k = key ? key : "";
    if (!k.empty()) {
        if (k.rfind("ui.", 0) != 0) {   // the app's own: listed by export_template (built-in ui.* keys are already)
            c.app_strings.emplace(k + ".one", one ? one : "");
            c.app_strings.emplace(k + ".other", other ? other : "");
        }
        auto t = c.lang.find(k + "." + plural_category(n));
        if (t != c.lang.end()) return with_count(t->second, n);
        t = c.lang.find(k + ".other");
        if (t != c.lang.end() && n != 1) return with_count(t->second, n);
        t = c.lang.find(k);
        if (t != c.lang.end()) return with_count(t->second, n);
    }
    return with_count((n == 1 ? one : other) ? (n == 1 ? one : other) : "", n);
}

std::string i18n::ago(int64_t t, bool long_form) {
    int64_t now = (int64_t)std::time(nullptr);
    int64_t d = std::max<int64_t>(0, now - t);
    if (d < 60) return ui_text(long_form ? "ui.ago_now_long" : "ui.just_now");
    struct Unit { int64_t secs; const char* short_key; const char* long_key; };
    static const Unit units[] = {
        {31536000, "ui.years_ago", "ui.ago_years_long"}, {2592000, "ui.months_ago", "ui.ago_months_long"},
        {604800, "ui.weeks_ago", "ui.ago_weeks_long"},   {86400, "ui.days_ago", "ui.ago_days_long"},
        {3600, "ui.hours_ago", "ui.ago_hours_long"},     {60, "ui.minutes_ago", "ui.ago_minutes_long"},
    };
    for (const Unit& u : units)
        if (d >= u.secs) return ui_count(long_form ? u.long_key : u.short_key, d / u.secs);
    return ui_text("ui.just_now");
}
bool i18n::rtl() {
    Context& c = ctx();
    auto it = c.lang.find("_direction");
    return it != c.lang.end() && (it->second == "rtl" || it->second == "RTL");
}

void apply_language() {
    Context& c = ctx();
    // overlays' own text (a graph's unit), keyed under their toggle in Settings > Overlays
    for (auto& o : c.overlays) {
        component::Strings s = detail::StringsAccess::make("settings.overlays." + o->id(),
            [](const std::string& k, const std::string& src, std::string& shown) { shown = lookup(k, src); },
            [](const std::string& k, const std::vector<std::string>& src, std::vector<std::string>& shown) {
                std::vector<std::string> parts = split_list(lookup(k, ""));
                shown = parts.size() == src.size() ? parts : src;
            });
        o->strings(s);
    }
    for (auto& tab : c.tabs) {
        tab->label_ = lookup(tab->slug_, tab->name_);
        if (!tab->badge_src_.empty()) tab->badge_ = lookup(tab->slug_ + ".badge", tab->badge_src_);
        if (!tab->indicator_tip_src_.empty()) tab->indicator_tip_ = tab->builtin_ ? std::string(ui_text(tab->indicator_tip_src_.c_str())) : lookup(tab->slug_ + ".indicator", tab->indicator_tip_src_);
        for (auto& sub : tab->subs_) {
            if (!sub->slug_.empty()) sub->label_ = lookup(tab->slug_ + "." + sub->slug_, sub->name_);
            for (auto& g : sub->groups_) {
                if (!g->name_.empty()) g->label_ = lookup(g->key() + ".title", g->name_);
                for (auto& it : g->items_) {
                    std::string key = it->id.empty() ? (it->label_src.empty() ? std::string() : tr_key_for(g.get(), it->label_src)) : g->path(it->id);
                    if (key.empty()) continue;
                    it->label = lookup(key, it->label_src);
                    it->tooltip = lookup(key + ".tooltip", it->tooltip_src);
                    if (!it->badge_src.empty()) it->badge = lookup(key + ".badge", it->badge_src);
                    if (!it->confirm_src.empty()) it->confirm = lookup(key + ".confirm", it->confirm_src);
                    {
                        component::Strings s = detail::StringsAccess::make(key,
                            [](const std::string& k, const std::string& src, std::string& shown) { shown = lookup(k, src); },
                            [](const std::string& k, const std::vector<std::string>& src, std::vector<std::string>& shown) {
                                std::vector<std::string> parts = split_list(lookup(k, ""));
                                shown = parts.size() == src.size() ? parts : src;
                            });
                        it->comp->strings(s);
                    }
                }
            }
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Files
// ---------------------------------------------------------------------------------------------
static void unescape(std::string& s) {
    std::string r;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '\\' && i + 1 < s.size()) {
            char n = s[++i];
            r += n == 'n' ? '\n' : n == 't' ? '\t' : n;
        } else r += s[i];
    }
    s.swap(r);
}

static bool parse_lines(std::string_view text, std::unordered_map<std::string, std::string>& out, std::string* error) {
    std::istringstream in{std::string(text)};
    std::string line;
    int n = 0;
    while (std::getline(in, line)) {
        n++;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        size_t a = line.find_first_not_of(" \t");
        if (a == std::string::npos || line[a] == '#') continue;
        if (n == 1 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);   // UTF-8 BOM
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            if (error) *error = "line " + std::to_string(n) + ": expected key = text";
            return false;
        }
        std::string k = line.substr(0, eq), v = line.substr(eq + 1);
        k.erase(0, k.find_first_not_of(" \t"));
        k.erase(k.find_last_not_of(" \t") + 1);
        v.erase(0, v.find_first_not_of(" \t") == std::string::npos ? v.size() : v.find_first_not_of(" \t"));
        v.erase(v.find_last_not_of(" \t") + 1);
        unescape(v);
        if (!k.empty()) out[k] = v;
    }
    return true;
}

bool i18n::load_text(std::string_view text, std::string* error) {
    Context& c = ctx();
    std::unordered_map<std::string, std::string> m;
    if (!parse_lines(text, m, error)) return false;
    // drop built-in strings whose printf conversions don't match the English ones
    for (auto it = m.begin(); it != m.end();) {
        const char* en = english(it->first.c_str());
        if (en && conversions(en) != conversions(it->second)) {
            fprintf(stderr, "[tessera] language: '%s' ignored (its %% placeholders differ from the English text)\n", it->first.c_str());
            it = m.erase(it);
        } else ++it;
    }
    c.lang = std::move(m);
    c.lang_gen++;
    apply_language();
    return true;
}

bool i18n::load(const char* path, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (error) *error = std::string("can't open ") + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    return i18n::load_text(ss.str(), error);
}

void i18n::reset() {
    Context& c = ctx();
    c.lang.clear();
    c.lang_gen++;
    apply_language();
}

std::string language_display_name(const std::string& path) {
    std::ifstream f(path);
    std::string line;
    for (int i = 0; i < 40 && std::getline(f, line); i++) {
        size_t k = line.find("_name");
        if (k == std::string::npos) continue;
        size_t sep = line.find_first_of("=:", k);
        if (sep == std::string::npos) continue;
        std::string v = line.substr(sep + 1);
        v.erase(std::remove(v.begin(), v.end(), '"'), v.end());
        v.erase(std::remove(v.begin(), v.end(), ','), v.end());
        v.erase(0, v.find_first_not_of(" \t"));
        v.erase(v.find_last_not_of(" \t\r") + 1);
        if (!v.empty()) return v;
    }
    size_t slash = path.find_last_of("/\\");
    std::string file = slash == std::string::npos ? path : path.substr(slash + 1);
    return file.substr(0, file.find('.'));
}

// Every translatable key in use, with its English text, in template order: built-in strings, then
// tabs, pages, groups and rows, overlays, and the app's own strings. section() marks the headings.
static void for_each_key(const std::function<void(const std::string& key, const std::string& en)>& line,
                         const std::function<void(const std::string& title)>& section) {
    Context& c = ctx();
    section("Built-in interface");
    for (auto& s : kUi) line(s.key, s.en);
    for (auto& tab : c.tabs) {
        section(tab->name_);
        line(tab->slug_, tab->name_);
        if (!tab->badge_src_.empty()) line(tab->slug_ + ".badge", tab->badge_src_);
        if (!tab->indicator_tip_src_.empty() && !tab->builtin_) line(tab->slug_ + ".indicator", tab->indicator_tip_src_);
        for (auto& sub : tab->subs_) {
            if (!sub->slug_.empty()) line(tab->slug_ + "." + sub->slug_, sub->name_);
            for (auto& g : sub->groups_) {
                if (!g->name_.empty()) line(g->key() + ".title", g->name_);
                for (auto& it : g->items_) {
                    if (it->label_src.empty()) continue;
                    std::string key = it->id.empty() ? tr_key_for(g.get(), it->label_src) : g->path(it->id);
                    if (it->header) continue;   // header toggles reuse the group name
                    line(key, it->label_src);
                    if (!it->tooltip_src.empty()) line(key + ".tooltip", it->tooltip_src);
                    if (!it->badge_src.empty()) line(key + ".badge", it->badge_src);
                    if (!it->confirm_src.empty()) line(key + ".confirm", it->confirm_src);
                    component::Strings s = detail::StringsAccess::make(key,
                        [&](const std::string& k, const std::string& src, std::string&) { if (!src.empty()) line(k, src); },
                        [&](const std::string& k, const std::vector<std::string>& src, std::vector<std::string>&) { if (!src.empty()) line(k, join_list(src)); });
                    it->comp->strings(s);
                }
            }
        }
    }
    for (auto& o : c.overlays) {
        component::Strings s = detail::StringsAccess::make("settings.overlays." + o->id(),
            [&](const std::string& k, const std::string& src, std::string&) { if (!src.empty()) line(k, src); },
            [&](const std::string& k, const std::vector<std::string>& src, std::vector<std::string>&) { if (!src.empty()) line(k, join_list(src)); });
        o->strings(s);
    }
    if (!c.app_strings.empty()) {
        section("App strings (ts::tr / ts::text / ts::plural)");
        std::vector<std::pair<std::string, std::string>> app(c.app_strings.begin(), c.app_strings.end());
        std::sort(app.begin(), app.end());
        for (auto& kv : app) line(kv.first, kv.second);
    }
}

bool i18n::export_template(const char* path) {
    std::ofstream f(path, std::ios::binary);
    if (!f) return false;
    auto esc = [](const std::string& s) { std::string r; for (char ch : s) { if (ch == '\n') r += "\\n"; else r += ch; } return r; };
    f << "# Tessera language file. Translate the text after each '='. Keep %d / %s placeholders as they are.\n";
    f << "# Counted text can have one form per plural category: <key>.one, .few, .many, .other (see _plural).\n";
    f << "_name = English\n_plural = one_other\n# _direction = rtl     (for Arabic, Hebrew, Persian, Urdu)\n";
    bool first = true;
    for_each_key([&](const std::string& k, const std::string& v) { f << k << " = " << esc(v) << "\n"; },
                 [&](const std::string& title) { f << (first ? "\n# " : "\n# ") << title << "\n"; first = false; });
    return (bool)f;
}

bool i18n::check(const char* path, Coverage* out, std::string* error) {
    std::ifstream f(path, std::ios::binary);
    if (!f) { if (error) *error = std::string("can't open ") + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    std::unordered_map<std::string, std::string> file;
    if (!parse_lines(ss.str(), file, error)) return false;
    Coverage cov;
    std::unordered_map<std::string, bool> used;
    for_each_key([&](const std::string& k, const std::string&) {
        if (used.count(k)) return;
        // plural forms count for the key they belong to ("x.one" in English, "x.few" in the file)
        static const char* cats[] = {".zero", ".one", ".two", ".few", ".many", ".other"};
        std::string base = k;
        for (const char* cat : cats) { size_t n = strlen(cat); if (base.size() > n && base.compare(base.size() - n, n, cat) == 0) { base.resize(base.size() - n); break; } }
        if (base != k) { used[k] = true; if (used.count(base)) return; }
        used[base] = true;
        cov.keys++;
        bool has = file.count(base) > 0;
        for (const char* cat : cats) has = has || file.count(base + cat) > 0;
        if (has) cov.translated++;
        else cov.missing.push_back(base);
    }, [](const std::string&) {});
    for (auto& kv : file) {
        if (kv.first.empty() || kv.first[0] == '_') continue;   // _name, _plural, _direction
        if (used.count(kv.first)) continue;
        std::string base = kv.first;
        size_t dot = base.rfind('.');
        if (dot != std::string::npos && used.count(base.substr(0, dot))) continue;   // a plural form of a key in use
        cov.unknown.push_back(kv.first);
    }
    std::sort(cov.missing.begin(), cov.missing.end());
    std::sort(cov.unknown.begin(), cov.unknown.end());
    if (out) *out = std::move(cov);
    return true;
}

} // namespace ts
