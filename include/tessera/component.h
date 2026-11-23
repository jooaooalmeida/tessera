#pragma once
// ts::component: kinds of rows in a group. Every row, built-in or yours, is a component: Tessera
// owns the row (label column, tooltip, badge, modified dot, search, greying, right-click menu, value
// binds, undo, configs) and the component draws what differs.
//   struct Stars : ts::component::Component<int> {
//       bool draw(ts::component::Ctx& c, int& v) override { ... return changed; }
//       void clamp(int& v) const override { v = std::clamp(v, 0, 5); }
//   };
//   auto rating = group.add<Stars>("rating", "Rating", 3);
#include "ui.h"

namespace ts {
namespace detail { struct Row; struct RowAccess; }
namespace component {

// What Tessera hands a component each frame. Boxes are screen pixels.
struct Ctx {
    Box row;                    // the whole row
    Box label;                  // the label column (empty with Layout::Full or no label)
    Box control;                // where the control goes: the right part of the row (all of it without a label column)
    float hover = 0.f;          // animated 0..1: the row is under the mouse
    float enabled = 1.f;        // animated 0..1: 0 while greyed out
    bool disabled = false;      // greyed out by enabled_if() or the group's header switch (ImGui items are disabled too)
    ImDrawList* dl = nullptr;   // the card's draw list
};

// How Tessera carves a row.
enum class Layout : uint8_t {
    Label,   // a label column on the left, drawn by Tessera; the control gets the right part
    Full,    // no label column: the control spans the row and draws the label itself if it has one (draw_label)
};

// The part of a component Tessera stores and calls without knowing its value type. Derive from
// Component<T> (or Component<void> for display-only rows), not from this.
class Base {
public:
    virtual ~Base() = default;
    // The row's height in pixels for a row `width` pixels wide. Default: a field row
    // (style::metrics().field, 32 design px); switches are .row, sliders .slider.
    virtual float height(float width) const;
    // Default: Layout::Label.
    virtual Layout layout() const { return Layout::Label; }
    // Width of the control column in pixels, for a row `width` pixels wide (Layout::Label with a
    // label only). Default: what the built-in combos and inputs use, about half the row.
    virtual float control_width(float width) const;
    // Extra words the menu's search matches besides the label and tooltip (option names). Default: none.
    virtual std::string search_text() const { return {}; }

    // Type-erased entry points, implemented by Component<T>.
    virtual bool has_value() const = 0;                         // false for display-only rows
    virtual bool draw_erased(Ctx& c, void* value) = 0;          // value: a T*, or nullptr without one
    virtual void clamp_erased(void* value) const { (void)value; }
    virtual bool bindable_erased() const { return false; }
    virtual std::string format_erased(const void* value) const { (void)value; return {}; }

protected:
    // The row's label as shown (translated); "" without one.
    const char* label() const;
    // Draw the row's label with its decorations (search highlight, info icon, binds icon, badge) at
    // `pos` (screen pixels), `height` pixels tall, clipped to `max_width` pixels; hover is 0..1.
    // Components with Layout::Full that have a label call this; the modified dot follows it.
    void draw_label(const Ctx& c, ImVec2 pos, float height, float hover, float max_width) const;
    // The row's tooltip, while `hovered` is true (call every frame).
    void tooltip(bool hovered) const;
    // The row this component draws (opaque).
    detail::Row* row() const { return row_; }

private:
    friend struct detail::RowAccess;
    detail::Row* row_ = nullptr;   // set by Tessera when the row is added
};

// A kind of row that edits a value of type T (one Tessera stores: bool, int, float, ImVec4, ImVec2,
// Keybind, uint64_t, std::string, std::vector<std::string>, Curve).
template <class T>
class Component : public Base {
public:
    using Value = T;
    // Draw the control and edit the value; return true in frames where it changed (undo, on_change
    // and configs follow). The ImGui cursor starts at ctx.control's top-left.
    virtual bool draw(Ctx& c, T& value) = 0;
    // Keep a value inside what the control allows. Values from configs, the clipboard and value
    // binds go through it. Default: accept anything.
    virtual void clamp(T& value) const { (void)value; }
    // Whether the right-click menu offers value binds ("hold Alt: 10"). Default: bool, int and float.
    virtual bool bindable() const { return std::is_same_v<T, bool> || std::is_same_v<T, int> || std::is_same_v<T, float>; }
    // The value as text for the binds editor; "" (the default) uses Tessera's own formatting.
    virtual std::string format(const T& value) const { (void)value; return {}; }

    bool has_value() const final { return true; }                                                         // Base: a value row
    bool draw_erased(Ctx& c, void* value) final { return draw(c, *static_cast<T*>(value)); }              // Base: calls draw()
    void clamp_erased(void* value) const final { clamp(*static_cast<T*>(value)); }                        // Base: calls clamp()
    bool bindable_erased() const final { return bindable(); }                                             // Base: calls bindable()
    std::string format_erased(const void* value) const final { return format(*static_cast<const T*>(value)); }   // Base: calls format()
};

// A display-only row: no setting, no right-click menu.
template <>
class Component<void> : public Base {
public:
    using Value = void;
    // Draw the row. The ImGui cursor starts at ctx.control's top-left.
    virtual void draw(Ctx& c) = 0;

