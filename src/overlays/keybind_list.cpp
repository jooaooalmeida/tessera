// overlay::KeybindList: the binds in effect (or all of them), with their keys.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>

namespace ts {
namespace overlay {
using namespace style::literals;

void KeybindList::settings(shell::Group& g) {
    show_all_ = g.toggle("keybinds_all", "Show inactive binds", false).local()
        .tooltip("List every bound key, not just the ones in effect. Handy while you learn your binds.");
}

ImVec2 KeybindList::default_pos(ImVec2 display, ImVec2 size) const { (void)size; return ImVec2(16_dp, display.y * 0.35f); }

ImVec2 KeybindList::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.pos;
    std::vector<input::Bind> binds = input::binds();
    bool any_bound = !binds.empty();
    // by default only what's in effect right now; rows slide in and out as keys activate
    if (!show_all_.valid() || !show_all_.value()) binds.erase(std::remove_if(binds.begin(), binds.end(), [](const input::Bind& b) { return !b.active; }), binds.end());
    std::vector<std::string> keys;
    for (auto& b : binds) keys.push_back(b.id);
    rows_.update(keys);
    for (auto& b : binds) last_[b.id] = b;

    const float w = 232_dp, head = 38_dp, row = 28_dp;
    float rows_h = row * animation::ease_out(rows_.empty_t);
    for (auto& r : rows_.rows) rows_h += row * animation::ease_out(r.t);
    float h = std::round(head + rows_h + 8_dp);
    draw::card(Box(p, p + ImVec2(w, h)), 1.f, 10_rd, dl);
    list_header(dl, p, w, head, TS_ICON_KEYBOARD, i18n::builtin("ui.keybinds"), (int)binds.size());

    dl->PushClipRect(p + ImVec2(0, head), p + ImVec2(w, h - 2_dp), true);
    float y = p.y + head + 4_dp;
    if (rows_.empty_t > 0.01f) {
        float ea = animation::ease_out(rows_.empty_t);
        draw::text_in(Box(ImVec2(p.x + 14_dp, y), ImVec2(p.x + w - 14_dp, y + row)), any_bound ? i18n::builtin("ui.no_active_binds") : i18n::builtin("ui.nothing_bound"),
                      {.color = t.faint, .alpha = ea, .size = style::TextSize::Small, .dl = dl});
        y += row * animation::ease_out(rows_.empty_t);
    }
    for (auto& r : rows_.rows) {
        const input::Bind& b = last_[r.key];
        float et = animation::ease_out(r.t);
        float ra = et;
        float slide = animation::distance((1.f - et) * 10_dp);
        float on = animation::anim(ImGui::GetID(r.key.c_str()), b.active ? 1.f : 0.f, 14.f);
        float ry = y - row * (1.f - et) * 0.5f;   // rows grow from their centre
        float cy = ry + row * 0.5f;
        dl->AddCircleFilled(ImVec2(p.x + 18_dp + slide, cy), 3_dp, style::col(style::mix(t.faint, t.accent, on), ra));
        if (on > 0.01f) dl->AddCircleFilled(ImVec2(p.x + 18_dp + slide, cy), 3_dp + 3_dp * on, style::col(t.accent, ra * 0.18f * on));
        Box line(ImVec2(p.x + 30_dp + slide, ry), ImVec2(p.x + w - 14_dp + slide, ry + row));
        float kw = std::round(draw::text_size(b.key.c_str(), {.size = style::TextSize::Tiny}).x + 12_dp);
        Box chip = line.take_right(kw, 8_dp).right(kw, 18_dp);
        dl->AddRectFilled(chip.min, chip.max, style::col(style::mix(t.raised, t.accent, on * 0.18f), ra), 5_rd);
        draw::text_in(chip, b.key.c_str(), {.color = style::mix(t.muted, t.accent_text, on), .alpha = ra, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = dl});
        draw::text_in(line, b.label.c_str(), {.color = style::mix(t.muted, t.text, on), .alpha = ra, .size = style::TextSize::Small, .dl = dl});
        y += row * et;
    }
    dl->PopClipRect();
    for (auto it = last_.begin(); it != last_.end();) it = rows_.find(it->first) ? std::next(it) : last_.erase(it);
    return ImVec2(w, h);
}

} // namespace overlay
} // namespace ts
