# Handoff

The state of the work in progress, so a new session can pick it up without the history of the old
one. **Update this file at the end of every task** (see CONTRIBUTING.md, rule 11). Keep it short:
what's done, what's next, and anything a newcomer would trip over.

Last updated: 2026-11-23, after phase 2.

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
| 3: port the remaining components | **next** | |
| 4: attachments | to do | |
| 5: Overlay API | to do | |
| 6: shell on public layers | to do | |
| 7: reference, docs, demo | to do | |
| 8: agent skill (with the skill-creator skill) | to do | |

## Where things are now

- **Public API:** `include/tessera/*.h`, one header and namespace per module (`ts::shell`,
  `ts::settings`, `ts::component`, `ts::overlay`, `ts::style`, `ts::animation`, `ts::draw`,
  `ts::font`, `ts::ui`, `ts::input`, `ts::i18n`, `ts::config`, `ts::theme`). `ts::` itself holds the
  vocabulary types (`Var`, `Ref`, `Keybind`, `Curve`, `Box`...). `tessera.h` includes everything.
- **Sources:** `src/foundation/`, `src/style/`, `src/ui/`, `src/components/`, `src/overlays/`, `src/shell/`. The private
  header `src/internal.h` includes `src/internal/*.h`; it has using-declarations so the implementation
  can say `Group`, `notify`, `Overlay` unqualified.
- **Context:** `struct Context` derives from per-module state structs (`SettingsState`, `UiState`...)
  in `src/internal/context.h`. Field names are unchanged, so `ctx().popups` still works.
- **Rows:** `detail::Row` (`src/internal/items.h`) is the shared part of a row; `Row::comp` is its
  `component::Base`. Rows with a component have `type == IT_Component` and draw through
  `draw_component()` in `src/ui/controls.cpp` (carves the row, label column, tooltip, fires changes).
  The rest still use `ItemType` and the switches in `src/ui/controls.cpp` until phase 3 ports them.
  `IT_Header` is the hidden row that owns a group's header switch.
- **Component API:** `include/tessera/component.h`: `Component<T>` / `Component<void>` with
  `height` (pixels, not design px: the text row's height depends on width), `layout`,
  `control_width`, `clamp`, `bindable`, `format`, `search_text`, and protected `label()`,
  `draw_label()`, `tooltip()`. `Group::add<C>(id, label, def, args...)` for value rows,
  `Group::add<C>(label, args...)` for display-only rows. Value binds, clamping, search and the
  modified dot ask the component. Not added yet: the plan's `menu()` and `strings()` hooks (combos
  need `strings()` for option translations in phase 3).
- **Built-in components** in `src/components/`: toggle (and checkbox), text, separator, button,
  preview, custom; `Group::control` / `custom_row` are `component::Lambda<T>`. They still include
  `internal.h` (toggle uses `toggle_core`, `color_button` and the row's attached colour; text uses
  `add_text`). Phase 3 must make `src/components/` public-only (`tessera_public_only` target).
- **Layout tree:** `shell::Group` / `Subtab` / `Tab` are now method-only; their state is
  `detail::GroupState` / `SubtabState` / `TabState` (`src/internal/shell.h`). Inside `src/`, the names
  `Group`, `Subtab`, `Tab` are aliases of the state types.
- **Tests:** `tests/component_test.cpp` (public header only) builds a user component and checks undo,
  configs, clamping, value binds, the right-click menu and search.
- **Modified dot:** for component rows it now shows only when label + 9 design px fits in the room
  the label was given (before, each row type had its own cut-off). Render-diff doesn't cover it
  (default values show no dot).
- **Docs are stale on purpose:** README.md and docs/getting-started.md still show the pre-namespace
  API (`ts::init`, `ts::tab`...). Phase 7 rewrites them.
- `TESSERA_VERSION` stays "0.2.0" until the merge, because the sidebar draws it and render-diff would
  flag every page. `TESSERA_API_LEVEL` is 3.

## Next step (phase 3)

From the plan: one commit per component (checkbox is already done): slider (float, int), range,
combo (and the file-list combo used by Settings > Interface > Language), multi, select, segmented,
colour, keybind, input, list, curve, header switch. Each moves its draw code and per-row state
(`ControlState`, list-editor rows, curve handle...) into a component class in `src/components/`,
and its builder in `src/shell/layout.cpp` becomes `add<component::X>`. Add the `strings()` hook
with the combos (option translations, `i18n.cpp` reads `options_src` today) and give option counts
to value binds (`has_options` in `value_binds.cpp`). Then remove `ItemType`, the type switches and
`ControlState`, and add the `tessera_public_only` CMake target that builds `src/components/`.
Done when no `IT_` identifier remains and render-diff is identical.

## Verifying a change

```sh
python tools/amalgamate.py                     # regenerate single_include/tessera.h (the build does it too)
cmake --build build --config Release           # must be warning-free
sh tools/clang_check.sh                        # must print "clean"
cd build && ctest -C Release                   # config + smoke tests
python tools/render_diff/render_diff.py HEAD   # every demo page "same" unless the change means to alter it
python tools/check_api.py                      # undocumented public declarations (83 now; phase 7 gets it to 0)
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
