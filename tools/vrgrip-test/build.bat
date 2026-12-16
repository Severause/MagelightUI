@echo off
rem Builds and runs vrgrip_test.exe: src\VRGripCore.h's rule for when a VR controller's grip is held (std only, no game).
rem %1 = output folder (default C:\b\mgl-vrgriptest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-vrgriptest"
call "%~dp0..\desktop-harness\vcvars.bat" || exit /b 1
set "ROOT=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /I "%ROOT%\src" "%~dp0vrgrip_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\vrgrip_test.exe" || exit /b 1
"%OUT%\vrgrip_test.exe"
exit /b %ERRORLEVEL%
