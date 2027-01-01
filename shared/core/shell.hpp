// The program that the platforms start: the game and, around it, the menu of Open PlayLink.
#pragma once
#include "program.hpp"

namespace playlink {

std::unique_ptr<Program> createShell(const Machine& m);     // loads the sounds too, since they may depend on the language

std::string nearestLanguage(const std::vector<std::string>& all, const std::string& device);
std::string languageName(const std::string& code);

} // namespace playlink
