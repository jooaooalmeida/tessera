// Tessera JSON layouts (and JSON language files). The only file that includes nlohmann/json
// (it is heavy to compile).
#include "internal.h"

#include <algorithm>
#include <fstream>
#include <sstream>

#ifdef TESSERA_JSON
#include "nlohmann/json.hpp"
#endif

namespace ts {

namespace {
struct IconName { const char* name; unsigned int cp; };
const IconName kIcons[] = {
#include "fonts/icon_names.inc"
};

std::string utf8(unsigned int cp) {
    std::string s;
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
    else { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    return s;
}
} // namespace

std::string icon(std::string_view name) {
    auto it = std::lower_bound(std::begin(kIcons), std::end(kIcons), name, [](const IconName& a, std::string_view b) { return std::string_view(a.name) < b; });
    if (it == std::end(kIcons) || std::string_view(it->name) != name) return {};
    return utf8(it->cp);
}

void on_action(std::string_view name, std::function<void()> fn) { ctx().actions[std::string(name)] = std::move(fn); }

#ifdef TESSERA_JSON
using json = nlohmann::json;

static void flatten(const json& j, const std::string& prefix, std::unordered_map<std::string, std::string>& out) {
    for (auto it = j.begin(); it != j.end(); ++it) {
        // "_" names the object itself: { "aim": { "_": "Zielen", "general": { ... } } }
        std::string key = it.key() == "_" ? prefix : prefix.empty() ? it.key() : prefix + "." + it.key();
        if (it->is_object()) flatten(*it, key, out);
        else if (it->is_string()) out[key] = it->get<std::string>();
        else if (it->is_array()) {   // option lists may be written as arrays
            std::string joined;
            for (auto& x : *it) if (x.is_string()) joined += (joined.empty() ? "" : " | ") + x.get<std::string>();
            out[key] = joined;
        }
    }
}

bool parse_language_json(std::string_view text, std::unordered_map<std::string, std::string>& out, std::string* error) {
    try {
        json root = json::parse(text.begin(), text.end(), nullptr, true, true);
        if (!root.is_object()) { if (error) *error = "expected a JSON object"; return false; }
        flatten(root, "", out);
        return true;
    } catch (const std::exception& e) {
        if (error) *error = e.what();
        return false;
    }
}

static ImVec4 parse_color(const json& j, ImVec4 fallback) {
    if (j.is_string()) {
        std::string s = j.get<std::string>();
        if (!s.empty() && s[0] == '#') s.erase(0, 1);
        if (s.size() != 6 && s.size() != 8) return fallback;
        unsigned long v = std::stoul(s, nullptr, 16);
        if (s.size() == 6) v = (v << 8) | 0xFF;
        return ImVec4(((v >> 24) & 0xFF) / 255.f, ((v >> 16) & 0xFF) / 255.f, ((v >> 8) & 0xFF) / 255.f, (v & 0xFF) / 255.f);
    }
    if (j.is_array() && j.size() >= 3) return ImVec4(j[0].get<float>(), j[1].get<float>(), j[2].get<float>(), j.size() > 3 ? j[3].get<float>() : 1.f);
    return fallback;
}

// "F", "M4", "Ctrl+Shift+P"
static ImGuiKeyChord parse_key(const std::string& text) {
    if (text.empty() || text == "none") return ImGuiKey_None;
    int mods = 0;
    std::string name = text;
    size_t plus;
    while ((plus = name.find('+')) != std::string::npos && plus + 1 < name.size()) {
        std::string m = name.substr(0, plus);
        if (m == "Ctrl") mods |= ImGuiMod_Ctrl;
        else if (m == "Shift") mods |= ImGuiMod_Shift;
        else if (m == "Alt") mods |= ImGuiMod_Alt;
        else if (m == "Super" || m == "Cmd") mods |= ImGuiMod_Super;
        else break;
        name = name.substr(plus + 1);
    }
    struct { const char* n; ImGuiKey k; } alias[] = {{"M1", ImGuiKey_MouseLeft}, {"M2", ImGuiKey_MouseRight}, {"M3", ImGuiKey_MouseMiddle},
                                                    {"M4", ImGuiKey_MouseX1}, {"M5", ImGuiKey_MouseX2}};
    for (auto& a : alias) if (name == a.n) return mods | a.k;
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; k++)
        if (name == ImGui::GetKeyName((ImGuiKey)k)) return mods | k;
    return ImGuiKey_None;
}

static BindMode parse_mode(const std::string& m) { return m == "toggle" ? BindMode::Toggle : m == "always" ? BindMode::Always : BindMode::Hold; }

static void parse_keybind(const json& j, ImGuiKeyChord& key, BindMode& mode) {
    if (j.is_string()) key = parse_key(j.get<std::string>());
    else if (j.is_object()) { key = parse_key(j.value("key", "")); mode = parse_mode(j.value("mode", "hold")); }
}

static std::vector<std::string> parse_options(const json& j) {
    std::vector<std::string> o;
    if (j.contains("options")) for (auto& x : j["options"]) o.push_back(x.get<std::string>());
    return o;
}

// "enabled_if": "misc.general.crosshair" (or "!path"): follows another toggle
static std::function<bool()> condition(const std::string& expr) {
    bool neg = !expr.empty() && expr[0] == '!';
    std::string path = neg ? expr.substr(1) : expr;
    return [path, neg, s = (Setting*)nullptr]() mutable {
        if (!s) s = detail::lookup(path, Kind::Bool);
        bool v = s && *(bool*)s->ptr();
        return neg ? !v : v;
    };
}

template <class T> static void common(Ref<T> r, const json& j) {
    if (j.contains("tooltip")) r.tooltip(j["tooltip"].get<std::string>());
    if (j.contains("badge")) r.badge(j["badge"].get<std::string>());
    if (j.value("local", false)) r.local();
    if (j.contains("visible_if")) r.visible_if(condition(j["visible_if"].get<std::string>()));
    if (j.contains("enabled_if")) r.enabled_if(condition(j["enabled_if"].get<std::string>()), j.value("reason", ""));
}

template <class T> static void hotkey(Ref<T> r, const json& j) {
    if (!j.contains("hotkey") || !j["hotkey"].is_object()) return;
    const json& h = j["hotkey"];
    ImGuiKeyChord k = ImGuiKey_None;
    BindMode m = BindMode::Hold;
    parse_keybind(h, k, m);
    if (h.contains("value")) r.hotkey(k, h["value"].get<T>(), m);
}

static void build_item(Group& g, const json& j) {
    std::string type = j.value("type", "");
    std::string id = j.value("id", "");
    std::string label = j.value("label", id);
    std::string fmt = j.value("format", "");
    if (type == "toggle" || type == "checkbox") {
        auto r = type == "toggle" ? g.toggle(id, label, j.value("default", false)) : g.checkbox(id, label, j.value("default", false));
        if (j.contains("color")) r.color(parse_color(j["color"], ImVec4(0.063f, 0.725f, 0.506f, 1.f)), j.value("alpha", true));
        if (j.contains("keybind")) { ImGuiKeyChord k = ImGuiKey_None; BindMode m = BindMode::Hold; parse_keybind(j["keybind"], k, m); r.keybind(k, m); }
        common(r, j);
        hotkey(r, j);
    } else if (type == "slider") {
        bool is_int = j.value("int", false) || (j.contains("min") && j["min"].is_number_integer() && j.contains("max") && j["max"].is_number_integer() && (!j.contains("default") || j["default"].is_number_integer()) && fmt.find('f') == std::string::npos);
        if (is_int) { auto r = g.slider(id, label, j.value("min", 0), j.value("max", 100), j.value("default", 0), fmt.empty() ? "%d" : fmt.c_str()); common(r, j); hotkey(r, j); }
        else { auto r = g.slider(id, label, j.value("min", 0.f), j.value("max", 1.f), j.value("default", 0.f), fmt.empty() ? "%.1f" : fmt.c_str()); common(r, j); hotkey(r, j); }
    } else if (type == "range") {
        float lo = j.value("min", 0.f), hi = j.value("max", 1.f);
        if (j.contains("default") && j["default"].is_array()) { lo = j["default"][0].get<float>(); hi = j["default"][1].get<float>(); }
        common(g.range(id, label, j.value("min", 0.f), j.value("max", 1.f), lo, hi, fmt.empty() ? "%.0f" : fmt.c_str()), j);
    } else if (type == "combo") {
        auto r = g.combo(id, label, parse_options(j), j.value("default", 0)); common(r, j); hotkey(r, j);
    } else if (type == "segmented") {
        auto r = g.segmented(id, label, parse_options(j), j.value("default", 0)); common(r, j); hotkey(r, j);
    } else if (type == "multi") {
        uint64_t def = 0;
        if (j.contains("default")) {
            if (j["default"].is_array()) for (auto& x : j["default"]) def |= 1ull << x.get<int>();
            else def = j["default"].get<uint64_t>();
        }
        common(g.multi(id, label, parse_options(j), def), j);
    } else if (type == "select") {
        auto r = g.select(id, label, parse_options(j), j.value("default", 0), j.value("rows", 4)); common(r, j); hotkey(r, j);
    } else if (type == "color") {
        common(g.color(id, label, parse_color(j.value("default", json("#FFFFFFFF")), ImVec4(1, 1, 1, 1)), j.value("alpha", true)), j);
    } else if (type == "keybind") {
        ImGuiKeyChord k = ImGuiKey_None; BindMode m = BindMode::Hold;
        if (j.contains("default")) parse_keybind(j["default"], k, m);
        if (j.contains("mode")) m = parse_mode(j["mode"].get<std::string>());
        common(g.keybind(id, label, k, m), j);
    } else if (type == "input") {
        common(g.input(id, label, j.value("default", ""), j.value("hint", "")), j);
    } else if (type == "list") {
        std::vector<std::string> def;
        if (j.contains("default")) for (auto& x : j["default"]) def.push_back(x.get<std::string>());
        common(g.list(id, label, def, j.value("hint", "")), j);
    } else if (type == "curve") {
        // "default": [[0, 0], [0.3, 0.6], [1, 1]] (points) or [x1, y1, x2, y2] (a CSS cubic bezier)
        Curve def = Curve::from_bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f));
        if (j.contains("default") && j["default"].is_array()) {
            const json& d = j["default"];
            if (d.size() == 4 && d[0].is_number())
                def = Curve::from_bezier(ImVec4(d[0].get<float>(), d[1].get<float>(), d[2].get<float>(), d[3].get<float>()));
            else if (d.size() >= 2 && d[0].is_array()) {
                def.points.clear();
                for (auto& q : d) def.points.push_back(ImVec2(q.at(0).get<float>(), q.at(1).get<float>()));
            }
        }
        common(g.curve(id, label, def), j);
    } else if (type == "button") {
        std::string action = j.value("action", "");
        std::string ic = j.contains("icon") ? icon(j["icon"].get<std::string>()) : "";
        g.button(label, [action] {
            auto it = ctx().actions.find(action);
            if (it != ctx().actions.end()) it->second();
            else notify("No action", "Nothing is registered as \"" + action + "\"", Toast::Warning);
        }, nullptr, j.value("primary", false));
        g.items_.back()->icon = ic;
        if (j.contains("tooltip")) g.items_.back()->tooltip = g.items_.back()->tooltip_src = j["tooltip"].get<std::string>();
    } else if (type == "text") {
        g.text(j.value("text", label));
    } else if (type == "separator") {
        g.separator();
    } else {
        throw std::runtime_error("unknown item type \"" + type + "\"");
    }
}

