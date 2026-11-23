#pragma once
// ts::settings: looking values up, undo and redo.
#include "core.h"

namespace ts {
namespace settings {
// Look a value up by path ("aimbot.general.fov"). Returns an invalid Var if missing or of another type.
template <class T> Var<T> get(std::string_view path) { return Var<T>(detail::lookup(path, kind_of<T>::value)); }

// Undo / redo setting changes (Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y while the menu is open).
// A slider drag, a config load or a group paste is one step.
bool undo();
bool redo();
bool can_undo();
bool can_redo();
} // namespace settings
} // namespace ts
