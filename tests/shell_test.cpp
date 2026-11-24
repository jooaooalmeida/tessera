// The reworked shell and what came with it, through the public API only: high contrast edges,
// slider stepping, clamped defaults, date ranges, the code editor, modals, the Settings screen,
// the Configs and Scripts tabs, full-width cards, on-demand hosts' first frame after idling and
// opting out of the built-in screens.
#include "smoke.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>
#include <vector>

#ifdef TESSERA_IMPLEMENTATION
#error "shell_test.cpp must only see the public header"
#endif

namespace {
namespace tc = ts::component;

// built-ins that remember their newest instance and its row box
struct SliderProbe : tc::Slider {
    static inline SliderProbe* last = nullptr;
    ts::Box row;
    template <class... A> explicit SliderProbe(A&&... a) : tc::Slider(std::forward<A>(a)...) { last = this; }
    bool draw(tc::Ctx& c, float& v) override { row = c.row; return tc::Slider::draw(c, v); }
};
struct CodeProbe : tc::Code {
    static inline CodeProbe* last = nullptr;
    ts::Box row;
    template <class... A> explicit CodeProbe(A&&... a) : tc::Code(std::forward<A>(a)...) { last = this; }
    bool draw(tc::Ctx& c, std::string& v) override { row = c.row; return tc::Code::draw(c, v); }
};
struct WidthProbe : tc::Component<bool> {
    ts::Box* out;
    explicit WidthProbe(ts::Box* o) : out(o) {}
    bool draw(tc::Ctx& c, bool& v) override { (void)v; *out = c.row; return false; }
};

void key(ImGuiKey k, bool shift = false) {
    ImGuiIO& io = ImGui::GetIO();
    if (shift) io.AddKeyEvent(ImGuiMod_Shift, true);
    io.AddKeyEvent(k, true);
    frame(1);
    io.AddKeyEvent(k, false);
    if (shift) io.AddKeyEvent(ImGuiMod_Shift, false);
    frame(2);
}

void wheel(ImVec2 at, float dy) {
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(at.x, at.y);
    frame(2);   // hovered first: the slider claims the wheel
    io.AddMouseWheelEvent(0.f, dy);
    frame(2);
}

bool has_tab(const char* name) {
    for (ts::shell::Tab* t : ts::shell::tabs()) if (t->name() == name) return true;
    return false;
}
int tab_index(const char* name) {
    std::vector<ts::shell::Tab*> v = ts::shell::tabs();
    for (size_t i = 0; i < v.size(); i++) if (v[i]->name() == name) return (int)i;
    return -1;
}

} // namespace

