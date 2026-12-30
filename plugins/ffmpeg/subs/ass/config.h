/* libass on the console: no assembler, no fontconfig, no iconv; our own font provider is in subs.c */
#define CONFIG_UNIBREAK 1
#define CONFIG_SOURCEVERSION "0.17.5"
#define CONFIG_ASM 0
#ifndef HAVE_CONFIG_ONCE            /* a character of a script libass knows no language for: HarfBuzz would keep a pointer to its default language for ever, and we give its memory back */
#define HAVE_CONFIG_ONCE
#include <hb.h>
#define hb_language_get_default() hb_language_from_string("en", -1)
#endif
