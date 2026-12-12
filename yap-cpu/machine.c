/* Builds the print data and runs the encoded MIPS64 words. */
#include "yap.h"

MemRow memrows[MEM_MAX];
int nmem;
int data_cursor;
int64_t wide_val[WIDE_MAX];
int wide_addr[WIDE_MAX];
int nwide;

static int any_yap(Stmt *s) {
  for (; s; s = s->next)
    if (s->kind == 'Y') return 1;
  return 0;
}

void place_strings(Stmt *s) {
  int cursor = 0x1038;
  data_cursor = cursor;
  for (; s; s = s->next) {
    int raw = 0;
    int size;
    if (s->kind != 'Y' || !s->has_string) continue;
    while (s->text[raw]) raw++;
    raw += 1;
    size = (raw + 7) & ~7;
    s->str_addr = cursor;
    s->str_par = cursor + size;
    cursor = s->str_par + 16;
    data_cursor = cursor;
    if (s->str_par > 32767) {
      failf(s->line, s->col, "Syntax error: too many strings for a 16-bit address. -700 aura.");
      return;
    }
  }
}

static void push_mem(int addr, const uint8_t *bytes, int len, const char *label) {
  MemRow *row;
  int i;
  if (nmem >= MEM_MAX || len > 160) return;
  row = &memrows[nmem++];
  row->addr = addr;
  row->len = len;
  for (i = 0; i < len; i++) row->bytes[i] = bytes[i];
  copy_str(row->label, sizeof row->label, label);
}

static void put_u64(uint8_t *dst, uint64_t v) {
  int i;
  for (i = 0; i < 8; i++) dst[i] = (uint8_t)((v >> ((7 - i) * 8)) & 0xff);
}

