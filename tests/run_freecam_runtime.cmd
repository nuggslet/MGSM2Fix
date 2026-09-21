@echo off
setlocal
pushd "%~dp0"
set "OUTPUT=..\x64\tests\freecam-runtime-%VSCMD_ARG_TGT_ARCH%"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /WX /DMGS1_FREECAM_RUNTIME_TEST ^
    @includes.rsp /external:W0 /external:I..\src\extern\spdlog\include ^
    test_mgs1_freecam.cpp ..\src\games\mgs1\mgs1_freecam.cpp ..\src\games\mgs1\mgs1_guest_context.cpp ^
    /Fo"%OUTPUT%\\" /Fe"%OUTPUT%\test_mgs1_freecam.exe" /link user32.lib
if errorlevel 1 goto :failed
"%OUTPUT%\test_mgs1_freecam.exe" %*
if errorlevel 1 goto :failed
popd
exit /b 0

:failed
popd
exit /b 1
