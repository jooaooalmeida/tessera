// Tessera overlay widgets (watermark, graph, keybinds, spectators, custom) and notifications.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <ctime>

namespace ts {


static void card(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha, float rounding) { draw_card(dl, a, b, alpha, rounding); }

// ---------------------------------------------------------------------------------------------
// Row animation shared by lists
// ---------------------------------------------------------------------------------------------
RowAnim::Row* RowAnim::find(const std::string& key) {
    for (auto& r : rows) if (r.key == key) return &r;
    return nullptr;
}

void RowAnim::update(const std::vector<std::string>& keys) {
    for (auto& r : rows) r.alive = false;
    for (size_t i = 0; i < keys.size(); i++) {
        if (Row* r = find(keys[i])) { r->alive = true; r->order = (int)i; }
        else { Row n; n.key = keys[i]; n.order = (int)i; rows.push_back(n); }
    }
    int frame = ImGui::GetFrameCount();
    if (frame - last_frame > 1) {   // was hidden: show the current state as-is
        rows.erase(std::remove_if(rows.begin(), rows.end(), [](const Row& r) { return !r.alive; }), rows.end());
        for (auto& r : rows) r.t = 1.f;
        empty_t = keys.empty() ? 1.f : 0.f;
    }
    last_frame = frame;
    float k = anim_k(20.f);
    for (auto& r : rows) ease_toward(r.t, r.alive ? 1.f : 0.f, k, 0.003f);
    rows.erase(std::remove_if(rows.begin(), rows.end(), [](const Row& r) { return !r.alive && r.t < 0.01f; }), rows.end());
    // live rows keep the caller's order; leaving rows stay where they were
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.order < b.order; });
    ease_toward(empty_t, keys.empty() ? 1.f : 0.f, k, 0.003f);
}

// header shared by list overlays: icon, title, count badge, divider
static void list_header(ImDrawList* dl, ImVec2 p, float w, float head, const char* icon, const char* title, int count, float a) {
    Context& c = ctx();
    Box header = Box::at(p, ImVec2(w, head)).inset(14_dp, 0.f);
    char n[8];
    snprintf(n, sizeof n, "%d", count);
    float cw = std::max(18_dp, std::round(text_w(c.body, c.fs - 2.5_dp, n) + 12_dp));
    Box badge = header.take_right(cw, 8_dp).right(cw, 18_dp);
    dl->AddRectFilled(badge.min, badge.max, col(T().raised, a), 9_dp);
    text_in(dl, c.body, c.fs - 2.5_dp, badge, col(T().muted, a), n, AlignCenter);
    icon_in(dl, header.take_left(16_dp, 8_dp), 15_dp, col(T().accent_text, a), icon);
    text_in(dl, c.bold, c.fs - 0.5_dp, header, col(T().text, a), title);
    dl->AddLine(ImVec2(p.x + 12_dp, p.y + head - 0.5f), ImVec2(p.x + w - 12_dp, p.y + head - 0.5f), col(T().border, a));
}

// ---------------------------------------------------------------------------------------------
// Watermark: logo, title, then segments (user, fps, ping, clock)
// ---------------------------------------------------------------------------------------------
ImVec2 Watermark::draw(ImDrawList* dl, ImVec2 p, float a) {
    Context& c = ctx();
    struct Seg { const char* icon; std::string text; ImVec4 color; };
    std::vector<Seg> segs;
    if (c.watermark_fn) for (auto& s : c.watermark_fn()) segs.push_back({nullptr, s, T().muted});
    else {
        char fps[32], clock[16];
        snprintf(fps, sizeof fps, "%.0f fps", ImGui::GetIO().Framerate);
        std::time_t now = std::time(nullptr);
        std::strftime(clock, sizeof clock, "%H:%M", std::localtime(&now));
        segs.push_back({TS_ICON_USER, c.user_name, T().muted});
        segs.push_back({TS_ICON_ACTIVITY, fps, T().muted});
        if (c.ping_fn) {
            float ms = c.ping_fn();
            if (ms >= 0.f) {
                char ping[32];
                snprintf(ping, sizeof ping, "%.0f ms", ms);
                // green / amber / red, softened so it reads as information rather than an alert
                ImVec4 pc = ms < 60.f ? T().success : ms < 120.f ? T().warning : T().danger;
                segs.push_back({TS_ICON_WIFI, ping, mix(T().muted, pc, 0.85f)});
            }
        }
        segs.push_back({TS_ICON_CLOCK, clock, T().muted});
    }
    const float h = 34_dp, fs = c.fs - 0.5_dp, logo_s = 20_dp, gap = 12_dp, iw = 13_dp, igap = 6_dp;
    float title_w = text_w(c.bold, fs, c.opt.title.c_str());
    float w = gap + logo_s + 8_dp + title_w + gap;
    for (auto& s : segs) w += 1.f + gap + (s.icon ? iw + igap : 0.f) + text_w(c.body, fs, s.text.c_str()) + gap;
    w = std::round(w);
    Box row = Box::at(p, ImVec2(w, h));
    card(dl, row.min, row.max, a, 9_dp);
    row = row.inset(gap, 0.f);
    Box logo = row.take_left(logo_s, 8_dp).left(logo_s, logo_s);
    dl->AddRectFilled(logo.min, logo.max, col(T().accent, a), 6_dp);
    icon_in(dl, logo, 12_dp, col(T().on_accent, a), c.opt.logo_icon);
    text_in(dl, c.bold, fs, row.take_left(title_w, gap), col(T().text, a), c.opt.title.c_str());
    for (auto& s : segs) {
        Box div = row.take_left(1.f, gap);
        dl->AddRectFilled(ImVec2(div.min.x, p.y + 11_dp), ImVec2(div.min.x + 1.f, p.y + h - 11_dp), col(T().border, a));
        if (s.icon) icon_in(dl, row.take_left(iw, igap), 13_dp, col(s.color, a * 0.85f), s.icon);
        text_in(dl, c.body, fs, row.take_left(text_w(c.body, fs, s.text.c_str()), gap), col(s.color, a), s.text.c_str());
    }
    return ImVec2(w, h);
}

