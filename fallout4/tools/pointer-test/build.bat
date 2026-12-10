@echo off
rem Builds and runs pointer_test.exe: fallout4\src\PointerCore.h, the Fallout 4 pointer's rules (std only, no game).
rem %1 = output folder (default C:\b\mgl-f4pointertest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-f4pointertest"
call "%~dp0..\..\..\tools\desktop-harness\vcvars.bat" || exit /b 1
set "F4=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /I "%F4%\src" "%~dp0pointer_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\pointer_test.exe" || exit /b 1
"%OUT%\pointer_test.exe"
exit /b %ERRORLEVEL%
