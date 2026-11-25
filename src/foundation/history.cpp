// Tessera undo / redo. Instead of hooking every widget, the history compares each setting with a
// shadow copy once nothing is being dragged, typed or clicked: whatever changed since the last
// quiet frame is one step. A slider drag, a config load or a group paste therefore undo at once.
#include "internal.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>

namespace ts {

static const size_t kMaxSteps = 256;

void history_init() {
    Context& c = ctx();
    c.shadow.clear();
    for (Setting& s : c.settings) c.shadow.push_back(s.stored());
    c.history_ready = true;
}

void history_frame() {
    Context& c = ctx();
    if (!c.history_ready) return;
    while (c.shadow.size() < c.settings.size()) c.shadow.push_back(c.settings[c.shadow.size()].stored());
    // wait for the gesture to finish
    if (ImGui::IsMouseDown(ImGuiMouseButton_Left) || ImGui::IsMouseDown(ImGuiMouseButton_Right) || ImGui::IsAnyItemActive() || c.capture_id) return;
    HistoryEntry e;
    for (Setting& s : c.settings) {
        Value& sh = c.shadow[s.index];
        if (stored_equals(&s, sh)) continue;   // compared in place: no copies on quiet frames
        Value v = s.stored();
        if (s.history) e.changes.push_back({s.index, sh, v});
        sh = std::move(v);
    }
    if (e.changes.empty()) return;
    e.time = c.time;
    c.redo.clear();
    // repeated nudges of one setting (arrow keys, typing) merge into one step
    if (!c.undo.empty() && e.changes.size() == 1) {
        HistoryEntry& last = c.undo.back();
        if (last.changes.size() == 1 && last.changes[0].index == e.changes[0].index && c.time - last.time < 1.0) {
            last.changes[0].after = e.changes[0].after;
            last.time = c.time;
            return;
        }
    }
    c.undo.push_back(std::move(e));
    if (c.undo.size() > kMaxSteps) c.undo.erase(c.undo.begin());
}

static void apply(Setting& s, const Value& v) {
    store_value(&s, v);
    fire_changed(&s);
}

// A value as its widget shows it: On / Off, an option's name, the slider's format, a key chord...
static std::string describe(Setting* s, const Value& v) {
    std::string r;
    if (s->owner && s->owner->s == s && s->kind != Kind::Curve && s->kind != Kind::Gradient && s->kind != Kind::List && s->kind != Kind::Key) r = format_value(*s->owner, v);
    else switch (s->kind) {
    case Kind::Key: { char b[64]; key_label(v.k, b, sizeof b); r = b; break; }
    case Kind::Curve: r = std::to_string(v.cv.points.size()) + " pts"; break;
    case Kind::Gradient: r = std::to_string(v.gr.stops.size()) + " stops"; break;
    case Kind::List:
        for (size_t i = 0; i < v.l.size(); i++) r += (i ? ", " : "") + v.l[i];
        if (v.l.empty()) r = ui_text("ui.none");
        break;
    case Kind::Text:
        if (s->role && !strcmp(s->role, "animation")) {   // colour animation: its mode
            static const char* modes[] = {"ui.fx_static", "ui.fx_rainbow", "ui.fx_pulse", "ui.fx_gradient"};
            int m = v.s.empty() ? 0 : std::min(std::max(atoi(v.s.c_str()), 0), 3);
            r = ui_text(modes[m]);
        } else if (s->role && !strcmp(s->role, "key binds")) {   // value binds: how many
            r = v.s.empty() ? "0" : std::to_string(1 + std::count(v.s.begin(), v.s.end(), ';'));
        } else r = v.s.empty() ? ui_text("ui.none") : v.s;
        break;
    default: r = value_to_text(v); break;
    }
    for (char& ch : r) if (ch == '\n') ch = ' ';
    // keep the toast short: cut on a UTF-8 boundary
    const size_t max_len = 28;
    if (r.size() > max_len) {
        size_t cut = max_len;
        while (cut > 0 && ((unsigned char)r[cut] & 0xC0) == 0x80) cut--;
        r = r.substr(0, cut) + "\xE2\x80\xA6";
    }
    return r;
}

// "Enabled: On -> Off" for one setting (the values it had and now has), "3 settings" for more
static void announce(const char* verb, const HistoryEntry& e, bool backwards) {
    Context& c = ctx();
    std::string body;
    if (e.changes.size() == 1) {
        const Change& ch = e.changes[0];
        Setting* s = &c.settings[ch.index];
        const Value& from = backwards ? ch.after : ch.before;
        const Value& to = backwards ? ch.before : ch.after;
        body = setting_label(s) + ": " + describe(s, from) + "  \xE2\x86\x92  " + describe(s, to);
    } else body = ui_count("ui.n_settings", (long long)e.changes.size());
    notify(verb, body, Toast::Info, 1.6f);
}

static bool step(std::vector<HistoryEntry>& from, std::vector<HistoryEntry>& to, bool backwards) {
    Context& c = ctx();
    if (from.empty()) return false;
    history_frame();   // record anything pending first, so it isn't lost
    if (from.empty()) return false;
    HistoryEntry e = std::move(from.back());
    from.pop_back();
    if (backwards) for (auto it = e.changes.rbegin(); it != e.changes.rend(); ++it) { apply(c.settings[it->index], it->before); c.shadow[it->index] = it->before; }
    else for (auto& ch : e.changes) { apply(c.settings[ch.index], ch.after); c.shadow[ch.index] = ch.after; }
    announce(backwards ? ui_text("ui.undone") : ui_text("ui.redone"), e, backwards);
    e.time = -1.0;   // never merge into a step that came back from the other stack
    to.push_back(std::move(e));
    return true;
}

bool settings::undo() { return step(ctx().undo, ctx().redo, true); }
bool settings::redo() { return step(ctx().redo, ctx().undo, false); }
bool settings::can_undo() { return !ctx().undo.empty(); }
bool settings::can_redo() { return !ctx().redo.empty(); }

} // namespace ts
