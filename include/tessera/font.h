#pragma once
// ts::font: the fonts Tessera draws with, and Lucide icons by name.
#include "style.h"

namespace ts {
namespace font {
// Use your own fonts instead of the embedded Inter (set Options::load_fonts = false). bold may be
// null: the body font is used for both.
void set(ImFont* body, ImFont* bold);
// The body or bold font.
ImFont* get(style::Weight w = style::Weight::Regular);
// The UTF-8 codepoint of a Lucide icon by name ("crosshair"); empty if unknown.
std::string icon(std::string_view name);
} // namespace font
} // namespace ts
