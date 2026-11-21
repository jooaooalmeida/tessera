#pragma once
void demo_build(const char* layout_path);
void demo_frame();
#include <string>
// Path of an example asset ("lang", "layout.json"), found beside the executable first.
std::string demo_asset(const char* rel);
