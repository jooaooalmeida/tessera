# Writing a component

A component is a kind of row in a group card. Tessera owns the row: the label column (search
highlight, info icon, binds icon, badge, modified dot), the tooltip, greying (`enabled_if`, the
group's header switch), the right-click menu (reset, copy, paste, value binds, the app's own
`menu_item`s), attachments (`.color()`), undo, configs and search. The component
supplies what differs: its height, how the row is carved, and the control.

This file is the API. Where the class goes depends on where you are: in an app, your own files
(`app.md`); in the Tessera repository, `include/tessera/component.h` + `src/components/<name>.cpp`
(`repo.md`). Examples to read: the built-ins in Tessera's `src/components/` (slider, combo,
select, list, curve) and the demo's `Stars` class in `examples/demo.cpp`.

## Contents
- Value type
- The class and its hooks
- Drawing
- Wiring it up
- The ts::ui twin
- Tests
- Changing a built-in
- Checklist

## Value type

Pick one of the types Tessera stores: `bool`, `int`, `float`, `ImVec4` (colour), `ImVec2`,
`ts::Keybind`, `uint64_t` (bitmask), `std::string`, `std::vector<std::string>`, `ts::Curve` - or
`void` for a display-only row (no setting, no menu). A new value type is a foundation change
(config codec, text form, undo, value binds): propose it separately instead of slipping it in.

A date could be an `int` (days since an epoch) or a `std::string` (ISO date); a log-scale slider
is still a `float` - the scale is how it's drawn and edited, not how it's stored.

## The class and its hooks

```cpp
// an app's own file, or include/tessera/component.h for a built-in (with doc comments)
class DatePicker : public ts::component::Component<int> {
public:
    // first, last: the range, in days since 1970-01-01.
    DatePicker(int first, int last) : first_(first), last_(last) {}
    float height(float width) const override;            // style::metrics().field
    Layout layout() const override { return Layout::Full; }
    bool draw(Ctx& c, int& value) override;
    void clamp(int& value) const override;               // into [first, last]
    std::string format(const int& value) const override; // "2026-11-23"

private:
    int first_, last_;                 // the range
    int month_shown_ = -1;             // per-row state: the month the popover shows
};
```

| Hook | Default | Implement it when |
|---|---|---|
| `bool draw(Ctx&, T& value)` | (required) | always. Return `true` only in frames where you changed the value: undo, `on_change` and configs follow from that |
| `float height(float width) const` | `style::metrics().field` | the row isn't a field row. Pixels, for a row `width` pixels wide; `metrics()` has `row` (30 dp, switches), `field` (32), `slider` (44), `button` (34) |
| `Layout layout() const` | `Label` | `Label`: Tessera draws the label column and gives you `c.control`. `Full`: you get the whole row (`c.row`) and draw the label yourself (`draw_label()`, or a `ts::ui` control after `next_control_is_row(c)`) |
| `float control_width(float width) const` | about half the row | a `Label`-layout control needs another width |
| `float min_control_width() const` | 0 | the control can't shrink below a width without crowding (fixed-size parts, or it stretches to fill like segmented buttons). Narrower rows put the label on its own line above the control, which then spans the row. Controls that draw past the left of `c.control` are measured and widened anyway, but declaring it avoids the one-frame jump |
| `void clamp(T&) const` | accept anything | the value has bounds. Values from configs, the clipboard and value binds go through it |
| `std::string format(const T&) const` | Tessera's text | the binds editor should show the value as your control does |
| `bool bindable() const` | bool, int, float | value binds ("hold Alt: 10") make sense for another type, or not for yours |
| `int options() const` | 0 | the int value picks one of n options (value binds then step to the next one) |
| `void strings(Strings&)` | none | the row shows translatable text besides its label and tooltip (option names: `s.list("options", source_, shown_)`) |
| `std::string search_text() const` | none | search should match words besides the label (option names) |
| `Box attachment_line(const Ctx&) const` | end of the label column | a `Full` layout has its label somewhere else (sliders: the label line, before the value) |

