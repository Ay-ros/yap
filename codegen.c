/* Turns the tree from yap.y into the instruction list encode.c packs.
   Opcodes are the course codebook: DADDIU 0x19, LD 0x37, SD 0x3F.
   The page does not run these. machine.c computes the printout
   by walking the same tree. */
#include "yap.h"

Ins code[INS_MAX];
int ncode;

static void emit_ins(void);

static Ins scratch;

static void clear_ins(void) { memset(&scratch, 0, sizeof scratch); }

static void emit_ins(void) {
  Ins *in;
  if (g_failed) return;
  if (ncode >= INS_MAX) {
    failf(0, 0, "Syntax error: the program is too long. -1000 aura.");
    return;
  }
  in = &code[ncode++];
  *in = scratch;
}

static void emit_daddiu(int rt, int rs, int imm, int line, const char *comment, const char *addr) {
  if (!fits_imm(imm)) {
    failf(line, 0, "Syntax error: immediate %d does not fit in 16 bits (DADDIU). -800 aura.", imm);
    return;
  }
  clear_ins();
  scratch.form = 'I';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, "DADDIU");
  scratch.op = 0x19;
  scratch.rt = rt;
  scratch.rs = rs;
  scratch.imm = imm;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  if (addr) copy_str(scratch.addr_label, sizeof scratch.addr_label, addr);
  emit_ins();
}

static void emit_r(const char *mn, int rd, int rs, int rt, int line, const char *comment) {
  clear_ins();
  scratch.form = 'R';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, mn);
  scratch.rd = rd;
  scratch.rs = rs;
  scratch.rt = rt;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  scratch.op = 0;
  if (eq(mn, "DADDU")) {
    scratch.funct = 0x2d;
    scratch.shamt = 0;
  } else if (eq(mn, "DSUBU")) {
    scratch.funct = 0x2f;
    scratch.shamt = 0;
  } else if (eq(mn, "DMUL")) {
    scratch.funct = 0x1c;
    scratch.shamt = 2;
  } else if (eq(mn, "DDIV")) {
    scratch.funct = 0x1e;
    scratch.shamt = 2;
  }
  emit_ins();
}

/* Store the register into the name's .data slot. Without this,
   the later LD in a yap would read zeros. encode.c prints the label. */
static void emit_sd(int rt, int offset, int line, const char *comment, const char *label) {
  if (!fits_imm(offset)) {
    failf(line, 0, "Syntax error: immediate %d does not fit in 16 bits (SD). -800 aura.", offset);
    return;
  }
  clear_ins();
  scratch.form = 'I';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, "SD");
  scratch.op = 0x3F;
  scratch.rt = rt;
  scratch.rs = 0;
  scratch.imm = offset;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  if (label) copy_str(scratch.addr_label, sizeof scratch.addr_label, label);
  emit_ins();
}

/* Called at the end of every aura, npc, and assignment in gen_stmt.
   find_sym is symtab.c. The address was fixed when the name was allocated. */
static void store_var(const char *name, int reg, int line) {
  int idx;
  char comment[80];
  if (g_failed) return;
  idx = find_sym(name);
  if (idx < 0) return;
  copy_str(comment, sizeof comment, "store ");
  {
    size_t n = 6;
    copy_str(comment + n, sizeof comment - n, name);
  }
  emit_sd(reg, syms[idx].addr, line, comment, name);
}

static void emit_ld(int rt, int offset, int line, const char *comment, const char *label) {
  clear_ins();
  scratch.form = 'I';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, "LD");
  scratch.op = 0x37;
  scratch.rt = rt;
  scratch.rs = 0;
  scratch.imm = offset;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  if (label) copy_str(scratch.addr_label, sizeof scratch.addr_label, label);
  emit_ins();
}

/* DADDIU only holds -32768..32767. A bigger number goes in the data
   area machine.c started after the names, and we LD it from there. */
static void load_const(int dest, int64_t value, int line, const char *comment) {
  if (g_failed) return;
  if (fits_imm(value)) {
    emit_daddiu(dest, 0, (int)value, line, comment, NULL);
    return;
  }
  if (nwide >= WIDE_MAX || data_cursor > 32760) {
    failf(line, 0, "Syntax error: too many wide numbers for a 16-bit address. -700 aura.");
    return;
  }
  wide_val[nwide] = value;
  wide_addr[nwide] = data_cursor;
  emit_ld(dest, data_cursor, line, comment, NULL);
  data_cursor += 8;
  nwide++;
}

