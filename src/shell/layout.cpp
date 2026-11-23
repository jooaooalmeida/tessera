// Tessera layout tree: tabs, subtabs, groups and their builders.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Layout tree
// ---------------------------------------------------------------------------------------------
std::string slugify(std::string_view s) {
    std::string r;
    for (char ch : s) {
        unsigned char u = (unsigned char)ch;
        if (u < 0x80 && std::isalnum(u)) r += (char)std::tolower(u);
        else if ((ch == ' ' || ch == '-' || ch == '_') && !r.empty() && r.back() != '_') r += '_';
    }
    while (!r.empty() && r.back() == '_') r.pop_back();
    return r.empty() ? "x" : r;
}

shell::Tab& shell::tab(std::string_view name, const char* icon) {
    Context& c = ctx();
    std::string slug = slugify(name);
    for (auto& t : c.tabs) if (t->slug_ == slug) return *t;
    c.tabs.emplace_back(new detail::TabState(std::string(name), slug, icon ? icon : ""));
    detail::TabState* t = c.tabs.back().get();
    // keep the built-in settings tab last
    if (c.settings_tab && c.tabs.size() > 1) std::iter_swap(c.tabs.end() - 1, c.tabs.end() - 2);
    if (!c.active_tab || c.active_tab == c.settings_tab) c.active_tab = t;
    return *t;
}

namespace detail {
GroupState::GroupState(SubtabState* parent, std::string name, int column) : parent_(parent), name_(name), label_(name), slug_(slugify(name)), column_(column) {}
} // namespace detail

const std::string& shell::Group::name() const { return detail::state(this)->name_; }
const std::string& shell::Subtab::name() const { return detail::state(this)->name_; }
const std::string& shell::Tab::name() const { return detail::state(this)->name_; }
shell::Tab& shell::Tab::badge(std::string_view text) {
    detail::TabState* t = detail::state(this);
    t->badge_ = t->badge_src_ = std::string(text);
    return *this;
}

shell::Subtab& shell::Tab::subtab(std::string_view name) {
    detail::TabState* t = detail::state(this);
    std::string slug = slugify(name);
    for (auto& s : t->subs_) if (s->slug_ == slug) return *s;
    t->subs_.emplace_back(new detail::SubtabState(t, std::string(name), slug));
    return *t->subs_.back();
}

shell::Group& shell::Tab::group(std::string_view name, int column) {
    detail::TabState* t = detail::state(this);
    if (t->subs_.empty()) t->subs_.emplace_back(new detail::SubtabState(t, "", ""));
    return t->subs_.front()->group(name, column);
}

shell::Group& shell::Subtab::group(std::string_view name, int column) {
    detail::SubtabState* s = detail::state(this);
    for (auto& g : s->groups_) if (g->name_ == name) return *g;
    s->groups_.emplace_back(new detail::GroupState(s, std::string(name), column));
    return *s->groups_.back();
}

std::string Group::path(std::string_view id) const {
    std::string p = parent_->parent_->slug_;
    if (!parent_->slug_.empty()) p += "." + parent_->slug_;
    return p + "." + std::string(id);
}

std::string Group::key() const { return path(slug_); }

Row* Group::new_row(int type, std::string_view id, std::string_view label) {
    items_.emplace_back(new Row());
    Row* it = items_.back().get();
    it->type = (ItemType)type;
    it->id = std::string(id);
    it->label = it->label_src = std::string(label);
    it->group = this;
    std::string uid = path(id.empty() ? label : id) + "#" + std::to_string(items_.size());
    it->uid = ImHashStr(uid.c_str());
    return it;
}

static void add_value_binds(Row* it) {
    if (!bindable(*it)) return;   // value binds ("hold Alt: FOV = 10") live in a companion
    it->s->vb = make_setting(it->s->path + ".vb", Kind::Text);
    it->s->vb->owner = it;
    it->s->vb->role = "key binds";
}

