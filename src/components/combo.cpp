// component::Combo, Multi and FileCombo: a field that opens a list of options.
#include "internal.h"

#include <algorithm>

namespace ts {
namespace component {

static std::string joined(const std::vector<std::string>& names) {
    std::string r;
    for (auto& n : names) r += (r.empty() ? "" : " ") + n;
    return r;
}

bool Combo::draw(Ctx& c, int& value) { return combo_core(item_row(*row()), &value, nullptr, shown_, c.row.w(), false); }
void Combo::clamp(int& value) const {
    if (!source_.empty()) value = std::max(0, std::min(value, (int)source_.size() - 1));
}
std::string Combo::format(const int& value) const { return value >= 0 && value < (int)shown_.size() ? shown_[(size_t)value] : "-"; }
std::string Combo::search_text() const { return joined(shown_); }

bool Multi::draw(Ctx& c, uint64_t& value) { return combo_core(item_row(*row()), nullptr, &value, shown_, c.row.w(), false); }
void Multi::clamp(uint64_t& value) const {
    if (source_.size() < 64) value &= (1ull << source_.size()) - 1ull;
}
std::string Multi::format(const uint64_t& value) const {
    std::string r;
    for (size_t i = 0; i < shown_.size(); i++) if (value & (1ull << i)) r += (r.empty() ? "" : ", ") + shown_[i];
    return r.empty() ? ui_text("ui.none") : r;
}
std::string Multi::search_text() const { return joined(shown_); }

// A string value picked from a refreshed list: edited as an index into it.
FileCombo::FileCombo(Refresh refresh) : refresh_(std::move(refresh)) {
    if (refresh_) refresh_(names_, values_);
}
bool FileCombo::draw(Ctx& c, std::string& value) {
    if (refresh_ && rescan_.due(ctx().files_epoch)) refresh_(names_, values_);
    int cur = -1;
    for (size_t i = 0; i < values_.size(); i++) if (values_[i] == value) cur = (int)i;
    bool opened = false;
    bool changed = false;
    if (combo_core(item_row(*row()), &cur, nullptr, names_, c.row.w(), false, &opened) && cur >= 0 && cur < (int)values_.size()) {
        value = values_[(size_t)cur];
        changed = true;
    }
    if (opened) rescan_.epoch = -1;   // rescan when the list opens
    return changed;
}
std::string FileCombo::search_text() const { return joined(names_); }

} // namespace component
} // namespace ts
