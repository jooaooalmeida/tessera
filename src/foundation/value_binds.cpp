// Tessera value binds: "hold Alt: FOV = 10", "press K: next option".
// Stored per setting in a text companion ("<path>.vb"), so they travel with configs:
//   bind;bind;...   bind = <key text>|<action>|<value text>
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {


bool bindable(Row& it) {
    if (it.comp) return it.s && it.comp->bindable_erased();
    switch (it.type) {
    case IT_SliderF: case IT_SliderI: case IT_Range: case IT_Combo: case IT_Multi:
    case IT_Select: case IT_Segmented: case IT_Color: return true;
    default: return false;
    }
}

static bool has_options(Row& it) { return it.type == IT_Combo || it.type == IT_Select || it.type == IT_Segmented; }
static bool is_bool(Row& it) { return it.comp && it.s && it.s->kind == Kind::Bool; }

std::string vb_serialize(const std::vector<ValueBind>& binds) {
    std::string r;
    for (auto& b : binds) {
        if (!r.empty()) r += ';';
        Value k; k.kind = Kind::Key; k.k = b.key;
        r += value_to_text(k) + "|" + std::to_string((int)b.action) + "|" + value_to_text(b.value);
    }
    return r;
}

void vb_parse(Setting* s, const std::string& text, std::vector<ValueBind>& out) {
    out.clear();
    size_t start = 0;
    while (start < text.size()) {
        size_t end = text.find(';', start);
        std::string part = text.substr(start, end == std::string::npos ? std::string::npos : end - start);
        start = end == std::string::npos ? text.size() : end + 1;
        size_t a = part.find('|'), b = a == std::string::npos ? a : part.find('|', a + 1);
        if (b == std::string::npos) continue;
        ValueBind vb;
        Value k;
        if (!value_from_text(Kind::Key, part.substr(0, a).c_str(), k)) continue;
        vb.key = k.k;
        vb.action = (uint8_t)std::min(std::max(atoi(part.substr(a + 1, b - a - 1).c_str()), 0), 2);
        if (!value_from_text(s->kind, part.substr(b + 1).c_str(), vb.value)) continue;
        clamp_value(s, vb.value);
        out.push_back(vb);
    }
}

void vb_sync(Setting* s) {
    if (!s->vb) return;
    const std::string& t = *(std::string*)s->vb->ptr();
    if (t == s->vb_cache) return;
    s->vb_cache = t;
    std::vector<ValueBind> fresh;
    vb_parse(s, t, fresh);
    // keep toggle states of binds that survived the edit
    for (auto& f : fresh)
        for (auto& old : s->vbinds)
            if (old.key == f.key && old.action == f.action) { f.latched = old.latched; break; }
    s->vbinds = std::move(fresh);
}

static void vb_store(Setting* s, const std::vector<ValueBind>& binds) {
    std::string t = vb_serialize(binds);
    s->vbinds = binds;
    s->vb_cache = t;
    std::string& cur = *(std::string*)s->vb->ptr();
    if (cur != t) { cur = t; fire_changed(s->vb); }
}

namespace detail {
void row_hotkey(Row* it, Keybind k, const void* value) {
    Setting* s = it->s;
    if (!s || !s->vb) return;
    ValueBind b;
    b.key = k;
    b.action = k.mode == BindMode::Toggle ? VB_Toggle : VB_Hold;
    b.value.kind = s->kind;
    switch (s->kind) {
    case Kind::Bool: b.value.b = *(const bool*)value; break;
    case Kind::Int: b.value.i = *(const int*)value; break;
    case Kind::Float: b.value.f = *(const float*)value; break;
    default: return;
    }
    vb_sync(s);
    std::vector<ValueBind> binds = s->vbinds;
    binds.push_back(b);
    vb_store(s, binds);
    s->vb->def.s = s->vb->cur.s;   // a bind declared in code is part of the defaults
}
} // namespace detail

// Every frame: work out which binds hold a value and apply it as a temporary override. The real
// value is kept aside (configs and undo keep seeing it) and comes back when the key is released.
void value_binds_frame() {
    Context& c = ctx();
    bool typing = ImGui::GetIO().WantTextInput;
    for (Setting& s : c.settings) {
        if (!s.vb) continue;
        vb_sync(&s);
        if (s.vbinds.empty() && !s.overridden) continue;
        const Value* want = nullptr;
        for (size_t i = 0; i < s.vbinds.size(); i++) {
            ValueBind& b = s.vbinds[i];
            b.active = false;
            const void* cid = (const void*)((uintptr_t)&s ^ (0x9E3779B1u * (uintptr_t)(i + 1)));
            if (c.capture_id == cid || b.key.key == ImGuiKey_None) continue;
            bool pressed = !typing && key_pressed_kb(b.key);
            switch (b.action) {
            case VB_Hold: if (key_down(b.key)) { want = &b.value; b.active = true; } break;
            case VB_Toggle:
                if (pressed) b.latched = !b.latched;
                if (b.latched) { want = &b.value; b.active = true; }
                break;
            case VB_Cycle:
                if (pressed && s.owner) {   // a real change: next option / flip
                    Value v = s.stored();
                    if (s.kind == Kind::Bool) v.b = !v.b;
                    else if (s.kind == Kind::Int && !s.owner->options.empty()) v.i = (v.i + 1) % (int)s.owner->options.size();
                    store_value(&s, v);
                    fire_changed(&s);
                }
                break;
            }
        }
        if (want) {
            if (!s.overridden) { s.saved = get_value(&s); s.overridden = true; s.user_edit = false; s.applied = *want; }
            // another bind took over: it applies again, over an earlier edit on the widget
            if (!same_value(s.applied, *want)) { s.applied = *want; s.user_edit = false; }
            // the user edited the widget while held (fire_changed flags it): that edit is the value
            // now and is kept on release. Anything else that writes the value (the host through
            // bind(), Var::set) is overridden again, like before.
            if (s.user_edit) s.saved = get_value(&s);
            else if (!same_value(get_value(&s), *want)) { set_value(&s, *want); fire_changed(&s); }
        } else if (s.overridden) {
            s.overridden = false;
            if (!s.user_edit) { set_value(&s, s.saved); fire_changed(&s); }
            s.user_edit = false;
        }
    }
}

std::string format_value(Row& it, const Value& v) {
    if (it.comp && it.s && v.kind == it.s->kind) {   // the component's own text, if it has one
        std::string own = it.comp->format_erased(const_cast<Value&>(v).ptr());
        if (!own.empty()) return own;
    }
    char b[64];
    switch (v.kind) {
    case Kind::Bool: return v.b ? ui_text("ui.on") : ui_text("ui.off");
    case Kind::Int:
        if (has_options(it)) return v.i >= 0 && v.i < (int)it.options.size() ? it.options[v.i] : "-";
        snprintf(b, sizeof b, it.fmt.empty() ? "%d" : it.fmt.c_str(), v.i);
        return b;
    case Kind::Float: snprintf(b, sizeof b, it.fmt.empty() ? "%.2f" : it.fmt.c_str(), v.f); return b;
    case Kind::Vec2: {
        char lo[24], hi[24];
        snprintf(lo, sizeof lo, it.fmt.empty() ? "%.0f" : it.fmt.c_str(), v.v.x);
        snprintf(hi, sizeof hi, it.fmt.empty() ? "%.0f" : it.fmt.c_str(), v.v.y);
        return std::string(lo) + " - " + hi;
    }
    case Kind::Mask: {
        std::string r;
        for (size_t i = 0; i < it.options.size(); i++) if (v.m & (1ull << i)) r += (r.empty() ? "" : ", ") + it.options[i];
        return r.empty() ? ui_text("ui.none") : r;
    }
    default: return value_to_text(v);
    }
}

// ---------------------------------------------------------------------------------------------
// Editor popup (from the right-click menu)
// ---------------------------------------------------------------------------------------------
void open_value_binds(ImVec2 at) {
    ctx().vb_menu_at = at;
    popup_open("##vbinds", false);
}

static const char* action_name(Row& it, int a) {
    if (a == VB_Hold) return ui_text("ui.vb_hold");
    if (a == VB_Toggle) return ui_text("ui.vb_toggle");
    return is_bool(it) ? ui_text("ui.vb_flip") : ui_text("ui.vb_next");
}

void value_binds_popup(Row& it) {
    Context& c = ctx();
    Setting* s = it.s;
    if (!s || !s->vb) return;
    const float pw = 320_dp, pad = 10_dp, iw = pw - pad * 2.f;
    int n = (int)s->vbinds.size();
    float est = 30_dp + std::max(n, 1) * 34_dp + 40_dp + 60_dp + (it.bind ? 41_dp : 0.f);
    if (!begin_popup_anim("##vbinds", c.vb_menu_at + ImVec2(2_dp, 2_dp), pw, pad, est)) return;
    ImDrawList* dl = ImGui::GetWindowDrawList();
    vb_sync(s);
    std::vector<ValueBind> binds = s->vbinds;
    bool changed = false;
    int remove = -1;

    // header
    ImVec2 hp = ImGui::GetCursorScreenPos();
    Box head = Box::at(hp, ImVec2(iw, 24_dp));
    icon_in(dl, head.take_left(16_dp, 8_dp), 15_dp, col(T().accent_text), TS_ICON_KEYBOARD);
    float tw = text_w(c.bold, c.fs - 0.5_dp, ui_text("ui.key_binds"));
    text_in(dl, c.bold, c.fs - 0.5_dp, head.take_left(tw, 8_dp), col(T().text), ui_text("ui.key_binds"));
    text_in(dl, c.body, c.fs - 1_dp, head, col(T().faint), it.label.c_str());
    ImGui::Dummy(ImVec2(iw, 24_dp));
    ImGui::Dummy(ImVec2(1, 6_dp));

    // the key column is as wide as the widest chip, so the rows line up without a gap
    auto chip_w = [&](const Keybind& k, const void* id) {
        char kl[64];
        if (c.capture_id == id) snprintf(kl, sizeof kl, "%s", ui_text("ui.press_key")); else key_label(k, kl, sizeof kl);
        return std::min(120_dp, std::round(std::max(64_dp, text_w(c.body, c.fs - 1_dp, kl) + 22_dp)));
    };
    float key_col = 64_dp;
    if (it.bind) key_col = std::max(key_col, chip_w(*(Keybind*)it.bind->ptr(), it.bind));
    for (int i = 0; i < (int)binds.size(); i++) key_col = std::max(key_col, chip_w(binds[i].key, (const void*)((uintptr_t)s ^ (0x9E3779B1u * (uintptr_t)(i + 1)))));

    // the key that switches the setting on (toggles with .keybind()): same row layout as value binds
    if (it.bind) {
        Keybind& ak = *(Keybind*)it.bind->ptr();
        ImGui::PushID("##activation");
        ImVec2 rp = ImGui::GetCursorScreenPos();
        const float rh = 30_dp;
        float cw = chip_w(ak, it.bind);
        Keybind kb = ak;
        key_chip_ex(kb, it.bind, ImVec2(rp.x + cw, rp.y + 2_dp), rh - 4_dp, false, nullptr);
        if (!(kb == ak)) { kb.mode = ak.mode; ak = kb; it.bind->latch = false; fire_changed(it.bind); }
        ImVec2 ap(rp.x + key_col + 8_dp, rp.y + 4_dp);
        const float aw = 64_dp, ah = rh - 8_dp;
        ImGui::SetCursorScreenPos(ap);
        if (ImGui::InvisibleButton("##mode", ImVec2(aw, ah))) { ak.mode = (BindMode)(((int)ak.mode + 1) % 3); it.bind->latch = false; fire_changed(it.bind); }
        bool mhov = ImGui::IsItemHovered();
        float mh = anim(ImGui::GetID("mh"), mhov ? 1.f : 0.f, 18.f);
        tip(mhov, &ak, ui_text("ui.vb_mode_hint"));
        const char* mode = ak.mode == BindMode::Hold ? ui_text("ui.mode_hold") : ak.mode == BindMode::Toggle ? ui_text("ui.mode_toggle") : ui_text("ui.mode_always");
        dl->AddRectFilled(ap, ap + ImVec2(aw, ah), col(mix(T().raised, T().hover, mh)), 6_dp);
        text_in(dl, c.body, c.fs - 1.5_dp, Box::at(ap, ImVec2(aw, ah)), col(mix(T().muted, T().text, mh)), mode, AlignCenter);
        Box vb = Box::at(ImVec2(ap.x + aw + 8_dp, rp.y), ImVec2(iw - (ap.x - rp.x + aw + 8_dp) - 28_dp, rh));
        icon_in(dl, vb.take_left(12_dp, 6_dp), 12_dp, col(T().faint), TS_ICON_ARROW_RIGHT);
        bool on = detail::key_active(it.bind) && ak.key != ImGuiKey_None;
        text_in(dl, c.body, c.fs - 0.5_dp, vb, col(on ? T().accent_text : T().text), ui_text("ui.vb_activates"));
        if (ak.key != ImGuiKey_None) {
            ImVec2 xp(rp.x + iw - 24_dp, rp.y + (rh - 24_dp) * 0.5f);
            ImGui::SetCursorScreenPos(xp);
            if (ImGui::InvisibleButton("##clear", ImVec2(24_dp, 24_dp))) { ak.key = ImGuiKey_None; ak.mods = 0; fire_changed(it.bind); }
            float xh = anim(ImGui::GetID("xh"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
            if (xh > 0.f) dl->AddRectFilled(xp, xp + ImVec2(24_dp, 24_dp), col(with_alpha(T().danger, 0.14f), xh), 6_dp);
            icon_centered(dl, xp + ImVec2(12_dp, 12_dp), 13_dp, col(mix(T().faint, T().danger, xh)), TS_ICON_X);
        }
        ImGui::SetCursorScreenPos(rp);
        ImGui::Dummy(ImVec2(iw, rh));
        ImGui::PopID();
        ImVec2 sp = ImGui::GetCursorScreenPos();
        dl->AddLine(ImVec2(sp.x, sp.y + 4_dp), ImVec2(sp.x + iw, sp.y + 4_dp), col(T().border));
        ImGui::Dummy(ImVec2(iw, 9_dp));
    }
    if (binds.empty() && !it.bind) {
        ImVec2 ep = ImGui::GetCursorScreenPos();
        text_in(dl, c.body, c.fs - 1_dp, Box::at(ep, ImVec2(iw, 28_dp)), col(T().faint), ui_text("ui.vb_none"), AlignCenter);
        ImGui::Dummy(ImVec2(iw, 28_dp));
    }
    for (int i = 0; i < (int)binds.size(); i++) {
        ValueBind& b = binds[i];
        ImGui::PushID(i);
        ImVec2 rp = ImGui::GetCursorScreenPos();
        const float rh = 30_dp;
        const void* cid = (const void*)((uintptr_t)s ^ (0x9E3779B1u * (uintptr_t)(i + 1)));
        // [key chip] [action] [= value] [x]
        bool kch = false;
        Keybind kb = b.key;
        // chips sit left-aligned in a 96dp column (the width key_chip_ex will use)
        float cw = chip_w(kb, cid);
        key_chip_ex(kb, cid, ImVec2(rp.x + cw, rp.y + 2_dp), rh - 4_dp, false, nullptr);
        if (!(kb == b.key)) { b.key = kb; b.key.mode = BindMode::Hold; kch = true; }
        if (kch) changed = true;
        // action pill: click to cycle
        int na = has_options(it) || is_bool(it) ? 3 : 2;
        ImVec2 ap(rp.x + key_col + 8_dp, rp.y + 4_dp);
        const float aw = 64_dp, ah = rh - 8_dp;
        ImGui::SetCursorScreenPos(ap);
        if (ImGui::InvisibleButton("##act", ImVec2(aw, ah))) { b.action = (uint8_t)((b.action + 1) % na); b.latched = false; changed = true; }
        bool ahov = ImGui::IsItemHovered();
        float ah_t = anim(ImGui::GetID("ah"), ahov ? 1.f : 0.f, 18.f);
        tip(ahov, &b, ui_text("ui.vb_action_hint"));
        dl->AddRectFilled(ap, ap + ImVec2(aw, ah), col(mix(T().raised, T().hover, ah_t)), 6_dp);
        text_in(dl, c.body, c.fs - 1.5_dp, Box::at(ap, ImVec2(aw, ah)), col(mix(T().muted, T().text, ah_t)), action_name(it, b.action), AlignCenter);
        // value: bools flip, options step, numbers take the slider's current value
        ImVec2 vp(ap.x + aw + 8_dp, rp.y);
        float vw = iw - (vp.x - rp.x) - 28_dp;
        if (b.action != VB_Cycle) {
            ImGui::SetCursorScreenPos(vp);
            if (ImGui::InvisibleButton("##val", ImVec2(vw, rh))) {
                Value cur = s->stored();
                if (s->kind == Kind::Bool) b.value.b = !b.value.b;
                else if (has_options(it)) b.value.i = (b.value.i + 1) % std::max(1, (int)it.options.size());
                else b.value = cur;
                changed = true;
            }
            bool vhov = ImGui::IsItemHovered();
            float vh = anim(ImGui::GetID("vh"), vhov ? 1.f : 0.f, 18.f);
            tip(vhov, &b.value, s->kind == Kind::Float || (s->kind == Kind::Int && !has_options(it)) ? ui_text("ui.vb_value_hint_number") : ui_text("ui.vb_value_hint"));
            Box vb = Box::at(vp, ImVec2(vw, rh));
            icon_in(dl, vb.take_left(12_dp, 6_dp), 12_dp, col(T().faint), TS_ICON_ARROW_RIGHT);
            std::string vt = format_value(it, b.value);
            text_in(dl, c.body, c.fs - 0.5_dp, vb, col(mix(b.active ? T().accent_text : T().text, T().accent_text, vh)), vt.c_str());
        }
        // remove
        ImVec2 xp(rp.x + iw - 24_dp, rp.y + (rh - 24_dp) * 0.5f);
        ImGui::SetCursorScreenPos(xp);
        if (ImGui::InvisibleButton("##rm", ImVec2(24_dp, 24_dp))) remove = i;
        float xh = anim(ImGui::GetID("xh"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
        if (xh > 0.f) dl->AddRectFilled(xp, xp + ImVec2(24_dp, 24_dp), col(with_alpha(T().danger, 0.14f), xh), 6_dp);
        icon_centered(dl, xp + ImVec2(12_dp, 12_dp), 13_dp, col(mix(T().faint, T().danger, xh)), TS_ICON_X);
        ImGui::SetCursorScreenPos(rp);
        ImGui::Dummy(ImVec2(iw, rh));
        ImGui::Dummy(ImVec2(1, 4_dp));
        ImGui::PopID();
    }
    if (remove >= 0) { binds.erase(binds.begin() + remove); changed = true; }

    ImGui::Dummy(ImVec2(1, 2_dp));
    if (small_button("##vbadd", TS_ICON_PLUS, ui_text("ui.vb_add"), ImVec2(iw, 32_dp))) {
        ValueBind b;
        b.value = s->stored();
        if (s->kind == Kind::Bool) b.value.b = !b.value.b;   // a bind that does what the switch doesn't
        binds.push_back(b);
        changed = true;
        begin_capture((const void*)((uintptr_t)s ^ (0x9E3779B1u * (uintptr_t)binds.size())));
    }
    ImGui::Dummy(ImVec2(1, 6_dp));
    ImVec2 tp = ImGui::GetCursorScreenPos();
    const char* help = ui_text("ui.vb_help");
    float th = c.body->CalcTextSizeA(c.fs - 2_dp, FLT_MAX, iw, help).y;
    add_text(dl, c.body, c.fs - 2_dp, tp, col(T().faint), help, nullptr, iw);
    ImGui::Dummy(ImVec2(iw, th));
    if (changed) vb_store(s, binds);
    end_popup_anim();
}

} // namespace ts
