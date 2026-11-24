// overlay::Graph: a line graph of the last n values.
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

Graph::Graph(std::string unit, float mn, float mx, int n) : min(mn), max(mx), unit_src_(unit), unit_(std::move(unit)) {
    samples_.assign((size_t)std::max(2, n), 0.f);
}

void Graph::push(float v) {
    if (samples_.empty()) return;
    samples_[(size_t)head_] = v;
    head_ = (head_ + 1) % (int)samples_.size();
    count_ = std::min(count_ + 1, (int)samples_.size());
}

ImVec2 Graph::default_pos(ImVec2 display, ImVec2 sz) const { return ImVec2((display.x - sz.x) * 0.5f, display.y - sz.y - 28_dp); }

ImVec2 Graph::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.pos;
    ImVec2 sz(style::dp(size.x), style::dp(size.y));
    ImVec2 b = p + sz;
    draw::card(Box(p, b), 1.f, 10_rd, dl);
    int n = (int)samples_.size();
    float cur = count_ ? samples_[(size_t)((head_ - 1 + n) % n)] : 0.f;

    // title, value and unit share one baseline
    char val[32];
    snprintf(val, sizeof val, fmt, cur);
    const draw::TextOpts big{.color = t.text, .size = style::TextSize::Title, .weight = style::Weight::Bold, .dl = dl};
    const draw::TextOpts small{.color = t.faint, .size = style::TextSize::Hint, .dl = dl};
    float base = std::round(p.y + 14_dp + draw::cap_height(style::TextSize::Title, style::Weight::Bold));
    float uw = unit_.empty() ? 0.f : draw::text_size(unit_.c_str(), small).x + 4_dp;
    float vw = draw::text_size(val, big).x;
    draw::text_on_baseline(p.x + 14_dp, base, label(), {.color = t.muted, .px = style::text_size() - 1.5_dp, .dl = dl});
    draw::text_on_baseline(b.x - 14_dp - uw - vw, base, val, big);
    if (!unit_.empty()) draw::text_on_baseline(b.x - 14_dp - uw + 4_dp, base, unit_.c_str(), small);

    // auto range eases so the curve doesn't jump
    float hi = max, lo = min;
    if (max <= min) {
        float m = 1e-3f;
        for (int i = 0; i < count_; i++) m = std::max(m, samples_[(size_t)((head_ - count_ + i + n) % n)]);
        float target = m * 1.15f;
        shown_max_ += (target - shown_max_) * (1.f - std::exp(-4.f * animation::dt()));
        hi = shown_max_;
    }
    ImVec2 pa(p.x + 14_dp, p.y + 38_dp), pb(b.x - 14_dp, b.y - 12_dp);
    for (int i = 1; i <= 2; i++) {
        float gy = std::floor(pa.y + (pb.y - pa.y) * i / 3.f) + 0.5f;
        for (float x = pa.x; x < pb.x; x += 6_dp) dl->AddLine(ImVec2(x, gy), ImVec2(std::min(x + 2_dp, pb.x), gy), style::col(t.border));
    }
    if (count_ < 2) return sz;

    std::vector<ImVec2> pts((size_t)count_);
    for (int i = 0; i < count_; i++) {
        float v = samples_[(size_t)((head_ - count_ + i + n) % n)];
        float k = std::clamp((v - lo) / std::max(1e-6f, hi - lo), 0.f, 1.f);
        pts[(size_t)i] = ImVec2(pa.x + (pb.x - pa.x) * (float)(i + (n - count_)) / (float)(n - 1), pb.y - (pb.y - pa.y) * k);
    }
    // gradient fill under the line
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    ImU32 bot = style::col(t.accent, 0.f);
    dl->PrimReserve((count_ - 1) * 6, (count_ - 1) * 4);
    for (int i = 0; i < count_ - 1; i++) {
        ImDrawIdx idx = (ImDrawIdx)dl->_VtxCurrentIdx;
        float t0 = (pb.y - pts[(size_t)i].y) / (pb.y - pa.y), t1 = (pb.y - pts[(size_t)i + 1].y) / (pb.y - pa.y);
        ImU32 c0 = style::col(t.accent, 0.28f * t0 + 0.02f), c1 = style::col(t.accent, 0.28f * t1 + 0.02f);
        dl->PrimWriteVtx(pts[(size_t)i], uv, c0);
        dl->PrimWriteVtx(pts[(size_t)i + 1], uv, c1);
        dl->PrimWriteVtx(ImVec2(pts[(size_t)i + 1].x, pb.y), uv, bot);
        dl->PrimWriteVtx(ImVec2(pts[(size_t)i].x, pb.y), uv, bot);
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 1)); dl->PrimWriteIdx((ImDrawIdx)(idx + 2));
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 2)); dl->PrimWriteIdx((ImDrawIdx)(idx + 3));
    }
    draw::polyline(pts.data(), count_, t.accent, 1.75_dp, dl);
    dl->AddCircleFilled(pts.back(), 3_dp, style::col(t.accent));
    dl->AddCircleFilled(pts.back(), 6_dp, style::col(t.accent, 0.2f));
    return sz;
}

} // namespace overlay
} // namespace ts
