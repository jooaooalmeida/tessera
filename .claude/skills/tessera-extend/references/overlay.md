# Writing an overlay

An overlay draws on screen every frame, with the menu open or closed. Tessera owns its
visibility (and the toggle in Settings > Overlays), placement (anchor, offset, dragging, snapping,
saving the position per machine), fades, the window of interactive overlays and its row order.
The overlay draws its content and says how it behaves.

This file is the API. Where the class goes depends on where you are: in an app, your own files
(`app.md`, which also has a worked "Now playing" example); in the Tessera repository,
`include/tessera/overlay.h` + `src/overlays/<name>.cpp` (`repo.md`). Examples to read: Tessera's
`src/overlays/` (watermark, keybind list, spectators, graph) and the demo's `PlayerBar` class in
`examples/demo.cpp`.

## Contents
- Decide what it is
- The class and its hooks
- Drawing
- Registration
- Tests
- Checklist

## Decide what it is

| Kind | Options |
|---|---|
| A HUD piece users switch on and move (compass, fps graph) | listed (default), draggable (default), click-through |
| App UI the app controls (a player's control bar, "Skip intro") | often `listed = false` (the app calls `set_visible`), `draggable = false`, `interactive = true`, an `anchor` |
| A HUD piece users switch on but that stays put and takes clicks ("Now playing" with buttons) | listed, `draggable = false`, `interactive = true`, an `anchor` |
| Live data (a clock, a graph) | override `live()` to return true, so `shell::needs_frame()` keeps frames coming while it's shown |

Pick an anchor that doesn't collide with the built-ins: the watermark is top-left, the keybind
list left-middle, spectators right-middle, graphs bottom-centre, toasts bottom-right (the demo's
player bar is top-centre).

## The class and its hooks

```cpp
// an app's own file, or include/tessera/overlay.h for a built-in (with doc comments)
class Compass : public ts::overlay::Overlay {
public:
    ts::overlay::Opts defaults() const override { return {.anchor = ts::overlay::Anchor::Top, .offset = {0, 20}}; }
    ImVec2 draw(Ctx& c) override;
    void settings(shell::Group& g) override;            // "Show degrees"
    void strings(component::Strings& s) override { s.text("north", north_src_, north_); }
    bool live() const override { return true; }
    void set_heading(float degrees) { heading_ = degrees; }   // fed by the app

private:
    float heading_ = 0.f;              // degrees, set by the app
    Var<bool> degrees_;                // its own option, from settings()
    std::string north_src_ = "North", north_ = "North";   // as written / translated
};
```

| Hook | Default | Notes |
|---|---|---|
| `ImVec2 draw(Ctx&)` | (required) | draw at `c.pos`, return the exact size used (pixels): hit-testing, dragging and anchoring use it |
| `Opts defaults() const` | `Opts()` | `draggable`, `listed`, `interactive`, `anchor`, `offset` (design px), `visible` (starts shown / the toggle's default), `order` (lower first: drawing order and its Settings row; the watermark is 0, the keybind list 10, others 100) |
| `ImVec2 default_pos(display, size) const` | 16 px from top-left | where it sits with no anchor and no saved position (pixels) |
| `void settings(shell::Group&)` | none | its own options: add rows to `g` (`g.toggle("compass_degrees", ...)`); they're listed right under its toggle and shown while it's on. Ids are paths under `settings.overlays.` |
| `void strings(component::Strings&)` | none | translatable text besides its name, keys `settings.overlays.<id>.<suffix>` |
| `bool live() const` | false | shows live data |

Public members on every overlay: `id()`, `name()`, `label()` (its name as shown, translated),
`visible()` / `set_visible()`, `opts()` (draggable, interactive, anchor and offset may change at
any time), `size()`.

Keep displayed data in members, fed by the app through methods (`set_heading`, `push(v)` like
`Graph`) or a callback given to the constructor (like `SpectatorList`).

## Drawing

- Draw the background with `draw::card(Box::at(c.pos, size), 1.f, -1.f, c.dl)` and the content
  with `ts::draw` into `c.dl`.
- **Don't fade or scale yourself**: `c.fade` is already applied to `style::col`, `ts::draw` and
  ImGui's style alpha, and the host scales non-interactive overlays as they fade.
- **Interactive overlays** get their own window: the ImGui cursor starts at `c.pos`, so `ts::ui`
  controls, popovers (`ui::toggle_popover` / `begin_popover`) and plain ImGui items work.
- Rows that come and go (a list) animate by key with `overlay::ListRows` (`update(keys)`, each
  row's `t`), and `overlay::list_header(dl, p, w, head, icon, title, count)` draws the standard
  header; see `keybind_list.cpp` and `spectators.cpp`.
- Sizes from `style::dp()` / `_dp`, text sizes from `style::TextSize`, colours from
  `style::colors()`. No hex colours, no unscaled pixels.
- Not public, so not available: `imgui_internal.h` and `ts::detail`.

## Registration

- Anyone registers an overlay with `overlay::add<O>(id, name, constructor args...)` (O's
  `defaults()`) or `overlay::add<O>(id, name, opts, args...)`, and finds it again with
  `overlay::find<O>(id)` (typed; returns nullptr for another class). The same id again returns
  the existing overlay.
- `id` names its settings (`overlays.<id>.enabled`, per-machine `overlays.<id>.anchor`) and its
  translation key `settings.overlays.<id>`; `name` is its toggle's label. Choose ids deliberately.
- In an app, register it once while building the menu and feed it data every frame before
  `ts::shell::render()` (`app.md`). In the Tessera repository, built-ins that Tessera adds by
  itself are registered by the runtime, and common ones get a short form (`repo.md`).

## Tests

In the Tessera repository, write `tests/<name>_test.cpp` after `tests/overlay_test.cpp` and
register it (`repo.md`); in an app, use the pattern if the project has tests and exercise it by
hand either way (`app.md`). Check:

- it appears at its anchor (record `c.pos` in `draw`; compare with `g_display` and `style::dp`),
  at two display sizes if placement depends on size (set `g_display`, run frames);
- hiding and showing fades it (`set_visible(false)`, frames, it stops being drawn);
- listed overlays: the `overlays.<id>.enabled` setting exists, its own `settings()` rows exist
  under `settings.overlays.<row id>` and save with configs; unlisted ones never touch configs;
- `find<O>(id)` returns it, and `nullptr` for another class;
- its text is in the language template (`i18n::export_template`) and translates (`load_text`);
- interactive controls take clicks (`click(pos)`), with the menu closed and, if fixed, open.

Prove each check can fail once.

## Checklist

- [ ] class in the right place (app: your files; repository: `overlay.h` + `src/overlays/`)
- [ ] only the public API; tokens for colours, sizes, timing; returns its exact size
- [ ] `defaults()` with an anchor clear of the built-ins and a sensible `order`
- [ ] `settings()` / `strings()` / `live()` as needed
- [ ] registered, and fed by the app (method, member or callback)
- [ ] tested and verified (app: `app.md`; repository: `repo.md`)
