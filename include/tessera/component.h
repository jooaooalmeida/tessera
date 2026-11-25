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
namespace detail { struct Row; struct RowAccess; struct StringsAccess; }
namespace detail {
// Per-row state of built-in components (component::List, FileCombo). Private: the fields may
// change at any time.
struct ListState {
    // a row: animates in, out and between places by entry text (repeated entries by occurrence)
    struct Entry { std::string key; int dup = 0; float y = 0.f, t = 0.f, lift = 0.f, order = 0.f; bool alive = true; };
    std::vector<Entry> rows;     // entries, including ones animating out
    std::string add_buf;         // the add field
    bool init = false;           // rows were synced once (the first ones don't animate in)
    float shown = 1.f;           // rows the box is tall enough for (eased)
    int drag_row = -1;           // entry being dragged
    float drag_grab = 0.f;       // where in the row it was grabbed (pixels)
    int edit_row = -1;           // entry being edited (double-click)
    std::string edit_buf;        // its text
    bool edit_focus = false;     // give the editor the keyboard next frame
    int edit_frames = 0;         // frames since editing began
    bool add_active = false;     // the add field had the keyboard (last frame)
};
// A cached folder listing, rescanned when it comes back into view, when the app regains focus or
// after Tessera changes the folder itself, never on a timer (scans can stall on slow drives).
struct Rescan {
    int epoch = -1, frame = -2;  // files epoch and frame of the last check
    bool due();                  // whether to rescan now (records this check)
};
} // namespace detail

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
    float attachments = 0.f;    // pixels at the right end of attachment_line() taken by the row's attachments, with the gap after them (0: none); the row's ts::ui control keeps its label clear of them
};

// How Tessera carves a row.
enum class Layout : uint8_t {
    Label,   // a label column on the left, drawn by Tessera; the control gets the right part
    Full,    // no label column: the control spans the row and draws the label itself if it has one (draw_label)
};

// Translatable text a component shows besides its label and tooltip (option names, units).
// Tessera hands one to Base::strings() when it applies a language and when it writes the
// language template; the component names each text and says where its translation goes.
class Strings {
public:
    // One text. suffix names it in language files ("<row key>.<suffix>"), source is the text as
    // written in code, shown receives the translation (source when the language has none).
    void text(const char* suffix, const std::string& source, std::string& shown);
    // A list of texts (option names): one line in language files, items joined with " | ".
    // shown receives the translated list (source unless the line has as many items).
    void list(const char* suffix, const std::vector<std::string>& source, std::vector<std::string>& shown);

private:
    friend struct detail::StringsAccess;
    Strings() = default;   // made by Tessera (detail::StringsAccess)
    std::string key_;   // the row's translation key
    std::function<void(const std::string& key, const std::string& source, std::string& shown)> text_;   // what text() does
    std::function<void(const std::string& key, const std::vector<std::string>& source, std::vector<std::string>& shown)> list_;   // what list() does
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
    // The narrowest the control can be drawn without crowding or overlapping, in pixels (Layout::Label
    // with a label only). The control column never gets less; when that leaves the label too little
    // room, Tessera puts the label on a line of its own above the control, which then spans the row.
    // Default: 0 (no minimum). A control that draws past the left edge of its box is measured and
    // given the room it took on the next frame, so this mostly matters for controls that stretch
    // to fill whatever width they get (segmented buttons, a row of chips).
    virtual float min_control_width() const { return 0.f; }
    // Extra words the menu's search matches besides the label and tooltip (option names). Default: none.
    virtual std::string search_text() const { return {}; }
    // For int values that pick one of n options: n, so value binds can step to the next option.
    // Default: 0 (not a choice).
    virtual int options() const { return 0; }
    // Name the component's translatable text (see Strings). Default: none.
    virtual void strings(Strings& s) { (void)s; }
    // The line the row's attachments sit on (the colour swatch of Ref::color()), in screen pixels:
    // Tessera draws them at its right end, centred vertically, before the component draws, and
    // reports their width in Ctx::attachments. Default: the end of the label column (Layout::Label),
    // or the part of the first field-high line left of control_width() (Layout::Full).
    virtual Box attachment_line(const Ctx& c) const;
    // The slider options Ref::step / log_scale / ticks / stop / soft_range write to, if the
    // component has any. Default: nullptr (those calls do nothing).
    virtual ui::SliderOpts* slider_opts() { return nullptr; }
    // The text field options Ref::password / max_length / allow_chars / validate write to, if the
    // component has a text field. Default: nullptr (those calls do nothing).
    virtual ui::InputOpts* input_opts() { return nullptr; }
    // After the row went back to its default (right-click Reset, or a reset of its card, page or
    // tab) or took a pasted value (right-click Paste, or a paste of its card, page or tab): drop
    // per-row state that no longer fits (a selection, a scroll position). Default: nothing.
    virtual void on_reset() {}
    virtual void on_paste() {}

