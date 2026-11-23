# ts::settings

Header: `include/tessera/settings.h` (generated from its comments by `tools/check_api.py --emit`).

ts::settings: looking values up, undo and redo.

Look a value up by path ("aimbot.general.fov"). Returns an invalid Var if missing or of another type.

```cpp
template <class T> Var<T> get(std::string_view path);
```

Undo / redo setting changes (Ctrl+Z, Ctrl+Shift+Z or Ctrl+Y while the menu is open). A slider drag, a config load or a group paste is one step.

```cpp
bool undo();
bool redo();
bool can_undo();
bool can_redo();
```
