@echo off
rem Builds better_preview.asi. Usage: build.cmd <path to VISE source> <output folder>
setlocal
set "SRC=%~dp0"
set "VISE=%~f1"
set "OUT=%~f2"
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
if not exist "%OUT%" mkdir "%OUT%"
cd /d "%OUT%" || exit /b 1
cl /nologo /std:c++20 /O2 /MT /EHsc /W4 /WX /permissive- /utf-8 /DNOMINMAX /D_CRT_SECURE_NO_WARNINGS /I"%VISE%\sdk\include" /I"%VISE%\core\include" /LD "%SRC%plugin.cpp" /Fo:plugin.obj /Fe:better_preview.asi /link /IMPLIB:plugin.lib
