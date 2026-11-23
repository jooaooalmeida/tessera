// Tessera internals. Not part of the public API.
#pragma once
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"
#include "imgui_internal.h"

#include <cmath>
#include <cstring>
#include <deque>
#include <string>
#include <unordered_map>

namespace ts {

// The implementation refers to these often; the public API keeps them in their modules.
using shell::Group;
using shell::Subtab;
using shell::Tab;
using shell::Options;
using shell::KeybindListMode;
using shell::Toast;
using shell::notify;
using shell::tab;
using settings::undo;
using settings::redo;
using animation::bezier;
using overlay::Overlay;
using overlay::Graph;
using overlay::Spectator;
using overlay::Anchor;
using OverlayOpts = overlay::Opts;
using i18n::Text;
using i18n::tr;
using ControlCtx = component::Ctx;
using ControlOpts = component::Opts;

// Tessera's own access to a handle's value: readable and writable, without firing on_change
// (the public API only offers value() and set()).
template <class T> T& raw(const Var<T>& v) { return *static_cast<T*>(detail::value(v.setting())); }

// ---------------------------------------------------------------------------------------------
// Scale. Every layout length is written in 100%-scale units with the _dp suffix (30_dp), so the
// whole interface follows the user's scale setting. Fonts are re-rasterised at the scaled size.
// ---------------------------------------------------------------------------------------------
extern float g_dp;
inline float operator""_dp(long double v) { return (float)v * g_dp; }
inline float operator""_dp(unsigned long long v) { return (float)v * g_dp; }
inline float dp(float v) { return v * g_dp; }

// ---------------------------------------------------------------------------------------------
// Values
// ---------------------------------------------------------------------------------------------
struct Value {
    Kind kind = Kind::Bool;
    bool b = false; int i = 0; float f = 0.f; ImVec4 c; Keybind k; uint64_t m = 0; std::string s; ImVec2 v;
    std::vector<std::string> l;
    Curve cv = Curve(std::initializer_list<ImVec2>{});   // empty: only curve values fill it (no allocation for the rest)
    void* ptr();
};
bool same_value(const Value& a, const Value& b);
std::string value_to_text(const Value& v);
bool value_from_text(Kind kind, const char* text, Value& out);
// sorted, inside the unit square, ends at x = 0 and 1, points at least 0.01 apart, at most kMaxPoints
void normalize_curve(Curve& c);

// A user-defined "key -> value" bind on a setting (hold Alt: FOV = 10, press K: next option).
enum VbAction : uint8_t { VB_Hold = 0, VB_Toggle = 1, VB_Cycle = 2 };
struct ValueBind {
    Keybind key;
    uint8_t action = VB_Hold;
    Value value;
    bool latched = false;   // toggle state (runtime)
    bool active = false;    // holding its value this frame (runtime)
};

// Animated colours: mode 0 static, 1 rainbow, 2 pulse (base <-> second colour), 3 gradient.
struct ColorFx { int mode = 0; float speed = 1.f; ImVec4 c2 = ImVec4(1, 1, 1, 1); bool has_c2 = false; };

// ---------------------------------------------------------------------------------------------
// Settings store
// ---------------------------------------------------------------------------------------------
struct Setting {
    std::string path;
    uint32_t key = 0;          // 21-bit hash of path, used by the config codec
    Kind kind = Kind::Bool;
    bool local = false;        // per-machine (not in shared configs)
    bool theme = false;        // part of a theme file
    bool history = true;       // undoable
    bool transient = false;    // runtime state only: never saved, loaded or reset by configs (host-controlled overlays)
    int index = 0;             // position in the store (undo shadow)

    Value cur, def;
    void* external = nullptr;
    std::vector<std::function<void()>> on_change;
    bool latch = false;        // keybind toggle state (runtime)
    bool loaded = false;       // local value already applied from disk at init
    Item* owner = nullptr;     // widget showing it (labels for undo toasts)
    const char* role = nullptr;// "colour" / "key" for attachments