// ---------------------------------------------------------------------------------------------
// Keybind list: toggles with a key, standalone keybinds and value binds
// ---------------------------------------------------------------------------------------------
static void collect_binds(std::vector<BindRow>& out) {
    Context& c = ctx();
    char kb[48];
    for (auto& tab : c.tabs)
        for (auto& sub : tab->subs_)
            for (auto& g : sub->groups_)
                for (auto& it : g->items_) {
                    if (it->bind && (it->s->kind != Kind::Bool || it->s->stored().b) && ((Keybind*)it->bind->ptr())->key != ImGuiKey_None) {
                        key_label(*(Keybind*)it->bind->ptr(), kb, sizeof kb);
                        out.push_back({it->bind->path, it->label, kb, detail::active(it->s)});
                    } else if (it->s && it->s->kind == Kind::Key && it->s != c.menu_key.setting() && ((Keybind*)it->s->ptr())->key != ImGuiKey_None) {
                        key_label(*(Keybind*)it->s->ptr(), kb, sizeof kb);
                        out.push_back({it->s->path, it->label, kb, detail::active(it->s)});
                    }
                    if (it->s && it->s->vb) {
                        for (size_t i = 0; i < it->s->vbinds.size(); i++) {
                            const ValueBind& b = it->s->vbinds[i];
                            if (b.key.key == ImGuiKey_None) continue;
                            key_label(b.key, kb, sizeof kb);
                            std::string label = it->label;
                            if (b.action != VB_Cycle) label += "  " + format_value(*it, b.value);
                            out.push_back({it->s->path + "#" + std::to_string(i), label, kb, b.active});
                        }
                    }
                }
}

