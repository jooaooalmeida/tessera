// Tessera - a small, modern menu framework for Dear ImGui (>= 1.92).
// Backend agnostic: it only talks to ImGui and ImDrawList.
//
//   ts::init();                                   // after ImGui::CreateContext()
//   auto& aim = ts::tab("Aimbot", TS_ICON_CROSSHAIR);
//   auto& g   = aim.subtab("General").group("Targeting");
//   auto on   = g.toggle("enabled", "Enabled").keybind(ImGuiKey_F);
//   auto fov  = g.slider("fov", "Field of view", 1.f, 180.f, 90.f, "%.0f deg");
//   ...
//   ImGui::NewFrame(); ts::render(); ImGui::Render();
//   if (on.active()) use(fov.value());
#pragma once
#include "imgui.h"
#include "icons.h"

#include <cmath>
#include <cstdint>
#include <functional>
#include <initializer_list>
#include <memory>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

#define TESSERA_VERSION "0.2.0"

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
    bool operator==(const Curve& o) const {
        if (points.size() != o.points.size()) return false;
        for (size_t i = 0; i < points.size(); i++) if (points[i].x != o.points[i].x || points[i].y != o.points[i].y) return false;
        return true;
    }
    bool operator!=(const Curve& o) const { return !(*this == o); }
};

enum class Kind : uint8_t { Bool, Int, Float, Color, Key, Mask, Text, Vec2, List, Curve };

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

struct Setting;
struct Item;
class Group;
struct ControlCtx;
struct ControlOpts;

namespace detail {
void* value(Setting* s);
void changed(Setting* s);
Setting* lookup(std::string_view path, Kind kind);
void bind(Setting* s, void* external);
void set_local(Setting* s);
void item_tooltip(Item* it, std::string_view text);
void item_badge(Item* it, std::string_view text);
void item_visible(Item* it, std::function<bool()> fn);
void item_enabled(Item* it, std::function<bool()> fn, std::string_view reason);
void item_on_change(Item* it, std::function<void()> fn);
Setting* item_color(Item* it, ImVec4 def, bool alpha);
Setting* item_keybind(Item* it, Keybind k);
Setting* item_color_setting(Item* it);
Setting* item_keybind_setting(Item* it);
void item_hotkey(Item* it, Keybind k, const void* value);
bool active(Setting* s);
bool key_active(Setting* s);
bool key_pressed(Setting* s);
ImVec4 live_color(Setting* s, float along);
Item* item_control(Group* g, std::string_view id, std::string_view label, Kind kind, const void* def, std::function<bool(ControlCtx&, void*)> fn, const ControlOpts& o);
Setting* item_setting(Item* it);
void item_menu(Item* it, std::string_view label, const char* icon, std::function<void()> fn);
} // namespace detail

// A stable handle to a value owned by Tessera (or bound to one of yours). Cheap to copy;
// value() is a pointer read, so keep handles around instead of looking values up per frame.
template <class T> class Var {
public:
    Var() = default;
    explicit Var(Setting* s) : s_(s) {}
    // The stored value. Change it with set(), so listeners hear about it.
    const T& value() const { return *static_cast<const T*>(detail::value(s_)); }
    void set(const T& v) { *static_cast<T*>(detail::value(s_)) = v; detail::changed(s_); }   // fires on_change, marks config dirty
    bool valid() const { return s_ != nullptr; }
    Setting* setting() const { return s_; }

    // Whether the setting is in effect right now, i.e. the menu shows it as on and usable:
    //  - not greyed out: its group's header switch is on and its enabled_if() / visible_if() hold
    //  - toggles and checkboxes: also on and, if a key is bound, its condition holds
    //  - keybinds: also the key condition holds (held / toggled on / always)
    //  - a toggle's attached colour or key: the same as the toggle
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
    Ref(Item* it, Setting* s) : Var<T>(s), item_(it) {}

    Ref& tooltip(std::string_view text) { detail::item_tooltip(item_, text); return *this; }
    // Small pill after the label ("NEW", "BETA").
    Ref& badge(std::string_view text) { detail::item_badge(item_, text); return *this; }
    Ref& visible_if(std::function<bool()> fn) { detail::item_visible(item_, std::move(fn)); return *this; }
    // Greyed out while fn() is false. reason is shown when the disabled row is hovered.
    Ref& enabled_if(std::function<bool()> fn, std::string_view reason = {}) { detail::item_enabled(item_, std::move(fn), reason); return *this; }
    Ref& on_change(std::function<void(const T&)> fn) {
        Var<T> self(this->s_);
        detail::item_on_change(item_, [self, fn] { fn(self.value()); });
        return *this;
    }
    // Store the value in your own variable. Its current value becomes the default.
    Ref& bind(T* external) { detail::bind(this->s_, external); return *this; }
    // Keep this value out of shared configs (saved per machine, like theme or menu key).
    Ref& local() { detail::set_local(this->s_); return *this; }
    // A default value bind: while the key is held (or toggled on), the setting takes `value`.
    // Users add their own from the right-click menu. Toggles, sliders, combos and segmented controls.
    Ref& hotkey(ImGuiKeyChord key, const T& value, BindMode mode = BindMode::Hold) {
        detail::item_hotkey(item_, Keybind(key, mode), &value); return *this;
    }
    // A row of your own in this setting's right-click menu, after Reset / Copy / Paste
    // ("Pick file...", "Detect automatically"). icon: TS_ICON_*.
    Ref& menu_item(std::string_view label, const char* icon, std::function<void()> fn) { detail::item_menu(item_, label, icon, std::move(fn)); return *this; }
    Ref& menu_item(std::string_view label, std::function<void()> fn) { return menu_item(label, nullptr, std::move(fn)); }

    // --- toggles / checkboxes only ---
    // Attach a colour swatch to the row (stored as "<path>.color").
    Ref& color(ImVec4 def = ImVec4(0.063f, 0.725f, 0.506f, 1.f), bool alpha = true) {
        static_assert(std::is_same<T, bool>::value, "color() attaches to toggles");
        detail::item_color(item_, def, alpha); return *this;
    }
    // Attach a keybind to the row (stored as "<path>.key"). active() then also checks the key.
    Ref& keybind(ImGuiKeyChord key = ImGuiKey_None, BindMode mode = BindMode::Hold) {
        static_assert(std::is_same<T, bool>::value, "keybind() attaches to toggles");
        detail::item_keybind(item_, Keybind(key, mode)); return *this;
    }
    Var<ImVec4> color_var() const { return Var<ImVec4>(detail::item_color_setting(item_)); }
    Var<Keybind> keybind_var() const { return Var<Keybind>(detail::item_keybind_setting(item_)); }

    Item* item() const { return item_; }

private:
    Item* item_;
};