    // companions: colour animation and value binds, stored as compact text
    Setting* fx = nullptr;
    Setting* vb = nullptr;
    std::string fx_cache; ColorFx fxp;
    std::string vb_cache; std::vector<ValueBind> vbinds;
    bool overridden = false;   // a value bind is holding a temporary value
    Value saved;               // the real value while overridden
    Value applied;             // the value of the bind that is holding it
    bool user_edit = false;    // edited on its widget while overridden: kept when the key is released

    void* ptr();
    bool is_default();
    void reset();
    Value stored();            // the value configs and undo see (ignores temporary overrides)
};

uint32_t path_key(std::string_view path);
Setting* make_setting(const std::string& path, Kind kind);
void fire_changed(Setting* s);
Value get_value(Setting* s);
void set_value(Setting* s, const Value& v);
// set the value configs and undo see: under a value bind it waits in `saved` until the key is released
void store_value(Setting* s, const Value& v);
// does the stored value equal v (compared in place, no copies)
bool stored_equals(Setting* s, const Value& v);
// clamp a value to what its widget allows (slider range, option count, ...)
void clamp_value(Setting* s, Value& v);
void sanitize(Setting* s);
std::string setting_label(Setting* s);
const ColorFx& color_fx(Setting* s);
void set_color_fx(Setting* s, const ColorFx& fx);
ImVec4 fx_second_color(Setting* s);   // second stop of a pulse / gradient (derived until the user sets one)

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

// ---------------------------------------------------------------------------------------------
// Theme
// ---------------------------------------------------------------------------------------------
// The palette is the public style::Colors (one type, so style::colors() is the theme itself).
using Theme = style::Colors;
// The user-editable neutrals of one mode (dark or light).
enum { PAL_Bg, PAL_Sidebar, PAL_Surface, PAL_Raised, PAL_Hover, PAL_Border, PAL_Text, PAL_Muted, PAL_Faint, PAL_Count };
struct Palette { ImVec4 c[PAL_Count]; };
Palette palette_default(bool dark);
Theme make_theme(const Palette& p, bool dark, ImVec4 accent, bool high_contrast);
Theme lerp(const Theme& a, const Theme& b, float t);

// Fades go through push_fade(): it multiplies the style alpha (so ImGui's own widgets fade too) and
// records the fade, so col() can tell it apart from BeginDisabled's dimming.
//
// A panel (the menu, a popup, a card overlay, a toast, a tooltip) fades in two stages with
// push_panel_fade(): its base (background, sidebar, card fill, shadow, drawn with panel_col) fades
// on its own over the first half, and everything on it fades over the second half, while the base
// is solid. Fading every layer at once can't look uniform with ordinary blending: each layer drawn
// translucently over the ones below ends up more opaque than the last (window 30%, card on it 51%,
// control on that 66%), so the parts of a panel come apart. Pop either kind with pop_fade().
void push_fade(float f);
void push_panel_fade(float f);
void pop_fade();
// a panel's base colour: follows the panel's base fade instead of its content fade
ImU32 panel_col(const ImVec4& c, float a = 1.f);
// The alpha factor colour c gets from the current style alpha. During a fade, colours that stand
// out from the background (white text on a dark card) fade faster than colours close to it (the
// card itself): with plain alpha the text would linger after its card has visually gone, so a
// fading panel would come apart instead of fading as one piece.
float style_alpha_for(const ImVec4& c);
// ImGui draws its own text (input fields) with plain alpha: this pushes Text and TextDisabled
// adjusted to fade like col() does. Pop with ImGui::PopStyleColor(2).
void push_text_colors(ImVec4 text, ImVec4 hint);
// Every colour goes through col(): it applies the current style alpha (fades, BeginDisabled).
inline ImU32 col(const ImVec4& c, float a = 1.f) { return ImGui::ColorConvertFloat4ToU32(ImVec4(c.x, c.y, c.z, c.w * a * style_alpha_for(c))); }
inline ImVec4 mix(const ImVec4& a, const ImVec4& b, float t) { return ImVec4(a.x + (b.x - a.x) * t, a.y + (b.y - a.y) * t, a.z + (b.z - a.z) * t, a.w + (b.w - a.w) * t); }
inline ImVec4 with_alpha(ImVec4 c, float a) { c.w = a; return c; }
inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
inline float saturate(float v) { return clampf(v, 0.f, 1.f); }
inline float ease_out(float t) { t = saturate(t); return 1.f - (1.f - t) * (1.f - t) * (1.f - t); }

// ---------------------------------------------------------------------------------------------
// Notifications / overlays
// ---------------------------------------------------------------------------------------------
struct ToastItem {
    ImGuiID id = 0;
    std::string title, body;
    Toast type;
    float duration, age = 0.f, y = -1.f, in = 0.f;
    bool closing = false;
};

class CustomOverlay : public Overlay {
public:
    std::function<ImVec2(ImDrawList*, ImVec2, float)> fn;
    bool style_fade = false;   // made with OverlayOpts: fades through the style like the built-in ones
    bool fades_with_style() const override { return style_fade; }
    ImVec2 draw(ImDrawList* dl, ImVec2 p, float a) override { return fn ? fn(dl, p, a) : ImVec2(0, 0); }
};
class Watermark : public Overlay {
public:
    bool fades_with_style() const override { return true; }
    ImVec2 draw(ImDrawList* dl, ImVec2 p, float a) override;
};
// Rows that fade and slide in and out by key instead of popping (keybind list, spectators).
struct RowAnim {
    struct Row { std::string key; float t = 0.f; bool alive = true; int order = 0; };
    std::vector<Row> rows;
    float empty_t = 1.f;
    int last_frame = -10;      // when the list re-appears, rows start settled (no reflow during the fade)
    void update(const std::vector<std::string>& keys);
    Row* find(const std::string& key);
};
struct BindRow { std::string key, label, chip; bool on = false; };
class KeybindList : public Overlay {
public:
    bool fades_with_style() const override { return true; }
    RowAnim anim;
    std::unordered_map<std::string, BindRow> last;   // rows keep their text while fading out
    Var<bool> show_all;                              // also list binds that aren't in effect
    ImVec2 draw(ImDrawList* dl, ImVec2 p, float a) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;
};
class SpectatorList : public Overlay {
public:
    bool fades_with_style() const override { return true; }
    std::function<std::vector<Spectator>()> fn;
    RowAnim anim;
    std::unordered_map<std::string, Spectator> last;   // rows keep their text while fading out
    ImVec2 draw(ImDrawList* dl, ImVec2 p, float a) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;
};

// Animated popups (widgets.cpp): plain windows with their own open state.
struct PopupState {
    bool open = false;
    float t = 0.f;
    int opened_frame = -1;
    ImVec2 opener_min, opener_max;   // a press here doesn't close it (the opener toggles it itself)
    float h = 0.f;                   // content height measured last frame
    float scale = 0.f;
    Box anchor;                      // captured when it opened: the opener's rect, or the mouse (context menus)
    ImGuiID parent = 0;              // the popup it was opened from: both stay open
    Box rect;                        // where it was drawn last frame
    float fit_w = 0.f;               // measured width, for popovers that fit their content
    float report_w = 0.f;            // widest menu row this frame (rows span the popover, so they report instead)
    bool measured = false;           // drawn once: h and fit_w are real
    bool style_pushed = false;       // a popover outside ts::render() pushed Tessera's style and font
    bool checks = false, checks_next = false;   // a menu row was checked (last frame / this frame)
    ImGuiID prev_current = 0;        // the popup being drawn when this one began (nesting)
};
// cap-height metrics cache (core.cpp)
struct CapMetrics { ImFont* f; float size, top, bottom; };

// ---------------------------------------------------------------------------------------------
// Undo history
// ---------------------------------------------------------------------------------------------
struct Change { int index; Value before, after; };
struct HistoryEntry { std::vector<Change> changes; double time = 0.0; };

// ---------------------------------------------------------------------------------------------
// Context
// ---------------------------------------------------------------------------------------------
struct Context {
    Options opt;
    bool open = true;
    float open_t = 0.f;
    float dt = 1.f / 60.f;          // animation delta: io.DeltaTime clamped to kMaxDt
    double time = 0.0;              // real seconds since init
    // needs_frame(): the ImGui frame in which something last moved, and the frame of the last render
    int busy_frame = -1, render_frame = -1;
    double last_change = -10.0;     // when a setting last changed (configs and per-machine values save shortly after)
    bool toast_hovered = false;     // wants_mouse(): Tessera-drawn things that aren't ImGui windows
    bool overlay_hovered = false;
    float scale = 1.f;

