#pragma once
namespace ts { namespace shell { struct Options; } }
void demo_options(ts::shell::Options& o);   // before shell::init: the demo's callbacks
void demo_build();
void demo_frame();
#include <string>
// Path of an example asset ("lang"), found beside the executable first.
std::string demo_asset(const char* rel);
