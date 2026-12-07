# Tessera

A styled component library for [Dear ImGui](https://github.com/ocornut/imgui), and a menu built
from it: sidebar tabs, sliding subtabs, animated components, search, notifications, on-screen
overlays and a compact config system. It only talks to ImGui and `ImDrawList`, so it works with
every backend.

To add Tessera to an existing ImGui project by dropping in one file, with no build system, see
[Getting started](docs/getting-started.md). The [API reference](docs/reference/README.md) has a
page per module.

## Three layers

Tessera builds its own features from the same public layers you get:

1. **Foundation modules**, each with its own header and namespace: `ts::style` (theme colours and
   design tokens), `ts::animation`, `ts::draw`, `ts::font`, `ts::input`, `ts::settings`,
   `ts::config`, `ts::theme`, `ts::i18n`, and `ts::ui` (the controls on plain values, popovers,
   menus, tooltips). `ts::` itself only holds the shared vocabulary types (`Var`, `Ref`,
   `Keybind`, `Curve`, `Box`).
2. **Components and overlays**: a component is a kind of row in a group (`ts::component`), an
   overlay is something on screen with the menu open or closed (`ts::overlay`). Every built-in
   component and overlay is written against these public APIs, so yours are peers of the
   built-ins rather than an escape hatch.
3. **The shell** (`ts::shell`): the menu window, sidebar, top bar, search, and the built-in
   screens - the Settings screen, the Configs tab and the opt-in Scripts tab (`ts::scripts`) -
   drawn from layers 1 and 2. Each built-in screen is opt-in: an app that has no use for configs
   sets `opt.configs = false` and never shows a Configs tab.

`tessera/tessera.h` includes every module.

![Tessera](docs/screenshots/01_aim.png)

## Features

- **Widgets:** toggle, checkbox, slider (float/int; click the value to type, scroll or click
  either end of the track to step), range slider,
  combo, multi-combo, select list, segmented control, colour picker (SV square, hue, alpha, hex,
  plus rainbow / pulse / two-colour gradient animation), keybind (hold / toggle / always, with
  modifier combinations like Ctrl+Shift+X), text input, list editor (add, remove, drag to
  reorder), curve editor (click to add points, drag to move, double-click to remove; a smooth
  line through every point that never overshoots), radio group, chips (multi-select pills), stepper,
  date picker with a calendar, date range (quick ranges and a two-click calendar), code editor
  (syntax highlighting for Lua, C/C++/GLSL, Python and JSON, line numbers, auto-indent, opens in a
  modal), multi-line text area, preview canvas, button, button group (with
  click-to-confirm), alert callout, progress bar, read-only info row, text, separator, raw ImGui.
- **Key binds, one place for all of them:** right-click any setting and choose *Key binds*.
  Users add binds there themselves, like "hold Alt: FOV = 10", "toggle V: 110" or "press K: next
  option"; nothing is bound behind their back. A small key icon
  after a label shows a setting has binds and lights up while one is active. Binds travel with
  configs, show in the keybind list, and never leak a temporary value into a saved config or the
  undo history.
- **Attachments:** any row can carry a colour swatch (`.color()`), saved with it and following
  its `active()`.
- **Layout:** tabs with icons and badges, subtabs, group cards in two masonry columns (or the
  full width), an optional switch in a card's header that turns the whole group on or off,
  collapsible sidebar. Tabs about the app itself (`Tab::bottom()`) sit at the bottom of the
  sidebar and can show an indicator dot (`Tab::indicator()`).
- **Settings screen:** theme, interface and overlays live on a screen of their own, opened from
  the gear beside the profile or the profile menu (which takes the app's own items through
  `shell::profile_menu`), with a back button and Esc to return.
- **Undo / redo** with Ctrl+Z and Ctrl+Shift+Z (or Ctrl+Y). A slider drag, a config load or a
  group paste is one step.
- **Responsive top bar:** as the menu narrows, search becomes an icon, the title steps aside,
  subtabs tighten and finally turn into a dropdown. Resize from the corner or the right and
  bottom edges.
- **Resolution independent placement:** the menu and every overlay remember where they sit as a
  fraction of the free screen space, so after a resolution change a widget on the right edge is
  still on the right edge and a centred one is still centred.
- **Groups, subtabs and tabs:** right-click a card's header (or its ... button), a subtab or a
  sidebar tab to reset, copy or paste all of its settings. They copy as a short line of text, like
  configs, and pasting only changes the settings the copy covers. Which cards offer this is set
  when a group is made (`group("Library", 2, false)` for a list of files or a status card); those
  cards stay out of their page's and tab's reset / copy / paste too.
- **Search** (Ctrl+F) across every tab, by any words in any order, ignoring case and accents and
  forgiving a typo in longer words ("feild of veiw" finds Field of view). Matches are highlighted,
  results show where they live (Aim > General), arrow keys pick one and Enter jumps to it. The
  empty search field offers recent searches. Rows can carry extra `keywords` or stay out of search.
- **Keyboard and gamepad:** arrows, Tab or the D-pad move a focus ring between rows,
  Left / Right change the focused value, Enter / Space / A press it, Ctrl+Tab or the shoulder
  buttons change tab, the triggers change subtab and Esc / B backs out. Key binds take gamepad
  buttons, and binding a key that's already used warns (a triangle on both rows) without
  stopping you: two features on one key is allowed.
- **Shortcuts overlay** (F1, or the profile menu; `shell::show_help()`): the menu's keys, the
  gamepad and every key bind the user has set.
- **Notifications:** info / success / warning / error toasts that stack in the corner the user
  picks, pause on hover and close on click. `notify()` returns a handle to update, keep or dismiss
  a toast; toasts can carry up to three buttons ("Undo"), a progress bar that keeps them up until
  the work is done, a sticky mode, and repeats merge into one toast with a count.
- **See-through menu and overlays:** Settings > Appearance sets the menu's and the overlays'
  opacity, and with a blur hook from the host (`shell::set_blur_hook`) what's behind them is
  blurred. `examples/` has the hook for Direct3D 11, OpenGL 3 and Metal.
- **Open / close callbacks:** `Options::on_open` and `Options::on_close` (pause the game, show the
  cursor).
- **Popups** animate in and out, close on an outside click or Esc, and the control that opened one
  closes it again.
- **Overlays** drawn even when the menu is closed: watermark (user, fps, ping, clock), live graph,
  keybind list (only the binds in effect, or every bind while you learn them), spectator list, or
  your own. Drag them while the menu is open; they snap to each other's edges (Shift: to a grid,
  Alt: free). Right-click one for its options, its own size and opacity, Lock position, Reset and
  Hide; Settings > Overlays only switches them on. The graph takes several series, bars or a
  line, a dashed threshold and a min / avg / max footer; the watermark's segments can be picked
  and reordered. Hosts choose which built-ins
  they get: `opt.watermark = false` drops the watermark, and the keybind list only appears once
  the app has a key bind (`opt.keybind_list` forces it on or off). Settings > Overlays hides
  itself while there are no overlays. With `ts::overlay::Opts` an overlay can also be host UI:
  fixed in place, anchored to a screen edge or corner, shown and hidden by the app instead of
  Settings, and interactive (buttons and popovers in a control bar or a "Skip intro" prompt).
  Overlays of your own (`ts::overlay::Overlay`) get the same placement, fades, Settings rows and
  translations as the built-ins.
