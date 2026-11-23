// A component of the host's own, written against the public Component API only (this file sees
// the public part of the single header, like toolkit_host.cpp). It must get everything a built-in
// row gets: undo, configs, clamping, value binds, the right-click menu and search.
#include "smoke.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "component_test.cpp must only see the public header"
#endif

namespace {

bool near(float a, float b, float eps = 0.01f) { return std::fabs(a - b) <= eps; }

// Five stars; click one to rate. Per-row state (draw count, boxes) lives in the instance.
class Stars : public ts::component::Component<int> {
public:
    explicit Stars(Stars** self) { *self = this; }
    bool draw(ts::component::Ctx& c, int& v) override {
        draws++;
        row_box = c.row;
        label_box = c.label;
        control_box = c.control;
        bool changed = false;
        float size = ts::style::dp(18.f), gap = ts::style::dp(4.f);
        for (int i = 0; i < 5; i++) {
            ImVec2 a(c.control.min.x + i * (size + gap), c.control.center().y - size * 0.5f);
            ImGui::SetCursorScreenPos(a);
            ImGui::PushID(i);
            if (ImGui::InvisibleButton("##star", ImVec2(size, size))) { v = i + 1; changed = true; }
            ImGui::PopID();
            const ts::style::Colors& t = ts::style::colors();
            ts::draw::icon_in(ts::Box::at(a, ImVec2(size, size)), TS_ICON_STAR, {.color = i < v ? t.accent : t.faint});
        }
        return changed;
    }
    void clamp(int& v) const override { v = std::clamp(v, 0, 5); }
    std::string format(const int& v) const override { return std::to_string(v) + " stars"; }
    std::string search_text() const override { return "stars score"; }
    ImVec2 star(int i) const {   // centre of star i (0..4)
        float size = ts::style::dp(18.f), gap = ts::style::dp(4.f);
        return ImVec2(control_box.min.x + i * (size + gap) + size * 0.5f, control_box.center().y);
    }

    int draws = 0;
    ts::Box row_box, label_box, control_box;
};

// A display-only row of the host's own.
class Banner : public ts::component::Component<void> {
public:
    explicit Banner(int* draws) : draws_(draws) {}
    float height(float width) const override { (void)width; return ts::style::dp(24.f); }
    ts::component::Layout layout() const override { return ts::component::Layout::Full; }
    void draw(ts::component::Ctx& c) override {
        (*draws_)++;
        ts::draw::text_in(c.row, label(), {.color = ts::style::colors().muted});
    }

private:
    int* draws_;
};

} // namespace