ImVec2 KeybindList::draw(ImDrawList* dl, ImVec2 p, float a) {
    Context& c = ctx();
    std::vector<BindRow> binds;
    collect_binds(binds);
    bool any_bound = !binds.empty();
    // by default only what's in effect right now; rows slide in and out as keys activate
    if (!show_all.valid() || !raw(show_all)) binds.erase(std::remove_if(binds.begin(), binds.end(), [](const BindRow& b) { return !b.on; }), binds.end());
    std::vector<std::string> keys;
    for (auto& b : binds) keys.push_back(b.key);
    anim.update(keys);
    for (auto& b : binds) last[b.key] = b;

    const float w = 232_dp, head = 38_dp, row = 28_dp;
    float rows_h = row * ease_out(anim.empty_t);
    for (auto& r : anim.rows) rows_h += row * ease_out(r.t);
    float h = std::round(head + rows_h + 8_dp);
    card(dl, p, p + ImVec2(w, h), a, 10_dp);
    list_header(dl, p, w, head, TS_ICON_KEYBOARD, ui_text("ui.keybinds"), (int)binds.size(), a);

    dl->PushClipRect(p + ImVec2(0, head), p + ImVec2(w, h - 2_dp), true);
    float y = p.y + head + 4_dp;
    if (anim.empty_t > 0.01f) {
        float ea = a * ease_out(anim.empty_t);
        text_in(dl, c.body, c.fs - 1_dp, Box(ImVec2(p.x + 14_dp, y), ImVec2(p.x + w - 14_dp, y + row)), col(T().faint, ea), any_bound ? ui_text("ui.no_active_binds") : ui_text("ui.nothing_bound"));
        y += row * ease_out(anim.empty_t);
    }
    for (auto& r : anim.rows) {
        const BindRow& b = last[r.key];
        float et = ease_out(r.t);
        float ra = a * et;
        float slide = motion_px((1.f - et) * 10_dp);
        float on = ts::anim(ImHashStr(r.key.c_str()), b.on ? 1.f : 0.f, 14.f);
        float ry = y - row * (1.f - et) * 0.5f;   // rows grow from their centre
        float cy = ry + row * 0.5f;
        dl->AddCircleFilled(ImVec2(p.x + 18_dp + slide, cy), 3_dp, col(mix(T().faint, T().accent, on), ra));
        if (on > 0.01f) dl->AddCircleFilled(ImVec2(p.x + 18_dp + slide, cy), 3_dp + 3_dp * on, col(T().accent, ra * 0.18f * on));
        Box line(ImVec2(p.x + 30_dp + slide, ry), ImVec2(p.x + w - 14_dp + slide, ry + row));
        float kw = std::round(text_w(c.body, c.fs - 2.5_dp, b.chip.c_str()) + 12_dp);
        Box chip = line.take_right(kw, 8_dp).right(kw, 18_dp);
        dl->AddRectFilled(chip.min, chip.max, col(mix(T().raised, T().accent, on * 0.18f), ra), 5_dp);
        text_in(dl, c.body, c.fs - 2.5_dp, chip, col(mix(T().muted, T().accent_text, on), ra), b.chip.c_str(), AlignCenter);
        text_in(dl, c.body, c.fs - 1_dp, line, col(mix(T().muted, T().text, on), ra), b.label.c_str());
        y += row * et;
    }
    dl->PopClipRect();
    for (auto it = last.begin(); it != last.end();) it = anim.find(it->first) ? std::next(it) : last.erase(it);
    return ImVec2(w, h);
}

ImVec2 KeybindList::default_pos(ImVec2 display, ImVec2 size) const { (void)size; return ImVec2(16_dp, display.y * 0.35f); }

// ---------------------------------------------------------------------------------------------
// Spectators
// ---------------------------------------------------------------------------------------------
ImVec2 SpectatorList::draw(ImDrawList* dl, ImVec2 p, float a) {
    Context& c = ctx();
    std::vector<Spectator> now = fn ? fn() : std::vector<Spectator>();
    std::vector<std::string> keys;
    for (auto& s : now) { keys.push_back(s.name); last[s.name] = s; }
    anim.update(keys);

    const float w = 232_dp, head = 38_dp, row = 30_dp;
    float rows_h = row * ease_out(anim.empty_t);
    for (auto& r : anim.rows) rows_h += row * ease_out(r.t);
    float h = std::round(head + rows_h + 8_dp);
    card(dl, p, p + ImVec2(w, h), a, 10_dp);
    list_header(dl, p, w, head, TS_ICON_EYE, ui_text("ui.spectators"), (int)now.size(), a);

    dl->PushClipRect(p + ImVec2(0, head), p + ImVec2(w, h - 2_dp), true);
    float y = p.y + head + 4_dp;
    if (anim.empty_t > 0.01f) {
        float ea = a * ease_out(anim.empty_t);
        text_in(dl, c.body, c.fs - 1_dp, Box(ImVec2(p.x + 14_dp, y), ImVec2(p.x + w - 14_dp, y + row)), col(T().faint, ea), ui_text("ui.nobody_watching"));
        y += row * ease_out(anim.empty_t);
    }
    for (auto& r : anim.rows) {
        const Spectator& s = last[r.key];
        float et = ease_out(r.t);
        float ra = a * et;
        float slide = motion_px((1.f - et) * 10_dp);
        float ry = y - row * (1.f - et) * 0.5f;
        Box line(ImVec2(p.x + 12_dp + slide, ry), ImVec2(p.x + w - 14_dp + slide, ry + row));
        Box av = line.take_left(20_dp, 8_dp).left(20_dp, 20_dp);
        initials_disc(dl, av.center(), 10_dp, s.name, mix(T().raised, T().accent, 0.2f), T().accent_text, ra);
        if (!s.detail.empty()) {
            float dw = std::round(text_w(c.body, c.fs - 2.5_dp, s.detail.c_str()) + 12_dp);
            Box chip = line.take_right(dw, 8_dp).right(dw, 18_dp);
            dl->AddRectFilled(chip.min, chip.max, col(T().raised, ra), 5_dp);
            text_in(dl, c.body, c.fs - 2.5_dp, chip, col(T().muted, ra), s.detail.c_str(), AlignCenter);
        }
        text_in(dl, c.body, c.fs - 1_dp, line, col(T().text, ra), s.name.c_str());
        y += row * et;
    }
    dl->PopClipRect();
    for (auto it = last.begin(); it != last.end();) it = anim.find(it->first) ? std::next(it) : last.erase(it);
    return ImVec2(w, h);
}

