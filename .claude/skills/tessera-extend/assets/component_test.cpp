// Template: copy to tests/<name>_test.cpp. A test of component::Example through the public API
// only (tests/component_test.cpp is a complete example). Register it: add the file to
// add_executable(tessera_smoke ...) in CMakeLists.txt, declare
// `void example_test(const ts::shell::Options& o);` in tests/smoke.h, and call it from main() in
// tests/smoke_test.cpp after the other public tests.
#include "smoke.h"

#include <cmath>
#include <filesystem>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "example_test.cpp must only see the public header"
#endif

namespace {

// Records where Tessera put the row, so the test can click it. Group::add constructs the
// component, so it hands itself out through the constructor.
class SpyExample : public ts::component::Example {
public:
    SpyExample(SpyExample** self, int min, int max) : Example(min, max) { *self = this; }
    bool draw(ts::component::Ctx& c, int& v) override { row = c.row; control = c.control; draws++; return Example::draw(c, v); }
    ts::Box row, control;
    int draws = 0;
};

} // namespace

void example_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-example";
    o.watermark = false;
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);

    SpyExample* spy = nullptr;
    auto& g = ts::shell::tab("Example", TS_ICON_BOX).group("Example");
    auto ex = g.add<SpyExample>("value", "Value", 1 /* default */, &spy, 0, 10 /* constructor args */);
    CHECK(spy != nullptr);
    ts::shell::set_open(true);
    CHECK(ts::shell::select("Example"));
    ImGui::GetIO().AddMousePosEvent(-100.f, -100.f);
    frame(60);

    // it draws at the right size
    CHECK(spy->draws > 0 && std::fabs(spy->row.h() - ts::style::metrics().field) < 0.5f);

    // the mouse edits it: one undo step, the config is dirty
    click(spy->control.center());
    frame(10);
    CHECK(ex.value() == 2 && ts::settings::can_undo() && ts::config::dirty());
    CHECK(ts::settings::undo() && ex.value() == 1);

    // save and load restore it
    ex.set(3);
    frame(2);
    CHECK(ts::config::save("example"));
    ex.set(4);
    frame(2);
    CHECK(ts::config::load("example") && ex.value() == 3);

    // clamp keeps values from configs in range
    ex.set(99);                                  // set() trusts the app
    frame(2);
    std::string text = ts::config::export_text();
    ts::config::reset();
    CHECK(ts::config::import_text(text) && ex.value() == 10);

    ts::shell::set_open(false);
    frame(30);
    ts::shell::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::init(base);
    frame(3);
}
