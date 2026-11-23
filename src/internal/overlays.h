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

namespace detail {
// The overlay host's way into an overlay's private slot.
struct OverlayAccess {
    static OverlaySlot& slot(overlay::Overlay& o) { return o.slot_; }
};
} // namespace detail

// Animated popups (widgets.cpp): plain windows with their own open state.
// A control whose text changes (a click-to-confirm "Delete" -> "Click again to delete"): the old
// text and icon fade and slide out while the new ones come in.
struct LabelSwap {
    std::string now, prev;
    std::string now_icon, prev_icon;
    float t = 1.f;                   // 0 -> 1 since the last change
};
// A modal (ui::begin_modal): its open state and fade.
struct ModalState {
    bool open = false;
    float t = 0.f;
    int opened_frame = -1;
    int drawn_frame = -1;            // the last frame begin_modal ran for it
};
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
