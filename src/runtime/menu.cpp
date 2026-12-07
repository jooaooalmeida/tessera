// Tessera menu window and the frame.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Menu window
// ---------------------------------------------------------------------------------------------
static void scale_window_tree(ImGuiWindow* w, ImVec2 center, float s) {
    for (ImGuiWindow* child : w->DC.ChildWindows) {
        scale_verts(child->DrawList, 0, center, s, true);
        scale_window_tree(child, center, s);
    }
}

static void draw_menu() {
    Context& c = ctx();
    const Theme& t = c.theme;
    ImGuiIO& io = ImGui::GetIO();

    float target = c.open ? 1.f : 0.f;
    ease_toward(c.open_t, target, anim_k(16.f));
    if (c.open_t <= 0.f) return;
    // while an overlay is being dragged the menu gets out of the way so the grid is visible
    // driven by the grid's own fade (overlays_frame runs first), so one fades out as the other fades in
    float drag_fade = ease_out(c.grid_t);
    float e = ease_out(c.open_t);
    float a = e * (1.f - drag_fade);   // dragging an overlay: the menu fades out of the way, and back in on release

    c.sidebar_t = anim(ImHashStr("tessera_sidebar"), raw(c.sidebar_collapsed) ? 1.f : 0.f, 14.f);
    const float sw = std::round(210_dp + (68_dp - 210_dp) * c.sidebar_t);

    // size: a fraction of the display, so the menu keeps its proportions at any resolution
    // (never smaller than what its layout needs at the current scale)
    const ImVec2 min_px(std::round(620.f * c.scale), std::round(440.f * c.scale));
    ImVec2 ext = raw(c.menu_size);
    ImVec2 size = ext.x < 0.f ? c.opt.size * c.scale : ImVec2(ext.x / 10000.f * io.DisplaySize.x, ext.y / 10000.f * io.DisplaySize.y);
    size = ImVec2(std::round(std::max(size.x, min_px.x)), std::round(std::max(size.y, min_px.y)));
    size.x = std::min(size.x, io.DisplaySize.x);
    size.y = std::min(size.y, io.DisplaySize.y);
    ImGui::SetNextWindowSize(size, ImGuiCond_Always);
    // position: a fraction of the free space, so it lands in the same place at any resolution.
    // ImGui moves the window while it's dragged; we read it back and store the fraction.
    ImVec2 room(std::max(0.f, io.DisplaySize.x - size.x), std::max(0.f, io.DisplaySize.y - size.y));
    bool& moving = c.menu_moving;
    // while it's dragged, keep it on screen *before* Begin: Begin sets up the window's clipping
    // from its position, so clamping afterwards drew the menu clipped away (only its shadow showed)
    if (ImGuiWindow* mw = ImGui::FindWindowByName("##tessera"))
        if (GImGui->MovingWindow && GImGui->MovingWindow->RootWindow == mw) {
            ImVec2 cp(clampf(mw->Pos.x, 0.f, room.x), clampf(mw->Pos.y, 0.f, room.y));
            if (cp.x != mw->Pos.x || cp.y != mw->Pos.y) ImGui::SetWindowPos(mw, cp);
        }
    if (!moving) {
        ImVec2 n = raw(c.menu_pos);
        ImVec2 want = n.x < 0.f ? room * 0.5f : ImVec2(n.x / 10000.f * room.x, n.y / 10000.f * room.y);
        ImGui::SetNextWindowPos(ImVec2(std::round(want.x), std::round(want.y)), ImGuiCond_Always);
    }
    push_panel_fade(a);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    // NoNav: the menu's own focus (Options::navigation) takes the keyboard and gamepad, not ImGui's
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoScrollWithMouse | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;
    // A click on the menu focuses it at the end of the frame, which would raise it above a popup
    // that already put itself on top this frame: the popup vanished for one frame (a flicker) when
    // closed by clicking elsewhere. Popups are separate windows, so keep the menu from rising.
    if (popups_visible() || modals_visible()) flags |= ImGuiWindowFlags_NoBringToFrontOnFocus;
    if (!c.open || c.dragging) flags |= ImGuiWindowFlags_NoInputs;
    mirror_begin(c.menu_rect);   // right-to-left languages: the mouse as the mirrored menu sees it
    ImGui::Begin("##tessera", nullptr, flags);
    c.in_menu = true;
    ImGui::PopStyleVar();
    ImVec2 wp = ImGui::GetWindowPos();
    moving = GImGui->MovingWindow && GImGui->MovingWindow->RootWindow == ImGui::GetCurrentWindow();
    if (moving) {
        raw(c.menu_pos) = ImVec2(room.x > 0.f ? std::round(wp.x / room.x * 10000.f) : 0.f, room.y > 0.f ? std::round(wp.y / room.y * 10000.f) : 0.f);
    }
    wp = ImVec2(std::round(wp.x), std::round(wp.y));
    ImVec2 ws = ImGui::GetWindowSize();
    c.menu_rect = Box(wp, wp + ws);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    int dl_vtx0 = dl->VtxBuffer.Size, bg_vtx0 = bg->VtxBuffer.Size;

    // the base: shadow, page and sidebar side by side (never stacked, so it fades evenly) and the edges
    // (see-through: Settings > Interface > Menu opacity, with the app's blur behind)
    float op = c.menu_opacity.setting() ? (float)c.menu_opacity.value() / 100.f : 1.f;
    // the shadow is filled under the whole panel, so it would show through: it goes as the panel clears
    float sh = saturate((op - 0.6f) / 0.4f);
    draw_shadow(bg, wp, wp + ws, 12_rd, sh * sh);
    request_blur(dl, wp, wp + ws, 12_rd, op);
    dl->AddRectFilled(ImVec2(wp.x + sw, wp.y), wp + ws, panel_col(t.bg, op), 12_rd, TS_ROUND_RIGHT);
    dl->AddRectFilled(wp, ImVec2(wp.x + sw, wp.y + ws.y), panel_col(t.sidebar, op), 12_rd, TS_ROUND_LEFT);
    dl->AddLine(ImVec2(wp.x + sw - 0.5f, wp.y), ImVec2(wp.x + sw - 0.5f, wp.y + ws.y), panel_col(t.border));

    draw_sidebar(dl, wp, ws, sw, c.sidebar_t);
    ImVec2 ca(wp.x + sw, wp.y);
    float cw = ws.x - sw;
    draw_topbar(dl, ca, cw);
    scope_menu_frame();

    // resizing: the bottom-right corner and the right and bottom edges. Checked before the content so
    // its scrollbar never gets the press first. Hit-tested by hand, since
    // the scrolling content (a child window) covers the corner; the stored size is at 100% scale.
    {
        ImGuiID rid = ImGui::GetID("##resize");
        ImVec2 m = io.MousePos, br = wp + ws;
        const float edge = 7_dp, corner = 22_dp;
        bool inside = m.x >= wp.x && m.y >= wp.y && m.x < br.x && m.y < br.y;
        bool menu_hovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_ChildWindows | ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        bool free = ImGui::GetActiveID() == 0 || ImGui::GetActiveID() == rid;
        int& axes = c.resize_axes;   // 1 = width, 2 = height while dragging
        int hover = 0;
        if (inside && menu_hovered && free && c.open && !c.dragging) {
            if (m.x > br.x - corner && m.y > br.y - corner) hover = 3;
            else if (m.x > br.x - edge && m.y > wp.y + 62_dp) hover = 1;
            else if (m.y > br.y - edge && m.x > wp.x + sw) hover = 2;
        }
        bool active = ImGui::GetActiveID() == rid;
        if (hover && !active && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            ImGui::SetActiveID(rid, ImGui::GetCurrentWindow());   // nothing else (or window moving) takes the press
            axes = hover;
            active = true;
            c.resize_px = ws;
        }
        if (active) {
            ImGui::KeepAliveID(rid);   // no widget owns this id, so keep it from being cleared
            if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                ImVec2& ns = c.resize_px;   // unrounded, so slow drags add up
                if (axes & 1) ns.x += io.MouseDelta.x;
                if (axes & 2) ns.y += io.MouseDelta.y;
                ImVec2 disp(std::max(1.f, io.DisplaySize.x), std::max(1.f, io.DisplaySize.y));
                ns = ImVec2(clampf(ns.x, min_px.x, disp.x), clampf(ns.y, min_px.y, disp.y));
                raw(c.menu_size) = ImVec2(ns.x / disp.x * 10000.f, ns.y / disp.y * 10000.f);
                // the top-left corner stays put: re-express the position against the new free space
                ImVec2 nroom(std::max(0.f, disp.x - ns.x), std::max(0.f, disp.y - ns.y));
                raw(c.menu_pos) = ImVec2(nroom.x > 0.f ? std::round(saturate(wp.x / nroom.x) * 10000.f) : 0.f, nroom.y > 0.f ? std::round(saturate(wp.y / nroom.y) * 10000.f) : 0.f);
            } else {
                ImGui::ClearActiveID();
                fire_changed(c.menu_size.setting());
                active = false;
            }
        }
        int cursor = active ? axes : hover;
        if (cursor == 3) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNWSE);
        else if (cursor == 1) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        else if (cursor == 2) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
        float ga = anim(rid, cursor == 3 ? 1.f : 0.f, 16.f);
        for (int i = 0; i < 3; i++)
            for (int j = 0; j <= i; j++)
                dl->AddCircleFilled(ImVec2(br.x - 6_dp - (i - j) * 4_dp, br.y - 6_dp - j * 4_dp), 1_dp + 0.4_dp * ga, col(mix(t.faint, t.accent, ga), 0.5f + 0.5f * ga));
        // an accent line along the edge being hovered or dragged
        float ex = anim(rid ^ 1u, (cursor & 1) ? 1.f : 0.f, 16.f), ey = anim(rid ^ 2u, (cursor & 2) ? 1.f : 0.f, 16.f);
        if (ex > 0.01f) dl->AddLine(ImVec2(br.x - 1.f, wp.y + 14_dp), ImVec2(br.x - 1.f, br.y - 14_dp), col(t.accent, 0.8f * ex), 2_dp);
        if (ey > 0.01f) dl->AddLine(ImVec2(wp.x + sw + 14_dp, br.y - 1.f), ImVec2(br.x - 14_dp, br.y - 1.f), col(t.accent, 0.8f * ey), 2_dp);
    }

    // content fades/slides in when the page changes
    const void*& last_page = c.last_page;
    const void* page = c.search[0] ? (const void*)&c.search : (c.active_tab && !c.active_tab->subs_.empty() ? (const void*)c.active_tab->subs_[std::min(c.active_tab->active_, (int)c.active_tab->subs_.size() - 1)].get() : nullptr);
    ImGuiID page_anim = ImHashStr("tessera_page");
    if (page != last_page) { c.anims[page_anim] = 0.f; last_page = page; }
    float pt = anim(page_anim, 1.f, 12.f);

    ImGui::SetCursorScreenPos(ImVec2(ca.x, wp.y + 62_dp));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(20_dp, 18_dp));
    push_fade(0.25f + 0.75f * ease_out(pt));   // the page fades in when it changes
    // the content stops short of the right and bottom edges, leaving them to the resize handles
    ImGui::BeginChild("##content", ImVec2(cw - 8_dp, ws.y - 62_dp - 6_dp), ImGuiChildFlags_AlwaysUseWindowPadding, ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoNav);
    ImGui::SetCursorPosY(ImGui::GetCursorPosY() + std::round(motion_px((1.f - ease_out(pt)) * 6_dp)));
    draw_content(ImGui::GetContentRegionAvail().x);
    ImGui::Dummy(ImVec2(1, 4_dp));
    float sy = ImGui::GetScrollY(), smax = ImGui::GetScrollMaxY();
    ImGui::EndChild();
    pop_fade();
    ImGui::PopStyleVar();

    // soft edges when the page scrolls
    ImVec2 c0(ca.x + 1.f, wp.y + 62_dp), c1(ca.x + cw - 8_dp, wp.y + ws.y - 1.f);
    ImU32 clear = col(with_alpha(t.bg, 0.f));
    float top_a = saturate(sy / 24_dp), bot_a = saturate((smax - sy) / 24_dp);
    if (top_a > 0.f) dl->AddRectFilledMultiColor(c0, ImVec2(c1.x, c0.y + 18_dp), col(t.bg, top_a), col(t.bg, top_a), clear, clear);
    if (bot_a > 0.f) dl->AddRectFilledMultiColor(ImVec2(c0.x, c1.y - 22_dp), c1, clear, clear, col(t.bg, bot_a), col(t.bg, bot_a));

    dl->AddRect(wp, wp + ws, panel_col(t.border), 12_rd);
    mirror_apply(ImGui::GetCurrentWindow());

    // open / close: the whole window scales up slightly from its centre as it fades in
    float sc = reduced_motion() ? 1.f : 0.965f + 0.035f * e;
    if (sc < 0.9995f) {
        ImVec2 ctr = wp + ws * 0.5f;
        scale_verts(dl, dl_vtx0, ctr, sc, true);
        scale_verts(bg, bg_vtx0, ctr, sc, false);
        scale_window_tree(ImGui::GetCurrentWindow(), ctr, sc);
    }
    c.in_menu = false;
    ImGui::End();
    mirror_end();
    pop_fade();
}

