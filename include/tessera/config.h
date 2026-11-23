#pragma once
// ts::config: saving, loading and sharing settings.
#include "core.h"

namespace ts {

// ---------------------------------------------------------------------------------------------
// Configs - a core feature. Compact binary: only values changed from their defaults are stored,
// each under a 21-bit hash of its path. The first byte is the format version.
// Values are matched by path ("aim.general.fov"): renaming an id, or changing a setting's type,
// makes saved values for it fall back to the default (a type change is reported on stderr).
// Settings that are added or removed are fine both ways.
// ---------------------------------------------------------------------------------------------
namespace config {
struct Info { std::string name; int64_t modified = 0; size_t bytes = 0; };

std::vector<uint8_t> encode(bool local = false);                    // local = per-machine values
bool decode(const uint8_t* data, size_t size, std::string* error = nullptr, bool local = false);
std::string to_text(const std::vector<uint8_t>& blob);               // base85, clipboard-safe
bool from_text(std::string_view text, std::vector<uint8_t>& out);

std::string export_text();
bool import_text(std::string_view text, std::string* error = nullptr);
void export_clipboard();
bool import_clipboard();

bool save(std::string_view name);
bool load(std::string_view name);
bool remove(std::string_view name);
bool rename(std::string_view from, std::string_view to);
std::vector<Info> list();
void reset();                         // every shared value back to its default
const std::string& current();         // name of the loaded config ("" if none)
bool dirty();                         // changed since last save/load
} // namespace config

} // namespace ts