    // Type-erased entry points, implemented by Component<T>.
    virtual bool step_erased(void* value, int dir, bool big) { (void)value; (void)dir; (void)big; return false; }
    virtual bool press_erased(void* value) { (void)value; return false; }
    virtual bool pressable_erased() const { return false; }
    virtual bool menu_erased(void* value) { (void)value; return false; }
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
    // The row's tooltip and badge as shown (translated); "" without one.
    const char* tooltip_text() const;
    const char* badge_text() const;
    // The next ts::ui control drawn is this row's control: it spans the row (c.row's width, exactly)
    // and takes the row's label, tooltip and decorations (search highlight, info and binds icons,
    // badge, the modified dot) instead of its label argument's, always drawing as labelled. Call it
    // right before that control:
    //   next_control_is_row(c); return ui::slider(label(), &v, 0.f, 10.f);
    void next_control_is_row(const Ctx& c) const;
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
    // binds go through it (the row's default doesn't: it may sit outside on purpose, like a combo's
    // -1 for "nothing chosen"). Default: accept anything.
    virtual void clamp(T& value) const { (void)value; }
    // Whether the right-click menu offers value binds ("hold Alt: 10"). Default: bool, int and float.
    virtual bool bindable() const { return std::is_same_v<T, bool> || std::is_same_v<T, int> || std::is_same_v<T, float>; }
    // The value as text for the binds editor; "" (the default) uses Tessera's own formatting.
    virtual std::string format(const T& value) const { (void)value; return {}; }
    // Rows of its own in the row's right-click menu, after Reset / Copy / Paste and any
    // Ref::menu_item()s: draw ui::menu_item()s and return true when one changed the value (undo,
    // on_change and configs follow). Default: none.
    virtual bool menu(T& value) { (void)value; return false; }
    // The keyboard and gamepad, while the row has the menu's focus: Left / Right (dir -1 / +1; big
    // with Shift, or a shoulder button held) change the value; return true when it did (clamp()
    // runs after). Default: a bool goes off / on, an int that picks one of options() moves to the
    // option before / after.
    virtual bool step(T& value, int dir, bool big) {
        (void)big;
        if constexpr (std::is_same_v<T, bool>) { bool nv = dir > 0; if (nv == value) return false; value = nv; return true; }
        if constexpr (std::is_same_v<T, int>) {
            int n = options();
            if (n <= 0) return false;
            int nv = std::min(std::max(value + (dir > 0 ? 1 : -1), 0), n - 1);
            if (nv == value) return false;
            value = nv;
            return true;
        }
        (void)value; (void)dir;
        return false;
    }
    // Enter / Space / the gamepad's A on the focused row; return true when the value changed.
    // Default: a bool flips, an int choice moves to the next option (round to the first).
    virtual bool press(T& value) {
        if constexpr (std::is_same_v<T, bool>) { value = !value; return true; }
        if constexpr (std::is_same_v<T, int>) {
            int n = options();
            if (n <= 1) return false;
            value = (value + 1) % n;
            return true;
        }
        (void)value;
        return false;
    }

