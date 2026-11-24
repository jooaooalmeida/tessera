#pragma once
// ts::ui: immediate-mode controls on plain values, tooltips, popovers and menus.
#include "draw.h"

namespace ts {

// Immediate-mode controls, tooltips, popovers and menus: the built-in ones, usable on plain values
// in any ImGui window (or overlay, or Group::control). Calls work inside and outside ts::render().
namespace ui {
// Controls on plain values. Each returns true when it changed the value (buttons: when clicked).
// Labels follow ImGui's convention: the text before "##" is shown, the whole string is the id.
// With a visible label the control draws a menu row (label left, control right) as wide as the
// content region (or SetNextItemWidth); with only "##id" it draws the bare control. Each control
// is one ImGui item group, so ui::tooltip() and ImGui::IsItemHovered() right after it apply to all of it.
struct ButtonOpts {
    const char* icon = nullptr;     // TS_ICON_*, before the label
    bool primary = false;           // filled with the accent
    bool danger = false;            // destructive: red
    ImVec2 size = ImVec2(0, 0);     // design px; x 0: fit the label, x < 0: fill the row; y 0: a field's height
    ImVec2 size_px = ImVec2(0, 0);  // the size in pixels instead, for layouts that compute their own (wins when x > 0)
};
bool button(const char* label, const ButtonOpts& o = {});
struct IconButtonOpts {
    bool lit = false;               // on / active: accent tint (e.g. a toggled tool, an open popover)
    bool round = false;             // a circle instead of a rounded square
    bool flat = false;              // no background until hovered (toolbars over content)
    float size = 0.f;               // design px; 0: a field's height
    const char* tooltip = nullptr;
};
bool icon_button(const char* id, const char* icon, const IconButtonOpts& o = {});
// reserve: pixels kept free before the switch (or at the right end of a checkbox row) for
// something drawn there, like a colour swatch; the row's click area stops short of it.
bool toggle(const char* label, bool* v, float reserve = 0.f);
bool checkbox(const char* label, bool* v, float reserve = 0.f);
// How a slider maps and snaps its value (Ref::step, log_scale, ticks, stop, soft_range set these on rows).
struct SliderStop { float value; std::string label; };
struct SliderOpts {
    float step = 0.f;               // > 0: values snap to min + k * step
    bool log = false;               // logarithmic track (needs min > 0)
    int ticks = 0;                  // evenly spaced tick marks (>= 2)
    std::vector<SliderStop> stops;  // labelled ticks under the track; the knob snaps to them when near
    bool soft = false;              // typed values may go past min / max
};
// The height of a labelled slider row with these options (stops add a line of labels), pixels.
float slider_height(const SliderOpts& o = {});
// Without a visible label a slider is just the track and shows its value as a tooltip.
bool slider(const char* label, float* v, float min, float max, const char* fmt = "%.1f", const SliderOpts& o = {});
bool slider(const char* label, int* v, int min, int max, const char* fmt = "%d", const SliderOpts& o = {});
bool range(const char* label, ImVec2* lo_hi, float min, float max, const char* fmt = "%.0f", const SliderOpts& o = {});
bool segmented(const char* label, int* sel, std::initializer_list<const char*> options);
bool segmented(const char* label, int* sel, const std::vector<std::string>& options);
bool combo(const char* label, int* sel, const std::vector<std::string>& options);
bool multi(const char* label, uint64_t* mask, const std::vector<std::string>& options);
// on_enter: return true only when Enter is pressed in it (an "add" field), not on every edit.
bool input(const char* label, std::string* text, const char* hint = nullptr, bool on_enter = false);
bool color(const char* label, ImVec4* c, bool alpha = true);
bool keybind(const char* label, Keybind* k);    // click to capture, right-click for hold / toggle / always
// The same on a setting: the colour picker also edits the colour's animation (rainbow, pulse,
// gradient), and the key chip is the setting's own (Var::active() knows it's capturing). They
// change the setting as Var::set() does (on_change, undo, configs) and return true when they did.
bool color(const char* label, Var<ImVec4> v, bool alpha = true);
bool keybind(const char* label, Var<Keybind> k);
void badge(const char* text);                   // a small accent pill ("NEW") at the cursor

// Month calendars (the date pickers' popovers), on days as component::date_days() counts them.
// The calendar remembers the month it shows; each time it appears it starts on the picked date's.
struct CalendarOpts {
    int first = -719162;            // the earliest date that can be picked (0001-01-01)
    int last = 2932896;             // the latest (9999-12-31)
    bool today_button = true;       // a "Today" button under the grid (single-date calendars)
};
// Pick one date: true when a day (or Today) was clicked, so a popover can close.
bool calendar(const char* id, int* day, const CalendarOpts& o = {});
// Pick a range with two clicks (first and last day, in either order; hovering previews it): true
// once the second click sets both. Until then *from and *to are unchanged.
bool calendar_range(const char* id, int* from, int* to, const CalendarOpts& o = {});

// Tessera's tooltip (short delay, fade, wraps) for the last item, like ImGui::SetItemTooltip.
void tooltip(const char* text);
// The same for any target: call every frame while it's hovered. key identifies the target.
void tooltip(bool hovered, const void* key, const char* text);
// Take the keyboard focus away from the active control (a text field stops editing).
void release_focus();
// The next control is exactly px pixels wide (ImGui::SetNextItemWidth rounds down to whole pixels).
void set_next_width(float px);

// Popovers: animated panels anchored to the control that opened them. They fade and slide in and
// out, close on a press outside or Esc, and only one is open at a time (except popovers opened from
// inside another, which stay open together). Ids use the current ImGui id stack: open and begin a
// popover in the same window.
enum class Side { Below, Above, Right, Left };
struct PopoverOpts {
    float width = 0.f;          // design px; 0: fit the content
    Side side = Side::Below;    // flips to the opposite side when there's no room on this one
    float align = 0.f;          // along the anchor: 0 start (left / top edges line up), 0.5 centre, 1 end
    float gap = 6.f;            // design px between the anchor and the popover
    float padding = 6.f;        // design px inside
    Box anchor = {};            // screen rect to attach to; all zero: the rect captured by open_popover
};
void open_popover(const char* id);       // anchored to the last item (call right after the button)
void toggle_popover(const char* id);     // open, or close if open: the opener's click toggles
void close_popover(const char* id = nullptr);   // nullptr: the popover being drawn
bool popover_open(const char* id);
// True while the popover is visible (also while it fades out): draw its content, then end_popover().
bool begin_popover(const char* id, const PopoverOpts& o = {});
void end_popover();
// Right-click menus: a popover anchored at the mouse, flipping left / up near the screen edges.
void open_context_menu(const char* id);
bool begin_context_menu(const char* id, float width = 0.f);
void end_context_menu();

// Modals: a card over the menu (over the whole screen while the menu is hidden) with a dimmed
// backdrop, for work that needs room and focus: an editor, a form, a confirmation. One at a time;
// popovers opened inside it stack above it. Unlike popover ids, modal ids are global (not tied to
// the ImGui id stack), so open_modal() works from anywhere. Open it, then draw it every frame:
//   if (ui::button("Edit")) ui::open_modal("editor");
//   if (ui::begin_modal("editor", {.title = "main.lua", .icon = TS_ICON_CODE})) { ...; ui::end_modal(); }
struct ModalOpts {
    const char* title = nullptr;    // the header's bold line
    const char* subtitle = nullptr; // a muted line beside it (a path, a status)
    const char* icon = nullptr;     // TS_ICON_* before the title
    ImVec2 size = ImVec2(0, 0);     // design px; 0 on an axis: 88% of the menu (or screen) that way
    float padding = 16.f;           // design px around the content
    bool dismissable = true;        // the X, Esc and a click on the backdrop close it
    // Asked before one of those closes it: return false to keep it open (unsaved changes...).
    std::function<bool()> on_close = nullptr;
};
void open_modal(const char* id);
// Close it (nullptr: the modal being drawn). Unlike the X, this skips on_close.
void close_modal(const char* id = nullptr);
bool modal_open(const char* id);
// True while the modal is visible (also while it fades out): draw its content, then end_modal().
// The content area starts at the cursor; ImGui::GetContentRegionAvail() is its size.
bool begin_modal(const char* id, const ModalOpts& o = {});
void end_modal();

// Syntax highlighting rules for code_editor(). The built-in languages cover the usual cases; make
// your own by filling the fields (an empty list or string turns that rule off).
struct CodeLanguage {
    std::string name;                              // shown by editors ("Lua")
    std::vector<std::string> keywords;             // control words: if, for, return...
    std::vector<std::string> types;                // type names and constants: int, true, nil...
    std::vector<std::string> builtins;             // library names: print, ipairs, std...
    std::string line_comment;                      // "--", "//", "#"
    std::string block_comment_start, block_comment_end;   // "--[[" "]]", "/*" "*/"
    std::string block_string_start, block_string_end;     // multi-line strings: "[[" "]]", "\"\"\"" "\"\"\""
    std::string quotes = "\"'";                    // characters that start and end a string
    std::string preprocessor;                      // a line starting with this is a directive ("#")
    // A line ending with one of these indents the next one (Enter keeps the indentation otherwise).
    std::vector<std::string> indent_after = {"{", "(", "["};
    static const CodeLanguage& plain();            // no highlighting
    static const CodeLanguage& lua();
    static const CodeLanguage& cpp();              // C and C++ (and HLSL / GLSL, close enough)
    static const CodeLanguage& python();
    static const CodeLanguage& json();
};
struct CodeEditorOpts {
    const CodeLanguage* language = nullptr;   // nullptr: plain text
    float height = 0.f;             // design px; 0: the rest of the content region
    bool line_numbers = true;
    bool read_only = false;
    int tab_size = 4;               // spaces Tab inserts (Shift+Tab removes them)
    int* cursor_line = nullptr;     // out: the cursor's line and column, from 1 (status bars)
    int* cursor_column = nullptr;
};
// A code editor in the content region's width (or set_next_width): monospace, highlighted, line
// numbers, auto-indent, Tab / Shift+Tab, and ImGui's text editing (undo, selection, clipboard).
// True in frames where the text changed.
bool code_editor(const char* id, std::string* text, const CodeEditorOpts& o = {});

// Menu content (inside a popover or context menu).
void menu_header(const char* title, const char* hint = nullptr);
struct MenuItemOpts {
    const char* icon = nullptr;     // TS_ICON_*
    const char* hint = nullptr;     // right-aligned, e.g. a shortcut or a language code
    bool checked = false;           // a check mark on the right
    bool enabled = true;
    bool danger = false;            // destructive action: red
    bool keep_open = false;         // false: a click closes the popover
};
bool menu_item(const char* label, const MenuItemOpts& o = {});   // true when clicked
void menu_separator();
} // namespace ui

} // namespace ts
