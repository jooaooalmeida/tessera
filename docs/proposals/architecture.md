# Plan: Tessera as a component library

Status: proposed, not started. Builds on [`widget-api.md`](widget-api.md) (the UI toolkit, already
implemented) and replaces its open-ended parts with a fixed direction.

## Where Tessera is going

Tessera becomes a **styled component library for Dear ImGui**, in the spirit of Base UI for the
web, but styled: every piece ships with Tessera's design instead of unstyled. It has three layers,
and the library builds its own features from the same public layers that users get:

1. **Foundation modules**: theme tokens, animation, drawing, layout, text and icons, input, the
   settings store, persistence, history and translations. These are public, documented building blocks.
2. **Components and overlays**: a **Component API** (a kind of row in a group: switch, slider,
   combo, colour, a host's own control...) and an **Overlay API** (something on screen with the menu
   open or closed: watermark, keybind list, a host's control bar...). Every built-in component and
   overlay is written against these public APIs. A user's own component or overlay is a peer of the
   built-ins, not a second-class `custom()` escape hatch.
3. **The menu shell**: window, sidebar, top bar, search and the Settings pages. These are composed
   from layers 1 and 2.

Anything Tessera can draw, a user can draw with the same calls. Adding a component or an overlay
means adding a file, not editing ten places.

## Why: the codebase today

Measured on `main` after the toolkit work (9,300 lines in `src/` plus 790 in the public header):

| Problem | Evidence | Effect |
|---|---|---|
| Item types are a closed `enum` | `ItemType` has 21 values; adding one touches 5 `switch` statements, 21 scattered `it.type == IT_...` checks, search and the translation template, across 5 files | New components are expensive; users can only use `Group::control` |
| `Item` is the union of every component | 40 fields: slider bounds, combo options, list-editor rows, picker hue, preview height, curve handle... | Each component pays for all others; state ownership is unclear |
| One context object | `Context` has 130 fields (settings store, theme, search, popups, overlays, configs, fonts, undo, drag state...) | Every module can reach every other; nothing can be tested or reasoned about alone |
| `core.cpp` does everything | 2,400 lines: settings store, theme, fades, drawing helpers, layout tree, menu chrome, search, scope menus | Hard to navigate, review or delegate |
| Overlays are half-public | `Overlay` is a virtual base, but registration is private, `size_` / `shown_` / `alpha_` are public fields, built-ins are told apart with 6 `dynamic_cast`s, the keybind list is placed by special-case code, and graph units are translated by special-case code | Users can't write overlays that act like built-ins |
| The public header isn't a reference | `Group`, `Subtab` and `Tab` have public members marked `// internal`; stable and private APIs sit side by side | Hosts depend on internals (Lucent re-declared 7 private functions before the toolkit) |
| Gold plating | JSON layouts (`load_layout`, `on_action`, nlohmann/json) are unused | Weight with no users; the only other user of nlohmann/json is JSON translation files |

The toolkit work already moved the right way: item controls draw from value pointers,
`Group::control<T>` is effectively a user component, and `tests/toolkit_host.cpp` proves a host
needs nothing private. This plan finishes that direction instead of rewriting from scratch.

## Decision: staged refactor, not a rewrite

A clean-slate rewrite would re-buy work that is half done, and it would risk the subtle behaviour
that took effort to get right: two-stage panel fades, undo by comparing values, value binds that
hold temporary values, nested popovers, accented search. So the work refactors in phases, each one
building and passing its tests.

**Nobody uses Tessera yet, so the API is free to change.** There are no migration guides, no
deprecation aliases and no shims for old config or translation keys. Names, namespaces, setting
paths and file formats change whenever the new design is better.

**Branch:** all of it happens on a long-lived branch, `refactor/components`, cut from `main`, so the
two can be compared side by side while the work is in progress (render-diff, demo behaviour, code
size). `main` stays as it is until the branch is done, then the branch merges into `main` in one go.
Each phase:

- ships as its own commits on the branch and leaves the branch building with tests passing,
- is checked with **render-diff** (below) against the previous commit, which must show identical
  output unless the phase says what changes, and against `main` to see how far the demo has moved.

The merge bumps the version to **0.3.0**.

## Ground rules

These apply to every change from phase 0 on, and agents working on Tessera follow them.

1. **The public headers are the API reference.** Every public type, function and field has a doc
   comment that says what it does, its units (design px, pixels, seconds) and its defaults. Nothing
   in a public class is marked "internal": private state lives in `ts::detail` or in `src/`.
   `tools/check_api.py` fails the build when a public declaration has no comment.
2. **Built-ins use only public API.** Components (`src/components/`), overlays (`src/overlays/`)
   and the shell (`src/shell/`) compile without `src/internal/` on their include path, which the
   `tessera_public_only` CMake target enforces. When a built-in needs something private, the fix is
   to make a proper public call, never to widen the include path.
3. **No type switches.** Behaviour that depends on the kind of component is a method on the
   component, and behaviour that depends on the kind of overlay is a method on the overlay. A
   `switch` over component types, or a `dynamic_cast` to find a built-in, is a review failure.
4. **One component or overlay per file**, named after it (`components/slider.cpp`,
   `overlays/watermark.cpp`). Files stay under about 800 lines; split by responsibility, not by
   alphabet.
5. **Every module has its own namespace** (see *Public modules*). `ts::` itself holds only the
   vocabulary types that every module shares. `ts::detail::` and `src/internal/` are private.
   Stability promises start after the merge; until then anything may change.
6. **Settings paths and translation keys are designed, not accidental.** Nobody depends on them yet,
   so pick them well now: they become what saved configs and language files use.
7. **Design tokens, not constants.** Sizes come from `style::dp` and `style::metrics`, colours from
   `style::colors()`, timing from the animation module. A hex colour or a bare pixel count in a
   component is a bug (internal geometry such as a knob's radius, written in design px, is fine).
8. **Every change is verified the same way:** regenerate the single header, build warning-free on
   MSVC, run clang-tidy diagnostics (`tools/clang_check.sh`), run `ctest`, and run render-diff
   (`tools/render_diff`) when anything visual could have changed.
9. **Tests go through the public API.** Behaviour tests live in `tests/public/` and see only public
   headers. Tests that need internals (codec edge cases) live in `tests/internal/` and are kept few.
10. **Commits:** one logical step per commit, SSH-signed, with a message that says what changed and
    why. No attribution lines.

## Public modules

Each module gets its own header under `include/tessera/` **and its own namespace**, so `ts::` isn't
one flat bag of 150 names. `tessera/tessera.h` includes every module, and `single_include/tessera.h`
stays the one-file distribution. Namespaces are singular nouns, like the existing `ts::config`,
`ts::theme` and `ts::style`.

| Header | Namespace | Contents | Today |
|---|---|---|---|
| `tessera.h` (core part) | `ts::` | only the shared vocabulary types: `Var<T>`, `Ref<T>`, `Kind`, `Keybind`, `BindMode`, `Curve`, `Box` | many free functions too |
| `shell.h` | `ts::shell` | `init`, `shutdown`, `render`, `Options`, open / close, `select`, `tab()`, `Tab` / `Subtab` / `Group`, `notify`, `set_user`, `set_scale`, `needs_frame` | in `ts::` |
| `settings.h` | `ts::settings` | `get<T>`, `undo` / `redo`, registering a setting without a row | in `ts::` |
| `component.h` | `ts::component` | the Component API (below) and the built-in component classes (`component::Slider`...) | `Group::control` |
| `overlay.h` | `ts::overlay` | the Overlay API (below), `add` / `find`, the built-in overlays | half public, in `ts::` and `ts::overlay` |
| `style.h` | `ts::style` | colours (`Colors`), accent, tokens (`dp`, `text_size`, `rounding`, `metrics`), fades | exists |
| `animation.h` | `ts::animation` | `anim`, `factor`, `ease_out`, `distance`, `reduced`, `dt`, `time`; springs and timelines if a component needs them | `ts::motion` (renamed) |
| `draw.h` | `ts::draw` | text, icons, cards, fields, badges, gradients, checker, check mark, arc | exists |
| `font.h` | `ts::font` | fonts, measuring, cap-height metrics, `icon(name)` | scattered in `ts::` |
| `ui.h` | `ts::ui` | immediate-mode controls on plain values, popovers, menus, tooltips | exists |
| `input.h` | `ts::input` | key names, key capture, `wants_mouse` / `wants_keyboard` | scattered in `ts::` |
| `i18n.h` | `ts::i18n` | `tr`, `text` / `Text`, `date`, loading and exporting languages | in `ts::` |
| `config.h` | `ts::config` | config files and the codec | exists |
| `theme.h` | `ts::theme` | the runtime theme (`set_dark`, `set_accent`) and theme files | split between `ts::` and `ts::theme` |

Everything a built-in component or overlay uses appears in this table, so a user's own components
and overlays can be built with the same pieces.

**The cost is longer names** in host code: `ts::shell::init()` instead of `ts::init()`. That's a
fair price for discoverability (autocomplete per module, a header per module, a reference page per
module) and for a library that keeps growing. Hosts that want shorter names write
`namespace tss = ts::shell;` or a function-local `using namespace`. The docs always use the full
names. Two clashes go away with this layout: the translation helpers `ts::text()` / `ts::Text`
(now `ts::i18n`), and the fonts module, which would otherwise want the name `ts::text`.

## The Component API

A **component** is a kind of row. The row machinery belongs to Tessera: label column, tooltip,
badge, modified dot, search highlight, greying, the right-click menu, value binds, undo, configs.
The component supplies what differs.

```cpp
// component.h (target shape; names settle in phase 2)
namespace ts::component {
struct RowCtx {                 // what Tessera hands a component each frame
    Box row, label, control;    // carved by Tessera from the component's layout
    float hover, enabled;       // animated 0..1
    bool disabled;
    ImDrawList* dl;
    const RowInfo& info;        // label text, tooltip, badge, bound keys (for components that draw their own label)
};

template <class T>
class Component {
public:
    using Value = T;
    virtual ~Component() = default;
    // Layout. Defaults: a field row (32 design px), label column on the left.
    virtual float height(float width) const;
    virtual RowLayout layout() const;            // label left / label above / no label
    // Draw the control and edit the value; true when it changed (undo, on_change, configs follow).
    virtual bool draw(RowCtx& ctx, T& value) = 0;
    // Optional behaviour, all with sensible defaults:
    virtual void clamp(T& value) const {}        // values from configs, the clipboard, binds
    virtual std::string format(const T& v) const; // undo toasts, the keybind list, binds editor
    virtual bool bindable() const;               // value binds offered (default: bool, int, float)
    virtual void menu(MenuCtx& m) {}             // extra right-click rows
    virtual void strings(StringTable& s) {}      // translatable text beyond label / tooltip (options)
    virtual std::string search_text() const;     // extra words search matches (options)
};

} // namespace ts::component

// Adding a row of any component, built-in or yours (ts::shell::Group):
template <class C, class... Args>
ts::Ref<typename C::Value> Group::add(std::string_view id, std::string_view label, typename C::Value def, Args&&... args);
```

- Built-in builders stay as short forms: `g.slider("fov", "Field of view", 1, 180, 90)` is
  `g.add<component::Slider>("fov", "Field of view", 90.f, 1.f, 180.f)`.
- `Group::control<T>(id, label, def, fn)` becomes `component::Lambda<T>`: same behaviour, one
  implementation.
- **Per-row state** lives in the component instance (one per row): the slider's inline editor, the
  picker's hue, the list editor's row animations. `Item`'s 40-field union and `ControlState` go away.
- **Attachments**: a toggle's colour swatch and key slot become a general mechanism. A component
  can host attached settings (`Attach<ImVec4>`, `Attach<Keybind>`) that save under `<path>.color` /
  `<path>.key`, appear in the right-click menu and follow `active()`.
- **Display-only rows** (text, separator, preview, button, `custom_row`) are components with
  `Value = void`, with no setting and no menu.
- The `ts::ui` immediate-mode controls and the components share drawing code: `ui::slider` is the
  slider component's `draw` used on a plain value, as the toolkit already does.

## The Overlay API

An **overlay** draws on screen every frame with the menu open or closed. Tessera owns visibility
(and its toggle), position (anchor, drag, snapping, saving), fades, the window for interactive
overlays, and listing in Settings > Overlays. The overlay supplies what differs.

```cpp
// overlay.h (target shape; names settle in phase 5)
namespace ts::overlay {
struct Opts { /* draggable, listed, interactive, anchor, offset, visible, order */ };
struct Ctx {
    ImVec2 pos;                 // top-left, already placed (anchored, dragged, snapped)
    ImDrawList* dl;
    float fade;                 // 0..1, already applied to style::col / ts::draw
    bool interactive;           // ImGui items take input here (cursor starts at pos)
};
class Overlay {
public:
    virtual ~Overlay() = default;
    virtual ImVec2 draw(Ctx& ctx) = 0;             // return the size used
    virtual Opts defaults() const;                 // anchor, offset, draggable, interactive...
    virtual void settings(Settings& s) {}          // its own options, listed under its toggle ("Show inactive binds")
    virtual void strings(StringTable& s) {}        // translatable text (a graph's unit)
    virtual bool live() const { return false; }    // shows live data: needs_frame() while visible
};
template <class O, class... Args> O& add(std::string_view id, std::string_view name, Opts opts, Args&&... args);
template <class O> O* find(std::string_view id);   // typed lookup, no dynamic_cast in user code
} // namespace ts::overlay
```

- **Built-ins become ordinary overlays** in `src/overlays/`: watermark, keybind list, spectators,
  graph. `overlay::graph(...)`, `overlay::spectators(...)` and `overlay::custom(...)` stay as short forms
  over `overlay::add`.
- **Order and placement** come from data (`Opts::order`, the built-ins' defaults), not
  special-case code. This removes the keybind-list rotation and the 6 `dynamic_cast`s.
- **Settings > Overlays** lists every listed overlay with its `settings()` rows under its toggle.
  The page's help text adapts: "drag to move" only shows when some listed overlay is draggable.
- **Toasts** move onto the same layer as a built-in "notifications" overlay anchored bottom-right,
  so hosts can re-anchor them. This is optional and decided in phase 5.
- `Overlay::size_`, `shown_` and `alpha_` become private state of the overlay host.

## Removing JSON layouts

JSON layouts are unused gold plating. They come out in phase 0:

- Remove `load_layout`, `load_layout_file` and `on_action` from the API, and `Context::actions`.
- Delete `src/layout_json.cpp`, after moving `ts::icon(name)` (it lives there today) to the text
  module, and the stale comment about it in `src/internal.h`.
- Delete `examples/layout.json` and the demo's JSON "Misc" tab. `demo_build()` loses its path
  parameter and the three example hosts stop passing one.
- Drop the `TESSERA_JSON` CMake option, its mention in `tools/amalgamate.py`, the README sections
  ("JSON layouts" and the single-header note), the getting-started section, and the JSON-layout
  cases in `tests/config_test.cpp`.
- **JSON translation files go too** (decided). `parse_language_json` is the only other user of
  nlohmann/json. Translations keep the `key = text` `.lang` format: `examples/lang/de.json` becomes
  `de.lang`, `i18n.cpp` loses its JSON detection branch, and the language list stops picking up
  `*.json`. Configs are unaffected: they have always used Tessera's own binary format (base85 as
  text), never JSON. With both gone, `third_party/nlohmann` (25,500 vendored lines) and its licence
  line are deleted, and Tessera depends on nothing but Dear ImGui.

## Phases

Each phase ends with its *done when* conditions true on `refactor/components`.

### Phase 0: ground rules, tooling, removals
- Add this document's ground rules to `CONTRIBUTING.md`, which agents read first.
- `tools/render_diff/`: the headless demo renderer used during the toolkit work (it hashes every
  demo page's vertices). Commit it, with a script that builds two revisions and diffs them. It
  pins the watermark clock, so runs are reproducible regardless of the time.
- `tools/clang_check.sh`: clang-tidy diagnostics, `-Wall -Wextra`, as used in the toolkit work.
- `tools/check_api.py`: fails on undocumented public declarations.
- Remove JSON layouts (above).
- *Done when:* ctest passes, render-diff shows only the removed Misc tab's sidebar row and page,
  and the tools run in CI or from one command.

### Phase 1: modules and namespaces (no behaviour change)
- Public headers and namespaces per module (table above). Everything moves into its module's
  namespace, `ts::motion` becomes `ts::animation`, and the demo, tests and docs follow. The old names
  are simply gone.
- Sources move into `src/foundation/`, `src/style/`, `src/ui/`, `src/components/`,
  `src/overlays/`, `src/shell/` and `src/internal/`. The amalgamator reads the order from a manifest
  and the `T()` dedupe hack goes (no file-local helpers with clashing names).
- `Context` splits into per-module state structs. `ctx()` stays private and returns them.
- *Done when:* render-diff identical, ctest passes, `core.cpp` no longer exists.

### Phase 2: the row core and the Component API
- `Row` (label, tooltip, badge, visibility, enabled, setting, attachments, menu entries) replaces
  `Item`'s shared part, with a `std::unique_ptr` to the component.
- The Component API lands in `component.h`. `Group::control` becomes `component::Lambda`.
- Port the display-only rows (text, separator, button, preview, custom) and the toggle as the
  first real component.
- *Done when:* those rows run through components, render-diff identical, and
  `tests/public/component_test.cpp` builds a user component that gets undo, configs, binds, the
  right-click menu and search.

### Phase 3: port the remaining components
- One commit per component: checkbox, slider (float, int), range, combo (and file-list combo),
  multi, select, segmented, colour, keybind, input, list, curve, header switch.
- Remove `ItemType`, the type switches and `ControlState`.
- *Done when:* no `IT_` identifier remains, render-diff identical, `tessera_public_only` builds
  `src/components/`.

### Phase 4: attachments
- The toggle's colour and key slot become attachments any component can use. Paths, configs and
  `active()` semantics are unchanged.
- *Done when:* the existing smoke checks on attached colours and keys pass unchanged, and a test
  attaches a colour to a slider.

### Phase 5: the Overlay API
- Public registration, `overlay::Ctx`, per-overlay settings, typed `find`. Port the watermark,
  keybind list, spectators and graph. Decide on toasts.
- *Done when:* no `dynamic_cast` remains in overlay code, render-diff identical,
  `tests/public/overlay_test.cpp` builds a user overlay with its own Settings rows.

### Phase 6: the shell on public layers
- Sidebar, top bar, search, the Settings pages (configs, theme editor, interface, overlays) are
  built from public modules and components only. Scope menus use `ui::` menus.
- *Done when:* `src/shell/` builds in `tessera_public_only` and render-diff is identical.
- *As built:* the machinery the public API sits on (init and the frame loop, the menu window, the
  layout tree's implementation, the overlay host, toasts, search helpers) moved to `src/runtime/`,
  which is private by nature; `src/shell/` is the shell's UI and builds from public headers only.

### Phase 7: reference, docs, demo
- `docs/reference/`: one page per module, generated from header comments by `tools/check_api.py --emit`.
- Rewrite `docs/getting-started.md` and the README around the three layers and the new namespaces.
- Demo: the Toolkit tab shows a user component and a user overlay built exactly like the built-ins.
  The player bar becomes a **listed** overlay (its toggle in Settings > Overlays) instead of a
  toggle in the Toolkit tab, which wrongly suggested that fixed overlays live in tabs.
- Merge `refactor/components` into `main` and bump to 0.3.0.

### Phase 8: the agent skill
After the refactor, so it teaches the final API: create
`.claude/skills/tessera-extend/SKILL.md` with the skill-creator skill (draft, test prompts, review,
iterate). It turns the two authoring guides below into a skill that triggers when someone asks for
a new Tessera component, a new overlay, or a change to a built-in one. It bundles:
- `references/component.md` and `references/overlay.md` (the guides below, updated to the final API),
- `references/verification.md` (build, clang check, render-diff, tests),
- templates for a component file, an overlay file and their public tests.

Starting test prompts:
- "Add a date picker component to Tessera with month navigation."
- "Make a compass overlay that shows the camera heading, anchored top-centre, and lets users hide it in Settings."
- "The slider should support a logarithmic scale for values like audio gain."
- "Add a 'Now playing' overlay for Lucent with play/pause and a track menu that the app shows and hides."

*Done when:* the skill-creator review loop shows the skill's runs produce components and overlays
that follow the ground rules (public-only, render-diff clean, tests added), where baseline runs
without the skill don't.

## Developing a new component

This is the authoring guide that the skill will carry. It is written against the target API; until
phase 3 lands, use `Group::control<T>` with the same rules.

1. **Decide the value type.** The value type is one Tessera stores (`bool`, `int`, `float`,
   `ImVec2`, `ImVec4`, `Keybind`, `uint64_t`, `std::string`, `std::vector<std::string>`, `Curve`),
   or `void` for display-only rows. A new value type is a foundation change (codec, text form,
   undo), not a component change: propose it separately.
2. **Create `src/components/<name>.cpp`** (and its declaration in `include/tessera/component.h`),
   with a class in `ts::component` deriving from `component::Component<T>`. Put per-row state (drag state, editors, animations)
   in members, not in globals or the context.
3. **Layout.** Return the row height in design px (`style::metrics()` has the standard heights:
   30 for switch rows, 32 for field rows, 44 for slider rows) and pick a `RowLayout`. Draw only
   inside `ctx.control` (or `ctx.row` when the layout has no label column).
4. **Draw.** Use `ts::draw`, `ts::style` and `ts::animation`:
   - colours from `style::colors()` passed through `ts::draw` or `style::col()`, so fades and
     greying apply;
   - hover and press animations keyed by the item id
     (`animation::anim(ImHashStr("h", 0, ImGui::GetItemID()), ...)`), so neighbouring controls
     don't share them;
   - popups through `ui::open_popover` / `ui::begin_popover`, not `ImGui::BeginPopup`;
   - tooltips through `ui::tooltip`, not `ImGui::SetTooltip`;
   - `ImGui::InvisibleButton` for hit areas, then draw yourself;
   - no hex colours, no unscaled pixel counts, no `ImGui::GetStyle()` colours.
   
   Return `true` only in frames where you changed the value.
5. **Behaviour hooks.**
   - Implement `clamp` for any value with bounds; configs, the clipboard and binds go through it.
   - Implement `format` so undo toasts and the binds editor show the value as the control does.
   - Override `bindable` if value binds make sense for a value type that isn't bool, int or float.
   - Add `menu` rows for actions specific to the component.
   - Add `strings` and `search_text` for option labels.
6. **Builder.** Add a `Group` method only for components used widely. Otherwise users call
   `g.add<MyComponent>(...)`.
7. **The `ui::` twin.** If the control is useful on plain values outside groups, expose
   `ui::<name>(label, T*, ...)` that calls the same draw code. Don't write a second implementation.
8. **Tests** in `tests/public/components/<name>_test.cpp`, public API only, using the headless
   `frame()` / `click()` helpers:
   - it draws at the right size;
   - mouse and keyboard edit the value;
   - an edit is one undo step and marks the config dirty;
   - save and load restore it;
   - `enabled_if` greys it and blocks edits;
   - `clamp` rejects bad config values.
9. **Verify:** single header, MSVC warning-free, `tools/clang_check.sh`, `ctest`, and render-diff.
   Render-diff should be identical for other pages; a new demo row is expected.
10. **Document:** the doc comments in the header (they are the reference), a row in the
    getting-started component list, and a demo row if the component is user-facing.

## Developing a new overlay

1. **Decide what it is.**
   - A HUD piece users toggle: listed, draggable, click-through.
   - App UI the app controls: `listed = false`, often fixed and interactive.
   - Live data (fps, a graph): override `live()` to return true, so `needs_frame()` keeps frames
     coming while it's visible.
2. **Create `src/overlays/<name>.cpp`** with a class deriving from `Overlay`. Keep displayed data
   in members, fed by the host through methods or a callback set at registration.
3. **Defaults.** In `defaults()`, set the anchor and offset (design px), draggable, interactive and
   listed. Pick an anchor that doesn't collide with the built-ins: the watermark is top-left, the
   keybind list left-middle, spectators right-middle, graphs bottom-centre and toasts bottom-right.
4. **Draw.**
   - Draw at `ctx.pos` and return the exact size used; hit-testing, dragging and anchoring use it.
   - Draw the background with `draw::card` and the content with `ts::draw`. The fade is already
     applied, so never multiply alphas yourself.
   - Interactive overlays use `ts::ui` controls (the cursor starts at `pos`) and may open popovers.
   - Don't scale or move vertices: the overlay host animates position and fades.
   - Rows that come and go animate by key; reuse the row animation helper the keybind list uses.
5. **Settings.** Add the overlay's own options in `settings()`; they appear under its toggle in
   Settings > Overlays and save like any setting. Put translatable text in `strings()`.
6. **Registration.** Built-ins register in `overlays_init()` only when the host's `Options` ask for
   them. Users call `overlay::add<MyOverlay>(id, name, opts, ...)`.
7. **Tests** in `tests/public/overlays/<name>_test.cpp`:
   - it appears at its anchor at two display sizes;
   - hiding and showing fades it;
   - listed overlays get a Settings toggle and save their state; unlisted ones never touch configs;
   - interactive controls take clicks with the menu closed (and with it open when fixed);
   - draggable ones move and keep their position across a restart.
8. **Verify and document** as for components, plus a line in the README overlay list.

## Open decisions

| Decision | Recommendation |
|---|---|
| Toasts as a built-in overlay | Yes, in phase 5, if it doesn't complicate stacking |
| Component API as virtual classes or C++20 concepts | Virtual classes: one row type, simple storage, and errors users can read |
| Keep `Group::` builder methods | Yes, as short forms of `Group::add<C>` |
| Where agents start | `CONTRIBUTING.md` (ground rules), then the skill for component and overlay work |
