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

// What a ts::ui control keeps between frames (in the context, by id): the slider's inline
// editor and dragged knob, the colour picker's hue and edited stop.
struct UiControlState {
    detail::SliderState slider;
    detail::ColorState color;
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
};

// Tessera's side of component::Base: the private link from a component to its row.
struct RowAccess {
    static void attach(component::Base& c, Row* r) { c.row_ = r; }
    static size_t list_entries(const component::List& l) { return l.state_.rows.size(); }   // tests
};
} // namespace detail

} // namespace ts