void shell::render() {
    Context& c = ctx();
    ImGuiIO& io = ImGui::GetIO();
    // After a quiet frame an on-demand host may have slept: what starts now (a toast posted before
    // render(), a fade, a popover) takes a short first step. Something animated after the last
    // render (busy_frame) means the host kept going, so the delta is real.
    bool woke = c.quiet && c.busy_frame < c.render_frame;
    c.dt = std::min(std::max(io.DeltaTime, 1e-5f), woke ? kIdleDt : kMaxDt);
    c.time += std::max(io.DeltaTime, 0.f);
    c.render_frame = ImGui::GetFrameCount();
    c.render_seq++;
    images_frame();
    dialogs_frame();
    c.fade = c.panel = 1.f;
    c.fade_stack.clear();
    // scale changes apply once the mouse is released, so a slider doesn't move under the cursor
    float want = clampf(raw(c.scale_pct) / 100.f, 0.75f, 2.f);
    if (want != c.scale && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        // the menu grows and shrinks with the interface, keeping its share of the screen per scale step.
        // Not on the first frame: that just adopts the saved scale, which the saved size was made at
        ImVec2 ext = raw(c.menu_size);
        if (ext.x > 0.f && !c.first_frame) raw(c.menu_size) = ImVec2(std::min(10000.f, ext.x * want / c.scale), std::min(10000.f, ext.y * want / c.scale));
        c.scale = want;
        popups_close_all();
    }
    g_dp = c.scale;
    g_round = c.scale * style::roundness();
    static const float kDensity[3] = {0.86f, 1.f, 1.14f};   // Compact, Normal, Comfortable
    g_dense = kDensity[(int)style::density()];
    c.fs = std::round(c.opt.font_size * c.scale * 2.f) * 0.5f;
    if (c.first_frame) {
        c.first_frame = false;
        overlays_poll(false);   // binds declared in code: registered before saved values load
        config_first_frame();
        overlays_poll(true);    // binds that came with the config
        history_init();
    } else {
        overlays_poll(true);
    }
    if (!c.active_tab) c.active_tab = c.settings_tab;

    if (!c.capture_id && detail::key_pressed(c.menu_key.setting())) c.open = !c.open;
    // shown / hidden since last frame, by any means (the key, set_open, toggle, a gamepad's B)
    if (c.open_seen >= 0 && c.open != (c.open_seen == 1)) {
        if (!c.open) { popups_close_all(); modals_close_all(); }
        const std::function<void()>& cb = c.open ? c.opt.on_open : c.opt.on_close;
        if (cb) cb();
    }
    c.open_seen = c.open ? 1 : 0;
    process_keybinds();
    value_binds_frame();
    bool typing = io.WantTextInput;
    if (c.open && !typing && !modals_visible()) {
        if (c.opt.configs && ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_S)) {
            if (!c.config_name.empty()) config::save(c.config_name);
            else { notify(ui_text("ui.no_config_to_save"), ui_text("ui.no_config_to_save_body"), Toast::Warning); if (c.configs_tab) shell::open(*c.configs_tab); }
        }
        // Esc leaves the Settings screen (when nothing else wants it: a popover closes first)
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false) && c.active_tab == c.settings_tab && !popups_visible() && !c.capture_id && !c.search[0]) shell::close_settings();
        if (c.opt.help && !c.capture_id && ImGui::IsKeyPressed(ImGuiKey_F1, false)) shell::show_help();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Z, ImGuiInputFlags_Repeat)) undo();
        if (ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiMod_Shift | ImGuiKey_Z, ImGuiInputFlags_Repeat) || ImGui::IsKeyChordPressed(ImGuiMod_Ctrl | ImGuiKey_Y, ImGuiInputFlags_Repeat)) redo();
    }

    apply_palettes_to_theme();
    c.theme = lerp(c.theme, c.target, anim_k(16.f));
    {   // settled: snap, so needs_frame() can go quiet (a rainbow accent keeps it moving)
        const ImVec4* a = &c.theme.bg; const ImVec4* b = &c.target.bg;
        float d = 0.f;
        for (size_t i = 0; i < sizeof(Theme) / sizeof(ImVec4); i++) d = std::max(d, std::max(std::max(std::fabs(a[i].x - b[i].x), std::fabs(a[i].y - b[i].y)), std::max(std::fabs(a[i].z - b[i].z), std::fabs(a[i].w - b[i].w))));
        if (d < 0.002f) c.theme = c.target;
        else keep_animating();
    }

    if (c.body) ImGui::PushFont(c.body, c.fs);
    // ImGui rasterises a font at the density it was last pushed with. The bold face is drawn
    // without being pushed, so give it the body's density (2x on Retina), or it renders blurry.
    if (c.bold && c.body) c.bold->CurrentRasterizerDensity = c.body->CurrentRasterizerDensity;
    push_style();
    c.in_render = true;
    overlays_frame();
    draw_menu();
    toasts_frame();
    tips_frame();
    config_frame();
    scripts_frame();
    history_frame();
    c.in_render = false;
    pop_style();
    if (c.body) ImGui::PopFont();
    c.quiet = !shell::needs_frame();   // what an on-demand host sees now: it may sleep until the next frame
}

} // namespace ts
