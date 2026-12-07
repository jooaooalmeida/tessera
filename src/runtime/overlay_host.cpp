// Tessera's overlay host: registration, Settings > Overlays, placement, dragging and fades.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>

namespace ts {

using detail::OverlaySlot;
static OverlaySlot& slot(overlay::Overlay& o) { return detail::OverlayAccess::slot(o); }

// ---------------------------------------------------------------------------------------------
// Registry, dragging
// ---------------------------------------------------------------------------------------------
// Settings > Overlays exists only while there's an overlay to list. It's created with the first
// one, in the place it had when init() ran (hosts may add their own Settings subtabs afterwards).
static Subtab& overlays_subtab() {
    Context& c = ctx();
    Tab* t = c.settings_tab;
    std::string slug = slugify("Overlays");
    for (auto& s : t->subs_) if (s->slug_ == slug) return *s;
    Subtab* active = t->subs_.empty() ? nullptr : t->subs_[(size_t)std::min(std::max(t->active_, 0), (int)t->subs_.size() - 1)].get();
    Subtab& sub = t->subtab("Overlays");
    int at = c.overlays_sub_at;
    if (at >= 0 && at < (int)t->subs_.size() - 1) std::rotate(t->subs_.begin() + at, t->subs_.end() - 1, t->subs_.end());
    for (size_t i = 0; i < t->subs_.size(); i++) if (t->subs_[i].get() == active) t->active_ = (int)i;   // keep the open subtab open
    sub.group("Widgets", 0);
    Group& g = sub.group("Layout", 1);
    g.text("Open the menu and drag any widget to move it: it lines up with the others (hold Alt to place it freely, Shift to snap to the grid). Right-click one for its options.");
    g.button("Reset positions", [] {
        for (auto& o : ctx().overlays) { slot(*o).pos.set(ImVec2(-1, -1)); slot(*o).locked.set(false); }
    }, TS_ICON_ROTATE_CCW);
    // they only apply while something listed can be dragged
    auto draggable = [] {
        for (auto& o : ctx().overlays) if (slot(*o).opts.listed && slot(*o).opts.draggable) return true;
        return false;
    };
    for (auto& it : g.items_) it->visible = draggable;
    return sub;
}

static Group* overlays_group() { return &overlays_subtab().group("Widgets", 0); }

// Rows in Settings > Overlays follow the overlays' order: each row is tagged with its overlay's
// (order, registration) and the group is kept sorted by it.
static void sort_overlay_rows(Group* g) {
    Context& c = ctx();
    auto key = [&](const std::unique_ptr<Row>& r) {
        auto it = c.overlay_rows.find(r.get());
        return it == c.overlay_rows.end() ? std::make_pair(1 << 30, 0) : it->second;
    };
    std::stable_sort(g->items_.begin(), g->items_.end(), [&](const std::unique_ptr<Row>& a, const std::unique_ptr<Row>& b) { return key(a) < key(b); });
}

static void register_overlay(Overlay* o, std::string_view id, std::string_view name) {
    OverlaySlot& s = slot(*o);
    s.id = std::string(id);
    s.name = std::string(name);
    bool listed = s.opts.listed, enabled = s.opts.visible;
    Setting* en = make_setting("overlays." + s.id + ".enabled", Kind::Bool);
    en->cur.b = en->def.b = enabled;
    if (!listed) { en->transient = true; en->history = false; }   // the host's to show and hide
    // where it sits, as a fraction of the free space (x10000), so a resolution change keeps it in
    // the same place relative to the screen: right-edge widgets stay on the right edge, centred stay centred
    Setting* pos = make_setting("overlays." + s.id + ".anchor", Kind::Vec2);
    pos->cur.v = pos->def.v = ImVec2(-1, -1);
    pos->local = true;
    s.enabled = Var<bool>(en);
    s.pos = Var<ImVec2>(pos);
    // per machine, from its right-click menu: its own size and opacity, and whether it's pinned
    auto own = [&](const char* name, Kind kind) { Setting* st = make_setting("overlays." + s.id + "." + name, kind); st->local = true; return st; };
    Setting* sc = own("scale", Kind::Int);
    sc->cur.i = sc->def.i = 100;
    Setting* op = own("opacity", Kind::Int);
    op->cur.i = op->def.i = 100;
    Setting* lk = own("locked", Kind::Bool);
    lk->cur.b = lk->def.b = false;
    s.scale = Var<int>(sc);
    s.opacity = Var<int>(op);
    s.locked = Var<bool>(lk);
    s.alpha = enabled ? 1.f : 0.f;
    if (!listed) return;
    // a toggle for it in Settings > Overlays; its own rows go to a group of their own that the page
    // doesn't show: the overlay's right-click menu draws them
    Group* g = overlays_group();
    Row* it = add_row_for(g, id, name, std::make_unique<component::Toggle>(), en);
    s.row = it;
    pos->owner = it;
    pos->role = "position";
    Group& og = overlays_subtab().group("##overlay." + s.id, 0);
    og.hidden_ = true;
    o->settings(og);
    for (auto& r : og.items_) r->searchable = false;   // (search can't open a right-click menu)
    s.options = og.items_.empty() ? nullptr : &og;
    Context& c = ctx();
    c.overlay_rows[it] = {s.opts.order, s.seq * 64};
    sort_overlay_rows(g);
    if (!c.first_frame) apply_language();   // registered after the language was applied
}

namespace detail {
overlay::Overlay* add_overlay(std::unique_ptr<overlay::Overlay> o, std::string_view id, std::string_view name, const overlay::Opts* opts, const void* type) {
    Context& c = ctx();
    std::string reg_id(id);
    for (auto& e : c.overlays) {
        if (slot(*e).id != reg_id) continue;
        if (slot(*e).type == type) return e.get();   // already registered
        IM_ASSERT(false && "overlay id already used by another kind of overlay");
        reg_id += ".2";   // release builds: register it under a distinct id instead
    }
    OverlaySlot& s = slot(*o);
    s.opts = opts ? *opts : o->defaults();
    s.type = type;
    s.seq = ++c.overlay_seq;
    Overlay* added = o.get();
    c.overlays.push_back(std::move(o));
    // drawing order: by order, then registration
    std::stable_sort(c.overlays.begin(), c.overlays.end(), [](const std::unique_ptr<Overlay>& a, const std::unique_ptr<Overlay>& b) { return slot(*a).opts.order < slot(*b).opts.order; });
    register_overlay(added, reg_id, name);
    return added;
}

overlay::Overlay* find_overlay(std::string_view id, const void* type) {
    for (auto& e : ctx().overlays)
        if (slot(*e).id == id && slot(*e).type == type) return e.get();
    return nullptr;
}
} // namespace detail

const char* overlay::Overlay::label() const { return slot_.row ? slot_.row->label.c_str() : slot_.name.c_str(); }

// The keybind list sits right after the watermark (in the overlay order and in Settings), however
// late it's registered, so it looks the same as when it was always there.
// Its order (10, right after the watermark) puts it in place however late it's registered.
static void register_keybind_list(bool late) {
    Context& c = ctx();
    if (c.keybinds_registered) return;
    c.keybinds_registered = true;
    size_t first_setting = c.settings.size();
    detail::add_overlay(std::make_unique<overlay::KeybindList>(), "keybinds", "Keybind list", nullptr, detail::overlay_type<overlay::KeybindList>());
    if (late) {
        std::vector<Setting*> fresh;
        for (size_t i = first_setting; i < c.settings.size(); i++) fresh.push_back(&c.settings[i]);
        config_load_late(fresh);
    }
}

// Anything for the keybind list to show: a keybind row (other than the menu key) or a value bind.
static bool app_has_binds() {
    Context& c = ctx();
    Setting* menu = c.menu_key.setting();
    for (Setting& s : c.settings) {
        if (s.kind == Kind::Key && &s != menu) return true;
        if (s.vb && !((std::string*)s.vb->ptr())->empty()) return true;
    }
    return false;
}

void overlays_init() {
    Context& c = ctx();
    c.overlays_sub_at = (int)c.settings_tab->subs_.size();
    if (c.opt.watermark) detail::add_overlay(std::make_unique<overlay::Watermark>(), "watermark", "Watermark", nullptr, detail::overlay_type<overlay::Watermark>());
    if (c.opt.keybind_list == KeybindListMode::Always) register_keybind_list(false);
}

void overlays_poll(bool late) {
    Context& c = ctx();
    if (c.keybinds_registered || c.opt.keybind_list != KeybindListMode::Auto) return;
    if (app_has_binds()) register_keybind_list(late);
}

// An anchored position: left / centre / right and top / middle / bottom of the display, the offset
// (design px) in from the anchored edges, so it lands in the same place at any resolution.
static ImVec2 anchored_pos(const OverlayOpts& o, ImVec2 disp, ImVec2 sz) {
    int col_ = 0, row_ = 0;
    switch (o.anchor) {
    case Anchor::None: case Anchor::TopLeft: break;
    case Anchor::Top: col_ = 1; break;
    case Anchor::TopRight: col_ = 2; break;
    case Anchor::Left: row_ = 1; break;
    case Anchor::Center: col_ = 1; row_ = 1; break;
    case Anchor::Right: col_ = 2; row_ = 1; break;
    case Anchor::BottomLeft: row_ = 2; break;
    case Anchor::Bottom: col_ = 1; row_ = 2; break;
    case Anchor::BottomRight: col_ = 2; row_ = 2; break;
    }
    ImVec2 off(dp(o.offset.x), dp(o.offset.y));
    float x = col_ == 0 ? off.x : col_ == 1 ? (disp.x - sz.x) * 0.5f + off.x : disp.x - sz.x - off.x;
    float y = row_ == 0 ? off.y : row_ == 1 ? (disp.y - sz.y) * 0.5f + off.y : disp.y - sz.y - off.y;
    return ImVec2(std::round(x), std::round(y));
}

// While dragging, widgets snap to a grid (either edge of the widget can land on a line) and to
// the screen's centre lines. The widget eases to its snapped spot.
static float grid() { return 16_dp; }

static float snap_axis(float raw, float size, float disp, float& guide) {
    float centre = disp * 0.5f, g = grid();
    if (std::fabs(raw + size * 0.5f - centre) < 10_dp) { guide = centre; return centre - size * 0.5f; }
    float lead = std::round(raw / g) * g;
    float trail = std::round((raw + size) / g) * g - size;
    float v = std::fabs(lead - raw) <= std::fabs(trail - raw) ? lead : trail;
    // keep a grid-aligned margin from the screen edges
    return clampf(v, g, std::max(g, disp - size - g));
}

static void draw_grid(ImDrawList* dl, ImVec2 disp, float t, float snap_t) {
    Context& c = ctx();
    const Theme& th = c.theme;
    float a = ease_out(t), g = grid();
    dl->AddRectFilled(ImVec2(0, 0), disp, col(ImVec4(0, 0, 0, 1), 0.38f * a));
    // cells, with heavier lines and little squares every 4 cells so you can count at a glance
    float minor = (0.05f + 0.05f * snap_t) * a, major = (0.10f + 0.10f * snap_t) * a;
    int i = 1;
    for (float x = g; x < disp.x; x += g, i++) dl->AddRectFilled(ImVec2(std::floor(x), 0), ImVec2(std::floor(x) + 1.f, disp.y), col(ImVec4(1, 1, 1, 1), i % 4 == 0 ? major : minor));
    i = 1;
    for (float y = g; y < disp.y; y += g, i++) dl->AddRectFilled(ImVec2(0, std::floor(y)), ImVec2(disp.x, std::floor(y) + 1.f), col(ImVec4(1, 1, 1, 1), i % 4 == 0 ? major : minor));
    float sq = 2_dp;
    for (float x = g * 4.f; x < disp.x; x += g * 4.f)
        for (float y = g * 4.f; y < disp.y; y += g * 4.f)
            dl->AddRectFilled(ImVec2(std::floor(x) - sq + 0.5f, std::floor(y) - sq + 0.5f), ImVec2(std::floor(x) + sq + 0.5f, std::floor(y) + sq + 0.5f), col(ImVec4(1, 1, 1, 1), (0.30f + 0.25f * snap_t) * a));
    // centre guides light up when a widget snaps to them
    float gx = anim(ImHashStr("tessera_guide_x"), c.snap_guides.x >= 0.f ? 1.f : 0.f, 20.f);
    float gy = anim(ImHashStr("tessera_guide_y"), c.snap_guides.y >= 0.f ? 1.f : 0.f, 20.f);
    float cx = std::floor(disp.x * 0.5f), cy = std::floor(disp.y * 0.5f);
    dl->AddRectFilled(ImVec2(cx, 0), ImVec2(cx + 1.f, disp.y), col(th.accent, (0.10f + 0.7f * gx) * a));
    dl->AddRectFilled(ImVec2(0, cy), ImVec2(disp.x, cy + 1.f), col(th.accent, (0.10f + 0.7f * gy) * a));
}

// "Hold Shift to snap" pill at the top of the screen while dragging
static void draw_drag_hint(ImDrawList* dl, ImVec2 disp, float t, float snap_t) {
    Context& c = ctx();
    const Theme& th = c.theme;
    float a = ease_out(t), ca = 1.f;
    push_panel_fade(a);
    const char* text = snap_t > 0.5f ? ui_text("ui.snapping") : ui_text("ui.hold_shift");
    const float h = 34_dp, fs = c.fs - 1_dp;
    float tw = text_w(c.body, fs, text);
    float w = std::round(14_dp + 16_dp + 8_dp + tw + 14_dp);
    Box pill = Box::at(ImVec2(std::round((disp.x - w) * 0.5f), std::round(18_dp - motion_px((1.f - a) * 8_dp))), ImVec2(w, h));
    draw_card(dl, pill.min, pill.max, 1.f, h * 0.5f);
    Box row = pill.inset(14_dp, 0.f);
    ImVec4 ic = mix(th.muted, th.accent_text, snap_t);
    icon_in(dl, row.take_left(16_dp, 8_dp), 15_dp, col(ic, ca), snap_t > 0.5f ? TS_ICON_MAGNET : TS_ICON_ARROW_BIG_UP);
    text_in(dl, c.body, fs, row, col(mix(th.text, th.accent_text, snap_t), ca), text);
    pop_fade();
}

// While dragging: an edge or the centre within a few pixels of another overlay's lines up with it
// (side by side with a small gap, or flush), per axis.
static ImVec2 snap_to_others(Overlay& self, ImVec2 want, ImVec2 sz) {
    Context& c = ctx();
    const float reach = 8_dp, gap = 8_dp;
    float best_x = reach, best_y = reach;
    ImVec2 p = want;
    for (auto& e : c.overlays) {
        OverlaySlot& o = slot(*e);
        if (e.get() == &self || o.alpha < 0.5f || o.size.x <= 0.f) continue;
        Box b(o.shown, o.shown + o.size);
        float xs[] = {b.min.x, b.max.x - sz.x, b.max.x + gap, b.min.x - gap - sz.x, b.center().x - sz.x * 0.5f};
        float ys[] = {b.min.y, b.max.y - sz.y, b.max.y + gap, b.min.y - gap - sz.y, b.center().y - sz.y * 0.5f};
        // only snap along an axis when the two are near each other on the other one
        bool near_y = want.y < b.max.y + reach * 4.f && want.y + sz.y > b.min.y - reach * 4.f;
        bool near_x = want.x < b.max.x + reach * 4.f && want.x + sz.x > b.min.x - reach * 4.f;
        if (near_y) for (float x : xs) if (std::fabs(x - want.x) < best_x) { best_x = std::fabs(x - want.x); p.x = x; }
        if (near_x) for (float y : ys) if (std::fabs(y - want.y) < best_y) { best_y = std::fabs(y - want.y); p.y = y; }
    }
    return p;
}

// The right-click menu of an overlay (menu open): its own options, then size, opacity, lock, reset
// and hide.
static void overlay_menu() {
    Context& c = ctx();
    if (!ui::begin_context_menu("##tessera_overlay_menu", 260.f)) return;
    Overlay* o = c.overlay_menu;
    bool alive = false;
    for (auto& e : c.overlays) if (e.get() == o) alive = true;
    if (!alive) { ui::end_context_menu(); return; }
    OverlaySlot& s = slot(*o);
    ui::menu_header(o->label(), nullptr);
    const float w = 244_dp;
    if (s.options) {
        for (const shell::RowView& r : s.options->rows()) {
            if (!r.visible()) continue;
            ImVec2 at = ImGui::GetCursorScreenPos() + ImVec2(8_dp, 0.f);
            float h = r.height(w - 16_dp);
            ImGui::SetCursorScreenPos(at);
            r.draw(w - 16_dp);
            ImGui::SetCursorScreenPos(ImVec2(at.x - 8_dp, at.y + h + 6_dp));
        }
        ImGui::Dummy(ImVec2(w, 1.f));
        ui::menu_separator();
    }
    ImGui::SetCursorScreenPos(ImGui::GetCursorScreenPos() + ImVec2(8_dp, 2_dp));
    ImGui::BeginGroup();
    int size = raw(s.scale), op = raw(s.opacity);
    ui::set_next_width(w - 16_dp);
    if (ui::slider(ui_text("ui.overlay_size"), &size, 50, 200, "%d%%")) s.scale.set(size);
    ui::set_next_width(w - 16_dp);
    if (ui::slider(ui_text("ui.overlay_opacity"), &op, 10, 100, "%d%%")) s.opacity.set(op);
    ImGui::EndGroup();
    ui::menu_separator();
    bool locked = raw(s.locked);
    if (s.opts.draggable && ui::menu_item(ui_text("ui.overlay_lock"), {.icon = TS_ICON_LOCK, .checked = locked, .keep_open = true})) s.locked.set(!locked);
    if (ui::menu_item(ui_text("ui.overlay_reset"), {.icon = TS_ICON_ROTATE_CCW})) {
        s.pos.set(ImVec2(-1, -1));
        s.scale.set(100);
        s.opacity.set(100);
    }
    if (ui::menu_item(ui_text("ui.overlay_hide"), {.icon = TS_ICON_EYE_OFF})) s.enabled.set(false);
    ui::end_context_menu();
}

void overlays_frame() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImVec2 disp = io.DisplaySize;
    bool editing = c.open && c.open_t > 0.5f;
    bool over_window = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive();

