/* Scanner. flex turns this file into lex.yy.c.
   Job is small: chop the text box into words and drop them in toks[].
   Order is yap.y's problem. Registers are symtab.c's problem, and that
   only happens later when codegen.c sees an aura or an npc.
   compile.c calls lex_all(). Bison calls yylex() at the bottom. */
%{
#include "yap.h"
#include "y.tab.h"

Tok toks[TOK_MAX];
int ntok;
int tp;

static int cur_line = 1;
static int cur_col = 1;
static int tok_line = 1;
static int tok_col = 1;

static void mark_token(void) {
  int i;
  tok_line = cur_line;
  tok_col = cur_col;
  for (i = 0; i < yyleng; i++) {
    if (yytext[i] == '\n') {
      cur_line++;
      cur_col = 1;
    } else {
      cur_col++;
    }
  }
}

/* One row of toks[]. kind is a single letter so yylex() can turn it
   into the token names yap.y asked for (NAME, INTEGER, ...). */
static int push_tok(char kind, int64_t value) {
  Tok *t;
  if (g_failed) return 1;
  if (ntok >= TOK_MAX - 1) {
    failf(tok_line, tok_col, "Syntax error: the yap is too long. -1000 aura.");
    return 1;
  }
  t = &toks[ntok++];
  memset(t, 0, sizeof *t);
  t->kind = kind;
  t->line = tok_line;
  t->col = tok_col;
  t->value = value;
  copy_str(t->lexeme, sizeof t->lexeme, yytext);
  return 0;
}

#define YY_DECL int yylex_scan(void)
#define YY_USER_ACTION mark_token();
%}

%option noyywrap nounput noinput batch never-interactive nodefault nounistd

%%

[ \t\r]+          { /* spaces, and the // lines below, never become tokens */ }
\n                ;
"//"[^\n]*        ;

"aura"            { /* above the name rule, or yap.y never sees the keyword */
                    if (push_tok('k', 0)) return 0; }
"npc"             { if (push_tok('k', 0)) return 0; }
"fr"              { if (push_tok('k', 0)) return 0; }
"yap"             { if (push_tok('k', 0)) return 0; }
"periodt"         { if (push_tok('k', 0)) return 0; }
"lockin"          { if (push_tok('k', 0)) return 0; }
"peacout"         { if (push_tok('k', 0)) return 0; }

\"[^\"\n]*\"      { /* quotes are stripped. yap.y only allows this on yap, not in + */
                    char body[160];
                    int n = yyleng - 2;
                    int i;
                    if (n > 159) {
                      failf(tok_line, tok_col, "Syntax error: string is too long. -700 aura.");
                      return 0;
                    }
                    for (i = 0; i < n; i++) body[i] = yytext[i + 1];
                    body[n] = 0;
                    if (g_failed) return 0;
                    if (ntok >= TOK_MAX - 1) {
                      failf(tok_line, tok_col, "Syntax error: the yap is too long. -1000 aura.");
                      return 0;
                    }
                    {
                      Tok *t = &toks[ntok++];
                      memset(t, 0, sizeof *t);
                      t->kind = 's';
                      t->line = tok_line;
                      t->col = tok_col;
                      copy_str(t->lexeme, sizeof t->lexeme, body);
                    }
                  }

\"[^\"\n]*        {
                    failf(tok_line, tok_col, "Syntax error: string is missing its closing quote. -400 aura.");
                    return 0;
                  }

'([^'\n\\]|\\.)'  { /* 'A' is 65. codegen.c loads that with DADDIU */
                    int code = 0;
                    if (yyleng == 3 && yytext[1] != '\\') code = (unsigned char)yytext[1];
                    else if (yyleng == 4 && yytext[1] == '\\') {
                      char esc = yytext[2];
                      if (esc == 'n') code = '\n';
                      else if (esc == 't') code = '\t';
                      else if (esc == '\\' || esc == '\'' || esc == '"') code = (unsigned char)esc;
                      else {
                        failf(tok_line, tok_col, "Syntax error: unknown character escape. -150 aura.");
                        return 0;
                      }
                    } else {
                      failf(tok_line, tok_col, "Syntax error: quotes hold one character. -300 aura.");
                      return 0;
                    }
                    if (push_tok('c', code)) return 0;
                  }

