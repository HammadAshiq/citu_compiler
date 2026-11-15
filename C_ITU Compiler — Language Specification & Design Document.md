# C\_ITU Compiler — Language Specification & Design Document

Nov 15, 2026 · Rana Hammad Ahmad · BSCS23192

## 1. Overview

C\_ITU is a small, statically typed, C-like language with Roman Urdu keywords. Its compiler, `citu`, is written in C++ and produces 32-bit x86 executables for Linux through NASM and the C library (`printf`/`scanf`).

**Two language rules shape everything else:**

- Every scope starts with its declarations and initializations (zero, one or many). Statements come after them.
- Every body is a block `shuru … khatam`, even a single statement. There are no brace-less bodies.

**Pipeline.** Each stage is a separate sub-command. It reads the previous stage's file from `outputs/` and writes its own file there, so every stage can be run, inspected and tested on its own.

| # | Stage | Command | Reads | Writes |
| --- | --- | --- | --- | --- |
| 1 | Lexer | `citu lex prog.citu` | `prog.citu` | `prog.tok` |
| 2 | Parser | `citu parse` | `prog.tok` | `prog.ast` |
| 3 | Semantic analysis | `citu semantic` | `prog.ast` | `prog.sym`, `prog.sast` |
| 4 | Code gen 1 (IR) | `citu tac` | `prog.sast`, `prog.sym` | `prog.tac` |
| 5 | Optimizer 1 (machine-independent) | `citu opt1` | `prog.tac` | `prog.opt.tac` |
| 6 | Code gen 2 (x86) | `citu asm` | `prog.opt.tac`, `prog.sym` | `prog.asm` |
| 7 | Optimizer 2 (machine-dependent, peephole) | `citu opt2` | `prog.asm` | `prog.opt.asm` |
| 8 | Exe gen + linker | `citu link` | every module's `.opt.asm`, `.sym` | `*.o`, `prog.link`, executable |

`citu build main.citu hisaab.citu -o prog` runs stages 1–7 for each source file, then stage 8 once for all of them. Until Optimizer 1 exists, `citu asm` also accepts a plain `.tac` file.

**Target and runtime.** 32-bit x86 (`nasm -f elf32`), linked with `gcc -m32 -no-pie`. The machine needs 32-bit C libraries: `gcc-multilib` on Ubuntu or `glibc-devel.i686` on Fedora.

**Repository layout.**

```
citu-compiler/
├── src/        lexer/ parser/ semantic/ tac/ opt1/ asm/ opt2/ link/ common/ main.cpp
├── include/    shared headers (Token, ASTNode, Symbol, TacInstr …)
├── examples/   sample .citu programs
├── tests/      input programs + expected outputs per stage
├── outputs/    intermediate files (git-ignored)
├── doc/        this document
├── Makefile
└── README.md
```

## 2. Example programs

The three programs together use every feature of the language. Program 3 is split over two files to show `bahar` and the linker.

| Feature | Program 1 | Program 2 | Program 3 |
| --- | --- | --- | --- |
| All six types | ✓ |  | ✓ |
| `agar` / `warna agar` / `warna` | ✓ | ✓ | ✓ |
| `jabtak`, `nikal`, `aage` | ✓ | ✓ | ✓ |
| Declarations inside a nested block | ✓ | ✓ |  |
| `likho` / `parho` (numbers, chars, strings) | ✓ | ✓ | ✓ |
| Functions, recursion, `wapas` |  | ✓ | ✓ |
| Arrays, array parameters, `pakka` |  | ✓ | ✓ |
| `dhancha` (struct), arrays of structs |  |  | ✓ |
| `bahar`, multi-file linking, mutual recursion, `sach` / `jhoot` |  |  | ✓ |

### Program 1 — basics: types, input/output, decisions, loops

`examples/program1.citu`

```
// program1.citu — types, input/output, decisions, loops
khali markazi() shuru
    int32 n;
    int32 i medalo 1;
    int32 jama medalo 0;
    uint16 ginti medalo 0;
    int16 farq medalo -5;
    real ausat medalo 0.0;
    char jawab;

    likho << "Koi number likho: ";
    parho >> n;

    agar (n < 0) shuru
        likho << n << " manfi hai\n";
    khatam
    warna agar (n = 0) shuru
        likho << "Sifar hai\n";
    khatam
    warna shuru
        int32 murabba medalo n * n;      // declaration at the start of a nested block
        likho << n << " musbat hai, murabba " << murabba << "\n";
    khatam

    // sum of even numbers from 1 to n, never past 50
    jabtak (i <= n) shuru
        agar (i > 50) shuru
            nikal;
        khatam
        agar (i % 2 != 0) shuru
            i medalo i + 1;
            aage;
        khatam
        jama medalo jama + i;
        ginti medalo ginti + 1;
        i medalo i + 1;
    khatam

    agar (ginti > 0) shuru
        ausat medalo (jama * 1.0) / ginti;  // * 1.0 forces real division
    khatam

    likho << "Juft numbers: " << ginti << ", jama: " << jama << ", ausat: " << ausat << "\n";
    likho << "farq + jama = " << farq + jama << "\n";

    likho << "Khatam karein? (h/n): ";
    parho >> jawab;
    agar (jawab = 'h' || jawab = 'H') shuru
        likho << "Allah Hafiz!\n";
    khatam
    warna shuru
        likho << "Theek hai.\n";
    khatam
khatam
```

Sample run:

```
Koi number likho: 10
10 musbat hai, murabba 100
Juft numbers: 5, jama: 30, ausat: 6
farq + jama = 25
Khatam karein? (h/n): h
Allah Hafiz!
```

### Program 2 — functions, recursion, arrays, constants

`examples/program2.citu`

