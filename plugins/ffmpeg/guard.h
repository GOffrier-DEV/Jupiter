// Every call from our side into code of clang's goes through guarded(): false = a fault inside, see guard.cpp
#pragma once
bool guarded_(void (*f)(void*), void* a, const char* what, bool soft = false); /* soft: a part the film can do without, nothing is given up */ extern volatile long broken; /* there was a fault: locks may be held for ever, so nothing new is opened until the plugin is loaded again */ void restNow(); void guardStart(); void guardStop();
template <class F> void guardGo(void* p) { (*(F*)p)(); } template <class F> bool guarded(const char* what, F f, bool soft = false) { return guarded_(guardGo<F>, &f, what, soft); }
