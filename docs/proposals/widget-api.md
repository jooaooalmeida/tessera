# Proposal: a public widget toolkit

Status: draft, for discussion. Nothing here is implemented yet.

## The problem

Tessera's public API is very good at *building a menu*: tabs, groups, the built-in item types,
overlays, toasts, configs. It is weak at *extending* one. Everything a host needs to make its own
widget look and behave like Tessera's lives in the private section of the header:

| Needed for a custom widget | Today |
|---|---|
| Theme colours (surface, border, text, muted, accent, on-accent...) | private (`T()`), so hosts hard-code hex values that go stale when the user changes theme or accent |
| The live accent (rainbow / pulse / gradient) | reachable only as `ts::get<ImVec4>("settings.theme.accent").live()`, an undocumented path |
| Scale (`_dp`), font sizes (`c.fs`) | private; hosts multiply by `ts::scale()` and guess the base sizes |
| Animation (`anim()`, `anim_k`, `ease_out`, `motion()`) | private, so custom widgets ignore *Animation speed* and *Reduce motion* |
| Layout (`Box`, `text_in`, `icon_in`, `text_size`) | private, so hosts hand-compute offsets that the README says Tessera avoids |
| Tooltip (`tip()`) | private, so hosts fall back to `ImGui::SetTooltip`, which looks nothing like Tessera |
| Popovers (`popup_open`, `begin_popup_anim`, `menu_row`) | private, so hosts use `ImGui::BeginPopup`, which closes instantly, can't animate and repositions itself to the mouse on its first visible frame |
| Buttons, field frames, badges, cards, shadows | private |
| A custom *setting* row inside a group | `Group::custom(fn(width))` gives raw ImGui: no label column, tooltip, right-click reset/copy/paste, modified dot, search highlight, `enabled_if` greying, undo or config dirtiness |

The result is the same in every project that goes beyond the built-in items: either it copies
private declarations out of the single header (fragile: they can change at any commit), or it
re-draws Tessera's look by hand (more code, and it drifts). Hosts that render on demand also trip
over animation timing, because nothing tells them when Tessera still needs frames.

### Example from a real host

Lucent (a video player) needed a track picker opened from a button, styled tooltips and a few
buttons. With today's API that took a hand-written popup (~60 lines, and it opened at the mouse
because of ImGui's hidden first frame), a copied palette, and in the end a header re-declaring
seven private functions. With the API below the picker is about 12 lines (see the end).

## Goals

1. **Anything Tessera draws, a host can draw**, with the same call the library uses internally.
   The private helpers become thin wrappers over the public ones, so there is one implementation.
2. **No hand-tuned constants in host code.** Sizes come from the scale, colours from the theme,
   timings from the animation settings. *Interface scale*, *Reduce motion*, *High contrast*,
   light/dark and the accent apply to host widgets automatically.
3. **Usable anywhere**: inside a group card, in an overlay, in the host's own ImGui windows (HUDs,
   app chrome, editors). Immediate mode, plain values in and out.
4. **Custom settings are first-class**: a host-drawn row gets every behaviour built-in rows have.
5. **Additive and stable.** Nothing existing changes. New calls live in clearly named namespaces
   and are documented as stable API.

## Proposed API

Names are suggestions. Everything below is in `namespace ts`.

### 1. Theme and metrics: `ts::style`

```cpp
namespace style {
struct Colors {
    ImVec4 bg, sidebar, surface, raised, hover, border;   // neutrals, darkest to lightest
    ImVec4 text, muted, faint;                            // text levels
    ImVec4 accent, accent_text, on_accent;                // accent, accent readable as text, ink on accent
    ImVec4 danger, warning, success, info;
};
const Colors& colors();                 // current theme (animated while it transitions)
ImVec4 accent(float along = 0.f);       // live accent: rainbow / pulse / gradient position 0..1
ImU32  col(const ImVec4& c, float alpha = 1.f);   // with the current fade (popups, overlays) applied

float dp(float v);                      // design pixels -> physical pixels (scale + DPI)
float font_size(Text role = Text::Body);   // Body, Small, Label, Title, Heading
ImFont* font(Weight w = Weight::Regular);  // Regular, Bold (existing font_body/font_bold stay)
float rounding(Shape s = Shape::Control);  // Control, Card, Pill
}
```

`ts::style::colors().accent` replaces both the private `T()` and the undocumented settings path.
High contrast and light mode come for free.

### 2. Motion: `ts::motion`

