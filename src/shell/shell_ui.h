// The built-in shell's own state and the pieces its files share. The shell is drawn from the public
// API only (ground rule 2): this header sees nothing but tessera/tessera.h.
#pragma once
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <string>
#include <unordered_map>
#include <vector>

namespace ts {
namespace shell_ui {

void empty_state(float w, const char* icon, const char* title, const char* hint);   // configs_page.cpp

// A list whose rows grow in when they appear and fold away when they go (the Configs and Scripts
// pages). Each row keeps a presence on a fixed timeline (t: linear 0..1, shown(): eased), so the
// motion is spread evenly instead of jumping and settling; a removed row keeps its last data
// while it folds.
template <class T>
struct Presence {
    struct Entry {
        T item;
        std::string key;
        float t = 1.f;          // linear progress
        bool gone = false;
        float shown() const { return animation::ease_in_out(t); }   // what to draw with
    };
    static constexpr float kSeconds = 0.32f;   // one row's grow / fold
    std::vector<Entry> rows;
    bool primed = false;   // the first sync shows what's there without animating it in
    int frame = -10;       // the last frame it was drawn: coming back to the page doesn't replay changes
    // Match the rows to `now` (in its order, removed rows staying where they were), then ease.
    template <class KeyFn>
    void sync(const std::vector<T>& now, KeyFn key) {
        int f = ImGui::GetFrameCount();
        if (f > frame + 1) { primed = false; rows.clear(); }
        frame = f;
        std::vector<Entry> next;
        next.reserve(now.size() + rows.size());
        for (const T& it : now) {
            std::string k = key(it);
            Entry e{it, k, primed && !animation::reduced() ? 0.f : 1.f, false};
            for (const Entry& old : rows) if (old.key == k) { e.t = old.t; break; }
            next.push_back(std::move(e));
        }
        // rows that went away fold where they were: after the row that came before them
        for (size_t i = 0; i < rows.size(); i++) {
            const Entry& old = rows[i];
            bool still = false;
            for (const Entry& e : next) if (e.key == old.key) { still = true; break; }
            if (still) continue;
            size_t at = 0;
            for (size_t j = i; j-- > 0;) {
                bool found = false;
                for (size_t m = 0; m < next.size(); m++) if (next[m].key == rows[j].key) { at = m + 1; found = true; break; }
                if (found) break;
            }
            Entry g = old;
            g.gone = true;
            next.insert(next.begin() + (std::ptrdiff_t)std::min(at, next.size()), std::move(g));
        }
        float step = animation::reduced() ? 1.f : animation::dt() * animation::speed() / kSeconds;
        for (Entry& e : next) e.t = e.gone ? std::max(0.f, e.t - step) : std::min(1.f, e.t + step);
        next.erase(std::remove_if(next.begin(), next.end(), [](const Entry& e) { return e.gone && e.t <= 0.f; }), next.end());
        for (const Entry& e : next) if (e.t > 0.f && e.t < 1.f) { animation::moving(); break; }
        rows = std::move(next);
        primed = true;
    }
    // How much of the list is there (the largest presence, eased): 0 empty, 1 settled with rows.
    float presence() const {
        float m = 0.f;
        for (const Entry& e : rows) m = std::max(m, e.shown());
        return m;
    }
};

// A list's empty state, in the list's place. begin() works out the list's height - the folding
// rows plus the empty state weighted by how little of the list is left - clips to it and draws the
// empty state faded by that weight (it comes in while the last row folds away, and goes while the
// first one grows in); the rows follow; end() moves past the list and returns its height. The page
// reports that height to its card (page_row), so the card moves on the same curve as the rows.
struct EmptyState {
    ImVec2 at;
    float height = 0.f;
    void begin(float present, float rows_h, float w, const char* icon, const char* title, const char* hint) {
        using namespace style::literals;
        at = ImGui::GetCursorScreenPos();
        float shown = 1.f - present;
        height = std::round(rows_h + 120_dp * shown);
        ImGui::PushClipRect(at, ImVec2(at.x + w, at.y + height), true);
        if (shown > 0.001f) {
            style::push_fade(shown);
            empty_state(w, icon, title, hint);
            style::pop_fade();
            ImGui::SetCursorScreenPos(at);
        }
    }
    float end() {
        ImGui::PopClipRect();
        ImGui::SetCursorScreenPos(ImVec2(at.x, at.y + height));
        return height;
    }
};

// What the shell remembers between frames. Reset when Tessera shuts down.
struct State {
    // scope menus: requested by a right-click on a tab or subtab, drawn at the window's level
    shell::Tab* scope_tab = nullptr;
    shell::Subtab* scope_sub = nullptr;
    ImVec2 scope_at;
    bool scope_request = false;
    // sidebar: the active pill slides between rows
    shell::Tab* tab_slide_from = nullptr;
    shell::Tab* tab_slide_to = nullptr;
    float tab_slide = 1.f;
    // sidebar folding: where the mouse was when it folded / unfolded, and whether it moved since
    bool was_collapsed = false, fold_moved = true;
    ImVec2 fold_mouse;
    // top bar: the subtab pill slides; the search field
    shell::Tab* sub_slide_tab = nullptr;
    int sub_slide_from = 0, sub_slide_to = 0;
    float sub_slide = 1.f;
    bool search_open = false;       // compact top bar: field expanded over the subtabs
    bool search_focus = false;      // focus the field next frame
    bool search_active = false;     // the field had the focus last frame
    int search_sel = 0;             // keyboard-selected result
    std::string last_search;
    // content: last frame's card heights (masonry), search results, the revealed row
    std::unordered_map<const shell::Group*, float> heights;
    std::unordered_map<std::string, float> search_heights;
    std::vector<shell::RowView> search_items;
    // which rows match the search, kept while the search (and language) stays the same: matching
    // every row every frame would cost milliseconds in a big app
    std::string search_key;
    std::unordered_map<ImGuiID, bool> search_hits;
    shell::RowView flash;           // a result opened from search pulses for a moment
    float flash_t = 0.f;
    bool flash_scroll = false;
    // keyboard and gamepad focus on the open page (Options::navigation)
    bool help_open = false;         // the shortcuts overlay (F1)
    shell::RowView nav_row;         // the focused row
    bool nav_visible = false;       // the ring shows (a key was pressed since the mouse last moved)
    bool nav_scroll = false;        // bring the focused row into view
    // the Configs tab and Settings > Theme
    std::vector<config::Info> config_list, theme_list;
    int config_selected = -1, theme_selected = -1;
    detail::Rescan config_rescan, theme_rescan;
    std::string new_config_name, new_theme_name;
    float delete_armed = 0.f, theme_delete_armed = 0.f, reset_armed = 0.f;
    std::string renaming, rename_to;   // the config being renamed inline, and its new name
    std::string config_menu;           // the config whose "..." menu is open
    std::string config_search;         // the Configs list's filter
    int config_sort = 0;               // 0 newest, 1 name, 2 author (favourites always first)
    Presence<config::Info> config_rows;   // the rows as drawn: growing in, folding away
    // the Scripts tab
    std::vector<scripts::Script> script_list;
    Presence<scripts::Script> script_rows;
    detail::Rescan script_rescan;
    std::string new_script_name, script_menu;
    float script_delete_armed = 0.f;
    std::string editing, edit_text, edit_saved;   // the script in the editor modal: name, buffer, last saved
    bool edit_log = false;             // the editor shows the script's log under the code
    std::string script_search;         // the Scripts list's filter
    int script_sort = 0;               // 0 name, 1 recently changed, 2 on first
    float discard_armed = 0.f;         // closing with unsaved changes: a second close discards
    bool profile_open = false;
};
State& state();

// Open a search result's page, clear the search and pulse the row.
void reveal(shell::RowView row);
void remember_search(const char* query);   // a query that found something, for the recent list
void draw_help();                          // the shortcuts modal (shell::show_help)
// The scope menu (reset / copy / paste) of a tab or one of its subtabs, at the mouse.
void request_scope_menu(shell::Tab* tab, shell::Subtab* sub);
// A card's menu, opened from its header.
void group_menu(shell::Group& g);
// Pieces the Configs and Scripts pages share (configs_page.cpp).
std::string time_ago(int64_t t);       // "5 min ago"
std::string file_size_text(size_t bytes);   // "2.1 KB"
bool name_field_row(const char* id, std::string& name, const char* hint, const char* btn, const char* icon, float w, float extras_w);
float pill(ImVec2 left_center, const char* text, ImVec4 tint, ImDrawList* dl);
// The profile menu (sidebar.cpp), opened from the profile at the bottom of the sidebar.
void profile_menu_popover();

} // namespace shell_ui
} // namespace ts
