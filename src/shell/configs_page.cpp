// The shell's Configs tab: a library of saved configs with their actions in place.
#include "shell_ui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace ts {
using namespace style::literals;
namespace fs = std::filesystem;
namespace shell_ui {

// "5m ago", in the language's words and plural forms
std::string time_ago(int64_t t) { return i18n::ago(t); }

// "2.1 KB"
std::string file_size_text(size_t bytes) {
    char b[32];
    if (bytes < 1024) snprintf(b, sizeof b, "%zu B", bytes);
    else if (bytes < 1024 * 1024) snprintf(b, sizeof b, "%.1f KB", bytes / 1024.0);
    else snprintf(b, sizeof b, "%.1f MB", bytes / (1024.0 * 1024.0));
    return b;
}

// A name field with a primary button after it, leaving extras_w pixels free at the end (for icon
// buttons); true when submitted with a name.
bool name_field_row(const char* id, std::string& name, const char* hint, const char* btn, const char* icon, float w, float extras_w) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = style::metrics().field;
    float bw = std::round(std::max(92_dp, draw::text_size(btn, {.size = style::TextSize::Control}).x + 46_dp));
    float fw = w - bw - 8_dp - extras_w;
    ui::set_next_width(fw);
    bool enter = ui::input(id, &name, hint, true);
    ImGui::SetCursorScreenPos(p + ImVec2(fw + 8_dp, 0));
    ImGui::PushID(id);
    std::string go_id = std::string(btn) + "##go";
    bool go = ui::button(go_id.c_str(), {.icon = icon, .primary = true, .size_px = ImVec2(bw, h)}) || enter;
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    return go && !name.empty();
}

// The empty state of a list: a round icon, a line, a hint.
void empty_state(float w, const char* icon, const char* title, const char* hint) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    ImVec2 c(p.x + w * 0.5f, p.y + 40_dp);
    dl->AddCircleFilled(c, 24_dp, style::col(t.raised));
    draw::icon_at(c, icon, {.color = t.faint, .px = 20_dp, .dl = dl});
    draw::text_in(Box::at(ImVec2(p.x, p.y + 74_dp), ImVec2(w, 18_dp)), title, {.color = t.text, .weight = style::Weight::Bold, .align = draw::Align::Center, .dl = dl});
    draw::text_in(Box::at(ImVec2(p.x, p.y + 94_dp), ImVec2(w, 16_dp)), hint, {.color = t.muted, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});
    ImGui::Dummy(ImVec2(w, 120_dp));
}

// A small tinted pill ("Loaded"); returns its width.
float pill(ImVec2 left_center, const char* text, ImVec4 tint, ImDrawList* dl) {
    const draw::TextOpts o{.color = tint, .size = style::TextSize::Tiny, .weight = style::Weight::Bold, .dl = dl};
    float w = std::round(draw::text_size(text, o).x + 12_dp), h = std::round(18_dp);
    Box b = Box::at(ImVec2(left_center.x, std::round(left_center.y - h * 0.5f)), ImVec2(w, h));
    dl->AddRectFilled(b.min, b.max, style::col(tint, 0.14f), h * 0.5f);
    draw::text_in(b, text, {.color = tint, .size = style::TextSize::Tiny, .weight = style::Weight::Bold, .align = draw::Align::Center, .dl = dl});
    return w;
}

// A row as tall as its function says: the Configs and Scripts pages animate their own height
// (rows growing in and folding away, the empty state), which the extent of what they draw can't
// tell - a folding row is laid out at full size and clipped.
class PageRow : public component::Component<void> {
public:
    explicit PageRow(float (*fn)(float)) : fn_(fn) {}
    float height(float width) const override { (void)width; return h_; }
    component::Layout layout() const override { return component::Layout::Full; }
    void draw(component::Ctx& c) override {
        ImVec2 top = ImGui::GetCursorScreenPos();
        h_ = std::max(1.f, std::round(fn_(c.row.w())));
        ImGui::SetCursorScreenPos(top);
        ImGui::Dummy(ImVec2(c.row.w(), h_));
    }

private:
    float (*fn_)(float);
    float h_ = 120.f;   // until it has drawn once
};

} // namespace shell_ui

std::unique_ptr<component::Base> page_row(float (*fn)(float)) { return std::make_unique<shell_ui::PageRow>(fn); }

