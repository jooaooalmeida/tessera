// Tessera right-to-left layout. When the language reads right to left (i18n::rtl()), the menu is
// laid out as usual and then mirrored about its centre line: the sidebar ends up on the right,
// labels on the right of their controls, sliders and switches run the other way. The mouse is
// mirrored the same way while the menu draws, so everything is hit where it's seen.
//
// What must read the right way round isn't flipped but moved as a block to its mirrored place:
// every text run and icon (style/draw.cpp), text fields with their own mouse mapping, and anything an
// app wraps in draw::begin_rigid() / end_rigid(); raw ImGui rows (Group::custom) move as one block.
// Popovers opened from the mirrored menu open at the mirrored spot;
// their content, in windows of their own, isn't mirrored.
#include "internal.h"

#include <algorithm>

namespace ts {

bool mirror_wanted() { return has_ctx() && i18n::rtl() && ctx().opt.rtl_layout; }
bool mirroring() { return has_ctx() && ctx().mirror.active && ctx().mirror.suspended == 0; }
float mirror_axis2() { return ctx().mirror.axis2; }
Box mirror_box(const Box& b) {
    if (!mirroring()) return b;
    float a2 = ctx().mirror.axis2;
    return Box(ImVec2(a2 - b.max.x, b.min.y), ImVec2(a2 - b.min.x, b.max.y));
}

void mirror_begin(const Box& menu) {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    m = MirrorState();
    if (!mirror_wanted()) return;
    ImGuiContext& g = *GImGui;
    m.active = true;
    m.axis2 = menu.min.x + menu.max.x;
    m.real_mouse = g.IO.MousePos;
    m.real_hovered = g.HoveredWindow;
    m.real_hovered_under = g.HoveredWindowUnderMovingWindow;
    m.mouse = m.real_mouse;
    m.hovered = m.real_hovered;
    m.hovered_under = m.real_hovered_under;
    // the mouse is mirrored only over the menu itself: over a popover or anything else on top of it,
    // ImGui's own answer stands
    ImGuiWindow* menu_window = ImGui::FindWindowByName("##tessera");
    bool over_menu = menu.contains(m.real_mouse) && (!g.HoveredWindow || (menu_window && g.HoveredWindow->RootWindow == menu_window));
    if (over_menu && ImGui::IsMousePosValid(&m.real_mouse)) {
        m.mouse = ImVec2(m.axis2 - m.real_mouse.x, m.real_mouse.y);
        ImGui::FindHoveredWindowEx(m.mouse, false, &m.hovered, &m.hovered_under);
    }
    g.IO.MousePos = m.mouse;
    g.HoveredWindow = m.hovered;
    g.HoveredWindowUnderMovingWindow = m.hovered_under;
}

void mirror_suspend() {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    if (!m.active || m.suspended++ > 0) return;
    ImGuiContext& g = *GImGui;
    g.IO.MousePos = m.real_mouse;
    g.HoveredWindow = m.real_hovered;
    g.HoveredWindowUnderMovingWindow = m.real_hovered_under;
}
void mirror_resume() {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    if (!m.active || m.suspended == 0 || --m.suspended > 0) return;
    ImGuiContext& g = *GImGui;
    g.IO.MousePos = m.mouse;
    g.HoveredWindow = m.hovered;
    g.HoveredWindowUnderMovingWindow = m.hovered_under;
}

void rigid_begin(ImDrawList* dl, const Box* box) {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    if (!m.active || m.suspended) return;
    if (m.depth++ > 0) return;   // inside another block: it moves with that one
    m.open = MirrorState::Rigid{dl, dl->VtxBuffer.Size, 0, box != nullptr, box ? box->min.x : 0.f, box ? box->max.x : 0.f};
    // a block with a known extent may hold controls (a text field): the mouse maps onto it by moving,
    // the way the block moves, instead of mirroring
    ImGuiIO& io = ImGui::GetIO();
    m.block_mouse_x = io.MousePos.x;
    if (box && ImGui::IsMousePosValid(&io.MousePos)) io.MousePos.x = box->min.x + box->max.x - io.MousePos.x;
}
void rigid_end() {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    if (!m.active || m.suspended || m.depth == 0) return;
    if (--m.depth > 0) return;
    ImGui::GetIO().MousePos.x = m.block_mouse_x;
    m.open.v1 = m.open.dl->VtxBuffer.Size;
    if (m.open.v1 > m.open.v0) m.rigid.push_back(m.open);
}

namespace {

void mirror_list(ImDrawList* dl, float a2, const std::vector<MirrorState::Rigid>& rigid) {
    std::vector<unsigned char> done((size_t)dl->VtxBuffer.Size, 0);
    // blocks move to their mirrored place
    for (const MirrorState::Rigid& r : rigid) {
        if (r.dl != dl) continue;
        int v1 = std::min(r.v1, dl->VtxBuffer.Size);
        float lo = r.has_box ? r.x0 : FLT_MAX, hi = r.has_box ? r.x1 : -FLT_MAX;
        if (!r.has_box) for (int i = r.v0; i < v1; i++) { lo = std::min(lo, dl->VtxBuffer[i].pos.x); hi = std::max(hi, dl->VtxBuffer[i].pos.x); }
        float shift = (a2 - hi) - lo;
        for (int i = r.v0; i < v1; i++) if (!done[(size_t)i]) { dl->VtxBuffer[i].pos.x += shift; done[(size_t)i] = 1; }
    }
    // the rest is mirrored
    for (int i = 0; i < dl->VtxBuffer.Size; i++) if (!done[(size_t)i]) dl->VtxBuffer[i].pos.x = a2 - dl->VtxBuffer[i].pos.x;
    for (ImDrawCmd& cmd : dl->CmdBuffer) {
        float x0 = cmd.ClipRect.x, x1 = cmd.ClipRect.z;
        cmd.ClipRect.x = a2 - x1;
        cmd.ClipRect.z = a2 - x0;
    }
}

void mirror_tree(ImGuiWindow* w, float a2, const std::vector<MirrorState::Rigid>& rigid) {
    for (ImGuiWindow* child : w->DC.ChildWindows) {
        if (child->Hidden || !child->WasActive) continue;
        mirror_list(child->DrawList, a2, rigid);
        mirror_tree(child, a2, rigid);
    }
}

} // namespace

void mirror_apply(ImGuiWindow* root) {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    if (!m.active) return;
    mirror_list(root->DrawList, m.axis2, m.rigid);
    mirror_tree(root, m.axis2, m.rigid);
}

void mirror_end() {
    Context& c = ctx();
    MirrorState& m = c.mirror;
    if (!m.active) return;
    ImGuiContext& g = *GImGui;
    g.IO.MousePos = m.real_mouse;
    g.HoveredWindow = m.real_hovered;
    g.HoveredWindowUnderMovingWindow = m.real_hovered_under;
    m.active = false;
    m.rigid.clear();
}

// ---------------------------------------------------------------------------------------------
// Public: blocks that keep their direction, and whether the layout is mirrored
// ---------------------------------------------------------------------------------------------
bool style::mirrored() { return mirroring(); }
void draw::begin_rigid(ImDrawList* dl, const Box* box) { rigid_begin(dl ? dl : ImGui::GetWindowDrawList(), box); }
void draw::end_rigid() { rigid_end(); }

} // namespace ts