void shell_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-shell";
    o.watermark = false;
    const char* script_dir = "/tmp/tessera-smoke-scripts";
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    std::filesystem::remove_all(script_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(-100.f, -100.f);

    auto& tab = ts::shell::tab("Shell");
    auto& g = tab.group("Rows", 0);
    auto vol = g.add<SliderProbe>("vol", "Volume", 50.f, 0.f, 100.f, "%.1f");
    SliderProbe* sp = SliderProbe::last;
    auto hours = g.range("hours", "Hours", 0.f, 24.f, 22.f, 7.f);   // reversed on purpose: clamp() orders it
    auto period = g.date_range("period", "Period", tc::date_days(2026, 11, 1), tc::date_days(2026, 11, 7), tc::date_days(2026, 1, 1), tc::date_days(2026, 12, 31));
    auto week = g.date_range("week", "Week", 1, 0);   // from > to: the last 7 days
    ts::Box half_box, wide_box;
    g.add<WidthProbe>("half", "Half", false, &half_box);
    auto& cg = tab.group("Code", 1);
    auto code = cg.add<CodeProbe>("src", "Source", std::string("if x then\nend"), &ts::ui::CodeLanguage::lua(), 6);
    CodeProbe* cp = CodeProbe::last;
    auto& wide = tab.group("Wide", 2);
    wide.add<WidthProbe>("wide", "Wide", false, &wide_box);
    frame(30);

    // ---- defaults go through clamp() ----------------------------------------------------------------
    CHECK(hours.value().x == 7.f && hours.value().y == 22.f);
    CHECK(hours.default_value().x <= hours.default_value().y);

    // ---- high contrast is a theme token: an edge every filled shape gets ---------------------------
    CHECK(!ts::style::high_contrast());
    CHECK(ts::style::colors().edge.w < 0.01f);
    ts::settings::get<bool>("settings.interface.high_contrast").set(true);
    frame(60);
    CHECK(ts::style::high_contrast());
    CHECK(ts::style::colors().edge.w > 0.3f);
    ts::settings::get<bool>("settings.interface.high_contrast").set(false);
    frame(60);
    CHECK(ts::style::colors().edge.w < 0.01f);

    // ---- reset / copy / paste only where the group was made with it ----------------------------------
    {
        auto& quiet = tab.group("Status", 1, false);
        auto pinned = quiet.toggle("pinned", "Pinned", false);
        auto& notes = tab.group("Notes", 1);
        notes.text("Display rows only.");
        frame(2);
        CHECK(g.actions() && !quiet.actions());
        CHECK(!notes.actions());                       // nothing to reset or copy
        CHECK(&tab.group("Status", 1, true) == &quiet && !quiet.actions());   // set once, when made
        pinned.set(true);
        vol.set(80.f);
        tab.reset();                                   // the page's reset leaves the opted-out card alone
        CHECK(vol.value() == 50.f && pinned.value());
        std::string copy = tab.copy();
        pinned.set(false);
        CHECK(tab.paste(copy));
        CHECK(!pinned.value());                        // nor does pasting the page change it
        for (ts::shell::Tab* t : ts::shell::tabs())
            if (t->name() == "Configs") CHECK(!t->actions());   // the built-in library has no scope menu
    }

    // ---- full-width cards span both columns -------------------------------------------------------
    CHECK(wide.column() == 2);
    CHECK(wide_box.w() > half_box.w() * 1.8f);
    CHECK(wide_box.min.y > half_box.min.y);   // under the columns

    // ---- sliders: the wheel and the track's ends step; the middle still jumps ----------------------
    {
        float track_y = sp->row.max.y - (sp->row.h() - ts::style::dp(20)) * 0.5f;
        ImVec2 mid(sp->row.center().x, track_y);
        wheel(mid, 1.f);
        CHECK(vol.value() == 51.f);   // %.1f over 0..100: a notch is a hundredth of the range
        wheel(mid, -1.f);
        wheel(mid, -1.f);
        CHECK(vol.value() == 49.f);
        click(ImVec2(sp->row.max.x - 3.f, track_y));   // the right end: one step up, not 100
        CHECK(vol.value() == 50.f);
        click(ImVec2(sp->row.min.x + 3.f, track_y));   // the left end: one step down
        CHECK(vol.value() == 49.f);
        io.AddMousePosEvent(-100.f, -100.f);
        frame(10);
        ts::settings::undo();
        frame(2);
        CHECK(vol.value() == 50.f);   // each step is an edit
    }

    // ---- date ranges: clamped, ordered, formatted, saved as whole days ------------------------------
    {
        tc::DateRange dr(tc::date_days(2026, 1, 1), tc::date_days(2026, 12, 31));
        ImVec2 v((float)tc::date_days(2027, 3, 1), (float)tc::date_days(2025, 5, 5));   // reversed and outside
        dr.clamp(v);
        CHECK((int)v.x == tc::date_days(2026, 1, 1) && (int)v.y == tc::date_days(2026, 12, 31));
        CHECK(dr.format(ImVec2((float)tc::date_days(2026, 11, 1), (float)tc::date_days(2026, 11, 7))) == "01/11/2026 - 07/11/2026");
        CHECK(dr.format(ImVec2((float)tc::date_days(2026, 11, 1), (float)tc::date_days(2026, 11, 1))) == "01/11/2026");
        CHECK((int)period.value().x == tc::date_days(2026, 11, 1));
        int today = tc::today_days();
        CHECK((int)week.value().y == today && (int)week.value().x == today - 6);
        period.set(ImVec2((float)tc::date_days(2026, 2, 3), (float)tc::date_days(2026, 2, 9)));
        CHECK(ts::config::save("ranges"));
        period.set(ImVec2((float)tc::date_days(2026, 5, 1), (float)tc::date_days(2026, 5, 2)));
        CHECK(ts::config::load("ranges"));
        CHECK((int)period.value().x == tc::date_days(2026, 2, 3) && (int)period.value().y == tc::date_days(2026, 2, 9));
    }

    // ---- the code editor: auto-indent after an opener, Tab to the next stop, Shift+Tab back ---------
    {
        ts::Box ed = cp->row;
        ed.min.y += ts::style::dp(26);   // under the label line
        float lh = ImGui::GetFontSize();
        click(ImVec2(ed.max.x - ts::style::dp(30), ed.min.y + ts::style::dp(8) + lh * 0.5f));   // the end of line 1
        frame(2);
        key(ImGuiKey_Enter);
        CHECK(code.value() == "if x then\n    \nend");
        key(ImGuiKey_Tab);
        CHECK(code.value() == "if x then\n        \nend");
        key(ImGuiKey_Tab, true);
        CHECK(code.value() == "if x then\n    \nend");
        key(ImGuiKey_Escape);
        frame(5);
    }

    // ---- modals: open from anywhere, drawn over the menu, closed by Esc unless on_close says no -----
    {
        static bool allow = false;
        static int drawn = 0;
        g_host_ui = [] {
            if (ts::ui::begin_modal("test-modal", {.title = "Test", .on_close = [] { return allow; }})) {
                drawn++;
                ts::ui::end_modal();
            }
        };
        ts::ui::open_modal("test-modal");
        frame(20);
        CHECK(ts::ui::modal_open("test-modal") && drawn > 0);
        key(ImGuiKey_Escape);
        frame(5);
        CHECK(ts::ui::modal_open("test-modal"));   // on_close kept it
        allow = true;
        key(ImGuiKey_Escape);
        frame(30);
        CHECK(!ts::ui::modal_open("test-modal"));
        int after = drawn;
        frame(10);
        CHECK(drawn == after);   // faded out: no longer drawn
        g_host_ui = nullptr;
    }

    // ---- the Settings screen: out of the sidebar, a back button and Esc return ----------------------
    {
        std::vector<ts::shell::Tab*> all = ts::shell::tabs();
        CHECK(std::find(all.begin(), all.end(), ts::shell::settings_tab()) == all.end());
        ts::shell::open(tab);
        frame(2);
        ts::shell::open_settings();
        frame(5);
        CHECK(ts::shell::settings_open() && ts::shell::current_tab() == ts::shell::settings_tab());
        ts::shell::close_settings();
        frame(2);
        CHECK(ts::shell::current_tab() == &tab);
        ts::shell::open_settings(1);
        frame(5);
        CHECK(ts::shell::settings_tab()->current() == 1);
        key(ImGuiKey_Escape);
        CHECK(!ts::shell::settings_open() && ts::shell::current_tab() == &tab);
    }

    // ---- the Configs tab sits at the bottom, with its unsaved-changes indicator ---------------------
    {
        CHECK(has_tab("Configs"));
        ts::shell::Tab* cfg = ts::shell::tabs()[(size_t)tab_index("Configs")];
        CHECK(cfg->at_bottom());
        CHECK(tab_index("Configs") > tab_index("Shell"));
        vol.set(12.f);
        frame(30);
        CHECK(cfg->indicated() == ts::config::dirty());
        CHECK(ts::settings::get<bool>("settings.configs.load_last").valid());   // its old path still works
    }

    // ---- an app tab can have an indicator and live at the bottom too --------------------------------
    {
        static bool flag = false;
        auto& t = ts::shell::tab("Updates").bottom().indicator([] { return flag; }, "Update ready");
        CHECK(t.at_bottom() && !t.indicated());
        flag = true;
        CHECK(t.indicated() && t.indicator_tooltip() == "Update ready");
        ts::shell::profile_menu([] {});
        CHECK((bool)ts::shell::profile_menu_items());
    }

    // ---- scripts: files, switches, callbacks (also through undo and configs) -----------------------
    {
        static std::vector<std::string> events;
        events.clear();
        ts::scripts::enable({.dir = script_dir,
                             .extension = ".lua",
                             .new_script = "print('hi')\n",
                             .on_enable = [](const ts::scripts::Script& s) { events.push_back("on " + s.name); },
                             .on_disable = [](const ts::scripts::Script& s) { events.push_back("off " + s.name); },
                             .on_save = [](const ts::scripts::Script& s) { events.push_back("save " + s.name); }});
        frame(2);
        CHECK(ts::scripts::enabled() && has_tab("Scripts"));
        for (ts::shell::Tab* t : ts::shell::tabs()) if (t->name() == "Scripts") CHECK(!t->actions());   // files: no reset / copy / paste
        CHECK(tab_index("Scripts") < tab_index("Configs"));   // above Configs
        CHECK(ts::scripts::options().language == &ts::ui::CodeLanguage::lua());   // from the extension
        CHECK(ts::scripts::create("alpha"));
        CHECK(!ts::scripts::create("alpha"));   // exists
        CHECK(!ts::scripts::create("../escape"));   // not a file name
        CHECK(ts::scripts::read("alpha") == "print('hi')\n");
        std::vector<ts::scripts::Script> l = ts::scripts::list();
        CHECK(l.size() == 1 && l[0].name == "alpha" && !l[0].enabled);
        CHECK(ts::scripts::set_enabled("alpha", true));
        frame(2);
        CHECK(events.size() == 1 && events[0] == "on alpha");
        CHECK(ts::scripts::write("alpha", "print('v2')\n"));
        CHECK(events.size() == 2 && events[1] == "save alpha");
        ts::scripts::set_error("alpha", "line 1: oops");
        CHECK(ts::scripts::list()[0].error == "line 1: oops");
        ts::settings::undo();   // the switch is an edit
        frame(2);
        CHECK(!ts::scripts::is_enabled("alpha") && events.back() == "off alpha");
        ts::scripts::set_enabled("alpha", true);
        frame(2);
        CHECK(ts::config::save("with-script"));
        ts::scripts::set_enabled("alpha", false);
        frame(2);
        CHECK(ts::config::load("with-script"));   // configs carry which scripts are on
        frame(2);
        CHECK(ts::scripts::is_enabled("alpha") && events.back() == "on alpha");
        CHECK(ts::scripts::rename("alpha", "beta"));
        frame(2);
        CHECK(ts::scripts::is_enabled("beta") && !ts::scripts::is_enabled("alpha"));
        // the editor modal opens from anywhere
        ts::scripts::edit("beta");
        frame(20);
        CHECK(ts::shell::current_tab()->name() == "Scripts");
        CHECK(ts::ui::modal_open("##ts_script_editor"));
        ts::ui::close_modal("##ts_script_editor");
        frame(30);
        CHECK(ts::scripts::remove("beta"));
        frame(2);
        CHECK(ts::scripts::list().empty() && events.back() == "off beta");
    }

    // ---- on-demand hosts: the first frame after an idle stretch takes a short step -------------------
    {   // a host that sleeps while needs_frame() is false: the time it slept isn't animation time, so a
        // toast posted on waking starts at its start instead of most of the way in
        ts::shell::set_open(false);
        int settle = 0;
        do frame(); while (ts::shell::needs_frame() && ++settle < 600);
        CHECK(!ts::shell::needs_frame());
        float stepped = -1.f;
        g_host_ui = [] { ts::shell::notify("Saved", "", ts::shell::Toast::Info, 1.f); };   // before render, like a key handler
        g_host_ui_after = [&stepped] { stepped = ts::animation::dt(); };
        frame(1, 2.f);   // woke after 2 s asleep
        g_host_ui = nullptr;
        CHECK(stepped > 0.f && stepped <= 1.f / 200.f);
        CHECK(ts::shell::needs_frame());                   // the toast keeps frames coming...
        frame(1, 1.f / 60.f);
        CHECK(std::fabs(stepped - 1.f / 60.f) < 1e-6f);   // ...with real steps
        frame(1, 2.f);
        CHECK(std::fabs(stepped - 1.f / 30.f) < 1e-6f);   // a long frame while busy is still clamped to 1/30 s
        g_host_ui_after = nullptr;
        frame(120);   // the toast goes
    }

    // ---- opting out: no Configs tab, no Scripts unless enabled ---------------------------------------
    ts::shell::set_open(false);
    frame(60);
    ts::shell::shutdown();
    {
        ts::shell::Options bare = o;
        bare.configs = false;
        bare.settings = false;
        ts::shell::init(bare);
        ts::shell::tab("Player").group("Playback").toggle("loop", "Loop");
        frame(10);
        CHECK(!has_tab("Configs") && !has_tab("Scripts") && !ts::scripts::enabled());
        CHECK(ts::shell::tabs().size() == 1);
        CHECK(ts::settings::get<bool>("settings.configs.load_last").valid());   // the API behind it stays
        ts::shell::set_open(false);
        frame(60);
        ts::shell::shutdown();
    }
    std::filesystem::remove_all(o.config_dir, ec);
    std::filesystem::remove_all(script_dir, ec);
    ts::shell::init(base);
    frame(3);
}
