#pragma once

#include "types.hpp"
#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

namespace arrowfusion {

class ColumnarTable {
public:
    ColumnarTable() = default;
    ColumnarTable(std::vector<std::string> col_names,
                  std::unordered_map<std::string, std::vector<Value>> columns);

    const std::vector<std::string>& column_names() const { return col_names_; }
    size_t num_rows() const { return num_rows_; }
    bool has_column(const std::string& name) const;
    const std::vector<Value>& column(const std::string& name) const;

    ColumnarTable select(const std::vector<std::string>& cols) const;
    ColumnarTable filter_mask(const std::vector<bool>& mask) const;
    ColumnarTable take(const std::vector<size_t>& indices) const;
    ColumnarTable slice(size_t offset, size_t length) const;
    void print_table(size_t max_rows = 20) const;

    static ColumnarTable from_csv(const std::filesystem::path& path);

private:
    std::vector<std::string> col_names_;
    std::unordered_map<std::string, std::vector<Value>> columns_;
    size_t num_rows_ = 0;
};

} // namespace arrowfusion
