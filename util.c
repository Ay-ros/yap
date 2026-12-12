/* Small helpers everybody else calls.
   The wasm block at the top is only there because build_wasm.js
   compiles with no C library. Flex's lex.yy.c still wants malloc
   and memcpy, so those live here. The desktop build uses the real ones. */
#include "yap.h"

#ifdef YAP_FREESTANDING
void *memcpy(void *dst, const void *src, size_t n) {
  unsigned char *d = (unsigned char *)dst;
  const unsigned char *s = (const unsigned char *)src;
  for (size_t i = 0; i < n; i++) d[i] = s[i];
  return dst;
}
void *memset(void *dst, int c, size_t n) {
  unsigned char *d = (unsigned char *)dst;
  for (size_t i = 0; i < n; i++) d[i] = (unsigned char)c;
  return dst;
}
void *memmove(void *dst, const void *src, size_t n) {
  unsigned char *d = (unsigned char *)dst;
  const unsigned char *s = (const unsigned char *)src;
  if (d < s) {
    for (size_t i = 0; i < n; i++) d[i] = s[i];
  } else {
    for (size_t i = n; i > 0; i--) d[i - 1] = s[i - 1];
  }
  return dst;
}

/* Flex asks for malloc. This bump heap is enough for the scanner. */
static unsigned char flex_heap[256 * 1024];
static size_t flex_used;

void yap_flex_reset(void) { flex_used = 0; }

void *malloc(size_t n) {
  size_t *hdr;
  n = (n + 7u) & ~7u;
  if (flex_used + sizeof(size_t) + n > sizeof flex_heap) return 0;
  hdr = (size_t *)(flex_heap + flex_used);
  *hdr = n;
  flex_used += sizeof(size_t) + n;
  return hdr + 1;
}

void free(void *p) { (void)p; }

void *realloc(void *p, size_t n) {
  size_t old;
  void *q;
  if (!p) return malloc(n);
  old = ((size_t *)p)[-1];
  q = malloc(n);
  if (!q) return 0;
  if (old < n) memcpy(q, p, old);
  else memcpy(q, p, n);
  return q;
}

size_t strlen(const char *s) {
  size_t n = 0;
  while (s[n]) n++;
  return n;
}

int errno;

typedef struct yap_file FILE;
FILE *stdin;
FILE *stdout;
FILE *stderr;

int fprintf(FILE *f, const char *fmt, ...) {
  (void)f;
  (void)fmt;
  return 0;
}
size_t fwrite(const void *p, size_t size, size_t n, FILE *f) {
  (void)p;
  (void)size;
  (void)n;
  (void)f;
  return 0;
}
size_t fread(void *p, size_t size, size_t n, FILE *f) {
  (void)p;
  (void)size;
  (void)n;
  (void)f;
  return 0;
}
int getc(FILE *f) {
  (void)f;
  return -1;
}
int ferror(FILE *f) {
  (void)f;
  return 0;
}
void clearerr(FILE *f) { (void)f; }
__attribute__((noreturn)) void exit(int code) {
  (void)code;
  for (;;) {}
}
__attribute__((noreturn)) void abort(void) {
  exit(1);
}
#else
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#endif

char input_buf[INPUT_MAX];
char json_buf[JSON_MAX];
size_t json_len;
static char arena_mem[ARENA_MAX];
size_t arena_used;

int g_failed;
int g_line;
int g_col;
char g_msg[256];

int run_failed;
int run_line;
char run_msg[256];
char run_out[OUT_MAX][160];
int run_n;
int64_t run_regs[32];

void copy_str(char *dst, size_t cap, const char *src) {
  size_t i = 0;
  if (cap == 0) return;
  if (!src) src = "";
  while (src[i] && i + 1 < cap) {
    dst[i] = src[i];
    i++;
  }
  dst[i] = 0;
}

int eq(const char *a, const char *b) {
  if (!a || !b) return a == b;
  while (*a && *a == *b) {
    a++;
    b++;
  }
  return *a == *b;
}

int starts(const char *s, const char *prefix) {
  while (*prefix) {
    if (*s++ != *prefix++) return 0;
  }
  return 1;
}

/* First error wins. yap.l, yap.y, and codegen.c all call this.
   json_err in json_out.c is what actually ships it to the page. */