    bool has_value() const final { return true; }                                                         // Base: a value row

protected:
    // The row's setting: Var::set() on it fires on_change and counts as an edit (undo, configs).
    Var<T> setting() const { return Var<T>(detail::row_setting(row())); }

public:
    bool draw_erased(Ctx& c, void* value) final { return draw(c, *static_cast<T*>(value)); }              // Base: calls draw()
    void clamp_erased(void* value) const final { clamp(*static_cast<T*>(value)); }                        // Base: calls clamp()
    bool bindable_erased() const final { return bindable(); }                                             // Base: calls bindable()
    std::string format_erased(const void* value) const final { return format(*static_cast<const T*>(value)); }   // Base: calls format()
    bool menu_erased(void* value) final { return menu(*static_cast<T*>(value)); }                          // Base: calls menu()
    bool step_erased(void* value, int dir, bool big) final { return step(*static_cast<T*>(value), dir, big); }   // Base: calls step()
    bool press_erased(void* value) final { return press(*static_cast<T*>(value)); }                        // Base: calls press()
};

// A display-only row: no setting, no right-click menu.
template <>
class Component<void> : public Base {
public:
    using Value = void;
    // Draw the row. The ImGui cursor starts at ctx.control's top-left.
    virtual void draw(Ctx& c) = 0;
    // Enter / Space / the gamepad's A on the focused row (a button clicks). Return true when it did
    // something; rows that never do (text, alerts) also return false from pressable().
    virtual bool press() { return false; }
    virtual bool pressable() const { return false; }

    bool has_value() const final { return false; }                                         // Base: no value
    bool draw_erased(Ctx& c, void* value) final { (void)value; draw(c); return false; }   // Base: calls draw()
    bool press_erased(void* value) final { (void)value; return press(); }                 // Base: calls press()
    bool pressable_erased() const final { return pressable(); }                           // Base: calls pressable()
};

// ---------------------------------------------------------------------------------------------
// Built-in components. Group's builders are short forms: g.toggle("aim", "Aim") is
// g.add<component::Toggle>("aim", "Aim", false).
// ---------------------------------------------------------------------------------------------

// A switch row (Group::toggle). Clicking anywhere on the row flips it; a colour swatch attached
// with Ref::color() sits before the switch.
class Toggle : public Component<bool> {
public:
    float height(float width) const override;   // style::metrics().row
    Layout layout() const override { return Layout::Full; }
    Box attachment_line(const Ctx& c) const override;   // just before the switch (a checkbox: the row's end)
    bool draw(Ctx& c, bool& value) override;

protected:
    bool checkbox_ = false;   // a box on the left instead of a switch on the right
};

// A checkbox row (Group::checkbox): the same as Toggle, with a box before the label.
class Checkbox : public Toggle {
public:
    Checkbox() { checkbox_ = true; }
};

// A slider row (Group::slider): label and value on top (click the value to type one), the track
// below. Arrow keys nudge a hovered slider (Shift: 10 steps).
class Slider : public Component<float> {
public:
    // min, max: the range. fmt: printf format of the value, which also sets the precision values
    // are rounded to ("%.1f").
    Slider(float min, float max, std::string fmt = "%.1f") : min_(min), max_(max), fmt_(std::move(fmt)) {}
    float height(float width) const override;   // style::metrics().slider (more with stops)
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, float& value) override;
    Box attachment_line(const Ctx& c) const override;   // the label line, before the value
    void clamp(float& value) const override;     // into [min, max] (not with soft_range), on the step
    std::string format(const float& value) const override;
    ui::SliderOpts* slider_opts() override { return &opts_; }
    void strings(Strings& s) override;           // the stops' labels
    bool step(float& value, int dir, bool big) override;   // by the step, or 1% of the range (10% big)

private:
    float min_, max_;                // the range
    std::string fmt_;                // printf format
    ui::SliderOpts opts_;            // step, log scale, ticks, stops
    std::vector<std::string> stop_src_;   // stop labels as written
};

// The same for whole numbers (Group::slider with ints).
class IntSlider : public Component<int> {
public:
    // min, max: the range. fmt: printf format of the value ("%d", "%d%%").
    IntSlider(int min, int max, std::string fmt = "%d") : min_(min), max_(max), fmt_(std::move(fmt)) {}
    float height(float width) const override;   // style::metrics().slider (more with stops)
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, int& value) override;
    Box attachment_line(const Ctx& c) const override;   // the label line, before the value
    void clamp(int& value) const override;       // into [min, max] (not with soft_range), on the step
    std::string format(const int& value) const override;
    ui::SliderOpts* slider_opts() override { return &opts_; }
    void strings(Strings& s) override;           // the stops' labels
    bool step(int& value, int dir, bool big) override;   // by the step, or 1 (10 big)