    std::vector<std::unique_ptr<Tab>> tabs;
    Tab* settings_tab = nullptr;
    Tab* active_tab = nullptr;

    std::deque<Setting> settings;   // deque: stable addresses
    std::unordered_map<std::string, Setting*> by_path;
    std::unordered_map<uint32_t, Setting*> by_key;

    std::unordered_map<ImGuiID, float> anims;
    Theme theme, target;
    ImFont* body = nullptr;
    ImFont* bold = nullptr;
    float fs = 14.f;                // scaled body size

    char search[96] = {};
    std::string last_search;
    int search_sel = 0;             // keyboard-selected result
    int search_count = 0;
    std::vector<Item*> search_items;
    Item* flash_item = nullptr;     // jumped-to setting: pulses and scrolls into view
    float flash_t = 0.f;
    bool flash_scroll = false;
    // tooltips
    const void* tip_key = nullptr;
    float tip_t = 0.f;
    int tip_frame = -1;
    std::string tip_text;
    bool tip_keep = false;          // this frame's tooltip stays up while a button is held
    bool tip_late = false;          // set after this frame's tips_frame(): shown next frame
    int tips_done_frame = -1;
    int right_consumed_frame = -1;   // a widget used this frame's right click (keybind mode menu)
    bool in_render = false;          // inside ts::render() (Tessera's style and font are pushed)
    // profile
    std::string user_name, user_status;
    Text user_status_text;          // when set (key non-empty), shown instead of user_status
    std::unordered_map<std::string, std::string> app_strings;   // keys seen by tr() / text(), for the template
    ImTextureID avatar = ImTextureID_Invalid;
    Var<ImVec2> menu_size;         // fraction of the display x10000 per axis, (-1,-1) = Options::size
    Var<ImVec2> menu_pos;          // fraction of the free space x10000, (-1,-1) = centred
    bool search_open = false;     // compact topbar: field expanded over the subtabs
    bool search_focus = false;    // focus the field next frame
    // key capture (keybind chips, value binds)
    const void* capture_id = nullptr;
    int capture_frames = 0;
    int capture_seen = -1;
    ImGuiKey capture_mod = ImGuiKey_None;   // a modifier pressed alone: bound on release
    bool capture_in_menu = false;           // the capturing chip is in the menu (not a host window)
    bool in_menu = false;                   // drawing the menu window

