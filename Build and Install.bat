@echo off
REM ============================================================================
REM  Build and Install Unreal Autotune VST3 for FL Studio
REM  Right-click -> Run as administrator (only needed first time for mklink)
REM  
REM  After first install, just rebuild in VS - FL loads new version
REM  automatically when you remove and re-add the plugin in the mixer.
REM ============================================================================

cd /d "%~dp0"

set "LOGFILE=%~dp0error-logs.txt"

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

REM ===== STEP 2: Clean stale DLLs =====
echo [2/5] Cleaning stale DLLs...
echo [2/5] Cleaning stale DLLs... >> "%LOGFILE%"

set "VST3DIR=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3\Contents\x86_64-win"

if exist "%VST3DIR%" (
    for %%f in ("%VST3DIR%\onnxruntime*.dll" "%VST3DIR%\cudnn*.dll" "%VST3DIR%\zlibwapi.dll") do (
        if exist "%%f" (
            echo Deleting stale: %%f >> "%LOGFILE%"
            del /q "%%f" >> "%LOGFILE%" 2>&1
        )
    )
    echo Cleaned. >> "%LOGFILE%"
)
echo. >> "%LOGFILE%"

REM ===== STEP 3: Find 64-bit MSBuild =====
echo [3/5] Locating MSBuild...
echo [3/5] Locating MSBuild... >> "%LOGFILE%"

set "MSBUILD="

for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\amd64\MSBuild.exe 2^>nul`) do (
    set "MSBUILD=%%i"
)

if not defined MSBUILD (
    for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\MSBuild.exe 2^>nul`) do (
        set "MSBUILD=%%i"
    )
)

if not defined MSBUILD (
    echo ERROR: MSBuild not found. >> "%LOGFILE%"
    echo ERROR: MSBuild not found.
    goto :commitlog
)

echo Found: %MSBUILD% >> "%LOGFILE%"
echo. >> "%LOGFILE%"

REM ===== STEP 4: Build =====
echo [4/5] Building (Rebuild, Debug x64)...
echo [4/5] Building... >> "%LOGFILE%"

set "SOLUTION=%~dp0Builds\VisualStudio2026\Unreal Autotune.sln"

if not exist "%SOLUTION%" (
    echo ERROR: Solution not found: %SOLUTION% >> "%LOGFILE%"
    echo ERROR: Solution not found. Open .jucer in Projucer and save first.
    goto :commitlog
)

"%MSBUILD%" "%SOLUTION%" /t:Rebuild /p:Configuration=Debug /p:Platform=x64 /m /verbosity:normal >> "%LOGFILE%" 2>&1
if errorlevel 1 (
    echo BUILD FAILED >> "%LOGFILE%"
    echo BUILD FAILED - check error-logs.txt
    goto :commitlog
)

echo Build succeeded! >> "%LOGFILE%"
echo Build succeeded!
echo. >> "%LOGFILE%"

REM ===== STEP 5: Create junction link (first time only) =====
echo [5/5] Installing VST3 link...
echo [5/5] Installing VST3 link... >> "%LOGFILE%"

set "SOURCE=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3"
set "DEST=%ProgramFiles%\Common Files\VST3"

if not exist "%SOURCE%" (
    echo ERROR: VST3 not found at: %SOURCE% >> "%LOGFILE%"
    goto :commitlog
)

REM Log bundle contents
echo VST3 contents: >> "%LOGFILE%"
dir "%SOURCE%" /s /b >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

if exist "%DEST%\Unreal Autotune.vst3" (
    echo Link already exists - no action needed. >> "%LOGFILE%"
    echo Link already exists - FL Studio will use new build automatically.
) else (
    mklink /J "%DEST%\Unreal Autotune.vst3" "%SOURCE%" >> "%LOGFILE%" 2>&1
    if errorlevel 1 (
        echo LINK FAILED - run as administrator >> "%LOGFILE%"
        goto :commitlog
    )
    echo Junction link created. >> "%LOGFILE%"
    echo Junction link created.
    echo First time setup: go to FL Studio and scan for new plugins.
)

echo. >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"
echo  SUCCESS >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"

echo.
echo ========================================
echo  BUILD SUCCESSFUL!
echo.
echo  In FL Studio: just remove the plugin
echo  from the mixer slot and re-add it.
echo  FL Studio loads the new version from
echo  disk automatically - no rescan needed!
echo ========================================
echo.

:commitlog
echo --- End of log --- >> "%LOGFILE%"

REM Push log to 'logs' branch
git stash --include-untracked 2>nul
git checkout logs 2>nul || git checkout -b logs 2>nul
copy /Y "%LOGFILE%" "%LOGFILE%" >nul 2>nul
git add "%LOGFILE%" 2>nul
git commit -m "Auto-log: %date% %time%" 2>nul
git push origin logs 2>nul
git checkout main 2>nul
git stash pop 2>nul

pause
