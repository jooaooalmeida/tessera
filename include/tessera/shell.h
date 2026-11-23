#pragma once
// ts::shell: the menu itself - setup, the frame, tabs and groups, notifications.
//   ts::shell::init();                                     // after ImGui::CreateContext()
//   auto& g  = ts::shell::tab("Aimbot", TS_ICON_CROSSHAIR).subtab("General").group("Targeting");
//   auto on  = g.toggle("enabled", "Enabled").keybind(ImGuiKey_F);
//   ImGui::NewFrame(); ts::shell::render(); ImGui::Render();
#include "component.h"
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
    // Two-handle slider, value is (low, high).
    Ref<ImVec2> range(std::string_view id, std::string_view label, float min, float max, float lo, float hi, const char* fmt = "%.0f");
    Ref<int> combo(std::string_view id, std::string_view label, std::vector<std::string> options, int def = 0);
    // Multi-select combo, value is a bitmask (bit i = option i, up to 60 options).
    Ref<uint64_t> multi(std::string_view id, std::string_view label, std::vector<std::string> options, uint64_t def = 0);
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
    // A switch in the card header that enables or disables the whole group.
    Ref<bool> header_toggle(std::string_view id, bool def = true);

    Group& button(std::string_view label, std::function<void()> on_click, const char* icon = nullptr, bool primary = false);
    Group& text(std::string_view text);                 // muted paragraph
    Group& separator();
    Group& custom(std::function<void(float width)> fn);  // raw ImGui inside the card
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
    // The same row box and colours for display-only content (no value).
    Group& custom_row(std::function<void(component::Ctx&)> fn, component::Opts o = {}) { return add<component::Lambda<void>>({}, std::move(fn), o); }
    // An inset canvas you draw into, e.g. a live preview of the settings around it.
    Group& preview(float height, std::function<void(ImDrawList*, ImVec2 min, ImVec2 max)> draw);

    // The name the group was created with (its title before translation).
    const std::string& name() const;

    Group(const Group&) = delete;              // groups live in their subtab; keep references
    Group& operator=(const Group&) = delete;   // not copyable

protected:
    Group() = default;    // made by Subtab::group() / Tab::group()
    ~Group() = default;   // owned by its subtab
};

// A page of a tab (the pills under the top bar), holding groups in two columns.
class Subtab {
public:
    // The group with this name, made on first use. column: 0 = left, 1 = right, -1 = whichever is shorter.
    Group& group(std::string_view name, int column = -1);
    // The name the subtab was created with.
    const std::string& name() const;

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
    // Shortcut for tabs without subtabs: a group on the tab's only page.
    Group& group(std::string_view name, int column = -1);
    // A small pill after the tab's name in the sidebar ("NEW"); "" removes it.
    Tab& badge(std::string_view text);
    // The name the tab was created with.
    const std::string& name() const;

    Tab(const Tab&) = delete;              // tabs live in the Tessera context; keep references
    Tab& operator=(const Tab&) = delete;   // not copyable

protected:
    Tab() = default;    // made by shell::tab()
    ~Tab() = default;   // owned by the Tessera context
};

// ---------------------------------------------------------------------------------------------
// Setup and frame
// ---------------------------------------------------------------------------------------------
// When the built-in keybind list overlay is offered in Settings > Overlays.
enum class KeybindListMode {
    Auto,     // once the app has a bind: a toggle's .keybind(), a Group::keybind() or a value bind / .hotkey()
    Always,   // from the start, even with nothing bound
    Never,    // not at all
};

struct Options {
    std::string title = "Tessera";
    std::string subtitle = TESSERA_VERSION;
    const char* logo_icon = TS_ICON_HEXAGON;
    ImVec2 size = ImVec2(800, 560);    // at 100% scale
    float font_size = 14.f;
    float scale = 1.f;                 // default interface scale (users change it in Settings)
    bool load_fonts = true;            // embed Inter + Lucide; set false to use your own (call ts::font::set)
    ImGuiKey menu_key = ImGuiKey_Insert;
    bool dark = true;
    ImVec4 accent = ImVec4(0.063f, 0.725f, 0.506f, 1.f);   // #10B981 emerald
    std::string config_dir = "configs";
    bool load_last_config = true;      // load the config used last time on start (users can turn it off in Settings)
    std::string language_dir = "lang"; // *.lang translation files listed in Settings
    std::string user_name = "Guest";
    std::string user_status = "Free plan";
    ImTextureID avatar = ImTextureID_Invalid;   // optional profile picture (your backend's texture)
    bool start_open = true;
    // Built-in overlays. Settings > Overlays only appears while at least one listed overlay exists
    // (these, or your own overlay::graph / custom / spectators).
    bool watermark = true;             // false: no watermark overlay, no setting, no row in Settings > Overlays
    KeybindListMode keybind_list = KeybindListMode::Auto;
};

void init(const Options& options = Options());
// The options init() was given.
const Options& options();
// The profile name shown in the sidebar (Options::user_name, or the last set_user()).
const std::string& user_name();
void shutdown();
void render();                         // call between ImGui::NewFrame() and ImGui::Render()

// Host integration (stable API).
// Whether Tessera still has something moving: an animation, a toast, a tooltip delay, a popover
// fade, a key capture, a text cursor, or settings that save themselves shortly after a change.
// Hosts that render on demand keep rendering while it's true (call it after ts::shell::render()). Live
// data in overlays (graphs, the watermark's clock) is the host's call. Tessera clamps its own
// animation step to 1/30 s, so the first frame after an idle stretch still animates.
bool needs_frame();
bool is_open();
void set_open(bool open);
void toggle();
// Navigate: open a tab by name (and one of its subtabs). Returns false if there's no such tab.
bool select(std::string_view tab, int subtab = 0);
void set_search(std::string_view text);
// Profile shown at the bottom of the sidebar. Without an avatar texture, initials are shown.
void set_user(std::string_view name, std::string_view status = {}, ImTextureID avatar = ImTextureID_Invalid);
void set_user(std::string_view name, const i18n::Text& status, ImTextureID avatar = ImTextureID_Invalid);

Tab& tab(std::string_view name, const char* icon = nullptr);
// Interface scale (1 = 100%). Text is re-rasterised at the new size, so it stays sharp.
void set_scale(float scale);
float scale();


// ---------------------------------------------------------------------------------------------
// Notifications
// ---------------------------------------------------------------------------------------------
enum class Toast : uint8_t { Info, Success, Warning, Error };
void notify(std::string_view title, std::string_view body = {}, Toast type = Toast::Info, float seconds = 4.f);

} // namespace shell
} // namespace ts
