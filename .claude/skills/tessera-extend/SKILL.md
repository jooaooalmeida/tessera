---
name: tessera-extend
description: How to build a component (a kind of row in a Tessera menu group, such as a slider, a date picker or a star rating) or an overlay (something Tessera draws on screen, such as a compass, a graph, a HUD piece or a player's control bar) the way Tessera's built-in ones are written - in an app that uses Tessera (vendored tessera.h single header, or the library through CMake) or inside the Tessera repository itself. Use this whenever someone wants a custom Tessera control, row type, widget, component, overlay, HUD element or on-screen panel, or a change to a built-in one (slider, combo, colour picker, keybind list, watermark, graph...), even if they only say "add a compass to my Tessera menu", "make a Now playing bar with Tessera" or "the slider should support a log scale".
---

# Building Tessera components and overlays

Tessera is a styled component library for Dear ImGui in three layers: foundation modules
(`ts::style`, `ts::animation`, `ts::draw`, `ts::ui`...), components and overlays, and the shell
(the menu). Its built-in components and overlays are written exactly like an app's own, against
the public `ts::component` and `ts::overlay` APIs, so what you build is a peer of the built-ins:
same look, same behaviour (undo, configs, search, fades, Settings rows), nothing private.

## First: where are you?

- **In an app that uses Tessera** (the common case): the project has its own code and either a
  vendored `tessera.h` (one file, from Tessera's `single_include/`) or Tessera as a CMake
  dependency (`#include <tessera/tessera.h>`). You write the component or overlay as a class in
  the app's code and register it; you don't edit Tessera. Read `references/app.md`.
- **Inside the Tessera repository** (there's `include/tessera/`, `src/components/`,
  `CONTRIBUTING.md`): you're adding or changing a built-in. Read `CONTRIBUTING.md`, then
  `references/repo.md`.

Either way, read the API reference for what you're building - it's the heart of this skill:

- a component (a row in a group): `references/component.md`
- an overlay (something on screen): `references/overlay.md`

Templates are in `assets/`: `component.cpp`, `overlay.cpp` (built-in style; for an app, keep the
class and drop the `ts::component` / `ts::overlay` namespaces), `component_test.cpp`,
`overlay_test.cpp`.

## Component or overlay?

- It lives **in a group card** and usually edits a setting (a value saved in configs): a
  component. Examples: a date picker, a log-scale slider, a star rating, a folder picker.
- It is **on screen** with the menu open or closed, not inside a card: an overlay. Examples: a
  compass, a "Now playing" bar, an fps graph, a "Skip intro" button.

## What makes it look and behave like a built-in

These hold in an app as much as in the repository; the why matters more than the letter.

1. **Only the public API.** Use what `tessera.h` declares: `ts::component::Component<T>`,
   `ts::overlay::Overlay`, the foundation modules. Nothing from `ts::detail`, `imgui_internal.h`
   or Tessera's `src/`. That's what keeps your code working when Tessera updates (in the
   repository, the build enforces it).
2. **Design tokens, not constants.** Colours from `ts::style::colors()` (drawn through
   `ts::draw` or `ts::style::col()`, so fades, greying and themes apply), sizes from
   `ts::style::metrics()` / `ts::style::dp()`, text sizes from `ts::style::TextSize`, timing from
   `ts::animation`. A hex colour or an unscaled pixel count breaks dark/light themes, the user's
   interface scale and Reduce motion.
3. **State in the class.** There's one component instance per row and one overlay instance per
   registration: keep editors, drags and animations in members, not globals.
4. **Let Tessera do its part.** Return `true` from a component's `draw()` only when the value
   changed (undo, configs and `on_change` follow); don't fade or scale an overlay yourself (the
   fade is applied); use `ts::ui` popovers and tooltips rather than raw ImGui popups, so they
   animate and stack like the menu's.
5. **Ids are forever.** A setting's id becomes its saved path (`tab.subtab.id`) and translation
   key; overlays' ids name their settings. Pick them deliberately.
6. **Test through the public API.** Tessera's tests drive a headless ImGui (`frame()`, `click()`)
   and check values, undo, configs and placement; the templates show the pattern, and an app can
   reuse it or at least exercise the feature by hand.

## Workflow

1. Work out where you are and read the references above, plus the closest existing example (the
   built-ins in Tessera's `src/components/` and `src/overlays/`, or the demo's `Stars` and
   `PlayerBar` classes in `examples/demo.cpp`).
2. Write the class from the template, draw with the foundation modules (or reuse a `ts::ui`
   control in a component through `next_control_is_row(c)`), and register it
   (`group.add<C>(id, label, default, args...)`, `ts::overlay::add<O>(id, name, args...)`).
3. Test it (public API, headless if the project allows) and verify: in an app, build warning-free
   and run it; in the repository, the full list in `references/repo.md` (amalgamate, build, clang
   check, ctest, render-diff).
4. Report what you built, its public surface (class, options, settings ids), how it was tested,
   and what you verified - including anything you couldn't check (e.g. you never saw it drawn).
