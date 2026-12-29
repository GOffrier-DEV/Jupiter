@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
cl /nologo /O2 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX collide_test.cpp /Fe..\build\collide_test.exe /Fo..\build\collide_test.obj >..\build\collide.txt || (type ..\build\collide.txt & exit /b 1)
..\build\collide_test.exe
