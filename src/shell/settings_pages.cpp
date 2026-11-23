// The shell's Settings pages: the config and theme libraries, actions, presets.
#include "shell_ui.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <filesystem>

namespace ts {
using namespace style::literals;
namespace fs = std::filesystem;

// A Settings button: label, icon, pixel size (layouts here compute their own).
static bool page_button(const char* id, const char* icon, const char* label, ImVec2 size, bool primary = false, bool danger = false) {
    std::string full = std::string(label) + id;
    return ui::button(full.c_str(), {.icon = icon, .primary = primary, .danger = danger, .size_px = size});
}

static std::string ago(int64_t t) {
    int64_t now = std::chrono::duration_cast<std::chrono::seconds>(fs::file_time_type::clock::now().time_since_epoch()).count();
    int64_t d = std::max<int64_t>(0, now - t);
    char b[48];
    if (d < 60) return i18n::builtin("ui.just_now");
    if (d < 3600) snprintf(b, sizeof b, i18n::builtin("ui.minutes_ago"), (long long)(d / 60));
    else if (d < 86400) snprintf(b, sizeof b, i18n::builtin("ui.hours_ago"), (long long)(d / 3600));
    else snprintf(b, sizeof b, i18n::builtin("ui.days_ago"), (long long)(d / 86400));
    return b;
}

// A list of saved files; returns the index double-clicked (or -1).
static int file_list(const char* id, std::vector<config::Info>& list, int& selected, const std::string& loaded, bool dirty, float w, int max_rows, const char* empty_msg, const char* icon) {
    shell_ui::State& st = shell_ui::state();
    const style::Colors& t = style::colors();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float row = 40_dp;
    int n = (int)list.size();
    float h = std::max(1, std::min(n, max_rows)) * (row + 2_dp) + 6_dp;
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddRectFilled(p, p + ImVec2(w, h), style::col(t.raised), 8_dp);
    dl->AddRect(p, p + ImVec2(w, h), style::col(t.border), 8_dp);
    int dbl_index = -1;
    if (n == 0) {
        draw::text_in(Box::at(p, ImVec2(w, h)), empty_msg, {.color = t.faint, .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});
        ImGui::Dummy(ImVec2(w, h));
        return -1;
    }
    ImGui::SetCursorScreenPos(p + ImVec2(3_dp, 3_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 2_dp));
    ImGui::BeginChild(id, ImVec2(w - 6_dp, h - 6_dp), 0, ImGuiWindowFlags_NoBackground);
    ImDrawList* cdl = ImGui::GetWindowDrawList();
    float rw = w - 6_dp - (n > max_rows ? 10_dp : 0.f);
    for (int i = 0; i < n; i++) {
        const config::Info& info = list[i];
        ImGui::PushID(i);
        ImVec2 ra = ImGui::GetCursorScreenPos();
        if (ImGui::InvisibleButton("##r", ImVec2(rw, row))) { selected = i; st.delete_armed = st.theme_delete_armed = 0.f; }
        bool dbl = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        bool sel = selected == i;
        bool is_loaded = info.name == loaded;
        float rh = animation::anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
        float rs = animation::anim(ImGui::GetID("s"), sel ? 1.f : 0.f, 18.f);
        if (rs > 0.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, row), style::col(t.accent, 0.13f * rs), 6_dp);
        if (rh > 0.f) cdl->AddRectFilled(ra, ra + ImVec2(rw, row), style::col(t.hover, 0.5f * rh * (1.f - rs)), 6_dp);
        draw::icon_at(ra + ImVec2(18_dp, row * 0.5f), is_loaded ? TS_ICON_FILE_CHECK : icon, {.color = is_loaded ? t.accent_text : t.muted, .px = 16_dp, .dl = cdl});
        Box lines = Box::at(ra + ImVec2(36_dp, 5_dp), ImVec2(rw - 60_dp, 30_dp));
        draw::text_in(lines.take_top(16_dp, 1_dp), info.name.c_str(), {.color = style::mix(t.text, t.accent_text, rs), .size = style::TextSize::Control, .dl = cdl});
        char meta[96];
        snprintf(meta, sizeof meta, i18n::builtin("ui.file_meta"), ago(info.modified).c_str(), info.bytes);
        draw::text_in(lines, meta, {.color = t.faint, .size = style::TextSize::Tiny, .dl = cdl});
        if (is_loaded && dirty) cdl->AddCircleFilled(ImVec2(ra.x + rw - 14_dp, ra.y + row * 0.5f), 3_dp, style::col(t.warning));
        if (dbl) dbl_index = i;
        ImGui::PopID();
    }
    ImGui::EndChild();
    ImGui::PopStyleVar();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    return dbl_index;
}

