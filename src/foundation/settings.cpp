// Tessera settings store: values, settings, value text form, curves, handle internals.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------------------------
void* Value::ptr() {
    switch (kind) {
    case Kind::Bool: return &b;
    case Kind::Int: return &i;
    case Kind::Float: return &f;
    case Kind::Color: return &c;
    case Kind::Key: return &k;
    case Kind::Mask: return &m;
    case Kind::Text: return &s;
    case Kind::Vec2: return &v;
    case Kind::List: return &l;
    case Kind::Curve: return &cv;
    case Kind::Gradient: return &gr;
    }
    return nullptr;
}

static ImU32 rgba8(const ImVec4& c) { return ImGui::ColorConvertFloat4ToU32(c); }

// the value of `kind` stored at p (a Value field or a setting's storage) equals v
static bool equal_at(Kind kind, const void* p, const Value& v) {
    switch (kind) {
    case Kind::Bool: return *(const bool*)p == v.b;
    case Kind::Int: return *(const int*)p == v.i;
    case Kind::Float: return *(const float*)p == v.f;
    case Kind::Color: { const ImVec4& c = *(const ImVec4*)p; return c.x == v.c.x && c.y == v.c.y && c.z == v.c.z && c.w == v.c.w; }
    case Kind::Key: return *(const Keybind*)p == v.k;
    case Kind::Mask: return *(const uint64_t*)p == v.m;
    case Kind::Text: return *(const std::string*)p == v.s;
    case Kind::Vec2: { const ImVec2& q = *(const ImVec2*)p; return q.x == v.v.x && q.y == v.v.y; }
    case Kind::List: return *(const std::vector<std::string>*)p == v.l;
    case Kind::Curve: return *(const Curve*)p == v.cv;
    case Kind::Gradient: return *(const Gradient*)p == v.gr;
    }
    return true;
}

bool same_value(const Value& a, const Value& b) {
    return a.kind == b.kind && equal_at(a.kind, const_cast<Value&>(a).ptr(), b);
}

static std::string key_text(const Keybind& k) {
    std::string r;
    if (k.mods & ImGuiMod_Ctrl) r += "Ctrl+";
    if (k.mods & ImGuiMod_Shift) r += "Shift+";
    if (k.mods & ImGuiMod_Alt) r += "Alt+";
    if (k.mods & ImGuiMod_Super) r += "Super+";
    r += k.key != ImGuiKey_None ? ImGui::GetKeyName(k.key) : "None";
    return r;
}

static bool parse_key_text(const std::string& str, Keybind& out) {
    Keybind k;
    size_t start = 0;
    while (true) {
        size_t plus = str.find('+', start);
        std::string tok = str.substr(start, plus == std::string::npos ? std::string::npos : plus - start);
        if (plus == std::string::npos) {
            if (tok != "None" && !tok.empty()) {
                for (int i = ImGuiKey_NamedKey_BEGIN; i < ImGuiKey_NamedKey_END; i++)
                    if (tok == ImGui::GetKeyName((ImGuiKey)i)) { k.key = (ImGuiKey)i; break; }
                if (k.key == ImGuiKey_None) return false;
            }
            break;
        }
        if (tok == "Ctrl") k.mods |= ImGuiMod_Ctrl;
        else if (tok == "Shift") k.mods |= ImGuiMod_Shift;
        else if (tok == "Alt") k.mods |= ImGuiMod_Alt;
        else if (tok == "Super" || tok == "Cmd") k.mods |= ImGuiMod_Super;
        else return false;
        start = plus + 1;
    }
    out.key = k.key; out.mods = k.mods;
    return true;
}