    std::vector<ToastItem> toasts;
    std::vector<std::unique_ptr<Overlay>> overlays;
    int overlays_sub_at = -1;               // where Settings > Overlays goes once an overlay exists
    bool keybinds_registered = false;       // the built-in keybind list (registered once the app has binds)
    Overlay* dragging = nullptr;
    float grid_t = 0.f;
    ImVec2 snap_guides = ImVec2(-1, -1);   // x / y of a centre guide being snapped to
    ImVec2 drag_offset;
    std::function<std::vector<std::string>()> watermark_fn;
    std::function<float()> ping_fn;


    // undo
    std::vector<Value> shadow;
    std::vector<HistoryEntry> undo, redo;
    bool history_ready = false;

    // translations
    std::unordered_map<std::string, std::string> lang;
    int lang_gen = 0;

    // config state
    std::string config_name;
    std::vector<uint8_t> config_snapshot;   // encoded state at last save/load
    std::vector<uint8_t> local_snapshot;
    std::vector<uint8_t> local_blob;        // per-machine file as read at init
    bool first_frame = true;
    float dirty_timer = 0.f;
    bool config_dirty = false;
    std::vector<config::Info> config_list;
    int config_selected = -1;
    Rescan config_rescan;
    std::string new_config_name;
    float delete_armed = 0.f;
    std::vector<config::Info> theme_list;
    int theme_selected = -1;
    Rescan theme_rescan;
    int files_epoch = 0;                    // bumped when the config / theme / language folders may have changed
    bool app_focused = true;
    std::string new_theme_name;
    float theme_delete_armed = 0.f;

