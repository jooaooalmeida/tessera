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
// An option of a combo or multi list: a name, and optionally an icon, greyed out, or a heading.
struct Option {
    std::string label;
    const char* icon = nullptr;     // TS_ICON_* before the name
    bool enabled = true;            // false: shown greyed out, can't be picked
    bool header = false;            // a heading over the options after it (no label: a separator line); never picked
    Option() = default;
    Option(std::string l) : label(std::move(l)) {}
    Option(const char* l) : label(l) {}
    Option(std::string l, const char* ic, bool en = true) : label(std::move(l)), icon(ic), enabled(en) {}
    static Option heading(std::string label) { Option o(std::move(label)); o.header = true; return o; }
    static Option separator() { Option o; o.header = true; return o; }
};
// Combos: a field that opens the list. The value is the option's position in the list (headings
// and separators count, but are never picked). The open list takes the arrow keys, Home / End,
// Enter and Esc; typing jumps to the option that starts with what was typed, and lists of more
// than 10 options get a search field (accents, case and small typos don't matter).
bool combo(const char* label, int* sel, const std::vector<std::string>& options);
bool combo(const char* label, int* sel, const std::vector<Option>& options);
bool combo(const char* label, int* sel, std::initializer_list<const char*> options);
bool multi(const char* label, uint64_t* mask, const std::vector<std::string>& options);
bool multi(const char* label, uint64_t* mask, const std::vector<Option>& options);
bool multi(const char* label, uint64_t* mask, std::initializer_list<const char*> options);
// How a text field behaves.
struct InputOpts {
    std::string hint;               // grey text while the field is empty
    bool on_enter = false;          // return true only when Enter is pressed (an "add" field), not on every edit
    bool password = false;          // dots instead of the text; copying out is off
    int max_length = 0;             // bytes; 0: no limit
    std::string allow;              // only these characters can be typed ("" : any)
    const char* icon = nullptr;     // TS_ICON_* at the start of the field (a magnifier for a filter)
    bool clear_button = false;      // an x at the end that empties the field
    // "" when the text is fine, else why it isn't: the field turns red and says so when hovered.
    std::function<std::string(const std::string&)> validate = nullptr;
};
// on_enter: return true only when Enter is pressed in it (an "add" field), not on every edit.
bool input(const char* label, std::string* text, const char* hint = nullptr, bool on_enter = false);
bool input(const char* label, std::string* text, const InputOpts& o);
// A number you drag: drag sideways on it to change the value (Shift: finer, Ctrl: faster), click it
// to type one, scroll the wheel over it to step.
struct DragOpts {
    float speed = 0.f;              // value per pixel dragged; 0: (max - min) / 300, or 0.01 when unbounded
    float min = -FLT_MAX, max = FLT_MAX;
    const char* fmt = nullptr;      // printf format; nullptr: "%.2f" (ints: "%d")
};
bool drag(const char* label, float* v, const DragOpts& o = {});
bool drag(const char* label, int* v, const DragOpts& o = {});
// Two or three numbers side by side (a position, a size, an offset), each dragged like drag(), each
// with its axis letter. vec4 adds W.
bool vec2(const char* label, float v[2], const DragOpts& o = {});
bool vec3(const char* label, float v[3], const DragOpts& o = {});
bool vec4(const char* label, float v[4], const DragOpts& o = {});
// A colour gradient: drag a stop to move it, click the bar to add one, click a stop to pick its
// colour, drag a stop off the bar (or right-click it) to remove it. Keeps at least two stops.
bool gradient(const char* label, Gradient* g);
// A path with a button that opens the system's file (or folder) dialog. The field can be typed into too.
struct FileOpts {
    bool folder = false;            // pick a folder instead of a file
    bool save = false;              // a save dialog (asks before replacing a file)
    // {"Configs", "*.json;*.cfg"}: what the dialog lists (files only)
    std::vector<std::pair<std::string, std::string>> filters;
    std::string title;              // the dialog's title ("" : the system's)
    std::string hint;               // grey text while the field is empty
};
bool file_field(const char* label, std::string* path, const FileOpts& o = {});
// The dialog without a field: done gets the picked path ("" when cancelled), on the main thread
// during a later frame. The system dialog opens on its own thread, so the frame never waits.
void open_file_dialog(const FileOpts& o, std::function<void(std::string path)> done);
// Replace the system dialog (an app with its own file browser, or a platform Tessera doesn't
// know): called on the main thread; call done once, from any thread.
using FileDialog = std::function<void(const FileOpts& o, std::function<void(std::string path)> done)>;
void set_file_dialog(FileDialog fn);
bool color(const char* label, ImVec4* c, bool alpha = true);
bool keybind(const char* label, Keybind* k);    // click to capture, right-click for hold / toggle / always
// The same on a setting: the colour picker also edits the colour's animation (rainbow, pulse,
// gradient), and the key chip is the setting's own (Var::active() knows it's capturing). They
// change the setting as Var::set() does (on_change, undo, configs) and return true when they did.
bool color(const char* label, Var<ImVec4> v, bool alpha = true);
bool keybind(const char* label, Var<Keybind> k);
void badge(const char* text);                   // a small accent pill ("NEW") at the cursor
// The colour picker's eyedropper: given a point on the screen (pixels, ImGui's coordinates), the
// colour there. Only the app can read the screen (its swap chain, the desktop), so the picker shows
// the eyedropper once this is set. Return false when the point can't be read.
using Eyedropper = std::function<bool(ImVec2 screen_pos, ImVec4* out)>;
void set_eyedropper(Eyedropper fn);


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