std::string value_to_text(const Value& v) {
    char b[128];
    switch (v.kind) {
    case Kind::Bool: return v.b ? "true" : "false";
    case Kind::Int: snprintf(b, sizeof b, "%d", v.i); return b;
    case Kind::Float: snprintf(b, sizeof b, "%g", v.f); return b;
    case Kind::Mask: snprintf(b, sizeof b, "%llu", (unsigned long long)v.m); return b;
    case Kind::Color: { ImU32 u = rgba8(v.c); snprintf(b, sizeof b, "#%02X%02X%02X%02X", u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF, u >> 24); return b; }
    case Kind::Key: return key_text(v.k) + ":" + std::to_string((int)v.k.mode);
    case Kind::Text: return v.s;
    case Kind::Vec2: snprintf(b, sizeof b, "%g,%g", v.v.x, v.v.y); return b;
    case Kind::List: { std::string r; for (size_t i = 0; i < v.l.size(); i++) { if (i) r += '\n'; r += v.l[i]; } return r; }
    case Kind::Curve: {   // "0,0; 0.3,0.6; 1,1"
        std::string r;
        for (const ImVec2& p : v.cv.points) { snprintf(b, sizeof b, "%s%g,%g", r.empty() ? "" : "; ", p.x, p.y); r += b; }
        return r;
    }
    case Kind::Gradient: return gradient_text(v.gr);
    }
    return {};
}

bool value_from_text(Kind kind, const char* t, Value& out) {
    out.kind = kind;
    switch (kind) {
    case Kind::Bool: if (!strcmp(t, "true") || !strcmp(t, "1")) out.b = true; else if (!strcmp(t, "false") || !strcmp(t, "0")) out.b = false; else return false; return true;
    case Kind::Int: { char* e; long v = strtol(t, &e, 10); if (e == t) return false; out.i = (int)v; return true; }
    case Kind::Float: { char* e; float v = strtof(t, &e); if (e == t) return false; out.f = v; return true; }
    case Kind::Mask: { char* e; unsigned long long v = strtoull(t, &e, 10); if (e == t) return false; out.m = v; return true; }
    case Kind::Color: {
        const char* h = t[0] == '#' ? t + 1 : t;
        size_t n = strlen(h);
        unsigned int r, g, bb, a = 255;
        if ((n != 6 && n != 8) || sscanf(h, "%02x%02x%02x", &r, &g, &bb) != 3) return false;
        if (n == 8) sscanf(h + 6, "%02x", &a);
        out.c = ImVec4(r / 255.f, g / 255.f, bb / 255.f, a / 255.f);
        return true;
    }
    case Kind::Key: {
        std::string str(t);
        size_t colon = str.rfind(':');
        int mode = colon == std::string::npos ? 0 : atoi(str.c_str() + colon + 1);
        if (!parse_key_text(str.substr(0, colon), out.k)) return false;
        out.k.mode = (BindMode)std::min(std::max(mode, 0), 2);
        return true;
    }
    case Kind::Text: out.s = t; return true;
    case Kind::Vec2: return sscanf(t, "%f,%f", &out.v.x, &out.v.y) == 2;
    case Kind::Curve: {
        Curve c;
        c.points.clear();
        for (const char* p = t; *p;) {
            float x, y;
            int n = 0;
            if (sscanf(p, " %f , %f%n", &x, &y, &n) != 2) return false;
            c.points.push_back(ImVec2(x, y));
            p += n;
            while (*p == ' ' || *p == ';' || *p == '\n') p++;
        }
        if (c.points.size() < 2) return false;
        normalize_curve(c);
        out.cv = c;
        return true;
    }
    case Kind::Gradient: {   // "0:#FF0000FF; 1:#10B981FF"
        Gradient g;
        g.stops.clear();
        for (const char* p = t; *p && (int)g.stops.size() < Gradient::kMaxStops * 2;) {
            float pos;
            char hex[10] = {};
            int n = 0;
            if (sscanf(p, " %f : #%9[0-9A-Fa-f]%n", &pos, hex, &n) != 2) return false;
            Value c;
            if (!value_from_text(Kind::Color, hex, c)) return false;
            g.stops.push_back({pos, c.c});
            p += n;
            while (*p == ' ' || *p == ';' || *p == '\n') p++;
        }
        if (g.stops.size() < 2) return false;
        g.normalize();
        out.gr = g;
        return true;
    }
    case Kind::List: {
        out.l.clear();
        std::string cur;
        for (const char* p = t;; p++) {
            if (*p == '\n' || !*p) { if (!cur.empty()) out.l.push_back(cur); cur.clear(); if (!*p) break; }
            else if (*p != '\r') cur += *p;
        }
        return true;
    }
    }
    return false;
}

