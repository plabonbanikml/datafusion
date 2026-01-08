#pragma once

#include "query_plan.hpp"
#include <string>

namespace arrowfusion {

constexpr int MAX_RECURSION_DEPTH = 64;

LogicalPlanPtr parse_sql(const std::string& sql);

} // namespace arrowfusion
