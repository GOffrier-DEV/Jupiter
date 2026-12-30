/* HarfBuzz as small as HB_LEAN makes it, but vertical lines stay (ASS fonts whose name begins with @) */
#undef HB_NO_VERTICAL
#undef HB_NO_ATEXIT                 /* its static objects register themselves with jx_subs_atexit, so that subs.c can throw them away with the rest */
#undef HB_USE_ATEXIT
#define HB_USE_ATEXIT 1
#define HAVE_ATEXIT 1
#include <stdlib.h>
#define hb_atexit jx_subs_atexit
