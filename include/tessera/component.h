#pragma once
// ts::component: rows of your own in a group, drawn with the UI toolkit.
#include "ui.h"

namespace ts {
namespace component {

// A custom control in a group (shell::Group::control): Tessera carves the row, draws the label with its
// decorations and handles tooltip, right-click menu, undo, configs and greying; you draw the control.
struct Ctx {
    Box row;                    // the whole row
    Box label;                  // the label column (empty with full_width or no label)
    Box control;                // where your control goes: the right part of the row
    float hover = 0.f;          // animated 0..1: the row is under the mouse
    float enabled = 1.f;        // animated 0..1: 0 while greyed out
    bool disabled = false;      // greyed out by enabled_if() or the group's header switch (ImGui items are disabled too)
    ImDrawList* dl = nullptr;   // the card's draw list
};
// Draw the control into ctx.control (the cursor starts at its top-left) and return true when you
// changed the value.
template <class T> using Fn = std::function<bool(Ctx&, T& value)>;
struct Opts {
    float height = 32.f;        // design px: the row's height (a field row; switches are 30, sliders 44)
    float control_width = 0.f;  // design px; 0: the width the built-in combos and inputs use
    bool full_width = false;    // no label column: the control spans the row
};

} // namespace component
} // namespace ts
