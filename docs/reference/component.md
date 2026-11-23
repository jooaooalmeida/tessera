# ts::component

Header: `include/tessera/component.h` (generated from its comments by `tools/check_api.py --emit`).

ts::component: kinds of rows in a group. Every row, built-in or yours, is a component: Tessera owns the row (label column, tooltip, badge, modified dot, search, greying, right-click menu, value binds, undo, configs) and the component draws what differs.

```cpp
struct Stars : ts::component::Component<int> {
    bool draw(ts::component::Ctx& c, int& v) override { ... return changed; }
    void clamp(int& v) const override { v = std::clamp(v, 0, 5); }
};
auto rating = group.add<Stars>("rating", "Rating", 3);
```

What Tessera hands a component each frame. Boxes are screen pixels.

```cpp
struct Ctx {
    Box row;  // the whole row
    Box label;  // the label column (empty with Layout::Full or no label)
    Box control;  // where the control goes: the right part of the row (all of it without a label column)
    float hover = 0.f;  // animated 0..1: the row is under the mouse
    float enabled = 1.f;  // animated 0..1: 0 while greyed out
    bool disabled = false;  // greyed out by enabled_if() or the group's header switch (ImGui items are disabled too)
    ImDrawList* dl = nullptr;  // the card's draw list
    float attachments = 0.f;  // pixels at the right end of attachment_line() taken by the row's attachments, with the gap after them (0: none); the row's ts::ui control keeps its label clear of them
};
```

How Tessera carves a row.

```cpp
enum class Layout : uint8_t {
    Label,  // a label column on the left, drawn by Tessera; the control gets the right part
    Full,  // no label column: the control spans the row and draws the label itself if it has one (draw_label)
};
```

Translatable text a component shows besides its label and tooltip (option names, units). Tessera hands one to Base::strings() when it applies a language and when it writes the language template; the component names each text and says where its translation goes.

```cpp
class Strings {
    // One text. suffix names it in language files ("<row key>.<suffix>"), source is the text as
    // written in code, shown receives the translation (source when the language has none).
    void text(const char* suffix, const std::string& source, std::string& shown);
    // A list of texts (option names): one line in language files, items joined with " | ".
    // shown receives the translated list (source unless the line has as many items).
    void list(const char* suffix, const std::vector<std::string>& source, std::vector<std::string>& shown);
```

The part of a component Tessera stores and calls without knowing its value type. Derive from Component<T> (or Component<void> for display-only rows), not from this.

```cpp
class Base {
    virtual ~Base() = default;
    // The row's height in pixels for a row `width` pixels wide. Default: a field row
    // (style::metrics().field, 32 design px); switches are .row, sliders .slider.
    virtual float height(float width) const;
    // Default: Layout::Label.
    virtual Layout layout() const;
    // Width of the control column in pixels, for a row `width` pixels wide (Layout::Label with a
    // label only). Default: what the built-in combos and inputs use, about half the row.
    virtual float control_width(float width) const;
    // The narrowest the control can be drawn without crowding or overlapping, in pixels (Layout::Label
    // with a label only). The control column never gets less; when that leaves the label too little
    // room, Tessera puts the label on a line of its own above the control, which then spans the row.
    // Default: 0 (no minimum). A control that draws past the left edge of its box is measured and
    // given the room it took on the next frame, so this mostly matters for controls that stretch
    // to fill whatever width they get (segmented buttons, a row of chips).
    virtual float min_control_width() const;
    // Extra words the menu's search matches besides the label and tooltip (option names). Default: none.
    virtual std::string search_text() const;
    // For int values that pick one of n options: n, so value binds can step to the next option.
    // Default: 0 (not a choice).
    virtual int options() const;
    // Name the component's translatable text (see Strings). Default: none.
    virtual void strings(Strings& s);
    // The line the row's attachments sit on (the colour swatch of Ref::color()), in screen pixels:
    // Tessera draws them at its right end, centred vertically, before the component draws, and
    // reports their width in Ctx::attachments. Default: the end of the label column (Layout::Label),
    // or the part of the first field-high line left of control_width() (Layout::Full).
    virtual Box attachment_line(const Ctx& c) const;
```

