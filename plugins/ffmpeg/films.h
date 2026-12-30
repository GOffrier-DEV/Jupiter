#pragma once
extern CRITICAL_SECTION gate;                                           // held while anything of FFmpeg is opened or closed
bool startFilms();
struct FilmFile { HANDLE file; long long size; volatile LONG quit, failed; };   // a film's file, for the reader and for the engine. quit: it is being closed, long reads end at once
bool openFile(const char* path, FilmFile& f); void closeFile(FilmFile& f); int readFile(void* f, void* to, int n); long long seekFile(void* f, long long to);
extern const JupiterFilmEngine filmEngine; extern volatile LONG engineInUse;    // engine.cpp
