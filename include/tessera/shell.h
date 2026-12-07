#pragma once
// ts::shell: the menu itself - setup, the frame, tabs and groups, notifications.
//   ts::shell::init();                                     // after ImGui::CreateContext()
//   auto& g  = ts::shell::tab("Aimbot", TS_ICON_CROSSHAIR).subtab("General").group("Targeting");
//   auto on  = g.toggle("enabled", "Enabled");
//   ImGui::NewFrame(); ts::shell::render(); ImGui::Render();
#include "component.h"
#include "font.h"
#include "i18n.h"

namespace ts {
namespace shell {

// ---------------------------------------------------------------------------------------------
// Layout tree: Tab > Subtab > Group > items. Objects live as long as the Tessera context, so
// references you keep stay valid.
// ---------------------------------------------------------------------------------------------
class Subtab;
class Tab;
class Group;
class RowView;
} // namespace shell

namespace detail {
// Adds a row showing component `comp` to group g. With def (a value of `kind`) it gets a setting
// at the group's path + id; display-only rows pass nullptr. Group::add calls this.
Row* add_row(shell::Group* g, std::string_view id, std::string_view label, Kind kind, const void* def, std::unique_ptr<component::Base> comp);
} // namespace detail

namespace shell {

// A card of rows on a page. Its builders add rows and return handles to their settings.
class Group {
public:
    Ref<bool> toggle(std::string_view id, std::string_view label, bool def = false);
    Ref<bool> checkbox(std::string_view id, std::string_view label, bool def = false);
    Ref<float> slider(std::string_view id, std::string_view label, float min, float max, float def, const char* fmt = "%.1f");
    Ref<int> slider(std::string_view id, std::string_view label, int min, int max, int def, const char* fmt = "%d");
    // Two-handle slider, value is (low, high); lo > hi is swapped.
    Ref<ImVec2> range(std::string_view id, std::string_view label, float min, float max, float lo, float hi, const char* fmt = "%.0f");
    Ref<int> combo(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0);
    // With icons, greyed-out options, headings and separators (ui::Option).
    Ref<int> combo(std::string_view id, std::string_view label, std::vector<ui::Option> options, int def = 0);
    Ref<int> combo(std::string_view id, std::string_view label, std::initializer_list<const char*> options, int def = 0);
    // Multi-select combo, value is a bitmask (bit i = option i, up to 60 options).
    Ref<uint64_t> multi(std::string_view id, std::string_view label, std::vector<std::string> options, uint64_t def = 0);
    Ref<uint64_t> multi(std::string_view id, std::string_view label, std::vector<ui::Option> options, uint64_t def = 0);
    Ref<uint64_t> multi(std::string_view id, std::string_view label, std::initializer_list<const char*> options, uint64_t def = 0);
    // Always-visible list ("select box").
    Ref<int> select(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0, int rows = 4);
    // Inline pill of 2-5 options with a sliding highlight. Wraps under the label when narrow.
    Ref<int> segmented(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0);
    Ref<ImVec4> color(std::string_view id, std::string_view label, ImVec4 def, bool alpha = true);
    Ref<Keybind> keybind(std::string_view id, std::string_view label, ImGuiKeyChord def = ImGuiKey_None, BindMode mode = BindMode::Hold);
    Ref<std::string> input(std::string_view id, std::string_view label, std::string def = {}, std::string hint = {});
    // Editable list of strings: add, remove, drag to reorder.
    Ref<std::vector<std::string>> list(std::string_view id, std::string_view label, std::vector<std::string> def = {}, std::string hint = {});
    // Smoothing curve: click to add a point, drag to move it, double-click a point to remove it.
    // Read it with curve.eval(t). See ts::Curve.
    Ref<Curve> curve(std::string_view id, std::string_view label, Curve def = Curve::from_bezier(ImVec4(0.25f, 0.1f, 0.25f, 1.f)));
    // The same, starting from a CSS-style cubic bezier (x1, y1, x2, y2).
    Ref<Curve> curve(std::string_view id, std::string_view label, ImVec4 bezier_def);
    // Radio buttons under the label, one per option (component::Radio).
    Ref<int> radio(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0);
    // Pills that each turn an option on or off, wrapping under the label (component::Chips); value is
    // a bitmask like multi().
    Ref<uint64_t> chips(std::string_view id, std::string_view label, std::vector<std::string> options, uint64_t def = 0);
    // A whole number between - and + buttons (component::Stepper).
    Ref<int> stepper(std::string_view id, std::string_view label, int min, int max, int def, int step = 1, const char* fmt = "%d");
    // A date field with a calendar (component::DatePicker); value is days since 1970-01-01
    // (component::date_days). def < first: today.
    Ref<int> date(std::string_view id, std::string_view label, int def, int first = -719162, int last = 2932896);
    // A span of dates with quick ranges (component::DateRange); value is (first day, last day) as
    // component::date_days() numbers. from < first or from > to: the last 7 days.
    Ref<ImVec2> date_range(std::string_view id, std::string_view label, int from, int to, int first = -719162, int last = 2932896);
    // A code editor (component::Code): highlighted with language (ui::CodeLanguage::lua(), cpp(),
    // python(), json(); nullptr: plain), lines tall, with a button that opens it in a modal.
    Ref<std::string> code(std::string_view id, std::string_view label, std::string def = {}, const ui::CodeLanguage* language = nullptr, int lines = 8);
    // A multi-line text field (component::TextArea).
    Ref<std::string> textarea(std::string_view id, std::string_view label, std::string def = {}, std::string hint = {}, int lines = 4);
    // A colour gradient (component::GradientEditor). Read it with gradient.value().eval(t).
    Ref<Gradient> gradient(std::string_view id, std::string_view label, Gradient def = {});
    // A path with a button that opens the system's file dialog (component::FilePath).
    Ref<std::string> file(std::string_view id, std::string_view label, std::string def = {}, ui::FileOpts opts = {});
    // A switch in the card header that enables or disables the whole group.
    Ref<bool> header_toggle(std::string_view id, bool def = true);