static void build_groups(Subtab& sub, const json& groups) {
    for (auto& gj : groups) {
        Group& g = sub.group(gj.value("name", ""), gj.value("column", -1));
        // "toggle": true or { "id": "...", "default": true } puts a switch in the card header
        if (gj.contains("toggle")) {
            const json& t = gj["toggle"];
            if (t.is_boolean() && t.get<bool>()) g.header_toggle("enabled", true);
            else if (t.is_object()) g.header_toggle(t.value("id", "enabled"), t.value("default", true));
        }
        if (gj.contains("items")) for (auto& ij : gj["items"]) build_item(g, ij);
    }
}

// What existed before a layout started building, so a layout that fails halfway can be undone
// instead of leaving half its tabs behind.
struct LayoutMark {
    size_t tabs = 0, settings = 0;
    std::vector<std::pair<Tab*, size_t>> subs;
    std::vector<std::pair<Subtab*, size_t>> groups;
    std::vector<std::pair<Group*, size_t>> items;
    // a layout may re-use an existing id: make_ref then rewrites that setting (value, default,
    // owner, local flag, companions), so all of it is kept to put back
    struct Saved { Item* owner; Value value, def; bool local; Setting* fx; Setting* vb; size_t on_change; };
    std::vector<Saved> saved;
    std::vector<std::pair<Group*, Setting*>> headers;
};

