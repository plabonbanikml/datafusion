#pragma once

#include "expressions.hpp"
#include "table_store.hpp"
#include <vector>

namespace arrowfusion {

constexpr size_t MAX_LIKE_PATTERN_LEN = 256;

std::vector<Value> eval_expr_columnar(const ExprPtr& expr, const ColumnarTable& table);

} // namespace arrowfusion
