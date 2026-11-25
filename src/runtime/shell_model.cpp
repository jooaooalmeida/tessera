// Tessera's layout tree as a shell sees it: tabs, subtabs, groups, rows, the open page, search and
// the scope operations (reset / copy / paste a card, page or tab).
#include "internal.h"

#include <algorithm>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Rows
// ---------------------------------------------------------------------------------------------
namespace shell {

bool RowView::visible() const { return item_visible(*row_); }
bool RowView::has_value() const { return row_->s != nullptr; }
float RowView::height(float width) const { return item_height(*row_, width); }
void RowView::draw(float width) const { draw_item(*row_, width); }
ImGuiID RowView::id() const { return row_->uid; }

bool RowView::focusable() const {
    Row& it = *row_;
    if (it.header || !item_visible(it) || !is_enabled(it)) return false;
    if (it.group && it.group->header_ && !*(bool*)it.group->header_->ptr()) return false;   // the card's switch is off
    return it.s ? true : it.comp->pressable_erased();
}

// A change from the keyboard or gamepad: on a copy, kept inside what the row allows, and through
// Ref::confirm's question when the row has one.
template <class F> static bool nav_change(Row& it, F&& edit) {
    if (!it.s) return false;
    Value v = get_value(it.s);
    if (!edit(v.ptr())) return false;
    clamp_value(it.s, v);
    if (same_value(v, get_value(it.s))) return false;
    if (!it.confirm.empty() && (!it.confirm_when || it.confirm_when(v.ptr()))) {
        it.confirm_scratch = v;
        it.confirm_pending = true;
        it.confirm_request = true;   // the row opens its question when it next draws
        return false;
    }
    store_value(it.s, v);
    fire_changed(it.s);
    return true;
}

bool RowView::step(int dir, bool big) const {
    Row& it = *row_;
    return nav_change(it, [&](void* p) { return it.comp->step_erased(p, dir, big); });
}

bool RowView::press() const {
    Row& it = *row_;
    if (!it.s) return it.comp->press_erased(nullptr);
    return nav_change(it, [&](void* p) { return it.comp->press_erased(p); });
}
Group& RowView::group() const { return *row_->group; }

bool RowView::matches(std::string_view query) const {
    std::vector<std::string> words;
    std::string cur;
    for (size_t i = 0; i <= query.size(); i++) {
        if (i == query.size() || query[i] == ' ') { if (!cur.empty()) words.push_back(lower_utf8(cur)); cur.clear(); }
        else cur += query[i];
    }
    if (words.empty()) return true;   // nothing to match: everything does
    const Row& it = *row_;
    if (!it.searchable) return false;
    detail::GroupState& g = *it.group;
    detail::SubtabState& sub = *g.parent_;
    detail::TabState& tab = *sub.parent_;
    std::string hay = lower_utf8(it.label + " " + it.label_src + " " + it.id + " " + it.tooltip + " " + g.label_ + " " + sub.label_ + " " + tab.label_);
    hay += " " + lower_utf8(it.comp->search_text()) + " " + lower_utf8(it.keywords);
    for (auto& w : words) if (hay.find(w) == std::string::npos) return false;
    return true;
}

// ---------------------------------------------------------------------------------------------
// Tabs, subtabs, groups
// ---------------------------------------------------------------------------------------------
const std::string& Group::label() const { return detail::state(this)->label_; }
int Group::column() const { return detail::state(this)->column_; }
bool Group::actions() const {
    const detail::GroupState* g = detail::state(this);
    if (!g->actions_) return false;
    for (auto& it : g->items_) if (it->s) return true;   // nothing to reset or copy without a setting
    return false;
}
bool Subtab::actions() const {
    for (auto& g : detail::state(this)->groups_) if (g->actions()) return true;
    return false;
}
bool Tab::actions() const {
    for (auto& s : detail::state(this)->subs_) if (s->actions()) return true;
    return false;
}
Var<bool> Group::header() const { return Var<bool>(detail::state(this)->header_); }
Subtab& Group::subtab() const { return *detail::state(this)->parent_; }
std::vector<RowView> Group::rows() const {
    std::vector<RowView> r;
    for (auto& it : detail::state(this)->items_) r.emplace_back(it.get());
    return r;
}

const std::string& Subtab::label() const { return detail::state(this)->label_; }
std::vector<Group*> Subtab::groups() const {
    std::vector<Group*> r;
    for (auto& g : detail::state(this)->groups_) r.push_back(g.get());
    return r;
}
Tab& Subtab::tab() const { return *detail::state(this)->parent_; }

const std::string& Tab::label() const { return detail::state(this)->label_; }
const std::string& Tab::icon() const { return detail::state(this)->icon_; }
const std::string& Tab::badge_text() const { return detail::state(this)->badge_; }
bool Tab::at_bottom() const { return detail::state(this)->bottom_; }
bool Tab::indicated() const { const auto* t = detail::state(this); return t->indicator_ && t->indicator_(); }
const std::string& Tab::indicator_tooltip() const { return detail::state(this)->indicator_tip_; }
Tab& Tab::bottom(bool b) { detail::state(this)->bottom_ = b; return *this; }
Tab& Tab::indicator(std::function<bool()> when, std::string tooltip) {
    detail::TabState* t = detail::state(this);
    t->indicator_ = std::move(when);
    t->indicator_tip_src_ = tooltip;
    t->indicator_tip_ = std::move(tooltip);
    return *this;
}
std::vector<Subtab*> Tab::subtabs() const {
    std::vector<Subtab*> r;
    for (auto& s : detail::state(this)->subs_) r.push_back(s.get());
    return r;
}
int Tab::current() const {
    const detail::TabState* t = detail::state(this);
    return std::min(t->active_, std::max(0, (int)t->subs_.size() - 1));
}
void Tab::set_current(int index) {
    detail::TabState* t = detail::state(this);
    t->active_ = std::max(0, std::min(index, (int)t->subs_.size() - 1));
}

// ---------------------------------------------------------------------------------------------
// The open page, search, profile
// ---------------------------------------------------------------------------------------------
const char* search() { return ctx().search; }
std::vector<Tab*> tabs() {
    Context& c = ctx();
    std::vector<Tab*> r;
    for (int pass = 0; pass < 2; pass++)   // top tabs, then bottom() ones
        for (auto& t : c.tabs)
            if (t.get() != c.settings_tab && t->bottom_ == (pass == 1)) r.push_back(t.get());
    return r;
}
Tab* settings_tab() { return ctx().settings_tab; }
Tab* current_tab() { return ctx().active_tab; }
void open(Tab& tab) {
    Context& c = ctx();
    detail::TabState* t = detail::state(&tab);
    if (t == c.settings_tab && c.active_tab != c.settings_tab) c.before_settings = c.active_tab;
    c.active_tab = t;
    c.search[0] = 0;
}
void open_settings(int subtab) {
    Context& c = ctx();
    if (!c.settings_tab) return;
    if (subtab >= 0) c.settings_tab->set_current(subtab);
    open(*c.settings_tab);
}
void close_settings() {
    Context& c = ctx();
    if (c.active_tab != c.settings_tab) return;
    detail::TabState* back = c.before_settings;
    bool exists = false;
    for (auto& t : c.tabs) if (t.get() == back && back != c.settings_tab) exists = true;
    if (!exists) { back = nullptr; for (auto& t : c.tabs) if (t.get() != c.settings_tab) { back = t.get(); break; } }
    if (back) c.active_tab = back;
}
bool settings_open() { Context& c = ctx(); return c.active_tab && c.active_tab == c.settings_tab && !c.search[0]; }
void profile_menu(std::function<void()> fn) { ctx().profile_menu = std::move(fn); }
const std::function<void()>& profile_menu_items() { return ctx().profile_menu; }
std::string user_status() {
    Context& c = ctx();
    return c.user_status_text.key.empty() ? c.user_status : c.user_status_text.str();
}
ImTextureID avatar() { return ctx().avatar; }
image::Image avatar_image() {
    Context& c = ctx();
    if (c.avatar_image.valid()) return c.avatar_image;
    if (c.opt.avatar_url.empty() || c.user_name.empty()) return image::Image();
    return image::from_url(image::url_for(c.opt.avatar_url, c.user_name));   // cached by URL
}
void set_avatar(image::Image picture) { ctx().avatar_image = std::move(picture); }

} // namespace shell