void failf(int line, int col, const char *fmt, ...) {
  va_list ap;
  char *d;
  char *end;
  if (g_failed) return;
  va_start(ap, fmt);
  d = g_msg;
  end = g_msg + sizeof g_msg - 1;
  while (*fmt && d < end) {
    if (fmt[0] == '%' && fmt[1] == 's') {
      const char *s = va_arg(ap, const char *);
      if (!s) s = "";
      while (*s && d < end) *d++ = *s++;
      fmt += 2;
    } else if (fmt[0] == '%' && fmt[1] == 'D') {
      long long v = va_arg(ap, long long);
      char tmp[32];
      int n = 0;
      unsigned long long u;
      int neg = v < 0;
      if (neg) u = (unsigned long long)(-v);
      else u = (unsigned long long)v;
      if (u == 0) tmp[n++] = '0';
      while (u && n < 30) {
        tmp[n++] = (char)('0' + (u % 10));
        u /= 10;
      }
      if (neg && d < end) *d++ = '-';
      while (n > 0 && d < end) *d++ = tmp[--n];
      fmt += 2;
    } else if (fmt[0] == '%' && fmt[1] == 'd') {
      int v = va_arg(ap, int);
      char tmp[16];
      int n = 0;
      unsigned u;
      int neg = v < 0;
      if (neg) u = (unsigned)(-v);
      else u = (unsigned)v;
      if (u == 0) tmp[n++] = '0';
      while (u && n < 14) {
        tmp[n++] = (char)('0' + (u % 10));
        u /= 10;
      }
      if (neg && d < end) *d++ = '-';
      while (n > 0 && d < end) *d++ = tmp[--n];
      fmt += 2;
    } else {
      *d++ = *fmt++;
    }
  }
  *d = 0;
  va_end(ap);
  g_failed = 1;
  g_line = line;
  g_col = col;
}

void *arena_alloc(size_t n) {
  void *p;
  n = (n + 7u) & ~7u;
  if (arena_used + n > ARENA_MAX) {
    failf(0, 0, "Syntax error: compiler ran out of memory. -1000 aura.");
    return NULL;
  }
  p = arena_mem + arena_used;
  arena_used += n;
  memset(p, 0, n);
  return p;
}

void jb_raw(const char *s) {
  size_t n = 0;
  while (s[n]) n++;
  if (json_len + n >= JSON_MAX) {
    failf(0, 0, "Syntax error: compiler output is too long. -1000 aura.");
    return;
  }
  memcpy(json_buf + json_len, s, n);
  json_len += n;
  json_buf[json_len] = 0;
}

void jb_ch(char c) {
  if (json_len + 1 >= JSON_MAX) {
    failf(0, 0, "Syntax error: compiler output is too long. -1000 aura.");
    return;
  }
  json_buf[json_len++] = c;
  json_buf[json_len] = 0;
}

void jb_json(const char *s) {
  jb_ch('"');
  if (!s) s = "";
  for (; *s; s++) {
    unsigned char c = (unsigned char)*s;
    if (c == '"' || c == '\\') {
      jb_ch('\\');
      jb_ch((char)c);
    } else if (c == '\n') {
      jb_raw("\\n");
    } else if (c == '\r') {
      jb_raw("\\r");
    } else if (c < 32) {
      char hex[7];
      const char *digits = "0123456789abcdef";
      hex[0] = '\\';
      hex[1] = 'u';
      hex[2] = '0';
      hex[3] = '0';
      hex[4] = digits[c >> 4];
      hex[5] = digits[c & 15];
      hex[6] = 0;
      jb_raw(hex);
    } else {
      jb_ch((char)c);
    }
  }
  jb_ch('"');
}

void jb_ll(long long v) {
  char tmp[32];
  int n = 0;
  unsigned long long u;
  int neg = v < 0;
  if (neg) u = (unsigned long long)(-v);
  else u = (unsigned long long)v;
  if (u == 0) tmp[n++] = '0';
  while (u && n < 30) {
    tmp[n++] = (char)('0' + (u % 10));
    u /= 10;
  }
  if (neg) jb_ch('-');
  while (n > 0) jb_ch(tmp[--n]);
}

int line_off[4096];
int line_count;

void index_lines(void) {
  int i = 0;
  line_count = 0;
  line_off[line_count++] = 0;
  for (i = 0; input_buf[i] && line_count < 4096; i++) {
    if (input_buf[i] == '\n') line_off[line_count++] = i + 1;
  }
}

void line_text(int line, char *out, size_t cap) {
  int start, end, n, i;
  if (line <= 0 || line > line_count) {
    copy_str(out, cap, "");
    return;
  }
  start = line_off[line - 1];
  if (line < line_count) end = line_off[line];
  else end = start;
  if (line < line_count) {
    end = line_off[line];
    if (end > start && input_buf[end - 1] == '\n') end--;
    if (end > start && input_buf[end - 1] == '\r') end--;
  } else {
    end = start;
    while (input_buf[end]) end++;
  }
  while (input_buf[start] == ' ' || input_buf[start] == '\t') start++;
  n = end - start;
  if (n < 0) n = 0;
  if ((size_t)n >= cap) n = (int)cap - 1;
  for (i = 0; i < n; i++) out[i] = input_buf[start + i];
  out[n] = 0;
}

/* 16-bit window for DADDIU and SD. codegen.c LDs anything outside it. */
int fits_imm(long long n) { return n >= -32768 && n <= 32767; }