// Evaluate a CSS-style cubic bezier (x1, y1, x2, y2) at x in 0..1. For curve() values use Curve::eval.
float bezier(ImVec4 curve, float x);

// ---------------------------------------------------------------------------------------------
// UI toolkit (stable API): what Tessera draws with, for controls of your own that look and behave
// like the built-in ones - in a group (Group::control), an overlay or your own ImGui windows.
// Lengths are design pixels at 100% scale unless a name says otherwise; colours come from the
// theme; animations follow the user's Animation speed and Reduce motion settings.
// See docs/getting-started.md, "Custom controls and overlays".
// ---------------------------------------------------------------------------------------------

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
    // a box of the given size centred vertically at the right / left edge
    Box right(float width, float height) const { float y = std::round(min.y + (h() - height) * 0.5f); return Box(ImVec2(max.x - width, y), ImVec2(max.x, y + height)); }
    Box left(float width, float height) const { float y = std::round(min.y + (h() - height) * 0.5f); return Box(ImVec2(min.x, y), ImVec2(min.x + width, y + height)); }
};

// Theme colours and metrics.
namespace style {
struct Colors {
    ImVec4 bg, sidebar, surface, raised, hover, border;   // neutrals, darkest to lightest (border is translucent)
    ImVec4 text, muted, faint;                            // text levels
    ImVec4 accent, accent_text, on_accent;                // accent, accent readable as text, ink drawn on the accent
    ImVec4 shadow, danger, warning, success, info;
};
// The current theme: light / dark, the user's palette, accent and High contrast. Animated while it
// transitions, so read it every frame instead of keeping a copy.
const Colors& colors();
// The accent as it looks right now: users can animate it (rainbow, pulse, gradient); `along` picks
// a point on a gradient (0..1).
ImVec4 accent(float along = 0.f);
bool dark();
// Colour for an ImDrawList call, with the current fade and disabled dimming applied. ts::draw does
// this for you.
ImU32 col(const ImVec4& c, float alpha = 1.f);
// A panel's base colour (card fill, shadow): follows push_panel_fade's base stage.
ImU32 panel_col(const ImVec4& c, float alpha = 1.f);
// Fade what follows (multiplies ImGui's style alpha too, so ImGui widgets fade with it).
void push_fade(float f);
// Fade a panel: its base fades over the first half, everything on it over the second, so a
// translucent stack of layers never comes apart. Draw the base with panel_col().
void push_panel_fade(float f);
void pop_fade();

// Design pixels (100% scale) to logical pixels: follows the user's Interface scale.
float dp(float v);
enum class TextSize { Body, Control, Small, Hint, Tiny, Title };   // labels, button / field text, paragraphs, hints, chips, headline numbers
float text_size(TextSize s = TextSize::Body);                       // in pixels
enum class Weight { Regular, Bold };
ImFont* font(Weight w = Weight::Regular);
enum class Shape { Small, Control, Card, Window };                 // chips, fields and buttons, cards and popovers, the menu
float rounding(Shape s = Shape::Control);                           // in pixels
// The menu's row metrics, in pixels: switch rows, field rows (combos, inputs), slider rows,
// buttons, the gap between rows and a card's padding.
struct Metrics { float row, field, slider, button, gap, pad; };
Metrics metrics();
} // namespace style