// The built-in rows on plain values, for windows of your own (each keeps its state by id).
bool stepper(const char* label, int* v, int min, int max, int step = 1, const char* fmt = "%d");
bool radio(const char* label, int* sel, const std::vector<std::string>& options);
bool chips(const char* label, uint64_t* mask, const std::vector<std::string>& options);
// An always-open list; rows: how many show before it scrolls.
bool select(const char* label, int* sel, const std::vector<std::string>& options, int rows = 4);
bool textarea(const char* label, std::string* text, const char* hint = nullptr, int lines = 4);
bool date(const char* label, int* day, const CalendarOpts& o = {});
bool date_range(const char* label, int* from, int* to, const CalendarOpts& o = {});
bool curve(const char* label, Curve* c);
bool list(const char* label, std::vector<std::string>* items, const char* hint = nullptr);
// A bar filled to fraction (0..1), the percentage in fmt on the right.
void progress(const char* label, float fraction, const char* fmt = "%.0f%%");
// The colour and default icon of an alert (and of toasts).
enum class Tone : uint8_t {
    Info,      // neutral information (style::Colors::info)
    Success,   // something went well (success)
    Warning,   // needs attention (warning)
    Danger,    // something is wrong or destructive (danger)
};
// A callout: a tinted box with an icon, a bold title and a wrapping body (either may be empty).
void alert(const char* title, const char* body, Tone tone = Tone::Info, const char* icon = nullptr);