void config_list_ui(float w) {
    shell_ui::State& st = shell_ui::state();
    if (st.config_rescan.due()) st.config_list = config::list();
    int dbl = file_list("##cfgs", st.config_list, st.config_selected, config::current(), config::dirty(), w, 6, i18n::builtin("ui.no_configs"), TS_ICON_FILE);
    if (dbl >= 0) config::load(st.config_list[(size_t)dbl].name);
}

// name field + primary button on one row; returns true when submitted
static bool name_row(const char* id, std::string& name, const char* hint, const char* btn, float w) {
    ImVec2 p = ImGui::GetCursorScreenPos();
    const float h = 32_dp, bw = std::max(84_dp, draw::text_size(btn, {.size = style::TextSize::Control}).x + 44_dp);
    float fw = w - bw - 8_dp;
    ImGui::SetCursorScreenPos(p);
    ui::set_next_width(fw);
    bool enter = ui::input(id, &name, hint, true);
    ImGui::SetCursorScreenPos(p + ImVec2(fw + 8_dp, 0));
    ImGui::PushID(id);
    std::string go_id = std::string(btn) + "##go";
    bool go = ui::button(go_id.c_str(), {.icon = TS_ICON_PLUS, .primary = true, .size_px = ImVec2(bw, h)}) || enter;
    ImGui::PopID();
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
    return go && !name.empty();
}

void new_config_ui(float w) {
    shell_ui::State& st = shell_ui::state();
    if (name_row("##newname", st.new_config_name, i18n::builtin("ui.new_config_hint"), i18n::builtin("ui.create"), w)) {
        if (config::save(st.new_config_name)) { st.new_config_name.clear(); st.config_selected = 0; }
    }
}