private:
    int min_, max_;                  // the range
    std::string fmt_;                // printf format
    ui::SliderOpts opts_;            // step, log scale, ticks, stops
    std::vector<std::string> stop_src_;   // stop labels as written
};

// A two-handle slider (Group::range); the value is (low, high).
class Range : public Component<ImVec2> {
public:
    // min, max: the range. fmt: printf format of each end ("%.0f").
    Range(float min, float max, std::string fmt = "%.0f") : min_(min), max_(max), fmt_(std::move(fmt)) {}
    float height(float width) const override;   // style::metrics().slider (more with stops)
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, ImVec2& value) override;
    Box attachment_line(const Ctx& c) const override;   // the label line, before the value
    void clamp(ImVec2& value) const override;    // both ends into [min, max], low <= high, on the step
    bool bindable() const override { return true; }
    std::string format(const ImVec2& value) const override;
    ui::SliderOpts* slider_opts() override { return &opts_; }
    void strings(Strings& s) override;           // the stops' labels

private:
    float min_, max_;                // the range
    std::string fmt_;                // printf format of each end
    ui::SliderOpts opts_;            // step, log scale, ticks, stops
    std::vector<std::string> stop_src_;   // stop labels as written
};

// A field that opens a list of options (Group::combo); the value is the option's index.
class Combo : public Component<int> {
public:
    // options: their names as written in code (translated through the language file).
    explicit Combo(std::vector<std::string> options) : source_(options), shown_(std::move(options)) {}
    // With icons, greyed-out options, headings and separators (ui::Option).
    explicit Combo(std::vector<ui::Option> options);
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;       // a valid index
    std::string format(const int& value) const override;   // the option's name
    std::string search_text() const override;    // the option names
    int options() const override { return (int)source_.size(); }
    void strings(Strings& s) override { s.list("options", source_, shown_); }

private:
    std::vector<std::string> source_, shown_;   // option names as written / translated
    std::vector<ui::Option> opts_;              // icons, greying and headings (empty: plain names)
};

// A combo whose options come and go (files in a folder): the value is the picked option's stored
// text. Settings > Interface > Language uses it.
class FileCombo : public Component<std::string> {
public:
    // refresh fills the option names and the value stored for each. It runs when the row comes
    // back into view, when the app regains focus and when the list is opened, never on a timer.
    using Refresh = std::function<void(std::vector<std::string>& names, std::vector<std::string>& values)>;
    explicit FileCombo(Refresh refresh);
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, std::string& value) override;
    std::string search_text() const override;    // the option names

private:
    Refresh refresh_;                            // lists the options
    std::vector<std::string> names_, values_;    // shown names, stored values
    detail::Rescan rescan_;                      // when to call refresh_
};

// A combo with a check box per option (Group::multi); the value is a bitmask (bit i = option i,
// up to 60 options).
class Multi : public Component<uint64_t> {
public:
    // options: their names as written in code.
    explicit Multi(std::vector<std::string> options) : source_(options), shown_(std::move(options)) {}
    explicit Multi(std::vector<ui::Option> options);   // with icons, greying, headings
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, uint64_t& value) override;
    void clamp(uint64_t& value) const override;  // only bits of existing options
    bool bindable() const override { return true; }
    std::string format(const uint64_t& value) const override;   // the picked names
    std::string search_text() const override;    // the option names
    void strings(Strings& s) override { s.list("options", source_, shown_); }

private:
    std::vector<std::string> source_, shown_;   // option names as written / translated
    std::vector<ui::Option> opts_;              // icons, greying and headings (empty: plain names)
};

// An always-visible list of options (Group::select); the value is the option's index.
class Select : public Component<int> {
public:
    // options: their names as written in code. rows: how many show before the list scrolls.
    Select(std::vector<std::string> options, int rows = 4) : source_(options), shown_(std::move(options)), rows_(rows) {}
    float height(float width) const override;   // the label and the visible rows
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;       // a valid index
    std::string format(const int& value) const override;   // the option's name
    std::string search_text() const override;    // the option names
    int options() const override { return (int)source_.size(); }
    void strings(Strings& s) override { s.list("options", source_, shown_); }

private:
    std::vector<std::string> source_, shown_;   // option names as written / translated
    int rows_;                                  // visible rows
};