// ---------------------------------------------------------------------------------------------
// Scope operations
// ---------------------------------------------------------------------------------------------
static void group_settings(const detail::GroupState* g, std::vector<Setting*>& out) {
    auto add = [&](Setting* s) { if (s) { out.push_back(s); if (s->fx) out.push_back(s->fx); if (s->vb) out.push_back(s->vb); } };
    for (auto& it : g->items_) { add(it->s); add(it->color); }
}
static void subtab_settings(const detail::SubtabState* sub, std::vector<Setting*>& out) {
    for (auto& g : sub->groups_) if (g->actions_) group_settings(g.get(), out);   // groups made without actions stay out of a page's reset / copy / paste
}
static void tab_settings(const detail::TabState* tab, std::vector<Setting*>& out) { for (auto& sub : tab->subs_) subtab_settings(sub.get(), out); }

static int scope_modified(const std::vector<Setting*>& ss) {
    int n = 0;
    for (Setting* s : ss) if (!s->is_default()) n++;
    return n;
}
// The row a setting is the value of (not a colour or bind companion), or nullptr.
static Row* value_row(Setting* s) { return s->owner && s->owner->s == s ? s->owner : nullptr; }
static void scope_reset(const std::vector<Setting*>& ss) {
    for (Setting* s : ss) if (!s->is_default()) { s->reset(); fire_changed(s); }
    for (Setting* s : ss) if (Row* r = value_row(s)) r->comp->on_reset();
}
static std::string scope_copy(const std::vector<Setting*>& ss) {
    // defaults included: the copy says exactly which settings it covers
    return config::to_text(encode_filtered([&ss](Setting& s) { return std::find(ss.begin(), ss.end(), &s) != ss.end(); }, true));
}
static bool scope_paste(const std::vector<Setting*>& ss, std::string_view text, std::string* error, const char* other) {
    auto fail = [&](const std::string& why) { if (error) *error = why; return false; };
    std::vector<uint8_t> blob;
    if (text.empty() || !config::from_text(text, blob)) return fail(ui_text("ui.clipboard_no_settings"));
    // only settings both in the copy and in this scope change
    std::vector<Setting*> hit;
    auto in_both = [&](Setting& s) {
        if (std::find(ss.begin(), ss.end(), &s) == ss.end()) return false;
        hit.push_back(&s);
        return true;
    };
    std::string err;
    int matched = 0, entries = 0;
    if (!decode_filtered(blob.data(), blob.size(), &err, in_both, &matched, &entries)) return fail(err);
    if (entries > 0 && matched == 0) return fail(ui_text(other));
    decode_filtered(blob.data(), blob.size(), nullptr, [&hit](Setting& s) { return std::find(hit.begin(), hit.end(), &s) != hit.end(); });
    for (Setting* s : hit) if (Row* r = value_row(s)) r->comp->on_paste();
    return true;
}

namespace shell {
#define TS_SCOPE_OPS(Class, collect, other)                                                                                         \
    static std::vector<Setting*> settings_of(const Class* x) { std::vector<Setting*> v; collect(detail::state(x), v); return v; }  \
    int Class::modified() const { return scope_modified(settings_of(this)); }                                                        \
    void Class::reset() { scope_reset(settings_of(this)); }                                                                          \
    std::string Class::copy() const { return scope_copy(settings_of(this)); }                                                         \
    bool Class::paste(std::string_view text, std::string* error) { return scope_paste(settings_of(this), text, error, other); }
TS_SCOPE_OPS(Group, group_settings, "ui.paste_other_group")
TS_SCOPE_OPS(Subtab, subtab_settings, "ui.paste_other_subtab")
TS_SCOPE_OPS(Tab, tab_settings, "ui.paste_other_tab")
#undef TS_SCOPE_OPS
} // namespace shell

} // namespace ts