- **Components of your own** (`ts::component::Component<T>`) get the label, tooltip, right-click
  menu, value binds, undo, configs and search of the built-in rows; `Group::control<T>` is the
  quick form for a row drawn by a function.
- **UI toolkit** for controls that look and behave like Tessera's: theme colours and metrics
  (`ts::style`), animation that follows the user's motion settings (`ts::animation`), cap-height
  text, icons, cards and fields (`ts::draw`, `ts::Box`), the built-in controls on plain values in
  any ImGui window (`ts::ui::toggle`, `slider`, `combo`, `button`...), anchored popovers, menus
  and tooltips, modals over the menu (`ui::begin_modal`), month calendars (`ui::calendar`,
  `ui::calendar_range`) and the code editor (`ui::code_editor`). `ts::shell::needs_frame()`, `ts::input::wants_mouse()` and
  `ts::input::wants_keyboard()` help apps that render on demand or share input with a viewport.
- **Configs** (a tab of their own; `opt.configs = false` leaves it out): a library of saved
  configs with load / save in place, rename, delete with a confirming second click, copy and paste
  as text, reset, and an unsaved-changes dot on the tab. The last config loads again on start.
  Search, sort (newest, name, author) and favourites; opt-in autosave; a backup of the previous
  version on each save, restorable from a config's right-click menu. A config records only an
  author id (`config::set_author`); names, details and pictures come from your backend through
  `config::set_author_resolver`, so sharing, accounts and verification stay the app's.
  Theme, accent, scale, menu key and overlay positions are per-machine and save themselves.
