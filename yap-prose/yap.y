/* YAP language, Prose-style MIPS: yacc actions append assembly text,
   then emit_binary scans those strings into bits. No CPU.
   Same emit path as The Prose Language prose.y. */
%{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>

extern int line_number;
extern FILE *yyin;
int yylex(void);
void yyerror(const char *s);

struct symbol {
  char *name;
  int is_char;
  int int_val;
};
struct symbol sym[100];
int sym_count = 0;

char code_section[8192] = "";

void emit_code(const char *fmt, ...) {
  va_list args;
  char buf[256];
  va_start(args, fmt);
  vsnprintf(buf, sizeof(buf), fmt, args);
  va_end(args);
  strcat(code_section, buf);
  strcat(code_section, "\n");
}

int find_id(const char *n) {
  int i;
  for (i = 0; i < sym_count; i++)
    if (strcmp(sym[i].name, n) == 0) return i;
  return -1;
}

int add_sym(char *n, int is_char) {
  int idx = find_id(n);
  if (idx >= 0) {
    printf("ERROR: %s is already declared\n", n);
    exit(1);
  }
  if (sym_count >= 100) {
    printf("ERROR: too many names\n");
    exit(1);
  }
  idx = sym_count;
  sym[sym_count].name = n;
  sym[sym_count].is_char = is_char;
  sym[sym_count].int_val = 0;
  sym_count++;
  return idx;
}

int reg_counter = 1;
int new_register(void) {
  if (reg_counter > 3) {
    reg_counter = 1;
    return reg_counter;
  }
  return reg_counter++;
}

void emit_data_section(void) {
  int i;
  printf(".data\n");
  for (i = 0; i < sym_count; i++)
    printf("%s: .dword\n", sym[i].name);
}

void emit_code_section(void) {
  printf("\n.code\n");
  printf("%s", code_section);
}

unsigned int get_var_address(const char *var) {
  int i;
  for (i = 0; i < sym_count; i++)
    if (strcmp(sym[i].name, var) == 0)
      return (unsigned int)(i * 8);
  return 0;
}

void emit_binary(void) {
  char line[256];
  char *next = code_section;

  while (sscanf(next, "%[^\n]\n", line) == 1) {
    unsigned int bin = 0;
    next = strchr(next, '\n');
    if (next) next++;
    else next = "";

    if (strncmp(line, "daddiu", 6) == 0) {
      int rd, imm;
      sscanf(line, "daddiu r%d, r0, #%d", &rd, &imm);
      bin = 0x24000000 | (rd << 16) | (imm & 0xFFFF);
    } else if (strncmp(line, "sd", 2) == 0) {
      int rd;
      char var[50];
      sscanf(line, "sd r%d, %[^'(]'(r0)", &rd, var);
      bin = 0xF8000000 | (rd << 16) | (get_var_address(var) & 0xFFFF);
    } else if (strncmp(line, "ld", 2) == 0) {
      int rd;
      char var[50];
      sscanf(line, "ld r%d, %[^'(]'(r0)", &rd, var);
      bin = 0xF4000000 | (rd << 16) | (get_var_address(var) & 0xFFFF);
    } else if (strncmp(line, "daddu", 5) == 0) {
      int rd, rs, rt;
      sscanf(line, "daddu r%d, r%d, r%d", &rd, &rs, &rt);
      bin = 0x00000021 | (rs << 21) | (rt << 16) | (rd << 11);
    } else if (strncmp(line, "dsubu", 5) == 0) {
      int rd, rs, rt;
      sscanf(line, "dsubu r%d, r%d, r%d", &rd, &rs, &rt);
      bin = 0x00000023 | (rs << 21) | (rt << 16) | (rd << 11);
    } else if (strncmp(line, "dmult", 5) == 0) {
      int rs, rt;
      sscanf(line, "dmult r%d, r%d", &rs, &rt);
      bin = 0x00000018 | (rs << 21) | (rt << 16);
    } else if (strncmp(line, "ddiv", 4) == 0) {
      int rs, rt;
      sscanf(line, "ddiv r%d, r%d", &rs, &rt);
      bin = 0x0000001A | (rs << 21) | (rt << 16);
    } else if (strncmp(line, "mflo", 4) == 0) {
      int rd;
      sscanf(line, "mflo r%d", &rd);
      bin = 0x00001012 | (rd << 11);
    } else {
      continue;
    }

    {
      int i;
      for (i = 31; i >= 0; i--) printf("%d", (bin >> i) & 1);
      printf(" | %08X\n", bin);
    }
  }
}

void store_name(char *name, int val, int reg) {
  int idx = find_id(name);
  if (idx < 0) {
    printf("ERROR: undeclared variable %s\n", name);
    exit(1);
  }
  sym[idx].int_val = val;
  emit_code("sd r%d, %s(r0)", reg, name);
}
%}