Protected helpers on `Base`: `label()`, `tooltip_text()`, `badge_text()`, `draw_label(c, pos, h,
hover, max_w)`, `tooltip(hovered)`, `next_control_is_row(c)`, and on `Component<T>`: `setting()`
(the row's `Var<T>`, for `ts::ui` calls that take a setting).

Per-row state (an open popover's month, a drag, an editor buffer, animations by key) goes in
members: there's one instance per row. Small structs Tessera needs to see go in `ts::detail` in
the header (see `detail::ListState`).

## Drawing

What `Ctx` gives you: `row`, `label`, `control` (screen-pixel `Box`es, already carved), `hover`
and `enabled` (animated 0..1), `disabled`, `dl` (the card's draw list), and `attachments` (room
taken by an attached colour swatch at the end of `attachment_line()`). The ImGui cursor starts at
`c.control.min`.

- **Reuse a `ts::ui` control when one fits.** `next_control_is_row(c)` makes the next `ts::ui`
  control span the row at its exact width and take the row's label and decorations:
  ```cpp
  bool Slider::draw(Ctx& c, float& value) {
      next_control_is_row(c);
      return ui::slider(label(), &value, min_, max_, fmt_.c_str());
  }
  ```
- **Otherwise draw it yourself** with the foundation modules, as `select.cpp` and `curve.cpp` do:
  `Box` carving (`take_left/right/top`, `inset`, `right(w, h)`), `ts::draw` (`text_in`, `icon_in`,
  `field`, `card`, `badge`, `check_mark`, `stroke`, `polyline`), colours from `style::colors()`
  through `style::col()`, `style::mix()`.
- **Hit areas** with `ImGui::InvisibleButton`, then draw yourself. Hover and press animations are
  keyed by the item: `animation::anim(ImGui::GetID("h"), hovered ? 1.f : 0.f, 18.f)` inside the
  row's ID scope (Tessera pushes one per row), so neighbouring rows don't share them.
- **Popups** through `ui::toggle_popover` / `ui::begin_popover` / `ui::end_popover` (anchored,
  animated, one at a time), menus through `ui::menu_item`. Not `ImGui::BeginPopup`.
- **Tooltips** through `tooltip(hovered)` (the row's) or `ui::tooltip(hovered, key, text)`.
- **Text fields**: `ui::input(label, &text, hint, on_enter)`; exact widths with
  `ui::set_next_width(px)` (`ImGui::SetNextItemWidth` rounds down to whole pixels).
- **Not public, so not available**: `imgui_internal.h` (`ImGui::GetActiveID`, `ClearActiveID`,
  `ImHashStr`, `IM_PI`...). Public replacements: `ui::release_focus()`, `ImGui::GetID`, a local
  pi constant.
- Literals: `using namespace style::literals;` inside `namespace ts::component` gives `30_dp`.

## Wiring it up

- Anyone adds any component with `group.add<C>(id, label, default, constructor args...)` (value
  rows) or `group.add<C>(label, args...)` (display-only). Most components need nothing more.
- In the Tessera repository, a **builder** on `shell::Group` (like `g.slider(...)`) only for
  components used widely (see `repo.md`).
- The setting's path is `<tab>.<subtab>.<id>`; translations use the same key (`.tooltip`,
  `.options`, your `strings()` suffixes). Choose ids you won't need to rename.
- In the Tessera repository: unique `static` names across `src/` and a demo row (see `repo.md`).

## The ts::ui twin

If the control is useful on plain values outside groups (in a host window), the same drawing
should back a `ts::ui::<name>(label, T*, ...)` function: one implementation, not two. The
existing `ts::ui` controls live in `src/ui/ui.cpp` on cores in `src/ui/controls*.cpp`; a
component that reuses one calls it through `next_control_is_row(c)`. For a new control, decide
where the shared drawing lives and keep `src/components/` public-only.

## Tests

In the Tessera repository, write `tests/<name>_test.cpp` after `tests/component_test.cpp` and
register it (`repo.md`); in an app, use the same pattern if the project has tests, and exercise
it by hand either way (`app.md`). The test sees only the public header
(`#error` if `TESSERA_IMPLEMENTATION` leaks in), uses the headless helpers from `tests/smoke.h`
(`frame(n)`, `click(pos, button)`, `g_display`) and checks, through public calls:

- it draws at the right size and in the right place (record `c.row` / `c.control` from a
  subclass, or check `height()`);
- mouse (and keyboard, if any) edit the value;
- an edit is one undo step and marks the config dirty (`settings::can_undo`, `config::dirty`);
- save and load restore it (`config::save` / `config::load`);
- `clamp` rejects bad values (`set()` a bad value, `config::export_text`, `config::reset`,
  `config::import_text`, then check it was clamped);
- for options: `format`, `strings` (export a language template and look for the key).

Prove each check can fail once (break the behaviour, see the `CHECK` fail, put it back).

## Changing a built-in

Keep its value type, setting paths and translation keys unless the change is about them. Add
options as constructor parameters with defaults (or a new hook), document them in the header,
and keep the `Group` builder's existing signature working by adding an overload or a defaulted
parameter. Render-diff must stay `same` on every page unless the change is visible by design.

## Checklist

- [ ] class in the right place (app: your files; repository: `component.h` + `src/components/`)
- [ ] only the public API; colours, sizes and timing from tokens
- [ ] `clamp` / `format` / `options` / `strings` / `search_text` as the value needs
- [ ] tested (public test where the project has them; by hand in an app) and each check shown to fail
- [ ] verified: app - builds warning-free and runs (`app.md`); repository - the full list (`repo.md`)