    // A full-width button (icon: TS_ICON_* or nullptr; primary: filled with the accent).
    Group& button(std::string_view label, std::function<void()> on_click, const char* icon = nullptr, bool primary = false);
    Group& text(std::string_view text);                 // muted paragraph
    Group& separator();                                 // a thin line between rows
    Group& custom(std::function<void(float width)> fn);  // raw ImGui inside the card
    // Several buttons sharing a row, equally wide (component::Buttons).
    Group& buttons(std::vector<component::ButtonItem> items);
    // A tinted callout: icon, bold title, wrapping body (component::Alert).
    Group& alert(std::string_view title, std::string_view body, component::Tone tone = component::Tone::Info, const char* icon = nullptr);
    // A progress bar; value() returns 0..1, or < 0 while unknown (component::Progress).
    // cancel: an x after the bar that calls it; nullptr: none.
    Group& progress(std::string_view label, std::function<float()> value, const char* fmt = "%.0f%%", std::function<void()> cancel = nullptr);
    // A read-only value beside the label, read every frame (component::Info).
    // Clicking the value copies it; refresh: a button after it that calls it.
    Group& info(std::string_view label, std::function<std::string()> value, const char* icon = nullptr, std::function<void()> refresh = nullptr);
    // A row of any component, built-in or yours, editing a setting at this group's path + id with
    // default `def`; args go to C's constructor. The row gets the label (search highlight, modified
    // dot, badge), tooltip, right-click reset / copy / paste (and value binds when C::bindable()),
    // enabled_if greying, undo and configs.
    //   auto rating = g.add<Stars>("rating", "Rating", 3);
    template <class C, class... Args>
        requires(!std::is_void_v<typename C::Value>)
    Ref<typename C::Value> add(std::string_view id, std::string_view label, typename C::Value def, Args&&... args) {
        using V = typename C::Value;
        detail::Row* r = detail::add_row(this, id, label, kind_of<V>::value, &def, std::make_unique<C>(std::forward<Args>(args)...));
        return Ref<V>(r, detail::row_setting(r));
    }
    // A display-only row (C::Value is void): no setting, no right-click menu. label is the row's
    // text where C shows one (Text, Button), translated like any label; args go to C's constructor.
    template <class C, class... Args>
        requires std::is_void_v<typename C::Value>
    Group& add(std::string_view label, Args&&... args) {
        detail::add_row(this, {}, label, Kind::Bool, nullptr, std::make_unique<C>(std::forward<Args>(args)...));
        return *this;
    }
    // A row whose control you draw with the UI toolkit (component::Lambda), and that otherwise
    // behaves like a built-in row. T is any value type Tessera stores (bool, int, float, ImVec4,
    // ImVec2, Keybind, uint64_t, std::string, std::vector<std::string>, Curve); write
    // control<std::string> for text.
    //   g.control<int>("crf", "Quality", 23, [](ts::component::Ctx& c, int& v) { ... return changed; });
    template <class T>
    Ref<T> control(std::string_view id, std::string_view label, T def, std::type_identity_t<component::Fn<T>> draw, component::Opts o = {}) {
        return add<component::Lambda<T>>(id, label, std::move(def), std::move(draw), o);
    }
    // The same with state S kept per row, handed to draw every frame (component::LambdaWithState):
    //   g.control<int, Scroll>("track", "Track", 0, [](ts::component::Ctx& c, int& v, Scroll& st) { ... });
    template <class T, class S>
    Ref<T> control(std::string_view id, std::string_view label, T def, std::type_identity_t<component::StateFn<T, S>> draw, component::Opts o = {}) {
        return add<component::LambdaWithState<T, S>>(id, label, std::move(def), std::move(draw), o);
    }
    // The same row box and colours for display-only content (no value).
    Group& custom_row(std::function<void(component::Ctx&)> fn, component::Opts o = {}) { return add<component::Lambda<void>>({}, std::move(fn), o); }
    // An inset canvas you draw into, e.g. a live preview of the settings around it.
    Group& preview(float height, std::function<void(ImDrawList*, ImVec2 min, ImVec2 max)> draw);

