/* Grammar. bison turns this into y.tab.c.
   The words come from yap.l. This file only checks the order and
   builds the tree. codegen.c walks that tree and picks MIPS instructions.
   Same shape as the course CFG, except factor has no unary minus.
     bison --defines=y.tab.h -o y.tab.c yap.y

     <program>              → lockin <statement_list> peacout
     <statement_list>       → <statement> <statement_list> | ε
     <statement>            → <aura_statement> | <npc_statement>
                            | <yap_statement> | <assignment_statement>
     <aura_statement>       → aura <name> <initializer> periodt
     <npc_statement>        → npc <name> <initializer> periodt
     <initializer>          → fr <expression> | ε
     <assignment_statement> → <name> fr <expression> periodt
     <yap_statement>        → yap <print_value> periodt
     <print_value>          → <expression> | <string>
     <expression>           → <expression> + <term> | <expression> - <term> | <term>
     <term>                 → <term> * <factor> | <term> / <factor> | <factor>
     <factor>               → ( <expression> ) | <integer> | <character> | <name>

     Strings are only the direct value of yap, not part of + - * /.
     Integer tokens have no sign. There is no - <factor>. */
%{
#include "yap.h"

static Stmt *program_ast;
static int saw_lockin;
static int saw_peacout;
static int yacc_expect;
static int print_was_string;

enum {
  EXP_LOCKIN = 0,
  EXP_STMT,
  EXP_NAME_AURA,
  EXP_NAME_NPC,
  EXP_FR,
  EXP_PERIODT,
  EXP_EXPR,
  EXP_FACTOR,
  EXP_RPAREN,
  EXP_PEACOUT
};

static Stmt *stmt_new(char kind, const Tok *at);
static Expr *expr_num(char kind, const Tok *at);
static Expr *expr_name(const Tok *at);
static Expr *expr_bin(Expr *left, char op, Expr *right);
static Stmt *stmt_join(Stmt *head, Stmt *rest);

int yylex(void);
void yyerror(const char *msg);
%}

%union {
  Stmt *stmt;
  Expr *expr;
  Tok *tok;
}

%token <tok> LOCKIN PEACOUT AURA NPC FR YAP PERIODT
%token <tok> NAME INTEGER CHARACTER STRING

%type <stmt> program statement_list statement
%type <stmt> aura_statement npc_statement yap_statement assignment_statement
%type <expr> initializer expression term factor print_value

%%

/* lockin ... peacout is the wrapper. Those two words are not statements.
   The list in the middle is what compile.c hands to codegen.c. */
program
  : LOCKIN { saw_lockin = 1; yacc_expect = EXP_STMT; }
    statement_list
    PEACOUT { saw_peacout = 1; yacc_expect = EXP_PEACOUT; program_ast = $3; }
  ;

statement_list
  : /* empty */ { $$ = NULL; }
  | statement statement_list { $$ = stmt_join($1, $2); }
  ;

statement
  : aura_statement { yacc_expect = EXP_STMT; $$ = $1; }
  | npc_statement { yacc_expect = EXP_STMT; $$ = $1; }
  | yap_statement { yacc_expect = EXP_STMT; $$ = $1; }
  | assignment_statement { yacc_expect = EXP_STMT; $$ = $1; }
  ;

/* Kind 'A'. codegen.c gives it the next register and an SD.
   fr is optional here, so "aura score periodt" is legal. */
aura_statement
  : AURA { yacc_expect = EXP_NAME_AURA; }
    NAME { yacc_expect = EXP_PERIODT; }
    initializer
    periodt {
      $$ = stmt_new('A', $1);
      if ($$) {
        copy_str($$->name, sizeof $$->name, $3->lexeme);
        $$->expr = $5;
      }
    }
  ;

/* Kind 'C', same shape as aura. is_char gets set in symtab.c
   so machine.c prints 'A' instead of 65. */
npc_statement
  : NPC { yacc_expect = EXP_NAME_NPC; }
    NAME { yacc_expect = EXP_PERIODT; }
    initializer
    periodt {
      $$ = stmt_new('C', $1);
      if ($$) {
        copy_str($$->name, sizeof $$->name, $3->lexeme);
        $$->expr = $5;
      }
    }
  ;

