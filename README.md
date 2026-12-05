# C in C — Smart Compiler with Advanced Lexical and Syntax Analysis

A complete, modular **C Compiler written entirely in C11** with an interactive dark-mode IDE dashboard. All lexical analysis, bracket matching, recursive-descent parsing, symbol table generation, semantic checking, Three-Address Code (TAC) generation, and program execution are implemented in C.

---

## 1. Project Folder Structure

```text
c-in-c/
├── include/
│   ├── common.h       # Diagnostics (errors/warnings), dynamic array & string helpers
│   ├── lexer.h        # Token types, TokenSummary, lexer API
│   ├── symtab.h       # Scoped Symbol Table structures and API
│   ├── parser.h       # AST node definitions, bracket matcher, parser API
│   ├── semantic.h     # Semantic analyzer API
│   ├── ir.h           # Three-Address Code (TAC) structures and API
│   ├── vm.h           # Built-in C AST interpreter (Run Code) API
│   └── json_out.h     # JSON report serializer for the Web IDE
├── src/
│   ├── common.c       # Diagnostic list & memory helpers
│   ├── lexer.c        # Multi-line C lexer with line/col tracking
│   ├── symtab.c       # Scoped symbol table with duplicate detection
│   ├── parser.c       # Bracket matcher + recursive-descent parser & error recovery
│   ├── semantic.c     # Undeclared vars, duplicates, type & arg checks
│   ├── ir.c           # Three-Address Code (TAC) generator
│   ├── vm.c           # Built-in C interpreter with printf & recursion support
│   ├── json_out.c     # JSON serializer
│   └── main.c         # CLI entry point (--json, --run, --stdin)
├── web/
│   ├── index.html     # 8-panel IDE Dashboard
│   ├── styles.css     # Dark theme & color-coded syntax highlighting
│   └── app.js         # Live highlighting, bracket matching & C backend calls
├── tests/
│   ├── valid_arithmetic.c
│   ├── valid_loops_funcs.c
│   └── invalid_errors.c
├── Makefile
└── server.ps1         # Localhost HTTP bridge invoking cinc.exe
```

---

## 2. Module Explanations

1. **`common.c` (`common.h`)**: Manages dynamic `DiagList` arrays separating `DIAG_ERROR` and `DIAG_WARNING`, storing phase name, line, column, message, and fix hint.
2. **`lexer.c` (`lexer.h`)**: Scans multi-line C source character-by-character while preserving exact 1-based line and column positions. Identifies keywords, identifiers, operators, integer/float constants, string literals, char literals, special symbols, preprocessor directives, and `//` / `/* */` comments. Detects unterminated strings, unterminated comments, invalid characters, and malformed identifiers (`123abc`).
3. **`parser.c` (`parser.h`)**: Runs `check_brackets()` for `()`, `{}`, `[]` and builds an AST via recursive descent supporting variable declarations, arithmetic/relational/logical expressions, assignments, `if/else`, `for`, `while`, `do-while`, functions, `return`, and function calls. Recovers on `;` and `}` to report multiple errors without cascading.
4. **`symtab.c` (`symtab.h`)**: Tracks symbols with name, data type, scope (`global` or function name), line, byte size, and initial value. Flags duplicate declarations in the same scope.
5. **`semantic.c` (`semantic.h`)**: Walks the AST to populate the symbol table and check undeclared variable/function usage, duplicate declarations, type mismatches (e.g., assigning string to `int`, narrowing `float` to `int` warning), function argument counts/types, and invalid `void` returns.
6. **`ir.c` (`ir.h`)**: Lowers expressions and control-flow statements into Three-Address Code (`t1 = c * d`, `t2 = b + t1`, `a = t2`, labels, and conditional jumps).
7. **`vm.c` (`vm.h`)**: Executes valid ASTs directly (supporting `int`, `float`, `char`, `if/else`, `for`, `while`, `do-while`, recursion, and `printf`) with an infinite-loop step guard.
8. **`json_out.c` & `main.c`**: Outputs human-readable CLI reports or structured JSON for the Web IDE.

---

## 3. Compilation & Execution Instructions

### Compile the C Compiler (requires GCC / MinGW-w64 or Clang)
```powershell
gcc -Wall -Wextra -std=c11 -O2 -Iinclude src/common.c src/lexer.c src/symtab.c src/parser.c src/semantic.c src/ir.c src/vm.c src/json_out.c src/main.c -o cinc.exe
```

### Run from the Command Line
```powershell
.\cinc.exe tests\valid_arithmetic.c --run
.\cinc.exe tests\invalid_errors.c
```

### Launch the Web IDE on Localhost
```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File ".\server.ps1" -Port 8090
```
Then open **http://localhost:8090/** in your browser.

---

## 4. Expected Outputs (for `tests/valid_arithmetic.c`)

- **Token Summary**: 42 total tokens (6 keywords, 9 identifiers, 7 operators, 5 constants, 1 string literal, 14 special symbols, 1 preprocessor directive)
- **Syntax & Semantic Analysis**: `PASSED` / `PASSED`, 0 errors, 0 warnings, all brackets matched
- **Symbol Table**: `main` (`int`, `global`), `b` (`int`, `main`, 4B, `4`), `c` (`int`, `main`, 4B, `5`), `d` (`int`, `main`, 4B, `6`), `a` (`int`, `main`, 4B, `0`)
- **Intermediate Code (TAC)**:
  ```text
  func main:
  b = 4
  c = 5
  d = 6
  a = 0
  t1 = c * d
  t2 = b + t1
  a = t2
  param "Result a = %d\n"
  param a
  t3 = call printf, 2
  return 0
  endfunc main
  ```
- **Run Code Output**: `a = 34` (Exit Code: `0`)
