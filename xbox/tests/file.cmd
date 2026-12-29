@echo off
call "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" >nul 2>nul
cd /d "%~dp0"
node -e "const fs=require('fs'),s=fs.readFileSync('../src/games_files.h','utf8');fs.writeFileSync('../build/file_part.h',s.slice(s.indexOf('struct File '),s.indexOf('struct Png {')))"
cl /nologo /O2 /EHsc /D_CRT_SECURE_NO_WARNINGS file_test.cpp /Fe..\build\file_test.exe /Fo..\build\file_test.obj >..\build\file_test.txt || (type ..\build\file_test.txt & exit /b 1)
..\build\file_test.exe
