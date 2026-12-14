/* Everybody includes this. The files split the work like this:
     util.c      strings, errors, arena, JSON writer, source lines
     yap.l       Flex lexer. flex writes lex.yy.c
     yap.y       Yacc grammar. bison writes y.tab.c and y.tab.h
     symtab.c    symbol table (name to register)
     codegen.c   MIPS64 instruction selection
     encode.c    hex encoding, instruction listing
     machine.c   data image; yap print values from the tree
     json_out.c  JSON the page displays
     compile.c   pipeline the page calls
     main.c      yap.exe and the self-test

     bison --defines=y.tab.h -o y.tab.c yap.y
     flex -o lex.yy.c yap.l
     gcc -std=c11 -O2 -o yap.exe util.c lex.yy.c y.tab.c symtab.c codegen.c encode.c machine.c json_out.c compile.c main.c
     yap.exe --test
     node build_wasm.js
*/

#ifndef YAP_H
#define YAP_H

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef YAP_FREESTANDING
void *memcpy(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
void *memmove(void *dst, const void *src, size_t n);
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

/* Only the browser build uses this. build_wasm.js turns it on.
   On yap.exe the macro is empty, so the page functions stay local. */
#ifdef __wasm__
#define EXPORT(name) __attribute__((used, export_name(name)))
#else
#define EXPORT(name)
#endif

enum { INPUT_MAX = 65536, JSON_MAX = 512 * 1024, ARENA_MAX = 256 * 1024 };
enum { TOK_MAX = 4096, INS_MAX = 2048, SYM_MAX = 32, MSG_MAX = 64, OUT_MAX = 256, NAME_MAX = 63 };

typedef struct Expr Expr;
struct Expr {
  char kind; /* I id, N int, C character, S string, B bin */
  char op;
  int line, col;
  int64_t value;
  char name[160];
  Expr *left;
  Expr *right;
};

typedef struct Stmt Stmt;
struct Stmt {
  char kind; /* A aura, Y yap */
  int line, col;
  char name[NAME_MAX + 1];
  char text[160];
  int has_string;
  int str_addr;
  char str_label[16];
  Expr *expr;
  Stmt *next;
};

typedef struct {
  char kind; /* k i n s c o p ; e */
  char lexeme[160];
  int64_t value;
  int line, col;
} Tok;

typedef struct {
  char form;
  char mnemonic[12];
  int rd, rs, rt;
  int imm;
  int shamt, funct, op;
  int line;
  char addr_label[NAME_MAX + 1];
  uint32_t word;
} Ins;

typedef struct {
  char name[NAME_MAX + 1];
  int reg;
  int addr;
  int is_char;
  int ready;
} Sym;

typedef struct {
  int addr;
  uint8_t bytes[160];
  int len;
  char label[200];
} MemRow;

extern char input_buf[INPUT_MAX];
extern char json_buf[JSON_MAX];
extern size_t json_len;
extern size_t arena_used;

extern int g_failed;
extern int g_line;
extern int g_col;
extern char g_msg[256];

extern int run_failed;
extern int run_line;
extern char run_msg[256];
extern char run_out[OUT_MAX][160];
extern int run_n;
extern int64_t run_regs[32];

extern int line_off[4096];
extern int line_count;

extern Tok toks[TOK_MAX];
extern int ntok;
extern int tp;

extern Ins code[INS_MAX];
extern int ncode;

extern Sym syms[SYM_MAX];
extern int nsym;
extern int next_var;
extern int temp_used[32];

enum { MEM_MAX = 128, WIDE_MAX = 64 };

extern MemRow memrows[MEM_MAX];
extern int nmem;
extern int data_cursor;
extern int64_t wide_val[WIDE_MAX];
extern int wide_addr[WIDE_MAX];
extern int nwide;
extern int yap_slot_on;
extern int yap_slot_addr;
extern char yap_slot_label[16];

void copy_str(char *dst, size_t cap, const char *src);
int eq(const char *a, const char *b);
int starts(const char *s, const char *prefix);
void failf(int line, int col, const char *fmt, ...);
void *arena_alloc(size_t n);
void jb_raw(const char *s);
void jb_ch(char c);
void jb_json(const char *s);
void jb_ll(long long v);
void index_lines(void);
void line_text(int line, char *out, size_t cap);
int fits_imm(long long n);

void lex_all(void);
void yap_flex_reset(void);

Stmt *parse_program(void);
int uses_name(const Expr *e, const char *name);
int expr_is_char(const Expr *e);

int alloc_var(const char *name, int is_char);
int find_var(const char *name);
int find_sym(const char *name);
int sym_is_char(const char *name);
int sym_ready(const char *name);
void sym_mark_ready(const char *name);
int alloc_temp(void);
void begin_stmt(void);

void gen_list(Stmt *s);

uint32_t encode_ins(const Ins *in);
void hex8(uint32_t w, char *out);
void group_bits(uint32_t word, int is_i, char parts[6][17], int *nparts);
void reg_txt(int r, char *out);
void asm_resolved(const Ins *in, char *out, size_t cap);
void asm_edu(const Ins *in, char *out, size_t cap);
void build_listing(void);
extern char listing_buf[65536];

void place_strings(Stmt *program);
void place_yap_slot(Stmt *program);
void build_data(Stmt *program);
void fill_var_memory(void);
void eval_program(Stmt *program);

void json_ok(Stmt *program);
void json_err(void);
void reset_all(void);
char *compile_input(void);

char *yap_input(void);
int yap_input_cap(void);
char *yap_compile(void);

#endif
