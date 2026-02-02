#pragma once

#include "query_plan.hpp"
#include <optional>
#include <set>
#include <string>

namespace arrowfusion {

LogicalPlanPtr apply_constant_folding(const LogicalPlanPtr& plan);
LogicalPlanPtr apply_projection_pushdown(
    const LogicalPlanPtr& plan,
    const std::optional<std::set<std::string>>& required = std::nullopt);

class Optimizer {
public:
    LogicalPlanPtr optimize(const LogicalPlanPtr& plan) const;
};

} // namespace arrowfusion