static LayoutMark mark_layout() {
    Context& c = ctx();
    LayoutMark m;
    m.tabs = c.tabs.size();
    m.settings = c.settings.size();
    for (Setting& s : c.settings) m.saved.push_back({s.owner, s.stored(), s.def, s.local, s.fx, s.vb, s.on_change.size()});
    for (auto& t : c.tabs) {
        m.subs.push_back({t.get(), t->subs_.size()});
        for (auto& sub : t->subs_) {
            m.groups.push_back({sub.get(), sub->groups_.size()});
            for (auto& g : sub->groups_) { m.items.push_back({g.get(), g->items_.size()}); m.headers.push_back({g.get(), g->header_}); }
        }
    }
    return m;
}

static void rollback_layout(const LayoutMark& m) {
    Context& c = ctx();
    for (auto& [g, n] : m.items) g->items_.resize(n);
    for (auto& [g, h] : m.headers) g->header_ = h;
    for (auto& [sub, n] : m.groups) sub->groups_.resize(n);
    for (auto& [t, n] : m.subs) t->subs_.resize(n);
    // tabs are kept with Settings last: drop the new ones, wherever they sit
    std::vector<Tab*> keep;
    for (auto& [t, n] : m.subs) keep.push_back(t);
    for (auto it = c.tabs.begin(); it != c.tabs.end();) {
        if (std::find(keep.begin(), keep.end(), it->get()) != keep.end()) { ++it; continue; }
        if (c.active_tab == it->get()) c.active_tab = nullptr;
        it = c.tabs.erase(it);
    }
    for (size_t i = 0; i < m.saved.size(); i++) {
        Setting& s = c.settings[i];
        const LayoutMark::Saved& v = m.saved[i];
        s.owner = v.owner; s.def = v.def; s.local = v.local; s.fx = v.fx; s.vb = v.vb;
        s.on_change.resize(v.on_change);
        if (!stored_equals(&s, v.value)) store_value(&s, v.value);
    }
    while (c.settings.size() > m.settings) {
        Setting& s = c.settings.back();
        c.by_path.erase(s.path);
        auto k = c.by_key.find(s.key);
        if (k != c.by_key.end() && k->second == &s) c.by_key.erase(k);
        c.settings.pop_back();
    }
    if (c.shadow.size() > c.settings.size()) c.shadow.resize(c.settings.size());
    if (!c.active_tab && !c.tabs.empty()) c.active_tab = c.tabs.front().get();
}

