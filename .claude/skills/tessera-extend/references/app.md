# In an app that uses Tessera

The project is someone's own ImGui program (a game tool, a player, an overlay app) that uses
Tessera for its menu. Components and overlays you write there are ordinary classes in the app's
code, registered with Tessera at start-up. You never edit Tessera itself.

## Contents
- Find the setup and the version
- Where the code goes
- Registering and feeding data
- Settings, ids and translations
- When the public API seems to lack something
- Testing and verifying in an app
- Example: an overlay the app controls

## Find the setup and the version

- **Single header**: a vendored `tessera.h` (from Tessera's `single_include/`), with exactly one
  `.cpp` doing `#define TESSERA_IMPLEMENTATION` before `#include "tessera.h"`; every other file
  just includes it. Your new code goes in ordinary files that include `"tessera.h"`.
- **CMake**: Tessera added with `add_subdirectory` / FetchContent and linked as `tessera`; include
  `<tessera/tessera.h>`.
- **Check the version** (`TESSERA_VERSION` near the top of the header). This skill describes 0.3.0
  and later: `ts::component::Component<T>`, `ts::overlay::Overlay` with `draw(ts::overlay::Ctx&)`,
  namespaced calls like `ts::shell::init`. Older copies (0.2) have `Group::control` and
  `overlay::custom` with a `draw(ImDrawList*, ImVec2, float)` function instead; either use those
  or suggest updating the vendored header (replace the file; saved configs keep working).

Find where the app builds its menu (`ts::shell::tab(...)`, `group.slider(...)` calls, usually
right after `ts::shell::init()`) and where its frame loop calls `ts::shell::render()`.

## Where the code goes

In the app's own files and namespace, not in `ts::`:

```cpp
// widgets/stars.h
#pragma once
#include "tessera.h"

// Five stars; click one to rate.
class Stars : public ts::component::Component<int> {
public:
    bool draw(ts::component::Ctx& c, int& value) override;   // see references/component.md
    void clamp(int& value) const override { value = std::clamp(value, 0, 5); }
};
```

The templates in `assets/` are written as built-ins (`namespace ts::component { ... }`, a
`#include "tessera/tessera.h"` with a math-operators guard); in an app keep the class body and
use the app's include and namespace instead. `ImVec2` arithmetic (`a + b`) needs
`IMGUI_DEFINE_MATH_OPERATORS` defined before ImGui is first included - Tessera's implementation
file defines it; in other files use `ImVec2(a.x + b.x, ...)` or define it at the top of the file
if the project already does.

## Registering and feeding data

```cpp
// once, while building the menu (after ts::shell::init)
auto& g = ts::shell::tab("Player", TS_ICON_PLAY).group("Library");
auto rating = g.add<Stars>("rating", "Rating", 3);            // returns ts::Ref<int>: .tooltip(), .on_change()...
auto& compass = ts::overlay::add<Compass>("compass", "Compass");   // returns Compass&; keep it, or find it later:
// ts::overlay::find<Compass>("compass")

// every frame, before ts::shell::render()
compass.set_heading(camera.yaw_degrees());
if (rating.active()) show_stars(rating.value());
```

Handles (`ts::Ref<T>`, `ts::Var<T>`, the overlay reference) stay valid until
`ts::shell::shutdown()`. Keep them instead of looking things up every frame.

## Settings, ids and translations

- A component's setting lives at `<tab>.<subtab>.<id>` (lower case, spaces as underscores; no
  subtab part for tabs without subtabs), e.g. `player.rating`. That path is what configs store
  and what `ts::settings::get<int>("player.rating")` finds.
- An overlay's id gives `overlays.<id>.enabled` (its toggle in Settings > Overlays, in configs)
  and a per-machine position. Its `settings()` rows live under `settings.overlays.<row id>`.
- Translation keys follow the same paths; `ts::i18n::export_template("en.lang")` writes them all,
  including your `strings()` suffixes.
- Renaming an id later makes users' saved values fall back to the default, so choose ids once.

## When the public API seems to lack something

Look again in the module headers (the API reference is generated from them: Tessera's
`docs/reference/`, or the comments in the header itself) - most things a built-in does have a
public call: `ts::draw` shapes and text, `ts::ui` controls and popovers, `ts::animation`,
`ts::style` tokens, `ts::input::binds()`, `ts::shell::user_name()`... If it really isn't there,
build it from those pieces in your class. Don't copy code out of the implementation part of
`tessera.h` or use `ts::detail`: it changes without notice and breaks on the next update. If the
gap is real, it's worth a note to the Tessera project.

## Testing and verifying in an app

- Build warning-free, run the app, and exercise what you built:
  - a component: edit it with the mouse (and keyboard if it has any), undo with Ctrl+Z, right-click
    it (reset, copy, paste), save and load a config, search for it (Ctrl+F);
  - an overlay: toggle it in Settings > Overlays, drag it if draggable, close the menu (it stays),
    resize the window (anchors hold);
  - both: switch dark / light (top bar), set Settings > Interface > Interface scale to 75% and
    200%, turn on Reduce motion and High contrast. Hard-coded colours and pixels show up here.
- If the project has automated tests, a headless ImGui loop can drive Tessera without a window -
  the pattern Tessera's own tests use (`assets/component_test.cpp`, `assets/overlay_test.cpp`):

  ```cpp
  ImGui::CreateContext();
  ImGuiIO& io = ImGui::GetIO();
  io.IniFilename = nullptr;
  io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
  ts::shell::init();
  // ... build the menu ...
  for (int i = 0; i < 60; i++) {
      io.DisplaySize = ImVec2(1280, 800);
      io.DeltaTime = 1.f / 60.f;
      ImGui::NewFrame();
      ts::shell::render();
      ImGui::Render();
      if (ImDrawData* dd = ImGui::GetDrawData(); dd && dd->Textures)   // pretend to be a renderer
          for (ImTextureData* t : *dd->Textures)
              if (t->Status == ImTextureStatus_WantCreate || t->Status == ImTextureStatus_WantUpdates) { t->SetTexID((ImTextureID)1); t->SetStatus(ImTextureStatus_OK); }
  }
  // clicks: io.AddMousePosEvent / AddMouseButtonEvent between frames
  ```
- Say what you couldn't check (for example that you built it but never saw it on screen).

## Example: an overlay the app controls

A "Now playing" bar the app shows and hides, with buttons and a track menu: not listed (it has no
toggle in Settings and isn't saved in configs), fixed, interactive, anchored.

```cpp
class NowPlaying : public ts::overlay::Overlay {
public:
    ts::overlay::Opts defaults() const override {
        return {.draggable = false, .listed = false, .interactive = true,
                .anchor = ts::overlay::Anchor::Bottom, .offset = {0, 24}, .visible = false};
    }
    ImVec2 draw(ts::overlay::Ctx& c) override {
        // the cursor starts at c.pos: ts::ui::icon_button for play / pause, a popover for tracks
        // (ts::ui::toggle_popover / begin_popover / menu_item / end_popover); return the size used
    }
    Player* player = nullptr;   // fed by the app
};

auto& np = ts::overlay::add<NowPlaying>("now_playing", "Now playing");
np.player = &app_player;
np.set_visible(app_player.has_track());   // the app decides, e.g. every frame
```

A listed overlay instead (the default) gets a toggle in Settings > Overlays, which is how users
hide it; give it `settings()` rows for its own options.