// 2-5 options in a pill with a sliding highlight (Group::segmented), beside the label or under it
// when the row is narrow; the value is the option's index.
class Segmented : public Component<int> {
public:
    // options: their names as written in code.
    explicit Segmented(std::vector<std::string> options) : source_(options), shown_(std::move(options)) {}
    float height(float width) const override;   // one field row, or two when it wraps
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;       // a valid index
    std::string format(const int& value) const override;   // the option's name
    std::string search_text() const override;    // the option names
    int options() const override { return (int)source_.size(); }
    void strings(Strings& s) override { s.list("options", source_, shown_); }

private:
    std::vector<std::string> source_, shown_;   // option names as written / translated
};

// A colour swatch that opens a picker (Group::color). Users can animate the colour (rainbow,
// pulse, gradient); read it with Var::live().
class Color : public Component<ImVec4> {
public:
    // alpha: the picker edits opacity too.
    explicit Color(bool alpha = true) : alpha_(alpha) {}
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, ImVec4& value) override;
    void clamp(ImVec4& value) const override;    // channels into 0..1
    bool bindable() const override { return true; }

private:
    bool alpha_;                     // opacity is editable
};

// A key chip (Group::keybind): click to capture, right-click for hold / toggle / always.
class KeybindRow : public Component<Keybind> {
public:
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, Keybind& value) override;
};

// A text field (Group::input).
class Input : public Component<std::string> {
public:
    // hint: grey text while the field is empty.
    explicit Input(std::string hint = {}) { opts_.hint = std::move(hint); }
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, std::string& value) override;
    ui::InputOpts* input_opts() override { return &opts_; }

private:
    ui::InputOpts opts_;             // hint, password, limits, validation
};

// An editable list of strings (Group::list): add, remove, drag to reorder, double-click an entry
// to edit it. Pasting several lines into the add field adds each line. Entries are unique.
class List : public Component<std::vector<std::string>> {
public:
    // hint: grey text in the add field while it's empty ("" : "Add an entry"). reorder_only: the
    // entries can be dragged into a new order, nothing more (no add field, remove or editing).
    explicit List(std::string hint = {}, bool reorder_only = false) : reorder_only_(reorder_only) { opts_.hint = std::move(hint); }
    float height(float width) const override;   // grows and shrinks with its rows
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, std::vector<std::string>& value) override;
    ui::InputOpts* input_opts() override { return &opts_; }   // the add field's (and the entry editor's)

private:
    friend struct detail::RowAccess;
    ui::InputOpts opts_;             // add field hint, limits, validation
    detail::ListState state_;        // row animations, drag and the add field
    bool reorder_only_ = false;      // drag to reorder only
};

// A path with a browse button that opens the system's file dialog (Group::file).
class FilePath : public Component<std::string> {
public:
    explicit FilePath(ui::FileOpts opts = {}) : opts_(std::move(opts)) {}
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, std::string& value) override;

private:
    ui::FileOpts opts_;              // folder or file, filters, title, hint
};

// A colour gradient (Group::gradient): drag stops, click the bar to add one, click a stop to pick
// its colour, drag it off (or right-click it) to remove it.
class GradientEditor : public Component<Gradient> {
public:
    bool draw(Ctx& c, Gradient& value) override;
    Layout layout() const override { return Layout::Full; }
    void clamp(Gradient& value) const override { value.normalize(); }
    std::string format(const Gradient& value) const override;   // "3 stops"
};

// A smoothing curve editor (Group::curve): click to add a point, drag to move it, double-click a
// point to remove it.
class CurveEditor : public Component<Curve> {
public:
    float height(float width) const override;   // label row and a 132 design px canvas
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, Curve& value) override;
    void clamp(Curve& value) const override;     // sorted, inside the unit square, ends at x = 0 and 1
    bool menu(Curve& value) override;            // presets: linear, ease in / out / in-out, S-curve

private:
    int handle_ = -1;                // the point being dragged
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
    bool press() override { if (on_click_) on_click_(); return true; }   // the keyboard / gamepad clicks it
    bool pressable() const override { return true; }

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

