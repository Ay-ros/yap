/* Where strings and big numbers sit in .data.
   encode.c prints this. codegen.c LDs from the addresses we pick.
   The printout is not the hex running. eval_program walks the tree
   from yap.y and writes the lines main.js shows under YAP. */
#include "yap.h"

MemRow memrows[MEM_MAX];
int nmem;
int data_cursor;
int64_t wide_val[WIDE_MAX];
int wide_addr[WIDE_MAX];
int nwide;
int yap_slot_on;
int yap_slot_addr;
char yap_slot_label[16];


static int count_decls(Stmt *s) {
  int n = 0;
  for (; s; s = s->next)
    if (s->kind == 'A' || s->kind == 'C') n++;
  return n;
}

static void put_str_label(char *out, size_t cap, int n) {
  char tmp[8];
  int i = 0;
  int k = 0;
  copy_str(out, cap, "str");
  if (n <= 0) n = 1;
  while (n && i < 7) {
    tmp[i++] = (char)('0' + (n % 10));
    n /= 10;
  }
  while (out[k]) k++;
  while (i > 0 && k + 1 < (int)cap) out[k++] = tmp[--i];
  out[k] = 0;
}

static int label_taken(Stmt *prog, const char *label) {
  Stmt *s;
  for (s = prog; s; s = s->next) {
    if ((s->kind == 'A' || s->kind == 'C') && eq(s->name, label)) return 1;
    if (s->kind == 'Y' && s->str_label[0] && eq(s->str_label, label)) return 1;
  }
  return 0;
}

/* compile.c calls this before codegen, so a yap "..." already has
   an address. Names from aura/npc take the first slots, 8 bytes each.
   If someone already used the name str1, we skip to str2. */
void place_strings(Stmt *s) {
  Stmt *head = s;
  int cursor = count_decls(s) * 8;
  data_cursor = cursor;
  for (; s; s = s->next) {
    int raw = 0;
    int size;
    int n;
    char label[16];
    if (s->kind != 'Y' || !s->has_string) continue;
    while (s->text[raw]) raw++;
    raw += 1;
    size = (raw + 7) & ~7;
    label[0] = 0;
    for (n = 1; n < 10000; n++) {
      put_str_label(label, sizeof label, n);
      if (!label_taken(head, label)) break;
    }
    if (n >= 10000) {
      failf(s->line, s->col, "Syntax error: too many strings for a 16-bit address. -700 aura.");
      return;
    }
    copy_str(s->str_label, sizeof s->str_label, label);
    s->str_addr = cursor;
    cursor += size;
    data_cursor = cursor;
    if (cursor > 32767) {
      failf(s->line, s->col, "Syntax error: too many strings for a 16-bit address. -700 aura.");
      return;
    }
  }
}

static void push_mem(int addr, const uint8_t *bytes, int len, const char *label, int line, int col) {
  MemRow *row;
  int i;
  if (nmem >= MEM_MAX || len > 160) {
    failf(line, col, "Syntax error: too many values in the data image. -700 aura.");
    return;
  }
  row = &memrows[nmem++];
  row->addr = addr;
  row->len = len;
  for (i = 0; i < len; i++) row->bytes[i] = bytes[i];
  copy_str(row->label, sizeof row->label, label);
}

static void put_u64(uint8_t *dst, uint64_t v) {
  int i;
  for (i = 0; i < 8; i++) dst[i] = (uint8_t)((v >> (i * 8)) & 0xff);
}

static void wide_label(char *out, size_t cap, int64_t v) {
  char tmp[32];
  int n = 0;
  unsigned long long u;
  int neg = v < 0;
  size_t p = 0;
  if (neg) u = (unsigned long long)(-v);
  else u = (unsigned long long)v;
  if (u == 0) tmp[n++] = '0';
  while (u && n < 30) {
    tmp[n++] = (char)('0' + (u % 10));
    u /= 10;
  }
  if (neg && p + 1 < cap) out[p++] = '-';
  while (n > 0 && p + 1 < cap) out[p++] = tmp[--n];
  out[p] = 0;
}