// Animation, the way the built-in controls animate.
namespace motion {
// An eased value moving toward target, kept by key (frame-rate independent exponential easing).
// Honours Animation speed; with Reduce motion it settles faster.
float anim(ImGuiID id, float target, float speed = 14.f);
float anim(const void* key, float target, float speed = 14.f);
float anim(const char* str_id, float target, float speed = 14.f);   // keyed by ImGui::GetID(str_id)
// The per-frame easing factor for a speed, for values you keep yourself: v += (target - v) * factor(14)
float factor(float speed);
float ease_out(float t);         // cubic, t in 0..1
float distance(float px);        // px, or 0 with Reduce motion: use for slides and nudges
bool reduced();
float dt();                      // this frame's animation delta in seconds (clamped)
double time();                   // seconds since init
} // namespace motion

// Drawing helpers. Each draws into the current ImGui window's draw list unless one is given, and
// applies the current fade to the colours it's given.
namespace draw {
enum class Align { Left, Center, Right };
struct TextOpts {
    ImVec4 color = ImVec4(0, 0, 0, -1);   // alpha < 0: the theme's text colour
    float alpha = 1.f;
    style::TextSize size = style::TextSize::Body;
    float px = 0.f;                       // explicit size in pixels (overrides size)
    style::Weight weight = style::Weight::Regular;
    Align align = Align::Left;
    ImDrawList* dl = nullptr;
};
// Text centred vertically on its cap height (the optical centre), aligned horizontally, clipped
// to the box only when it doesn't fit.
void text_in(const Box& b, const char* s, const TextOpts& o = {});
// Text with its top-left at p (wrapped at `wrap` pixels when > 0), snapped to physical pixels.
void text(ImVec2 p, const char* s, const TextOpts& o = {}, float wrap = 0.f);
ImVec2 text_size(const char* s, const TextOpts& o = {}, float wrap = 0.f);
float cap_height(style::TextSize s = style::TextSize::Body, style::Weight w = style::Weight::Regular);
struct IconOpts {
    ImVec4 color = ImVec4(0, 0, 0, -1);   // alpha < 0: the theme's text colour
    float alpha = 1.f;
    float px = 0.f;                       // 0: the body text size
    ImDrawList* dl = nullptr;
};
// An icon (TS_ICON_*) centred on its ink, not its advance box, so every glyph sits dead centre.
void icon_in(const Box& b, const char* icon, const IconOpts& o = {});
void icon_at(ImVec2 center, const char* icon, const IconOpts& o = {});
// A raised card: soft shadow, fill and hairline border. rounding < 0: style::rounding(Shape::Card).
void card(const Box& b, float alpha = 1.f, float rounding = -1.f, ImDrawList* dl = nullptr);
void shadow(const Box& b, float rounding, float alpha = 1.f, float spread = 1.f, ImDrawList* dl = nullptr);
// The frame of a field (combo, input, key chip): hover and active are 0..1.
void field(const Box& b, float hover, float active, float rounding = -1.f, ImDrawList* dl = nullptr);
// A small accent pill ("NEW") whose left edge is centred on left_center. Returns its width.
float badge(ImVec2 left_center, const char* text, float alpha = 1.f, ImDrawList* dl = nullptr);
// A true rounded rectangle with a linear gradient from c0 at p0 to c1 at p1.
void gradient_rect(const Box& b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1, ImDrawList* dl = nullptr);
// A checkerboard clipped to a rounded rect (behind translucent colours). cell in pixels.
void checker(const Box& b, float rounding, float cell = 5.f, ImDrawList* dl = nullptr);
// The animated tick of checkboxes: t 0..1 draws it in. size and thickness in pixels / design pixels.
void check_mark(ImVec2 top_left, float size, float t, ImVec4 color, float thickness = 2.f, ImDrawList* dl = nullptr);
// A circular arc from angle a0 to a1 (radians, 0 = right, clockwise on screen).
void arc(ImVec2 center, float r, float a0, float a1, ImVec4 color, float thickness, ImDrawList* dl = nullptr);
} // namespace draw

