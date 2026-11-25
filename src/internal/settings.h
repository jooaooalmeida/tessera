// Tessera internals: values and the settings store. Not part of the public API.
#pragma once

namespace ts {

// ---------------------------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------------------------
struct Value {
    Kind kind = Kind::Bool;
    bool b = false; int i = 0; float f = 0.f; ImVec4 c; Keybind k; uint64_t m = 0; std::string s; ImVec2 v;
    std::vector<std::string> l;
    Curve cv = Curve(std::initializer_list<ImVec2>{});   // empty: only curve values fill it (no allocation for the rest)
    Gradient gr = Gradient(std::initializer_list<Gradient::Stop>{});   // the same for gradients
    void* ptr();
};
bool same_value(const Value& a, const Value& b);
std::string value_to_text(const Value& v);
bool value_from_text(Kind kind, const char* text, Value& out);
// sorted, inside the unit square, ends at x = 0 and 1, points at least 0.01 apart, at most kMaxPoints
void normalize_curve(Curve& c);
std::string gradient_text(const Gradient& g);   // "0:#FF0000FF; 1:#10B981FF"

// A user-defined "key -> value" bind on a setting (hold Alt: FOV = 10, press K: next option).
enum VbAction : uint8_t { VB_Hold = 0, VB_Toggle = 1, VB_Cycle = 2 };
struct ValueBind {
    Keybind key;
    uint8_t action = VB_Hold;
    Value value;
    bool latched = false;   // toggle state (runtime)
    bool active = false;    // holding its value this frame (runtime)
};

// Animated colours: mode 0 static, 1 rainbow, 2 pulse (base <-> second colour), 3 gradient.
struct ColorFx { int mode = 0; float speed = 1.f; ImVec4 c2 = ImVec4(1, 1, 1, 1); bool has_c2 = false; };

// ---------------------------------------------------------------------------------------------
// Settings store
// ---------------------------------------------------------------------------------------------
struct Setting {
    std::string path;
    uint32_t key = 0;          // 21-bit hash of path, used by the config codec
    Kind kind = Kind::Bool;
    bool local = false;        // per-machine (not in shared configs)
    bool theme = false;        // part of a theme file
    bool history = true;       // undoable
    bool transient = false;    // runtime state only: never saved, loaded or reset by configs (host-controlled overlays)
    int index = 0;             // position in the store (undo shadow)

    Value cur, def;
    void* external = nullptr;
    std::vector<std::function<void()>> on_change;
    bool latch = false;        // keybind toggle state (runtime)
    bool loaded = false;       // local value already applied from disk at init
    Row* owner = nullptr;     // widget showing it (labels for undo toasts)
    const char* role = nullptr;// "colour" / "key" for attachments

    // companions: colour animation and value binds, stored as compact text
    Setting* fx = nullptr;
    Setting* vb = nullptr;
    std::string fx_cache; ColorFx fxp;
    std::string vb_cache; std::vector<ValueBind> vbinds;
    bool overridden = false;   // a value bind is holding a temporary value
    Value saved;               // the real value while overridden
    Value applied;             // the value of the bind that is holding it
    bool user_edit = false;    // edited on its widget while overridden: kept when the key is released
    int changed_seq = -1;      // render_seq when it last changed (Var::changed)

    void* ptr();
    bool is_default();
    void reset();
    Value stored();            // the value configs and undo see (ignores temporary overrides)
};

uint32_t path_key(std::string_view path);
Setting* make_setting(const std::string& path, Kind kind);
void fire_changed(Setting* s);
Value get_value(Setting* s);
void set_value(Setting* s, const Value& v);
// set the value configs and undo see: under a value bind it waits in `saved` until the key is released
void store_value(Setting* s, const Value& v);
// does the stored value equal v (compared in place, no copies)
bool stored_equals(Setting* s, const Value& v);
// clamp a value to what its widget allows (slider range, option count, ...)
void clamp_value(Setting* s, Value& v);
void sanitize(Setting* s);
std::string setting_label(Setting* s);
const ColorFx& color_fx(Setting* s);
void set_color_fx(Setting* s, const ColorFx& fx);
ImVec4 fx_second_color(Setting* s);   // second stop of a pulse / gradient (derived until the user sets one)

} // namespace ts