// ---------------------------------------------------------------------------------------------
// Settings store
// ---------------------------------------------------------------------------------------------
uint32_t path_key(std::string_view p) {
    uint32_t h = 2166136261u;
    for (char c : p) { h ^= (uint8_t)c; h *= 16777619u; }
    return ((h >> 21) ^ h) & 0x1FFFFFu;
}

void Curve::normalize() { normalize_curve(*this); }

std::string gradient_text(const Gradient& g) {
    std::string r;
    char b[48];
    for (const Gradient::Stop& s : g.stops) {
        ImU32 u = rgba8(s.color);
        snprintf(b, sizeof b, "%s%g:#%02X%02X%02X%02X", r.empty() ? "" : "; ", s.pos, u & 0xFF, (u >> 8) & 0xFF, (u >> 16) & 0xFF, u >> 24);
        r += b;
    }
    return r;
}

ImVec4 Gradient::eval(float t) const {
    if (stops.empty()) return ImVec4(1, 1, 1, 1);
    if (!(t > stops.front().pos)) return stops.front().color;   // NaN too
    if (t >= stops.back().pos) return stops.back().color;
    for (size_t i = 1; i < stops.size(); i++) {
        const Stop &a = stops[i - 1], &b = stops[i];
        if (t > b.pos) continue;
        float k = b.pos > a.pos ? (t - a.pos) / (b.pos - a.pos) : 1.f;
        return ImVec4(a.color.x + (b.color.x - a.color.x) * k, a.color.y + (b.color.y - a.color.y) * k, a.color.z + (b.color.z - a.color.z) * k, a.color.w + (b.color.w - a.color.w) * k);
    }
    return stops.back().color;
}

void Gradient::normalize() {
    for (Stop& s : stops) {
        s.pos = std::isfinite(s.pos) ? std::min(std::max(s.pos, 0.f), 1.f) : 0.f;
        float* ch[4] = {&s.color.x, &s.color.y, &s.color.z, &s.color.w};
        for (float* c : ch) *c = std::isfinite(*c) ? std::min(std::max(*c, 0.f), 1.f) : 1.f;
    }
    std::stable_sort(stops.begin(), stops.end(), [](const Stop& a, const Stop& b) { return a.pos < b.pos; });
    if ((int)stops.size() > kMaxStops) stops.resize(kMaxStops);
    if (stops.empty()) *this = Gradient();
    else if (stops.size() == 1) stops.push_back({1.f, stops[0].color});
}

void* Setting::ptr() { return external ? external : cur.ptr(); }

Value get_value(Setting* s) {
    Value v;
    v.kind = s->kind;
    void* p = s->ptr();
    switch (s->kind) {
    case Kind::Bool: v.b = *(bool*)p; break;
    case Kind::Int: v.i = *(int*)p; break;
    case Kind::Float: v.f = *(float*)p; break;
    case Kind::Color: v.c = *(ImVec4*)p; break;
    case Kind::Key: v.k = *(Keybind*)p; break;
    case Kind::Mask: v.m = *(uint64_t*)p; break;
    case Kind::Text: v.s = *(std::string*)p; break;
    case Kind::Vec2: v.v = *(ImVec2*)p; break;
    case Kind::List: v.l = *(std::vector<std::string>*)p; break;
    case Kind::Curve: v.cv = *(Curve*)p; break;
    case Kind::Gradient: v.gr = *(Gradient*)p; break;
    }
    return v;
}

void set_value(Setting* s, const Value& v) {
    if (v.kind != s->kind) return;
    void* p = s->ptr();
    switch (s->kind) {
    case Kind::Bool: *(bool*)p = v.b; break;
    case Kind::Int: *(int*)p = v.i; break;
    case Kind::Float: *(float*)p = v.f; break;
    case Kind::Color: *(ImVec4*)p = v.c; break;
    case Kind::Key: *(Keybind*)p = v.k; break;
    case Kind::Mask: *(uint64_t*)p = v.m; break;
    case Kind::Text: *(std::string*)p = v.s; break;
    case Kind::Vec2: *(ImVec2*)p = v.v; break;
    case Kind::List: *(std::vector<std::string>*)p = v.l; break;
    case Kind::Curve: *(Curve*)p = v.cv; break;
    case Kind::Gradient: *(Gradient*)p = v.gr; break;
    }
}

