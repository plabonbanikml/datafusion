#pragma once

#include <cstdint>
#include <string>
#include <variant>

namespace arrowfusion {

using Value = std::variant<std::monostate, int64_t, double, bool, std::string>;

std::string value_to_string(const Value& v);
bool value_is_null(const Value& v);
bool value_to_bool(const Value& v);
double value_to_double(const Value& v);
int value_compare(const Value& a, const Value& b);

} // namespace arrowfusion
