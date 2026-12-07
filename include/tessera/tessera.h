#pragma once
// Tessera - a styled component library for Dear ImGui (>= 1.92).
// Backend agnostic: it only talks to ImGui and ImDrawList. Each module has its own header and
// namespace; this header includes them all.
//
//   ts::shell::init();                                    // after ImGui::CreateContext()
//   auto& aim = ts::shell::tab("Aimbot", TS_ICON_CROSSHAIR);
//   auto& g   = aim.subtab("General").group("Targeting");
//   auto on   = g.toggle("enabled", "Enabled");
//   auto fov  = g.slider("fov", "Field of view", 1.f, 180.f, 90.f, "%.0f deg");
//   ...
//   ImGui::NewFrame(); ts::shell::render(); ImGui::Render();
//   if (on.active()) use(fov.value());
#include "core.h"        // ts::        values, Var / Ref handles, Box
#include "style.h"       // ts::style   theme colours, design tokens, fades
#include "animation.h"   // ts::animation
#include "image.h"       // ts::image   pictures from files, memory or the web, animated GIFs
#include "draw.h"        // ts::draw    text, icons, cards, fields, pictures
#include "font.h"        // ts::font    fonts, icons by name
#include "input.h"       // ts::input   mouse / keyboard ownership, key names
#include "ui.h"          // ts::ui      controls on plain values, popovers, menus, tooltips
#include "component.h"   // ts::component  your own rows in a group
#include "i18n.h"        // ts::i18n    translations
#include "settings.h"    // ts::settings  lookup, undo / redo
#include "config.h"      // ts::config  configs
#include "theme.h"       // ts::theme   runtime theme, theme files
#include "overlay.h"     // ts::overlay  on-screen overlays
#include "shell.h"       // ts::shell   setup, frame, tabs and groups, notifications
#include "scripts.h"     // ts::scripts  the opt-in Scripts tab