ImVec2 SpectatorList::default_pos(ImVec2 display, ImVec2 size) const { return ImVec2(display.x - size.x - 16_dp, display.y * 0.35f); }

// ---------------------------------------------------------------------------------------------
// Graph
// ---------------------------------------------------------------------------------------------
void Graph::push(float v) {
    if (samples.empty()) return;
    samples[head] = v;
    head = (head + 1) % (int)samples.size();
    count = std::min(count + 1, (int)samples.size());
}

ImVec2 Graph::default_pos(ImVec2 display, ImVec2 sz) const { return ImVec2((display.x - sz.x) * 0.5f, display.y - sz.y - 28_dp); }

ImVec2 Graph::draw(ImDrawList* dl, ImVec2 p, float a) {
    Context& c = ctx();
    ImVec2 sz(dp(size.x), dp(size.y));
    ImVec2 b = p + sz;
    card(dl, p, b, a, 10_dp);
    int n = (int)samples.size();
    float cur = count ? samples[(head - 1 + n) % n] : 0.f;

    // title, value and unit share one baseline
    char val[32];
    snprintf(val, sizeof val, fmt, cur);
    float base = std::round(p.y + 14_dp + cap_height(c.bold, c.fs + 2_dp));
    float uw = unit.empty() ? 0.f : text_w(c.body, c.fs - 2_dp, unit.c_str()) + 4_dp;
    float vw = text_w(c.bold, c.fs + 2_dp, val);
    text_on_baseline(dl, c.body, c.fs - 1.5_dp, p.x + 14_dp, base, col(T().muted, a), title.c_str());
    text_on_baseline(dl, c.bold, c.fs + 2_dp, b.x - 14_dp - uw - vw, base, col(T().text, a), val);
    if (!unit.empty()) text_on_baseline(dl, c.body, c.fs - 2_dp, b.x - 14_dp - uw + 4_dp, base, col(T().faint, a), unit.c_str());

    // auto range eases so the curve doesn't jump
    float hi = max, lo = min;
    if (max <= min) {
        float m = 1e-3f;
        for (int i = 0; i < count; i++) m = std::max(m, samples[(head - count + i + n) % n]);
        float target = m * 1.15f;
        shown_max += (target - shown_max) * (1.f - std::exp(-4.f * c.dt));
        hi = shown_max;
    }
    ImVec2 pa(p.x + 14_dp, p.y + 38_dp), pb(b.x - 14_dp, b.y - 12_dp);
    for (int i = 1; i <= 2; i++) {
        float gy = std::floor(pa.y + (pb.y - pa.y) * i / 3.f) + 0.5f;
        for (float x = pa.x; x < pb.x; x += 6_dp) dl->AddLine(ImVec2(x, gy), ImVec2(std::min(x + 2_dp, pb.x), gy), col(T().border, a));
    }
    if (count < 2) return sz;

    std::vector<ImVec2> pts((size_t)count);
    for (int i = 0; i < count; i++) {
        float v = samples[(head - count + i + n) % n];
        float t = saturate((v - lo) / std::max(1e-6f, hi - lo));
        pts[i] = ImVec2(pa.x + (pb.x - pa.x) * (float)(i + (n - count)) / (float)(n - 1), pb.y - (pb.y - pa.y) * t);
    }
    // gradient fill under the line
    ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
    ImU32 bot = col(T().accent, 0.f);
    dl->PrimReserve((count - 1) * 6, (count - 1) * 4);
    for (int i = 0; i < count - 1; i++) {
        ImDrawIdx idx = (ImDrawIdx)dl->_VtxCurrentIdx;
        float t0 = (pb.y - pts[i].y) / (pb.y - pa.y), t1 = (pb.y - pts[i + 1].y) / (pb.y - pa.y);
        ImU32 c0 = col(T().accent, a * 0.28f * t0 + 0.02f * a), c1 = col(T().accent, a * 0.28f * t1 + 0.02f * a);
        dl->PrimWriteVtx(pts[i], uv, c0);
        dl->PrimWriteVtx(pts[i + 1], uv, c1);
        dl->PrimWriteVtx(ImVec2(pts[i + 1].x, pb.y), uv, bot);
        dl->PrimWriteVtx(ImVec2(pts[i].x, pb.y), uv, bot);
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 1)); dl->PrimWriteIdx((ImDrawIdx)(idx + 2));
        dl->PrimWriteIdx(idx); dl->PrimWriteIdx((ImDrawIdx)(idx + 2)); dl->PrimWriteIdx((ImDrawIdx)(idx + 3));
    }
    polyline(dl, pts.data(), count, col(T().accent, a), 1.75_dp);
    dl->AddCircleFilled(pts.back(), 3_dp, col(T().accent, a));
    dl->AddCircleFilled(pts.back(), 6_dp, col(T().accent, a * 0.2f));
    return sz;
}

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
    g.text("Open the menu and drag any widget to move it. Hold Shift while dragging to snap it to the grid.");
    g.button("Reset positions", [] {
        for (auto& o : ctx().overlays) o->pos.set(ImVec2(-1, -1));
    }, TS_ICON_ROTATE_CCW);
    return sub;
}

