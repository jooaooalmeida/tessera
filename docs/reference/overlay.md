# ts::overlay

Header: `include/tessera/overlay.h` (generated from its comments by `tools/check_api.py --emit`).

ts::overlay: things drawn on screen every frame, menu open or not (a watermark, a keybind list, a graph, a host's control bar). Tessera owns visibility and its toggle in Settings > Overlays, placement (anchor, drag, snapping to the screen and to other overlays, saving), fades, the window of interactive overlays, and each overlay's right-click menu while the menu is open (its own options, size, opacity, lock, reset, hide); an overlay draws its content.

```cpp
struct Compass : ts::overlay::Overlay {
    ImVec2 draw(ts::overlay::Ctx& c) override { ... return size; }
    ts::overlay::Opts defaults() const override { return {.anchor = ts::overlay::Anchor::Top}; }
};
ts::overlay::add<Compass>("compass", "Compass");
```

A screen edge, corner or the centre. None: the overlay's default_pos().

```cpp
enum class Anchor { None, TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
```

How an overlay behaves. Overlay::defaults() gives an overlay's own; add() can override them.

```cpp
struct Opts {
    bool draggable = true;  // the user moves it while the menu is open (position saved per machine)
    bool listed = true;  // a toggle in Settings > Overlays, saved in configs. false: the host
                                    // shows / hides it with set_visible(); not saved, not undoable
    bool interactive = false;  // drawn in its own borderless window: ts::ui controls, popovers and ImGui
                                    // widgets work in it and it takes the clicks over it. false: click-through
    Anchor anchor = Anchor::None;  // where it sits; resolution-independent
    ImVec2 offset = ImVec2(16, 16);  // design px in from the anchored edges (from the centre for centred axes)
    bool visible = true;  // starts shown (listed overlays: the default of their toggle)
    int order = 100;  // among overlays, lower first: drawing order (later on top) and the row
                                    // order in Settings > Overlays; ties keep registration order.
                                    // The watermark is 0, the keybind list 10
};
```

What Tessera hands an overlay each frame.

```cpp
struct Ctx {
    ImVec2 pos;  // top-left, already placed (anchored, dragged, snapped), screen pixels
    ImDrawList* dl = nullptr;  // where to draw (an interactive overlay's own window list)
    float fade = 1.f;  // 0..1, already applied to style::col, ts::draw and ImGui's style alpha
    bool interactive = false;  // ImGui items take input here; the cursor starts at pos
};
```

```cpp
class Overlay;  // below
```

Something on screen. Derive from it, then register an instance with add<O>().

```cpp
class Overlay {
    virtual ~Overlay() = default;
    // Draw at c.pos and return the size used (pixels): hit-testing, dragging and anchoring use it.
    // Don't fade or scale yourself: the fade is already applied.
    virtual ImVec2 draw(Ctx& c) = 0;
    // Its options when add() isn't given any. Default: Opts().
    virtual Opts defaults() const;
    // Where it sits (top-left, pixels) when it has no anchor and wasn't moved, on a display of the
    // given size. Default: 16 px in from the top-left corner.
    virtual ImVec2 default_pos(ImVec2 display, ImVec2 size) const;
    // Its own options, as rows added to g: users find them in the overlay's right-click menu (open
    // the menu, right-click the overlay), above the size, opacity and lock every overlay has.
    // Called once, when it's registered (listed overlays only). Every overlay's rows share one
    // settings path ("settings.overlays.<row id>"), so start row ids with id(). Default: none.
    virtual void settings(shell::Group& g);
    // Its translatable text besides its name (keys "settings.overlays.<id>.<suffix>"). Default: none.
    virtual void strings(component::Strings& s);
    // Shows live data (a clock, a graph): shell::needs_frame() stays true while it's visible.
    // Default: false.
    virtual bool live() const;
```

```cpp
    const std::string& id() const;  // as registered
    const std::string& name() const;  // as registered (its toggle's label in code)
    // Its name as shown: the translated label of its toggle (the name for unlisted overlays).
    const char* label() const;
    // Shown or hidden; it fades either way. Listed overlays: this is the user's toggle.
    bool visible() const;
    void set_visible(bool on);
    // Its options. draggable, interactive, anchor and offset may change at any time; listed,
    // visible and order are read when it's registered.
    Opts& opts();
    const Opts& opts() const;
    ImVec2 size() const;  // drawn last frame (pixels)
```

Register an overlay of class O, made from args, with O's defaults() or the given options. id names its settings ("overlays.<id>.enabled") and its translation key; name is its toggle's label. An id already registered as an O returns that one.

```cpp
template <class O, class... Args>
    requires(!detail::starts_with_opts<Args...>)
O& add(std::string_view id, std::string_view name, Args&&... args);
template <class O, class... Args>
O& add(std::string_view id, std::string_view name, const Opts& opts, Args&&... args);
// The overlay registered under id as an O, or nullptr.
template <class O>
O* find(std::string_view id);
```

Helpers for list overlays (the keybind list and spectators use them)

Rows that fade and slide in and out by key instead of popping.

```cpp
struct ListRows {
    struct Row { std::string key; float t = 0.f; bool alive = true; int order = 0; };  // t: 0..1 shown
    std::vector<Row> rows;  // live rows in the given order, then rows on their way out
    float empty_t = 1.f;  // 0..1: the list is empty (show a placeholder)
    int last_frame = -10;  // when the list re-appears, rows start settled (no reflow during the fade)
    // This frame's keys, in order: new ones fade in, missing ones fade out.
    void update(const std::vector<std::string>& keys);
    Row* find(const std::string& key);
};
// A list overlay's header at p, w x head pixels: icon (TS_ICON_*), title, a count badge, a divider.
void list_header(ImDrawList* dl, ImVec2 p, float w, float head, const char* icon, const char* title, int count);
```

Built-in overlays

The title bar in the top-left corner: logo, title, then segments (user, fps, ping, clock). Registered by shell::init() when Options::watermark is set.

```cpp
class Watermark : public Overlay {
    Opts defaults() const override;
    ImVec2 draw(Ctx& c) override;
```

```cpp
    std::function<std::vector<std::string>()> segments;  // text after the title; empty: user, fps, ping, clock
    std::function<float()> ping;  // round-trip ms for the default segments (< 0 hides it)
    // Its right-click menu: which default segments show, and in what order (per config).
    void settings(shell::Group& g) override;
```

The binds in effect (or all of them), with their keys. Registered by Tessera once the app has a bind (see shell::KeybindListMode).

```cpp
class KeybindList : public Overlay {
    Opts defaults() const override;
    ImVec2 draw(Ctx& c) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;  // left edge, a third of the way down
    void settings(shell::Group& g) override;  // "Show inactive binds"
```

Who is watching you (overlay::spectators).

```cpp
struct Spectator {
    std::string name;
    std::string detail;  // e.g. ts::i18n::tr("spec.first_person", "First person")
};
class SpectatorList : public Overlay {
    // fn: called every frame; rows animate in and out by name.
    explicit SpectatorList(std::function<std::vector<Spectator>()> fn);
    ImVec2 draw(Ctx& c) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;  // right edge, a third of the way down
    void set(std::function<std::vector<Spectator>()> fn);  // replace the source
```

A graph of the last n values (overlay::graph): one series or several, as a line or bars, with an optional threshold line and min / average / max. Its title is its name. Users switch line / bars and the statistics in its right-click menu.

```cpp
class Graph : public Overlay {
    // unit: shown after the value (translated by "settings.overlays.<id>.unit"). min / max: the
    // range (max <= min: automatic). samples: how many values it shows.
    Graph(std::string unit, float min = 0.f, float max = 0.f, int samples = 128);
    void push(float v);  // add a value to the first series
    void push(int series, float v);  // to another one, 0..7 (made on first use)
    // Name and colour a series (a legend appears with two or more). color: w == 0 picks one.
    void series(int index, std::string name, ImVec4 color = ImVec4(0, 0, 0, 0));
    ImVec2 draw(Ctx& c) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;  // bottom centre
    void settings(shell::Group& g) override;  // line / bars, min / avg / max
    void strings(component::Strings& s) override;
```

```cpp
    const char* fmt = "%.1f";  // printf format of the current value
    float min = 0.f, max = 0.f;  // the range; max <= min: automatic
    ImVec2 size = ImVec2(232, 92);  // design px (taller with a legend or the statistics)
    bool bars = false;  // the default style (users can switch it)
    bool stats = false;  // show min / avg / max by default
    // A dashed line at this value; the current value turns to the warning colour past it (above
    // it, or below with threshold_below). has_threshold = false: none.
    bool has_threshold = false;
    float threshold = 0.f;
    bool threshold_below = false;
```

An overlay drawn by a function (overlay::custom).

```cpp
using Fn = std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)>;
class Lambda : public Overlay {
    // fn draws at pos and returns the size used; alpha is always 1 (the fade is already applied).
    Lambda(Fn fn, const Opts& opts = {});
    Opts defaults() const override;
    ImVec2 draw(Ctx& c) override;
    void set(Fn fn);  // replace the drawing
```

Short forms

A Graph, or the one already registered under id.

```cpp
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
```
