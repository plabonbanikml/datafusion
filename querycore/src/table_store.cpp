#include "querycore/table_store.hpp"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>

namespace arrowfusion {

ColumnarTable::ColumnarTable(std::vector<std::string> col_names,
                             std::unordered_map<std::string, std::vector<Value>> columns)
    : col_names_(std::move(col_names)), columns_(std::move(columns)) {
    if (!col_names_.empty()) {
        num_rows_ = columns_.at(col_names_[0]).size();
        for (const auto& name : col_names_) {
            if (columns_.at(name).size() != num_rows_) {
                throw std::invalid_argument("Column length mismatch for column: " + name);
            }
        }
    }
}

bool ColumnarTable::has_column(const std::string& name) const {
    return columns_.find(name) != columns_.end();
}

const std::vector<Value>& ColumnarTable::column(const std::string& name) const {
    auto it = columns_.find(name);
    if (it == columns_.end()) {
        throw std::out_of_range("Column not found: " + name);
    }
    return it->second;
}

ColumnarTable ColumnarTable::select(const std::vector<std::string>& cols) const {
    std::unordered_map<std::string, std::vector<Value>> out;
    for (const auto& c : cols) {
        out[c] = column(c);
    }
    return ColumnarTable(cols, std::move(out));
}

ColumnarTable ColumnarTable::filter_mask(const std::vector<bool>& mask) const {
    if (mask.size() != num_rows_) {
        throw std::invalid_argument("Mask size does not match row count");
    }
    std::vector<size_t> indices;
    indices.reserve(num_rows_);
    for (size_t i = 0; i < num_rows_; ++i) {
        if (mask[i]) indices.push_back(i);
    }
    return take(indices);
}

ColumnarTable ColumnarTable::take(const std::vector<size_t>& indices) const {
    std::unordered_map<std::string, std::vector<Value>> out;
    for (const auto& name : col_names_) {
        const auto& src = columns_.at(name);
        std::vector<Value> dst;
        dst.reserve(indices.size());
        for (size_t idx : indices) {
            dst.push_back(src[idx]);
        }
        out[name] = std::move(dst);
    }
    return ColumnarTable(col_names_, std::move(out));
}

ColumnarTable ColumnarTable::slice(size_t offset, size_t length) const {
    if (offset >= num_rows_) {
        std::unordered_map<std::string, std::vector<Value>> empty;
        for (const auto& name : col_names_) empty[name] = {};
        return ColumnarTable(col_names_, std::move(empty));
    }
    size_t end = std::min(num_rows_, offset + length);
    std::unordered_map<std::string, std::vector<Value>> out;
    for (const auto& name : col_names_) {
        const auto& src = columns_.at(name);
        out[name] = std::vector<Value>(src.begin() + static_cast<std::ptrdiff_t>(offset),
                                       src.begin() + static_cast<std::ptrdiff_t>(end));
    }
    return ColumnarTable(col_names_, std::move(out));
}

void ColumnarTable::print_table(size_t max_rows) const {
    if (col_names_.empty()) {
        std::cout << "(empty schema)\n";
        return;
    }
    size_t rows_to_show = std::min(num_rows_, max_rows);
    std::vector<size_t> widths(col_names_.size(), 0);
    for (size_t c = 0; c < col_names_.size(); ++c) {
        widths[c] = col_names_[c].size();
        const auto& col_vec = columns_.at(col_names_[c]);
        for (size_t r = 0; r < rows_to_show; ++r) {
            widths[c] = std::max(widths[c], value_to_string(col_vec[r]).size());
        }
    }

    auto print_sep = [&]() {
        std::cout << "+";
        for (size_t w : widths) {
            std::cout << std::string(w + 2, '-') << "+";
        }
        std::cout << "\n";
    };

    print_sep();
    std::cout << "|";
    for (size_t c = 0; c < col_names_.size(); ++c) {
        std::cout << " " << std::left << std::setw(static_cast<int>(widths[c])) << col_names_[c] << " |";
    }
    std::cout << "\n";
    print_sep();

    for (size_t r = 0; r < rows_to_show; ++r) {
        std::cout << "|";
        for (size_t c = 0; c < col_names_.size(); ++c) {
            std::cout << " " << std::left << std::setw(static_cast<int>(widths[c]))
                      << value_to_string(columns_.at(col_names_[c])[r]) << " |";
        }
        std::cout << "\n";
    }
    print_sep();
}

namespace {

std::vector<std::string> parse_csv_line(const std::string& line) {
    std::vector<std::string> fields;
    std::string cur;
    bool in_quotes = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char ch = line[i];
        if (ch == '"') {
            if (in_quotes && i + 1 < line.size() && line[i + 1] == '"') {
                cur.push_back('"');
                ++i;
            } else {
                in_quotes = !in_quotes;
            }
        } else if (ch == ',' && !in_quotes) {
            fields.push_back(cur);
            cur.clear();
        } else if (ch != '\r') {
            cur.push_back(ch);
        }
    }
    fields.push_back(cur);
    return fields;
}

Value infer_scalar(const std::string& s) {
    if (s.empty()) return std::monostate{};
    std::string lower;
    lower.reserve(s.size());
    for (char c : s) lower.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
    if (lower == "null") return std::monostate{};
    if (lower == "true") return true;
    if (lower == "false") return false;

    try {
        size_t idx = 0;
        long long iv = std::stoll(s, &idx);
        if (idx == s.size()) return static_cast<int64_t>(iv);
    } catch (...) {}

    try {
        size_t idx = 0;
        double dv = std::stod(s, &idx);
        if (idx == s.size()) return dv;
    } catch (...) {}

    return s;
}

} // namespace

ColumnarTable ColumnarTable::from_csv(const std::filesystem::path& path) {
    std::ifstream ifs(path);
    if (!ifs.is_open()) {
        throw std::runtime_error("Failed to open CSV file: " + path.string());
    }
    std::string header_line;
    if (!std::getline(ifs, header_line)) {
        return ColumnarTable();
    }
    auto headers = parse_csv_line(header_line);
    std::unordered_map<std::string, std::vector<Value>> data;
    for (const auto& h : headers) {
        data[h] = {};
    }

    std::string line;
    while (std::getline(ifs, line)) {
        if (line.empty() || line == "\r") continue;
        auto fields = parse_csv_line(line);
        for (size_t i = 0; i < headers.size(); ++i) {
            std::string raw = i < fields.size() ? fields[i] : "";
            data[headers[i]].push_back(infer_scalar(raw));
        }
    }
    return ColumnarTable(std::move(headers), std::move(data));
}

} // namespace arrowfusion
