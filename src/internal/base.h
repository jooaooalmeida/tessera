// Tessera internals: implementation-side shorthands, raw access to handles, scale units. Not part of the public API.
#pragma once

namespace ts {

// The implementation refers to these often; the public API keeps them in their modules.
namespace detail { struct GroupState; struct SubtabState; struct TabState; }
// The layout tree's private state (internal/shell.h); public code sees shell::Group / Subtab / Tab.
using Group = detail::GroupState;
using Subtab = detail::SubtabState;
using Tab = detail::TabState;
using shell::Options;
using shell::KeybindListMode;
using shell::Toast;
using shell::notify;
using shell::tab;
using settings::undo;
using settings::redo;
using animation::bezier;
using overlay::Overlay;
using overlay::Graph;
using overlay::Spectator;
using overlay::Anchor;
using OverlayOpts = overlay::Opts;
using i18n::Text;
using i18n::tr;
using ControlCtx = component::Ctx;
using ControlOpts = component::Opts;
using detail::Row;   // a row in a group (internal/items.h)
using detail::Rescan;

// Tessera's own access to a handle's value: readable and writable, without firing on_change
// (the public API only offers value() and set()).
template <class T> T& raw(const Var<T>& v) { return *static_cast<T*>(detail::value(v.setting())); }

// ---------------------------------------------------------------------------------------------
// Scale. Every layout length is written in 100%-scale units with the _dp suffix (30_dp), so the
// whole interface follows the user's scale setting. Fonts are re-rasterised at the scaled size.
// ---------------------------------------------------------------------------------------------
extern float g_dp;
inline float operator""_dp(long double v) { return (float)v * g_dp; }
inline float operator""_dp(unsigned long long v) { return (float)v * g_dp; }
inline float dp(float v) { return v * g_dp; }

} // namespace ts
