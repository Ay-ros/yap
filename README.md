# YAP

YAP is a small CSC 112 language. Flex scans the source, yacc parses it, and the C compiler writes **MIPS64 Release 6** words. The website shows those words as a listing. It does not execute them.

Live site: [https://yap-ten-beta.vercel.app](https://yap-ten-beta.vercel.app)

The compiler that matters for class lives in **this folder** (the Brainrot root). `yap-cpu` is an older snapshot that still runs hex with `SYSCALL`. `yap-prose` is a leftover experiment. Ignore those unless you are comparing.

```mermaid
flowchart TD
  src["YAP source"] --> flex["yap.l Flex: toks[]"]
  flex --> yacc["yap.y yacc: AST"]
  yacc --> str["place_strings: string addresses"]
  str --> gen["codegen.c: MIPS words + symbol table"]
  gen --> enc["encode.c: hex + .data / .code listing"]
  gen --> eval["machine.c: eval_program printout"]
  enc --> json["json_out.c JSON"]
  eval --> json
  json --> ui["index.html / main.js"]
```

## Contents

1. [Language](#language)
2. [What each file is for](#what-each-file-is-for)
3. [How it is stitched](#how-it-is-stitched)
4. [Token table vs symbol table](#token-table-vs-symbol-table)
5. [How YAP becomes MIPS64](#how-yap-becomes-mips64)
6. [What the page shows](#what-the-page-shows)
7. [How to run it](#how-to-run-it)
8. [Vercel](#vercel)
9. [Glossary](#glossary)
10. [References](#references)

## Language

A program is `lockin` … `peacout`. Every statement between them ends with `periodt`. `lockin` and `peacout` do not take `periodt`.

| You write | Meaning |
| --- | --- |
| `aura a fr 15 periodt` | 64-bit integer `a = 15` |
| `npc c fr 'A' periodt` | one character `c = 'A'` |
| `a fr 9 periodt` | assign after the name already exists |
| `yap result periodt` | print a name or expression |
| `yap "bussin" periodt` | print a string |
| `+ − * /` | add, subtract, multiply, divide |
| `// comment` | thrown away by Flex |

Rules:

- `*` and `/` bind tighter than `+` and `-`. Parentheses change that.
- There is no unary minus. Binary minus stays.
- Declare with `aura` / `npc` before you assign. Give a value before you read or `yap` the name.
- Keywords cannot be names.
- Division truncates toward zero, same as `DDIV`. `7 / 2` is `3`.
- Numbers are 64-bit. A `DADDIU` immediate fits in 16 bits. A larger literal is stored as 8 bytes in `.data` and loaded with `LD`. The biggest literal is 2^63−1.

Sample `program.yap` is **Bussin**. If print comes after the math, the first ten ALU hex words stay:

`6401000F 64020003 64030004 64040002 0022282D 00A3309C 00C4382F 00E2409E 0024509C 010A482D`

Each assigned name is stored with `SD`. `result` is `SD R9, result(R0)`, hex `FC090040`, so the following `LD` reads 53 back. Then two `LD` words for `yap result` and `yap "bussin"`: `DC090040` and `DC0A0048`. The string is `str1` at `0x48`, the next byte after the nine names.

## What each file is for

### You write these (compiler)

| File | Role |
| --- | --- |
| `yap.l` | Flex scanner. Turns characters into tokens and fills `toks[]`. |
| `yap.y` | Yacc CFG. Builds the statement and expression tree. |
| `yap.h` | Shared structs: `Tok`, `Stmt`, `Expr`, `Ins`, `Sym`. |
| `util.c` | Strings, errors, arena, JSON helpers, line index. |
| `symtab.c` | **Symbol table**: name → register, kind, `.data` address, ready flag. |
| `codegen.c` | Tree → MIPS64 instructions (`DADDIU`, `DADDU`, `DMUL`, `LD`, …). |
| `encode.c` | Packs 32-bit words. Builds the `.data` / `.code` listing. |
| `machine.c` | Puts strings and wide numbers in a data image. `eval_program` prints. |
| `json_out.c` | One JSON blob for the page (tokens, symbols, hex rows, listing, printout). |
| `compile.c` | Runs the pipeline in order. Exports `yap_compile` to WebAssembly. |
| `main.c` | `yap.exe` CLI (`PARSER` / `MIPS64` / `HEX`) and `--test`. |

If you study one C file for the transformation, use **`codegen.c`**. For the scanner and parser, **`yap.l` + `yap.y`**. For registers on the page, **`symtab.c`**.

### Generated (do not edit by hand)

```
bison --defines=y.tab.h -o y.tab.c yap.y
flex -o lex.yy.c yap.l
```

| File | Who writes it |
| --- | --- |
| `y.tab.h` | Bison: token numbers (`LOCKIN`, `AURA`, `NAME`, …). |
| `y.tab.c` | Bison: parser from `yap.y`. |
| `lex.yy.c` | Flex: scanner from `yap.l`. |
| `yap.wasm` / `yap_embed.js` | `node build_wasm.js` (clang → wasm → base64 inside JS). |

Use MSYS2 Flex and Bison (`C:\msys64\usr\bin\flex.exe`, `C:\msys64\usr\bin\bison.exe`), not the Flex-Windows installer. `gcc` is `C:\msys64\ucrt64\bin\gcc.exe`. On Windows, `long` is 32-bit, so the compiler uses `int64_t`.

### Page only (no compiling here)

| File | Role |
| --- | --- |
| `index.html` | Layout: editor, Flow, MIPS64, Hex, Tokens. |
| `main.js` | Calls the wasm compiler and draws the tables. |
| `styles.css` | Look: tab strip, Expand, listing. |
| `server.js` | Local `http://127.0.0.1:8080`. |
| `vercel.json` | Static host. `framework: null`. No Flex on Vercel. |

## How it is stitched

`compile_input()` in `compile.c` is the whole compiler:

1. **`lex_all()`** (`yap.l`) — Flex scans `input_buf` into `toks[]`.
2. **`parse_program()`** (`yap.y`) — `yylex()` maps each `Tok` to a yacc token (`NAME`, `INTEGER`, `AURA`, …). The grammar builds an AST: `aura` / `npc` / `yap` / assignment statements and `+ - * /` expressions. Expressions are left-recursive. There is no `- <factor>` production.
3. **`place_strings()`** (`machine.c`) — counts `aura` and `npc` names, then places each quoted string on the next 8-byte slot. Nine names put `"bussin"` at `0x48` (72), so the load is `LD R10, str1(R0)`, hex `DC0A0048`.
4. **`gen_list()`** (`codegen.c`) — walks the AST. Declarations call `alloc_var`. Math becomes ALU ops. `yap name` and `yap "str"` become **`LD`**.
5. **`encode_ins()`** — each instruction → one 32-bit word (I-type or R-type bit fields).
6. **`build_listing()`** — `.data` (`.dword` / `.byte` / `.asciiz`) then `.code`.
7. **`eval_program()`** — interprets the tree for the printout (`53`, `bussin`). This is not a MIPS CPU.
8. **`json_ok()`** — tokens, symbols, rows, listing, output → the page.

CLI: `.\yap.exe program.yap` prints `=== PARSER ===`, `=== MIPS64 ===`, `=== HEX / BINARY ===`.

Wasm: `node build_wasm.js` compiles those `.c` files to `yap.wasm` and embeds it in `yap_embed.js` so `file://` and Vercel work with no Flex on the server.

There is no `parse.c` in the gcc or wasm build. `y.tab.c` is the parser.

## Token table vs symbol table

These are **not** the same table.

### Token table (`toks[]` from Flex)

**Job:** scanner output for yacc, and the Tokens tape on the page.

Flex does **not** assign registers. It only classifies text:

- keywords: `lockin`, `aura`, `fr`, `yap`, `periodt`, …
- ids: `a`, `result`
- ints: `15`
- strings / characters
- operators: `+ - * / ( )`

Yacc uses that stream to accept or reject the CFG. The page shows chips like `[kw,aura] [id,a] [kw,fr]` so you can show the scanner.

Identifiers are not entered into the symbol table in lex. An identifier token is only a name. The declaration `aura a` is what creates a symbol. That wait until codegen is normal compiler structure.

### Symbol table (`syms[]` in `symtab.c`)

**Job:** names that mean something after parsing: register, kind, `.data` slot.

Filled in **codegen**, when it sees `aura a` or `npc c`:

- first name → `R1`, next → `R2`, … (`R0` is always 0)
- `.data` address = `(reg - 1) * 8` (so `result` in Bussin is `R9` at offset 64)
- kind: `aura` vs `npc` (`is_char`)
- `ready`: has a value yet (stops `yap x` before `x fr …`)

That table is used to:

- emit `DADDIU R1, R0, #15` instead of the letter “a”
- emit `LD R9, result(R0)` for `yap result`
- draw **Name / Kind / Register** on the Tokens page
- look up values when `eval_program` prints

Temps (`R10` in `LD R10, str1(R0)`, or a temp in `result fr quotient + a * d`) are **not** named symbols. `alloc_temp()` picks a free register for one statement, starting at `R10` unless named variables have already reached that far.

`find_var` returns a register number. `find_sym` returns an index into `syms[]` so codegen can also read `.addr` and the label name.

## How YAP becomes MIPS64

The AST is the IR. `codegen.c` picks codebook ops. **No HI/LO.** MIPS64 Release 6 writes the result to `rd`.

| YAP | Instruction | Encoding |
| --- | --- | --- |
| small number | `DADDIU rt, rs, #imm` | opcode `0x19` |
| number too big for 16 bits | 8 bytes in `.data` + `LD` | opcode `0x37` |
| `+` | `DADDU rd, rs, rt` | funct `0x2D`, sa 0 |
| `-` | `DSUBU rd, rs, rt` | funct `0x2F` |
| `*` | `DMUL rd, rs, rt` | funct `0x1C`, shamt 2 (low 64 bits) |
| `/` | `DDIV rd, rs, rt` | funct `0x1E`, shamt 2 (quotient) |
| `yap name` | `LD rt, name(R0)` | opcode `0x37` |
| `yap "str"` | `LD rt, strN(R0)` | same; the string sits after the names, 8 bytes each |

`DMUL` is enough for `*`. `DMUH` would be the high 64 bits of a 128-bit product (old HI). YAP has no way to ask for that. `DDIV` is the quotient. There is no `%` and no `DMOD`. `LD` is a load doubleword, not a multiply, and not `LB`.

**No `SYSCALL`.** The instructor’s codebook does not use it. Print text still comes from `eval_program` walking the tree.

`encode.c` prints a label in the listing when the instruction has `addr_label` (`LD R9, result(R0)`, `LD R10, str1(R0)`). The hex immediate is still the byte offset of that label.

## What the page shows

- **Left:** source, Translate, Expand / Narrow (desktop width, drag the splitter), yap printout.
- **Flow:** one box per `aura` / `npc` / `yap`.
- **MIPS64:** `.data` then `.code`.
- **Hex:** PC, source line, bits, hex. Click a row for fields.
- **Tokens:** Flex chips + symbol table (registers).

`main.js` calls `YapWasm.compile(source)` and fills those panes. CSS does not compile.

Desktop width is stored as `yap-side-width` in `localStorage`. The splitter is hidden at 980px and below.

## How to run it

Desktop compiler, from this folder, with [MSYS2](https://www.msys2.org/) providing `gcc`, `bison`, and `flex`:

```
bison --defines=y.tab.h -o y.tab.c yap.y
flex -o lex.yy.c yap.l
gcc -std=c11 -Wall -Wextra -O2 -o yap.exe util.c lex.yy.c y.tab.c symtab.c codegen.c encode.c machine.c json_out.c compile.c main.c
yap.exe --test
```

`--test` should print `YAP self-test passed`. It checks the Bussin ALU words, that `yap` is `LD` (`DC090040`, `DC0A0048`), and that there is no `SYSCALL`.

Browser build:

```
node build_wasm.js
node server.js
```

Then open `http://127.0.0.1:8080`. `build_wasm.js` runs bison, flex, then clang with `--target=wasm32-unknown-unknown`, `-DYAP_FREESTANDING`, `-I wasm-inc`, and `--export=yap_compile`. It base64-encodes `yap.wasm` into `yap_embed.js` so the page works from `file://` as well.

`wasm-inc/` is five tiny headers so clang can compile `lex.yy.c`. Do not use those headers in the desktop `gcc` build.

If you change `yap.l`, `yap.y`, or any `.c` file, run `node build_wasm.js` again before you expect the page to match.

## Vercel

Vercel only stores the finished page. Flex does not run there.

```
your PC                         Vercel                         a visitor's browser
------                          ------                         -------------------
flex yap.l -> lex.yy.c          receives the files             downloads them
clang -> yap.wasm               does not compile them          starts the wasm
build_wasm.js -> yap_embed.js   vercel.json says framework:null  calls yap_compile()
vercel deploy                   serves index.html, css, js
```

Project name: `yap`. Public URL: [https://yap-ten-beta.vercel.app](https://yap-ten-beta.vercel.app).

`.vercelignore` keeps `yap.exe`, `yap.wasm`, `lex.yy.c`, `y.tab.c`, `y.tab.h`, `TheProseLanguage-main`, `yap-cpu`, and `yap-prose` out of the upload. The compiler the visitor runs is already inside `yap_embed.js`.

After a compiler change:

```
node build_wasm.js
npx vercel deploy --prod --yes --project yap
```

## Glossary

| Word | Plain meaning |
| --- | --- |
| Token | One word or sign Flex cut out of the source |
| Lexer / scanner | Flex. Fills `toks[]`. Does not assign registers |
| Parser | Yacc / Bison. Checks order and builds the tree |
| AST | The tree. `aura` / `npc` / `yap` nodes and math nodes |
| Symbol table | Names plus register, kind, `.data` address, ready |
| Register | A 64-bit slot. `R0` is always 0. Names start at `R1` |
| Immediate | A number stored inside the instruction, here 16 bits |
| Opcode | The 6-bit field that says which instruction this is |
| I-type / R-type | Two ways of laying out those 32 bits |
| `LD` | Load doubleword. Used for `yap` and for wide literals |
| `DMUL` / `DDIV` | R6 multiply / divide that write `rd` (no HI/LO) |
| Hex | Base 16. One instruction is 8 hex digits |
| WebAssembly | The packed compiler the browser runs |
| JSON | The text format used to hand results from C to the page |

## References

### Tools this project actually runs

- Flex: [https://github.com/westes/flex](https://github.com/westes/flex) and [the Flex manual](https://westes.github.io/flex/manual/)
- GNU Bison: [https://www.gnu.org/software/bison/manual/](https://www.gnu.org/software/bison/manual/)
- clang `wasm32`: [https://lld.llvm.org/WebAssembly.html](https://lld.llvm.org/WebAssembly.html)
- Loading the wasm module: [MDN `WebAssembly.instantiate`](https://developer.mozilla.org/en-US/docs/WebAssembly/Reference/JavaScript_interface/instantiate_static)
- Vercel static project, `framework: null`: [Project configuration](https://vercel.com/docs/project-configuration)

### ISA and listing style

Opcodes come from the course codebook **MIPS64 Instruction Set and Format v1.2**, not from Prose.

- MIPS64 Release 6 (no HI/LO; `DMUL` / `DDIV` to `rd`): [MIPS architecture, Release 6](https://en.wikipedia.org/wiki/MIPS_architecture#MIPS32/MIPS64_Release_6)
- Volume II-A (full encodings): [MD00087 MIPS64 Instruction Set](https://s3-eu-west-1.amazonaws.com/downloads-mips/documents/MD00087-2B-MIPS64BIS-AFP-6.06.pdf)
- EduMIPS64 assembler style (`.data` / `.code`): [https://github.com/EduMIPS64/edumips64](https://github.com/EduMIPS64/edumips64)

### How this differs from Prose

Prose (`TheProseLanguage-main`, especially the generated `prose.tab.c`) prints instruction **text** (`daddiu …`) from the parser, then parses that text to hex. Older multiply is `dmult` + `mflo` (HI/LO). Print is `printf` in the parser, not a MIPS op.

YAP builds an AST in yacc, `codegen.c` fills `Ins` structs, and `encode.c` packs bits. Same idea (print a listing, do not run a CPU), different path.

### Why the two tables exist

Dragon Book (Aho et al.): lexer → tokens, parser → tree, semantic analysis / symbol table → codegen. Putting every identifier into the symbol table **inside lex** would treat uses and declarations the same. YAP waits for `aura` / `npc` in codegen.
