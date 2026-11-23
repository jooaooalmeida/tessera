// Tessera core: context, settings store, theme, fonts, layout tree and the menu window.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

#ifdef IMGUI_ENABLE_FREETYPE
#include "misc/freetype/imgui_freetype.h"
#endif

namespace ts {

namespace fonts {
#include "fonts/inter_medium.inc"
#include "fonts/inter_semibold.inc"
#include "fonts/lucide.inc"
} // namespace fonts

float g_dp = 1.f;
static Context* g_ctx = nullptr;
Context& ctx() { IM_ASSERT(g_ctx && "call ts::init() first"); return *g_ctx; }
bool has_ctx() { return g_ctx != nullptr; }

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
    if (has_ctx()) ctx().last_change = ctx().time;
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
void item_tooltip(Item* it, std::string_view t) { it->tooltip = it->tooltip_src = std::string(t); }
void item_badge(Item* it, std::string_view t) { it->badge = it->badge_src = std::string(t); }
void item_visible(Item* it, std::function<bool()> fn) { it->visible = std::move(fn); }
void item_enabled(Item* it, std::function<bool()> fn, std::string_view reason) { it->enabled = std::move(fn); it->reason = std::string(reason); }
void item_on_change(Item* it, std::function<void()> fn) { if (it->s) it->s->on_change.push_back(std::move(fn)); }
static Setting* color_companion(Setting* s) {
    s->fx = make_setting(s->path + ".fx", Kind::Text);
    s->fx->owner = s->owner;
    s->fx->role = "animation";
    s->fx->local = s->local;
    return s->fx;
}
Setting* item_color(Item* it, ImVec4 def, bool alpha) {
    it->color = make_setting(it->s->path + ".color", Kind::Color);
    it->color->cur.c = it->color->def.c = def;
    it->color->owner = it;
    it->color->role = "colour";
    it->color_alpha = alpha;
    color_companion(it->color);
    return it->color;
}
Setting* item_keybind(Item* it, Keybind k) {
    it->bind = make_setting(it->s->path + ".key", Kind::Key);
    it->bind->cur.k = it->bind->def.k = k;
    it->bind->owner = it;
    it->bind->role = "key";
    return it->bind;
}
Setting* item_color_setting(Item* it) { return it->color; }
Setting* item_keybind_setting(Item* it) { return it->bind; }
// Var::active(): in effect right now, i.e. what the menu shows as on and usable.
bool active(Setting* s) {
    IM_ASSERT(s && "invalid ts::Var");
    Item* it = s->owner;
    if (!it) return s->kind == Kind::Bool ? *(bool*)s->ptr() : s->kind == Kind::Key ? key_active(s) : true;
    Group* g = it->group;
    if (g && g->header_ == s) return *(bool*)s->ptr();   // a group's header switch is never greyed out itself
    if (it->s != s) return active(it->s);                // attached colour, key, hotkey: follow the row
    // greyed out (or hidden) rows are not in effect
    if (g && g->header_ && !*(bool*)g->header_->ptr()) return false;
    if (it->visible && !it->visible()) return false;
    if (it->enabled && !it->enabled()) return false;
    switch (s->kind) {
    case Kind::Bool: return *(bool*)s->ptr() && (!it->bind || key_active(it->bind));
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

// ---------------------------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------------------------
static ImVec4 hex(uint32_t rgb, float a = 1.f) {
    return ImVec4(((rgb >> 16) & 0xFF) / 255.f, ((rgb >> 8) & 0xFF) / 255.f, (rgb & 0xFF) / 255.f, a);
}

static float luminance(ImVec4 c) {
    auto lin = [](float v) { return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f); };
    return 0.2126f * lin(c.x) + 0.7152f * lin(c.y) + 0.0722f * lin(c.z);
}

// Text and ticks drawn on the accent: white on deep accents, ink on light ones.
static ImVec4 on_accent_for(ImVec4 a) { return luminance(a) > 0.36f ? hex(0x0B1712) : hex(0xFFFFFF); }

// Ink neutrals with a slight cool cast. Depth, darkest to lightest:
// sidebar < page < card < control < hover. Borders are translucent so they sit well on any layer.
Palette palette_default(bool dark) {
    Palette p;
    if (dark) {
        p.c[PAL_Sidebar] = hex(0x0B0C0F); p.c[PAL_Bg] = hex(0x0F1013); p.c[PAL_Surface] = hex(0x15161A);
        p.c[PAL_Raised] = hex(0x1C1E23); p.c[PAL_Hover] = hex(0x25282E); p.c[PAL_Border] = ImVec4(1.f, 1.f, 1.f, 0.075f);
        p.c[PAL_Text] = hex(0xEDEEF0); p.c[PAL_Muted] = hex(0x9298A4); p.c[PAL_Faint] = hex(0x5E646F);
    } else {
        p.c[PAL_Sidebar] = hex(0xF2F3F5); p.c[PAL_Bg] = hex(0xF9FAFB); p.c[PAL_Surface] = hex(0xFFFFFF);
        p.c[PAL_Raised] = hex(0xF2F3F5); p.c[PAL_Hover] = hex(0xE8EAEE); p.c[PAL_Border] = ImVec4(0.06f, 0.08f, 0.12f, 0.09f);
        p.c[PAL_Text] = hex(0x111318); p.c[PAL_Muted] = hex(0x5A606C); p.c[PAL_Faint] = hex(0x9AA0AA);
    }
    return p;
}

Theme make_theme(const Palette& p, bool dark, ImVec4 a, bool hc) {
    Theme t;
    t.bg = p.c[PAL_Bg]; t.sidebar = p.c[PAL_Sidebar]; t.surface = p.c[PAL_Surface]; t.raised = p.c[PAL_Raised];
    t.hover = p.c[PAL_Hover]; t.border = p.c[PAL_Border]; t.text = p.c[PAL_Text]; t.muted = p.c[PAL_Muted]; t.faint = p.c[PAL_Faint];
    t.accent = a;
    t.on_accent = on_accent_for(a);
    if (dark) {
        t.accent_text = mix(a, hex(0xFFFFFF), 0.22f);   // a touch lighter so text and icons read on dark
        t.shadow = hex(0x000000, 0.6f);
        t.danger = hex(0xF87171); t.warning = hex(0xFBBF24); t.success = hex(0x34D399); t.info = hex(0x60A5FA);
    } else {
        t.accent_text = mix(a, hex(0x000000), 0.18f);   // a touch deeper so text reads on white
        t.shadow = hex(0x101828, 0.12f);
        t.danger = hex(0xDC2626); t.warning = hex(0xD97706); t.success = hex(0x059669); t.info = hex(0x2563EB);
    }
    if (hc) {   // high contrast: full-strength text, brighter secondary text, visible edges
        ImVec4 ink = dark ? hex(0xFFFFFF) : hex(0x000000);
        t.text = ink;
        t.muted = mix(t.muted, ink, 0.45f);
        t.faint = mix(t.faint, ink, 0.4f);
        t.border = with_alpha(dark ? hex(0xFFFFFF) : hex(0x000000), dark ? 0.24f : 0.32f);
        t.hover = mix(t.hover, ink, 0.06f);
        t.accent_text = mix(a, ink, 0.32f);
    }
    return t;
}

Theme lerp(const Theme& a, const Theme& b, float t) {
    Theme r;
    const ImVec4* pa = &a.bg; const ImVec4* pb = &b.bg; ImVec4* pr = &r.bg;
    for (size_t i = 0; i < sizeof(Theme) / sizeof(ImVec4); i++) pr[i] = mix(pa[i], pb[i], t);
    return r;
}

void push_style() {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImGui::PushStyleColor(ImGuiCol_Text, t.text);
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, t.faint);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, t.bg);
    ImGui::PushStyleColor(ImGuiCol_ChildBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_PopupBg, t.surface);
    ImGui::PushStyleColor(ImGuiCol_Border, t.border);
    ImGui::PushStyleColor(ImGuiCol_FrameBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgHovered, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_FrameBgActive, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_TextSelectedBg, with_alpha(t.accent, 0.30f));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarBg, ImVec4(0, 0, 0, 0));
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrab, t.hover);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabHovered, t.faint);
    ImGui::PushStyleColor(ImGuiCol_ScrollbarGrabActive, t.muted);
    ImGui::PushStyleColor(ImGuiCol_NavCursor, ImVec4(0, 0, 0, 0));   // our widgets draw their own focus states
    ImGui::PushStyleColor(ImGuiCol_InputTextCursor, t.accent);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 12_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupRounding, 10_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 1.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(10_dp, 7_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(8_dp, 6_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarSize, 6_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_ScrollbarRounding, 6_dp);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
    ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 0.f);
}
void pop_style() { ImGui::PopStyleVar(10); ImGui::PopStyleColor(16); }

// ---------------------------------------------------------------------------------------------
// Fades
// ---------------------------------------------------------------------------------------------
void push_fade(float f) {
    Context& c = ctx();
    f = saturate(f);
    c.fade_stack.push_back(ImVec2(c.fade, c.panel));
    c.fade *= f;
    c.panel *= f;
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, ImGui::GetStyle().Alpha * f);
}

void push_panel_fade(float f) {
    Context& c = ctx();
    f = saturate(f);
    float base = saturate(f * 2.f), content = saturate(f * 2.f - 1.f);
    c.fade_stack.push_back(ImVec2(c.fade, c.panel));
    c.panel = c.fade * base;
    c.fade *= content;
    // ImGui skips a window whose style alpha is 0, base and all: keep it a hair above. Tessera's own
    // content still draws at 0 (style_alpha_for follows c.fade, not the style alpha)
    ImGui::PushStyleVar(ImGuiStyleVar_Alpha, std::max(ImGui::GetStyle().Alpha * content, base > 0.f ? 0.001f : 0.f));
}

void pop_fade() {
    Context& c = ctx();
    ImGui::PopStyleVar();
    if (!c.fade_stack.empty()) { c.fade = c.fade_stack.back().x; c.panel = c.fade_stack.back().y; c.fade_stack.pop_back(); }
}

ImU32 panel_col(const ImVec4& v, float a) {
    Context& c = ctx();
    float rest = c.fade > 0.0001f ? std::min(1.f, ImGui::GetStyle().Alpha / c.fade) : 1.f;   // BeginDisabled and the like
    return ImGui::ColorConvertFloat4ToU32(ImVec4(v.x, v.y, v.z, v.w * a * rest * c.panel));
}

float style_alpha_for(const ImVec4& col_) {
    float sa = ImGui::GetStyle().Alpha;
    if (!g_ctx) return sa;
    float f = g_ctx->fade;
    if (f >= 0.999f) return sa;
    if (f <= 0.0001f) return 0.f;
    float rest = std::min(1.f, sa / f);   // dimming that isn't a fade (BeginDisabled) stays linear
    // contrast with the page background, weighted by the colour's own opacity
    auto lum = [](const ImVec4& v) { return 0.2126f * v.x + 0.7152f * v.y + 0.0722f * v.z; };
    float d = std::fabs(lum(col_) - lum(g_ctx->theme.bg)) * saturate(col_.w);
    return rest * std::pow(f, 1.f + 2.f * d);
}

void push_text_colors(ImVec4 text, ImVec4 hint) {
    float sa = ImGui::GetStyle().Alpha;
    auto adj = [sa](ImVec4 c) { if (sa > 0.0001f) c.w *= style_alpha_for(c) / sa; return c; };   // ImGui multiplies by sa itself
    ImGui::PushStyleColor(ImGuiCol_Text, adj(text));
    ImGui::PushStyleColor(ImGuiCol_TextDisabled, adj(hint));
}

// ---------------------------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------------------------
float anim_k(float speed) {
    Context& c = ctx();
    float mul = c.anim_speed.valid() ? raw(c.anim_speed) : 1.f;
    if (reduced_motion()) mul *= 2.5f;   // fewer moving parts and quicker fades
    return 1.f - std::exp(-speed * mul * c.dt);
}

float ease_toward(float& v, float target, float k, float eps) {
    v += (target - v) * k;
    if (std::fabs(target - v) < eps) v = target;
    else keep_animating();
    return v;
}

float anim(ImGuiID id, float target, float speed, float init) {
    Context& c = ctx();
    auto it = c.anims.find(id);
    if (it == c.anims.end()) it = c.anims.emplace(id, init < 0.f ? target : init).first;
    return ease_toward(it->second, target, anim_k(speed), 0.0005f);
}
float anim(const char* str_id, float target, float speed) { return anim(ImGui::GetID(str_id), target, speed); }

// ---------------------------------------------------------------------------------------------
// Layout tree
// ---------------------------------------------------------------------------------------------
std::string slugify(std::string_view s) {
    std::string r;
    for (char ch : s) {
        unsigned char u = (unsigned char)ch;
        if (u < 0x80 && std::isalnum(u)) r += (char)std::tolower(u);
        else if ((ch == ' ' || ch == '-' || ch == '_') && !r.empty() && r.back() != '_') r += '_';
    }
    while (!r.empty() && r.back() == '_') r.pop_back();
    return r.empty() ? "x" : r;
}

Tab& shell::tab(std::string_view name, const char* icon) {
    Context& c = ctx();
    std::string slug = slugify(name);
    for (auto& t : c.tabs) if (t->slug_ == slug) return *t;
    c.tabs.emplace_back(new Tab(std::string(name), slug, icon ? icon : ""));
    Tab* t = c.tabs.back().get();
    // keep the built-in settings tab last
    if (c.settings_tab && c.tabs.size() > 1) std::iter_swap(c.tabs.end() - 1, c.tabs.end() - 2);
    if (!c.active_tab || c.active_tab == c.settings_tab) c.active_tab = t;
    return *t;
}

Group::Group(Subtab* parent, std::string name, int column) : parent_(parent), name_(name), label_(name), slug_(slugify(name)), column_(column) {}
Group::~Group() = default;

Subtab& Tab::subtab(std::string_view name) {
    std::string slug = slugify(name);
    for (auto& s : subs_) if (s->slug_ == slug) return *s;
    subs_.emplace_back(new Subtab(this, std::string(name), slug));
    return *subs_.back();
}

Group& Tab::group(std::string_view name, int column) {
    if (subs_.empty()) subs_.emplace_back(new Subtab(this, "", ""));
    return subs_.front()->group(name, column);
}