static Group* overlays_group() { return &overlays_subtab().group("Widgets", 0); }

static void register_overlay(Overlay* o, std::string_view id, std::string_view name, bool enabled, bool listed = true) {
    o->id = std::string(id);
    o->name = std::string(name);
    Setting* en = make_setting("overlays." + o->id + ".enabled", Kind::Bool);
    en->cur.b = en->def.b = enabled;
    if (!listed) { en->transient = true; en->history = false; }   // the host's to show and hide
    // where it sits, as a fraction of the free space (x10000), so a resolution change keeps it in
    // the same place relative to the screen: right-edge widgets stay on the right edge, centred stay centred
    Setting* pos = make_setting("overlays." + o->id + ".anchor", Kind::Vec2);
    pos->cur.v = pos->def.v = ImVec2(-1, -1);
    pos->local = true;
    o->enabled = Var<bool>(en);
    o->pos = Var<ImVec2>(pos);
    o->alpha_ = enabled ? 1.f : 0.f;
    o->opts.listed = listed;
    if (!listed) return;
    // a toggle for it in Settings > Overlays
    Row* it = add_row_for(overlays_group(), id, name, std::make_unique<component::Toggle>(), en);
    pos->owner = it;
    pos->role = "position";
    if (!ctx().first_frame) apply_language();   // registered after the language was applied
}

// The keybind list sits right after the watermark (in the overlay order and in Settings), however
// late it's registered, so it looks the same as when it was always there.
static void register_keybind_list(bool late) {
    Context& c = ctx();
    if (c.keybinds_registered) return;
    c.keybinds_registered = true;
    size_t first_setting = c.settings.size();
    Group* g = overlays_group();
    size_t first_item = g->items_.size();
    auto* kb = new KeybindList();
    register_overlay(kb, "keybinds", "Keybind list", false);
    Var<bool> kb_on = kb->enabled;
    kb->show_all = g->toggle("keybinds_all", "Show inactive binds", false).local()
        .tooltip("List every bound key, not just the ones in effect. Handy while you learn your binds.")
        .visible_if([kb_on] { return raw(kb_on); });
    size_t at = 0;
    for (size_t i = 0; i < c.overlays.size(); i++) if (c.overlays[i]->id == "watermark") at = i + 1;
    c.overlays.emplace(c.overlays.begin() + (std::ptrdiff_t)at, kb);
    size_t item_at = 0;
    for (size_t i = 0; i < first_item; i++) if (g->items_[i]->id == "watermark") item_at = i + 1;
    std::rotate(g->items_.begin() + (std::ptrdiff_t)item_at, g->items_.begin() + (std::ptrdiff_t)first_item, g->items_.end());
    if (late) {
        std::vector<Setting*> fresh;
        for (size_t i = first_setting; i < c.settings.size(); i++) fresh.push_back(&c.settings[i]);
        config_load_late(fresh);
    }
    if (!c.first_frame) apply_language();
}

// Anything for the keybind list to show: a key slot on a toggle, a keybind row (other than the
// menu key) or a value bind.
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
    if (c.opt.watermark) {
        auto* wm = new Watermark();
        register_overlay(wm, "watermark", "Watermark", true);
        c.overlays.emplace_back(wm);
    }
    if (c.opt.keybind_list == KeybindListMode::Always) register_keybind_list(false);
}

void overlays_poll(bool late) {
    Context& c = ctx();
    if (c.keybinds_registered || c.opt.keybind_list != KeybindListMode::Auto) return;
    if (app_has_binds()) register_keybind_list(late);
}

Graph& overlay::graph(std::string_view id, std::string_view title, std::string_view unit, float mn, float mx, int n) {
    Context& c = ctx();
    std::string reg_id(id);
    for (auto& o : c.overlays) {
        if (o->id != reg_id) continue;
        if (Graph* g = dynamic_cast<Graph*>(o.get())) return *g;
        IM_ASSERT(false && "overlay id already used by another kind of overlay");
        reg_id += ".graph";   // release builds: register it under a distinct id instead
    }
    auto* g = new Graph();
    g->title = g->title_src = std::string(title);
    g->unit = g->unit_src = std::string(unit);
    g->min = mn;
    g->max = mx;
    g->samples.assign((size_t)std::max(2, n), 0.f);
    register_overlay(g, reg_id, title, true);
    c.overlays.emplace_back(g);
    return *g;
}

