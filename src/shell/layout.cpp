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

Tab& shell::tab(std::string_view name, const char* icon) {
    Context& c = ctx();
    std::string slug = slugify(name);
    for (auto& t : c.tabs) if (t->slug_ == slug) return *t;
    c.tabs.emplace_back(new Tab(std::string(name), slug, icon ? icon : ""));
    Tab* t = c.tabs.back().get();
    // keep the built-in settings tab last
    if (c.settings_tab && c.tabs.size() > 1) std::iter_swap(c.tabs.end() - 1, c.tabs.end() - 2);
    if (!c.active_tab || c.active_tab == c.settings_tab) c.active_tab = t;
    return *t;
}

Group::Group(Subtab* parent, std::string name, int column) : parent_(parent), name_(name), label_(name), slug_(slugify(name)), column_(column) {}
Group::~Group() = default;

Subtab& Tab::subtab(std::string_view name) {
    std::string slug = slugify(name);
    for (auto& s : subs_) if (s->slug_ == slug) return *s;
    subs_.emplace_back(new Subtab(this, std::string(name), slug));
    return *subs_.back();
}

Group& Tab::group(std::string_view name, int column) {
    if (subs_.empty()) subs_.emplace_back(new Subtab(this, "", ""));
    return subs_.front()->group(name, column);
}

Group& Subtab::group(std::string_view name, int column) {
    for (auto& g : groups_) if (g->name_ == name) return *g;
    groups_.emplace_back(new Group(this, std::string(name), column));
    return *groups_.back();
}

std::string Group::path(std::string_view id) const {
    std::string p = parent_->parent_->slug_;
    if (!parent_->slug_.empty()) p += "." + parent_->slug_;
    return p + "." + std::string(id);
}

std::string Group::key() const { return path(slug_); }

Item* Group::add(int type, std::string_view id, std::string_view label) {
    items_.emplace_back(new Item());
    Item* it = items_.back().get();
    it->type = (ItemType)type;
    it->id = std::string(id);
    it->label = it->label_src = std::string(label);
    it->group = this;
    std::string uid = path(id.empty() ? label : id) + "#" + std::to_string(items_.size());
    it->uid = ImHashStr(uid.c_str());
    return it;
}

static void add_value_binds(Item* it) {
    if (!bindable(*it)) return;   // value binds ("hold Alt: FOV = 10") live in a companion
    it->s->vb = make_setting(it->s->path + ".vb", Kind::Text);
    it->s->vb->owner = it;
    it->s->vb->role = "key binds";
}

template <class T> static Ref<T> make_ref(Group* g, int type, std::string_view id, std::string_view label, const T& def) {
    Item* it = g->add(type, id, label);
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
Item* item_control(Group* g, std::string_view id, std::string_view label, Kind kind, const void* def, std::function<bool(ControlCtx&, void*)> fn, const ControlOpts& o) {
    Item* it = g->add(IT_Control, id, label);
    it->control_fn = std::move(fn);
    it->control_opts = o;
    if (def) {
        it->s = make_setting(g->path(id), kind);
        assign_value(kind, it->s->ptr(), def);
        it->s->def = it->s->cur;
        it->s->owner = it;
        add_value_binds(it);
    }
    return it;
}
Setting* item_setting(Item* it) { return it->s; }
void item_menu(Item* it, std::string_view label, const char* icon, std::function<void()> fn) {
    it->menu.push_back({std::string(label), icon ? std::string(icon) : std::string(), std::move(fn)});
}
} // namespace detail

Group& Group::custom_row(std::function<void(ControlCtx&)> fn, ControlOpts o) {
    detail::item_control(this, {}, {}, Kind::Bool, nullptr, [fn = std::move(fn)](ControlCtx& c, void*) { if (fn) fn(c); return false; }, o);
    return *this;
}

