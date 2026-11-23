// component::Input: a text field.
#include "internal.h"

namespace ts {
namespace component {

bool Input::draw(Ctx& c, std::string& value) { return input_core(item_row(*row()), &value, hint_.c_str(), c.row.w()); }

} // namespace component
} // namespace ts