Group& Subtab::group(std::string_view name, int column) {
    for (auto& g : groups_) if (g->name_ == name) return *g;
    groups_.emplace_back(new Group(this, std::string(name), column));
    return *groups_.back();
}

std::string Group::path(std::string_view id) const {
    std::string p = parent_->parent_->slug_;
    if (!parent_->slug_.empty()) p += "." + parent_->slug_;
    return p + "." + std::string(id);
}

std::string Group::key() const { return path(slug_); }

Item* Group::add(int type, std::string_view id, std::string_view label) {
    items_.emplace_back(new Item());
    Item* it = items_.back().get();
    it->type = (ItemType)type;
    it->id = std::string(id);
    it->label = it->label_src = std::string(label);
    it->group = this;
    std::string uid = path(id.empty() ? label : id) + "#" + std::to_string(items_.size());
    it->uid = ImHashStr(uid.c_str());
    return it;
}

static void add_value_binds(Item* it) {
    if (!bindable(*it)) return;   // value binds ("hold Alt: FOV = 10") live in a companion
    it->s->vb = make_setting(it->s->path + ".vb", Kind::Text);
    it->s->vb->owner = it;
    it->s->vb->role = "key binds";
}

template <class T> static Ref<T> make_ref(Group* g, int type, std::string_view id, std::string_view label, const T& def) {
    Item* it = g->add(type, id, label);
    it->s = make_setting(g->path(id), kind_of<T>::value);
    *(T*)it->s->ptr() = def;
    it->s->def = it->s->cur;
    it->s->owner = it;
    add_value_binds(it);
    return Ref<T>(it, it->s);
}

// a typed value, copied in by kind (Group::control's default)
static void assign_value(Kind kind, void* dst, const void* src) {
    switch (kind) {
    case Kind::Bool: *(bool*)dst = *(const bool*)src; break;
    case Kind::Int: *(int*)dst = *(const int*)src; break;
    case Kind::Float: *(float*)dst = *(const float*)src; break;
    case Kind::Color: *(ImVec4*)dst = *(const ImVec4*)src; break;
    case Kind::Key: *(Keybind*)dst = *(const Keybind*)src; break;
    case Kind::Mask: *(uint64_t*)dst = *(const uint64_t*)src; break;
    case Kind::Text: *(std::string*)dst = *(const std::string*)src; break;
    case Kind::Vec2: *(ImVec2*)dst = *(const ImVec2*)src; break;
    case Kind::List: *(std::vector<std::string>*)dst = *(const std::vector<std::string>*)src; break;
    case Kind::Curve: *(Curve*)dst = *(const Curve*)src; normalize_curve(*(Curve*)dst); break;
    }
}

namespace detail {
Item* item_control(Group* g, std::string_view id, std::string_view label, Kind kind, const void* def, std::function<bool(ControlCtx&, void*)> fn, const ControlOpts& o) {
    Item* it = g->add(IT_Control, id, label);
    it->control_fn = std::move(fn);
    it->control_opts = o;
    if (def) {
        it->s = make_setting(g->path(id), kind);
        assign_value(kind, it->s->ptr(), def);
        it->s->def = it->s->cur;
        it->s->owner = it;
        add_value_binds(it);
    }
    return it;
}
Setting* item_setting(Item* it) { return it->s; }
void item_menu(Item* it, std::string_view label, const char* icon, std::function<void()> fn) {
    it->menu.push_back({std::string(label), icon ? std::string(icon) : std::string(), std::move(fn)});
}
} // namespace detail

Group& Group::custom_row(std::function<void(ControlCtx&)> fn, ControlOpts o) {
    detail::item_control(this, {}, {}, Kind::Bool, nullptr, [fn = std::move(fn)](ControlCtx& c, void*) { if (fn) fn(c); return false; }, o);
    return *this;
}

Ref<bool> Group::toggle(std::string_view id, std::string_view label, bool def) { return make_ref<bool>(this, IT_Toggle, id, label, def); }
Ref<bool> Group::checkbox(std::string_view id, std::string_view label, bool def) { return make_ref<bool>(this, IT_Checkbox, id, label, def); }
Ref<float> Group::slider(std::string_view id, std::string_view label, float mn, float mx, float def, const char* fmt) {
    auto r = make_ref<float>(this, IT_SliderF, id, label, def);
    r.item()->fmin = mn; r.item()->fmax = mx; r.item()->fmt = fmt;
    return r;
}
Ref<int> Group::slider(std::string_view id, std::string_view label, int mn, int mx, int def, const char* fmt) {
    auto r = make_ref<int>(this, IT_SliderI, id, label, def);
    r.item()->imin = mn; r.item()->imax = mx; r.item()->fmt = fmt;
    return r;
}
Ref<ImVec2> Group::range(std::string_view id, std::string_view label, float mn, float mx, float lo, float hi, const char* fmt) {
    auto r = make_ref<ImVec2>(this, IT_Range, id, label, ImVec2(lo, hi));
    r.item()->fmin = mn; r.item()->fmax = mx; r.item()->fmt = fmt;
    return r;
}
static void set_options(Item* it, std::vector<std::string> o) { it->options = o; it->options_src = std::move(o); }
Ref<int> Group::combo(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    auto r = make_ref<int>(this, IT_Combo, id, label, def);
    set_options(r.item(), std::move(o));
    return r;
}
Ref<uint64_t> Group::multi(std::string_view id, std::string_view label, std::vector<std::string> o, uint64_t def) {
    IM_ASSERT(o.size() <= 60);
    auto r = make_ref<uint64_t>(this, IT_Multi, id, label, def);
    set_options(r.item(), std::move(o));
    return r;
}
Ref<int> Group::select(std::string_view id, std::string_view label, std::vector<std::string> o, int def, int rows) {
    auto r = make_ref<int>(this, IT_Select, id, label, def);
    set_options(r.item(), std::move(o));
    r.item()->rows = rows;
    return r;
}
Ref<int> Group::segmented(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    auto r = make_ref<int>(this, IT_Segmented, id, label, def);
    set_options(r.item(), std::move(o));
    return r;
}
Ref<ImVec4> Group::color(std::string_view id, std::string_view label, ImVec4 def, bool alpha) {
    auto r = make_ref<ImVec4>(this, IT_Color, id, label, def);
    r.item()->alpha = alpha;
    detail::color_companion(r.item()->s);
    return r;
}
Ref<Keybind> Group::keybind(std::string_view id, std::string_view label, ImGuiKeyChord def, BindMode mode) {
    return make_ref<Keybind>(this, IT_Key, id, label, Keybind(def, mode));
}
Ref<std::string> Group::input(std::string_view id, std::string_view label, std::string def, std::string hint) {
    auto r = make_ref<std::string>(this, IT_Input, id, label, def);
    r.item()->hint = std::move(hint);
    return r;
}
Ref<std::vector<std::string>> Group::list(std::string_view id, std::string_view label, std::vector<std::string> def, std::string hint) {
    auto r = make_ref<std::vector<std::string>>(this, IT_List, id, label, def);
    r.item()->hint = std::move(hint);
    return r;
}
Ref<Curve> Group::curve(std::string_view id, std::string_view label, Curve def) {
    normalize_curve(def);
    return make_ref<Curve>(this, IT_Curve, id, label, def);
}
Ref<Curve> Group::curve(std::string_view id, std::string_view label, ImVec4 bezier_def) {
    return curve(id, label, Curve::from_bezier(bezier_def));
}
Ref<bool> Group::header_toggle(std::string_view id, bool def) {
    header_ = make_setting(path(id), Kind::Bool);
    header_->cur.b = header_->def.b = def;
    // an invisible item owns it, so search, undo labels and translations see a name
    Item* it = add(IT_Custom, id, label_);
    it->s = header_;
    it->visible = [] { return false; };
    header_->owner = it;
    return Ref<bool>(it, header_);
}
Group& Group::button(std::string_view label, std::function<void()> fn, const char* icon, bool primary) {
    Item* it = add(IT_Button, {}, label);
    it->action = std::move(fn);
    it->icon = icon ? icon : "";
    it->primary = primary;
    return *this;
}
Group& Group::text(std::string_view t) { add(IT_Text, {}, t); return *this; }
Group& Group::separator() { add(IT_Separator, {}, {}); return *this; }
Group& Group::custom(std::function<void(float)> fn) { add(IT_Custom, {}, {})->custom = std::move(fn); return *this; }
Group& Group::preview(float height, std::function<void(ImDrawList*, ImVec2, ImVec2)> fn) {
    Item* it = add(IT_Preview, {}, {});
    it->height = height;
    it->draw = std::move(fn);
    return *this;
}

// ---------------------------------------------------------------------------------------------
// Init / fonts
// ---------------------------------------------------------------------------------------------
void font::set(ImFont* b, ImFont* bd) { ctx().body = b; ctx().bold = bd ? bd : b; }
ImFont* font::get(style::Weight w) { return w == style::Weight::Bold ? ctx().bold : ctx().body; }

static ImFont* add_font(const unsigned char* data, unsigned int size, float px) {
    ImGuiIO& io = ImGui::GetIO();
    ImFontConfig cfg;
#ifdef IMGUI_ENABLE_FREETYPE
    cfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
#endif
    ImFont* f = io.Fonts->AddFontFromMemoryCompressedTTF(data, (int)size, px, &cfg);
    ImFontConfig icfg;
    icfg.MergeMode = true;
    icfg.GlyphMinAdvanceX = px * 1.1f;
    icfg.GlyphOffset = ImVec2(0.f, 1.5f);
#ifdef IMGUI_ENABLE_FREETYPE
    icfg.FontLoaderFlags = ImGuiFreeTypeLoaderFlags_LightHinting;
#endif
    static const ImWchar icon_ranges[] = {TS_ICON_MIN, TS_ICON_MAX, 0};
    io.Fonts->AddFontFromMemoryCompressedTTF(fonts::font_lucide_compressed_data, (int)fonts::font_lucide_compressed_size, px, &icfg, icon_ranges);
    return f;
}

void shell::init(const Options& o) {
    IM_ASSERT(ImGui::GetCurrentContext() && "create the ImGui context first");
    if (g_ctx) shutdown();
    g_ctx = new Context();
    Context& c = *g_ctx;
    c.opt = o;
    c.open = o.start_open;
    c.open_t = 0.f;
    c.scale = o.scale;
    g_dp = o.scale;
    c.fs = o.font_size * o.scale;
    c.user_name = o.user_name;
    c.user_status = o.user_status;
    c.avatar = o.avatar;
    if (o.load_fonts) {
        c.body = add_font(fonts::font_inter_medium_compressed_data, fonts::font_inter_medium_compressed_size, o.font_size);
        c.bold = add_font(fonts::font_inter_semibold_compressed_data, fonts::font_inter_semibold_compressed_size, o.font_size);
        ImGui::GetIO().FontDefault = c.body;
        c.fonts_loaded = true;
    }
    build_settings_tab();          // configs are core: always present, always last
    apply_palettes_to_theme();
    c.theme = c.target;
    overlays_init();
}

void shell::shutdown() {
    if (!g_ctx) return;
    // fonts we added go with us, so init() again doesn't stack a second copy in the atlas
    if (g_ctx->fonts_loaded && ImGui::GetCurrentContext()) {
        ImGuiIO& io = ImGui::GetIO();
        for (ImFont* f : {g_ctx->body, g_ctx->bold}) {
            // another ImGui context may be current (multi-context hosts, a recreated context):
            // only touch fonts that live in this atlas
            if (!f || f->OwnerAtlas != io.Fonts || !io.Fonts->Fonts.contains(f)) continue;
            if (io.FontDefault == f) io.FontDefault = nullptr;
            io.Fonts->RemoveFont(f);
        }
    }
    delete g_ctx;
    g_ctx = nullptr;
    g_dp = 1.f;
}
bool shell::is_open() { return ctx().open; }
void shell::set_open(bool o) { ctx().open = o; }
void shell::toggle() { ctx().open = !ctx().open; }
bool shell::select(std::string_view name, int sub) {
    Context& c = ctx();
    for (auto& t : c.tabs)
        if (t->name_ == name || t->slug_ == name || t->label_ == name) {
            c.active_tab = t.get();
            t->active_ = std::max(0, std::min(sub, (int)t->subs_.size() - 1));
            c.search[0] = 0;
            return true;
        }
    return false;
}
void shell::set_search(std::string_view text) { snprintf(ctx().search, sizeof ctx().search, "%.*s", (int)text.size(), text.data()); }
void shell::set_user(std::string_view name, std::string_view status, ImTextureID avatar) {
    Context& c = ctx();
    c.user_name = std::string(name);
    c.user_status = std::string(status);
    c.user_status_text = Text();
    c.avatar = avatar;
}
void shell::set_user(std::string_view name, const Text& status, ImTextureID avatar) {
    set_user(name, std::string_view(), avatar);
    ctx().user_status_text = status;
    ctx().app_strings[status.key] = status.fallback;
}
void theme::set_dark(bool d) { ctx().dark.set(d); }
void theme::set_accent(ImVec4 a) { ctx().accent.set(a); }
void shell::set_scale(float s) { ctx().scale_pct.set((int)std::lround(clampf(s, 0.75f, 2.f) * 100.f)); }
float shell::scale() { return ctx().scale; }

// ---------------------------------------------------------------------------------------------
// Drawing helpers
// ---------------------------------------------------------------------------------------------
ImVec2 text_size(ImFont* f, float size, const char* s, const char* e) {
    return f->CalcTextSizeA(size, FLT_MAX, 0.f, s, e);
}
float text_w(ImFont* f, float size, const char* s) { return f->CalcTextSizeA(size, FLT_MAX, 0.f, s).x; }

// ImGui truncates text positions to whole *logical* pixels, which on a 2x screen moves glyphs by
// up to a physical pixel. We snap to physical pixels ourselves and tell ImGui not to snap.
static float px_scale() {
    float d = ImGui::GetIO().DisplayFramebufferScale.x;
    return d > 0.f ? d : 1.f;
}
static ImVec2 snap_px(ImVec2 p) {
    float d = px_scale();
    return ImVec2(std::round(p.x * d) / d, std::round(p.y * d) / d);
}
void add_text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 c, const char* s, const char* e, float wrap) {
#if IMGUI_VERSION_NUM >= 19300
    dl->PushDrawFlag(ImDrawFlags_TextNoPixelSnap, true);
    dl->AddText(f, size, snap_px(p), c, s, e, wrap);
    dl->PopDrawFlag();
#else
    dl->AddText(f, size, ImVec2(std::floor(p.x), std::floor(p.y)), c, s, e, wrap);
#endif
}