%union {
  int ival;
  char *sval;
  struct {
    int val;
    int reg;
    int is_char;
  } expr;
}

%token LOCKIN PEACOUT AURA NPC FR YAP PERIODT SEMI
%token <sval> NAME STRING
%token <ival> NUMBER CHARACTER
%token PLUS MINUS MULT DIV LPAREN RPAREN

%type <expr> expression term factor
%type <sval> aura_name npc_name assign_name

%left PLUS MINUS
%left MULT DIV

%%

program
  : LOCKIN statement_list PEACOUT
  ;

statement_list
  : /* empty */
  | statement_list statement
  ;

statement
  : aura_statement
  | npc_statement
  | yap_statement
  | assignment_statement
  | SEMI { yyerror("lines end with periodt, not a semicolon"); }
  ;

aura_statement
  : AURA aura_name PERIODT {
      add_sym($2, 0);
    }
  | AURA aura_name FR expression PERIODT {
      add_sym($2, 0);
      store_name($2, $4.val, $4.reg);
    }
  ;

aura_name
  : NAME { $$ = $1; }
  ;

npc_statement
  : NPC npc_name PERIODT {
      add_sym($2, 1);
    }
  | NPC npc_name FR expression PERIODT {
      add_sym($2, 1);
      store_name($2, $4.val, $4.reg);
    }
  ;

npc_name
  : NAME { $$ = $1; }
  ;

assignment_statement
  : assign_name FR expression PERIODT {
      store_name($1, $3.val, $3.reg);
    }
  ;

assign_name
  : NAME { $$ = $1; }
  ;

yap_statement
  : YAP STRING PERIODT {
      printf("%s\n", $2);
    }
  | YAP expression PERIODT {
      if ($2.is_char) printf("%c\n", $2.val & 0xff);
      else printf("%d\n", $2.val);
    }
  ;

expression
  : expression PLUS term {
      $$.val = $1.val + $3.val;
      $$.is_char = 0;
      $$.reg = new_register();
      emit_code("daddu r%d, r%d, r%d", $$.reg, $1.reg, $3.reg);
    }
  | expression MINUS term {
      $$.val = $1.val - $3.val;
      $$.is_char = 0;
      $$.reg = new_register();
      emit_code("dsubu r%d, r%d, r%d", $$.reg, $1.reg, $3.reg);
    }
  | term { $$ = $1; }
  ;

term
  : term MULT factor {
      $$.val = $1.val * $3.val;
      $$.is_char = 0;
      $$.reg = new_register();
      emit_code("dmult r%d, r%d", $1.reg, $3.reg);
      emit_code("mflo r%d", $$.reg);
    }
  | term DIV factor {
      $$.is_char = 0;
      if ($3.val == 0) {
        printf("ERROR: division by zero\n");
        exit(1);
      }
      $$.val = $1.val / $3.val;
      $$.reg = new_register();
      emit_code("ddiv r%d, r%d", $1.reg, $3.reg);
      emit_code("mflo r%d", $$.reg);
    }
  | factor { $$ = $1; }
  ;

factor
  : LPAREN expression RPAREN { $$ = $2; }
  | NUMBER {
      $$.val = $1;
      $$.is_char = 0;
      $$.reg = new_register();
      emit_code("daddiu r%d, r0, #%d", $$.reg, $1);
    }
  | CHARACTER {
      $$.val = $1;
      $$.is_char = 1;
      $$.reg = new_register();
      emit_code("daddiu r%d, r0, #%d", $$.reg, $1);
    }
  | NAME {
      int idx = find_id($1);
      if (idx < 0) {
        printf("ERROR: undeclared variable %s\n", $1);
        exit(1);
      }
      $$.val = sym[idx].int_val;
      $$.is_char = sym[idx].is_char;
      $$.reg = new_register();
      emit_code("ld r%d, %s(r0)", $$.reg, $1);
    }
  ;

%%

int main(int argc, char **argv) {
  if (argc >= 2) {
    yyin = fopen(argv[1], "r");
    if (!yyin) {
      perror("Cannot open file");
      return 1;
    }
  } else {
    yyin = stdin;
  }

  printf("=== PARSER ===\n");
  yyparse();

  printf("\n=== EDU-MIPS64 ===\n");
  emit_data_section();
  emit_code_section();

  printf("\n=== BINARY ===\n");
  emit_binary();
  return 0;
}

void yyerror(const char *s) {
  printf("Syntax error at line %d: %s\n", line_number, s);
  exit(1);
}