Value Setting::stored() { return overridden && !user_edit ? saved : get_value(this); }

void store_value(Setting* s, const Value& v) {
    if (s->overridden && !s->user_edit) { s->saved = v; return; }
    set_value(s, v);
    if (s->overridden) s->saved = v;   // the user's edit stays the live value
}

bool stored_equals(Setting* s, const Value& v) {
    if (s->overridden && !s->user_edit) return same_value(s->saved, v);
    return v.kind == s->kind && equal_at(s->kind, s->ptr(), v);
}

bool Setting::is_default() {
    Value v = stored();
    if (kind == Kind::Color) return rgba8(v.c) == rgba8(def.c);
    return same_value(v, def);
}

void Setting::reset() {
    store_value(this, def);
    latch = false;
}

Setting* make_setting(const std::string& path, Kind kind) {
    Context& c = ctx();
    auto it = c.by_path.find(path);
    if (it != c.by_path.end()) {
        IM_ASSERT(it->second->kind == kind && "setting re-registered with another type");
        return it->second;
    }
    uint32_t key = path_key(path);
    auto clash = c.by_key.find(key);
    if (clash != c.by_key.end()) {
        fprintf(stderr, "[tessera] config key collision: '%s' and '%s' - rename one of them\n", path.c_str(), clash->second->path.c_str());
        IM_ASSERT(false && "config key collision, see stderr");
    }
    c.settings.emplace_back();
    Setting* s = &c.settings.back();
    s->path = path;
    s->key = key;
    s->kind = kind;
    s->cur.kind = s->def.kind = kind;
    s->index = (int)c.settings.size() - 1;
    c.by_path[path] = s;
    c.by_key[key] = s;
    return s;
}

void fire_changed(Setting* s) {
    if (has_ctx()) { ctx().last_change = ctx().time; s->changed_seq = ctx().render_seq; }
    // a widget wrote over the value a bind is holding: the user's edit wins (see value_binds_frame)
    if (s->overridden && !s->user_edit && ctx().in_widget && !same_value(get_value(s), s->applied)) {
        s->user_edit = true;
        s->saved = get_value(s);
    }
    for (auto& fn : s->on_change) fn();
}

std::string setting_label(Setting* s) {
    std::string base;
    if (s->owner && !s->owner->label.empty()) base = s->owner->label;
    else {
        size_t dot = s->path.rfind('.');
        base = dot == std::string::npos ? s->path : s->path.substr(dot + 1);
    }
    if (s->role) base += std::string(" (") + s->role + ")";
    return base;
}

// colour animation: "mode,speed,RRGGBBAA" (empty = static)
const ColorFx& color_fx(Setting* s) {
    static ColorFx none;
    if (!s || !s->fx) return none;
    const std::string& t = *(std::string*)s->fx->ptr();
    if (t != s->fx_cache) {
        s->fx_cache = t;
        ColorFx fx;
        unsigned int u = 0;
        char hexs[16] = {};
        int n = sscanf(t.c_str(), "%d,%f,%15s", &fx.mode, &fx.speed, hexs);
        if (n >= 1) fx.mode = std::min(std::max(fx.mode, 0), 3);
        if (n >= 2) fx.speed = clampf(fx.speed, 0.1f, 5.f);
        if (n >= 3 && sscanf(hexs, "%08x", &u) == 1) {
            fx.c2 = ImVec4(((u >> 24) & 0xFF) / 255.f, ((u >> 16) & 0xFF) / 255.f, ((u >> 8) & 0xFF) / 255.f, (u & 0xFF) / 255.f);
            fx.has_c2 = true;
        }
        s->fxp = fx;
    }
    return s->fxp;
}

