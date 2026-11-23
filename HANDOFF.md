# Handoff

The state of the work in progress, so a new session can pick it up without the history of the old
one. **Update this file at the end of every task** (see CONTRIBUTING.md, rule 11). Keep it short:
what's done, what's next, and anything a newcomer would trip over.

Last updated: 2026-11-23, phase 7 done except the merge.

## Current work: the component library refactor

- **Plan:** [`docs/proposals/architecture.md`](docs/proposals/architecture.md). Read its *Ground rules*
  and *Phases* sections first, then CONTRIBUTING.md.
- **Branch:** `refactor/components`, cut from `main` at `9e932c8`. All refactor work happens here;
  `main` stays untouched until the branch merges in one go (version 0.3.0). Nothing is pushed.
- **No migrations:** nobody uses Tessera yet, so names, namespaces, setting paths and formats change
  freely. No migration guides, no deprecation aliases.
- **Commits:** SSH-signed, no attribution lines. If signing fails because Git for Windows can't
  reach the ssh-agent, use `git -c gpg.ssh.program=C:/Windows/System32/OpenSSH/ssh-keygen.exe commit ...`.
  Never disable signing.

## Phases

| Phase | State | Commits |
|---|---|---|
| Plan | done | `a6eb5d5` |
| 0: tools, ground rules, drop JSON | done | `48a0ffa` (CONTRIBUTING, render-diff, clang check, API doc check), `059d5c3` (JSON layouts and JSON translations removed, nlohmann gone) |
| 1: modules and namespaces | done | `8bf386a` (public module headers and namespaces), `c8e3f83` (sources by module, internal headers split, context grouped) |
| 2: row core and Component API | done | `40525cb` (Row, Component API, display rows / toggle / Lambda ported, public component test), the commit after it (Group / Subtab / Tab state out of `shell.h`, this HANDOFF) |
| 3: port the remaining components | done | `1ce6efc` (options / strings hooks, sliders), `de4032d` (combo, multi, select, segmented, file combo), `69fefd3` (colour, keybind, input), `2a287e8` (list, curve, header switch), `cdab384` (ItemType, switches, per-type fields removed), `256b6e7` (components built from public headers only) |
| 4: attachments | done | `e822d58` (attachments on any row, `attachment_line()`, slider tests) |
| 5: Overlay API | done | `a0d3086` (Overlay API, built-ins ported, host in `src/shell/`, overlay test) |
| 6: shell on public layers | done | `431e02f` (runtime moved to `src/runtime/`), `5a4ae7e` (shell UI from public headers only) |
| 7: reference, docs, demo | **merge pending** | `72dd47d` (API docs complete, `api_docs` ctest), `db401fc` (`docs/reference/` generated), `039c37b` (demo: own component and overlay, listed player bar), `d0ec153` (README and guide rewritten). Left: merge into `main` + 0.3.0, on the user's go-ahead |
| 8: agent skill (with the skill-creator skill) | to do | |

## Where things are now

- **Public API:** `include/tessera/*.h`, one header and namespace per module (`ts::shell`,
  `ts::settings`, `ts::component`, `ts::overlay`, `ts::style`, `ts::animation`, `ts::draw`,
  `ts::font`, `ts::ui`, `ts::input`, `ts::i18n`, `ts::config`, `ts::theme`). `ts::` itself holds the
  vocabulary types (`Var`, `Ref`, `Keybind`, `Curve`, `Box`...). `tessera.h` includes everything.
- **Sources:** `src/foundation/`, `src/style/`, `src/ui/`, `src/components/`, `src/overlays/`,
  `src/runtime/`, `src/shell/`. `src/components/`, `src/overlays/` and `src/shell/` build from public
  headers only (`tessera_public_only`); `src/runtime/` is the private machinery (init, frame loop,
  menu window, layout tree, overlay host, toasts, building the Settings tab). The private
  header `src/internal.h` includes `src/internal/*.h`; it has using-declarations so the implementation
  can say `Group`, `notify`, `Overlay` unqualified.
- **Context:** `struct Context` derives from per-module state structs (`SettingsState`, `UiState`...)
  in `src/internal/context.h`. Field names are unchanged, so `ctx().popups` still works.
- **Rows:** `detail::Row` (`src/internal/items.h`) is what every row shares (label, tooltip, badge,
  visibility, setting, attached colour / key, menu entries); `Row::comp` is its `component::Base`.
  There is no row type any more: `draw_component()` in `src/ui/controls.cpp` carves every row and
  hands it to the component. A group's header switch is owned by a hidden `Toggle` row with
  `Row::header` set (translations skip it; the card header draws the switch).
- **Component API:** `include/tessera/component.h`: `Component<T>` / `Component<void>` with
  `height` (pixels, not design px: the text row's height depends on width), `layout`,
  `control_width`, `clamp`, `bindable`, `format`, `search_text`, `options` (option count for value
  binds' "next option"), `strings` (translatable text through `component::Strings`, used both to
  apply a language and to write the template), and protected `label()`, `draw_label()`,
  `tooltip()`. `Group::add<C>(id, label, def, args...)` for value rows, `Group::add<C>(label,
  args...)` for display-only rows. Not added: the plan's `menu()` hook (`Ref::menu_item` covers
  host rows; add it when a built-in needs its own menu rows).