void arc(ImDrawList* dl, ImVec2 center, float r, float a0, float a1, ImU32 c, float thickness) {
    float span = a1 - a0;
    if (std::fabs(span) < 0.001f) return;
    int n = std::max(4, (int)(std::fabs(span) * r * 0.8f));
    ImVector<ImVec2> pts;
    pts.resize(n + 1);
    for (int i = 0; i <= n; i++) {
        float a = a0 + span * (float)i / (float)n;
        pts[i] = ImVec2(center.x + std::cos(a) * r, center.y + std::sin(a) * r);
    }
    dl->PushDrawFlag(ImDrawFlags_AALineEnds, true);
    polyline(dl, pts.Data, pts.Size, c, thickness);
    dl->PopDrawFlag();
}

// Cap-height metrics per (font, size): the ink top/bottom of "H" relative to the text origin.
static void cap_metrics(ImFont* f, float size, float& top, float& bottom) {
    std::vector<CapMetrics>& cache = ctx().cap_cache;
    for (auto& k : cache) if (k.f == f && k.size == size) { top = k.top; bottom = k.bottom; return; }
    top = size * 0.25f; bottom = size * 0.95f;
    if (ImFontBaked* b = f->GetFontBaked(size)) {
        if (const ImFontGlyph* g = b->FindGlyph((ImWchar)'H')) {
            float k = size / b->Size;
            top = g->Y0 * k; bottom = g->Y1 * k;
            // bitmap quads include a pixel of padding on each side; trim it back to ink
            float pad = 1.f / std::max(1.f, b->RasterizerDensity);
            top += pad; bottom -= pad;
        }
    }
    if (cache.size() > 256) cache.clear();
    cache.push_back({f, size, top, bottom});
}

float text_top_for(ImFont* f, float size, float cy) {
    float top, bottom;
    cap_metrics(f, size, top, bottom);
    return cy - (top + bottom) * 0.5f;
}

float cap_height(ImFont* f, float size) { float t, b; cap_metrics(f, size, t, b); return b - t; }

void text_on_baseline(ImDrawList* dl, ImFont* f, float size, float x, float baseline, ImU32 c, const char* s) {
    float top, bottom;
    cap_metrics(f, size, top, bottom);
    add_text(dl, f, size, ImVec2(x, baseline - bottom), c, s);
}

static bool debug_guides() { static const bool d = getenv("TESSERA_DEBUG_ICONS") != nullptr; return d; }

void text_in(ImDrawList* dl, ImFont* f, float size, const Box& b, ImU32 c, const char* s, Align align) {
    float tw = text_w(f, size, s);
    float x = align == AlignLeft ? b.min.x : align == AlignCenter ? b.min.x + (b.w() - tw) * 0.5f : b.max.x - tw;
    float y = text_top_for(f, size, b.center().y);
    bool clip = tw > b.w() + 0.5f;
    if (clip) { dl->PushClipRect(ImVec2(b.min.x, b.min.y - size), ImVec2(b.max.x, b.max.y + size), true); x = b.min.x; }
    add_text(dl, f, size, ImVec2(x, y), c, s);
    if (clip) dl->PopClipRect();
    if (debug_guides()) {   // box in cyan, cap-height band in yellow: the band should sit centred in the box
        float top, bottom;
        cap_metrics(f, size, top, bottom);
        dl->AddRect(b.min, b.max, IM_COL32(0, 220, 255, 110));
        dl->AddLine(ImVec2(x, y + top), ImVec2(x + tw, y + top), IM_COL32(255, 220, 0, 160));
        dl->AddLine(ImVec2(x, y + bottom), ImVec2(x + tw, y + bottom), IM_COL32(255, 220, 0, 160));
    }
}

// Centres an icon on its real ink bounds (not its advance box), so every glyph sits dead centre.
void icon_centered(ImDrawList* dl, ImVec2 center, float size, ImU32 c, const char* icon) {
    ImFont* f = ctx().body;
    unsigned int cp = 0;
    ImTextCharFromUtf8(&cp, icon, nullptr);
    ImFontBaked* baked = f->GetFontBaked(size);
    const ImFontGlyph* g = baked ? baked->FindGlyph((ImWchar)cp) : nullptr;
    ImVec2 pos;
    if (g && g->Codepoint == cp) {
        float k = size / baked->Size;
        pos = ImVec2(center.x - (g->X0 + g->X1) * 0.5f * k, center.y - (g->Y0 + g->Y1) * 0.5f * k);
    } else {
        ImVec2 ts = text_size(f, size, icon);
        pos = ImVec2(center.x - ts.x * 0.5f, center.y - size * 0.5f);
    }
    add_text(dl, f, size, pos, c, icon);
    if (debug_guides() && g && baked) {
        float k = size / baked->Size;
        ImVec2 sp = snap_px(pos);
        dl->AddRect(sp + ImVec2(g->X0, g->Y0) * k, sp + ImVec2(g->X1, g->Y1) * k, IM_COL32(255, 0, 255, 90));
        dl->AddLine(center - ImVec2(4, 0), center + ImVec2(4, 0), IM_COL32(255, 0, 255, 200));
        dl->AddLine(center - ImVec2(0, 4), center + ImVec2(0, 4), IM_COL32(255, 0, 255, 200));
    }
}

void draw_shadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float alpha, float spread) {
    const Theme& t = ctx().theme;
    const int layers = 14;
    for (int i = layers; i >= 1; i--) {
        float e = (float)i * 2.2_dp * spread;
        float k = 1.f - (float)i / (float)(layers + 1);
        dl->AddRectFilled(a - ImVec2(e, e - 6_dp * spread), b + ImVec2(e, e + 6_dp * spread), panel_col(t.shadow, alpha * k * k * 0.16f), rounding + e);
    }
}

void draw_card(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha, float rounding) {
    const Theme& t = ctx().theme;
    draw_shadow(dl, a, b, rounding, alpha * 0.7f, 0.5f);
    dl->AddRectFilled(a, b, panel_col(mix(t.surface, t.raised, raw(ctx().dark) ? 0.35f : 0.f), alpha), rounding);
    dl->AddRect(a, b, panel_col(t.border, alpha), rounding);
}

// Sutherland-Hodgman: clip a convex polygon against a convex polygon.
static void clip_convex(std::vector<ImVec2>& poly, const ImVector<ImVec2>& clip, ImVec2 centroid) {
    std::vector<ImVec2> out;
    for (int i = 0; i < clip.Size && !poly.empty(); i++) {
        ImVec2 e0 = clip[i], e1 = clip[(i + 1) % clip.Size];
        ImVec2 ed = e1 - e0;
        if (ImLengthSqr(ed) < 1e-8f) continue;
        float side = ed.x * (centroid.y - e0.y) - ed.y * (centroid.x - e0.x);
        auto inside = [&](ImVec2 q) { float c = ed.x * (q.y - e0.y) - ed.y * (q.x - e0.x); return side >= 0.f ? c >= 0.f : c <= 0.f; };
        out.clear();
        for (size_t j = 0; j < poly.size(); j++) {
            ImVec2 p = poly[j], q = poly[(j + 1) % poly.size()];
            bool pi = inside(p), qi = inside(q);
            if (pi) out.push_back(p);
            if (pi != qi) {
                float d0 = ed.x * (p.y - e0.y) - ed.y * (p.x - e0.x);
                float d1 = ed.x * (q.y - e0.y) - ed.y * (q.x - e0.x);
                float t = d0 / (d0 - d1);
                out.push_back(p + (q - p) * t);
            }
        }
        poly.swap(out);
    }
}

// Fill rect r, cut to the rounded rect (sa, sb, rounding). Used for bars that hug a card's edge.
void fill_clipped(ImDrawList* dl, ImVec2 r0, ImVec2 r1, ImVec2 sa, ImVec2 sb, float rounding, ImU32 c) {
    if (r1.x <= r0.x || r1.y <= r0.y) return;
    dl->PathRect(sa, sb, rounding);
    ImVector<ImVec2> shape;
    shape.swap(dl->_Path);
    dl->PathClear();
    std::vector<ImVec2> poly = {r0, ImVec2(r1.x, r0.y), r1, ImVec2(r0.x, r1.y)};
    clip_convex(poly, shape, (sa + sb) * 0.5f);
    if (poly.size() >= 3) dl->AddConvexPolyFilled(poly.data(), (int)poly.size(), c);
}

// Recolour vertices added since `start` with a linear gradient p0 -> p1, keeping each vertex's own
// alpha (AA fringes, style fade). Shapes drawn white first can be shaded into true rounded gradients.
void shade_verts(ImDrawList* dl, int start, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1) {
    ImVec2 d = p1 - p0;
    float len2 = std::max(ImLengthSqr(d), 1e-6f);
    for (ImDrawVert* v = dl->VtxBuffer.Data + start; v < dl->VtxBuffer.Data + dl->VtxBuffer.Size; v++) {
        float t = saturate(ImDot(v->pos - p0, d) / len2);
        ImVec4 c = mix(c0, c1, t);
        c.w *= (float)((v->col >> IM_COL32_A_SHIFT) & 0xFF) / 255.f;
        v->col = ImGui::ColorConvertFloat4ToU32(c);
    }
}

void gradient_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1) {
    int start = dl->VtxBuffer.Size;
    dl->PushDrawFlag(ImDrawFlags_UseTexForRoundCorners, false);   // real geometry, so every vertex can be shaded
    dl->AddRectFilled(a, b, col(ImVec4(1, 1, 1, 1)), rounding);
    dl->PopDrawFlag();
    shade_verts(dl, start, p0, p1, c0, c1);
}

// A pill (fully rounded bar) whose colour follows fn(t) along its length: built column by column
// so multi-stop gradients (hue) stay exact, with a soft 1px fringe for anti-aliasing.
void gradient_pill(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::function<ImVec4(float)>& fn, int columns) {
    float r = (b.y - a.y) * 0.5f, cy = (a.y + b.y) * 0.5f, w = b.x - a.x;
    const float fringe = 1.f / std::max(1.f, ImGui::GetIO().DisplayFramebufferScale.y);
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    // columns: the round caps are sampled by angle (dense where the edge curves), the body evenly
    std::vector<float> xs;
    const int cap = 10;
    for (int i = 0; i < cap; i++) xs.push_back(a.x + r - r * std::cos(IM_PI * 0.5f * (float)i / cap));
    int body = std::max(2, columns);
    for (int i = 0; i <= body; i++) xs.push_back(a.x + r + (w - r * 2.f) * (float)i / body);
    for (int i = cap - 1; i >= 0; i--) xs.push_back(b.x - r + r * std::cos(IM_PI * 0.5f * (float)i / cap));
    int n = (int)xs.size() - 1;
    dl->PrimReserve(n * 18, (n + 1) * 4);
    ImDrawIdx base = (ImDrawIdx)dl->_VtxCurrentIdx;
    for (float x : xs) {
        float dx = x < a.x + r ? a.x + r - x : (x > b.x - r ? x - (b.x - r) : 0.f);
        float hh = std::sqrt(std::max(0.f, r * r - dx * dx));
        ImVec4 c = fn(saturate((x - a.x) / w));
        c.w *= style_alpha_for(c);
        ImU32 ci = ImGui::ColorConvertFloat4ToU32(c), co = ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, 0.f));
        float f = fringe * 0.5f;
        dl->PrimWriteVtx(ImVec2(x, cy - hh - f), uv, co);
        dl->PrimWriteVtx(ImVec2(x, cy - std::max(0.f, hh - f)), uv, ci);
        dl->PrimWriteVtx(ImVec2(x, cy + std::max(0.f, hh - f)), uv, ci);
        dl->PrimWriteVtx(ImVec2(x, cy + hh + f), uv, co);
    }
    for (int i = 0; i < n; i++) {
        ImDrawIdx q = (ImDrawIdx)(base + i * 4), nq = (ImDrawIdx)(q + 4);
        for (int k = 0; k < 3; k++) {   // three bands: top fringe, body, bottom fringe
            dl->PrimWriteIdx((ImDrawIdx)(q + k)); dl->PrimWriteIdx((ImDrawIdx)(nq + k)); dl->PrimWriteIdx((ImDrawIdx)(nq + k + 1));
            dl->PrimWriteIdx((ImDrawIdx)(q + k)); dl->PrimWriteIdx((ImDrawIdx)(nq + k + 1)); dl->PrimWriteIdx((ImDrawIdx)(q + k + 1));
        }
    }
}

void checker(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float cell) {
    dl->AddRectFilled(a, b, col(ImVec4(0.93f, 0.93f, 0.95f, 1.f)), rounding);
    ImU32 dark = col(ImVec4(0.74f, 0.74f, 0.78f, 1.f));
    rounding = std::min(rounding, std::min(b.x - a.x, b.y - a.y) * 0.5f);
    dl->PathRect(a, b, rounding);
    ImVector<ImVec2> shape;
    shape.swap(dl->_Path);
    dl->PathClear();
    ImVec2 centroid = (a + b) * 0.5f;
    std::vector<ImVec2> poly;
    int row = 0;
    for (float y = a.y; y < b.y - 0.01f; y += cell, row++) {
        for (float x = a.x + (row % 2) * cell; x < b.x - 0.01f; x += cell * 2.f) {
            ImVec2 c0(x, y), c1(std::min(x + cell, b.x), std::min(y + cell, b.y));
            bool corner = (c0.x < a.x + rounding || c1.x > b.x - rounding) && (c0.y < a.y + rounding || c1.y > b.y - rounding);
            if (!corner) { dl->AddRectFilled(c0, c1, dark); continue; }
            poly = {c0, ImVec2(c1.x, c0.y), c1, ImVec2(c0.x, c1.y)};
            clip_convex(poly, shape, centroid);
            if (poly.size() >= 3) dl->AddConvexPolyFilled(poly.data(), (int)poly.size(), dark);
        }
    }
}

