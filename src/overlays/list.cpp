// Helpers for list overlays: rows that fade in and out by key, and the header.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace ts {
namespace overlay {
using namespace style::literals;

ListRows::Row* ListRows::find(const std::string& key) {
    for (auto& r : rows) if (r.key == key) return &r;
    return nullptr;
}

void ListRows::update(const std::vector<std::string>& keys) {
    for (auto& r : rows) r.alive = false;
    for (size_t i = 0; i < keys.size(); i++) {
        if (Row* r = find(keys[i])) { r->alive = true; r->order = (int)i; }
        else { Row n; n.key = keys[i]; n.order = (int)i; rows.push_back(n); }
    }
    int frame = ImGui::GetFrameCount();
    if (frame - last_frame > 1) {   // was hidden: show the current state as-is
        rows.erase(std::remove_if(rows.begin(), rows.end(), [](const Row& r) { return !r.alive; }), rows.end());
        for (auto& r : rows) r.t = 1.f;
        empty_t = keys.empty() ? 1.f : 0.f;
    }
    last_frame = frame;
    float k = animation::factor(20.f);
    for (auto& r : rows) animation::ease_toward(r.t, r.alive ? 1.f : 0.f, k, 0.003f);
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const Row& r) { return !r.alive && r.t < 0.01f; }), rows.end());
    // live rows keep the caller's order; leaving rows stay where they were
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.order < b.order; });
    animation::ease_toward(empty_t, keys.empty() ? 1.f : 0.f, k, 0.003f);
}

void list_header(ImDrawList* dl, ImVec2 p, float w, float head, const char* icon, const char* title, int count) {
    const style::Colors& t = style::colors();
    Box header = Box::at(p, ImVec2(w, head)).inset(14_dp, 0.f);
    char n[8];
    snprintf(n, sizeof n, "%d", count);
    float cw = std::max(18_dp, std::round(draw::text_size(n, {.size = style::TextSize::Tiny}).x + 12_dp));
    Box badge = header.take_right(cw, 8_dp).right(cw, 18_dp);
    dl->AddRectFilled(badge.min, badge.max, style::col(t.raised), 9_dp);
    draw::text_in(badge, n, {.color = t.muted, .size = style::TextSize::Tiny, .align = draw::Align::Center, .dl = dl});
    draw::icon_in(header.take_left(16_dp, 8_dp), icon, {.color = t.accent_text, .px = 15_dp, .dl = dl});
    draw::text_in(header, title, {.color = t.text, .size = style::TextSize::Control, .weight = style::Weight::Bold, .dl = dl});
    dl->AddLine(ImVec2(p.x + 12_dp, p.y + head - 0.5f), ImVec2(p.x + w - 12_dp, p.y + head - 0.5f), style::col(t.border));
}

} // namespace overlay
} // namespace ts
