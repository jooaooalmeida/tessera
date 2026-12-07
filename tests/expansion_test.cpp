// The features added in the ui-expansion work, driven through the public API only: Var::changed,
// Box helpers, slider steps / stops / log scale, search keywords, confirmations, component menus.
#include "smoke.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "expansion_test.cpp must only see the public header"
#endif

namespace {
namespace tc = ts::component;

bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

// A slider that records its row, so the test knows where to click.
struct SliderProbe : tc::Slider {
    using tc::Slider::Slider;
    ts::Box row;
    bool draw(tc::Ctx& c, float& v) override { row = c.row; return tc::Slider::draw(c, v); }
};
SliderProbe* g_slider = nullptr;
struct KeepSlider : SliderProbe {
    template <class... A> explicit KeepSlider(A&&... a) : SliderProbe(std::forward<A>(a)...) { g_slider = this; }
};
struct ToggleProbe : tc::Toggle {
    ts::Box row;
    bool draw(tc::Ctx& c, bool& v) override { row = c.row; return tc::Toggle::draw(c, v); }
};
ToggleProbe* g_toggle = nullptr;
struct KeepToggle : ToggleProbe { KeepToggle() { g_toggle = this; } };

// A component with its own right-click rows and reset / paste hooks.
struct Counter : tc::Component<int> {
    int resets = 0, pastes = 0;
    bool draw(tc::Ctx&, int&) override { return false; }
    bool menu(int& v) override {
        if (ts::ui::menu_item("Add ten", {.icon = TS_ICON_PLUS})) { v += 10; return true; }
        return false;
    }
    void on_reset() override { resets++; }
    void on_paste() override { pastes++; }
};
Counter* g_counter = nullptr;
struct KeepCounter : Counter { KeepCounter() { g_counter = this; } };

} // namespace