void component_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-component";
    o.watermark = false;
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    ImGuiIO& io = ImGui::GetIO();

    Stars* stars = nullptr;
    int banner_draws = 0;
    auto& g = ts::shell::tab("Library", TS_ICON_STAR).group("Rating");
    auto rating = g.add<Stars>("rating", "Rating", 3, &stars).tooltip("How good it is").hotkey(ImGuiKey_F, 5);
    g.add<Banner>("Ratings sync across devices", &banner_draws);
    CHECK(stars != nullptr);
    CHECK(rating.valid() && rating.value() == 3);
    CHECK(ts::settings::get<int>("library.rating").setting() == rating.setting());
    ts::shell::set_open(true);
    CHECK(ts::shell::select("Library"));
    io.AddMousePosEvent(-100.f, -100.f);
    frame(90);

    // drawn in a carved row: a field row, label column on the left
    CHECK(stars->draws > 0 && banner_draws > 0);
    CHECK(near(stars->row_box.h(), ts::style::metrics().field));
    CHECK(!stars->label_box.empty() && stars->label_box.max.x < stars->control_box.min.x && near(stars->control_box.max.x, stars->row_box.max.x));
    CHECK(!ts::config::dirty() && !ts::settings::can_undo());

    // an edit: one undo step, the config is dirty
    click(stars->star(0));
    frame(30);
    CHECK(rating.value() == 1);
    CHECK(ts::config::dirty() && ts::settings::can_undo());
    CHECK(ts::settings::undo() && rating.value() == 3);
    CHECK(ts::settings::redo() && rating.value() == 1);

    // configs save and load it
    CHECK(ts::config::save("rated"));
    frame(30);
    rating.set(4);
    frame(30);
    CHECK(ts::config::load("rated") && rating.value() == 1);
    frame(30);

    // values from configs go through clamp()
    rating.set(9);   // set() trusts the app
    frame(2);
    std::string text = ts::config::export_text();
    ts::config::reset();
    frame(2);
    CHECK(rating.value() == 3);
    CHECK(ts::config::import_text(text) && rating.value() == 5);
    frame(30);

    // value binds: the default bind holds 5 while F is down
    rating.set(2);
    frame(30);
    io.AddKeyEvent(ImGuiKey_F, true);
    frame(3);
    CHECK(rating.value() == 5);
    io.AddKeyEvent(ImGuiKey_F, false);
    frame(3);
    CHECK(rating.value() == 2);

    // the right-click menu: Reset to default
    ImVec2 at(stars->label_box.min.x + 10.f, stars->row_box.center().y);
    click(at, 1);
    frame(30);
    float top = at.y + ts::style::dp(2) + ts::style::dp(6);
    click(ImVec2(at.x + 60.f, top + ts::style::dp(15)));
    CHECK(rating.value() == 3);
    frame(30);

    // attachments work on any row: a colour attached to a slider
    {
        auto gain = g.slider("gain", "Gain", 0.f, 10.f, 5.f).color(ImVec4(1, 0, 0, 1));
        frame(10);
        ts::Var<ImVec4> tint = gain.color_var();
        CHECK(tint.valid() && ts::settings::get<ImVec4>("library.gain.color").setting() == tint.setting());
        CHECK(gain.active() && tint.active());   // the colour follows its row
        // saved and loaded with configs
        tint.set(ImVec4(0, 0, 1, 1));
        frame(2);
        CHECK(ts::config::save("tinted"));
        frame(2);
        tint.set(ImVec4(0, 1, 0, 1));
        frame(2);
        CHECK(ts::config::load("tinted") && tint.value().z == 1.f && tint.value().y == 0.f);
        frame(30);
    }

    // narrow rows: a control that needs more room than the row has puts its label above it, and a
    // control that draws into the label column gets the room it took, once (no creeping)
    {
        auto& rg = ts::shell::tab("Library").group("Layout");
        ts::Box wide_label, wide_control, spill_control;
        float spill_row_h = 0.f, first_w = -1.f;
        rg.control<int>("wide", "Wide control", 0, [&](ts::component::Ctx& c, int&) {
            wide_label = c.label; wide_control = c.control;
            return false;
        }, {.min_width = 5000});
        rg.control<int>("spill", "Spills", 0, [&](ts::component::Ctx& c, int&) {
            spill_control = c.control;
            spill_row_h = c.row.h();
            if (first_w < 0.f) first_w = c.control.w();
            // a fixed 40 design px strip right-aligned, wider than the column it is given at first
            float need = ts::style::dp(40.f);
            c.dl->AddRectFilled(ImVec2(c.control.max.x - std::max(need, c.control.w()) - ts::style::dp(20.f), c.control.min.y), c.control.max, IM_COL32_WHITE);
            return false;
        });
        frame(5);
        CHECK(!wide_label.empty() && wide_label.max.y <= wide_control.min.y + 0.5f);   // stacked: label line, control under it
        CHECK(near(wide_control.min.x, wide_label.min.x) && near(wide_control.max.x, wide_label.max.x));   // the control spans the row
        float grown_w = spill_control.w();
        CHECK(grown_w >= first_w + ts::style::dp(20.f) - 1.f);   // given what it took
        frame(30);
        CHECK(near(spill_control.w(), grown_w));                  // and no more
        CHECK(near(spill_row_h, ts::style::metrics().field));      // still beside its label
    }

    // search matches the component's own words, and skips display-only rows
    ts::shell::set_search("score");
    frame(5);
    int before = stars->draws, banner_before = banner_draws;
    frame(10);
    CHECK(stars->draws > before);
    CHECK(banner_draws == banner_before);
    ts::shell::set_search("");
    frame(30);

    ts::shell::set_open(false);
    frame(60);
    ts::shell::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::init(base);
    frame(3);
}