Type-erased entry points, implemented by Component<T>.

```cpp
    virtual bool has_value() const = 0;  // false for display-only rows
    virtual bool draw_erased(Ctx& c, void* value) = 0;  // value: a T*, or nullptr without one
    virtual void clamp_erased(void* value) const;
    virtual bool bindable_erased() const;
    virtual std::string format_erased(const void* value) const;
```

A kind of row that edits a value of type T (one Tessera stores: bool, int, float, ImVec4, ImVec2, Keybind, uint64_t, std::string, std::vector<std::string>, Curve).

```cpp
template <class T>
class Component : public Base {
    using Value = T;
    // Draw the control and edit the value; return true in frames where it changed (undo, on_change
    // and configs follow). The ImGui cursor starts at ctx.control's top-left.
    virtual bool draw(Ctx& c, T& value) = 0;
    // Keep a value inside what the control allows. Values from configs, the clipboard and value
    // binds go through it. Default: accept anything.
    virtual void clamp(T& value) const;
    // Whether the right-click menu offers value binds ("hold Alt: 10"). Default: bool, int and float.
    virtual bool bindable() const;
    // The value as text for the binds editor; "" (the default) uses Tessera's own formatting.
    virtual std::string format(const T& value) const;
```

```cpp
    bool has_value() const final;  // Base: a value row
```

```cpp
    bool draw_erased(Ctx& c, void* value) final;  // Base: calls draw()
    void clamp_erased(void* value) const final;  // Base: calls clamp()
    bool bindable_erased() const final;  // Base: calls bindable()
    std::string format_erased(const void* value) const final;  // Base: calls format()
};
```

A display-only row: no setting, no right-click menu.

```cpp
template <>
class Component<void> : public Base {
    using Value = void;
    // Draw the row. The ImGui cursor starts at ctx.control's top-left.
    virtual void draw(Ctx& c) = 0;
```

```cpp
    bool has_value() const final;  // Base: no value
    bool draw_erased(Ctx& c, void* value) final;  // Base: calls draw()
};
```

Built-in components. Group's builders are short forms: g.toggle("aim", "Aim") is g.add<component::Toggle>("aim", "Aim", false).

A switch row (Group::toggle). Clicking anywhere on the row flips it; a colour swatch attached with Ref::color() sits before the switch.

```cpp
class Toggle : public Component<bool> {
    float height(float width) const override;  // style::metrics().row
    Layout layout() const override;
    Box attachment_line(const Ctx& c) const override;  // just before the switch (a checkbox: the row's end)
    bool draw(Ctx& c, bool& value) override;
```

A checkbox row (Group::checkbox): the same as Toggle, with a box before the label.

```cpp
class Checkbox : public Toggle {
    Checkbox();
};
```

A slider row (Group::slider): label and value on top (click the value to type one), the track below. Arrow keys nudge a hovered slider (Shift: 10 steps).

```cpp
class Slider : public Component<float> {
    // min, max: the range. fmt: printf format of the value, which also sets the precision values
    // are rounded to ("%.1f").
    Slider(float min, float max, std::string fmt = "%.1f");
    float height(float width) const override;  // style::metrics().slider
    Layout layout() const override;
    bool draw(Ctx& c, float& value) override;
    Box attachment_line(const Ctx& c) const override;  // the label line, before the value
    void clamp(float& value) const override;  // into [min, max]
    std::string format(const float& value) const override;
```

The same for whole numbers (Group::slider with ints).

```cpp
class IntSlider : public Component<int> {
    // min, max: the range. fmt: printf format of the value ("%d", "%d%%").
    IntSlider(int min, int max, std::string fmt = "%d");
    float height(float width) const override;  // style::metrics().slider
    Layout layout() const override;
    bool draw(Ctx& c, int& value) override;
    Box attachment_line(const Ctx& c) const override;  // the label line, before the value
    void clamp(int& value) const override;  // into [min, max]
    std::string format(const int& value) const override;
```

