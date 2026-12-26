@echo off
setlocal
cd /d "%~dp0"
if not defined VSCMD_VER call "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" >nul
if not defined VSCMD_VER exit /b 1
if not exist build mkdir build
set "BUILD_FLAGS=/nologo /MT /W4 /O2 /EHsc /std:c++17 /utf-8 /Isdk /LD /guard:cf"
cl %BUILD_FLAGS% plugin.cpp user32.lib xinput.lib /Fobuild\plugin.obj /link /Brepro /DYNAMICBASE /NXCOMPAT /OUT:build\DigammaTV.asi /IMPLIB:build\plugin.lib || exit /b 1
if /i not "%1"=="test" exit /b 0
if not exist build\test mkdir build\test
cl %BUILD_FLAGS% /DDIGAMMA_TEST_PAD plugin.cpp /Fobuild\test\plugin.obj /link /OUT:build\test\DigammaTV.asi /IMPLIB:build\test\plugin.lib || exit /b 1
cl %BUILD_FLAGS% mock.cpp user32.lib /Fobuild\test\mock.obj /link /OUT:build\test\vise_core.dll /IMPLIB:build\test\mock.lib || exit /b 1