    // The name the group was created with (its title before translation).
    const std::string& name() const;

    // --- for drawing a shell (the built-in one uses these) ---
    const std::string& label() const;   // its title as shown (translated)
    int column() const;                 // 0 left, 1 right, -1 whichever is shorter, 2 full width
    // Drawn somewhere else, not as a card on its page (an overlay's options, in its right-click
    // menu); search skips it too.
    bool hidden() const;
    bool actions() const;               // it offers reset / copy / paste: made with actions and has settings
    Var<bool> header() const;           // its header switch (header_toggle), or an invalid Var
    Subtab& subtab() const;             // the page it's on
    std::vector<RowView> rows() const;  // its rows, in order
    // --- everything in it at once (the scope menus: reset / copy / paste a card, page or tab) ---
    int modified() const;        // its settings that differ from their defaults
    void reset();                // all its settings back to their defaults (one undo step each)
    // Its settings as clipboard-safe text, defaults included, so a paste covers exactly them.
    std::string copy() const;
    // Apply text from copy(): only settings both in the text and in here change, so a page's copy
    // pasted on its tab leaves everything else alone. false: nothing changed; error says why.
    bool paste(std::string_view text, std::string* error = nullptr);

    Group(const Group&) = delete;              // groups live in their subtab; keep references
    Group& operator=(const Group&) = delete;   // not copyable

protected:
    Group() = default;    // made by Subtab::group() / Tab::group()
    ~Group() = default;   // owned by its subtab
};

// A page of a tab (the pills under the top bar), holding groups in two columns.
class Subtab {
public:
    // The group with this name, made on first use. column: 0 = left, 1 = right, -1 = whichever is
    // shorter, 2 = the full width of the page (under everything above it). actions: the card's
    // reset / copy / paste menu ("..." in its header, right-click), and whether the page's and
    // tab's reset / copy / paste include it. Turn it off for cards where that means nothing (a
    // list of files, a status card); a card without settings never shows it. Set when the group
    // is made: later calls return the group as it is.
    Group& group(std::string_view name, int column = -1, bool actions = true);
    // The name the subtab was created with.
    const std::string& name() const;