/* Kind 'Y'. A string is stored on the statement for machine.c.
   Anything else stays an expression for codegen.c to load. */
yap_statement
  : YAP { yacc_expect = EXP_EXPR; print_was_string = 0; }
    print_value { yacc_expect = EXP_PERIODT; }
    periodt {
      $$ = stmt_new('Y', $1);
      if ($$) {
        if ($3 && $3->kind == 'S') {
          $$->has_string = 1;
          copy_str($$->text, sizeof $$->text, $3->name);
        } else {
          $$->expr = $3;
        }
      }
    }
  ;

/* score fr 20 periodt. The name has to already exist.
   codegen.c checks that, not this file. */
assignment_statement
  : NAME { yacc_expect = EXP_FR; }
    FR { yacc_expect = EXP_EXPR; }
    expression { yacc_expect = EXP_PERIODT; }
    periodt {
      $$ = stmt_new('=', $1);
      if ($$) {
        copy_str($$->name, sizeof $$->name, $1->lexeme);
        $$->expr = $5;
      }
    }
  ;

initializer
  : /* empty */ { $$ = NULL; }
  | FR { yacc_expect = EXP_EXPR; } expression { yacc_expect = EXP_PERIODT; $$ = $3; }
  ;

/* Try a normal expression first. The string alternative is only
   for yap "hello". If someone writes yap "hi" + score, yyerror
   uses print_was_string to say strings don't go in arithmetic. */
print_value
  : expression { print_was_string = 0; $$ = $1; }
  | STRING {
      print_was_string = 1;
      $$ = expr_num('S', $1);
      if ($$) copy_str($$->name, sizeof $$->name, $1->lexeme);
    }
  ;

periodt
  : PERIODT
  ;

/* + and - sit under * and /, because a term is one * / group.
   codegen.c turns these nodes into DADDU, DSUBU, DMUL, DDIV. */
expression
  : expression '+' term { $$ = expr_bin($1, '+', $3); }
  | expression '-' term { $$ = expr_bin($1, '-', $3); }
  | term { $$ = $1; }
  ;

term
  : term '*' factor { $$ = expr_bin($1, '*', $3); }
  | term '/' factor { $$ = expr_bin($1, '/', $3); }
  | factor { $$ = $1; }
  ;

/* No "minus factor" here. That's the unary minus we left out.
   A character is just its code, so 'A' is the number 65. */
factor
  : '(' { yacc_expect = EXP_EXPR; } expression { yacc_expect = EXP_RPAREN; } ')' { $$ = $3; }
  | INTEGER { $$ = expr_num('N', $1); }
  | CHARACTER { $$ = expr_num('C', $1); }
  | NAME { $$ = expr_name($1); }
  ;

%%

static Tok dummy_tok;

/* Return the last token read for error reporting, or use the last saved token
   (or dummy_tok if none exist). */
static Tok *err_tok(void) {
  if (tp > 0 && tp <= ntok) return &toks[tp - 1];
  if (ntok > 0) return &toks[ntok - 1];
  dummy_tok.line = 1;
  dummy_tok.col = 1;
  dummy_tok.kind = 'e';
  dummy_tok.lexeme[0] = 0;
  return &dummy_tok;
}