void set_color_fx(Setting* s, const ColorFx& fx) {
    if (!s || !s->fx) return;
    std::string t;
    if (fx.mode != 0 || fx.has_c2) {
        char b[48];
        ImU32 u = rgba8(fx.c2);
        unsigned int rgba = ((u & 0xFF) << 24) | (((u >> 8) & 0xFF) << 16) | (((u >> 16) & 0xFF) << 8) | (u >> 24);
        if (fx.has_c2) snprintf(b, sizeof b, "%d,%g,%08X", fx.mode, std::round(fx.speed * 100.f) / 100.f, rgba);
        else snprintf(b, sizeof b, "%d,%g", fx.mode, std::round(fx.speed * 100.f) / 100.f);
        t = b;
    }
    std::string& cur = *(std::string*)s->fx->ptr();
    if (cur != t) { cur = t; fire_changed(s->fx); }
}

static ImVec4 second_color(const ImVec4& c, const ColorFx& fx) {
    if (fx.has_c2) return fx.c2;
    float h, s, v;
    ImGui::ColorConvertRGBtoHSV(c.x, c.y, c.z, h, s, v);
    ImVec4 r(0, 0, 0, c.w);
    ImGui::ColorConvertHSVtoRGB(std::fmod(h + 0.14f, 1.f), std::max(s, 0.5f), std::max(v, 0.5f), r.x, r.y, r.z);
    return r;
}

ImVec4 fx_second_color(Setting* s) { return second_color(*(ImVec4*)s->ptr(), color_fx(s)); }

namespace detail {
ImVec4 live_color(Setting* s, float along) {
    if (!s) return ImVec4(1, 1, 1, 1);
    ImVec4 c = *(ImVec4*)s->ptr();
    const ColorFx& fx = color_fx(s);
    float t = (float)ctx().time;
    switch (fx.mode) {
    case 1: {   // rainbow: keep the user's alpha, sweep the hue (gradients spread it along their length)
        float h, sat, v;
        ImGui::ColorConvertRGBtoHSV(c.x, c.y, c.z, h, sat, v);
        h = std::fmod(h + t * fx.speed * 0.2f + along * 0.35f, 1.f);
        ImVec4 r(0, 0, 0, c.w);
        ImGui::ColorConvertHSVtoRGB(h, std::max(sat, 0.6f), std::max(v, 0.7f), r.x, r.y, r.z);
        return r;
    }
    case 2: { float k = 0.5f - 0.5f * std::cos(t * fx.speed * IM_PI); return mix(c, second_color(c, fx), k); }
    case 3: return mix(c, second_color(c, fx), saturate(along));
    default: return c;
    }
}
} // namespace detail

float animation::bezier(ImVec4 cv, float x) {
    x = saturate(x);
    auto bx = [&](float t) { float u = 1.f - t; return 3.f * u * u * t * cv.x + 3.f * u * t * t * cv.z + t * t * t; };
    auto by = [&](float t) { float u = 1.f - t; return 3.f * u * u * t * cv.y + 3.f * u * t * t * cv.w + t * t * t; };
    float lo = 0.f, hi = 1.f, t = x;
    for (int i = 0; i < 24; i++) {   // bisection: x(t) is monotonic for x1, x2 in 0..1
        float v = bx(t);
        if (std::fabs(v - x) < 1e-5f) break;
        if (v < x) lo = t; else hi = t;
        t = (lo + hi) * 0.5f;
    }
    return by(t);
}

// ---------------------------------------------------------------------------------------------
// Curves
// ---------------------------------------------------------------------------------------------
void normalize_curve(Curve& c) {
    std::vector<ImVec2>& p = c.points;
    p.erase(std::remove_if(p.begin(), p.end(), [](const ImVec2& q) { return !std::isfinite(q.x) || !std::isfinite(q.y); }), p.end());
    for (ImVec2& q : p) q = ImVec2(saturate(q.x), saturate(q.y));
    std::stable_sort(p.begin(), p.end(), [](const ImVec2& a, const ImVec2& b) { return a.x < b.x; });
    if (p.size() < 2) { c = Curve(); return; }
    p.front().x = 0.f;
    p.back().x = 1.f;
    // keep points apart (the ends always stay)
    const float gap = 0.01f - 1e-4f;   // the editor keeps points 0.01 apart; float rounding lands just under
    for (size_t i = 1; i + 1 < p.size();) {
        if (p[i].x - p[i - 1].x < gap || p.back().x - p[i].x < gap) p.erase(p.begin() + (long)i);
        else i++;
    }
    while ((int)p.size() > Curve::kMaxPoints) p.erase(p.end() - 2);
}

