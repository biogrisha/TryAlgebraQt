# Typed selection parser

Build the standalone target and run it in a configured build directory.

```sh
cmake --build <build-dir> --target TypedParserTest
ctest --test-dir <build-dir> -R "^TypedParser$" --output-on-failure
```

[TypedParserTest.cpp](../TypedParserTest.cpp) loads the UTF-8 fixtures. Both declarations and selections go through `TextBuffer` and `MeParser`. The test runner splits each case at ` → ` and compares the resulting tree and return type with the text on the right. `reject` means the selection cannot reduce to a single typed term.

## Declarations

See [declarations.mdoc](declarations.mdoc) for the editor syntax. Give each atom a ground type, such as `A : Mat 3 3`. A function declaration has the form `pattern : result name [precedence] [left|right]`. Typed single-term variables are holes. Arguments follow their first occurrence in the pattern. Repeated holes must match the same term. Type variables are local to one match and may capture an entire type such as `Vec 3`.

Smaller precedence numbers run first. The default is 0. Ties use declaration order, so put scalar multiplication before dot product for the matrix example. Each rule scans left to right unless marked `right`. One replacement restarts the search at the first rule. A bare hole cannot be a rule because that would allow unlimited replacements.

[priority-cases.mdoc](priority-cases.mdoc) demonstrates the consequence of committing to a match. In `xxyz`, reducing `xy` exposes the high-priority `stuck` rule. The remaining `S Z` cannot combine. The parser never revisits that choice.

## Matching

Each declaration gets its own `PatternMatcher` so two functions can use the same parameter names independently. The parser compiles both the input pattern and its replacement once. Internally a typed hole is a `tp` node whose first child is a type tree and whose second child captures the value. For example, matching `Vec n` twice makes the matcher check both occurrences of `n`. Type captures and value captures have separate names.

The reducer passes a window of terms to `match()`. On success, `instantiate()` builds the typed application with its captured arguments and result type. The parser clears borrowed captures before replacing any input. The public result is a `TypedTerm`.

## Scope and limits

Structured fields such as superscripts and fraction arguments reduce independently. A binder declaration has a structured header, body, separator and one-letter atom. The following line, such as `→ integral(b, a, [x]F)`, groups its last two captures into an abstraction. Limits use the outer scope. Only the body sees the local atom.

This parser expects well-formed editor markup and declared or explicitly annotated atoms. It checks structural type equality, including repeated dimensions. It does not solve dimension equations, infer undeclared atom types, or implement nominal rewriting.
