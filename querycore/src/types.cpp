#include "querycore/types.hpp"

#include <sstream>
#include <stdexcept>

namespace arrowfusion {

std::string value_to_string(const Value& v) {
    if (std::holds_alternative<std::monostate>(v)) return "NULL";
    if (std::holds_alternative<int64_t>(v)) return std::to_string(std::get<int64_t>(v));
    if (std::holds_alternative<double>(v)) {
        std::ostringstream oss;
        oss << std::get<double>(v);
        return oss.str();
    }
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v) ? "true" : "false";
    return std::get<std::string>(v);
}

bool value_is_null(const Value& v) {
    return std::holds_alternative<std::monostate>(v);
}

bool value_to_bool(const Value& v) {
    if (std::holds_alternative<std::monostate>(v)) return false;
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v);
    if (std::holds_alternative<int64_t>(v)) return std::get<int64_t>(v) != 0;
    if (std::holds_alternative<double>(v)) return std::get<double>(v) != 0.0;
    return !std::get<std::string>(v).empty();
}

double value_to_double(const Value& v) {
    if (std::holds_alternative<int64_t>(v)) return static_cast<double>(std::get<int64_t>(v));
    if (std::holds_alternative<double>(v)) return std::get<double>(v);
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v) ? 1.0 : 0.0;
    throw std::runtime_error("Cannot convert non-numeric value to double: " + value_to_string(v));
}

int value_compare(const Value& a, const Value& b) {
    bool a_null = value_is_null(a);
    bool b_null = value_is_null(b);
    if (a_null && b_null) return 0;
    if (a_null) return -1;
    if (b_null) return 1;

    bool a_num = std::holds_alternative<int64_t>(a) || std::holds_alternative<double>(a);
    bool b_num = std::holds_alternative<int64_t>(b) || std::holds_alternative<double>(b);
    if (a_num && b_num) {
        double da = value_to_double(a);
        double db = value_to_double(b);
        if (da < db) return -1;
        if (da > db) return 1;
        return 0;
    }

    if (std::holds_alternative<std::string>(a) && std::holds_alternative<std::string>(b)) {
        const auto& sa = std::get<std::string>(a);
        const auto& sb = std::get<std::string>(b);
        if (sa < sb) return -1;
        if (sa > sb) return 1;
        return 0;
    }

    if (std::holds_alternative<bool>(a) && std::holds_alternative<bool>(b)) {
        bool ba = std::get<bool>(a);
        bool bb = std::get<bool>(b);
        if (ba == bb) return 0;
        return ba ? 1 : -1;
    }

    std::string sa = value_to_string(a);
    std::string sb = value_to_string(b);
    if (sa < sb) return -1;
    if (sa > sb) return 1;
    return 0;
}

} // namespace arrowfusion