void draw_check(ImDrawList* dl, ImVec2 a, float s, float t, ImU32 c, float thickness) {
    if (t <= 0.01f) return;
    ImVec2 p0 = a + ImVec2(s * 0.25f, s * 0.52f), p1 = a + ImVec2(s * 0.43f, s * 0.69f), p2 = a + ImVec2(s * 0.76f, s * 0.33f);
    const float split = 0.38f;
    ImVec2 path[3] = {p0, p1, p2};
    int n = 3;
    if (t < split) { path[1] = p0 + (p1 - p0) * (t / split); n = 2; }
    else path[2] = p1 + (p2 - p1) * ((t - split) / (1.f - split));
    dl->PushDrawFlag(ImDrawFlags_AALineEnds, true);
    polyline(dl, path, n, c, thickness * g_dp);
    dl->PopDrawFlag();
}

void scale_verts(ImDrawList* dl, int vtx0, ImVec2 center, float s, bool clips) {
    for (int i = vtx0; i < dl->VtxBuffer.Size; i++) dl->VtxBuffer[i].pos = center + (dl->VtxBuffer[i].pos - center) * s;
    if (!clips) return;
    for (ImDrawCmd& cmd : dl->CmdBuffer) {
        ImVec2 a = center + (ImVec2(cmd.ClipRect.x, cmd.ClipRect.y) - center) * s;
        ImVec2 b = center + (ImVec2(cmd.ClipRect.z, cmd.ClipRect.w) - center) * s;
        cmd.ClipRect = ImVec4(a.x, a.y, b.x, b.y);
    }
}

void initials_disc(ImDrawList* dl, ImVec2 center, float r, const std::string& name, ImVec4 bg, ImVec4 fg, float alpha) {
    Context& c = ctx();
    dl->AddCircleFilled(center, r, col(bg, alpha));
    char ini[4] = {0};
    int n = 0;
    bool next = true;
    for (char ch : name) {
        if (ch == ' ' || ch == '_' || ch == '-' || ch == '.') { next = true; continue; }
        if (next && n < 2 && std::isalnum((unsigned char)ch)) { ini[n++] = (char)std::toupper((unsigned char)ch); next = false; }
    }
    if (!n) ini[0] = '?';
    float fs = std::max(8.f, r * 0.82f);
    text_in(dl, c.bold, fs, Box(center - ImVec2(r, r), center + ImVec2(r, r)), col(fg, alpha), ini, AlignCenter);
}

float draw_badge(ImDrawList* dl, ImVec2 lc, const char* text, float alpha) {
    Context& c = ctx();
    const Theme& t = c.theme;
    float fs = c.fs - 4_dp;
    float w = std::round(text_w(c.bold, fs, text) + 10_dp), h = 16_dp;
    Box b = Box::at(ImVec2(std::round(lc.x), std::round(lc.y - h * 0.5f)), ImVec2(w, h));
    dl->AddRectFilled(b.min, b.max, col(t.accent, 0.16f * alpha), 5_dp);
    text_in(dl, c.bold, fs, b, col(t.accent_text, alpha), text, AlignCenter);
    return w;
}

// ---------------------------------------------------------------------------------------------
// Search helpers
// ---------------------------------------------------------------------------------------------
// Lower-case ASCII plus the two-byte UTF-8 letters the embedded font covers (Latin-1, Latin
// Extended-A, Greek, Cyrillic). Every mapping keeps the byte length, so offsets into the result
// still line up with the original text (search highlights rely on that).
static unsigned lower_cp(unsigned cp) {
    if (cp >= 0xC0 && cp <= 0xDE && cp != 0xD7) return cp + 0x20;
    if (cp >= 0x100 && cp <= 0x137 && !(cp & 1)) return cp + 1;
    if (cp >= 0x139 && cp <= 0x148 && (cp & 1)) return cp + 1;
    if (cp >= 0x14A && cp <= 0x177 && !(cp & 1)) return cp + 1;
    if (cp == 0x178) return 0xFF;
    if (cp >= 0x179 && cp <= 0x17E && (cp & 1)) return cp + 1;
    if (cp >= 0x391 && cp <= 0x3AB && cp != 0x3A2) return cp + 0x20;
    if (cp >= 0x400 && cp <= 0x40F) return cp + 0x50;
    if (cp >= 0x410 && cp <= 0x42F) return cp + 0x20;
    return cp;
}
static std::string lower(std::string_view s) {
    std::string r(s);
    for (size_t i = 0; i < r.size(); i++) {
        unsigned char b0 = (unsigned char)r[i];
        if (b0 < 0x80) { r[i] = (char)std::tolower(b0); continue; }
        if ((b0 & 0xE0) == 0xC0 && i + 1 < r.size() && ((unsigned char)r[i + 1] & 0xC0) == 0x80) {
            unsigned cp = ((b0 & 0x1Fu) << 6) | ((unsigned char)r[i + 1] & 0x3Fu);
            unsigned lc = lower_cp(cp);
            if (lc != cp && lc < 0x800) { r[i] = (char)(0xC0 | (lc >> 6)); r[i + 1] = (char)(0x80 | (lc & 0x3F)); }
            i++;
        }
    }
    return r;
}

bool search_words(std::vector<std::string>& out) {
    out.clear();
    std::string cur;
    for (const char* p = ctx().search;; p++) {
        if (*p == ' ' || !*p) { if (!cur.empty()) out.push_back(lower(cur)); cur.clear(); if (!*p) break; }
        else cur += *p;
    }
    return !out.empty();
}

void highlight_matches(ImDrawList* dl, ImFont* f, float size, const Box& tb, const char* text) {
    Context& c = ctx();
    if (!c.search[0]) return;
    std::vector<std::string> words;
    if (!search_words(words)) return;
    std::string low = lower(text);
    float cy = tb.center().y, h = std::round(size * 0.68f);
    for (auto& w : words) {
        size_t at = 0;
        while ((at = low.find(w, at)) != std::string::npos) {
            float x0 = tb.min.x + f->CalcTextSizeA(size, FLT_MAX, 0.f, text, text + at).x;
            float x1 = tb.min.x + f->CalcTextSizeA(size, FLT_MAX, 0.f, text, text + at + w.size()).x;
            x1 = std::min(x1, tb.max.x);
            if (x1 > x0) dl->AddRectFilled(ImVec2(x0 - 2_dp, cy - h), ImVec2(x1 + 2_dp, cy + h), col(c.theme.accent, 0.24f), 4_dp);
            at += w.size();
        }
    }
}

// ---------------------------------------------------------------------------------------------
// Tooltips: one style for every hint, a short delay, a quick fade
// ---------------------------------------------------------------------------------------------
void tip(bool hovered, const void* key, const char* text, bool keep_on_click) {
    if (!hovered || !text || !*text) return;
    Context& c = ctx();
    if (key != c.tip_key) { c.tip_key = key; c.tip_t = 0.f; }
    c.tip_text = text;
    c.tip_frame = ImGui::GetFrameCount();
    c.tip_keep = keep_on_click;
    c.tip_late = c.tips_done_frame == c.tip_frame;   // a host window drawn after ts::render(): shown next frame
}

void tips_frame() {
    Context& c = ctx();
    int now = ImGui::GetFrameCount();
    c.tips_done_frame = now;
    bool live = c.tip_frame == now || (c.tip_late && c.tip_frame == now - 1);
    bool pressed = ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right);
    if (!live || (pressed && !c.tip_keep)) {
        c.tip_t = 0.f;
        c.tip_key = nullptr;
        return;
    }
    c.tip_t += c.dt;
    float a = ease_out((c.tip_t - 0.4f) / 0.14f);
    if (a < 1.f) keep_animating();   // the delay and the fade need frames
    if (a <= 0.f) return;
    const Theme& t = c.theme;
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float fs = c.fs - 1_dp, wrap = 240_dp;
    ImVec2 ts = c.body->CalcTextSizeA(fs, FLT_MAX, wrap, c.tip_text.c_str());
    ImVec2 size(std::ceil(ts.x) + 20_dp, std::ceil(ts.y) + 14_dp);
    ImVec2 m = ImGui::GetIO().MousePos, disp = ImGui::GetIO().DisplaySize;
    ImVec2 p(m.x + 12_dp, m.y + 20_dp + motion_px((1.f - a) * 4_dp));
    if (p.x + size.x > disp.x - 8_dp) p.x = disp.x - 8_dp - size.x;
    if (p.y + size.y > disp.y - 8_dp) p.y = m.y - 10_dp - size.y;
    p = ImVec2(std::floor(p.x), std::floor(p.y));
    push_panel_fade(a);
    draw_card(dl, p, p + size, 1.f, 8_dp);
    add_text(dl, c.body, fs, p + ImVec2(10_dp, 7_dp), col(t.text), c.tip_text.c_str(), nullptr, wrap);
    pop_fade();
}

// ---------------------------------------------------------------------------------------------
// Scope menus: reset / copy / paste a whole card, subtab or tab
// ---------------------------------------------------------------------------------------------
static void group_settings(Group* g, std::vector<Setting*>& out) {
    auto add = [&](Setting* s) { if (s) { out.push_back(s); if (s->fx) out.push_back(s->fx); if (s->vb) out.push_back(s->vb); } };
    for (auto& it : g->items_) { add(it->s); add(it->color); add(it->bind); }
}
static void subtab_settings(Subtab* sub, std::vector<Setting*>& out) { for (auto& g : sub->groups_) group_settings(g.get(), out); }
static void tab_settings(Tab* tab, std::vector<Setting*>& out) { for (auto& sub : tab->subs_) subtab_settings(sub.get(), out); }

struct ScopeText { const char *reset, *copy, *paste, *copied, *pasted, *other; };
static const ScopeText kGroupText  = {"ui.group_reset", "ui.group_copy", "ui.group_paste", "ui.group_copied", "ui.group_pasted", "ui.paste_other_group"};
static const ScopeText kSubtabText = {"ui.subtab_reset", "ui.subtab_copy", "ui.subtab_paste", "ui.subtab_copied", "ui.subtab_pasted", "ui.paste_other_subtab"};
static const ScopeText kTabText    = {"ui.tab_reset", "ui.tab_copy", "ui.tab_paste", "ui.tab_copied", "ui.tab_pasted", "ui.paste_other_tab"};

// collect() fills the scope's settings; only called while the popup is showing
static void scope_menu(const char* popup_id, ImVec2 at, const std::function<void(std::vector<Setting*>&)>& collect, const std::string& name, const ScopeText& k) {
    if (!begin_popup_anim(popup_id, at, 224_dp, 6_dp, 3 * 32_dp - 2_dp)) return;
    std::vector<Setting*> ss;
    collect(ss);
    auto in_scope = [&ss](Setting& s) { return std::find(ss.begin(), ss.end(), &s) != ss.end(); };
    int modified = 0;
    for (Setting* s : ss) if (!s->is_default()) modified++;
    const float rw = 212_dp;
    char hint[32];
    snprintf(hint, sizeof hint, "%d", modified);
    if (menu_row("##sreset", TS_ICON_ROTATE_CCW, ui_text(k.reset), modified ? hint : nullptr, modified > 0, rw)) {
        for (Setting* s : ss) if (!s->is_default()) { s->reset(); fire_changed(s); }
        popup_close_current();
    }
    if (menu_row("##scopy", TS_ICON_COPY, ui_text(k.copy), nullptr, true, rw)) {
        // defaults included: the copy says exactly which settings it covers
        std::string text = config::to_text(encode_filtered(in_scope, true));
        ImGui::SetClipboardText(text.c_str());
        char body[96];
        snprintf(body, sizeof body, ui_text("ui.group_copied_body"), modified, (int)text.size());
        notify(ui_text(k.copied), body, Toast::Success, 2.5f);
        popup_close_current();
    }
    if (menu_row("##spaste", TS_ICON_CLIPBOARD_PASTE, ui_text(k.paste), nullptr, true, rw)) {
        const char* clip = ImGui::GetClipboardText();
        std::vector<uint8_t> blob;
        std::string err;
        int matched = 0, entries = 0;
        // only settings both in the copy and in this scope change, so a subtab's copy pasted on its
        // tab (or a tab's on one of its subtabs) leaves everything else alone
        std::vector<Setting*> hit;
        auto in_both = [&](Setting& s) { if (!in_scope(s)) return false; hit.push_back(&s); return true; };
        if (!clip || !config::from_text(clip, blob)) notify(ui_text("ui.paste_failed"), ui_text("ui.clipboard_no_settings"), Toast::Warning, 3.f);
        else if (!decode_filtered(blob.data(), blob.size(), &err, in_both, &matched, &entries)) notify(ui_text("ui.paste_failed"), err, Toast::Error, 3.f);
        else if (entries > 0 && matched == 0) notify(ui_text("ui.paste_failed"), ui_text(k.other), Toast::Warning, 3.f);
        else {
            decode_filtered(blob.data(), blob.size(), nullptr, [&hit](Setting& s) { return std::find(hit.begin(), hit.end(), &s) != hit.end(); });
            notify(ui_text(k.pasted), name, Toast::Success, 2.5f);
        }
        popup_close_current();
    }
    end_popup_anim();
}

static void group_menu(Group* g, ImVec2 at) {
    scope_menu("##gmenu", at, [g](std::vector<Setting*>& out) { group_settings(g, out); }, g->label_, kGroupText);
}

// right-clicked tab or subtab: requested from the sidebar / top bar, opened and drawn at the
// menu window's level so the popup id is the same wherever it was asked for
static void request_scope_menu(Tab* tab, Subtab* sub) {
    Context& c = ctx();
    if (!tab || tab == c.settings_tab) return;   // the built-in Settings tab has no scope menu
    c.scope_tab = tab;
    c.scope_sub = sub;
    c.scope_at = ImGui::GetIO().MousePos + ImVec2(2_dp, 2_dp);
    c.scope_request = true;
}
static void scope_menu_frame() {
    Context& c = ctx();
    if (c.scope_request) { popup_open("##scope", false); c.scope_request = false; }
    Tab* tab = c.scope_tab;
    Subtab* sub = c.scope_sub;
    if (!tab) return;
    if (sub) scope_menu("##scope", c.scope_at, [sub](std::vector<Setting*>& out) { subtab_settings(sub, out); }, sub->label_, kSubtabText);
    else scope_menu("##scope", c.scope_at, [tab](std::vector<Setting*>& out) { tab_settings(tab, out); }, tab->label_, kTabText);
}