// Immediate-mode controls, tooltips, popovers and menus: the built-in ones, usable on plain values
// in any ImGui window (or overlay, or Group::control). Calls work inside and outside ts::render().
namespace ui {
// Controls on plain values. Each returns true when it changed the value (buttons: when clicked).
// Labels follow ImGui's convention: the text before "##" is shown, the whole string is the id.
// With a visible label the control draws a menu row (label left, control right) as wide as the
// content region (or SetNextItemWidth); with only "##id" it draws the bare control. Each control
// is one ImGui item group, so ui::tooltip() and ImGui::IsItemHovered() right after it apply to all of it.
struct ButtonOpts {
    const char* icon = nullptr;     // TS_ICON_*, before the label
    bool primary = false;           // filled with the accent
    bool danger = false;            // destructive: red
    ImVec2 size = ImVec2(0, 0);     // design px; x 0: fit the label, x < 0: fill the row; y 0: a field's height
};
bool button(const char* label, const ButtonOpts& o = {});
struct IconButtonOpts {
    bool lit = false;               // on / active: accent tint (e.g. a toggled tool, an open popover)
    bool round = false;             // a circle instead of a rounded square
    bool flat = false;              // no background until hovered (toolbars over content)
    float size = 0.f;               // design px; 0: a field's height
    const char* tooltip = nullptr;
};
bool icon_button(const char* id, const char* icon, const IconButtonOpts& o = {});
bool toggle(const char* label, bool* v);
bool checkbox(const char* label, bool* v);
// Without a visible label a slider is just the track and shows its value as a tooltip.
bool slider(const char* label, float* v, float min, float max, const char* fmt = "%.1f");
bool slider(const char* label, int* v, int min, int max, const char* fmt = "%d");
bool range(const char* label, ImVec2* lo_hi, float min, float max, const char* fmt = "%.0f");
bool segmented(const char* label, int* sel, std::initializer_list<const char*> options);
bool segmented(const char* label, int* sel, const std::vector<std::string>& options);
bool combo(const char* label, int* sel, const std::vector<std::string>& options);
bool multi(const char* label, uint64_t* mask, const std::vector<std::string>& options);
bool input(const char* label, std::string* text, const char* hint = nullptr);
bool color(const char* label, ImVec4* c, bool alpha = true);
bool keybind(const char* label, Keybind* k);    // click to capture, right-click for hold / toggle / always
void badge(const char* text);                   // a small accent pill ("NEW") at the cursor

// Tessera's tooltip (short delay, fade, wraps) for the last item, like ImGui::SetItemTooltip.
void tooltip(const char* text);
// The same for any target: call every frame while it's hovered. key identifies the target.
void tooltip(bool hovered, const void* key, const char* text);

// Popovers: animated panels anchored to the control that opened them. They fade and slide in and
// out, close on a press outside or Esc, and only one is open at a time (except popovers opened from
// inside another, which stay open together). Ids use the current ImGui id stack: open and begin a
// popover in the same window.
enum class Side { Below, Above, Right, Left };
struct PopoverOpts {
    float width = 0.f;          // design px; 0: fit the content
    Side side = Side::Below;    // flips to the opposite side when there's no room on this one
    float align = 0.f;          // along the anchor: 0 start (left / top edges line up), 0.5 centre, 1 end
    float gap = 6.f;            // design px between the anchor and the popover
    float padding = 6.f;        // design px inside
    Box anchor = {};            // screen rect to attach to; all zero: the rect captured by open_popover
};
void open_popover(const char* id);       // anchored to the last item (call right after the button)
void toggle_popover(const char* id);     // open, or close if open: the opener's click toggles
void close_popover(const char* id = nullptr);   // nullptr: the popover being drawn
bool popover_open(const char* id);
// True while the popover is visible (also while it fades out): draw its content, then end_popover().
bool begin_popover(const char* id, const PopoverOpts& o = {});
void end_popover();
// Right-click menus: a popover anchored at the mouse, flipping left / up near the screen edges.
void open_context_menu(const char* id);
bool begin_context_menu(const char* id, float width = 0.f);
void end_context_menu();

// Menu content (inside a popover or context menu).
void menu_header(const char* title, const char* hint = nullptr);
struct MenuItemOpts {
    const char* icon = nullptr;     // TS_ICON_*
    const char* hint = nullptr;     // right-aligned, e.g. a shortcut or a language code
    bool checked = false;           // a check mark on the right
    bool enabled = true;
    bool danger = false;            // destructive action: red
    bool keep_open = false;         // false: a click closes the popover
};
bool menu_item(const char* label, const MenuItemOpts& o = {});   // true when clicked
void menu_separator();
} // namespace ui

