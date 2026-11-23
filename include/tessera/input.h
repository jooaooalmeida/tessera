#pragma once
// ts::input: who owns the mouse and keyboard, and key names.
#include "core.h"

namespace ts {
namespace input {
// Whether the mouse belongs to the UI rather than the app beneath: an ImGui window (the menu, a
// popover, an interactive overlay, your own windows), a toast, or an overlay being dragged.
bool wants_mouse();
// Whether keys belong to the UI: a text field or a key capture has focus (don't run shortcuts).
bool wants_keyboard();
// A key bind as the menu shows it ("Ctrl+K", "M4", "None").
std::string key_name(const Keybind& k);
// A key bind somewhere in the menu: a key attached to a row, a keybind row (not the menu key) or a
// value bind ("hold Alt: FOV 10").
struct Bind {
    std::string id;       // unique: the key setting's path (value binds: "<path>#<n>")
    std::string label;    // the row's label (value binds: with the value they set)
    std::string key;      // the key as the menu shows it ("Ctrl+K")
    bool active = false;  // in effect right now
};
// Every bound key, in menu order (the keybind list overlay shows them).
std::vector<Bind> binds();
} // namespace input
} // namespace ts
