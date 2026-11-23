// component::Combo, Multi and FileCombo: a field that opens a list of options.
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"

#include <algorithm>

namespace ts {
namespace component {

static std::string combo_words(const std::vector<std::string>& names) {
    std::string r;
    for (auto& n : names) r += (r.empty() ? "" : " ") + n;
    return r;
}

bool Combo::draw(Ctx& c, int& value) {
    next_control_is_row(c);
    return ui::combo(label(), &value, shown_);
}
void Combo::clamp(int& value) const {
    if (!source_.empty()) value = std::max(0, std::min(value, (int)source_.size() - 1));
}
std::string Combo::format(const int& value) const { return value >= 0 && value < (int)shown_.size() ? shown_[(size_t)value] : "-"; }
std::string Combo::search_text() const { return combo_words(shown_); }

bool Multi::draw(Ctx& c, uint64_t& value) {
    next_control_is_row(c);
    return ui::multi(label(), &value, shown_);
}
void Multi::clamp(uint64_t& value) const {
    if (source_.size() < 64) value &= (1ull << source_.size()) - 1ull;
}
std::string Multi::format(const uint64_t& value) const {
    std::string r;
    for (size_t i = 0; i < shown_.size(); i++) if (value & (1ull << i)) r += (r.empty() ? "" : ", ") + shown_[i];
    return r.empty() ? i18n::builtin("ui.none") : r;
}
std::string Multi::search_text() const { return combo_words(shown_); }

// A string value picked from a refreshed list: edited as an index into it.
FileCombo::FileCombo(Refresh refresh) : refresh_(std::move(refresh)) {
    if (refresh_) refresh_(names_, values_);
}
bool FileCombo::draw(Ctx& c, std::string& value) {
    if (refresh_ && rescan_.due()) refresh_(names_, values_);
    int cur = -1;
    for (size_t i = 0; i < values_.size(); i++) if (values_[i] == value) cur = (int)i;
    next_control_is_row(c);
    bool changed = false;
    if (ui::combo(label(), &cur, names_) && cur >= 0 && cur < (int)values_.size()) {
        value = values_[(size_t)cur];
        changed = true;
    }
    if (ImGui::IsItemClicked()) rescan_.epoch = -1;   // opening the list rescans
    return changed;
}
std::string FileCombo::search_text() const { return combo_words(names_); }

} // namespace component
} // namespace ts