static int reg_of(const Expr *e) {
  int r = find_var(e->name);
  if (r < 0) failf(e->line, e->col, "Syntax error: %s has not been declared. -400 aura.", e->name);
  else if (!sym_ready(e->name)) failf(e->line, e->col, "Syntax error: %s has no value yet. -250 aura.", e->name);
  return r < 0 ? 0 : r;
}

static int as_reg(Expr *node, int line);
static int eval_expr(Expr *node, int dest, int line);

static int as_reg(Expr *node, int line) {
  int t;
  char comment[64];
  if (!node) return 0;
  if (node->kind == 'N' || node->kind == 'C') {
    if (node->value == 0) return 0;
    t = alloc_temp();
    copy_str(comment, sizeof comment, "load ");
    {
      char num[32];
      spell_expr(node, num, sizeof num);
      size_t n = 0;
      while (comment[n]) n++;
      copy_str(comment + n, sizeof comment - n, num);
    }
    load_const(t, node->value, line, comment);
    return t;
  }
  if (node->kind == 'I') return reg_of(node);
  return eval_expr(node, -1, line);
}

static int eval_expr(Expr *node, int dest, int line) {
  int d, left, right, tmp;
  char spell[192];
  if (g_failed || !node) return 0;
  if (node->kind == 'N' || node->kind == 'C') {
    d = dest < 0 ? alloc_temp() : dest;
    {
      char comment[64];
      char num[32];
      spell_expr(node, num, sizeof num);
      copy_str(comment, sizeof comment, "load ");
      {
        size_t n = 5;
        copy_str(comment + n, sizeof comment - n, num);
      }
      load_const(d, node->value, line, comment);
    }
    return d;
  }
  if (node->kind == 'I') {
    int r = reg_of(node);
    if (g_failed) return 0;
    if (dest >= 0 && dest != r) {
      char comment[80];
      copy_str(comment, sizeof comment, "copy ");
      {
        size_t n = 5;
        copy_str(comment + n, sizeof comment - n, node->name);
      }
      emit_daddiu(dest, r, 0, line, comment, NULL);
      return dest;
    }
    return r;
  }
  spell_expr(node, spell, sizeof spell);
  if ((node->op == '+' || node->op == '-') && node->right && node->right->kind == 'N' && node->left && node->left->kind != 'N') {
    long long imm = node->op == '+' ? node->right->value : -node->right->value;
    if (fits_imm(node->right->value) && fits_imm(imm)) {
      left = as_reg(node->left, line);
      d = dest < 0 ? alloc_temp() : dest;
      emit_daddiu(d, left, (int)imm, line, spell, NULL);
      return d;
    }
  }
  if (node->op == '+' && node->left && node->left->kind == 'N' && node->right && node->right->kind != 'N' && fits_imm(node->left->value)) {
    right = as_reg(node->right, line);
    d = dest < 0 ? alloc_temp() : dest;
    emit_daddiu(d, right, (int)node->left->value, line, spell, NULL);
    return d;
  }
  if (node->op == '-' && node->left && node->left->kind == 'N' && fits_imm(node->left->value)) {
    right = as_reg(node->right, line);
    tmp = alloc_temp();
    {
      char comment[64];
      char num[32];
      spell_expr(node->left, num, sizeof num);
      copy_str(comment, sizeof comment, "load ");
      {
        size_t n = 5;
        copy_str(comment + n, sizeof comment - n, num);
      }
      emit_daddiu(tmp, 0, (int)node->left->value, line, comment, NULL);
    }
    d = dest < 0 ? alloc_temp() : dest;
    emit_r("DSUBU", d, tmp, right, line, spell);
    return d;
  }
  left = as_reg(node->left, line);
  right = as_reg(node->right, line);
  d = dest < 0 ? alloc_temp() : dest;
  if (node->op == '+') emit_r("DADDU", d, left, right, line, spell);
  else if (node->op == '-') emit_r("DSUBU", d, left, right, line, spell);
  else if (node->op == '*') emit_r("DMUL", d, left, right, line, spell);
  else emit_r("DDIV", d, left, right, line, spell);
  return d;
}