// A column of radio buttons under the label (Group::radio); the value is the option's index.
// Use it over Combo when there are few options and seeing them all helps.
class Radio : public Component<int> {
public:
    // options: their names as written in code.
    explicit Radio(std::vector<std::string> options) : source_(options), shown_(std::move(options)) {}
    float height(float width) const override;   // the label line and 28 design px per option
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;       // a valid index
    std::string format(const int& value) const override;   // the option's name
    std::string search_text() const override;    // the option names
    int options() const override { return (int)source_.size(); }
    void strings(Strings& s) override { s.list("options", source_, shown_); }

private:
    std::vector<std::string> source_, shown_;   // option names as written / translated
};

// Pills that each turn an option on or off (Group::chips), wrapping onto more lines under the
// label as needed: a visible alternative to Multi. The value is a bitmask (bit i = option i, up to
// 60 options).
class Chips : public Component<uint64_t> {
public:
    // options: their names as written in code.
    explicit Chips(std::vector<std::string> options) : source_(options), shown_(std::move(options)) {}
    float height(float width) const override;   // the label line and as many lines of chips as they need
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, uint64_t& value) override;
    void clamp(uint64_t& value) const override;  // only bits of existing options
    bool bindable() const override { return true; }
    std::string format(const uint64_t& value) const override;   // the picked names
    std::string search_text() const override;    // the option names
    void strings(Strings& s) override { s.list("options", source_, shown_); }

private:
    std::vector<std::string> source_, shown_;   // option names as written / translated
};

// A number between - and + buttons (Group::stepper), for small whole numbers where a slider is too
// coarse or too wide. Click or hold a button to step; arrow keys step while the row is hovered.
class Stepper : public Component<int> {
public:
    // min, max: the range. step: how much a click adds or takes away. fmt: printf format of the
    // value ("%d", "%d px").
    Stepper(int min, int max, int step = 1, std::string fmt = "%d") : min_(min), max_(max), step_(step < 1 ? 1 : step), fmt_(std::move(fmt)) {}
    Layout layout() const override { return Layout::Label; }
    float control_width(float width) const override;   // 116 design px
    float min_control_width() const override;          // the same: the buttons never squeeze
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;       // into [min, max]
    std::string format(const int& value) const override;
    ui::SliderOpts* slider_opts() override { return &opts_; }   // Ref::step changes the step
    bool step(int& value, int dir, bool big) override;   // by the step (ten steps big)

private:
    int min_, max_, step_;           // the range and the step
    std::string fmt_;                // printf format
    ui::SliderOpts opts_;            // step (> 0: overrides step_)
};

// A progress bar with the label and a percentage above it (Group::progress). Display-only: the app
// reports progress through a function, read every frame.
class Progress : public Component<void> {
public:
    // value: progress in 0..1, or a negative number while it's unknown (the bar then sweeps back and
    // forth). fmt: printf format of the percentage (0..100), "" to hide it.
    // cancel: an x after the bar that calls it (stop a download); nullptr: none. While the value
    // moves, the time left is estimated from its pace and shown beside the percentage.
    explicit Progress(std::function<float()> value, std::string fmt = "%.0f%%", std::function<void()> cancel = nullptr)
        : value_(std::move(value)), fmt_(std::move(fmt)), cancel_(std::move(cancel)) {}
    float height(float width) const override;   // 38 design px
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;

private:
    std::function<float()> value_;   // the progress, read each frame
    std::string fmt_;                // printf format of the percentage
    std::function<void()> cancel_;   // the cancel button's action
    float shown_ = -1.f;             // the bar's eased fill (0..1); < 0 before the first frame
    float rate_ = 0.f;               // progress per second, smoothed (the time left)
    float last_v_ = -1.f;            // the value and time the rate was last measured at
    double last_t_ = 0.0;            // (seconds, animation::time)
};

// The tone of an Alert: its colour and default icon (ui::Tone).
using Tone = ui::Tone;

