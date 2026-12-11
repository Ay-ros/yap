# Walkthrough: the NPC sample

This follows one program from the text box to the printout. The line numbers match the files in this folder.

```
lockin
npc initial fr 'A' periodt
npc next fr 'A' + 1 periodt
aura code fr initial periodt
yap initial periodt
yap next periodt
yap code periodt
peacout
```

The page prints:

```
A
B
65
```

The names finish as `initial = 65`, `next = 66`, `code = 65`. `initial` and `next` are characters, so `yap` prints the letter. `code` is an integer, so `yap` prints the number 65. `'A'` is character code 65. Adding 1 makes `'B'`.

`lex.yy.c` and `y.tab.c` are generated. Flex writes the scanner from `yap.l`. Bison writes the parser from `yap.y`. The walk below cites the files you edit. Those generated files are what the browser actually runs, packed inside `yap_embed.js`.

## What the program becomes

| Source line | Symbol | Instructions | Hex |
| --- | --- | --- | --- |
| `npc initial fr 'A' periodt` | `initial`, npc, `R1`, address 0 | `DADDIU R1, R0, #65` | `64010041` |
| `npc next fr 'A' + 1 periodt` | `next`, npc, `R2`, address 8 | `DADDIU R10, R0, #65` then `DADDIU R2, R10, #1` | `640A0041`, `65420001` |
| `aura code fr initial periodt` | `code`, aura, `R3`, address 16 | `DADDIU R3, R1, #0` | `64230000` |
| `yap initial periodt` | reads `R1` | `LD R1, initial(R0)` | `DC010000` |
| `yap next periodt` | reads `R2` | `LD R2, next(R0)` | `DC020008` |
| `yap code periodt` | reads `R3` | `LD R3, code(R0)` | `DC030010` |

`R0` stays 0. `R10` is a temporary for the character `'A'` inside `'A' + 1`. It is not a name in the symbol table.

The listing is:

```
.data
        initial: .byte
        next: .byte
        code: .dword

.code
        DADDIU R1, R0, #65
        DADDIU R10, R0, #65
        DADDIU R2, R10, #1
        DADDIU R3, R1, #0
        LD R1, initial(R0)
        LD R2, next(R0)
        LD R3, code(R0)
```

`alloc_var` in `symtab.c` lines 49–50 sets every address to `(register - 1) * 8`. That is why `next` is offset 8 and `code` is offset 16, even though the listing marks an npc as `.byte`.

There is no quoted string in this program. `place_strings` counts the three names and leaves the data cursor at 24. Nothing is stored after them.

## 1. The page gets the text

`index.html` lines 169–170 load `yap_embed.js` first, then `main.js`. The compiler object exists before the page script asks for it.

`main.js` lines 49–61 store this program as the example named NPC. Choosing NPC runs lines 396–402: the textarea `source` is replaced with that text, then `compileNow()` runs.

`compileNow` is lines 363–366. It calls `compileSource(source.value)` and passes the returned object to `show`.

`compileSource` is filled at lines 610–613, after `YapWasm.ready` resolves. Until then line 364 returns immediately and nothing compiles.

`yap_embed.js` lines 10–28 are the function the page calls. For this program it does six things:

1. Line 13 turns the textarea text into UTF-8 bytes.
2. Line 14 asks the WebAssembly export `yap_input_cap` how many bytes fit. `compile.c` lines 63–64 return `INPUT_MAX - 1`.
3. Line 18 asks `yap_input` for the address of `input_buf`. `compile.c` lines 60–61 return that array.
4. Lines 19–21 copy the program into that array and write a 0 after the last byte, so the C side sees a string.
5. Line 22 calls `yap_compile`. `compile.c` line 67 calls `compile_input`.
6. Lines 23–26 read the JSON string out of WebAssembly memory and `JSON.parse` it. That object is what `show` draws.

## 2. `compile_input` runs the compiler

`compile.c` lines 27–57 are the whole pipeline. For this program every step succeeds, so the error returns at lines 33, 38, 44, and 53 are skipped.

