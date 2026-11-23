// An overlay of the host's own, written against the public Overlay API only (this file sees the
// public part of the single header). It must get what the built-ins get: a toggle in Settings >
// Overlays with its own rows under it, placement, fades, translations and typed lookup.
#include "smoke.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "overlay_test.cpp must only see the public header"
#endif

namespace {

bool near(float a, float b, float eps = 0.5f) { return std::fabs(a - b) <= eps; }

class Compass : public ts::overlay::Overlay {
public:
    ts::overlay::Opts defaults() const override { return {.draggable = false, .anchor = ts::overlay::Anchor::Top, .offset = {0, 20}}; }
    ImVec2 draw(ts::overlay::Ctx& c) override {
        draws++;
        pos = c.pos;
        ImVec2 size(ts::style::dp(120.f), ts::style::dp(40.f));
        ts::draw::card(ts::Box::at(c.pos, size), 1.f, -1.f, c.dl);
        ts::draw::text_in(ts::Box::at(c.pos, size), show_degrees.valid() && show_degrees.value() ? "N 0" : north.c_str(), {.align = ts::draw::Align::Center, .dl = c.dl});
        return size;
    }
    void settings(ts::shell::Group& g) override { show_degrees = g.toggle("compass_degrees", "Show degrees", true); }
    void strings(ts::component::Strings& s) override { s.text("north", north_src, north); }
    bool live() const override { return true; }

    int draws = 0;
    ImVec2 pos;
    ts::Var<bool> show_degrees;
    std::string north_src = "North", north = "North";
};

} // namespace

void overlay_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-overlay";
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    frame(3);

    Compass& compass = ts::overlay::add<Compass>("compass", "Compass");
    CHECK(ts::overlay::find<Compass>("compass") == &compass);
    CHECK(ts::overlay::find<ts::overlay::Graph>("compass") == nullptr);   // typed: another class doesn't match
    CHECK(&ts::overlay::add<Compass>("compass", "Compass") == &compass);  // the same id again is the same overlay
    CHECK(compass.id() == "compass" && std::string(compass.label()) == "Compass" && compass.visible());
    frame(30);

    // drawn at its anchor: top centre, 20 design px down
    CHECK(compass.draws > 0);
    CHECK(near(compass.pos.x, std::round((g_display.x - compass.size().x) * 0.5f)) && near(compass.pos.y, ts::style::dp(20.f)));
    // live data keeps frames coming while it's shown
    frame(120);
    CHECK(ts::shell::needs_frame());

    // its toggle and its own row live in Settings > Overlays and save with configs
    ts::Var<bool> on = ts::settings::get<bool>("overlays.compass.enabled");
    ts::Var<bool> degrees = ts::settings::get<bool>("settings.overlays.compass_degrees");
    CHECK(on.valid() && degrees.valid() && compass.show_degrees.setting() == degrees.setting());
    degrees.set(false);
    CHECK(ts::config::save("compass"));
    frame(2);
    degrees.set(true);
    CHECK(ts::config::load("compass") && !degrees.value());
    frame(5);

    // hiding fades it out, then it isn't drawn
    compass.set_visible(false);
    CHECK(!on.value());
    frame(60);
    int drawn = compass.draws;
    frame(5);
    CHECK(compass.draws == drawn);
    compass.set_visible(true);
    frame(30);
    CHECK(compass.draws > drawn);

    // its own text is translatable, under its key
    std::filesystem::create_directories(o.config_dir);
    std::string lang = o.config_dir + "/en.lang";
    CHECK(ts::i18n::export_template(lang.c_str()));
    {
        std::ifstream f(lang);
        std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        CHECK(t.find("settings.overlays.compass = Compass") != std::string::npos);
        CHECK(t.find("settings.overlays.compass.north = North") != std::string::npos);
        CHECK(t.find("settings.overlays.compass_degrees = Show degrees") != std::string::npos);
    }
    CHECK(ts::i18n::load_text("settings.overlays.compass = Kompass\nsettings.overlays.compass.north = Norden\n"));
    frame(2);
    CHECK(std::string(compass.label()) == "Kompass" && compass.north == "Norden");
    ts::i18n::reset();
    frame(2);
    CHECK(compass.north == "North");

    ts::shell::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::init(base);
    frame(3);
}
