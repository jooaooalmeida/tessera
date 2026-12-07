// Tessera context: the one instance of all runtime state.
#include "internal.h"

#include <algorithm>
#include <cctype>
#include <cfloat>
#include <cstdio>
#include <cstdlib>

namespace ts {

float detail::g_dp = 1.f;
float detail::g_round = 1.f;
float detail::g_dense = 1.f;
Context* g_ctx = nullptr;
Context& ctx() { IM_ASSERT(g_ctx && "call ts::init() first"); return *g_ctx; }
bool has_ctx() { return g_ctx != nullptr; }

} // namespace ts