Curve Curve::from_bezier(ImVec4 cv, int inner) {
    Curve c;
    c.points.clear();
    int n = std::max(0, std::min(inner, kMaxPoints - 2));
    for (int i = 0; i <= n + 1; i++) {
        float x = (float)i / (float)(n + 1);
        c.points.push_back(ImVec2(std::round(x * 100.f) / 100.f, std::round(bezier(cv, x) * 100.f) / 100.f));
    }
    normalize_curve(c);
    return c;
}

// Monotone cubic Hermite interpolation (Fritsch-Carlson): smooth, passes through every point, and
// never overshoots them, so a curve between 0 and 1 stays between 0 and 1.
float Curve::eval(float x) const {
    const std::vector<ImVec2>& p = points;
    if (p.empty()) return saturate(x);
    if (p.size() == 1) return p[0].y;
    x = saturate(x);
    if (x <= p.front().x) return p.front().y;
    if (x >= p.back().x) return p.back().y;
    size_t n = p.size();
    size_t k = 0;
    while (k + 2 < n && x > p[k + 1].x) k++;
    auto secant = [&](size_t i) { float dx = p[i + 1].x - p[i].x; return dx > 1e-6f ? (p[i + 1].y - p[i].y) / dx : 0.f; };
    auto tangent = [&](size_t i) {
        if (i == 0) return secant(0);
        if (i == n - 1) return secant(n - 2);
        float a = secant(i - 1), b = secant(i);
        if (a * b <= 0.f) return 0.f;   // a peak or a flat: level out, no overshoot
        // harmonic mean of the neighbouring slopes (weighted by spacing): stays monotone
        float h0 = p[i].x - p[i - 1].x, h1 = p[i + 1].x - p[i].x;
        float w1 = 2.f * h1 + h0, w2 = h1 + 2.f * h0;
        return (w1 + w2) / (w1 / a + w2 / b);
    };
    float h = p[k + 1].x - p[k].x;
    if (h <= 1e-6f) return p[k + 1].y;
    float d = secant(k), m0 = tangent(k), m1 = tangent(k + 1);
    if (d == 0.f) { m0 = m1 = 0.f; }
    else {   // keep each segment inside its endpoints
        float a = m0 / d, b = m1 / d;
        if (a < 0.f) m0 = 0.f;
        if (b < 0.f) m1 = 0.f;
        float s = a * a + b * b;
        if (s > 9.f) { float t = 3.f / std::sqrt(s); m0 = t * a * d; m1 = t * b * d; }
    }
    float t = (x - p[k].x) / h, t2 = t * t, t3 = t2 * t;
    float y = (2.f * t3 - 3.f * t2 + 1.f) * p[k].y + (t3 - 2.f * t2 + t) * h * m0 + (-2.f * t3 + 3.f * t2) * p[k + 1].y + (t3 - t2) * h * m1;
    float lo = std::min(p[k].y, p[k + 1].y), hi = std::max(p[k].y, p[k + 1].y);
    return clampf(y, lo, hi);
}