```
// program2.citu — functions, recursion, arrays, constants
pakka int32 SIZE medalo 6;

int32 factorial(int32 n) shuru
    agar (n <= 1) shuru
        wapas 1;
    khatam
    wapas n * factorial(n - 1);
khatam

khali bubbleSort(int32 a[], int32 n) shuru
    int32 i medalo 0;
    int32 j;
    jabtak (i < n - 1) shuru
        j medalo 0;
        jabtak (j < n - 1 - i) shuru
            agar (a[j] > a[j + 1]) shuru
                int32 temp medalo a[j];
                a[j] medalo a[j + 1];
                a[j + 1] medalo temp;
            khatam
            j medalo j + 1;
        khatam
        i medalo i + 1;
    khatam
khatam

int32 dhoondo(int32 a[], int32 n, int32 hadaf) shuru
    int32 i medalo 0;
    jabtak (i < n) shuru
        agar (a[i] = hadaf) shuru
            wapas i;
        khatam
        i medalo i + 1;
    khatam
    wapas -1;
khatam

khali chhaapo(int32 a[], int32 n) shuru
    int32 i medalo 0;
    jabtak (i < n) shuru
        likho << a[i] << " ";
        i medalo i + 1;
    khatam
    likho << "\n";
khatam

khali markazi() shuru
    int32 arr[SIZE];
    int32 i medalo 0;
    int32 hadaf;
    int32 jagah;

    likho << SIZE << " numbers likho: ";
    jabtak (i < SIZE) shuru
        parho >> arr[i];
        i medalo i + 1;
    khatam

    bubbleSort(arr, SIZE);              // array passed by reference
    likho << "Sorted: ";
    chhaapo(arr, SIZE);

    likho << "Kaunsa number dhoondna hai? ";
    parho >> hadaf;
    jagah medalo dhoondo(arr, SIZE, hadaf);
    agar (jagah = -1) shuru
        likho << "Nahi mila\n";
    khatam
    warna shuru
        likho << "Index " << jagah << " par mila\n";
    khatam

    likho << SIZE << "! = " << factorial(SIZE) << "\n";
khatam
```

Sample run:

```
6 numbers likho: 5 3 9 1 7 2
Sorted: 1 2 3 5 7 9
Kaunsa number dhoondna hai? 7
Index 4 par mila
6! = 720
```

### Program 3 — structs and a two-file program

`examples/program3/hisaab.citu` — helper module, no `markazi`:

```
// hisaab.citu — helper module
int32 kul_talba medalo 0;

bahar int32 taaq(int32 n);          // prototype: taaq is defined below

int32 juft(int32 n) shuru           // juft and taaq call each other
    agar (n = 0) shuru
        wapas sach;
    khatam
    wapas taaq(n - 1);
khatam

int32 taaq(int32 n) shuru
    agar (n = 0) shuru
        wapas jhoot;
    khatam
    wapas juft(n - 1);
khatam

char grade(real marks) shuru
    agar (marks >= 80.0) shuru
        wapas 'A';
    khatam
    warna agar (marks >= 60.0) shuru
        wapas 'B';
    khatam
    wapas 'F';
khatam

real ausat(real a[], int32 n) shuru
    int32 i medalo 0;
    real jama medalo 0.0;
    jabtak (i < n) shuru
        jama medalo jama + a[i];
        i medalo i + 1;
    khatam
    kul_talba medalo n;
    wapas jama / n;
khatam
```

`examples/program3/main.citu` — entry module:

```
// main.citu — entry module
pakka int32 MAX medalo 3;

dhancha Talib shuru
    char naam[20];
    int32 umar;
    real marks;
khatam

bahar int32 kul_talba;               // defined in hisaab.citu
bahar char grade(real marks);
bahar real ausat(real a[], int32 n);
bahar int32 juft(int32 n);

khali markazi() shuru
    dhancha Talib jamaat[MAX];
    real sab_marks[MAX];
    int32 i medalo 0;
    real avg;

    jabtak (i < MAX) shuru
        likho << "Talib " << i + 1 << " (naam umar marks): ";
        parho >> jamaat[i].naam >> jamaat[i].umar >> jamaat[i].marks;
        sab_marks[i] medalo jamaat[i].marks;
        i medalo i + 1;
    khatam

    avg medalo ausat(sab_marks, MAX);

    i medalo 0;
    jabtak (i < MAX) shuru
        likho << jamaat[i].naam << ": grade " << grade(jamaat[i].marks);
        agar (juft(jamaat[i].umar)) shuru
            likho << ", umar juft\n";
        khatam
        warna shuru
            likho << ", umar taaq\n";
        khatam
        i medalo i + 1;
    khatam

    likho << "Kul talba: " << kul_talba << ", Ausat: " << avg << "\n";
khatam
```

Build and sample run:

```
$ citu build main.citu hisaab.citu -o talba
$ ./talba
Talib 1 (naam umar marks): Ali 20 85.5
Talib 2 (naam umar marks): Sara 19 72
Talib 3 (naam umar marks): Umer 22 45
Ali: grade A, umar juft
Sara: grade B, umar taaq
Umer: grade F, umar juft
Kul talba: 3, Ausat: 67.5
```

## 3. C\_ITU language grammar

The grammar is LL(1) except at an identifier inside a statement, where one more token decides it (`ID (` is a call, anything else an lvalue). The parser is hand-written recursive descent.

### 3.1 Keywords

Keywords are lowercase and reserved. `markazi` is not a keyword: it is the required name of the entry function.

| Keyword | Meaning | C equivalent |
| --- | --- | --- |
| `int16` `int32` `uint16` `uint32` | signed / unsigned integers | `short` `int` `unsigned short` `unsigned int` |
| `real` | 32-bit floating point | `float` |
| `char` | 8-bit character | `char` |
| `khali` | no return value | `void` |
| `dhancha` | structure | `struct` |
| `pakka` | constant | `const` |
| `bahar` | defined in another file, or later (prototype) | `extern` |
| `shuru` / `khatam` | start / end of a block | `{` / `}` |
| `medalo` | assignment | `=` |
| `agar` / `warna` | if / else | `if` / `else` |
| `jabtak` | while loop | `while` |
| `nikal` / `aage` | leave loop / next iteration | `break` / `continue` |
| `wapas` | return | `return` |
| `likho` | print | `cout` |
| `parho` | read | `cin` |
| `sach` / `jhoot` | 1 / 0 | `true` / `false` |

