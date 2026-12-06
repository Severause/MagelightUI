@echo off
rem Builds and runs pagecore_test.exe: what src\PageCoreScript.h's Build puts in the page core for a host with every
rem part and for one with none (text checks only; needs the Ultralight SDK's headers for InputCore.h, no game).
rem %1 = output folder (default C:\b\mgl-pagecoretest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-pagecoretest"
call "%~dp0..\desktop-harness\vcvars.bat" || exit /b 1
set "ROOT=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /Zc:char8_t- /I "%ROOT%\src" /external:W0 /external:I "%ROOT%\extern\ultralight\include" "%~dp0pagecore_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\pagecore_test.exe" || exit /b 1
"%OUT%\pagecore_test.exe"
exit /b %ERRORLEVEL%
