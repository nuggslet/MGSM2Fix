@echo off
setlocal

set "webm=%~dp0src\extern\webmdshow"
set "project=%webm%\mediafoundation\webmmfvp8dec\webmmfvp8dec.vcxproj"

if not exist "%project%" (
    echo WebM decoder project missing. Initialize webmdshow submodule.
    exit /b 1
)

set "revision="
set "script="
set "cached="

for /f %%H in ('git -C "%webm%" rev-parse HEAD') do set "revision=%%H"
for /f %%H in ('git hash-object "%~f0"') do set "script=%%H"
if not defined revision exit /b 1
if not defined script exit /b 1

set "key=%revision%-%script%-%~1-%~2-%~4"
set "stamp=%~f3\webm.key"
if exist "%stamp%" set /p cached=<"%stamp%"

git -C "%webm%" diff --quiet HEAD --
if not errorlevel 1 if "%cached%"=="%key%" if exist "%~f3\webm.lib" (
    echo [WebM] Using cached %~1 x64 library.
    exit /b 0
)

if exist "%stamp%" del "%stamp%"
if /i "%~1"=="Debug" set "_CL_=%_CL_% /MDd"

msbuild "%project%" /t:Rebuild /nologo /verbosity:minimal ^
    /p:Platform=x64 ^
    /p:Configuration=%1 ^
    /p:PlatformToolset=%2 ^
    /p:ConfigurationType=StaticLibrary ^
    /p:WholeProgramOptimization=false ^
    /p:TargetName=webm ^
    "/p:ForceImportBeforeCppTargets=%~dp0build_webm.props" ^
    "/p:SolutionDir=%webm%\mediafoundation/" ^
    "/p:OutDir=%~f3/" ^
    "/p:IntDir=%~f3\obj/"

if errorlevel 1 exit /b 1

git -C "%webm%" diff --quiet HEAD -- && >"%stamp%" echo %key%
exit /b 0
