@echo off
setlocal
pushd "%~dp0"
set "OUTPUT=..\x64\tests\first-person-%VSCMD_ARG_TGT_ARCH%"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
cl /nologo /std:c++20 /utf-8 /EHsc /W4 /WX @includes.rsp test_mgs1_first_person.cpp ..\src\games\mgs1\mgs1_first_person.cpp ^
    /Fo"%OUTPUT%\\" /Fe"%OUTPUT%\test_mgs1_first_person.exe"
if errorlevel 1 goto :failed
"%OUTPUT%\test_mgs1_first_person.exe" %*
if errorlevel 1 goto :failed
popd
exit /b 0

:failed
popd
exit /b 1