void yyerror(const char *msg) {
  Tok *t = err_tok();
  (void)msg;
  if (g_failed) return;
  if (t->kind == ';') {
    failf(t->line, t->col, "Syntax error: lines end with periodt, not a semicolon. -1000 aura.");
    return;
  }
  if (!saw_lockin) {
    failf(t->line, t->col, "Syntax error: expected lockin. -1000 aura.");
    return;
  }
  if (saw_peacout) {
    failf(t->line, t->col, "Syntax error: expected peacout to end the program. -400 aura.");
    return;
  }
  if (yacc_expect == EXP_PERIODT) {
    if (print_was_string && t->kind == 'o') {
      failf(t->line, t->col, "Syntax error: strings are only the direct value of yap. -1000 aura.");
      return;
    }
    failf(t->line, t->col, "Syntax error: expected periodt. -1000 aura.");
    return;
  }
  if (yacc_expect == EXP_RPAREN) {
    failf(t->line, t->col, "Syntax error: expected ')'. -200 aura.");
    return;
  }
  if (yacc_expect == EXP_FR) {
    failf(t->line, t->col, "Syntax error: expected 'fr'. -200 aura.");
    return;
  }
  if (yacc_expect == EXP_NAME_AURA) {
    failf(t->line, t->col, "Syntax error: expected a name after aura. -200 aura.");
    return;
  }
  if (yacc_expect == EXP_NAME_NPC) {
    failf(t->line, t->col, "Syntax error: expected a name after npc. -200 aura.");
    return;
  }
  if (yacc_expect == EXP_FACTOR || yacc_expect == EXP_EXPR) {
    if (t->kind == 'o' && t->lexeme[0] == '-') {
      failf(t->line, t->col, "Syntax error: unary minus is not allowed. -200 aura.");
      return;
    }
    if (t->kind == 's') {
      failf(t->line, t->col, "Syntax error: strings are only the direct value of yap. -1000 aura.");
      return;
    }
    if (t->kind == 'k') failf(t->line, t->col, "Syntax error: '%s' is a keyword, not a name. -150 aura.", t->lexeme);
    else if (t->kind == 'e' || !t->lexeme[0]) failf(t->line, t->col, "Syntax error: expected a value. -200 aura.");
    else failf(t->line, t->col, "Syntax error: expected a name, a number, or '('. -200 aura.");
    return;
  }
  if (yacc_expect == EXP_PEACOUT || t->kind == 'e' || !t->lexeme[0]) {
    failf(t->line, t->col, "Syntax error: expected peacout. -1000 aura.");
    return;
  }
  failf(t->line, t->col, "Syntax error: expected aura, npc, yap, or a name. -400 aura.");
}

static Stmt *stmt_new(char kind, const Tok *at) {
  Stmt *s = (Stmt *)arena_alloc(sizeof *s);
  if (!s) return NULL;
  s->kind = kind;
  if (at) {
    s->line = at->line;
    s->col = at->col;
  }
  return s;
}

static Expr *expr_num(char kind, const Tok *at) {
  Expr *e = (Expr *)arena_alloc(sizeof *e);
  if (!e) return NULL;
  e->kind = kind;
  if (at) {
    e->value = at->value;
    e->line = at->line;
    e->col = at->col;
  }
  return e;
}

static Expr *expr_name(const Tok *at) {
  Expr *e = (Expr *)arena_alloc(sizeof *e);
  if (!e) return NULL;
  e->kind = 'I';
  if (at) {
    copy_str(e->name, sizeof e->name, at->lexeme);
    e->line = at->line;
    e->col = at->col;
  }
  return e;
}

static Expr *expr_bin(Expr *left, char op, Expr *right) {
  Expr *e = (Expr *)arena_alloc(sizeof *e);
  if (!e) return NULL;
  e->kind = 'B';
  e->op = op;
  e->left = left;
  e->right = right;
  if (left) {
    e->line = left->line;
    e->col = left->col;
  }
  return e;
}

static Stmt *stmt_join(Stmt *head, Stmt *rest) {
  if (!head) return rest;
  head->next = rest;
  return head;
}

/* compile.c calls this after yap.l has filled toks[].
   yyparse walks the grammar above and leaves the tree in program_ast. */
Stmt *parse_program(void) {
  program_ast = NULL;
  saw_lockin = 0;
  saw_peacout = 0;
  print_was_string = 0;
  yacc_expect = EXP_LOCKIN;
  tp = 0;
  yyparse();
  return program_ast;
}

/* * and / sit above + and -, same as term versus expression up above.
   spell_side looks at this when it decides a side needs parentheses. */
static int prec(char op) { return (op == '*' || op == '/') ? 2 : 1; }

void spell_expr(const Expr *e, char *out, size_t cap);

/* One side of a + - * /. A number, name, or character is written as-is.
   A nested operation gets parentheses when reading it straight through
   would group it the wrong way:
   - a looser child, like (a + b) * c
   - the right child at the same level, so a - (b - c) stays different
     from (a - b) - c
   - the left child too, when the parent itself is - or /, so a chain
     shows the left grouping: (a - b) - c
   + and * leave a left chain alone, so a + b + c stays flat.
   json_out.c and codegen.c call spell_expr, and that calls this. */
