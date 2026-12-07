#pragma once
// ts::overlay: things drawn on screen every frame, menu open or not (a watermark, a keybind list,
// a graph, a host's control bar). Tessera owns visibility and its toggle in Settings > Overlays,
// placement (anchor, drag, snapping to the screen and to other overlays, saving), fades, the window
// of interactive overlays, and each overlay's right-click menu while the menu is open (its own
// options, size, opacity, lock, reset, hide); an overlay draws its content.
//   struct Compass : ts::overlay::Overlay {
//       ImVec2 draw(ts::overlay::Ctx& c) override { ... return size; }
//       ts::overlay::Opts defaults() const override { return {.anchor = ts::overlay::Anchor::Top}; }
//   };
//   ts::overlay::add<Compass>("compass", "Compass");
#include "component.h"
#include "input.h"

#include <unordered_map>

namespace ts {
namespace overlay {

// A screen edge, corner or the centre. None: the overlay's default_pos().
enum class Anchor { None, TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };

// How an overlay behaves. Overlay::defaults() gives an overlay's own; add() can override them.
struct Opts {
    bool draggable = true;          // the user moves it while the menu is open (position saved per machine)
    bool listed = true;             // a toggle in Settings > Overlays, saved in configs. false: the host
                                    // shows / hides it with set_visible(); not saved, not undoable
    bool interactive = false;       // drawn in its own borderless window: ts::ui controls, popovers and ImGui
                                    // widgets work in it and it takes the clicks over it. false: click-through
    Anchor anchor = Anchor::None;   // where it sits; resolution-independent
    ImVec2 offset = ImVec2(16, 16); // design px in from the anchored edges (from the centre for centred axes)
    bool visible = true;            // starts shown (listed overlays: the default of their toggle)
    int order = 100;                // among overlays, lower first: drawing order (later on top) and the row
                                    // order in Settings > Overlays; ties keep registration order.
                                    // The watermark is 0, the keybind list 10
};

// What Tessera hands an overlay each frame.
struct Ctx {
    ImVec2 pos;                 // top-left, already placed (anchored, dragged, snapped), screen pixels
    ImDrawList* dl = nullptr;   // where to draw (an interactive overlay's own window list)
    float fade = 1.f;           // 0..1, already applied to style::col, ts::draw and ImGui's style alpha
    bool interactive = false;   // ImGui items take input here; the cursor starts at pos
};

class Overlay;   // below
} // namespace overlay

namespace detail {
// What the overlay host keeps per overlay. Private: the fields may change at any time.
struct OverlaySlot {
    std::string id, name;
    Var<bool> enabled;                  // "overlays.<id>.enabled"
    Var<ImVec2> pos;                    // fraction of the free screen space x10000 per axis; (-1,-1) = default position
    overlay::Opts opts;
    ImVec2 size = ImVec2(0, 0);         // drawn last frame
    ImVec2 shown = ImVec2(-1, -1);      // eased on-screen position
    float alpha = 0.f;                  // fade
    const void* type = nullptr;         // overlay_type<O>() of the class it was added as
    int seq = 0;                        // registration order
    Row* row = nullptr;                 // its toggle in Settings > Overlays (listed ones)
    shell::Group* options = nullptr;    // settings()' rows: shown in its right-click menu
    Var<int> scale, opacity;            // percent, per machine (the right-click menu)
    Var<bool> locked;                   // can't be dragged
};
struct OverlayAccess;
// A tag per overlay class, for overlay::find<O>() without RTTI.
template <class T> const void* overlay_type() { static const char tag = 0; return &tag; }
// Whether an argument pack starts with overlay::Opts (picks the add() overload that takes options).
template <class... A> constexpr bool starts_with_opts = false;
template <class A0, class... A> constexpr bool starts_with_opts<A0, A...> = std::is_same_v<std::remove_cvref_t<A0>, overlay::Opts>;
// Registers o (see overlay::add). opts: nullptr for o->defaults(). An id already registered with
// the same type returns that overlay (o is dropped).
overlay::Overlay* add_overlay(std::unique_ptr<overlay::Overlay> o, std::string_view id, std::string_view name, const overlay::Opts* opts, const void* type);
overlay::Overlay* find_overlay(std::string_view id, const void* type);
} // namespace detail

namespace overlay {

// Something on screen. Derive from it, then register an instance with add<O>().
class Overlay {
public:
    virtual ~Overlay() = default;
    // Draw at c.pos and return the size used (pixels): hit-testing, dragging and anchoring use it.
    // Don't fade or scale yourself: the fade is already applied.
    virtual ImVec2 draw(Ctx& c) = 0;
    // Its options when add() isn't given any. Default: Opts().
    virtual Opts defaults() const { return {}; }
    // Where it sits (top-left, pixels) when it has no anchor and wasn't moved, on a display of the
    // given size. Default: 16 px in from the top-left corner.
    virtual ImVec2 default_pos(ImVec2 display, ImVec2 size) const { (void)display; (void)size; return ImVec2(16, 16); }
    // Its own options, as rows added to g: users find them in the overlay's right-click menu (open
    // the menu, right-click the overlay), above the size, opacity and lock every overlay has.
    // Called once, when it's registered (listed overlays only). Every overlay's rows share one
    // settings path ("settings.overlays.<row id>"), so start row ids with id(). Default: none.
    virtual void settings(shell::Group& g) { (void)g; }
    // Its translatable text besides its name (keys "settings.overlays.<id>.<suffix>"). Default: none.
    virtual void strings(component::Strings& s) { (void)s; }
    // Shows live data (a clock, a graph): shell::needs_frame() stays true while it's visible.
    // Default: false.
    virtual bool live() const { return false; }