// A custom control in a group (Group::control): Tessera carves the row, draws the label with its
// decorations and handles tooltip, right-click menu, undo, configs and greying; you draw the control.
struct ControlCtx {
    Box row;                    // the whole row
    Box label;                  // the label column (empty with full_width or no label)
    Box control;                // where your control goes: the right part of the row
    float hover = 0.f;          // animated 0..1: the row is under the mouse
    float enabled = 1.f;        // animated 0..1: 0 while greyed out
    bool disabled = false;      // greyed out by enabled_if() or the group's header switch (ImGui items are disabled too)
    ImDrawList* dl = nullptr;   // the card's draw list
};
// Draw the control into ctx.control (the cursor starts at its top-left) and return true when you
// changed the value.
template <class T> using ControlFn = std::function<bool(ControlCtx&, T& value)>;
struct ControlOpts {
    float height = 32.f;        // design px: the row's height (a field row; switches are 30, sliders 44)
    float control_width = 0.f;  // design px; 0: the width the built-in combos and inputs use
    bool full_width = false;    // no label column: the control spans the row
};

// ---------------------------------------------------------------------------------------------
// Layout tree: Tab > Subtab > Group > items. Objects live as long as the Tessera context, so
// references you keep stay valid.
// ---------------------------------------------------------------------------------------------
class Subtab;
class Tab;

class Group {
public:
    Ref<bool> toggle(std::string_view id, std::string_view label, bool def = false);
    Ref<bool> checkbox(std::string_view id, std::string_view label, bool def = false);
    Ref<float> slider(std::string_view id, std::string_view label, float min, float max, float def, const char* fmt = "%.1f");
    Ref<int> slider(std::string_view id, std::string_view label, int min, int max, int def, const char* fmt = "%d");
    // Two-handle slider, value is (low, high).
    Ref<ImVec2> range(std::string_view id, std::string_view label, float min, float max, float lo, float hi, const char* fmt = "%.0f");
    Ref<int> combo(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0);
    // Multi-select combo, value is a bitmask (bit i = option i, up to 60 options).
    Ref<uint64_t> multi(std::string_view id, std::string_view label, std::vector<std::string> options, uint64_t def = 0);
    // Always-visible list ("select box").
    Ref<int> select(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0, int rows = 4);
    // Inline pill of 2-5 options with a sliding highlight. Wraps under the label when narrow.
    Ref<int> segmented(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0);
    Ref<ImVec4> color(std::string_view id, std::string_view label, ImVec4 def, bool alpha = true);
    Ref<Keybind> keybind(std::string_view id, std::string_view label, ImGuiKeyChord def = ImGuiKey_None, BindMode mode = BindMode::Hold);
    Ref<std::string> input(std::string_view id, std::string_view label, std::string def = {}, std::string hint = {});
    // Editable list of strings: add, remove, drag to reorder.
    Ref<std::vector<std::string>> list(std::string_view id, std::string_view label, std::vector<std::string> def = {}, std::string hint = {});
    // Smoothing curve: click to add a point, drag to move it, double-click a point to remove it.
    // Read it with curve.eval(t). See ts::Curve.
    Ref<Curve> curve(std::string_view id, std::string_view label, Curve def = Curve::from_bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f)));
    // The same, starting from a CSS-style cubic bezier (x1, y1, x2, y2).
    Ref<Curve> curve(std::string_view id, std::string_view label, ImVec4 bezier_def);
    // A switch in the card header that enables or disables the whole group.
    Ref<bool> header_toggle(std::string_view id, bool def = true);

    Group& button(std::string_view label, std::function<void()> on_click, const char* icon = nullptr, bool primary = false);
    Group& text(std::string_view text);                 // muted paragraph
    Group& separator();
    Group& custom(std::function<void(float width)> fn);  // raw ImGui inside the card
    // A row whose control you draw with the UI toolkit, and that otherwise behaves like a built-in
    // item: label (search highlight, modified dot, badge), tooltip, right-click reset / copy / paste
    // (and value binds for bool, int and float), enabled_if greying, undo, configs. T is any value
    // type Tessera stores (bool, int, float, ImVec4, ImVec2, Keybind, uint64_t, std::string,
    // std::vector<std::string>, Curve); write control<std::string> for text.
    //   g.control<int>("crf", "Quality", 23, [](ts::ControlCtx& c, int& v) { ... return changed; });
    template <class T>
    Ref<T> control(std::string_view id, std::string_view label, T def, std::type_identity_t<ControlFn<T>> draw, ControlOpts o = {}) {
        auto fn = [draw = std::move(draw)](ControlCtx& c, void* v) { return draw(c, *static_cast<T*>(v)); };
        Item* it = detail::item_control(this, id, label, kind_of<T>::value, &def, std::move(fn), o);
        return Ref<T>(it, detail::item_setting(it));
    }
    // The same row box and colours for display-only content (no value).
    Group& custom_row(std::function<void(ControlCtx&)> fn, ControlOpts o = {});
    // An inset canvas you draw into, e.g. a live preview of the settings around it.
    Group& preview(float height, std::function<void(ImDrawList*, ImVec2 min, ImVec2 max)> draw);

    const std::string& name() const { return name_; }

    // internal
    Group(Subtab* parent, std::string name, int column);
    ~Group();
    Subtab* parent_;
    std::string name_, label_, slug_;
    int column_;
    float height_ = 0.f;
    Setting* header_ = nullptr;
    std::vector<std::unique_ptr<Item>> items_;
    Item* add(int type, std::string_view id, std::string_view label);
    std::string path(std::string_view id) const;
    std::string key() const;   // translation key of the group itself
};