- **Built-in components** in `src/components/`, one file each: toggle (+ checkbox), slider
  (`Slider`, `IntSlider`, `Range`), combo (`Combo`, `Multi`, `FileCombo`), select, segmented,
  color, keybind (`KeybindRow`: `Keybind` is the value type), input, list, curve (`CurveEditor`:
  `Curve` is the value type), text, separator, button, preview, custom; `Group::control` /
  `custom_row` are `component::Lambda<T>`.
- **Public only:** `src/components/` builds in the `tessera_public_only` CMake object library with
  just `include/` and ImGui on its include path, and `tools/clang_check.sh` checks it the same way.
  Each file includes `tessera/tessera.h` (the amalgamator strips that line). Most components draw
  through the `ts::ui` control of the same name: `next_control_is_row(c)` makes the next `ts::ui`
  control span the row (its exact width) and take the row's label and decorations. The cores
  (`toggle_core`, `slider_core`...) stay in `src/ui/` as `ts::ui`'s implementation. Select, list
  and curve draw themselves with `ts::draw` / `ts::style` / `ts::animation`.
- **Attachments:** `Ref::color()` / `Ref::keybind()` work on any row. A component's
  `attachment_line(c)` says where they sit (default: end of the label column, or left of
  `control_width()` on the first field-high line for `Layout::Full`); `draw_component()` draws the
  colour swatch there before the component and sets `Ctx::attachments`; `next_control_is_row(c)`
  carries it to the `ts::ui` control as `RowSpec::label_reserve`, so labels (and a toggle's click
  area) stay clear. Toggle: before the switch. Sliders: label line, before the value. An attached
  key gates `active()` for every value type. The attached key isn't drawn on the row (as before):
  it's edited from the right-click menu's Key binds and shown by the binds icon. Attachment state
  still lives on `Row` (`color`, `bind`, `color_alpha`, `color_state`, `swatch_min/max`, `ctx_color`).
- **Overlays:** `include/tessera/overlay.h`: `overlay::Overlay` with `draw(Ctx&)`, `defaults()`,
  `default_pos()`, `settings(Group&)` (rows under its toggle, shown while it's on), `strings()`
  (keys `settings.overlays.<id>.<suffix>`), `live()`; `overlay::add<O>(id, name, [opts,] args...)`
  and typed `overlay::find<O>(id)` (per-class tag `detail::overlay_type<O>()`, no RTTI). Built-ins
  in `src/overlays/` (watermark, keybind list, spectators, graph, `Lambda` for `overlay::custom`,
  list helpers `ListRows` / `list_header`, short forms in `overlay.cpp`). The host is
  `src/shell/overlay_host.cpp`: per-overlay state in `detail::OverlaySlot` (reached through
  `detail::OverlayAccess`), `Opts::order` sorts drawing and the Settings rows
  (`Context::overlay_rows`). Every overlay fades through the style alpha; `overlay::custom`'s
  function always gets alpha 1. Toasts stay a shell feature (`src/shell/toasts.cpp`): decided in
  phase 5, revisit only if a host needs to move them.
- **The shell's UI** (`src/shell/`: sidebar, top bar, content and search results, scope menus,
  Settings page widgets) draws through the public navigation model in `shell.h` (`shell::tabs()`,
  `current_tab()`, `open()`, `search()`, `Tab` / `Subtab` / `Group` accessors, `RowView` for rows,
  scope ops `modified()` / `reset()` / `copy()` / `paste()`). Its own state (search selection,
  slides, the revealed row, the Settings pages' lists) is `shell_ui::State` in `src/shell/shell_ui.h`,
  reset by `shutdown()` through `shell_ui_reset()`. The runtime calls the shell's entry points
  (`draw_sidebar`, `draw_topbar`, `draw_content`, `scope_menu_frame`, the Settings widgets) through
  declarations in `src/internal/api.h`. Menus use `ts::ui` popovers and context menus.
- **Tessera's side of a component** (`Base`'s methods, `Rescan::due`) is in
  `src/ui/component_base.cpp`. Per-row state: `detail::ListState` / `Rescan` in the component;
  slider editors and colour pickers live in the `ts::ui` controls' `UiControlState` (context, by id).
- **Public additions in phase 3:** `ts::style::mix` / `with_alpha` / `literals::operator""_dp`
  (the implementation uses the same literal), `ts::draw::polyline` / `stroke` / `scale_vertices`,
  `ts::animation::ease_toward`, `ts::i18n::builtin`, `Curve::normalize`, `ui::toggle` /
  `ui::checkbox` reserve, `ui::color` / `ui::keybind` on a setting `Var`, `ui::input(..., on_enter)`.
  Phase 4 added `Base::attachment_line()` and `Ctx::attachments`.
