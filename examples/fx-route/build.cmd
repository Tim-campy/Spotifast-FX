@echo off
rem Builds one FX route experiment: build.cmd <name>  (output in target\fx-route)
setlocal
call "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat" >nul || exit /b 1
set OUT=%~dp0..\..\target\fx-route
if not exist "%OUT%" mkdir "%OUT%"
cl /nologo /std:c++17 /EHsc /W3 /O2 /DUNICODE /D_UNICODE "%~dp0%1.cpp" /Fo"%OUT%\\" /Fe"%OUT%\%1.exe" ole32.lib mmdevapi.lib uuid.lib runtimeobject.lib
