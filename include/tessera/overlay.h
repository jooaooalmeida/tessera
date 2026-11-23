#pragma once
// ts::overlay: things drawn on screen every frame, menu open or not.
#include "core.h"

namespace ts {
namespace overlay {

// ---------------------------------------------------------------------------------------------
// Overlay widgets - drawn every frame, menu open or not. Draggable while the menu is open.
// Each gets "overlays.<id>.enabled" (in configs) and a per-machine position.
// overlay::Opts makes them host UI too: fixed, anchored to a screen edge, controlled by
// the host instead of Settings > Overlays, and interactive.
// ---------------------------------------------------------------------------------------------
// A screen edge, corner or the centre. None: the overlay's default_pos().
enum class Anchor { None, TopLeft, Top, TopRight, Left, Center, Right, BottomLeft, Bottom, BottomRight };
struct Opts {
    bool draggable = true;          // the user moves it while the menu is open (position saved per machine)
    bool listed = true;             // a toggle in Settings > Overlays, saved in configs. false: the host
                                    // shows / hides it with set_visible(); not saved, not undoable
    bool interactive = false;       // drawn in its own borderless window: ts::ui controls, popovers and ImGui
                                    // widgets work in it and it takes the clicks over it. false: click-through
    Anchor anchor = Anchor::None;   // where it sits; resolution-independent
    ImVec2 offset = ImVec2(16, 16); // design px in from the anchored edges (from the centre for centred axes)
    bool visible = true;            // starts shown (listed overlays: the default of their toggle)
};

class Overlay {
public:
    virtual ~Overlay() = default;
    // Draw at pos and return the size used. alpha fades the widget in and out.
    virtual ImVec2 draw(ImDrawList* dl, ImVec2 pos, float alpha) = 0;
    virtual ImVec2 default_pos(ImVec2 display, ImVec2 size) const { (void)display; (void)size; return ImVec2(16, 16); }
    // Built-in overlays fade through ImGui's style alpha and get alpha = 1; yours get the fade as `alpha`.
    virtual bool fades_with_style() const { return false; }

    // Shown or hidden; it fades either way. Listed overlays: this is the user's toggle.
    void set_visible(bool on) { if (enabled.valid() && enabled.value() != on) enabled.set(on); }
    bool visible() const { return enabled.valid() && enabled.value(); }

    std::string id, name;
    Var<bool> enabled;
    Var<ImVec2> pos;      // fraction of the free screen space x10000 per axis; (-1,-1) = default position
    // draggable, interactive, anchor and offset may change at any time; listed and visible are read
    // when the overlay is registered
    Opts opts;
    ImVec2 size_ = ImVec2(0, 0);
    ImVec2 shown_ = ImVec2(-1, -1);   // eased on-screen position
    float alpha_ = 0.f;
};

class Graph : public Overlay {
public:
    void push(float v);
    ImVec2 draw(ImDrawList* dl, ImVec2 pos, float alpha) override;
    ImVec2 default_pos(ImVec2 display, ImVec2 size) const override;
    bool fades_with_style() const override { return true; }

    std::string title, unit;            // translated by the keys "settings.overlays.<id>" and "...<id>.unit"
    std::string title_src, unit_src;    // as given in code
    const char* fmt = "%.1f";
    float min = 0.f, max = 0.f;          // max == 0: auto range
    std::vector<float> samples;
    int head = 0, count = 0;
    float shown_max = 1.f;
    ImVec2 size = ImVec2(232, 92);       // at 100% scale
};

struct Spectator {
    std::string name;
    std::string detail;                  // e.g. ts::i18n::tr("spec.first_person", "First person")
};

Graph& graph(std::string_view id, std::string_view title, std::string_view unit = {}, float min = 0.f, float max = 0.f, int samples = 128);
// Your own widget: draw at pos, return the size you used.
Overlay& custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)> fn, bool enabled = true);
// The same with options: host UI such as a control bar or a "Skip intro" button.
//   ts::overlay::custom("skip", "Skip intro", draw, {.draggable = false, .listed = false, .interactive = true,
//                       .anchor = ts::overlay::Anchor::BottomRight, .offset = {24, 96}});
// It fades through the style alpha (draw with ts::draw / ts::style::col and it fades along), so
// fn gets alpha = 1. Interactive overlays: the cursor starts at pos, so ts::ui calls just work.
Overlay& custom(std::string_view id, std::string_view name, std::function<ImVec2(ImDrawList*, ImVec2 pos, float alpha)> fn, const Opts& opts);
// Who is watching you. fn is called every frame; rows animate in and out by name.
Overlay& spectators(std::function<std::vector<Spectator>()> fn, bool enabled = true);
// Watermark text segments after the title, e.g. "144 fps", "12:41". Default: user, fps, ping, clock.
void watermark_segments(std::function<std::vector<std::string>()> fn);
// Round-trip time in ms for the default watermark (hidden while fn returns a negative value).
void watermark_ping(std::function<float()> fn);

} // namespace overlay
} // namespace ts
