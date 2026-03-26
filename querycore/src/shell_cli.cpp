#include "querycore/engine_session.hpp"

#include <iostream>
#include <string>

int main(int argc, char* argv[]) {
    std::optional<std::filesystem::path> base_dir;
    std::string query;
    std::vector<std::pair<std::string, std::string>> tables;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if ((arg == "-t" || arg == "--table") && i + 1 < argc) {
            std::string spec = argv[++i];
            auto eq_pos = spec.find('=');
            if (eq_pos == std::string::npos) {
                std::cerr << "Expected NAME=PATH for --table, got: " << spec << "\n";
                return 1;
            }
            tables.emplace_back(spec.substr(0, eq_pos), spec.substr(eq_pos + 1));
        } else if ((arg == "-q" || arg == "--query") && i + 1 < argc) {
            query = argv[++i];
        } else if (arg == "--base-dir" && i + 1 < argc) {
            base_dir = argv[++i];
        }
    }

    try {
        arrowfusion::SessionContext ctx(base_dir);
        for (const auto& t : tables) {
            ctx.register_csv(t.first, t.second);
        }

        if (!query.empty()) {
            ctx.sql(query).show();
            return 0;
        }

        std::cout << "QueryCore C++ SQL Shell (type 'exit' to quit)\n";
        std::string line;
        while (true) {
            std::cout << "sql> ";
            if (!std::getline(std::cin, line)) break;
            if (line == "exit" || line == "quit") break;
            if (line.empty()) continue;
            try {
                ctx.sql(line).show();
            } catch (const std::exception& e) {
                std::cerr << "Error: " << e.what() << "\n";
            }
        }
    } catch (const std::exception& e) {
        std::cerr << "Fatal Error: " << e.what() << "\n";
        return 1;
    }
    return 0;
}