// ---------------------------------------------------------------------------------------------
// Content: groups in two masonry columns (one when narrow)
// ---------------------------------------------------------------------------------------------
struct CardSpec {
    Group* group = nullptr;     // null for search cards
    std::string title, crumb;   // search cards: tab label, subtab label
    const char* icon = nullptr;
    std::vector<Item*> items;
    float* height;
    int column;
    Tab* jump_tab = nullptr;    // search results: click the title to jump
    int jump_sub = 0;
};

static void jump_to(Item* it) {
    Context& c = ctx();
    Group* g = it->group;
    Tab* tab = g->parent_->parent_;
    for (size_t i = 0; i < tab->subs_.size(); i++) if (tab->subs_[i].get() == g->parent_) tab->active_ = (int)i;
    c.active_tab = tab;
    c.search[0] = 0;
    c.search_open = false;
    c.flash_item = it;
    c.flash_t = 1.6f;
    c.flash_scroll = true;
}

static void header_switch(ImDrawList* dl, Setting* s, ImVec2 p) {
    Context& c = ctx();
    const Theme& t = c.theme;
    bool& v = *(bool*)s->ptr();
    const float w = 30_dp, h = 18_dp;
    ImGui::SetCursorScreenPos(p);
    ImGui::PushID(s);
    if (ImGui::InvisibleButton("##hsw", ImVec2(w, h))) { v = !v; fire_changed(s); }
    bool hov = ImGui::IsItemHovered();
    float on = anim(ImGui::GetID("on"), v ? 1.f : 0.f, 16.f);
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    tip(hov, s, v ? ui_text("ui.group_turn_off") : ui_text("ui.group_turn_on"));
    ImGui::PopID();
    ImVec4 off = raw(c.dark) ? mix(t.hover, t.faint, hv * 0.35f) : mix(ImVec4(0.82f, 0.84f, 0.87f, 1.f), ImVec4(0.74f, 0.76f, 0.80f, 1.f), hv);
    dl->AddRectFilled(p, p + ImVec2(w, h), col(mix(off, t.accent, on)), h * 0.5f);
    float kr = h * 0.5f - 3_dp;
    ImVec2 kc(p.x + 3_dp + kr + (w - 6_dp - kr * 2.f) * on, p.y + h * 0.5f);
    dl->AddCircleFilled(kc + ImVec2(0, 1_dp), kr, col(ImVec4(0, 0, 0, 0.22f)));
    dl->AddCircleFilled(kc, kr, col(ImVec4(1, 1, 1, 1)));
}

static float draw_group(ImDrawList* dl, const CardSpec& card, ImVec2 pos, float w) {
    Context& c = ctx();
    const Theme& t = c.theme;
    const float pad = 14_dp;
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    float prev_h = std::max(*card.height, 40_dp);
    bool card_hov = ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) && ImGui::IsMouseHoveringRect(pos, pos + ImVec2(w, prev_h));
    Group* g = card.group;
    bool group_on = !g || !g->header_ || *(bool*)g->header_->ptr();

    float y = pos.y + pad - 1_dp;
    bool has_title = !card.title.empty();
    if (has_title) {
        const float th = std::round(c.fs + 4_dp);
        Box row = Box::at(ImVec2(pos.x + pad, y), ImVec2(w - pad * 2.f, th));
        float title_fs = c.fs - 0.5_dp;
        if (card.jump_tab) {   // search result: breadcrumb "icon Tab > Subtab", click to open the page
            float tw = text_w(c.bold, title_fs, card.title.c_str());
            float cw = card.crumb.empty() ? 0.f : text_w(c.body, title_fs, card.crumb.c_str()) + 22_dp;
            ImGui::SetCursorScreenPos(row.min);
            ImGui::PushID(card.title.c_str());
            ImGui::PushID(card.crumb.c_str());
            if (ImGui::InvisibleButton("##jump", ImVec2(std::min(row.w(), 22_dp + tw + cw + 20_dp), th))) {
                c.active_tab = card.jump_tab;
                card.jump_tab->active_ = card.jump_sub;
                c.search[0] = 0;
            }
            bool hov = ImGui::IsItemHovered();
            float ha = anim(ImGui::GetID("ha"), hov ? 1.f : 0.f, 18.f);
            tip(hov, card.jump_tab, ui_text("ui.open_page"));
            ImGui::PopID();
            ImGui::PopID();
            Box r = row;
            icon_in(dl, r.take_left(16_dp, 6_dp), 14_dp, col(mix(t.muted, t.accent_text, ha)), card.icon && *card.icon ? card.icon : TS_ICON_CIRCLE);
            text_in(dl, c.bold, title_fs, r.take_left(tw, 4_dp), col(mix(t.text, t.accent_text, ha)), card.title.c_str());
            if (!card.crumb.empty()) {
                icon_in(dl, r.take_left(14_dp, 4_dp), 12_dp, col(t.faint), TS_ICON_CHEVRON_RIGHT);
                text_in(dl, c.body, title_fs, r.take_left(cw - 22_dp, 6_dp), col(mix(t.muted, t.text, ha)), card.crumb.c_str());
            }
            icon_in(dl, r.take_left(14_dp), 12_dp, col(mix(t.faint, t.accent_text, ha), ha), TS_ICON_ARROW_UP_RIGHT);
        } else {
            Box r = row;
            // header controls on the right: switch, then the "..." menu (fades in on hover)
            if (g && g->header_) {
                header_switch(dl, g->header_, ImVec2(r.max.x - 30_dp, std::round(r.center().y - 9_dp)));
                r.take_right(30_dp, 8_dp);
            }
            ImGui::PushID(g);
            Box mb = r.take_right(22_dp, 6_dp).right(22_dp, 22_dp);
            ImGui::SetCursorScreenPos(mb.min);
            bool menu_open = popup_is_open("##gmenu");
            ImVec2& menu_at = c.group_menu_at;
            if (ImGui::InvisibleButton("##gm", mb.size())) { popup_toggle("##gmenu"); menu_at = ImVec2(mb.max.x - 224_dp, mb.max.y + 6_dp); }
            bool mhov = ImGui::IsItemHovered();
            tip(mhov, g, ui_text("ui.group_menu"));
            // right-click anywhere on the header opens it too
            if (ImGui::IsMouseClicked(ImGuiMouseButton_Right) && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(ImVec2(pos.x, pos.y), ImVec2(pos.x + w, row.max.y + 4_dp))) {
                popup_open("##gmenu", false);
                menu_at = ImGui::GetIO().MousePos + ImVec2(2_dp, 2_dp);
                c.right_consumed_frame = ImGui::GetFrameCount();
            }
            float vis = anim(ImGui::GetID("gmv"), (card_hov || menu_open) ? 1.f : 0.f, 16.f);
            float mh = anim(ImGui::GetID("gmh"), (mhov || menu_open) ? 1.f : 0.f, 18.f);
            if (mh > 0.01f) dl->AddRectFilled(mb.min, mb.max, col(t.hover, mh * 0.8f * vis), 6_dp);
            if (vis > 0.01f) icon_in(dl, mb, 15_dp, col(mix(t.faint, t.text, mh), vis), TS_ICON_ELLIPSIS);
            group_menu(g, menu_at);
            ImGui::PopID();
            text_in(dl, c.bold, title_fs, r, col(mix(t.faint, t.text, group_on ? 1.f : 0.6f)), card.title.c_str());
        }
        y += th + 8_dp;
    }
    const float inner = w - pad * 2.f;
    if (!group_on) ImGui::BeginDisabled();
    for (Item* it : card.items) {
        // rows shown and hidden by visible_if grow / shrink and fade instead of popping; the rows
        // below (and the card's height) follow, since y advances by the revealed height
        bool shown = item_visible(*it);
        ImGuiID reveal_id = it->uid ^ 0x7E7Eu;
        float reveal = reduced_motion() ? (c.anims[reveal_id] = shown ? 1.f : 0.f) : anim(reveal_id, shown ? 1.f : 0.f, 16.f);
        if (reveal <= 0.f) continue;
        ImVec2 ip(pos.x + pad, y);
        ImGui::SetCursorScreenPos(ip);
        float h = item_height(*it, inner);
        if (reveal < 1.f) {
            float e = reveal;   // anim() already eases out; easing again made rows jump in
            ImGui::PushClipRect(ImVec2(pos.x, ip.y - 3_dp), ImVec2(pos.x + w, ip.y + (h + 3_dp) * e), true);
            push_fade(e);
            if (!shown) ImGui::BeginDisabled();   // a row on its way out can't be clicked
            draw_item(*it, inner);
            if (!shown) ImGui::EndDisabled();
            pop_fade();
            ImGui::PopClipRect();
            y += (h + 6_dp) * e;
            continue;
        }
        // search: the keyboard-selected result gets a ring; a jumped-to setting pulses
        bool selected = c.search[0] && c.search_sel >= 0 && c.search_sel < (int)c.search_items.size() && c.search_items[c.search_sel] == it;
        float sel = anim(it->uid ^ 0x5E1u, selected ? 1.f : 0.f, 20.f);
        if (sel > 0.01f) {
            dl->AddRectFilled(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), col(t.accent, 0.07f * sel), 8_dp);
            stroke_rect(dl, ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), col(t.accent, 0.7f * sel), 8_dp, 1.5_dp);
        }
        if (it == c.flash_item && c.flash_t > 0.f) {
            if (c.flash_scroll) { ImGui::SetScrollHereY(0.35f); c.flash_scroll = false; }
            float k = saturate(c.flash_t / 1.6f);
            float pulse = 0.5f + 0.5f * std::cos((1.f - k) * IM_PI * 4.f);
            dl->AddRectFilled(ip - ImVec2(7_dp, 3_dp), ip + ImVec2(inner + 7_dp, h + 3_dp), col(t.accent, 0.16f * k * pulse + 0.04f * k), 8_dp);
        }
        draw_item(*it, inner);
        y += h + 6_dp;
    }
    if (!group_on) ImGui::EndDisabled();
    y += pad - 6_dp;
    float h = std::round(y - pos.y);
    split.SetCurrentChannel(dl, 0);
    dl->AddRectFilled(pos, ImVec2(pos.x + w, pos.y + h), col(t.surface), 10_dp);
    dl->AddRect(pos, ImVec2(pos.x + w, pos.y + h), col(t.border), 10_dp);
    split.Merge(dl);
    return h;
}

static void draw_groups(std::vector<CardSpec>& cards, float w) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float gap = 14_dp;
    bool one_column = w < 520_dp;
    float colw = one_column ? w : std::floor((w - gap) * 0.5f);
    ImVec2 origin = ImGui::GetCursorScreenPos();
    float colh[2] = {0.f, 0.f};
    for (auto& card : cards) {
        int ci = card.column;
        if (one_column) ci = 0;
        else if (ci < 0 || ci > 1) ci = colh[1] < colh[0] - 1.f ? 1 : 0;
        ImVec2 p(origin.x + ci * (colw + gap), origin.y + colh[ci]);
        float h = draw_group(dl, card, p, colw);
        *card.height = h;
        colh[ci] += h + gap;
    }
    float total = std::max(colh[0], colh[1]);
    ImGui::SetCursorScreenPos(origin);
    ImGui::Dummy(ImVec2(w, std::max(1.f, total - gap)));
}

static bool has_word(const std::string& hay_lower, const std::string& w) { return hay_lower.find(w) != std::string::npos; }

static bool item_matches(Item& it, Group& g, Subtab& sub, Tab& tab, const std::vector<std::string>& words) {
    std::string hay = lower(it.label + " " + it.label_src + " " + it.id + " " + it.tooltip + " " + g.label_ + " " + sub.label_ + " " + tab.label_);
    for (auto& o : it.options) hay += " " + lower(o);
    for (auto& w : words) if (!has_word(hay, w)) return false;
    return true;
}

static void draw_content(float w) {
    Context& c = ctx();
    std::vector<CardSpec> cards;
    c.search_items.clear();
    if (c.search[0]) {
        std::vector<std::string> words;
        search_words(words);
        for (auto& tab : c.tabs) {
            for (size_t si = 0; si < tab->subs_.size(); si++) {
                Subtab& sub = *tab->subs_[si];
                CardSpec card;
                card.title = tab->label_;
                card.crumb = sub.label_;
                card.icon = tab->icon_.c_str();
                for (auto& g : sub.groups_)
                    for (auto& it : g->items_) {
                        if (it->type == IT_Text || it->type == IT_Separator || it->type == IT_Custom || it->type == IT_Preview || (it->type == IT_Control && !it->s)) continue;
                        if (!item_visible(*it)) continue;
                        if (item_matches(*it, *g, sub, *tab, words)) card.items.push_back(it.get());
                    }
                if (card.items.empty()) continue;
                card.height = &c.search_heights[card.title + "/" + card.crumb];
                card.column = -1;
                card.jump_tab = tab.get();
                card.jump_sub = (int)si;
                cards.push_back(std::move(card));
            }
        }
        for (auto& card : cards) for (Item* it : card.items) c.search_items.push_back(it);
        c.search_count = (int)c.search_items.size();
        if (c.search_sel >= c.search_count) c.search_sel = std::max(0, c.search_count - 1);
        if (cards.empty()) {
            const Theme& t = c.theme;
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImVec2 p = ImGui::GetCursorScreenPos();
            char msg[160];
            snprintf(msg, sizeof msg, ui_text("ui.no_results"), c.search);
            dl->AddCircleFilled(ImVec2(p.x + w * 0.5f, p.y + 112_dp), 28_dp, col(t.raised));
            icon_centered(dl, ImVec2(p.x + w * 0.5f, p.y + 112_dp), 24_dp, col(t.faint), TS_ICON_SEARCH_X);
            text_in(dl, c.bold, c.fs, Box::at(ImVec2(p.x, p.y + 152_dp), ImVec2(w, 18_dp)), col(t.text), msg, AlignCenter);
            text_in(dl, c.body, c.fs - 1_dp, Box::at(ImVec2(p.x, p.y + 174_dp), ImVec2(w, 16_dp)), col(t.muted), ui_text("ui.no_results_hint"), AlignCenter);
            ImGui::Dummy(ImVec2(w, 210_dp));
            return;
        }
    } else if (c.active_tab && !c.active_tab->subs_.empty()) {
        Tab& tab = *c.active_tab;
        tab.active_ = std::min(tab.active_, (int)tab.subs_.size() - 1);
        for (auto& g : tab.subs_[tab.active_]->groups_) {
            CardSpec card;
            card.group = g.get();
            card.title = g->label_;
            for (auto& it : g->items_) card.items.push_back(it.get());
            card.height = &g->height_;
            card.column = g->column_;
            cards.push_back(std::move(card));
        }
    }
    draw_groups(cards, w);
}

