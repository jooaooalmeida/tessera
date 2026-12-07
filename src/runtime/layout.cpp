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
    // the first of the app's tabs opens first (not a built-in one made before it)
    if (!c.active_tab || (c.active_tab->builtin_ && c.first_frame)) c.active_tab = t;
    return *t;
}

namespace detail {
GroupState::GroupState(SubtabState* parent, std::string name, int column, bool actions) : parent_(parent), name_(name), label_(name), slug_(slugify(name)), column_(column), actions_(actions) {}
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

shell::Group& shell::Tab::group(std::string_view name, int column, bool actions) {
    detail::TabState* t = detail::state(this);
    if (t->subs_.empty()) t->subs_.emplace_back(new detail::SubtabState(t, "", ""));
    return t->subs_.front()->group(name, column, actions);
}

shell::Group& shell::Subtab::group(std::string_view name, int column, bool actions) {
    detail::SubtabState* s = detail::state(this);
    for (auto& g : s->groups_) if (g->name_ == name) return *g;
    s->groups_.emplace_back(new detail::GroupState(s, std::string(name), column, actions));
    return *s->groups_.back();
}

std::string Group::path(std::string_view id) const {
    if (!path_prefix_.empty()) return path_prefix_ + "." + std::string(id);
    std::string p = parent_->parent_->slug_;
    if (!parent_->slug_.empty()) p += "." + parent_->slug_;
    return p + "." + std::string(id);
}

std::string Group::key() const { return path(slug_); }

Row* Group::new_row(std::string_view id, std::string_view label) {
    items_.emplace_back(new Row());
    Row* it = items_.back().get();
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
    case Kind::Gradient: *(Gradient*)dst = *(const Gradient*)src; ((Gradient*)dst)->normalize(); break;
    }
}

