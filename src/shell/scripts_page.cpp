// The shell's Scripts tab (scripts::enable): the scripts with their switches, and the editor modal.
#include "shell_ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ts {
using namespace style::literals;
namespace shell_ui {

static const char* const kScriptEditor = "##ts_script_editor";

static void script_editor_open(const std::string& name) {
    State& st = state();
    st.editing = name;
    st.edit_text = st.edit_saved = scripts::read(name);
    st.discard_armed = 0.f;
    ui::open_modal(kScriptEditor);
}

static void script_editor() {
    State& st = state();
    const style::Colors& t = style::colors();
    bool dirty = st.edit_text != st.edit_saved;
    st.discard_armed = std::max(0.f, st.discard_armed - animation::dt());
    std::string title = st.editing;
    const std::vector<scripts::Script> list = st.script_list;
    std::string path;
    for (const scripts::Script& s : list) if (s.name == st.editing) path = s.path;
    auto on_close = [&st]() {
        if (st.edit_text == st.edit_saved || st.discard_armed > 0.f) return true;
        st.discard_armed = 3.f;   // a second close within 3 s discards
        shell::notify(i18n::builtin("ui.unsaved_script"), i18n::builtin("ui.unsaved_script_body"), shell::Toast::Warning, 3.f);
        return false;
    };
    if (!ui::begin_modal(kScriptEditor, {.title = title.c_str(), .subtitle = path.c_str(), .icon = TS_ICON_FILE_CODE, .on_close = on_close})) return;
    const float foot = std::round(style::metrics().field);
    ImVec2 avail = ImGui::GetContentRegionAvail();
    int ln = 1, col = 1;
    ui::code_editor("##code", &st.edit_text, {.language = scripts::options().language, .height = (avail.y - foot - 10_dp) / style::dp(1.f), .cursor_line = &ln, .cursor_column = &col});
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    // footer: where the cursor is and whether it's saved, then Revert and Save
    char where[64];
    snprintf(where, sizeof where, i18n::builtin("ui.line_column"), ln, col);
    Box bar = Box::at(p, ImVec2(avail.x, foot));
    Box left = bar;
    draw::text_in(left.take_left(draw::text_size(where, {.size = style::TextSize::Small}).x, 14_dp), where, {.color = t.muted, .size = style::TextSize::Small, .dl = dl});
    if (dirty) pill(ImVec2(left.min.x, left.center().y), i18n::builtin("ui.unsaved"), t.warning, dl);
    const char* save = i18n::builtin("ui.save");
    float sw = std::round(draw::text_size(save, {.size = style::TextSize::Control}).x + 52_dp);
    const char* revert = i18n::builtin("ui.revert");
    float rw = std::round(draw::text_size(revert, {.size = style::TextSize::Control}).x + 52_dp);
    bool do_save = ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S);
    ImGui::SetCursorScreenPos(ImVec2(bar.max.x - sw, bar.min.y));
    ImGui::BeginDisabled(!dirty);
    if (ui::button(save, {.icon = TS_ICON_SAVE, .primary = true, .size_px = ImVec2(sw, foot)})) do_save = true;
    ImGui::SetCursorScreenPos(ImVec2(bar.max.x - sw - 8_dp - rw, bar.min.y));
    if (ui::button(revert, {.icon = TS_ICON_UNDO_2, .size_px = ImVec2(rw, foot)})) st.edit_text = st.edit_saved;
    ImGui::EndDisabled();
    if (do_save && dirty) {
        if (scripts::write(st.editing, st.edit_text)) {
            st.edit_saved = st.edit_text;
            shell::notify(st.editing, i18n::builtin("ui.script_saved"), shell::Toast::Success, 2.f);
        } else shell::notify(i18n::builtin("ui.script_save_failed"), st.editing, shell::Toast::Error);
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(avail.x, foot));
    ui::end_modal();
}

} // namespace shell_ui

