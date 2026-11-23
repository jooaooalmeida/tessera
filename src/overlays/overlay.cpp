// The overlay short forms: graph, custom, spectators, watermark segments.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

namespace ts {
namespace overlay {

Graph& graph(std::string_view id, std::string_view title, std::string_view unit, float min, float max, int samples) {
    if (Graph* g = find<Graph>(id)) return *g;
    return add<Graph>(id, title, std::string(unit), min, max, samples);
}

Overlay& custom(std::string_view id, std::string_view name, Fn fn, bool enabled) {
    if (Lambda* l = find<Lambda>(id)) { l->set(std::move(fn)); return *l; }   // same id: replace its drawing
    Opts o;
    o.visible = enabled;
    return add<Lambda>(id, name, o, std::move(fn), o);
}

Overlay& custom(std::string_view id, std::string_view name, Fn fn, const Opts& opts) {
    if (Lambda* l = find<Lambda>(id)) {   // same id: replace its drawing and options
        l->set(std::move(fn));
        bool listed = l->opts().listed;
        l->opts() = opts;
        l->opts().listed = listed;   // fixed at registration
        return *l;
    }
    return add<Lambda>(id, name, opts, std::move(fn), opts);
}

Overlay& spectators(std::function<std::vector<Spectator>()> fn, bool enabled) {
    if (SpectatorList* s = find<SpectatorList>("spectators")) { s->set(std::move(fn)); return *s; }
    Opts o;
    o.visible = enabled;
    return add<SpectatorList>("spectators", "Spectators", o, std::move(fn));
}

void watermark_segments(std::function<std::vector<std::string>()> fn) {
    if (Watermark* w = find<Watermark>("watermark")) w->segments = std::move(fn);
}
void watermark_ping(std::function<float()> fn) {
    if (Watermark* w = find<Watermark>("watermark")) w->ping = std::move(fn);
}

} // namespace overlay
} // namespace ts
