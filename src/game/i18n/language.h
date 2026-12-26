#pragma once

#include <initializer_list>
#include <string>
#include <string_view>

namespace i18n {
// The application renders one language at a time. German messages are the fallback.
std::string_view supported(std::string_view code);
std::string_view cycle(std::string_view code,int direction);
const char* nativeName(std::string_view code);
void select(std::string_view code);
const char* tr(const char* message);
// Translate before inserting values so each language can choose their order.
std::string format(const char* message,std::initializer_list<std::string_view> values);
}
