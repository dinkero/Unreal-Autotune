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
echo [1/6] Pulling latest code from git...
echo [1/6] Pulling latest code from git... >> "%LOGFILE%"
git pull origin main >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

REM ===== STEP 2: Clean stale DLLs from previous builds =====
echo [2/6] Cleaning stale DLLs from build output...
echo [2/6] Cleaning stale DLLs from build output... >> "%LOGFILE%"

set "VST3DIR=%~dp0Builds\VisualStudio2026\x64\Debug\VST3\Unreal Autotune.vst3\Contents\x86_64-win"

if exist "%VST3DIR%" (
    echo Removing old DLLs from: %VST3DIR% >> "%LOGFILE%"
    REM Delete any stale ONNX/CUDA/other DLLs that shouldn't be there
    if exist "%VST3DIR%\onnxruntime.dll" del /q "%VST3DIR%\onnxruntime.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\onnxruntime_providers_cuda.dll" del /q "%VST3DIR%\onnxruntime_providers_cuda.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\onnxruntime_providers_shared.dll" del /q "%VST3DIR%\onnxruntime_providers_shared.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\onnxruntime_providers_tensorrt.dll" del /q "%VST3DIR%\onnxruntime_providers_tensorrt.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn64_8.dll" del /q "%VST3DIR%\cudnn64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn_adv_infer64_8.dll" del /q "%VST3DIR%\cudnn_adv_infer64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn_adv_train64_8.dll" del /q "%VST3DIR%\cudnn_adv_train64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn_cnn_infer64_8.dll" del /q "%VST3DIR%\cudnn_cnn_infer64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn_cnn_train64_8.dll" del /q "%VST3DIR%\cudnn_cnn_train64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn_ops_infer64_8.dll" del /q "%VST3DIR%\cudnn_ops_infer64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\cudnn_ops_train64_8.dll" del /q "%VST3DIR%\cudnn_ops_train64_8.dll" >> "%LOGFILE%" 2>&1
    if exist "%VST3DIR%\zlibwapi.dll" del /q "%VST3DIR%\zlibwapi.dll" >> "%LOGFILE%" 2>&1
    echo Stale DLLs cleaned. >> "%LOGFILE%"
    echo Remaining files: >> "%LOGFILE%"
    dir "%VST3DIR%" /b >> "%LOGFILE%" 2>&1
) else (
    echo Build output dir does not exist yet - clean build. >> "%LOGFILE%"
)
echo. >> "%LOGFILE%"

REM ===== STEP 3: Find 64-bit MSBuild =====
echo [3/6] Locating 64-bit MSBuild...
echo [3/6] Locating 64-bit MSBuild... >> "%LOGFILE%"

set "MSBUILD="

REM Try vswhere to find amd64 MSBuild first
for /f "usebackq tokens=*" %%i in (`"%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe" -latest -requires Microsoft.Component.MSBuild -find MSBuild\**\Bin\amd64\MSBuild.exe 2^>nul`) do (
    set "MSBUILD=%%i"
)

REM Fallback to regular (32-bit) MSBuild if 64-bit not found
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

echo Found MSBuild: %MSBUILD% >> "%LOGFILE%"
echo Found MSBuild: %MSBUILD%
echo. >> "%LOGFILE%"

REM ===== STEP 4: Build =====
echo [4/6] Building Unreal Autotune (Debug x64)...
echo [4/6] Building Unreal Autotune (Debug x64)... >> "%LOGFILE%"

set "SOLUTION=%~dp0Builds\VisualStudio2026\Unreal Autotune.sln"

if not exist "%SOLUTION%" (
    echo ERROR: Solution not found: %SOLUTION% >> "%LOGFILE%"
    echo ERROR: Solution not found. Open .jucer in Projucer and save first.
    goto :commitlog
)

echo Solution: %SOLUTION% >> "%LOGFILE%"
echo. >> "%LOGFILE%"

REM Clean rebuild to ensure no stale artifacts
"%MSBUILD%" "%SOLUTION%" /t:Rebuild /p:Configuration=Debug /p:Platform=x64 /m /verbosity:normal >> "%LOGFILE%" 2>&1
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

REM ===== STEP 5: Verify output =====
echo [5/6] Verifying build output...
echo [5/6] Verifying build output... >> "%LOGFILE%"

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

REM Check for any stale DLLs that shouldn't be there
echo. >> "%LOGFILE%"
echo Checking for stale DLLs that should NOT be present: >> "%LOGFILE%"
if exist "%SOURCE%\Contents\x86_64-win\onnxruntime.dll" (
    echo WARNING: onnxruntime.dll still present! Deleting... >> "%LOGFILE%"
    del /q "%SOURCE%\Contents\x86_64-win\onnxruntime.dll" >> "%LOGFILE%" 2>&1
)
if exist "%SOURCE%\Contents\x86_64-win\cudnn64_8.dll" (
    echo WARNING: cudnn64_8.dll still present! Deleting... >> "%LOGFILE%"
    del /q "%SOURCE%\Contents\x86_64-win\cudnn*.dll" >> "%LOGFILE%" 2>&1
)
echo. >> "%LOGFILE%"

REM Check moduleinfo.json
if exist "%SOURCE%\Contents\Resources\moduleinfo.json" (
    echo moduleinfo.json present - good >> "%LOGFILE%"
    echo Content of moduleinfo.json: >> "%LOGFILE%"
    type "%SOURCE%\Contents\Resources\moduleinfo.json" >> "%LOGFILE%" 2>&1
) else (
    echo WARNING: moduleinfo.json is MISSING - VST3 may not be recognized by hosts >> "%LOGFILE%"
)
echo. >> "%LOGFILE%"

REM ===== STEP 6: Install =====
echo [6/6] Installing to FL Studio VST3 folder...
echo [6/6] Installing to FL Studio VST3 folder... >> "%LOGFILE%"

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

echo.
echo ========================================
echo  Old plugin removed. 
echo  Now go to FL Studio and rescan plugins
echo  so FL Studio sees the plugin is GONE.
echo ========================================
echo.
echo Press any key AFTER you rescan plugins in FL Studio...
pause

mklink /J "%DEST%\Unreal Autotune.vst3" "%SOURCE%" >> "%LOGFILE%" 2>&1
if errorlevel 1 (
    echo LINK FAILED - run as administrator >> "%LOGFILE%"
    goto :commitlog
)

echo. >> "%LOGFILE%"
echo Final installed plugin contents: >> "%LOGFILE%"
dir "%DEST%\Unreal Autotune.vst3" /s /b >> "%LOGFILE%" 2>&1
echo. >> "%LOGFILE%"

echo ======================================== >> "%LOGFILE%"
echo  SUCCESS - Plugin built and installed >> "%LOGFILE%"
echo ======================================== >> "%LOGFILE%"
echo.
echo ========================================
echo  New plugin installed!
echo  Now go to FL Studio and rescan plugins
echo  to load the new version.
echo ========================================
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

REM Auto-commit and push the log to a separate 'logs' branch
echo Committing log to git (logs branch)...
git stash --include-untracked 2>nul
git checkout logs 2>nul || git checkout -b logs 2>nul
git checkout main -- "%LOGFILE%" 2>nul
copy /Y "%LOGFILE%" "%LOGFILE%" >nul 2>nul
git add "%LOGFILE%" 2>nul
git commit -m "Auto-log: Build and Install output %date% %time%" 2>nul
git push origin logs 2>nul
git checkout main 2>nul
git stash pop 2>nul

echo.
echo Log saved, committed, and pushed.
echo In FL Studio: rescan plugins or reload Unreal Autotune.
echo.
pause
