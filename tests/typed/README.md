# Typed selection parser

## Try it in the application

Open [examples](../../examples) as the project folder and press **Compile**. In [Calculus.mdoc](../../examples/Calculus.mdoc), select a whole expression and right-click. Click a formula name or the arrows to switch forms. Undo restores the previous expression.

| Selection | Try this |
|---|---|
| `sin(0+x)*(1*cos(a))` | Choose **Simplify** to get `sin(x)*cos(a)`. |
| $\frac{d}{dx}(x\exp(x))$ | Apply **Product rule** and differentiate the two remaining terms individually. |
| $\frac{d}{dx}(x\cdot x)$ | Compare **Product rule** with **Derivative of x squared**. The TRS recognizes the repeated factor as a square. |
| ∫₀¹ x·x dx | Choose **Unit interval moment** to get ⅓, or **Integral of x squared** to keep the endpoints visible. |
| ∫ₐᵇ cos(x)·sin(x) dx | Choose **Sine times cosine**. Switch between the sine-squared and cosine-squared evaluations. |
| `sin(x)*sin(x)` | Apply **Sine power reduction**. |
| `1` | Under **Pythagorean identity**, enter `x` for `u` and press Enter to expand to sin²(x) + cos²(x). |

Working documents need no imports. Each time you open the menu, the editor reads declarations such as `x : Real` anywhere in the current document. To inspect the fully typed term, choose **Annotate expression with types** → **lib/Functions.mdoc**. This choice affects only that annotation.

## Simplify

Select an expression and right-click **Simplify**. When several different functions and TRS pairs are imported by formula files, choose the pair to use. Formula files sharing a pair give one choice. Empty rule sets are omitted.

The action applies the selected TRS throughout the expression. Formula equalities remain separate menu actions. The engine explores equivalent terms up to its saturation limits, then chooses the smallest expression in the resulting graph from the leaves up. Each node costs one plus the costs of its children, counting repeated occurrences separately.

For example, `sin(x)*sin(x)` has five nodes and its squared form has four. Both `x*x` and x² have three nodes. Ties leave the selection untouched. The editor checks the result by parsing it again before replacing the selection in one undo step.

## Project files

**Compile** scans the project's `.mdoc` files. Recompile after changing project definitions. A failed compile keeps the previous successful snapshot until you change project folders.

* [Functions](../../examples/lib/Functions.mdoc) defines arithmetic, structured fractions and powers, sine, cosine, the exponential, differentiation with respect to x and definite integration.
* [Matching](../../examples/lib/Matching.mdoc) contains the TRS. It exchanges summands or factors, removes neutral elements and recognizes squares. A file containing just `$Trs` enables direct matching.
* [Derivatives](../../examples/Derivatives.mdoc), [Integrals](../../examples/Integrals.mdoc) and [Trigonometry](../../examples/Trigonometry.mdoc) each import the functions and TRS by project-relative path. Only formula files have imports.

The calculus examples assume differentiable or integrable functions as appropriate. The quotient rule requires a nonzero denominator. The matcher checks the types and structure, leaving these mathematical conditions to the user. Integral patterns in this project use `dx`, so use x as the bound variable.

```text
$Formulas
$ImportFunctions lib/Functions.mdoc
$ImportTrs lib/Matching.mdoc

$$Sine chain rule
\fr\{d\,dx\}(sin(\tp\{Real\,\vr\uni\{u\}\})) = cos(\tp\{Real\,\vr\uni\{u\}\})*\fr\{d\,dx\}(\tp\{Real\,\vr\uni\{u\}\})
```

Only working documents use standalone declarations like `u : Real`. In formulas and rules, annotate every occurrence. `\tp\{Real\,\vr\uni\{u\}\}` matches a real term. `\tp\{Real\,2\}` matches the real literal `2`. Repeated variables must match the same typed value modulo the rules. When a replacement introduces a literal that the document does not declare, the editor keeps its type annotation.

The editor tries each form in order. When a matching form leaves a variable undetermined, its menu entry includes a field for that variable. Enter a declared name or an expression such as `a+b`. The editor checks the type and uses the same value at every occurrence. Only the inputs needed for the requested form are required. Invalid input leaves the selection unchanged.

TRS exploration starts at the selection and includes its subterms. It is bounded to keep the menu responsive, so expansive rule sets may miss matches.

