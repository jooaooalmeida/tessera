#pragma once
// Tessera core: the vocabulary types every module shares (values, handles to settings, boxes).
// Everything else lives in a module namespace: ts::shell, ts::style, ts::ui, ts::component...
#include "imgui.h"
#include "icons.h"

#include <cfloat>
#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#define TESSERA_VERSION "0.3.0"
// Bumped when the public API's shape changes (tools/render_diff builds against several levels).
#define TESSERA_API_LEVEL 3

namespace ts {

// ---------------------------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------------------------
enum class BindMode : uint8_t { Hold = 0, Toggle = 1, Always = 2 };

// A key plus optional modifiers that must be held with it (ImGuiMod_Ctrl | ImGuiMod_Shift | ...).
// Build one from a chord: Keybind(ImGuiMod_Ctrl | ImGuiKey_P, BindMode::Toggle).
struct Keybind {
    ImGuiKey key = ImGuiKey_None;
    BindMode mode = BindMode::Hold;
    int mods = 0;
    Keybind() = default;
    Keybind(ImGuiKey k, BindMode m = BindMode::Hold, int md = 0) : key(k), mode(m), mods(md) {}
    Keybind(ImGuiKeyChord chord, BindMode m) : key((ImGuiKey)(chord & ~ImGuiMod_Mask_)), mode(m), mods(chord & ImGuiMod_Mask_) {}
    bool operator==(const Keybind& o) const { return key == o.key && mode == o.mode && mods == o.mods; }
    bool operator!=(const Keybind& o) const { return !(*this == o); }
};

// A smoothing / easing curve: points from x = 0 to x = 1 (y in 0..1), joined by a smooth line that
// passes through every point and never overshoots them (monotone cubic), so it stays a valid easing
// however the points are placed. The first and last point sit at x = 0 and x = 1. Up to 16 points.
//   float k = curve.eval(t);           // t in 0..1
struct Curve {
    static constexpr int kMaxPoints = 16;
    std::vector<ImVec2> points;
    Curve() : points{ImVec2(0, 0), ImVec2(1, 1)} {}
    Curve(std::initializer_list<ImVec2> p) : points(p) {}
    // Points along a CSS-style cubic bezier (x1, y1, x2, y2), e.g. ease = (0.25, 0.1, 0.25, 1).
    static Curve from_bezier(ImVec4 cubic, int inner_points = 3);
    float eval(float x) const;
    // Make it valid: sorted, inside the unit square, ends at x = 0 and 1, points at least 0.01 apart, at most kMaxPoints.
    void normalize();
    bool operator==(const Curve& o) const {
        if (points.size() != o.points.size()) return false;
        for (size_t i = 0; i < points.size(); i++) if (points[i].x != o.points[i].x || points[i].y != o.points[i].y) return false;
        return true;
    }
    bool operator!=(const Curve& o) const { return !(*this == o); }
};

// A colour gradient: stops along 0..1, each a position and a colour, blended in between. Up to 8 stops.
//   ImVec4 c = health.eval(hp / 100.f);   // red at 0, green at 1
struct Gradient {
    struct Stop {
        float pos = 0.f;
        ImVec4 color = ImVec4(1, 1, 1, 1);
    };
    static constexpr int kMaxStops = 8;
    std::vector<Stop> stops;
    Gradient() : stops{{0.f, ImVec4(0.937f, 0.267f, 0.267f, 1.f)}, {1.f, ImVec4(0.063f, 0.725f, 0.506f, 1.f)}} {}
    Gradient(std::initializer_list<Stop> s) : stops(s) {}
    ImVec4 eval(float t) const;
    // Make it valid: positions in 0..1 and sorted, between 2 and kMaxStops stops.
    void normalize();
    bool operator==(const Gradient& o) const {
        if (stops.size() != o.stops.size()) return false;
        for (size_t i = 0; i < stops.size(); i++) {
            const Stop &a = stops[i], &b = o.stops[i];
            if (a.pos != b.pos || a.color.x != b.color.x || a.color.y != b.color.y || a.color.z != b.color.z || a.color.w != b.color.w) return false;
        }
        return true;
    }
    bool operator!=(const Gradient& o) const { return !(*this == o); }
};

// The value types Tessera stores (a setting's kind).
enum class Kind : uint8_t { Bool, Int, Float, Color, Key, Mask, Text, Vec2, List, Curve, Gradient };

// kind_of<T>::value: the Kind of a C++ value type (bool, int, float, ImVec4, Keybind, uint64_t,
// std::string, ImVec2, std::vector<std::string>, Curve).
template <class T> struct kind_of;
template <> struct kind_of<bool>        { static constexpr Kind value = Kind::Bool; };
template <> struct kind_of<int>         { static constexpr Kind value = Kind::Int; };
template <> struct kind_of<float>       { static constexpr Kind value = Kind::Float; };
template <> struct kind_of<ImVec4>      { static constexpr Kind value = Kind::Color; };
template <> struct kind_of<Keybind>     { static constexpr Kind value = Kind::Key; };
template <> struct kind_of<uint64_t>    { static constexpr Kind value = Kind::Mask; };
template <> struct kind_of<std::string> { static constexpr Kind value = Kind::Text; };
template <> struct kind_of<ImVec2>      { static constexpr Kind value = Kind::Vec2; };
template <> struct kind_of<std::vector<std::string>> { static constexpr Kind value = Kind::List; };
template <> struct kind_of<Curve>       { static constexpr Kind value = Kind::Curve; };
template <> struct kind_of<Gradient>    { static constexpr Kind value = Kind::Gradient; };

// Private types the handles point at.
struct Setting;
namespace detail { struct Row; }
namespace shell { class Group; }

namespace detail {
void* value(Setting* s);
const void* default_value(Setting* s);   // Var::default_value()
void changed(Setting* s);
Setting* lookup(std::string_view path, Kind kind);
void bind(Setting* s, void* external);
void set_local(Setting* s);
void row_tooltip(Row* it, std::string_view text);
void row_badge(Row* it, std::string_view text);
void row_visible(Row* it, std::function<bool()> fn);
void row_enabled(Row* it, std::function<bool()> fn, std::string_view reason);
void row_on_change(Row* it, std::function<void()> fn);
Setting* row_color(Row* it, ImVec4 def, bool alpha);
Setting* row_color_setting(Row* it);
void row_hotkey(Row* it, Keybind k, const void* value);
bool active(Setting* s);
bool key_active(Setting* s);
bool key_pressed(Setting* s);
ImVec4 live_color(Setting* s, float along);
Setting* row_setting(Row* it);
void row_menu(Row* it, std::string_view label, const char* icon, std::function<void()> fn);
bool changed_recently(Setting* s);   // Var::changed()
void row_keywords(Row* it, std::string_view words);
void row_searchable(Row* it, bool on);
// slider options (component::Base::slider_opts); no effect on rows without them
void row_step(Row* it, float step);
void row_log_scale(Row* it, bool on);
void row_ticks(Row* it, int n);
void row_stop(Row* it, float value, std::string_view label);
void row_soft_range(Row* it, bool on);
void row_password(Row* it, bool on);
void row_max_length(Row* it, int n);
void row_allow_chars(Row* it, std::string_view chars);
void row_validate(Row* it, std::function<std::string(const std::string&)> fn);
// Ref::confirm: when() gets a pointer to the new value (nullptr: always ask)
void row_confirm(Row* it, std::string_view reason, std::function<bool(const void*)> when);
} // namespace detail

// A stable handle to a value owned by Tessera (or bound to one of yours). Cheap to copy;
// value() is a pointer read, so keep handles around instead of looking values up per frame.
template <class T> class Var {
public:
    Var() = default;
    explicit Var(Setting* s) : s_(s) {}
    // The stored value. Change it with set(), so listeners hear about it.
    const T& value() const { return *static_cast<const T*>(detail::value(s_)); }
    // The value it starts with and resets to.
    const T& default_value() const { return *static_cast<const T*>(detail::default_value(s_)); }
    void set(const T& v) { *static_cast<T*>(detail::value(s_)) = v; detail::changed(s_); }   // fires on_change, marks config dirty
    // A new default: Reset goes back to it, and configs store values against it. A value still at
    // the old default moves with it (a choice the user made stays). For defaults known only after
    // the row exists (an overlay's options, set by the app after registering it).
    void set_default(const T& v) const {
        T& def = *static_cast<T*>(const_cast<void*>(detail::default_value(s_)));
        T& cur = *static_cast<T*>(detail::value(s_));
        bool follow = cur == def;
        def = v;
        if (follow) cur = v;
    }
    bool valid() const { return s_ != nullptr; }
    Setting* setting() const { return s_; }
    // The value changed since the last ts::shell::render() began: by the user in the menu, a key
    // bind, a config, undo or Var::set(). Poll it after render() instead of keeping an on_change.
    bool changed() const { return detail::changed_recently(s_); }

    // Whether the setting is in effect right now, i.e. the menu shows it as on and usable:
    //  - not greyed out: its group's header switch is on and its enabled_if() / visible_if() hold
    //  - toggles and checkboxes: also on
    //  - keybinds: also the key condition holds (held / toggled on / always)
    //  - a row's attached colour: the same as the row
    // Use it to decide whether a feature runs; value() is the stored value, whatever the state.
    bool active() const { return detail::active(s_); }
    // Keybinds: the key went down this frame.
    template <class U = T, std::enable_if_t<std::is_same<U, Keybind>::value, int> = 0>
    bool pressed() const { return detail::key_pressed(s_); }
    // Colours can be animated by the user (rainbow, pulse, two-colour gradient): the colour to draw
    // with right now. `along` (0..1) picks a point on a gradient, e.g. the height of a bar.
    template <class U = T, std::enable_if_t<std::is_same<U, ImVec4>::value, int> = 0>
    ImVec4 live(float along = 0.f) const { return detail::live_color(s_, along); }
    // Curves: y at x (0..1).
    template <class U = T, std::enable_if_t<std::is_same<U, Curve>::value, int> = 0>
    float eval(float x) const { return value().eval(x); }

protected:
    Setting* s_ = nullptr;
};

// What builders return: a Var plus chainable options for the widget that owns it.
template <class T> class Ref : public Var<T> {
public:
    // Made by Group builders; `row` is the row that shows the setting.
    Ref(detail::Row* row, Setting* s) : Var<T>(s), row_(row) {}

    Ref& tooltip(std::string_view text) { detail::row_tooltip(row_, text); return *this; }
    // Small pill after the label ("NEW", "BETA").
    Ref& badge(std::string_view text) { detail::row_badge(row_, text); return *this; }
    Ref& visible_if(std::function<bool()> fn) { detail::row_visible(row_, std::move(fn)); return *this; }
    // Greyed out while fn() is false. reason is shown when the disabled row is hovered.
    Ref& enabled_if(std::function<bool()> fn, std::string_view reason = {}) { detail::row_enabled(row_, std::move(fn), reason); return *this; }
    Ref& on_change(std::function<void(const T&)> fn) {
        Var<T> self(this->s_);
        detail::row_on_change(row_, [self, fn] { fn(self.value()); });
        return *this;
    }
    // Store the value in your own variable. Its current value becomes the default.
    Ref& bind(T* external) { detail::bind(this->s_, external); return *this; }
    // Keep this value out of shared configs (saved per machine, like theme or menu key).
    Ref& local() { detail::set_local(this->s_); return *this; }
    // A default value bind: while the key is held (or toggled on), the setting takes `value`.
    // Users add their own from the right-click menu. Toggles, sliders, combos and segmented controls.
    Ref& hotkey(ImGuiKeyChord key, const T& value, BindMode mode = BindMode::Hold) {
        detail::row_hotkey(row_, Keybind(key, mode), &value); return *this;
    }
    // A row of your own in this setting's right-click menu, after Reset / Copy / Paste
    // ("Pick file...", "Detect automatically"). icon: TS_ICON_*.
    Ref& menu_item(std::string_view label, const char* icon, std::function<void()> fn) { detail::row_menu(row_, label, icon, std::move(fn)); return *this; }
    Ref& menu_item(std::string_view label, std::function<void()> fn) { return menu_item(label, nullptr, std::move(fn)); }

    // --- search ---
    // Extra words the menu's search finds this row by ("recoil spray" for "Compensation").
    Ref& keywords(std::string_view words) { detail::row_keywords(row_, words); return *this; }
    // false: the menu's search never lists this row (it still shows on its page).
    Ref& searchable(bool on) { detail::row_searchable(row_, on); return *this; }

    // --- sliders (and steppers for step()); ignored by other rows ---
    // Values snap to min + k * step: dragging, the arrow keys, the wheel and typed values.
    Ref& step(float s) { detail::row_step(row_, s); return *this; }
    // The track is logarithmic, so small values get as much room as large ones (min must be > 0).
    Ref& log_scale(bool on = true) { detail::row_log_scale(row_, on); return *this; }
    // n evenly spaced tick marks along the track (n >= 2; 0 removes them).
    Ref& ticks(int n) { detail::row_ticks(row_, n); return *this; }
    // A named stop: a labelled tick under the track at value; the knob snaps to it when dragged
    // close. Call once per stop ("Low", "Medium", "High").
    Ref& stop(float value, std::string_view label) { detail::row_stop(row_, value, label); return *this; }
    // A typed value may go past min / max (the track still spans min..max). Configs keep it too.
    Ref& soft_range(bool on = true) { detail::row_soft_range(row_, on); return *this; }

    // --- text fields (inputs, and the add field of lists); ignored by other rows ---
    // Dots instead of the text, with an eye to show it; copying out is off. Still saved in configs
    // as typed: keep real secrets out of settings (local() at least keeps it out of shared configs).
    Ref& password(bool on = true) { detail::row_password(row_, on); return *this; }
    // At most n bytes can be typed or pasted.
    Ref& max_length(int n) { detail::row_max_length(row_, n); return *this; }
    // Only these characters can be typed ("0123456789abcdefABCDEF").
    Ref& allow_chars(std::string_view chars) { detail::row_allow_chars(row_, chars); return *this; }
    // "" when the text is fine, else why it isn't: the field turns red and says so. A list refuses
    // entries that aren't fine (and ones it already has).
    Ref& validate(std::function<std::string(const std::string&)> fn) { detail::row_validate(row_, std::move(fn)); return *this; }

    // Ask before the user's change applies: a popover under the row says reason and offers Cancel /
    // Confirm, and the value only changes on Confirm (during a drag the row shows the new value, the
    // setting keeps the old one). when(new_value) false: no question. Configs, binds and Var::set()
    // never ask.
    Ref& confirm(std::string_view reason, std::function<bool(const T&)> when = nullptr) {
        std::function<bool(const void*)> w;
        if (when) w = [when](const void* v) { return when(*static_cast<const T*>(v)); };
        detail::row_confirm(row_, reason, std::move(w));
        return *this;
    }

    // --- attachments: settings that belong to the row, saved and reset with it ---
    // Attach a colour swatch to the row (stored as "<path>.color"). It sits where the row's
    // component puts attachments (before a switch, at the end of a label) and follows active().
    Ref& color(ImVec4 def = ImVec4(0.063f, 0.725f, 0.506f, 1.f), bool alpha = true) { detail::row_color(row_, def, alpha); return *this; }
    Var<ImVec4> color_var() const { return Var<ImVec4>(detail::row_color_setting(row_)); }

    // The row that shows this setting (opaque; Tessera's own tests look inside).
    detail::Row* row() const { return row_; }

private:
    detail::Row* row_;
};

// A rectangle you carve pieces off: rows are built as "take the control from the right, the label
// gets the rest" instead of hand-computed offsets. Coordinates are screen pixels.
struct Box {
    ImVec2 min, max;
    Box() = default;
    Box(ImVec2 a, ImVec2 b) : min(a), max(b) {}
    static Box at(ImVec2 p, ImVec2 size) { return Box(p, ImVec2(p.x + size.x, p.y + size.y)); }
    float w() const { return max.x - min.x; }
    float h() const { return max.y - min.y; }
    ImVec2 size() const { return ImVec2(w(), h()); }
    ImVec2 center() const { return ImVec2((min.x + max.x) * 0.5f, (min.y + max.y) * 0.5f); }
    bool empty() const { return max.x <= min.x || max.y <= min.y; }
    bool contains(ImVec2 p) const { return p.x >= min.x && p.y >= min.y && p.x < max.x && p.y < max.y; }
    Box inset(float x, float y) const { return Box(ImVec2(min.x + x, min.y + y), ImVec2(max.x - x, max.y - y)); }
    // cut a piece off one side; the box keeps the rest (minus the gap)
    Box take_left(float width, float gap = 0.f) { Box r(min, ImVec2(min.x + width, max.y)); min.x += width + gap; return r; }
    Box take_right(float width, float gap = 0.f) { Box r(ImVec2(max.x - width, min.y), max); max.x -= width + gap; return r; }
    Box take_top(float height, float gap = 0.f) { Box r(min, ImVec2(max.x, min.y + height)); min.y += height + gap; return r; }
    Box take_bottom(float height, float gap = 0.f) { Box r(ImVec2(min.x, max.y - height), max); max.y -= height + gap; return r; }
    // The same with a fraction (0..1) of the box's width or height, rounded to whole pixels.
    Box take_left_frac(float f, float gap = 0.f) { return take_left(std::round(w() * f), gap); }
    Box take_right_frac(float f, float gap = 0.f) { return take_right(std::round(w() * f), gap); }
    Box take_top_frac(float f, float gap = 0.f) { return take_top(std::round(h() * f), gap); }
    Box take_bottom_frac(float f, float gap = 0.f) { return take_bottom(std::round(h() * f), gap); }
    // Column i of n equally wide columns with gap pixels between them (edges on whole pixels, so
    // neighbours never overlap or leave a seam). split_y: the same for rows.
    Box split_x(int i, int n, float gap = 0.f) const {
        float cw = (w() - gap * (float)(n - 1)) / (float)n;
        return Box(ImVec2(std::round(min.x + (cw + gap) * (float)i), min.y), ImVec2(std::round(min.x + (cw + gap) * (float)i + cw), max.y));
    }
    Box split_y(int i, int n, float gap = 0.f) const {
        float rh = (h() - gap * (float)(n - 1)) / (float)n;
        return Box(ImVec2(min.x, std::round(min.y + (rh + gap) * (float)i)), ImVec2(max.x, std::round(min.y + (rh + gap) * (float)i + rh)));
    }
    // a box of the given size centred vertically at the right / left edge
    Box right(float width, float height) const { float y = std::round(min.y + (h() - height) * 0.5f); return Box(ImVec2(max.x - width, y), ImVec2(max.x, y + height)); }
    Box left(float width, float height) const { float y = std::round(min.y + (h() - height) * 0.5f); return Box(ImVec2(min.x, y), ImVec2(min.x + width, y + height)); }
};


} // namespace ts
