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

} // namespace ts