| Call | File and lines | What it does with this program |
| --- | --- | --- |
| `reset_all` | `compile.c` 4–25 | Clears tokens, symbols, instructions, and the printout. `next_var = 1`, so the first name will be `R1`. `data_cursor = 0`. |
| `index_lines` | `util.c` 294–301 | Records the start of each of the 8 lines. Later, a hex row can show the source line it came from. |
| `lex_all` | `yap.l` 159–181 | Flex scans `input_buf` into `toks[]`, then adds an end token. |
| `parse_program` | `yap.y` 307–315 | Yacc reads `toks[]` and builds the statement list. |
| `place_strings` | `machine.c` | Counts the three names and sets the data cursor to 24. This program has no quoted string, so it stores no bytes. |
| `gen_list` | `codegen.c` 213–215 | Walks the six statements and emits the seven instructions above. |
| `encode_ins` | `encode.c` 4–6, called from `compile.c` 48 | Turns each instruction into the hex word in the table. |
| `build_data` | `machine.c` 68–111 | This program has no wide number and no string, so the memory table stays empty. |
| `build_listing` | `encode.c` 185–206 | Writes the `.data` / `.code` text. |
| `eval_program` | `machine.c` 160–188 | Computes `A`, `B`, and `65` from the tree. |
| `json_ok` | `json_out.c` 152 | Packs tokens, symbols, rows, listing, and printout into one JSON object. |

## 3. Flex reads the characters

`lex_all` (`yap.l` 159–181) sets the line and column to 1, points Flex at `input_buf`, and calls `yylex_scan`. On the WebAssembly build, lines 165–169 drop the previous Flex buffer first. Line 174 adds a token of kind `e` after the last real word. That is the end marker. `yylex` (`yap.l` 183–188) later returns 0 for it, which tells Yacc the input is finished.

Whitespace and newlines match `yap.l` lines 57–58 and are discarded. Each kept match calls `push_tok` (`yap.l` 32–47), which stores the kind, the text, the line, the column, and a numeric value.

The tokens, in order:

| Line | Text | Rule in `yap.l` | Kind stored | `yylex` returns |
| --- | --- | --- | --- | --- |
| 1 | `lockin` | 66 | `k` | `LOCKIN` |
| 2 | `npc` | 62 | `k` | `NPC` |
| 2 | `initial` | 125–127 | `i` | `NAME` |
| 2 | `fr` | 63 | `k` | `FR` |
| 2 | `'A'` | 96–112 | `c`, value 65 | `CHARACTER` |
| 2 | `periodt` | 65 | `k` | `PERIODT` |
| 3 | `npc` `next` `fr` | same keyword and name rules | | `NPC`, `NAME`, `FR` |
| 3 | `'A'` | 96–112 | `c`, value 65 | `CHARACTER` |
| 3 | `+` | 144 | `o` | the character `+` |
| 3 | `1` | 129–142 | `n`, value 1 | `INTEGER` |
| 3 | `periodt` | 65 | `k` | `PERIODT` |
| 4 | `aura` | 61 | `k` | `AURA` |
| 4 | `code` `fr` `initial` `periodt` | name, keyword, name, keyword | | `NAME`, `FR`, `NAME`, `PERIODT` |
| 5 | `yap` `initial` `periodt` | 64, 125, 65 | | `YAP`, `NAME`, `PERIODT` |
| 6 | `yap` `next` `periodt` | same | | `YAP`, `NAME`, `PERIODT` |
| 7 | `yap` `code` `periodt` | same | | `YAP`, `NAME`, `PERIODT` |
| 8 | `peacout` | 67 | `k` | `PEACOUT` |

Line 98 is the one that turns `'A'` into 65: the matched text is quote, `A`, quote, so `yytext[1]` is `A`, and `(unsigned char)yytext[1]` is 65. Line 112 stores that number on the token.

`yylex` (`yap.l` 183–202) does not scan again. Yacc calls it once per token. Line 186 hands Yacc the next row of `toks[]`. Lines 189–201 translate the stored kind into the token name from `yap.y` lines 58–59.

Keywords are checked before the name pattern. `initial`, `next`, and `code` are not keywords, so they stay names.

## 4. Yacc builds the tree

`parse_program` (`yap.y` 307–315) resets the parser and calls `yyparse`. Bison uses the productions in `yap.y`.

Line 1 matches `program` at lines 67–71. The action on `LOCKIN` sets `saw_lockin` and tells the error reporter that a statement should come next. The action on `PEACOUT` saves the statement list in `program_ast`.

Lines 73–76 build that list from the tail. The first statement is `npc initial`, and its `next` pointer leads to `npc next`, then `aura code`, then the three `yap` statements.

