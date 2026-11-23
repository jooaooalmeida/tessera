// The built-in components added after shadcn's catalogue (radio group, chips, stepper, progress,
// alert, info, button group, date picker, textarea), driven through the public API only.
#include "smoke.h"

#include <cmath>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>

#ifdef TESSERA_IMPLEMENTATION
#error "library_test.cpp must only see the public header"
#endif

namespace {
namespace tc = ts::component;

bool near(float a, float b, float eps = 0.6f) { return std::fabs(a - b) <= eps; }

// Built-ins with their row boxes recorded, so the test knows where to click.
struct RadioProbe : tc::Radio {
    using tc::Radio::Radio;
    ts::Box row;
    bool draw(tc::Ctx& c, int& v) override { row = c.row; return tc::Radio::draw(c, v); }
};
struct ChipsProbe : tc::Chips {
    using tc::Chips::Chips;
    ts::Box row;
    bool draw(tc::Ctx& c, uint64_t& v) override { row = c.row; return tc::Chips::draw(c, v); }
};
struct StepperProbe : tc::Stepper {
    using tc::Stepper::Stepper;
    ts::Box row, control;
    bool draw(tc::Ctx& c, int& v) override { row = c.row; control = c.control; return tc::Stepper::draw(c, v); }
};
struct ButtonsProbe : tc::Buttons {
    using tc::Buttons::Buttons;
    ts::Box row;
    void draw(tc::Ctx& c) override { row = c.row; tc::Buttons::draw(c); }
};
struct ProgressProbe : tc::Progress {
    using tc::Progress::Progress;
    ts::Box row;
    void draw(tc::Ctx& c) override { row = c.row; tc::Progress::draw(c); }
};
struct AlertProbe : tc::Alert {
    using tc::Alert::Alert;
    ts::Box row;
    void draw(tc::Ctx& c) override { row = c.row; tc::Alert::draw(c); }
};
struct InfoProbe : tc::Info {
    using tc::Info::Info;
    ts::Box label, control;
    void draw(tc::Ctx& c) override { label = c.label; control = c.control; tc::Info::draw(c); }
};

template <class T> T* last_probe = nullptr;
template <class T> struct Keep : T {   // remembers the newest instance
    template <class... A> explicit Keep(A&&... a) : T(std::forward<A>(a)...) { last_probe<T> = this; }
};

} // namespace

