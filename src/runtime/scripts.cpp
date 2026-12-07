// ts::scripts: the opt-in Scripts tab's files, switches and callbacks. Its page is the shell's
// (shell/scripts_page.cpp).
#include "internal.h"

#include <algorithm>
#include <chrono>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ts {
namespace scripts {

// what a script says about itself in the comments at its top: "-- @author nova"
static void read_header(const fs::path& p, Script& s) {
    std::ifstream f(p, std::ios::binary);
    std::string line;
    for (int n = 0; n < 40 && std::getline(f, line); n++) {
        size_t i = line.find_first_not_of(" \t\r");
        if (i == std::string::npos) continue;
        size_t body = std::string::npos;
        for (const char* c : {"--", "//", "#", ";"})
            if (line.compare(i, strlen(c), c) == 0) { body = i + strlen(c); break; }
        if (body == std::string::npos) break;   // the code starts: no more header
        body = line.find_first_not_of(" \t-/#;", body);
        if (body == std::string::npos || line[body] != '@') continue;
        size_t key_end = line.find_first_of(" \t", body);
        if (key_end == std::string::npos) continue;
        std::string key = line.substr(body + 1, key_end - body - 1);
        std::string value = line.substr(line.find_first_not_of(" \t", key_end));
        while (!value.empty() && (value.back() == '\r' || value.back() == ' ' || value.back() == '\t')) value.pop_back();
        if (value.size() > 200) value.resize(200);
        if (key == "name") s.title = value;
        else if (key == "description") s.description = value;
        else if (key == "author") s.author = value;
        else if (key == "version") s.version = value;
    }
}

static fs::path script_path(std::string_view name) {
    const Options& o = ctx().scripts.opt;
    return fs::path(o.dir) / (std::string(name) + o.extension);
}

// a name a file can have, with one level of folders ("aim/auto_pistol"): no other separators,
// no empty or dots-only parts
static bool script_name_ok(std::string_view n) {
    if (n.empty() || n.size() > 96) return false;
    if (n.find_first_of("\\:*?\"<>|") != std::string_view::npos) return false;
    size_t slash = n.find('/');
    if (slash != std::string_view::npos && n.find('/', slash + 1) != std::string_view::npos) return false;
    for (std::string_view part : {n.substr(0, slash), slash == std::string_view::npos ? std::string_view("x") : n.substr(slash + 1)})
        if (part.empty() || part.find_first_not_of('.') == std::string_view::npos) return false;
    return true;
}

static std::vector<std::string>& on_list() { return raw(ctx().scripts.enabled); }

static Script make_script(const fs::path& p) {
    ScriptsState& ss = ctx().scripts;
    Script s;
    s.name = p.stem().string();
    std::error_code rel_ec;
    fs::path rel = fs::relative(p.parent_path(), fs::path(ss.opt.dir), rel_ec);
    if (!rel_ec && !rel.empty() && rel != ".") { s.folder = rel.generic_string(); s.name = s.folder + "/" + s.name; }
    s.path = p.generic_string();
    read_header(p, s);
    std::error_code ec;
    s.bytes = (size_t)fs::file_size(p, ec);
    auto t = fs::last_write_time(p, ec);
    if (!ec) s.modified = unix_seconds(t);
    const auto& on = on_list();
    s.enabled = std::find(on.begin(), on.end(), s.name) != on.end();
    auto e = ss.errors.find(s.name);
    if (e != ss.errors.end()) s.error = e->second;
    return s;
}

void enable(const Options& o) {
    Context& c = ctx();
    ScriptsState& ss = c.scripts;
    ss.opt = o;
    if (!ss.opt.language) {   // highlighting from the extension
        std::string e = o.extension;
        std::transform(e.begin(), e.end(), e.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
        if (e == ".lua" || e == ".luau") ss.opt.language = &ui::CodeLanguage::lua();
        else if (e == ".py") ss.opt.language = &ui::CodeLanguage::python();
        else if (e == ".json") ss.opt.language = &ui::CodeLanguage::json();
        else if (e == ".c" || e == ".cpp" || e == ".h" || e == ".hpp" || e == ".hlsl" || e == ".glsl" || e == ".as" || e == ".js") ss.opt.language = &ui::CodeLanguage::cpp();
        else ss.opt.language = &ui::CodeLanguage::plain();
    }
    if (ss.on) return;   // the tab and setting exist already
    ss.on = true;
    Setting* s = make_setting("scripts.enabled", Kind::List);
    ss.enabled = Var<std::vector<std::string>>(s);
    Tab& t = detail::tab_state(o.tab, o.icon);
    t.builtin_ = true;
    t.bottom_ = true;
    ss.tab = &t;
    // above Configs at the bottom of the sidebar
    auto& tabs = c.tabs;
    auto me = std::find_if(tabs.begin(), tabs.end(), [&](auto& p) { return p.get() == &t; });
    auto cfg = std::find_if(tabs.begin(), tabs.end(), [&](auto& p) { return p.get() == c.configs_tab; });
    if (me != tabs.end() && cfg != tabs.end() && me > cfg) std::rotate(cfg, me, me + 1);
    Group& lib = t.group("Library", 2, false);   // scripts are files: no reset / copy / paste
    detail::add_row(&lib, {}, {}, Kind::Bool, nullptr, page_row(scripts_page_ui));   // reports its own (animated) height
}

bool enabled() { return ctx().scripts.on; }
const Options& options() { return ctx().scripts.opt; }

std::vector<Script> list() {
    std::vector<Script> r;
    if (!enabled()) return r;
    const Options& o = ctx().scripts.opt;
    std::error_code ec;
    for (auto& e : fs::directory_iterator(fs::path(o.dir), ec)) {
        if (e.is_directory(ec)) {   // one level of folders
            for (auto& f : fs::directory_iterator(e.path(), ec))
                if (f.is_regular_file(ec) && f.path().extension().string() == o.extension) r.push_back(make_script(f.path()));
            continue;
        }
        if (!e.is_regular_file()) continue;
        if (e.path().extension().string() != o.extension) continue;
        r.push_back(make_script(e.path()));
    }
    std::sort(r.begin(), r.end(), [](const Script& a, const Script& b) { return lower_utf8(a.name) < lower_utf8(b.name); });
    return r;
}

bool is_enabled(std::string_view name) {
    if (!enabled()) return false;
    const auto& on = on_list();
    return std::find(on.begin(), on.end(), name) != on.end();
}

bool set_enabled(std::string_view name, bool on) {
    if (!enabled()) return false;
    std::error_code ec;
    if (on && !fs::exists(script_path(name), ec)) return false;
    std::vector<std::string> v = on_list();
    auto it = std::find(v.begin(), v.end(), name);
    if (on == (it != v.end())) return true;
    if (on) v.push_back(std::string(name));
    else v.erase(it);
    ctx().scripts.enabled.set(v);   // an edit like any other: undo, configs; scripts_frame() calls back
    return true;
}

std::string read(std::string_view name) {
    std::ifstream f(script_path(name), std::ios::binary);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    return ss.str();
}

bool write(std::string_view name, std::string_view text) {
    if (!enabled() || !script_name_ok(name)) return false;
    std::error_code ec;
    fs::create_directories(script_path(name).parent_path(), ec);
    {
        std::ofstream f(script_path(name), std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(text.data(), (std::streamsize)text.size());
        if (!f) return false;
    }
    ctx().files_epoch++;
    ScriptsState& ss = ctx().scripts;
    auto t = fs::last_write_time(script_path(name), ec);
    if (!ec) ss.watched[std::string(name)] = unix_seconds(t);   // saved here: not a change on disk
    if (is_enabled(name) && ss.opt.on_save) ss.opt.on_save(make_script(script_path(name)));
    return true;
}

bool create(std::string_view name) {
    if (!enabled() || !script_name_ok(name)) return false;
    std::error_code ec;
    if (fs::exists(script_path(name), ec)) return false;
    return write(name, ctx().scripts.opt.new_script);
}

bool remove(std::string_view name) {
    if (!enabled()) return false;
    set_enabled(name, false);
    std::error_code ec;
    bool ok = fs::remove(script_path(name), ec);
    ctx().scripts.errors.erase(std::string(name));
    ctx().scripts.logs.erase(std::string(name));
    ctx().files_epoch++;
    return ok;
}

bool rename(std::string_view from, std::string_view to) {
    if (!enabled() || !script_name_ok(to)) return false;
    std::error_code ec;
    if (fs::exists(script_path(to), ec) || !fs::exists(script_path(from), ec)) return false;
    bool was_on = is_enabled(from);
    if (was_on) set_enabled(from, false);
    fs::create_directories(script_path(to).parent_path(), ec);
    fs::rename(script_path(from), script_path(to), ec);
    if (ec) return false;
    ctx().files_epoch++;
    if (was_on) set_enabled(to, true);
    return true;
}

void set_error(std::string_view name, std::string_view message) {
    ScriptsState& ss = ctx().scripts;
    if (message.empty()) ss.errors.erase(std::string(name));
    else ss.errors[std::string(name)] = std::string(message);
}

void edit(std::string_view name) {
    ScriptsState& ss = ctx().scripts;
    if (!ss.on || !ss.tab) return;
    shell::open(*ss.tab);
    scripts_open_editor(name);
}

void log(std::string_view name, std::string_view text, Level level) {
    std::vector<LogLine>& v = ctx().scripts.logs[std::string(name)];
    v.push_back({(int64_t)std::time(nullptr), level, std::string(text)});
    if (v.size() > 300) v.erase(v.begin(), v.begin() + (ptrdiff_t)(v.size() - 300));
}
std::vector<LogLine> log_lines(std::string_view name) {
    auto& logs = ctx().scripts.logs;
    auto it = logs.find(std::string(name));
    return it == logs.end() ? std::vector<LogLine>() : it->second;
}
void clear_log(std::string_view name) { ctx().scripts.logs.erase(std::string(name)); }

shell::Group& group(std::string_view name) {
    ScriptsState& ss = ctx().scripts;
    IM_ASSERT(ss.on && "call scripts::enable() first");
    Group*& g = ss.groups[std::string(name)];
    if (!g) {
        Group& made = ss.tab->group(std::string(name), -1);
        made.path_prefix_ = "scripts." + slugify(name);
        made.redeclare_ = true;
        made.hidden_ = !is_enabled(name);
        std::error_code ec;
        if (fs::exists(script_path(name), ec)) {   // titled with the name the script gives itself
            Script s = make_script(script_path(name));
            if (!s.title.empty()) made.name_ = made.label_ = s.title;
        }
        g = &made;
    }
    return *g;
}

} // namespace scripts

// Each frame: call back for scripts switched on or off since the last frame (a click, undo, a
// config load), so every way the setting changes runs the same code.
void scripts_frame() {
    Context& c = ctx();
    ScriptsState& ss = c.scripts;
    if (!ss.on) return;
    // the cards of scripts that are on
    for (auto& kv : ss.groups) kv.second->hidden_ = !scripts::is_enabled(kv.first);
    // scripts that are on and changed on disk: saved, as far as the app is concerned
    if (ss.opt.watch && c.time - ss.watch_at > 1.0) {
        ss.watch_at = c.time;
        std::error_code ec;
        for (const std::string& n : raw(ss.enabled)) {
            auto t = fs::last_write_time(scripts::script_path(n), ec);
            if (ec) continue;
            int64_t m = unix_seconds(t);
            auto it = ss.watched.find(n);
            if (it == ss.watched.end()) { ss.watched[n] = m; continue; }
            if (it->second == m) continue;
            it->second = m;
            c.files_epoch++;
            if (ss.opt.on_save) ss.opt.on_save(scripts::make_script(scripts::script_path(n)));
            notify(n, ui_text("ui.script_reloaded"), Toast::Info, 2.f);
        }
    }
    const std::vector<std::string>& now = raw(ss.enabled);
    if (now == ss.applied) return;
    std::vector<std::string> before = ss.applied;
    ss.applied = now;
    c.files_epoch++;   // the Scripts tab's listing shows the switches
    std::error_code ec;
    for (const std::string& n : before)   // watched again from when it's next switched on
        if (std::find(now.begin(), now.end(), n) == now.end()) ss.watched.erase(n);
    for (const std::string& n : before)
        if (std::find(now.begin(), now.end(), n) == now.end() && ss.opt.on_disable) ss.opt.on_disable(scripts::make_script(scripts::script_path(n)));
    for (const std::string& n : now)
        if (std::find(before.begin(), before.end(), n) == before.end() && ss.opt.on_enable && fs::exists(scripts::script_path(n), ec))
            ss.opt.on_enable(scripts::make_script(scripts::script_path(n)));
}

} // namespace ts