### 3.2 Lexical rules (tokens)

| Token | Pattern | Example |
| --- | --- | --- |
| `IDENT` | `[A-Za-z_][A-Za-z0-9_]*`, case-sensitive, not a keyword, at most 64 characters | `kul_talba` |
| `INT_LIT` | `[0-9]+` | `720` |
| `REAL_LIT` | `[0-9]+ \. [0-9]+` | `85.5` |
| `CHAR_LIT` | `'` one character or escape `'` | `'A'` `'\n'` |
| `STRING_LIT` | `"` characters or escapes `"`, on one line | `"Naam: "` |
| Escapes | `\n` `\t` `\0` `\\` `\'` `\"` |  |
| Arithmetic | `+` `-` `*` `/` `%` |  |
| Comparison | `=` (equal) `!=` `<` `>` `<=` `>=` |  |
| Logical | `&&` `\|\|` `!` |  |
| Stream | `<<` (after `likho`) `>>` (after `parho`) |  |
| Punctuation | `(` `)` `[` `]` `,` `;` `.` |  |
| Comment | `//` up to the end of the line, discarded |  |

- Spaces, tabs and newlines separate tokens and are otherwise ignored.
- The lexer takes the longest match: `<<` before `<`, `<=` before `<`, `!=` before `!`.
- Negative numbers are the `-` operator followed by a literal. There are no shift operators: `<<` and `>>` only appear in `likho` and `parho`.
- Lexical errors: an unknown character, a lone `&` or `|`, an unclosed char or string, an unknown escape, a newline inside a string.

### 3.3 Syntax rules (EBNF)

`*` = zero or more, `+` = one or more, `?` = optional, quoted words are tokens.

```
program        → global_item+

global_item    → const_decl
               | extern_decl
               | 'dhancha' IDENT dhancha_rest
               | 'khali' IDENT func_rest
               | base_type IDENT decl_or_func
dhancha_rest   → 'shuru' field_decl+ 'khatam'          // struct definition
               | IDENT var_tail                        // struct variable
decl_or_func   → func_rest | var_tail

const_decl     → 'pakka' base_type IDENT 'medalo' const_lit ';'
extern_decl    → 'bahar' extern_body ';'
extern_body    → 'khali' IDENT '(' params? ')'
               | base_type IDENT ( '(' params? ')' | array_size? )
               | 'dhancha' IDENT IDENT array_size?
field_decl     → base_type IDENT array_size? ';'

var_tail       → array_size ';'
               | ( 'medalo' expr )? ';'
array_size     → '[' ( INT_LIT | IDENT ) ']'
const_lit      → '-'? ( INT_LIT | REAL_LIT ) | CHAR_LIT | 'sach' | 'jhoot'

func_rest      → '(' params? ')' block
params         → param ( ',' param )*
param          → base_type IDENT ( '[' ']' )?
type           → base_type | 'dhancha' IDENT
base_type      → 'int16' | 'int32' | 'uint16' | 'uint32' | 'real' | 'char'

block          → 'shuru' local_decl* stmt* 'khatam'
local_decl     → type IDENT var_tail

stmt           → assign_stmt | if_stmt | while_stmt
               | 'nikal' ';' | 'aage' ';'
               | return_stmt | print_stmt | read_stmt
               | call ';'
assign_stmt    → lvalue 'medalo' expr ';'
if_stmt        → 'agar' '(' expr ')' block
                 ( 'warna' 'agar' '(' expr ')' block )*
                 ( 'warna' block )?
while_stmt     → 'jabtak' '(' expr ')' block
return_stmt    → 'wapas' expr? ';'
print_stmt     → 'likho' ( '<<' print_item )+ ';'
print_item     → expr | STRING_LIT
read_stmt      → 'parho' ( '>>' lvalue )+ ';'

lvalue         → IDENT ( '[' expr ']' | '.' IDENT )*
call           → IDENT '(' args? ')'
args           → expr ( ',' expr )*

expr           → or_expr
or_expr        → and_expr ( '||' and_expr )*
and_expr       → eq_expr ( '&&' eq_expr )*
eq_expr        → rel_expr ( ( '=' | '!=' ) rel_expr )*
rel_expr       → add_expr ( ( '<' | '>' | '<=' | '>=' ) add_expr )*
add_expr       → mul_expr ( ( '+' | '-' ) mul_expr )*
mul_expr       → unary ( ( '*' | '/' | '%' ) unary )*
unary          → ( '-' | '!' ) unary | primary
primary        → INT_LIT | REAL_LIT | CHAR_LIT | 'sach' | 'jhoot'
               | call | lvalue | '(' expr ')'
```

How the two language rules appear in the grammar:

- **Declarations first:** `block` allows `local_decl*` only before `stmt*`. A local declaration always starts with a type keyword or `dhancha`, and no statement does, so the parser always knows which part it is in.
- **Blocks everywhere:** `if_stmt` and `while_stmt` take a `block`, never a bare statement.
- **Globals before functions:** the parser keeps a flag. Once the first function definition is read, any further `global_item` that is not a function definition is a syntax error.

### 3.4 Operator precedence

| Level (high → low) | Operators | Associativity |
| --- | --- | --- |
| 1 | `()` call, `[]` index, `.` member | left |
| 2 | unary `-`, `!` | right |
| 3 | `*` `/` `%` | left |
| 4 | `+` `-` | left |
| 5 | `<` `>` `<=` `>=` | left |
| 6 | `=` `!=` | left |
| 7 | `&&` (short-circuit) | left |
| 8 | `\|\|` (short-circuit) | left |

Assignment (`medalo`) is a statement, not an operator, so it cannot appear inside an expression.

