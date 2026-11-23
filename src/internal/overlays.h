// Tessera internals: overlay classes, toasts, popup state. Not part of the public API.
#pragma once

namespace ts {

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

} // namespace ts
