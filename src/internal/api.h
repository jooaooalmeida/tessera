// Tessera internals: the private functions each module offers the others. Not part of the public API.
#pragma once

namespace ts {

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

// bidi.cpp: text with right-to-left letters in display order (Arabic joined), or nullptr when s..e
// (e nullptr: to the terminator) has none and draws as is. The result lives in tmp.
const char* display_text(const char* s, const char* e, std::string& tmp);
bool has_rtl(const char* s, const char* e);         // s..e has Hebrew or Arabic letters
bool rtl_paragraph(const char* s, const char* e);
int text_direction(const char* s, const char* e);   // 1: has right-to-left letters, 0: left-to-right ones, -1: neither (numbers, punctuation)   // it reads right to left (the language, or its first strong letter)

// drawing helpers (core.cpp)
// Text vertically centred on the font's cap height (optical centre), aligned horizontally,
// shortened with an ellipsis when it doesn't fit.
void text_in(ImDrawList* dl, ImFont* f, float size, const Box& b, ImU32 c, const char* s, Align align = AlignLeft);
float text_w(ImFont* f, float size, const char* s);
// `s` cut to fit max_w, with an ellipsis ("Ctrl+Shift+Al…"); unchanged when it fits
std::string fit_text(ImFont* f, float size, const char* s, float max_w);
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
// The app's blur (shell::set_blur_hook) behind a see-through panel about to be drawn at a..b.
void request_blur(ImDrawList* dl, ImVec2 a, ImVec2 b, float rounding, float opacity);
float overlay_opacity();   // Settings > Interface, 0..1
std::function<void(const shell::BlurRegion&)>& blur_hook();   // shell::set_blur_hook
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
// the same for a query of your own (a combo's search)
void highlight_spans(ImDrawList* dl, ImFont* f, float size, const Box& text_box, const char* text, const char* query);

// widgets.cpp
float item_height(Row& it, float width);
// how a row is carved at a width (see carve_row)
struct RowCarve {
    bool labelled = false;   // a label column (Layout::Label with a label)
    bool stacked = false;    // the label sits on its own line above the control
    bool measure = false;    // check whether the control spills into the label column
    float cw = 0.f;          // the control's width
    float label_h = 0.f;     // stacked: the label line's height
    float control_h = 0.f;   // the control's height
    float h = 0.f;           // the row's height
};
RowCarve carve_row(Row& it, float w);
void draw_item(Row& it, float width);
bool item_visible(Row& it);
bool is_enabled(Row& it);                       // enabled_if() holds
float label_tail(Row& it);                      // pixels after the label text: info icon, binds icon, badge
void tooltip_for(Row& it, bool hovered);        // the row's tooltip
struct RowSpec;
void row_tip(const RowSpec& r, bool hovered);   // a RowSpec's tooltip
int fmt_decimals(const std::string& fmt);       // digits after the point in a printf format (-1: none given)
float quantize(float v, const std::string& fmt);   // rounded to the precision fmt shows
bool item_modified(Row& it);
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
void label_text(ImDrawList* dl, Row& it, ImVec2 p, float h, float hover, float max_w = 1e9f);
// a colour setting's swatch at a (opens its picker); the right-click menu targets it when it's the row's attached colour
void color_button(Row* it, Setting* s, detail::ColorState& cs, ImVec2 a, ImVec2 size, bool alpha);
// A filled rect plus the theme's edge (an outline only in High contrast): draw::fill().
void fill_rect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 fill, float rounding, float alpha = 1.f);
bool modals_visible();
void modals_close_all();
void field_frame(ImDrawList* dl, ImVec2 a, ImVec2 b, float hover, float active, float rounding = -1.f);
void key_chip_text(const Keybind& kb, const void* id, char* buf, size_t n);
float key_chip_ex(Keybind& kb, const void* id, ImVec2 right_top, float h, bool compact, bool* changed, float max_w = 0.f);
// value binds
void value_binds_frame();
void value_binds_popup(Row& it);
void open_value_binds(ImVec2 at);
std::string format_value(Row& it, const Value& v);
bool bindable(Row& it);
std::string vb_serialize(const std::vector<ValueBind>& binds);
void vb_parse(Setting* s, const std::string& text, std::vector<ValueBind>& out);
void vb_sync(Setting* s);
// Control cores: built-in items and ts::ui controls draw through these. Each draws at the cursor,
// w pixels wide, writes the value through its pointer and returns true when it changed it.
struct RowSpec {
    const char* label = "";      // "": no label
    const char* tooltip = "";    // the row's tooltip (and its info icon)
    const void* key = nullptr;   // tooltip key
    Row* item = nullptr;        // built-in items: badge, binds icon, search highlight
    bool lit = false;            // a value bind is holding the value
    float label_reserve = 0.f;   // pixels kept free at the end of the label's room (the row's attachments)
};
void row_label(ImDrawList* dl, const RowSpec& r, ImVec2 p, float h, float hover, float max_w);
RowSpec item_row(Row& it);   // a group row's label, tooltip and decorations
bool toggle_core(const RowSpec& r, bool* v, float w, bool checkbox, float reserved = 0.f);
enum { SliderFloat = 0, SliderInt = 1, SliderRange = 2 };
bool slider_core(const RowSpec& r, int kind, void* v, float mn, float mx, const char* fmt, const ui::SliderOpts& o, detail::SliderState& st, float w, bool compact);
struct ComboState;
bool combo_core(const RowSpec& r, int* sel, uint64_t* mask, const std::vector<ui::Option>& options, float w, bool field_only, ComboState& st, bool* opened = nullptr);
bool input_core(const RowSpec& r, std::string* s, const ui::InputOpts& o, float w);
bool key_row_core(const RowSpec& r, Keybind* k, const void* id, float w);
std::vector<std::string> key_conflicts(const Keybind& k, const void* id);   // other rows' labels on the same key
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
int color_button_core(ColorEdit& e, detail::ColorState& cs, const void* id, ImVec2 a, ImVec2 size);
// the picker in its popup (id), under anchor (flips above when there's no room)
int color_popup(ColorEdit& e, detail::ColorState& cs, const char* id, Box anchor);
void sync_picker_hsv(detail::ColorState& cs, const ImVec4& c);   // before opening a picker on c
bool gradient_core(const RowSpec& r, Gradient* g, float w, UiControlState& st);
bool draw_hosted(Row& it, float w, void* value);
void dialogs_frame();   // file dialogs' answers, on the main thread   // a component drawn on a plain value (ts::ui::stepper...)
// more widgets (widgets_more.cpp)
int segment_control(const char* id, const char* const* labels, int n, int sel, ImVec2 pos, ImVec2 size, float font_size);