### 3.5 Types

| Type | Size | Values | Printed with | Read with |
| --- | --- | --- | --- | --- |
| `int16` | 2 bytes | −32768 to 32767 | `%d` | `%hd` |
| `uint16` | 2 bytes | 0 to 65535 | `%u` | `%hu` |
| `int32` | 4 bytes | −2^31 to 2^31−1 | `%d` | `%d` |
| `uint32` | 4 bytes | 0 to 2^32−1 | `%u` | `%u` |
| `real` | 4 bytes | IEEE 754 single | `%g` | `%f` |
| `char` | 1 byte | one character | `%c` | `" %c"` (skips whitespace) |
| `char[N]` | N bytes | text, ends with `'\0'` | `%s` | `%{N-1}s` (one word, never overflows) |

### 3.6 Semantic rules

**Program and names**

1. Exactly one file of a program defines `khali markazi()`, with no parameters. Execution starts there.
2. A function or global must be declared before it is used: defined earlier, or declared earlier with `bahar`. Recursion is allowed.
3. A name is visible in its own block and every block nested inside it. An inner declaration may hide an outer one. Declaring the same name twice in one scope is an error.
4. Functions, globals, constants and struct names share the global scope. Struct fields have their own scope per struct.

**Types and expressions**

5. Arithmetic on mixed types: if either side is `real` the result is `real`; otherwise if either side is `uint32` the result is `uint32`; otherwise the result is `int32`. `char`, `int16` and `uint16` are widened to `int32` first.
6. Comparisons and `&&`, `||`, `!` give an `int32` that is 0 or 1. Integer comparisons and division use signed or unsigned instructions according to rule 5.
7. `%` takes integers only. Integer `/` truncates toward zero. Dividing by zero is not checked.
8. Assignment, arguments and return values are converted to the target type automatically. A `real` converted to an integer drops its fraction.
9. A condition (`agar`, `warna agar`, `jabtak`) must be an integer or `char`: 0 is false, any other value is true.
10. A `pakka` constant must be given a literal and can never be assigned to. An `int` constant may be used as an array size.
11. A global variable's initializer must be a literal. A local's initializer may be any expression and runs each time its block is entered.

**Arrays and structs**

12. Arrays have one dimension. Their size is a positive integer literal or `pakka` integer. Indexes are not bounds-checked.
13. An array name without `[ ]` may only appear as a function argument, as a `char` array in `likho` or `parho`, or in a `bahar` declaration. Arrays are passed by reference. Assigning a whole array is an error.
14. A struct contains only base types and arrays of base types. Struct variables and arrays of structs are allowed. A struct cannot be a parameter or return value, cannot be given an initializer, and cannot be assigned as a whole: only its members are used.

**Statements and functions**

15. `nikal` and `aage` are only allowed inside a `jabtak`, at any depth.
16. A `khali` function uses `wapas;` with no value. Any other function uses `wapas expr;`. If control reaches the end of a non-`khali` function, it returns 0.
17. A call must pass exactly as many arguments as the function has parameters. An array parameter needs an array of the same element type.
18. A call statement may discard the return value.

**Input and output**

19. `likho` prints each item in order according to its type. A string literal or `char` array prints as text, a `char` as one character, a `real` with `%g`.
20. `parho` reads into lvalues only: a variable, an array element or a struct member. Into a `char` array it reads one word.

**Multiple files and linking**

21. `bahar` declares a function or global variable without defining it. It is satisfied by a definition in the same file or another file of the build.
22. Every `bahar` name must be defined in exactly one file, with the same type or signature. A name defined in two files is an error.
23. `pakka` constants and `dhancha` definitions are local to their file. A file that uses them must define them itself, identically.

## 4. Data structures

Every structure lives in `include/` and is shared by the stage that builds it and the stage that reads its file back. Each one has a `write(std::ostream&)` and a `read(std::istream&)` matching the formats in section 5.

| Structure | Built by | Used by | Purpose |
| --- | --- | --- | --- |
| `Token`, token list | Lexer | Parser | The source as a flat list of classified words |
| `ASTNode` tree | Parser | Semantic, Code gen 1 | The program's structure |
| `TypeInfo` | Parser, Semantic | all later stages | One type: base, struct name, array size |
| `SymbolTable` (`Symbol`, `Scope`, `StructInfo`) | Semantic | Code gen 1 and 2, Linker | Every name, its type and its memory location |
| `TacInstr`, `TacFunction`, `TacProgram` | Code gen 1 | Optimizer 1, Code gen 2 | Three-address intermediate code |
| `BasicBlock`, control-flow graph | Optimizer 1 | Optimizer 1 | Blocks of straight-line code and the jumps between them |
| `AsmLine` list | Code gen 2 | Optimizer 2 | x86 instructions as editable records |
| `ModuleInfo`, link table | Linker | Linker | What each file defines and needs |

### 4.1 Token and token list

```cpp
enum class TokenType {
    // keywords
    KW_INT16, KW_INT32, KW_UINT16, KW_UINT32, KW_REAL, KW_CHAR, KW_KHALI,
    KW_DHANCHA, KW_PAKKA, KW_BAHAR, KW_AGAR, KW_WARNA, KW_JABTAK, KW_NIKAL,
    KW_AAGE, KW_WAPAS, KW_LIKHO, KW_PARHO, KW_MEDALO, KW_SHURU, KW_KHATAM,
    KW_SACH, KW_JHOOT,
    // names and literals
    IDENT, INT_LIT, REAL_LIT, CHAR_LIT, STRING_LIT,
    // operators and punctuation
    PLUS, MINUS, STAR, SLASH, PERCENT, EQ, NE, LT, GT, LE, GE,
    AND, OR, NOT, SHL, SHR, DOT, LPAREN, RPAREN, LBRACKET, RBRACKET,
    COMMA, SEMI,
    END_OF_FILE
};

struct Token {
    TokenType   type;
    std::string lexeme;   // literal text; strings and chars keep their escapes
    int         line;     // 1-based position in the source, for error messages
    int         col;
};

std::vector<Token> tokens;                               // ends with END_OF_FILE
std::unordered_map<std::string, TokenType> keywords;     // "jabtak" -> KW_JABTAK
```

