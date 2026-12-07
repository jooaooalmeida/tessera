// Tessera's Settings tab: its settings and rows. The page widgets are the shell's (shell/settings_pages.cpp).
#include "internal.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>

namespace fs = std::filesystem;

namespace ts {

// a palette colour row: a plain colour setting, part of themes, no animation companion
static void palette_row(Group& g, bool dark, int idx, const char* id, const char* label) {
    Context& c = ctx();
    std::string full = std::string(dark ? "dark_" : "light_") + id;
    Setting* s = make_setting(g.path(full), Kind::Color);
    s->cur.c = s->def.c = palette_default(dark).c[idx];
    s->local = true;
    s->theme = true;
    Row* it = add_row_for(&g, full, label, std::make_unique<component::Color>(idx == PAL_Border), s);
    it->visible = [dark] { return raw(ctx().dark) == dark; };
    c.pal[dark ? 1 : 0][idx] = s;
}

static std::vector<std::string> language_files(std::vector<std::string>* names) {
    std::vector<std::string> files;
    std::error_code ec;
    fs::path d(ctx().opt.language_dir);
    for (auto& e : fs::directory_iterator(d, ec)) {
        if (!e.is_regular_file()) continue;
        std::string ext = e.path().extension().string();
        if (ext != ".lang") continue;
        files.push_back(e.path().filename().string());
    }
    std::sort(files.begin(), files.end());
    if (names) {
        names->clear();
        for (auto& f : files) {
            std::string path = (d / f).string(), name = language_display_name(path);
            // an incomplete translation says how much of the text in use it covers ("Deutsch  92%")
            i18n::Coverage cov;
            if (i18n::check(path.c_str(), &cov) && cov.ratio() < 0.995f) name += "  " + std::to_string((int)std::floor(cov.ratio() * 100.f)) + "%";
            names->push_back(name);
        }
    }
    return files;
}

void apply_language_setting() {
    Context& c = ctx();
    const std::string& v = raw(c.language);
    if (v.empty()) { i18n::reset(); return; }
    std::string err;
    std::string path = (fs::path(c.opt.language_dir) / v).string();
    if (!i18n::load(path.c_str(), &err)) {
        // one warning, then English: the choice is forgotten (like a missing last config), so the
        // start-up passes that apply the saved language again don't warn a second time
        notify(ui_text("ui.language_failed"), err, Toast::Error, 5.f);
        raw(c.language).clear();
        c.local_stale = true;   // the start-up baseline is taken after this: make sure the file forgets it too
        i18n::reset();
    } else if (!c.first_frame && ImGui::GetFrameCount() > 1) notify(language_display_name(path), ui_text("ui.language_loaded"), Toast::Success, 2.f);
}

void build_settings_tab() {
    Context& c = ctx();
    Tab& t = detail::tab_state("Settings", TS_ICON_SETTINGS);
    t.builtin_ = true;
    c.settings_tab = &t;
    c.active_tab = nullptr;

    // configs: the setting exists either way (it decides what loads on start); the Configs tab only
    // with Options::configs. Its path predates the tab, so saved preferences keep working.
    Setting* ll = make_setting("settings.configs.load_last", Kind::Bool);
    ll->cur.b = ll->def.b = c.opt.load_last_config;
    ll->local = true;
    ll->history = false;
    c.load_last = Var<bool>(ll);
    // the config's author id travels inside it (a hidden shared value); favourites and autosave
    // are this machine's
    Setting* au = make_setting("config.author", Kind::Text);
    au->history = false;
    c.config_author = Var<std::string>(au);
    Setting* fav = make_setting("configs.favourites", Kind::List);
    fav->local = true;
    fav->history = false;
    c.config_favourites = Var<std::vector<std::string>>(fav);
    Setting* as = make_setting("settings.configs.autosave", Kind::Bool);
    as->local = true;
    as->history = false;
    c.config_autosave = Var<bool>(as);
    if (c.opt.configs) {
        Tab& ct = detail::tab_state("Configs", TS_ICON_FOLDER_OPEN);
        ct.builtin_ = true;
        ct.bottom_ = true;
        ct.indicator_ = [] { return config::dirty(); };
        ct.indicator_tip_src_ = "ui.unsaved_changes";   // built-in: translated as a ui.* string
        c.configs_tab = &ct;
        Group& lib = ct.group("Library", 2, false);   // a list of files: nothing to reset or copy
        detail::add_row(&lib, {}, {}, Kind::Bool, nullptr, page_row(configs_page_ui));   // reports its own (animated) height
        Group& opts = ct.group("Options", 2, false);
        Row* r = add_row_for(&opts, "load_last", "Load last config on start", std::make_unique<component::Toggle>(), ll);
        detail::row_tooltip(r, "Opens with the config you used last time instead of the defaults.");
        Row* ar = add_row_for(&opts, "autosave", "Save changes automatically", std::make_unique<component::Toggle>(), as);
        detail::row_tooltip(ar, "The loaded config saves itself a moment after each change. Older versions are kept as backups (right-click a config).");
        opts.custom(configs_footer_ui);
    }

    // --- Theme ---
    Subtab& th = t.subtab("Theme");
    Group& pre = th.group("Presets", 0, false);
    pre.custom(presets_ui);
    Group& acc = th.group("Accent", 0);
    c.accent = acc.color("accent", "Accent colour", c.opt.accent, false).local().tooltip("Rainbow and pulse work here too: open the picker.");
    c.accent.setting()->theme = true;
    if (c.accent.setting()->fx) c.accent.setting()->fx->theme = true;
    acc.custom(accent_presets_ui);
    Group& shape = th.group("Shape", 0);
    c.density = shape.segmented("density", "Density", {"Compact", "Normal", "Comfortable"}, 1).local().tooltip("How tightly rows are packed.");
    c.density.setting()->theme = true;
    c.roundness = shape.slider("roundness", "Corner rounding", 0, 200, 100, "%d%%").local().tooltip("0% gives square corners.");
    c.roundness.setting()->theme = true;
    Group& files = th.group("Theme files", 0, false);
    files.custom(theme_files_ui);
    Group& colors = th.group("Colours", 1);
    struct { int idx; const char* id; const char* label; } rows[] = {
        {PAL_Bg, "bg", "Background"}, {PAL_Sidebar, "sidebar", "Sidebar"}, {PAL_Surface, "surface", "Cards"}, {PAL_Raised, "raised", "Controls"},
        {PAL_Hover, "hover", "Hover"}, {PAL_Border, "border", "Borders"}, {PAL_Text, "text", "Text"}, {PAL_Muted, "muted", "Secondary text"}, {PAL_Faint, "faint", "Faint text"}};
    for (bool dark : {true, false})
        for (auto& r : rows) palette_row(colors, dark, r.idx, r.id, r.label);
    colors.text("Edits apply to the current mode. Switch between dark and light to edit the other palette.");
    detail::add_row(&colors, {}, {}, Kind::Bool, nullptr, contrast_check_row());

    // --- Interface ---
    Subtab& uis = t.subtab("Interface");
    Group& look = uis.group("Appearance", 0);
    c.dark = look.toggle("dark", "Dark theme", c.opt.dark).local();
    c.dark.setting()->theme = true;
    c.scale_pct = look.slider("scale", "Interface scale", 75, 200, (int)std::lround(c.opt.scale * 100.f), "%d%%").local().tooltip("Applies when you let go of the slider. Text is redrawn at the new size, so it stays sharp.");
    c.anim_speed = look.slider("anim_speed", "Animation speed", 0.5f, 2.f, 1.f, "%.2fx").local();
    c.sidebar_collapsed = look.toggle("sidebar_collapsed", "Compact sidebar", false).local();
    c.menu_opacity = look.slider("menu_opacity", "Menu opacity", 40, 100, 100, "%d%%").local().tooltip("See the game through the menu.");
    c.overlay_opacity = look.slider("overlay_opacity", "Overlay opacity", 30, 100, 100, "%d%%").local();
    c.overlay_scale = look.slider("overlay_scale", "Overlay size", 50, 200, 100, "%d%%").local()
                          .tooltip("Every overlay at once. Right-click one (menu open) to size it on its own.");
    c.blur = look.toggle("blur", "Background blur", true).local()
                 .enabled_if([] { return (bool)blur_hook(); }, "Your app hasn't set up blur (shell::set_blur_hook)")
                 .tooltip("Blurs what's behind the menu and overlays while they're see-through.");
    {
        Setting* lang = make_setting(look.path("language"), Kind::Text);
        lang->local = true;
        add_row_for(&look, "language", "Language", std::make_unique<component::FileCombo>([](std::vector<std::string>& opts, std::vector<std::string>& vals) {
            std::vector<std::string> names;
            std::vector<std::string> files = language_files(&names);
            opts = {"English"};
            vals = {""};
            for (size_t i = 0; i < files.size(); i++) { opts.push_back(names[i]); vals.push_back(files[i]); }
        }), lang);
        lang->on_change.push_back(apply_language_setting);
        c.language = Var<std::string>(lang);
    }
    Group& nt = uis.group("Notifications", 0);
    c.toast_corner = nt.combo("toast_corner", "Position", {"Bottom right", "Bottom left", "Top right", "Top left"}, (int)c.opt.toast_corner).local();
    nt.button("Show an example", [] {
        shell::notify("Notifications appear here", {.body = "Hover one to keep it. Repeats stack up instead of piling.", .seconds = 5.f,
                                                     .actions = {{"Got it", [] {}}}});
    }, TS_ICON_BELL);
    Group& a11y = uis.group("Accessibility", 1);
    c.reduced_motion = a11y.toggle("reduced_motion", "Reduce motion", false).local().tooltip("Fades instead of slides and zooms.");
    c.high_contrast = a11y.toggle("high_contrast", "High contrast", false).local().tooltip("Brighter text and visible edges.");
    c.high_contrast.setting()->theme = true;
    Group& in = uis.group("Input", 1);
    c.menu_key = in.keybind("menu_key", "Menu key", c.opt.menu_key, BindMode::Toggle).local();
    in.text("Shown and hidden with this key. Right-click a key to change how it triggers.");

    // the menu's size as a fraction of the display (x10000 per axis), like its position, so it keeps
    // its proportions across resolutions. (-1,-1) = Options::size at the current scale
    Setting* ms = make_setting("menu.extent", Kind::Vec2);
    ms->cur.v = ms->def.v = ImVec2(-1, -1);
    ms->local = true;
    ms->history = false;
    c.menu_size = Var<ImVec2>(ms);
    Setting* mp = make_setting("menu.pos", Kind::Vec2);
    mp->cur.v = mp->def.v = ImVec2(-1, -1);
    mp->local = true;
    mp->history = false;
    c.menu_pos = Var<ImVec2>(mp);
    Setting* rs = make_setting("search.recent", Kind::List);   // the search field's recent queries
    rs->local = true;
    rs->history = false;
    Setting* lc = make_setting("configs.last", Kind::Text);
    lc->local = true;
    lc->history = false;
    c.last_config = Var<std::string>(lc);

    // load per-machine values now so the theme is right on the very first frame
    if (read_file(local_path(), c.local_blob)) config::decode(c.local_blob.data(), c.local_blob.size(), nullptr, true);
}

} // namespace ts
