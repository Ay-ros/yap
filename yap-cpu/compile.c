/* Runs the pipeline and exports yap_compile for the page. */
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
  data_cursor = 0x1038;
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
  index_lines();
  lex_all();
  if (g_failed) {
    json_err();
    return json_buf;
  }
  program = parse_program();
  if (g_failed) {
    json_err();
    return json_buf;
  }
  place_strings(program);
  gen_list(program);
  resolve_labels();
  if (g_failed) {
    json_err();
    return json_buf;
  }
  for (i = 0; i < ncode; i++) code[i].word = encode_ins(&code[i]);
  build_data(program);
  run_machine();
  json_ok(program);
  if (g_failed) {
    json_err();
    return json_buf;
  }
  return json_buf;
}

EXPORT("yap_input")
char *yap_input(void) { return input_buf; }

EXPORT("yap_input_cap")
int yap_input_cap(void) { return INPUT_MAX - 1; }

EXPORT("yap_compile")
char *yap_compile(void) { return compile_input(); }
