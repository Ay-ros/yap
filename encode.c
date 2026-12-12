/* codegen.c filled the instruction list. This file turns each one
   into the 8 hex digits main.js shows, and writes the .data / .code
   text the MIPS tab copies. It does not run the words. */
#include "yap.h"

/* I-type is DADDIU, LD, SD. R-type is DADDU, DSUBU, DMUL, DDIV.
   compile.c stores the result on the instruction as .word. */
uint32_t encode_ins(const Ins *in) {
  if (in->form == 'I') return ((uint32_t)in->op << 26) | ((uint32_t)in->rs << 21) | ((uint32_t)in->rt << 16) | ((uint32_t)in->imm & 0xffffu);
  return ((uint32_t)in->rs << 21) | ((uint32_t)in->rt << 16) | ((uint32_t)in->rd << 11) | ((uint32_t)in->shamt << 6) | (uint32_t)in->funct;
}

void hex8(uint32_t w, char *out) {
  const char *digits = "0123456789ABCDEF";
  int i;
  for (i = 7; i >= 0; i--) out[7 - i] = digits[(w >> (i * 4)) & 15];
  out[8] = 0;
}

void group_bits(uint32_t word, int is_i, char parts[6][17], int *nparts) {
  char bits[33];
  int cuts_i[4] = {6, 5, 5, 16};
  int cuts_r[6] = {6, 5, 5, 5, 5, 6};
  int *cuts;
  int n;
  int i, at = 0;
  if (is_i) {
    cuts = cuts_i;
    n = 4;
  } else {
    cuts = cuts_r;
    n = 6;
  }
  for (i = 31; i >= 0; i--) {
    if ((word >> i) & 1) bits[31 - i] = '1';
    else bits[31 - i] = '0';
  }
  bits[32] = 0;
  for (i = 0; i < n; i++) {
    int c;
    for (c = 0; c < cuts[i]; c++) parts[i][c] = bits[at++];
    parts[i][cuts[i]] = 0;
  }
  *nparts = n;
}

void reg_txt(int r, char *out) {
  out[0] = 'R';
  if (r >= 10) {
    out[1] = (char)('0' + r / 10);
    out[2] = (char)('0' + r % 10);
    out[3] = 0;
  } else {
    out[1] = (char)('0' + r);
    out[2] = 0;
  }
}

void asm_resolved(const Ins *in, char *out, size_t cap) {
  char a[8], b[8], c[8];
  reg_txt(in->rt, a);
  reg_txt(in->rs, b);
  reg_txt(in->rd, c);
  if (eq(in->mnemonic, "DADDIU")) {
    int v = in->imm;
    int n = 0;
    char tmp[16];
    unsigned u;
    int neg = v < 0;
    copy_str(out, cap, "DADDIU ");
    {
      size_t p = 7;
      copy_str(out + p, cap - p, a);
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, ", ");
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, b);
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, ", #");
      p = 0;
      while (out[p]) p++;
      if (neg) u = (unsigned)(-v);
      else u = (unsigned)v;
      if (u == 0) tmp[n++] = '0';
      while (u && n < 14) {
        tmp[n++] = (char)('0' + (u % 10));
        u /= 10;
      }
      if (neg) out[p++] = '-';
      while (n > 0) out[p++] = tmp[--n];
      out[p] = 0;
    }
    return;
  }
  if (eq(in->mnemonic, "LD") || eq(in->mnemonic, "SD")) {
    copy_str(out, cap, in->mnemonic);
    copy_str(out + 2, cap - 2, " ");
    {
      size_t p = 3;
      char num[16];
      int v = in->imm;
      int n = 0;
      char tmp[16];
      unsigned u;
      if (v < 0) u = 0;
      else u = (unsigned)v;
      copy_str(out + p, cap - p, a);
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, ", ");
      p = 0;
      while (out[p]) p++;
      if (in->addr_label[0]) {
        copy_str(out + p, cap - p, in->addr_label);
      } else {
        if (u == 0) tmp[n++] = '0';
        while (u && n < 14) {
          tmp[n++] = (char)('0' + (u % 10));
          u /= 10;
        }
        {
          int k = 0;
          while (n > 0) num[k++] = tmp[--n];
          num[k] = 0;
        }
        copy_str(out + p, cap - p, num);
      }
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, "(");
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, b);
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, ")");
    }
    return;
  }
  copy_str(out, cap, in->mnemonic);
  {
    size_t p = 0;
    while (out[p]) p++;
    copy_str(out + p, cap - p, " ");
    p = 0;
    while (out[p]) p++;
    copy_str(out + p, cap - p, c);
    p = 0;
    while (out[p]) p++;
    copy_str(out + p, cap - p, ", ");
    p = 0;
    while (out[p]) p++;
    reg_txt(in->rs, a);
    copy_str(out + p, cap - p, a);
    p = 0;
    while (out[p]) p++;
    copy_str(out + p, cap - p, ", ");
    p = 0;
    while (out[p]) p++;
    reg_txt(in->rt, b);
    copy_str(out + p, cap - p, b);
  }
}

void asm_edu(const Ins *in, char *out, size_t cap) {
  if (eq(in->mnemonic, "DADDIU") && in->addr_label[0]) {
    char a[8], b[8];
    reg_txt(in->rt, a);
    reg_txt(in->rs, b);
    copy_str(out, cap, "DADDIU ");
    {
      size_t p = 7;
      copy_str(out + p, cap - p, a);
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, ", ");
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, b);
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, ", ");
      p = 0;
      while (out[p]) p++;
      copy_str(out + p, cap - p, in->addr_label);
    }
    return;
  }
  asm_resolved(in, out, cap);
}

char listing_buf[65536];

static void ls(const char *s) {
  size_t n = 0;
  while (listing_buf[n]) n++;
  copy_str(listing_buf + n, sizeof listing_buf - n, s);
}

/* Names first, from symtab.c, then the string rows machine.c pushed.
   An npc is .byte. An aura is .dword. The addresses are still 8 apart. */
void build_listing(void) {
  int i;
  listing_buf[0] = 0;
  ls(".data\n");
  for (i = 0; i < nsym; i++) {
    ls("        ");
    ls(syms[i].name);
    if (syms[i].is_char) ls(": .byte\n");
    else ls(": .dword\n");
  }
  for (i = 0; i < nmem; i++) {
    ls("        ");
    ls(memrows[i].label);
    ls("\n");
  }
  ls("\n.code\n");
  for (i = 0; i < ncode; i++) {
    char edu[160];
    asm_edu(&code[i], edu, sizeof edu);
    ls("        ");
    ls(edu);
    ls("\n");
  }
}
