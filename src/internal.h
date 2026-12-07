// Tessera internals. Not part of the public API.
#pragma once
#ifndef IMGUI_DEFINE_MATH_OPERATORS
#define IMGUI_DEFINE_MATH_OPERATORS
#endif
#include "tessera/tessera.h"
#include "imgui_internal.h"

#include <cmath>
#include <cstring>
#include <deque>
#include <filesystem>
#include <string>
#include <unordered_map>

// The pieces, in dependency order.
#include "internal/base.h"
#include "internal/settings.h"
#include "internal/items.h"
#include "internal/shell.h"
#include "internal/style.h"
#include "internal/overlays.h"
#include "internal/context.h"
#include "internal/api.h"
#include "internal/ui_control.h"