`lockin` and `peacout` do not become statements. They only wrap the list.

### `npc initial fr 'A' periodt`

Production `npc_statement`, `yap.y` lines 98–108.

1. `NPC` sets the expected next piece to a name (line 99).
2. `NAME` is `initial`. Line 100 then expects `periodt`, because `fr` is optional.
3. `initializer` lines 140–142 sees `FR` and parses an expression. The expression is one factor: `CHARACTER` at line 173, `expr_num('C', ...)`. The node kind is `C` and its value is 65.
4. `periodt` lines 154–156 consume `PERIODT`.
5. Lines 102–107 allocate a statement of kind `C`, copy the name `initial`, and attach the character expression.

Kind `C` means npc. Kind `A` means aura. Kind `Y` means yap.

### `npc next fr 'A' + 1 periodt`

The same production, lines 98–108. The expression is no longer a single factor.

1. `factor` line 173 makes a character node for `'A'`.
2. `factor` line 172 makes an integer node for `1`.
3. `term` line 167 returns each of those factors unchanged, because there is no `*` or `/`.
4. `expression` line 159 builds a binary node: left is `'A'`, operator is `+`, right is `1`. `expr_bin` is lines 287–298.

The tree for this line is:

```
statement C, name next
  expression +
    character 'A' = 65
    integer 1
```

### `aura code fr initial periodt`

Production `aura_statement`, `yap.y` lines 85–96. It is the npc production with kind `A`.

The expression is one name. `factor` line 174 calls `expr_name`, which stores kind `I` and the text `initial`. The statement name is `code`.

### Each `yap` line

Production `yap_statement`, `yap.y` lines 111–125.

`print_value` lines 145–151 tries an expression before a string. Each of these lines is a name, so the expression alternative matches. `print_was_string` stays 0. Lines 120–121 store that name expression on a statement of kind `Y`. There is no quoted string, so `has_string` stays 0.

## 5. Codegen picks the instructions

`gen_list` (`codegen.c` 213–215) calls `gen_stmt` once per statement.

`begin_stmt` (`symtab.c` 80–83) runs at the start of each statement and marks every temporary register free again. `R10` can be reused after the line that needed it. This program only needs it once.

### Line 2, `npc initial fr 'A'`

`gen_stmt` lines 274–306 handle both `aura` and `npc`.

1. Line 281 sets `want_char` because the statement kind is `C`.
2. Line 282 calls `find_var` (`symtab.c` 55–59). `initial` is new, so it returns -1.
3. Line 290 calls `alloc_var(name, 1)` (`symtab.c` 36–52). `next_var` is 1, so the register is `R1`, then `next_var` becomes 2. The address is `(1 - 1) * 8 = 0`. `is_char` is 1.
4. Line 292 calls `eval_expr` with destination `R1`.
5. The node kind is `C`, so `codegen.c` lines 137–149 call `load_const`.
6. 65 fits in 16 bits, so `load_const` lines 86–88 call `emit_daddiu(R1, R0, 65, ...)`.
7. `emit_daddiu` lines 24–39 fills one instruction: form `I`, opcode `0x19`, `rt = 1`, `rs = 0`, immediate 65. `emit_ins` lines 13–21 appends it to `code[]`.
8. Line 293 calls `sym_mark_ready` (`symtab.c` 23–27). `initial` may now be read.
9. Lines 294–305 replace that instruction's comment with `initial = 'A'`.

### Line 3, `npc next fr 'A' + 1`

1. `alloc_var` gives `next` register `R2` and address 8. `is_char` is 1.
2. `eval_expr` sees a `+` node. Lines 168–175 match because the right side is the integer 1, the left side is not an integer, and 1 fits in 16 bits.
3. Line 171 calls `as_reg` on `'A'`. `as_reg` lines 115–127 see a character whose value is not 0, so `alloc_temp` (`symtab.c` 69–77) takes `R10`. `load_const` emits `DADDIU R10, R0, #65` with the comment `load 'A'`.
4. Line 172 asks for a destination register. The caller already passed `R2`, so no second temporary is allocated.
5. Line 173 emits `DADDIU R2, R10, #1`. Adding the immediate 1 to 65 is the `+ 1`.
6. `sym_mark_ready` marks `next`.
7. Lines 294–305 rewrite only the last instruction's comment, so it becomes `next = 'A' + 1`. The `R10` load keeps `load 'A'`.

