@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
cl /nologo /O2 /EHsc /W3 /D_CRT_SECURE_NO_WARNINGS /DNOMINMAX size_test.cpp /Fe..\build\size_test.exe /Fo..\build\size_test.obj >..\build\size.txt || (type ..\build\size.txt & exit /b 1)
..\build\size_test.exe