    const std::string& id() const { return slot_.id; }       // as registered
    const std::string& name() const { return slot_.name; }   // as registered (its toggle's label in code)
    // Its name as shown: the translated label of its toggle (the name for unlisted overlays).
    const char* label() const;
    // Shown or hidden; it fades either way. Listed overlays: this is the user's toggle.
    bool visible() const { return slot_.enabled.valid() && slot_.enabled.value(); }
    void set_visible(bool on) { if (slot_.enabled.valid() && slot_.enabled.value() != on) slot_.enabled.set(on); }
    // Its options. draggable, interactive, anchor and offset may change at any time; listed,
    // visible and order are read when it's registered.
    Opts& opts() { return slot_.opts; }
    const Opts& opts() const { return slot_.opts; }
    ImVec2 size() const { return slot_.size; }               // drawn last frame (pixels)

private:
    friend struct detail::OverlayAccess;
    detail::OverlaySlot slot_;   // the host's state for it
};

// Register an overlay of class O, made from args, with O's defaults() or the given options.
// id names its settings ("overlays.<id>.enabled") and its translation key; name is its toggle's
// label. An id already registered as an O returns that one.
template <class O, class... Args>
    requires(!detail::starts_with_opts<Args...>)
O& add(std::string_view id, std::string_view name, Args&&... args) {
    return static_cast<O&>(*detail::add_overlay(std::make_unique<O>(std::forward<Args>(args)...), id, name, nullptr, detail::overlay_type<O>()));
}
template <class O, class... Args>
O& add(std::string_view id, std::string_view name, const Opts& opts, Args&&... args) {
    return static_cast<O&>(*detail::add_overlay(std::make_unique<O>(std::forward<Args>(args)...), id, name, &opts, detail::overlay_type<O>()));
}
// The overlay registered under id as an O, or nullptr.
template <class O>
O* find(std::string_view id) { return static_cast<O*>(detail::find_overlay(id, detail::overlay_type<O>())); }

// ---------------------------------------------------------------------------------------------
// Helpers for list overlays (the keybind list and spectators use them)
// ---------------------------------------------------------------------------------------------
// Rows that fade and slide in and out by key instead of popping.
struct ListRows {
    struct Row { std::string key; float t = 0.f; bool alive = true; int order = 0; };   // t: 0..1 shown
    std::vector<Row> rows;     // live rows in the given order, then rows on their way out
    float empty_t = 1.f;       // 0..1: the list is empty (show a placeholder)
    int last_frame = -10;      // when the list re-appears, rows start settled (no reflow during the fade)
    // This frame's keys, in order: new ones fade in, missing ones fade out.
    void update(const std::vector<std::string>& keys);
    Row* find(const std::string& key);
};
// A list overlay's header at p, w x head pixels: icon (TS_ICON_*), title, a count badge, a divider.
void list_header(ImDrawList* dl, ImVec2 p, float w, float head, const char* icon, const char* title, int count);

// ---------------------------------------------------------------------------------------------
// Built-in overlays
// ---------------------------------------------------------------------------------------------
// The title bar in the top-left corner: logo, title, then segments (user, fps, ping, clock).
// Registered by shell::init() when Options::watermark is set.
class Watermark : public Overlay {
public:
    Opts defaults() const override { return {.order = 0}; }
    ImVec2 draw(Ctx& c) override;