The lexer reads the source one character at a time with one character of lookahead. It reads an identifier, then looks it up in `keywords` to decide between a keyword and `IDENT`. The parser walks `tokens` with an index and `peek(k)`.

### 4.2 Types

```cpp
enum class BaseType { INT16, INT32, UINT16, UINT32, REAL, CHAR, VOID, STRUCT, STRING };

struct TypeInfo {
    BaseType    base;
    std::string structName;   // when base == STRUCT
    bool        isArray  = false;
    int         arraySize = 0; // -1 for an array parameter `int32 a[]`
    int sizeInBytes(const SymbolTable&) const;
    std::string toString() const;   // "int32", "char[20]", "Talib[3]", "real[]"
};
```

`STRING` is only the type of a string literal in `likho`. `toString()` is the spelling used in every file.

### 4.3 Abstract syntax tree

One generic node type keeps the tree simple to save and load. Each `kind` fixes what its `value` and `children` mean.

```cpp
enum class NodeKind {
    Program, ConstDecl, ExternDecl, StructDef, Field, VarDecl, FuncDef, Param, Block,
    Assign, If, While, Break, Continue, Return, Print, Read, CallStmt,
    BinOp, UnOp, Conv, IntLit, RealLit, CharLit, StrLit, BoolLit, VarRef, Index, Member, Call
};

struct ASTNode {
    NodeKind    kind;
    std::string value;        // name, operator or literal text
    TypeInfo    declType;     // declarations, parameters, functions (return type)
    TypeInfo    exprType;     // expressions: filled in by Semantic
    int         symbolId = -1;// Semantic: index into SymbolTable::symbols
    int         line, col;
    std::vector<std::unique_ptr<ASTNode>> children;
};
```

| Kind | `value` | Children, in order |
| --- | --- | --- |
| `Program` | file name | globals, then functions |
| `ConstDecl` | name | literal |
| `ExternDecl` | name | `Param`s (functions only) |
| `StructDef` | struct name | `Field`s |
| `VarDecl` | name | initializer expression (optional) |
| `FuncDef` | name | `Param`s, then `Block` |
| `Block` | — | `VarDecl`s, then statements |
| `Assign` | — | lvalue, expression |
| `If` | — | condition, `Block`, then optional `If` (for `warna agar`) or `Block` (for `warna`) |
| `While` | — | condition, `Block` |
| `Return` | — | expression (optional) |
| `Print` | — | items (expressions or `StrLit`) |
| `Read` | — | lvalues |
| `CallStmt`, `Call` | function name | arguments |
| `BinOp` | `+ - * / % = != < > <= >= && \|\|` | left, right |
| `UnOp` | `-` or `!` | operand |
| `Index` | — | array, index expression |
| `Member` | field name | struct expression |
| `VarRef` | name | — |
| literals, `Break`, `Continue` | literal text | — |

`warna agar` chains are stored as an `If` whose third child is another `If`, so later stages only handle one form.

### 4.4 Symbol table

A stack of scopes, each a hash map from name to symbol index. All symbols also stay in one flat vector so later stages can refer to them by id.

```cpp
enum class SymKind { Var, Param, Const, Func, Struct };
enum class Storage { Global, Extern, Local, Param, None };

struct Symbol {
    int         id;
    std::string name;
    SymKind     kind;
    TypeInfo    type;            // variable type, or return type of a function
    int         scopeId;
    Storage     storage;
    int         offset = 0;      // locals: negative from ebp; params: positive
    int         size   = 0;      // bytes
    std::string asmName;         // _v_name, _f_name, or name_<scope> for locals
    std::string constValue;      // pakka constants and global initializers
    std::vector<TypeInfo> params;// functions only
    bool        isDefined = false; // false for a bahar with no definition yet
    int         line;
};

struct Scope {
    int id;
    int parent;                  // -1 for the global scope
    std::string owner;           // function name, or "global"
    std::unordered_map<std::string, int> names;   // name -> symbol id
};

struct FieldInfo  { std::string name; TypeInfo type; int offset; int size; };
struct StructInfo { std::string name; std::vector<FieldInfo> fields; int size; int align; };

class SymbolTable {
public:
    std::vector<Symbol>     symbols;
    std::vector<Scope>      scopes;
    std::map<std::string, StructInfo> structs;
    std::vector<int>        scopeStack;           // open scopes during the walk
    std::map<std::string, int> frameSize;         // function -> bytes of locals

    void enterScope(const std::string& owner);
    void exitScope();
    int  declare(Symbol s);                       // error if the name is in the current scope
    int  lookup(const std::string& name) const;   // innermost scope outwards, -1 if absent
};
```

**Memory layout.**

- Each field is placed at the next multiple of its own size (`char` 1, `int16` 2, `int32`/`real` 4). A struct's size is rounded up to a multiple of 4.
- Because every block declares its variables first, Semantic gives every local a fixed `ebp` offset, and `frameSize` holds the whole function's total before any code is generated. Sibling blocks reuse the same offsets.
- Parameters sit at `ebp+8`, `ebp+12`, … Locals start at `ebp-4` and grow down.

### 4.5 Three-address code (IR)

