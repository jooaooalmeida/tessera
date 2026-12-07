# ts (core vocabulary types)

Header: `include/tessera/core.h` (generated from its comments by `tools/check_api.py --emit`).

Tessera core: the vocabulary types every module shares (values, handles to settings, boxes). Everything else lives in a module namespace: ts::shell, ts::style, ts::ui, ts::component...

Bumped when the public API's shape changes (tools/render_diff builds against several levels).

Values

```cpp
enum class BindMode : uint8_t { Hold = 0, Toggle = 1, Always = 2 };
```

A key plus optional modifiers that must be held with it (ImGuiMod_Ctrl | ImGuiMod_Shift | ...). Build one from a chord: Keybind(ImGuiMod_Ctrl | ImGuiKey_P, BindMode::Toggle).

```cpp
struct Keybind {
    ImGuiKey key = ImGuiKey_None;
    BindMode mode = BindMode::Hold;
    int mods = 0;
    Keybind() = default;
    Keybind(ImGuiKey k, BindMode m = BindMode::Hold, int md = 0);
    Keybind(ImGuiKeyChord chord, BindMode m);
    bool operator==(const Keybind& o) const;
    bool operator!=(const Keybind& o) const;
};
```

A smoothing / easing curve: points from x = 0 to x = 1 (y in 0..1), joined by a smooth line that passes through every point and never overshoots them (monotone cubic), so it stays a valid easing however the points are placed. The first and last point sit at x = 0 and x = 1. Up to 16 points. float k = curve.eval(t);           // t in 0..1

```cpp
struct Curve {
    static constexpr int kMaxPoints = 16;
    std::vector<ImVec2> points;
    Curve() : points{ImVec2(0, 0), ImVec2(1, 1)} {}
    Curve(std::initializer_list<ImVec2> p);
    // Points along a CSS-style cubic bezier (x1, y1, x2, y2), e.g. ease = (0.25, 0.1, 0.25, 1).
    static Curve from_bezier(ImVec4 cubic, int inner_points = 3);
    float eval(float x) const;
    // Make it valid: sorted, inside the unit square, ends at x = 0 and 1, points at least 0.01 apart, at most kMaxPoints.
    void normalize();
    bool operator==(const Curve& o) const;
    bool operator!=(const Curve& o) const;
};
```

A colour gradient: stops along 0..1, each a position and a colour, blended in between. Up to 8 stops. ImVec4 c = health.eval(hp / 100.f);   // red at 0, green at 1

```cpp
struct Gradient {
    struct Stop {
        float pos = 0.f;
        ImVec4 color = ImVec4(1, 1, 1, 1);
    };
    static constexpr int kMaxStops = 8;
    std::vector<Stop> stops;
    Gradient() : stops{{0.f, ImVec4(0.937f, 0.267f, 0.267f, 1.f)}, {1.f, ImVec4(0.063f, 0.725f, 0.506f, 1.f)}} {}
    Gradient(std::initializer_list<Stop> s);
    ImVec4 eval(float t) const;
    // Make it valid: positions in 0..1 and sorted, between 2 and kMaxStops stops.
    void normalize();
    bool operator==(const Gradient& o) const;
    bool operator!=(const Gradient& o) const;
};
```

The value types Tessera stores (a setting's kind).

```cpp
enum class Kind : uint8_t { Bool, Int, Float, Color, Key, Mask, Text, Vec2, List, Curve, Gradient };
```

kind_of<T>::value: the Kind of a C++ value type (bool, int, float, ImVec4, Keybind, uint64_t, std::string, ImVec2, std::vector<std::string>, Curve).

```cpp
template <class T> struct kind_of;
template <> struct kind_of<bool>        { static constexpr Kind value = Kind::Bool; };
template <> struct kind_of<int>         { static constexpr Kind value = Kind::Int; };
template <> struct kind_of<float>       { static constexpr Kind value = Kind::Float; };
template <> struct kind_of<ImVec4>      { static constexpr Kind value = Kind::Color; };
template <> struct kind_of<Keybind>     { static constexpr Kind value = Kind::Key; };
template <> struct kind_of<uint64_t>    { static constexpr Kind value = Kind::Mask; };
template <> struct kind_of<std::string> { static constexpr Kind value = Kind::Text; };
template <> struct kind_of<ImVec2>      { static constexpr Kind value = Kind::Vec2; };
template <> struct kind_of<std::vector<std::string>> { static constexpr Kind value = Kind::List; };
template <> struct kind_of<Curve>       { static constexpr Kind value = Kind::Curve; };
template <> struct kind_of<Gradient>    { static constexpr Kind value = Kind::Gradient; };
```

Private types the handles point at.

```cpp
struct Setting;
```

A stable handle to a value owned by Tessera (or bound to one of yours). Cheap to copy; value() is a pointer read, so keep handles around instead of looking values up per frame.

```cpp
template <class T> class Var {
```

What builders return: a Var plus chainable options for the widget that owns it.

```cpp
template <class T> class Ref : public Var<T> {
```

A rectangle you carve pieces off: rows are built as "take the control from the right, the label gets the rest" instead of hand-computed offsets. Coordinates are screen pixels.

```cpp
struct Box {
    ImVec2 min, max;
    Box() = default;
    Box(ImVec2 a, ImVec2 b);
    static Box at(ImVec2 p, ImVec2 size);
    float w() const;
    float h() const;
    ImVec2 size() const;
    ImVec2 center() const;
    bool empty() const;
    bool contains(ImVec2 p) const;
    Box inset(float x, float y) const;
    // cut a piece off one side; the box keeps the rest (minus the gap)
    Box take_left(float width, float gap = 0.f);
    Box take_right(float width, float gap = 0.f);
    Box take_top(float height, float gap = 0.f);
    Box take_bottom(float height, float gap = 0.f);
    // The same with a fraction (0..1) of the box's width or height, rounded to whole pixels.
    Box take_left_frac(float f, float gap = 0.f);
    Box take_right_frac(float f, float gap = 0.f);
    Box take_top_frac(float f, float gap = 0.f);
    Box take_bottom_frac(float f, float gap = 0.f);
    // Column i of n equally wide columns with gap pixels between them (edges on whole pixels, so
    // neighbours never overlap or leave a seam). split_y: the same for rows.
    Box split_x(int i, int n, float gap = 0.f) const;
    Box split_y(int i, int n, float gap = 0.f) const;
    // a box of the given size centred vertically at the right / left edge
    Box right(float width, float height) const;
    Box left(float width, float height) const;
};
```
