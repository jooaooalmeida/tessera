#pragma once
// ts::theme: the runtime theme and theme files.
#include "config.h"

namespace ts {

// Themes: both palettes (dark and light neutrals), the accent and the mode, in the same compact
// format as configs. Saved under <config_dir>/themes.
namespace theme {
// Light or dark, and the accent colour (users change both in Settings > Theme).
void set_dark(bool dark);
void set_accent(ImVec4 accent);
// The shape of the interface, saved in theme files with the colours: how tightly rows are packed and
// how round corners are (0 = square, 1 = default, 2 = twice as round).
void set_density(style::Density d);
void set_roundness(float r);

// The theme as clipboard-safe text, and back (false: unchanged; error says why).
std::string export_text();
bool import_text(std::string_view text, std::string* error = nullptr);
// Theme files in <config_dir>/themes, by name (no extension). false when the file can't be written or read.
bool save(std::string_view name);
bool load(std::string_view name);
bool remove(std::string_view name);
std::vector<config::Info> list();   // saved themes, newest first
void reset();                       // both palettes, the accent and the mode back to their defaults
} // namespace theme

} // namespace ts
