# ts::font

Header: `include/tessera/font.h` (generated from its comments by `tools/check_api.py --emit`).

ts::font: the fonts Tessera draws with, and Lucide icons by name.

Use your own fonts instead of the embedded Inter (set Options::load_fonts = false). bold may be null: the body font is used for both.

```cpp
void set(ImFont* body, ImFont* bold);
// The body or bold font.
ImFont* get(style::Weight w = style::Weight::Regular);
// The monospace font code is drawn in (ui::code_editor): ImGui's embedded vector font unless you
// set your own (with load_fonts = false, call set_mono or code falls back to the body font).
void set_mono(ImFont* mono);
ImFont* mono();
// The UTF-8 codepoint of a Lucide icon by name ("crosshair"); empty if unknown.
std::string icon(std::string_view name);
```