namespace detail {
void* value(Setting* s) { IM_ASSERT(s && "invalid ts::Var"); return s->ptr(); }
void changed(Setting* s) { fire_changed(s); }
const void* default_value(Setting* s) { return s->def.ptr(); }
Setting* lookup(std::string_view path, Kind kind) {
    auto it = ctx().by_path.find(std::string(path));
    return (it != ctx().by_path.end() && it->second->kind == kind) ? it->second : nullptr;
}
void bind(Setting* s, void* ext) {
    s->external = ext;
    s->def = get_value(s);   // the bound variable's value becomes the default
}
void set_local(Setting* s) {
    s->local = true;
    if (s->fx) s->fx->local = true;
    if (s->vb) s->vb->local = true;
}
bool changed_recently(Setting* s) { return s && has_ctx() && s->changed_seq == ctx().render_seq; }
void row_keywords(Row* it, std::string_view words) { it->keywords = std::string(words); }
void row_searchable(Row* it, bool on) { it->searchable = on; }
void row_step(Row* it, float step) { if (auto* o = it->comp->slider_opts()) o->step = step > 0.f ? step : 0.f; }
void row_log_scale(Row* it, bool on) { if (auto* o = it->comp->slider_opts()) o->log = on; }
void row_ticks(Row* it, int n) { if (auto* o = it->comp->slider_opts()) o->ticks = n >= 2 ? n : 0; }
void row_stop(Row* it, float value, std::string_view label) { if (auto* o = it->comp->slider_opts()) o->stops.push_back({value, std::string(label)}); }
void row_soft_range(Row* it, bool on) { if (auto* o = it->comp->slider_opts()) o->soft = on; }
void row_password(Row* it, bool on) { if (auto* o = it->comp->input_opts()) o->password = on; }
void row_max_length(Row* it, int n) { if (auto* o = it->comp->input_opts()) o->max_length = n > 0 ? n : 0; }
void row_allow_chars(Row* it, std::string_view chars) { if (auto* o = it->comp->input_opts()) o->allow = std::string(chars); }
void row_validate(Row* it, std::function<std::string(const std::string&)> fn) { if (auto* o = it->comp->input_opts()) o->validate = std::move(fn); }
void row_confirm(Row* it, std::string_view reason, std::function<bool(const void*)> when) {
    if (!it->s) return;
    it->confirm_src = it->confirm = std::string(reason);
    it->confirm_when = std::move(when);
}
void row_tooltip(Row* it, std::string_view t) { it->tooltip = it->tooltip_src = std::string(t); }
void row_badge(Row* it, std::string_view t) { it->badge = it->badge_src = std::string(t); }
void row_visible(Row* it, std::function<bool()> fn) { it->visible = std::move(fn); }
void row_enabled(Row* it, std::function<bool()> fn, std::string_view reason) { it->enabled = std::move(fn); it->reason = std::string(reason); }
void row_on_change(Row* it, std::function<void()> fn) { if (it->s) it->s->on_change.push_back(std::move(fn)); }
Setting* color_companion(Setting* s) {
    s->fx = make_setting(s->path + ".fx", Kind::Text);
    s->fx->owner = s->owner;
    s->fx->role = "animation";
    s->fx->local = s->local;
    return s->fx;
}
Setting* row_color(Row* it, ImVec4 def, bool alpha) {
    it->color = make_setting(it->s->path + ".color", Kind::Color);
    it->color->cur.c = it->color->def.c = def;
    it->color->owner = it;
    it->color->role = "colour";
    it->color_alpha = alpha;
    color_companion(it->color);
    return it->color;
}
Setting* row_color_setting(Row* it) { return it->color; }
// Var::active(): in effect right now, i.e. what the menu shows as on and usable.
bool active(Setting* s) {
    IM_ASSERT(s && "invalid ts::Var");
    Row* it = s->owner;
    if (!it) return s->kind == Kind::Bool ? *(bool*)s->ptr() : s->kind == Kind::Key ? key_active(s) : true;
    Group* g = it->group;
    if (g && g->header_ == s) return *(bool*)s->ptr();   // a group's header switch is never greyed out itself
    if (it->s != s) return active(it->s);                // attached colour, hotkey: follow the row
    // greyed out (or hidden) rows are not in effect
    if (g && g->header_ && !*(bool*)g->header_->ptr()) return false;
    if (it->visible && !it->visible()) return false;
    if (it->enabled && !it->enabled()) return false;
    switch (s->kind) {
    case Kind::Bool: return *(bool*)s->ptr();
    case Kind::Key: return key_active(s);
    default: return true;
    }
}
bool key_active(Setting* s) {
    if (!s) return false;
    const Keybind& k = *(Keybind*)s->ptr();
    if (k.mode == BindMode::Always) return true;
    if (k.key == ImGuiKey_None) return k.mode != BindMode::Toggle || s->latch;
    if (ctx().capture_id == s) return false;
    return k.mode == BindMode::Hold ? key_down(k) : s->latch;
}
bool key_pressed(Setting* s) {
    if (!s) return false;
    const Keybind& k = *(Keybind*)s->ptr();
    return ctx().capture_id != s && key_pressed_kb(k);
}
} // namespace detail

} // namespace ts