    // per-context UI state (kept here, not in statics, so shutdown() + init() starts clean)
    std::unordered_map<ImGuiID, PopupState> popups;
    std::unordered_map<ImGuiID, ControlState> control_states;   // ts::ui controls, by id
    ImGuiID current_popup = 0;
    ImVec2 ctx_menu_at, vb_menu_at, group_menu_at;
    Tab* scope_tab = nullptr;      // right-clicked tab or subtab (scope_sub set) for the scope menu
    Subtab* scope_sub = nullptr;
    ImVec2 scope_at;
    bool scope_request = false;    // open the scope menu at the menu window's level this frame
    std::unordered_map<std::string, float> search_heights;
    std::vector<CapMetrics> cap_cache;
    Tab* tab_slide_from = nullptr;
    Tab* tab_slide_to = nullptr;
    float tab_slide = 1.f;
    Tab* sub_slide_tab = nullptr;
    int sub_slide_from = 0, sub_slide_to = 0;
    float sub_slide = 1.f;
    bool menu_moving = false;
    int resize_axes = 0;
    ImVec2 resize_px;              // menu size in pixels while it's being resized
    const void* last_page = nullptr;
    std::unordered_map<const char*, const char*> ui_cache;   // ui_text(): by key address
    int ui_cache_gen = -1;
    ImGuiID toast_counter = 0;
    bool fonts_loaded = false;
    bool in_widget = false;    // inside draw_item: value changes there are the user's edits
    float fade = 1.f;          // product of the active fade factors (content)
    float panel = 1.f;         // alpha of the innermost panel's base
    std::vector<ImVec2> fade_stack;   // (fade, panel) to restore