Overlay& overlay::custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2, float)> fn, bool enabled) {
    Context& c = ctx();
    std::string reg_id(id);
    for (auto& e : c.overlays) {
        if (e->id != reg_id) continue;
        if (auto* co = dynamic_cast<CustomOverlay*>(e.get())) { co->fn = std::move(fn); return *co; }   // same id: replace its drawing
        IM_ASSERT(false && "overlay id already used by another kind of overlay");
        reg_id += ".custom";
    }
    auto* o = new CustomOverlay();
    o->fn = std::move(fn);
    register_overlay(o, reg_id, name, enabled);
    c.overlays.emplace_back(o);
    return *o;
}

Overlay& overlay::custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2, float)> fn, const OverlayOpts& opts) {
    Context& c = ctx();
    std::string reg_id(id);
    for (auto& e : c.overlays) {
        if (e->id != reg_id) continue;
        if (auto* co = dynamic_cast<CustomOverlay*>(e.get())) {   // same id: replace its drawing and options
            co->fn = std::move(fn);
            co->style_fade = true;
            bool listed = co->opts.listed;
            co->opts = opts;
            co->opts.listed = listed;   // fixed at registration
            return *co;
        }
        IM_ASSERT(false && "overlay id already used by another kind of overlay");
        reg_id += ".custom";
    }
    auto* o = new CustomOverlay();
    o->fn = std::move(fn);
    o->style_fade = true;
    o->opts = opts;
    register_overlay(o, reg_id, name, opts.visible, opts.listed);
    c.overlays.emplace_back(o);
    return *o;
}

Overlay& overlay::spectators(std::function<std::vector<Spectator>()> fn, bool enabled) {
    Context& c = ctx();
    for (auto& o : c.overlays)
        if (auto* sl = dynamic_cast<SpectatorList*>(o.get())) { sl->fn = std::move(fn); return *sl; }
    auto* s = new SpectatorList();
    s->fn = std::move(fn);
    std::string reg_id = "spectators";
    for (auto& o : c.overlays) if (o->id == reg_id) { IM_ASSERT(false && "overlay id already used by another kind of overlay"); reg_id += ".list"; }
    register_overlay(s, reg_id, "Spectators", enabled);
    c.overlays.emplace_back(s);
    return *s;
}

void overlay::watermark_segments(std::function<std::vector<std::string>()> fn) { ctx().watermark_fn = std::move(fn); }
void overlay::watermark_ping(std::function<float()> fn) { ctx().ping_fn = std::move(fn); }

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

