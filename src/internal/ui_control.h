// Tessera internals: the frame every ts::ui control is drawn in (its font and style outside
// ts::render(), its id scope, item group and width). Not part of the public API.
#pragma once

namespace ts {
namespace ui {

// "Label##id": the part shown
inline std::string shown_label(const char* label) {
    const char* end = strstr(label, "##");
    return end ? std::string(label, end) : std::string(label);
}

// A control drawn outside ts::render() (in a host window) gets Tessera's font and ImGui style
// while it draws, so ImGui's own parts (text fields, popups) look the same as in the menu.
struct Scope {
    bool pushed = false;
    Scope() {
        Context& c = ctx();
        if (c.in_render) return;
        if (c.body) ImGui::PushFont(c.body, c.fs);
        push_style();
        c.in_render = pushed = true;
    }
    ~Scope() {
        if (!pushed) return;
        Context& c = ctx();
        pop_style();
        if (c.body) ImGui::PopFont();
        c.in_render = false;
    }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;
};

inline UiControlState& state(ImGuiID id) { return ctx().control_states[id]; }

// The width a control may take: the content region's, or less inside a PushItemWidth() (a
// Group::custom row pushes its own width, so controls stay inside the card).
inline float avail_w() {
    float a = ImGui::GetContentRegionAvail().x;
    if (ImGui::GetCurrentWindowRead()->DC.ItemWidthStack.Size > 0) a = std::min(a, ImGui::CalcItemWidth());
    return std::max(1.f, a);
}

// A labelled control spans the content region; a bare one has its natural width (or ImGui's item
// width). SetNextItemWidth() wins over both.
inline float row_width(bool labelled, float natural) {
    ImGuiContext& g = *GImGui;
    if (ctx().row_width_now > 0.f) return ctx().row_width_now;   // a component's row: its exact width
    if (g.NextItemData.HasFlags & ImGuiNextItemDataFlags_HasWidth) return std::max(1.f, ImGui::CalcItemWidth());
    if (labelled) return avail_w();
    return natural > 0.f ? natural : std::max(1.f, ImGui::CalcItemWidth());
}

// Runs a control's body inside its id scope and one item group.
template <class F> bool control(const char* label, F&& body) {
    Scope scope;
    std::string shown = shown_label(label);
    RowSpec r;
    r.label = shown.c_str();
    bool labelled = !shown.empty();
    Context& c = ctx();
    float prev_width = c.row_width_now;
    c.row_width_now = 0.f;   // nested controls (a popover's) size themselves
    if (c.next_width > 0.f) { c.row_width_now = c.next_width; c.next_width = 0.f; }   // set_next_width()
    if (c.next_row) {   // the control of a component's row: the row's label, tooltip, decorations and width
        r = item_row(*c.next_row);
        r.label_reserve = c.next_row_reserve;
        labelled = true;
        c.row_width_now = c.next_row_width;
        c.next_row = nullptr;
    }
    ImGui::PushID(label);
    ImGui::BeginGroup();
    bool changed = body(r, labelled);
    c.row_width_now = prev_width;
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}

} // namespace ui
} // namespace ts
