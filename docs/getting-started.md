# Getting started: adding Tessera to your ImGui project

This guide adds Tessera to an existing Dear ImGui program by dropping one file into your code.
No CMake or package manager is needed.

The finished program is in [`examples/minimal`](../examples/minimal): a stock ImGui
GLFW + OpenGL 3 app with a small Tessera menu. Each step below points at the lines it adds.

## What you need

- **C++20**: GCC 10+, Clang 12+, MSVC 2019 16.8+ (Visual Studio 2022 or newer recommended), or Xcode 14+.
- **Dear ImGui 1.92 or newer**, master or docking branch, compiled into your project the usual way
  (`imgui.cpp`, `imgui_draw.cpp`, `imgui_tables.cpp`, `imgui_widgets.cpp` and your backends).
  Tessera uses ImGui's internal header `imgui_internal.h`, which comes with every copy of ImGui.
- **Any backend**: Tessera only draws through ImGui, so Win32 + DX11, GLFW + OpenGL, SDL, Metal
  and Vulkan all work, and so does an ImGui context that lives inside another program.

Tessera doesn't need any other libraries. Its fonts (Inter and the Lucide icons) are embedded in the header.

## 1. Copy one file

Copy [`single_include/tessera.h`](../single_include/tessera.h) into your source tree, for example
next to your other code or in a `third_party/` folder.

It includes `"imgui.h"` and `"imgui_internal.h"`, so the folder that holds ImGui must be on
your include path, which it already is if your project uses ImGui.

## 2. Compile the implementation once

Make a new file, `tessera.cpp`, and add it to your build like any other source file:

```cpp
// tessera.cpp
#define TESSERA_IMPLEMENTATION
#include "tessera.h"
```

This is the only place `TESSERA_IMPLEMENTATION` is defined. The define must come before any
ImGui header in that file, because Tessera turns on ImGui's vector maths operators. If you get
it wrong you'll see a clear `#error` telling you so.

Keep it in its own file. The header is large (the fonts are inside it), so this way it compiles
once and your own files rebuild as fast as before.

Every other file that uses Tessera just includes the header:

```cpp
#include "tessera.h"
```

## 3. Hook it into your app