static int slot_label_taken(Stmt *prog, const char *label) {
  Stmt *s;
  if (label_taken(prog, label)) return 1;
  for (s = prog; s; s = s->next) {
    if ((s->kind == 'A' || s->kind == 'C') && eq(s->name, label)) return 1;
  }
  return 0;
}

/* An expression yap has no name to load. Give it one shared .data
   cell, after the names and strings, so codegen can SD the result
   and then LD it the same way a named yap prints. */
void place_yap_slot(Stmt *s) {
  Stmt *head = s;
  int n;
  yap_slot_on = 0;
  yap_slot_addr = 0;
  yap_slot_label[0] = 0;
  for (; s; s = s->next) {
    if (s->kind == 'Y' && !s->has_string && s->expr && s->expr->kind != 'I') {
      yap_slot_on = 1;
      break;
    }
  }
  if (!yap_slot_on) return;
  copy_str(yap_slot_label, sizeof yap_slot_label, "yapval");
  if (slot_label_taken(head, yap_slot_label)) {
    for (n = 2; n < 10000; n++) {
      char tmp[8];
      int i = 0;
      int k = 6;
      int v = n;
      copy_str(yap_slot_label, sizeof yap_slot_label, "yapval");
      while (v && i < 7) {
        tmp[i++] = (char)('0' + (v % 10));
        v /= 10;
      }
      while (i > 0 && k + 1 < (int)sizeof yap_slot_label) yap_slot_label[k++] = tmp[--i];
      yap_slot_label[k] = 0;
      if (!slot_label_taken(head, yap_slot_label)) break;
    }
  }
  yap_slot_addr = data_cursor;
  data_cursor += 8;
  if (data_cursor > 32767) {
    failf(0, 0, "Syntax error: too many values for a 16-bit address. -700 aura.");
  }
}

/* The memory table. Names first, then strings, then numbers too big for DADDIU.
   push_mem stops if we run out of rows instead of dropping one quietly. */
void build_data(Stmt *program) {
  uint8_t buf[32];
  Stmt *s;
  int w;
  int v;
  nmem = 0;
  for (v = 0; v < nsym; v++) {
    char label[200];
    memset(buf, 0, sizeof buf);
    copy_str(label, sizeof label, syms[v].name);
    {
      size_t L = 0;
      while (label[L]) L++;
      if (syms[v].is_char) copy_str(label + L, sizeof label - L, ": .byte");
      else copy_str(label + L, sizeof label - L, ": .dword");
    }
    push_mem(syms[v].addr, buf, 8, label, 0, 0);
    if (g_failed) return;
  }
  for (s = program; s; s = s->next) {
    uint8_t textb[160];
    int n = 0;
    int size;
    char label[200];
    if (g_failed) return;
    if (s->kind != 'Y' || !s->has_string) continue;
    while (s->text[n] && n < 159) {
      textb[n] = (uint8_t)s->text[n];
      n++;
    }
    textb[n++] = 0;
    size = (n + 7) & ~7;
    while (n < size) textb[n++] = 0;
    copy_str(label, sizeof label, s->str_label);
    {
      size_t L = 0;
      while (label[L]) L++;
      copy_str(label + L, sizeof label - L, ": .asciiz \"");
      L = 0;
      while (label[L]) L++;
      copy_str(label + L, sizeof label - L, s->text);
      L = 0;
      while (label[L]) L++;
      copy_str(label + L, sizeof label - L, "\"");
    }
    push_mem(s->str_addr, textb, size, label, s->line, s->col);
    if (g_failed) return;
  }
  if (yap_slot_on) {
    char label[40];
    memset(buf, 0, sizeof buf);
    copy_str(label, sizeof label, yap_slot_label);
    {
      size_t L = 0;
      while (label[L]) L++;
      copy_str(label + L, sizeof label - L, ": .dword");
    }
    push_mem(yap_slot_addr, buf, 8, label, 0, 0);
    if (g_failed) return;
  }
  for (w = 0; w < nwide; w++) {
    char label[200];
    char num[32];
    memset(buf, 0, sizeof buf);
    put_u64(buf, (uint64_t)wide_val[w]);
    copy_str(label, sizeof label, ".dword ");
    wide_label(num, sizeof num, wide_val[w]);
    {
      size_t n = 0;
      while (label[n]) n++;
      copy_str(label + n, sizeof label - n, num);
    }
    push_mem(wide_addr[w], buf, 8, label, 0, 0);
    if (g_failed) return;
  }
}

