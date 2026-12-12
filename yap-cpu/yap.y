/* Yacc grammar for YAP. bison -y -d writes y.tab.c and y.tab.h.
     The productions match the CFG: lockin / peacout, optional fr,
     assignment, left-recursive expression and term, no unary minus. */
%{
#include "yap.h"

static Stmt *program_ast;
static int saw_lockin;
static int saw_peacout;
static int yacc_expect;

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

yap_statement
  : YAP { yacc_expect = EXP_EXPR; }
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

print_value
  : STRING {
      $$ = expr_num('S', $1);
      if ($$) copy_str($$->name, sizeof $$->name, $1->lexeme);
    }
  | expression { $$ = $1; }
  ;

periodt
  : PERIODT
  ;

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

factor
  : '(' { yacc_expect = EXP_EXPR; } expression { yacc_expect = EXP_RPAREN; } ')' { $$ = $3; }
  | INTEGER { $$ = expr_num('N', $1); }
  | CHARACTER { $$ = expr_num('C', $1); }
  | NAME { $$ = expr_name($1); }
  ;

%%

static Tok dummy_tok;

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

Stmt *parse_program(void) {
  program_ast = NULL;
  saw_lockin = 0;
  saw_peacout = 0;
  yacc_expect = EXP_LOCKIN;
  tp = 0;
  yyparse();
  return program_ast;
}

static int prec(char op) {
  if (op == '*' || op == '/') return 2;
  else return 1;
}

void spell_expr(const Expr *e, char *out, size_t cap);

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

void spell_expr(const Expr *e, char *out, size_t cap) {
  char left[256], right[256], num[32];
  if (!e) {
    copy_str(out, cap, "");
    return;
  }
  if (e->kind == 'S') {
    copy_str(out, cap, e->name);
    return;
  }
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
  if (e->kind == 'I') {
    copy_str(out, cap, e->name);
    return;
  }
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
  if (e->kind == 'U') return uses_name(e->inner, name);
  return uses_name(e->left, name) || uses_name(e->right, name);
}

int expr_is_char(const Expr *e) {
  if (!e) return 0;
  if (e->kind == 'C') return 1;
  if (e->kind == 'I') return sym_is_char(e->name);
  return 0;
}