void actions_ui(float w) {
    shell_ui::State& st = shell_ui::state();
    const style::Colors& t = style::colors();
    bool has_sel = st.config_selected >= 0 && st.config_selected < (int)st.config_list.size();
    std::string sel = has_sel ? st.config_list[(size_t)st.config_selected].name : std::string();
    const float h = 34_dp, gap = 8_dp;
    float half = (w - gap) * 0.5f;
    ImVec2 p = ImGui::GetCursorScreenPos();

    ImDrawList* dl = ImGui::GetWindowDrawList();
    const char* target = has_sel ? sel.c_str() : i18n::builtin("ui.select_config");
    Box sel_lines = Box::at(p, ImVec2(w, 36_dp));
    draw::text_in(sel_lines.take_top(16_dp, 2_dp), i18n::builtin("ui.selected"), {.color = t.faint, .size = style::TextSize::Small, .dl = dl});
    draw::text_in(sel_lines, target, {.color = has_sel ? t.text : t.faint, .weight = style::Weight::Bold, .dl = dl});
    p.y += 46_dp;

    if (!has_sel) ImGui::BeginDisabled();
    ImGui::SetCursorScreenPos(p);
    if (page_button("##load", TS_ICON_FOLDER_OPEN, i18n::builtin("ui.load"), ImVec2(half, h), true)) config::load(sel);
    ImGui::SetCursorScreenPos(p + ImVec2(half + gap, 0));
    if (page_button("##save", TS_ICON_SAVE, i18n::builtin("ui.save"), ImVec2(half, h))) config::save(sel);
    p.y += h + gap;
    st.delete_armed = std::max(0.f, st.delete_armed - animation::dt());
    bool armed = st.delete_armed > 0.f;
    ImGui::SetCursorScreenPos(p);
    if (page_button("##del", TS_ICON_TRASH_2, armed ? i18n::builtin("ui.confirm_delete") : i18n::builtin("ui.delete"), ImVec2(w, h), false, armed)) {
        if (armed) { config::remove(sel); st.config_selected = -1; st.delete_armed = 0.f; }
        else st.delete_armed = 3.f;
    }
    if (!has_sel) ImGui::EndDisabled();
    p.y += h + gap + 6_dp;

    dl->AddLine(ImVec2(p.x, p.y - 4_dp), ImVec2(p.x + w, p.y - 4_dp), style::col(t.border));
    p.y += 6_dp;
    ImGui::SetCursorScreenPos(p);
    if (page_button("##exp", TS_ICON_CLIPBOARD_COPY, i18n::builtin("ui.copy"), ImVec2(half, h))) config::export_clipboard();
    ui::tooltip(ImGui::IsItemHovered(), "##exp", i18n::builtin("ui.copy_config_hint"));
    ImGui::SetCursorScreenPos(p + ImVec2(half + gap, 0));
    if (page_button("##imp", TS_ICON_CLIPBOARD_PASTE, i18n::builtin("ui.paste"), ImVec2(half, h))) config::import_clipboard();
    ui::tooltip(ImGui::IsItemHovered(), "##imp", i18n::builtin("ui.paste_config_hint"));
    p.y += h + gap;
    ImGui::SetCursorScreenPos(p);
    if (page_button("##reset", TS_ICON_ROTATE_CCW, i18n::builtin("ui.reset_all"), ImVec2(w, h))) { config::reset(); shell::notify(i18n::builtin("ui.settings_reset"), i18n::builtin("ui.settings_reset_body")); }
    p.y += h;
    ImGui::SetCursorScreenPos(p - ImVec2(0, 1));
    ImGui::Dummy(ImVec2(w, 1));
}

// --- theme presets --------------------------------------------------------------------------
static ImVec4 rgb(uint32_t v, float a = 1.f) { return ImVec4(((v >> 16) & 0xFF) / 255.f, ((v >> 8) & 0xFF) / 255.f, (v & 0xFF) / 255.f, a); }

// The palette settings of one mode, in this order (their ids: settings.theme.<dark_|light_><id>).
enum { PageBg, PageSidebar, PageSurface, PageRaised, PageHover, PageBorder, PageText, PageMuted, PageFaint, PageCount };
static const char* const kPaletteIds[PageCount] = {"bg", "sidebar", "surface", "raised", "hover", "border", "text", "muted", "faint"};
static Var<ImVec4> palette_var(bool dark, int i) { return settings::get<ImVec4>(std::string("settings.theme.") + (dark ? "dark_" : "light_") + kPaletteIds[i]); }