Tessera needs three calls. Here they are added to the standard ImGui loop
(see [`main.cpp`](../examples/minimal/main.cpp), where they're marked `// Tessera`):

```cpp
ImGui::CreateContext();
ImGui_ImplGlfw_InitForOpenGL(window, true);       // your backends, as usual
ImGui_ImplOpenGL3_Init(glsl);

ts::Options opt;                                  // (1) once, after the backends,
opt.title = "My App";                             //     before the first frame
ts::init(opt);

// ... build your menu here (step 4) ...

while (running) {
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplGlfw_NewFrame();
    ImGui::NewFrame();

    // ... your app ...

    ts::render();                                 // (2) every frame, between NewFrame and Render

    ImGui::Render();
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

ts::shutdown();                                   // (3) before ImGui::DestroyContext()
ImGui_ImplOpenGL3_Shutdown();
ImGui_ImplGlfw_Shutdown();
ImGui::DestroyContext();
```

`ts::init()` adds Tessera's fonts to ImGui's font atlas and makes them the default, so call it
before the first `NewFrame()`. The menu starts open; **Insert** shows and hides it
(`opt.menu_key` changes that, and users can rebind it in Settings > Interface).

You can keep your own ImGui windows. They draw alongside Tessera as before.

### Overlays

Tessera draws a few widgets on top of your app even while the menu is closed, each with an
on/off switch in Settings > Overlays:

- **Watermark** (name, fps, ping, clock), on by default. Not every app wants one: set
  `opt.watermark = false` and there is no watermark, no setting for it and no row for it.
  `ts::overlay::watermark_ping` / `watermark_segments` then do nothing.
- **Keybind list**, off until the user turns it on. It's only offered once your app has a key
  bind: a toggle's `.keybind()`, a `group.keybind(...)` row, or a value bind (`.hotkey(...)` in
  code, or one a user adds from a control's right-click menu). Binds that turn up later, even
  while the app runs, bring it in then, with its saved state and position.
  `opt.keybind_list = ts::KeybindListMode::Always` offers it from the start,
  `ts::KeybindListMode::Never` never does.
- Your own: `ts::overlay::graph`, `ts::overlay::spectators` and `ts::overlay::custom` each add a
  switch of their own.

Settings > Overlays only appears while at least one overlay exists, so an app with
`opt.watermark = false`, no binds and no overlays of its own doesn't show it at all.

## 4. Build your menu

Menus are built from tabs, optional subtabs, and groups (the cards). Each setting returns a
handle you keep:

```cpp
auto& scene = ts::tab("Scene", TS_ICON_SHAPES);          // a sidebar tab with a Lucide icon
auto& look  = scene.group("Circle");                     // a card (use .subtab("Name") for subtabs)

auto show   = look.toggle("show", "Show circle", true).color(ImVec4(0.06f, 0.73f, 0.51f, 1.f));
auto radius = look.slider("radius", "Radius", 10.f, 300.f, 120.f, "%.0f px");
auto sides  = look.slider("sides", "Sides", 3, 64, 48);   // int slider
auto shape  = look.segmented("fill", "Style", {"Outline", "Filled"}, 1);

auto spin = scene.group("Motion").toggle("spin", "Spin", true)
                .keybind(ImGuiKey_S, ts::BindMode::Toggle)
                .tooltip("Turns with S as well.");
look.button("Say hello", [] { ts::notify("Hello", "Buttons run any code."); });
```

The first argument is an **id**. Ids are how settings are saved in configs and found by
translations, so pick them once and keep them. The full path is `tab.subtab.id`, for example
`scene.radius`.

Available widgets: `toggle`, `checkbox`, `slider` (float or int), `range`, `combo`, `multi`,
`select`, `segmented`, `color`, `keybind`, `input`, `list`, `curve`, `button`, `text`,
`separator`, `preview`, `custom` (raw ImGui inside a card), plus `header_toggle` for a switch in
a card's header. Icons are `TS_ICON_*` constants (every [Lucide](https://lucide.dev/icons) icon,
named in upper case with underscores).

## 5. Use the values

Every handle works the same way, whatever created it:

```cpp
if (show.active()) draw_circle(radius.value(), sides.value(), shape.value() == 1);
if (spin.active()) angle += speed * dt;
ImVec4 c = show.color_var().live();          // the colour right now (users can animate colours)
```

- `handle.value()` reads the value. Change it with `handle.set(v)`.
- `handle.active()` says whether the setting is in effect right now: what the menu shows as on
  and usable. A row greyed out by its group's header switch or by `enabled_if`, or hidden by
  `visible_if`, is not active. A toggle or checkbox must also be on, and if it has a key bound
  (`.keybind()`), the key condition must hold: held, toggled on, or always. Use `active()` to
  decide whether a feature runs, and `value()` for the value itself.
- `colour.live()` gives a colour as it should be drawn now; users can animate colours.
- `keybind.pressed()` says whether a keybind's key went down this frame.
- `curve.eval(t)` gives a curve's value at `t` (0 to 1).

Handles are cheap to copy and stay valid until `ts::shutdown()`.

### From other files

The menu is usually built in one file and its values used in others, where `show` and `spin`
don't exist. There are two ways to reach them.

**Share the handles.** Put them in a struct that every file can see, and fill it while building
the menu. The compiler checks every name and type, so this is the safest option:

```cpp
// settings.h
#pragma once
#include "tessera.h"

struct Settings {
    ts::Var<bool>   show, spin;
    ts::Var<ImVec4> show_color;
    ts::Var<float>  radius;
    ts::Var<int>    sides, shape;
};
extern Settings settings;
void build_menu();   // once, after ts::init()
```