namespace detail {
Row* add_row(shell::Group* public_group, std::string_view id, std::string_view label, Kind kind, const void* def, std::unique_ptr<component::Base> comp) {
    GroupState* g = state(public_group);
    if (g->redeclare_ && !id.empty())   // declared again (a script reloading): the same row, made anew, keeping its value
        for (auto& r : g->items_) {
            if (r->id != id || (r->s && (!def || r->s->kind != kind)) || (!r->s && def)) continue;
            Setting* keep = r->s;
            ImGuiID uid = r->uid;
            *r = Row();
            r->id = std::string(id);
            r->label = r->label_src = std::string(label);
            r->group = g;
            r->uid = uid;
            RowAccess::attach(*comp, r.get());
            r->comp = std::move(comp);
            if (keep) {
                Value now = keep->cur;   // the new default; the value stays
                assign_value(kind, keep->cur.ptr(), def);
                keep->def = keep->cur;
                keep->cur = now;
                r->s = keep;
                keep->owner = r.get();
                add_value_binds(r.get());
            }
            return r.get();
        }
    Row* it = g->new_row(id, label);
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
    return add<component::Slider>(id, label, def, mn, mx, fmt);
}
Ref<int> shell::Group::slider(std::string_view id, std::string_view label, int mn, int mx, int def, const char* fmt) {
    return add<component::IntSlider>(id, label, def, mn, mx, fmt);
}
Ref<ImVec2> shell::Group::range(std::string_view id, std::string_view label, float mn, float mx, float lo, float hi, const char* fmt) {
    if (lo > hi) std::swap(lo, hi);   // a range runs low to high (22..7 would be unreachable by dragging)
    return add<component::Range>(id, label, ImVec2(lo, hi), mn, mx, fmt);
}
Ref<int> shell::Group::combo(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    return add<component::Combo>(id, label, def, std::move(o));
}
Ref<uint64_t> shell::Group::multi(std::string_view id, std::string_view label, std::vector<std::string> o, uint64_t def) {
    IM_ASSERT(o.size() <= 60);
    return add<component::Multi>(id, label, def, std::move(o));
}
Ref<int> shell::Group::combo(std::string_view id, std::string_view label, std::vector<ui::Option> o, int def) {
    return add<component::Combo>(id, label, def, std::move(o));
}
Ref<int> shell::Group::combo(std::string_view id, std::string_view label, std::initializer_list<const char*> o, int def) {
    return combo(id, label, std::vector<std::string>(o.begin(), o.end()), def);
}
Ref<uint64_t> shell::Group::multi(std::string_view id, std::string_view label, std::vector<ui::Option> o, uint64_t def) {
    IM_ASSERT(o.size() <= 60);
    return add<component::Multi>(id, label, def, std::move(o));
}
Ref<uint64_t> shell::Group::multi(std::string_view id, std::string_view label, std::initializer_list<const char*> o, uint64_t def) {
    return multi(id, label, std::vector<std::string>(o.begin(), o.end()), def);
}
Ref<Gradient> shell::Group::gradient(std::string_view id, std::string_view label, Gradient def) {
    def.normalize();
    return add<component::GradientEditor>(id, label, std::move(def));
}
Ref<std::string> shell::Group::file(std::string_view id, std::string_view label, std::string def, ui::FileOpts opts) {
    return add<component::FilePath>(id, label, std::move(def), std::move(opts));
}
Ref<int> shell::Group::select(std::string_view id, std::string_view label, std::vector<std::string> o, int def, int rows) {
    return add<component::Select>(id, label, def, std::move(o), rows);
}
Ref<int> shell::Group::segmented(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    return add<component::Segmented>(id, label, def, std::move(o));
}
Ref<ImVec4> shell::Group::color(std::string_view id, std::string_view label, ImVec4 def, bool alpha) {
    auto r = add<component::Color>(id, label, def, alpha);
    detail::color_companion(r.setting());
    return r;
}
Ref<Keybind> shell::Group::keybind(std::string_view id, std::string_view label, ImGuiKeyChord def, BindMode mode) {
    return add<component::KeybindRow>(id, label, Keybind(def, mode));
}
Ref<std::string> shell::Group::input(std::string_view id, std::string_view label, std::string def, std::string hint) {
    return add<component::Input>(id, label, std::move(def), std::move(hint));
}
Ref<std::vector<std::string>> shell::Group::list(std::string_view id, std::string_view label, std::vector<std::string> def, std::string hint) {
    return add<component::List>(id, label, std::move(def), std::move(hint));
}
Ref<Curve> shell::Group::curve(std::string_view id, std::string_view label, Curve def) {
    normalize_curve(def);
    return add<component::CurveEditor>(id, label, std::move(def));
}
Ref<Curve> shell::Group::curve(std::string_view id, std::string_view label, ImVec4 bezier_def) {
    return curve(id, label, Curve::from_bezier(bezier_def));
}
Ref<bool> shell::Group::header_toggle(std::string_view id, bool def) {
    detail::GroupState* g = detail::state(this);
    g->header_ = make_setting(g->path(id), Kind::Bool);
    g->header_->cur.b = g->header_->def.b = def;
    // an invisible item owns it, so search, undo labels and translations see a name
    Row* it = add_row_for(g, id, g->label_, std::make_unique<component::Toggle>(), g->header_);
    it->visible = [] { return false; };
    it->header = true;
    return Ref<bool>(it, g->header_);
}
shell::Group& shell::Group::button(std::string_view label, std::function<void()> fn, const char* icon, bool primary) {
    return add<component::Button>(label, std::move(fn), icon, primary);
}
shell::Group& shell::Group::text(std::string_view t) { return add<component::Text>(t); }
shell::Group& shell::Group::separator() { return add<component::Separator>({}); }
shell::Group& shell::Group::custom(std::function<void(float)> fn) { return add<component::Custom>({}, std::move(fn)); }
shell::Group& shell::Group::preview(float height, std::function<void(ImDrawList*, ImVec2, ImVec2)> fn) { return add<component::Preview>({}, height, std::move(fn)); }

Ref<int> shell::Group::radio(std::string_view id, std::string_view label, std::vector<std::string> o, int def) {
    return add<component::Radio>(id, label, def, std::move(o));
}
Ref<uint64_t> shell::Group::chips(std::string_view id, std::string_view label, std::vector<std::string> o, uint64_t def) {
    IM_ASSERT(o.size() <= 60);
    return add<component::Chips>(id, label, def, std::move(o));
}
Ref<int> shell::Group::stepper(std::string_view id, std::string_view label, int mn, int mx, int def, int step, const char* fmt) {
    return add<component::Stepper>(id, label, def, mn, mx, step, fmt);
}
Ref<int> shell::Group::date(std::string_view id, std::string_view label, int def, int first, int last) {
    if (def < first) def = std::min(std::max(component::today_days(), first), last);
    return add<component::DatePicker>(id, label, def, first, last);
}
Ref<ImVec2> shell::Group::date_range(std::string_view id, std::string_view label, int from, int to, int first, int last) {
    if (from < first || from > to) {   // the last 7 days, inside the range
        int today = std::min(std::max(component::today_days(), first), last);
        from = std::max(first, today - 6);
        to = today;
    }
    return add<component::DateRange>(id, label, ImVec2((float)from, (float)to), first, last);
}
Ref<std::string> shell::Group::code(std::string_view id, std::string_view label, std::string def, const ui::CodeLanguage* language, int lines) {
    return add<component::Code>(id, label, std::move(def), language, lines);
}
Ref<std::string> shell::Group::textarea(std::string_view id, std::string_view label, std::string def, std::string hint, int lines) {
    return add<component::TextArea>(id, label, std::move(def), std::move(hint), lines);
}
shell::Group& shell::Group::buttons(std::vector<component::ButtonItem> items) {
    // the row has no visible label: the button texts name it (translation key, search)
    std::string name;
    for (auto& b : items) name += (name.empty() ? "" : " ") + b.label;
    return add<component::Buttons>(name, std::move(items));
}
shell::Group& shell::Group::alert(std::string_view title, std::string_view body, component::Tone tone, const char* icon) {
    return add<component::Alert>(title, tone, std::string(body), icon);
}
shell::Group& shell::Group::progress(std::string_view label, std::function<float()> value, const char* fmt, std::function<void()> cancel) {
    return add<component::Progress>(label, std::move(value), fmt ? fmt : "", std::move(cancel));
}
shell::Group& shell::Group::info(std::string_view label, std::function<std::string()> value, const char* icon, std::function<void()> refresh) {
    return add<component::Info>(label, std::move(value), icon, std::move(refresh));
}

} // namespace ts
