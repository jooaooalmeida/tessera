// ts::scripts: the opt-in Scripts tab's files, switches and callbacks. Its page is the shell's
// (shell/scripts_page.cpp).
#include "internal.h"

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace ts {
namespace scripts {

static fs::path script_path(std::string_view name) {
    const Options& o = ctx().scripts.opt;
    return fs::path(o.dir) / (std::string(name) + o.extension);
}

// a name a file can have: no separators, not empty, not dots only
static bool script_name_ok(std::string_view n) {
    if (n.empty() || n.size() > 96) return false;
    if (n.find_first_of("/\\:*?\"<>|") != std::string_view::npos) return false;
    return n.find_first_not_of('.') != std::string_view::npos;
}

static std::vector<std::string>& on_list() { return raw(ctx().scripts.enabled); }

static Script make_script(const fs::path& p) {
    ScriptsState& ss = ctx().scripts;
    Script s;
    s.name = p.stem().string();
    s.path = p.generic_string();
    std::error_code ec;
    s.bytes = (size_t)fs::file_size(p, ec);
    auto t = fs::last_write_time(p, ec);
    if (!ec) s.modified = std::chrono::duration_cast<std::chrono::seconds>(t.time_since_epoch()).count();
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
    fs::create_directories(fs::path(ctx().scripts.opt.dir), ec);
    {
        std::ofstream f(script_path(name), std::ios::binary | std::ios::trunc);
        if (!f) return false;
        f.write(text.data(), (std::streamsize)text.size());
        if (!f) return false;
    }
    ctx().files_epoch++;
    ScriptsState& ss = ctx().scripts;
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
    ctx().files_epoch++;
    return ok;
}

bool rename(std::string_view from, std::string_view to) {
    if (!enabled() || !script_name_ok(to)) return false;
    std::error_code ec;
    if (fs::exists(script_path(to), ec) || !fs::exists(script_path(from), ec)) return false;
    bool was_on = is_enabled(from);
    if (was_on) set_enabled(from, false);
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

} // namespace scripts

// Each frame: call back for scripts switched on or off since the last frame (a click, undo, a
// config load), so every way the setting changes runs the same code.
void scripts_frame() {
    ScriptsState& ss = ctx().scripts;
    if (!ss.on) return;
    const std::vector<std::string>& now = raw(ss.enabled);
    if (now == ss.applied) return;
    std::vector<std::string> before = ss.applied;
    ss.applied = now;
    std::error_code ec;
    for (const std::string& n : before)
        if (std::find(now.begin(), now.end(), n) == now.end() && ss.opt.on_disable) ss.opt.on_disable(scripts::make_script(scripts::script_path(n)));
    for (const std::string& n : now)
        if (std::find(before.begin(), before.end(), n) == before.end() && ss.opt.on_enable && fs::exists(scripts::script_path(n), ec))
            ss.opt.on_enable(scripts::make_script(scripts::script_path(n)));
}

} // namespace ts
