# mylang — A Tree-Walk Interpreter in C++ with Built-in Parallel AI

Built from scratch in **C++17** (no parser generators or interpreter libraries) for **ACM Student Chapter IIT Roorkee Winter Open Projects 2026–27**.

## Demo Video
> will be uploaded shortly...

## Features
- **Core Language:** `let` declarations with block scoping & shadowing, dynamic types (`number`, `string`, `bool`, `nothing`, `array`), arithmetic/comparison/short-circuit logical operators with proper precedence, `when` / `otherwise when` / `otherwise`, `repeat` (while) and `for` loops, `break`, `continue`, comments (`#`).
- **Functions & Data:** First-class `func` definitions with `give` (return), recursion, lexical closures, `array` declarations (`array a[n]` or `array a = [...]`), indexing (`a[i]`).
- **Standard Library:** `len`, `push`, `pop`, `input`, `type`, `to_num`, `to_str`, `abs`, `floor`, `ceil`, `sqrt`.
- **AI Primitives:**
  - `ask(prompt)` — queries **NVIDIA Nemotron** (`nvidia/nemotron-3.5-super-vl-120b-a12b`) with a 3-tier fallback chain: **local cache (`.ask_cache.txt`) → NVIDIA API → offline mock fallback** (so programs run even without an API key).
  - `ask_all([p1, p2, ...])` — runs multiple prompts **concurrently** using `std::async` / `std::future` and returns answers in order.
- **Tooling:** Both file execution (`./mylang file.my`) and a multi-line interactive REPL, plus error messages with line and column numbers.

## Architecture
- `src/lexer.h` — Tokenizer with customizable keyword table and line/column tracking.
- `src/parser.h` — Recursive-descent parser, AST node definitions, lexical `Scope` environment, and tree-walk evaluator.
- `src/ai.h` — Thread-safe file-backed cache, minimal JSON escaper/extractor, NVIDIA Nemotron REST client, and parallel `ask_all()` runner.
- `src/main.cpp` — Entry point for file mode and multi-line REPL.

## Build & Run

```powershell
g++ -O2 -std=c++17 -pthread src/main.cpp -o mylang