```cpp
enum class TacOp {
    BINOP, UNOP, COPY, CONV,              // x = y op z, x = op y, x = y, x = (t) y
    ADDR, LOAD, STORE,                    // x = &v, x = *(p+off), *(p+off) = x
    LABEL, GOTO, IF_FALSE, IF_TRUE,
    PARAM, CALL, RET,
    PRINT, PRINT_STR, READ, READ_STR
};

enum class ValType { I8, I16, U16, I32, U32, F32, PTR, NONE };

struct TacInstr {
    TacOp       op;
    std::string opName;     // "+", "<", "neg", "not", "i32->f32" …
    std::string result;     // temp t0.., variable, or label
    std::string arg1, arg2; // operands: temp, variable, literal, or label
    ValType     type;       // decides signed / unsigned / float instructions
};

struct TacFunction {
    std::string name;
    std::vector<std::pair<std::string, ValType>> params;
    int frameSize;
    std::vector<TacInstr> code;
};

struct TacProgram {
    std::vector<std::pair<std::string, std::string>> strings;  // str0 -> "Naam: "
    std::vector<Symbol> globals;
    std::vector<std::string> externs;
    std::vector<TacFunction> functions;
};
```

Array elements and struct members are lowered to `ADDR` plus `LOAD`/`STORE` at a byte offset, so the x86 generator only handles plain variables, temporaries and memory at an address.

### 4.6 Basic blocks and control-flow graph (Optimizer 1)

```cpp
struct BasicBlock {
    int id;
    int first, last;              // range of instruction indexes in TacFunction::code
    std::vector<int> succ, pred;  // block ids
    std::set<std::string> liveOut;// variables still needed after the block
};
using CFG = std::vector<BasicBlock>;
```

A block starts at a label or after a jump. Optimizer 1 uses it for constant folding and propagation, common subexpressions and removing dead code or unreachable blocks.

### 4.7 Assembly lines (Optimizer 2)

```cpp
struct AsmLine {
    enum Kind { SECTION, DIRECTIVE, LABEL, INSTR, COMMENT } kind;
    std::string opcode;                  // "mov", "add", "jmp" …
    std::vector<std::string> operands;   // {"eax", "dword [ebp-8]"}
    std::string text;                    // whole line for SECTION / DIRECTIVE / COMMENT
};
std::vector<AsmLine> lines;
```

Optimizer 2 slides a small window over `lines` and rewrites patterns, e.g. removes a `mov eax, [x]` that follows `mov [x], eax`, replaces `add eax, 1` with `inc eax`, drops a `jmp` to the very next label.

### 4.8 Link table (Linker)

```cpp
struct LinkSymbol {
    std::string name, asmName;
    std::string signature;   // "int32(int32[],int32)" or "real"
    std::string file;
};

struct ModuleInfo {
    std::string source, asmFile, objFile;
    bool hasMarkazi;
    std::vector<LinkSymbol> defines;   // global functions and variables
    std::vector<LinkSymbol> needs;     // bahar declarations
};

std::vector<ModuleInfo> modules;
std::map<std::string, LinkSymbol> globalTable;   // name -> its single definition
```

The linker reads each module's `.sym` file into a `ModuleInfo` and fills `globalTable`. It reports a duplicate definition, an unresolved `bahar`, a signature mismatch, or a missing or second `markazi`. If all checks pass, it runs `nasm` on each `.opt.asm` and `gcc -m32` once on all the object files.

## 5. Intermediate file formats

Every stage writes a plain-text file to `outputs/`, named after the source file. The next stage reads only that file, so each format below is complete on its own.

| Stage | File | Format |
| --- | --- | --- |
| Lexer | `outputs/<name>.tok` | one token per line |
| Parser | `outputs/<name>.ast` | indented tree, one node per line |
| Semantic | `outputs/<name>.sym` | symbol table in sections |
| Semantic | `outputs/<name>.sast` | `.ast` plus types and symbol ids |
| Code gen 1 | `outputs/<name>.tac` | three-address code, one instruction per line |
| Optimizer 1 | `outputs/<name>.opt.tac` | same as `.tac` |
| Code gen 2 | `outputs/<name>.asm` | NASM source, 32-bit |
| Optimizer 2 | `outputs/<name>.opt.asm` | same as `.asm` |
| Linker | `outputs/<name>.o`, `outputs/<program>.link`, executable | ELF objects, link report |
| Any stage | `outputs/<name>.err` | error messages |

### 5.1 Common rules

- UTF-8 text with Unix line endings, one record per line. Blank lines are ignored.
- The first line is a header: `#CITU <KIND> <version> <source file>`, e.g. `#CITU TOK 1 fact.citu`. A stage refuses a file whose kind or version it does not expect. (`.asm` files start with `; CITU ASM 1 fact.citu` so NASM reads it as a comment.)
- Fields are separated by one TAB. In the examples below, tabs are shown as spaces.
- Strings and chars are written in double/single quotes with the same escapes as the source (`\n`, `\t`, `\0`, `\\`, `\'`, `\"`), so they never contain a raw tab or newline.
- Types are written with `TypeInfo::toString()`: `int32`, `char[20]`, `real[]`, `Talib[3]`, `khali`.

**Running example.** All examples in this section come from this file, `fact.citu`:

```
1   pakka int32 SIZE medalo 6;
2
3   int32 factorial(int32 n) shuru
4       agar (n <= 1) shuru
5           wapas 1;
6       khatam
7       wapas n * factorial(n - 1);
8   khatam
9
10  khali markazi() shuru
11      int32 r medalo factorial(SIZE);
12      likho << "6! = " << r << "\n";
13  khatam
```

### 5.2 Token file (`.tok`) — Lexer → Parser

One token per line: `line  col  TYPE  lexeme`. `TYPE` is a `TokenType` name from section 4.1. The last line is always `END_OF_FILE` with an empty lexeme.

```
#CITU TOK 1 fact.citu
1   1   KW_PAKKA     pakka
1   7   KW_INT32     int32
1   13  IDENT        SIZE
1   18  KW_MEDALO    medalo
1   25  INT_LIT      6
1   26  SEMI         ;
3   1   KW_INT32     int32
3   7   IDENT        factorial
3   16  LPAREN       (
…
12  5   KW_LIKHO     likho
12  11  SHL          <<
12  14  STRING_LIT   "6! = "
…
13  1   KW_KHATAM    khatam
14  1   END_OF_FILE
```

