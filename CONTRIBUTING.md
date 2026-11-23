# Contributing to Tessera

Read this before changing anything, whether you are a person or an agent. If you are picking up
work in progress, read [`HANDOFF.md`](HANDOFF.md) next. The direction and the
reasons behind these rules are in [`docs/proposals/architecture.md`](docs/proposals/architecture.md).

## What Tessera is

A styled component library for Dear ImGui. It has three layers, and the library builds its own
features from the same public layers users get:

1. **Foundation modules**: style, animation, drawing, layout, fonts, input, settings, configs,
   themes, translations. Each has its own header and namespace.
2. **Components and overlays**: rows in a group (switch, slider...) and things on screen
   (watermark, keybind list...), written against the public Component and Overlay APIs.
3. **The shell**: the menu window, sidebar, top bar, search and Settings pages.

## Ground rules

1. **The public headers are the API reference.** Every public type, function and field has a doc
   comment that says what it does, its units (design px, pixels, seconds) and its defaults. Nothing
   in a public class is "internal": private state lives in `ts::detail` or in `src/`.
   `python tools/check_api.py` lists gaps.
2. **Built-ins use only public API.** Components, overlays and the shell are written as if they
   were user code. When a built-in needs something private, add a proper public call; don't reach
   into internals.
3. **No type switches.** Behaviour that depends on the kind of component or overlay is a method on
   it. A `switch` over component types, or a `dynamic_cast` to find a built-in, is a review failure.
4. **One component or overlay per file**, named after it. Files stay under about 800 lines; split
   by responsibility.
5. **Every module has its own namespace.** `ts::` itself holds only the shared vocabulary types.
6. **Setting paths and translation keys are designed.** Saved configs and language files depend
   on them, so choose them deliberately.
7. **Design tokens, not constants.** Sizes come from `style::dp` and `style::metrics`, colours from
   `style::colors()`, timing from the animation module. A hex colour or an unscaled pixel count in
   a component is a bug.
8. **Verify every change the same way:**
   - `python tools/amalgamate.py` (regenerates `single_include/tessera.h`; the build also does it)
   - build warning-free: `cmake --build build --config Release`
   - `sh tools/clang_check.sh` prints `clean`
   - `ctest -C Release` from `build/` passes
   - `python tools/render_diff/render_diff.py [base]` when anything visual could have changed:
     every page must be `same` unless the change is meant to alter it
9. **Tests go through the public API** wherever possible (`tests/toolkit_host.cpp` sees only the
   public header). Tests that need internals are kept few.
10. **Commits:** one logical step per commit, SSH-signed, with a message that says what changed and
    why. No attribution lines.
11. **Keep [`HANDOFF.md`](HANDOFF.md) current.** After every task (each commit or group of commits
    that finishes a step), update it: the state of the work, the next step, and any gotcha you hit.
    A new session should be able to continue from HANDOFF.md and the plan alone, without the old
    conversation. Commit it with the work it describes.

## Layout of the repository

| Path | What |
|---|---|
| `include/tessera/` | public headers (the API reference) |
| `src/` | the implementation; `src/internal.h` is private |
| `src/components/`, `src/overlays/`, `src/shell/` | built-in components, overlays and the shell's UI: public headers only (`tessera_public_only`) |
| `src/runtime/` | the machinery the public API sits on: init and the frame loop, the menu window, the layout tree, the overlay host, toasts |
| `single_include/tessera.h` | generated one-file distribution (`tools/amalgamate.py`) |
| `examples/` | the demo menu and one host per backend |
| `tests/` | `config_test.cpp` (codec), `smoke_test.cpp` (headless frames), `toolkit_host.cpp` (public-only host) |
| `tools/` | amalgamator, clang check, API doc check, render-diff |
| `docs/` | getting started, proposals |
