// The shell's Scripts tab (scripts::enable): the scripts with their switches, and the editor modal.
#include "shell_ui.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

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
    const float log_h = st.edit_log ? std::round(std::min(170_dp, avail.y * 0.35f)) : 0.f;
    ui::code_editor("##code", &st.edit_text, {.language = scripts::options().language, .height = (avail.y - foot - 10_dp - (log_h > 0.f ? log_h + 8_dp : 0.f)) / style::dp(1.f), .cursor_line = &ln, .cursor_column = &col});
    ImDrawList* dl = ImGui::GetWindowDrawList();
    if (log_h > 0.f) {   // the script's log: newest at the bottom, follows new lines
        ImVec2 lp = ImGui::GetCursorScreenPos();
        Box lb = Box::at(lp, ImVec2(avail.x, log_h));
        dl->AddRectFilled(lb.min, lb.max, style::col(t.raised), 8_rd);
        dl->AddRect(lb.min, lb.max, style::col(t.border), 8_rd);
        std::vector<scripts::LogLine> lines = scripts::log_lines(st.editing);
        if (lines.empty()) {
            draw::text_in(lb, i18n::builtin("ui.log_empty"), {.color = t.faint, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});
        } else {
            ImGui::SetCursorScreenPos(lp + ImVec2(8_dp, 6_dp));
            ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
            ImGui::BeginChild("##log", ImVec2(avail.x - 16_dp, log_h - 12_dp), 0, ImGuiWindowFlags_NoBackground);
            ImDrawList* cdl = ImGui::GetWindowDrawList();
            const float lh = std::round(draw::text_size("Ag", {.size = style::TextSize::Small}).y + 4_dp);
            const float lw = ImGui::GetContentRegionAvail().x;
            for (const scripts::LogLine& l : lines) {
                ImVec2 a = ImGui::GetCursorScreenPos();
                char when[16];
                std::time_t tt = (std::time_t)l.time;
                std::tm tmv{};
#if defined(_WIN32)
                localtime_s(&tmv, &tt);
#else
                localtime_r(&tt, &tmv);
#endif
                std::strftime(when, sizeof when, "%H:%M:%S", &tmv);
                ImVec4 c = l.level == scripts::Level::Error ? t.danger : l.level == scripts::Level::Warning ? t.warning : t.text;
                Box r = Box::at(a, ImVec2(lw, lh));
                draw::text_in(r.take_left(62_dp), when, {.color = t.faint, .size = style::TextSize::Small, .dl = cdl});
                draw::text_in(r, l.text.c_str(), {.color = c, .size = style::TextSize::Small, .dl = cdl});
                ImGui::Dummy(ImVec2(lw, lh));
                if (ImGui::IsItemHovered() && draw::text_size(l.text.c_str(), {.size = style::TextSize::Small}).x > r.w()) ui::tooltip(l.text.c_str());
            }
            if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY() - 2.f) ImGui::SetScrollHereY(1.f);
            ImGui::EndChild();
            ImGui::PopStyleVar();
        }
        ImGui::SetCursorScreenPos(ImVec2(lp.x, lb.max.y + 8_dp));
    }
    ImVec2 p = ImGui::GetCursorScreenPos();
    // footer: where the cursor is and whether it's saved, then Revert and Save
    char where[64];
    snprintf(where, sizeof where, i18n::builtin("ui.line_column"), ln, col);
    Box bar = Box::at(p, ImVec2(avail.x, foot));
    Box left = bar;
    draw::text_in(left.take_left(draw::text_size(where, {.size = style::TextSize::Small}).x, 14_dp), where, {.color = t.muted, .size = style::TextSize::Small, .dl = dl});
    if (dirty) left.take_left(pill(ImVec2(left.min.x, left.center().y), i18n::builtin("ui.unsaved"), t.warning, dl), 10_dp);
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
    // Log: show or hide the log; Clear empties it
    size_t logged = scripts::log_lines(st.editing).size();
    std::string log_label = std::string(i18n::builtin("ui.log")) + (logged ? "  " + std::to_string(logged) : std::string());
    float lw = std::round(draw::text_size(log_label.c_str(), {.size = style::TextSize::Control}).x + 52_dp);
    float lx = bar.max.x - sw - 8_dp - rw - 16_dp - lw;
    ImGui::SetCursorScreenPos(ImVec2(lx, bar.min.y));
    if (ui::button((log_label + "###log").c_str(), {.icon = TS_ICON_SCROLL_TEXT, .size_px = ImVec2(lw, foot)})) st.edit_log = !st.edit_log;
    if (st.edit_log && logged) {
        ImGui::SetCursorScreenPos(ImVec2(lx - 8_dp - foot, bar.min.y));
        if (ui::icon_button("##clearlog", TS_ICON_ERASER, {.flat = true, .size = foot / style::dp(1.f), .tooltip = i18n::builtin("ui.clear_log")})) scripts::clear_log(st.editing);
    }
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

    // search and sort, once there's something to look through
    if (st.script_list.size() > 1) {
        ImVec2 q = ImGui::GetCursorScreenPos();
        const float sort_w = 150_dp;
        ui::set_next_width(w - sort_w - 8_dp);
        ui::input("##scrsearch", &st.script_search, {.hint = i18n::builtin("ui.search_scripts"), .icon = TS_ICON_SEARCH, .clear_button = true});
        ImGui::SetCursorScreenPos(ImVec2(q.x + w - sort_w, q.y));
        ui::set_next_width(sort_w);
        ui::combo("##scrsort", &st.script_sort, {i18n::builtin("ui.sort_name"), i18n::builtin("ui.sort_changed"), i18n::builtin("ui.sort_on_first")});
        ImGui::SetCursorScreenPos(ImVec2(q.x, q.y + style::metrics().field + 10_dp));
    }
    std::vector<scripts::Script> shown;
    for (const scripts::Script& s : st.script_list)
        if (st.script_search.empty() || ui::match(s.name + " " + s.title + " " + s.author + " " + s.description, st.script_search) >= 0) shown.push_back(s);
    std::stable_sort(shown.begin(), shown.end(), [&](const scripts::Script& a, const scripts::Script& b) {
        if (a.folder != b.folder) return a.folder < b.folder;   // the folder itself, then its subfolders
        if (st.script_sort == 2 && a.enabled != b.enabled) return a.enabled;
        if (st.script_sort == 1 && a.modified != b.modified) return a.modified > b.modified;
        return a.name < b.name;
    });
    st.script_rows.sync(shown, [](const scripts::Script& s) { return s.name; });
    const float folder_h = 30_dp;
    float rows_h = 0.f;
    {
        std::string last;
        for (const auto& entry : st.script_rows.rows) {
            if (!entry.item.folder.empty() && entry.item.folder != last) rows_h += folder_h * entry.shown();
            last = entry.item.folder;
            rows_h += ((entry.item.error.empty() ? 56_dp : 64_dp) + 1_dp) * entry.shown();
        }
    }
    EmptyState empty;
    bool filtered_out = !st.script_list.empty() && shown.empty();
    empty.begin(st.script_rows.presence(), rows_h, w, filtered_out ? TS_ICON_SEARCH_X : TS_ICON_FILE_CODE,
                filtered_out ? i18n::builtin("ui.no_script_matches") : i18n::builtin("ui.no_scripts_title"), filtered_out ? "" : i18n::builtin("ui.no_scripts"));
    ImDrawList* dl = ImGui::GetWindowDrawList();
    st.script_delete_armed = std::max(0.f, st.script_delete_armed - animation::dt());
    std::string edit_now, delete_now, log_now;
    bool first_row = true;
    std::string last_folder;
    for (const auto& entry : st.script_rows.rows) {
        // a row that appears grows in, one that went away folds up (and can't be clicked)
        const scripts::Script s = entry.item;
        float e = entry.shown();
        if (!s.folder.empty() && s.folder != last_folder) {   // a subfolder's header
            ImVec2 fa = ImGui::GetCursorScreenPos();
            Box fb = Box::at(fa, ImVec2(w, folder_h * e));
            style::push_fade(e);
            Box fl = fb;
            fl.min.x += 12_dp;
            draw::icon_in(fl.take_left(16_dp, 8_dp), TS_ICON_FOLDER, {.color = t.muted, .px = 14_dp, .dl = dl});
            draw::text_in(fl, s.folder.c_str(), {.color = t.muted, .size = style::TextSize::Small, .weight = style::Weight::Bold, .dl = dl});
            style::pop_fade();
            ImGui::SetCursorScreenPos(ImVec2(fa.x, fa.y + std::round(folder_h * e)));
            first_row = true;
        }
        last_folder = s.folder;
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
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !entry.gone) ui::open_popover("##menu");   // right-click: the same menu
        if (!s.description.empty() && ImGui::IsItemHovered() && !ui::popover_open("##menu")) ui::tooltip(s.description.c_str());
        float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 20.f);
        if (hv > 0.f) dl->AddRectFilled(rb.min, rb.max, style::col(t.hover, 0.45f * hv), style::rounding(style::Shape::Control));

        float on = animation::anim(ImGui::GetID("on"), s.enabled ? 1.f : 0.f, 16.f);
        Box tile = Box::at(ImVec2(rb.min.x + 10_dp, rb.center().y - 17_dp), ImVec2(34_dp, 34_dp));
        draw::fill(tile, style::mix(t.raised, style::with_alpha(t.accent, 0.16f), on), 9_rd, 1.f, dl);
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
        // the name it gives itself, else its file name; the file name follows, faint
        std::string file = s.name.substr(s.folder.empty() ? 0 : s.folder.size() + 1);
        std::string ext = s.path.substr(std::min(s.path.size(), s.path.find_last_of('.')));
        const std::string& shown_name = s.title.empty() ? file : s.title;
        std::string after = s.title.empty() ? ext : file + ext;
        float nw = std::min(draw::text_size(shown_name.c_str(), name_opts).x, top.w());
        draw::text_in(top.take_left(nw, 5_dp), shown_name.c_str(), name_opts);
        draw::text_in(top, after.c_str(), {.color = t.faint, .size = style::TextSize::Control, .dl = dl});
        std::string meta;
        if (!s.author.empty()) { char by[128]; snprintf(by, sizeof by, i18n::builtin("ui.by_author"), s.author.c_str()); meta += std::string(by) + "  -  "; }
        if (!s.version.empty()) meta += "v" + s.version + "  -  ";
        meta += time_ago(s.modified) + "  -  " + file_size_text(s.bytes);
        if (size_t logged = scripts::log_lines(s.name).size()) { char n[64]; snprintf(n, sizeof n, i18n::builtin("ui.log_count"), (int)logged); meta += std::string("  -  ") + n; }
        draw::text_in(lines.take_top(14_dp, 2_dp), meta.c_str(), {.color = t.faint, .size = style::TextSize::Tiny, .dl = dl});
        if (err) draw::text_in(lines, s.error.c_str(), {.color = t.danger, .size = style::TextSize::Tiny, .dl = dl});

        if (ui::begin_popover("##menu", {.width = 210.f, .align = 1.f})) {
            if (ui::menu_item(i18n::builtin("ui.edit"), {.icon = TS_ICON_PENCIL})) edit_now = s.name;
            if (ui::menu_item(i18n::builtin("ui.show_log"), {.icon = TS_ICON_SCROLL_TEXT})) log_now = s.name;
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
    if (!log_now.empty()) { script_editor_open(log_now); st.edit_log = true; }
    script_editor();
    return h;
}

} // namespace ts
