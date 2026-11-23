// Tessera internals: the layout tree's state behind shell::Tab, Subtab and Group. Not part of the public API.
#pragma once

namespace ts {
namespace detail {

struct GroupState final : shell::Group {
    GroupState(SubtabState* parent, std::string name, int column);
    SubtabState* parent_;
    std::string name_, label_, slug_;
    int column_;
    float height_ = 0.f;
    Setting* header_ = nullptr;
    std::vector<std::unique_ptr<Row>> items_;
    Row* new_row(int type, std::string_view id, std::string_view label);
    std::string path(std::string_view id) const;
    std::string key() const;   // translation key of the group itself
};

struct SubtabState final : shell::Subtab {
    SubtabState(TabState* parent, std::string name, std::string slug) : parent_(parent), name_(name), label_(std::move(name)), slug_(std::move(slug)) {}
    TabState* parent_;
    std::string name_, label_, slug_;
    std::vector<std::unique_ptr<GroupState>> groups_;
    GroupState& group(std::string_view name, int column = -1);   // shell::Subtab::group, typed
};

struct TabState final : shell::Tab {
    TabState(std::string name, std::string slug, std::string icon) : name_(name), label_(std::move(name)), slug_(std::move(slug)), icon_(std::move(icon)) {}
    std::string name_, label_, slug_, icon_, badge_, badge_src_;
    std::vector<std::unique_ptr<SubtabState>> subs_;
    int active_ = 0;
    bool builtin_ = false;
    SubtabState& subtab(std::string_view name);                  // shell::Tab::subtab, typed
    GroupState& group(std::string_view name, int column = -1);   // shell::Tab::group, typed
};

// The state behind a public handle (every Group, Subtab and Tab is one of these).
inline GroupState* state(shell::Group* g) { return static_cast<GroupState*>(g); }
inline const GroupState* state(const shell::Group* g) { return static_cast<const GroupState*>(g); }
inline SubtabState* state(shell::Subtab* s) { return static_cast<SubtabState*>(s); }
inline const SubtabState* state(const shell::Subtab* s) { return static_cast<const SubtabState*>(s); }
inline TabState* state(shell::Tab* t) { return static_cast<TabState*>(t); }
inline const TabState* state(const shell::Tab* t) { return static_cast<const TabState*>(t); }
inline GroupState& SubtabState::group(std::string_view name, int column) { return *state(&shell::Subtab::group(name, column)); }
inline SubtabState& TabState::subtab(std::string_view name) { return *state(&shell::Tab::subtab(name)); }
inline GroupState& TabState::group(std::string_view name, int column) { return *state(&shell::Tab::group(name, column)); }
// shell::tab(), typed
inline TabState& tab_state(std::string_view name, const char* icon = nullptr) { return *state(&shell::tab(name, icon)); }

} // namespace detail
} // namespace ts
