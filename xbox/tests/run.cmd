@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul
cd /d "%~dp0"
if not exist ..\build mkdir ..\build
cl /nologo /O2 /W3 /D_CRT_SECURE_NO_WARNINGS camera_test.cpp /Fe..\build\camera_test.exe /Fo..\build\camera_test.obj >nul || exit /b 1
..\build\camera_test.exe | node camera_test.js
