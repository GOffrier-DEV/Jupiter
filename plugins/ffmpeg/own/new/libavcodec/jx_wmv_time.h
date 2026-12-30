/* Stage times, each moment counted once: jx_wmv_stage(n) says what begins now and returns what was running before */
#ifndef JX_WMV_TIME_H
#define JX_WMV_TIME_H
#if HAVE_BIGENDIAN && defined JX_WMV_PROF
extern unsigned long long jx_wmv_t[16], jx_wmv_last; extern int jx_wmv_prof, jx_wmv_now_in;
static av_always_inline int jx_wmv_stage(int n) { const int was = jx_wmv_now_in; const unsigned long long t = __builtin_ppc_get_timebase(); jx_wmv_t[was] += t - jx_wmv_last; jx_wmv_last = t; jx_wmv_now_in = n; return was; }
#define JX_WMV_S(n, ...) do { if (jx_wmv_prof) { const int jx_wmv_was = jx_wmv_stage(n); __VA_ARGS__; jx_wmv_stage(jx_wmv_was); } else { __VA_ARGS__; } } while (0)
#else
#define JX_WMV_S(n, ...) do { __VA_ARGS__; } while (0)
#endif
#endif
