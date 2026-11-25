// ts::ui controls drawn by built-in components (stepper, radio, chips, select, text area, dates,
// curve, list, progress, alert): each keeps a row of its own by id, outside any group, and edits the
// caller's value.
#include "internal.h"

#include <functional>

namespace ts {

namespace {
struct HostedRow {
    std::unique_ptr<Row> row;
    size_t key = 0;         // what the component was made from (rebuilt when it changes)
    int frame = 0;          // last drawn (rows unseen for a while are dropped)
};
std::unordered_map<ImGuiID, HostedRow>& hosted_rows() { static std::unordered_map<ImGuiID, HostedRow> m; return m; }

// a key for what a component is made of
struct KeyOf {
    size_t h = 1469598103934665603ull;
    template <class T> KeyOf& operator<<(const T& v) { h = (h ^ std::hash<T>{}(v)) * 1099511628211ull; return *this; }
    KeyOf& operator<<(const char* s) { return *this << std::string(s ? s : ""); }
    KeyOf& operator<<(const std::vector<std::string>& v) { for (auto& s : v) *this << s; return *this << v.size(); }
};

template <class C, class Make>
bool hosted(const char* label, void* value, size_t key, Make make) {
    ui::Scope scope;
    Context& c = ctx();
    std::string shown = ui::shown_label(label);
    ImGui::PushID(label);
    ImGuiID id = ImGui::GetID("##hosted");
    auto& rows = hosted_rows();
    int frame = ImGui::GetFrameCount();
    if (rows.size() > 64 && (frame & 255) == 0)   // forget controls not drawn for a while
        for (auto it = rows.begin(); it != rows.end();) it = frame - it->second.frame > 600 ? rows.erase(it) : std::next(it);
    HostedRow& h = rows[id];
    if (!h.row || h.key != key) {
        h.row = std::make_unique<Row>();
        h.row->comp = make();
        detail::RowAccess::attach(*h.row->comp, h.row.get());
        h.row->uid = id;
        h.key = key;
    }
    h.frame = frame;
    Row& r = *h.row;
    r.label = shown;
    float w = c.next_width > 0.f ? c.next_width : ui::avail_w();
    c.next_width = 0.f;
    ImGui::BeginGroup();
    bool changed = draw_hosted(r, w, value);
    ImGui::EndGroup();
    ImGui::PopID();
    return changed;
}
} // namespace

namespace ui {

bool stepper(const char* label, int* v, int min, int max, int step, const char* fmt) {
    std::string f = fmt ? fmt : "%d";
    bool changed = hosted<component::Stepper>(label, v, (KeyOf() << min << max << step << f).h, [&] { return std::make_unique<component::Stepper>(min, max, step, f); });
    return changed;
}
bool radio(const char* label, int* sel, const std::vector<std::string>& options) {
    return hosted<component::Radio>(label, sel, (KeyOf() << options).h, [&] { return std::make_unique<component::Radio>(options); });
}
bool chips(const char* label, uint64_t* mask, const std::vector<std::string>& options) {
    return hosted<component::Chips>(label, mask, (KeyOf() << options).h, [&] { return std::make_unique<component::Chips>(options); });
}
bool select(const char* label, int* sel, const std::vector<std::string>& options, int rows) {
    return hosted<component::Select>(label, sel, (KeyOf() << options << rows).h, [&] { return std::make_unique<component::Select>(options, rows); });
}
bool textarea(const char* label, std::string* text, const char* hint, int lines) {
    std::string h = hint ? hint : "";
    return hosted<component::TextArea>(label, text, (KeyOf() << h << lines).h, [&] { return std::make_unique<component::TextArea>(h, lines); });
}
bool date(const char* label, int* day, const CalendarOpts& o) {
    return hosted<component::DatePicker>(label, day, (KeyOf() << o.first << o.last).h, [&] { return std::make_unique<component::DatePicker>(o.first, o.last); });
}
bool date_range(const char* label, int* from, int* to, const CalendarOpts& o) {
    ImVec2 v((float)*from, (float)*to);
    if (!hosted<component::DateRange>(label, &v, (KeyOf() << o.first << o.last).h, [&] { return std::make_unique<component::DateRange>(o.first, o.last); })) return false;
    *from = (int)v.x;
    *to = (int)v.y;
    return true;
}
bool curve(const char* label, Curve* c) {
    return hosted<component::CurveEditor>(label, c, 0, [] { return std::make_unique<component::CurveEditor>(); });
}
bool list(const char* label, std::vector<std::string>* items, const char* hint) {
    std::string h = hint ? hint : "";
    return hosted<component::List>(label, items, (KeyOf() << h).h, [&] { return std::make_unique<component::List>(h); });
}
void progress(const char* label, float fraction, const char* fmt) {
    // the component reads its value through a function: point it at this frame's
    static float now = 0.f;
    now = fraction;
    std::string f = fmt ? fmt : "%.0f%%";
    hosted<component::Progress>(label, nullptr, (KeyOf() << f).h, [&] { return std::make_unique<component::Progress>([] { return now; }, f); });
}
void alert(const char* title, const char* body, Tone tone, const char* icon) {
    std::string b = body ? body : "";
    std::string id = std::string(title ? title : "") + "##alert";
    hosted<component::Alert>(id.c_str(), nullptr, (KeyOf() << b << (int)tone << icon).h, [&] { return std::make_unique<component::Alert>(tone, b, icon); });
}

} // namespace ui
} // namespace ts