// history.cpp
void history_init();
void history_frame();

// config.cpp
void build_settings_tab();
void config_frame();
void scripts_frame();   // runtime/scripts.cpp: callbacks for scripts switched on / off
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
std::string ui_count(const char* key, long long n);   // a counted built-in string in n's plural form, n filled in
int64_t unix_seconds(std::filesystem::file_time_type t);   // a file time as seconds since 1970 (file clocks have other epochs)
// The key ImGui's Ctrl shortcuts use, by name: Cmd on macOS (ConfigMacOSXBehaviors), Ctrl elsewhere
bool mac_keys();
const char* shortcut_mod();
void apply_language();
std::string tr_key_for(Group* g, const std::string& text);
std::string language_display_name(const std::string& path);

// cross-file helpers of the shell (shell/*.cpp)
// a component row showing a setting Tessera made itself (no value binds), e.g. an overlay's toggle
Row* add_row_for(Group* g, std::string_view id, std::string_view label, std::unique_ptr<component::Base> comp, Setting* s);
// The shell's UI (src/shell/, public API only), called by the menu window
void draw_content(float w);
void draw_sidebar(ImDrawList* dl, ImVec2 wp, ImVec2 ws, float sw, float collapse);
void draw_topbar(ImDrawList* dl, ImVec2 a, float w);
void scope_menu_frame();
void shell_ui_reset();   // Tessera shut down: the shell forgets its pages
// the Settings pages' widgets (Group::custom rows built by build_settings_tab)
// A full-width row drawn by fn, as tall as fn returns (pixels): pages whose content animates its
// own height (shell/configs_page.cpp)
std::unique_ptr<component::Base> page_row(float (*fn)(float width));
float configs_page_ui(float w);    // the Configs tab: the library; returns its height
std::unique_ptr<component::Base> contrast_check_row();   // Settings > Theme > Colours: WCAG contrast of the palette
void configs_footer_ui(float w);   // and its reset / folder line
float scripts_page_ui(float w);    // the Scripts tab (scripts::enable); returns its height
void scripts_open_editor(std::string_view name);   // scripts::edit: the page's editor modal
void presets_ui(float w);
void accent_presets_ui(float w);
void theme_files_ui(float w);
void apply_language_setting();                // load the language picked in Settings > Interface
std::string lower_utf8(std::string_view s);   // case folding that keeps byte offsets (search)
// accent and case folding for fuzzy matching: at[i] is the source byte offset of text[i]
// (at.size() == text.size() + 1)
struct Folded { std::string text; std::vector<uint32_t> at; };
Folded fold_text(std::string_view s);
// how well every word of query matches text (accents, case and small typos don't matter): -1 when
// a word doesn't match, higher is better. spans: the matched byte ranges of text.
int fuzzy_score(std::string_view text, std::string_view query, std::vector<std::pair<int, int>>* spans = nullptr);
// config files (foundation/config.cpp)
bool read_file(const std::filesystem::path& p, std::vector<uint8_t>& out);
bool write_file(const std::filesystem::path& p, const std::vector<uint8_t>& bytes);   // atomically (a temporary, then renamed)
std::filesystem::path local_path();           // the per-machine values file
namespace detail { Setting* color_companion(Setting* s); }

