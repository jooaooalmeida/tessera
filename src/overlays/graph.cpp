// overlay::Graph: the last n values of one or more series, as a line or bars, with an optional
// threshold and min / average / max.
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

Graph::Graph(std::string unit, float mn, float mx, int n) : min(mn), max(mx), unit_src_(unit), unit_(std::move(unit)), capacity_(std::max(2, n)) {
    series_.resize(1);
    series_[0].samples.assign((size_t)capacity_, 0.f);
}

Graph::Series& Graph::series_at(int index) {
    index = std::clamp(index, 0, 7);
    if ((int)series_.size() <= index) {
        series_.resize((size_t)index + 1);
        for (Series& s : series_) if (s.samples.empty()) s.samples.assign((size_t)capacity_, 0.f);
    }
    return series_[(size_t)index];
}

void Graph::push(float v) { push(0, v); }

void Graph::push(int index, float v) {
    if (index < 0 || index > 7) return;
    Series& s = series_at(index);
    s.samples[(size_t)s.head] = v;
    s.head = (s.head + 1) % (int)s.samples.size();
    s.count = std::min(s.count + 1, (int)s.samples.size());
}

void Graph::series(int index, std::string name, ImVec4 color) {
    if (index < 0 || index > 7) return;
    Series& s = series_at(index);
    s.name = std::move(name);
    s.color = color;
}

void Graph::settings(shell::Group& g) {
    // ids carry the overlay's: every overlay's options share Settings > Overlays' path
    style_ = g.segmented(id() + "_style", "Style", {"Line", "Bars"}, bars ? 1 : 0);
    show_stats_ = g.toggle(id() + "_stats", "Min / average / max", stats);
}

ImVec2 Graph::default_pos(ImVec2 display, ImVec2 sz) const { return ImVec2((display.x - sz.x) * 0.5f, display.y - sz.y - 28_dp); }