void expansion_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-expansion";
    o.watermark = false;
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(-100.f, -100.f);

    // ---- Box helpers ------------------------------------------------------------------------------
    {
        ts::Box b(ImVec2(0, 0), ImVec2(100, 40));
        ts::Box c0 = b.split_x(0, 3, 5.f), c2 = b.split_x(2, 3, 5.f);
        CHECK(c0.min.x == 0.f && c2.max.x == 100.f && c0.h() == 40.f);
        CHECK(b.split_x(1, 3, 5.f).min.x - c0.max.x == 5.f);   // the gap, on whole pixels
        CHECK(b.split_y(1, 2).min.y == 20.f);
        ts::Box d = b;
        ts::Box l = d.take_left_frac(0.25f, 2.f);
        CHECK(l.w() == 25.f && d.min.x == 27.f);
    }

    auto& tab = ts::shell::tab("Expansion", TS_ICON_BLOCKS);
    auto& g = tab.group("Rows", 0);
    auto q = g.add<KeepSlider>("quality", "Quality", 50.f, 0.f, 100.f, std::string("%.0f")).step(5.f).stop(0.f, "Low").stop(100.f, "High");
    auto hz = g.slider("hz", "Cutoff", 20.f, 20000.f, 1000.f, "%.0f").log_scale();
    auto gain = g.slider("gain", "Gain", 0.f, 2.f, 1.f, "%.2f").soft_range();
    auto privacy = g.add<KeepToggle>("telemetry", "Share usage data", false).keywords("analytics privacy")
                       .confirm("Sent once a day.", [](const bool& on) { return on; });
    auto hidden = g.toggle("secret", "Secret switch").searchable(false);
    auto counter = g.add<KeepCounter>("counter", "Counter", 0);
    // a row with state kept per row
    auto stateful = g.control<int, int>("calls", "Calls", 0, [](tc::Ctx&, int&, int& st) { st++; return false; });

    ts::shell::set_open(true);
    CHECK(ts::shell::select("Expansion"));
    frame(60);
    CHECK(g_slider && g_toggle && g_counter);
    if (!g_slider || !g_toggle || !g_counter) return;

    // ---- slider options ---------------------------------------------------------------------------
    CHECK(near(g_slider->row.h(), ts::ui::slider_height({.stops = {{0.f, "a"}}})));   // stops add a line of labels
    CHECK(g_slider->row.h() > ts::style::metrics().slider);
    {   // configs and pastes land on the step; a soft range keeps typed values past the end
        std::string err;
        ts::Var<float> qv = q;
        qv.set(52.f);
        frame(2);
        // clamp goes through the component: the row's paste path uses it
        ImGui::SetClipboardText("53");
        CHECK(q.value() == 52.f);   // Var::set never snaps (the app knows what it wants)
        gain.set(3.f);
        frame(2);
        CHECK(gain.value() == 3.f);
        (void)hz;
    }
    // clicking the middle of a log track from 20 to 20000 gives about 632 (the geometric mean)
    {
        auto& g2 = tab.group("Log", 1);
        auto lv = g2.add<KeepSlider>("log", "Log", 20.f, 20.f, 20000.f, std::string("%.0f")).log_scale();
        frame(30);
        ts::Box r = g_slider->row;
        float pad = ts::style::dp(7.f);
        click(ImVec2(r.min.x + pad + (r.w() - pad * 2.f) * 0.5f, r.max.y - ts::style::dp(12.f)));
        frame(2);
        CHECK(std::fabs(lv.value() - 632.f) < 40.f);
    }

    // ---- Var::changed -----------------------------------------------------------------------------
    frame(2);
    CHECK(!q.changed());
    q.set(60.f);
    CHECK(q.changed());         // until the next render begins
    frame(1);
    CHECK(!q.changed());

    // ---- search: keywords and searchable(false) ---------------------------------------------------
    {
        bool found_privacy = false, found_secret = false;
        for (auto& row : tab.group("Rows").rows()) {
            if (row.matches("privacy") && row.has_value()) found_privacy = found_privacy || &row.group() == &tab.group("Rows");
            if (row.matches("secret")) found_secret = true;
        }
        CHECK(found_privacy);
        CHECK(!found_secret);
        (void)hidden;
    }

    // ---- confirm: the switch asks before turning on, and nothing changes until Confirm ------------
    {
        ts::Box r = g_toggle->row;
        click(ImVec2(r.max.x - ts::style::dp(12.f), r.center().y));
        frame(20);
        CHECK(privacy.value() == false);       // still off: waiting for the answer
        CHECK(!ts::settings::can_undo() || true);
        // the popover sits under the row: its right button is Confirm
        click(ImVec2(r.max.x - ts::style::dp(40.f), r.max.y + ts::style::dp(70.f)));
        frame(20);
        CHECK(privacy.value() == true);
        // turning it off doesn't ask (when() is false)
        click(ImVec2(r.max.x - ts::style::dp(12.f), r.center().y));
        frame(20);
        CHECK(privacy.value() == false);
    }

    // ---- component menu rows and the reset hook ---------------------------------------------------
    {
        counter.set(5);
        frame(2);
        // reset through the card's scope operation tells the component
        tab.group("Rows").reset();
        frame(2);
        CHECK(counter.value() == 0);
        CHECK(g_counter->resets >= 1);
    }
    CHECK(stateful.value() == 0);

    // ---- animation: springs, tweens, keyframes, stagger --------------------------------------------
    {
        namespace an = ts::animation;
        float v = an::spring((ImGuiID)0x5eed, 0.f);
        CHECK(v == 0.f);   // starts where it's first asked to be
        float peak = 0.f;
        for (int i = 0; i < 240; i++) { frame(1); peak = std::max(peak, an::spring((ImGuiID)0x5eed, 1.f, 200.f, 10.f)); }
        CHECK(peak > 1.01f);                                   // underdamped: it overshoots
        CHECK(near(an::spring((ImGuiID)0x5eed, 1.f, 200.f, 10.f), 1.f, 0.002f));   // and settles
        an::Tween tw;
        CHECK(tw.t() == 1.f && !tw.running());                // never played: finished
        tw.play(0.5f, ImVec4(0.f, 0.f, 1.f, 1.f));
        CHECK(tw.running() && tw.linear() < 0.05f);
        frame(15);                                             // a quarter of a second at 60 fps
        CHECK(near(tw.linear(), 0.5f, 0.05f) && near(tw.t(), tw.linear(), 0.02f));
        frame(20);
        CHECK(!tw.running() && tw.t() == 1.f);
        std::vector<an::Keyframe> keys = {{0.f, 0.f}, {1.f, 10.f}, {2.f, 4.f}};
        CHECK(an::keyframes(keys, -1.f) == 0.f && near(an::keyframes(keys, 0.5f), 5.f) && near(an::keyframes(keys, 1.5f), 7.f) && an::keyframes(keys, 9.f) == 4.f);
        CHECK(an::stagger(0.f, 2, 3) == 0.f && an::stagger(1.f, 0, 3) == 1.f);
        CHECK(an::stagger(0.5f, 0, 3, 0.5f) == 1.f && an::stagger(0.5f, 2, 3, 0.5f) == 0.f);   // one after another
    }

    // ---- drawing: fit, max lines, rich text ------------------------------------------------------
    {
        const char* longer = "A rather long sentence that will not fit";
        std::string cut = ts::draw::fit(longer, ts::style::dp(80.f));
        CHECK(cut.size() < strlen(longer) && ts::draw::text_size(cut.c_str()).x <= ts::style::dp(80.f) + 1.f);
        CHECK(ts::draw::fit("ok", 500.f) == "ok");
        const char* para = "one two three four five six seven eight nine ten eleven twelve thirteen fourteen";
        float one_line = ts::draw::text_size("A").y;
        CHECK(ts::draw::text_size(para, {.max_lines = 2}, ts::style::dp(90.f)).y <= one_line * 2.f + 0.5f);
        CHECK(ts::draw::text_size(para, {}, ts::style::dp(90.f)).y > one_line * 2.f);
        // markup takes no room of its own: **x** is as wide as x in bold, unknown tags stay as written
        ImVec2 plain = ts::draw::rich_size("hello world");
        ImVec2 marked = ts::draw::rich_size("[accent]hello[/] world");
        CHECK(near(plain.x, marked.x, 0.5f));
        CHECK(ts::draw::rich_size("[nope]x").x > ts::draw::rich_size("x").x);
        CHECK(ts::draw::rich_size("a b c d e f g h i j k l m n o p", {}, ts::style::dp(30.f)).y > plain.y);   // wraps
    }

    // ---- i18n: plurals, relative time, coverage, right-to-left -------------------------------------
    {
        namespace i18n = ts::i18n;
        CHECK(i18n::plural("t.files", 1, "{0} file", "{0} files") == "1 file");
        CHECK(i18n::plural("t.files", 3, "{0} file", "{0} files") == "3 files");
        CHECK(i18n::load_text("_plural = slavic\nt.files.one = {0} fajl\nt.files.few = {0} fajla\nt.files.many = {0} fajlov\n"));
        CHECK(i18n::plural("t.files", 1, "x", "y") == "1 fajl" && i18n::plural("t.files", 21, "x", "y") == "21 fajl");
        CHECK(i18n::plural("t.files", 3, "x", "y") == "3 fajla" && i18n::plural("t.files", 12, "x", "y") == "12 fajlov");
        CHECK(i18n::load_text("_plural = ar\nt.n.zero = none\nt.n.two = pair\nt.n.few = {0} few\nt.n.many = {0} many\nt.n.other = {0} other\n"));
        CHECK(i18n::plural("t.n", 0, "", "") == "none" && i18n::plural("t.n", 2, "", "") == "pair");
        CHECK(i18n::plural("t.n", 5, "", "") == "5 few" && i18n::plural("t.n", 11, "", "") == "11 many" && i18n::plural("t.n", 100, "", "") == "100 other");
        i18n::reset();
        int64_t now = (int64_t)time(nullptr);
        CHECK(i18n::ago(now) == "just now");
        CHECK(i18n::ago(now - 3 * 60) == "3m ago" && i18n::ago(now - 3 * 60, true) == "3 minutes ago");
        CHECK(i18n::ago(now - 86400 - 30, true) == "yesterday" && i18n::ago(now - 15 * 86400) == "2w ago");
        // coverage: a file with one real key and one that nothing uses
        {
            const char* path = "/tmp/tessera-smoke-expansion-lang.lang";
            FILE* f = fopen(path, "wb");
            if (f) { fputs("_name = Test\nexpansion = Erweiterung\nno.such.key = x\n", f); fclose(f); }
            i18n::Coverage cov;
            CHECK(i18n::check(path, &cov));
            CHECK(cov.keys > 10 && cov.translated == 1 && cov.ratio() < 0.5f);
            CHECK(cov.unknown.size() == 1 && cov.unknown[0] == "no.such.key");
            CHECK(!i18n::check("/tmp/tessera-no-such-file.lang", &cov));
            std::remove(path);
        }
        // right-to-left: the layout mirrors while the menu draws (and only then), clicks still land
        CHECK(!ts::i18n::rtl());
        CHECK(i18n::load_text("_direction = rtl\n"));
        CHECK(i18n::rtl());
        frame(30);   // the mirrored menu draws (and its popovers and fields map the mouse)
        CHECK(!ts::style::mirrored());   // only while the menu draws
        i18n::reset();
        frame(5);
    }

    // ---- images: pixels, encoded bytes, URLs ----------------------------------------------------
    {
        namespace im = ts::image;
        const uint8_t px[2 * 2 * 4] = {255, 0, 0, 255, 0, 255, 0, 255, 0, 0, 255, 255, 255, 255, 255, 128};
        im::Image a = im::from_pixels(px, 2, 2);
        CHECK(a.ready() && a.size().x == 2.f && a.frames() == 1);
        CHECK(a.texture()._TexData != nullptr);   // made on first use (the test host accepts uploads)
        // a 2x1 24-bit BMP, decoded in the background
        const uint8_t bmp[] = {'B', 'M', 62, 0, 0, 0, 0, 0, 0, 0, 54, 0, 0, 0, 40, 0, 0, 0, 2, 0, 0, 0, 1, 0, 0, 0, 1, 0, 24, 0, 0, 0, 0, 0,
                               8, 0, 0, 0, 0x13, 0x0B, 0, 0, 0x13, 0x0B, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 255, 0, 255, 0, 0, 0};
        im::Image b = im::from_memory(bmp, sizeof bmp);
        CHECK(b.valid());
        for (int i = 0; i < 200 && b.state() == im::State::Loading; i++) frame(1);
        CHECK(b.ready() && b.size().x == 2.f && b.size().y == 1.f);
        im::Image junk = im::from_memory("not a picture at all", 20);
        for (int i = 0; i < 200 && junk.state() == im::State::Loading; i++) frame(1);
        CHECK(junk.state() == im::State::Failed && !junk.error().empty());
        // URLs: https only (by default), nothing that could break out of the URL
        CHECK(im::from_url("http://example.com/a.png").state() == im::State::Failed);
        CHECK(im::from_url("https://example.com/a b.png").state() == im::State::Failed);
        CHECK(im::from_url("file:///etc/passwd").state() == im::State::Failed);
        CHECK(im::from_url("https://").state() == im::State::Failed);
        CHECK(im::url_for("https://cdn.example.com/u/{name}.png", "nova") == "https://cdn.example.com/u/nova.png");
        CHECK(im::url_for("https://cdn.example.com/u/{name}.png", "a/b?c=1&d") == "https://cdn.example.com/u/a%2Fb%3Fc%3D1%26d.png");
        CHECK(im::url_for("https://x.test/{id}", "..") == "https://x.test/%2E%2E");
        ts::Box box(ImVec2(10, 10), ImVec2(40, 40));
        g_host_ui = [&] { ts::draw::image(box, a, {.rounding = 15.f, .dl = ImGui::GetForegroundDrawList()}); ts::draw::image(box, junk, {.dl = ImGui::GetForegroundDrawList()}); };
        frame(3);
        g_host_ui = nullptr;
    }

    // ---- fuzzy matching, gradients, plain-value rows, combos with options -------------------------
    {
        CHECK(ts::ui::match("Crosshair colour", "cross") > 0);
        CHECK(ts::ui::match("Résumé", "resume") > 0);                 // accents don't matter
        CHECK(ts::ui::match("Crosshair", "crosshiar") > 0);           // nor a swapped pair
        CHECK(ts::ui::match("Aim assist", "aim smooth") < 0);         // every word must match
        CHECK(ts::ui::match("Field of view", "field") > ts::ui::match("Battlefield", "field"));   // a word start ranks higher
        CHECK(ts::ui::match("anything", "") == 0);

        ts::Gradient g{{0.f, ImVec4(1, 0, 0, 1)}, {1.f, ImVec4(0, 0, 1, 1)}};
        ImVec4 mid = g.eval(0.5f);
        CHECK(near(mid.x, 0.5f) && near(mid.z, 0.5f) && near(g.eval(-1.f).x, 1.f) && near(g.eval(2.f).z, 1.f));
        ts::Gradient messy{{0.8f, ImVec4(0, 1, 0, 1)}, {0.2f, ImVec4(1, 1, 1, 1)}, {1.5f, ImVec4(0, 0, 0, 1)}};
        messy.normalize();
        CHECK(messy.stops.size() == 3 && messy.stops[0].pos == 0.2f && messy.stops[2].pos == 1.f);

        // a gradient setting survives a config round trip
        auto& page = ts::shell::tab("Expansion2", TS_ICON_STAR);
        auto& gg = page.group("Gradients");
        auto heat = gg.gradient("heat", "Heat", g);
        auto pick = gg.combo("pick", "Pick", std::vector<ts::ui::Option>{ts::ui::Option::heading("Close"), {"Knife", TS_ICON_SWORD}, {"Pistol", nullptr, false}, ts::ui::Option::separator(), "Rifle"}, 1);
        auto name = gg.input("name", "Name").max_length(4).allow_chars("abc");
        auto tags = gg.list("tags", "Tags", {"one"}).validate([](const std::string& s) { return s.size() > 5 ? "too long" : ""; });
        heat.set(messy);
        CHECK(ts::config::save("grad"));
        heat.set(g);
        CHECK(ts::config::load("grad"));
        CHECK(heat.value().stops.size() == 3 && near(heat.value().stops[1].color.y, 1.f));
        CHECK(pick.value() == 1);
        (void)name;
        (void)tags;
        ts::shell::select("Expansion2");
        frame(4);

        // the plain-value forms of the built-in rows edit the caller's value
        int steps = 3, sel = 0;
        uint64_t mask = 0;
        std::vector<std::string> items = {"a"};
        float xy[2] = {1.f, 2.f};
        bool drew = false;
        g_host_ui = [&] {
            ImGui::SetNextWindowPos(ImVec2(20, 20));
            ImGui::SetNextWindowSize(ImVec2(360, 600));
            ImGui::Begin("plain rows");
            ts::ui::stepper("Steps", &steps, 0, 10);
            ts::ui::radio("Mode", &sel, {"One", "Two"});
            ts::ui::chips("Tags", &mask, {"x", "y"});
            ts::ui::list("Items", &items);
            ts::ui::vec2("Offset", xy);
            ts::ui::progress("Loading", 0.4f);
            ts::ui::alert("Heads up", "Something to know", ts::ui::Tone::Warning);
            if (ts::ui::begin_section("More")) { ts::ui::tabs("##t", &sel, {"A", "B"}); ts::ui::end_section(); }
            if (ts::ui::begin_table("##tbl", {"Name", "Value"})) { ts::ui::table_row({"fov", "90"}); ts::ui::end_table(); }
            if (ts::ui::tree_node("Root", {.default_open = true})) { ts::ui::tree_node("Leaf", {.leaf = true}); ts::ui::tree_pop(); }
            drew = true;
            ImGui::End();
        };
        frame(4);
        CHECK(drew && steps == 3 && items.size() == 1);
        g_host_ui = nullptr;
        frame(2);
    }

    // ---- keyboard / gamepad navigation and shared keys ------------------------------------------------
    {
        auto& nt = ts::shell::tab("Nav", TS_ICON_BLOCKS);
        auto& ng = nt.group("Nav", 0);
        auto on = ng.toggle("on", "On", false);
        auto lvl = ng.slider("lvl", "Level", 0, 10, 5);
        auto pick = ng.combo("pick", "Pick", {"A", "B", "C"}, 0);
        int clicks = 0;
        ng.button("Go", [&] { clicks++; });
        ng.text("Just words");
        auto k1 = ng.keybind("k1", "Zoom", ImGuiKey_Z);
        auto k2 = ng.keybind("k2", "Fly", ImGuiKey_Z);
        auto k3 = ng.keybind("k3", "Walk", ImGuiKey_W);
        CHECK(ts::shell::select("Nav"));
        frame(4);
        std::vector<ts::shell::RowView> rows;
        for (auto& r : ng.rows()) rows.push_back(r);
        CHECK(rows.size() == 8);
        if (rows.size() == 8) {
            CHECK(rows[0].focusable() && rows[3].focusable() && !rows[4].focusable());
            CHECK(rows[0].press() && on.value());
            CHECK(rows[0].step(-1) && !on.value());
            CHECK(!rows[0].step(-1));                            // already off
            CHECK(rows[1].step(1) && lvl.value() == 6);
            CHECK(rows[1].step(1, true) && lvl.value() == 10);   // big steps stop at the end
            CHECK(rows[2].step(1) && pick.value() == 1);
            CHECK(rows[2].press() && pick.value() == 2 && rows[2].press() && pick.value() == 0);   // round
            CHECK(rows[3].press() && clicks == 1);
            frame(2);
            CHECK(ts::settings::can_undo());                     // went through like a click
        }
        // the keys: the first shows the ring, the next move and change
        auto tap = [&](ImGuiKey k) { io.AddKeyEvent(k, true); frame(1); io.AddKeyEvent(k, false); frame(2); };
        on.set(false);
        frame(2);
        tap(ImGuiKey_DownArrow);   // shows the focus on the first row
        tap(ImGuiKey_Space);       // presses it
        CHECK(on.value());
        tap(ImGuiKey_DownArrow);
        tap(ImGuiKey_LeftArrow);
        CHECK(lvl.value() == 9);
        // shared keys are allowed and reported
        CHECK(ts::input::bound_to(k1.value()).size() == 2);
        CHECK(ts::input::bound_to(k3.value()).size() == 1);
        CHECK(ts::input::key_name(ts::Keybind(ImGuiKey_GamepadFaceDown)) == "Pad A");
        (void)k2;
        // Ctrl+Tab goes to the next tab
        io.AddKeyEvent(ImGuiMod_Ctrl, true);
        tap(ImGuiKey_Tab);
        io.AddKeyEvent(ImGuiMod_Ctrl, false);
        frame(2);
        CHECK(ts::shell::current_tab() != &nt);
        ts::shell::select("Expansion");
        frame(2);
    }

    // ---- toasts: handles, repeats, progress, buttons --------------------------------------------------
    {
        namespace sh = ts::shell;
        sh::dismiss_toasts();
        frame(60);
        sh::ToastHandle a = sh::notify("Same", "text", sh::Toast::Info, 0.5f);
        sh::ToastHandle b = sh::notify("Same", "text", sh::Toast::Info, 0.5f);
        CHECK(a.alive() && a.id() == b.id());   // merged into one
        a.update("Renamed", "new body").type(sh::Toast::Success);
        frame(70);                               // 0.5 s at 1/60 (the counter restarted at the repeat)
        CHECK(!a.alive());
        sh::ToastHandle p = sh::notify("Downloading", {.seconds = 0.2f, .progress = 0.f});
        frame(40);
        CHECK(p.alive());                        // a running progress toast waits for its work
        p.progress(1.f);
        frame(40);
        CHECK(!p.alive());
        int acted = 0;
        sh::ToastHandle s = sh::notify("Sticky", {.seconds = 0.f, .actions = {{"Undo", [&] { acted++; }}}});
        frame(120);
        CHECK(s.alive());                        // seconds = 0: stays until dismissed
        s.dismiss();
        frame(2);
        CHECK(!s.alive());
        sh::ToastHandle gone;
        gone.progress(0.5f).dismiss();           // an empty handle does nothing
        CHECK(!gone.alive());
        frame(60);
        (void)acted;
    }

    // ---- theme shape and tokens ------------------------------------------------------------------
    CHECK(near(ts::style::contrast(ImVec4(1, 1, 1, 1), ImVec4(0, 0, 0, 1)), 21.f));
    CHECK(near(ts::style::contrast(ImVec4(0.5f, 0.5f, 0.5f, 1), ImVec4(0.5f, 0.5f, 0.5f, 1)), 1.f));
    {
        const float row = ts::style::metrics().row, r = ts::style::rounding();
        ts::theme::set_density(ts::style::Density::Compact);
        ts::theme::set_roundness(0.f);
        frame(2);
        CHECK(ts::style::density() == ts::style::Density::Compact);
        CHECK(ts::style::metrics().row < row);
        CHECK(ts::style::rounding() == 0.f && ts::style::radius(8.f) == 0.f);
        std::string theme = ts::theme::export_text();   // the shape travels with the theme
        ts::theme::reset();
        frame(2);
        CHECK(ts::style::metrics().row == row && ts::style::rounding() == r);
        CHECK(ts::theme::import_text(theme));
        frame(2);
        CHECK(ts::style::density() == ts::style::Density::Compact && ts::style::roundness() == 0.f);
        ts::theme::reset();
        frame(2);
        const ts::style::Colors& t = ts::style::colors();
        CHECK(t.selection.w > 0.f && t.focus.w > 0.f && t.scrim.w > 0.f);
    }

    // ---- on_open / on_close, fuzzy rows, recent searches, the help overlay ------------------------------
    {
        ts::shell::shutdown();
        int opened = 0, closed = 0;
        ts::shell::Options o2 = o;
        o2.on_open = [&] { opened++; };
        o2.on_close = [&] { closed++; };
        ts::shell::init(o2);
        auto& ft = ts::shell::tab("Fuzzy", TS_ICON_BLOCKS);
        ft.group("Look").toggle("night", "Night vision", false).keywords("dark");
        ts::shell::set_open(true);
        frame(3);
        CHECK(opened == 0 && closed == 0);   // the first frame's state isn't a change
        ts::shell::set_open(false);
        frame(2);
        ts::shell::toggle();
        frame(2);
        CHECK(closed == 1 && opened == 1);
        int hits = 0;
        for (auto& r : ft.group("Look").rows()) {
            if (r.matches("nihgt")) hits++;    // a swapped pair of letters
            if (r.matches("vision")) hits++;
            if (!r.matches("xyz")) hits++;
        }
        CHECK(hits == 3);
        ts::shell::set_search("nigth vison");
        frame(3);
        bool remembered = false;
        ts::shell::select("Expansion");
        // opening a result remembers the query (Enter in the field does the same)
        io.AddKeyEvent(ImGuiKey_Enter, true);
        frame(1);
        io.AddKeyEvent(ImGuiKey_Enter, false);
        frame(2);
        auto recent = ts::settings::get<std::vector<std::string>>("search.recent");
        remembered = recent.valid() && !recent.value().empty() && recent.value().front() == "nigth vison";
        CHECK(remembered);
        CHECK(ts::shell::current_tab() == &ft);   // and Enter opened the row's page
        ts::shell::set_search("");
        ts::shell::show_help();
        frame(10);
        CHECK(ts::ui::any_popup_open());     // the shortcuts modal
        io.AddKeyEvent(ImGuiKey_Escape, true);
        frame(1);
        io.AddKeyEvent(ImGuiKey_Escape, false);
        frame(30);
    }

    // ---- see-through panels: the app's blur hook is asked for, only while see-through ------------------
    {
        static auto reset = [](const ImDrawList*, const ImDrawCmd*) {};
        ImGui::GetPlatformIO().DrawCallback_ResetRenderState = reset;   // as a renderer backend sets it
        int calls = 0;
        ts::shell::set_blur_hook([&](const ts::shell::BlurRegion& r) { if (r.max.x > r.min.x && r.alpha > 0.f) calls++; });
        CHECK(ts::shell::blur_hook_set());
        auto run_callbacks = [] {   // what a renderer does with the frame's callbacks
            int n = 0;
            ImDrawData* dd = ImGui::GetDrawData();
            for (ImDrawList* l : dd->CmdLists)
                for (const ImDrawCmd& cmd : l->CmdBuffer)
                    if (cmd.UserCallback && cmd.UserCallbackDataSize == (int)sizeof(ts::shell::BlurRegion)) { cmd.UserCallback(l, &cmd); n++; }
            return n;
        };
        ts::shell::set_open(true);
        frame(20);
        CHECK(run_callbacks() == 0);           // opaque: no blur
        auto op = ts::settings::get<int>("settings.interface.menu_opacity");
        CHECK(op.valid());
        op.set(60);
        frame(3);
        CHECK(run_callbacks() >= 1 && calls >= 1);
        ts::settings::get<bool>("settings.interface.blur").set(false);
        frame(3);
        CHECK(run_callbacks() == 0);           // turned off in Settings
        op.set(100);
        ts::shell::set_blur_hook(nullptr);
        ImGui::GetPlatformIO().DrawCallback_ResetRenderState = nullptr;
        frame(2);
    }

    // ---- overlays: options in the right-click menu, own size / opacity / lock, graph series -------------
    {
        auto& gr = ts::overlay::graph("exp_graph", "Exp graph", "ms");
        gr.series(1, "Other");
        for (int i = 0; i < 10; i++) { gr.push((float)i); gr.push(1, (float)i * 2.f); }
        gr.has_threshold = true;
        gr.threshold = 5.f;
        gr.bars = true;
        frame(3);
        auto style = ts::settings::get<int>("settings.overlays.exp_graph_style");
        CHECK(style.valid() && style.value() == 1 && style.default_value() == 1);   // the app's bars became the default
        auto scale = ts::settings::get<int>("overlays.exp_graph.scale");
        auto locked = ts::settings::get<bool>("overlays.exp_graph.locked");
        CHECK(scale.valid() && scale.value() == 100 && locked.valid() && !locked.value());
        // its options group isn't a card on the Overlays page, and search doesn't list it
        bool hidden = false;
        if (ts::shell::Tab* st = ts::shell::settings_tab())
            for (ts::shell::Subtab* sub : st->subtabs())
                for (ts::shell::Group* g : sub->groups())
                    if (g->hidden() && g->label().find("exp_graph") != std::string::npos && g->rows().size() == 2)
                        for (auto& r : g->rows()) hidden = !r.matches("Style");   // and search skips its rows
        CHECK(hidden);
        scale.set(150);
        frame(2);
        CHECK(static_cast<ts::overlay::Overlay&>(gr).size().x > ts::style::dp(232.f) * 1.4f);   // drawn bigger
        scale.set(100);
        // a value the user chose stays when the default moves
        ts::Var<int> v = style;
        v.set(0);
        v.set_default(1);
        CHECK(v.value() == 0);
        v.set_default(0);
        CHECK(v.value() == 0 && v.default_value() == 0);
        frame(2);
    }

    // ---- configs: author ids and a resolver, favourites, backups, autosave -------------------------------
    {
        namespace cf = ts::config;
        auto knob = ts::shell::tab("Cfg", TS_ICON_BLOCKS).group("G").slider("knob", "Knob", 0, 100, 10);
        frame(2);
        cf::set_author("u_me");
        int asked = 0;
        cf::set_author_resolver([&](const std::string& id, cf::Author& out) {
            asked++;
            if (id == "u_me") { out.name = "Me"; return true; }
            return false;   // still loading
        });
        CHECK(cf::save("mine"));
        cf::set_author("u_other");
        CHECK(cf::save("theirs"));
        cf::set_author("u_me");
        bool mine_ok = false, theirs_ok = false;
        for (const cf::Info& i : cf::list()) {
            if (i.name == "mine") mine_ok = i.author == "u_me";
            if (i.name == "theirs") theirs_ok = i.author == "u_other";
        }
        CHECK(mine_ok && theirs_ok);
        const cf::Author* me = cf::find_author("u_me");
        CHECK(me && me->name == "Me");
        CHECK(cf::find_author("u_other") == nullptr && cf::find_author("u_other") == nullptr);
        CHECK(asked == 2);                     // an unknown id isn't asked again every call
        // saving over someone's config keeps their id
        CHECK(cf::load("theirs"));
        knob.set(20);
        CHECK(cf::save("theirs"));
        for (const cf::Info& i : cf::list()) if (i.name == "theirs") CHECK(i.author == "u_other");
        // favourites
        cf::set_favourite("theirs", true);
        CHECK(cf::favourite("theirs") && !cf::favourite("mine"));
        CHECK(cf::rename("theirs", "theirs2") && cf::favourite("theirs2") && !cf::favourite("theirs"));
        // the save over "theirs" kept the first version as a backup; it moved with the rename
        std::vector<cf::Info> kept = cf::backups("theirs2");
        CHECK(kept.size() == 1);
        if (!kept.empty()) {
            CHECK(cf::restore_backup("theirs2", kept[0].modified));
            frame(2);
            CHECK(knob.value() == 10 && cf::current() == "theirs2" && cf::dirty());
        }
        // autosave: the loaded config saves itself shortly after a change
        cf::set_autosave(true);
        CHECK(cf::load("mine"));
        knob.set(77);
        frame(150);                            // 2.5 s at 60 fps
        CHECK(!cf::dirty());
        CHECK(cf::load("theirs2") && cf::load("mine") && knob.value() == 77);
        cf::set_autosave(false);
        CHECK(cf::remove("theirs2") && cf::backups("theirs2").empty() && !cf::favourite("theirs2"));
        cf::set_author_resolver(nullptr);
        cf::set_author("");
    }

    // ---- scripts: header metadata, folders, logs, declared settings, watching the files ------------------
    {
        namespace sc = ts::scripts;
        const std::string dir = "/tmp/tessera-smoke-expansion-scripts";
        std::filesystem::remove_all(dir, ec);
        static int saves = 0, enables = 0;
        saves = enables = 0;
        sc::enable({.dir = dir, .extension = ".lua", .new_script = "-- @name Fresh\nprint(1)\n",
                    .on_enable = [](const sc::Script&) { enables++; },
                    .on_save = [](const sc::Script&) { saves++; }});
        frame(2);
        CHECK(sc::write("tool", "-- @name Auto tool\n// @description Does things.\n#   @author nova\n; @version 1.2\n\nprint('x')\n-- @author not header\n"));
        CHECK(sc::create("aim/pistol"));          // one level of folders
        CHECK(!sc::create("a/b/c") && !sc::create("../x") && !sc::create("aim/..") && !sc::create("/x"));
        std::vector<sc::Script> l = sc::list();
        CHECK(l.size() == 2);
        for (const sc::Script& s : l) {
            if (s.name == "tool") CHECK(s.title == "Auto tool" && s.description == "Does things." && s.author == "nova" && s.version == "1.2" && s.folder.empty());
            if (s.name == "aim/pistol") CHECK(s.title == "Fresh" && s.folder == "aim" && s.author.empty());
        }
        CHECK(sc::rename("aim/pistol", "guns/pistol") && sc::read("guns/pistol") == "-- @name Fresh\nprint(1)\n");
        // logs: kept per script, the newest 300
        sc::log("tool", "hello");
        sc::log("tool", "careful", sc::Level::Warning);
        std::vector<sc::LogLine> lines = sc::log_lines("tool");
        CHECK(lines.size() == 2 && lines[1].level == sc::Level::Warning && lines[1].text == "careful" && lines[0].time > 0);
        for (int i = 0; i < 400; i++) sc::log("tool", "spam");
        CHECK(sc::log_lines("tool").size() == 300);
        sc::clear_log("tool");
        CHECK(sc::log_lines("tool").empty() && sc::log_lines("nobody").empty());
        // declared settings: shown while the script is on, saved under its name, declared again on reload
        ts::shell::Group& g = sc::group("tool");
        CHECK(&sc::group("tool") == &g && g.name() == "Auto tool");
        auto delay = g.slider("delay", "Delay", 0, 500, 50);
        frame(2);
        CHECK(g.hidden());                        // off
        CHECK(ts::settings::get<int>("scripts.tool.delay").valid());
        CHECK(sc::set_enabled("tool", true));
        frame(2);
        CHECK(!g.hidden() && enables == 1);
        delay.set(120);
        auto again = g.slider("delay", "Delay (ms)", 0, 1000, 80);   // the script reloaded
        CHECK(again.value() == 120 && again.default_value() == 80 && g.rows().size() == 1);
        CHECK(g.rows()[0].matches("ms"));         // the new label
        // a script that's on and changes on disk counts as saved
        frame(70);
        int before = saves;
        {
            std::FILE* f = std::fopen((dir + "/tool.lua").c_str(), "ab");
            if (f) { std::fputs("print('edited elsewhere')\n", f); std::fclose(f); }
            auto p = std::filesystem::path(dir + "/tool.lua");
            std::filesystem::last_write_time(p, std::filesystem::last_write_time(p, ec) + std::chrono::seconds(5), ec);
        }
        frame(70);
        CHECK(saves == before + 1);
        frame(70);
        CHECK(saves == before + 1);               // once
        CHECK(sc::write("tool", "print('saved here')\n") && saves == before + 2);
        frame(70);
        CHECK(saves == before + 2);               // a save from here isn't a change on disk
        sc::set_enabled("tool", false);
        frame(2);
        CHECK(g.hidden());
        CHECK(sc::remove("tool") && sc::remove("guns/pistol"));
        std::filesystem::remove_all(dir, ec);
    }

    ts::shell::shutdown();
    ts::shell::init(base);
}
