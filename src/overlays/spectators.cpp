// overlay::SpectatorList: who is watching you.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace overlay {
using namespace style::literals;

ImVec2 SpectatorList::default_pos(ImVec2 display, ImVec2 size) const { return ImVec2(display.x - size.x - 16_dp, display.y * 0.35f); }

ImVec2 SpectatorList::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.pos;
    std::vector<Spectator> now = fn_ ? fn_() : std::vector<Spectator>();
    std::vector<std::string> keys;
    for (auto& s : now) { keys.push_back(s.name); last_[s.name] = s; }
    rows_.update(keys);

    const float w = 232_dp, head = 38_dp, row = 30_dp;
    float rows_h = row * animation::ease_out(rows_.empty_t);
    for (auto& r : rows_.rows) rows_h += row * animation::ease_out(r.t);
    float h = std::round(head + rows_h + 8_dp);
    draw::card(Box(p, p + ImVec2(w, h)), 1.f, 10_dp, dl);
    list_header(dl, p, w, head, TS_ICON_EYE, i18n::builtin("ui.spectators"), (int)now.size());

    dl->PushClipRect(p + ImVec2(0, head), p + ImVec2(w, h - 2_dp), true);
    float y = p.y + head + 4_dp;
    if (rows_.empty_t > 0.01f) {
        float ea = animation::ease_out(rows_.empty_t);
        draw::text_in(Box(ImVec2(p.x + 14_dp, y), ImVec2(p.x + w - 14_dp, y + row)), i18n::builtin("ui.nobody_watching"),
                      {.color = t.faint, .alpha = ea, .size = style::TextSize::Small, .dl = dl});
        y += row * animation::ease_out(rows_.empty_t);
    }
    for (auto& r : rows_.rows) {
        const Spectator& s = last_[r.key];
        float et = animation::ease_out(r.t);
        float ra = et;
        float slide = animation::distance((1.f - et) * 10_dp);
        float ry = y - row * (1.f - et) * 0.5f;
        Box line(ImVec2(p.x + 12_dp + slide, ry), ImVec2(p.x + w - 14_dp + slide, ry + row));
        Box av = line.take_left(20_dp, 8_dp).left(20_dp, 20_dp);
        draw::initials(av.center(), 10_dp, s.name, style::mix(t.raised, t.accent, 0.2f), t.accent_text, ra, dl);
        if (!s.detail.empty()) {
            float dw = std::round(draw::text_size(s.detail.c_str(), {.size = style::TextSize::Tiny}).x + 12_dp);
            Box chip = line.take_right(dw, 8_dp).right(dw, 18_dp);
            dl->AddRectFilled(chip.min, chip.max, style::col(t.raised, ra), 5_dp);
            draw::text_in(chip, s.detail.c_str(), {.color = t.muted, .alpha = ra, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = dl});
        }
        draw::text_in(line, s.name.c_str(), {.color = t.text, .alpha = ra, .size = style::TextSize::Small, .dl = dl});
        y += row * et;
    }
    dl->PopClipRect();
    for (auto it = last_.begin(); it != last_.end();) it = rows_.find(it->first) ? std::next(it) : last_.erase(it);
    return ImVec2(w, h);
}

} // namespace overlay
} // namespace ts