'[^'\n]*'         {
                    failf(tok_line, tok_col, "Syntax error: quotes hold one character. -300 aura.");
                    return 0;
                  }

'[^'\n]*          {
                    failf(tok_line, tok_col, "Syntax error: character is missing its closing quote. -400 aura.");
                    return 0;
                  }

[A-Za-z_][A-Za-z0-9_]* { /* NAME_MAX in yap.h also fits the SD/LD label in codegen.c */
                    if (yyleng > NAME_MAX) {
                      failf(tok_line, tok_col, "Syntax error: name is too long. -700 aura.");
                      return 0;
                    }
                    if (push_tok('i', 0)) return 0;
                  }

[0-9]+            {
                    uint64_t acc = 0;
                    int i;
                    for (i = 0; i < yyleng; i++) {
                      int digit = yytext[i] - '0';
                      if (acc > (uint64_t)INT64_MAX / 10 ||
                          acc * 10 + (unsigned)digit > (uint64_t)INT64_MAX) {
                        failf(tok_line, tok_col, "Syntax error: integer is too big. -800 aura.");
                        return 0;
                      }
                      acc = acc * 10 + (unsigned)digit;
                    }
                    if (push_tok('n', (int64_t)acc)) return 0;
                  }

"+"               { if (push_tok('o', 0)) return 0; }
"-"               { if (push_tok('o', 0)) return 0; }
"*"               { if (push_tok('o', 0)) return 0; }
"/"               { if (push_tok('o', 0)) return 0; }
"("               { if (push_tok('p', 0)) return 0; }
")"               { if (push_tok('p', 0)) return 0; }
";"               { if (push_tok(';', 0)) return 0; }

.                 {
                    failf(tok_line, tok_col, "Syntax error: unexpected '%s'. -100 aura.", yytext);
                    return 0;
                  }

%%

/* compile.c calls this once. It walks input_buf and fills toks[].
   The extra 'e' token at the end is how yylex() tells bison "that's all". */
void lex_all(void) {
  YY_BUFFER_STATE buf;
  cur_line = 1;
  cur_col = 1;
  ntok = 0;
  tp = 0;
#ifdef YAP_FREESTANDING
  /* wasm only. The page compiles more than once in the same memory.
     Need to throw out Flex's old buffer or the next run reads garbage.
     The desktop yap.exe starts fresh every time, so it skips this. */
  yylex_destroy();
  yap_flex_reset();
#endif
  buf = yy_scan_string(input_buf);
  yylex_scan();
  yy_delete_buffer(buf);
  if (!g_failed && ntok < TOK_MAX) {
    Tok *t = &toks[ntok++];
    memset(t, 0, sizeof *t);
    t->kind = 'e';
    t->line = cur_line;
    t->col = cur_col;
  }
}

/* Bison calls this. We already scanned, so this just hands over
   the next row of toks[] as LOCKIN, NAME, INTEGER, and the rest. */
int yylex(void) {
  Tok *t;
  if (tp >= ntok) return 0;
  t = &toks[tp++];
  yylval.tok = t;
  if (t->kind == 'e') return 0;
  if (t->kind == 'i') return NAME;
  if (t->kind == 'n') return INTEGER;
  if (t->kind == 'c') return CHARACTER;
  if (t->kind == 's') return STRING;
  if (t->kind == ';') return ';';
  if (t->kind == 'o' || t->kind == 'p') return (unsigned char)t->lexeme[0];
  if (eq(t->lexeme, "lockin")) return LOCKIN;
  if (eq(t->lexeme, "peacout")) return PEACOUT;
  if (eq(t->lexeme, "aura")) return AURA;
  if (eq(t->lexeme, "npc")) return NPC;
  if (eq(t->lexeme, "fr")) return FR;
  if (eq(t->lexeme, "yap")) return YAP;
  if (eq(t->lexeme, "periodt")) return PERIODT;
  return 0;
}
