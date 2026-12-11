/* Fake stdlib.h so lex.yy.c will compile. malloc is the bump
   allocator in util.c. build_wasm.js does not link a C library. */
#pragma once
#include <stddef.h>
void *malloc(size_t n);
void *realloc(void *p, size_t n);
void free(void *p);
__attribute__((noreturn)) void exit(int code);
__attribute__((noreturn)) void abort(void);
