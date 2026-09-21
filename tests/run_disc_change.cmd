@echo off
setlocal
pushd "%~dp0"
set "OUTPUT=..\x64\tests\disc-change-%VSCMD_ARG_TGT_ARCH%"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
cl /nologo /TC /W4 /WX @includes.rsp test_mgs1_disc_change_guest.c /Fo"%OUTPUT%\\" /Fe"%OUTPUT%\test_mgs1_disc_change_guest.exe"
if errorlevel 1 goto :failed
"%OUTPUT%\test_mgs1_disc_change_guest.exe"
if errorlevel 1 goto :failed
for %%T in (test_mgs1_disc_change test_mgs1_disc_change_retail) do (
    cl /nologo /FC /std:c++20 /EHsc /W4 /WX @includes.rsp %%T.cpp /Fo"%OUTPUT%\\" /Fe"%OUTPUT%\%%T.exe"
    if errorlevel 1 goto :failed
    "%OUTPUT%\%%T.exe"
    if errorlevel 1 goto :failed
)
if not "%~1"=="" (
    python -B ..\tools\disc-change\test_native.py --exe "%~1" --helper "%OUTPUT%\test_mgs1_disc_change_retail.exe" %2 %3
    if errorlevel 1 goto :failed
)
popd
exit /b 0

:failed
popd
exit /b 1