```cpp
// menu.cpp
#include "settings.h"
Settings settings;

void build_menu() {
    auto& scene = ts::tab("Scene", TS_ICON_SHAPES);
    auto& look  = scene.group("Circle");
    auto show = look.toggle("show", "Show circle", true).color();
    settings.show       = show;
    settings.show_color = show.color_var();
    settings.radius     = look.slider("radius", "Radius", 10.f, 300.f, 120.f, "%.0f px");
    settings.sides      = look.slider("sides", "Sides", 3, 64, 48);
    settings.shape      = look.segmented("fill", "Style", {"Outline", "Filled"}, 1);
    settings.spin       = scene.group("Motion").toggle("spin", "Spin", true).keybind(ImGuiKey_S, ts::BindMode::Toggle);
}
```

```cpp
// game.cpp
#include "settings.h"

if (settings.show.active()) draw_circle(settings.radius.value(), settings.sides.value(), settings.shape.value() == 1);
if (settings.spin.active()) angle += speed * dt;
ImVec4 c = settings.show_color.live();
```

**Look them up by path.** No shared header needed: `ts::get<T>(path)` finds a setting by its
path, `tab.subtab.id`. The parts are the tab and subtab names in lower case, with spaces turned
into underscores, then the id. Group names aren't part of it, and a tab without subtabs has no
subtab part:

| setting | path |
|---|---|
| `radius` in tab "Scene" (no subtabs) | `scene.radius` |
| `fov` in tab "Aimbot", subtab "Field of View" | `aimbot.field_of_view.fov` |
| the colour attached to a toggle with `.color()` | `scene.show.color` |
| the key attached to a toggle with `.keybind()` | `scene.spin.key` |

`T` must match the widget: `bool` for toggles and checkboxes, `float` or `int` for sliders (as
created), `int` for combos, selects and segmented, `uint64_t` for multi, `ImVec2` for range,
`ImVec4` for colours, `ts::Keybind` for keybinds, `std::string` for inputs,
`std::vector<std::string>` for lists and `ts::Curve` for curves. A wrong path or type gives an
invalid handle: check `valid()`, because reading an invalid one asserts.

Each `get()` searches by name, so look values up once, after the menu is built, and keep the
handles:

```cpp
// game.cpp
#include "tessera.h"

static ts::Var<float> radius;
static ts::Var<bool>  spin;

void game_init() {                                  // after the menu is built
    radius = ts::get<float>("scene.radius");
    spin   = ts::get<bool>("scene.spin");
    IM_ASSERT(radius.valid() && spin.valid());
}

void game_frame(float dt) {
    if (spin.active()) angle += speed * dt;
    draw_circle(radius.value());
}
```

The menu shows labels, not paths. To see the paths, write a translation template with
`ts::export_language_template("paths.lang")`. Among the group titles and tooltips, each setting
appears as `path = English label`. Attached `.color` and `.key` aren't listed.

### Binding, reacting and setting

If you already have variables, `bind()` makes the menu read and write yours, and their current
values become the defaults:

```cpp
float g_zoom = 1.f;   // your existing variable
look.slider("zoom", "Zoom", 0.5f, 2.f, 1.f, "%.2fx").bind(&g_zoom);
```

To react to a change, use `.on_change([](float v) { ... })`. To change a value from code and
notify everything that listens to it, use `radius.set(200.f)`.

## 6. Input

Tessera handles its own keys: the menu key, key binds, Ctrl+Z / Ctrl+Shift+Z for undo and redo,
Ctrl+F for search and Ctrl+S to save the loaded config (Cmd on macOS). Your app should still
check ImGui's usual flags so clicks and typing meant for the menu don't also reach your game:

```cpp
ImGuiIO& io = ImGui::GetIO();
if (!io.WantCaptureMouse)    handle_game_mouse();
if (!io.WantCaptureKeyboard) handle_game_keys();
```

`ts::is_open()` tells you whether the menu is showing, for example to free the cursor in a game.

`ts::wants_mouse()` and `ts::wants_keyboard()` are the Tessera-aware versions of those flags:
they also count toasts, open popovers, overlay drags, interactive overlays and key capture.
Apps that render only when something changes (tools, players, editors) can ask
`ts::needs_frame()` after `ts::render()`: it stays true while an animation, toast, tooltip delay or
popover fade is running. Tessera clamps its own animation step to 1/30 s, so the first frame after
an idle stretch still animates instead of jumping to the end.

