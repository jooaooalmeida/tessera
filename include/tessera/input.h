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
} // namespace input
} // namespace ts
