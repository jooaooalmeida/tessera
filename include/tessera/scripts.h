#pragma once
// ts::scripts: an opt-in Scripts tab - script files in a folder (and its subfolders), switched on
// and off, edited in a code editor over the menu, with a log each and settings they declare.
// Tessera manages the files, the switches, the log and the settings; running them is yours.
// A script describes itself in comments at its top (any of --, //, # or ;):
//   -- @name Auto pistol
//   -- @description Fires as fast as the game allows.
//   -- @author nova
//   -- @version 1.2
//   ts::scripts::enable({.extension = ".lua",
//                        .on_enable = [](const ts::scripts::Script& s) { vm.run(s.path); },
//                        .on_disable = [](const ts::scripts::Script& s) { vm.stop(s.name); }});
#include "shell.h"

namespace ts {
namespace scripts {

// A script file in the scripts folder.
struct Script {
    std::string name;        // the path in the folder without the extension ("aim/auto_pistol"): its id
    std::string path;        // the file, relative to the working directory like Options::dir
    bool enabled = false;    // switched on in the Scripts tab
    int64_t modified = 0;    // last write, seconds since the epoch
    size_t bytes = 0;        // file size
    std::string error;       // the last error you reported (set_error), shown under it; "" when fine
    // from the comments at its top (see above); "" when it doesn't say
    std::string title, description, author, version;
    std::string folder;      // the subfolder it's in ("" : the folder itself)
};

// A line in a script's log (log()): shown in its editor, under the code.
enum class Level : uint8_t { Info, Warning, Error };
struct LogLine {
    int64_t time = 0;        // seconds since the epoch
    Level level = Level::Info;
    std::string text;
};

// How the Scripts tab works (enable()).
struct Options {
    std::string dir = "scripts";              // the folder, made when the first script is saved
    std::string extension = ".lua";           // files with it are scripts; new ones get it
    const ui::CodeLanguage* language = nullptr;   // highlighting; nullptr: picked from the extension
    std::string tab = "Scripts";              // the tab's name (translatable like any tab)
    const char* icon = TS_ICON_FILE_CODE;     // the tab's icon
    std::string new_script;                   // the text a new script starts with
    // Called when a script is switched on (also when a config switches it on, and at start for the
    // ones that were on), switched off, and saved from the editor while on (so you can reload it).
    std::function<void(const Script&)> on_enable = nullptr;
    std::function<void(const Script&)> on_disable = nullptr;
    std::function<void(const Script&)> on_save = nullptr;
    // A script that's on and changes on disk (edited in another editor) counts as saved: on_save
    // runs, so it reloads. Checked about once a second.
    bool watch = true;
};

// Add the Scripts tab (at the bottom of the sidebar, above Configs) after shell::init(). Which
// scripts are on is a setting, saved with configs. Calling it again replaces the options.
void enable(const Options& options = {});
bool enabled();                          // enable() was called (since the last shell::init)
// The options enable() was given, with language filled in from the extension when it was nullptr.
const Options& options();
// The scripts in the folder, by name.
std::vector<Script> list();
// Switch a script on or off (fires on_enable / on_disable, counts as an edit: undo, configs).
// false: there's no such script.
bool set_enabled(std::string_view name, bool on);
bool is_enabled(std::string_view name);
// A script's text ("" if missing) and saving it (made when missing; fires on_save when it's on).
std::string read(std::string_view name);
bool write(std::string_view name, std::string_view text);
bool create(std::string_view name);      // a new script from Options::new_script; false if it exists
bool remove(std::string_view name);      // delete the file (switching it off first)
bool rename(std::string_view from, std::string_view to);
// Show an error under a script in the tab (a failed run, a syntax error); "" clears it.
void set_error(std::string_view name, std::string_view message);
// Open the Scripts tab with the script in the editor.
void edit(std::string_view name);

// A script's log: what it printed, warnings, errors. The newest 300 lines are kept per script.
void log(std::string_view name, std::string_view text, Level level = Level::Info);
std::vector<LogLine> log_lines(std::string_view name);
void clear_log(std::string_view name);

// A card of settings for a script, under the list in the Scripts tab while the script is on. Its
// values are saved with configs under the script's name. Declaring a row with an id the card has
// already returns that row with the new options (a script reloading declares them again) and
// keeps the value.
//   on_enable: [](const Script& s) { auto& g = ts::scripts::group(s.name); g.slider("delay", "Delay", 0, 500, 50); }
shell::Group& group(std::string_view name);

} // namespace scripts
} // namespace ts