void library_test(const ts::shell::Options& base) {
    ts::shell::Options o = base;
    o.config_dir = "/tmp/tessera-smoke-library";
    o.watermark = false;
    std::error_code ec;
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::shutdown();
    ts::shell::init(o);
    ImGuiIO& io = ImGui::GetIO();
    io.AddMousePosEvent(-100.f, -100.f);

    // ---- date arithmetic -------------------------------------------------------------------------
    CHECK(tc::date_days(1970, 1, 1) == 0);
    CHECK(tc::date_days(2000, 3, 1) == 11017);
    CHECK(tc::date_days(1, 1, 1) == -719162 && tc::date_days(9999, 12, 31) == 2932896);   // DatePicker's default range
    {
        bool round_trip = true;
        for (int d = -800000; d < 3000000; d += 997) {
            int y, m, dd;
            tc::date_ymd(d, &y, &m, &dd);
            if (tc::date_days(y, m, dd) != d || m < 1 || m > 12 || dd < 1 || dd > 31) round_trip = false;
        }
        CHECK(round_trip);
        int y, m, d;
        tc::date_ymd(tc::date_days(2024, 2, 29), &y, &m, &d);   // a leap day
        CHECK(y == 2024 && m == 2 && d == 29);
        CHECK(tc::today_days() > tc::date_days(2020, 1, 1));
    }

    auto& tab = ts::shell::tab("Library", TS_ICON_BLOCKS);
    auto& g = tab.group("Choices", 0);
    auto radio = g.add<Keep<RadioProbe>>("quality", "Quality", 1, std::vector<std::string>{"Low", "Medium", "High"});
    auto chips = g.add<Keep<ChipsProbe>>("days", "Days", uint64_t(0b001), std::vector<std::string>{"Mon", "Tue", "Wed", "Thu", "Fri"});
    auto steps = g.add<Keep<StepperProbe>>("count", "Count", 3, 0, 5, 1, std::string("%d"));
    int pressed = 0, deleted = 0;
    auto& g2 = tab.group("Display", 1);
    g2.add<Keep<ButtonsProbe>>("Apply Delete", std::vector<tc::ButtonItem>{
        {.label = "Apply", .on_click = [&] { pressed++; }, .primary = true},
        {.label = "Delete", .on_click = [&] { deleted++; }, .danger = true, .confirm = true}});
    float progress = 0.25f;
    g2.add<Keep<ProgressProbe>>("Download", [&] { return progress; }, std::string("%.0f%%"));
    g2.add<Keep<AlertProbe>>("Heads up", tc::Tone::Warning, std::string("A long body that wraps onto more than one line when the card is narrow enough to need it."));
    g2.add<Keep<InfoProbe>>("Version", [] { return std::string("1.2.3"); });
    // the Group builders are short forms of the same components
    auto when = g.date("when", "When", tc::date_days(2026, 11, 23), tc::date_days(2026, 1, 1), tc::date_days(2026, 12, 31));
    auto notes = g.textarea("notes", "Notes", "", "Write something", 3);
    auto r2 = g.radio("mode", "Mode", {"A", "B"}, 1);
    auto c2 = g.chips("tags", "Tags", {"x", "y"}, 2);
    auto s2 = g.stepper("lives", "Lives", 1, 9, 3);
    auto today = g.date("start", "Start", -1000000);   // before the range: today
    g2.alert("Tip", "Body", tc::Tone::Info).progress("Busy", [] { return -1.f; }).info("Build", [] { return std::string("ok"); }, TS_ICON_CHECK);
    g2.buttons({{.label = "One", .on_click = [] {}}, {.label = "Two", .on_click = [] {}}});
    CHECK(ts::settings::get<int>("library.quality").setting() == radio.setting());
    CHECK(ts::settings::get<int>("library.when").setting() == when.setting());
    CHECK(r2.value() == 1 && c2.value() == 2 && s2.value() == 3 && notes.value().empty());
    CHECK(today.value() == tc::today_days());

    ts::shell::set_open(true);
    CHECK(ts::shell::select("Library"));
    frame(90);
    RadioProbe* rp = last_probe<RadioProbe>;
    ChipsProbe* cp = last_probe<ChipsProbe>;
    StepperProbe* sp = last_probe<StepperProbe>;
    ButtonsProbe* bp = last_probe<ButtonsProbe>;
    ProgressProbe* pp = last_probe<ProgressProbe>;
    AlertProbe* ap = last_probe<AlertProbe>;
    InfoProbe* ip = last_probe<InfoProbe>;
    CHECK(rp && cp && sp && bp && pp && ap && ip);
    if (!(rp && cp && sp && bp && pp && ap && ip)) return;
    CHECK(!ts::config::dirty() && !ts::settings::can_undo());

    // sizes: label line + 28 dp per radio option, a field-high stepper, the button and progress rows
    const float dp24 = ts::style::dp(24.f), dp28 = ts::style::dp(28.f);
    CHECK(near(rp->row.h(), dp24 + 3 * dp28));
    CHECK(near(sp->row.h(), ts::style::metrics().field));
    CHECK(near(sp->control.w(), std::round(ts::style::dp(116.f))));
    CHECK(near(bp->row.h(), ts::style::metrics().button));
    CHECK(near(pp->row.h(), std::round(ts::style::dp(38.f))));
    CHECK(ap->row.h() > ts::style::dp(50.f));   // title and a wrapped body
    CHECK(!ip->label.empty() && ip->control.max.x <= ip->label.max.x + ts::style::dp(400.f) && ip->control.w() > 0.f);

    // radio: clicking an option picks it, one undo step, saved with configs
    auto option = [&](int i) { return ImVec2(rp->row.min.x + ts::style::dp(8.f), rp->row.min.y + dp24 + dp28 * (float)i + dp28 * 0.5f); };
    click(option(2));
    frame(30);   // dirty() is refreshed every 0.25 s
    CHECK(radio.value() == 2);
    CHECK(ts::config::dirty() && ts::settings::can_undo());
    CHECK(ts::settings::undo() && radio.value() == 1);
    CHECK(ts::settings::redo() && radio.value() == 2);
    click(option(2));   // clicking the picked option changes nothing
    frame(5);
    CHECK(radio.value() == 2);

    // chips: the first chip sits under the label; clicking toggles its bit
    ImVec2 chip0(cp->row.min.x + ts::style::dp(14.f), cp->row.min.y + dp24 + ts::style::dp(14.f));
    click(chip0);
    frame(5);
    CHECK(chips.value() == 0);
    click(chip0);
    frame(5);
    CHECK(chips.value() == 1);

    // stepper: + and - step and stop at the ends
    const float fh = ts::style::metrics().field;
    ImVec2 plus(sp->control.max.x - fh * 0.5f, sp->control.center().y), minus(sp->control.max.x - sp->control.w() + fh * 0.5f, sp->control.center().y);
    click(plus);
    frame(5);
    CHECK(steps.value() == 4);
    click(plus); frame(5); click(plus); frame(5);
    CHECK(steps.value() == 5);
    click(minus);
    frame(5);
    CHECK(steps.value() == 4);

    // configs save and load the new kinds
    when.set(tc::date_days(2026, 6, 15));
    notes.set("first line\nsecond line");
    frame(2);
    CHECK(ts::config::save("lib"));
    frame(2);
    when.set(tc::date_days(2026, 2, 1));
    notes.set("");
    radio.set(0);
    frame(2);
    CHECK(ts::config::load("lib"));
    CHECK(when.value() == tc::date_days(2026, 6, 15) && notes.value() == "first line\nsecond line" && radio.value() == 2);
    frame(10);

    // values from configs go through clamp()
    radio.set(7);
    chips.set(~0ull);
    steps.set(99);
    when.set(tc::date_days(2030, 1, 1));
    frame(2);
    std::string text = ts::config::export_text();
    ts::config::reset();
    frame(2);
    CHECK(ts::config::import_text(text));
    CHECK(radio.value() == 2);                                  // the last option
    CHECK(chips.value() == 0b11111);                            // only existing options
    CHECK(steps.value() == 5);                                  // the max
    CHECK(when.value() == tc::date_days(2026, 12, 31));         // the last pickable date
    frame(10);

    // buttons: a plain click runs; a confirm button needs a second click, and times out
    float half = (bp->row.w() - ts::style::dp(8.f)) * 0.5f;
    ImVec2 apply(bp->row.min.x + half * 0.5f, bp->row.center().y), del(bp->row.max.x - half * 0.5f, bp->row.center().y);
    click(apply);
    frame(3);
    CHECK(pressed == 1);
    click(del);
    frame(3);
    CHECK(deleted == 0);   // armed
    click(del);
    frame(3);
    CHECK(deleted == 1);
    click(del);
    frame(200);            // more than 3 s later
    click(del);
    frame(3);
    CHECK(deleted == 1);   // re-armed, not run
    click(apply);          // a click elsewhere disarms
    frame(3);
    click(del);
    frame(3);
    CHECK(deleted == 1 && pressed == 2);
    io.AddMousePosEvent(-100.f, -100.f);
    frame(200);

    // display-only rows add no settings and keep the config clean
    ts::config::save("lib");
    frame(5);
    progress = 0.9f;
    frame(60);
    CHECK(!ts::config::dirty());

    // translations: options, the alert body and button labels are in the language template
    {
        std::string path = o.config_dir + "/template.lang";
        CHECK(ts::i18n::export_template(path.c_str()));
        std::ifstream f(path);
        std::stringstream ss;
        ss << f.rdbuf();
        std::string tpl = ss.str();
        CHECK(tpl.find("library.quality.options = Low | Medium | High") != std::string::npos);
        CHECK(tpl.find("library.days.options = Mon | Tue | Wed | Thu | Fri") != std::string::npos);
        CHECK(tpl.find(".body = A long body") != std::string::npos);
        CHECK(tpl.find(".buttons = Apply | Delete") != std::string::npos);
        // and a loaded language reaches them
        CHECK(ts::i18n::load_text("library.quality.options = Baixa | M\xC3\xA9" "dia | Alta\nui.date_format = %d.%m.%Y\n"));
        frame(2);
        tc::DatePicker dp;
        CHECK(dp.format(tc::date_days(2026, 11, 23)) == "23.11.2026");
        ts::i18n::reset();
        frame(2);
    }

    // search finds rows by their option names
    ts::shell::set_search("Wed");
    frame(10);
    int found = 0;
    for (auto* gr : ts::shell::tab("Library").subtabs()[0]->groups())
        for (auto& row : gr->rows()) if (row.matches("Wed")) found++;
    CHECK(found == 1);
    ts::shell::set_search("");
    frame(30);

    ts::shell::set_open(false);
    frame(60);
    ts::shell::shutdown();
    std::filesystem::remove_all(o.config_dir, ec);
    ts::shell::init(base);
    frame(3);
}