    // built-in settings
    Var<bool> dark;
    Var<ImVec4> accent;
    Var<Keybind> menu_key;
    Var<bool> sidebar_collapsed;
    Var<float> anim_speed;
    Var<int> scale_pct;
    Var<bool> reduced_motion;
    Var<bool> high_contrast;
    Var<std::string> language;
    Var<std::string> last_config;           // name of the config loaded or saved last (per machine)
    Var<bool> load_last;                    // load it on start
    std::string config_name_seen;           // config_name as last copied into last_config
    Setting* pal[2][PAL_Count] = {};        // [light, dark] palettes
    float sidebar_t = 0.f;
};

Context& ctx();
bool has_ctx();
inline bool reduced_motion() { return ctx().reduced_motion.valid() && raw(ctx().reduced_motion); }
// motion distance: 0 with reduced motion
inline float motion_px(float v) { return reduced_motion() ? 0.f : v; }
float anim_k(float speed);   // per-frame easing factor for a speed (applies anim speed / reduced motion)
// The longest animation step: hosts that render on demand hand over a delta of seconds after an
// idle stretch, which would finish every animation in one frame (a toast would just appear).
constexpr float kMaxDt = 1.f / 30.f;
// something is still moving: needs_frame() stays true this frame
inline void keep_animating() { ctx().busy_frame = ImGui::GetFrameCount(); }
// v += (target - v) * k, snapped to target within eps; keeps needs_frame() true while it moves
float ease_toward(float& v, float target, float k, float eps = 0.002f);

// animation helpers: frame-rate independent exponential easing keyed by ImGui IDs
float anim(ImGuiID id, float target, float speed = 14.f, float init = -1.f);
float anim(const char* str_id, float target, float speed = 14.f);

// ImGui version compatibility (>= 1.92). 1.92.8 swapped thickness/flags in AddRect/AddPolyline,
// 1.93 renamed the rounding flags.
inline void stroke_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 c, float rounding, float thickness) {
#if IMGUI_VERSION_NUM >= 19280
    dl->AddRect(a, b, c, rounding, thickness, 0);
#else
    dl->AddRect(a, b, c, rounding, 0, thickness);
#endif
}
inline void polyline(ImDrawList* dl, const ImVec2* pts, int n, ImU32 c, float thickness) {
#if IMGUI_VERSION_NUM >= 19280
    dl->AddPolyline(pts, n, c, thickness, 0);
#else
    dl->AddPolyline(pts, n, c, 0, thickness);
#endif
}
#if IMGUI_VERSION_NUM >= 19300
#define TS_ROUND_LEFT ImDrawFlags_RoundLeft
#define TS_ROUND_RIGHT ImDrawFlags_RoundRight
#else
#define TS_ROUND_RIGHT ImDrawFlags_RoundCornersRight
#define TS_ROUND_LEFT ImDrawFlags_RoundCornersLeft
#endif

// Layout: ts::Box (public, in tessera.h).
enum Align { AlignLeft, AlignCenter, AlignRight };

// drawing helpers (core.cpp)
// Text vertically centred on the font's cap height (optical centre), aligned horizontally,
// clipped to the box only when it doesn't fit.
void text_in(ImDrawList* dl, ImFont* f, float size, const Box& b, ImU32 c, const char* s, Align align = AlignLeft);
float text_w(ImFont* f, float size, const char* s);
// raw text at a top-left position, snapped to physical pixels (optionally wrapped)
void add_text(ImDrawList* dl, ImFont* f, float size, ImVec2 p, ImU32 c, const char* s, const char* e = nullptr, float wrap = 0.f);
// circular arc from angle a0 to a1 (radians, 0 = right, clockwise on screen)
void arc(ImDrawList* dl, ImVec2 center, float r, float a0, float a1, ImU32 c, float thickness);
// mixed sizes on one line: put each on a shared baseline
void text_on_baseline(ImDrawList* dl, ImFont* f, float size, float x, float baseline, ImU32 c, const char* s);
float cap_height(ImFont* f, float size);
// y of the text top so the cap height is centred on cy
float text_top_for(ImFont* f, float size, float cy);
ImVec2 text_size(ImFont* f, float size, const char* s, const char* e = nullptr);
void icon_centered(ImDrawList* dl, ImVec2 center, float size, ImU32 c, const char* icon);
inline void icon_in(ImDrawList* dl, const Box& b, float size, ImU32 c, const char* icon) { icon_centered(dl, b.center(), size, c, icon); }
void draw_shadow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float alpha, float spread = 1.f);
void draw_card(ImDrawList* dl, ImVec2 a, ImVec2 b, float alpha, float rounding = 10.f);
// checkerboard clipped to a rounded rect (for translucent colour swatches)
void checker(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float cell = 5.f);
// rect r0..r1 cut to a rounded rect (sa..sb): bars that hug a card's edge
void fill_clipped(ImDrawList* dl, ImVec2 r0, ImVec2 r1, ImVec2 sa, ImVec2 sb, float rounding, ImU32 c);
// true rounded gradients (no corner masks, so they fade cleanly)
void shade_verts(ImDrawList* dl, int start, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1);
void gradient_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, ImVec2 p0, ImVec2 p1, ImVec4 c0, ImVec4 c1);
void gradient_pill(ImDrawList* dl, ImVec2 a, ImVec2 b, const std::function<ImVec4(float)>& fn, int columns = 48);
// animated tick: t 0..1 draws it in
void draw_check(ImDrawList* dl, ImVec2 a, float size, float t, ImU32 c, float thickness = 2.f);
// scale every vertex (and clip rect) added since vtx0 / cmd0 about a centre
void scale_verts(ImDrawList* dl, int vtx0, ImVec2 center, float s, bool clips);
// unified tooltip: call every frame the target is hovered; shows after a short delay, fades in.
// It hides while a mouse button is down, unless keep_on_click (clicking the target does nothing,
// e.g. a disabled row explaining why)
void tip(bool hovered, const void* key, const char* text, bool keep_on_click = false);
void tips_frame();
// initials disc (profile, spectators)
void initials_disc(ImDrawList* dl, ImVec2 center, float r, const std::string& name, ImVec4 bg, ImVec4 fg, float alpha);
// small rounded label ("NEW")
float draw_badge(ImDrawList* dl, ImVec2 left_center, const char* text, float alpha = 1.f);
// search: does `text` contain any of the current search words; draw highlights behind matches
bool search_words(std::vector<std::string>& out);
void highlight_matches(ImDrawList* dl, ImFont* f, float size, const Box& text_box, const char* text);

