/* Symbol table. Each aura name is stored with the register that holds it. */
#include "yap.h"

Sym syms[SYM_MAX];
int nsym;
int next_var;
int temp_used[32];

static int var_has_reg(int r) {
  int i;
  for (i = 0; i < nsym; i++)
    if (syms[i].reg == r) return 1;
  return 0;
}

int sym_ready(const char *name) {
  int i;
  for (i = 0; i < nsym; i++)
    if (eq(syms[i].name, name)) return syms[i].ready;
  return 0;
}

void sym_mark_ready(const char *name) {
  int i;
  for (i = 0; i < nsym; i++)
    if (eq(syms[i].name, name)) syms[i].ready = 1;
}

int sym_is_char(const char *name) {
  int i;
  for (i = 0; i < nsym; i++)
    if (eq(syms[i].name, name)) return syms[i].is_char;
  return 0;
}

int alloc_var(const char *name, int is_char) {
  int r;
  if (next_var == 14) next_var++;
  if (next_var > 31) {
    failf(0, 0, "Syntax error: too many names. registers are full, and R14 stays with yap. -1000 aura.");
    return 0;
  }
  r = next_var++;
  if (nsym >= SYM_MAX) {
    failf(0, 0, "Syntax error: too many names. -1000 aura.");
    return 0;
  }
  copy_str(syms[nsym].name, sizeof syms[nsym].name, name);
  syms[nsym].reg = r;
  syms[nsym].is_char = is_char;
  nsym++;
  return r;
}

int find_var(const char *name) {
  int i;
  for (i = 0; i < nsym; i++)
    if (eq(syms[i].name, name)) return syms[i].reg;
  return -1;
}

int alloc_temp(void) {
  int r;
  if (next_var > 10) r = next_var;
  else r = 10;
  while (r <= 31 && (r == 14 || var_has_reg(r) || temp_used[r])) r++;
  if (r > 31) {
    failf(0, 0, "Syntax error: expression is too deep for the registers. -600 aura.");
    return 0;
  }
  temp_used[r] = 1;
  return r;
}

void begin_stmt(void) {
  int i;
  for (i = 0; i < 32; i++) temp_used[i] = 0;
}
