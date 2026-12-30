/* The part of POSIX threads that FFmpeg uses, on the console's own objects (th/threads.cpp). FFmpeg's pthread*.c and slicethread.c stay unchanged */
#ifndef JX_PTHREAD_H
#define JX_PTHREAD_H
#include <time.h>
typedef struct { void *p; } pthread_mutex_t; typedef struct { void *p; } pthread_cond_t; typedef struct { void *p; } pthread_t; typedef struct { int state; } pthread_once_t; typedef int pthread_mutexattr_t, pthread_condattr_t, pthread_attr_t;
#define PTHREAD_MUTEX_INITIALIZER { 0 }
#define PTHREAD_COND_INITIALIZER { 0 }
#define PTHREAD_ONCE_INIT { 0 }
int jx_th_mutex(pthread_mutex_t *m); void jx_th_mutex_free(pthread_mutex_t *m); void jx_th_lock(pthread_mutex_t *m); void jx_th_unlock(pthread_mutex_t *m);
int jx_th_cond(pthread_cond_t *c); void jx_th_cond_free(pthread_cond_t *c); void jx_th_wait(pthread_cond_t *c, pthread_mutex_t *m); void jx_th_wake(pthread_cond_t *c, int all); int jx_th_create(pthread_t *t, void *(*f)(void *), void *a); void jx_th_join(pthread_t t); void jx_yield(void);
static inline int pthread_mutex_init(pthread_mutex_t *m, const pthread_mutexattr_t *a) { return jx_th_mutex(m); } static inline int pthread_mutex_destroy(pthread_mutex_t *m) { jx_th_mutex_free(m); return 0; } static inline int pthread_mutex_lock(pthread_mutex_t *m) { jx_th_lock(m); return 0; } static inline int pthread_mutex_unlock(pthread_mutex_t *m) { jx_th_unlock(m); return 0; }
static inline int pthread_cond_init(pthread_cond_t *c, const pthread_condattr_t *a) { return jx_th_cond(c); } static inline int pthread_cond_destroy(pthread_cond_t *c) { jx_th_cond_free(c); return 0; } static inline int pthread_cond_wait(pthread_cond_t *c, pthread_mutex_t *m) { jx_th_wait(c, m); return 0; } static inline int pthread_cond_signal(pthread_cond_t *c) { jx_th_wake(c, 0); return 0; } static inline int pthread_cond_broadcast(pthread_cond_t *c) { jx_th_wake(c, 1); return 0; }
static inline int pthread_cond_timedwait(pthread_cond_t *c, pthread_mutex_t *m, const struct timespec *t) { jx_th_wait(c, m); return 0; }
static inline int pthread_create(pthread_t *t, const pthread_attr_t *a, void *(*f)(void *), void *p) { return jx_th_create(t, f, p); } static inline int pthread_join(pthread_t t, void **r) { jx_th_join(t); return 0; }
static inline int pthread_once(pthread_once_t *o, void (*f)(void)) { int none = 0; if (__atomic_load_n(&o->state, __ATOMIC_ACQUIRE) == 2) return 0; if (__atomic_compare_exchange_n(&o->state, &none, 1, 0, __ATOMIC_ACQUIRE, __ATOMIC_ACQUIRE)) { f(); __atomic_store_n(&o->state, 2, __ATOMIC_RELEASE); } else while (__atomic_load_n(&o->state, __ATOMIC_ACQUIRE) != 2) jx_yield(); return 0; }
#endif
