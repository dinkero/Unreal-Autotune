@echo off
REM ============================================================================
REM  Build and Install Unreal Autotune VST3 for FL Studio
REM  Right-click -> Run as administrator
REM  All output is logged to error-logs.txt and auto-committed to git.
REM ============================================================================

cd /d "%~dp0"

set "LOGFILE=%~dp0error-logs.txt"

REM Clear old log
echo ======================================== > "%LOGFILE%"
echo  Build and Install Log >> "%LOGFILE%"
echo  Date: %date% %time% >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"
echo. >> "%LOGFILE%"

REM ===== STEP 1: Pull =====
echo [1/5] Pulling latest code from git...
echo [1/5] Pulling latest code from git... >> "%LOGFILE%"
git pull origin main >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

REM ===== STEP 2: Find MSBuild =====
echo [2/5] Locating MSBuild...
echo [2/5] Locating MSBuild... >> "%LOGFILE%"

set "MSBUILD="

for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe 2^>nul`) do (
    set "MSBUILD=%%i"
)

if not defined MSBUILD (
    if exist "C:\Program Files\Microsoft Visual Studio\2026\Community\MSBuild\Current\Bin\MSBuild.exe" (
        set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2026\Community\MSBuild\Current\Bin\MSBuild.exe"
    ) else if exist "C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe" (
        set "MSBUILD=C:\Program Files\Microsoft Visual Studio\2022\Community\MSBuild\Current\Bin\MSBuild.exe"
    )
)

if not defined MSBUILD (
    echo ERROR: MSBuild not found. >> "%LOGFILE%"
    echo ERROR: MSBuild not found.
    goto :commitlog
)

echo Found MSBuild: %MSBUILD% >> "%LOGFILE%"
echo Found MSBuild: %MSBUILD%
echo. >> "%LOGFILE%"

REM ===== STEP 3: Build =====
echo [3/5] Building Unreal Autotune (Debug x64)...
echo [3/5] Building Unreal Autotune (Debug x64)... >> "%LOGFILE%"

set "SOLUTION=%~dp0Builds\VisualStudio2026\Unreal Autotune.sln"

if not exist "%SOLUTION%" (
    echo ERROR: Solution not found: %SOLUTION% >> "%LOGFILE%"
    echo ERROR: Solution not found. Open .jucer in Projucer and save first.
    goto :commitlog
)

echo Solution: %SOLUTION% >> "%LOGFILE%"
echo. >> "%LOGFILE%"

"%MSBUILD%" "%SOLUTION%" /t:Build /p:Configuration=Debug /p:Platform=x64 /m /verbosity:normal >> "%LOGFILE%" 2>&1
if errorlevel 1 (
    echo. >> "%LOGFILE%"
    echo BUILD FAILED >> "%LOGFILE%"
    echo BUILD FAILED - check error-logs.txt
    goto :commitlog
)

echo. >> "%LOGFILE%"
echo Build succeeded! >> "%LOGFILE%"
echo Build succeeded!
echo. >> "%LOGFILE%"

REM ===== STEP 4: Verify output =====
echo [4/5] Verifying build output... >> "%LOGFILE%"
echo [4/5] Verifying build output...

set "SOURCE=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3"

if not exist "%SOURCE%" (
    echo ERROR: VST3 bundle not found at: %SOURCE% >> "%LOGFILE%"
    echo. >> "%LOGFILE%"
    echo Listing build output: >> "%LOGFILE%"
    dir "%~dp0Builds\VisualStudio2026\x64\Debug\" /s /b >> "%LOGFILE%" 2>&1
    goto :commitlog
)

echo VST3 found: %SOURCE% >> "%LOGFILE%"
echo. >> "%LOGFILE%"
echo VST3 bundle contents: >> "%LOGFILE%"
dir "%SOURCE%" /s /b >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

REM Check the actual DLL
if exist "%SOURCE%\Contents\x86_64-win\Unreal Autotune.vst3" (
    echo DLL OK: %SOURCE%\Contents\x86_64-win\Unreal Autotune.vst3 >> "%LOGFILE%"
) else (
    echo WARNING: Expected DLL not found at Contents\x86_64-win\ >> "%LOGFILE%"
    echo All files in bundle: >> "%LOGFILE%"
    dir "%SOURCE%" /s >> "%LOGFILE%" 2>&1
)
echo. >> "%LOGFILE%"

REM ===== STEP 5: Install =====
echo [5/5] Installing to FL Studio VST3 folder... >> "%LOGFILE%"
echo [5/5] Installing to FL Studio VST3 folder...

set "DEST=%ProgramFiles%\Common Files\VST3"

echo Destination: %DEST%\Unreal Autotune.vst3 >> "%LOGFILE%"

if exist "%DEST%\Unreal Autotune.vst3" (
    echo Removing existing plugin... >> "%LOGFILE%"
    rmdir "%DEST%\Unreal Autotune.vst3" 2>nul
    if exist "%DEST%\Unreal Autotune.vst3" rmdir /s /q "%DEST%\Unreal Autotune.vst3" 2>nul
    if exist "%DEST%\Unreal Autotune.vst3" (
        echo WARNING: Could not remove existing. FL Studio may have it locked. >> "%LOGFILE%"
    )
)

mklink /J "%DEST%\Unreal Autotune.vst3" "%SOURCE%" >> "%LOGFILE%" 2>&1
if errorlevel 1 (
    echo LINK FAILED - run as administrator >> "%LOGFILE%"
    goto :commitlog
)

echo. >> "%LOGFILE%"
echo Verifying installed plugin: >> "%LOGFILE%"
dir "%DEST%\Unreal Autotune.vst3" /s /b >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

echo ======================================== >> "%LOGFILE%"
echo  SUCCESS - Plugin built and installed >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"
echo.
echo SUCCESS - Plugin built and installed!
echo.

:commitlog
echo. >> "%LOGFILE%"
echo --- End of log --- >> "%LOGFILE%"

REM Show log on screen
echo.
echo =================== LOG CONTENTS ===================
type "%LOGFILE%"
echo =====================================================
echo.

REM Auto-commit and push the log
echo Committing log to git...
git add "%LOGFILE%" 2>nul
git commit -m "Auto-log: Build and Install output %date% %time%" 2>nul
git push origin main 2>nul

echo.
echo Log saved, committed, and pushed.
echo In FL Studio: rescan plugins or reload Unreal Autotune.
echo.
pause