template <class T> static Ref<T> make_ref(Group* g, int type, std::string_view id, std::string_view label, const T& def) {
    Row* it = g->new_row(type, id, label);
    it->s = make_setting(g->path(id), kind_of<T>::value);
    *(T*)it->s->ptr() = def;
    it->s->def = it->s->cur;
    it->s->owner = it;
    add_value_binds(it);
    return Ref<T>(it, it->s);
}

// a typed value, copied in by kind (Group::control's default)
static void assign_value(Kind kind, void* dst, const void* src) {
    switch (kind) {
    case Kind::Bool: *(bool*)dst = *(const bool*)src; break;
    case Kind::Int: *(int*)dst = *(const int*)src; break;
    case Kind::Float: *(float*)dst = *(const float*)src; break;
    case Kind::Color: *(ImVec4*)dst = *(const ImVec4*)src; break;
    case Kind::Key: *(Keybind*)dst = *(const Keybind*)src; break;
    case Kind::Mask: *(uint64_t*)dst = *(const uint64_t*)src; break;
    case Kind::Text: *(std::string*)dst = *(const std::string*)src; break;
    case Kind::Vec2: *(ImVec2*)dst = *(const ImVec2*)src; break;
    case Kind::List: *(std::vector<std::string>*)dst = *(const std::vector<std::string>*)src; break;
    case Kind::Curve: *(Curve*)dst = *(const Curve*)src; normalize_curve(*(Curve*)dst); break;
    }
}

namespace detail {
Row* add_row(shell::Group* public_group, std::string_view id, std::string_view label, Kind kind, const void* def, std::unique_ptr<component::Base> comp) {
    GroupState* g = state(public_group);
    Row* it = g->new_row(IT_Component, id, label);
    RowAccess::attach(*comp, it);
    it->comp = std::move(comp);
    if (def) {
        it->s = make_setting(g->path(id), kind);
        assign_value(kind, it->s->ptr(), def);
        it->s->def = it->s->cur;
        it->s->owner = it;
        add_value_binds(it);
    }
    return it;
}
Setting* row_setting(Row* it) { return it->s; }
} // namespace detail

Row* add_row_for(Group* g, std::string_view id, std::string_view label, std::unique_ptr<component::Base> comp, Setting* s) {
    Row* it = detail::add_row(g, id, label, s->kind, nullptr, std::move(comp));
    it->s = s;
    s->owner = it;
    return it;
}

namespace detail {
void row_menu(Row* it, std::string_view label, const char* icon, std::function<void()> fn) {
    it->menu.push_back({std::string(label), icon ? std::string(icon) : std::string(), std::move(fn)});
}
} // namespace detail

