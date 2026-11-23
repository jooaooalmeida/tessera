// The built-in shell's own state and the pieces its files share. The shell is drawn from the public
// API only (ground rule 2): this header sees nothing but tessera/tessera.h.
#pragma once
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <string>
#include <unordered_map>
#include <vector>

namespace ts {
namespace shell_ui {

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
    shell::RowView flash;           // a result opened from search pulses for a moment
    float flash_t = 0.f;
    bool flash_scroll = false;
    // Settings > Configs and Theme
    std::vector<config::Info> config_list, theme_list;
    int config_selected = -1, theme_selected = -1;
    detail::Rescan config_rescan, theme_rescan;
    std::string new_config_name, new_theme_name;
    float delete_armed = 0.f, theme_delete_armed = 0.f;
};
State& state();

// Open a search result's page, clear the search and pulse the row.
void reveal(shell::RowView row);
// The scope menu (reset / copy / paste) of a tab or one of its subtabs, at the mouse.
void request_scope_menu(shell::Tab* tab, shell::Subtab* sub);
// A card's menu, opened from its header.
void group_menu(shell::Group& g);

} // namespace shell_ui
} // namespace ts
