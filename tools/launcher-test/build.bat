@echo off
rem Builds and runs launcher_test.exe: src\LauncherCore.h's title, hide, order, message and pick rules (std only, no game).
rem %1 = output folder (default C:\b\mgl-launchertest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-launchertest"
call "%~dp0..\desktop-harness\vcvars.bat" || exit /b 1
set "ROOT=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /I "%ROOT%\src" "%~dp0launcher_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\launcher_test.exe" || exit /b 1
"%OUT%\launcher_test.exe"
exit /b %ERRORLEVEL%
