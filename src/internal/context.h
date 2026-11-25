// Tessera internals: undo history and the runtime context, grouped by module. Not part of the public API.
#pragma once

namespace ts {

// ---------------------------------------------------------------------------------------------
// Undo history
// ---------------------------------------------------------------------------------------------
struct Change { int index; Value before, after; };
struct HistoryEntry { std::vector<Change> changes; double time = 0.0; };

// ---------------------------------------------------------------------------------------------
// Context
// ---------------------------------------------------------------------------------------------
// Runtime state, grouped by the module that owns it. Context derives from every group, so the
// implementation writes ctx().popups; a module's code should only touch its own group.

// foundation/settings.cpp, history.cpp: the settings store and undo
struct SettingsState {
    std::deque<Setting> settings;   // deque: stable addresses
    std::unordered_map<std::string, Setting*> by_path;
    std::unordered_map<uint32_t, Setting*> by_key;
    bool in_widget = false;         // inside draw_item: value changes there are the user's edits
    double last_change = -10.0;     // when a setting last changed (configs and per-machine values save shortly after)
    int render_seq = 0;             // bumped as each shell::render() begins (Var::changed)
    // undo
    std::vector<Value> shadow;
    std::vector<HistoryEntry> undo, redo;
    bool history_ready = false;
};

// foundation/config.cpp, shell/settings_tab.cpp: config and theme files
struct ConfigState {
    std::string config_name;
    std::vector<uint8_t> config_snapshot;   // encoded state at last save/load
    std::vector<uint8_t> local_snapshot;
    bool local_stale = false;               // a saved per-machine value was dropped (a missing language file): write the file even if the snapshot matches
    std::vector<uint8_t> local_blob;        // per-machine file as read at init
    bool first_frame = true;
    float dirty_timer = 0.f;
    bool config_dirty = false;
    int files_epoch = 0;                    // bumped when the config / theme / language folders may have changed
    bool app_focused = true;
    std::string config_name_seen;           // config_name as last copied into last_config
    Var<std::string> config_author;         // "config.author": the id stored in the config
    Var<std::vector<std::string>> config_favourites;   // per machine
    Var<bool> config_autosave;              // per machine (Configs > Options)
    std::string author_id;                  // config::set_author
    std::function<bool(const std::string&, config::Author&)> author_resolver;
    struct AuthorEntry { config::Author author; bool known = false; double asked = -100.0; };
    std::unordered_map<std::string, AuthorEntry> authors;   // the resolver's answers
};

// foundation/i18n.cpp: translations
struct I18nState {
    std::unordered_map<std::string, std::string> lang;
    int lang_gen = 0;
    std::unordered_map<std::string, std::string> app_strings;   // keys seen by tr() / text(), for the template
    std::unordered_map<const char*, const char*> ui_cache;      // ui_text(): by key address
    int ui_cache_gen = -1;
};

// style/*: theme, fonts, fades, scale, animation
struct StyleState {
    Theme theme, target;
    ImFont* body = nullptr;
    ImFont* bold = nullptr;
    ImFont* mono = nullptr;         // code (ui::code_editor); nullptr: the body font
    bool fonts_loaded = false;
    float fs = 14.f;                // scaled body size
    float scale = 1.f;
    std::vector<CapMetrics> cap_cache;
    float fade = 1.f;               // product of the active fade factors (content)
    float panel = 1.f;              // alpha of the innermost panel's base
    std::vector<ImVec2> fade_stack; // (fade, panel) to restore
    // animation
    std::unordered_map<ImGuiID, float> anims;
    std::unordered_map<ImGuiID, ImVec2> springs;   // animation::spring: (value, velocity)
    float dt = 1.f / 60.f;          // animation delta: io.DeltaTime clamped to kMaxDt (kIdleDt after a quiet frame)
    double time = 0.0;              // real seconds since init
    // needs_frame(): the ImGui frame in which something last moved, and the frame of the last render
    int busy_frame = -1, render_frame = -1;
    bool quiet = false;             // the last render ended with needs_frame() false (see kIdleDt)
};

// runtime/scripts.cpp: the opt-in Scripts tab
struct ScriptsState {
    bool on = false;                            // scripts::enable() was called
    scripts::Options opt;
    Var<std::vector<std::string>> enabled;      // the names switched on (a setting: configs, undo)
    std::vector<std::string> applied;           // what the callbacks were last told
    std::unordered_map<std::string, std::string> errors;   // scripts::set_error
    Tab* tab = nullptr;
    std::unordered_map<std::string, std::vector<scripts::LogLine>> logs;   // scripts::log
    std::unordered_map<std::string, Group*> groups;          // scripts::group
    std::unordered_map<std::string, int64_t> watched;        // modified times of scripts that are on
    double watch_at = 0.0;                                   // last check
};

// ui/*: popups, tooltips, control state, key capture
struct UiState {
    std::unordered_map<ImGuiID, PopupState> popups;
    std::unordered_map<ImGuiID, ModalState> modals;   // ui::begin_modal
    std::unordered_map<ImGuiID, LabelSwap> label_swaps;   // buttons and menu rows whose text changed
    ImGuiID current_modal = 0;       // the modal being drawn
    std::unordered_map<ImGuiID, UiControlState> control_states;   // ts::ui controls, by id
    ImGuiID current_popup = 0;
    Row* next_row = nullptr;         // component::Base::next_control_is_row(): the next ts::ui control's label
    float next_row_width = 0.f;      // and its width (pixels)
    float next_width = 0.f;          // ui::set_next_width()
    float next_row_reserve = 0.f;    // and the room its attachments take at the label's end (pixels)
    float row_width_now = 0.f;       // the width of the ts::ui control being drawn for a row (0: none)
    bool in_render = false;          // Tessera's style and font are pushed (inside ts::shell::render())
    int right_consumed_frame = -1;   // a widget used this frame's right click (keybind mode menu)
    // tooltips
    const void* tip_key = nullptr;
    float tip_t = 0.f;
    int tip_frame = -1;
    std::string tip_text;
    bool tip_keep = false;          // this frame's tooltip stays up while a button is held
    bool tip_late = false;          // set after this frame's tips_frame(): shown next frame
    int tips_done_frame = -1;
    // key capture (keybind chips, value binds)
    const void* capture_id = nullptr;
    int capture_frames = 0;
    int capture_seen = -1;
    ImGuiKey capture_mod = ImGuiKey_None;   // a modifier pressed alone: bound on release
    bool capture_in_menu = false;           // the capturing chip is in the menu (not a host window)
    MirrorState mirror;                     // right-to-left layout of the menu
    std::vector<SectionFrame> sections;     // ui::begin_section frames
    std::vector<bool> tables;               // ui::begin_table: whether each pushed Tessera's style
    int color_tab = 1;                      // the colour picker's tab: 0 palette, 1 custom
    std::vector<ImVec4> recent_colors;      // picked lately (newest first)
    std::vector<ImVec4> saved_colors;       // the user's swatches (saved per machine)
    bool saved_colors_loaded = false;
    ui::Eyedropper eyedropper;              // ui::set_eyedropper
    bool eyedropping = false;               // the picker's eyedropper is waiting for a click
    ImGuiID eyedrop_owner = 0;              // the picker that asked
    ImVec4 eyedrop_color = ImVec4(0, 0, 0, 0);   // what it picked (taken by the owner)
    bool eyedrop_done = false;
};

// overlays/*: overlays and toasts
struct OverlayState {
    std::vector<ToastItem> toasts;
    ImGuiID toast_counter = 0;
    int open_seen = -1;             // the menu's open state last frame (-1: none yet): on_open / on_close
    bool toast_hovered = false;     // wants_mouse(): Tessera-drawn things that aren't ImGui windows
    std::vector<std::unique_ptr<Overlay>> overlays;
    int overlays_sub_at = -1;               // where Settings > Overlays goes once an overlay exists
    int overlay_seq = 0;                    // registration counter (ties in Opts::order)
    std::unordered_map<Row*, std::pair<int, int>> overlay_rows;   // Settings > Overlays rows: (order, registration)
    bool keybinds_registered = false;       // the built-in keybind list (registered once the app has binds)
    Overlay* dragging = nullptr;
    bool overlay_hovered = false;
    float grid_t = 0.f;
    ImVec2 snap_guides = ImVec2(-1, -1);   // x / y of a centre guide being snapped to
    ImVec2 drag_offset;
};

// shell/*: the menu window, tabs, search, profile and the built-in settings
struct ShellState {
    Options opt;
    bool open = true;
    float open_t = 0.f;
    std::vector<std::unique_ptr<Tab>> tabs;
    Tab* settings_tab = nullptr;
    Tab* active_tab = nullptr;
    Tab* before_settings = nullptr; // the tab open before the Settings screen (its back button)
    Tab* configs_tab = nullptr;     // Options::configs
    std::function<void()> profile_menu;   // shell::profile_menu
    bool in_menu = false;           // drawing the menu window
    // search
    char search[96] = {};            // (the shell's own search state is in shell/shell_ui.h)
    // profile
    std::string user_name, user_status;
    Text user_status_text;          // when set (key non-empty), shown instead of user_status
    ImTextureID avatar = ImTextureID_Invalid;
    image::Image avatar_image;      // shell::set_avatar / Options::avatar_url
    // window
    Var<ImVec2> menu_size;          // fraction of the display x10000 per axis, (-1,-1) = Options::size
    Var<ImVec2> menu_pos;           // fraction of the free space x10000, (-1,-1) = centred
    bool menu_moving = false;
    Box menu_rect;                  // where the menu window was drawn last (modals cover it)
    int resize_axes = 0;
    ImVec2 resize_px;               // menu size in pixels while it's being resized
    float sidebar_t = 0.f;
    const void* last_page = nullptr;
    // right-click menus anchored where they opened
    ImVec2 ctx_menu_at, vb_menu_at;
    // built-in settings
    Var<bool> dark;
    Var<ImVec4> accent;
    Var<Keybind> menu_key;
    Var<bool> sidebar_collapsed;
    Var<float> anim_speed;
    Var<int> scale_pct;
    Var<int> toast_corner;          // shell::Corner
    Var<int> menu_opacity;          // percent: the menu's panels (Settings > Interface)
    Var<int> overlay_opacity;       // percent: overlay cards
    Var<bool> blur;                 // blur behind see-through panels (needs the app's hook)
    bool in_overlay = false;        // drawing an overlay: cards take the overlay opacity
    float overlay_own_opacity = 1.f;   // the overlay being drawn's own (its right-click menu)
    Var<int> overlay_scale;         // percent: every overlay's size (Settings > Interface)
    overlay::Overlay* overlay_menu = nullptr;   // the overlay whose right-click menu is open
    Var<bool> reduced_motion;
    Var<bool> high_contrast;
    Var<int> density;               // style::Density (theme)
    Var<int> roundness;             // corner roundness in percent, 0..200 (theme)
    Var<std::string> language;
    Var<std::string> last_config;   // name of the config loaded or saved last (per machine)
    Var<bool> load_last;            // load it on start
    Setting* pal[2][PAL_Count] = {}; // [light, dark] palettes
};

struct Context : SettingsState, ConfigState, I18nState, StyleState, UiState, OverlayState, ShellState {
    ScriptsState scripts;   // scripts::enable
};


extern Context* g_ctx;   // null outside init() .. shutdown()
Context& ctx();
inline const Theme& T() { return ctx().theme; }   // the current theme, everywhere in the implementation
bool has_ctx();
inline bool reduced_motion() { return ctx().reduced_motion.valid() && raw(ctx().reduced_motion); }
// motion distance: 0 with reduced motion
inline float motion_px(float v) { return reduced_motion() ? 0.f : v; }
float anim_k(float speed);   // per-frame easing factor for a speed (applies anim speed / reduced motion)
// The longest animation step: a slow frame doesn't finish every animation in one go.
constexpr float kMaxDt = 1.f / 30.f;
// The step of the first frame after a quiet one (needs_frame() was false, so an on-demand host may
// have slept since). That time was idle, not animation: even 1/30 s would put a toast born this
// frame most of the way in on its first frame (ease_out), so it would seem to just appear.
constexpr float kIdleDt = 1.f / 240.f;
// something is still moving: needs_frame() stays true this frame
inline void keep_animating() { ctx().busy_frame = ImGui::GetFrameCount(); }
// v += (target - v) * k, snapped to target within eps; keeps needs_frame() true while it moves
float ease_toward(float& v, float target, float k, float eps = 0.002f);

// animation helpers: frame-rate independent exponential easing keyed by ImGui IDs
float anim(ImGuiID id, float target, float speed = 14.f, float init = -1.f);
float anim(const char* str_id, float target, float speed = 14.f);

} // namespace ts