    std::function<std::vector<std::string>()> segments;   // text after the title; empty: user, fps, ping, clock
    std::function<float()> ping;                          // round-trip ms for the default segments (< 0 hides it)
    // Its right-click menu: which default segments show, and in what order (per config).
    void settings(shell::Group& g) override;

private:
    Var<uint64_t> shown_;                      // user, fps, ping, clock (bits in kSegments order)
    Var<std::vector<std::string>> order_;      // the segments' names, in the order they're drawn
};

// The binds in effect (or all of them), with their keys. Registered by Tessera once the app has a
// bind (see shell::KeybindListMode).
class KeybindList : public Overlay {
public:
    Opts defaults() const override { return {.visible = false, .order = 10}; }
    ImVec2 draw(Ctx& c) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;   // left edge, a third of the way down
    void settings(shell::Group& g) override;                           // "Show inactive binds"

private:
    ListRows rows_;                                            // row animations
    std::unordered_map<std::string, input::Bind> last_;        // rows keep their text while fading out
    Var<bool> show_all_;                                       // also list binds that aren't in effect
};

// Who is watching you (overlay::spectators).
struct Spectator {
    std::string name;
    std::string detail;                  // e.g. ts::i18n::tr("spec.first_person", "First person")
};
class SpectatorList : public Overlay {
public:
    // fn: called every frame; rows animate in and out by name.
    explicit SpectatorList(std::function<std::vector<Spectator>()> fn) : fn_(std::move(fn)) {}
    ImVec2 draw(Ctx& c) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;   // right edge, a third of the way down
    void set(std::function<std::vector<Spectator>()> fn) { fn_ = std::move(fn); }   // replace the source

private:
    std::function<std::vector<Spectator>()> fn_;               // the source
    ListRows rows_;                                            // row animations
    std::unordered_map<std::string, Spectator> last_;          // rows keep their text while fading out
};

// A graph of the last n values (overlay::graph): one series or several, as a line or bars, with an
// optional threshold line and min / average / max. Its title is its name. Users switch line / bars
// and the statistics in its right-click menu.
class Graph : public Overlay {
public:
    // unit: shown after the value (translated by "settings.overlays.<id>.unit"). min / max: the
    // range (max <= min: automatic). samples: how many values it shows.
    Graph(std::string unit, float min = 0.f, float max = 0.f, int samples = 128);
    void push(float v);                                        // add a value to the first series
    void push(int series, float v);                            // to another one, 0..7 (made on first use)
    // Name and colour a series (a legend appears with two or more). color: w == 0 picks one.
    void series(int index, std::string name, ImVec4 color = ImVec4(0, 0, 0, 0));
    ImVec2 draw(Ctx& c) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;   // bottom centre
    void settings(shell::Group& g) override;                   // line / bars, min / avg / max
    void strings(component::Strings& s) override { s.text("unit", unit_src_, unit_); }