// widgets.cpp
float item_height(Item& it, float width);
void draw_item(Item& it, float width);
bool item_visible(Item& it);
bool item_modified(Item& it);
void key_label(const Keybind& k, char* buf, size_t n);
void process_keybinds();
bool key_down(const Keybind& k);
bool key_pressed_kb(const Keybind& k);
// key capture: returns 1 when the bind changed, 0 while waiting
int poll_capture(Keybind& kb, const void* id);
void begin_capture(const void* id);
bool begin_popup_anim(const char* id, ImVec2 pos, float width, float pad = 6.f, float est_h = 0.f);
// Tessera's ImGui style (colours, rounding, spacing), pushed by ts::render() and by popovers drawn outside it
void push_style();
void pop_style();
// the window every popup draws in (see begin_popup_anim / ts::ui::begin_popover)
bool popup_window(ImGuiID gid, PopupState& st, ImVec2 pos, ImVec2 size, float pad, ImVec2 slide, bool measuring);
// menu row core shared by menu_row() and ts::ui::menu_item(); natural width is reported to the popup
bool menu_item_ex(const char* id, const char* icon, const char* label, const char* hint, bool enabled, float width, bool checked, bool danger, bool reserve_check);
void popup_open(const char* id, bool from_item);
void popup_toggle(const char* id);
bool popup_is_open(const char* id);
void popup_close_current();
void popups_close_all();
bool popups_visible();   // any popup open or still fading out
void end_popup_anim();
bool small_button(const char* id, const char* icon, const char* label, ImVec2 size, bool primary = false, bool danger = false);
// context-menu row inside a popup; returns true when clicked
bool menu_row(const char* id, const char* icon, const char* label, const char* hint, bool enabled, float width);
void label_text(ImDrawList* dl, Item& it, ImVec2 p, float h, float hover, float max_w = 1e9f);
void field_frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float hover, float active, float rounding = -1.f);
float key_chip_ex(Keybind& kb, const void* id, ImVec2 right_top, float h, bool compact, bool* changed);
// value binds
void value_binds_frame();
void value_binds_popup(Item& it);
void open_value_binds(ImVec2 at);
std::string format_value(Item& it, const Value& v);
bool bindable(Item& it);
std::string vb_serialize(const std::vector<ValueBind>& binds);
void vb_parse(Setting* s, const std::string& text, std::vector<ValueBind>& out);
void vb_sync(Setting* s);
// Control cores: built-in items and ts::ui controls draw through these. Each draws at the cursor,
// w pixels wide, writes the value through its pointer and returns true when it changed it.
struct RowSpec {
    const char* label = "";      // "": no label
    const char* tooltip = "";    // the row's tooltip (and its info icon)
    const void* key = nullptr;   // tooltip key
    Item* item = nullptr;        // built-in items: badge, binds icon, search highlight
    bool lit = false;            // a value bind is holding the value
};
void row_label(ImDrawList* dl, const RowSpec& r, ImVec2 p, float h, float hover, float max_w);
bool toggle_core(const RowSpec& r, bool* v, float w, bool checkbox, float reserved = 0.f);
enum { SliderFloat = 0, SliderInt = 1, SliderRange = 2 };
bool slider_core(const RowSpec& r, int kind, void* v, float mn, float mx, const char* fmt, ControlState& st, float w, bool compact);
bool combo_core(const RowSpec& r, int* sel, uint64_t* mask, const std::vector<std::string>& options, float w, bool field_only, bool* opened = nullptr);
bool input_core(const RowSpec& r, std::string* s, const char* hint, float w);
bool key_row_core(const RowSpec& r, Keybind* k, const void* id, float w);
bool segmented_core(const RowSpec& r, int* v, const std::vector<std::string>& options, float w);
float segmented_core_height(const RowSpec& r, const std::vector<std::string>& options, float w);
// what a colour control edits
struct ColorEdit {
    enum { Value = 1, Fx = 2 };   // what changed
    ImVec4* v = nullptr;
    ColorFx* fx = nullptr;        // animation (rainbow / pulse / gradient); nullptr: a plain colour
    ImVec4 c2_default;            // second stop when pulse / gradient is first picked
    ImVec4 show0, show1;          // what the swatch shows (live colours)
    bool gradient = false;
    bool alpha = true;
};
int color_button_core(ColorEdit& e, ControlState& cs, const void* id, ImVec2 a, ImVec2 size);
// more widgets (widgets_more.cpp)
int segment_control(const char* id, const char* const* labels, int n, int sel, ImVec2 pos, ImVec2 size, float font_size);
void draw_segmented(Item& it, float w);
float segmented_height(Item& it, float w);
void draw_curve(Item& it, float w);
void draw_list(Item& it, float w);
float list_height(Item& it);
void draw_preview(Item& it, float w);

