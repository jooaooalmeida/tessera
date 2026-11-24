// A host built only from Tessera's public API: this file sees the public part of the single
// header and nothing else, so using a private symbol here doesn't compile.
#include "smoke.h"

#include <cmath>
#include <filesystem>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "toolkit_host.cpp must only see the public header"
#endif

static bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

void toolkit_host(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-host";
    o.watermark = false;
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    frame(3);

    // --- theme, metrics, motion, drawing and Box ------------------------------------------------
    {
        const ts::style::Colors& c = ts::style::colors();
        CHECK(c.text.w > 0.f && c.surface.w > 0.f && c.accent.w > 0.f);
        CHECK(ts::style::dark());
        CHECK(near(ts::style::dp(10.f), 10.f * ts::shell::scale()));
        ts::style::Metrics m = ts::style::metrics();
        CHECK(near(m.row, ts::style::dp(30.f)) && m.field > m.row && m.slider > m.field);
        CHECK(ts::font::get() && ts::font::get(ts::style::Weight::Bold));
        CHECK(ts::style::text_size(ts::style::TextSize::Small) < ts::style::text_size());
        CHECK(ts::style::rounding(ts::style::Shape::Card) > ts::style::rounding(ts::style::Shape::Small));
        // the theme follows light / dark
        ts::theme::set_dark(false);
        frame(60);
        CHECK(!ts::style::dark() && ts::style::colors().bg.x > 0.8f);
        ts::theme::set_dark(true);
        frame(60);
        CHECK(ts::style::colors().bg.x < 0.2f);

        // a Box carves rows
        ts::Box row = ts::Box::at(ImVec2(10, 10), ImVec2(200, 30));
        ts::Box ctl = row.take_right(60.f, 8.f);
        CHECK(near(ctl.w(), 60.f) && near(row.w(), 132.f) && near(ctl.min.x, 150.f));
        ts::Box knob = ctl.right(20.f, 10.f);
        CHECK(near(knob.h(), 10.f) && near(knob.min.y, 20.f));

        // motion: an eased value settles at its target
        static int key;
        float v = 0.f;
        for (int i = 0; i < 120; i++) { frame(); v = ts::animation::anim(&key, 1.f); }
        CHECK(v == 1.f);
        CHECK(ts::animation::ease_out(0.f) == 0.f && ts::animation::ease_out(1.f) == 1.f);
        CHECK(!ts::animation::reduced() && ts::animation::distance(8.f) == 8.f);

        // drawing into the host's own window
        int drawn = 0;
        g_host_ui = [&] {
            ImGui::Begin("Host");
            ts::Box b = ts::Box::at(ImGui::GetCursorScreenPos(), ImVec2(ts::style::dp(160), ts::style::metrics().field));
            ts::draw::field(b, 0.f, 0.f);
            ts::draw::text_in(b.inset(ts::style::dp(10), 0), "Hello", {.color = ts::style::colors().muted});
            ts::draw::icon_in(b.take_right(b.h()), TS_ICON_SEARCH, {.color = ts::style::colors().faint});
            ts::draw::badge(ImVec2(b.max.x + 6, b.center().y), "NEW");
            ts::draw::check_mark(b.min, 16.f, 1.f, ts::style::colors().accent);
            ImVec2 sz = ts::draw::text_size("Hello");
            if (sz.x > 0 && sz.y > 0) drawn++;
            ImGui::Dummy(b.size());
            ImGui::End();
        };
        frame(3);
        g_host_ui = nullptr;
        CHECK(drawn == 3);
    }

    // --- popovers, menus and tooltips in a host window -----------------------------------------
    {
        ts::shell::set_open(false);
        frame(30);
        struct Pop { const char* id; ImVec2 at; ImVec2 size; ts::ui::PopoverOpts opts; ImVec2 win_pos, win_size; bool drawn; };
        Pop pops[] = {
            {"below", ImVec2(200, 150), ImVec2(80, 30), {.width = 200}, {}, {}, false},
            {"centred", ImVec2(500, 150), ImVec2(80, 30), {.width = 200, .align = 0.5f}, {}, {}, false},
            {"flip_up", ImVec2(600, 760), ImVec2(80, 30), {.width = 200}, {}, {}, false},
            {"mirror", ImVec2(1240, 300), ImVec2(30, 30), {.width = 200}, {}, {}, false},
            {"right", ImVec2(1000, 400), ImVec2(30, 30), {.width = 160, .side = ts::ui::Side::Right, .align = 0.5f}, {}, {}, false},
            {"fit", ImVec2(200, 400), ImVec2(80, 30), {}, {}, {}, false},
        };
        int picked = -1;
        bool fit_open = false;   // read inside the frame: popover ids live in the window's id stack
        ImVec2 ctx_pos(-1, -1), ctx_size;
        bool ctx_request = false;
        g_host_ui = [&] {
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(g_display);
            ImGui::Begin("Host", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoBringToFrontOnFocus);
            for (Pop& p : pops) {
                ImGui::SetCursorScreenPos(p.at);
                ImGui::PushID(p.id);
                bool clicked = ImGui::InvisibleButton("##opener", p.size);
                ImGui::PopID();
                if (clicked) ts::ui::toggle_popover(p.id);   // same id scope as begin_popover below
                p.drawn = false;
                if (ts::ui::begin_popover(p.id, p.opts)) {
                    p.drawn = true;
                    p.win_pos = ImGui::GetWindowPos();
                    p.win_size = ImGui::GetWindowSize();
                    ts::ui::menu_header("Subtitles", "3 tracks");
                    if (ts::ui::menu_item("Off", {.checked = picked == 0})) picked = 0;
                    if (ts::ui::menu_item("English", {.hint = "en", .checked = picked == 1})) picked = 1;
                    ts::ui::menu_separator();
                    ts::ui::menu_item("Keep", {.icon = TS_ICON_PIN, .keep_open = true});
                    ts::ui::end_popover();
                }
            }
            fit_open = ts::ui::popover_open("fit");
            if (ctx_request) { ts::ui::open_context_menu("ctx"); ctx_request = false; }
            if (ts::ui::begin_context_menu("ctx")) {
                ctx_pos = ImGui::GetWindowPos();
                ctx_size = ImGui::GetWindowSize();
                ts::ui::menu_item("Copy", {.icon = TS_ICON_COPY, .hint = "Ctrl+C"});
                ts::ui::menu_item("Delete", {.icon = TS_ICON_TRASH, .danger = true});
                ts::ui::end_context_menu();
            }
            ImGui::End();
        };
        frame(2);
        auto open_and_settle = [&](Pop& p) {
            click(ImVec2(p.at.x + p.size.x * 0.5f, p.at.y + p.size.y * 0.5f));
            frame(40);
        };
        ImGuiIO& io = ImGui::GetIO();
        const float gap = ts::style::dp(6);

        open_and_settle(pops[0]);   // below, start-aligned
        CHECK(pops[0].drawn && near(pops[0].win_pos.x, 200.f) && near(pops[0].win_pos.y, 180.f + gap) && near(pops[0].win_size.x, 200.f));
        open_and_settle(pops[1]);   // centred on its opener; opening it closed the first one
        CHECK(!pops[0].drawn && pops[1].drawn && near(pops[1].win_pos.x, 500.f + (80.f - 200.f) * 0.5f));
        open_and_settle(pops[2]);   // no room below: flips above
        CHECK(pops[2].drawn && near(pops[2].win_pos.y + pops[2].win_size.y, 760.f - gap) && pops[2].win_size.y > 60.f);
        open_and_settle(pops[3]);   // at the right edge: end-aligned instead
        CHECK(pops[3].drawn && near(pops[3].win_pos.x + 200.f, 1270.f));
        open_and_settle(pops[4]);   // to the right, centred vertically
        CHECK(pops[4].drawn && near(pops[4].win_pos.x, 1030.f + gap) && near(pops[4].win_pos.y + pops[4].win_size.y * 0.5f, 415.f, 1.f));

        // fit the content: as wide as the widest row, and it stays that wide
        open_and_settle(pops[5]);
        float fit_w = pops[5].win_size.x;
        CHECK(pops[5].drawn && fit_w > ts::style::dp(120) && fit_w < ts::style::dp(300));
        frame(10);
        CHECK(near(pops[5].win_size.x, fit_w));
        // the anchor was captured at open time: moving the opener doesn't drag the popover along
        pops[5].at.y += 50.f;
        frame(5);
        CHECK(near(pops[5].win_pos.y, 430.f + gap));
        // a menu item closes the popover; keep_open rows don't
        float row_y = pops[5].win_pos.y + ts::style::dp(6) + ts::style::dp(30) + ts::style::dp(7) + ts::style::dp(32) + ts::style::dp(15);   // header, separator, "Off", into "English"
        click(ImVec2(pops[5].win_pos.x + 40.f, row_y));
        CHECK(picked == 1 && !fit_open);
        frame(40);
        CHECK(!pops[5].drawn);   // faded out
        pops[5].at.y -= 50.f;
        open_and_settle(pops[5]);
        float keep_y = pops[5].win_pos.y + pops[5].win_size.y - ts::style::dp(6) - ts::style::dp(15);
        click(ImVec2(pops[5].win_pos.x + 40.f, keep_y));
        CHECK(fit_open);
        // Esc closes it
        io.AddKeyEvent(ImGuiKey_Escape, true); frame(); io.AddKeyEvent(ImGuiKey_Escape, false); frame();
        CHECK(!fit_open);
        frame(40);

        // a context menu opens at the mouse, flipping left near the right edge
        io.AddMousePosEvent(1270.f, 400.f);
        frame();
        ctx_request = true;
        frame(40);
        CHECK(ctx_pos.x >= 0.f && near(ctx_pos.x + ctx_size.x, 1270.f) && near(ctx_pos.y, 400.f + ts::style::dp(2)));
        click(ImVec2(20.f, 20.f));   // a click elsewhere closes it
        frame(40);

        // tooltips from a host window, before and after ts::shell::render()
        int fg_vtx = 0;
        g_host_ui_after = [&] { fg_vtx = ImGui::GetForegroundDrawList()->VtxBuffer.Size; };
        g_host_ui = [&] {
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(400, 300));
            ImGui::Begin("Host", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
            ImGui::SetCursorScreenPos(ImVec2(50, 50));
            ImGui::InvisibleButton("##tip", ImVec2(100, 30));
            ts::ui::tooltip("Subtitles (S)");
            ImGui::End();
        };
        io.AddMousePosEvent(300.f, 250.f);
        frame(60);
        int idle_vtx = fg_vtx;
        io.AddMousePosEvent(80.f, 60.f);
        frame(60);
        CHECK(fg_vtx > idle_vtx);
        io.AddMousePosEvent(300.f, 250.f);
        frame(5);
        CHECK(fg_vtx == idle_vtx);
        bool hovered_late = false;
        g_host_ui = nullptr;
        g_host_ui_after = [&] {   // the host's window drawn after ts::shell::render(): shown from the next frame
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(400, 300));
            ImGui::Begin("Host late", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
            ImGui::SetCursorScreenPos(ImVec2(50, 50));
            ImGui::InvisibleButton("##tip", ImVec2(100, 30));
            hovered_late = ImGui::IsItemHovered();
            ts::ui::tooltip("Late");
            ImGui::End();
            fg_vtx = ImGui::GetForegroundDrawList()->VtxBuffer.Size;
        };
        io.AddMousePosEvent(80.f, 60.f);
        frame(60);
        CHECK(hovered_late && fg_vtx > idle_vtx);
        g_host_ui_after = nullptr;
        io.AddMousePosEvent(-100.f, -100.f);
        frame(5);
    }

    // --- host integration: the delta clamp, needs_frame(), wants_mouse() / wants_keyboard() -----
    {
        ImGuiIO& io = ImGui::GetIO();
        g_host_ui = nullptr;
        ts::shell::set_open(false);
        io.AddMousePosEvent(-100.f, -100.f);
        frame(120);
        CHECK(!ts::shell::needs_frame());          // idle: a power-saving host can stop rendering
        CHECK(!ts::input::wants_mouse() && !ts::input::wants_keyboard());

        // after a 5 s idle stretch the host hands over a 5 s delta: that was sleep, not animation, so
        // Tessera takes a short first step and animations started now animate from their start
        static int key;
        ts::animation::anim(&key, 0.f);
        frame(1, 5.f);
        CHECK(near(ts::animation::dt(), 1.f / 240.f, 1e-5f));
        float v = ts::animation::anim(&key, 1.f);
        CHECK(v > 0.f && v < 0.2f);
        CHECK(ts::shell::needs_frame());           // that animation moved this frame
        frame(120);
        CHECK(!ts::shell::needs_frame());

        // a toast keeps the host rendering until it's gone
        ts::shell::notify("Saved", "", ts::shell::Toast::Success, 0.3f);
        frame(1, 5.f);                      // the first frame after idle doesn't eat its lifetime
        CHECK(ts::shell::needs_frame());
        frame(5);
        CHECK(ts::shell::needs_frame());
        frame(120);
        CHECK(!ts::shell::needs_frame());

        // opening the menu animates, then the menu sits still
        ts::shell::set_open(true);
        frame();
        CHECK(ts::shell::needs_frame());
        frame(240);
        CHECK(!ts::shell::needs_frame());
        // a theme change animates too
        ts::theme::set_dark(false);
        frame();
        CHECK(ts::shell::needs_frame());
        frame(240);
        CHECK(!ts::shell::needs_frame());
        ts::theme::set_dark(true);
        frame(240);

        // the mouse over the menu belongs to the UI; over the empty screen it's the app's
        io.AddMousePosEvent(640.f, 400.f);
        frame(3);
        CHECK(ts::input::wants_mouse());
        ts::shell::set_open(false);
        frame(60);
        CHECK(!ts::input::wants_mouse());

        // a host control animating on hover keeps frames coming while it moves
        bool hovered = false;
        g_host_ui = [&] {
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(300, 200));
            ImGui::Begin("Host", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground);
            ImGui::SetCursorScreenPos(ImVec2(20, 20));
            ImGui::InvisibleButton("##hover", ImVec2(100, 30));
            hovered = ImGui::IsItemHovered();
            ts::animation::anim(ImGui::GetItemID(), hovered ? 1.f : 0.f, 18.f);
            ImGui::End();
        };
        io.AddMousePosEvent(50.f, 30.f);
        frame(2);
        CHECK(hovered && ts::shell::needs_frame() && ts::input::wants_mouse());
        frame(120);
        CHECK(!ts::shell::needs_frame());
        g_host_ui = nullptr;
        io.AddMousePosEvent(-100.f, -100.f);
        frame(30);
    }

    // --- controls on plain values, in a host window ---------------------------------------------
    {
        ImGuiIO& io = ImGui::GetIO();
        bool loop = false, mute = false;
        float volume = 50.f;
        int quality = 0, speed = 1, clicks = 0, changes = 0;
        std::string name = "abc";
        ImVec4 tint(1, 0, 0, 1);
        ts::Keybind key;
        enum { Toggle, Check, Slider, Combo, Seg, Input, Color, Key, Button, Count };
        ImVec2 mn[Count], mx[Count];
        bool hovered_toggle_row = false;
        g_host_ui = [&] {
            ImGui::SetNextWindowPos(ImVec2(0, 0));
            ImGui::SetNextWindowSize(ImVec2(420, 700));
            ImGui::Begin("Player settings", nullptr, ImGuiWindowFlags_NoDecoration);
            auto rect = [&](int i) { mn[i] = ImGui::GetItemRectMin(); mx[i] = ImGui::GetItemRectMax(); };
            changes += ts::ui::toggle("Loop##loop", &loop); rect(Toggle);
            hovered_toggle_row = ImGui::IsItemHovered();
            ts::ui::tooltip("Play the file again when it ends");
            changes += ts::ui::checkbox("Mute", &mute); rect(Check);
            changes += ts::ui::slider("Volume", &volume, 0.f, 100.f, "%.0f%%"); rect(Slider);
            changes += ts::ui::combo("Quality", &quality, {"Auto", "1080p", "720p"}); rect(Combo);
            ImGui::SetNextItemWidth(300.f);
            changes += ts::ui::segmented("##speed", &speed, {"0.5x", "1x", "2x"}); rect(Seg);
            changes += ts::ui::input("Name", &name, "Your name"); rect(Input);
            changes += ts::ui::color("Tint", &tint); rect(Color);
            changes += ts::ui::keybind("Screenshot", &key); rect(Key);
            if (ts::ui::button("Apply", {.icon = TS_ICON_CHECK, .primary = true})) clicks++;
            rect(Button);
            ts::ui::badge("NEW");
            ImGui::End();
        };
        frame(3);
        const float row_w = mx[Toggle].x - mn[Toggle].x;
        CHECK(row_w > 380.f && near(mx[Toggle].y - mn[Toggle].y, ts::style::metrics().row));
        CHECK(near(mx[Slider].y - mn[Slider].y, ts::style::metrics().slider));

        click(ImVec2(mx[Toggle].x - 18.f, mn[Toggle].y + 15.f));   // the switch
        CHECK(loop && changes == 1);
        click(ImVec2(mn[Toggle].x + 20.f, mn[Toggle].y + 15.f));   // or anywhere on its row
        CHECK(!loop && changes == 2);
        io.AddMousePosEvent(mn[Toggle].x + 20.f, mn[Toggle].y + 15.f);
        frame(2);
        CHECK(hovered_toggle_row);   // the control is one item: tooltips and hover cover the row
        click(ImVec2(mn[Check].x + 9.f, mn[Check].y + 15.f));
        CHECK(mute);
        // the track starts and ends 7 design px in from the row's edges
        float track_y = mn[Slider].y + 20.f + 12.f;
        click(ImVec2(mn[Slider].x + 7.f + (row_w - 14.f) * 0.75f, track_y));
        CHECK(near(volume, 75.f, 1.f));
        // a combo opens its list below the field; picking a row closes it
        click(ImVec2(mx[Combo].x - 20.f, mn[Combo].y + 16.f));
        frame(30);
        click(ImVec2(mx[Combo].x - 60.f, mx[Combo].y + 6.f + 5.f + 30.f + 14.f));   // the second row
        CHECK(quality == 1);
        frame(30);
        // a bare segmented control spans the width it was given
        CHECK(near(mx[Seg].x - mn[Seg].x, 300.f));
        click(ImVec2(mn[Seg].x + 3.f + 98.f * 2.5f, mn[Seg].y + 16.f));
        CHECK(speed == 2);
        int before = changes;
        click(ImVec2(mx[Button].x - 10.f, mn[Button].y + 10.f));
        CHECK(clicks == 1 && changes == before);
        // typing into the text field; meanwhile keys belong to the UI
        click(ImVec2(mx[Input].x - 20.f, mn[Input].y + 16.f));
        io.AddInputCharactersUTF8("xyz");
        frame(2);
        CHECK(name == "abcxyz" && ts::input::wants_keyboard());
        click(ImVec2(mn[Input].x + 5.f, mx[Button].y + 100.f));   // elsewhere: the field lets go
        CHECK(!ts::input::wants_keyboard());
        // the key chip captures the next key
        click(ImVec2(mx[Key].x - 30.f, mn[Key].y + 16.f));
        frame(3);
        CHECK(ts::input::wants_keyboard());
        io.AddKeyEvent(ImGuiKey_F9, true); frame(); io.AddKeyEvent(ImGuiKey_F9, false); frame(2);
        CHECK(key.key == ImGuiKey_F9 && !ts::input::wants_keyboard());
        // the colour swatch opens a picker (and nothing changes until the user edits)
        before = changes;
        click(ImVec2(mx[Color].x - 19.f, mn[Color].y + 16.f));
        frame(30);
        CHECK(ts::input::wants_mouse() && changes == before && tint.x == 1.f);
        io.AddKeyEvent(ImGuiKey_Escape, true); frame(); io.AddKeyEvent(ImGuiKey_Escape, false); frame(30);
        g_host_ui = nullptr;
        io.AddMousePosEvent(-100.f, -100.f);
        frame(30);
    }

    // --- custom controls in a group: Group::control<T>, custom_row, Ref::menu_item ------------
    {
        ts::Box ctl, label, row;
        bool disabled = false, dir_enabled = true;
        int draws = 0, detected = 0, rows_drawn = 0;
        auto& g = ts::shell::tab("Host", TS_ICON_PLAY).group("Player");
        auto dir = g.control<std::string>("video_dir", "Video folder", "", [&](ts::component::Ctx& c, std::string& v) {
            ctl = c.control; label = c.label; row = c.row; disabled = c.disabled; draws++;
            ts::Box b = c.control;
            ImGui::SetCursorScreenPos(b.take_right(ts::style::dp(84), ts::style::dp(6)).min);
            bool changed = false;
            if (ts::ui::button("Browse", {.icon = TS_ICON_FOLDER_OPEN, .size = {84, 32}})) { v = "/videos/new"; changed = true; }
            ts::draw::text_in(b, v.empty() ? "Not set" : v.c_str(), {.color = ts::style::colors().muted});
            return changed;
        })
            .tooltip("Where the player looks for the next episode")
            .enabled_if([&] { return dir_enabled; }, "Turn on the library first")
            .menu_item("Detect automatically", TS_ICON_WAND_SPARKLES, [&] { detected++; });
        int crf_seen = -1;
        auto crf = g.control<int>("crf", "Quality", 23, [&](ts::component::Ctx& c, int& v) {
            crf_seen = v;
            ImGui::SetNextItemWidth(c.control.w());
            return ts::ui::slider("##crf", &v, 0, 51);
        }, {.height = 30});
        g.custom_row([&](ts::component::Ctx& c) { rows_drawn++; ts::draw::text_in(c.row, "Encoder: x264", {.color = ts::style::colors().faint}); }, {.height = 20, .full_width = true});
        ts::shell::set_open(true);
        CHECK(ts::shell::select("Host"));
        frame(90);
        CHECK(draws > 0 && rows_drawn > 0 && crf_seen == 23);
        // the row is carved: label on the left, the control on the right
        CHECK(!ctl.empty() && near(ctl.max.x, row.max.x) && label.max.x < ctl.min.x && near(row.h(), ts::style::dp(32)));
        CHECK(dir.value().empty() && !ts::config::dirty());

        // clicking the host's button changes the value: an undo step, and the config is dirty
        ImVec2 browse(ctl.max.x - ts::style::dp(42), ctl.center().y);
        click(browse);
        frame(30);
        CHECK(dir.value() == "/videos/new");
        CHECK(ts::config::dirty() && ts::settings::can_undo());
        CHECK(ts::settings::undo() && dir.value().empty());
        CHECK(ts::settings::redo() && dir.value() == "/videos/new");
        // saved with the config, like any setting
        CHECK(ts::config::save("host"));
        frame(30);
        CHECK(!ts::config::dirty());
        dir.set("/elsewhere");
        frame(30);
        CHECK(ts::config::dirty());
        CHECK(ts::config::load("host") && dir.value() == "/videos/new");
        frame(30);

        // enabled_if greys it out: the control knows, and its ImGui items are disabled
        dir_enabled = false;
        frame(30);
        CHECK(disabled);
        dir.set("");
        frame(5);
        click(browse);
        frame(5);
        CHECK(dir.value().empty());   // the button did nothing
        dir_enabled = true;
        frame(30);
        CHECK(!disabled);

        // the right-click menu: Reset / Copy / Paste, then the host's own rows
        dir.set("/videos/new");
        frame(30);
        ImVec2 at(label.min.x + 10.f, row.center().y);
        click(at, 1);
        frame(30);
        float top = at.y + ts::style::dp(2) + ts::style::dp(6);
        click(ImVec2(at.x + 60.f, top + 3 * ts::style::dp(32) + ts::style::dp(9) + ts::style::dp(15)));   // past the separator
        CHECK(detected == 1);
        frame(30);
        click(at, 1);
        frame(30);
        click(ImVec2(at.x + 60.f, top + ts::style::dp(15)));   // Reset to default
        CHECK(dir.value().empty());
        frame(30);

        // search finds custom controls by label (and draws them in the results)
        ts::shell::set_search("video folder");
        int before = draws;
        frame(30);
        CHECK(draws > before);
        ts::shell::set_search("");
        frame(30);

        // a custom int control's own slider edits the setting
        CHECK(crf.value() == 23);
        crf.set(30);
        frame(5);
        CHECK(crf_seen == 30);
        CHECK(ts::settings::undo() && crf.value() == 23);
        ts::shell::set_open(false);
        frame(60);
    }

    // --- overlays as host UI: fixed, anchored, host-controlled, interactive --------------------
    {
        ImGuiIO& io = ImGui::GetIO();
        int skips = 0, picked = -1;
        ImVec2 at(-1, -1), size(0, 0), tracks_min, tracks_max, pop_pos(-1, -1), pop_size;
        auto& skip = ts::overlay::custom("skip_intro", "Skip intro", [&](ImDrawList*, ImVec2 pos, float) {
            at = pos;
            if (ts::ui::button("Skip intro", {.icon = TS_ICON_SKIP_FORWARD, .primary = true})) skips++;
            ImVec2 b = ImGui::GetItemRectMax();
            ImGui::SameLine(0.f, ts::style::dp(6));
            if (ts::ui::icon_button("##tracks", TS_ICON_CAPTIONS, {.lit = ts::ui::popover_open("tracks"), .tooltip = "Subtitles"}))
                ts::ui::toggle_popover("tracks");
            tracks_min = ImGui::GetItemRectMin();
            tracks_max = ImGui::GetItemRectMax();
            pop_pos = ImVec2(-1, -1);
            if (ts::ui::begin_popover("tracks", {.width = 220, .side = ts::ui::Side::Above, .align = 1.f})) {
                pop_pos = ImGui::GetWindowPos();
                pop_size = ImGui::GetWindowSize();
                if (ts::ui::menu_item("Off", {.checked = picked == 0})) picked = 0;
                if (ts::ui::menu_item("English", {.hint = "en", .checked = picked == 1})) picked = 1;
                ts::ui::end_popover();
            }
            return ImVec2(tracks_max.x - pos.x, std::max(b.y, tracks_max.y) - pos.y);
        }, {.draggable = false, .listed = false, .interactive = true, .anchor = ts::overlay::Anchor::BottomRight, .offset = {24, 96}});
        int hud_draws = 0;
        ImVec2 hud_at;
        ts::overlay::custom("hud", "HUD", [&](ImDrawList* dl, ImVec2 pos, float) {   // click-through
            hud_draws++;
            hud_at = pos;
            ts::draw::card(ts::Box::at(pos, ImVec2(120, 40)), 1.f, -1.f, dl);
            return ImVec2(120, 40);
        }, {.draggable = false, .listed = false, .anchor = ts::overlay::Anchor::TopLeft, .offset = {20, 20}});
        ts::shell::set_open(false);
        frame(60);
        CHECK(skip.visible() && !skip.opts().draggable && size.x == 0.f);
        size = ImVec2(tracks_max.x - at.x, tracks_max.y - at.y);
        // anchored to the bottom-right corner, the offset in from the edges
        CHECK(near(at.x + size.x, 1280.f - ts::style::dp(24), 1.f) && near(at.y + size.y, 800.f - ts::style::dp(96), 1.f));
        CHECK(near(hud_at.x, ts::style::dp(20)) && near(hud_at.y, ts::style::dp(20)) && hud_draws > 0);
        // its button takes the click, and the mouse belongs to the UI over it
        ImVec2 btn(at.x + 20.f, at.y + 10.f);
        io.AddMousePosEvent(btn.x, btn.y);
        frame(2);
        CHECK(ts::input::wants_mouse());
        click(btn);
        CHECK(skips == 1);
        // the click-through HUD never takes the mouse
        io.AddMousePosEvent(hud_at.x + 30.f, hud_at.y + 20.f);
        frame(2);
        CHECK(!ts::input::wants_mouse());

        // a popover opened from the overlay, above its button and end-aligned with it
        click(ImVec2((tracks_min.x + tracks_max.x) * 0.5f, (tracks_min.y + tracks_max.y) * 0.5f));
        frame(40);
        CHECK(pop_pos.x >= 0.f && near(pop_pos.y + pop_size.y, tracks_min.y - ts::style::dp(6)) && near(pop_pos.x + pop_size.x, tracks_max.x));
        click(ImVec2(pop_pos.x + 40.f, pop_pos.y + ts::style::dp(6) + ts::style::dp(32) + ts::style::dp(15)));
        CHECK(picked == 1);
        frame(40);
        CHECK(pop_pos.x < 0.f);   // closed and faded

        // resolution-independent: still in the corner at another display size
        g_display = ImVec2(1920, 1080);
        frame(30);
        CHECK(near(at.x + size.x, 1920.f - ts::style::dp(24), 1.f) && near(at.y + size.y, 1080.f - ts::style::dp(96), 1.f));
        g_display = ImVec2(1280, 800);
        frame(30);

        // with the menu open a fixed overlay doesn't move when dragged, and its controls still work
        ImVec2 before = at;
        ts::shell::set_open(true);
        frame(60);
        io.AddMousePosEvent(btn.x, btn.y); frame();
        io.AddMouseButtonEvent(0, true); frame();
        for (int i = 0; i < 10; i++) { io.AddMousePosEvent(btn.x - 20.f * i, btn.y - 20.f * i); frame(); }
        io.AddMouseButtonEvent(0, false); frame(30);
        CHECK(near(at.x, before.x) && near(at.y, before.y));
        click(btn);
        CHECK(skips == 2);

        // a draggable interactive overlay is a drag target while the menu is open
        ImVec2 tools_at(-1, -1);
        int tool_clicks = 0;
        ts::overlay::custom("tools", "Tools", [&](ImDrawList*, ImVec2 pos, float) {
            tools_at = pos;
            if (ts::ui::icon_button("##pin", TS_ICON_PIN)) tool_clicks++;
            return ImGui::GetItemRectSize();
        }, {.listed = false, .interactive = true, .anchor = ts::overlay::Anchor::TopRight, .offset = {20, 20}});
        frame(30);
        ImVec2 t0 = tools_at, grab(t0.x + 10.f, t0.y + 10.f);
        io.AddMousePosEvent(grab.x, grab.y); frame();
        io.AddMouseButtonEvent(0, true); frame();
        for (int i = 1; i <= 10; i++) { io.AddMousePosEvent(grab.x - 20.f * i, grab.y + 15.f * i); frame(); }
        io.AddMouseButtonEvent(0, false); frame(40);
        CHECK(near(tools_at.x, t0.x - 200.f, 2.f) && near(tools_at.y, t0.y + 150.f, 2.f) && tool_clicks == 0);
        ts::shell::set_open(false);
        frame(60);
        click(ImVec2(tools_at.x + 10.f, tools_at.y + 10.f));   // menu closed: it's a button again
        CHECK(tool_clicks == 1);

        // host-controlled: shown and hidden by the app, never part of a config
        CHECK(ts::config::save("host"));
        frame(30);
        CHECK(!ts::config::dirty());
        skip.set_visible(false);
        frame(60);
        CHECK(!skip.visible() && !ts::config::dirty());
        at = ImVec2(-1, -1);
        frame(2);
        CHECK(at.x < 0.f);   // faded out: not drawn
        skip.set_visible(true);
        frame(60);
        CHECK(at.x >= 0.f);
        ts::config::reset();   // a config reset doesn't touch it either
        frame(5);
        CHECK(skip.visible());
    }

    ts::shell::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::init(base);
    frame(3);
}