float configs_page_ui(float w) {
    using namespace shell_ui;
    State& st = state();
    const style::Colors& t = style::colors();
    if (st.config_rescan.due()) st.config_list = config::list();
    const float top_y = ImGui::GetCursorScreenPos().y;

    // toolbar: new config, then paste / copy as text
    const float ib = style::metrics().field;
    ImVec2 p = ImGui::GetCursorScreenPos();
    if (name_field_row("##newcfg", st.new_config_name, i18n::builtin("ui.new_config_hint"), i18n::builtin("ui.create"), TS_ICON_PLUS, w, ib * 2.f + 16_dp)) {
        if (config::save(st.new_config_name)) st.new_config_name.clear();
    }
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - ib * 2.f - 8_dp, p.y));
    if (ui::icon_button("##paste", TS_ICON_CLIPBOARD_PASTE, {.size = ib / style::dp(1.f), .tooltip = i18n::builtin("ui.paste_config_hint")})) config::import_clipboard();
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - ib, p.y));
    if (ui::icon_button("##copy", TS_ICON_CLIPBOARD_COPY, {.size = ib / style::dp(1.f), .tooltip = i18n::builtin("ui.copy_config_hint")})) config::export_clipboard();
    ImGui::SetCursorScreenPos(ImVec2(p.x, p.y + ib + 12_dp));

    // search and sort, once there's something to look through
    auto author_name = [](const config::Info& i) -> std::string {
        const config::Author* a = config::find_author(i.author);
        return a ? a->name : std::string();
    };
    if (st.config_list.size() > 1) {
        ImVec2 q = ImGui::GetCursorScreenPos();
        const float sort_w = 132_dp;
        ui::set_next_width(w - sort_w - 8_dp);
        ui::input("##cfgsearch", &st.config_search, {.hint = i18n::builtin("ui.search_configs"), .icon = TS_ICON_SEARCH, .clear_button = true});
        ImGui::SetCursorScreenPos(ImVec2(q.x + w - sort_w, q.y));
        ui::set_next_width(sort_w);
        ui::combo("##cfgsort", &st.config_sort, {i18n::builtin("ui.sort_newest"), i18n::builtin("ui.sort_name"), i18n::builtin("ui.sort_author")});
        ImGui::SetCursorScreenPos(ImVec2(q.x, q.y + ib + 10_dp));
    }
    std::vector<config::Info> shown;
    for (const config::Info& i : st.config_list)
        if (st.config_search.empty() || ui::match(i.name + " " + author_name(i), st.config_search) >= 0) shown.push_back(i);
    std::stable_sort(shown.begin(), shown.end(), [&](const config::Info& a, const config::Info& b) {
        if (a.favourite != b.favourite) return a.favourite;   // favourites first
        if (st.config_sort == 1) return a.name < b.name;
        if (st.config_sort == 2) {
            std::string x = author_name(a), y = author_name(b);
            if (x != y) return !x.empty() && (y.empty() || x < y);   // configs without an author last
        }
        return a.modified > b.modified;
    });

    st.config_rows.sync(shown, [](const config::Info& i) { return i.name; });
    const float row = 56_dp;
    float rows_h = 0.f;
    for (const auto& entry : st.config_rows.rows) rows_h += (row + 1_dp) * entry.shown();
    EmptyState empty;
    bool filtered_out = !st.config_list.empty() && shown.empty();
    empty.begin(st.config_rows.presence(), rows_h, w, filtered_out ? TS_ICON_SEARCH_X : TS_ICON_FOLDER_OPEN,
                filtered_out ? i18n::builtin("ui.no_config_matches") : i18n::builtin("ui.no_configs_title"), filtered_out ? "" : i18n::builtin("ui.no_configs"));

    const std::string& loaded = config::current();
    bool dirty = config::dirty();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    st.delete_armed = std::max(0.f, st.delete_armed - animation::dt());
    std::string load_now, save_now, delete_now;
    bool first_row = true;
    for (const auto& entry : st.config_rows.rows) {
        // a row that appears grows in, one that went away folds up (and can't be clicked)
        const config::Info info = entry.item;
        float e = entry.shown();
        bool is_loaded = info.name == loaded && !entry.gone;
        bool renaming = st.renaming == info.name && !entry.gone;
        ImGui::PushID(info.name.c_str());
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
        // the whole row: hover, double-click loads
        ImGui::SetCursorScreenPos(ra);
        ImGui::SetNextItemAllowOverlap();
        ImGui::InvisibleButton("##row", rb.size());
        bool hov = ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenOverlappedByItem) || ui::popover_open("##menu");
        if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) && !renaming) load_now = info.name;
        if (ImGui::IsItemClicked(ImGuiMouseButton_Right) && !entry.gone) { ui::open_popover("##menu"); st.config_menu = info.name; }   // right-click: the same menu
        float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 20.f);
        if (hv > 0.f) dl->AddRectFilled(rb.min, rb.max, style::col(t.hover, 0.45f * hv), style::rounding(style::Shape::Control));

        // the author's picture (or initials), else a file icon; the loaded one gets an accent ring
        Box tile = Box::at(ImVec2(rb.min.x + 10_dp, rb.center().y - 17_dp), ImVec2(34_dp, 34_dp));
        const config::Author* who = config::find_author(info.author);
        if (who && who->avatar.ready()) {
            dl->AddImageRounded(who->avatar.texture(), tile.min, tile.max, ImVec2(0, 0), ImVec2(1, 1), style::col(ImVec4(1, 1, 1, 1)), 17_dp);
        } else if (who && !who->name.empty()) {
            draw::initials(tile.center(), 17_dp, who->name, t.raised, t.muted, 1.f, dl);
        } else {
            draw::fill(tile, is_loaded ? style::with_alpha(t.accent, 0.16f) : t.raised, 9_rd, 1.f, dl);
            draw::icon_in(tile, is_loaded ? TS_ICON_FILE_CHECK : TS_ICON_FILE, {.color = is_loaded ? t.accent_text : t.muted, .px = 16_dp, .dl = dl});
        }
        if (who && is_loaded) dl->AddCircle(tile.center(), 18.5_dp, style::col(t.accent), 0, 1.5_dp);

        // actions on the right: the main one, then the menu
        Box right = Box(ImVec2(rb.max.x - 220_dp, rb.min.y), ImVec2(rb.max.x - 10_dp, rb.max.y));
        Box mb = right.take_right(30_dp).right(30_dp, 30_dp);
        ImGui::SetCursorScreenPos(mb.min);
        if (ui::icon_button("##more", TS_ICON_ELLIPSIS, {.lit = ui::popover_open("##menu"), .flat = true, .size = 30.f, .tooltip = i18n::builtin("ui.more")})) { ui::toggle_popover("##menu"); st.config_menu = info.name; }
        // favourite: a star, always shown on favourites, on hover otherwise
        Box sb = Box::at(ImVec2(mb.min.x - 34_dp, mb.min.y), ImVec2(30_dp, 30_dp));
        mb.min.x = sb.min.x;   // the main button goes left of the star
        float star_vis = info.favourite ? 1.f : hv;
        if (star_vis > 0.01f && !renaming) {
            ImGui::SetCursorScreenPos(sb.min);
            style::push_fade(star_vis);
            if (ui::icon_button("##fav", TS_ICON_STAR, {.lit = info.favourite, .flat = true, .size = 30.f,
                                                        .tooltip = info.favourite ? i18n::builtin("ui.unfavourite") : i18n::builtin("ui.favourite")}))
                config::set_favourite(info.name, !info.favourite);
            style::pop_fade();
        }
        const char* main = nullptr;
        bool primary = false;
        if (is_loaded && dirty) { main = i18n::builtin("ui.save"); primary = true; }
        else if (!is_loaded) main = i18n::builtin("ui.load");
        if (main && !renaming) {
            float bw = std::round(draw::text_size(main, {.size = style::TextSize::Control}).x + 30_dp);
            Box bb = Box::at(ImVec2(mb.min.x - 8_dp - bw, rb.center().y - 15_dp), ImVec2(bw, 30_dp));
            ImGui::SetCursorScreenPos(bb.min);
            float vis = primary ? 1.f : hv;   // Load shows on hover; Save always (there's something to save)
            if (vis > 0.01f) {
                style::push_fade(vis);
                if (ui::button(main, {.primary = primary, .size_px = bb.size()})) { if (primary) save_now = info.name; else load_now = info.name; }
                style::pop_fade();
            }
        }

        // name (or its rename field), state pills, meta line
        float tx = tile.max.x + 12_dp;
        float name_w = mb.min.x - 120_dp - tx;
        if (renaming) {
            ImGui::SetCursorScreenPos(ImVec2(tx, rb.center().y - style::metrics().field * 0.5f));
            ui::set_next_width(std::max(120_dp, mb.min.x - 12_dp - tx));
            static bool focus_once = false;
            if (ImGui::IsWindowAppearing() || !focus_once) { ImGui::SetKeyboardFocusHere(); focus_once = true; }
            bool done = ui::input("##rename", &st.rename_to, info.name.c_str(), true);
            bool active = ImGui::IsItemActive();
            if (done) {
                if (!st.rename_to.empty() && st.rename_to != info.name) config::rename(info.name, st.rename_to);
                st.renaming.clear();
                focus_once = false;
            } else if (!active && !ImGui::IsItemActivated() && ImGui::GetFrameCount() > 2 && (ImGui::IsKeyPressed(ImGuiKey_Escape) || ImGui::IsMouseClicked(ImGuiMouseButton_Left))) {
                st.renaming.clear();
                focus_once = false;
            }
        } else {
            Box lines = Box::at(ImVec2(tx, rb.center().y - 16_dp), ImVec2(std::max(40_dp, name_w), 32_dp));
            Box top = lines.take_top(17_dp, 2_dp);
            const draw::TextOpts name_opts{.color = t.text, .size = style::TextSize::Control, .weight = style::Weight::Bold, .dl = dl};
            float nw = std::min(draw::text_size(info.name.c_str(), name_opts).x, top.w());
            draw::text_in(top.take_left(nw, 8_dp), info.name.c_str(), name_opts);
            if (is_loaded) {
                float pw = pill(ImVec2(top.min.x, top.center().y), i18n::builtin("ui.loaded"), t.accent_text, dl);
                top.take_left(pw, 6_dp);
                if (dirty) pill(ImVec2(top.min.x, top.center().y), i18n::builtin("ui.unsaved"), t.warning, dl);
            }
            std::string meta = time_ago(info.modified) + "  -  " + file_size_text(info.bytes);
            if (who && !who->name.empty()) meta = who->name + (who->detail.empty() ? "" : "  -  " + who->detail) + "  -  " + meta;
            draw::text_in(lines, meta.c_str(), {.color = t.faint, .size = style::TextSize::Tiny, .dl = dl});
        }

        // the menu
        if (ui::begin_popover("##menu", {.width = 230.f, .align = 1.f})) {
            if (ui::menu_item(i18n::builtin("ui.load"), {.icon = TS_ICON_FOLDER_OPEN, .enabled = !is_loaded || dirty})) load_now = info.name;
            if (ui::menu_item(i18n::builtin("ui.save_here"), {.icon = TS_ICON_SAVE})) save_now = info.name;
            if (ui::menu_item(i18n::builtin("ui.rename"), {.icon = TS_ICON_PENCIL})) { st.renaming = info.name; st.rename_to = info.name; }
            if (ui::menu_item(info.favourite ? i18n::builtin("ui.unfavourite") : i18n::builtin("ui.favourite"), {.icon = TS_ICON_STAR, .checked = info.favourite}))
                config::set_favourite(info.name, !info.favourite);
            if (ui::begin_submenu(i18n::builtin("ui.backups"), TS_ICON_HISTORY, 220.f)) {
                std::vector<config::Info> kept = config::backups(info.name);
                if (kept.empty()) ui::menu_item(i18n::builtin("ui.no_backups"), {.enabled = false});
                for (const config::Info& k : kept) {
                    std::string label = time_ago(k.modified) + "##" + std::to_string(k.modified);
                    std::string size = file_size_text(k.bytes);
                    if (ui::menu_item(label.c_str(), {.icon = TS_ICON_FILE_CLOCK, .hint = size.c_str()})) config::restore_backup(info.name, k.modified);
                }
                ui::end_submenu();
            }
            ui::menu_separator();
            bool armed = st.delete_armed > 0.f && st.config_menu == info.name;
            std::string del = std::string(armed ? i18n::builtin("ui.confirm_delete") : i18n::builtin("ui.delete")) + "###delete";
            if (ui::menu_item(del.c_str(), {.icon = TS_ICON_TRASH_2, .danger = true, .keep_open = !armed})) {
                if (armed) { delete_now = info.name; st.delete_armed = 0.f; }
                else { st.delete_armed = 3.f; st.config_menu = info.name; }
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
    if (!load_now.empty()) config::load(load_now);
    if (!save_now.empty()) config::save(save_now);
    if (!delete_now.empty()) config::remove(delete_now);
    return ImGui::GetCursorScreenPos().y - top_y;
}

void configs_footer_ui(float w) {
    using namespace shell_ui;
    State& st = state();
    const style::Colors& t = style::colors();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = std::round(32_dp);
    st.reset_armed = std::max(0.f, st.reset_armed - animation::dt());
    bool armed = st.reset_armed > 0.f;
    const char* label = armed ? i18n::builtin("ui.confirm_reset") : i18n::builtin("ui.reset_all");
    // the width follows the text as it changes, instead of jumping
    float bw = std::round(animation::anim(ImGui::GetID("reset_w"), std::round(draw::text_size(label, {.size = style::TextSize::Control}).x + 52_dp), 16.f));
    char folder[160];
    snprintf(folder, sizeof folder, i18n::builtin("ui.config_folder"), shell::options().config_dir.c_str());
    draw::text_in(Box::at(p, ImVec2(w - bw - 12_dp, h)), folder, {.color = t.muted, .size = style::TextSize::Small});
    ImGui::SetCursorScreenPos(ImVec2(p.x + w - bw, p.y));
    std::string reset_id = std::string(label) + "###reset";   // one id for both texts: the change animates
    if (ui::button(reset_id.c_str(), {.icon = TS_ICON_ROTATE_CCW, .danger = armed, .size_px = ImVec2(bw, h)})) {
        if (armed) { config::reset(); st.reset_armed = 0.f; shell::notify(i18n::builtin("ui.settings_reset"), i18n::builtin("ui.settings_reset_body")); }
        else st.reset_armed = 3.f;
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
}

} // namespace ts