bool load_layout(std::string_view text, std::string* error) {
    LayoutMark mark = mark_layout();
    try {
        json root = json::parse(text.begin(), text.end(), nullptr, true, true);   // comments allowed
        for (auto& tj : root.at("tabs")) {
            std::string ic = tj.contains("icon") ? icon(tj["icon"].get<std::string>()) : "";
            Tab& t = tab(tj.at("name").get<std::string>(), ic.empty() ? nullptr : ic.c_str());
            if (tj.contains("badge")) t.badge(tj["badge"].get<std::string>());
            if (tj.contains("subtabs")) for (auto& sj : tj["subtabs"]) build_groups(t.subtab(sj.at("name").get<std::string>()), sj.value("groups", json::array()));
            if (tj.contains("groups")) { if (t.subs_.empty()) t.group("", -1); build_groups(*t.subs_.front(), tj["groups"]); t.subs_.front()->groups_.erase(std::remove_if(t.subs_.front()->groups_.begin(), t.subs_.front()->groups_.end(), [](auto& g) { return g->name_.empty() && g->items_.empty(); }), t.subs_.front()->groups_.end()); }
        }
        if (!ctx().lang.empty()) apply_language();
        return true;
    } catch (const std::exception& e) {
        rollback_layout(mark);
        if (error) *error = e.what();
        return false;
    }
}
#else
bool load_layout(std::string_view, std::string* error) { if (error) *error = "JSON layouts need TESSERA_JSON (built without it)"; return false; }
bool parse_language_json(std::string_view, std::unordered_map<std::string, std::string>&, std::string* error) {
    if (error) *error = "JSON language files need TESSERA_JSON; use the key = text format";
    return false;
}
#endif

bool load_layout_file(const char* path, std::string* error) {
    std::ifstream f(path);
    if (!f) { if (error) *error = std::string("can't open ") + path; return false; }
    std::stringstream ss;
    ss << f.rdbuf();
    return load_layout(ss.str(), error);
}

} // namespace ts