```cpp
namespace motion {
float anim(ImGuiID id, float target, float speed = 14.f);   // eased value, honours Animation speed
float anim(const void* key, float target, float speed = 14.f);
float ease_out(float t);
float distance(float px);     // 0 with Reduce motion (for slides and nudges)
bool  reduced();
}
```

Exactly the helpers the built-in widgets use, so a host's hover fade matches a toggle's.

### 3. Drawing and layout: `ts::draw`, `ts::Box`

Promote `Box` (with `take_left/right/top`, `inset`, `left/right`) and these helpers unchanged:
`text_in`, `text_size`, `add_text`, `icon_in`, `icon_centered`, `card`, `shadow`, `badge`,
`gradient_rect`, `checker`, `check_mark`. They already exist and are the best part of the codebase
to share: cap-height centring and physical-pixel snapping are exactly what hosts get wrong.

### 4. Immediate-mode controls: `ts::ui`

The built-in items, usable on plain values anywhere (no `Setting` needed):

```cpp
namespace ui {
bool button(const char* id, const char* label, const ButtonOpts& o = {});   // icon, primary, danger, size
bool icon_button(const char* id, const char* icon, const IconButtonOpts& o = {});   // round, lit
bool toggle(const char* id, bool* v);
bool checkbox(const char* id, bool* v);
bool slider(const char* id, float* v, float min, float max, const char* fmt = "%.1f");
bool slider(const char* id, int* v, int min, int max, const char* fmt = "%d");
bool segmented(const char* id, int* sel, std::initializer_list<const char*> options);
bool combo(const char* id, int* sel, const std::vector<std::string>& options);
bool input(const char* id, std::string* text, const char* hint = nullptr);
bool color(const char* id, ImVec4* c, bool alpha = true);
void badge(const char* text);           // "NEW"
void tooltip(const char* text);         // attach to the last item (delay + fade), like ImGui::SetItemTooltip
void tooltip(bool hovered, const void* key, const char* text);   // free-form targets (draw-list widgets)
}
```

Each returns true when the value changed (or the button was clicked), the ImGui convention. Sizes
default to the same row metrics the menu uses, so a host settings window built from these looks
like a Tessera tab.

### 5. Popovers and menus

```cpp
namespace ui {
enum class Side { Below, Above, Right, Left };
struct PopoverOpts {
    float width = 0.f;            // 0: fit content
    Side side = Side::Below;      // flips when it would leave the screen
    float align = 0.f;            // 0 start, 0.5 centre, 1 end, along the anchor
    ImRect anchor = {};           // default: the last item (the button that opened it)
};
void open_popover(const char* id);      // anchors to the last item
void toggle_popover(const char* id);    // the opener closes it again
bool popover_open(const char* id);
bool begin_popover(const char* id, const PopoverOpts& o = {});   // true while visible (also while fading out)
void end_popover();
void close_popover();                    // from inside: after picking a row

// menu content
void menu_header(const char* title, const char* hint = nullptr);
bool menu_item(const char* label, const MenuItemOpts& o = {});   // icon, hint, checked, enabled, danger
void menu_separator();
}
```

This is the existing `popup_open` / `begin_popup_anim` / `menu_row` machinery (fade and slide both
ways, outside-click and Esc to close, one at a time, no hidden first frame) plus anchoring:
`side`, `align` and screen-edge flipping, which every host otherwise computes by hand. The anchor
is stored when the popover opens, so it stays attached to its button even if the cursor moves.

Right-click menus are the same thing with the anchor at the mouse:
`ui::open_context_menu(id)` / `begin_context_menu(id)`.

### 6. Custom settings in groups

A host-drawn row that behaves like a built-in item:

```cpp
// value-backed row: saved in configs, undoable, resettable, searchable, bindable to keys if T supports it
template <class T>
Ref<T> Group::widget(std::string_view id, std::string_view label, T def, WidgetFn<T> draw, WidgetOpts o = {});

struct WidgetCtx {
    Box row, label, control;     // carved by Tessera: label column on the left, control on the right
    float hover, active, enabled;   // animated 0..1 states for the row
    bool disabled;               // greyed out by enabled_if / a header switch
};
template <class T> using WidgetFn = std::function<bool(WidgetCtx&, T& value)>;   // return true when changed
// WidgetOpts: height (or a height function), full_width (no label column), wraps_label
```

Tessera draws the label (with search highlight, modified dot, badge and keybind icon), shows the
tooltip, handles right-click reset / copy / paste / key binds, greys the row when disabled, and
records the change in undo and config state when the function returns true. The host only draws
the control into `ctx.control` with `ts::draw` and `ts::ui`.

