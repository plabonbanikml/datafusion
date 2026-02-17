# QueryCore C++

A lightweight, zero-dependency **C++17** columnar SQL & DataFrame Query Engine, organized into modular sub-components across lexing, AST parsing, plan rewriting, and physical execution.

## Project Layout

* **Types & Columnar Storage:** `types.hpp/.cpp`, `table_store.hpp/.cpp`
* **Path Guard & Schema Registry:** `path_guard.hpp/.cpp`, `schema_registry.hpp/.cpp`
* **SQL Lexer & AST Parser:** `lexer.hpp/.cpp`, `ast_parser.hpp/.cpp`
* **Logical Expressions & Query Plan:** `expressions.hpp`, `query_plan.hpp`
* **Plan Rewriter (Optimizer):** `plan_rewriter.hpp`, `const_folder.cpp`, `column_pruner.cpp`
* **Physical Execution:** `exec_node.hpp`, `expr_eval.hpp/.cpp`, `exec_operators.cpp`, `exec_joins_aggr.cpp`
* **DataFrame, Session & CLI:** `dataset.hpp/.cpp`, `engine_session.hpp/.cpp`, `shell_cli.cpp`

## Build & Run

```bash
make test
make demo
make all
./querycore_cli -t orders=examples/datasets/orders.csv -q "SELECT region, SUM(amount) AS total FROM orders GROUP BY region ORDER BY total DESC"
```
