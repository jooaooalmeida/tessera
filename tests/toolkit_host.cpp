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

void toolkit_host(const ts::Options& base) {
    ts::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-host";
    o.watermark = false;
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shutdown();
    ts::init(o);
    frame(3);

    // --- theme, metrics, motion, drawing and Box ------------------------------------------------
    {
        const ts::style::Colors& c = ts::style::colors();
        CHECK(c.text.w > 0.f && c.surface.w > 0.f && c.accent.w > 0.f);
        CHECK(ts::style::dark());
        CHECK(near(ts::style::dp(10.f), 10.f * ts::scale()));
        ts::style::Metrics m = ts::style::metrics();
        CHECK(near(m.row, ts::style::dp(30.f)) && m.field > m.row && m.slider > m.field);
        CHECK(ts::style::font() && ts::style::font(ts::style::Weight::Bold));
        CHECK(ts::style::text_size(ts::style::TextSize::Small) < ts::style::text_size());
        CHECK(ts::style::rounding(ts::style::Shape::Card) > ts::style::rounding(ts::style::Shape::Small));
        // the theme follows light / dark
        ts::set_dark(false);
        frame(60);
        CHECK(!ts::style::dark() && ts::style::colors().bg.x > 0.8f);
        ts::set_dark(true);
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
        for (int i = 0; i < 120; i++) { frame(); v = ts::motion::anim(&key, 1.f); }
        CHECK(v == 1.f);
        CHECK(ts::motion::ease_out(0.f) == 0.f && ts::motion::ease_out(1.f) == 1.f);
        CHECK(!ts::motion::reduced() && ts::motion::distance(8.f) == 8.f);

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

    ts::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::init(base);
    frame(3);
}