## 7. Files it writes

| what | where | when |
|---|---|---|
| configs users save | `configs/*.tcfg` | Settings > Configs |
| per-machine settings: theme, scale, menu key, positions, the last config | `configs/.interface` | automatically, shortly after a change |
| saved themes | `configs/themes/*.ttheme` | Settings > Theme |

Paths are relative to the working directory. Set `opt.config_dir` to put them elsewhere, for
example in the user's app-data folder. Translations are read from `opt.language_dir` (`lang/` by
default); see the README's Translations section.

On start, Tessera loads the config used last time, so users pick up where they left off. That
replaces any values your code set before the first frame. Set `opt.load_last_config = false` to
start from the defaults instead; users can also turn it off in Settings > Configs.

Tessera doesn't use ImGui's `imgui.ini`: its windows aren't saved there, and the menu's size and
position live in `configs/.interface`. ImGui still writes the file by default. Unless your own
ImGui windows need it, turn it off after creating the context:

```cpp
ImGui::GetIO().IniFilename = nullptr;
```

## 8. Compile

No build system needed: add `tessera.cpp` to the files you already compile. To build the
example by hand, from the repository root:

**macOS** (GLFW from Homebrew: `brew install glfw`)

```sh
I=third_party/imgui
clang++ -std=c++20 -O2 -DGL_SILENCE_DEPRECATION \
  -I single_include -I $I -I $I/backends -I /opt/homebrew/include \
  examples/minimal/main.cpp examples/minimal/tessera.cpp \
  $I/imgui.cpp $I/imgui_draw.cpp $I/imgui_tables.cpp $I/imgui_widgets.cpp \
  $I/backends/imgui_impl_glfw.cpp $I/backends/imgui_impl_opengl3.cpp \
  -L /opt/homebrew/lib -lglfw -framework Cocoa -framework IOKit -framework OpenGL \
  -o minimal
./minimal
```

**Linux** (`sudo apt install libglfw3-dev`)

```sh
I=third_party/imgui
g++ -std=c++20 -O2 -I single_include -I $I -I $I/backends \
  examples/minimal/main.cpp examples/minimal/tessera.cpp \
  $I/imgui.cpp $I/imgui_draw.cpp $I/imgui_tables.cpp $I/imgui_widgets.cpp \
  $I/backends/imgui_impl_glfw.cpp $I/backends/imgui_impl_opengl3.cpp \
  -lglfw -lGL -ldl -lpthread -o minimal
./minimal
```

