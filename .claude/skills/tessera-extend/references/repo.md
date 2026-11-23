# Inside the Tessera repository

You're adding or changing a built-in component or overlay. Read `CONTRIBUTING.md` (the ground
rules) first.

## Where things go

| What | Where |
|---|---|
| a built-in component's class, with doc comments | `include/tessera/component.h` (namespace `ts::component`) |
| its implementation, one file each | `src/components/<name>.cpp` |
| a built-in overlay's class, with doc comments | `include/tessera/overlay.h` (namespace `ts::overlay`) |
| its implementation | `src/overlays/<name>.cpp`; short forms (`overlay::graph`-style) in `src/overlays/overlay.cpp` |
| an overlay Tessera adds by itself (driven by `shell::Options`) | registered in `overlays_init()`, `src/runtime/overlay_host.cpp`, plus a documented `Options` field |
| a `Group` builder (`g.slider(...)`-style), only for widely used components | declared in `include/tessera/shell.h`, implemented in `src/runtime/layout.cpp` as `return add<component::X>(...)` |
| a public test | `tests/<name>_test.cpp` (after `tests/component_test.cpp` / `overlay_test.cpp`), added to `add_executable(tessera_smoke ...)` in `CMakeLists.txt`, declared in `tests/smoke.h`, called from `main()` in `tests/smoke_test.cpp` |
| a demo row or overlay (user-facing features) | `examples/demo.cpp` |

`src/components/`, `src/overlays/` and `src/shell/` build in the `tessera_public_only` target
with only `include/` and ImGui on the include path: start files with the
`IMGUI_DEFINE_MATH_OPERATORS` guard and `#include "tessera/tessera.h"`, as the existing files do. If something you need is private, add a
documented public call to the right module (`include/tessera/<module>.h` + `src/`) instead.
File-local (`static`) names must be unique across `src/`: the single header puts every file in
one translation unit, so prefix helpers with the component's name.

When changing a built-in, keep its value type, setting paths and translation keys unless the
change is about them, keep existing builder signatures working (an overload or a defaulted
parameter), and keep render-diff `same` on every page unless the change is visible by design.

## Verifying a change

Run all of these before reporting the work as done, and report the results honestly: which
passed, and any render-diff page that changed with the reason.

```sh
python tools/amalgamate.py                     # regenerate single_include/tessera.h (the build does it too)
cmake --build build --config Release           # must be warning-free
sh tools/clang_check.sh                        # must print "clean" (components, overlays, shell checked with public headers only)
cd build && ctest -C Release                   # config, smoke (incl. the public tests) and api_docs
python tools/render_diff/render_diff.py HEAD   # every demo page "same" unless the change means to alter it
python tools/check_api.py --emit               # regenerate docs/reference/ after header changes
```

## What each one catches

- **The build** compiles `src/components/`, `src/overlays/` and `src/shell/` in the
  `tessera_public_only` target: an `#include "internal.h"` or a private symbol fails here. It must
  be warning-free (MSVC; Windows builds use the existing `build/` folder, Visual Studio generator).
  A new `.cpp` in a module folder is picked up by the CMake globs on the next build.
- **`clang_check.sh`** runs clang-tidy's diagnostics (`-Wall -Wextra`) on every file, the public
  ones with only `include/` on the path.
- **`ctest`**: `config` (codec), `smoke` (headless frames over the single header, plus the public
  tests), `api_docs` (`check_api.py --strict`: every public declaration has a doc comment; a
  trailing `// comment` or a comment block directly above counts; `namespace detail` is skipped).
  The smoke test compiles the single header as one translation unit, so it also catches two files
  in `src/` with the same `static` name.
- **render-diff** builds the base revision and the working tree with the same headless harness,
  renders every demo page and compares vertex hashes. A new demo row changes its page (expected);
  every other page must be `same`. If a page changes and you didn't mean it to, find out why
  before going on (a token used differently, a width rounded, a draw call reordered).

## Proving a test can fail

A test that passes the first time proves little. For each new check, break the behaviour (comment
out `clamp`, return a wrong size, skip a `strings()` entry), rebuild the smoke target, see the
`CHECK` fail, then restore it. If you restore a file with `mv`, `touch` it afterwards: `mv` keeps
the old timestamp and MSBuild may skip the rebuild.

## Gotchas

- **Shell escaping**: inline shell commands and heredocs can turn `\n` into real newlines, which
  breaks C++ string literals and Python regexes. Write multi-line edits with the edit tool or as
  script files.
- **Public API gaps**: if a component or overlay needs something private, add a documented public
  call to the right module (`include/tessera/<module>.h` + its implementation in `src/`), then use
  it. Don't widen the include path.
- **Commits** (if asked to commit): one logical step per commit, SSH-signed, a message that says
  what changed and why, no attribution lines.
