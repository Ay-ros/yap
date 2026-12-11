/* Flex scanner for YAP, Prose-style: yylex returns tokens to yacc. */
%{
#include "yap.tab.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int line_number = 1;

static char *copy_text(const char *s) {
  size_t n = strlen(s);
  char *p = (char *)malloc(n + 1);
  if (!p) { fprintf(stderr, "out of memory\n"); exit(1); }
  memcpy(p, s, n + 1);
  return p;
}
%}

%option noyywrap nounput noinput

%%

[ \t]+          ;
\r\n            { line_number++; }
\n              { line_number++; }
\r              { line_number++; }
"//"[^\n]*      ;

"lockin"        { return LOCKIN; }
"peacout"       { return PEACOUT; }
"aura"          { return AURA; }
"npc"           { return NPC; }
"fr"            { return FR; }
"yap"           { return YAP; }
"periodt"       { return PERIODT; }

[A-Za-z_][A-Za-z0-9_]* {
                  yylval.sval = copy_text(yytext);
                  return NAME;
                }

[0-9]+          {
                  yylval.ival = atoi(yytext);
                  return NUMBER;
                }

\"[^\"\n]*\"    {
                  int n = yyleng - 2;
                  char *s = (char *)malloc((size_t)n + 1);
                  if (!s) { fprintf(stderr, "out of memory\n"); exit(1); }
                  memcpy(s, yytext + 1, (size_t)n);
                  s[n] = 0;
                  yylval.sval = s;
                  return STRING;
                }

\"[^\"\n]*      {
                  printf("Lexical error: string is missing its closing quote at line %d\n", line_number);
                  exit(1);
                }

'([^'\n\\]|\\.)' {
                  int code = 0;
                  if (yyleng == 3 && yytext[1] != '\\') code = (unsigned char)yytext[1];
                  else if (yyleng == 4 && yytext[1] == '\\') {
                    char esc = yytext[2];
                    if (esc == 'n') code = '\n';
                    else if (esc == 't') code = '\t';
                    else if (esc == '\\' || esc == '\'' || esc == '"') code = (unsigned char)esc;
                    else {
                      printf("Lexical error: unknown character escape at line %d\n", line_number);
                      exit(1);
                    }
                  } else {
                    printf("Lexical error: quotes hold one character at line %d\n", line_number);
                    exit(1);
                  }
                  yylval.ival = code;
                  return CHARACTER;
                }

'[^'\n]*'       {
                  printf("Lexical error: quotes hold one character at line %d\n", line_number);
                  exit(1);
                }

'[^'\n]*        {
                  printf("Lexical error: character is missing its closing quote at line %d\n", line_number);
                  exit(1);
                }

"+"             { return PLUS; }
"-"             { return MINUS; }
"*"             { return MULT; }
"/"             { return DIV; }
"("             { return LPAREN; }
")"             { return RPAREN; }
";"             { return SEMI; }

.               {
                  printf("Lexical error: unexpected character '%s' at line %d\n", yytext, line_number);
                  exit(1);
                }

%%
