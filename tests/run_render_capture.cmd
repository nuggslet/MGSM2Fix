@echo off
setlocal
pushd "%~dp0"
set "OUTPUT=..\x64\tests\render-capture-%VSCMD_ARG_TGT_ARCH%"
if not exist "%OUTPUT%" mkdir "%OUTPUT%"
cl /nologo /std:c++20 /EHsc /W4 /WX @includes.rsp test_mgs1_render_capture.cpp ..\src\games\mgs1\mgs1_frame_pose.cpp /Fo"%OUTPUT%\\" /Fd"%OUTPUT%\test_mgs1_render_capture.pdb" /Fe"%OUTPUT%\test_mgs1_render_capture.exe"
if errorlevel 1 goto :failed
"%OUTPUT%\test_mgs1_render_capture.exe"
if errorlevel 1 goto :failed
cl /nologo /std:c++20 /EHsc /W4 /WX @includes.rsp test_mgs1_primitive_precision.cpp ..\src\games\mgs1\mgs1_frame_pose.cpp /Fo"%OUTPUT%\\" /Fd"%OUTPUT%\test_mgs1_primitive_precision.pdb" /Fe"%OUTPUT%\test_mgs1_primitive_precision.exe"
if errorlevel 1 goto :failed
"%OUTPUT%\test_mgs1_primitive_precision.exe" %*
if errorlevel 1 goto :failed
popd
exit /b 0
:failed
popd
exit /b 1