    // --- for drawing a shell ---
    const std::string& label() const;       // as shown (translated); "" for a tab's implicit page
    std::vector<Group*> groups() const;     // in order
    bool actions() const;                   // a group on it offers reset / copy / paste
    Tab& tab() const;                       // the tab it's in
    // --- everything in it at once (the scope menus: reset / copy / paste a card, page or tab) ---
    int modified() const;        // its settings that differ from their defaults
    void reset();                // all its settings back to their defaults (one undo step each)
    // Its settings as clipboard-safe text, defaults included, so a paste covers exactly them.
    std::string copy() const;
    // Apply text from copy(): only settings both in the text and in here change, so a page's copy
    // pasted on its tab leaves everything else alone. false: nothing changed; error says why.
    bool paste(std::string_view text, std::string* error = nullptr);

    Subtab(const Subtab&) = delete;              // subtabs live in their tab; keep references
    Subtab& operator=(const Subtab&) = delete;   // not copyable

protected:
    Subtab() = default;    // made by Tab::subtab()
    ~Subtab() = default;   // owned by its tab
};

// A sidebar entry: a page of subtabs, or of groups directly.
class Tab {
public:
    // The subtab with this name, made on first use.
    Subtab& subtab(std::string_view name);
    // Shortcut for tabs without subtabs: a group on the tab's only page (see Subtab::group).
    Group& group(std::string_view name, int column = -1, bool actions = true);
    // A small pill after the tab's name in the sidebar ("NEW"); "" removes it.
    Tab& badge(std::string_view text);
    // Keep the tab at the bottom of the sidebar, under the others (the Configs and Scripts tabs
    // live there): for tabs about the app itself rather than its features.
    Tab& bottom(bool at_bottom = true);
    // A warning dot on the tab's icon while `when` returns true (the Configs tab: unsaved changes),
    // with `tooltip` on hover. Checked every frame, so keep it cheap.
    Tab& indicator(std::function<bool()> when, std::string tooltip = {});
    // The name the tab was created with.
    const std::string& name() const;

    // --- for drawing a shell ---
    const std::string& label() const;        // as shown (translated)
    const std::string& icon() const;         // TS_ICON_* ("" without one)
    const std::string& badge_text() const;   // as shown (translated); "" without one
    bool at_bottom() const;                  // bottom()
    bool indicated() const;                  // indicator() holds now
    const std::string& indicator_tooltip() const;
    std::vector<Subtab*> subtabs() const;    // in order (a tab without subtabs has one, named "")
    bool actions() const;                    // a group in it offers reset / copy / paste
    int current() const;                     // the open subtab
    void set_current(int index);
    // --- everything in it at once (the scope menus: reset / copy / paste a card, page or tab) ---
    int modified() const;        // its settings that differ from their defaults
    void reset();                // all its settings back to their defaults (one undo step each)
    // Its settings as clipboard-safe text, defaults included, so a paste covers exactly them.
    std::string copy() const;
    // Apply text from copy(): only settings both in the text and in here change, so a page's copy
    // pasted on its tab leaves everything else alone. false: nothing changed; error says why.
    bool paste(std::string_view text, std::string* error = nullptr);