// history.cpp
void history_init();
void history_frame();

// config.cpp
void build_settings_tab();
void config_frame();
void config_first_frame();
// settings registered after the first frame (lazy overlays): apply their saved values
void config_load_late(const std::vector<Setting*>& fresh);
std::string slugify(std::string_view s);
using SettingFilter = std::function<bool(Setting&)>;
// with_defaults: also write settings at their default, so the result lists exactly which settings it
// covers (group / subtab / tab copies: pasting then touches only those)
std::vector<uint8_t> encode_filtered(const SettingFilter& f, bool with_defaults = false);
// apply a blob to the settings f accepts (those absent from it go back to defaults).
// With dry_entries set nothing is applied: it receives the entry count and matched how many of
// them f accepts.
bool decode_filtered(const uint8_t* data, size_t size, std::string* error, const SettingFilter& f, int* matched = nullptr, int* dry_entries = nullptr);
void apply_palettes_to_theme();

// i18n.cpp
const char* ui_text(const char* key);   // built-in UI string by key ("ui.search")
// The key ImGui's Ctrl shortcuts use, by name: Cmd on macOS (ConfigMacOSXBehaviors), Ctrl elsewhere
bool mac_keys();
const char* shortcut_mod();
void apply_language();
std::string tr_key_for(Group* g, const std::string& text);
std::string language_display_name(const std::string& path);

// overlay.cpp
void overlays_init();
// registers the keybind list once the app has binds; late = after saved values were applied
void overlays_poll(bool late);
void overlays_frame();
void toasts_frame();

} // namespace ts