// A callout (Group::alert): a tinted box with an icon, a bold title (the row's label) and a
// wrapping body. Display-only.
class Alert : public Component<void> {
public:
    // tone: colour and default icon. body: the text under the title, translated through the
    // language file ("<row key>.body"). icon: TS_ICON_*, nullptr for the tone's own.
    explicit Alert(Tone tone, std::string body = {}, const char* icon = nullptr) : tone_(tone), body_src_(body), body_(std::move(body)), icon_(icon ? icon : "") {}
    float height(float width) const override;   // the title and the wrapped body, padded
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;
    void strings(Strings& s) override { s.text("body", body_src_, body_); }

private:
    Tone tone_;                         // colour and default icon
    std::string body_src_, body_;       // body as written / translated
    std::string icon_;                  // TS_ICON_* or "" (the tone's)
};

// A read-only value beside the label (Group::info): a version, a status, a count. Display-only:
// the app supplies the text through a function, read every frame.
class Info : public Component<void> {
public:
    // value: the text shown on the right. icon: TS_ICON_* before it, or nullptr.
    // refresh: a button after the value that calls it (re-read a status); nullptr: none.
    // Clicking the value copies it.
    explicit Info(std::function<std::string()> value, const char* icon = nullptr, std::function<void()> refresh = nullptr)
        : value_(std::move(value)), icon_(icon ? icon : ""), refresh_(std::move(refresh)) {}
    float height(float width) const override;   // style::metrics().row
    Layout layout() const override { return Layout::Label; }
    float control_width(float width) const override;   // the value's width, at most 60% of the row
    void draw(Ctx& c) override;

private:
    std::function<std::string()> value_;   // the text, read each frame
    std::string icon_;                     // TS_ICON_* or ""
    std::function<void()> refresh_;        // the refresh button's action
    double copied_at = -10.0;              // when the value was last copied ("Copied" shows a moment)
};

// One button of a Buttons row.
struct ButtonItem {
    std::string label;                  // its text as written in code (translated through the language file)
    std::function<void()> on_click;     // called when clicked (after the confirming click, with confirm)
    const char* icon = nullptr;         // TS_ICON_* before the text, or nullptr
    bool primary = false;               // filled with the accent
    bool danger = false;                // destructive: red
    bool confirm = false;               // the first click asks "Click to confirm" for 3 s; the second runs it
};

// Several buttons sharing a row (Group::buttons), each as wide as the others: Save / Load / Delete.
// Display-only.
class Buttons : public Component<void> {
public:
    // items: the buttons, left to right.
    explicit Buttons(std::vector<ButtonItem> items);
    float height(float width) const override;   // style::metrics().button
    Layout layout() const override { return Layout::Full; }
    void draw(Ctx& c) override;
    std::string search_text() const override;    // the button labels
    void strings(Strings& s) override { s.list("buttons", source_, shown_); }

private:
    std::vector<ButtonItem> items_;             // the buttons
    std::vector<std::string> source_, shown_;   // labels as written / translated
    int armed_ = -1;                            // the confirm button waiting for its second click
    double armed_at_ = 0.0;                     // when it was armed (animation::time())
};

// Days since 1970-01-01 (negative before it) of a date in the proleptic Gregorian calendar.
// month 1..12, day 1..31.
int date_days(int year, int month, int day);
// The date of a day count from date_days(): year, month 1..12, day 1..31 (any may be nullptr).
void date_ymd(int days, int* year, int* month, int* day);
// Today in the computer's local time zone, as date_days().
int today_days();
// A date as the language writes it (ui.date_format, "%d/%m/%Y" in English): what DatePicker shows.
std::string date_text(int days);

// A date field that opens a calendar (Group::date); the value is days since 1970-01-01
// (date_days()), so dates compare and subtract as plain ints. Shown in the language's date format
// (ui.date_format); month and weekday names come from ui.months and ui.weekdays.
class DatePicker : public Component<int> {
public:
    // first, last: the earliest and latest dates that can be picked, as date_days().
    DatePicker(int first = -719162, int last = 2932896) : first_(first), last_(last) {}   // default: years 0001..9999
    Layout layout() const override { return Layout::Label; }
    float control_width(float width) const override;   // 152 design px
    float min_control_width() const override;          // the same
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;       // into [first, last]
    bool bindable() const override { return false; }
    std::string format(const int& value) const override;   // the date as shown

private:
    int first_, last_;               // the range
};