**Windows** (Developer Command Prompt, with GLFW's headers and `glfw3.lib` in a `glfw` folder)

```bat
set I=third_party\imgui
cl /std:c++20 /O2 /EHsc /utf-8 /I single_include /I %I% /I %I%\backends /I glfw\include ^
  examples\minimal\main.cpp examples\minimal\tessera.cpp ^
  %I%\imgui.cpp %I%\imgui_draw.cpp %I%\imgui_tables.cpp %I%\imgui_widgets.cpp ^
  %I%\backends\imgui_impl_glfw.cpp %I%\backends\imgui_impl_opengl3.cpp ^
  /link glfw\lib-vc2022\glfw3.lib opengl32.lib gdi32.lib shell32.lib user32.lib /out:minimal.exe
```

In **Visual Studio**, add `tessera.h` and `tessera.cpp` to the project and set
*C/C++ > Language > C++ Language Standard* to C++20.

## 9. Custom controls and overlays

The built-in items cover most settings. When you need your own control, or Tessera-looking UI
outside the menu (your app's windows, a HUD, a player's control bar), use the **UI toolkit**: the
same helpers the menu draws with, documented as stable API. Lengths are design pixels at 100%
scale, colours come from the theme and animations follow the user's *Animation speed* and
*Reduce motion*, so your controls follow every setting the menu does. The demo's **Toolkit** tab
is built only from these calls.

### The pieces

| Namespace | What it gives you |
|---|---|
| `ts::style` | `colors()` (the live theme: `surface`, `raised`, `text`, `muted`, `accent`, `on_accent`, `danger`...), `accent(t)` (animated accents), `col(c)` (an `ImU32` with fades applied), `dp(px)`, `text_size()`, `font()`, `rounding()`, `metrics()` |
| `ts::motion` | `anim(key, target, speed)` (eased values), `ease_out`, `distance(px)` (0 with Reduce motion), `reduced()`, `dt()` |
| `ts::Box` | a rectangle you carve: `take_left/right/top/bottom(size, gap)`, `inset`, `left/right(w, h)` (vertically centred) |
| `ts::draw` | `text_in(box, text, {...})` (centred on the cap height), `icon_in`, `card`, `shadow`, `field`, `badge`, `gradient_rect`, `checker`, `check_mark`, `arc` |
| `ts::ui` | controls on plain values (`toggle`, `checkbox`, `slider`, `range`, `segmented`, `combo`, `multi`, `input`, `color`, `keybind`, `button`, `icon_button`, `badge`), `tooltip`, popovers, context menus and menu rows |

Options are structs with designated initialisers (C++20): `ts::ui::button("Save", {.icon = TS_ICON_SAVE, .primary = true})`.
List the fields you set in the order the header declares them.

### Controls in your own windows

`ts::ui` controls work in any ImGui window, before or after `ts::render()`. Labels follow ImGui's
convention: `"Loop##loop"` shows "Loop"; a label draws a full menu row (label on the left, control
on the right, as wide as the window), `"##loop"` draws just the control:

```cpp
ImGui::Begin("Player");
ts::ui::toggle("Loop", &loop);
ts::ui::slider("Volume", &volume, 0.f, 100.f, "%.0f%%");
ts::ui::combo("Quality", &quality, {"Auto", "1080p", "720p"});
ts::ui::tooltip("Picks the stream for your connection");   // applies to the whole row above
if (ts::ui::button("Apply", {.primary = true})) apply();
ImGui::End();
```

### Popovers and menus

Popovers are the menu's own animated popups, anchored to the control that opened them. They pick
the side you ask for, flip when there is no room, align along the anchor and remember the anchor
from the moment they opened. Open and draw a popover in the same window:

```cpp
if (ts::ui::icon_button("##subs", TS_ICON_CAPTIONS, {.lit = ts::ui::popover_open("subs")}))
    ts::ui::toggle_popover("subs");
if (ts::ui::begin_popover("subs", {.width = 260, .side = ts::ui::Side::Above, .align = 0.5f})) {
    ts::ui::menu_header("Subtitles", "3 tracks");
    if (ts::ui::menu_item("Off", {.checked = track == 0})) track = 0;   // a click closes the popover
    if (ts::ui::menu_item("English", {.hint = "en", .checked = track == 1})) track = 1;
    ts::ui::end_popover();
}

// right-click menus open at the mouse
if (ImGui::IsItemClicked(ImGuiMouseButton_Right)) ts::ui::open_context_menu("file");
if (ts::ui::begin_context_menu("file")) {
    ts::ui::menu_item("Delete", {.icon = TS_ICON_TRASH, .danger = true});
    ts::ui::end_context_menu();
}
```

### Custom controls in a group

`Group::control<T>` adds a row whose control you draw. Tessera carves the row, draws the label
(search highlight, modified dot, tooltip icon, badge), shows the tooltip, greys the row for
`enabled_if` or the header switch, and gives it the right-click menu (reset, copy, paste, and
value binds for `bool`, `int` and `float`). Return `true` when you changed the value: the change
goes into undo, `on_change` and the config, like any built-in item.

```cpp
auto folder = g.control<std::string>("video_dir", "Video folder", "", [](ts::ControlCtx& c, std::string& v) {
    ts::Box b = c.control;                                    // the control column; c.row, c.label too
    ImGui::SetCursorScreenPos(b.take_right(ts::style::dp(84), ts::style::dp(8)).min);
    bool changed = false;
    if (ts::ui::button("Browse", {.icon = TS_ICON_FOLDER_OPEN, .size = {84, 32}})) changed = pick_folder(v);
    ts::draw::text_in(b, v.empty() ? "Not set" : v.c_str(), {.color = ts::style::colors().muted});
    return changed;
})
    .tooltip("Where the player looks for the next episode")
    .menu_item("Detect automatically", TS_ICON_WAND_SPARKLES, [] { detect_folder(); });
```

`T` is any type Tessera stores (`bool`, `int`, `float`, `ImVec4`, `ImVec2`, `ts::Keybind`,
`uint64_t`, `std::string`, `std::vector<std::string>`, `ts::Curve`); write `control<std::string>`
for text. `ts::ControlOpts` sets the row height (design px, 32 by default), the control column's
width, or `full_width` for no label column. `Group::custom_row(fn, opts)` gives display-only
content the same row box. `.menu_item(label, icon, fn)` works on every setting, built-in or not.

### Overlays as host UI

Overlays are draggable by default and listed in Settings > Overlays. For your app's own on-screen
UI, `ts::OverlayOpts` changes that:

```cpp
auto& bar = ts::overlay::custom("player_bar", "Player bar", [](ImDrawList* dl, ImVec2 pos, float) {
    ts::Box box = ts::Box::at(pos, ImVec2(ts::style::dp(300), ts::style::dp(48)));
    ts::draw::card(box, 1.f, -1.f, dl);
    ImGui::SetCursorScreenPos(box.inset(ts::style::dp(8), ts::style::dp(8)).min);
    if (ts::ui::icon_button("##play", playing ? TS_ICON_PAUSE : TS_ICON_PLAY, {.flat = true})) playing = !playing;
    // ... a seek slider, a subtitles popover ...
    return box.size();
}, {.draggable = false, .listed = false, .interactive = true, .anchor = ts::Anchor::Bottom, .offset = {0, 28}});
bar.set_visible(controls_shown);   // the app decides
```

| Option | Default | Meaning |
|---|---|---|
| `draggable` | `true` | the user moves it while the menu is open (saved per machine). `false`: it stays at its anchor |
| `listed` | `true` | a toggle in Settings > Overlays, saved in configs. `false`: the app shows and hides it with `set_visible()`; nothing is saved or undoable |
| `interactive` | `false` | drawn in its own borderless window, so `ts::ui` controls, popovers and ImGui widgets work in it and it takes the clicks over it. `false`: click-through |
| `anchor`, `offset` | `None`, `{16, 16}` | a screen edge, corner or the centre, and the distance in from it (design px); resolution-independent |
| `visible` | `true` | shown at start (for listed overlays, the default of their toggle) |

Overlays made with options fade through the style alpha: draw with `ts::draw` or `ts::style::col`
and your drawing fades with the overlay (the function gets `alpha = 1`). While the menu is open, a
draggable interactive overlay is a drag target and its controls rest; a fixed one stays usable.
`draggable`, `interactive`, `anchor` and `offset` can change at any time through `overlay.opts`,
also on the built-in overlays (`ts::overlay::graph(...).opts.anchor = ts::Anchor::Bottom`).

## Optional extras

### Sharper text with FreeType

Without it, ImGui's built-in rasteriser is used, which is fine.
FreeType gives crisper small text. Compile ImGui's `misc/freetype/imgui_freetype.cpp`, add
`#define IMGUI_ENABLE_FREETYPE` to your `imconfig.h` (or define it for every file), and link
FreeType (`brew install freetype`, `apt install libfreetype-dev`, or vcpkg on Windows). Tessera
picks it up on its own.

### JSON layouts and JSON translation files

These are off by default in the single header. Put
[`nlohmann/json.hpp`](https://github.com/nlohmann/json) on your include path and define
`TESSERA_JSON` in `tessera.cpp`:

```cpp
#define TESSERA_JSON
#define TESSERA_IMPLEMENTATION
#include "tessera.h"
```

The `key = text` translation format always works without it.

### Building into a single file

Some projects need to ship as a single file, for example a DLL loaded into another process
or a portable EXE. Tessera adds no DLLs of its own: the single header compiles into your
module, and ImGui, the JSON support and the fonts end up inside it too. Two things can still
pull in DLLs on Windows:

| dependency | to keep it inside your file |
|---|---|
| FreeType (optional) | leave it out (ImGui's built-in rasteriser is used), or link it statically |
| Visual C++ runtime (`vcruntime140.dll`, `msvcp140.dll`, the UCRT) | build with the static runtime, `/MT` |

The runtime DLLs are installed on most machines, so static FreeType alone (vcpkg's
`x64-windows-static-md` triplet, see the README) is often enough. For a file that depends only
on Windows itself, build everything with `/MT` and FreeType from the `x64-windows-static`
triplet:

```powershell
vcpkg install freetype:x64-windows-static
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
      -DVCPKG_TARGET_TRIPLET=x64-windows-static `
      "-DCMAKE_MSVC_RUNTIME_LIBRARY=MultiThreaded`$<`$<CONFIG:Debug>:Debug>"
cmake --build build --config Release
```

`CMAKE_MSVC_RUNTIME_LIBRARY` applies to every target in the build, including ImGui and GLFW.
ImGui, Tessera, FreeType and your own code must all use the same runtime, or the link fails
with `LNK2038: mismatch detected for 'RuntimeLibrary'`.

Without CMake, compile every file with `/MT` (in Visual Studio: *C/C++ > Code Generation >
Runtime Library > Multi-threaded*). To use FreeType, also link the libraries in
`%VCPKG_ROOT%\installed\x64-windows-static\lib`: `freetype.lib` and the libraries it depends on,
`libpng16.lib`, `libzs.lib`, `bz2.lib`, `brotlidec.lib` and `brotlicommon.lib`.

To check the result, list what it imports from a Developer PowerShell:

```powershell
dumpbin /dependents build\Release\tessera_demo_dx11.exe
```

Only system DLLs such as `KERNEL32.dll`, `USER32.dll` and `d3d11.dll` should be listed.

**Inside a DLL, set the file paths.** Tessera's files (section 7) and ImGui's `imgui.ini` go to
the working directory, which in a DLL is the host program's folder. Turn off `imgui.ini` and
point Tessera somewhere of your own before `ts::init()`:

```cpp
ImGui::GetIO().IniFilename = nullptr;

ts::Options opt;
opt.config_dir   = base + "\\configs";
opt.language_dir = base + "\\lang";
ts::init(opt);
```

Here `base` is a folder you choose, for example under `%APPDATA%`.

### Your own fonts

By default Tessera uses Inter with the Lucide icons merged in. To use your
own text font, set `opt.load_fonts = false` and pass yours with `ts::set_fonts(body, bold)` after
loading them. The icons need Lucide merged into those fonts, so keeping the built-in fonts is
the simple option.

## Updating

Replace `tessera.h` with the new one. Saved configs keep working across versions: settings are
matched by id, so adding or removing settings is safe. Give a setting a new id if you change its
type.

## Troubleshooting

| symptom | fix |
|---|---|
| `undefined reference to ts::init` (or other `ts::` functions) | `tessera.cpp` isn't being compiled, or it's missing `#define TESSERA_IMPLEMENTATION` |
| `multiple definition of ts::...` | `TESSERA_IMPLEMENTATION` is defined in more than one file. Keep it only in `tessera.cpp` |
| `#error "Define TESSERA_IMPLEMENTATION before including any ImGui header..."` | In `tessera.cpp`, move the define and include above every other include |
| `'imgui.h' file not found` | Add ImGui's folder to the include path (`-I path/to/imgui`) |
| errors mentioning `ImFontBaked`, `ImTextureRef` or `PushFont` arguments | Your ImGui is older than 1.92. Update it |
| `undefined reference to std::filesystem` on old GCC | GCC 8: add `-lstdc++fs`, or use GCC 9+ |
| the menu doesn't appear | Check that `ts::render()` runs between `NewFrame()` and `Render()`, and press Insert |
| blurry text on a high-DPI screen | Make sure your backend sets `io.DisplayFramebufferScale` (all of ImGui's do), and consider FreeType |
| the game reacts to clicks on the menu | Check `io.WantCaptureMouse` / `io.WantCaptureKeyboard` before handling input |
