// Lucide icons by name: ts::icon("crosshair") -> the icon's UTF-8 codepoint.
#include "internal.h"

#include <algorithm>
#include <iterator>

namespace ts {

namespace {
struct IconName { const char* name; unsigned int cp; };
const IconName kIcons[] = {
#include "fonts/icon_names.inc"
};

std::string utf8(unsigned int cp) {
    std::string s;
    if (cp < 0x80) s += (char)cp;
    else if (cp < 0x800) { s += (char)(0xC0 | (cp >> 6)); s += (char)(0x80 | (cp & 0x3F)); }
    else { s += (char)(0xE0 | (cp >> 12)); s += (char)(0x80 | ((cp >> 6) & 0x3F)); s += (char)(0x80 | (cp & 0x3F)); }
    return s;
}
} // namespace

std::string font::icon(std::string_view name) {
    auto it = std::lower_bound(std::begin(kIcons), std::end(kIcons), name, [](const IconName& a, std::string_view b) { return std::string_view(a.name) < b; });
    if (it == std::end(kIcons) || std::string_view(it->name) != name) return {};
    return utf8(it->cp);
}

} // namespace ts