struct Preset { const char* key; bool dark; ImVec4 c[PageCount]; };
static const std::vector<Preset>& presets() {
    static std::vector<Preset> list;
    if (!list.empty()) return list;
    auto make = [](const char* key, bool dark, uint32_t sb, uint32_t bg, uint32_t sf, uint32_t rs, uint32_t hv, ImVec4 bd, uint32_t tx, uint32_t mu, uint32_t fa) {
        Preset p{key, dark, {}};
        p.c[PageSidebar] = rgb(sb); p.c[PageBg] = rgb(bg); p.c[PageSurface] = rgb(sf); p.c[PageRaised] = rgb(rs); p.c[PageHover] = rgb(hv);
        p.c[PageBorder] = bd; p.c[PageText] = rgb(tx); p.c[PageMuted] = rgb(mu); p.c[PageFaint] = rgb(fa);
        return p;
    };
    auto defaults = [](const char* key, bool dark) {   // the palette the settings start with
        Preset p{key, dark, {}};
        for (int i = 0; i < PageCount; i++) { Var<ImVec4> v = palette_var(dark, i); p.c[i] = v.valid() ? v.default_value() : ImVec4(0, 0, 0, 1); }
        return p;
    };
    list.push_back(defaults("ui.preset_graphite", true));
    list.push_back(make("ui.preset_midnight", true, 0x0A0E17, 0x0D1220, 0x121A2B, 0x182235, 0x1F2B42, ImVec4(0.75f, 0.85f, 1.f, 0.08f), 0xE8ECF4, 0x8E9AB3, 0x56627A));
    list.push_back(make("ui.preset_carbon", true, 0x000000, 0x050505, 0x0C0C0D, 0x141416, 0x1E1E21, ImVec4(1.f, 1.f, 1.f, 0.09f), 0xF2F2F2, 0x9A9A9F, 0x5C5C61));
    list.push_back(defaults("ui.preset_paper", false));
    list.push_back(make("ui.preset_sand", false, 0xF1EEE8, 0xF8F6F1, 0xFFFEFB, 0xF0EDE6, 0xE6E2D9, ImVec4(0.16f, 0.12f, 0.04f, 0.10f), 0x1C1A16, 0x6B655A, 0xA39D90));
    list.push_back(make("ui.preset_mist", false, 0xE9EDF3, 0xF3F5F9, 0xFFFFFF, 0xEDF1F6, 0xE1E7EF, ImVec4(0.06f, 0.12f, 0.24f, 0.10f), 0x0F1726, 0x566178, 0x95A0B4));
    return list;
}

static bool palette_is(const Preset& p) {
    if (style::dark() != p.dark) return false;
    for (int i = 0; i < PageCount; i++) {
        Var<ImVec4> v = palette_var(p.dark, i);
        if (!v.valid() || ImGui::ColorConvertFloat4ToU32(v.value()) != ImGui::ColorConvertFloat4ToU32(p.c[i])) return false;
    }
    return true;
}

static void apply_preset(const Preset& p) {
    for (int i = 0; i < PageCount; i++) {
        Var<ImVec4> v = palette_var(p.dark, i);
        if (v.valid()) v.set(p.c[i]);
    }
    if (style::dark() != p.dark) theme::set_dark(p.dark);
}

#if IMGUI_VERSION_NUM >= 19300
static const ImDrawFlags kPagesRoundLeft = ImDrawFlags_RoundLeft;
#else
static const ImDrawFlags kPagesRoundLeft = ImDrawFlags_RoundCornersLeft;
#endif

