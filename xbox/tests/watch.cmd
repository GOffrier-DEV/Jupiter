@echo off
rem Usage: tests\watch.cmd <address> "E:\Homebrew\Jupiter\jupiter.xex" 40     (use - instead of the path to only listen)
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
if not exist "%~dp0..\build" mkdir "%~dp0..\build"
copy /y "%XEDK%\bin\x64\xbdm.dll" "%~dp0..\build\" >nul
cl /nologo /EHsc /D_CRT_SECURE_NO_WARNINGS /I"%XEDK%\include\win32" "%~dp0watch.cpp" /Fe"%~dp0..\build\watch.exe" /Fo"%~dp0..\build\watch.obj" /link /LIBPATH:"%XEDK%\lib\x64\vs2010" xbdm.lib legacy_stdio_definitions.lib ws2_32.lib >nul || exit /b 1
"%~dp0..\build\watch.exe" %*
