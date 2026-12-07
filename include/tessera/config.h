#pragma once
// ts::config: saving, loading and sharing settings.
#include "core.h"
#include "image.h"

namespace ts {

// ---------------------------------------------------------------------------------------------
// Configs - a core feature. Compact binary: only values changed from their defaults are stored,
// each under a 21-bit hash of its path. The first byte is the format version.
// Values are matched by path ("aim.general.fov"): renaming an id, or changing a setting's type,
// makes saved values for it fall back to the default (a type change is reported on stderr).
// Settings that are added or removed are fine both ways.
// ---------------------------------------------------------------------------------------------
namespace config {
// A saved file: its name (no extension), when it was written (seconds since the epoch) and its size,
// the id of whoever made it (see set_author) and whether it's a favourite on this machine.
struct Info {
    std::string name;
    int64_t modified = 0;
    size_t bytes = 0;
    std::string author;      // "" when it has none
    bool favourite = false;
};

// Every setting as a blob (local = the per-machine values instead), and back: values missing from
// the blob go back to their defaults. false: nothing changed; error says why.
std::vector<uint8_t> encode(bool local = false);
bool decode(const uint8_t* data, size_t size, std::string* error = nullptr, bool local = false);
// A blob as clipboard-safe text (base85), and back (false: not Tessera's text).
std::string to_text(const std::vector<uint8_t>& blob);
bool from_text(std::string_view text, std::vector<uint8_t>& out);

// The shared settings as text (encode + to_text), and back; the clipboard versions notify the user.
std::string export_text();
bool import_text(std::string_view text, std::string* error = nullptr);
void export_clipboard();
bool import_clipboard();

// Config files in Options::config_dir, by name (no extension). load() and save() make it the
// current config; false when the file can't be read or written.
bool save(std::string_view name);
bool load(std::string_view name);
bool remove(std::string_view name);
bool rename(std::string_view from, std::string_view to);
std::vector<Info> list();             // saved configs, newest first
void reset();                         // every shared value back to its default
const std::string& current();         // name of the loaded config ("" if none)
bool dirty();                         // changed since last save/load

// Who made a config. A config stores only its author's id - your backend's user id - so nothing
// personal is written into files people share; the name and picture come from your resolver
// whenever the list is drawn, and stay current.
struct Author {
    std::string name;        // shown under the config's name
    std::string detail;      // a short tag after it ("Verified", "Staff"); optional
    image::Image avatar;     // e.g. image::from_url(...); optional (initials otherwise)
};
// The id stamped into configs made from now on: the signed-in user's ("" : none). Saving over a
// config keeps the id it has; a new one (Create, or saving under a new name) gets this one.
void set_author(std::string id);
const std::string& author();
// Looks an id up: fill `out` and return true, or return false while you don't know yet (a request
// in flight); it's asked again a few seconds later. Main thread only. Without one, rows show no author.
void set_author_resolver(std::function<bool(const std::string& id, Author& out)> resolver);
const Author* find_author(std::string_view id);   // what the resolver said (nullptr: not known yet)
void refresh_authors();               // forget the answers, so the resolver is asked again

// Favourites sit at the top of the Configs list (per machine).
bool favourite(std::string_view name);
void set_favourite(std::string_view name, bool on);

// Backups: saving over a config first keeps the old file (at most one every five minutes, the ten
// newest). A deleted config takes its backups with it.
std::vector<Info> backups(std::string_view name);         // newest first; modified: when it was kept
bool restore_backup(std::string_view name, int64_t when); // loads it as unsaved changes: Save keeps it

// Changes to the loaded config save themselves a moment after they're made (users turn it on in
// the Configs tab; off by default).
void set_autosave(bool on);
bool autosave();
} // namespace config

} // namespace ts
