#pragma once
#include <string>

namespace kip {
std::u16string toUtf16(const std::string& utf8);
std::string toUtf8(const std::u16string& utf16);
bool isWhitespace(char16_t c);
std::string toUpper(const std::string& utf8);   // Latin, Greek and Cyrillic
}
