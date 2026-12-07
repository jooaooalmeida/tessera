// Tessera internals: the layout tree's state behind shell::Tab, Subtab and Group. Not part of the public API.
#pragma once

namespace ts {
namespace detail {

struct GroupState final : shell::Group {
    GroupState(SubtabState* parent, std::string name, int column, bool actions = true);
    SubtabState* parent_;
    std::string name_, label_, slug_;
    int column_;
    bool actions_ = true;                      // Subtab::group's actions: the reset / copy / paste menu
    bool hidden_ = false;                      // drawn elsewhere (an overlay's right-click menu)
    std::string path_prefix_;                  // settings path instead of the page's ("scripts.<script>")
    bool redeclare_ = false;                   // a row added again by id replaces it (scripts::group)
    float height_ = 0.f;
    Setting* header_ = nullptr;
    std::vector<std::unique_ptr<Row>> items_;
    Row* new_row(std::string_view id, std::string_view label);
    std::string path(std::string_view id) const;
    std::string key() const;   // translation key of the group itself
};

struct SubtabState final : shell::Subtab {
    SubtabState(TabState* parent, std::string name, std::string slug) : parent_(parent), name_(name), label_(std::move(name)), slug_(std::move(slug)) {}
    TabState* parent_;
    std::string name_, label_, slug_;
    std::vector<std::unique_ptr<GroupState>> groups_;
    GroupState& group(std::string_view name, int column = -1, bool actions = true);   // shell::Subtab::group, typed
};

struct TabState final : shell::Tab {
    TabState(std::string name, std::string slug, std::string icon) : name_(name), label_(std::move(name)), slug_(std::move(slug)), icon_(std::move(icon)) {}
    std::string name_, label_, slug_, icon_, badge_, badge_src_;
    std::vector<std::unique_ptr<SubtabState>> subs_;
    int active_ = 0;
    bool builtin_ = false;
    bool bottom_ = false;                      // Tab::bottom
    std::function<bool()> indicator_;          // Tab::indicator
    std::string indicator_tip_src_, indicator_tip_;   // its tooltip, as written and translated
    SubtabState& subtab(std::string_view name);                  // shell::Tab::subtab, typed
    GroupState& group(std::string_view name, int column = -1, bool actions = true);   // shell::Tab::group, typed
};

// The state behind a public handle (every Group, Subtab and Tab is one of these).
inline GroupState* state(shell::Group* g) { return static_cast<GroupState*>(g); }
inline const GroupState* state(const shell::Group* g) { return static_cast<const GroupState*>(g); }
inline SubtabState* state(shell::Subtab* s) { return static_cast<SubtabState*>(s); }
inline const SubtabState* state(const shell::Subtab* s) { return static_cast<const SubtabState*>(s); }
inline TabState* state(shell::Tab* t) { return static_cast<TabState*>(t); }
inline const TabState* state(const shell::Tab* t) { return static_cast<const TabState*>(t); }
inline GroupState& SubtabState::group(std::string_view name, int column, bool actions) { return *state(&shell::Subtab::group(name, column, actions)); }
inline SubtabState& TabState::subtab(std::string_view name) { return *state(&shell::Tab::subtab(name)); }
inline GroupState& TabState::group(std::string_view name, int column, bool actions) { return *state(&shell::Tab::group(name, column, actions)); }
// shell::tab(), typed
inline TabState& tab_state(std::string_view name, const char* icon = nullptr) { return *state(&shell::tab(name, icon)); }

} // namespace detail
} // namespace ts