class Subtab {
public:
    // column: 0 = left, 1 = right, -1 = whichever is shorter.
    Group& group(std::string_view name, int column = -1);
    const std::string& name() const { return name_; }

    // internal
    Subtab(Tab* parent, std::string name, std::string slug) : parent_(parent), name_(name), label_(std::move(name)), slug_(std::move(slug)) {}
    Tab* parent_;
    std::string name_, label_, slug_;
    std::vector<std::unique_ptr<Group>> groups_;
};

class Tab {
public:
    Subtab& subtab(std::string_view name);
    // Shortcut for tabs without subtabs.
    Group& group(std::string_view name, int column = -1);
    Tab& badge(std::string_view text) { badge_ = badge_src_ = std::string(text); return *this; }
    const std::string& name() const { return name_; }

    // internal
    Tab(std::string name, std::string slug, std::string icon) : name_(name), label_(std::move(name)), slug_(std::move(slug)), icon_(std::move(icon)) {}
    std::string name_, label_, slug_, icon_, badge_, badge_src_;
    std::vector<std::unique_ptr<Subtab>> subs_;
    int active_ = 0;
    bool builtin_ = false;
};

// ---------------------------------------------------------------------------------------------
// Setup and frame
// ---------------------------------------------------------------------------------------------
// When the built-in keybind list overlay is offered in Settings > Overlays.
enum class KeybindListMode {
    Auto,     // once the app has a bind: a toggle's .keybind(), a Group::keybind() or a value bind / .hotkey()
    Always,   // from the start, even with nothing bound
    Never,    // not at all
};

struct Options {
    std::string title = "Tessera";
    std::string subtitle = TESSERA_VERSION;
    const char* logo_icon = TS_ICON_HEXAGON;
    ImVec2 size = ImVec2(800, 560);    // at 100% scale
    float font_size = 14.f;
    float scale = 1.f;                 // default interface scale (users change it in Settings)
    bool load_fonts = true;            // embed Inter + Lucide; set false to use your own (call ts::set_fonts)
    ImGuiKey menu_key = ImGuiKey_Insert;
    bool dark = true;
    ImVec4 accent = ImVec4(0.063f, 0.725f, 0.506f, 1.f);   // #10B981 emerald
    std::string config_dir = "configs";
    bool load_last_config = true;      // load the config used last time on start (users can turn it off in Settings)
    std::string language_dir = "lang"; // *.lang / *.json translation files listed in Settings
    std::string user_name = "Guest";
    std::string user_status = "Free plan";
    ImTextureID avatar = ImTextureID_Invalid;   // optional profile picture (your backend's texture)
    bool start_open = true;
    // Built-in overlays. Settings > Overlays only appears while at least one listed overlay exists
    // (these, or your own overlay::graph / custom / spectators).
    bool watermark = true;             // false: no watermark overlay, no setting, no row in Settings > Overlays
    KeybindListMode keybind_list = KeybindListMode::Auto;
};

void init(const Options& options = Options());
void shutdown();
void render();                         // call between ImGui::NewFrame() and ImGui::Render()

// Host integration (stable API).
// Whether Tessera still has something moving: an animation, a toast, a tooltip delay, a popover
// fade, a key capture, a text cursor, or settings that save themselves shortly after a change.
// Hosts that render on demand keep rendering while it's true (call it after ts::render()). Live
// data in overlays (graphs, the watermark's clock) is the host's call. Tessera clamps its own
// animation step to 1/30 s, so the first frame after an idle stretch still animates.
bool needs_frame();
// Whether the mouse belongs to the UI rather than the app beneath: an ImGui window (the menu, a
// popover, an interactive overlay, your own windows), a toast, or an overlay being dragged.
bool wants_mouse();
// Whether keys belong to the UI: a text field or a key capture has focus (don't run shortcuts).
bool wants_keyboard();

bool is_open();
void set_open(bool open);
void toggle();
// Navigate: open a tab by name (and one of its subtabs). Returns false if there's no such tab.
bool select(std::string_view tab, int subtab = 0);
void set_search(std::string_view text);
// Text that follows the language: a translation key, the English fallback, and arguments for
// {0}, {1}... placeholders. Resolved every time it's shown, so switching language updates it.
//   ts::text("plan.expires", "Expires {0}", {ts::date(expiry)})   ->  plan.expires = Expira em {0}
struct Text {
    std::string key, fallback;
    std::vector<std::string> args;
    std::string str() const;
};
Text text(std::string_view key, std::string_view fallback, std::vector<std::string> args = {});
// A date in the current language's format (key "ui.date_format", strftime style, default %d/%m/%Y).
std::string date(int64_t unix_seconds);

