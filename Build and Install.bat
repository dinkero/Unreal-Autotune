@echo off
REM ============================================================================
REM  Build and Install Unreal Autotune VST3 for FL Studio
REM  Right-click -> Run as administrator
REM  All output is logged to error-logs.txt and auto-committed to git.
REM ============================================================================

cd /d "%~dp0"

REM Start logging - pipe everything through tee-like approach
set "LOGFILE=%~dp0error-logs.txt"

REM Write header to log
echo ======================================== > "%LOGFILE%"
echo  Build and Install Log >> "%LOGFILE%"
echo  Date: %date% %time% >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"
echo. >> "%LOGFILE%"

call :main 2>&1 | findstr /r ".*" >> "%LOGFILE%"

REM Also display the log to screen
type "%LOGFILE%"

REM --- Auto-commit and push the log ---
echo. >> "%LOGFILE%"
echo [LOG] Committing and pushing log file... >> "%LOGFILE%"
git add "%LOGFILE%" 2>&1 >> "%LOGFILE%"
git commit -m "Auto-log: Build and Install output %date% %time%" 2>&1 >> "%LOGFILE%"
git push origin main 2>&1 >> "%LOGFILE%"

echo.
echo Log saved to: %LOGFILE%
echo Log committed and pushed to git.
echo.
pause
exit /b

:main
echo.
echo ========================================
echo  Unreal Autotune - Build and Install
echo ========================================
echo.

REM --- Step 1: Pull latest changes from git ---
echo [1/5] Pulling latest code from git...
git pull origin main
if errorlevel 1 (
    echo WARNING: git pull failed. Continuing with local code...
)
echo.

REM --- Step 2: Find MSBuild ---
echo [2/5] Locating MSBuild...

set "MSBUILD="

REM Try vswhere first (works for any VS version)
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
    echo ERROR: MSBuild not found. Install Visual Studio with C++ workload.
    goto :eof
)

echo Found MSBuild: %MSBUILD%
echo.

REM --- Step 3: Build the VST3 plugin ---
echo [3/5] Building Unreal Autotune (Debug x64)...

set "SOLUTION=%~dp0Builds\VisualStudio2026\Unreal Autotune.sln"

if not exist "%SOLUTION%" (
    echo ERROR: Solution file not found at:
    echo   %SOLUTION%
    echo.
    echo You need to open "Unreal Autotune.jucer" in Projucer and save it first.
    goto :eof
)

echo Solution: %SOLUTION%
echo.

"%MSBUILD%" "%SOLUTION%" /t:Build /p:Configuration=Debug /p:Platform=x64 /m /verbosity:normal
if errorlevel 1 (
    echo.
    echo ERROR: Build FAILED! See errors above.
    goto :eof
)
echo.
echo Build succeeded!
echo.

REM --- Step 4: Verify VST3 output ---
echo [4/5] Verifying build output...

set "SOURCE=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3"

if not exist "%SOURCE%" (
    echo ERROR: Built VST3 not found at:
    echo   %SOURCE%
    echo.
    echo Listing build output directory:
    dir "%~dp0Builds\VisualStudio2026\x64\Debug\" /s /b 2>nul
    goto :eof
)

echo VST3 found at: %SOURCE%
echo.
echo Contents of VST3 bundle:
dir "%SOURCE%" /s /b
echo.

REM --- Step 5: Install to FL Studio ---
echo [5/5] Installing VST3 to FL Studio plugin folder...

set "DEST=%ProgramFiles%\Common Files\VST3"

echo Destination: %DEST%\Unreal Autotune.vst3
echo.

if exist "%DEST%\Unreal Autotune.vst3" (
    echo Removing existing plugin folder/link...
    rmdir "%DEST%\Unreal Autotune.vst3" 2>nul
    if exist "%DEST%\Unreal Autotune.vst3" (
        echo Trying forced removal...
        rmdir /s /q "%DEST%\Unreal Autotune.vst3" 2>nul
    )
    if exist "%DEST%\Unreal Autotune.vst3" (
        echo WARNING: Could not remove existing plugin. FL Studio may have it locked.
        echo Close FL Studio and try again.
    )
)

mklink /J "%DEST%\Unreal Autotune.vst3" "%SOURCE%"
if errorlevel 1 (
    echo.
    echo LINK FAILED. Make sure you right-click this .bat and "Run as administrator"
    goto :eof
)

echo.
echo Verifying installed plugin:
dir "%DEST%\Unreal Autotune.vst3" /s /b
echo.

REM --- Check DLL dependencies ---
echo Checking plugin DLL exists:
if exist "%SOURCE%\Contents\x86_64-win\Unreal Autotune.vst3" (
    echo FOUND: %SOURCE%\Contents\x86_64-win\Unreal Autotune.vst3
) else (
    echo NOT FOUND: %SOURCE%\Contents\x86_64-win\Unreal Autotune.vst3
    echo.
    echo Listing all files in source:
    dir "%SOURCE%" /s /b
)
echo.

echo ========================================
echo  DONE! Plugin built and installed.
echo ========================================
echo.
echo In FL Studio: Rescan plugins or reload "Unreal Autotune"
echo.

goto :eof