static void spell_side(const Expr *child, char parent, int is_right, char *out, size_t cap) {
  char inner[256];
  int tighter, same, wrap;
  if (!child || child->kind != 'B') {
    spell_expr(child, out, cap);
    return;
  }
  tighter = prec(child->op) > prec(parent);
  same = prec(child->op) == prec(parent);
  wrap = !tighter && (is_right || !same || parent == '-' || parent == '/');
  spell_expr(child, inner, sizeof inner);
  if (wrap) {
    copy_str(out, cap, "(");
    {
      size_t n = 0;
      while (out[n]) n++;
      copy_str(out + n, cap - n, inner);
      n = 0;
      while (out[n]) n++;
      copy_str(out + n, cap - n, ")");
    }
  } else {
    copy_str(out, cap, inner);
  }
}

/* Walk one expression node and write the text the page shows.
   json_out.c uses it for the flow-chart titles. codegen.c uses the
   same text in the instruction comments. Kind comes from the grammar:
   S string, N number, C character, I name, and anything else is a
   binary + - * / built by expr_bin. */
void spell_expr(const Expr *e, char *out, size_t cap) {
  char left[256], right[256], num[32];
  if (!e) {
    copy_str(out, cap, "");
    return;
  }
  /* The quotes were already removed in yap.l. Callers that want them
     back, like a yap "hello" title in json_out.c, add them themselves. */
  if (e->kind == 'S') {
    copy_str(out, cap, e->name);
    return;
  }
  /* Digits come off the value backwards, into tmp, then get copied
     back in order. A source number is never negative (no unary minus),
     but a computed value can be, so the minus is handled here. */
  if (e->kind == 'N') {
    long long v = e->value;
    int n = 0;
    unsigned long long u;
    int neg = v < 0;
    char tmp[32];
    if (neg) u = (unsigned long long)(-v);
    else u = (unsigned long long)v;
    if (u == 0) tmp[n++] = '0';
    while (u && n < 30) {
      tmp[n++] = (char)('0' + (u % 10));
      u /= 10;
    }
    if (neg) {
      num[0] = '-';
      {
        int k = 1;
        while (n > 0) num[k++] = tmp[--n];
        num[k] = 0;
      }
    } else {
      int k = 0;
      while (n > 0) num[k++] = tmp[--n];
      num[k] = 0;
    }
    copy_str(out, cap, num);
    return;
  }
  /* 'A' was stored as 65. Put the quotes back, and the escapes yap.l
     accepted: newline, tab, backslash, and a quote. */
  if (e->kind == 'C') {
    unsigned char c = (unsigned char)e->value;
    char shown[8];
    int n = 0;
    shown[n++] = '\'';
    if (c == '\n') {
      shown[n++] = '\\';
      shown[n++] = 'n';
    } else if (c == '\t') {
      shown[n++] = '\\';
      shown[n++] = 't';
    } else if (c == '\\' || c == '\'') {
      shown[n++] = '\\';
      shown[n++] = (char)c;
    } else {
      shown[n++] = (char)c;
    }
    shown[n++] = '\'';
    shown[n] = 0;
    copy_str(out, cap, shown);
    return;
  }
  /* A variable. The name is the whole text. */
  if (e->kind == 'I') {
    copy_str(out, cap, e->name);
    return;
  }
  /* Left, then " op ", then right. spell_side adds parentheses
     only on the side that needs them. */
  spell_side(e->left, e->op, 0, left, sizeof left);
  spell_side(e->right, e->op, 1, right, sizeof right);
  copy_str(out, cap, left);
  {
    size_t n = 0;
    char op[4];
    while (out[n]) n++;
    op[0] = ' ';
    op[1] = e->op;
    op[2] = ' ';
    op[3] = 0;
    copy_str(out + n, cap - n, op);
    n = 0;
    while (out[n]) n++;
    copy_str(out + n, cap - n, right);
  }
}

int uses_name(const Expr *e, const char *name) {
  if (!e) return 0;
  if (e->kind == 'I') return eq(e->name, name);
  if (e->kind == 'N' || e->kind == 'C' || e->kind == 'S') return 0;
  return uses_name(e->left, name) || uses_name(e->right, name);
}

int expr_is_char(const Expr *e) {
  if (!e) return 0;
  if (e->kind == 'C') return 1;
  if (e->kind == 'I') return sym_is_char(e->name);
  return 0;
}
