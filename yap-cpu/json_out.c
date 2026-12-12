/* Turns the token table, syntax tree, symbol table, and hex into JSON. */
#include "yap.h"

static void json_stmts(Stmt *s);

static void json_stmt(Stmt *s) {
  char spell[192];
  jb_raw("{\"kind\":");
  if (s->kind == 'A' || s->kind == 'C') {
    const char *word;
    if (s->kind == 'C') word = "npc";
    else word = "aura";
    if (s->expr) spell_expr(s->expr, spell, sizeof spell);
    else spell[0] = 0;
    jb_json(word);
    jb_raw(",\"line\":");
    jb_ll(s->line);
    jb_raw(",\"col\":");
    jb_ll(s->col);
    jb_raw(",\"title\":");
    {
      char title[240];
      copy_str(title, sizeof title, word);
      {
        size_t n = 0;
        while (title[n]) n++;
        copy_str(title + n, sizeof title - n, " ");
        n = 0;
        while (title[n]) n++;
        copy_str(title + n, sizeof title - n, s->name);
        n = 0;
        while (title[n]) n++;
        if (s->expr) {
          copy_str(title + n, sizeof title - n, " fr ");
          n = 0;
          while (title[n]) n++;
          copy_str(title + n, sizeof title - n, spell);
          n = 0;
          while (title[n]) n++;
        }
        copy_str(title + n, sizeof title - n, " periodt");
      }
      jb_json(title);
    }
    jb_raw(",\"plain\":");
    {
      char plain[240];
      copy_str(plain, sizeof plain, s->name);
      {
        size_t n = 0;
        while (plain[n]) n++;
        if (s->expr) copy_str(plain + n, sizeof plain - n, " = ");
        else copy_str(plain + n, sizeof plain - n, " declared");
        n = 0;
        while (plain[n]) n++;
        if (s->expr) copy_str(plain + n, sizeof plain - n, spell);
      }
      jb_json(plain);
    }
  } else if (s->kind == '=') {
    spell_expr(s->expr, spell, sizeof spell);
    jb_json("assign");
    jb_raw(",\"line\":");
    jb_ll(s->line);
    jb_raw(",\"col\":");
    jb_ll(s->col);
    jb_raw(",\"title\":");
    {
      char title[240];
      copy_str(title, sizeof title, s->name);
      {
        size_t n = 0;
        while (title[n]) n++;
        copy_str(title + n, sizeof title - n, " fr ");
        n = 0;
        while (title[n]) n++;
        copy_str(title + n, sizeof title - n, spell);
        n = 0;
        while (title[n]) n++;
        copy_str(title + n, sizeof title - n, " periodt");
      }
      jb_json(title);
    }
    jb_raw(",\"plain\":");
    {
      char plain[240];
      copy_str(plain, sizeof plain, s->name);
      {
        size_t n = 0;
        while (plain[n]) n++;
        copy_str(plain + n, sizeof plain - n, " = ");
        n = 0;
        while (plain[n]) n++;
        copy_str(plain + n, sizeof plain - n, spell);
      }
      jb_json(plain);
    }
  } else if (s->kind == 'Y') {
    char shown[200];
    if (s->has_string) {
      copy_str(shown, sizeof shown, "\"");
      {
        size_t n = 1;
        copy_str(shown + n, sizeof shown - n, s->text);
        n = 0;
        while (shown[n]) n++;
        copy_str(shown + n, sizeof shown - n, "\"");
      }
    } else {
      spell_expr(s->expr, shown, sizeof shown);
    }
    jb_json("yap");
    jb_raw(",\"line\":");
    jb_ll(s->line);
    jb_raw(",\"col\":");
    jb_ll(s->col);
    jb_raw(",\"title\":");
    {
      char title[240];
      copy_str(title, sizeof title, "yap ");
      {
        size_t n = 4;
        copy_str(title + n, sizeof title - n, shown);
        n = 0;
        while (title[n]) n++;
        copy_str(title + n, sizeof title - n, " periodt");
      }
      jb_json(title);
    }
    jb_raw(",\"plain\":");
    {
      char plain[240];
      copy_str(plain, sizeof plain, "print ");
      {
        size_t n = 6;
        copy_str(plain + n, sizeof plain - n, shown);
      }
      jb_json(plain);
    }
  }
  jb_raw("}");
}

static void json_stmts(Stmt *s) {
  int first = 1;
  jb_ch('[');
  for (; s; s = s->next) {
    if (!first) jb_ch(',');
    first = 0;
    json_stmt(s);
  }
  jb_ch(']');
}