// mirror.cpp: right-to-left layout of the menu
bool mirror_wanted();                 // the language reads right to left
bool mirroring();                     // the menu is being drawn mirrored right now (not inside a popover)
Box mirror_box(const Box& b);         // b as it's seen while mirroring (unchanged otherwise)
void mirror_begin(const Box& menu);   // before the menu window begins (last frame's rect)
void mirror_apply(ImGuiWindow* root); // flip what the menu and its child windows drew
void mirror_end();                    // after the menu window ends: the real mouse back
void mirror_suspend();                // a popover / modal draws in its own window: real mouse
void mirror_resume();
void rigid_begin(ImDrawList* dl, const Box* box);   // what follows moves as one block (box: its logical extent; the mouse maps onto it)
void rigid_end();

// image*.cpp: pictures as textures, decoding (stb_image) and fetching
struct DecodedImage { int w = 0, h = 0; std::vector<std::vector<uint8_t>> frames; std::vector<int> delays; std::string error; };
DecodedImage decode_image(const uint8_t* data, size_t size, int max_pixels, int max_frames);   // any thread
bool check_image_url(const std::string& url, bool allow_http, std::string* error);
void fetch_image_bytes(const std::string& url, std::function<void(std::vector<uint8_t>, std::string)> done);   // background
image::Options image_fetch_options();   // thread-safe copies
image::Fetcher image_fetcher();
void images_frame();      // apply finished decodes, free destroyed textures (every render)
void images_shutdown();

// fonts.cpp: the text fonts (Inter or the system's), Lucide and the system fallbacks
void load_fonts(const Options& o);

// overlay.cpp
void overlays_init();
// registers the keybind list once the app has binds; late = after saved values were applied
void overlays_poll(bool late);
void overlays_frame();
void toasts_frame();

} // namespace ts
