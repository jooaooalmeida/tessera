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

// A damped spring moving toward target, kept by id: it can overshoot and settle like a physical one
// (a card that lands, a knob that bounces). stiffness: how hard it pulls; damping: how quickly it stops
// wobbling (2 * sqrt(stiffness) or more never overshoots). Follows Animation speed; with Reduce motion
// it settles without overshooting. Keeps shell::needs_frame() true while it moves.
float spring(ImGuiID id, float target, float stiffness = 180.f, float damping = 16.f);
float spring(const char* str_id, float target, float stiffness = 180.f, float damping = 16.f);   // keyed by ImGui::GetID(str_id)

// A timed animation you start and read: play() starts it, t() is its eased progress. Keep one per
// thing you animate (a member, a static); it's plain data.
//   if (opened) intro.play(0.3f);   draw_at(x0 + (x1 - x0) * intro.t());
struct Tween {
    double start = -1.0;                        // animation::time() when play() was called (< 0: never)
    float seconds = 0.f;                        // its length, already divided by Animation speed
    ImVec4 ease = ImVec4(0.25f, 0.1f, 0.25f, 1.f);   // CSS cubic bezier (x1, y1, x2, y2)
    // Start (or restart) now. seconds is divided by the user's Animation speed; with Reduce motion
    // the tween is finished at once.
    void play(float seconds, ImVec4 ease = ImVec4(0.25f, 0.1f, 0.25f, 1.f));
    void finish();          // jump to the end
    float linear() const;   // progress 0..1 without easing (1 when finished or never played)
    float t() const;        // eased progress 0..1; keeps shell::needs_frame() true while running
    bool running() const;
};

// A value through keyframes: each key's value at its time (seconds), eased from the key before with
// the key's curve (CSS cubic bezier; the default is linear). Before the first key: its value; after
// the last: the last value. Keys must be in time order.
struct Keyframe { float time; float value; ImVec4 ease = ImVec4(0.f, 0.f, 1.f, 1.f); };
float keyframes(const std::vector<Keyframe>& keys, float time);

// One after another: the progress of item `index` of `count` when the whole group is at t (0..1).
// Items start in turn and each takes (1 - spread) of the time, so with spread 0 they all move together
// and with spread near 1 strictly one at a time. Rows fading into a list, icons popping in.
float stagger(float t, int index, int count, float spread = 0.5f);
} // namespace animation

} // namespace ts
