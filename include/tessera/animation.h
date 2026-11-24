#pragma once
// ts::animation: eased values that follow the user's Animation speed and Reduce motion settings.
#include "core.h"

namespace ts {

// Animation, the way the built-in controls animate.
namespace animation {
// An eased value moving toward target, kept by key (frame-rate independent exponential easing).
// Honours Animation speed; with Reduce motion it settles faster.
float anim(ImGuiID id, float target, float speed = 14.f);
float anim(const void* key, float target, float speed = 14.f);
float anim(const char* str_id, float target, float speed = 14.f);   // keyed by ImGui::GetID(str_id)
// Set the value kept by id at once (e.g. with Reduce motion); returns it.
float snap(ImGuiID id, float value);
// The per-frame easing factor for a speed, for values you keep yourself: v += (target - v) * factor(14)
float factor(float speed);
// Move v toward target by factor (see factor()), snapping when within eps. While it moves,
// shell::needs_frame() stays true. Returns v.
float ease_toward(float& v, float target, float factor, float eps = 0.0005f);
// Something you animate yourself moved this frame: shell::needs_frame() stays true.
void moving();
float ease_out(float t);         // cubic, t in 0..1
float distance(float px);        // px, or 0 with Reduce motion: use for slides and nudges
bool reduced();
float dt();                      // this frame's animation delta in seconds (clamped; short after an idle stretch, see shell::needs_frame)
float speed();                   // the user's Animation speed (1 = normal): divide timed animations' lengths by it
float ease_in_out(float t);      // smooth start and end (smoothstep), t in 0..1: for timed animations
double time();                   // seconds since init
// Evaluate a CSS-style cubic bezier (x1, y1, x2, y2) at x in 0..1. For curve settings use Curve::eval.
float bezier(ImVec4 curve, float x);
} // namespace animation

} // namespace ts
