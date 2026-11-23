// Tessera widgets, part two: segmented control, curve editor, list editor, preview canvas.
#include "internal.h"

#include <algorithm>
#include <cfloat>
#include <cstdio>

namespace ts {


// ---------------------------------------------------------------------------------------------
// Segmented control: equal segments with a highlight that slides to the selection.
// The highlight offset is relative to the control, so moving or scrolling never animates it.
// ---------------------------------------------------------------------------------------------
int segment_control(const char* id, const char* const* labels, int n, int sel, ImVec2 pos, ImVec2 size, float fs) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGui::PushID(id);
    const float pad = 3_dp;
    pos = ImVec2(std::round(pos.x), std::round(pos.y));
    dl->AddRectFilled(pos, pos + size, col(T().raised), 8_dp);
    float sw = (size.x - pad * 2.f) / std::max(1, n);
    // highlight first (under the labels), eased toward the selection
    // the highlight is kept as a fraction (selection index), so a width change never animates it;
    // only a new selection slides
    ImGuiID ix = ImGui::GetID("##ind");
    float target = (float)sel;
    auto it = c.anims.find(ix);
    if (it == c.anims.end() || reduced_motion()) it = c.anims.insert_or_assign(ix, target).first;
    ease_toward(it->second, target, anim_k(18.f));
    ImVec2 ha(std::round(pos.x + pad + it->second * sw), pos.y + pad), hb(std::round(ha.x + sw), pos.y + size.y - pad);
    bool dark = raw(c.dark);
    if (!dark) dl->AddRectFilled(ha + ImVec2(0, 1_dp), hb + ImVec2(0, 1.5_dp), col(T().shadow, 0.6f), 6_dp);
    dl->AddRectFilled(ha, hb, col(dark ? T().hover : T().surface), 6_dp);
    int result = sel;
    for (int i = 0; i < n; i++) {
        ImVec2 a(pos.x + pad + sw * i, pos.y + pad);
        ImGui::SetCursorScreenPos(a);
        ImGui::PushID(i);
        if (ImGui::InvisibleButton("##seg", ImVec2(sw, size.y - pad * 2.f))) result = i;
        float hv = anim(ImGui::GetID("h"), ImGui::IsItemHovered() ? 1.f : 0.f, 18.f);
        float at = anim(ImGui::GetID("a"), i == sel ? 1.f : 0.f, 16.f);
        ImGui::PopID();
        text_in(dl, c.body, fs, Box(ImVec2(a.x + 4_dp, pos.y), ImVec2(a.x + sw - 4_dp, pos.y + size.y)), col(mix(mix(T().muted, T().text, hv * 0.6f), T().text, at)), labels[i], AlignCenter);
    }
    ImGui::PopID();
    return result;
}

static float seg_need(const std::vector<std::string>& options) {
    Context& c = ctx();
    float mw = 0.f;
    for (auto& o : options) mw = std::max(mw, text_w(c.body, c.fs - 0.5_dp, o.c_str()));
    return std::round((mw + 22_dp) * (float)options.size() + 6_dp);
}

// beside the label when both fit, else under it
static bool seg_inline(const RowSpec& r, const std::vector<std::string>& options, float w) {
    Context& c = ctx();
    bool labelled = r.label && *r.label;
    float lw = text_w(c.body, c.fs, labelled ? r.label : "") + (r.tooltip && *r.tooltip ? 18_dp : 0.f) + 16_dp;
    return !labelled || lw + seg_need(options) <= w;
}

float segmented_core_height(const RowSpec& r, const std::vector<std::string>& options, float w) { return seg_inline(r, options, w) ? 32_dp : 20_dp + 4_dp + 32_dp; }

// Segmented row: 2-5 options in a pill with a sliding highlight, beside the label (or under it when narrow).
bool segmented_core(const RowSpec& r, int* vp, const std::vector<std::string>& options, float w) {
    Context& c = ctx();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImVec2 p = ImGui::GetCursorScreenPos();
    bool inl = seg_inline(r, options, w);
    bool labelled = r.label && *r.label;
    std::vector<const char*> labels;
    for (auto& o : options) labels.push_back(o.c_str());
    int& v = *vp;
    ImVec2 sp;
    ImVec2 ss;
    if (inl) {
        float need = std::min(seg_need(options), w);
        ss = ImVec2(labelled ? need : w, 30_dp);
        sp = ImVec2(p.x + w - ss.x, p.y + 1_dp);
        ImGui::SetCursorScreenPos(p);
        if (labelled || r.item) {
            ImGui::InvisibleButton("##lbl", ImVec2(std::max(1.f, w - ss.x - 8_dp), 32_dp));
            if (r.tooltip && *r.tooltip) tip(ImGui::IsItemHovered(), r.key, r.tooltip);
            if (labelled) row_label(dl, r, p, 32_dp, ImGui::IsItemHovered() ? 1.f : 0.f, w - ss.x - 8_dp);
        }
    } else {
        row_label(dl, r, p, 20_dp, 0.f, w);
        sp = ImVec2(p.x, p.y + 24_dp);
        ss = ImVec2(w, 32_dp);
    }
    bool changed = false;
    if (!labels.empty()) {
        int nv = segment_control("##segc", labels.data(), (int)labels.size(), std::min(std::max(v, 0), (int)labels.size() - 1), sp, ss, c.fs - 0.5_dp);
        if (nv != v) { v = nv; changed = true; }
    }
    ImGui::SetCursorScreenPos(p);
    ImGui::Dummy(ImVec2(w, segmented_core_height(r, options, w)));
    return changed;
}

} // namespace ts