- **Layout tree:** `shell::Group` / `Subtab` / `Tab` are now method-only; their state is
  `detail::GroupState` / `SubtabState` / `TabState` (`src/internal/shell.h`). Inside `src/`, the names
  `Group`, `Subtab`, `Tab` are aliases of the state types.
- **Tests:** `tests/component_test.cpp` (public header only) builds a user component and checks undo,
  configs, clamping, value binds, the right-click menu and search.
- **Modified dot:** it shows only when label + 9 design px fits in the room the label was given
  (before, each row type had its own cut-off). Render-diff doesn't cover it (default values show no dot).
- **Popups moved to `ts::ui`:** the group, scope and subtab menus are `ts::ui` popovers / context
  menus since phase 6, so their placement differs slightly from before (render-diff doesn't open
  popups). A failed scope paste is now always a warning toast.
- **Commits per component:** phase 3 grouped related components per commit (sliders, choices,
  colour / key / input, list / curve / header) instead of one commit each.
- **Docs:** README.md and docs/getting-started.md use the namespaced API and describe the three
  layers. `docs/reference/` is generated: run `python tools/check_api.py --emit` after changing a
  public header (it isn't checked automatically, so regenerate before committing header changes).
  `check_api.py` skips `namespace detail`; ctest's `api_docs` test fails on any undocumented public
  declaration. The screenshots in `docs/screenshots/` predate the refactor (the menu looks the same).
- **Demo:** the Toolkit tab has a `Stars` component class and the player bar is a `PlayerBar`
  overlay class, listed in Settings > Overlays with a "Show playback time" option.
- `TESSERA_VERSION` stays "0.2.0" until the merge, because the sidebar draws it and render-diff would
  flag every page. `TESSERA_API_LEVEL` is 3.

## Next step

1. **Merge `refactor/components` into `main` (ask the user first).** Bump `TESSERA_VERSION` to
   "0.3.0" in `include/tessera/core.h` (and `project(... VERSION ...)` in CMakeLists.txt) as the
   last commit on the branch; the sidebar draws the version, so render-diff shows every page
   changed by that commit only. Then merge into `main` (a merge commit keeps the phase history) and
   leave pushing to the user.
2. **Phase 8: the agent skill** (`.claude/skills/tessera-extend/`), made with the skill-creator
   skill, from the plan's two authoring guides updated to the final API (component, overlay,
   verification references and templates). See the plan's phase 8 for the test prompts.

## Verifying a change

```sh
python tools/amalgamate.py                     # regenerate single_include/tessera.h (the build does it too)
cmake --build build --config Release           # must be warning-free
sh tools/clang_check.sh                        # must print "clean"
cd build && ctest -C Release                   # config + smoke tests
python tools/render_diff/render_diff.py HEAD   # every demo page "same" unless the change means to alter it
python tools/check_api.py                      # undocumented public declarations: must be 0 (ctest runs --strict)
python tools/check_api.py --emit               # regenerate docs/reference/ after header changes
```

## Gotchas

- **Windows, MSVC (VS 2026), no GCC or clang++.** `tools/clang_check.sh` uses VS's `clang-tidy` for
  clang diagnostics. Builds use the existing `build/` directory (Visual Studio generator).
- **Shell escaping:** the Bash tool turns `\n` inside inline commands and heredocs into real
  newlines, which breaks C++ string literals and Python regexes. Write multi-line edits as script
  files (or use the Edit tool) instead of inline `python - <<EOF` with escapes.
- **Injected class names:** inside a member function of `shell::Tab` (or `Group`, `Subtab`, or a
  function defined as `shell::tab`), `Tab` means `shell::Tab`, not the internal alias. Write
  `detail::TabState* t = detail::state(this);`. Internal code that calls the public builders gets
  typed results from `TabState::subtab`, `SubtabState::group` and `detail::tab_state()`.
- **Ids changed under component rows:** `draw_component()` pushes `##control`, so a ported row's
  ImGui ids differ from before (popovers, child windows, animations). Nothing renders differently,
  but don't compare ids across revisions.
- **Stale builds after `mv`:** restoring a file with `mv` keeps its old timestamp, and MSBuild then
  skips the rebuild. `touch` the file.
- **The single header is one translation unit:** file-local (`static`) names must be unique across
  all of `src/`. The smoke test compiles the single header and catches clashes.
- **render-diff** builds both sides with the working tree's harness, so its API-level block
  (`tools/render_diff/harness.cpp`) must compile against the base revision too. When the public API
  changes shape again, add a block for the new `TESSERA_API_LEVEL`.
- **The smoke test** (`tests/smoke_test.cpp`) reads internals through `ts::ctx()`;
  `tests/toolkit_host.cpp` sees only the public header and must stay that way.
- ImGui ids: popover and control ids use the current id stack. Open and begin a popover in the same
  id scope, and call `ui::popover_open` during a frame.
