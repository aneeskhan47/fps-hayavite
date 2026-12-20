@echo off
REM FPS Hayavite unit tests: builds tests\FPSHayaviteTests.vcxproj and runs it.
REM Usage: run-tests.bat [name-filter]

setlocal

set "VCVARS="
if exist "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
    set "VCVARS=C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
) else if exist "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat" (
    set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
) else if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat" (
    set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat"
) else if exist "C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat" (
    set "VCVARS=C:\Program Files\Microsoft Visual Studio\2022\Professional\VC\Auxiliary\Build\vcvars64.bat"
)

if "%VCVARS%"=="" (
    echo ERROR: Could not find Visual Studio vcvars64.bat
    exit /b 1
)

call "%VCVARS%" >nul

echo Building unit tests...
msbuild tests\FPSHayaviteTests.vcxproj /p:Configuration=Release /p:Platform=x64 /m /verbosity:minimal /nologo
if %ERRORLEVEL% NEQ 0 (
    echo.
    echo TEST BUILD FAILED!
    exit /b 1
)

echo.
"build\tests\FPSHayaviteTests.exe" %*
set "RESULT=%ERRORLEVEL%"

endlocal & exit /b %RESULT%