void overlays_frame() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    ImVec2 disp = io.DisplaySize;
    bool editing = c.open && c.open_t > 0.5f;
    bool over_window = ImGui::IsWindowHovered(ImGuiHoveredFlags_AnyWindow) || ImGui::IsAnyItemActive();

    if (c.dragging && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) { fire_changed(c.dragging->pos.setting()); c.dragging = nullptr; }
    if (!editing || (c.dragging && !c.dragging->opts.draggable)) c.dragging = nullptr;
    ease_toward(c.grid_t, c.dragging ? 1.f : 0.f, anim_k(14.f), 0.001f);   // also drives the menu's fade (draw_menu)
    c.snap_guides = ImVec2(-1, -1);

    // positions first (so the grid can show guides), then the grid, then the widgets
    std::vector<ImVec2> target(c.overlays.size());
    for (size_t i = 0; i < c.overlays.size(); i++) {
        Overlay& o = *c.overlays[i];
        ImVec2 sz = o.size_.x > 0.f ? o.size_ : ImVec2(200_dp, 60_dp);
        ImVec2 room(std::max(0.f, disp.x - sz.x), std::max(0.f, disp.y - sz.y));
        ImVec2 n = raw(o.pos), p;
        if ((n.x < 0.f && n.y < 0.f) || !o.opts.draggable)   // not moved by the user (or can't be): its anchor or default
            p = o.opts.anchor != Anchor::None ? anchored_pos(o.opts, disp, sz) : o.default_pos(disp, sz);
        else p = ImVec2(n.x / 10000.f * room.x, n.y / 10000.f * room.y);
        if (c.dragging == &o) {
            ImVec2 want = io.MousePos - c.drag_offset;
            if (io.KeyShift) p = ImVec2(snap_axis(want.x, sz.x, disp.x, c.snap_guides.x), snap_axis(want.y, sz.y, disp.y, c.snap_guides.y));
            else p = want;   // free move; Shift snaps
            raw(o.pos) = ImVec2(room.x > 0.f ? std::round(saturate(p.x / room.x) * 10000.f) : 0.f, room.y > 0.f ? std::round(saturate(p.y / room.y) * 10000.f) : 0.f);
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
        ease_toward(o.alpha_, raw(o.enabled) ? 1.f : 0.f, anim_k(20.f));
        if (o.shown_.x < 0.f) o.shown_ = target[i];
        if ((c.dragging == &o && !io.KeyShift) || reduced_motion()) o.shown_ = target[i];
        else {
            o.shown_ = o.shown_ + (target[i] - o.shown_) * k;
            if (ImLengthSqr(target[i] - o.shown_) < 0.01f) o.shown_ = target[i];
            else keep_animating();
        }
        if (o.alpha_ < 0.01f) { o.shown_ = target[i]; continue; }
        ImVec2 p(std::round(o.shown_.x), std::round(o.shown_.y));
        // fade + a slight scale from the centre: the motion keeps card and content reading as one piece
        float e = ease_out(o.alpha_);
        // built-in overlays fade through the style alpha (uniformly, see style_alpha_for); others get it as `alpha`
        bool styled = o.fades_with_style();
        bool drag_target = editing && o.opts.draggable;   // menu open: a draggable overlay is moved, not used
        ImDrawList* odl;
        if (o.opts.interactive) {
            // its own borderless window exactly over it, so ImGui items in it take clicks; kept just
            // behind the menu. While it's a drag target (or fading out) it ignores input.
            char name[96];
            snprintf(name, sizeof name, "##tsov_%s", o.id.c_str());
            ImGui::SetNextWindowPos(p);
            ImGui::SetNextWindowSize(ImVec2(std::max(o.size_.x, 1.f), std::max(o.size_.y, 1.f)));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
            ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
            ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1, 1));
            ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoScrollWithMouse;
            if (drag_target || !raw(o.enabled)) flags |= ImGuiWindowFlags_NoInputs;
            ImGui::Begin(name, nullptr, flags);
            if (ImGuiWindow* menu = ImGui::FindWindowByName("##tessera")) ImGui::BringWindowToDisplayBehind(ImGui::GetCurrentWindow(), menu);
            odl = ImGui::GetWindowDrawList();
            odl->PushClipRectFullScreen();   // shadows reach outside the window
            ImGui::SetCursorScreenPos(p);
            if (styled) push_panel_fade(e);
            o.size_ = o.draw(odl, p, styled ? 1.f : e);
            if (styled) pop_fade();
            odl->PopClipRect();
            ImGui::End();
            ImGui::PopStyleVar(3);
        } else {
            // the lifted widget draws above everything, menu included
            odl = c.dragging == &o ? ImGui::GetForegroundDrawList() : dl;
            int vtx0 = odl->VtxBuffer.Size;
            if (styled) push_panel_fade(e);
            o.size_ = o.draw(odl, p, styled ? 1.f : e);
            if (styled) pop_fade();
            float sc = reduced_motion() ? 1.f : 0.94f + 0.06f * e;   // (interactive ones don't scale: their items must stay under the mouse)
            if (sc < 0.999f) scale_verts(odl, vtx0, p + o.size_ * 0.5f, sc, false);
        }
        bool hov = drag_target && !over_window && ImGui::IsMouseHoveringRect(p, p + o.size_, false);
        if (hov) hovered = &o;
        if (o.opts.draggable) {
            float hl = anim(ImHashStr(o.id.c_str()), (hov || c.dragging == &o) ? 1.f : 0.f, 16.f);
            if (hl > 0.01f) stroke_rect(odl, p - ImVec2(3_dp, 3_dp), p + o.size_ + ImVec2(3_dp, 3_dp), col(c.theme.accent, 0.8f * hl), 12_dp, 1.5_dp);
            tip(hov && !c.dragging, &o, ui_text("ui.drag_to_move"));
        }
    }
    if (hovered && !c.dragging && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        c.dragging = hovered;
        c.drag_offset = io.MousePos - hovered->shown_;
    }
    if (hovered || c.dragging) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
    c.overlay_hovered = hovered != nullptr;
}

// ---------------------------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------------------------
void shell::notify(std::string_view title, std::string_view body, Toast type, float seconds) {
    Context& c = ctx();
    ToastItem t;
    t.title = std::string(title);
    t.body = std::string(body);
    t.type = type;
    t.duration = seconds;
    t.id = ++c.toast_counter;
    c.toasts.insert(c.toasts.begin(), std::move(t));
    int live = 0;
    for (auto& x : c.toasts) if (!x.closing && ++live > 4) x.closing = true;
}

