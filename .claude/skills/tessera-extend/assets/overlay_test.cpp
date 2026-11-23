// Template: copy to tests/<name>_test.cpp. A test of overlay::Example through the public API
// only. Register it like the component tests (CMake tessera_smoke sources, tests/smoke.h,
// tests/smoke_test.cpp main()). tests/overlay_test.cpp is a complete example.
#include "smoke.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "example_overlay_test.cpp must only see the public header"
#endif

namespace {

bool near(float a, float b, float eps = 0.5f) { return std::fabs(a - b) <= eps; }

// Records where Tessera placed it.
class SpyExample : public ts::overlay::Example {
public:
    ImVec2 draw(ts::overlay::Ctx& c) override { pos = c.pos; draws++; return Example::draw(c); }
    ImVec2 pos;
    int draws = 0;
};

} // namespace

void example_overlay_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-example-overlay";
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    frame(3);

    SpyExample& ex = ts::overlay::add<SpyExample>("example", "Example");
    CHECK(ts::overlay::find<SpyExample>("example") == &ex);
    CHECK(ts::overlay::find<ts::overlay::Graph>("example") == nullptr);
    frame(30);

    // at its anchor (here: top centre, 20 design px down)
    CHECK(ex.draws > 0);
    CHECK(near(ex.pos.x, std::round((g_display.x - ex.size().x) * 0.5f)) && near(ex.pos.y, ts::style::dp(20.f)));

    // listed: its toggle and its own rows exist and save with configs
    ts::Var<bool> on = ts::settings::get<bool>("overlays.example.enabled");
    ts::Var<bool> compact = ts::settings::get<bool>("settings.overlays.example_compact");
    CHECK(on.valid() && compact.valid());
    compact.set(true);
    CHECK(ts::config::save("example"));
    compact.set(false);
    CHECK(ts::config::load("example") && compact.value());

    // hiding fades it out, then it isn't drawn
    ex.set_visible(false);
    frame(60);
    int drawn = ex.draws;
    frame(5);
    CHECK(ex.draws == drawn);
    ex.set_visible(true);
    frame(30);
    CHECK(ex.draws > drawn);

    // its text is in the language template, under its key
    std::filesystem::create_directories(o.config_dir);
    std::string lang = o.config_dir + "/en.lang";
    CHECK(ts::i18n::export_template(lang.c_str()));
    std::ifstream f(lang);
    std::string t((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
    CHECK(t.find("settings.overlays.example.unit = ms") != std::string::npos);

    ts::shell::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::init(base);
    frame(3);
}
