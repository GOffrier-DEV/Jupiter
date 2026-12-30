/* setjmp and longjmp for code of clang's without vector registers (jump.s). On the PC the C library's */
#pragma once
#ifdef _CALL_ELF
typedef long long jx_jump_buf[40]; int jx_jump_set(jx_jump_buf b) __attribute__((returns_twice)); void jx_jump(jx_jump_buf b, int value) __attribute__((noreturn));
#else
#include <setjmp.h>
typedef jmp_buf jx_jump_buf;
#define jx_jump_set(b) setjmp(b)
#define jx_jump longjmp
#endif