## Run the tests

Build the standalone target and run it in a configured build directory.

```sh
cmake --build <build-dir> --target TrsTest TypedParserTest TypeAnnotationTest
ctest --test-dir <build-dir> -R "^(Trs|TypedParser|TypeAnnotation)$" --output-on-failure
```

[TypeAnnotationTest.cpp](../TypeAnnotationTest.cpp) runs the application menu offscreen against a temporary copy of the examples.

[TypedParserTest.cpp](../TypedParserTest.cpp) loads the UTF-8 fixtures. Both declarations and selections go through `TextBuffer` and `MeParser`. The test runner splits each case at ` → ` and compares the resulting tree and return type with the text on the right. `reject` means the selection cannot reduce to a single typed term.

## Declarations

The standalone parser fixture [declarations.mdoc](declarations.mdoc) combines working-document atoms and function definitions for testing. In the application, put atom declarations such as `A : Mat 3 3` in your working document and function definitions in `$Functions`. A function declaration has the form `pattern : result name [precedence] [left|right]`. Typed single-term variables are holes. Arguments follow their first occurrence in the pattern. Repeated holes must match the same term. Type variables are local to one match and may capture an entire type such as `Vec 3`.

Smaller precedence numbers run first. The default is 0. Ties use declaration order, so put scalar multiplication before dot product for the matrix example. One replacement restarts the search at the first rule. A bare hole cannot be a rule because that would allow unlimited replacements.

## Parser selection

Each notation parser validates the definition before it is compiled. Unsupported shapes throw `std::invalid_argument`. Call `TypedParser::parsers()` to inspect the ordered list of function names, parser kinds and priorities. [notation.mdoc](notation.mdoc) and [notation-cases.mdoc](notation-cases.mdoc) exercise all seven kinds.

| Declaration shape | Parser kind |
|---|---|
| Linear `a/b`, `a+b`, or juxtaposed arguments | InfixLeftAssoc by default |
| Linear `a^b` declared with `right` | InfixRightAssoc |
| `sin(a)`, `f(a,b)`, `(a,b)`, or a fixed fraction followed by `(a)` | Function |
| `~a` | Prefix |
| `a!` or a base followed by a superscript field | Postfix |
| One editor element with its arguments in child fields, such as a stacked fraction | Structured |
| An opening pattern, a scoped body and a closing pattern | Context |

Only infix declarations accept `left` or `right`. A right-associative infix parser tries the rightmost match first. Each structured field reduces before its parent. For example, in a superscript containing `b+c`, the addition reduces before the exponent is attached to its base.

[priority-cases.mdoc](priority-cases.mdoc) demonstrates the consequence of committing to a match. In `xxyz`, reducing `xy` exposes the high-priority `stuck` rule. The remaining `S Z` cannot combine. The parser never revisits that choice.

## Matching

Each declaration gets its own `PatternMatcher` so two functions can use the same parameter names independently. The parser compiles both the input pattern and its replacement once. Internally a typed hole is a `tp` node whose first child is a type tree and whose second child captures the value. For example, matching `Vec n` twice makes the matcher check both occurrences of `n`. Type captures and value captures have separate names.

The reducer passes a window of terms to `match()`. On success, `instantiate()` builds the typed application with its captured arguments and result type. The parser clears borrowed captures before replacing any input. The public result is a `TypedTerm`.

## Scope and limits

When the same typed parameter appears in both boundaries, as in `open[x] F end[x]`, the parser infers `[x]F` without an arrow. When only the closer names the atom, as in a definite integral ending in `dx`, a second declaration line such as `→ integral(b, a, [x]F)` identifies the binder and body.

The context pass pairs boundaries with a stack. The first matching opener wins in parser order. Matching each pair on one `PatternMatcher` shares the opener's captures with the closer. Thus `open[t] t end[u]` fails. Limits use the outer scope. The body sees the local one-letter atom. After the parts reduce, the grouped context competes in the same priority loop as other functions.

This parser expects well-formed editor markup and declared or explicitly annotated atoms. It checks structural type equality, including repeated dimensions. It does not solve dimension equations or infer undeclared atom types.

The matcher distinguishes bound occurrences from free atoms. Before offering a formula, it parses each replacement again and checks that the typed term and binding status survived. Binder names must match literally. Full nominal rewriting and automatic renaming are unsupported.
