/* the console's C library has no setjmp we may use: jump.s */
#include "../../build/subs/freetype-2.15.0/include/freetype/config/ftstdlib.h"
#include "../jump.h"
#undef ft_jmp_buf
#undef ft_setjmp
#undef ft_longjmp
#define ft_jmp_buf jx_jump_buf
#define ft_setjmp(b) jx_jump_set(*(jx_jump_buf*)&(b))
#define ft_longjmp jx_jump