Ref<bool> Group::toggle(std::string_view id, std::string_view label, bool def) { return make_ref<bool>(this, IT_Toggle, id, label, def); }
Ref<bool> Group::checkbox(std::string_view id, std::string_view label, bool def) { return make_ref<bool>(this, IT_Checkbox, id, label, def); }
Ref<float> Group::slider(std::string_view id, std::string_view label, float mn, float mx, float def, const char* fmt) {
    auto r = make_ref<float>(this, IT_SliderF, id, label, def);
    r.item()->fmin = mn; r.item()->fmax = mx; r.item()->fmt = fmt;
    return r;
}
Ref<int> Group::slider(std::string_view id, std::string_view label, int mn, int mx, int def, const char* fmt) {
    auto r = make_ref<int>(this, IT_SliderI, id, label, def);
    r.item()->imin = mn; r.item()->imax = mx; r.item()->fmt = fmt;
    return r;
}
Ref<ImVec2> Group::range(std::string_view id, std::string_view label, float mn, float mx, float lo, float hi, const char* fmt) {
    auto r = make_ref<ImVec2>(this, IT_Range, id, label, ImVec2(lo, hi));
    r.item()->fmin = mn; r.item()->fmax = mx; r.item()->fmt = fmt;
    return r;
}
static void set_options(Item* it, std::vector<std::string> o) { it->options = o; it->options_src = std::move(o); }
Ref<int> Group::combo(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    auto r = make_ref<int>(this, IT_Combo, id, label, def);
    set_options(r.item(), std::move(o));
    return r;
}
Ref<uint64_t> Group::multi(std::string_view id, std::string_view label, std::vector<std::string> o, uint64_t def) {
    IM_ASSERT(o.size() <= 60);
    auto r = make_ref<uint64_t>(this, IT_Multi, id, label, def);
    set_options(r.item(), std::move(o));
    return r;
}
Ref<int> Group::select(std::string_view id, std::string_view label, std::vector<std::string> o, int def, int rows) {
    auto r = make_ref<int>(this, IT_Select, id, label, def);
    set_options(r.item(), std::move(o));
    r.item()->rows = rows;
    return r;
}
Ref<int> Group::segmented(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    auto r = make_ref<int>(this, IT_Segmented, id, label, def);
    set_options(r.item(), std::move(o));
    return r;
}
Ref<ImVec4> Group::color(std::string_view id, std::string_view label, ImVec4 def, bool alpha) {
    auto r = make_ref<ImVec4>(this, IT_Color, id, label, def);
    r.item()->alpha = alpha;
    detail::color_companion(r.item()->s);
    return r;
}
Ref<Keybind> Group::keybind(std::string_view id, std::string_view label, ImGuiKeyChord def, BindMode mode) {
    return make_ref<Keybind>(this, IT_Key, id, label, Keybind(def, mode));
}
Ref<std::string> Group::input(std::string_view id, std::string_view label, std::string def, std::string hint) {
    auto r = make_ref<std::string>(this, IT_Input, id, label, def);
    r.item()->hint = std::move(hint);
    return r;
}
Ref<std::vector<std::string>> Group::list(std::string_view id, std::string_view label, std::vector<std::string> def, std::string hint) {
    auto r = make_ref<std::vector<std::string>>(this, IT_List, id, label, def);
    r.item()->hint = std::move(hint);
    return r;
}
Ref<Curve> Group::curve(std::string_view id, std::string_view label, Curve def) {
    normalize_curve(def);
    return make_ref<Curve>(this, IT_Curve, id, label, def);
}
Ref<Curve> Group::curve(std::string_view id, std::string_view label, ImVec4 bezier_def) {
    return curve(id, label, Curve::from_bezier(bezier_def));
}
Ref<bool> Group::header_toggle(std::string_view id, bool def) {
    header_ = make_setting(path(id), Kind::Bool);
    header_->cur.b = header_->def.b = def;
    // an invisible item owns it, so search, undo labels and translations see a name
    Item* it = add(IT_Custom, id, label_);
    it->s = header_;
    it->visible = [] { return false; };
    header_->owner = it;
    return Ref<bool>(it, header_);
}
Group& Group::button(std::string_view label, std::function<void()> fn, const char* icon, bool primary) {
    Item* it = add(IT_Button, {}, label);
    it->action = std::move(fn);
    it->icon = icon ? icon : "";
    it->primary = primary;
    return *this;
}
Group& Group::text(std::string_view t) { add(IT_Text, {}, t); return *this; }
Group& Group::separator() { add(IT_Separator, {}, {}); return *this; }
Group& Group::custom(std::function<void(float)> fn) { add(IT_Custom, {}, {})->custom = std::move(fn); return *this; }
Group& Group::preview(float height, std::function<void(ImDrawList*, ImVec2, ImVec2)> fn) {
    Item* it = add(IT_Preview, {}, {});
    it->height = height;
    it->draw = std::move(fn);
    return *this;
}

} // namespace ts
