// Tessera internals: rows in a group. Not part of the public API.
#pragma once

namespace ts {

// ---------------------------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------------------------
namespace detail {
// The slider's inline editor and dragged knob.
struct SliderState {
    bool editing = false;
    char edit_buf[32] = {};
    int handle = 0;           // range sliders: the dragged end (0 low, 1 high)
    int end_step = 0;         // the press began on an end of the track: -1 steps down, +1 up (repeats while held)
};
// The colour picker's hue / saturation / value per gradient stop (hue kept at grey) and edited stop.
struct ColorState {
    float hsv[2][3] = {{0, 0, 0}, {0, 0, 0}};
    int stop = 0;
};
} // namespace detail

// An open combo list: the highlighted option, what was typed to jump, the search.
struct ComboState {
    int hl = -1;                 // the highlighted option (keyboard and mouse)
    std::string typed;           // letters typed to jump (short lists)
    double typed_at = -10.0;
    std::string search;          // the search field (long lists)
    bool focus_search = false, was_open = false, scroll_to_hl = false;
};
// A dragged number: typing into it, and the drag's start.
struct DragState {
    bool editing = false, focus = false;
    char buf[32] = {};
    float start = 0.f;           // the value when the drag began
    float travel = 0.f;          // pixels dragged (a click without travel types instead)
    int edit_frames = 0;         // frames since typing began
};
// ui::begin_section's frame, closed by end_section
struct SectionFrame {
    ImVec2 start;                // where the content starts
    float w = 0.f, t = 1.f;      // width, open animation
    ImGuiID height_id = 0;       // the content's height, measured each frame (state storage)
    bool clipped = false, pushed_scope = false;
};
// What a ts::ui control keeps between frames (in the context, by id): the slider's inline
// editor and dragged knob, the colour picker's hue and edited stop, the combo's list.
struct UiControlState {
    detail::SliderState slider;
    detail::ColorState color;
    ComboState combo;
    DragState drag[4];
    int stop = -1;               // gradient: the stop being dragged / picked
};

namespace detail {
// A row in a group: the part every component shares. Tessera owns it (label, tooltip, badge,
// visibility, greying, the setting and its attachments, the right-click menu); comp is what it is.
struct Row {
    std::string id, label, tooltip, badge, reason;
    std::string label_src, tooltip_src, badge_src;  // as written in code (translations map from these)
    Group* group = nullptr;
    Setting* s = nullptr;       // the value (nullptr for display-only rows)
    Setting* color = nullptr;   // attached swatch (toggles)
    bool color_alpha = true;    // the attached swatch edits opacity
    std::function<bool()> visible, enabled;
    ImGuiID uid = 0;
    std::unique_ptr<component::Base> comp;   // what the row is
    bool header = false;        // owns its group's header switch: hidden, the card header draws it
    void* hosted = nullptr;     // a ts::ui control's value while it draws (rows outside groups)

    // runtime
    detail::ColorState color_state;     // the attached swatch's picker (phase 4: attachments)
    // where the label was drawn this frame (component::Base::draw_label), for the modified dot
    int label_frame = -1;
    ImVec2 label_at;
    float label_h = 0.f, label_end = 0.f;
    // rows of the host's own in the right-click menu (Ref::menu_item)
    struct MenuEntry { std::string label, icon; std::function<void()> fn; };
    std::vector<MenuEntry> menu;
    ImVec2 swatch_min, swatch_max;   // attached colour swatch this frame (empty when not drawn)
    float need_cw = 0.f;        // design px: the control drew past the left of its column; it gets this much from now on
    bool ctx_color = false;     // the right-click menu was opened on the swatch: it acts on the colour
    bool menu_rows = false;     // the component drew rows of its own in the right-click menu last time (menu())
    // search (Ref::keywords / searchable)
    std::string keywords;
    bool searchable = true;
    // Ref::confirm: the row edits a scratch copy; the setting changes when the user confirms
    std::string confirm_src, confirm;   // the question, as written / translated
    std::function<bool(const void*)> confirm_when;
    Value confirm_scratch;      // what the control shows and edits
    bool confirm_gesture = false;   // an edit is in progress (mouse held, field focused)
    bool confirm_pending = false;   // asking: the popover is open
    bool confirm_request = false;   // a keyboard change asks: open the popover when the row draws
};

// Tessera's side of component::Base: the private link from a component to its row.
struct RowAccess {
    static void attach(component::Base& c, Row* r) { c.row_ = r; }
    static size_t list_entries(const component::List& l) { return l.state_.rows.size(); }   // tests
};
} // namespace detail

} // namespace ts
