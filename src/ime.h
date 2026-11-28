#pragma once

#include <string>

#ifdef __VITA__
// Blocking system on-screen keyboard (IME dialog). Returns true on OK.
bool vitaShowTextInput(const std::string& title, const std::string& initial,
                       std::string& out);
#endif
