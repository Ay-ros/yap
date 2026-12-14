/* The order of a compile. The page and yap.exe both end up here. */
#include "yap.h"

void reset_all(void) {
  g_failed = 0;
  g_line = 0;
  g_col = 0;
  g_msg[0] = 0;
  arena_used = 0;
  json_len = 0;
  json_buf[0] = 0;
  ntok = 0;
  tp = 0;
  ncode = 0;
  nsym = 0;
  next_var = 1;
  nmem = 0;
  nwide = 0;
  data_cursor = 0;
  run_failed = 0;
  run_n = 0;
  memset(temp_used, 0, sizeof temp_used);
  memset(code, 0, sizeof code);
  memset(syms, 0, sizeof syms);
}

char *compile_input(void) {
  Stmt *program;
  int i;
  reset_all();
  index_lines();          /* util.c, so an error can name a line */
  lex_all();              /* yap.l fills toks[] */
  if (g_failed) {
    json_err();
    return json_buf;
  }
  program = parse_program(); /* yap.y builds the tree */
  if (g_failed) {
    json_err();
    return json_buf;
  }
  place_strings(program); /* machine.c, string slots after the names */
  place_yap_slot(program); /* one .data cell so an expression yap can LD */
  gen_list(program);      /* codegen.c picks the instructions */
  if (g_failed) {
    json_err();
    return json_buf;
  }
  for (i = 0; i < ncode; i++) code[i].word = encode_ins(&code[i]); /* encode.c */
  build_data(program);    /* machine.c memory table */
  build_listing();        /* encode.c, the .data / .code text */
  eval_program(program);  /* machine.c printout, not the hex */
  fill_var_memory();      /* name slots show the values left in memory */
  json_ok(program);       /* json_out.c, what main.js draws */
  if (g_failed) {
    json_err();
    return json_buf;
  }
  return json_buf;
}

/* These three are the only C functions the page can see.
   build_wasm.js exports the same names. yap_embed.js calls them.
   yap.exe ignores them and goes through main.c. */

/* Where the text box gets copied. See the compile() function in yap_embed.js. */
EXPORT("yap_input")
char *yap_input(void) { return input_buf; }

/* Room for that text. We keep one byte so the page can write the ending 0. */
EXPORT("yap_input_cap")
int yap_input_cap(void) { return INPUT_MAX - 1; }

/* What main.js actually calls. Comes back as the JSON json_out.c wrote. */
EXPORT("yap_compile")
char *yap_compile(void) { return compile_input(); }