// Profile shown at the bottom of the sidebar. Without an avatar texture, initials are shown.
void set_user(std::string_view name, std::string_view status = {}, ImTextureID avatar = ImTextureID_Invalid);
void set_user(std::string_view name, const Text& status, ImTextureID avatar = ImTextureID_Invalid);

Tab& tab(std::string_view name, const char* icon = nullptr);
void set_fonts(ImFont* body, ImFont* bold);
ImFont* font_body();
ImFont* font_bold();
void set_dark(bool dark);
void set_accent(ImVec4 accent);
// Interface scale (1 = 100%). Text is re-rasterised at the new size, so it stays sharp.
void set_scale(float scale);
float scale();

// Undo / redo setting changes (Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y while the menu is open).
// A slider drag, a config load or a group paste is one step.
bool undo();
bool redo();
bool can_undo();
bool can_redo();

// Look a value up by path ("aimbot.general.fov"). Returns an invalid Var if missing or of another type.
template <class T> Var<T> get(std::string_view path) { return Var<T>(detail::lookup(path, kind_of<T>::value)); }

// ---------------------------------------------------------------------------------------------
// Translations. A language file maps ids to text, one per line ("aim.general.fov = Sichtfeld",
// '#' comments), or a JSON object (nested objects join with dots). Keys:
//   tab "aim", subtab "aim.general", group title "aim.general.targeting.title", setting "aim.general.fov",
//   its tooltip "aim.general.fov.tooltip", options "aim.general.bone.options = Kopf | Hals | Brust",
//   buttons and text "<group key>.<slug of the English text>", built-in UI "ui.*".
// export_language_template() writes every key with its English text, ready to translate.
// ---------------------------------------------------------------------------------------------
bool load_language(const char* path, std::string* error = nullptr);
bool load_language_text(std::string_view text, std::string* error = nullptr);
void reset_language();                 // back to the strings in your code
bool export_language_template(const char* path);
// Your own strings: the translation of key, or fallback. Keys used here are listed by
// export_language_template() under "App strings".
const char* tr(const char* key, const char* fallback);

// ---------------------------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------------------------
enum class Toast : uint8_t { Info, Success, Warning, Error };
void notify(std::string_view title, std::string_view body = {}, Toast type = Toast::Info, float seconds = 4.f);

// ---------------------------------------------------------------------------------------------
// Overlay widgets - drawn every frame, menu open or not. Draggable while the menu is open.
// Each gets "overlays.<id>.enabled" (in configs) and a per-machine position.
// OverlayOpts (stable API) makes them host UI too: fixed, anchored to a screen edge, controlled by
// the host instead of Settings > Overlays, and interactive.
// ---------------------------------------------------------------------------------------------
// A screen edge, corner or the centre. None: the overlay's default_pos().
enum class Anchor { None, TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
struct OverlayOpts {
    bool draggable = true;          // the user moves it while the menu is open (position saved per machine)
    bool listed = true;             // a toggle in Settings > Overlays, saved in configs. false: the host
                                    // shows / hides it with set_visible(); not saved, not undoable
    bool interactive = false;       // drawn in its own borderless window: ts::ui controls, popovers and ImGui
                                    // widgets work in it and it takes the clicks over it. false: click-through
    Anchor anchor = Anchor::None;   // where it sits; resolution-independent
    ImVec2 offset = ImVec2(16, 16); // design px in from the anchored edges (from the centre for centred axes)
    bool visible = true;            // starts shown (listed overlays: the default of their toggle)
};

class Overlay {
public:
    virtual ~Overlay() = default;
    // Draw at pos and return the size used. alpha fades the widget in and out.
    virtual ImVec2 draw(ImDrawList* dl, ImVec2 pos, float alpha) = 0;
    virtual ImVec2 default_pos(ImVec2 display, ImVec2 size) const { (void)display; (void)size; return ImVec2(16, 16); }
    // Built-in overlays fade through ImGui's style alpha and get alpha = 1; yours get the fade as `alpha`.
    virtual bool fades_with_style() const { return false; }

    // Shown or hidden; it fades either way. Listed overlays: this is the user's toggle.
    void set_visible(bool on) { if (enabled.valid() && enabled.value() != on) enabled.set(on); }
    bool visible() const { return enabled.valid() && enabled.value(); }

    std::string id, name;
    Var<bool> enabled;
    Var<ImVec2> pos;      // fraction of the free screen space x10000 per axis; (-1,-1) = default position
    // draggable, interactive, anchor and offset may change at any time; listed and visible are read
    // when the overlay is registered
    OverlayOpts opts;
    ImVec2 size_ = ImVec2(0, 0);
    ImVec2 shown_ = ImVec2(-1, -1);   // eased on-screen position
    float alpha_ = 0.f;
};

class Graph : public Overlay {
public:
    void push(float v);
    ImVec2 draw(ImDrawList* dl, ImVec2 pos, float alpha) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;
    bool fades_with_style() const override { return true; }