A two-handle slider (Group::range); the value is (low, high).

```cpp
class Range : public Component<ImVec2> {
    // min, max: the range. fmt: printf format of each end ("%.0f").
    Range(float min, float max, std::string fmt = "%.0f");
    float height(float width) const override;  // style::metrics().slider
    Layout layout() const override;
    bool draw(Ctx& c, ImVec2& value) override;
    Box attachment_line(const Ctx& c) const override;  // the label line, before the value
    void clamp(ImVec2& value) const override;  // both ends into [min, max], low <= high
    bool bindable() const override;
    std::string format(const ImVec2& value) const override;
```

A field that opens a list of options (Group::combo); the value is the option's index.

```cpp
class Combo : public Component<int> {
    // options: their names as written in code (translated through the language file).
    explicit Combo(std::vector<std::string> options);
    Layout layout() const override;
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;  // a valid index
    std::string format(const int& value) const override;  // the option's name
    std::string search_text() const override;  // the option names
    int options() const override;
    void strings(Strings& s) override;
```

A combo whose options come and go (files in a folder): the value is the picked option's stored text. Settings > Interface > Language uses it.

```cpp
class FileCombo : public Component<std::string> {
    // refresh fills the option names and the value stored for each. It runs when the row comes
    // back into view, when the app regains focus and when the list is opened, never on a timer.
    using Refresh = std::function<void(std::vector<std::string>& names, std::vector<std::string>& values)>;
    explicit FileCombo(Refresh refresh);
    Layout layout() const override;
    bool draw(Ctx& c, std::string& value) override;
    std::string search_text() const override;  // the option names
```

A combo with a check box per option (Group::multi); the value is a bitmask (bit i = option i, up to 60 options).

```cpp
class Multi : public Component<uint64_t> {
    // options: their names as written in code.
    explicit Multi(std::vector<std::string> options);
    Layout layout() const override;
    bool draw(Ctx& c, uint64_t& value) override;
    void clamp(uint64_t& value) const override;  // only bits of existing options
    bool bindable() const override;
    std::string format(const uint64_t& value) const override;  // the picked names
    std::string search_text() const override;  // the option names
    void strings(Strings& s) override;
```

An always-visible list of options (Group::select); the value is the option's index.

```cpp
class Select : public Component<int> {
    // options: their names as written in code. rows: how many show before the list scrolls.
    Select(std::vector<std::string> options, int rows = 4);
    float height(float width) const override;  // the label and the visible rows
    Layout layout() const override;
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;  // a valid index
    std::string format(const int& value) const override;  // the option's name
    std::string search_text() const override;  // the option names
    int options() const override;
    void strings(Strings& s) override;
```

2-5 options in a pill with a sliding highlight (Group::segmented), beside the label or under it when the row is narrow; the value is the option's index.

```cpp
class Segmented : public Component<int> {
    // options: their names as written in code.
    explicit Segmented(std::vector<std::string> options);
    float height(float width) const override;  // one field row, or two when it wraps
    Layout layout() const override;
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;  // a valid index
    std::string format(const int& value) const override;  // the option's name
    std::string search_text() const override;  // the option names
    int options() const override;
    void strings(Strings& s) override;
```

A colour swatch that opens a picker (Group::color). Users can animate the colour (rainbow, pulse, gradient); read it with Var::live().

```cpp
class Color : public Component<ImVec4> {
    // alpha: the picker edits opacity too.
    explicit Color(bool alpha = true);
    Layout layout() const override;
    bool draw(Ctx& c, ImVec4& value) override;
    void clamp(ImVec4& value) const override;  // channels into 0..1
    bool bindable() const override;
```

A key chip (Group::keybind): click to capture, right-click for hold / toggle / always.

```cpp
class KeybindRow : public Component<Keybind> {
    Layout layout() const override;
    bool draw(Ctx& c, Keybind& value) override;
};
```

A text field (Group::input).

```cpp
class Input : public Component<std::string> {
    // hint: grey text while the field is empty.
    explicit Input(std::string hint = {});
    Layout layout() const override;
    bool draw(Ctx& c, std::string& value) override;
```