/* After the program runs, each name slot holds the last value stored there. */
void fill_var_memory(void) {
  int i;
  int r;
  for (i = 0; i < nsym; i++) {
    for (r = 0; r < nmem; r++) {
      if (memrows[r].addr == syms[i].addr && memrows[r].len == 8) {
        put_u64(memrows[r].bytes, (uint64_t)run_regs[syms[i].reg]);
        break;
      }
    }
  }
}

static int64_t eval_expr(const Expr *e) {
  int64_t left, right;
  int r;
  if (run_failed || !e) return 0;
  if (e->kind == 'N' || e->kind == 'C') return e->value;
  if (e->kind == 'I') {
    r = find_var(e->name);
    if (r < 0) return 0;
    return run_regs[r];
  }
  left = eval_expr(e->left);
  right = eval_expr(e->right);
  if (run_failed) return 0;
  if (e->op == '+') return left + right;
  if (e->op == '-') return left - right;
  if (e->op == '*') return left * right;
  if (e->op == '/') {
    if (right == 0) {
      run_failed = 1;
      run_line = e->line;
      copy_str(run_msg, sizeof run_msg, "Runtime error: division by zero. -1000 aura.");
      return 0;
    }
    return left / right;
  }
  return 0;
}

static void put_num(char *out, size_t cap, long long v) {
  char tmp[32];
  int n = 0;
  int pos = 0;
  unsigned long long u;
  int neg = v < 0;
  if (cap == 0) return;
  if (neg) u = (unsigned long long)(-v);
  else u = (unsigned long long)v;
  if (u == 0) tmp[n++] = '0';
  while (u && n < 30) {
    tmp[n++] = (char)('0' + (u % 10));
    u /= 10;
  }
  if (neg && pos + 1 < (int)cap) out[pos++] = '-';
  while (n > 0 && pos + 1 < (int)cap) out[pos++] = tmp[--n];
  out[pos] = 0;
}

/* The YAP lines on the page. An npc prints the character.
   An aura prints the number. This does not execute the hex. */
void eval_program(Stmt *s) {
  memset(run_regs, 0, sizeof run_regs);
  run_failed = 0;
  run_n = 0;
  run_msg[0] = 0;
  for (; s && !run_failed; s = s->next) {
    if (s->kind == 'A' || s->kind == 'C' || s->kind == '=') {
      if (s->expr) {
        int r = find_var(s->name);
        int64_t v = eval_expr(s->expr);
        if (r >= 0) run_regs[r] = v;
      }
    } else if (s->kind == 'Y' && run_n < OUT_MAX) {
      if (s->has_string) {
        copy_str(run_out[run_n], sizeof run_out[run_n], s->text);
        run_n++;
      } else {
        int64_t v = eval_expr(s->expr);
        if (run_failed) break;
        if (expr_is_char(s->expr)) {
          run_out[run_n][0] = (char)(v & 0xff);
          run_out[run_n][1] = 0;
        } else {
          put_num(run_out[run_n], sizeof run_out[run_n], (long long)v);
        }
        run_n++;
      }
    }
  }
}
