@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
cl /nologo /O2 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS media_numbers_test.cpp /Fe..\build\numbers_test.exe /Fo..\build\numbers_test.obj >..\build\numbers_test.txt || (type ..\build\numbers_test.txt & exit /b 1)
..\build\numbers_test.exe