An editable list of strings (Group::list): add, remove, drag to reorder.

```cpp
class List : public Component<std::vector<std::string>> {
    // hint: grey text in the add field while it's empty ("" : "Add an entry").
    explicit List(std::string hint = {});
    float height(float width) const override;  // grows and shrinks with its rows
    Layout layout() const override;
    bool draw(Ctx& c, std::vector<std::string>& value) override;
```

A smoothing curve editor (Group::curve): click to add a point, drag to move it, double-click a point to remove it.

```cpp
class CurveEditor : public Component<Curve> {
    float height(float width) const override;  // label row and a 132 design px canvas
    Layout layout() const override;
    bool draw(Ctx& c, Curve& value) override;
    void clamp(Curve& value) const override;  // sorted, inside the unit square, ends at x = 0 and 1
```

A muted paragraph that wraps to the row (Group::text). Its text is the row's label.

```cpp
class Text : public Component<void> {
    float height(float width) const override;  // the wrapped text's height
    Layout layout() const override;
    void draw(Ctx& c) override;
};
```

A thin line between rows (Group::separator).

```cpp
class Separator : public Component<void> {
    float height(float width) const override;  // 9 design px
    Layout layout() const override;
    void draw(Ctx& c) override;
};
```

A full-width button (Group::button). Its text is the row's label.

```cpp
class Button : public Component<void> {
    // on_click: called when clicked. icon: TS_ICON_* or nullptr. primary: filled with the accent.
    Button(std::function<void()> on_click, const char* icon = nullptr, bool primary = false)
        : on_click_(std::move(on_click)), icon_(icon ? icon : ""), primary_(primary);
    float height(float width) const override;  // 34 design px
    Layout layout() const override;
    void draw(Ctx& c) override;
```

An inset canvas the app draws into (Group::preview), e.g. a live preview of the settings around it.

```cpp
class Preview : public Component<void> {
    // height: design px. draw: called with the card's draw list and the canvas corners (screen pixels).
    Preview(float height, std::function<void(ImDrawList*, ImVec2 min, ImVec2 max)> draw);
    float height(float width) const override;
    Layout layout() const override;
    void draw(Ctx& c) override;
```

Raw ImGui inside the card (Group::custom). The row is as tall as what fn drew last frame.

```cpp
class Custom : public Component<void> {
    // fn: called with the row's width in pixels; ImGui's item width is set to it.
    explicit Custom(std::function<void(float width)> fn);
    float height(float width) const override;
    Layout layout() const override;
    void draw(Ctx& c) override;
```

Draw the control into ctx.control (the cursor starts at its top-left) and return true when you changed the value.

```cpp
template <class T> using Fn = std::function<bool(Ctx&, T& value)>;
// Layout of a Lambda row.
struct Opts {
    float height = 32.f;  // design px: the row's height (a field row; switches are 30, sliders 44)
    float control_width = 0.f;  // design px; 0: the width the built-in combos and inputs use
    float min_width = 0.f;  // design px: the narrowest the control can be (Base::min_control_width); 0: none
    bool full_width = false;  // no label column: the control spans the row
};
```

A row whose control is a function (Group::control, Group::custom_row): the quickest way to a row of your own when it needs no per-row state or hooks.

```cpp
template <class T>
class Lambda : public Component<T> {
    // fn draws the control; o sets the row's height and columns.
    Lambda(Fn<T> fn, Opts o = {});
    float height(float width) const override;
    Layout layout() const override;
    float control_width(float width) const override;
    float min_control_width() const override;
    bool draw(Ctx& c, T& value) override;
```

Lambda for display-only rows: fn draws the row and has no value.

```cpp
template <>
class Lambda<void> : public Component<void> {
    // fn draws the row; o sets its height and columns.
    Lambda(std::function<void(Ctx&)> fn, Opts o = {});
    float height(float width) const override;
    Layout layout() const override;
    float control_width(float width) const override;
    float min_control_width() const override;
    void draw(Ctx& c) override;
```