### 5.3 Syntax tree file (`.ast`) — Parser → Semantic

One node per line, indented two spaces per tree level: `Kind key=value … @line:col`. A node's children are the lines under it with exactly one more level of indent, in the order given in section 4.3. Values that contain spaces or quotes are quoted. The reader rebuilds the tree with a stack of open nodes.

| Key | Used on | Meaning |
| --- | --- | --- |
| `name` | declarations, `VarRef`, `Call`, `Member` | identifier |
| `type` | declarations, `Param`, `FuncDef` | declared type or return type |
| `op` | `BinOp`, `UnOp` | operator |
| `value` | literals | literal text as written |

```
#CITU AST 1 fact.citu
Program name=fact.citu @1:1
  ConstDecl name=SIZE type=int32 @1:1
    IntLit value=6 @1:25
  FuncDef name=factorial type=int32 @3:1
    Param name=n type=int32 @3:17
    Block @3:26
      If @4:5
        BinOp op=<= @4:13
          VarRef name=n @4:11
          IntLit value=1 @4:16
        Block @4:19
          Return @5:9
            IntLit value=1 @5:15
      Return @7:5
        BinOp op=* @7:13
          VarRef name=n @7:11
          Call name=factorial @7:15
            BinOp op=- @7:27
              VarRef name=n @7:25
              IntLit value=1 @7:29
  FuncDef name=markazi type=khali @10:1
    Block @10:17
      VarDecl name=r type=int32 @11:5
        Call name=factorial @11:20
          VarRef name=SIZE @11:30
      Print @12:5
        StrLit value="6! = " @12:14
        VarRef name=r @12:25
        StrLit value="\n" @12:30
```

### 5.4 Symbol table file (`.sym`) — Semantic → Code gen, Linker

Four sections, each opened by a line in brackets.

| Section | One line per | Fields |
| --- | --- | --- |
| `[STRUCTS]` | struct, followed by one tab-indented line per field | struct: `name size align`; field: `name type offset size` |
| `[SCOPES]` | scope | `id parent owner` (parent −1 = none) |
| `[SYMBOLS]` | symbol | `id name kind type scope storage offset size asmName extra` |
| `[FRAMES]` | function | `name localBytes` |

`kind` is `var`, `param`, `const`, `func` or `struct`. `storage` is `global`, `extern`, `local`, `param` or `none`. `offset` is `-` when it does not apply. `extra` holds `value=…` for constants and global initializers, and `params=…` (comma-separated types) for functions.

```
#CITU SYM 1 fact.citu
[STRUCTS]
[SCOPES]
0  -1  global
1  0   factorial
2  1   factorial
3  2   factorial
4  0   markazi
5  4   markazi
[SYMBOLS]
0  SIZE       const  int32  0  none    -   4  SIZE          value=6
1  factorial  func   int32  0  global  -   0  _f_factorial  params=int32
2  n          param  int32  1  param   8   4  n_1
3  markazi    func   khali  0  global  -   0  main          params=
4  r          var    int32  5  local   -4  4  r_5
[FRAMES]
factorial  0
markazi    4
```

A struct, from Program 3:

```
[STRUCTS]
Talib  28  4
    naam   char[20]  0   20
    umar   int32     20  4
    marks  real      24  4
```

A `bahar` symbol has storage `extern`, e.g. `7  grade  func  char  0  extern  -  0  _f_grade  params=real`.

### 5.5 Annotated tree file (`.sast`) — Semantic → Code gen 1

The same format as `.ast` with three additions made by Semantic:

- every expression node gets `t=<type>`, its computed type;
- every name gets `sym=<id>`, its row in `.sym`;
- every automatic type change becomes an explicit `Conv to=<type>` node, and every `pakka` name is replaced by its literal. Code gen 1 never has to work out a conversion or look up a constant.

```
#CITU SAST 1 fact.citu
…
      Return @7:5
        BinOp op=* t=int32 @7:13
          VarRef name=n sym=2 t=int32 @7:11
          Call name=factorial sym=1 t=int32 @7:15
            BinOp op=- t=int32 @7:27
              VarRef name=n sym=2 t=int32 @7:25
              IntLit value=1 t=int32 @7:29
…
      VarDecl name=r sym=4 type=int32 @11:5
        Call name=factorial sym=1 t=int32 @11:20
          IntLit value=6 t=int32 @11:30
```

### 5.6 Three-address code file (`.tac`) — Code gen 1 → Optimizer 1 → Code gen 2

Directives declare data and functions; inside a function there is one instruction per line, each with at most one operator. Variables use their `asmName` from `.sym`; temporaries are `t0, t1, …` and labels `L0, L1, …`, numbered per function. A `: type` suffix says how to compute: `i8 i16 u16 i32 u32 f32 ptr`.

| Line | Meaning |
| --- | --- |
| `.string strN "text"` | string literal in the data section |
| `.global name type value` / `.extern name` | global variable / name defined in another file |
| `.func name rettype locals=N params=p:t,…` … `.endfunc` | function and its body |
| `x = y op z : T` | binary operation (`+ - * / % = != < > <= >=`) |
| `x = op y : T` | unary operation (`neg`, `not`) |
| `x = y : T` | copy |
| `x = conv y A->B` | type conversion, e.g. `i32->f32` |
| `x = addr v` | address of a local or global array or struct |
| `x = load p off : T` / `store p off y : T` | read / write memory at address `p` + `off` bytes |
| `Ln:` / `goto Ln` | label / jump |
| `iffalse x goto Ln` / `iftrue x goto Ln` | conditional jump (`&&` and `\|\|` become these) |
| `param x : T` | push one argument, last argument first |
| `x = call f n : T` / `call f n` | call with `n` arguments, keep / discard result |
| `ret x : T` / `ret` | return |
| `print x : T` / `printstr strN` / `printstr x` | print a value / a string literal / a `char` array at address `x` |
| `read x : T` / `readstr p size` | read a value / one word into a `char` array |