    Tab(const Tab&) = delete;              // tabs live in the Tessera context; keep references
    Tab& operator=(const Tab&) = delete;   // not copyable

protected:
    Tab() = default;    // made by shell::tab()
    ~Tab() = default;   // owned by the Tessera context
};

// A row of a group as a shell sees it (Group::rows()): Tessera draws it (label, control, tooltip,
// right-click menu, modified dot) and the shell places it. Cheap to copy.
class RowView {
public:
    explicit RowView(detail::Row* row = nullptr) : row_(row) {}   // made by Group::rows(); default: no row (compare only)
    bool visible() const;                // visible_if() holds
    bool has_value() const;              // false for display-only rows (text, buttons...)
    float height(float width) const;     // pixels, for a row `width` pixels wide
    void draw(float width) const;        // at the ImGui cursor; greyed out by enabled_if() and the group's switch
    // The menu's search: every word of query is in its label, tooltip, id, options or page names
    // (case-insensitive).
    bool matches(std::string_view query) const;
    ImGuiID id() const;                  // stable while it exists (animation keys)
    // The keyboard and gamepad (the menu's own focus calls these): whether the row takes the focus
    // (shown, not greyed out, a value or a button), Left / Right on it, and Enter / A on it. Changes
    // go through like a click's (undo, on_change, configs). True when something changed.
    bool focusable() const;
    bool step(int dir, bool big = false) const;
    bool press() const;
    Group& group() const;                // the group it's in
    bool operator==(const RowView& o) const { return row_ == o.row_; }
    bool operator!=(const RowView& o) const { return row_ != o.row_; }

private:
    detail::Row* row_;   // the row (opaque)
};

// ---------------------------------------------------------------------------------------------
// Setup and frame
// ---------------------------------------------------------------------------------------------
// When the built-in keybind list overlay is offered in Settings > Overlays.
enum class KeybindListMode {
    Auto,     // once the app has a bind: a Group::keybind() row or a value bind / .hotkey()
    Always,   // from the start, even with nothing bound
    Never,    // not at all
};

// Where toasts stack (Options::toast_corner; users pick it in Settings > Interface).
enum class Corner : uint8_t { BottomRight, BottomLeft, TopRight, TopLeft };

// How the menu starts (shell::init).
struct Options {
    std::string title = "Tessera";               // the sidebar's and the watermark's title
    std::string subtitle = TESSERA_VERSION;      // the line under the title in the sidebar
    const char* logo_icon = TS_ICON_HEXAGON;     // TS_ICON_* in the logo square
    ImVec2 size = ImVec2(800, 560);    // design px: the menu's size until the user resizes it
    float font_size = 14.f;            // design px: body text
    float scale = 1.f;                 // default interface scale (users change it in Settings)
    bool load_fonts = true;            // load the text font and Lucide; set false to use your own (call ts::font::set)
    font::Face text_font = font::Face::Inter;   // the embedded Inter, or the OS's UI font
    // Fill in scripts the text font lacks (Chinese, Japanese, Korean, Arabic, Hebrew...) from fonts the
    // OS has, so names and translations in them show. Memory-mapped: costs nothing until used.
    bool system_fallback = true;
    // Right-to-left languages (i18n::rtl()) mirror the menu, as platforms do for Arabic and Hebrew:
    // the sidebar on the right, labels right of their controls, sliders filling from the right.
    // false: only the text is shaped and ordered; the layout stays left to right.
    bool rtl_layout = true;
    ImGuiKey menu_key = ImGuiKey_Insert;   // shows and hides the menu (users rebind it in Settings)
    // The keyboard and a gamepad move a focus ring through the open page: Up / Down (Tab) between
    // rows, Left / Right change the value (Shift: more), Enter / Space press; Ctrl+Tab changes tab.
    // Gamepad: the d-pad or left stick, A presses, B steps back (closes the menu last), LB / RB
    // change tab, LT / RT change subtab. Most backends only feed the gamepad to ImGui with
    // io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad (Tessera's windows opt out of ImGui's
    // own navigation, so it doesn't fight this).
    bool navigation = true;
    Corner toast_corner = Corner::BottomRight;   // where notifications stack (users change it in Settings)
    bool dark = true;                  // start in dark mode (users switch in the top bar)
    ImVec4 accent = ImVec4(0.063f, 0.725f, 0.506f, 1.f);   // #10B981 emerald
    std::string config_dir = "configs";   // configs, themes and the per-machine values file
    bool load_last_config = true;      // load the config used last time on start (users can turn it off in Settings)
    std::string language_dir = "lang"; // *.lang translation files listed in Settings
    std::string user_name = "Guest";        // the profile at the bottom of the sidebar (see set_user)
    std::string user_status = "Free plan";  // the line under it ("" hides it)
    ImTextureID avatar = ImTextureID_Invalid;   // optional profile picture (your backend's texture)
    // A profile picture from the web: a URL template whose "{name}" becomes the user's name
    // (image::url_for), e.g. "https://cdn.example.com/avatars/{name}.png". "" : none (initials).
    std::string avatar_url;
    bool start_open = true;            // the menu is open on the first frame
    // Built-in screens. Each is opt-in to what it shows; the APIs behind them (ts::config,
    // ts::theme...) work either way.
    bool configs = true;               // the Configs tab (saved configs, import / export) and Ctrl+S
    bool settings = true;              // the Settings screen (gear and profile menu): theme, interface, overlays
    // Built-in overlays. Settings > Overlays only appears while at least one listed overlay exists
    // (these, or your own overlay::graph / custom / spectators).
    bool watermark = true;             // false: no watermark overlay, no setting, no row in Settings > Overlays
    KeybindListMode keybind_list = KeybindListMode::Auto;
    // F1 (or the ? in the top bar's profile menu) shows every shortcut: the menu's own, the
    // keyboard / gamepad navigation, and the app's binds. false: neither.
    bool help = true;
    // Called when the menu shows / hides (the menu key, set_open, toggle, B on a gamepad): lock or
    // free the game's cursor here, pause input, and so on. Not called for the first frame's state.
    std::function<void()> on_open, on_close;
};

// Start Tessera: after ImGui::CreateContext(), before the first frame. init() again restarts it.
void init(const Options& options = Options());
// The options init() was given.
const Options& options();
// The profile shown in the sidebar: Options::user_name / user_status / avatar, or the last
// set_user(). The status is resolved in the current language.
const std::string& user_name();
std::string user_status();
ImTextureID avatar();
// The profile picture as an image (set_avatar, or Options::avatar_url with the user's name); an
// empty handle when there's none.
image::Image avatar_image();
void set_avatar(image::Image picture);
void shutdown();
void render();                         // call between ImGui::NewFrame() and ImGui::Render()

// Host integration (stable API).
// Whether Tessera still has something moving: an animation, a toast, a tooltip delay, a popover
// fade, a key capture, a text cursor, or settings that save themselves shortly after a change.
// Hosts that render on demand keep rendering while it's true (call it after ts::shell::render()). Live
// data in overlays (graphs, the watermark's clock) is the host's call. The first frame after one
// where this was false counts as waking from sleep: its animation step is 1/240 s whatever
// ImGui's delta time says, so what starts in it (a toast posted before render(), a fade, a
// popover) animates from its start. Other frames' steps are clamped to 1/30 s.
bool needs_frame();
bool is_open();
void set_open(bool open);
void toggle();
// Navigate: open a tab by name (and one of its subtabs). Returns false if there's no such tab.
bool select(std::string_view tab, int subtab = 0);
void set_search(std::string_view text);
const char* search();                  // the menu's search text ("" when not searching)
// The pages, for drawing a shell: the sidebar's tabs in order (bottom() ones last), the Settings
// screen's tab (not in tabs()), and the open one (nullptr before the first tab exists).
std::vector<Tab*> tabs();
Tab* settings_tab();
Tab* current_tab();
void open(Tab& tab);                   // make it the open tab and clear the search
// The Settings screen: open it (on a subtab, -1: where it was), go back to the tab that was open
// before it, and whether it's showing.
void open_settings(int subtab = -1);
void close_settings();
bool settings_open();
// Add your own entries to the profile menu (a click on the profile at the bottom of the sidebar),
// after the built-in ones: draw ui::menu_item()s in fn. One function; calling again replaces it.
void profile_menu(std::function<void()> fn);

// Background blur behind the menu and overlays when users make them see-through (Settings >
// Interface: an opacity below 100% with Background blur on). Tessera can't read the screen, so the
// app blurs it: the hook runs inside ImGui's renderer (an ImDrawList callback), right before the
// panel is drawn, with the render target bound. Copy that part of the target, blur it and draw it
// back inside `rounding`; the backend's render state is restored afterwards. examples/win32_dx11,
// examples/glfw_opengl3 and examples/glfw_metal each have one to copy.
struct BlurRegion {
    ImVec2 min, max;      // framebuffer pixels, from the render target's top-left
    float rounding = 0.f; // corner radius, framebuffer pixels
    float radius = 0.f;   // blur radius, framebuffer pixels
    float alpha = 1.f;    // how much of the blurred copy shows (the panel fading in or out)
};
void set_blur_hook(std::function<void(const BlurRegion&)> hook);
bool blur_hook_set();
void show_help();                      // the shortcuts overlay (Options::help), as F1 opens it
const std::function<void()>& profile_menu_items();   // what profile_menu() set (for drawing a shell)
// Profile shown at the bottom of the sidebar. Without an avatar texture, initials are shown.
void set_user(std::string_view name, std::string_view status = {}, ImTextureID avatar = ImTextureID_Invalid);
void set_user(std::string_view name, const i18n::Text& status, ImTextureID avatar = ImTextureID_Invalid);

// The tab with this name, made on first use (icon: TS_ICON_*). Tabs keep the order they're made in.
Tab& tab(std::string_view name, const char* icon = nullptr);
// Interface scale (1 = 100%). Text is re-rasterised at the new size, so it stays sharp.
void set_scale(float scale);
float scale();


// ---------------------------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------------------------
enum class Toast : uint8_t { Info, Success, Warning, Error };

// A button on a toast ("Undo", "Open"). Clicking it runs on_click and closes the toast.
struct ToastAction {
    std::string label;
    std::function<void()> on_click;
};
struct ToastOpts {
    std::string body;                  // the line(s) under the title
    Toast type = Toast::Info;          // colour and icon
    float seconds = 4.f;               // how long it stays (not counting hover); 0: until dismissed
    std::vector<ToastAction> actions;  // up to 3 buttons under the text
    float progress = -1.f;             // 0..1: a progress toast (it stays while below 1, then counts down)
    const char* icon = nullptr;        // TS_ICON_* instead of the type's icon
    bool merge = true;                 // the same title, body and type as a toast on screen: that one
                                       // counts up ("x2") and starts over instead of a second toast
};
// A toast on screen, to change or close later. Everything is a no-op once it has gone, so a handle
// can be kept around safely (a download's toast that the user dismissed early).
class ToastHandle {
public:
    ToastHandle() = default;
    explicit ToastHandle(uint32_t id) : id_(id) {}
    bool alive() const;                                          // still on screen (not closing)
    const ToastHandle& update(std::string_view title, std::string_view body) const;   // new text
    const ToastHandle& body(std::string_view body) const;        // new body only
    const ToastHandle& type(Toast type) const;                   // new colour and icon
    // A progress toast's fraction (0..1). Reaching 1 starts its countdown (ToastOpts::seconds).
    const ToastHandle& progress(float fraction) const;
    const ToastHandle& keep() const;                             // starts its time over
    void dismiss() const;                                        // slides it away
    uint32_t id() const { return id_; }

private:
    uint32_t id_ = 0;   // 0: no toast
};
// A toast: a title, an optional body, a type and how long it stays (hovering pauses it). The
// handle updates or closes it later; the ToastOpts form adds buttons, progress and an icon.
ToastHandle notify(std::string_view title, std::string_view body = {}, Toast type = Toast::Info, float seconds = 4.f);   // shorthand
ToastHandle notify(std::string_view title, const ToastOpts& opts);   // with buttons, progress, an icon...
void dismiss_toasts();                 // every toast on screen

} // namespace shell
} // namespace ts