ImVec2 Graph::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.pos;
    // bars / stats set by the app (after the options were made): the options' defaults follow
    int want = (bars ? 1 : 0) | (stats ? 2 : 0);
    if (want != applied_ && style_.valid() && show_stats_.valid()) {
        style_.set_default(bars ? 1 : 0);
        show_stats_.set_default(stats);
        applied_ = want;
    }
    bool as_bars = style_.valid() ? style_.value() == 1 : bars;
    bool with_stats = show_stats_.valid() ? show_stats_.value() : stats;
    bool legend = series_.size() > 1;
    float foot = (with_stats || legend) ? 16_dp : 0.f;   // a line under the plot
    ImVec2 sz(style::dp(size.x), style::dp(size.y) + foot);
    ImVec2 b = p + sz;
    draw::card(Box(p, b), 1.f, 10_rd, dl);
    const ImVec4 palette[] = {t.accent, t.info, t.warning, t.danger, t.success, t.muted, t.accent_text, t.text};
    auto color_of = [&](size_t i) { return series_[i].color.w > 0.f ? series_[i].color : palette[i % 8]; };
    const Series& main = series_[0];
    float cur = main.count ? main.at(main.count - 1) : 0.f;
    bool past = has_threshold && main.count && (threshold_below ? cur < threshold : cur > threshold);

    // title, value and unit share one baseline
    char val[32];
    snprintf(val, sizeof val, fmt, cur);
    const draw::TextOpts big{.color = past ? t.warning : t.text, .size = style::TextSize::Title, .weight = style::Weight::Bold, .dl = dl};
    const draw::TextOpts small{.color = t.faint, .size = style::TextSize::Hint, .dl = dl};
    float base = std::round(p.y + 14_dp + draw::cap_height(style::TextSize::Title, style::Weight::Bold));
    float uw = unit_.empty() ? 0.f : draw::text_size(unit_.c_str(), small).x + 4_dp;
    float vw = draw::text_size(val, big).x;
    draw::text_on_baseline(p.x + 14_dp, base, label(), {.color = t.muted, .px = style::text_size() - 1.5_dp, .dl = dl});
    draw::text_on_baseline(b.x - 14_dp - uw - vw, base, val, big);
    if (!unit_.empty()) draw::text_on_baseline(b.x - 14_dp - uw + 4_dp, base, unit_.c_str(), small);

    // the range: fixed, or the largest value shown (eased, so the curve doesn't jump)
    float hi = max, lo = min;
    if (max <= min) {
        float m = 1e-3f;
        for (const Series& s : series_) for (int i = 0; i < s.count; i++) m = std::max(m, s.at(i));
        if (has_threshold) m = std::max(m, threshold);
        float target = m * 1.15f;
        shown_max_ += (target - shown_max_) * (1.f - std::exp(-4.f * animation::dt()));
        hi = shown_max_;
    }
    ImVec2 pa(p.x + 14_dp, p.y + 38_dp), pb(b.x - 14_dp, b.y - 12_dp - foot);
    for (int i = 1; i <= 2; i++) {
        float gy = std::floor(pa.y + (pb.y - pa.y) * i / 3.f) + 0.5f;
        for (float x = pa.x; x < pb.x; x += 6_dp) dl->AddLine(ImVec2(x, gy), ImVec2(std::min(x + 2_dp, pb.x), gy), style::col(t.border));
    }
    auto y_of = [&](float v) { return pb.y - (pb.y - pa.y) * std::clamp((v - lo) / std::max(1e-6f, hi - lo), 0.f, 1.f); };
    const int n = capacity_;
    auto x_of = [&](const Series& s, int i) { return pa.x + (pb.x - pa.x) * (float)(i + (n - s.count)) / (float)(n - 1); };

    // the footer: the legend (several series) on the left, min / avg / max of the first on the right
    if (foot > 0.f) {
        float fy = b.y - 10_dp - foot * 0.5f;
        const draw::TextOpts tiny{.color = t.faint, .size = style::TextSize::Tiny, .dl = dl};
        float lx = pa.x;
        if (legend)
            for (size_t i = 0; i < series_.size(); i++) {
                const char* name = series_[i].name.empty() ? "-" : series_[i].name.c_str();
                ImVec2 ts = draw::text_size(name, tiny);
                dl->AddCircleFilled(ImVec2(lx + 3_dp, fy), 3_dp, style::col(color_of(i)));
                draw::text(ImVec2(lx + 9_dp, std::round(fy - ts.y * 0.5f)), name, tiny);
                lx += 9_dp + ts.x + 10_dp;
            }
        if (with_stats && main.count) {
            float mn = main.at(0), mx = mn, sum = 0.f;
            for (int i = 0; i < main.count; i++) { float v = main.at(i); mn = std::min(mn, v); mx = std::max(mx, v); sum += v; }
            char lo_s[24], avg_s[24], hi_s[24], line[96];
            snprintf(lo_s, sizeof lo_s, fmt, mn);
            snprintf(avg_s, sizeof avg_s, fmt, sum / (float)main.count);
            snprintf(hi_s, sizeof hi_s, fmt, mx);
            snprintf(line, sizeof line, "%s / %s / %s", lo_s, avg_s, hi_s);
            ImVec2 ts = draw::text_size(line, tiny);
            if (pb.x - ts.x > lx) draw::text(ImVec2(pb.x - ts.x, std::round(fy - ts.y * 0.5f)), line, tiny);
        }
    }

    // the threshold: a dashed line in the warning colour
    if (has_threshold && threshold >= lo && threshold <= hi) {
        float ty = std::floor(y_of(threshold)) + 0.5f;
        for (float x = pa.x; x < pb.x; x += 7_dp) dl->AddLine(ImVec2(x, ty), ImVec2(std::min(x + 4_dp, pb.x), ty), style::col(t.warning, 0.8f), 1.f);
    }

    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    // later series first, so the first one is on top
    for (size_t si = series_.size(); si-- > 0;) {
        const Series& s = series_[si];
        if (s.count < 2) continue;
        ImVec4 sc = color_of(si);
        if (si == 0 && as_bars) {   // bars: one per sample with rounded tops; past the threshold in the warning colour
            float step = (pb.x - pa.x) / (float)(n - 1);
            float bw = std::max(1.f, step - std::max(1.f, step * 0.3f));
            for (int i = 0; i < s.count; i++) {
                float v = s.at(i), x = x_of(s, i);
                bool over = has_threshold && (threshold_below ? v < threshold : v > threshold);
                dl->AddRectFilled(ImVec2(x - bw * 0.5f, y_of(v)), ImVec2(x + bw * 0.5f, pb.y), style::col(over ? t.warning : sc, i == s.count - 1 ? 1.f : 0.75f),
                                  std::min(bw * 0.5f, 2_dp), ImDrawFlags_RoundCornersTop);
            }
            continue;
        }
        std::vector<ImVec2> pts((size_t)s.count);
        for (int i = 0; i < s.count; i++) pts[(size_t)i] = ImVec2(x_of(s, i), y_of(s.at(i)));
        if (si == 0) {   // the first series gets a gradient fill under its line
            ImU32 bot = style::col(sc, 0.f);
            dl->PrimReserve((s.count - 1) * 6, (s.count - 1) * 4);
            for (int i = 0; i < s.count - 1; i++) {
                ImDrawIdx idx = (ImDrawIdx)dl->_VtxCurrentIdx;
                float t0 = (pb.y - pts[(size_t)i].y) / (pb.y - pa.y), t1 = (pb.y - pts[(size_t)i + 1].y) / (pb.y - pa.y);
                dl->PrimWriteVtx(pts[(size_t)i], uv, style::col(sc, 0.28f * t0 + 0.02f));
                dl->PrimWriteVtx(pts[(size_t)i + 1], uv, style::col(sc, 0.28f * t1 + 0.02f));
                dl->PrimWriteVtx(ImVec2(pts[(size_t)i + 1].x, pb.y), uv, bot);
                dl->PrimWriteVtx(ImVec2(pts[(size_t)i].x, pb.y), uv, bot);
                dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 1)); dl->PrimWriteIdx((ImDrawIdx)(idx + 2));
                dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 2)); dl->PrimWriteIdx((ImDrawIdx)(idx + 3));
            }
        }
        draw::polyline(pts.data(), s.count, sc, si == 0 ? 1.75_dp : 1.25_dp, dl);
        if (si == 0) {
            dl->AddCircleFilled(pts.back(), 3_dp, style::col(past ? t.warning : sc));
            dl->AddCircleFilled(pts.back(), 6_dp, style::col(past ? t.warning : sc, 0.2f));
        }
    }
    return sz;
}

} // namespace overlay
} // namespace ts