`Group::custom(fn(width))` stays for display-only content, and gains an overload that receives a
`WidgetCtx` so it can use the same row box and colours.

Also useful on every `Ref`: `.menu_item(label, icon, fn)` to add a row to that setting's
right-click menu ("Pick file...", "Detect automatically").

### 7. Host integration

Small additions that every embedding needs sooner or later:

```cpp
bool needs_frame();       // an animation, toast, tooltip delay or popover fade is still running
bool wants_mouse();       // the menu, a popover or a draggable overlay is under the cursor
bool wants_keyboard();    // a text field or key capture has focus (don't run host shortcuts)
```

- `needs_frame()` lets power-saving hosts (tools, players, editors) stop rendering when idle
  without freezing a toast half way or skipping an animation.
- Tessera should clamp its own animation delta (for example to 1/30 s). Hosts that idle otherwise
  hand it a delta of several seconds on the next frame, and the first toast after an idle stretch
  appears with no animation at all. The demo never shows this because it renders continuously.
- `wants_mouse()` / `wants_keyboard()` are the Tessera-aware versions of ImGui's `WantCapture*`:
  they include popovers and key capture, so a host can route a click to its viewport or a key to
  its shortcuts correctly.

## Compatibility and implementation

- **Additive only.** No existing call changes. The private helpers keep their names and become
  wrappers around the public ones (or the other way round), so there is one implementation.
- **Stability.** Everything in `ts::style`, `ts::motion`, `ts::draw`, `ts::ui` and `Group::widget` is
  documented as stable; the rest of the private section stays private and free to change.
- **Order of work** (each step useful on its own):
  1. `style`, `motion`, `draw` and `Box`: mostly moving declarations to the public section.
  2. `ui::tooltip`, popovers and menus, with anchoring and edge flipping.
  3. Host integration: `needs_frame()`, delta clamp, `wants_mouse/keyboard`.
  4. `ui::` controls on plain values (refactor the item widgets to draw from a value pointer).
  5. `Group::widget<T>` and `Ref::menu_item`.
- **Tests.** The smoke test gains a host that builds a custom widget, a popover and a tooltip
  with only public calls, renders frames headlessly and checks: no private symbol is referenced,
  popover anchoring and flipping, the delta clamp, and that `Group::widget` changes are undoable
  and saved.
- **Docs.** A "Custom widgets" chapter in `docs/getting-started.md`, and the demo gains a tab
  built only from the new API.

## What a host's code looks like afterwards

The track picker from the example, opened from a button in a host's own window:

```cpp
if (ts::ui::icon_button("##subs", TS_ICON_CAPTIONS, {.lit = ts::ui::popover_open("subs")}))
    ts::ui::toggle_popover("subs");
ts::ui::tooltip("Subtitles (S)");

if (ts::ui::begin_popover("subs", {.width = ts::style::dp(300), .side = ts::ui::Side::Above, .align = 0.5f})) {
    ts::ui::menu_header("Subtitles", "3 tracks");
    if (ts::ui::menu_item("Off", {.checked = none_selected})) { select(0); ts::ui::close_popover(); }
    for (auto& t : tracks)
        if (ts::ui::menu_item(t.title.c_str(), {.hint = t.lang.c_str(), .checked = t.selected})) {
            select(t.id);
            ts::ui::close_popover();
        }
    ts::ui::end_popover();
}
```

And a custom setting row, for example a file picker that saves with configs and resets from the
right-click menu like any other item:

```cpp
auto video_dir = g.widget<std::string>("video_dir", "Video folder", "", [](ts::WidgetCtx& w, std::string& v) {
    ts::Box b = w.control;
    bool changed = false;
    if (ts::ui::button("##browse", "Browse", {.icon = TS_ICON_FOLDER_OPEN})) changed = pick_folder(v);
    ts::draw::text_in(b.take_left(b.w() - ts::style::dp(90)), v.empty() ? "Not set" : v.c_str(),
                      {.color = ts::style::colors().muted});
    return changed;
}).tooltip("Where the player looks for the next episode");
```

## Open questions

- Options structs with designated initialisers need C++20; with C++17 they would be plain structs
  with chainable setters (`ButtonOpts().icon(...).primary()`). Which does Tessera prefer?
- Should `ts::ui` controls also accept a `Var<T>`, so a host widget can edit a Tessera setting
  directly (and get undo) without being a `Group::widget`?
- Is `ts::style::col()` applying the current fade the right default, or should fades be explicit?
- Naming: `ts::ui` vs `ts::widgets`, `popover` vs `popup` (the code says popup, the behaviour is a popover).