// A field showing a span of dates that opens a calendar with quick ranges (Group::date_range). The
// value is (first day, last day) as date_days() numbers in an ImVec2 (exact: every date fits a
// float), so `int(v.y - v.x) + 1` is its length in days.
class DateRange : public Component<ImVec2> {
public:
    // first, last: the earliest and latest dates that can be picked, as date_days().
    DateRange(int first = -719162, int last = 2932896) : first_(first), last_(last) {}
    Layout layout() const override { return Layout::Label; }
    float control_width(float width) const override;   // 228 design px
    float min_control_width() const override;          // 180 design px
    bool draw(Ctx& c, ImVec2& value) override;
    void clamp(ImVec2& value) const override;      // whole days in [first, last], in order
    bool bindable() const override { return false; }
    std::string format(const ImVec2& value) const override;   // "first - last" in the date format
    std::string search_text() const override;     // the quick ranges' names

private:
    int first_, last_;               // the range of pickable dates
};

// A code editor under its label (Group::code): highlighted, monospace, line numbers. The expand
// button beside the label opens the same text in a modal, with room to work.
class Code : public Component<std::string> {
public:
    // language: highlighting (ui::CodeLanguage::lua() ...; nullptr: plain). lines: visible lines.
    explicit Code(const ui::CodeLanguage* language = nullptr, int lines = 8) : language_(language), lines_(lines < 2 ? 2 : lines) {}
    float height(float width) const override;   // the label line and the editor
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, std::string& value) override;

private:
    const ui::CodeLanguage* language_;   // highlighting
    int lines_;                          // visible lines in the row
};

// A multi-line text field under its label (Group::textarea): notes, a message, a list of words.
class TextArea : public Component<std::string> {
public:
    // hint: grey text while the field is empty. lines: visible lines before it scrolls.
    explicit TextArea(std::string hint = {}, int lines = 4) : hint_(std::move(hint)), lines_(lines < 1 ? 1 : lines) {}
    float height(float width) const override;   // the label line and the field
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, std::string& value) override;

private:
    std::string hint_;               // shown while empty
    int lines_;                      // visible lines
    bool active_ = false;            // being edited (last frame): the frame lights up
};

// Draw the control into ctx.control (the cursor starts at its top-left) and return true when you
// changed the value.
template <class T> using Fn = std::function<bool(Ctx&, T& value)>;
// Layout of a Lambda row.
struct Opts {
    float height = 32.f;        // design px: the row's height (a field row; switches are 30, sliders 44)
    float control_width = 0.f;  // design px; 0: the width the built-in combos and inputs use
    float min_width = 0.f;      // design px: the narrowest the control can be (Base::min_control_width); 0: none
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
    float min_control_width() const override { return std::round(style::dp(opts_.min_width)); }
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
    float min_control_width() const override { return std::round(style::dp(opts_.min_width)); }
    void draw(Ctx& c) override { if (fn_) fn_(c); }

private:
    std::function<void(Ctx&)> fn_;   // draws the row
    Opts opts_;                      // height and columns
};

// The same with state kept per row (a scroll position, an expanded flag, a cache): Tessera keeps
// one S per row, value-initialised, and hands it to fn every frame (Group::control<T, S>).
template <class T, class S> using StateFn = std::function<bool(Ctx&, T& value, S& state)>;
template <class T, class S>
class LambdaWithState : public Component<T> {
public:
    // fn draws the control; o sets the row's height and columns.
    LambdaWithState(StateFn<T, S> fn, Opts o = {}) : fn_(std::move(fn)), opts_(o) {}
    float height(float width) const override { (void)width; return std::round(style::dp(opts_.height > 0.f ? opts_.height : 32.f)); }
    Layout layout() const override { return opts_.full_width ? Layout::Full : Layout::Label; }
    float control_width(float width) const override {
        return opts_.control_width > 0.f ? std::min(width, std::round(style::dp(opts_.control_width))) : Base::control_width(width);
    }
    float min_control_width() const override { return std::round(style::dp(opts_.min_width)); }
    bool draw(Ctx& c, T& value) override { return fn_ && fn_(c, value, state_); }
    S& state() { return state_; }   // the row's state

private:
    StateFn<T, S> fn_;   // draws the control
    Opts opts_;          // height and columns
    S state_{};          // kept between frames
};

} // namespace component
} // namespace ts