    bool has_value() const final { return false; }                                         // Base: no value
    bool draw_erased(Ctx& c, void* value) final { (void)value; draw(c); return false; }   // Base: calls draw()
};

// ---------------------------------------------------------------------------------------------
// Built-in components. Group's builders are short forms: g.toggle("aim", "Aim") is
// g.add<component::Toggle>("aim", "Aim", false).
// ---------------------------------------------------------------------------------------------

// A switch row (Group::toggle). Clicking anywhere on the row flips it; a colour swatch and a key
// slot attached with Ref::color() / Ref::keybind() sit before the switch.
class Toggle : public Component<bool> {
public:
    float height(float width) const override;   // style::metrics().row
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, bool& value) override;

protected:
    bool checkbox_ = false;   // a box on the left instead of a switch on the right
};

// A checkbox row (Group::checkbox): the same as Toggle, with a box before the label.
class Checkbox : public Toggle {
public:
    Checkbox() { checkbox_ = true; }
};

// A muted paragraph that wraps to the row (Group::text). Its text is the row's label.
class Text : public Component<void> {
public:
    float height(float width) const override;   // the wrapped text's height
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;
};

// A thin line between rows (Group::separator).
class Separator : public Component<void> {
public:
    float height(float width) const override;   // 9 design px
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;
};

// A full-width button (Group::button). Its text is the row's label.
class Button : public Component<void> {
public:
    // on_click: called when clicked. icon: TS_ICON_* or nullptr. primary: filled with the accent.
    Button(std::function<void()> on_click, const char* icon = nullptr, bool primary = false)
        : on_click_(std::move(on_click)), icon_(icon ? icon : ""), primary_(primary) {}
    float height(float width) const override;   // 34 design px
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;

private:
    std::function<void()> on_click_;   // called when clicked
    std::string icon_;                 // TS_ICON_* or ""
    bool primary_;                     // filled with the accent
};

// An inset canvas the app draws into (Group::preview), e.g. a live preview of the settings around it.
class Preview : public Component<void> {
public:
    // height: design px. draw: called with the card's draw list and the canvas corners (screen pixels).
    Preview(float height, std::function<void(ImDrawList*, ImVec2 min, ImVec2 max)> draw) : height_(height), draw_(std::move(draw)) {}
    float height(float width) const override;
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;

private:
    float height_;                                            // design px
    std::function<void(ImDrawList*, ImVec2, ImVec2)> draw_;   // the app's drawing
};

// Raw ImGui inside the card (Group::custom). The row is as tall as what fn drew last frame.
class Custom : public Component<void> {
public:
    // fn: called with the row's width in pixels; ImGui's item width is set to it.
    explicit Custom(std::function<void(float width)> fn) : fn_(std::move(fn)) {}
    float height(float width) const override;
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;

private:
    std::function<void(float)> fn_;   // the app's ImGui code
    float last_h_ = 24.f;   // pixels, measured
};

// Draw the control into ctx.control (the cursor starts at its top-left) and return true when you
// changed the value.
template <class T> using Fn = std::function<bool(Ctx&, T& value)>;
// Layout of a Lambda row.
struct Opts {
    float height = 32.f;        // design px: the row's height (a field row; switches are 30, sliders 44)
    float control_width = 0.f;  // design px; 0: the width the built-in combos and inputs use
    bool full_width = false;    // no label column: the control spans the row
};

// A row whose control is a function (Group::control, Group::custom_row): the quickest way to a
// row of your own when it needs no per-row state or hooks.
template <class T>
class Lambda : public Component<T> {
public:
    // fn draws the control; o sets the row's height and columns.
    Lambda(Fn<T> fn, Opts o = {}) : fn_(std::move(fn)), opts_(o) {}
    float height(float width) const override { (void)width; return std::round(style::dp(opts_.height > 0.f ? opts_.height : 32.f)); }
    Layout layout() const override { return opts_.full_width ? Layout::Full : Layout::Label; }
    float control_width(float width) const override {
        return opts_.control_width > 0.f ? std::min(width, std::round(style::dp(opts_.control_width))) : Base::control_width(width);
    }
    bool draw(Ctx& c, T& value) override { return fn_ && fn_(c, value); }

private:
    Fn<T> fn_;     // draws the control
    Opts opts_;    // height and columns
};

// Lambda for display-only rows: fn draws the row and has no value.
template <>
class Lambda<void> : public Component<void> {
public:
    // fn draws the row; o sets its height and columns.
    Lambda(std::function<void(Ctx&)> fn, Opts o = {}) : fn_(std::move(fn)), opts_(o) {}
    float height(float width) const override { (void)width; return std::round(style::dp(opts_.height > 0.f ? opts_.height : 32.f)); }
    Layout layout() const override { return opts_.full_width ? Layout::Full : Layout::Label; }
    float control_width(float width) const override {
        return opts_.control_width > 0.f ? std::min(width, std::round(style::dp(opts_.control_width))) : Base::control_width(width);
    }
    void draw(Ctx& c) override { if (fn_) fn_(c); }

private:
    std::function<void(Ctx&)> fn_;   // draws the row
    Opts opts_;                      // height and columns
};

} // namespace component
} // namespace ts