// ---------------------------------------------------------------------------------------------
// Sidebar
// ---------------------------------------------------------------------------------------------
static void draw_avatar(ImDrawList* dl, ImVec2 center, float r, float alpha) {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImVec2 a = center - ImVec2(r, r), b = center + ImVec2(r, r);
    if (c.avatar != ImTextureID_Invalid) dl->AddImageRounded(ImTextureRef(c.avatar), a, b, ImVec2(0, 0), ImVec2(1, 1), col(ImVec4(1, 1, 1, 1), alpha), r);
    else initials_disc(dl, center, r, c.user_name, mix(t.raised, t.accent, 0.22f), t.accent_text, alpha);
    stroke_rect(dl, a, b, col(with_alpha(t.text, 0.08f), alpha), r, 1.f);
    // online dot with a ring in the sidebar colour
    ImVec2 dot = center + ImVec2(r * 0.72f, r * 0.72f);
    dl->AddCircleFilled(dot, 4.5_dp, col(t.sidebar, alpha));
    dl->AddCircleFilled(dot, 3_dp, col(t.success, alpha));
}

static void draw_sidebar(ImDrawList* dl, ImVec2 wp, ImVec2 ws, float sw) {
    Context& c = ctx();
    const Theme& t = c.theme;
    float label_a = saturate(1.f - c.sidebar_t * 2.f);

    // brand
    ImVec2 logo(wp.x + 18_dp, wp.y + 18_dp);
    dl->AddRectFilled(logo, logo + ImVec2(32_dp, 32_dp), col(t.accent), 9_dp);
    icon_centered(dl, logo + ImVec2(16_dp, 16_dp), 18_dp, col(t.on_accent), c.opt.logo_icon);
    if (label_a > 0.f) {
        dl->PushClipRect(wp, ImVec2(wp.x + sw - 8_dp, wp.y + ws.y), true);
        // two lines centred as a block on the logo
        Box lines = Box::at(ImVec2(logo.x + 44_dp, logo.y), ImVec2(sw - 70_dp, 32_dp));
        text_in(dl, c.bold, c.fs + 1_dp, lines.take_top(17_dp, 1_dp), col(t.text, label_a), c.opt.title.c_str());
        text_in(dl, c.body, c.fs - 2_dp, lines, col(t.faint, label_a), c.opt.subtitle.c_str());
        dl->PopClipRect();
    }

    const float row_h = 38_dp, x0 = wp.x + 12_dp, rw = sw - 24_dp;
    float y = wp.y + 78_dp;
    float active_y = -1.f;
    std::unordered_map<Tab*, float> row_y;   // this frame's row offsets, for the sliding highlight
    auto tab_row = [&](Tab* tab, float ry) {
        ImGui::SetCursorScreenPos(ImVec2(x0, ry));
        ImGui::PushID(tab);
        bool clicked = ImGui::InvisibleButton("##tab", ImVec2(rw, row_h));
        bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) request_scope_menu(tab, nullptr);
        if (clicked && (c.active_tab != tab || c.search[0])) { c.active_tab = tab; c.search[0] = 0; }
        bool act = c.active_tab == tab && !c.search[0];
        float h = anim(ImGui::GetID("hov"), hov && !act ? 1.f : 0.f, 18.f);
        float a = anim(ImGui::GetID("act"), act ? 1.f : 0.f, 16.f);
        if (h > 0.f) dl->AddRectFilled(ImVec2(x0, ry), ImVec2(x0 + rw, ry + row_h), col(t.hover, h * 0.55f), 8_dp);
        if (act) active_y = ry;
        row_y[tab] = ry - wp.y;
        ImVec4 ic = mix(mix(t.muted, t.text, h), t.accent_text, a);
        ImVec4 tc = mix(mix(t.muted, t.text, h), t.text, a);
        // fixed x: the centre of the collapsed rail, so icons don't drift while the width animates
        float icx = wp.x + 34_dp;
        const char* icon = tab->icon_.empty() ? TS_ICON_CIRCLE : tab->icon_.c_str();
        icon_centered(dl, ImVec2(icx, ry + row_h * 0.5f), 17_dp, col(ic), icon);
        if (tab == c.settings_tab) {
            float dt = anim(ImGui::GetID("dirty"), c.config_dirty ? 1.f : 0.f, 16.f);
            if (dt > 0.01f) {
                ImVec2 dc(icx + 8_dp, ry + row_h * 0.5f - 8_dp);
                dl->AddCircleFilled(dc, 4.5_dp * ease_out(dt), col(act ? t.raised : t.sidebar, dt));
                dl->AddCircleFilled(dc, 3_dp * ease_out(dt), col(t.warning, dt));
            }
        }
        if (label_a > 0.f) {
            Box lb(ImVec2(x0 + 40_dp, ry), ImVec2(x0 + rw - 8_dp, ry + row_h));
            if (!tab->badge_.empty()) {
                float bw = text_w(c.bold, c.fs - 4_dp, tab->badge_.c_str()) + 10_dp;
                draw_badge(dl, ImVec2(lb.max.x - bw, lb.center().y), tab->badge_.c_str(), label_a);
                lb.max.x -= bw + 6_dp;
            }
            text_in(dl, c.body, c.fs, lb, col(tc, label_a), tab->label_.c_str());
        } else if (!tab->badge_.empty()) {   // collapsed: a dot where the badge would be
            dl->AddCircleFilled(ImVec2(icx + 9_dp, ry + row_h * 0.5f - 9_dp), 3_dp, col(t.accent, 1.f - label_a));
        }
        if (c.sidebar_t > 0.5f) tip(hov, tab, tab->label_.c_str());
        else if (tab == c.settings_tab && c.config_dirty) tip(hov, tab, ui_text("ui.unsaved_changes"));
        ImGui::PopID();
    };

    // the active pill is drawn under the rows at an eased offset, so it slides between them.
    // The offset is relative to the window, so dragging the menu doesn't animate it.
    ImDrawListSplitter split;
    split.Split(dl, 2);
    split.SetCurrentChannel(dl, 1);
    for (auto& tab : c.tabs) {
        if (tab.get() == c.settings_tab) continue;
        tab_row(tab.get(), y);
        y += row_h + 2_dp;
    }
    float settings_y = wp.y + ws.y - 64_dp - row_h;
    if (c.settings_tab) tab_row(c.settings_tab, settings_y);
    split.SetCurrentChannel(dl, 0);
    if (active_y >= 0.f) {
        // the highlight slides from the previous tab's row to the new one, both read from this
        // frame's layout: moving or resizing the menu (the Settings row sits at the bottom) can
        // never leave it behind, even mid-slide
        Tab*& from = c.tab_slide_from;
        Tab*& to = c.tab_slide_to;
        float& slide = c.tab_slide;
        Tab* cur = c.active_tab;
        if (cur != to) { from = to ? to : cur; to = cur; slide = reduced_motion() ? 1.f : 0.f; }
        ease_toward(slide, 1.f, anim_k(18.f), 0.001f);
        auto fy = row_y.find(from), ty = row_y.find(to);
        float y1 = ty != row_y.end() ? ty->second : active_y - wp.y;
        float y0 = fy != row_y.end() ? fy->second : y1;
        float iy = std::round(wp.y + y0 + (y1 - y0) * slide);
        dl->AddRectFilled(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), col(t.raised), 8_dp);
        dl->AddRect(ImVec2(x0, iy), ImVec2(x0 + rw, iy + row_h), col(t.border), 8_dp);
        dl->AddRectFilled(ImVec2(wp.x, iy + 11_dp), ImVec2(wp.x + 3_dp, iy + row_h - 11_dp), col(t.accent), 2_dp, TS_ROUND_RIGHT);
    }
    split.Merge(dl);

    // profile + collapse button
    float by = wp.y + ws.y - 56_dp;
    dl->AddLine(ImVec2(wp.x + 12_dp, by - 6_dp), ImVec2(wp.x + sw - 12_dp, by - 6_dp), col(t.border));
    const float btn = 32_dp;
    if (label_a > 0.f) {
        ImVec2 ac(x0 + 18_dp, by + 22_dp);
        draw_avatar(dl, ac, 16_dp, label_a);
        float lx = ac.x + 26_dp, lw = x0 + rw - btn - 8_dp - lx;
        std::string status = c.user_status_text.key.empty() ? c.user_status : c.user_status_text.str();
        if (status.empty()) text_in(dl, c.bold, c.fs - 0.5_dp, Box::at(ImVec2(lx, ac.y - 9_dp), ImVec2(lw, 18_dp)), col(t.text, label_a), c.user_name.c_str());
        else {   // name + plan centred as a block on the avatar
            Box lines = Box::at(ImVec2(lx, ac.y - 15_dp), ImVec2(lw, 30_dp));
            text_in(dl, c.bold, c.fs - 0.5_dp, lines.take_top(16_dp, 1_dp), col(t.text, label_a), c.user_name.c_str());
            text_in(dl, c.body, c.fs - 2.5_dp, lines, col(t.muted, label_a), status.c_str());
        }
    }
    float bx = x0 + (rw - btn) - (rw - btn) * 0.5f * c.sidebar_t;
    ImVec2 bp(std::round(bx), by + 6_dp);
    ImGui::SetCursorScreenPos(bp);
    if (ImGui::InvisibleButton("##collapse", ImVec2(btn, btn))) c.sidebar_collapsed.set(!raw(c.sidebar_collapsed));
    bool chov = ImGui::IsItemHovered();
    float h = anim(ImGui::GetID("col_hov"), chov ? 1.f : 0.f, 18.f);
    dl->AddRectFilled(bp, bp + ImVec2(btn, btn), col(t.hover, h * 0.6f), 8_dp);
    icon_centered(dl, bp + ImVec2(btn * 0.5f, btn * 0.5f), 16_dp, col(mix(t.muted, t.text, h)),
                  raw(c.sidebar_collapsed) ? TS_ICON_PANEL_LEFT_OPEN : TS_ICON_PANEL_LEFT_CLOSE);
    tip(chov, &c.sidebar_collapsed, raw(c.sidebar_collapsed) ? ui_text("ui.expand_sidebar") : ui_text("ui.collapse_sidebar"));
}

// ---------------------------------------------------------------------------------------------
// Top bar
// ---------------------------------------------------------------------------------------------
static bool icon_button(const char* id, ImVec2 p, float s, const char* icon, const char* hint, bool enabled = true) {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::SetCursorScreenPos(p);
    bool clicked = ImGui::InvisibleButton(id, ImVec2(s, s)) && enabled;
    bool hov = ImGui::IsItemHovered() && enabled;
    float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
    float pr = anim(ImGui::GetID("p"), ImGui::IsItemActive() && enabled ? 1.f : 0.f, 30.f);
    float en = anim(ImGui::GetID("en"), enabled ? 1.f : 0.f, 16.f);
    ImVec2 in(pr, pr);
    dl->AddRectFilled(p + in, p + ImVec2(s, s) - in, col(mix(t.raised, t.hover, hv)), 9_dp);
    icon_centered(dl, p + ImVec2(s * 0.5f, s * 0.5f), 16_dp, col(mix(t.muted, t.text, hv), 0.35f + 0.65f * en), icon);
    tip(ImGui::IsItemHovered(), id, hint);
    return clicked;
}