// scripts::edit(): open the editor on the next frame the page draws
void scripts_open_editor(std::string_view name) {
    shell_ui::State& st = shell_ui::state();
    st.script_rescan = {};
    st.script_list = scripts::list();
    shell_ui::script_editor_open(std::string(name));
}

float scripts_page_ui(float w) {
    using namespace shell_ui;
    State& st = state();
    const style::Colors& t = style::colors();
    if (st.script_rescan.due()) st.script_list = scripts::list();
    const float top_y = ImGui::GetCursorScreenPos().y;

    ImVec2 p = ImGui::GetCursorScreenPos();
    if (name_field_row("##newscript", st.new_script_name, i18n::builtin("ui.new_script_hint"), i18n::builtin("ui.new_script"), TS_ICON_PLUS, w, 0.f)) {
        std::string name = st.new_script_name;
        if (scripts::create(name)) { st.new_script_name.clear(); st.script_rescan = {}; st.script_list = scripts::list(); script_editor_open(name); }
        else shell::notify(i18n::builtin("ui.script_create_failed"), name, shell::Toast::Error);
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + style::metrics().field + 12_dp));

    st.script_rows.sync(st.script_list, [](const scripts::Script& s) { return s.name; });
    float rows_h = 0.f;
    for (const auto& entry : st.script_rows.rows) rows_h += ((entry.item.error.empty() ? 56_dp : 64_dp) + 1_dp) * entry.shown();
    EmptyState empty;
    empty.begin(st.script_rows.presence(), rows_h, w, TS_ICON_FILE_CODE, i18n::builtin("ui.no_scripts_title"), i18n::builtin("ui.no_scripts"));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    st.script_delete_armed = std::max(0.f, st.script_delete_armed - animation::dt());
    std::string edit_now, delete_now;
    bool first_row = true;
    for (const auto& entry : st.script_rows.rows) {
        // a row that appears grows in, one that went away folds up (and can't be clicked)
        const scripts::Script s = entry.item;
        float e = entry.shown();
        bool err = !s.error.empty();
        const float row = err ? 64_dp : 56_dp;
        ImGui::PushID(s.name.c_str());
        ImVec2 ra = ImGui::GetCursorScreenPos();
        Box rb = Box::at(ra, ImVec2(w, row));
        bool folding = e < 1.f;
        if (folding) {
            ImGui::PushClipRect(ra, ImVec2(ra.x + w, ra.y + (row + 1_dp) * e), true);
            style::push_fade(e);
        }
        if (entry.gone) ImGui::BeginDisabled();
        if (!first_row) dl->AddLine(ImVec2(rb.min.x + 8_dp, rb.min.y - 1.f), ImVec2(rb.max.x - 8_dp, rb.min.y - 1.f), style::col(t.border));
        first_row = false;
        ImGui::SetCursorScreenPos(ra);
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##row", rb.size());
        bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) || ui::popover_open("##menu");
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) edit_now = s.name;
        float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 20.f);
        if (hv > 0.f) dl->AddRectFilled(rb.min, rb.max, style::col(t.hover, 0.45f * hv), style::rounding(style::Shape::Control));

        float on = animation::anim(ImGui::GetID("on"), s.enabled ? 1.f : 0.f, 16.f);
        Box tile = Box::at(ImVec2(rb.min.x + 10_dp, rb.center().y - 17_dp), ImVec2(34_dp, 34_dp));
        draw::fill(tile, style::mix(t.raised, style::with_alpha(t.accent, 0.16f), on), 9_dp, 1.f, dl);
        draw::icon_in(tile, err ? TS_ICON_TRIANGLE_ALERT : TS_ICON_FILE_CODE, {.color = err ? t.danger : style::mix(t.muted, t.accent_text, on), .px = 16_dp, .dl = dl});

        // right: switch, menu, edit
        Box right(ImVec2(rb.max.x - 200_dp, rb.min.y), ImVec2(rb.max.x - 10_dp, rb.max.y));
        Box sw = right.take_right(36_dp, 10_dp);
        ImGui::SetCursorScreenPos(ImVec2(sw.min.x, rb.center().y - style::metrics().row * 0.5f));
        bool en = s.enabled;
        ui::set_next_width(36_dp);
        if (ui::toggle("##on", &en)) scripts::set_enabled(s.name, en);
        ui::tooltip(en ? i18n::builtin("ui.script_turn_off") : i18n::builtin("ui.script_turn_on"));
        Box mb = right.take_right(30_dp, 4_dp).right(30_dp, 30_dp);
        ImGui::SetCursorScreenPos(mb.min);
        if (ui::icon_button("##more", TS_ICON_ELLIPSIS, {.lit = ui::popover_open("##menu"), .flat = true, .size = 30.f, .tooltip = i18n::builtin("ui.more")})) ui::toggle_popover("##menu");
        Box eb = right.take_right(30_dp).right(30_dp, 30_dp);
        ImGui::SetCursorScreenPos(eb.min);
        if (ui::icon_button("##edit", TS_ICON_PENCIL, {.flat = true, .size = 30.f, .tooltip = i18n::builtin("ui.edit")})) edit_now = s.name;

        // name, extension, meta or error
        float tx = tile.max.x + 12_dp;
        Box lines = Box::at(ImVec2(tx, rb.center().y - (err ? 22_dp : 16_dp)), ImVec2(std::max(40_dp, eb.min.x - 12_dp - tx), err ? 44_dp : 32_dp));
        Box top = lines.take_top(17_dp, 2_dp);
        const draw::TextOpts name_opts{.color = t.text, .size = style::TextSize::Control, .weight = style::Weight::Bold, .dl = dl};
        float nw = std::min(draw::text_size(s.name.c_str(), name_opts).x, top.w());
        draw::text_in(top.take_left(nw, 3_dp), s.name.c_str(), name_opts);
        std::string ext = s.path.size() > s.name.size() ? s.path.substr(s.path.find_last_of('.')) : std::string();
        draw::text_in(top, ext.c_str(), {.color = t.faint, .size = style::TextSize::Control, .dl = dl});
        std::string meta = time_ago(s.modified) + "  -  " + file_size_text(s.bytes);
        draw::text_in(lines.take_top(14_dp, 2_dp), meta.c_str(), {.color = t.faint, .size = style::TextSize::Tiny, .dl = dl});
        if (err) draw::text_in(lines, s.error.c_str(), {.color = t.danger, .size = style::TextSize::Tiny, .dl = dl});

        if (ui::begin_popover("##menu", {.width = 210.f, .align = 1.f})) {
            if (ui::menu_item(i18n::builtin("ui.edit"), {.icon = TS_ICON_PENCIL})) edit_now = s.name;
            ui::menu_separator();
            bool armed = st.script_delete_armed > 0.f && st.script_menu == s.name;
            std::string del = std::string(armed ? i18n::builtin("ui.confirm_delete") : i18n::builtin("ui.delete")) + "###delete";
            if (ui::menu_item(del.c_str(), {.icon = TS_ICON_TRASH_2, .danger = true, .keep_open = !armed})) {
                if (armed) { delete_now = s.name; st.script_delete_armed = 0.f; }
                else { st.script_delete_armed = 3.f; st.script_menu = s.name; }
            }
            ui::end_popover();
        }
        if (entry.gone) ImGui::EndDisabled();
        if (folding) {
            style::pop_fade();
            ImGui::PopClipRect();
        }
        ImGui::PopID();
        ImGui::SetCursorScreenPos(ImVec2(ra.x, ra.y + std::round((row + 1_dp) * e)));
    }
    empty.end();
    if (!delete_now.empty()) { scripts::remove(delete_now); st.script_rescan = {}; st.script_list = scripts::list(); }
    float h = ImGui::GetCursorScreenPos().y - top_y;
    if (!edit_now.empty()) script_editor_open(edit_now);
    script_editor();
    return h;
}

} // namespace ts
