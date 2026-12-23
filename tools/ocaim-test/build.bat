@echo off
rem Builds and runs ocaim_test.exe: src\OcAimCore.h: OpenComposite's aim poses, their layout and the checks before the laser uses one (std only, no game).
rem %1 = output folder (default C:\b\mgl-ocaimtest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-ocaimtest"
call "%~dp0..\desktop-harness\vcvars.bat" || exit /b 1
set "ROOT=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /I "%ROOT%\src" "%~dp0ocaim_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\ocaim_test.exe" || exit /b 1
"%OUT%\ocaim_test.exe"
exit /b %ERRORLEVEL%