static int any_char_print(Stmt *s) {
  for (; s; s = s->next)
    if (s->kind == 'Y' && !s->has_string && expr_is_char(s->expr)) return 1;
  return 0;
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

void build_data(Stmt *program) {
  uint8_t buf[32];
  Stmt *s;
  int w;
  nmem = 0;
  for (w = 0; w < nwide; w++) {
    char label[80];
    memset(buf, 0, sizeof buf);
    put_u64(buf, (uint64_t)wide_val[w]);
    wide_label(label, sizeof label, wide_val[w]);
    push_mem(wide_addr[w], buf, 8, label);
  }
  if (!any_yap(program)) return;
  memset(buf, 0, sizeof buf);
  buf[0] = '%';
  buf[1] = 'd';
  buf[2] = '\n';
  push_mem(0x1000, buf, 8, "fmt_d   \"%d\\n\"");
  memset(buf, 0, sizeof buf);
  buf[0] = '%';
  buf[1] = 's';
  buf[2] = '\n';
  push_mem(0x1008, buf, 8, "fmt_s   \"%s\\n\"");
  memset(buf, 0, sizeof buf);
  put_u64(buf, 0x1000);
  push_mem(0x1010, buf, 16, "par     pointer to fmt_d, then the integer");
  if (any_char_print(program)) {
    memset(buf, 0, sizeof buf);
    buf[0] = '%';
    buf[1] = 'c';
    buf[2] = '\n';
    push_mem(0x1020, buf, 8, "fmt_c   \"%c\\n\"");
    memset(buf, 0, sizeof buf);
    put_u64(buf, 0x1020);
    push_mem(0x1028, buf, 16, "npc par  pointer to fmt_c, then the character");
  }
  for (s = program; s; s = s->next) {
    uint8_t textb[160];
    int n = 0;
    int size;
    char label[80];
    if (s->kind != 'Y' || !s->has_string) continue;
    while (s->text[n] && n < 150) {
      textb[n] = (uint8_t)s->text[n];
      n++;
    }
    textb[n++] = 0;
    size = (n + 7) & ~7;
    while (n < size) textb[n++] = 0;
    copy_str(label, sizeof label, "\"");
    {
      size_t L = 1;
      copy_str(label + L, sizeof label - L, s->text);
      L = 0;
      while (label[L]) L++;
      copy_str(label + L, sizeof label - L, "\"");
    }
    push_mem(s->str_addr, textb, size, label);
    memset(buf, 0, sizeof buf);
    put_u64(buf, 0x1008);
    put_u64(buf + 8, (uint64_t)s->str_addr);
    push_mem(s->str_par, buf, 16, "string print arguments");
  }
}

static int read_u64(const uint8_t *ram, int addr, uint64_t *out) {
  int i;
  uint64_t v = 0;
  if (addr < 0 || addr + 8 > 65536) return 0;
  for (i = 0; i < 8; i++) v = (v << 8) | ram[addr + i];
  *out = v;
  return 1;
}

static int64_t reg_value(const int64_t *reg, int r) {
  if (r == 0) return 0;
  else return reg[r];
}

void run_machine(void) {
  uint8_t ram[65536];
  int64_t reg[32];
  int i;
  int pc = 0;
  int end = ncode * 4;
  memset(ram, 0, sizeof ram);
  memset(reg, 0, sizeof reg);
  run_failed = 0;
  run_n = 0;
  run_msg[0] = 0;
  for (i = 0; i < nmem; i++) {
    int b;
    if (memrows[i].addr < 0 || memrows[i].addr + memrows[i].len > 65536) continue;
    for (b = 0; b < memrows[i].len; b++) ram[memrows[i].addr + b] = memrows[i].bytes[b];
  }

#define RGET(r) reg_value(reg, r)
#define RSET(r, v) do { if ((r) != 0) reg[r] = (int64_t)(v); } while (0)

  while (pc >= 0 && pc < end) {
    uint32_t word = code[pc >> 2].word;
    int op = (int)((word >> 26) & 63);
    int rs = (int)((word >> 21) & 31);
    int rt = (int)((word >> 16) & 31);
    int rd = (int)((word >> 11) & 31);
    int shamt = (int)((word >> 6) & 31);
    int funct = (int)(word & 63);
    int imm = (int)(word & 0xffff);
    if (imm & 0x8000) imm -= 0x10000;
    if (op == 0 && funct == 0x0c && shamt == 0) break;
    if (op == 0 && funct == 0x0c && shamt == 5) {
      int base = (int)RGET(14);
      uint64_t fmt_ptr = 0;
      uint64_t arg = 0;
      char fmt[32];
      int fn = 0;
      int k;
      int has_s = 0;
      int has_c = 0;
      if (!read_u64(ram, base, &fmt_ptr) || !read_u64(ram, base + 8, &arg)) {
        run_failed = 1;
        run_line = code[pc >> 2].line;
        copy_str(run_msg, sizeof run_msg, "Runtime error: print address is outside memory. -1000 aura.");
        break;
      }
      while (fmt_ptr < 65536 && ram[fmt_ptr] && fn < 30) fmt[fn++] = (char)ram[fmt_ptr++];
      fmt[fn] = 0;
      for (k = 0; fmt[k]; k++) {
        if (fmt[k] == '%' && fmt[k + 1] == 's') has_s = 1;
        if (fmt[k] == '%' && fmt[k + 1] == 'c') has_c = 1;
      }
      if (run_n < OUT_MAX) {
        if (has_c) {
          run_out[run_n][0] = (char)(arg & 0xff);
          run_out[run_n][1] = 0;
        } else if (has_s) {
          int p = (int)arg;
          int n = 0;
          while (p >= 0 && p < 65536 && ram[p] && n < 120) run_out[run_n][n++] = (char)ram[p++];
          run_out[run_n][n] = 0;
        } else {
          long long v = (long long)arg;
          char tmp[32];
          int n = 0;
          int pos = 0;
          unsigned long long u;
          int neg = v < 0;
          if (neg) u = (unsigned long long)(-v);
          else u = (unsigned long long)v;
          if (u == 0) tmp[n++] = '0';
          while (u && n < 30) {
            tmp[n++] = (char)('0' + (u % 10));
            u /= 10;
          }
          if (neg) run_out[run_n][pos++] = '-';
          while (n > 0) run_out[run_n][pos++] = tmp[--n];
          run_out[run_n][pos] = 0;
        }
        run_n++;
      }
    } else if (op == 0 && funct == 0x2d) {
      RSET(rd, RGET(rs) + RGET(rt));
    } else if (op == 0 && funct == 0x2f) {
      RSET(rd, RGET(rs) - RGET(rt));
    } else if (op == 0 && funct == 0x1c) {
      RSET(rd, RGET(rs) * RGET(rt));
    } else if (op == 0 && funct == 0x1e) {
      if (RGET(rt) == 0) {
        run_failed = 1;
        run_line = code[pc >> 2].line;
        copy_str(run_msg, sizeof run_msg, "Runtime error: division by zero. -1000 aura.");
        break;
      }
      RSET(rd, RGET(rs) / RGET(rt));
    } else if (op == 0x37) {
      int addr = (int)(RGET(rs) + imm);
      uint64_t raw = 0;
      if (!read_u64(ram, addr, &raw)) {
        run_failed = 1;
        run_line = code[pc >> 2].line;
        copy_str(run_msg, sizeof run_msg, "Runtime error: load address is outside memory. -1000 aura.");
        break;
      }
      RSET(rt, (int64_t)raw);
    } else if (op == 0x19) {
      RSET(rt, RGET(rs) + imm);
    } else if (op == 0x3f) {
      int addr = (int)(RGET(rs) + imm);
      uint64_t raw = (uint64_t)RGET(rt);
      if (addr < 0 || addr + 8 > 65536) {
        run_failed = 1;
        run_line = code[pc >> 2].line;
        copy_str(run_msg, sizeof run_msg, "Runtime error: store address is outside memory. -1000 aura.");
        break;
      }
      for (i = 0; i < 8; i++) ram[addr + i] = (uint8_t)((raw >> ((7 - i) * 8)) & 0xff);
    } else {
      run_failed = 1;
      run_line = code[pc >> 2].line;
      copy_str(run_msg, sizeof run_msg, "Runtime error: unknown opcode while running the hex. -1000 aura.");
      break;
    }
    pc += 4;
  }
  for (i = 0; i < 32; i++) run_regs[i] = reg[i];
#undef RGET
#undef RSET
}
