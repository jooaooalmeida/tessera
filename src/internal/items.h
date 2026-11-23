// Tessera internals: items (rows in a group) and the control cores they draw with. Not part of the public API.
#pragma once

namespace ts {

// ---------------------------------------------------------------------------------------------
// Items
// ---------------------------------------------------------------------------------------------
enum ItemType {
    IT_Toggle, IT_Checkbox, IT_SliderF, IT_SliderI, IT_Range, IT_Combo, IT_Multi, IT_Select,
    IT_Color, IT_Key, IT_Input, IT_Button, IT_Text, IT_Separator, IT_Custom,
    IT_Segmented, IT_Curve, IT_List, IT_Preview, IT_ComboText, IT_Control
};

// A cached folder listing. Rescanned when it comes back into view, when the app regains focus, or
// after Tessera changes the folder itself (files_epoch), never on a timer: scanning a folder on the
// UI thread can stall on slow or network drives and under antivirus scans.
struct Rescan {
    int epoch = -1, frame = -2;
    bool due(int files_epoch) {
        int f = ImGui::GetFrameCount();
        bool d = epoch != files_epoch || frame < f - 1;
        epoch = files_epoch;
        frame = f;
        return d;
    }
};

// Runtime state of one control: the slider's inline editor and dragged knob, the colour picker's
// hue (kept when saturation or value hit 0, per gradient stop) and edited stop. Items keep one each;
// ts::ui controls keep theirs in the context, by id.
struct ControlState {
    float hsv[2][3] = {{0, 0, 0}, {0, 0, 0}};
    int stop = 0;
    bool editing = false;
    char edit_buf[32] = {};
    int handle = 0;
};

struct Item {
    ItemType type;
    std::string id, label, tooltip, fmt, hint, badge, reason;
    std::string label_src, tooltip_src, badge_src;  // as written in code (translations map from these)
    std::vector<std::string> options, options_src;
    std::vector<std::string> values;               // IT_ComboText: stored value per option
    std::function<void(std::vector<std::string>&, std::vector<std::string>&)> refresh;   // IT_ComboText
    Group* group = nullptr;
    Setting* s = nullptr;
    Setting* color = nullptr;   // attached swatch (toggles)
    Setting* bind = nullptr;    // attached keybind (toggles)
    bool alpha = true, color_alpha = true;
    float fmin = 0, fmax = 1;
    int imin = 0, imax = 1;
    int rows = 4;
    float height = 0.f;         // preview height (100% scale)
    std::function<void()> action;
    std::function<void(float)> custom;
    std::function<void(ImDrawList*, ImVec2, ImVec2)> draw;
    std::function<bool()> visible, enabled;
    std::string icon;
    bool primary = false;
    ImGuiID uid = 0;

    // runtime
    ControlState cs;            // slider editor, colour picker
    // IT_Control: the host draws the control (value: the setting's value, or nullptr for custom_row)
    std::function<bool(ControlCtx&, void*)> control_fn;
    ControlOpts control_opts;
    // rows of the host's own in the right-click menu (Ref::menu_item)
    struct MenuEntry { std::string label, icon; std::function<void()> fn; };
    std::vector<MenuEntry> menu;
    int handle = 0;             // curve: which point is dragged
    float last_h = 24.f;        // custom items: measured height
    // list editor (runtime): rows animate in, out and between places by entry
    struct ListRow { std::string key; int dup = 0; float y = 0.f, t = 0.f, lift = 0.f, order = 0.f; bool alive = true; };
    std::string add_buf;        // new entry
    std::vector<ListRow> list_rows;
    bool list_init = false;
    float list_rows_shown = 1.f; // rows the box is tall enough for (eased)
    int drag_row = -1;          // entry being dragged
    float drag_grab = 0.f;      // where in the row it was grabbed
    Rescan rescan;              // IT_ComboText: when to call refresh
    ImVec2 swatch_min, swatch_max;   // attached colour swatch this frame (empty when not drawn)
    bool ctx_color = false;     // the right-click menu was opened on the swatch: it acts on the colour
};

} // namespace ts
