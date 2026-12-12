/* MIPS64 instruction selection for aura assignments. */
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
  in->nlabels = 0;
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

static void emit_ld(int rt, int offset, int line, const char *comment) {
  clear_ins();
  scratch.form = 'I';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, "LD");
  scratch.op = 0x37;
  scratch.rt = rt;
  scratch.rs = 0;
  scratch.imm = offset;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  emit_ins();
}

/* A DADDIU immediate is 16 bits. A larger constant is 8 bytes in memory,
   and LD copies that doubleword into the register. */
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
  emit_ld(dest, data_cursor, line, comment);
  data_cursor += 8;
  nwide++;
}

static void emit_sd(int rt, int offset, int rs, int line, const char *comment) {
  clear_ins();
  scratch.form = 'I';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, "SD");
  scratch.op = 0x3f;
  scratch.rt = rt;
  scratch.rs = rs;
  scratch.imm = offset;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  emit_ins();
}

static void emit_sys(int n, int line, const char *comment) {
  clear_ins();
  scratch.form = 'S';
  copy_str(scratch.mnemonic, sizeof scratch.mnemonic, "SYSCALL");
  scratch.code = n;
  scratch.shamt = n;
  scratch.funct = 0x0c;
  scratch.sysop = 1;
  scratch.line = line;
  copy_str(scratch.comment, sizeof scratch.comment, comment);
  emit_ins();
}

static int reg_of(const Expr *e) {
  int r = find_var(e->name);
  if (r < 0) failf(e->line, e->col, "Syntax error: %s has not been declared. -400 aura.", e->name);
  else if (!sym_ready(e->name)) failf(e->line, e->col, "Syntax error: %s has no value yet. -250 aura.", e->name);
  if (r < 0) return 0;
  return r;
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
    if (dest < 0) d = alloc_temp();
    else d = dest;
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
    long long imm;
    if (node->op == '+') imm = node->right->value;
    else imm = -node->right->value;
    if (fits_imm(node->right->value) && fits_imm(imm)) {
      left = as_reg(node->left, line);
      if (dest < 0) d = alloc_temp();
    else d = dest;
      emit_daddiu(d, left, (int)imm, line, spell, NULL);
      return d;
    }
  }
  if (node->op == '+' && node->left && node->left->kind == 'N' && node->right && node->right->kind != 'N' && fits_imm(node->left->value)) {
    right = as_reg(node->right, line);
    if (dest < 0) d = alloc_temp();
    else d = dest;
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
    if (dest < 0) d = alloc_temp();
    else d = dest;
    emit_r("DSUBU", d, tmp, right, line, spell);
    return d;
  }
  left = as_reg(node->left, line);
  right = as_reg(node->right, line);
      if (dest < 0) d = alloc_temp();
      else d = dest;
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

static void gen_stmt(Stmt *s) {
  char spell[192];
  if (g_failed || !s) return;
  if (s->kind == 'Y') {
    begin_stmt();
    if (s->has_string) {
      char comment[200];
      copy_str(comment, sizeof comment, "yap \"");
      {
        size_t n = 5;
        copy_str(comment + n, sizeof comment - n, s->text);
        n = 0;
        while (comment[n]) n++;
        copy_str(comment + n, sizeof comment - n, "\"");
      }
      emit_daddiu(14, 0, s->str_par, s->line, comment, NULL);
      emit_sys(5, s->line, "sysop print");
      return;
    }
    {
      int as_char = expr_is_char(s->expr);
      int slot;
      if (as_char) slot = 0x1028;
      else slot = 0x1010;
      int r = eval_expr(s->expr, -1, s->line);
      if (g_failed) return;
      if (as_char) emit_daddiu(14, 0, slot, s->line, "point R14 at the npc slot", NULL);
      else emit_daddiu(14, 0, slot, s->line, "point R14 at the print slot", NULL);
      spell_expr(s->expr, spell, sizeof spell);
      {
        char comment[200];
        copy_str(comment, sizeof comment, "store ");
        {
          size_t n = 6;
          copy_str(comment + n, sizeof comment - n, spell);
        }
        emit_sd(r, 8, 14, s->line, comment);
      }
      emit_sys(5, s->line, "sysop print");
    }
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
  }
}