Ref<bool> shell::Group::toggle(std::string_view id, std::string_view label, bool def) { return add<component::Toggle>(id, label, def); }
Ref<bool> shell::Group::checkbox(std::string_view id, std::string_view label, bool def) { return add<component::Checkbox>(id, label, def); }
Ref<float> shell::Group::slider(std::string_view id, std::string_view label, float mn, float mx, float def, const char* fmt) {
    auto r = make_ref<float>(detail::state(this), IT_SliderF, id, label, def);
    r.row()->fmin = mn; r.row()->fmax = mx; r.row()->fmt = fmt;
    return r;
}
Ref<int> shell::Group::slider(std::string_view id, std::string_view label, int mn, int mx, int def, const char* fmt) {
    auto r = make_ref<int>(detail::state(this), IT_SliderI, id, label, def);
    r.row()->imin = mn; r.row()->imax = mx; r.row()->fmt = fmt;
    return r;
}
Ref<ImVec2> shell::Group::range(std::string_view id, std::string_view label, float mn, float mx, float lo, float hi, const char* fmt) {
    auto r = make_ref<ImVec2>(detail::state(this), IT_Range, id, label, ImVec2(lo, hi));
    r.row()->fmin = mn; r.row()->fmax = mx; r.row()->fmt = fmt;
    return r;
}
static void set_options(Row* it, std::vector<std::string> o) { it->options = o; it->options_src = std::move(o); }
Ref<int> shell::Group::combo(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    auto r = make_ref<int>(detail::state(this), IT_Combo, id, label, def);
    set_options(r.row(), std::move(o));
    return r;
}
Ref<uint64_t> shell::Group::multi(std::string_view id, std::string_view label, std::vector<std::string> o, uint64_t def) {
    IM_ASSERT(o.size() <= 60);
    auto r = make_ref<uint64_t>(detail::state(this), IT_Multi, id, label, def);
    set_options(r.row(), std::move(o));
    return r;
}
Ref<int> shell::Group::select(std::string_view id, std::string_view label, std::vector<std::string> o, int def, int rows) {
    auto r = make_ref<int>(detail::state(this), IT_Select, id, label, def);
    set_options(r.row(), std::move(o));
    r.row()->rows = rows;
    return r;
}
Ref<int> shell::Group::segmented(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    auto r = make_ref<int>(detail::state(this), IT_Segmented, id, label, def);
    set_options(r.row(), std::move(o));
    return r;
}
Ref<ImVec4> shell::Group::color(std::string_view id, std::string_view label, ImVec4 def, bool alpha) {
    auto r = make_ref<ImVec4>(detail::state(this), IT_Color, id, label, def);
    r.row()->alpha = alpha;
    detail::color_companion(r.row()->s);
    return r;
}
Ref<Keybind> shell::Group::keybind(std::string_view id, std::string_view label, ImGuiKeyChord def, BindMode mode) {
    return make_ref<Keybind>(detail::state(this), IT_Key, id, label, Keybind(def, mode));
}
Ref<std::string> shell::Group::input(std::string_view id, std::string_view label, std::string def, std::string hint) {
    auto r = make_ref<std::string>(detail::state(this), IT_Input, id, label, def);
    r.row()->hint = std::move(hint);
    return r;
}
Ref<std::vector<std::string>> shell::Group::list(std::string_view id, std::string_view label, std::vector<std::string> def, std::string hint) {
    auto r = make_ref<std::vector<std::string>>(detail::state(this), IT_List, id, label, def);
    r.row()->hint = std::move(hint);
    return r;
}
Ref<Curve> shell::Group::curve(std::string_view id, std::string_view label, Curve def) {
    normalize_curve(def);
    return make_ref<Curve>(detail::state(this), IT_Curve, id, label, def);
}
Ref<Curve> shell::Group::curve(std::string_view id, std::string_view label, ImVec4 bezier_def) {
    return curve(id, label, Curve::from_bezier(bezier_def));
}
Ref<bool> shell::Group::header_toggle(std::string_view id, bool def) {
    detail::GroupState* g = detail::state(this);
    g->header_ = make_setting(g->path(id), Kind::Bool);
    g->header_->cur.b = g->header_->def.b = def;
    // an invisible item owns it, so search, undo labels and translations see a name
    Row* it = g->new_row(IT_Header, id, g->label_);
    it->s = g->header_;
    it->visible = [] { return false; };
    g->header_->owner = it;
    return Ref<bool>(it, g->header_);
}
shell::Group& shell::Group::button(std::string_view label, std::function<void()> fn, const char* icon, bool primary) {
    return add<component::Button>(label, std::move(fn), icon, primary);
}
shell::Group& shell::Group::text(std::string_view t) { return add<component::Text>(t); }
shell::Group& shell::Group::separator() { return add<component::Separator>({}); }
shell::Group& shell::Group::custom(std::function<void(float)> fn) { return add<component::Custom>({}, std::move(fn)); }
shell::Group& shell::Group::preview(float height, std::function<void(ImDrawList*, ImVec2, ImVec2)> fn) { return add<component::Preview>({}, height, std::move(fn)); }

} // namespace ts