This is not a character-append. Both sides are numbers. 65 + 1 is 66.

### Line 4, `aura code fr initial`

1. Line 281 sets `want_char` to 0 because the kind is `A`.
2. `alloc_var` gives `code` register `R3` and address 16. `is_char` is 0.
3. The expression is the name `initial`. `eval_expr` lines 152–165 call `reg_of`.
4. `reg_of` (`codegen.c` 101–105) calls `find_var` and `sym_ready`. `initial` is `R1` and it is ready.
5. The destination `R3` is not `R1`, so lines 162–163 emit `DADDIU R3, R1, #0`. Adding 0 copies `R1` into `R3`.
6. The comment becomes `code = initial`.

`uses_name` (`yap.y` 430–435) checks the right-hand side before the copy. `initial` is a name, but it is not the name `code`, so the "no value yet" error does not fire.

### Lines 5–7, the three `yap` statements

`gen_stmt` lines 220–256. None of them has a string, and each expression is a name (`kind == 'I'`), so lines 236–253 run.

For `yap initial`:

1. `find_sym` (`symtab.c` 62–66) returns index 0.
2. `syms[0].ready` is true.
3. `emit_ld` (`codegen.c` 68–79) writes an `LD`: opcode `0x37`, `rt` is that symbol's register, `rs` is `R0`, and the immediate is `syms[0].addr`, which is 0. The label text is `initial`, so the listing can print `initial(R0)` instead of `0(R0)`.

`yap next` uses register 2 and address 8. `yap code` uses register 3 and address 16.

`begin_stmt` clears `R10` before each `yap`. No new temporary is allocated, because a name load does not need one.

## 6. Hex, listing, and the printout

`encode_ins` (`encode.c` line 5) packs an I-type word as opcode, then `rs`, then `rt`, then the 16-bit immediate. `DADDIU` uses opcode `0x19`. `LD` uses opcode `0x37`. That is where `64010041` and `DC010000` come from. `compile.c` line 48 stores the word on the instruction.

`build_listing` (`encode.c` 185–206) prints `.data`, then one label per symbol. Line 192 chooses `.byte` when `is_char` is set and `.dword` otherwise. Then it prints `.code` and one instruction per row. `asm_edu` calls `asm_resolved` (`encode.c` 46–97 for `DADDIU`, and the `LD` block after it). An `LD` with `addr_label` filled in prints the name. The numeric offset is still what gets encoded.

`eval_program` (`machine.c` 159–188) does not use those hex words. It walks the same tree:

1. Kind `C` or `A`: `eval_expr` (`machine.c` 112–137) computes the value and stores it in `run_regs[register]`. `initial` becomes 65, `next` becomes 66, `code` becomes 65.
2. Kind `Y`: `expr_is_char` (`yap.y` 437–441) asks `sym_is_char` (`symtab.c` 29–33). `initial` and `next` are npc names, so lines 178–180 store one character, `A` and `B`. `code` is an aura, so line 182 stores the digits `65`.

`json_ok` (`json_out.c` 152–195) writes that into the object the page already knows how to read: `tokens`, `symbols`, `rows`, `listing`, and `run.output`.

## 7. JavaScript draws it

`show` (`main.js` 320–354) keeps the scroll position and, because `ok` is true, fills the panes:

| Pane | Function | What this program shows |
| --- | --- | --- |
| YAP printout | `renderRun`, line 290 | `A`, `B`, `65`, and the three `name = value` chips |
| Flow | `renderFlow`, line 165 | one box for each npc, aura, and yap |
| MIPS64 | line 346, into the element `asm` | the `.data` / `.code` listing |
| Hex | `renderHex`, lines 225–250 | seven rows, PC `0x0000` through `0x0018` |
| Tokens | `renderTokens`, line 196 | the Flex chips, then the three symbol-table rows |

The Bussin match banner stays hidden. `renderHex` lines 248–249 compare the first rows with the ten Bussin ALU words in `BOOK` (`main.js` line 26). This program's first word is `64010041`, not `6401000F`.

Clicking a hex row uses `renderInspect` (`main.js` line 252). The field bits come from `group_bits` (`encode.c` lines 16–31), which the JSON writer already split into opcode, `rs`, `rt`, and immediate for these I-type words.