void presets_ui(float w) {
    const style::Colors& th = style::colors();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const auto& list = presets();
    const int cols = 3;
    const float gap = 10_dp, ph = 56_dp, lh = 22_dp;
    float cw = std::floor((w - gap * (cols - 1)) / cols);
    int rows = ((int)list.size() + cols - 1) / cols;
    Var<ImVec4> accent = settings::get<ImVec4>("settings.theme.accent");
    ImVec4 acc = accent.valid() ? accent.live(0.f) : th.accent;
    for (size_t i = 0; i < list.size(); i++) {
        const Preset& pr = list[i];
        int r = (int)i / cols, ci = (int)i % cols;
        ImVec2 a(p.x + ci * (cw + gap), p.y + r * (ph + lh + gap));
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID((int)i);
        if (ImGui::InvisibleButton("##preset", ImVec2(cw, ph + lh))) apply_preset(pr);
        bool hov = ImGui::IsItemHovered();
        float hv = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
        bool sel = palette_is(pr);
        float st = animation::anim(ImGui::GetID("s"), sel ? 1.f : 0.f, 18.f);
        ImGui::PopID();
        // miniature: sidebar strip, page, a card with a line of text and an accent pill
        const ImVec4* pp = pr.c;
        ImVec2 b = a + ImVec2(cw, ph);
        dl->AddRectFilled(a, b, style::col(pp[PageBg]), 8_dp);
        dl->AddRectFilled(a, ImVec2(a.x + cw * 0.24f, b.y), style::col(pp[PageSidebar]), 8_dp, kPagesRoundLeft);
        ImVec2 ca(a.x + cw * 0.24f + 7_dp, a.y + 9_dp), cb(b.x - 7_dp, b.y - 9_dp);
        dl->AddRectFilled(ca, cb, style::col(pp[PageSurface]), 5_dp);
        dl->AddRect(ca, cb, style::col(pp[PageBorder]), 5_dp);
        dl->AddRectFilled(ca + ImVec2(6_dp, 7_dp), ImVec2(ca.x + (cb.x - ca.x) * 0.55f, ca.y + 11_dp), style::col(pp[PageText], 0.85f), 2_dp);
        dl->AddRectFilled(ca + ImVec2(6_dp, 15_dp), ImVec2(ca.x + (cb.x - ca.x) * 0.4f, ca.y + 19_dp), style::col(pp[PageMuted], 0.8f), 2_dp);
        dl->AddRectFilled(ImVec2(cb.x - 22_dp, ca.y + 7_dp), ImVec2(cb.x - 6_dp, ca.y + 15_dp), style::col(acc), 4_dp);
        dl->AddCircleFilled(ImVec2(a.x + cw * 0.12f, a.y + 12_dp), 4_dp, style::col(acc));
        draw::stroke(Box(a - ImVec2(st * 2_dp, st * 2_dp), b + ImVec2(st * 2_dp, st * 2_dp)), style::mix(style::mix(th.border, th.faint, hv), th.accent, st), 8_dp + st * 2_dp, 1_dp + st * 0.5_dp, 1.f, dl);
        Box lb = Box::at(ImVec2(a.x, b.y + 4_dp), ImVec2(cw, lh - 4_dp));
        draw::text_in(lb, i18n::builtin(pr.key), {.color = style::mix(style::mix(th.muted, th.text, hv), th.text, st), .size = style::TextSize::Small, .align = draw::Align::Center, .dl = dl});
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, rows * (ph + lh) + (rows - 1) * gap));
}

void accent_presets_ui(float w) {
    Var<ImVec4> accent = settings::get<ImVec4>("settings.theme.accent");
    if (!accent.valid()) return;
    static const ImVec4 colors[] = {
        ImVec4(0.063f, 0.725f, 0.506f, 1), ImVec4(0.078f, 0.722f, 0.651f, 1), ImVec4(0.055f, 0.647f, 0.914f, 1), ImVec4(0.231f, 0.510f, 0.965f, 1),
        ImVec4(0.961f, 0.620f, 0.043f, 1), ImVec4(0.976f, 0.451f, 0.086f, 1), ImVec4(0.957f, 0.247f, 0.369f, 1), ImVec4(0.518f, 0.800f, 0.086f, 1)};
    static const char* names[] = {"ui.accent_emerald", "ui.accent_teal", "ui.accent_sky", "ui.accent_blue", "ui.accent_amber", "ui.accent_orange", "ui.accent_rose", "ui.accent_lime"};
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    const int n = 8;
    const float d = 22_dp;
    float step = (w - d) / (n - 1);
    ImU32 cur = ImGui::ColorConvertFloat4ToU32(accent.value());
    for (int i = 0; i < n; i++) {
        ImVec2 cc(std::round(p.x + d * 0.5f + step * i), p.y + d * 0.5f + 2_dp);
        ImGui::SetCursorScreenPos(cc - ImVec2(d * 0.5f, d * 0.5f));
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##acc", ImVec2(d, d))) accent.set(colors[i]);
        bool hov = ImGui::IsItemHovered();
        float h = animation::anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 20.f);
        ui::tooltip(hov, &colors[i], i18n::builtin(names[i]));
        ImGui::PopID();
        bool sel = ImGui::ColorConvertFloat4ToU32(colors[i]) == cur;
        if (sel) dl->AddCircle(cc, d * 0.5f + 1_dp, style::col(colors[i]), 0, 2_dp);
        dl->AddCircleFilled(cc, d * 0.5f - (sel ? 3.5_dp : 1_dp) + h * 1_dp, style::col(colors[i]));
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, d + 4_dp));
}

