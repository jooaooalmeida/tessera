// Tessera undo / redo. Instead of hooking every widget, the history compares each setting with a
// shadow copy once nothing is being dragged, typed or clicked: whatever changed since the last
// quiet frame is one step. A slider drag, a config load or a group paste therefore undo at once.
#include "internal.h"

#include <cstdio>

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

static void announce(const char* verb, const HistoryEntry& e) {
    Context& c = ctx();
    std::string body;
    if (e.changes.size() == 1) body = setting_label(&c.settings[e.changes[0].index]);
    else { char b[48]; snprintf(b, sizeof b, ui("ui.n_settings"), (int)e.changes.size()); body = b; }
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
    announce(backwards ? ui("ui.undone") : ui("ui.redone"), e);
    e.time = -1.0;   // never merge into a step that came back from the other stack
    to.push_back(std::move(e));
    return true;
}

bool undo() { return step(ctx().undo, ctx().redo, true); }
bool redo() { return step(ctx().redo, ctx().undo, false); }
bool can_undo() { return !ctx().undo.empty(); }
bool can_redo() { return !ctx().redo.empty(); }

} // namespace ts
