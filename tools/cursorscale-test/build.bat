@echo off
rem Builds and runs cursorscale_test.exe: src\CursorScaleCore.h's learning, stall and re-entry rules (std only, no game).
rem %1 = output folder (default C:\b\mgl-cursorscaletest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-cursorscaletest"
call "%~dp0..\desktop-harness\vcvars.bat" || exit /b 1
set "ROOT=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /I "%ROOT%\src" "%~dp0cursorscale_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\cursorscale_test.exe" || exit /b 1
"%OUT%\cursorscale_test.exe"
exit /b %ERRORLEVEL%