- **Scripts** (opt-in, `ts::scripts::enable`): script files in a folder, switched on and off
  (saved with configs, undoable), created, renamed and deleted in the Scripts tab and edited in a
  code editor over the menu. Tessera calls the app back when a script is switched on, off or
  saved (also when it's edited in another editor); running it is the app's job. Scripts describe
  themselves in comments at their top (`-- @name`, `@description`, `@author`, `@version`), can
  sit in subfolders, keep a log the editor shows (`scripts::log`), and can declare settings of
  their own (`scripts::group(name)`) that appear while they're on and save with configs.
- **Themes:** six presets (Graphite, Midnight, Carbon, Paper, Sand, Mist), an editor for every
  neutral of both the dark and the light palette, a runtime accent (which can also be animated),
  and theme files you can save, load and share as text.
- **Interface scale** from 75% to 200%. Fonts are re-rasterised at the new size (ImGui 1.92's
  dynamic fonts), so text stays sharp on 1440p and 4K screens.
- **Accessibility:** reduce motion (fades instead of slides and zooms) and high contrast, which
  is part of the theme: a stronger text ramp and an outline (`style::Colors::edge`, drawn by
  `draw::fill` and `draw::field`) on every filled shape, so components of your own follow it too.
- **Translations** from plain-text files keyed by setting id (`aim.general.fov = Sichtfeld`),
  picked in Settings > Interface. The embedded font covers Latin, Greek and Cyrillic; other scripts
  come from the system's fonts.
- **Quality of life:** right-click any setting to reset it, copy its value or paste one
  (right-click its colour swatch for the colour); a dot
  marks values changed from their defaults; disabled settings say why on hover; arrow keys nudge
  a hovered slider (Shift = x10); click-to-confirm buttons and menu rows slide their new text in,
  and rows in the Configs and Scripts lists grow in and fold away; Ctrl+S saves the loaded config; the window resizes from its corner.
- **Fonts:** Inter (digits remapped to tabular figures, so numbers don't jitter) and 2,400+
  Lucide icons, embedded, rasterised with FreeType; or the OS's own UI font
  (`Options::text_font = ts::font::Face::System`). Scripts the text font lacks (Chinese, Japanese,
  Korean, Arabic, Hebrew...) come from the system's fonts, memory-mapped so they cost nothing until
  used, and `ts::font::add_fallback` adds your own. Arabic is joined and right-to-left text is put in
  display order.

| | |
|---|---|
| ![Visuals](docs/screenshots/02_visuals.png) | ![Theme](docs/screenshots/03_theme.png) |
| ![Search](docs/screenshots/06_search.png) | ![Portuguese at 125%](docs/screenshots/07_portuguese_125.png) |

## Build

```sh
brew install freetype cmake ninja        # FreeType is optional but recommended
cmake -S . -B build -G Ninja
cmake --build build
./build/tessera_demo                     # GLFW + Metal (macOS); Insert toggles the menu
./build/tessera_demo_gl3                 # GLFW + OpenGL 3 (Windows, Linux, macOS)
./build/tessera_tests && ./build/tessera_smoke
```

### Windows

You need Visual Studio 2022 or newer with the **Desktop development with C++** workload
(it includes CMake) and Git, which CMake uses to download GLFW. From a PowerShell prompt in
the repository:

```powershell
cmake -S . -B build                          # picks the newest Visual Studio
cmake --build build --config Release
.\build\Release\tessera_demo_dx11.exe        # Win32 + Direct3D 11; Insert toggles the menu
.\build\Release\tessera_demo_gl3.exe         # GLFW + OpenGL 3
ctest --test-dir build -C Release            # config codec + single-header smoke test
```

Visual Studio is a multi-config generator, so binaries land in `build\Release\` (or
`build\Debug\` with `--config Debug`). You can also open the folder in Visual Studio
(**File > Open > Folder**) and build from there, or use Ninja from a *Developer PowerShell
for VS* (`cmake -S . -B build -G Ninja`, binaries in `build\`).

FreeType is optional; without it CMake prints a warning and falls back to stb_truetype. To
use it, install it with [vcpkg](https://vcpkg.io) and point CMake at vcpkg's toolchain file
(start from a fresh `build` folder):

```powershell
vcpkg install freetype:x64-windows-static-md
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
      -DVCPKG_TARGET_TRIPLET=x64-windows-static-md
```

The `static-md` triplet links FreeType into each binary, so no DLLs are copied next to them.
To drop the Visual C++ runtime DLLs too, for example for a single-file DLL, see
[Building into a single file](docs/getting-started.md#building-into-a-single-file).

Python 3 is optional too. With it, the build regenerates `single_include/tessera.h` from
`src/`. Without it, the committed copy is used.

Demo hosts, all sharing `examples/demo.cpp`:

| host | folder | platforms |
|---|---|---|
| GLFW + Metal (with the headless screenshot mode) | `examples/glfw_metal` | macOS |
| GLFW + OpenGL 3 | `examples/glfw_opengl3` | Windows, Linux, macOS |
| Minimal: the single header in a stock ImGui app ([guide](docs/getting-started.md)) | `examples/minimal` | Windows, Linux, macOS |
| Win32 + Direct3D 11 | `examples/win32_dx11` | Windows |
| SDL3 + OpenGL 3 (`-DTESSERA_EXAMPLE_SDL3=ON`, downloads SDL3) | `examples/sdl3_opengl3` | Windows, Linux, macOS |

CMake options: `TESSERA_BUILD_IMGUI` (use the vendored ImGui, or turn off and provide your
own `imgui` target), `TESSERA_FREETYPE`, `TESSERA_BUILD_EXAMPLES`,
`TESSERA_EXAMPLE_SDL3`, `TESSERA_BUILD_TESTS`.

Requires C++20 and Dear ImGui 1.92 or newer (master or docking). The vendored copy is the
tagged 1.93.0 release.

### Single header

`single_include/tessera.h` is the whole library in one file (regenerated by the build, or run
`python3 tools/amalgamate.py`). Drop it into any ImGui project:

```cpp
// in exactly one .cpp, before any ImGui header:
#define TESSERA_IMPLEMENTATION
#include "tessera.h"
```

Everywhere else just `#include "tessera.h"`. Tessera depends on nothing but Dear ImGui.
[Getting started](docs/getting-started.md) walks through the whole
setup, with compile commands for each platform.

## Usage

```cpp
#include <tessera/tessera.h>

ImGui::CreateContext();
// ... init your platform + renderer backends ...
ts::shell::init();                                  // loads fonts, builds the Settings tab

auto& aim = ts::shell::tab("Aim", TS_ICON_CROSSHAIR);
auto& g   = aim.subtab("General").group("Targeting");

auto enabled = g.toggle("enabled", "Enabled").color();
auto fov     = g.slider("fov", "Field of view", 1.f, 180.f, 90.f, "%.0f°").hotkey(ImGuiKey_LeftAlt, 10.f);
auto bone    = g.combo("bone", "Target bone", {"Head", "Neck", "Chest"});
auto style   = g.segmented("style", "Box style", {"2D", "Corners", "3D"}).badge("NEW");
auto curve   = g.curve("curve", "Smoothing curve");
auto friends = g.list("friends", "Never target", {}, "Add a name");
g.color("tint", "Tint", ImVec4(1, 1, 1, 1)).enabled_if([=] { return enabled.value(); }, "Turn on Enabled first");

auto& esp = aim.subtab("General").group("ESP");
auto esp_on = esp.header_toggle("esp_enabled");     // a switch in the card header
esp.preview(200.f, [](ImDrawList* dl, ImVec2 a, ImVec2 b) { /* draw a live preview */ });

auto& speed = ts::overlay::graph("speed", "Speed", "u/s");
ts::overlay::spectators([] { return std::vector<ts::overlay::Spectator>{{"kite", "Free cam"}}; });
ts::overlay::watermark_ping([] { return my_ping_ms(); });

// every frame
ImGui::NewFrame();
speed.push(current_speed);
ts::shell::render();
ImGui::Render();

if (enabled.active())                               // on, not greyed out, and its key condition holds
    aim_at(bone.value(), fov.value(), curve.eval(t));   // t in 0..1
draw_box(enabled.color_var().live(height01));     // animated colours: the colour right now
```

Every handle has the same reads: `fov.value()`, `fov.set(…)`, and `fov.active()` for
whether it's in effect right now (on, not greyed out by a header switch or `enabled_if`, and any
bound key held or toggled on). Colours add `live()` and keybinds add `pressed()`. Builders
return `ts::Ref<T>`, which also has chainable options: `tooltip`, `badge`, `visible_if`,
`enabled_if(fn, reason)`, `on_change`, `bind(&my_var)`, `local()`, `hotkey(key, value)`, and the
attachments `color()` / `keybind()`. From any file, look values up by path:
`ts::settings::get<float>("aim.general.fov")` (see the [guide](docs/getting-started.md#from-other-files)).

Other calls: `ts::shell::notify(title, body, ts::shell::Toast::Success)`, `ts::shell::select("Aim")`,
`ts::settings::undo()` / `redo()`, `ts::shell::set_scale(1.25f)`, `ts::theme::set_dark(false)`,
`ts::theme::set_accent(color)`, `ts::overlay::custom(id, name, draw_fn)`,
`ts::config::save/load/export_clipboard/import_clipboard/reset`,
`ts::theme::save/load/export_text/import_text/reset`, `Tab::badge("BETA")`. Long names read fine
with an alias: `namespace tss = ts::shell;`.

Components, overlays and host UI of your own are built like the built-ins (the demo's Toolkit tab
has one of each; see [Components and overlays](docs/getting-started.md#9-components-and-overlays)):

```cpp
// a kind of row: Tessera gives it the label, tooltip, right-click menu, undo, configs and search
struct Stars : ts::component::Component<int> {
    bool draw(ts::component::Ctx& c, int& v) override { /* draw into c.control */ return changed; }
    void clamp(int& v) const override { v = std::clamp(v, 0, 5); }
};
auto rating = g.add<Stars>("rating", "Rating", 3);

// something on screen: Tessera places it, fades it and lists it in Settings > Overlays
struct Compass : ts::overlay::Overlay {
    ImVec2 draw(ts::overlay::Ctx& c) override { /* draw at c.pos */ return size; }
    ts::overlay::Opts defaults() const override { return {.anchor = ts::overlay::Anchor::Top}; }
};
ts::overlay::add<Compass>("compass", "Compass");

// a row drawn by a function: the quick form of a component
g.control<std::string>("video_dir", "Video folder", "", [](ts::component::Ctx& c, std::string& v) {
    ImGui::SetCursorScreenPos(c.control.min);
    if (!ts::ui::button("Browse", {.icon = TS_ICON_FOLDER_OPEN})) return false;
    v = pick_folder();
    return true;
}).menu_item("Detect automatically", TS_ICON_WAND_SPARKLES, detect_folder);

// a popover anchored to a button in your own window
if (ts::ui::icon_button("##subs", TS_ICON_CAPTIONS, {.lit = ts::ui::popover_open("subs")})) ts::ui::toggle_popover("subs");
if (ts::ui::begin_popover("subs", {.side = ts::ui::Side::Above, .align = 0.5f})) {
    if (ts::ui::menu_item("English", {.hint = "en", .checked = track == 1})) track = 1;
    ts::ui::end_popover();
}

// a fixed, clickable overlay in the bottom-right corner, shown by the app
auto& skip = ts::overlay::custom("skip", "Skip intro", draw_skip_button,
    {.draggable = false, .listed = false, .interactive = true, .anchor = ts::overlay::Anchor::BottomRight});
skip.set_visible(in_intro);
```

## Translations

```
# lang/pt.lang
_name = Português
aim = Mira
aim.general.targeting.title = Alvo
aim.general.fov = Campo de visão
aim.general.fov.tooltip = ...
aim.general.bone.options = Cabeça | Pescoço | Peito
ui.search_placeholder = Pesquisar definições
```

Your own text follows the language too. `ts::i18n::tr(key, fallback)` is resolved where you call
it (call it every frame, e.g. for spectator details), and `ts::i18n::text(key, fallback, {args})`
keeps a key with `{0}`-style arguments for things Tessera shows for you, like the profile line:

```cpp
ts::shell::set_user("nova", ts::i18n::text("plan.lifetime", "Lifetime access"));
ts::shell::set_user("nova", ts::i18n::text("plan.expires", "Expires {0}", {ts::i18n::date(expiry)}));   // pt: plan.expires = Expira em {0}
```

`ts::i18n::date()` uses the language's `ui.date_format`. Overlay names and their own text translate
by `settings.overlays.<id>` and `settings.overlays.<id>.<suffix>` (a graph's unit: `.unit`), badges
by `<key>.badge`. Components and overlays of your own name their extra text in `strings()`.

Keys are the ids you already use: tab `aim`, subtab `aim.general`, group title
`aim.general.targeting.title`, setting `aim.general.fov` (plus `.tooltip` and `.options`), buttons
and text `<group>.<slug of the English text>`, and `ui.*` for Tessera's own strings; see
`examples/lang`.
`ts::i18n::export_template("en.lang")` (or `tessera_demo --export-lang en.lang`) writes every
key with its English text. Files in `Options::language_dir` appear in Settings > Interface >
Language; `ts::i18n::load(path)` loads one directly. Missing keys fall back to English, and a
translated `ui.*` string whose `%d` / `%s` placeholders differ from the English one is ignored, so a
bad file can't crash the formatter.

## Config format

I measured the options on a 103-setting menu:

| format                      | 13 changed | 39 changed | 102 changed |
|-----------------------------|-----------:|-----------:|------------:|
| JSON (full)                 |   3135 B   |   3137 B   |   3128 B    |
| JSON (changed only)         |    415 B   |   1212 B   |   3100 B    |
| MessagePack (changed only)  |    342 B   |   1030 B   |   2627 B    |
| MessagePack + deflate       |    209 B   |    435 B   |    795 B    |
| **Tessera binary**          |  **~84 B** |  **~236 B**|  **~574 B** |

MessagePack stays large because it stores every key as a string. Compression doesn't help the
binary format: hashed keys and floats look random, and deflate's framing costs more than it saves.

Layout: `varint version | crc8 | entries`, where each entry is a 24-bit
`(hash21(path) << 3) | type` followed by its payload. Only values that differ from their
defaults are written. Numbers use the shortest exact decimal form (`42.5` takes 2 bytes),
colours are RGBA8, booleans live in the type bits, keybinds pack key, modifiers and mode into
one varint, and lists are stored as text. Unknown keys are skipped, so older
configs load in newer builds. Newer configs are refused with a clear message, and damaged
or truncated pastes are caught by the checksum before anything is applied. Since configs are
shared, loaded values are kept inside what their widget allows (slider ranges, option counts),
and integers and multi-select masks are decoded exactly. `config::rename` never replaces an
existing config.

Keeping configs working across versions of your app: values are matched by path, so adding and
removing settings is always safe. Renaming an id, or changing a setting's type (say a slider
becomes a combo), makes saved values for it fall back to the default; a type change is reported
on stderr. When a setting's meaning changes, give it a new id.

The clipboard text is the same bytes in base85 (Z85 alphabet: no quotes, backslashes or
spaces). An untouched config is 3 characters; 13 changed values come to about 100.

## Benchmarks

`tessera_bench` (bench/bench.cpp) runs the menu headless and reports CPU time per frame and the
size of the draw data, plus search, config save / load, undo and matching:

```sh
cmake --build build --config Release --target tessera_bench
./build/Release/tessera_bench            # --quick for fewer frames, --csv out.csv to compare runs
```

On a Ryzen 5 5600X (Release, Windows), the menu closed with three overlays takes about 0.14 ms
a frame, a page of 32 rows 0.25 ms, a page of 600 rows 0.28 ms (cards and rows out of view aren't
drawn), and search results over 4,600 rows 0.5 ms (4 ms on the frame a letter is typed).

## Other backends

Nothing in `src/` is backend-specific. Call `ts::shell::init()` after creating the ImGui context
(and before the first frame, so fonts are added to the atlas), and `ts::shell::render()` between
`ImGui::NewFrame()` and `ImGui::Render()`. `examples/demo.cpp` is backend independent;
the hosts above are each about 100 lines, and the integration is three calls:
`ts::shell::init()`, `ts::shell::render()`, `ts::shell::shutdown()`.

The demo host also has a headless mode used for these screenshots:
`tessera_demo --shot out.png --tab Visuals --light --click 666,251 --crop 600,200,300,200`
(also `--rclick`, `--drag x,y,x2,y2`, `--move`, `--search`, `--toasts`, `--zoom N`, `--scale 1.25`,
`--lang examples/lang/pt.lang`, `--export-lang out.lang`).
Set `TESSERA_DEBUG_ICONS=1` to draw alignment guides: icon ink boxes and centres in magenta,
text boxes in cyan and the cap-height band in yellow (it should sit centred in its box).

## Alignment

All text goes through `ts::draw::text_in(box, text, opts)`, which centres the font's cap height (measured from
the "H" glyph) in the box rather than the line box, and icons are centred on their ink bounds.
Positions are snapped to *physical* pixels (ImGui's own snapping truncates to logical pixels,
which on a 2x screen moves glyphs by up to a pixel). Rows are laid out by carving a `Box`
(`take_left`, `take_right`, `take_top`) instead of hand-computed offsets.

## Licences

Tessera: MIT. Dear ImGui: MIT. Inter: SIL Open Font License 1.1.
Lucide: ISC. stb_image (third_party/stb, pinned to nothings/stb 1da9ade): public domain / MIT.