void json_ok(Stmt *program) {
  int i;
  char resolved[160];
  jb_raw("{\"ok\":true,\"tokens\":[");
  for (i = 0; i < ntok; i++) {
    if (i) jb_ch(',');
    jb_raw("{\"kind\":");
    if (toks[i].kind == 'k') jb_json("keyword");
    else if (toks[i].kind == 'i') jb_json("id");
    else if (toks[i].kind == 'n') jb_json("int");
    else if (toks[i].kind == 's') jb_json("string");
    else if (toks[i].kind == 'c') jb_json("npc");
    else if (toks[i].kind == 'o') jb_json("op");
    else if (toks[i].kind == 'p') jb_json("punct");
    else if (toks[i].kind == ';') jb_json("semi");
    else jb_json("eof");
    jb_raw(",\"lexeme\":");
    jb_json(toks[i].lexeme);
    jb_raw(",\"line\":");
    jb_ll(toks[i].line);
    jb_raw(",\"col\":");
    jb_ll(toks[i].col);
    if (toks[i].kind == 'n' || toks[i].kind == 's' || toks[i].kind == 'c') {
      jb_raw(",\"value\":");
      if (toks[i].kind == 'n') jb_ll(toks[i].value);
      else jb_json(toks[i].lexeme);
    }
    jb_ch('}');
  }
  jb_raw("],\"ast\":");
  json_stmts(program);
  jb_raw(",\"symbols\":[");
  for (i = 0; i < nsym; i++) {
    if (i) jb_ch(',');
    jb_raw("{\"index\":");
    jb_ll(i + 1);
    jb_raw(",\"name\":");
    jb_json(syms[i].name);
    jb_raw(",\"reg\":");
    jb_ll(syms[i].reg);
    jb_raw(",\"type\":");
    if (syms[i].is_char) jb_json("npc");
    else jb_json("aura");
    jb_ch('}');
  }
  jb_raw("],\"rows\":[");
  for (i = 0; i < ncode; i++) {
    char hex[9];
    char parts[6][17];
    int nparts = 0;
    char binary[80];
    char src[160];
    int p;
    const char *names_i[4] = {"op", "rs", "rt", "imm"};
    const char *names_r[6] = {"op", "rs", "rt", "rd", "shamt", "funct"};
    int is_i = code[i].form == 'I';
    if (i) jb_ch(',');
    hex8(code[i].word, hex);
    group_bits(code[i].word, is_i, parts, &nparts);
    binary[0] = 0;
    for (p = 0; p < nparts; p++) {
      size_t n = 0;
      while (binary[n]) n++;
      if (p) {
        binary[n++] = ' ';
        binary[n] = 0;
      }
      copy_str(binary + n, sizeof binary - n, parts[p]);
    }
    line_text(code[i].line, src, sizeof src);
    asm_resolved(&code[i], resolved, sizeof resolved);
    jb_raw("{\"index\":");
    jb_ll(i);
    jb_raw(",\"pc\":");
    jb_ll(i * 4);
    jb_raw(",\"line\":");
    jb_ll(code[i].line);
    jb_raw(",\"source\":");
    jb_json(src);
    jb_raw(",\"asm\":");
    jb_json(resolved);
    jb_raw(",\"comment\":");
    jb_json(code[i].comment);
    jb_raw(",\"binary\":");
    jb_json(binary);
    jb_raw(",\"hex\":");
    jb_json(hex);
    jb_raw(",\"sysop\":");
    if (code[i].sysop) jb_raw("true");
    else jb_raw("false");
    jb_raw(",\"delay\":");
    if (code[i].delay) jb_raw("true");
    else jb_raw("false");
    jb_raw(",\"form\":");
    if (code[i].form == 'S') jb_json("sysop");
    else if (code[i].form == 'I') jb_json("I-type");
    else jb_json("R-type");
    jb_raw(",\"mnemonic\":");
    jb_json(code[i].mnemonic);
    jb_raw(",\"fields\":[");
    for (p = 0; p < nparts; p++) {
      char hint[32];
      if (p) jb_ch(',');
      jb_raw("{\"name\":");
      if (is_i) jb_json(names_i[p]);
      else jb_json(names_r[p]);
      jb_raw(",\"bits\":");
      jb_json(parts[p]);
      jb_raw(",\"hint\":");
      hint[0] = 0;
      if (is_i && p == 0) copy_str(hint, sizeof hint, code[i].mnemonic);
      else if (is_i && p == 1) reg_txt(code[i].rs, hint);
      else if (is_i && p == 2) reg_txt(code[i].rt, hint);
      else if (is_i && p == 3) {
        long long v = code[i].imm;
        char tmp[16];
        int n = 0;
        int neg = v < 0;
        unsigned long long u;
        if (neg) u = (unsigned long long)(-v);
        else u = (unsigned long long)v;
        int k = 0;
        if (u == 0) tmp[n++] = '0';
        while (u && n < 14) {
          tmp[n++] = (char)('0' + (u % 10));
          u /= 10;
        }
        if (neg) hint[k++] = '-';
        while (n > 0) hint[k++] = tmp[--n];
        hint[k] = 0;
      } else if (!is_i && p == 0) copy_str(hint, sizeof hint, "SPECIAL");
      else if (!is_i && p == 1) reg_txt(code[i].rs, hint);
      else if (!is_i && p == 2) reg_txt(code[i].rt, hint);
      else if (!is_i && p == 3) {
        if (code[i].form == 'S') copy_str(hint, sizeof hint, "—");
        else reg_txt(code[i].rd, hint);
      } else if (!is_i && p == 4) {
        if (code[i].form == 'S') {
          copy_str(hint, sizeof hint, "code ");
          hint[5] = (char)('0' + code[i].code);
          hint[6] = 0;
        } else {
          hint[0] = (char)('0' + code[i].shamt);
          hint[1] = 0;
          if (code[i].shamt >= 10) {
            hint[0] = (char)('0' + code[i].shamt / 10);
            hint[1] = (char)('0' + code[i].shamt % 10);
            hint[2] = 0;
          }
        }
      } else if (!is_i && p == 5) {
        if (code[i].form == 'S') {
          copy_str(hint, sizeof hint, "SYSCALL ");
          hint[8] = (char)('0' + code[i].code);
          hint[9] = 0;
        } else copy_str(hint, sizeof hint, code[i].mnemonic);
      }
      jb_json(hint);
      jb_ch('}');
    }
    jb_raw("]}");
  }
  jb_raw("],\"memory\":[");
  for (i = 0; i < nmem; i++) {
    int b;
    if (i) jb_ch(',');
    jb_raw("{\"addr\":");
    jb_ll(memrows[i].addr);
    jb_raw(",\"hex\":");
    jb_ch('"');
    for (b = 0; b < memrows[i].len; b++) {
      const char *digits = "0123456789ABCDEF";
      if (b) jb_ch(' ');
      jb_ch(digits[memrows[i].bytes[b] >> 4]);
      jb_ch(digits[memrows[i].bytes[b] & 15]);
    }
    jb_raw("\",\"label\":");
    jb_json(memrows[i].label);
    jb_ch('}');
  }
  jb_raw("],\"assembly\":");
  jb_ch('"');
  jb_raw("; YAP compiler, written in C\\n");
  jb_raw("; lockin, peacout, aura, npc, fr, yap, periodt. R0 is always 0. R14 points at the print arguments. SYSCALL 5 prints.\\n");
  for (i = 0; i < nsym; i++) {
    char line[80];
    copy_str(line, sizeof line, ";   R");
    {
      char r[8];
      size_t n;
      reg_txt(syms[i].reg, r);
      n = 0;
      while (line[n]) n++;
      copy_str(line + n, sizeof line - n, r + 1);
      n = 0;
      while (line[n]) n++;
      copy_str(line + n, sizeof line - n, " = ");
      n = 0;
      while (line[n]) n++;
      copy_str(line + n, sizeof line - n, syms[i].name);
    }
    {
      const char *p = line;
      while (*p) {
        if (*p == '\\' || *p == '"') {
          jb_ch('\\');
          jb_ch(*p);
        } else jb_ch(*p);
        p++;
      }
    }
    jb_raw("\\n");
  }
  jb_raw("\\n        .code\\n");
  for (i = 0; i < ncode; i++) {
    int L;
    char edu[160];
    for (L = 0; L < code[i].nlabels; L++) {
      const char *p = code[i].labels[L];
      while (*p) jb_ch(*p++);
      jb_raw(":\\n");
    }
    asm_edu(&code[i], edu, sizeof edu);
    jb_raw("        ");
    {
      const char *p = edu;
      while (*p) jb_ch(*p++);
    }
    if (code[i].comment[0]) {
      jb_raw("    ; ");
      {
        const char *p = code[i].comment;
        while (*p) {
          if (*p == '\\' || *p == '"') {
            jb_ch('\\');
            jb_ch(*p);
          } else if (*p == '\n') jb_raw("\\n");
          else jb_ch(*p);
          p++;
        }
      }
    }
    jb_raw("\\n");
  }
  jb_raw("\",\"writeup\":");
  jb_json("See the hex table. ALU words are the arithmetic. SYSCALL 5 is yap.");
  jb_raw(",\"run\":{\"output\":[");
  for (i = 0; i < run_n; i++) {
    if (i) jb_ch(',');
    jb_json(run_out[i]);
  }
  jb_raw("],\"env\":[");
  for (i = 0; i < nsym; i++) {
    if (i) jb_ch(',');
    jb_raw("{\"name\":");
    jb_json(syms[i].name);
    jb_raw(",\"value\":");
    jb_ll(run_regs[syms[i].reg]);
    jb_ch('}');
  }
  jb_raw("]}");
  if (run_failed) {
    jb_raw(",\"runError\":{\"message\":");
    jb_json(run_msg);
    jb_raw(",\"line\":");
    jb_ll(run_line);
    jb_raw(",\"col\":0}");
  } else {
    jb_raw(",\"runError\":null");
  }
  jb_raw("}");
}

void json_err(void) {
  json_len = 0;
  json_buf[0] = 0;
  jb_raw("{\"ok\":false,\"error\":{\"message\":");
  jb_json(g_msg);
  jb_raw(",\"line\":");
  jb_ll(g_line);
  jb_raw(",\"col\":");
  jb_ll(g_col);
  jb_raw("}}");
}