    std::string title, unit;            // translated by the keys "settings.overlays.<id>" and "...<id>.unit"
    std::string title_src, unit_src;    // as given in code
    const char* fmt = "%.1f";
    float min = 0.f, max = 0.f;          // max == 0: auto range
    std::vector<float> samples;
    int head = 0, count = 0;
    float shown_max = 1.f;
    ImVec2 size = ImVec2(232, 92);       // at 100% scale
};

struct Spectator {
    std::string name;
    std::string detail;                  // e.g. ts::tr("spec.first_person", "First person")
};

namespace overlay {
Graph& graph(std::string_view id, std::string_view title, std::string_view unit = {}, float min = 0.f, float max = 0.f, int samples = 128);
// Your own widget: draw at pos, return the size you used.
Overlay& custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)> fn, bool enabled = true);
// The same with options: host UI such as a control bar or a "Skip intro" button.
//   ts::overlay::custom("skip", "Skip intro", draw, {.draggable = false, .listed = false, .interactive = true,
//                       .anchor = ts::Anchor::BottomRight, .offset = {24, 96}});
// It fades through the style alpha (draw with ts::draw / ts::style::col and it fades along), so
// fn gets alpha = 1. Interactive overlays: the cursor starts at pos, so ts::ui calls just work.
Overlay& custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)> fn, const OverlayOpts& opts);
// Who is watching you. fn is called every frame; rows animate in and out by name.
Overlay& spectators(std::function<std::vector<Spectator>()> fn, bool enabled = true);
// Watermark text segments after the title, e.g. "144 fps", "12:41". Default: user, fps, ping, clock.
void watermark_segments(std::function<std::vector<std::string>()> fn);
// Round-trip time in ms for the default watermark (hidden while fn returns a negative value).
void watermark_ping(std::function<float()> fn);
} // namespace overlay

// ---------------------------------------------------------------------------------------------
// Configs - a core feature. Compact binary: only values changed from their defaults are stored,
// each under a 21-bit hash of its path. The first byte is the format version.
// Values are matched by path ("aim.general.fov"): renaming an id, or changing a setting's type,
// makes saved values for it fall back to the default (a type change is reported on stderr).
// Settings that are added or removed are fine both ways.
// ---------------------------------------------------------------------------------------------
namespace config {
struct Info { std::string name; int64_t modified = 0; size_t bytes = 0; };

std::vector<uint8_t> encode(bool local = false);                    // local = per-machine values
bool decode(const uint8_t* data, size_t size, std::string* error = nullptr, bool local = false);
std::string to_text(const std::vector<uint8_t>& blob);               // base85, clipboard-safe
bool from_text(std::string_view text, std::vector<uint8_t>& out);

std::string export_text();
bool import_text(std::string_view text, std::string* error = nullptr);
void export_clipboard();
bool import_clipboard();

bool save(std::string_view name);
bool load(std::string_view name);
bool remove(std::string_view name);
bool rename(std::string_view from, std::string_view to);
std::vector<Info> list();
void reset();                         // every shared value back to its default
const std::string& current();         // name of the loaded config ("" if none)
bool dirty();                         // changed since last save/load
} // namespace config

// Themes: both palettes (dark and light neutrals), the accent and the mode, in the same compact
// format as configs. Saved under <config_dir>/themes.
namespace theme {
std::string export_text();
bool import_text(std::string_view text, std::string* error = nullptr);
bool save(std::string_view name);
bool load(std::string_view name);
bool remove(std::string_view name);
std::vector<config::Info> list();
void reset();
} // namespace theme

// ---------------------------------------------------------------------------------------------
// JSON layouts. Builds tabs from a description; buttons call actions registered by name.
// { "tabs": [ { "name": "Aimbot", "icon": "crosshair", "subtabs": [ { "name": "General",
//   "groups": [ { "name": "Targeting", "items": [
//     { "type": "toggle", "id": "enabled", "label": "Enabled", "keybind": { "key": "F", "mode": "hold" } },
//     { "type": "slider", "id": "fov", "label": "Field of view", "min": 1, "max": 180, "default": 90 } ] } ] } ] } ] }
// ---------------------------------------------------------------------------------------------
bool load_layout(std::string_view json, std::string* error = nullptr);
bool load_layout_file(const char* path, std::string* error = nullptr);
void on_action(std::string_view name, std::function<void()> fn);

// Codepoint of a Lucide icon by name ("crosshair"), as UTF-8. Empty if unknown.
std::string icon(std::string_view name);

} // namespace ts