    const char* fmt = "%.1f";            // printf format of the current value
    float min = 0.f, max = 0.f;          // the range; max <= min: automatic
    ImVec2 size = ImVec2(232, 92);       // design px (taller with a legend or the statistics)
    bool bars = false;                   // the default style (users can switch it)
    bool stats = false;                  // show min / avg / max by default
    // A dashed line at this value; the current value turns to the warning colour past it (above
    // it, or below with threshold_below). has_threshold = false: none.
    bool has_threshold = false;
    float threshold = 0.f;
    bool threshold_below = false;

private:
    struct Series {                          // one line of values
        std::string name;                    // in the legend
        ImVec4 color = ImVec4(0, 0, 0, 0);   // w == 0: from the palette
        std::vector<float> samples;          // ring buffer
        int head = 0, count = 0;             // next write, values stored
        float at(int i) const { int n = (int)samples.size(); return samples[(size_t)((head - count + i + n) % n)]; }   // i-th oldest
    };
    Series& series_at(int index);        // made on first use
    std::string unit_src_, unit_;        // as written / translated
    std::vector<Series> series_;         // series_[0] always exists
    int capacity_ = 128;                 // samples per series
    float shown_max_ = 1.f;              // eased automatic range
    Var<int> style_;                     // 0 line, 1 bars (its right-click menu)
    Var<bool> show_stats_;               // min / avg / max
    int applied_ = -1;                   // bars / stats as last made the options' defaults (bits)
};

// An overlay drawn by a function (overlay::custom).
using Fn = std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)>;
class Lambda : public Overlay {
public:
    // fn draws at pos and returns the size used; alpha is always 1 (the fade is already applied).
    Lambda(Fn fn, const Opts& opts = {}) : fn_(std::move(fn)), opts_(opts) {}
    Opts defaults() const override { return opts_; }
    ImVec2 draw(Ctx& c) override { return fn_ ? fn_(c.dl, c.pos, 1.f) : ImVec2(0, 0); }
    void set(Fn fn) { fn_ = std::move(fn); }                   // replace the drawing

private:
    Fn fn_;                              // the drawing
    Opts opts_;                          // its options
};

// ---------------------------------------------------------------------------------------------
// Short forms
// ---------------------------------------------------------------------------------------------
// A Graph, or the one already registered under id.
Graph& graph(std::string_view id, std::string_view title, std::string_view unit = {}, float min = 0.f, float max = 0.f, int samples = 128);
// Your own widget: draw at pos, return the size you used. The same id again replaces its drawing.
Overlay& custom(std::string_view id, std::string_view name, Fn fn, bool enabled = true);
// The same with options: host UI such as a control bar or a "Skip intro" button.
//   ts::overlay::custom("skip", "Skip intro", draw, {.draggable = false, .listed = false, .interactive = true,
//                       .anchor = ts::overlay::Anchor::BottomRight, .offset = {24, 96}});
// Draw with ts::draw / ts::style::col and it fades along. Interactive overlays: the cursor starts
// at pos, so ts::ui calls just work. The same id again replaces its drawing and options.
Overlay& custom(std::string_view id, std::string_view name, Fn fn, const Opts& opts);
// Who is watching you. fn is called every frame; rows animate in and out by name.
Overlay& spectators(std::function<std::vector<Spectator>()> fn, bool enabled = true);
// Watermark text segments after the title, e.g. "144 fps", "12:41". Default: user, fps, ping, clock.
void watermark_segments(std::function<std::vector<std::string>()> fn);
// Round-trip time in ms for the default watermark (hidden while fn returns a negative value).
void watermark_ping(std::function<float()> fn);

} // namespace overlay
} // namespace ts
