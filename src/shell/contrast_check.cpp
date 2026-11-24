// Settings > Theme > Colours: the palette's contrast against WCAG AA, under the colour rows. A
// display-only component: one line when every pair passes, the failing pairs when some don't.
#include "shell_ui.h"

#include <algorithm>
#include <cstdio>
#include <memory>

namespace ts {
using namespace style::literals;

namespace {

// A text colour over a surface, and the ratio WCAG AA asks of it.
struct ContrastPair { const char* key; float ratio, need; };

std::vector<ContrastPair> contrast_failures() {
    const style::Colors& t = style::colors();
    struct Spec { const char* key; ImVec4 fg, bg; float need; };
    const Spec specs[] = {
        {"ui.contrast_text_bg", t.text, t.bg, 4.5f},
        {"ui.contrast_text_card", t.text, t.surface, 4.5f},
        {"ui.contrast_text_control", t.text, t.raised, 4.5f},
        {"ui.contrast_muted", t.muted, t.surface, 4.5f},
        {"ui.contrast_faint", t.faint, t.surface, 3.f},   // hints and disabled text: the large-text bar
        {"ui.contrast_accent", t.accent_text, t.surface, 4.5f},
        {"ui.contrast_on_accent", t.on_accent, t.accent, 4.5f},
    };
    std::vector<ContrastPair> r;
    for (const Spec& s : specs) {
        float c = style::contrast(s.fg, s.bg);
        if (c + 0.005f < s.need) r.push_back({s.key, c, s.need});
    }
    return r;
}

class ContrastCheck : public component::Component<void> {
public:
    float height(float width) const override {
        (void)width;
        size_t n = contrast_failures().size();
        return std::round(26_dp + (n ? 6_dp + (float)n * 20_dp : 0.f));
    }
    component::Layout layout() const override { return component::Layout::Full; }
    void draw(component::Ctx& c) override {
        const style::Colors& t = style::colors();
        std::vector<ContrastPair> bad = contrast_failures();
        Box head = c.row;
        Box line = head.take_top(26_dp);
        ImVec4 tone = bad.empty() ? t.success : t.warning;
        draw::icon_in(line.take_left(18_dp, 8_dp), bad.empty() ? TS_ICON_CIRCLE_CHECK : TS_ICON_TRIANGLE_ALERT, {.color = tone, .px = 15_dp, .dl = c.dl});
        draw::text_in(line, i18n::builtin(bad.empty() ? "ui.contrast_ok" : "ui.contrast_low"),
                      {.color = bad.empty() ? t.muted : t.text, .size = style::TextSize::Small, .dl = c.dl});
        if (bad.empty()) return;
        head.take_top(6_dp);
        for (const ContrastPair& p : bad) {
            Box r = head.take_top(20_dp);
            r.take_left(26_dp);
            char b[160];
            snprintf(b, sizeof b, i18n::builtin("ui.contrast_pair"), i18n::builtin(p.key), p.ratio, p.need);
            draw::text_in(r, b, {.color = t.muted, .size = style::TextSize::Small, .dl = c.dl});
        }
    }
};

} // namespace

std::unique_ptr<component::Base> contrast_check_row() { return std::make_unique<ContrastCheck>(); }

} // namespace ts
