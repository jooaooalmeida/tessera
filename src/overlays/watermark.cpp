// overlay::Watermark: logo, title, then segments (user, fps, ping, clock).
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>

namespace ts {
namespace overlay {
using namespace style::literals;

// the default segments, as the right-click menu names them (and the order list stores them)
static const char* const kSegments[] = {"User", "Frame rate", "Ping", "Clock"};

void Watermark::settings(shell::Group& g) {
    std::vector<std::string> names(std::begin(kSegments), std::end(kSegments));
    shown_ = g.chips(id() + "_segments", "Show", names, 0b1111);   // (ids carry the overlay's: see Graph::settings)
    order_ = g.add<component::List>(id() + "_order", "Order", names, std::string(), true).tooltip("Drag to reorder.");
}

ImVec2 Watermark::draw(Ctx& c) {
    const style::Colors& t = style::colors();
    ImDrawList* dl = c.dl;
    ImVec2 p = c.pos;
    const shell::Options& opt = shell::options();
    struct Seg { const char* icon; std::string text; ImVec4 color; };
    std::vector<Seg> segs;
    if (segments) for (auto& s : segments()) segs.push_back({nullptr, s, t.muted});
    else {
        char fps[32], clock[16];
        snprintf(fps, sizeof fps, "%.0f fps", ImGui::GetIO().Framerate);
        std::time_t now = std::time(nullptr);
        std::strftime(clock, sizeof clock, "%H:%M", std::localtime(&now));
        uint64_t shown = shown_.valid() ? shown_.value() : 0b1111;
        std::vector<std::string> order = order_.valid() ? order_.value() : std::vector<std::string>();
        for (const char* n : kSegments)   // names a config doesn't have yet go at the end
            if (std::find(order.begin(), order.end(), n) == order.end()) order.push_back(n);
        for (const std::string& name : order) {
            int k = -1;
            for (int i = 0; i < 4; i++) if (name == kSegments[i]) k = i;
            if (k < 0 || !(shown & (1ull << k))) continue;
            if (k == 0) segs.push_back({TS_ICON_USER, shell::user_name(), t.muted});
            if (k == 1) segs.push_back({TS_ICON_ACTIVITY, fps, t.muted});
            if (k == 2 && ping) {
                float ms = ping();
                if (ms >= 0.f) {
                    char pg[32];
                    snprintf(pg, sizeof pg, "%.0f ms", ms);
                    // green / amber / red, softened so it reads as information rather than an alert
                    ImVec4 pc = ms < 60.f ? t.success : ms < 120.f ? t.warning : t.danger;
                    segs.push_back({TS_ICON_WIFI, pg, style::mix(t.muted, pc, 0.85f)});
                }
            }
            if (k == 3) segs.push_back({TS_ICON_CLOCK, clock, t.muted});
        }
    }
    const draw::TextOpts body{.size = style::TextSize::Control, .dl = dl};
    const draw::TextOpts bold{.size = style::TextSize::Control, .weight = style::Weight::Bold, .dl = dl};
    const float h = 34_dp, logo_s = 20_dp, gap = 12_dp, iw = 13_dp, igap = 6_dp;
    float title_w = draw::text_size(opt.title.c_str(), bold).x;
    float w = gap + logo_s + 8_dp + title_w + gap;
    for (auto& s : segs) w += 1.f + gap + (s.icon ? iw + igap : 0.f) + draw::text_size(s.text.c_str(), body).x + gap;
    w = std::round(w);
    Box row = Box::at(p, ImVec2(w, h));
    draw::card(row, 1.f, 9_rd, dl);
    row = row.inset(gap, 0.f);
    Box logo = row.take_left(logo_s, 8_dp).left(logo_s, logo_s);
    dl->AddRectFilled(logo.min, logo.max, style::col(t.accent), 6_rd);
    draw::icon_in(logo, opt.logo_icon, {.color = t.on_accent, .px = 12_dp, .dl = dl});
    draw::TextOpts title = bold;
    title.color = t.text;
    draw::text_in(row.take_left(title_w, gap), opt.title.c_str(), title);
    for (auto& s : segs) {
        Box div = row.take_left(1.f, gap);
        dl->AddRectFilled(ImVec2(div.min.x, p.y + 11_dp), ImVec2(div.min.x + 1.f, p.y + h - 11_dp), style::col(t.border));
        if (s.icon) draw::icon_in(row.take_left(iw, igap), s.icon, {.color = s.color, .alpha = 0.85f, .px = 13_dp, .dl = dl});
        draw::TextOpts o = body;
        o.color = s.color;
        draw::text_in(row.take_left(draw::text_size(s.text.c_str(), body).x, gap), s.text.c_str(), o);
    }
    return ImVec2(w, h);
}

} // namespace overlay
} // namespace ts