```
#CITU TAC 1 fact.citu
.string str0 "6! = "
.string str1 "\n"
.func _f_factorial i32 locals=0 params=n_1:i32
    t0 = n_1 <= 1 : i32
    iffalse t0 goto L0
    ret 1 : i32
L0:
    t1 = n_1 - 1 : i32
    param t1 : i32
    t2 = call _f_factorial 1 : i32
    t3 = n_1 * t2 : i32
    ret t3 : i32
.endfunc
.func main khali locals=4
    param 6 : i32
    t0 = call _f_factorial 1 : i32
    r_5 = t0 : i32
    printstr str0
    print r_5 : i32
    printstr str1
    ret
.endfunc
```

An array element, `a[j + 1]` with `a` an `int32` array parameter (which already holds the array's address):

```
    t4 = j_3 + 1 : i32
    t5 = t4 * 4 : i32
    t6 = a_1 + t5 : ptr
    t7 = load t6 0 : i32
```

### 5.7 Optimized IR file (`.opt.tac`) — Optimizer 1 → Code gen 2

Exactly the `.tac` format, so Code gen 2 reads either file. One extra header line lists the passes that ran:

```
#CITU TAC 1 fact.citu
#OPT constfold,copyprop,cse,deadcode
…
.func main khali locals=4
    param 6 : i32
    r_5 = call _f_factorial 1 : i32
    printstr str0
    print r_5 : i32
    printstr str1
    ret
.endfunc
```

Here copy propagation removed the temporary `t0`.

### 5.8 Assembly file (`.asm`) — Code gen 2 → Optimizer 2 → Linker

Standard NASM source for `nasm -f elf32`, so it can also be assembled by hand. Calling convention used throughout:

- Arguments are pushed right to left; the caller removes them. Parameters are at `[ebp+8]`, `[ebp+12]`, …, locals at `[ebp-4]`, `[ebp-8]`, …
- Integer results return in `eax`, `real` results in `xmm0`. `real` arithmetic uses SSE (`movss`, `addss`, `cvtsi2ss`, `comiss`).
- `eax`, `ecx`, `edx` and `xmm0`–`xmm7` may be overwritten by a call; `ebx`, `esi`, `edi` are saved by the function that uses them.
- `esp` is a multiple of 16 at every `call`. A `real` passed to `printf` is first widened to a double (`cvtss2sd`).
- User names get a prefix (`_f_` functions, `_v_` globals) so they never clash with registers, NASM words or C library names. `markazi` becomes `main` and returns 0.

```
; CITU ASM 1 fact.citu
section .data
str0:     db "6! = ", 0
str1:     db 10, 0
fmt_i32:  db "%d", 0
fmt_str:  db "%s", 0

section .text
extern printf, scanf
global main
global _f_factorial

_f_factorial:
    push ebp
    mov  ebp, esp
    sub  esp, 8
    mov  eax, [ebp+8]        ; n_1 <= 1 ?
    cmp  eax, 1
    jg   .L0
    mov  eax, 1              ; ret 1
    jmp  .ret
.L0:
    mov  eax, [ebp+8]
    sub  eax, 1
    sub  esp, 12             ; align the call to 16
    push eax
    call _f_factorial
    add  esp, 16
    imul eax, [ebp+8]        ; n_1 * t2
.ret:
    mov  esp, ebp
    pop  ebp
    ret

main:
    push ebp
    mov  ebp, esp
    sub  esp, 8
    …
    mov  eax, 0
    mov  esp, ebp
    pop  ebp
    ret
```

### 5.9 Optimized assembly file (`.opt.asm`) — Optimizer 2 → Linker

The `.asm` format with the header `; CITU ASM-OPT 1 fact.citu`. Each change is left as a comment so the effect of Optimizer 2 can be shown in the viva:

```
    mov  [ebp-4], eax
    ; peephole: removed  mov eax, [ebp-4]
    add  eax, 1
```

### 5.10 Link report (`.link`) — Linker

Written for every `citu link` or `citu build`, whether it succeeds or fails. Example from Program 3:

| Section | One line per | Fields |
| --- | --- | --- |
| `[MODULES]` | source file | `source asmFile objFile markazi-or-dash` |
| `[SYMBOLS]` | global name | `name asmName signature definedIn usedBy` |
| `[COMMANDS]` | command run | the exact command line |
| `[RESULT]` | — | `ok <executable>` or `failed <count> errors` |

```
#CITU LINK 1 talba
[MODULES]
main.citu    outputs/main.opt.asm    outputs/main.o    markazi
hisaab.citu  outputs/hisaab.opt.asm  outputs/hisaab.o  -
[SYMBOLS]
kul_talba  _v_kul_talba  int32               hisaab.citu  main.citu
grade      _f_grade      char(real)          hisaab.citu  main.citu
ausat      _f_ausat      real(real[],int32)  hisaab.citu  main.citu
juft       _f_juft       int32(int32)        hisaab.citu  main.citu
taaq       _f_taaq       int32(int32)        hisaab.citu  hisaab.citu
markazi    main          khali()             main.citu    -
[COMMANDS]
nasm -f elf32 outputs/main.opt.asm -o outputs/main.o
nasm -f elf32 outputs/hisaab.opt.asm -o outputs/hisaab.o
gcc -m32 -no-pie outputs/main.o outputs/hisaab.o -o talba
[RESULT]
ok talba
```

### 5.11 Error file (`.err`) — any stage

A stage that finds errors writes them to the screen and to `outputs/<name>.err`, writes no output file, and exits with code 1. Later stages then refuse to run. One message per line:

```
<file>:<line>:<col>: error[<stage>]: <message>
```

```
fact.citu:7:15: error[semantic]: 'factorial' expects 1 argument, got 2
fact.citu:4:9: error[parse]: expected 'shuru' after condition, found 'wapas'
main.citu:0:0: error[link]: 'grade' is declared bahar but defined in no file
```
