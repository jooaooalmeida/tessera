// The shortcuts overlay (Options::help, F1): the menu's keys, keyboard and gamepad navigation, and
// every key the app has bound.
#include "shell_ui.h"

#include <string>

namespace ts {
using namespace style::literals;

void shell::show_help() {
    if (shell::options().help) ui::open_modal("##tessera_help");
}

namespace shell_ui {

static void help_section(const char* title, const char* id, std::initializer_list<std::pair<std::string, std::string>> rows) {
    if (!ui::begin_section(title)) return;
    if (ui::begin_table(id, {i18n::builtin("ui.help.action"), i18n::builtin("ui.help.keys")}, {.resizable = false})) {
        for (const auto& r : rows) ui::table_row({r.second.c_str(), r.first.c_str()});
        ui::end_table();
    }
    ui::end_section();
}

void draw_help() {
    if (!ui::begin_modal("##tessera_help", {.title = i18n::builtin("ui.help"), .icon = TS_ICON_KEYBOARD, .size = ImVec2(520.f, 0.f)})) return;
    auto b = [](const char* k) { return std::string(i18n::builtin(k)); };
    std::string mod = input::key_name(Keybind(ImGuiKey_None, BindMode::Hold, ImGuiMod_Ctrl));   // "Ctrl+" or "Cmd+"
    Var<Keybind> menu_key = settings::get<Keybind>("settings.interface.menu_key");
    std::string menu = menu_key.valid() ? input::key_name(menu_key.value()) : "Insert";
    const shell::Options& o = shell::options();
    help_section(i18n::builtin("ui.help_menu"), "##h_menu", {
        {menu, b("ui.help.toggle_menu")},
        {mod + "F", b("ui.help.search")},
        {mod + "Z", b("ui.help.undo")},
        {mod + "Y / " + mod + "Shift+Z", b("ui.help.redo")},
        {o.configs ? mod + "S" : std::string("-"), b("ui.help.save")},
        {"F1", b("ui.help.help")},
    });
    if (o.navigation) {
        help_section(i18n::builtin("ui.help_navigation"), "##h_nav", {
            {"Up / Down, Tab", b("ui.help.move")},
            {"Left / Right", b("ui.help.change")},
            {"Enter, Space", b("ui.help.press")},
            {mod + "Tab / " + mod + "Shift+Tab", b("ui.help.tabs")},
        });
        help_section(i18n::builtin("ui.help_gamepad"), "##h_pad", {
            {"D-pad, LS", b("ui.help.move") + ", " + b("ui.help.change")},
            {"Pad A", b("ui.help.press")},
            {"Pad B", b("ui.help.back")},
            {"LB / RB", b("ui.help.tabs")},
            {"LT / RT", b("ui.help.subtabs")},
        });
    }
    if (ui::begin_section(i18n::builtin("ui.help_app"))) {
        std::vector<input::Bind> binds = input::binds();
        if (binds.empty()) {
            draw::text(ImGui::GetCursorScreenPos(), i18n::builtin("ui.help.none"), {.color = style::colors().muted});
            ImGui::Dummy(ImVec2(1.f, 20_dp));
        } else if (ui::begin_table("##h_app", {i18n::builtin("ui.help.action"), i18n::builtin("ui.help.keys")}, {.resizable = false})) {
            for (const input::Bind& bd : binds) ui::table_row({bd.label.c_str(), bd.key.c_str()});
            ui::end_table();
        }
        ui::end_section();
    }
    ui::end_modal();
}

} // namespace shell_ui
} // namespace ts