static void draw_topbar(ImDrawList* dl, ImVec2 a, float w) {
    Context& c = ctx();
    const Theme& t = c.theme;
    const float h = 62_dp, bs = 34_dp, sh = 32_dp, pad = 3_dp;
    const float x0 = a.x + 24_dp;
    float right = a.x + w - 20_dp;
    ImVec2 tb(std::round(right - bs), std::round(a.y + (h - bs) * 0.5f));
    float limit = tb.x - 8_dp;   // everything else lives between x0 and here (undo / redo are Ctrl+Z / Ctrl+Shift+Z)

    // --- layout: try roomy first, then give things up one at a time -----------------------------
    Tab* tab = c.active_tab;
    bool has_subs = tab && (tab->subs_.size() > 1 || (tab->subs_.size() == 1 && !tab->subs_[0]->name_.empty()));
    bool searching = c.search[0] || c.search_open;
    const char* title = c.search[0] ? ui_text("ui.search_title") : (tab ? tab->label_.c_str() : "");
    float title_w = text_w(c.bold, c.fs + 3_dp, title);
    char count[48] = "";
    if (c.search[0]) snprintf(count, sizeof count, c.search_count == 1 ? ui_text("ui.result") : ui_text("ui.results"), c.search_count);
    float count_w = count[0] ? text_w(c.body, c.fs - 1_dp, count) + 10_dp : 0.f;
    auto subs_width = [&](float tab_pad) {
        float sw = pad * 2.f;
        for (auto& s : tab->subs_) sw += std::round(text_w(c.body, c.fs - 0.5_dp, s->label_.c_str()) + tab_pad);
        return sw;
    };
    float drop_w = 0.f;
    if (has_subs) for (auto& s : tab->subs_) drop_w = std::max(drop_w, text_w(c.body, c.fs - 0.5_dp, s->label_.c_str()));
    drop_w = std::round(drop_w + 44_dp);

    enum { SubsFull, SubsTight, SubsDrop } subs_mode = SubsFull;
    bool show_title = true, search_field = true;
    float field_min = 150_dp;
    float avail = limit - x0;
    float tw = title_w + 18_dp;
    if (has_subs && !c.search[0]) {
        float full = subs_width(26_dp), tight = subs_width(16_dp);
        if (tw + full + 12_dp + field_min <= avail) {}
        else if (tw + full + 8_dp + bs <= avail) search_field = false;
        else if (full + 8_dp + bs <= avail) { search_field = false; show_title = false; }
        else if (tw + tight + 8_dp + bs <= avail) { search_field = false; subs_mode = SubsTight; }
        else if (tight + 8_dp + bs <= avail) { search_field = false; show_title = false; subs_mode = SubsTight; }
        else { search_field = false; subs_mode = SubsDrop; show_title = tw + drop_w + 8_dp + bs <= avail; }
    } else {
        search_field = tw + count_w + field_min <= avail || c.search[0];
        show_title = tw + count_w + (search_field ? field_min : bs) <= avail;
    }
    // a compact search expands over the subtabs while in use
    bool expanded_search = !search_field && searching;
    bool show_subs = has_subs && !c.search[0] && !expanded_search;
    if (expanded_search) show_title = false;

    float x = x0;
    if (show_title) {
        float tw_clip = std::min(title_w, avail - (show_subs ? 0.f : bs + 8_dp));
        text_in(dl, c.bold, c.fs + 3_dp, Box(ImVec2(x, a.y), ImVec2(x + tw_clip, a.y + h)), col(t.text), title);
        x += tw_clip + 18_dp;
        if (count[0] && !expanded_search) {
            text_in(dl, c.body, c.fs - 1_dp, Box(ImVec2(x - 8_dp, a.y), ImVec2(x - 8_dp + count_w, a.y + h)), col(t.faint), count);
            x += count_w;
        }
    }

    // --- subtabs ------------------------------------------------------------------------------
    float subs_end = x;
    if (show_subs && subs_mode != SubsDrop) {
        float tab_pad = subs_mode == SubsTight ? 16_dp : 26_dp;
        std::vector<float> widths;
        for (auto& s : tab->subs_) widths.push_back(std::round(text_w(c.body, c.fs - 0.5_dp, s->label_.c_str()) + tab_pad));
        float subs_w = subs_width(tab_pad);
        ImVec2 sa(std::round(x), std::round(a.y + (h - sh) * 0.5f));
        dl->AddRectFilled(sa, sa + ImVec2(subs_w, sh), col(t.raised), 9_dp);
        float sx = sa.x + pad;
        ImDrawListSplitter split;
        split.Split(dl, 2);
        split.SetCurrentChannel(dl, 1);
        for (size_t i = 0; i < tab->subs_.size(); i++) {
            ImGui::SetCursorScreenPos(ImVec2(sx, sa.y + pad));
            ImGui::PushID((int)i);
            if (ImGui::InvisibleButton("##sub", ImVec2(widths[i], sh - pad * 2.f))) tab->active_ = (int)i;
            bool hov = ImGui::IsItemHovered();
            if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) request_scope_menu(tab, tab->subs_[i].get());
            float hv = anim(ImGui::GetID("h"), hov ? 1.f : 0.f, 18.f);
            ImGui::PopID();
            bool act = tab->active_ == (int)i;
            float at = anim(ImHashData(&tab->subs_[i], sizeof(void*)), act ? 1.f : 0.f, 16.f);
            text_in(dl, c.body, c.fs - 0.5_dp, Box(ImVec2(sx, sa.y), ImVec2(sx + widths[i], sa.y + sh)), col(mix(mix(t.muted, t.text, hv * 0.6f), t.text, at)), tab->subs_[i]->label_.c_str(), AlignCenter);
            sx += widths[i];
        }
        split.SetCurrentChannel(dl, 0);
        // offsets are relative to the control, so moving the window doesn't animate the pill;
        // switching tabs (or layouts) snaps it instead of flying in from elsewhere
        // slides between the previous and the new subtab, both measured in this frame's layout,
        // so a change of scale, language or spacing puts it straight where it belongs
        Tab*& last_tab = c.sub_slide_tab;
        int& from = c.sub_slide_from;
        int& to = c.sub_slide_to;
        float& slide = c.sub_slide;
        int cur = std::min(tab->active_, (int)tab->subs_.size() - 1);
        if (last_tab != tab) { from = to = cur; slide = 1.f; last_tab = tab; }
        if (cur != to) { from = to; to = cur; slide = reduced_motion() ? 1.f : 0.f; }
        from = std::min(from, (int)widths.size() - 1);
        ease_toward(slide, 1.f, anim_k(18.f), 0.001f);
        auto seg_x = [&](int i) { float x = pad; for (int j = 0; j < i; j++) x += widths[j]; return x; };
        to = std::min(to, (int)widths.size() - 1);
        float ind_x = seg_x(from) + (seg_x(to) - seg_x(from)) * slide;
        float ind_w = widths[from] + (widths[to] - widths[from]) * slide;
        ImVec2 pa(sa.x + ind_x, sa.y + pad), pb(pa.x + ind_w, sa.y + sh - pad);
        bool dark = raw(c.dark);
        if (!dark) dl->AddRectFilled(pa + ImVec2(0, 1_dp), pb + ImVec2(0, 1.5_dp), col(t.shadow, 0.6f), 7_dp);
        dl->AddRectFilled(pa, pb, col(dark ? t.hover : t.surface), 7_dp);
        split.Merge(dl);
        subs_end = sa.x + subs_w;
    } else if (show_subs) {
        // too narrow for the segmented control: the current subtab with a list
        ImVec2 da(std::round(x), std::round(a.y + (h - sh) * 0.5f));
        float dw = std::min(drop_w, limit - bs - 8_dp - x);
        ImGui::SetCursorScreenPos(da);
        if (ImGui::InvisibleButton("##subdrop", ImVec2(dw, sh))) popup_toggle("##subs");
        bool hov = ImGui::IsItemHovered();
        if (hov && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) request_scope_menu(tab, tab->subs_[std::min(tab->active_, (int)tab->subs_.size() - 1)].get());
        bool open = popup_is_open("##subs");
        float hv = anim(ImGui::GetID("sdh"), hov ? 1.f : 0.f, 18.f);
        field_frame(dl, da, da + ImVec2(dw, sh), hv, open ? 1.f : 0.f, 9_dp);
        int cur = std::min(tab->active_, (int)tab->subs_.size() - 1);
        text_in(dl, c.body, c.fs - 0.5_dp, Box(da + ImVec2(12_dp, 0), da + ImVec2(dw - 26_dp, sh)), col(t.text), tab->subs_[cur]->label_.c_str());
        icon_centered(dl, ImVec2(da.x + dw - 15_dp, da.y + sh * 0.5f), 13_dp, col(mix(t.muted, t.text, hv)), open ? TS_ICON_CHEVRON_UP : TS_ICON_CHEVRON_DOWN);
        float pw = std::max(dw, 180_dp);
        if (begin_popup_anim("##subs", ImVec2(da.x, da.y + sh + 6_dp), pw, 5_dp, (float)tab->subs_.size() * 30_dp - 2_dp)) {
            for (size_t i = 0; i < tab->subs_.size(); i++) {
                ImGui::PushID((int)i);
                ImVec2 ra = ImGui::GetCursorScreenPos();
                const float rw = pw - 10_dp, rh = 28_dp;
                if (ImGui::InvisibleButton("##o", ImVec2(rw, rh))) { tab->active_ = (int)i; popup_close_current(); }
                ImDrawList* pdl = ImGui::GetWindowDrawList();
                float rhv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 22.f);
                bool sel = (int)i == cur;
                if (rhv > 0.f) pdl->AddRectFilled(ra, ra + ImVec2(rw, rh), col(t.hover, rhv * 0.7f), 6_dp);
                text_in(pdl, c.body, c.fs - 0.5_dp, Box(ra + ImVec2(10_dp, 0), ra + ImVec2(rw - 28_dp, rh)), col(sel ? t.accent_text : t.text), tab->subs_[i]->label_.c_str());
                if (sel) draw_check(pdl, ImVec2(ra.x + rw - 24_dp, ra.y + 6_dp), 16_dp, 1.f, col(t.accent_text), 1.75f);
                ImGui::PopID();
            }
            end_popup_anim();
        }
        subs_end = da.x + dw;
    }

    if (icon_button("##theme", tb, bs, raw(c.dark) ? TS_ICON_MOON : TS_ICON_SUN, raw(c.dark) ? ui_text("ui.to_light") : ui_text("ui.to_dark"))) c.dark.set(!raw(c.dark));

    // --- search: a field when there's room, otherwise an icon that expands while in use --------
    if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_F)) { c.search_open = true; c.search_focus = true; }
    if (!search_field && !searching) {
        char hint[64];
        snprintf(hint, sizeof hint, ui_text("ui.search_hint"), shortcut_mod());
        if (icon_button("##search_btn", ImVec2(limit - bs, tb.y), bs, TS_ICON_SEARCH, hint)) { c.search_open = true; c.search_focus = true; }
    } else {
        float left = expanded_search ? x0 : (show_subs ? subs_end + 12_dp : x);
        float sw = std::round(std::max(std::min(expanded_search ? 420_dp : 240_dp, limit - left), 60_dp));
        if (!expanded_search && !show_subs && c.search[0]) sw = std::round(std::max(limit - left, 60_dp));   // results: the field takes the free space
        ImVec2 sa(limit - sw, tb.y);
        ImGuiID sid = ImGui::GetID("##search");
        bool focused = ImGui::GetActiveID() == sid;
        float fa = anim(ImGui::GetID("search_focus"), focused ? 1.f : 0.f, 16.f);
        dl->AddRectFilled(sa, sa + ImVec2(sw, bs), col(t.raised), 9_dp);
        dl->AddRect(sa, sa + ImVec2(sw, bs), col(mix(t.border, t.accent, fa * 0.8f)), 9_dp);
        icon_centered(dl, ImVec2(sa.x + 17_dp, sa.y + bs * 0.5f), 15_dp, col(mix(t.faint, t.accent_text, fa)), TS_ICON_SEARCH);
        ImGui::SetCursorScreenPos(ImVec2(sa.x + 28_dp, text_top_for(c.body, c.fs, sa.y + bs * 0.5f) - 7_dp));   // cap-centred
        ImGui::SetNextItemWidth(std::max(10.f, sw - (c.search[0] ? 58_dp : 36_dp)));
        if (c.search_focus) { ImGui::SetKeyboardFocusHere(); c.search_focus = false; }
        push_text_colors(t.text, t.faint);
        ImGui::InputTextWithHint("##search", ui_text("ui.search_placeholder"), c.search, sizeof c.search);
        ImGui::PopStyleColor(2);
        bool active = ImGui::IsItemActive();
        if (active && ImGui::IsKeyPressed(ImGuiKey_Escape)) c.search[0] = 0;
        // keyboard: arrows pick a result, Enter opens its page
        if (c.search[0] && (active || !ImGui::GetIO().WantTextInput)) {
            if (ImGui::IsKeyPressed(ImGuiKey_DownArrow)) c.search_sel = std::min(c.search_sel + 1, std::max(0, c.search_count - 1));
            if (ImGui::IsKeyPressed(ImGuiKey_UpArrow)) c.search_sel = std::max(c.search_sel - 1, 0);
            if ((ImGui::IsKeyPressed(ImGuiKey_Enter) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter)) && c.search_sel < (int)c.search_items.size()) {
                jump_to(c.search_items[c.search_sel]);
                ImGui::ClearActiveID();
            }
        }
        if (!active && !ImGui::IsItemActivated() && !c.search[0]) c.search_open = false;
        if (!c.search[0] && !focused) {   // shortcut hint, when it fits beside the placeholder
            // macOS: the command symbol (a Lucide icon; Inter's subset has no U+2318) then F, as the
            // system writes shortcuts. Elsewhere: "Ctrl F"
            const float kfs = c.fs - 3_dp;
            char k[32];
            if (mac_keys()) snprintf(k, sizeof k, "F");
            else snprintf(k, sizeof k, "%s F", shortcut_mod());
            const float icon_w = mac_keys() ? 11_dp + 2_dp : 0.f;
            float kw = icon_w + text_w(c.body, kfs, k);
            ImVec2 ka(sa.x + sw - kw - 18_dp, sa.y + 8_dp), kb(sa.x + sw - 7_dp, sa.y + bs - 8_dp);
            if (ka.x > sa.x + 36_dp + text_w(c.body, c.fs, ui_text("ui.search_placeholder")) + 8_dp) {
                dl->AddRectFilled(ka, kb, col(t.hover), 5_dp);
                Box kbox = Box(ka, kb);
                Box inner = Box::at(ImVec2(std::round(kbox.center().x - kw * 0.5f), ka.y), ImVec2(kw, kb.y - ka.y));
                if (mac_keys()) icon_in(dl, inner.take_left(11_dp, 2_dp), 11_dp, col(t.muted), TS_ICON_COMMAND);
                text_in(dl, c.body, kfs, inner, col(t.muted), k);
            }
        }
        if (c.search[0]) {
            ImVec2 xb(sa.x + sw - 29_dp, sa.y + 5_dp);
            ImGui::SetCursorScreenPos(xb);
            if (ImGui::InvisibleButton("##clear", ImVec2(24_dp, 24_dp))) c.search[0] = 0;
            bool xh = ImGui::IsItemHovered();
            if (xh) dl->AddRectFilled(xb, xb + ImVec2(24_dp, 24_dp), col(t.hover), 6_dp);
            icon_centered(dl, xb + ImVec2(12_dp, 12_dp), 14_dp, col(xh ? t.text : t.faint), TS_ICON_X);
        }
    }
    if (c.last_search != c.search) { c.last_search = c.search; c.search_sel = 0; }

    dl->AddLine(ImVec2(a.x, a.y + h - 0.5f), ImVec2(a.x + w, a.y + h - 0.5f), col(t.border));
}

// ---------------------------------------------------------------------------------------------
// Menu window
// ---------------------------------------------------------------------------------------------
static void scale_window_tree(ImGuiWindow* w, ImVec2 center, float s) {
    for (ImGuiWindow* child : w->DC.ChildWindows) {
        scale_verts(child->DrawList, 0, center, s, true);
        scale_window_tree(child, center, s);
    }
}

