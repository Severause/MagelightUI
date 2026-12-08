@echo off
rem Builds and runs readfolder_test.exe: src\ReadFolderCore.h: the path rules, which folder a request reads, base64 (std only, no game).
rem %1 = output folder (default C:\b\mgl-readfoldertest). Exit 0 when every check passes.
setlocal
set "OUT=%~1"
if "%OUT%"=="" set "OUT=C:\b\mgl-readfoldertest"
call "%~dp0..\desktop-harness\vcvars.bat" || exit /b 1
set "ROOT=%~dp0..\.."
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /O2 /MD /utf-8 /I "%ROOT%\src" "%~dp0readfolder_test.cpp" /Fo"%OUT%\\" /Fe"%OUT%\readfolder_test.exe" || exit /b 1
"%OUT%\readfolder_test.exe"
exit /b %ERRORLEVEL%
