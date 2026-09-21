@echo off
setlocal
pushd "%~dp0"
if not exist "..\x64\tests" mkdir "..\x64\tests"
for %%T in (test_*.cpp) do (
    echo %%~nT| findstr /b /i "test_ketchup" >nul
    if errorlevel 1 if /i not "%%~nT"=="test_mgs1_first_person" if /i not "%%~nT"=="test_mgs1_pal60" if /i not "%%~nT"=="test_mgs1_frame_interpolation" if /i not "%%~nT"=="test_mgs1_render_capture" if /i not "%%~nT"=="test_mgs1_primitive_precision" (
        cl /nologo /FC /std:c++20 /EHsc /I.. @includes.rsp "%%T" /Fo"..\x64\tests\%%~nT.obj" /Fe"..\x64\tests\%%~nT.exe"
        if errorlevel 1 goto :failed
        "..\x64\tests\%%~nT.exe"
        if errorlevel 1 goto :failed
    )
)
if errorlevel 1 goto :failed
call run_freecam_runtime.cmd
if errorlevel 1 goto :failed
call run_first_person.cmd
if errorlevel 1 goto :failed
call run_pal60.cmd
if errorlevel 1 goto :failed
call run_frame_interpolation.cmd
if errorlevel 1 goto :failed
call run_render_capture.cmd
if errorlevel 1 goto :failed
echo All Ketchup tests run through run_ketchup_checks.ps1 in the CMake ketchup-formats CI job.
popd
exit /b 0

:failed
popd
exit /b 1
