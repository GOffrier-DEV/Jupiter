/* Included before every file of libass, FreeType, FriBidi, HarfBuzz and libunibreak (see libs.sh): their memory comes from subs.c, which counts it and has a limit, and never from the heap the decoders use */
#pragma once
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#include <wchar.h>
#ifdef __cplusplus
extern "C" {
#endif
#ifdef __cplusplus
#define jx_subs_no noexcept
#else
#define jx_subs_no
#endif
void* jx_subs_malloc(size_t n) jx_subs_no; void* jx_subs_calloc(size_t a, size_t b) jx_subs_no; void* jx_subs_realloc(void* p, size_t n) jx_subs_no; void jx_subs_free(void* p) jx_subs_no; int jx_subs_atexit(void (*f)(void)); extern int jx_subs_errno;
#ifdef __cplusplus
}
#endif
#define malloc jx_subs_malloc
#define calloc jx_subs_calloc
#define realloc jx_subs_realloc
#define free jx_subs_free
#undef errno                        /* the console's runtime has one for all threads, and libass uses it to see whether memory was given */
#define errno jx_subs_errno
/* No file is opened by its name in here (fonts come through subs.c), and the console's plugin has no stdio files: such calls fail, and the parts of the C library behind them stay out */
#define fopen(p, m) ((FILE*)0)
#define fclose(f) ((void)(f), 0)
#define fread(b, s, n, f) ((void)(b), (void)(f), (size_t)0)
#define fseek(f, o, w) ((void)(f), -1)
#define ftell(f) ((void)(f), -1L)
#define rewind(f) ((void)(f))
#define strerror(e) "no files"
