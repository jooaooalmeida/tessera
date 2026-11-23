# Handoff

The state of the work in progress, so a new session can pick it up without the history of the old
one. **Update this file at the end of every task** (see CONTRIBUTING.md, rule 11). Keep it short:
what's done, what's next, and anything a newcomer would trip over.

Last updated: 2026-11-23, partway through phase 3 (every row is a component; public-only not done).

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
| 3: port the remaining components | **in progress** | `1ce6efc` (options / strings hooks, sliders), `de4032d` (combo, multi, select, segmented, file combo), `69fefd3` (colour, keybind, input), `2a287e8` (list, curve, header switch), `cdab384` (ItemType, switches, per-type fields removed). Left: public-only components |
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
  `custom_row` are `component::Lambda<T>`. Per-row state lives in the component, in small structs in
  `ts::detail` (`SliderState`, `ColorState`, `ListState`, `Rescan`). `ts::ui` controls keep theirs in
  `UiControlState` (context, by id).
- **Still private:** the components include `internal.h`. Most call shared cores in `src/ui/`
  (`toggle_core`, `slider_core`, `combo_core`, `segmented_core`, `input_core`, `key_row_core`,
  `color_button`) that `ts::ui` uses too; list, curve and select draw with internal helpers (`T()`,
  `col`, `mix`, `text_in`, `anim`, `_dp`...). The toggle and colour rows reach into the row for the
  attached colour.
- **Layout tree:** `shell::Group` / `Subtab` / `Tab` are now method-only; their state is
  `detail::GroupState` / `SubtabState` / `TabState` (`src/internal/shell.h`). Inside `src/`, the names
  `Group`, `Subtab`, `Tab` are aliases of the state types.
- **Tests:** `tests/component_test.cpp` (public header only) builds a user component and checks undo,
  configs, clamping, value binds, the right-click menu and search.
- **Modified dot:** it shows only when label + 9 design px fits in the room the label was given
  (before, each row type had its own cut-off). Render-diff doesn't cover it (default values show no dot).
- **Commits per component:** phase 3 grouped related components per commit (sliders, choices,
  colour / key / input, list / curve / header) instead of one commit each.
- **Docs are stale on purpose:** README.md and docs/getting-started.md still show the pre-namespace
  API (`ts::init`, `ts::tab`...). Phase 7 rewrites them.
- `TESSERA_VERSION` stays "0.2.0" until the merge, because the sidebar draws it and render-diff would
  flag every page. `TESSERA_API_LEVEL` is 3.

## Next step: finish phase 3 (public-only components)

Done when `src/components/` compiles without `src/internal/` on its include path (add a
`tessera_public_only` CMake object library for it) and render-diff stays identical. Suggested order:

1. **Fill the public API gaps** the components need, each as a documented call in its module:
   colour mixing (`mix`, `with_alpha` -> `ts::style`), `polyline` / `stroke_rect` / `scale_verts`
   (-> `ts::draw`), `ease_toward` / `reduced` (-> `ts::animation`), built-in UI strings by key
   (`ui_text` -> `ts::i18n`), key capture (-> `ts::input`), `Curve::normalize`, the files epoch for
   `Rescan` (-> `ts::config`), and a field's text baseline (`text_top_for`, `push_text_colors`).
2. **Move each core into its component file**, written against public calls, and make the `ts::ui`
   twin call it (the plan: "`ui::slider` is the slider component's draw used on a plain value").
   The cores take a `RowSpec` for the label; replace it with a small public description (label
   text, tooltip, and the component when it's a group row, so `draw_label` adds the decorations).
3. **Toggle and colour** need the attached colour / key, which is phase 4's attachment API. Do phase
   4 first, or at least its public surface, then make those two public-only.
4. Simple ones first: text, separator, preview, button, custom, select, then input, combo,
   segmented, slider, keybind, list, curve, colour, toggle.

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
