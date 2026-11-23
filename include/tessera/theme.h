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

std::string export_text();
bool import_text(std::string_view text, std::string* error = nullptr);
bool save(std::string_view name);
bool load(std::string_view name);
bool remove(std::string_view name);
std::vector<config::Info> list();
void reset();
} // namespace theme

} // namespace ts
