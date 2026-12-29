#pragma once
extern CRITICAL_SECTION gate;                                           // held while anything of FFmpeg is opened or closed
bool startFilms();
