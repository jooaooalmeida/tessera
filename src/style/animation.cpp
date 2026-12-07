// Tessera animation: eased values.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

// ---------------------------------------------------------------------------------------------
// Animation
// ---------------------------------------------------------------------------------------------
float anim_k(float speed) {
    Context& c = ctx();
    float mul = c.anim_speed.valid() ? raw(c.anim_speed) : 1.f;
    if (reduced_motion()) mul *= 2.5f;   // fewer moving parts and quicker fades
    return 1.f - std::exp(-speed * mul * c.dt);
}

float ease_toward(float& v, float target, float k, float eps) {
    v += (target - v) * k;
    if (std::fabs(target - v) < eps) v = target;
    else keep_animating();
    return v;
}

float anim(ImGuiID id, float target, float speed, float init) {
    Context& c = ctx();
    auto it = c.anims.find(id);
    if (it == c.anims.end()) it = c.anims.emplace(id, init < 0.f ? target : init).first;
    return ease_toward(it->second, target, anim_k(speed), 0.0005f);
}
float anim(const char* str_id, float target, float speed) { return anim(ImGui::GetID(str_id), target, speed); }

// ---------------------------------------------------------------------------------------------
// Springs, tweens, keyframes, stagger (ts::animation)
// ---------------------------------------------------------------------------------------------
float animation::spring(ImGuiID id, float target, float stiffness, float damping) {
    Context& c = ctx();
    auto it = c.springs.find(id);
    if (it == c.springs.end()) it = c.springs.emplace(id, ImVec2(target, 0.f)).first;
    ImVec2& s = it->second;   // (value, velocity)
    stiffness = std::max(stiffness, 1.f);
    if (reduced_motion()) damping = std::max(damping, 2.f * std::sqrt(stiffness));   // no overshoot
    // semi-implicit Euler in small steps: stable for any stiffness a UI would use
    float dt = c.dt * animation::speed();
    int n = std::max(1, (int)std::ceil(dt / (1.f / 240.f)));
    float h = dt / (float)n;
    for (int i = 0; i < n; i++) {
        float acc = stiffness * (target - s.x) - damping * s.y;
        s.y += acc * h;
        s.x += s.y * h;
    }
    float scale = std::max(1.f, std::fabs(target));
    if (std::fabs(target - s.x) < 0.0005f * scale && std::fabs(s.y) < 0.005f * scale) s = ImVec2(target, 0.f);
    else keep_animating();
    return s.x;
}
float animation::spring(const char* str_id, float target, float stiffness, float damping) { return spring(ImGui::GetID(str_id), target, stiffness, damping); }

void animation::Tween::play(float len, ImVec4 e) {
    start = ctx().time;
    seconds = reduced_motion() ? 0.f : std::max(0.f, len) / animation::speed();
    ease = e;
}
void animation::Tween::finish() { start = ctx().time - (double)seconds - 1.0; }
float animation::Tween::linear() const {
    if (start < 0.0 || seconds <= 0.f) return 1.f;
    return saturate((float)((ctx().time - start) / seconds));
}
float animation::Tween::t() const {
    float l = linear();
    if (l < 1.f) keep_animating();
    return l >= 1.f ? 1.f : animation::bezier(ease, l);
}
bool animation::Tween::running() const { return linear() < 1.f; }

float animation::keyframes(const std::vector<Keyframe>& keys, float time) {
    if (keys.empty()) return 0.f;
    if (time <= keys.front().time) return keys.front().value;
    for (size_t i = 1; i < keys.size(); i++) {
        const Keyframe& a = keys[i - 1];
        const Keyframe& b = keys[i];
        if (time <= b.time) {
            float span = b.time - a.time;
            float f = span > 0.f ? (time - a.time) / span : 1.f;
            return a.value + (b.value - a.value) * animation::bezier(b.ease, f);
        }
    }
    return keys.back().value;
}

float animation::stagger(float t, int index, int count, float spread) {
    if (count <= 1) return saturate(t);
    spread = clampf(spread, 0.f, 0.98f);
    float start = spread * (float)index / (float)(count - 1);
    return saturate((t - start) / (1.f - spread));
}

} // namespace ts