// Layout helpers for windows of your own.
// A collapsible section: a header with a chevron; the content slides open and closed. True while
// the content shows (draw it, then end_section()). The open state is kept by id.
bool begin_section(const char* label, bool default_open = true, const char* icon = nullptr);
void end_section();
// Tabs inside a card: labels in a row, an underline that slides to the picked one. True when the
// pick changed. Draw the picked tab's content after it.
bool tabs(const char* id, int* sel, const std::vector<std::string>& labels);
bool tabs(const char* id, int* sel, std::initializer_list<const char*> labels);
// A tree: nodes with a chevron, nested by calling tree_node() again while one is open.
struct TreeOpts {
    const char* icon = nullptr;     // TS_ICON_* before the label
    bool default_open = false;
    bool leaf = false;              // no children: no chevron, never open
    bool selected = false;          // highlighted
};
// True while the node is open: draw its children, then tree_pop(). clicked: set when the row was clicked.
bool tree_node(const char* label, const TreeOpts& o = {}, bool* clicked = nullptr);
void tree_pop();
// A table in Tessera's colours on ImGui's tables: fill it with ImGui::TableNextRow() /
// ImGui::TableNextColumn() (or ui::table_row) between begin_table() and end_table().
struct TableOpts {
    float height = 0.f;             // design px; 0: grow with the rows, else scroll inside
    bool striped = true;            // every other row tinted
    bool resizable = true;          // drag the column borders
    bool sortable = false;          // click a header to sort (read it with table_sort)
};
bool begin_table(const char* id, std::initializer_list<const char*> headers, const TableOpts& o = {});
bool begin_table(const char* id, const std::vector<std::string>& headers, const TableOpts& o = {});
// A row of plain text cells (any column count up to the table's).
void table_row(std::initializer_list<const char*> cells);
// The column to sort by and the direction, when sortable and the user asked for a new order (true
// once per change; sort your rows then).
bool table_sort(int* column, bool* ascending);
void end_table();

// How well text matches a search query, the way the menu's search matches rows: every word of the
// query must match a word of text; accents, case and small typos don't matter. -1: no match,
// higher: a better match (use it to sort).
int match(std::string_view text, std::string_view query);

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
bool any_popup_open();                   // a popover, context menu or modal is open (or fading out)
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
// Buttons along the bottom of the modal's content, right-aligned in the order given (put the main
// action last). Returns the index of the one clicked, or -1. Enter clicks the last enabled primary one.
struct FooterButton {
    const char* label = "";
    const char* icon = nullptr;
    bool primary = false;
    bool danger = false;
    bool enabled = true;
};
int modal_footer(std::initializer_list<FooterButton> buttons);
// A ready-made question: open_modal(id), then call confirm() every frame. Yes / No once answered
// (the modal closes itself), None while it's open or closed.
struct ConfirmOpts {
    const char* title = nullptr;
    const char* message = nullptr;  // wraps
    const char* yes = nullptr;      // nullptr: "Confirm"
    const char* no = nullptr;       // nullptr: "Cancel"
    bool danger = false;            // a red confirm button (deleting something)
    const char* icon = nullptr;     // TS_ICON_* by the title
};
enum class Answer : uint8_t { None, Yes, No };
Answer confirm(const char* id, const ConfirmOpts& o);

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
    // Problems to underline (a compiler's or a script runtime's errors); hovering one shows its message.
    struct Mark {
        int line = 1;               // from 1
        int column = 0;             // from 1; 0: the whole line
        int length = 0;             // characters from column; 0: to the end of the word
        std::string message;
        bool warning = false;       // yellow instead of red
    };
    std::vector<Mark> marks;
    int* go_to_line = nullptr;      // in: when > 0 the editor scrolls there, puts the cursor on it and sets it back to 0
};
// A code editor in the content region's width (or set_next_width): monospace, highlighted, line
// numbers, auto-indent, Tab / Shift+Tab, and ImGui's text editing (undo, selection, clipboard).
// Ctrl+F finds, Ctrl+H replaces, Ctrl+G goes to a line, Ctrl+/ comments the selected lines out (or
// back in), and the bracket matching the one at the cursor is highlighted.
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
    ImGuiKeyChord shortcut = 0;     // shown as the hint (when there's none) and clicks the item while the menu is open
};
bool menu_item(const char* label, const MenuItemOpts& o = {});   // true when clicked
void menu_separator();
// A row that opens a menu beside it when hovered (or clicked, or Right arrow): true while the
// submenu is visible, draw its items, then end_submenu().
bool begin_submenu(const char* label, const char* icon = nullptr, float width = 0.f);
void end_submenu();
} // namespace ui

} // namespace ts
