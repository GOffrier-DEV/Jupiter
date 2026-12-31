@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
cl /nologo /O2 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS media_cover_test.cpp /Fe..\build\cover_test.exe /Fo..\build\cover_test.obj >..\build\cover_test.txt || (type ..\build\cover_test.txt & exit /b 1)
