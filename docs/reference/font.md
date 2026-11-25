# ts::font

Header: `include/tessera/font.h` (generated from its comments by `tools/check_api.py --emit`).

ts::font: the fonts Tessera draws with, and Lucide icons by name.

Where the text font comes from (shell::Options::text_font).

```cpp
enum class Face {
    Inter,  // the embedded Inter: the same look on every machine, tabular digits (the default)
    System,  // the OS's own UI font (Segoe UI, SF Pro, Noto Sans...); Inter where none is found
};
// Add a font file whose glyphs fill in what the text font lacks (a script, symbols), tried before the
// system's own fallbacks. face_index picks a face in a .ttc collection. Works before and after
// shell::init(). The file is memory-mapped, not read. false: the file doesn't exist.
bool add_fallback(const char* path, int face_index = 0);
// The fallback font files merged into the text font, in the order they're tried.
std::vector<std::string> fallbacks();
// Use your own fonts instead of the embedded Inter (set Options::load_fonts = false). bold may be
// null: the body font is used for both.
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
