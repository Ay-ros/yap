/* Fake stdio.h. lex.yy.c (from yap.l) includes it, and the wasm
   build in build_wasm.js has no real C library. The bodies that
   matter are in util.c. The page never prints through this. */
#pragma once
#include <stddef.h>
typedef struct yap_file FILE;
#define EOF (-1)
extern FILE *stdin;
extern FILE *stdout;
extern FILE *stderr;
int fprintf(FILE *f, const char *fmt, ...);
size_t fwrite(const void *p, size_t size, size_t n, FILE *f);
size_t fread(void *p, size_t size, size_t n, FILE *f);
int getc(FILE *f);
int ferror(FILE *f);
void clearerr(FILE *f);