static void draw_menu() {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImGuiIO& io = ImGui::GetIO();

    float target = c.open ? 1.f : 0.f;
    ease_toward(c.open_t, target, anim_k(16.f));
    if (c.open_t <= 0.f) return;
    // while an overlay is being dragged the menu gets out of the way so the grid is visible
    // driven by the grid's own fade (overlays_frame runs first), so one fades out as the other fades in
    float drag_fade = ease_out(c.grid_t);
    float e = ease_out(c.open_t);
    float a = e * (1.f - drag_fade);   // dragging an overlay: the menu fades out of the way, and back in on release

    c.sidebar_t = anim(ImHashStr("tessera_sidebar"), raw(c.sidebar_collapsed) ? 1.f : 0.f, 14.f);
    const float sw = std::round(210_dp + (68_dp - 210_dp) * c.sidebar_t);

    // size: a fraction of the display, so the menu keeps its proportions at any resolution
    // (never smaller than what its layout needs at the current scale)
    const ImVec2 min_px(std::round(620.f * c.scale), std::round(440.f * c.scale));
    ImVec2 ext = raw(c.menu_size);
    ImVec2 size = ext.x < 0.f ? c.opt.size * c.scale : ImVec2(ext.x / 10000.f * io.DisplaySize.x, ext.y / 10000.f * io.DisplaySize.y);
    size = ImVec2(std::round(std::max(size.x, min_px.x)), std::round(std::max(size.y, min_px.y)));
    size.x = std::min(size.x, io.DisplaySize.x);
    size.y = std::min(size.y, io.DisplaySize.y);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    // position: a fraction of the free space, so it lands in the same place at any resolution.
    // ImGui moves the window while it's dragged; we read it back and store the fraction.
    ImVec2 room(std::max(0.f, io.DisplaySize.x - size.x), std::max(0.f, io.DisplaySize.y - size.y));
    bool& moving = c.menu_moving;
    // while it's dragged, keep it on screen *before* Begin: Begin sets up the window's clipping
    // from its position, so clamping afterwards drew the menu clipped away (only its shadow showed)
    if (ImGuiWindow* mw = ImGui::FindWindowByName("##tessera"))
        if (GImGui->MovingWindow && GImGui->MovingWindow->RootWindow == mw) {
            ImVec2 cp(clampf(mw->Pos.x, 0.f, room.x), clampf(mw->Pos.y, 0.f, room.y));
            if (cp.x != mw->Pos.x || cp.y != mw->Pos.y) ImGui::SetWindowPos(mw, cp);
        }
    if (!moving) {
        ImVec2 n = raw(c.menu_pos);
        ImVec2 want = n.x < 0.f ? room * 0.5f : ImVec2(n.x / 10000.f * room.x, n.y / 10000.f * room.y);
        ImGui::SetNextWindowPos(ImVec2(std::round(want.x), std::round(want.y)), ImGuiCond_Always);
    }
    push_panel_fade(a);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings;
    // A click on the menu focuses it at the end of the frame, which would raise it above a popup
    // that already put itself on top this frame: the popup vanished for one frame (a flicker) when
    // closed by clicking elsewhere. Popups are separate windows, so keep the menu from rising.
    if (popups_visible()) flags |= ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (!c.open || c.dragging) flags |= ImGuiWindowFlags_NoInputs;
    ImGui::Begin("##tessera", nullptr, flags);
    c.in_menu = true;
    ImGui::PopStyleVar();
    ImVec2 wp = ImGui::GetWindowPos();
    moving = GImGui->MovingWindow && GImGui->MovingWindow->RootWindow == ImGui::GetCurrentWindow();
    if (moving) {
        raw(c.menu_pos) = ImVec2(room.x > 0.f ? std::round(wp.x / room.x * 10000.f) : 0.f, room.y > 0.f ? std::round(wp.y / room.y * 10000.f) : 0.f);
    }
    wp = ImVec2(std::round(wp.x), std::round(wp.y));
    ImVec2 ws = ImGui::GetWindowSize();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    int dl_vtx0 = dl->VtxBuffer.Size, bg_vtx0 = bg->VtxBuffer.Size;

    // the base: shadow, page and sidebar side by side (never stacked, so it fades evenly) and the edges
    draw_shadow(bg, wp, wp + ws, 12_dp, 1.f);
    dl->AddRectFilled(ImVec2(wp.x + sw, wp.y), wp + ws, panel_col(t.bg), 12_dp, TS_ROUND_RIGHT);
    dl->AddRectFilled(wp, ImVec2(wp.x + sw, wp.y + ws.y), panel_col(t.sidebar), 12_dp, TS_ROUND_LEFT);
    dl->AddLine(ImVec2(wp.x + sw - 0.5f, wp.y), ImVec2(wp.x + sw - 0.5f, wp.y + ws.y), panel_col(t.border));

    draw_sidebar(dl, wp, ws, sw);
    ImVec2 ca(wp.x + sw, wp.y);
    float cw = ws.x - sw;
    draw_topbar(dl, ca, cw);
    scope_menu_frame();

    // resizing: the bottom-right corner and the right and bottom edges. Checked before the content so
    // its scrollbar never gets the press first. Hit-tested by hand, since
    // the scrolling content (a child window) covers the corner; the stored size is at 100% scale.
    {
        ImGuiID rid = ImGui::GetID("##resize");
        ImVec2 m = io.MousePos, br = wp + ws;
        const float edge = 7_dp, corner = 22_dp;
        bool inside = m.x >= wp.x && m.y >= wp.y && m.x < br.x && m.y < br.y;
        bool menu_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        bool free = ImGui::GetActiveID() == 0 || ImGui::GetActiveID() == rid;
        int& axes = c.resize_axes;   // 1 = width, 2 = height while dragging
        int hover = 0;
        if (inside && menu_hovered && free && c.open && !c.dragging) {
            if (m.x > br.x - corner && m.y > br.y - corner) hover = 3;
            else if (m.x > br.x - edge && m.y > wp.y + 62_dp) hover = 1;
            else if (m.y > br.y - edge && m.x > wp.x + sw) hover = 2;
        }
        bool active = ImGui::GetActiveID() == rid;
        if (hover && !active && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ImGui::SetActiveID(rid, ImGui::GetCurrentWindow());   // nothing else (or window moving) takes the press
            axes = hover;
            active = true;
            c.resize_px = ws;
        }
        if (active) {
            ImGui::KeepAliveID(rid);   // no widget owns this id, so keep it from being cleared
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                ImVec2& ns = c.resize_px;   // unrounded, so slow drags add up
                if (axes & 1) ns.x += io.MouseDelta.x;
                if (axes & 2) ns.y += io.MouseDelta.y;
                ImVec2 disp(std::max(1.f, io.DisplaySize.x), std::max(1.f, io.DisplaySize.y));
                ns = ImVec2(clampf(ns.x, min_px.x, disp.x), clampf(ns.y, min_px.y, disp.y));
                raw(c.menu_size) = ImVec2(ns.x / disp.x * 10000.f, ns.y / disp.y * 10000.f);
                // the top-left corner stays put: re-express the position against the new free space
                ImVec2 nroom(std::max(0.f, disp.x - ns.x), std::max(0.f, disp.y - ns.y));
                raw(c.menu_pos) = ImVec2(nroom.x > 0.f ? std::round(saturate(wp.x / nroom.x) * 10000.f) : 0.f, nroom.y > 0.f ? std::round(saturate(wp.y / nroom.y) * 10000.f) : 0.f);
            } else {
                ImGui::ClearActiveID();
                fire_changed(c.menu_size.setting());
                active = false;
            }
        }
        int cursor = active ? axes : hover;
        if (cursor == 3) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
        else if (cursor == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        else if (cursor == 2) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        float ga = anim(rid, cursor == 3 ? 1.f : 0.f, 16.f);
        for (int i = 0; i < 3; i++)
            for (int j = 0; j <= i; j++)
                dl->AddCircleFilled(ImVec2(br.x - 6_dp - (i - j) * 4_dp, br.y - 6_dp - j * 4_dp), 1_dp + 0.4_dp * ga, col(mix(t.faint, t.accent, ga), 0.5f + 0.5f * ga));
        // an accent line along the edge being hovered or dragged
        float ex = anim(rid ^ 1u, (cursor & 1) ? 1.f : 0.f, 16.f), ey = anim(rid ^ 2u, (cursor & 2) ? 1.f : 0.f, 16.f);
        if (ex > 0.01f) dl->AddLine(ImVec2(br.x - 1.f, wp.y + 14_dp), ImVec2(br.x - 1.f, br.y - 14_dp), col(t.accent, 0.8f * ex), 2_dp);
        if (ey > 0.01f) dl->AddLine(ImVec2(wp.x + sw + 14_dp, br.y - 1.f), ImVec2(br.x - 14_dp, br.y - 1.f), col(t.accent, 0.8f * ey), 2_dp);
    }

    // content fades/slides in when the page changes
    const void*& last_page = c.last_page;
    const void* page = c.search[0] ? (const void*)&c.search : (c.active_tab && !c.active_tab->subs_.empty() ? (const void*)c.active_tab->subs_[std::min(c.active_tab->active_, (int)c.active_tab->subs_.size() - 1)].get() : nullptr);
    ImGuiID page_anim = ImHashStr("tessera_page");
    if (page != last_page) { c.anims[page_anim] = 0.f; last_page = page; }
    float pt = anim(page_anim, 1.f, 12.f);

    ImGui::SetCursorScreenPos(ImVec2(ca.x, wp.y + 62_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20_dp, 18_dp));
    push_fade(0.25f + 0.75f * ease_out(pt));   // the page fades in when it changes
    // the content stops short of the right and bottom edges, leaving them to the resize handles
    ImGui::BeginChild("##content", ImVec2(cw - 8_dp, ws.y - 62_dp - 6_dp), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(motion_px((1.f - ease_out(pt)) * 6_dp)));
    draw_content(ImGui::GetContentRegionAvail().x);
    ImGui::Dummy(ImVec2(1, 4_dp));
    float sy = ImGui::GetScrollY(), smax = ImGui::GetScrollMaxY();
    ImGui::EndChild();
    pop_fade();
    ImGui::PopStyleVar();

    // soft edges when the page scrolls
    ImVec2 c0(ca.x + 1.f, wp.y + 62_dp), c1(ca.x + cw - 8_dp, wp.y + ws.y - 1.f);
    ImU32 clear = col(with_alpha(t.bg, 0.f));
    float top_a = saturate(sy / 24_dp), bot_a = saturate((smax - sy) / 24_dp);
    if (top_a > 0.f) dl->AddRectFilledMultiColor(c0, ImVec2(c1.x, c0.y + 18_dp), col(t.bg, top_a), col(t.bg, top_a), clear, clear);
    if (bot_a > 0.f) dl->AddRectFilledMultiColor(ImVec2(c0.x, c1.y - 22_dp), c1, clear, clear, col(t.bg, bot_a), col(t.bg, bot_a));

    dl->AddRect(wp, wp + ws, panel_col(t.border), 12_dp);

    // open / close: the whole window scales up slightly from its centre as it fades in
    float sc = reduced_motion() ? 1.f : 0.965f + 0.035f * e;
    if (sc < 0.9995f) {
        ImVec2 ctr = wp + ws * 0.5f;
        scale_verts(dl, dl_vtx0, ctr, sc, true);
        scale_verts(bg, bg_vtx0, ctr, sc, false);
        scale_window_tree(ImGui::GetCurrentWindow(), ctr, sc);
    }
    c.in_menu = false;
    ImGui::End();
    pop_fade();
}

void shell::render() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    c.dt = std::min(std::max(io.DeltaTime, 1e-5f), kMaxDt);
    c.time += std::max(io.DeltaTime, 0.f);
    c.render_frame = ImGui::GetFrameCount();
    c.fade = c.panel = 1.f;
    c.fade_stack.clear();
    // scale changes apply once the mouse is released, so a slider doesn't move under the cursor
    float want = clampf(raw(c.scale_pct) / 100.f, 0.75f, 2.f);
    if (want != c.scale && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        // the menu grows and shrinks with the interface, keeping its share of the screen per scale step.
        // Not on the first frame: that just adopts the saved scale, which the saved size was made at
        ImVec2 ext = raw(c.menu_size);
        if (ext.x > 0.f && !c.first_frame) raw(c.menu_size) = ImVec2(std::min(10000.f, ext.x * want / c.scale), std::min(10000.f, ext.y * want / c.scale));
        c.scale = want;
        popups_close_all();
    }
    g_dp = c.scale;
    c.fs = std::round(c.opt.font_size * c.scale * 2.f) * 0.5f;
    if (c.first_frame) {
        c.first_frame = false;
        overlays_poll(false);   // binds declared in code: registered before saved values load
        config_first_frame();
        overlays_poll(true);    // binds that came with the config
        history_init();
    } else {
        overlays_poll(true);
    }
    if (!c.active_tab) c.active_tab = c.settings_tab;
    if (c.flash_t > 0.f) c.flash_t = std::max(0.f, c.flash_t - c.dt);

    bool was_open = c.open;
    if (!c.capture_id && detail::key_pressed(c.menu_key.setting())) c.open = !c.open;
    if (was_open && !c.open) popups_close_all();
    process_keybinds();
    value_binds_frame();
    bool typing = io.WantTextInput;
    if (c.open && !typing) {
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
            if (!c.config_name.empty()) config::save(c.config_name);
            else { notify(ui_text("ui.no_config_to_save"), ui_text("ui.no_config_to_save_body"), Toast::Warning); select("settings"); }
        }
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_Repeat)) undo();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_Repeat) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_Repeat)) redo();
    }

    apply_palettes_to_theme();
    c.theme = lerp(c.theme, c.target, anim_k(16.f));
    {   // settled: snap, so needs_frame() can go quiet (a rainbow accent keeps it moving)
        const ImVec4* a = &c.theme.bg; const ImVec4* b = &c.target.bg;
        float d = 0.f;
        for (size_t i = 0; i < sizeof(Theme) / sizeof(ImVec4); i++) d = std::max(d, std::max(std::max(std::fabs(a[i].x - b[i].x), std::fabs(a[i].y - b[i].y)), std::max(std::fabs(a[i].z - b[i].z), std::fabs(a[i].w - b[i].w))));
        if (d < 0.002f) c.theme = c.target;
        else keep_animating();
    }

    if (c.body) ImGui::PushFont(c.body, c.fs);
    // ImGui rasterises a font at the density it was last pushed with. The bold face is drawn
    // without being pushed, so give it the body's density (2x on Retina), or it renders blurry.
    if (c.bold && c.body) c.bold->CurrentRasterizerDensity = c.body->CurrentRasterizerDensity;
    push_style();
    c.in_render = true;
    overlays_frame();
    draw_menu();
    toasts_frame();
    tips_frame();
    config_frame();
    history_frame();
    c.in_render = false;
    pop_style();
    if (c.body) ImGui::PopFont();
}

} // namespace ts