    if (c.dragging && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { fire_changed(slot(*c.dragging).pos.setting()); c.dragging = nullptr; }
    if (!editing || (c.dragging && !slot(*c.dragging).opts.draggable)) c.dragging = nullptr;
    ease_toward(c.grid_t, c.dragging ? 1.f : 0.f, anim_k(14.f), 0.001f);   // also drives the menu's fade (draw_menu)
    c.snap_guides = ImVec2(-1, -1);

    // positions first (so the grid can show guides), then the grid, then the widgets
    std::vector<ImVec2> target(c.overlays.size());
    for (size_t i = 0; i < c.overlays.size(); i++) {
        Overlay& o = *c.overlays[i];
        OverlaySlot& s = slot(o);
        ImVec2 sz = s.size.x > 0.f ? s.size : ImVec2(200_dp, 60_dp);
        ImVec2 room(std::max(0.f, disp.x - sz.x), std::max(0.f, disp.y - sz.y));
        ImVec2 n = raw(s.pos), p;
        if ((n.x < 0.f && n.y < 0.f) || !s.opts.draggable)   // not moved by the user (or can't be): its anchor or default
            p = s.opts.anchor != Anchor::None ? anchored_pos(s.opts, disp, sz) : o.default_pos(disp, sz);
        else p = ImVec2(n.x / 10000.f * room.x, n.y / 10000.f * room.y);
        if (c.dragging == &o) {
            ImVec2 want = io.MousePos - c.drag_offset;
            if (io.KeyShift) p = ImVec2(snap_axis(want.x, sz.x, disp.x, c.snap_guides.x), snap_axis(want.y, sz.y, disp.y, c.snap_guides.y));
            else if (io.KeyAlt) p = want;   // free move
            else p = snap_to_others(o, want, sz);   // lines up with the other overlays' edges
            raw(s.pos) = ImVec2(room.x > 0.f ? std::round(saturate(p.x / room.x) * 10000.f) : 0.f, room.y > 0.f ? std::round(saturate(p.y / room.y) * 10000.f) : 0.f);
        }
        p.x = clampf(p.x, 0.f, std::max(0.f, disp.x - sz.x));
        p.y = clampf(p.y, 0.f, std::max(0.f, disp.y - sz.y));
        target[i] = p;
    }
    float snap_t = anim(ImHashStr("tessera_snap"), c.dragging && io.KeyShift ? 1.f : 0.f, 18.f);
    if (c.grid_t > 0.01f) {
        draw_grid(dl, disp, c.grid_t, snap_t);
        draw_drag_hint(ImGui::GetForegroundDrawList(), disp, c.grid_t, snap_t);
    }

    Overlay* hovered = nullptr;
    float k = 1.f - std::exp(-40.f * c.dt);   // snaps settle quickly; the outline is drawn from the same position
    for (size_t i = 0; i < c.overlays.size(); i++) {
        Overlay& o = *c.overlays[i];
        OverlaySlot& s = slot(o);
        ease_toward(s.alpha, raw(s.enabled) ? 1.f : 0.f, anim_k(20.f));
        if (o.live() && raw(s.enabled)) keep_animating();   // live data: keep frames coming while it's shown
        if (s.shown.x < 0.f) s.shown = target[i];
        if ((c.dragging == &o && !io.KeyShift) || reduced_motion()) s.shown = target[i];
        else {
            s.shown = s.shown + (target[i] - s.shown) * k;
            if (ImLengthSqr(target[i] - s.shown) < 0.01f) s.shown = target[i];
            else keep_animating();
        }
        if (s.alpha < 0.01f) { s.shown = target[i]; continue; }
        ImVec2 p(std::round(s.shown.x), std::round(s.shown.y));
        // fade + a slight scale from the centre: the motion keeps card and content reading as one piece
        float e = ease_out(s.alpha);
        bool drag_target = editing && s.opts.draggable && !raw(s.locked);   // menu open: a draggable overlay is moved, not used
        // its size (Settings' overlay size x its own) through the units everything is drawn in, so
        // text is rasterised at the new size rather than stretched
        float own_scale = clampf((float)raw(s.scale) / 100.f, 0.5f, 2.f) * (c.overlay_scale.setting() ? clampf((float)raw(c.overlay_scale) / 100.f, 0.5f, 2.f) : 1.f);
        const float saved_dp = g_dp, saved_round = g_round, saved_fs = c.fs;
        if (own_scale != 1.f) { g_dp *= own_scale; g_round *= own_scale; c.fs = std::round(c.fs * own_scale * 2.f) * 0.5f; }
        c.overlay_own_opacity = clampf((float)raw(s.opacity) / 100.f, 0.1f, 1.f);
        if (c.body) ImGui::PushFont(c.body, c.fs);
        overlay::Ctx cx;
        cx.pos = p;
        cx.fade = e;
        cx.interactive = s.opts.interactive;
        ImDrawList* odl;
        if (s.opts.interactive) {
            // its own borderless window exactly over it, so ImGui items in it take clicks; kept just
            // behind the menu. While it's a drag target (or fading out) it ignores input.
            char name[96];
            snprintf(name, sizeof name, "##tsov_%s", s.id.c_str());
            ImGui::SetNextWindowPos(p);
            ImGui::SetNextWindowSize(ImVec2(std::max(s.size.x, 1.f), std::max(s.size.y, 1.f)));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
            if (drag_target || !raw(s.enabled)) flags |= ImGuiWindowFlags_NoInputs;
            ImGui::Begin(name, nullptr, flags);
            if (ImGuiWindow* menu = ImGui::FindWindowByName("##tessera")) ImGui::BringWindowToDisplayBehind(ImGui::GetCurrentWindow(), menu);
            odl = ImGui::GetWindowDrawList();
            odl->PushClipRectFullScreen();   // shadows reach outside the window
            ImGui::SetCursorScreenPos(p);
            cx.dl = odl;
            push_panel_fade(e);   // the fade goes through the style alpha (uniformly, see style_alpha_for)
            c.in_overlay = true;
            s.size = o.draw(cx);
            c.in_overlay = false;
            pop_fade();
            odl->PopClipRect();
            ImGui::End();
            ImGui::PopStyleVar(3);
        } else {
            // the lifted widget draws above everything, menu included
            odl = c.dragging == &o ? ImGui::GetForegroundDrawList() : dl;
            int vtx0 = odl->VtxBuffer.Size;
            cx.dl = odl;
            push_panel_fade(e);
            c.in_overlay = true;
            s.size = o.draw(cx);
            c.in_overlay = false;
            pop_fade();
            float sc = reduced_motion() ? 1.f : 0.94f + 0.06f * e;   // (interactive ones don't scale: their items must stay under the mouse)
            if (sc < 0.999f) scale_verts(odl, vtx0, p + s.size * 0.5f, sc, false);
        }
        ImGui::PopFont();
        g_dp = saved_dp; g_round = saved_round; c.fs = saved_fs;
        c.overlay_own_opacity = 1.f;
        bool over = editing && s.opts.listed && !over_window && ImGui::IsMouseHoveringRect(p, p + s.size, false);
        if (over && ImGui::IsMouseClicked(ImGuiMouseButton_Right)) { c.overlay_menu = &o; ui::open_context_menu("##tessera_overlay_menu"); }
        if (over && raw(s.locked) && !popups_visible()) tip(true, &o, ui_text("ui.overlay_locked"));
        bool hov = drag_target && !over_window && ImGui::IsMouseHoveringRect(p, p + s.size, false);
        if (hov) hovered = &o;
        if (s.opts.draggable) {
            float hl = anim(ImHashStr(s.id.c_str()), (hov || c.dragging == &o) ? 1.f : 0.f, 16.f);
            if (hl > 0.01f) stroke_rect(odl, p - ImVec2(3_dp, 3_dp), p + s.size + ImVec2(3_dp, 3_dp), col(c.theme.accent, 0.8f * hl), 12_rd, 1.5_dp);
            tip(hov && !c.dragging && !popups_visible(), &o, ui_text("ui.drag_to_move"));
        }
    }
    if (hovered && !c.dragging && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        c.dragging = hovered;
        c.drag_offset = io.MousePos - slot(*hovered).shown;
    }
    if (hovered || c.dragging) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    c.overlay_hovered = hovered != nullptr;
    overlay_menu();
}

} // namespace ts