static void gen_stmt(Stmt *s);

void gen_list(Stmt *s) {
  for (; s; s = s->next) gen_stmt(s);
}

/* One statement from yap.y.
   'Y' is yap: a string or a name becomes LD, other math just runs.
   '=' is a later assignment. 'A' and 'C' are aura and npc.
   Each of those stores with SD so a later yap can load the value. */
static void gen_stmt(Stmt *s) {
  char spell[192];
  if (g_failed || !s) return;
  if (s->kind == 'Y') {
    begin_stmt();
    if (s->has_string) {
      int t = alloc_temp();
      char comment[200];
      copy_str(comment, sizeof comment, "yap \"");
      {
        size_t n = 5;
        copy_str(comment + n, sizeof comment - n, s->text);
        n = 0;
        while (comment[n]) n++;
        copy_str(comment + n, sizeof comment - n, "\"");
      }
      emit_ld(t, s->str_addr, s->line, comment, s->str_label[0] ? s->str_label : NULL);
      return;
    }
    if (s->expr && s->expr->kind == 'I') {
      int idx = find_sym(s->expr->name);
      char comment[80];
      if (idx < 0) {
        failf(s->expr->line, s->expr->col, "Syntax error: %s has not been declared. -400 aura.", s->expr->name);
        return;
      }
      if (!syms[idx].ready) {
        failf(s->expr->line, s->expr->col, "Syntax error: %s has no value yet. -250 aura.", s->expr->name);
        return;
      }
      copy_str(comment, sizeof comment, "yap ");
      {
        size_t n = 4;
        copy_str(comment + n, sizeof comment - n, s->expr->name);
      }
      emit_ld(syms[idx].reg, syms[idx].addr, s->line, comment, s->expr->name);
      return;
    }
    if (s->expr) eval_expr(s->expr, -1, s->line);
    return;
  }
  if (s->kind == '=') {
    int dest;
    begin_stmt();
    dest = find_var(s->name);
    if (dest < 0) {
      failf(s->line, s->col, "Syntax error: %s has not been declared. -400 aura.", s->name);
      return;
    }
    if (!sym_ready(s->name) && uses_name(s->expr, s->name)) {
      failf(s->line, s->col, "Syntax error: %s has no value yet. -250 aura.", s->name);
      return;
    }
    eval_expr(s->expr, dest, s->line);
    if (!g_failed) sym_mark_ready(s->name);
    store_var(s->name, dest, s->line);
    return;
  }
  if (s->kind != 'A' && s->kind != 'C') {
    failf(s->line, s->col, "Syntax error: expected aura, npc, yap, or a name. -400 aura.");
    return;
  }
  {
    int dest, want_char;
    begin_stmt();
    want_char = s->kind == 'C';
    if (find_var(s->name) >= 0) {
      failf(s->line, s->col, "Syntax error: %s is already declared. -500 aura.", s->name);
      return;
    }
    if (s->expr && uses_name(s->expr, s->name)) {
      failf(s->line, s->col, "Syntax error: %s has no value yet. -250 aura.", s->name);
      return;
    }
    dest = alloc_var(s->name, want_char);
    if (!s->expr || g_failed) return;
    eval_expr(s->expr, dest, s->line);
    if (!g_failed) sym_mark_ready(s->name);
    if (ncode > 0 && code[ncode - 1].line == s->line && s->expr) {
      spell_expr(s->expr, spell, sizeof spell);
      copy_str(code[ncode - 1].comment, sizeof code[ncode - 1].comment, s->name);
      {
        size_t n = 0;
        while (code[ncode - 1].comment[n]) n++;
        copy_str(code[ncode - 1].comment + n, sizeof code[ncode - 1].comment - n, " = ");
        n = 0;
        while (code[ncode - 1].comment[n]) n++;
        copy_str(code[ncode - 1].comment + n, sizeof code[ncode - 1].comment - n, spell);
      }
    }
    store_var(s->name, dest, s->line);
  }
}
