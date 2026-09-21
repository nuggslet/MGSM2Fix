@echo off
setlocal
pushd "%~dp0"
set "OUTPUT=..\x64\tests\frame-interpolation-%VSCMD_ARG_TGT_ARCH%"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX /DFRAME_CAPTURE_FIXTURE @includes.rsp test_mgs1_frame_interpolation.cpp ..\src\games\mgs1\mgs1_frame_pose.cpp ..\src\games\mgs1\mgs1_frame_interpolation.cpp /Fo"%OUTPUT%\\" /Fe"%OUTPUT%\test_mgs1_frame_interpolation.exe"
if errorlevel 1 goto :failed
set "ARGS=%*"
"%OUTPUT%\test_mgs1_frame_interpolation.exe" %ARGS%
if not "%errorlevel%"=="0" goto :failed
popd
exit /b 0
:failed
popd
exit /b 1