void toasts_frame() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetForegroundDrawList();
    const float w = 320_dp, pad = 14_dp, gap = 10_dp, icon_r = 16_dp;
    const float title_fs = c.fs, body_fs = c.fs - 1_dp;
    float bottom = io.DisplaySize.y - 20_dp;
    float k = anim_k(14.f);
    c.toast_hovered = false;
    if (!c.toasts.empty()) keep_animating();   // they age, slide and fade

    for (size_t i = 0; i < c.toasts.size(); i++) {
        ToastItem& t = c.toasts[i];
        // layout: [icon disc] [title / body]  [x]
        const float text_x = pad + icon_r * 2.f + 12_dp;
        const float text_w_max = w - text_x - pad - 18_dp;
        float title_h = title_fs + 2_dp;
        float body_h = t.body.empty() ? 0.f : c.body->CalcTextSizeA(body_fs, FLT_MAX, text_w_max, t.body.c_str()).y;
        float block_h = title_h + (body_h > 0.f ? 3_dp + body_h : 0.f);
        float h = std::round(std::max(icon_r * 2.f, block_h) + pad * 2.f);
        float target_y = bottom - h;
        if (t.y < 0.f) t.y = target_y;
        t.y += (target_y - t.y) * k;
        t.in += ((t.closing ? 0.f : 1.f) - t.in) * k;
        float e = ease_out(t.in);
        float x = io.DisplaySize.x - 20_dp - w + motion_px((1.f - e) * 40_dp);
        ImVec2 a(std::round(x), std::round(t.y)), b(a.x + w, a.y + h);
        bool hov = ImGui::IsMouseHoveringRect(a, b, false);
        if (hov) c.toast_hovered = true;
        float hv = anim(ImHashStr("tessera_toast") ^ t.id, hov ? 1.f : 0.f, 16.f);
        if (!hov && !t.closing) t.age += c.dt;
        if (hov && ImGui::IsMouseReleased(ImGuiMouseButton_Left)) t.closing = true;
        if (t.age >= t.duration) t.closing = true;

        const Theme& th = T();
        ImVec4 tint = t.type == Toast::Success ? th.success : t.type == Toast::Warning ? th.warning : t.type == Toast::Error ? th.danger : th.info;
        const char* icon = t.type == Toast::Success ? TS_ICON_CHECK : t.type == Toast::Warning ? TS_ICON_TRIANGLE_ALERT : t.type == Toast::Error ? TS_ICON_X : TS_ICON_INFO;
        push_panel_fade(e);   // card first, then its content (see push_panel_fade)
        card(dl, a, b, 1.f, 12_dp);
        const float ce = 1.f;

        // icon in a tinted disc, centred on the text block (near the title when the body is long)
        float block_top = a.y + (h - block_h) * 0.5f;
        ImVec2 ic(a.x + pad + icon_r, std::round(block_top + block_h * 0.5f));
        if (block_h > icon_r * 2.f + 16_dp) ic.y = std::round(block_top + title_h * 0.5f + icon_r * 0.5f);
        dl->AddCircleFilled(ic, icon_r, col(tint, 0.15f * ce));
        icon_centered(dl, ic, 15_dp, col(tint, ce), icon);

        // time left: a full-width bar flush with the bottom edge, following the card's corners
        float left = 1.f - saturate(t.age / t.duration);
        const float bar_h = 3_dp;
        fill_clipped(dl, ImVec2(a.x, b.y - bar_h), b, a, b, 12_dp, col(tint, 0.14f * ce));
        fill_clipped(dl, ImVec2(a.x, b.y - bar_h), ImVec2(a.x + w * left, b.y), a, b, 12_dp, col(tint, 0.9f * ce));

        Box title(ImVec2(a.x + text_x, block_top), ImVec2(a.x + text_x + text_w_max, block_top + title_h));
        text_in(dl, c.bold, title_fs, title, col(th.text, ce), t.title.c_str());
        if (!t.body.empty()) add_text(dl, c.body, body_fs, ImVec2(a.x + text_x, block_top + title_h + 3_dp), col(th.muted, ce), t.body.c_str(), nullptr, text_w_max);

        // close affordance, only on hover
        if (hv > 0.01f) {
            ImVec2 xc(b.x - 16_dp, a.y + 16_dp);
            dl->AddCircleFilled(xc, 9_dp, col(th.hover, hv * ce));
            icon_centered(dl, xc, 12_dp, col(th.muted, hv * ce), TS_ICON_X);
        }
        pop_fade();
        bottom -= (h + gap) * (t.closing ? e : 1.f);   // closing toasts hand their space back
    }
    for (const ToastItem& t : c.toasts)
        if (t.closing && t.in < 0.02f) c.anims.erase(ImHashStr("tessera_toast") ^ t.id);   // its hover animation goes with it
    c.toasts.erase(std::remove_if(c.toasts.begin(), c.toasts.end(), [](const ToastItem& t) { return t.closing && t.in < 0.02f; }), c.toasts.end());
}

} // namespace ts