void theme_files_ui(float w) {
    shell_ui::State& st = shell_ui::state();
    if (st.theme_rescan.due()) st.theme_list = theme::list();
    int dbl = file_list("##themes", st.theme_list, st.theme_selected, std::string(), false, w, 4, i18n::builtin("ui.no_themes"), TS_ICON_PALETTE);
    if (dbl >= 0) theme::load(st.theme_list[(size_t)dbl].name);
    ImGui::Dummy(ImVec2(1, 2_dp));
    if (name_row("##newtheme", st.new_theme_name, i18n::builtin("ui.new_theme_hint"), i18n::builtin("ui.save"), w)) {
        if (theme::save(st.new_theme_name)) { st.new_theme_name.clear(); st.theme_selected = 0; }
    }
    ImGui::Dummy(ImVec2(1, 2_dp));
    const float h = 34_dp, gap = 8_dp;
    float third = std::floor((w - gap * 2.f) / 3.f);
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool has_sel = st.theme_selected >= 0 && st.theme_selected < (int)st.theme_list.size();
    if (!has_sel) ImGui::BeginDisabled();
    if (page_button("##tload", TS_ICON_FOLDER_OPEN, i18n::builtin("ui.load"), ImVec2(third, h))) theme::load(st.theme_list[(size_t)st.theme_selected].name);
    ImGui::SetCursorScreenPos(p + ImVec2(third + gap, 0));
    st.theme_delete_armed = std::max(0.f, st.theme_delete_armed - animation::dt());
    bool armed = st.theme_delete_armed > 0.f;
    if (page_button("##tdel", TS_ICON_TRASH_2, armed ? i18n::builtin("ui.confirm_delete") : i18n::builtin("ui.delete"), ImVec2(third, h), false, armed)) {
        if (armed) { theme::remove(st.theme_list[(size_t)st.theme_selected].name); st.theme_selected = -1; st.theme_delete_armed = 0.f; }
        else st.theme_delete_armed = 3.f;
    }
    if (!has_sel) ImGui::EndDisabled();
    ImGui::SetCursorScreenPos(p + ImVec2((third + gap) * 2.f, 0));
    if (page_button("##treset", TS_ICON_ROTATE_CCW, i18n::builtin("ui.reset"), ImVec2(w - (third + gap) * 2.f, h))) theme::reset();
    ui::tooltip(ImGui::IsItemHovered(), "##treset", i18n::builtin("ui.reset_theme_hint"));
    p.y += h + gap;
    float half = (w - gap) * 0.5f;
    ImGui::SetCursorScreenPos(p);
    if (page_button("##tcopy", TS_ICON_CLIPBOARD_COPY, i18n::builtin("ui.copy"), ImVec2(half, h))) {
        std::string t = theme::export_text();
        ImGui::SetClipboardText(t.c_str());
        shell::notify(i18n::builtin("ui.theme_copied"), i18n::builtin("ui.theme_copied_body"), shell::Toast::Success, 2.5f);
    }
    ImGui::SetCursorScreenPos(p + ImVec2(half + gap, 0));
    if (page_button("##tpaste", TS_ICON_CLIPBOARD_PASTE, i18n::builtin("ui.paste"), ImVec2(half, h))) {
        std::string err;
        const char* clip = ImGui::GetClipboardText();
        if (clip && theme::import_text(clip, &err)) shell::notify(i18n::builtin("ui.theme_applied"), "", shell::Toast::Success, 2.5f);
        else shell::notify(i18n::builtin("ui.import_failed"), err.empty() ? i18n::builtin("ui.clipboard_no_theme") : err, shell::Toast::Error);
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, h));
}

} // namespace ts
