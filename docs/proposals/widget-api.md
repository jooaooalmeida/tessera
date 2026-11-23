# Proposal: a public UI toolkit

Status: accepted, implemented in the steps listed under *Order of work*. The next direction (a
Component API and an Overlay API that the built-ins use too) is planned in
[`architecture.md`](architecture.md). This document records the
design and the decisions taken while reviewing it; `docs/getting-started.md` ("Custom controls and
overlays") is the user-facing guide.

## Terms

Tessera already uses the word **widgets** for *overlays*: Settings > Overlays > Widgets lists the
watermark, the graphs, the keybind list and the host's own overlays. To keep that meaning intact,
this toolkit never calls anything a widget:

| Term | Meaning |
|---|---|
| **UI toolkit** | the public drawing and interaction API described here (`ts::style`, `ts::motion`, `ts::draw`, `ts::Box`, `ts::ui`) |
| **control** | one interactive element drawn with the toolkit: a button, a switch, a slider, a popover row, or a host-drawn row in a group |
| **custom control** | a host-drawn row in a group that saves, undoes and resets like a built-in item (`Group::control<T>`) |
| **overlay** | something drawn on screen every frame, menu open or not (unchanged; the Settings page still says "Widgets") |

## The problem

Tessera's public API is very good at *building a menu*: tabs, groups, the built-in item types,
overlays, toasts, configs. It was weak at *extending* one. Everything a host needs to make its own
control look and behave like Tessera's lived in the private section of the header:

| Needed for a custom control | Before |
|---|---|
| Theme colours (surface, border, text, muted, accent, on-accent...) | private (`T()`), so hosts hard-code hex values that go stale when the user changes theme or accent |
| The live accent (rainbow / pulse / gradient) | reachable only as `ts::get<ImVec4>("settings.theme.accent").live()`, an undocumented path |
| Scale (`_dp`), font sizes (`c.fs`) | private; hosts multiply by `ts::scale()` and guess the base sizes |
| Animation (`anim()`, `anim_k`, `ease_out`, `motion()`) | private, so custom controls ignore *Animation speed* and *Reduce motion* |
| Layout (`Box`, `text_in`, `icon_in`, `text_size`) | private, so hosts hand-compute offsets that the README says Tessera avoids |
| Tooltip (`tip()`) | private, so hosts fall back to `ImGui::SetTooltip`, which looks nothing like Tessera |
| Popovers (`popup_open`, `begin_popup_anim`, `menu_row`) | private, so hosts use `ImGui::BeginPopup`, which closes instantly, can't animate and repositions itself to the mouse on its first visible frame |
| Buttons, field frames, badges, cards, shadows | private |
| A custom *setting* row inside a group | `Group::custom(fn(width))` gives raw ImGui: no label column, tooltip, right-click reset/copy/paste, modified dot, search highlight, `enabled_if` greying, undo or config dirtiness |
| Fixed on-screen host UI (a control bar, a "Skip intro" prompt, a corner HUD) | overlays are always draggable while the menu is open, always listed in Settings, and drawn on the background draw list, so they can't hold a button |

The result is the same in every project that goes beyond the built-in items: either it copies
private declarations out of the single header (fragile: they can change at any commit), or it
re-draws Tessera's look by hand (more code, and it drifts). Hosts that render on demand also trip
over animation timing, because nothing tells them when Tessera still needs frames.

### Example from a real host

Lucent (a video player) needed a track picker opened from a button, styled tooltips and a few
buttons. With the old API that took a hand-written popup (~60 lines, and it opened at the mouse
because of ImGui's hidden first frame), a copied palette, and in the end a header re-declaring
seven private functions. With the API below the picker is about 12 lines (see the end). Its control
bar and "Skip intro" prompt also want to be overlays that stay put and take clicks.

## Goals

1. **Anything Tessera draws, a host can draw**, with the same call the library uses internally.
   The private helpers are thin wrappers over the public ones (or the other way round), so there is
   one implementation.
2. **No hand-tuned constants in host code.** Sizes come from the scale, colours from the theme,
   timings from the animation settings. *Interface scale*, *Reduce motion*, *High contrast*,
   light/dark and the accent apply to host controls automatically.
3. **Usable anywhere**: inside a group card, in an overlay, in the host's own ImGui windows (HUDs,
   app chrome, editors). Immediate mode, plain values in and out.
4. **Custom settings are first-class**: a host-drawn row gets every behaviour built-in rows have.
5. **Host UI on screen**: overlays can be fixed, anchored to a screen edge, host-controlled and
   interactive.
6. **Additive and stable.** Nothing existing changes. New calls live in clearly named namespaces
   and are documented as stable API.

## Language level: C++20

Tessera now requires **C++20** (GCC 10+, Clang 12+, MSVC 2019 16.8+ / VS 2022+, Xcode 14+). The
options structs are plain aggregates, so hosts write designated initialisers:

```cpp
ts::ui::button("Save", {.icon = TS_ICON_SAVE, .primary = true});
```

Fields are listed in declaration order, as C++20 requires; every field has a default, so any subset
may be given. Nothing else in the codebase depends on C++20 features yet.

## API

Everything below is in `namespace ts`. The header groups it under *UI toolkit* with a note that it
is stable API.

### 1. Theme and metrics: `ts::style`

```cpp
namespace style {
struct Colors {
    ImVec4 bg, sidebar, surface, raised, hover, border;   // neutrals, darkest to lightest
    ImVec4 text, muted, faint;                            // text levels
    ImVec4 accent, accent_text, on_accent;                // accent, accent readable as text, ink on accent
    ImVec4 shadow, danger, warning, success, info;
};
const Colors& colors();                 // current theme (animated while it transitions)
ImVec4 accent(float along = 0.f);       // live accent: rainbow / pulse / gradient position 0..1
bool   dark();
ImU32  col(const ImVec4& c, float alpha = 1.f);   // current fade and disabled dimming applied
ImU32  panel_col(const ImVec4& c, float alpha = 1.f);   // a panel's base (see push_panel_fade)
void   push_fade(float f);              // fade what follows (multiplies the style alpha)
void   push_panel_fade(float f);        // fade a panel: its base first, then its content
void   pop_fade();

float  dp(float v);                     // design pixels (100% scale) -> logical pixels
enum class TextSize { Body, Control, Small, Hint, Tiny, Title };
float  text_size(TextSize s = TextSize::Body);
enum class Weight { Regular, Bold };
ImFont* font(Weight w = Weight::Regular);
enum class Shape { Small, Control, Card, Window };
float  rounding(Shape s = Shape::Control);
struct Metrics { float row, field, slider, button, gap, pad; };   // already scaled
Metrics metrics();
}
```

`ts::style::colors()` is the private `Theme` (the internal type is now an alias of
`style::Colors`), so there is one palette. High contrast and light mode come for free.

`dp()` converts to logical pixels, like every ImGui coordinate; the DPI factor (framebuffer scale)
is applied by the renderer as before, and text is snapped to physical pixels by `ts::draw`.

### 2. Motion: `ts::motion`

```cpp
namespace motion {
float anim(ImGuiID id, float target, float speed = 14.f);   // eased value, honours Animation speed
float anim(const void* key, float target, float speed = 14.f);
float anim(const char* str_id, float target, float speed = 14.f);   // ImGui::GetID(str_id)
float factor(float speed);    // per-frame easing factor (for values you keep yourself)
float ease_out(float t);
float distance(float px);     // 0 with Reduce motion (for slides and nudges)
bool  reduced();
float dt();                   // this frame's animation delta (clamped, see host integration)
double time();
}
```

Exactly the helpers the built-in controls use, so a host's hover fade matches a switch's.

### 3. Drawing and layout: `ts::draw`, `ts::Box`

`Box` moved to the public header unchanged (`at`, `w/h/size/center`, `inset`, `take_left/right/top`,
`left/right`), plus `take_bottom`, `empty` and `contains`. The drawing helpers became `ts::draw`, each drawing into the current window's draw
list unless one is passed:

```cpp
namespace draw {
enum class Align { Left, Center, Right };
struct TextOpts {
    ImVec4 color = {0, 0, 0, -1};   // alpha < 0: the theme's text colour
    float alpha = 1.f;
    style::TextSize size = style::TextSize::Body;
    float px = 0.f;                 // explicit size in pixels (overrides size)
    style::Weight weight = style::Weight::Regular;
    Align align = Align::Left;
    ImDrawList* dl = nullptr;
};
void   text_in(const Box& b, const char* s, const TextOpts& o = {});   // cap-height centred, clipped if too long
void   text(ImVec2 p, const char* s, const TextOpts& o = {}, float wrap = 0.f);   // top-left at p (align: p is the left edge, centre or right edge)
ImVec2 text_size(const char* s, const TextOpts& o = {}, float wrap = 0.f);
struct IconOpts { ImVec4 color = {0, 0, 0, -1}; float alpha = 1.f; float px = 0.f; ImDrawList* dl = nullptr; };
void   icon_in(const Box& b, const char* icon, const IconOpts& o = {});   // centred on its ink
void   icon_at(ImVec2 center, const char* icon, const IconOpts& o = {});
void   card(const Box& b, float alpha = 1.f, float rounding = -1.f, ImDrawList* dl = nullptr);
void   shadow(const Box& b, float rounding, float alpha = 1.f, float spread = 1.f, ImDrawList* dl = nullptr);
void   field(const Box& b, float hover, float active, float rounding = -1.f, ImDrawList* dl = nullptr);
float  badge(ImVec2 left_center, const char* text, float alpha = 1.f, ImDrawList* dl = nullptr);
void   gradient_rect(const Box& b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1, ImDrawList* dl = nullptr);
void   checker(const Box& b, float rounding, float cell = 5.f, ImDrawList* dl = nullptr);
void   check_mark(ImVec2 top_left, float size, float t, ImVec4 color, float thickness = 2.f, ImDrawList* dl = nullptr);
void   arc(ImVec2 center, float r, float a0, float a1, ImVec4 color, float thickness, ImDrawList* dl = nullptr);
float  cap_height(style::TextSize s = style::TextSize::Body, style::Weight w = style::Weight::Regular);
}
```

Colours are given as theme `ImVec4`s; the helpers apply the current fade, so a host never has to
remember `style::col()`. Cap-height centring and physical-pixel snapping are exactly what hosts got
wrong by hand.

### 4. Immediate-mode controls: `ts::ui`

The built-in items, usable on plain values anywhere (no `Setting` needed). Labels follow ImGui's
convention: text before `##` is shown, the rest only makes the id unique. With a visible label the
control draws a full menu row (label on the left, control on the right, the width of the content
region); with `##id` only the control itself is drawn.

```cpp
namespace ui {
struct ButtonOpts { const char* icon = nullptr; bool primary = false; bool danger = false; ImVec2 size = {0, 0}; };   // size: design px, x 0 fit, x < 0 fill
bool button(const char* label, const ButtonOpts& o = {});
struct IconButtonOpts { bool lit = false; bool round = false; bool flat = false; float size = 0.f; const char* tooltip = nullptr; };
bool icon_button(const char* id, const char* icon, const IconButtonOpts& o = {});
bool toggle(const char* label, bool* v);
bool checkbox(const char* label, bool* v);
bool slider(const char* label, float* v, float min, float max, const char* fmt = "%.1f");   // bare: just the track
bool slider(const char* label, int* v, int min, int max, const char* fmt = "%d");
bool range(const char* label, ImVec2* lo_hi, float min, float max, const char* fmt = "%.0f");
bool segmented(const char* label, int* sel, std::initializer_list<const char*> options);
bool segmented(const char* label, int* sel, const std::vector<std::string>& options);
bool combo(const char* label, int* sel, const std::vector<std::string>& options);
bool multi(const char* label, uint64_t* mask, const std::vector<std::string>& options);
bool input(const char* label, std::string* text, const char* hint = nullptr);
bool color(const char* label, ImVec4* c, bool alpha = true);
bool keybind(const char* label, Keybind* k);
void badge(const char* text);
void tooltip(const char* text);                                  // the last item, like ImGui::SetItemTooltip
void tooltip(bool hovered, const void* key, const char* text);   // free-form targets
}
```

Each returns true when the value changed (or the button was clicked), the ImGui convention. The
built-in items now draw through the same code: a toggle row in a group and `ui::toggle("Loop", &v)`
are one implementation (the item adds its label decorations, search highlight and bindings). Each
control is one ImGui item group, so `ui::tooltip()` and `ImGui::IsItemHovered()` right after it
cover the whole row. A labelled control is as wide as the content region, a bare one has its
natural width (or ImGui's item width); `ImGui::SetNextItemWidth()` overrides both. Controls drawn
outside `ts::render()` push Tessera's font and ImGui style while they draw. `range` and `multi`
were added beyond the original list because the item code already had them.

### 5. Popovers and menus

```cpp
namespace ui {
enum class Side { Below, Above, Right, Left };
struct PopoverOpts {
    float width = 0.f;            // 0: fit the content
    Side side = Side::Below;      // flips to the opposite side when it would leave the screen
    float align = 0.f;            // along the anchor: 0 start, 0.5 centre, 1 end
    float gap = 6.f;              // design px between anchor and popover
    float padding = 6.f;          // design px inside
    Box anchor = {};              // all zero: the rect captured by open_popover (the last item)
};
void open_popover(const char* id);      // anchors to the last item
void toggle_popover(const char* id);    // the opener closes it again
void close_popover(const char* id = nullptr);   // nullptr: the one being drawn
bool popover_open(const char* id);
bool begin_popover(const char* id, const PopoverOpts& o = {});   // true while visible (also while fading out)
void end_popover();

void open_context_menu(const char* id);           // anchored at the mouse
bool begin_context_menu(const char* id, float width = 0.f);
void end_context_menu();

// menu content
void menu_header(const char* title, const char* hint = nullptr);
struct MenuItemOpts { const char* icon = nullptr; const char* hint = nullptr; bool checked = false; bool enabled = true; bool danger = false; bool keep_open = false; };
bool menu_item(const char* label, const MenuItemOpts& o = {});
void menu_separator();
}
```

This is the existing popup machinery (fade and slide both ways, outside-click and Esc to close, one
at a time, no hidden first frame) plus anchoring: `side`, `align` and screen-edge flipping. The
anchor rect is stored when the popover opens, so it stays attached to its button even if the cursor
moves; the popover slides in from its anchor's side. Ids use the current ImGui id stack, so open and
begin the popover in the same window and id scope (and call `popover_open` during a frame). The
first time a popover opens, one invisible frame measures its content, so it never appears at a
guessed size or on the wrong side; later opens reuse the measurement. A popover opened from inside
another (a combo in a popover) keeps its parent open, and clicks in it don't close the parent.

Right-click menus are the same thing with the anchor at the mouse; they flip left and up near the
screen edges.

### 6. Custom controls in groups

```cpp
struct ControlCtx {
    Box row, label, control;        // carved by Tessera: label column on the left, control on the right
    float hover;                    // animated 0..1, the row under the mouse
    float enabled;                  // animated 0..1, 0 while greyed out
    bool disabled;                  // greyed out by enabled_if / a header switch
    ImDrawList* dl;
};
template <class T> using ControlFn = std::function<bool(ControlCtx&, T& value)>;   // return true when changed
struct ControlOpts {
    float height = 32.f;            // design px (a field row); the label row is centred in it
    float control_width = 0.f;      // design px; 0: the width the built-in combos use
    bool full_width = false;        // no label column: the control spans the row
};

template <class T>   // the function parameter is std::type_identity_t<ControlFn<T>>, so T comes from def and lambdas convert
Ref<T> Group::control(std::string_view id, std::string_view label, T def, ControlFn<T> draw, ControlOpts o = {});
Group& Group::custom_row(std::function<void(ControlCtx&)> fn, ControlOpts o = {});   // display-only, same row box
```

`T` is any value type Tessera stores (`bool`, `int`, `float`, `ImVec4`, `ImVec2`, `Keybind`,
`uint64_t`, `std::string`, `std::vector<std::string>`, `Curve`). Tessera draws the label (with
search highlight, modified dot, badge, tooltip icon), shows the tooltip, handles right-click reset /
copy / paste, greys the row when disabled, and records the change in undo and config state when the
function returns true. Value binds (key -> value) are offered for `bool`, `int` and `float`
controls. The host only draws the control into `ctx.control` with `ts::draw` and `ts::ui`.

*Naming:* `Group::control` matches the other builders, which are named after what they add
(`toggle`, `slider`, `combo`); the thing added is a control whose look the host supplies.
`custom_setting` was the alternative, but "setting" is the internal storage type and a control
need not be the only thing a setting has (colours and keys attach to toggles). `Group::custom`
keeps its meaning (raw ImGui) and `custom_row` is its row-shaped sibling, named apart so lambdas
taking `float` and `ControlCtx&` never make an ambiguous overload.

Also on every `Ref`: `.menu_item(label, icon, fn)` (or `.menu_item(label, fn)`) adds a row to that
setting's right-click menu, after a separator below Reset / Copy / Paste ("Pick file...", "Detect
automatically"). It works on built-in items too. The function runs after the menu closes, so it may
open popovers of its own. Custom controls show up in search results by label; `custom_row`s, like
`Group::custom`, don't.

### 7. Host integration

```cpp
bool needs_frame();       // an animation, toast, tooltip delay, popover fade or pending save is still running
bool wants_mouse();       // the menu, a popover, an interactive overlay, a toast or an overlay drag is under the cursor
bool wants_keyboard();    // a text field or key capture has focus (don't run host shortcuts)
```

- `needs_frame()` lets power-saving hosts (tools, players, editors) stop rendering when idle
  without freezing a toast half way or skipping an animation. Call it after `ts::render()`.
- Tessera clamps its own animation delta to 1/30 s. Hosts that idle otherwise hand it a delta of
  several seconds on the next frame, and the first toast after an idle stretch appeared with no
  animation at all. Below 30 fps animations therefore run slightly slower rather than skipping.
- `wants_mouse()` / `wants_keyboard()` are the Tessera-aware versions of ImGui's `WantCapture*`:
  they include popovers, toasts, overlays and key capture, so a host can route a click to its
  viewport or a key to its shortcuts correctly.
- Toolkit calls work outside `ts::render()` too (in the host's own windows, before or after it).
  Popovers opened there push Tessera's font and style for their content; tooltips set after
  `ts::render()` show on the next frame.

### 8. Overlays for host UI

Overlays were built for the menu's own HUD pieces: the user drags them while the menu is open, and
Settings > Overlays toggles them. A host's own on-screen UI needs other behaviour. Options, all
defaulting to today's behaviour so existing overlays are unchanged:

```cpp
enum class Anchor { None, TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
struct OverlayOpts {
    bool draggable = true;      // the user moves it while the menu is open (position saved per machine)
    bool listed = true;         // a toggle in Settings > Overlays, saved in configs. false: host-controlled
                                // (set_visible), not saved, not in Settings
    bool interactive = false;   // drawn in its own borderless window: ts::ui controls, popovers and ImGui
                                // widgets work in it, and it takes the clicks over it. false: click-through
    Anchor anchor = Anchor::None;   // None: default_pos(); otherwise a screen edge or corner
    ImVec2 offset = {16, 16};   // design px in from the anchored edges (or from the centre)
    bool visible = true;        // starts shown (for listed overlays: the default of the toggle)
};
namespace overlay {
Overlay& custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)> fn, const OverlayOpts& o);
}
class Overlay {
    ...
    OverlayOpts opts;           // draggable, interactive and anchor may change at any time
    void set_visible(bool on);  // listed: flips the user's toggle; host-controlled: shows / hides it
    bool visible() const;
};
```

- **Anchoring** replaces the hand-written `default_pos` for most needs. The position is
  computed from the display size every frame (left / centre / right and top / middle / bottom plus a
  scaled offset), so it is resolution-independent like the fraction-based positions it sits next to.
  A draggable anchored overlay starts at its anchor and the user's drag overrides it; *Reset
  positions* returns it to the anchor. A fixed overlay is always at its anchor.
- **Fixed** (`draggable = false`) overlays get no hover outline, no "drag to move" tooltip and
  don't take part in the drag grid.
- **Host-controlled** (`listed = false`) overlays have no row in Settings > Overlays (the subtab only
  appears for listed ones) and their visibility is not saved in configs or undo history. The host
  shows them with `set_visible()`; they fade in and out like the others.
- **Interactive** overlays are drawn into their own window placed exactly over the overlay
  (no background, no decoration, kept behind the menu). The draw function receives that window's
  draw list and the cursor is at `pos`, so `ts::ui::button(...)` just works; popovers opened from it
  appear above everything. While the menu is open a *draggable* interactive overlay is a drag target
  (its controls rest until the menu closes); a fixed one stays usable. Overlays made with the
  `OverlayOpts` overload fade through the style alpha, so toolkit drawing fades with them; their
  draw function gets `alpha = 1`.

## Compatibility and implementation

- **Additive only.** No existing call changes. The private helpers keep their names and wrap the
  public ones (or the other way round), so there is one implementation. Two private names had to
  move because the new namespaces took them: the built-in string lookup `ui()` is now `ui_text()`,
  and the motion-distance helper `motion()` is `motion_px()`. Both were private.
- **Stability.** Everything in `ts::style`, `ts::motion`, `ts::draw`, `ts::Box`, `ts::ui`,
  `Group::control`, `OverlayOpts` and the host integration calls is documented as stable; the rest
  of the private section stays private and free to change.
- **Order of work** (each step a commit, useful on its own):
  1. `style`, `motion`, `draw` and `Box`: mostly moving declarations to the public section.
  2. `ui::tooltip`, popovers and menus, with anchoring, edge flipping and context menus.
  3. Host integration: `needs_frame()`, delta clamp, `wants_mouse/keyboard`.
  4. `ui::` controls on plain values (the item controls draw from a value pointer).
  5. `Group::control<T>`, `Group::custom_row` and `Ref::menu_item`.
  6. Overlay options: fixed, anchored, host-controlled and interactive overlays; docs and demo tab.
- **Tests.** The smoke test gains a host that uses only public calls, renders frames headlessly and
  checks popover anchoring and flipping, the delta clamp, `needs_frame()`, that `Group::control`
  changes are undoable and saved, and a fixed anchored overlay with an interactive control.
- **Docs.** A "Custom controls and overlays" chapter in `docs/getting-started.md`, README entries,
  and a demo tab built only from the new API.

## What a host's code looks like afterwards

The track picker from the example, opened from a button in a host's own window:

```cpp
if (ts::ui::icon_button("##subs", TS_ICON_CAPTIONS, {.lit = ts::ui::popover_open("subs")}))
    ts::ui::toggle_popover("subs");
ts::ui::tooltip("Subtitles (S)");

if (ts::ui::begin_popover("subs", {.width = 300, .side = ts::ui::Side::Above, .align = 0.5f})) {
    ts::ui::menu_header("Subtitles", "3 tracks");
    if (ts::ui::menu_item("Off", {.checked = none_selected})) select(0);
    for (auto& t : tracks)
        if (ts::ui::menu_item(t.title.c_str(), {.hint = t.lang.c_str(), .checked = t.selected})) select(t.id);
    ts::ui::end_popover();
}
```

`PopoverOpts::width` is in design pixels like every other toolkit length, so it scales with the
interface. A custom setting row, for example a folder picker that saves with configs and resets
from the right-click menu like any other item:

```cpp
auto video_dir = g.control<std::string>("video_dir", "Video folder", "", [](ts::ControlCtx& c, std::string& v) {
    ts::Box b = c.control;
    ImGui::SetCursorScreenPos(b.take_right(ts::style::dp(84), ts::style::dp(6)).min);
    bool changed = ts::ui::button("Browse", {.icon = TS_ICON_FOLDER_OPEN, .size = {84, 32}}) && pick_folder(v);
    ts::draw::text_in(b, v.empty() ? "Not set" : v.c_str(), {.color = ts::style::colors().muted});
    return changed;
}).tooltip("Where the player looks for the next episode");
```

And a "Skip intro" prompt that stays in the bottom-right corner and takes a click:

```cpp
auto& skip = ts::overlay::custom("skip_intro", "Skip intro", [](ImDrawList*, ImVec2, float) {
    if (ts::ui::button("Skip intro", {.icon = TS_ICON_SKIP_FORWARD, .primary = true})) seek_past_intro();
    return ImGui::GetItemRectSize();
}, {.draggable = false, .listed = false, .interactive = true, .anchor = ts::Anchor::BottomRight, .offset = {24, 96}});
skip.set_visible(in_intro);
```

## Resolved questions

- *Options structs*: C++20 designated initialisers (the user allowed C++20).
- *`ts::ui` accepting a `Var<T>`*: not added. `Group::control` covers "a host control editing a
  setting with undo"; a `Var` can be edited from a plain value with `ui::slider(..., &tmp)` +
  `var.set(tmp)`, which already records undo.
- *Does `style::col()` apply the current fade?* Yes, like the private `col()`; `ts::draw` applies it
  for you. Code that must ignore fades can use `ImGui::ColorConvertFloat4ToU32`.
- *Naming*: `ts::ui` (not `ts::widgets`, which would clash with overlays), `popover` in the public
  API (the private code keeps saying popup), `Group::control` (see above).
- *Menu items closing their popover*: a click closes it unless `keep_open` is set, like ImGui's
  `MenuItem`; `close_popover()` is still there for other content.
