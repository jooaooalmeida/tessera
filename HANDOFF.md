# Handoff

The state of the work in progress, so a new session can pick it up without the history of the old
one. **Update this file at the end of every task** (see CONTRIBUTING.md, rule 11). Keep it short:
what's done, what's next, and anything a newcomer would trip over.

Last updated: 2026-11-23, after phase 1 (commit `c8e3f83`).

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
| 2: row core and Component API | **next** | |
| 3: port the remaining components | to do | |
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
- **Sources:** `src/foundation/`, `src/style/`, `src/ui/`, `src/overlays/`, `src/shell/`. The private
  header `src/internal.h` includes `src/internal/*.h`; it has using-declarations so the implementation
  can say `Group`, `notify`, `Overlay` unqualified.
- **Context:** `struct Context` derives from per-module state structs (`SettingsState`, `UiState`...)
  in `src/internal/context.h`. Field names are unchanged, so `ctx().popups` still works.
- **Items** are still the old `Item` struct with an `ItemType` enum and switches in
  `src/ui/controls.cpp`. Phase 2 replaces them with the Component API; the control cores
  (`toggle_core`, `slider_core`... in `src/ui/controls.cpp`) already draw from value pointers and are
  the starting point.
- **Docs are stale on purpose:** README.md and docs/getting-started.md still show the pre-namespace
  API (`ts::init`, `ts::tab`...). Phase 7 rewrites them.
- `TESSERA_VERSION` stays "0.2.0" until the merge, because the sidebar draws it and render-diff would
  flag every page. `TESSERA_API_LEVEL` is 3.

## Next step (phase 2)

From the plan: `Row` replaces the shared part of `Item`; the Component API lands in
`include/tessera/component.h`; `Group::control` becomes `component::Lambda`; port the display-only
rows (text, separator, button, preview, custom) and the toggle. Done when render-diff is identical
and a public test builds a user component that gets undo, configs, binds, the right-click menu and
search. Also move `Group` / `Subtab` / `Tab` internals (the members marked `// internal` in
`shell.h`) out of the public header while touching them.

## Verifying a change

```sh
python tools/amalgamate.py                     # regenerate single_include/tessera.h (the build does it too)
cmake --build build --config Release           # must be warning-free
sh tools/clang_check.sh                        # must print "clean"
cd build && ctest -C Release                   # config + smoke tests
python tools/render_diff/render_diff.py HEAD   # every demo page "same" unless the change means to alter it
python tools/check_api.py                      # undocumented public declarations (99 now; phase 7 gets it to 0)
```

## Gotchas

- **Windows, MSVC (VS 2026), no GCC or clang++.** `tools/clang_check.sh` uses VS's `clang-tidy` for
  clang diagnostics. Builds use the existing `build/` directory (Visual Studio generator).
- **Shell escaping:** the Bash tool turns `\n` inside inline commands and heredocs into real
  newlines, which breaks C++ string literals and Python regexes. Write multi-line edits as script
  files (or use the Edit tool) instead of inline `python - <<EOF` with escapes.
- **The single header is one translation unit:** file-local (`static`) names must be unique across
  all of `src/`. The smoke test compiles the single header and catches clashes.
- **render-diff** builds both sides with the working tree's harness, so its API-level block
  (`tools/render_diff/harness.cpp`) must compile against the base revision too. When the public API
  changes shape again, add a block for the new `TESSERA_API_LEVEL`.
- **The smoke test** (`tests/smoke_test.cpp`) reads internals through `ts::ctx()`;
  `tests/toolkit_host.cpp` sees only the public header and must stay that way.
- ImGui ids: popover and control ids use the current id stack. Open and begin a popover in the same
  id scope, and call `ui::popover_open` during a frame.
